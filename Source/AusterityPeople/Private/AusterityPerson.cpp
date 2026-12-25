#include "AusterityPerson.h"

#include "AusterityBody.h"
#include "AusterityCrowd.h"
#include "AusterityData.h"
#include "AusterityEvents.h"
#include "AusterityLog.h"
#include "AusterityState.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AusterityPerson)

namespace
{
	constexpr float HalfHeight = 90, Radius = 26;

	struct FGesture
	{
		FName Move;
		EAusterityPart Part = EAusterityPart::Whole;
		FName Face, Holds;
		float Rate = 1;
	};

	/** Data/people/gestures.json gives story names to baked moves. */
	const TMap<FName, FGesture>& Gestures()
	{
		static const TMap<FName, FGesture> All = [] {
			TMap<FName, FGesture> Out;
			const TSharedPtr<FJsonObject> File = AusterityData::Load(TEXT("people/gestures.json"));
			const TSharedPtr<FJsonObject>* List;
			if (!File || !File->TryGetObjectField(TEXT("gestures"), List)) return Out;
			for (const auto& Entry : (*List)->Values)
			{
				const TSharedPtr<FJsonObject> G = Entry.Value->AsObject();
				if (!G) continue;
				FGesture Made;
				FString Text;
				if (G->TryGetStringField(TEXT("move"), Text)) Made.Move = FName(*Text);
				if (G->TryGetStringField(TEXT("part"), Text)) Made.Part = Text == TEXT("upper") ? EAusterityPart::Upper : Text == TEXT("arms") ? EAusterityPart::Arms : EAusterityPart::Whole;
				if (G->TryGetStringField(TEXT("face"), Text)) Made.Face = FName(*Text);
				if (G->TryGetStringField(TEXT("holds"), Text)) Made.Holds = FName(*Text);
				double Rate = 1;
				if (G->TryGetNumberField(TEXT("rate"), Rate)) Made.Rate = Rate;
				Out.Add(FName(*FString(*Entry.Key)), Made);
			}
			return Out;
		}();
		return All;
	}
}

AAusterityPerson::AAusterityPerson()
{
	PrimaryActorTick.bCanEverTick = true;
	AutoPossessAI = EAutoPossessAI::Disabled;
	Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
	Capsule->InitCapsuleSize(Radius, HalfHeight);
	Capsule->SetCollisionProfileName(TEXT("Pawn"));
	// Seen and bumped into, but no weight: a kinematic body would stop a car dead before the crowd can bowl it over.
	Capsule->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Capsule->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Capsule->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Ignore);
	Capsule->SetCanEverAffectNavigation(false);
	RootComponent = Capsule;
	Figure = CreateDefaultSubobject<UAusterityBody>(TEXT("Figure"));
	Figure->SetupAttachment(Capsule);
	Figure->SetRelativeLocation(FVector(0, 0, -HalfHeight));
	InHand = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("InHand"));
	InHand->SetupAttachment(Figure);
	InHand->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	InHand->SetVisibility(false);
}

FName AAusterityPerson::Dress(FName Id)
{
	if (Id == TEXT("militia")) return TEXT("militian");
	if (FAusterityCastMember::Find(Id)) return Id;
	TArray<FName> Anybody;
	for (const FAusterityCastMember& M : FAusterityCastMember::All())
		if (M.bCrowd) Anybody.Add(M.Id);
	if (Anybody.IsEmpty()) return Id;
	// crowd-0 to crowd-9 are ten different people.
	const FString Text = Id.ToString();
	const int32 Dash = Text.Find(TEXT("-"), ESearchCase::IgnoreCase, ESearchDir::FromEnd);
	const int32 Pick = Dash != INDEX_NONE && Text.Mid(Dash + 1).IsNumeric() ? FCString::Atoi(*Text.Mid(Dash + 1)) : int32(GetTypeHash(Text) & 0xffff);
	return Anybody[(Pick * 7 + 3) % Anybody.Num()];
}

