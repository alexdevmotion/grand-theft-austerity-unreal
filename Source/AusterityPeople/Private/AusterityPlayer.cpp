#include "AusterityPlayer.h"

#include "AusterityBody.h"
#include "AusterityControls.h"
#include "AusterityEvents.h"
#include "AusterityLog.h"
#include "AusteritySettings.h"
#include "AusterityState.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AusterityPlayer)

namespace
{
	// Metres a second, from the original's locomotion.
	constexpr float RunSpeed = 4.1f, SprintSpeed = 7.4f, WarmSpeed = 8.67f, StrollSpeed = 1.53f, CarrySpeed = 3.3f, AimSpeed = 2.36f, FightSpeed = 2.65f;
	constexpr float HalfHeight = 90, Radius = 32;
	// The engine turns a pixel of the mouse into this much, BaseInput.ini. 400 pixels in one frame are no hand.
	constexpr float MousePixel = 0.07f, LongestStep = 400 * MousePixel;

	float Smooth(float X) { return FMath::SmoothStep(0.f, 1.f, X); }
}

AAusterityPlayer::AAusterityPlayer(const FObjectInitializer& Initializer)
	: Super(Initializer.SetDefaultSubobjectClass<UAusterityBody>(ACharacter::MeshComponentName))
{
	PrimaryActorTick.bCanEverTick = true;
	bUseControllerRotationYaw = false;
	GetCapsuleComponent()->InitCapsuleSize(Radius, HalfHeight);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	SetSolid(true);
	Figure = CastChecked<UAusterityBody>(GetMesh());
	Figure->SetRelativeLocation(FVector(0, 0, -HalfHeight));
	Figure->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Figure->bEnableUpdateRateOptimizations = false;

	Shade = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Shade"));
	Shade->SetupAttachment(Figure);
	Shade->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// Hidden, but not its shadow. Left out of the main pass alone, its lashes still showed up in the pass for moving things.
	Shade->SetHiddenInGame(true);
	Shade->SetCastHiddenShadow(true);
	Shade->SetCastShadow(false);
	Shade->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

	InHand = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("InHand"));
	InHand->SetupAttachment(Figure);
	InHand->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	Flash = CreateDefaultSubobject<UPointLightComponent>(TEXT("Flash"));
	Flash->SetupAttachment(GetCapsuleComponent());
	Flash->SetIntensity(0);
	Flash->SetAttenuationRadius(900);
	Flash->SetCastShadows(false);

	UCharacterMovementComponent* Legs = GetCharacterMovement();
	Legs->bOrientRotationToMovement = false;
	Legs->GravityScale = 14.55f / 9.8f;
	Legs->JumpZVelocity = 582;
	Legs->MaxStepHeight = 42;
	Legs->SetWalkableFloorAngle(50);
	Legs->GroundFriction = 9;
	Legs->bUseSeparateBrakingFriction = true;
	Legs->BrakingFriction = 0;
	Legs->BrakingFrictionFactor = 1;
	Legs->FallingLateralFriction = 0;
	Legs->BrakingDecelerationFalling = 0;
	Legs->AirControl = 1;
	Legs->AirControlBoostMultiplier = 1;
	Legs->bCanWalkOffLedges = true;
	Legs->PerchRadiusThreshold = 14;
	Legs->Mass = 82;
	Legs->bEnablePhysicsInteraction = true;
}

void AAusterityPlayer::BeginPlay()
{
	Super::BeginPlay();
	Figure->Become(Person);
	// There is no hand to ask for before the body is there.
	InHand->AttachToComponent(Figure, FAttachmentTransformRules::KeepRelativeTransform, TEXT("RightHand"));
	DressShade();
	Shade->SetLeaderPoseComponent(Figure);
	Facing = GetActorRotation().Yaw;
	if (UAusterityState* State = UAusterityState::Get(this)) State->PlayerOnFoot = this;
	if (UAusterityEvents* Events = UAusterityEvents::Get(this))
	{
		Events->On(TEXT("player.warm")).AddWeakLambda(this, [this](const FAusterityEvent& Event) { Warm(Event.Value); });
		Events->On(TEXT("player.heal")).AddWeakLambda(this, [this](const FAusterityEvent& Event) { if (!IsDown()) Life = FMath::Clamp(Life + float(Event.Value), 1.f, 100.f); });
		// Trying something on looks the same as wearing it. The shop sends the old clothes back when he leaves without paying.
		Events->On(TEXT("player.outfit")).AddWeakLambda(this, [this](const FAusterityEvent& Event) { Wear(Event.Id); });
		Events->On(TEXT("action")).AddWeakLambda(this, [this](const FAusterityEvent& Event) {
			if (Event.Id != TEXT("patrolAim") && Event.Id != TEXT("patrolFire")) return;
			Threat = Event.Source.Get();
			ThreatUntil = Clock + 3.5f;
		});
		Events->On(TEXT("player.hands")).AddWeakLambda(this, [this](const FAusterityEvent& Event) {
			bHandsFull = Event.Value > 0;
			bAim = false;
			if (bHandsFull) Draw(EAusterityWeapon::Fists);
			static const FName Names[2] = {TEXT("GripLeft"), TEXT("GripRight")};
			for (int32 S = 0; S < 2; ++S)
			{
				if (Grips[S].IsValid()) Figure->Hold(S, FTransform::Identity, 0);
				Grips[S] = nullptr;
				if (const AActor* Owner = bHandsFull ? Event.Source.Get() : nullptr)
					for (UActorComponent* Part : Owner->GetComponents())
						if (Part && Part->GetFName() == Names[S]) Grips[S] = Cast<USceneComponent>(Part);
			}
		});
		Events->On(TEXT("player.view")).AddWeakLambda(this, [this](const FAusterityEvent& Event) {
			if (Event.Id == TEXT("seat"))
			{
				bEyesLent = Event.Value > 0;
				MindHead();
				return;
			}
			if (Event.Value > 0 && !ViewBefore) ViewBefore = bFirstPerson;
			else if (Event.Value > 0 || !ViewBefore) return;
			SetFirstPerson(Event.Value > 0 || *ViewBefore);
			if (Event.Value <= 0) ViewBefore.Reset();
		});
		Events->On(TEXT("player.equip")).AddWeakLambda(this, [this](const FAusterityEvent& Event) { Equip(Event.Id, FMath::RoundToInt32(Event.Value)); });
	}
}

