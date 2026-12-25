// The bow and the spray. They stay in the mountains.
#include "AusterityAxes.h"
#include "AwayBear.h"
#include "AwayKit.h"
#include "AwayMountain.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	constexpr float Pace = 4700, Drop = 981, Longest = 2.2f, Between = 0.86f, DrawTime = 0.8f;
	/** A full draw stops a bear. From the hip it takes two. */
	constexpr float Full = 190, Hip = 112;
	constexpr float Jet = 0.42f, Linger = 1.5f, Squeeze = 0.62f, Refilling = 4.2f;
	constexpr int32 Can = 5;

	FVector Hand(const ACharacter& Body, FName Which)
	{
		TInlineComponentArray<USkeletalMeshComponent*> Figures(&Body);
		for (const USkeletalMeshComponent* Figure : Figures)
			if (Figure->DoesSocketExist(Which)) return Figure->GetSocketLocation(Which);
		return Body.GetActorLocation() + Body.GetActorForwardVector() * 40;
	}
}

void AAusterityMountain::Take(ETool Next)
{
	const ACharacter* Body = AwayKit::Walker(this);
	if (Next != ETool::None && (!bInside || !Body || Ride >= 0 || Race)) return;
	if (Next == Tool) return;
	Tool = Next;
	Pull = 0;
	UAusterityEvents::Send(this, TEXT("player.hands"), Tool == ETool::Bow ? TEXT("bow") : Tool == ETool::Spray ? TEXT("spray") : TEXT("own"), Tool != ETool::None);
	InHand->SetVisibility(Tool != ETool::None);
	Nocked->SetVisibility(false);
	if (Tool == ETool::None)
	{
		if (UAusterityState* State = UAusterityState::Get(this)) State->Hands = UAusterityState::FHands();
		return;
	}
	InHand->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, Tool == ETool::Bow ? TEXT("/Game/Away/Mountain/bow.bow") : TEXT("/Game/Away/Mountain/spray.spray")));
	AwayKit::Action(this, Tool == ETool::Bow ? TEXT("bowDraw") : TEXT("switch"), 0.6f, Body->GetActorLocation(), this);
}

void AAusterityMountain::Hunt(float Dt)
{
	const ACharacter* Body = AwayKit::Walker(this);
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (Tool != ETool::None && (!Body || !Player || Ride >= 0)) Take(ETool::None);
	if (Refill > 0 && (Refill -= Dt) <= 0) Cells = Can;
	if (Tool == ETool::None) return;
	const UAusterityState* Now = UAusterityState::Get(this);
	const bool bFree = Now && !Now->bPlayerLocked && !Now->HasPanel();
	const bool bAiming = bAim && bFree;
	const float Before = Pull;
	Pull = Tool == ETool::Bow && bAiming && Clock > NextArrow ? FMath::Min(1.f, Pull + Dt / DrawTime) : FMath::Max(0.f, Pull - Dt * 4);
	if (Before == 0 && Pull > 0) AwayKit::Action(this, TEXT("bowDraw"), 1, Body->GetActorLocation(), this);

	const FRotator View = Player->GetControlRotation();
	const FVector Fist = Hand(*Body, Tool == ETool::Bow ? TEXT("LeftHand") : TEXT("RightHand"));
	const FRotator Held = bAiming ? FRotator(View.Pitch, View.Yaw, 0) : FRotator(Tool == ETool::Bow ? -38 : 0, Body->GetActorRotation().Yaw, Tool == ETool::Bow ? 14 : 0);
	InHand->SetWorldLocationAndRotation(Fist, Held);
	if (Tool == ETool::Bow)
	{
		Nocked->SetVisibility(Clock > NextArrow);
		// The nock follows the string, half a metre back at full draw.
		Nocked->SetWorldLocationAndRotation(Fist + Held.Vector() * (18 - 52 * Pull), Held);
	}
	UAusterityState* State = UAusterityState::Get(this);
	State->Hands.Held = Tool == ETool::Bow ? TEXT("bow") : TEXT("spray");
	State->Hands.Cells = Tool == ETool::Bow ? 0 : Cells;
	State->Hands.Size = Tool == ETool::Bow ? 0 : Can;
	State->Hands.Recharge = Tool == ETool::Bow ? (Pull > 0 && Pull < 1 ? Pull : -1) : Refill > 0 ? 1 - Refill / Refilling : -1;
	State->Hands.bAiming = bAiming;
}