void AAusterityPerson::BeginPlay()
{
	Super::BeginPlay();
	const FName Look = Dress(Person);
	bOfficer = Look == TEXT("militian") || Look == TEXT("inspector");
	static const TSet<FName> Heroes = {TEXT("mara"), TEXT("alex"), TEXT("nicu"), TEXT("anica"), TEXT("mama"), TEXT("inspector")};
	bHero = Heroes.Contains(Look);
	Figure->bCrowdDetail = bPasserBy;
	Figure->bFeet = !bPasserBy;
	Figure->Become(Look);
	// There is no hand to ask for before the body is there.
	InHand->AttachToComponent(Figure, FAttachmentTransformRules::KeepRelativeTransform, TEXT("RightHand"));
	if (bPasserBy && !bOfficer) Colours();
	Facing = GetActorRotation().Yaw;
	DutyYaw = Facing;
	Clock = FMath::FRand() * 20;
	NextFidget = FMath::FRandRange(2.f, 9.f);
	const FAusterityCastMember* Who = Figure->Who();
	Pace = Who && Who->bElder ? FMath::FRandRange(0.8f, 1.05f) : FMath::FRandRange(1.2f, 1.62f);

	// Callers give either the ground or the middle of the capsule. Both end up standing on the ground.
	double Z;
	const FVector Here = GetActorLocation();
	if (FindFloor(Here, 80, 260, Z))
	{
		Floor = Z;
		bFloor = true;
	}
	else Floor = Here.Z - HalfHeight;
	SetActorLocation(FVector(Here.X, Here.Y, Floor + HalfHeight), false, nullptr, ETeleportType::TeleportPhysics);
	if (UAusterityCrowd* Crowd = GetWorld()->GetSubsystem<UAusterityCrowd>()) Crowd->Join(this);
}

/** A dozen faces make a town once the coats differ. The material keeps each garment as light or dark as it was painted. */
void AAusterityPerson::Colours()
{
	static const FLinearColor Dyes[] = {{0.30f, 0.17f, 0.09f}, {0.07f, 0.11f, 0.22f}, {0.16f, 0.18f, 0.09f}, {0.19f, 0.19f, 0.19f}, {0.28f, 0.07f, 0.07f},
		{0.05f, 0.17f, 0.19f}, {0.34f, 0.26f, 0.16f}, {0.13f, 0.14f, 0.18f}, {0.20f, 0.11f, 0.18f}, {0.09f, 0.19f, 0.13f}};
	const auto Dye = [this](int32 Index, float Calm) {
		// One in six keeps what the painter gave him.
		if (FMath::FRand() < 0.17f) return;
		FLinearColor C = Dyes[FMath::RandRange(0, UE_ARRAY_COUNT(Dyes) - 1)];
		const float Light = 0.3f * C.R + 0.59f * C.G + 0.11f * C.B;
		C = FMath::Lerp(C / Light, FLinearColor::White, Calm) * FMath::FRandRange(0.7f, 1.2f);
		Figure->SetCustomPrimitiveDataVector4(Index, FVector4(C.R, C.G, C.B, 1));
	};
	Dye(0, 0.15f);
	Dye(4, 0.45f);
}

bool AAusterityPerson::FindFloor(const FVector& At, float Above, float Below, double& Out) const
{
	FHitResult Hit;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(AusterityPersonFloor), false, this);
	if (!GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, Above), At - FVector(0, 0, Below), ECC_GameTraceChannel1, Query) || Hit.ImpactNormal.Z < 0.45f) return false;
	Out = Hit.ImpactPoint.Z;
	return true;
}

void AAusterityPerson::GetActorEyesViewPoint(FVector& Location, FRotator& Rotation) const
{
	Location = GetActorLocation() + FVector(0, 0, 72);
	Rotation = GetActorRotation();
}