void AAusterityPlayer::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UAusterityEvents* Events = UAusterityEvents::Get(this))
	{
		for (const TCHAR* Name : {TEXT("player.warm"), TEXT("player.heal"), TEXT("player.outfit"), TEXT("player.equip"), TEXT("player.hands"), TEXT("player.view"), TEXT("action")}) Events->On(Name).RemoveAll(this);
	}
	Super::EndPlay(Reason);
}

void AAusterityPlayer::Wear(FName Next)
{
	Outfit = Next;
	Figure->Wear(Next);
	DressShade();
}

void AAusterityPlayer::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	bArmReady = false;
	if (UAusterityState* State = UAusterityState::Get(this)) State->PlayerOnFoot = this;
	if (APlayerController* Player = Cast<APlayerController>(NewController))
		if (Ride.Step == FAusterityRide::EStep::None) Player->SetControlRotation(FRotator(-6, GetActorRotation().Yaw, 0));
}

// ---- Input ----

void AAusterityPlayer::SetupPlayerInputComponent(UInputComponent* Component)
{
	Super::SetupPlayerInputComponent(Component);
	UAusterityControls* Controls = UAusterityControls::Get(this);
	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(Component);
	if (!Controls || !Input)
	{
		UE_LOG(LogAusterity, Error, TEXT("The player has no controls"));
		return;
	}
	Controls->Attach(Cast<APlayerController>(GetController()));
	const auto Press = [this, Input, Controls](const TCHAR* Name, TFunction<void()> Do, bool bAlways = false) {
		Input->BindActionValueLambda(Controls->Action(Name), ETriggerEvent::Started, [this, Do, bAlways](const FInputActionValue&) { if (bAlways || !IsLocked()) Do(); });
	};
	const auto Hold = [this, Input, Controls](const TCHAR* Name, TFunction<void(bool)> Do) {
		Input->BindActionValueLambda(Controls->Action(Name), ETriggerEvent::Started, [this, Do](const FInputActionValue&) { if (!IsLocked()) Do(true); });
		Input->BindActionValueLambda(Controls->Action(Name), ETriggerEvent::Completed, [Do](const FInputActionValue&) { Do(false); });
		Input->BindActionValueLambda(Controls->Action(Name), ETriggerEvent::Canceled, [Do](const FInputActionValue&) { Do(false); });
	};
	Input->BindActionValueLambda(Controls->Action("move"), ETriggerEvent::Triggered, [this](const FInputActionValue& V) { Stick = V.Get<FVector2D>(); });
	Input->BindActionValueLambda(Controls->Action("move"), ETriggerEvent::Completed, [this](const FInputActionValue&) { Stick = FVector2D::ZeroVector; });
	Input->BindAction(Controls->Action("look"), ETriggerEvent::Triggered, this, &AAusterityPlayer::OnLookMouse);
	Input->BindAction(Controls->Action("look_stick"), ETriggerEvent::Triggered, this, &AAusterityPlayer::OnLookStick);
	Hold(TEXT("sprint"), [this](bool b) { bSprint = b; });
	Hold(TEXT("walk"), [this](bool b) { bStroll = b; });
	Hold(TEXT("guard"), [this](bool b) { bGuardDown = b; });
	Hold(TEXT("aim"), [this](bool b) { Aim(b); });
	Press(TEXT("jump"), [this] { Leap(); });
	Press(TEXT("interact"), [this] { UseFocus(); });
	Press(TEXT("vehicle"), [this] { OnVehicle(); });
	Press(TEXT("view"), [this] { SetFirstPerson(!bFirstPerson); });
	Hold(TEXT("strike"), [this](bool b) { bTrigger = b; if (b && AimBlend < 0.3f) Strike(false); });
	Press(TEXT("heavy"), [this] { Strike(true); });
	Press(TEXT("dodge"), [this] { Dodge(); });
	Press(TEXT("recharge"), [this] { Reloading(); });
	Press(TEXT("draw"), [this] { Draw(Held == EAusterityWeapon::Fists ? Pocket : EAusterityWeapon::Fists); });
	Press(TEXT("weapon_next"), [this] { Draw(EAusterityWeapon((int32(Held) + 1) % 6)); });
	Press(TEXT("weapon_previous"), [this] { Draw(EAusterityWeapon((int32(Held) + 5) % 6)); });
	for (int32 W = 0; W < 6; ++W)
		Press(*FString::Printf(TEXT("weapon_%d"), W + 1), [this, W] { Draw(EAusterityWeapon(W)); });
}

bool AAusterityPlayer::IsLocked() const
{
	const UAusterityState* State = UAusterityState::Get(this);
	return State && (State->bPlayerLocked || State->HasPanel());
}

bool AAusterityPlayer::IsFree() const
{
	return !IsLocked() && Ride.Step == FAusterityRide::EStep::None && DownFor < 0 && Vaulting == EVault::None;
}

void AAusterityPlayer::OnLookMouse(const FInputActionValue& Value)
{
	if (IsLocked()) return;
	// When the window catches the cursor, the way to it can arrive as one long step of the mouse and turn a new game round.
	const FVector2D Step = Value.Get<FVector2D>();
	if (MouseRest > 0 || Step.SizeSquared() > FMath::Square(LongestStep))
	{
		if (Step.SizeSquared() > 9) UE_LOG(LogAusterity, Display, TEXT("The view ignores a mouse step of %.0f, %.0f pixels"), Step.X / MousePixel, Step.Y / MousePixel);
		return;
	}
	const FAusterityPreferences& Choice = UAusteritySettings::Read(this);
	const FVector2D Turn = Step * Choice.MouseSpeed * (AimBlend > 0.5f ? 0.65f : 1.f);
	AddControllerYawInput(Turn.X);
	AddControllerPitchInput(Turn.Y * (Choice.bInvertLook ? 1 : -1));
}