void AAusterityMountain::Release()
{
	const ACharacter* Body = AwayKit::Walker(this);
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	const IAusterityPerson* Self = Cast<IAusterityPerson>(Body);
	if (Tool == ETool::None || !Body || !Player || (Self && Self->IsDown())) return;
	FVector Eye;
	FRotator View;
	Player->GetPlayerViewPoint(Eye, View);
	if (Tool == ETool::Spray)
	{
		if (Clock < NextSpray || Refill > 0) return;
		NextSpray = Clock + Squeeze;
		if (--Cells <= 0) Refill = Refilling;
		FCloud& Cloud = Clouds.AddDefaulted_GetRef();
		Cloud.Yaw = Player->GetControlRotation().Yaw;
		Cloud.Pitch = FMath::ClampAngle(Player->GetControlRotation().Pitch, -30, 30);
		Cloud.Nozzle = AwayKit::Feet(*Body) + FRotator(0, Cloud.Yaw, 0).Vector() * 60 + FVector(0, 0, 134);
		UStaticMesh* Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		UMaterialInterface* Mist = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Away/Materials/M_AwayGlass.M_AwayGlass"));
		for (int32 I = 0; I < 7; I++)
		{
			UStaticMeshComponent* Puff = NewObject<UStaticMeshComponent>(this);
			Puff->SetupAttachment(RootComponent);
			Puff->SetMobility(EComponentMobility::Movable);
			Puff->SetStaticMesh(Ball);
			Puff->SetCollisionProfileName(TEXT("NoCollision"));
			Puff->SetCastShadow(false);
			Puff->RegisterComponent();
			if (Mist)
				if (UMaterialInstanceDynamic* Own = Puff->CreateDynamicMaterialInstance(0, Mist))
				{
					Own->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.62f, 0.3f, 0.12f));
					Own->SetScalarParameterValue(TEXT("Rough"), 1);
					Own->SetScalarParameterValue(TEXT("Shine"), 0);
				}
			Loose.Add(Puff);
			Cloud.Puffs.Add(Puff);
		}
		AwayKit::Action(this, TEXT("spray"), 1, Cloud.Nozzle, this);
		return;
	}
	if (Clock < NextArrow) return;
	const bool bFull = Pull > 0.95f;
	const FVector From = AwayKit::Feet(*Body) + FVector(0, 0, 147);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(AwayBow), true, Body);
	Query.AddIgnoredActor(this);
	const FVector End = Eye + View.Vector() * Pace * Longest;
	FHitResult Hit;
	const bool bAt = GetWorld()->LineTraceSingleByChannel(Hit, Eye + View.Vector() * 60, End, ECC_Visibility, Query);
	const FVector To = (bAt ? Hit.ImpactPoint : End) - From;
	const float Time = FMath::Clamp(To.Size() / Pace, 1 / 60.f, Longest);
	FArrow& Arrow = Arrows.AddDefaulted_GetRef();
	Arrow.Damage = bFull ? Full : Hip;
	// A sighted shot allows for the drop. From the hip into the air the height is up to him.
	Arrow.Velocity = To / Time + FVector(0, 0, bAt || bAim ? 0.5f * Drop * Time : 0);
	Arrow.Shaft = AwayKit::Mesh(*this, RootComponent, TEXT("/Game/Away/Mountain/arrow.arrow"));
	Loose.Add(Arrow.Shaft);
	Arrow.Shaft->SetWorldLocationAndRotation(From + Arrow.Velocity.GetSafeNormal() * 50, Arrow.Velocity.Rotation());
	Pull = 0;
	NextArrow = Clock + Between;
	AwayKit::Action(this, TEXT("bowShot"), bFull ? 1 : 0.7f, From, this);
}