bool AAusterityPerson::IsHostile() const
{
	if (IsDown()) return false;
	if (bSparring) return true;
	if (Attacker.IsValid() && bOfficer) return true;
	const UAusterityState* State = bOfficer ? UAusterityState::Get(this) : nullptr;
	return State && State->Stars() > 0;
}

void AAusterityPerson::SetDuty(EAusterityDuty Next, float Yaw, float Seconds)
{
	Duty = Next;
	DutyYaw = Yaw;
	Stay = Seconds;
	FName Pose;
	switch (Next)
	{
	case EAusterityDuty::Wait: Pose = (FName[]){NAME_None, TEXT("collar"), TEXT("cold_wait"), TEXT("read")}[FMath::RandRange(0, 3)]; break;
	case EAusterityDuty::Shop: Pose = TEXT("browse"); break;
	case EAusterityDuty::Sit: Pose = TEXT("sit"); break;
	case EAusterityDuty::Watch: Pose = TEXT("rail"); break;
	case EAusterityDuty::Shelter: Pose = TEXT("collar"); break;
	case EAusterityDuty::Sweep: Pose = TEXT("sweep"); break;
	default: break;
	}
	// The newspaper and the broom belong to the job, the shopping comes along.
	const FName Tool = Pose == TEXT("read") ? FName(TEXT("Paper")) : Pose == TEXT("sweep") ? FName(TEXT("Broom")) : NAME_None;
	if (!Tool.IsNone()) Hold(Tool, BIG_NUMBER);
	else if (HoldLeft > 0) HoldLeft = 0.01f;
	Figure->SetBase(Pose, 0.45f);
	Figure->bSheltered = Next == EAusterityDuty::Shelter;
}

void AAusterityPerson::WalkTo(const FVector& Destination, bool bRun)
{
	if (IsDown()) return;
	Errand = Destination;
	bErrandRun = bRun;
	ErrandLeft = 3 + FVector::Dist2D(Destination, GetActorLocation()) / 100;
	if (!Figure->Base().IsNone()) Figure->SetBase(NAME_None, 0.25f);
}

void AAusterityPerson::PlayGesture(FName Name, float Duration)
{
	if (IsDown()) return;
	if (Name == TEXT("aim"))
	{
		Aiming = FMath::Max(Aiming, Duration);
		Hold(TEXT("Pistol"), Duration + 0.4f);
		return;
	}
	FAusterityPlay How;
	How.In = 0.2f;
	How.Out = 0.3f;
	How.Seconds = Duration;
	if (Name == TEXT("punch"))
	{
		// The blow arrives 0.35 s after the call, so a player can read it and answer.
		How.In = 0.08f;
		How.Seconds = 0;
		How.Rate = 0.62f;
		Figure->SetFace(TEXT("angry"), 1);
		Figure->Play(FMath::RandBool() ? TEXT("hook") : TEXT("cross"), How);
		return;
	}
	const FGesture* Known = Gestures().Find(Name);
	How.Rate = Known ? Known->Rate : 1;
	How.Part = Known ? Known->Part : EAusterityPart::Whole;
	if (Velocity.Size2D() > 0.5f || Figure->Base() == TEXT("sit")) How.Part = EAusterityPart::Upper;
	if (Known && !Known->Face.IsNone()) Figure->SetFace(Known->Face, FMath::Max(1.5f, Duration));
	const FName Move = Known && !Known->Move.IsNone() ? Known->Move : Name;
	Figure->Play(Move, How);
	if (Known && !Known->Holds.IsNone())
	{
		const FAusterityMove* Clip = FAusterityMoves::Get().Find(Move, false);
		Hold(Known->Holds, Duration > 0 ? Duration : Clip ? Clip->Duration / FMath::Max(0.1f, How.Rate) : 2);
	}
}