void AAusterityPlayer::OnLookStick(const FInputActionValue& Value)
{
	if (IsLocked() || !Controller) return;
	const FAusterityPreferences& Choice = UAusteritySettings::Read(this);
	FVector2D Tilt = Value.Get<FVector2D>();
	// Fine near the middle and quick at the edge.
	Tilt *= FMath::Pow(FMath::Min(1.0, Tilt.Size()), 0.7);
	const float Rate = GetWorld()->GetDeltaSeconds() * Choice.StickSpeed * (AimBlend > 0.5f ? 0.45f : 1.f);
	FRotator To = Controller->GetControlRotation();
	To.Yaw += Tilt.X * 185 * Rate;
	To.Pitch = FMath::ClampAngle(To.Pitch + Tilt.Y * 118 * Rate * (Choice.bInvertLook ? -1 : 1), -72, 68);
	Controller->SetControlRotation(To);
}

void AAusterityPlayer::OnVehicle()
{
	if (Ride.Step == FAusterityRide::EStep::Approach && Ride.Vehicle()) Ride.Vehicle()->CancelBoarding(this);
	else if (IsFree())
	{
		// The search runs every 0.12 s. A key pressed on arrival must not fall between two of them.
		if (!NearCar.IsValid()) Seek(NextFocus);
		if (NearCar.IsValid()) Board(NearCar.Get());
	}
}

// ---- Walking ----

FVector AAusterityPlayer::Wish() const
{
	const FVector2D Both = IsLocked() ? Scripted : Stick + Scripted;
	if (Both.IsNearlyZero(0.02)) return FVector::ZeroVector;
	const FRotator Yaw(0, Controller ? Controller->GetControlRotation().Yaw : GetActorRotation().Yaw, 0);
	return (Yaw.RotateVector(FVector(Both.Y, Both.X, 0))).GetClampedToMaxSize(1);
}

void AAusterityPlayer::Face(float Yaw, float Dt, float Rate, float Limit)
{
	const float Off = FMath::FindDeltaAngleDegrees(Facing, Yaw);
	const float Turn = Off * (1 - FMath::Exp(-Rate * Dt));
	Facing = FRotator::NormalizeAxis(Facing + FMath::Clamp(Turn, -FMath::RadiansToDegrees(Limit) * Dt, FMath::RadiansToDegrees(Limit) * Dt));
	SetActorRotation(FRotator(0, Facing, 0));
}

void AAusterityPlayer::Walk(float Dt)
{
	UCharacterMovementComponent* Legs = GetCharacterMovement();
	const float Speed = GetVelocity().Size2D() / 100;
	FVector Way = Wish();
	bool bRun = bSprint || bScriptedRun;
	if (!IsFree() || Stun > 0) Way = FVector::ZeroVector;
	if (Errand && IsFree())
	{
		// Somebody else's idea, until the player moves the stick.
		const FVector To = *Errand - GetActorLocation();
		ErrandLeft -= Dt;
		if (!Way.IsNearlyZero() || To.Size2D() < 22 || ErrandLeft <= 0) Errand.Reset();
		else
		{
			Way = To.GetSafeNormal2D() * FMath::Clamp(To.Size2D() / 60, 0.35, 1.0);
			bRun = bErrandRun;
		}
	}

	const bool bStance = Fight.InStance(Clock) || Fight.IsGuarding();
	const float Warmed = WarmLeft > 0 ? WarmSpeed : SprintSpeed;
	float Top = bStroll ? StrollSpeed : RunSpeed;
	const bool bSprinting = bRun && !bStance && AimBlend < 0.2f && !Load.IsValid() && Way.Size() > 0.5;
	if (bSprinting) Top = Warmed;
	if (Load.IsValid()) Top = CarrySpeed;
	if (bStance) Top = FightSpeed - 0.78f * Fight.Guard;
	if (AimBlend > 0.2f) Top = AimSpeed;
	// Knee-deep in the Bega slush.
	const float Wet = Figure->Motion.Wade;
	Top *= 1 - 0.48f * FMath::Clamp(Wet / 1.2f, 0.f, 1.f);
	if (Slow > 0) Top *= 0.45f;

	Legs->MaxAcceleration = 100 * (Legs->IsFalling() ? (Way.IsNearlyZero() ? 0.f : 12.f) : bSprinting ? 40.f : bStance ? (Fight.Punch > 0 ? 100.f : 40.f) : 17 + FMath::Min(13.f, 6 * Speed));
	Legs->BrakingDecelerationWalking = 100 * (32 + 3.4f * Speed);
	Legs->GroundFriction = 9;
	Legs->MaxWalkSpeed = Top * 100;
	if (Drive || !Push.IsNearlyZero())
	{
		// A lunge, a dodge or a shove carries the feet along.
		const FVector Planar = (Drive ? *Drive : Way * Top) + Push;
		Legs->MaxWalkSpeed = 1400;
		Legs->BrakingDecelerationWalking = 0;
		Legs->GroundFriction = 0;
		Legs->Velocity = FVector(Planar.X * 100, Planar.Y * 100, Legs->Velocity.Z);
		Push *= FMath::Exp(-7 * Dt);
		if (Push.SizeSquared() < 0.03) Push = FVector::ZeroVector;
	}
	else if (!Way.IsNearlyZero()) AddMovementInput(Way.GetSafeNormal(), Way.Size());

	Coyote = Legs->IsFalling() ? Coyote - Dt : 0.1f;
	Slow -= Dt;
	WarmLeft -= Dt;

	if (DownFor >= 0 || Ride.Step != FAusterityRide::EStep::None || Vaulting != EVault::None) return;
	const float View = Controller ? Controller->GetControlRotation().Yaw : Facing;
	const AActor* Opponent = Foe.Get();
	if (Fight.Dodge > 0) return;
	if (AimBlend > 0.1f || bFirstPerson) Face(View, Dt, bFirstPerson ? 40 : 24, bFirstPerson ? 40 : 24);
	else if (bStance && Opponent) Face((Opponent->GetActorLocation() - GetActorLocation()).Rotation().Yaw, Dt, 24, 24);
	else if (!Way.IsNearlyZero()) Face(Way.Rotation().Yaw, Dt, 16, Legs->IsFalling() ? 9 : 15);
}