void AAusterityMountain::Fly(float Dt)
{
	for (int32 I = Arrows.Num() - 1; I >= 0; I--)
	{
		FArrow& Arrow = Arrows[I];
		Arrow.Age += Dt;
		if (Arrow.Age > (Arrow.bStuck ? 25 : 5) || !Arrow.Shaft)
		{
			if (Arrow.Shaft)
			{
				Loose.Remove(Arrow.Shaft);
				Arrow.Shaft->DestroyComponent();
			}
			Arrows.RemoveAt(I);
			continue;
		}
		if (Arrow.bStuck) continue;
		const FVector From = Arrow.Shaft->GetComponentLocation(), Step = Arrow.Velocity * Dt - FVector(0, 0, 0.5f * Drop * Dt * Dt);
		Arrow.Velocity.Z -= Drop * Dt;
		FCollisionQueryParams Query(SCENE_QUERY_STAT(AwayArrow), true, this);
		if (const APlayerController* Player = GetWorld()->GetFirstPlayerController()) Query.AddIgnoredActor(Player->GetPawn());
		FCollisionObjectQueryParams Kinds;
		for (const ECollisionChannel Kind : { ECC_WorldStatic, ECC_WorldDynamic, ECC_Pawn, ECC_Vehicle, ECC_PhysicsBody }) Kinds.AddObjectTypesToQuery(Kind);
		FHitResult Hit;
		if (!GetWorld()->SweepSingleByObjectType(Hit, From, From + Step, FQuat::Identity, Kinds, FCollisionShape::MakeSphere(4), Query))
		{
			Arrow.Shaft->SetWorldLocationAndRotation(From + Step, Arrow.Velocity.Rotation());
			continue;
		}
		Arrow.bStuck = true;
		Arrow.Age = 0;
		Arrow.Shaft->SetWorldLocationAndRotation(Hit.ImpactPoint + Arrow.Velocity.GetSafeNormal() * 14, Arrow.Velocity.Rotation());
		AwayKit::Action(this, TEXT("arrowHit"), 1, Hit.ImpactPoint, this);
		AActor* Struck = Hit.GetActor();
		if (IAusterityPerson* Somebody = Cast<IAusterityPerson>(Struck)) Somebody->Hurt(Arrow.Damage, Arrow.Velocity, AwayKit::Traveller(this));
		if (const AAusterityBear* Bear = Cast<AAusterityBear>(Struck)) Arrow.Shaft->AttachToComponent(Bear->Hide, FAttachmentTransformRules::KeepWorldTransform);
		else if (Struck && Struck->GetRootComponent() && Struck->GetRootComponent()->Mobility == EComponentMobility::Movable) Arrow.Shaft->AttachToComponent(Struck->GetRootComponent(), FAttachmentTransformRules::KeepWorldTransform);
	}
}

void AAusterityMountain::Mist(float Dt)
{
	for (int32 I = Clouds.Num() - 1; I >= 0; I--)
	{
		FCloud& Cloud = Clouds[I];
		Cloud.Age += Dt;
		if (Cloud.Age > Jet + Linger)
		{
			for (UStaticMeshComponent* Puff : Cloud.Puffs)
			{
				Loose.Remove(Puff);
				Puff->DestroyComponent();
			}
			Clouds.RemoveAt(I);
			continue;
		}
		const FVector Way = FRotator(Cloud.Pitch, Cloud.Yaw, 0).Vector();
		const float Out = 1 - FMath::Square(1 - FMath::Min(1.f, Cloud.Age / Jet));
		for (int32 P = 0; P < Cloud.Puffs.Num(); P++)
		{
			const float Far = (0.12f + 0.88f * P / (Cloud.Puffs.Num() - 1)) * Out * float(Away::Spray::Reach) * 100;
			const float Size = (18 + Far * 0.46f) * (1 + 0.35f * Cloud.Age);
			Cloud.Puffs[P]->SetWorldLocation(Cloud.Nozzle + Way * Far + FVector(0, 0, 8 * FMath::Sin(P * 2.4f) - 14 * Cloud.Age));
			Cloud.Puffs[P]->SetWorldScale3D(FVector(Size / 50));
			if (UMaterialInstanceDynamic* Own = Cast<UMaterialInstanceDynamic>(Cloud.Puffs[P]->GetMaterial(0))) Own->SetScalarParameterValue(TEXT("Opacity"), 0.2f * FMath::Clamp((Jet + Linger - Cloud.Age) / Linger, 0.f, 1.f));
		}
		for (int32 B = 0; B < Bears.Num(); B++)
		{
			AAusterityBear* Bear = Bears[B];
			if (!Bear || !Pack.Bears[B].awake || Bear->IsDown() || Cloud.Blinded.Contains(Bear)) continue;
			if (FMath::Abs(Bear->GetActorLocation().Z - Cloud.Nozzle.Z) > 330) continue;
			if (!Away::Spray::Catches(Ref(Cloud.Nozzle), AusterityAxes::YawToRef(Cloud.Yaw), Cloud.Age, Ref(Bear->GetActorLocation()))) continue;
			Cloud.Blinded.Add(Bear);
			Bear->Stun(float(Away::Spray::StunTime));
			AwayKit::Action(this, TEXT("bearHurt"), 0.8f, Bear->GetActorLocation(), Bear);
		}
	}
}