void AAusterityPerson::Hold(FName Prop, float Seconds)
{
	// The bag comes back after the errand with the other thing is done.
	if (Seconds <= 0) Carries = Prop;
	else HoldLeft = Seconds;
	const FString Name = TEXT("SM_") + Prop.ToString();
	InHand->SetStaticMesh(Prop.IsNone() ? nullptr : LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/People/Meshes/%s.%s"), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet));
	InHand->SetVisibility(InHand->GetStaticMesh() != nullptr);
}

// ---- Being hurt and being afraid ----

void AAusterityPerson::Hurt(float Damage, const FVector& Direction, AActor* From)
{
	Struck(Damage, Direction.GetSafeNormal2D() * FMath::GetMappedRangeValueClamped(FVector2f(20, 90), FVector2f(1.6f, 6), Damage), Damage > 60, From);
}

void AAusterityPerson::Struck(float Damage, const FVector& Way, bool bPowerful, AActor* By)
{
	if (IsDown() || IsRiding() || Damage <= 0) return;
	if (Duty == EAusterityDuty::Watch)
	{
		// Four floors up nobody waits for a second one. The crowd takes them indoors.
		Stay = 0.7f;
		Figure->SetFace(TEXT("hurt"), 1);
		Figure->Play(TEXT("hit_front"), FAusterityPlay());
		return;
	}
	Attacker = By;
	Grudge = 300;
	if (!bSparring) Life = FMath::Max(bHero && !bOfficer ? 1.f : 0.f, Life - Damage);
	Dizzy = FMath::Max(Dizzy, 0.48f);
	Shove(Way);
	Aiming = 0;
	if (!Figure->Base().IsNone()) Figure->SetBase(NAME_None, 0.15f);
	if (Duty == EAusterityDuty::Sit) Duty = EAusterityDuty::Stand;
	Figure->SetFace(TEXT("hurt"), 0.9f);
	if (Life <= 0)
	{
		// An officer stays down for the rest of the chase. A passer-by sits up again and goes home.
		Fall(Way, 9, bOfficer);
		return;
	}
	const FVector Local = GetActorRotation().UnrotateVector(Way);
	FAusterityPlay How;
	How.In = 0.03f;
	How.Rate = bPowerful ? 1 : 1.5f;
	Figure->Play(bPowerful ? TEXT("stagger") : FMath::Abs(Local.Y) > FMath::Abs(Local.X) ? (Local.Y > 0 ? TEXT("hit_left") : TEXT("hit_right")) : Local.X < 0 ? TEXT("hit_front") : TEXT("hit_back"), How);
	if (!bOfficer && By) Alarm(By->GetActorLocation(), 1);
}

void AAusterityPerson::Bowled(const FVector& Speed, AActor* By)
{
	if (IsDown()) return;
	const float Hard = Speed.Size();
	Attacker = By;
	Grudge = 300;
	Life = FMath::Max(bHero ? 1.f : 0.f, Life - Hard * 7);
	Shove(Speed * 0.75f + FVector(-Speed.Y, Speed.X, 0) * 0.12f * (FMath::RandBool() ? 1 : -1));
	Falling = -FMath::Min(3.2f, Hard * 0.24f);
	Fall(Speed, 5 + Hard * 0.5f, Life <= 0);
	UAusterityEvents::Send(this, TEXT("impact"), TEXT("person"), Hard, GetActorLocation(), By, this);
}

void AAusterityPerson::Fall(const FVector& Direction, float Seconds, bool bStay)
{
	Down = 0;
	DownTime = Seconds;
	bStays = bStay;
	Errand.Reset();
	Fear = 0;
	Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	const bool bForward = (Direction.GetSafeNormal2D() | GetActorForwardVector()) > 0.25;
	FAusterityPlay How;
	How.In = 0.05f;
	How.bHold = true;
	Figure->SetBase(NAME_None, 0.05f);
	Figure->Play(bForward ? TEXT("fall_forward") : TEXT("fall_back"), How);
	UAusterityEvents::Send(this, TEXT("impact"), TEXT("body"), 2.5, GetActorLocation() - FVector(0, 0, 80), this, this);
}

void AAusterityPerson::Daze(float Seconds)
{
	if (IsDown()) return;
	Dizzy = FMath::Max(Dizzy, Seconds);
	Aiming = 0;
	if (Seconds > 0.8f && !Figure->IsPlaying(TEXT("stagger")))
	{
		FAusterityPlay How;
		How.In = 0.05f;
		Figure->Play(TEXT("stagger"), How);
	}
}

void AAusterityPerson::Shove(const FVector& MetresPerSecond)
{
	Pushed += FVector(MetresPerSecond.X, MetresPerSecond.Y, 0);
	Pushed = Pushed.GetClampedToMaxSize(9);
}

void AAusterityPerson::Sidestep(const FVector& Way)
{
	if (IsDown() || Dizzy > 0 || Pushed.SizeSquared() > 1) return;
	Shove(Way);
	FAusterityPlay How;
	How.In = 0.05f;
	How.Rate = 1.5f;
	const float Right = Way | GetActorRightVector();
	Figure->Play(Right > 0 ? TEXT("dodge_right") : TEXT("dodge_left"), How);
	Figure->SetFace(TEXT("worried"), 2);
}

void AAusterityPerson::Alarm(const FVector& At, float Strength)
{
	if (bSparring || bOfficer || IsDown()) return;
	Danger = At;
	if (Duty == EAusterityDuty::Watch)
	{
		Figure->SetFace(TEXT("worried"), 4);
		return;
	}
	if (Strength < 0.5f)
	{
		// Far enough away to stare.
		if (Fear <= 0 && !Figure->IsPlaying()) Figure->SetFace(TEXT("worried"), 3);
		return;
	}
	if (bHero) return;
	if (Fear <= 0 && FMath::FRand() < 0.35f) UAusterityEvents::Send(this, TEXT("traffic"), TEXT("shout"), 0, GetActorLocation(), this);
	Fear = FMath::Max(Fear, 4.5f + FMath::FRand() * 3);
	Duty = EAusterityDuty::Stroll;
	Figure->SetBase(NAME_None, 0.15f);
	Figure->SetFace(TEXT("worried"), Fear);
}

// ---- Moving ----

FVector AAusterityPerson::Want(float Dt)
{
	if (IsDown() || Dizzy > 0) return FVector::ZeroVector;
	const FVector Here = GetActorLocation();
	if (Errand)
	{
		const FVector To = *Errand - Here;
		const float Range = To.Size2D() / 100;
		ErrandLeft -= Dt;
		if (Range < 0.12f || ErrandLeft <= 0) Errand.Reset();
		else
		{
			// Officers get a new errand every frame, a little ahead of where they should be.
			const float Top = bErrandRun ? (bOfficer ? 4.9f : 4.1f) : 1.6f;
			return To.GetSafeNormal2D() * FMath::Min(Top, Range * (bOfficer || bSparring ? 1.7f : 2.2f) + 0.15f);
		}
	}
	if (Fear > 0)
	{
		const FVector Away = (Here - Danger).GetSafeNormal2D();
		FVector Way = Away;
		// Run along the pavement if it leads away, otherwise straight off.
		if (Path)
		{
			const FVector Along = (*Path - Here).GetSafeNormal2D();
			Way = (Along | Away) > -0.2 ? Along : (Away + Along * -0.6).GetSafeNormal2D();
		}
		return Way * (Pace > 1.1f ? 4.4f : 2.3f);
	}
	if (Duty == EAusterityDuty::Stroll && Path)
	{
		const FVector To = *Path - Here;
		return To.GetSafeNormal2D() * Pace * (bHurry ? 1.55f : 1);
	}
	return FVector::ZeroVector;
}

void AAusterityPerson::Travel(const FVector& Way, float Dt)
{
	const FVector Flat(Velocity.X, Velocity.Y, 0);
	const FVector Next = FMath::VInterpConstantTo(Flat, Way, Dt, Way.IsNearlyZero() ? 9.f : bOfficer || Fear > 0 ? 11.f : 5.f);
	Velocity = FVector(Next.X, Next.Y, 0);
	FVector Step = (Velocity + Pushed + (IsDown() ? FVector::ZeroVector : Avoid)) * Dt * 100;
	Pushed *= FMath::Exp(-(IsDown() ? 3.2f : 6.f) * Dt);
	Step.Z = 0;
	if (Step.SizeSquared() < 0.0004) return;
	if (IsDown())
	{
		FHitResult Wall;
		FCollisionQueryParams Query(SCENE_QUERY_STAT(AusterityFallen), false, this);
		if (!GetWorld()->LineTraceSingleByChannel(Wall, GetActorLocation(), GetActorLocation() + Step.GetSafeNormal() * (Step.Size() + 40), ECC_WorldStatic, Query)) AddActorWorldOffset(Step);
		return;
	}
	// The sweep rides above kerbs and steps. The floor test puts the feet down again.
	FHitResult Hit;
	const FVector Lift(0, 0, 32);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(AusterityWalk), false, this);
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Radius - 2, HalfHeight - 32);
	const FVector From = GetActorLocation() + Lift;
	if (GetWorld()->SweepSingleByChannel(Hit, From, From + Step, FQuat::Identity, ECC_Pawn, Shape, Query))
	{
		if (Hit.bStartPenetrating) Step = FVector(Hit.Normal.X, Hit.Normal.Y, 0) * 60 * Dt + Step * 0.25;
		else
		{
			const FVector Slide = FVector::VectorPlaneProject(Step * (1 - Hit.Time), FVector(Hit.Normal.X, Hit.Normal.Y, 0).GetSafeNormal());
			Step = Step * FMath::Max(0.f, Hit.Time - 0.02f);
			FHitResult Again;
			if (!GetWorld()->SweepSingleByChannel(Again, From + Step, From + Step + Slide, FQuat::Identity, ECC_Pawn, Shape, Query)) Step += Slide;
		}
		Stuck += Dt;
	}
	else Stuck = FMath::Max(0.f, Stuck - Dt * 2);
	SetActorLocation(GetActorLocation() + FVector(Step.X, Step.Y, 0));
	if (Stuck > 1.6f)
	{
		Stuck = 0;
		if (UAusterityCrowd* Crowd = GetWorld()->GetSubsystem<UAusterityCrowd>()) Crowd->Turn(this);
	}
}