bool AAusterityPlayer::Leap()
{
	if (!IsFree() || Fight.Punch > 0 || Fight.Dodge > 0 || Stun > 0 || Load.IsValid()) return false;
	UCharacterMovementComponent* Legs = GetCharacterMovement();
	if (Legs->IsFalling() && Coyote <= 0) return false;

	// Something low ahead is climbed instead of jumped at.
	const FVector Feet = GetActorLocation() - FVector(0, 0, HalfHeight);
	const FVector Way = Wish().IsNearlyZero() ? GetActorForwardVector() : Wish().GetSafeNormal();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(AusterityVault), false, this);
	FHitResult Wall;
	const float Ahead = 62 + FMath::Clamp(GetVelocity().Size2D() * 0.14, 0.0, 70.0);
	const FCollisionShape Ball = FCollisionShape::MakeSphere(14);
	if (GetWorld()->SweepSingleByChannel(Wall, Feet + FVector(0, 0, 46), Feet + FVector(0, 0, 46) + Way * Ahead, FQuat::Identity, ECC_Pawn, Ball, Query)
		&& Wall.ImpactNormal.Z < 0.4 && !Cast<APawn>(Wall.GetActor()))
	{
		const FVector In = FVector(-Wall.ImpactNormal.X, -Wall.ImpactNormal.Y, 0).GetSafeNormal();
		FHitResult Top;
		const FVector Over = Wall.ImpactPoint + In * 16;
		if ((In | Way) > 0.6 && GetWorld()->LineTraceSingleByChannel(Top, FVector(Over.X, Over.Y, Feet.Z + 205), FVector(Over.X, Over.Y, Feet.Z + 30), ECC_Pawn, Query) && Top.ImpactNormal.Z > 0.7)
		{
			const float Height = Top.ImpactPoint.Z - Feet.Z;
			const FCollisionShape Man = FCollisionShape::MakeCapsule(Radius - 4, HalfHeight - 6);
			FHitResult Down;
			// Room to come down on the far side, or to stand on top.
			const FVector Far = Wall.ImpactPoint + In * 122;
			const bool bFar = GetWorld()->LineTraceSingleByChannel(Down, FVector(Far.X, Far.Y, Top.ImpactPoint.Z + 60), FVector(Far.X, Far.Y, Feet.Z - 160), ECC_Pawn, Query);
			const FVector Beyond = bFar ? Down.ImpactPoint : FVector(Far.X, Far.Y, Feet.Z);
			const FVector Upon = Top.ImpactPoint + In * 26;
			const auto Fits = [&](const FVector& Ground) { return !GetWorld()->OverlapBlockingTestByChannel(Ground + FVector(0, 0, HalfHeight + 6), FQuat::Identity, ECC_Pawn, Man, Query); };
			EVault Kind = EVault::None;
			if (Height > 48 && Height < 128 && bFar && Beyond.Z < Top.ImpactPoint.Z - 32 && Fits(Beyond)) Kind = EVault::Over;
			else if (Height > 48 && Height < 178 && Fits(Upon)) Kind = EVault::Up;
			if (Kind != EVault::None)
			{
				Vaulting = Kind;
				VaultTime = 0;
				VaultFrom = Feet;
				VaultTop = Top.ImpactPoint;
				VaultTo = Kind == EVault::Over ? Beyond : Upon;
				VaultLength = Kind == EVault::Over ? 0.78f : FMath::Lerp(0.75f, 1.45f, FMath::Clamp((Height - 48) / 130, 0.f, 1.f));
				Facing = In.Rotation().Yaw;
				SetActorRotation(FRotator(0, Facing, 0));
				SetSolid(false);
				Legs->SetMovementMode(MOVE_Flying);
				Legs->Velocity = FVector::ZeroVector;
				FAusterityPlay How;
				How.Rate = Kind == EVault::Over ? 1.2f / VaultLength : 2.8f / VaultLength;
				How.In = 0.08f;
				How.Out = 0.18f;
				Figure->Play(Kind == EVault::Over ? TEXT("vault") : TEXT("climb"), How);
				Send(TEXT("scuffle"), 0.5f);
				return true;
			}
		}
	}
	Legs->SetMovementMode(MOVE_Falling);
	Legs->Velocity.Z = Legs->JumpZVelocity;
	Coyote = 0;
	FAusterityPlay How;
	How.Rate = 2.6f;
	How.In = 0.05f;
	How.Out = 0.12f;
	How.Start = 0.2f;
	Figure->Play(TEXT("jump_start"), How);
	Send(TEXT("jump"), 0.7f);
	return true;
}

void AAusterityPlayer::Vault(float Dt)
{
	if (Vaulting == EVault::None) return;
	VaultTime += Dt / VaultLength;
	const float T = FMath::Clamp(VaultTime, 0.f, 1.f);
	FVector At;
	if (Vaulting == EVault::Over)
	{
		// The move is made for a wall of 0.92 m: its hips swing up and over by themselves.
		At = FMath::Lerp(VaultFrom, VaultTo, FMath::InterpEaseInOut(0.f, 1.f, T, 1.35f));
		const float Ground = FMath::Lerp(VaultFrom.Z, VaultTo.Z, Smooth(T));
		At.Z = Ground + FMath::Max(-35.0, VaultTop.Z - Ground - 92) * FMath::Sin(PI * FMath::Pow(T, 0.85f));
	}
	else
	{
		// The move pulls the feet 0.9 m up to a crouch by 0.6 and stands up from there.
		const float Step = Smooth(FMath::Clamp((T - 0.45f) / 0.55f, 0.f, 1.f)), Crouch = FMath::Max(0.0, VaultTo.Z - VaultFrom.Z - 90);
		At = FMath::Lerp(VaultFrom, VaultTo, Step);
		At.Z = T < 0.6f ? VaultFrom.Z + Crouch * Smooth(T / 0.6f) : FMath::Lerp(VaultFrom.Z + Crouch, VaultTo.Z, (T - 0.6f) / 0.4f);
	}
	SetActorLocation(At + FVector(0, 0, HalfHeight + 2), false, nullptr, ETeleportType::None);
	if (T < 1) return;
	const bool bOver = Vaulting == EVault::Over;
	Vaulting = EVault::None;
	SetSolid(true);
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	if (bOver) GetCharacterMovement()->Velocity = GetActorForwardVector() * (Wish().IsNearlyZero() ? 120 : 340);
	Send(TEXT("land"), 0.45f);
}