void AAusterityPerson::Settle(float Dt)
{
	// Balconies are only for show and have nothing to stand on.
	if (Duty == EAusterityDuty::Watch) return;
	const FVector Here = GetActorLocation();
	if ((NextGround -= Dt) <= 0)
	{
		NextGround = bPasserBy ? 0.12f : Velocity.IsNearlyZero(0.05) ? 0.2f : 0;
		double Z;
		bFloor = FindFloor(FVector(Here.X, Here.Y, Here.Z - HalfHeight), 62, 420, Z);
		if (bFloor) Floor = Z;
	}
	// Nothing underneath means the street has not arrived yet, so stay at this height.
	if (!bFloor) return;
	double Feet = Here.Z - HalfHeight;
	if (Falling < 0 || Feet > Floor + 34)
	{
		Falling += 9.8f * Dt;
		Feet -= Falling * 100 * Dt;
		if (Feet <= Floor)
		{
			Feet = Floor;
			Falling = 0;
		}
	}
	else
	{
		Falling = 0;
		Feet = FMath::FInterpTo(Feet, Floor, Dt, 13);
	}
	SetActorLocation(FVector(Here.X, Here.Y, Feet + HalfHeight));
}

// ---- Looking alive ----

void AAusterityPerson::Attention(float Dt)
{
	if ((NextNotice -= Dt) <= 0)
	{
		NextNotice = FMath::FRandRange(0.7f, 2.2f);
		Notice = nullptr;
		const UAusterityState* State = UAusterityState::Get(this);
		const APlayerController* Player = GetWorld()->GetFirstPlayerController();
		AActor* Them = Player ? Player->GetPawn() : nullptr;
		if (Them && FVector::DistSquared(Them->GetActorLocation(), GetActorLocation()) < FMath::Square(Duty == EAusterityDuty::Watch ? 4000.0 : bHero || Grudge > 0 ? 900.0 : 420.0)
			&& (bHero || Grudge > 0 || (State && State->Stars() > 0) || FMath::FRand() < 0.55f)) Notice = Them;
	}
	const AActor* At = Gaze.IsValid() ? Gaze.Get() : Aiming > 0 || (bOfficer && IsHostile()) ? (GetWorld()->GetFirstPlayerController() ? GetWorld()->GetFirstPlayerController()->GetPawn() : nullptr) : Notice.Get();
	if (Fear <= 0 && !Danger.IsZero() && !At)
	{
		Figure->SetLook(Danger, 0.8f);
		if (FMath::FRand() < Dt * 0.25f) Danger = FVector::ZeroVector;
	}
	else if (At) Figure->SetLook(At->GetActorLocation() + FVector(0, 0, Cast<APawn>(At) ? 70 : 20), 0.9f);
	else Figure->ClearLook();

	// Turn towards whoever matters when standing still.
	float Yaw = Facing;
	if (Velocity.Size2D() > 0.25f) Yaw = Velocity.Rotation().Yaw;
	else if (At && (Aiming > 0 || (bOfficer && IsHostile()) || Gaze.IsValid() || Grudge > 0 || Figure->IsSpeaking()) && Figure->Base().IsNone()) Yaw = (At->GetActorLocation() - GetActorLocation()).Rotation().Yaw;
	else if (Duty != EAusterityDuty::Stroll) Yaw = DutyYaw;
	if ((Aiming > 0 || bSparring) && At) Yaw = (At->GetActorLocation() - GetActorLocation()).Rotation().Yaw;
	const float Off = FMath::FindDeltaAngleDegrees(Facing, Yaw);
	const float Limit = (bOfficer || bSparring || Fear > 0 ? 520 : 230) * Dt;
	Facing = FRotator::NormalizeAxis(Facing + FMath::Clamp(Off * (1 - FMath::Exp(-8 * Dt)), -Limit, Limit));
	SetActorRotation(FRotator(0, Facing, 0));
}

void AAusterityPerson::Fidget(float Dt)
{
	if ((NextFidget -= Dt) > 0) return;
	NextFidget = FMath::FRandRange(6.f, 17.f);
	if (Figure->IsPlaying() || Fear > 0 || Aiming > 0 || IsHostile() || Duty == EAusterityDuty::Sweep) return;
	const UAusterityState* State = UAusterityState::Get(this);
	const bool bRain = State && State->Rain > 0.2f && !Figure->bSheltered;
	FAusterityPlay How;
	How.In = 0.4f;
	How.Out = 0.5f;
	How.Part = EAusterityPart::Upper;
	How.Seconds = FMath::FRandRange(2.5f, 5.f);
	if (bRain) Figure->Play(TEXT("collar"), How);
	else if (Velocity.Size2D() < 0.1f && Figure->Base().IsNone())
	{
		static const TCHAR* const Moves[] = {TEXT("look_around"), TEXT("cold_wait"), TEXT("collar"), TEXT("shrug"), TEXT("look_around")};
		Figure->Play(Moves[FMath::RandRange(0, 4)], How);
	}
	else if (FMath::FRand() < 0.25f && Velocity.Size2D() > 0.5f)
	{
		Figure->Play(FMath::RandBool() ? TEXT("look_around") : TEXT("collar"), How);
	}
}