void AAusterityPlayer::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	const float Fall = -GetVelocity().Z / 100;
	Send(TEXT("land"), FMath::Clamp(Fall / 9, 0.3f, 1.f));
	Slow = 0.13f;
	Shake = FMath::Max(Shake, FMath::Clamp((Fall - 4) * 0.05f, 0.f, 0.5f));
	if (Fall > 12.5f) Hurt((Fall - 12.5f) * 14, -GetActorForwardVector(), nullptr);
	if (IsDown()) return;
	FAusterityPlay How;
	How.Rate = GetVelocity().Size2D() > 200 ? 2.4f : 1.4f;
	How.In = 0.04f;
	How.Start = 0.06f;
	Figure->Play(TEXT("jump_land"), How);
}

void AAusterityPlayer::SetSolid(bool bSolid)
{
	// No physics body: it would stop a car dead before the crowd's watch can tell him he has been hit.
	GetCapsuleComponent()->SetCollisionEnabled(bSolid ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
}

void AAusterityPlayer::Steps(float Dt)
{
	const float Speed = GetVelocity().Size2D();
	if (Speed < 40 || GetCharacterMovement()->IsFalling() || Ride.Step == FAusterityRide::EStep::Seated || Vaulting != EVault::None) return;
	const float Stride = FMath::GetMappedRangeValueClamped(FVector2f(120, 700), FVector2f(68, 168), Speed);
	StepPhase += Speed * Dt / Stride;
	if (StepPhase < 1) return;
	StepPhase = FMath::Frac(StepPhase);
	UAusterityEvents::Send(this, TEXT("foot.step"), Figure->Motion.Wade > 0.05f ? FName(TEXT("water")) : NAME_None, Speed / 100, GetActorLocation() - FVector(0, 0, HalfHeight), this);
}

// ---- Things to use ----

void AAusterityPlayer::Seek(float Dt)
{
	if ((NextFocus -= Dt) > 0) return;
	NextFocus = 0.12f;
	AActor* Best = nullptr;
	AActor* Car = nullptr;
	if (IsFree())
	{
		const FVector Here = GetActorLocation();
		const FVector Way = (Controller ? FRotator(0, Controller->GetControlRotation().Yaw, 0) : GetActorRotation()).Vector();
		float BestScore = -BIG_NUMBER, Nearest = 430;
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			AActor* Thing = *It;
			if (Thing == this || Thing->IsHidden()) continue;
			if (const IAusterityInteractable* Use = Cast<IAusterityInteractable>(Thing))
			{
				const FVector To = Use->InteractionPoint() - Here;
				const float Reach = Use->InteractionRadius(), Range = To.Size();
				if (Range > Reach || FMath::Abs(To.Z) > 170 || Use->InteractionPrompt(this).IsEmpty()) continue;
				// The story comes first, then whatever is close and in front.
				const float Score = Use->InteractionPriority() * 10 - Range / Reach * 4 + (To.GetSafeNormal2D() | Way) * 3 + (Thing == FocusActor.Get() ? 0.6f : 0);
				if (Score > BestScore)
				{
					BestScore = Score;
					Best = Thing;
				}
			}
			if (const IAusterityVehicle* Wheels = Cast<IAusterityVehicle>(Thing))
			{
				if (FMath::Abs(Wheels->VehicleStatus().SpeedKmh) > 24) continue;
				const float Range = FMath::Min(FVector::Dist(Wheels->DoorStand(-1).GetLocation(), Here), FVector::Dist(Wheels->DoorStand(1).GetLocation(), Here));
				if (Range < Nearest)
				{
					Nearest = Range;
					Car = Thing;
				}
			}
		}
	}
	FocusActor = Best;
	NearCar = Car;
}

bool AAusterityPlayer::UseFocus()
{
	if (!FocusActor.IsValid()) Seek(NextFocus);
	IAusterityInteractable* Use = Cast<IAusterityInteractable>(FocusActor.Get());
	if (!Use || !IsFree() || Use->InteractionPrompt(this).IsEmpty()) return false;
	const FVector To = Use->InteractionPoint() - GetActorLocation();
	Errand.Reset();
	if (To.Size2D() > 30) Facing = To.Rotation().Yaw;
	if (!Figure->IsPlaying())
	{
		FAusterityPlay How;
		How.Part = GetVelocity().Size2D() > 60 ? EAusterityPart::Upper : EAusterityPart::Whole;
		Figure->Play(TEXT("press"), How);
	}
	Use->Interact(this);
	return true;
}

void AAusterityPlayer::PlayGesture(FName Gesture, float Duration)
{
	if (IsDown() || Ride.Step != FAusterityRide::EStep::None) return;
	FAusterityPlay How;
	How.Seconds = Duration;
	How.In = 0.2f;
	How.Out = 0.3f;
	if (GetVelocity().Size2D() > 60) How.Part = EAusterityPart::Upper;
	Figure->Play(Gesture, How);
}

void AAusterityPlayer::WalkTo(const FVector& Destination, bool bRun)
{
	Errand = Destination;
	bErrandRun = bRun;
	ErrandLeft = 2.5f + FVector::Dist2D(Destination, GetActorLocation()) / (bRun ? 420 : 240);
}

void AAusterityPlayer::Carry(AActor* Thing)
{
	if (AActor* Old = Load.Get(); Old && Old != Thing && Old->GetAttachParentActor() == this) Old->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	Load = Thing;
	if (!Thing) return;
	if (Held != EAusterityWeapon::Fists) Draw(EAusterityWeapon::Fists);
	Thing->SetActorEnableCollision(false);
	Thing->AttachToComponent(Figure, FAttachmentTransformRules::KeepRelativeTransform);
	Thing->SetActorRelativeLocation(FVector(41, 0, 104) * Figure->Scale());
	Thing->SetActorRelativeRotation(FRotator::ZeroRotator);
}

void AAusterityPlayer::Warm(float Seconds) { WarmLeft = FMath::Max(WarmLeft, Seconds); }