void AAusterityPerson::BoardingEnded(AActor* Vehicle, EAusterityBoardingEnd End, const FTransform& Where)
{
	if (End == EAusterityBoardingEnd::Seated && Vehicle)
	{
		Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Velocity = Pushed = Avoid = FVector::ZeroVector;
		Path.Reset();
		Errand.Reset();
		Figure->bFeet = false;
		Ride.Sit(*this, *Figure, *Vehicle, Where);
		return;
	}
	if (!IsRiding()) return;
	const FVector Feet = Where.GetLocation();
	Facing = Ride.Stand(*this, *Figure, &Feet);
	Capsule->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	bFloor = false;
	SetDuty(EAusterityDuty::Stroll, Facing);
	Dizzy = 1.4f;
	Figure->SetFace(TEXT("angry"), 5);
}

void AAusterityPerson::Tick(float Dt)
{
	Super::Tick(Dt);
	Dt = FMath::Min(Dt, 0.12f);
	Clock += Dt;
	if (IsRiding())
	{
		FAusterityBoardingPose Pose;
		if (!Ride.Car.IsValid()) Destroy();
		else if (Ride.Vehicle()->BoardingPose(this, Pose) && Pose.Phase == EAusterityBoarding::Pulled) Ride.Show(*this, *Figure, Pose, Dt);
		else if (Ride.Step == FAusterityRide::EStep::Seated) Ride.Drive(*this, *Figure);
		return;
	}
	Dizzy = FMath::Max(0.f, Dizzy - Dt);
	Fear = FMath::Max(0.f, Fear - Dt);
	Grudge = FMath::Max(0.f, Grudge - Dt);
	Aiming = FMath::Max(0.f, Aiming - Dt);
	if (HoldLeft > 0 && ((HoldLeft -= Dt) <= 0 || IsDown())) { HoldLeft = 0; Hold(IsDown() ? FName() : Carries, 0); }
	if (Down >= 0)
	{
		Down += Dt;
		if (Down > DownTime && !bStays)
		{
			Down = -1;
			Life = FMath::Max(Life, 45.f);
			Dizzy = 1.5f;
			Capsule->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			FAusterityPlay How;
			How.In = 0.25f;
			How.Rate = 1.2f;
			Figure->Play(TEXT("get_up"), How);
			if (Attacker.IsValid()) Alarm(Attacker->GetActorLocation(), 1);
		}
	}
	else if (Life < 100 && Grudge < 240) Life = FMath::Min(100.f, Life + 4 * Dt);
	if (Stay > 0 && (Stay -= Dt) <= 0 && Duty != EAusterityDuty::Stand) SetDuty(EAusterityDuty::Stroll, Facing);

	// Somebody who was hit keeps the player at arm's length afterwards.
	if (Grudge > 0 && Fear <= 0 && !bOfficer && !bSparring && !IsDown() && !Errand)
		if (const AActor* By = Attacker.Get(); By && FVector::DistSquared2D(By->GetActorLocation(), GetActorLocation()) < FMath::Square(bHero ? 170.0 : 480.0))
		{
			if (bHero) Avoid += (GetActorLocation() - By->GetActorLocation()).GetSafeNormal2D() * 1.1;
			else Alarm(By->GetActorLocation(), 1);
			Figure->SetFace(TEXT("angry"), 1);
		}

	Travel(Want(Dt), Dt);
	Settle(Dt);
	if (!IsDown())
	{
		Attention(Dt);
		Fidget(Dt);
	}
	FAusterityMotion& Motion = Figure->Motion;
	Motion.Velocity = IsDown() ? FVector::ZeroVector : (Velocity + Avoid) * 100;
	Motion.bAirborne = false;
	Motion.Aim = FMath::FInterpTo(Motion.Aim, Aiming > 0 ? 1.f : 0.f, Dt, 9);
	const bool bBrawl = (bOfficer || bSparring) && IsHostile() && Aiming <= 0;
	float Near = 0;
	if (bBrawl)
		if (const APlayerController* Player = GetWorld()->GetFirstPlayerController(); Player && Player->GetPawn())
			Near = FVector::DistSquared2D(Player->GetPawn()->GetActorLocation(), GetActorLocation()) < 420 * 420 ? 1 : 0;
	Motion.Fight = FMath::FInterpTo(Motion.Fight, Near, Dt, 7);
}