void AAusterityPlayer::PlaceOnFoot(const FVector& Ground, float Yaw)
{
	if (IAusterityVehicle* Wheels = Ride.Vehicle())
	{
		if (Ride.Step == FAusterityRide::EStep::Approach) Wheels->CancelBoarding(this);
		else
		{
			Wheels->SetDoor(-1, 0);
			Wheels->SetDoor(1, 0);
			Wheels->SetDriver(EAusterityDriver::Nobody, nullptr);
		}
	}
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	Ride.Stand(*this, *Figure, &Ground);
	Vaulting = EVault::None;
	Errand.Reset();
	DownFor = -1;
	Life = FMath::Max(Life, 1.f);
	Stun = 0;
	Push = FVector::ZeroVector;
	Fight = FAusterityFight();
	Figure->SetBase(NAME_None, 0.01f);
	Figure->StopPlaying(0.01f);
	SetSolid(true);
	Facing = Yaw;
	SetActorLocationAndRotation(Ground + FVector(0, 0, HalfHeight + 3), FRotator(0, Yaw, 0), false, nullptr, ETeleportType::ResetPhysics);
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	GetCharacterMovement()->StopMovementImmediately();
	if (Player && Player->GetPawn() != this) Player->Possess(this);
	if (Player) Player->SetControlRotation(FRotator(-6, Yaw, 0));
	MouseRest = 0.3f;
	bArmReady = false;
}

void AAusterityPlayer::SaveState(FJsonObject& Out) const
{
	Out.SetNumberField(TEXT("health"), IsDown() ? 100 : Life);
	Out.SetStringField(TEXT("person"), Person.ToString());
	if (!Outfit.IsNone()) Out.SetStringField(TEXT("outfit"), Outfit.ToString());
	Out.SetNumberField(TEXT("wet"), Figure->Wet);
	Out.SetNumberField(TEXT("snow"), Figure->Snow);
	Out.SetNumberField(TEXT("warm"), FMath::Max(0.f, WarmLeft));
	Out.SetNumberField(TEXT("weapon"), int32(Held));
	TArray<TSharedPtr<FJsonValue>> Cells;
	for (const int32 Cell : Charge) Cells.Add(MakeShared<FJsonValueNumber>(Cell));
	Out.SetArrayField(TEXT("charge"), Cells);
	Out.SetBoolField(TEXT("firstPerson"), bFirstPerson);
}

void AAusterityPlayer::LoadState(const FJsonObject& In)
{
	const auto Number = [&In](const TCHAR* Name, double Else, double Low, double High) {
		double Value = Else;
		In.TryGetNumberField(Name, Value);
		return FMath::IsFinite(Value) ? FMath::Clamp(Value, Low, High) : Else;
	};
	Life = Number(TEXT("health"), 100, 1, 100);
	DownFor = -1;
	FString Id;
	if (In.TryGetStringField(TEXT("person"), Id) && FName(*Id) != Person && FAusterityCastMember::Find(FName(*Id)) && Figure->Become(FName(*Id)))
	{
		Person = FName(*Id);
		DressShade();
	}
	Id.Reset();
	In.TryGetStringField(TEXT("outfit"), Id);
	Wear(Id.IsEmpty() ? NAME_None : FName(*Id));
	Figure->Wet = Number(TEXT("wet"), 0, 0, 1);
	Figure->Snow = Number(TEXT("snow"), 0, 0, 1);
	WarmLeft = Number(TEXT("warm"), 0, 0, 600);
	const TArray<TSharedPtr<FJsonValue>>* Cells;
	if (In.TryGetArrayField(TEXT("charge"), Cells))
		for (int32 I = 0; I < FMath::Min(6, Cells->Num()); ++I)
		{
			double Value = 0;
			if ((*Cells)[I]->TryGetNumber(Value)) Charge[I] = FMath::Clamp(int32(Value), 0, 12);
		}
	Held = EAusterityWeapon(int32(Number(TEXT("weapon"), 0, 0, 5)));
	ShowHeld();
	bool bFirst = false;
	if (In.TryGetBoolField(TEXT("firstPerson"), bFirst)) SetFirstPerson(bFirst);
}

// ---- Eyes ----

void AAusterityPlayer::Attention(float Dt)
{
	// Look at whoever speaks to us, then at the thing we could use, then at people passing close.
	if ((NextGlance -= Dt) <= 0)
	{
		NextGlance = FMath::FRandRange(0.8f, 2.4f);
		Glance = nullptr;
		float Best = 520;
		for (TActorIterator<APawn> It(GetWorld()); It; ++It)
			if (*It != this && Cast<IAusterityPerson>(*It) && !It->IsHidden())
			{
				const float Range = FVector::Dist(It->GetActorLocation(), GetActorLocation());
				if (Range < Best)
				{
					Best = Range;
					Glance = *It;
				}
			}
	}
	const AActor* At = Gaze.IsValid() ? Gaze.Get() : Foe.IsValid() && Fight.InStance(Clock) ? Foe.Get() : Glance.Get();
	if (AimBlend > 0.3f && Controller) Figure->SetLook(GetActorLocation() + Controller->GetControlRotation().Vector() * 2000);
	else if (At) Figure->SetLook(At->GetActorLocation() + FVector(0, 0, Cast<APawn>(At) ? 72 : 20), 0.85f);
	else if (const IAusterityInteractable* Use = Cast<IAusterityInteractable>(FocusActor.Get())) Figure->SetLook(Use->InteractionPoint(), 0.7f);
	else if (Controller && GetVelocity().Size2D() > 40) Figure->SetLook(GetActorLocation() + FVector(0, 0, 60) + Controller->GetControlRotation().Vector() * 1500, 0.55f);
	else Figure->ClearLook();
}

// ---- Camera ----

void AAusterityPlayer::SetFirstPerson(bool bOn)
{
	bFirstPerson = bOn;
	bArmReady = false;
	MindHead();
}

bool AAusterityPlayer::AtHisEyes() const
{
	return bEyesLent || (bFirstPerson && Ride.Step == FAusterityRide::EStep::None && !IsDown() && Vaulting == EVault::None);
}

void AAusterityPlayer::MindHead()
{
	const bool bOff = AtHisEyes();
	if (bHeadless == bOff) return;
	bHeadless = bOff;
	if (bOff) HideFor(false);
	Figure->SetFirstPerson(bOff);
	Shade->SetCastShadow(bOff || bBodyHidden);
	Figure->SetCastShadow(!bOff);
}

void AAusterityPlayer::DressShade()
{
	for (int32 Detail = 0; Detail < Shade->GetNumLODs(); ++Detail) Shade->ShowAllMaterialSections(Detail);
	USkeletalMesh* Mesh = Figure->GetSkeletalMeshAsset();
	Shade->SetSkeletalMeshAsset(Mesh);
	if (!Mesh) return;
	// His eyes sit behind his lashes when he leans into a run, and nobody misses the shadow of a lash.
	const TArray<FSkeletalMaterial>& Materials = Mesh->GetMaterials();
	for (int32 M = 0; M < Materials.Num(); ++M)
		if (Materials[M].MaterialInterface && Materials[M].MaterialInterface->GetName().EndsWith(TEXT("_Fuzz")))
			for (int32 Detail = 0; Detail < Shade->GetNumLODs(); ++Detail) Shade->ShowMaterialSection(M, INDEX_NONE, false, Detail);
}

void AAusterityPlayer::HideFor(bool bHidden)
{
	if (bBodyHidden == bHidden) return;
	bBodyHidden = bHidden;
	Figure->SetVisibility(!bHidden);
	InHand->SetVisibility(!bHidden && Held != EAusterityWeapon::Fists);
	Shade->SetCastShadow(bHidden || bHeadless);
}

void AAusterityPlayer::CalcCamera(float Dt, FMinimalViewInfo& Out)
{
	const FAusterityPreferences& Choice = UAusteritySettings::Read(this);
	MindHead();
	if (AtHisEyes()) Eye(Dt, Out);
	else Arm(Dt, Out);
	Shake = FMath::Max(0.f, Shake - Dt * 1.9f);
	Recoil = FMath::FInterpTo(Recoil, 0.f, Dt, 11);
	if (!Choice.bReducedMotion && Shake > 0)
	{
		const float Size = Shake * Shake * 3.2f * Choice.CameraShake, T = GetWorld()->GetTimeSeconds();
		Out.Rotation += FRotator(FMath::PerlinNoise1D(T * 19) * Size, FMath::PerlinNoise1D(T * 17 + 50) * Size, FMath::PerlinNoise1D(T * 15 + 90) * Size);
	}
	Out.Rotation.Pitch += Recoil;
	Out.bConstrainAspectRatio = false;
}

void AAusterityPlayer::Eye(float Dt, FMinimalViewInfo& Out)
{
	const FAusterityPreferences& Choice = UAusteritySettings::Read(this);
	const FRotator View = GetControlRotation();
	// The head's own sway, softened, so walking has weight without making anybody ill.
	FVector Head = GetActorTransform().InverseTransformPosition(Figure->Joint(TEXT("Head")));
	const FVector Rest(4, 0, 74 * Figure->Scale());
	Head = FMath::Lerp(Rest, Head, bDucked ? 1.0 : Choice.bReducedMotion ? 0.0 : 0.45);
	Head.X = FMath::Clamp(Head.X, -4.0, 14.0) + 10;
	Head.Z += 7;
	if (!bArmReady) EyeLocal = Head;
	bArmReady = true;
	EyeLocal = FMath::VInterpTo(EyeLocal, Head, Dt, 18);
	const FVector From = GetActorLocation() + FVector(0, 0, EyeLocal.Z);
	FVector To = GetActorTransform().TransformPosition(EyeLocal);
	// Never lean the eye through a wall.
	FHitResult Hit;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(AusterityEye), false, this);
	if (GetWorld()->SweepSingleByChannel(Hit, From, To, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(9), Query)) To = Hit.Location;
	Out.Location = To;
	Out.Rotation = View;
	ArmField = FMath::FInterpTo(ArmField, Choice.SeatFieldOfView - 22 * AimBlend, Dt, 12);
	Out.FOV = ArmField;
	Out.PerspectiveNearClipPlane = 4;
}

void AAusterityPlayer::Arm(float Dt, FMinimalViewInfo& Out)
{
	const FAusterityPreferences& Choice = UAusteritySettings::Read(this);
	const FRotator View = GetControlRotation();
	const bool bRiding = Ride.Step != FAusterityRide::EStep::None;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(AusterityArm), false, this);
	if (AActor* Car = Ride.Car.Get()) Query.AddIgnoredActor(Car);
	if (Load.IsValid()) Query.AddIgnoredActor(Load.Get());
	const UWorld* World = GetWorld();

	// Under a low ceiling the camera comes closer and lower, so stairwells and flats stay in view.
	FHitResult Hit;
	const FVector Chest = Figure->GetComponentLocation() + FVector(0, 0, 118 * Figure->Scale());
	const bool bRoof = World->LineTraceSingleByChannel(Hit, Chest, Chest + FVector(0, 0, 330), ECC_Camera, Query);
	const float Low = bRoof ? FMath::GetMappedRangeValueClamped(FVector2f(130, 330), FVector2f(1, 0), Hit.Distance) : 0;
	Indoors = FMath::FInterpTo(Indoors, Low, Dt, 3.2f);

	const float Lying = IsDown() ? 1 : 0;
	const float Length = FMath::Lerp(341.f, 205.f, Indoors) - 138 * AimBlend * (1 - 0.5f * Indoors) + (bRiding ? 120 : 0) + 60 * Lying;
	const float Side = (43 + 37 * AimBlend) * (1 - 0.45f * Indoors) * (bRiding ? 0.f : 1.f) * (1 - Lying);
	const FVector Seat = Figure->Base() == TEXT("drive") ? FVector(0, 0, 40) : FVector::ZeroVector;
	const FVector Goal = (bRiding ? Figure->Joint(TEXT("Hips")) * FVector(1, 1, 0) + FVector(0, 0, Figure->GetComponentLocation().Z) : GetActorLocation() - FVector(0, 0, HalfHeight))
		+ FVector(0, 0, (151 - 8 * Indoors - 62 * Lying) * Figure->Scale()) + Seat;
	if (!bArmReady)
	{
		ArmPivot = Goal;
		ArmLength = Length;
		ArmSide = Side;
	}
	bArmReady = true;
	// Stairs and kerbs move the feet in steps. The view climbs evenly.
	const float Follow = 1 - FMath::Exp(-22 * Dt);
	ArmPivot.X = FMath::Lerp(ArmPivot.X, Goal.X, Follow);
	ArmPivot.Y = FMath::Lerp(ArmPivot.Y, Goal.Y, Follow);
	ArmPivot.Z = FMath::FInterpTo(ArmPivot.Z, Goal.Z, Dt, 9);
	if (FVector::DistSquared(ArmPivot, Goal) > FMath::Square(160.0)) ArmPivot = Goal;

	const FVector Right = FRotationMatrix(FRotator(0, View.Yaw, 0)).GetUnitAxis(EAxis::Y), Back = -View.Vector();
	const FCollisionShape Ball = FCollisionShape::MakeSphere(13);
	// The shoulder first, then backwards from there.
	FVector Shoulder = ArmPivot + Right * Side;
	float Room = Side;
	if (World->SweepSingleByChannel(Hit, ArmPivot, Shoulder, FQuat::Identity, ECC_Camera, Ball, Query)) Room = FMath::Max(0.f, Hit.Distance - 1);
	ArmSide = FMath::FInterpTo(ArmSide, FMath::Min(Side, Room), Dt, Room < ArmSide ? 24 : 6);
	Shoulder = ArmPivot + Right * ArmSide;
	const auto Clear = [&](const FVector& Way) {
		return World->SweepSingleByChannel(Hit, Shoulder, Shoulder + Way * Length, FQuat::Identity, ECC_Camera, Ball, Query) ? FMath::Max(12.f, Hit.Distance - 2) : Length;
	};
	const float Straight = Clear(Back);
	// Feel for walls on both sides, so the arm starts to shorten before a corner reaches it.
	const float Feel = FMath::Min(Clear(Back.RotateAngleAxis(17, FVector::UpVector)), Clear(Back.RotateAngleAxis(-17, FVector::UpVector)));
	const float Free = FMath::Min(Straight, FMath::Lerp(Straight, FMath::Max(Feel, Length * 0.45f), 0.55f));
	ArmLength = Straight < ArmLength ? FMath::Min(Straight, FMath::FInterpTo(ArmLength, Free, Dt, 20)) : FMath::FInterpTo(ArmLength, Free, Dt, Free < ArmLength ? 7 : 3.4f);
	Out.Location = Shoulder + Back * ArmLength;
	Out.Rotation = View;
	const float Sprinting = FMath::Clamp((GetVelocity().Size2D() - 480) / 300, 0.0, 1.0);
	ArmField = FMath::FInterpTo(ArmField, Choice.FieldOfView - 22 * AimBlend + (Choice.bReducedMotion ? 0 : 5 * Sprinting) + 4 * Indoors, Dt, 12.5f);
	Out.FOV = ArmField;
	HideFor(ArmLength < 62 && !bRiding);
}

// ---- Every frame ----

void AAusterityPlayer::Tick(float Dt)
{
	Super::Tick(Dt);
	Clock += Dt;
	// Long frames while a place loads count as short ones.
	MouseRest = IsLocked() ? 0.3f : FMath::Max(0.f, MouseRest - FMath::Min(Dt, 0.05f));
	// Pitch limits belong to whoever holds the camera.
	if (APlayerController* Player = Cast<APlayerController>(Controller); Player && Player->PlayerCameraManager)
	{
		Player->PlayerCameraManager->ViewPitchMin = -72;
		Player->PlayerCameraManager->ViewPitchMax = 68;
	}
	Battle(Dt);
	TakeCover();
	Walk(Dt);
	Vault(Dt);
	Riding(Dt);
	Seek(Dt);
	Steps(Dt);
	Attention(Dt);
	MindHead();
	for (int32 S = 0; S < 2; ++S)
		if (const USceneComponent* Grip = Grips[S].Get()) Figure->Hold(S, Grip->GetComponentTransform(), Grip->IsVisible() ? 1 : 0, false);

	FAusterityMotion& Motion = Figure->Motion;
	Motion.Velocity = Ride.Step == FAusterityRide::EStep::Seated ? FVector::ZeroVector : GetVelocity();
	Motion.bAirborne = GetCharacterMovement()->IsFalling() && Coyote < 0;
	Motion.bCrouch = bDucked;
	Motion.bCarry = Load.IsValid();
	Motion.bIron = Held == EAusterityWeapon::Spanner;
	Motion.Fight = FMath::FInterpTo(Motion.Fight, Fight.InStance(Clock) && AimBlend < 0.2f ? 1.f : 0.f, Dt, 9);
	Motion.Guard = Smooth(Fight.Guard);
	Motion.Aim = Smooth(AimBlend);
	if (UAusterityState* State = UAusterityState::Get(this))
	{
		static const FName Names[] = {TEXT("fists"), TEXT("pulse"), TEXT("scatter"), TEXT("arc"), TEXT("spanner"), TEXT("signal")};
		const FAusterityDevice& Device = AusterityDevice(Held);
		const bool bDevice = Held != EAusterityWeapon::Fists && Held != EAusterityWeapon::Spanner;
		UAusterityState::FHands& Hands = State->Hands;
		Hands.bKnown = true;
		Hands.Held = Names[int32(Held)];
		Hands.Cells = bDevice ? Charge[int32(Held)] : 0;
		Hands.Size = bDevice ? Device.Cells : 0;
		Hands.Recharge = bDevice && Reload > 0 ? FMath::Clamp(1 - Reload / Device.Recharge, 0.f, 1.f) : -1;
		Hands.bAiming = AimBlend > 0.3f;
		Hands.Use = FocusActor;
		Hands.Car = NearCar;
	}
	const FFindFloorResult& Floor = GetCharacterMovement()->CurrentFloor;
	const FVector Planar = GetVelocity().GetSafeNormal2D();
	Motion.Slope = Floor.bBlockingHit && !Planar.IsNearlyZero() ? -(Floor.HitResult.ImpactNormal | Planar) / FMath::Max(0.3, Floor.HitResult.ImpactNormal.Z) : 0;
}
