// Fists, guard, dodge, the three emitters, the spanner, the signal pistol, and being hurt.
#include "AusterityPlayer.h"

#include "AusterityBody.h"
#include "AusterityControls.h"
#include "AusterityEvents.h"
#include "AusterityPerson.h"
#include "AusterityShots.h"
#include "AusterityState.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"

namespace
{
	bool IsDevice(EAusterityWeapon W) { return W != EAusterityWeapon::Fists && W != EAusterityWeapon::Spanner; }

	bool IsHostile(const AActor* Actor)
	{
		if (const AAusterityPerson* Person = Cast<AAusterityPerson>(Actor)) return Person->IsHostile();
		const IAusterityPerson* Other = Cast<IAusterityPerson>(Actor);
		const FName Id = Other ? Other->PersonId() : NAME_None;
		return Id == TEXT("militia") || Id == TEXT("militian") || Id == TEXT("inspector");
	}

	bool IsFriend(const AActor* Actor)
	{
		static const TSet<FName> Friends = {TEXT("mara"), TEXT("alex"), TEXT("nicu"), TEXT("anica"), TEXT("mama")};
		const IAusterityPerson* Other = Cast<IAusterityPerson>(Actor);
		return Other && Friends.Contains(Other->PersonId());
	}
}

void AAusterityPlayer::Send(const TCHAR* Id, float Strength, const FVector& At, AActor* Target)
{
	UAusterityEvents::Send(this, TEXT("action"), Id, Strength, At.IsZero() ? GetActorLocation() + FVector(0, 0, 30) : At, this, Target);
}

void AAusterityPlayer::Draw(EAusterityWeapon Next)
{
	if (Next == Held || !IsFree() || Load.IsValid() || Fight.Punch > 0) return;
	Held = Next;
	if (IsDevice(Next)) Pocket = Next;
	else bAim = false;
	Reload = 0;
	NextShot = Clock + 0.28f;
	FAusterityPlay How;
	How.Part = EAusterityPart::RightArm;
	// Only the dip to the pocket. The rest of the move would hold the arm down while he already aims.
	How.Rate = 2.6f;
	How.In = 0.08f;
	How.Out = 0.14f;
	How.End = 0.9f;
	Figure->Play(TEXT("put_down"), How);
	Send(Next == EAusterityWeapon::Spanner ? TEXT("ironDraw") : Next == EAusterityWeapon::Signal ? TEXT("flareDraw") : TEXT("switch"), 0.7f);
	ShowHeld();
}

void AAusterityPlayer::Equip(FName Weapon, int32 Flares)
{
	static const FName Names[] = {TEXT("fists"), TEXT("pulse"), TEXT("scatter"), TEXT("arc"), TEXT("spanner"), TEXT("signal")};
	for (int32 I = 0; I < UE_ARRAY_COUNT(Names); ++I)
	{
		if (Names[I] != Weapon) continue;
		if (EAusterityWeapon(I) == EAusterityWeapon::Signal) Charge[I] = FMath::Clamp(Flares, 0, AusterityDevice(EAusterityWeapon::Signal).Cells);
		Draw(EAusterityWeapon(I));
	}
}

void AAusterityPlayer::ShowHeld()
{
	static const TCHAR* const Names[6] = {nullptr, TEXT("SM_CuffPulse"), TEXT("SM_CuffScatter"), TEXT("SM_CuffArc"), TEXT("SM_Spanner"), TEXT("SM_Signal")};
	const TCHAR* Name = Names[int32(Held)];
	UStaticMesh* Mesh = Name ? LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/People/Meshes/%s.%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
	InHand->SetStaticMesh(Mesh);
	InHand->SetVisibility(Mesh != nullptr && !bBodyHidden);
}

void AAusterityPlayer::Aim(bool bDown)
{
	if (bDown && !IsDevice(Held) && !bHandsFull) Draw(Pocket);
	bAim = bDown && (IsDevice(Held) || bHandsFull);
}

void AAusterityPlayer::Strike(bool bHeavy)
{
	if (!IsFree() || Stun > 0 || Load.IsValid() || bHandsFull || GetCharacterMovement()->IsFalling()) return;
	if (IsDevice(Held) && !bHeavy) return;
	Errand.Reset();
	bAim = false;
	Fight.Press(bHeavy, Held == EAusterityWeapon::Spanner, Clock);
}

AActor* AAusterityPlayer::PickFoe(float Range, const FVector& Way, float Cone) const
{
	AActor* Best = nullptr;
	float BestScore = BIG_NUMBER;
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		const IAusterityPerson* Other = Cast<IAusterityPerson>(*It);
		if (!Other || *It == this || Other->IsDown() || It->IsHidden()) continue;
		const FVector To = It->GetActorLocation() - GetActorLocation();
		const float Gap = To.Size2D() / 100;
		if (Gap > Range || FMath::Abs(To.Z) > 130) continue;
		const float Angle = FMath::Acos(FMath::Clamp(float(To.GetSafeNormal2D() | Way), -1.f, 1.f));
		const bool bHostile = IsHostile(*It);
		// Nobody hits a passer-by by accident.
		if (!bHostile && Angle > (IsFriend(*It) ? 0.4f : 1.05f)) continue;
		if (Angle > Cone) continue;
		const float Score = Gap + Angle * 0.72f - (bHostile ? 3 : 0) - (*It == Foe.Get() ? 0.4f : 0);
		if (Score < BestScore)
		{
			BestScore = Score;
			Best = *It;
		}
	}
	return Best;
}

void AAusterityPlayer::Begin()
{
	const FVector Way = Wish().IsNearlyZero() ? (bFirstPerson && Controller ? FRotator(0, Controller->GetControlRotation().Yaw, 0).Vector() : GetActorForwardVector()) : Wish().GetSafeNormal();
	Foe = PickFoe(Fight.Seek(), Way, PI);
	static const TCHAR* const Fists[4] = {TEXT("jab"), TEXT("jab"), TEXT("cross"), TEXT("kick")};
	static const TCHAR* const Iron[4] = {TEXT("iron_1"), TEXT("iron_1"), TEXT("iron_2"), TEXT("iron_3")};
	const FName Move = Fight.bIron ? (Fight.bHeavy ? TEXT("iron_heavy") : Iron[Fight.Combo]) : Fight.bHeavy ? TEXT("overhand") : Fists[Fight.Combo];
	const FAusterityMove* Baked = FAusterityMoves::Get().Find(Move, false);
	FAusterityPlay How;
	How.Rate = Baked ? Baked->Duration / Fight.SwingTime : 1;
	How.In = 0.05f;
	How.Out = 0.14f;
	Figure->Play(Move, How);
	Figure->SetFace(TEXT("effort"), Fight.SwingTime);
	Send(Fight.bIron ? TEXT("ironSwing") : TEXT("swing"), Fight.IsPowerful() ? 1 : 0.6f);
}

void AAusterityPlayer::Contact()
{
	TArray<AActor*, TInlineAllocator<3>> Hit;
	if (AActor* Target = Foe.Get())
	{
		const FVector To = Target->GetActorLocation() - GetActorLocation();
		if (To.Size2D() / 100 <= Fight.Reach() && (To.GetSafeNormal2D() | GetActorForwardVector()) > 0.35) Hit.Add(Target);
	}
	// A heavy swing of the spanner goes through everybody in front.
	if (Fight.bIron && Fight.bHeavy)
		for (TActorIterator<APawn> It(GetWorld()); It && Hit.Num() < 3; ++It)
		{
			if (Hit.Contains(*It) || *It == this || !Cast<IAusterityPerson>(*It) || !IsHostile(*It)) continue;
			const FVector To = It->GetActorLocation() - GetActorLocation();
			if (To.Size2D() / 100 <= Fight.Reach() && FMath::Acos(FMath::Clamp(float(To.GetSafeNormal2D() | GetActorForwardVector()), -1.f, 1.f)) < 1.06f) Hit.Add(*It);
		}
	for (int32 I = 0; I < Hit.Num(); ++I)
	{
		const FVector Way = (Hit[I]->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
		const float Damage = I ? 53 : Fight.Damage(), Force = Fight.Force() * (I ? 0.67f : 1);
		if (AAusterityPerson* Somebody = Cast<AAusterityPerson>(Hit[I])) Somebody->Struck(Damage, Way * Force, Fight.IsPowerful(), this);
		else if (IAusterityPerson* Other = Cast<IAusterityPerson>(Hit[I])) Other->Hurt(Damage, Way, this);
		Fight.Landed(Clock);
		++Blows;
		const FVector Where = Hit[I]->GetActorLocation() + FVector(0, 0, 48) - Way * 14;
		Send(Fight.bIron ? TEXT("ironHit") : Fight.IsPowerful() ? TEXT("heavy") : TEXT("punch"), Fight.IsPowerful() ? 1 : 0.75f, Where, Hit[I]);
		Shake = FMath::Max(Shake, Fight.IsPowerful() ? 0.55f : 0.34f);
	}
	if (Hit.Num())
	{
		if (Fight.Combo == 3 && !Fight.bHeavy) UAusterityEvents::Send(this, TEXT("feat"), TEXT("combo"));
		return;
	}

	// Bodywork answers too.
	FHitResult Wall;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(AusterityFist), false, this);
	const FVector From = GetActorLocation() + FVector(0, 0, 34);
	if (!GetWorld()->SweepSingleByChannel(Wall, From, From + GetActorForwardVector() * Fight.Reach() * 78, FQuat::Identity, ECC_GameTraceChannel3, FCollisionShape::MakeSphere(16), Query)) return;
	if (IAusterityVehicle* Car = Cast<IAusterityVehicle>(Wall.GetActor()))
	{
		Car->ApplyImpact(Wall.ImpactPoint, GetActorForwardVector() * Fight.Damage() * 40, Fight.Damage() / 200);
		Fight.Landed(Clock);
	}
	Send(Fight.bIron ? TEXT("ironHit") : TEXT("punch"), 0.5f, Wall.ImpactPoint);
	Shake = FMath::Max(Shake, 0.3f);
}

void AAusterityPlayer::Dodge()
{
	if (!IsFree() || Stun > 0 || bHandsFull || GetCharacterMovement()->IsFalling() || !Fight.TryDodge(Clock)) return;
	const FVector Forward = GetActorForwardVector();
	DodgeWay = Wish().IsNearlyZero() ? -Forward : Wish().GetSafeNormal();
	const float Ahead = DodgeWay | Forward, Right = DodgeWay | GetActorRightVector();
	FName Move = TEXT("dodge_back");
	float Length = 0.5f;
	if (FMath::Abs(Right) > FMath::Abs(Ahead))
	{
		Move = Right > 0 ? TEXT("dodge_right") : TEXT("dodge_left");
		Length = 0.9f;
	}
	else if (Ahead > 0)
	{
		// Forward is a low slip past the shoulder.
		Move = TEXT("dodge_left");
		Length = 0.9f;
	}
	FAusterityPlay How;
	How.Rate = Length / (FAusterityFight::DodgeTime * 1.12f);
	How.In = 0.04f;
	How.Out = 0.12f;
	Figure->Play(Move, How);
	Send(TEXT("dodge"), 0.8f);
}

FVector AAusterityPlayer::Muzzle() const
{
	const FVector Way = Controller ? Controller->GetControlRotation().Vector() : GetActorForwardVector();
	return Figure->Joint(TEXT("RightHand")) + Way * 19;
}

void AAusterityPlayer::Reloading()
{
	if (!IsDevice(Held) || Reload > 0 || !IsFree()) return;
	const FAusterityDevice& Device = AusterityDevice(Held);
	if (Charge[int32(Held)] >= Device.Cells) return;
	Reload = Device.Recharge;
	FAusterityPlay How;
	How.Part = EAusterityPart::Upper;
	How.Rate = 2.2f / Device.Recharge;
	Figure->Play(TEXT("iron_idle"), How);
	Send(Held == EAusterityWeapon::Signal ? TEXT("flareLoad") : TEXT("charge"), 0.7f);
}

void AAusterityPlayer::Fire()
{
	const int32 Slot = int32(Held);
	const FAusterityDevice& Device = AusterityDevice(Held);
	if (Reload > 0) return;
	if (Charge[Slot] <= 0)
	{
		Send(TEXT("empty"), 0.6f);
		NextShot = Clock + 0.3f;
		Reloading();
		return;
	}
	--Charge[Slot];
	NextShot = Clock + Device.Delay;
	const FRotator View = Controller ? Controller->GetControlRotation() : GetActorRotation();
	FVector Eye = GetActorLocation() + FVector(0, 0, 60);
	if (const APlayerController* Player = Cast<APlayerController>(Controller); Player && Player->PlayerCameraManager) Eye = Player->PlayerCameraManager->GetCameraLocation();
	const FVector From = Muzzle();
	const float Range = Device.Range * 100;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(AusterityShot), false, this);

	// What the crosshair is on, from the shooter's own depth onwards.
	FVector Way = View.Vector();
	const FVector Start = Eye + Way * FMath::Max(0.0, (GetActorLocation() - Eye) | Way);
	FHitResult Hit;
	FVector Target = GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + Way * Range, ECC_GameTraceChannel3, Query) ? Hit.ImpactPoint : Start + Way * Range;
	// A stick gets the original's generous help. A mouse gets a little.
	const UAusterityControls* Controls = UAusterityControls::Get(this);
	const bool bPad = Controls && Controls->IsPad();
	float Best = BIG_NUMBER;
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		const IAusterityPerson* Other = Cast<IAusterityPerson>(*It);
		if (!Other || *It == this || Other->IsDown() || !IsHostile(*It)) continue;
		const FVector Chest = It->GetActorLocation() + FVector(0, 0, 25);
		const float Along = ((Chest - Start) | Way) / 100, Off = FMath::PointDistToLine(Chest, Way, Start) / 100;
		if (Along < 0.5f || Along > Device.Range || Off > (bPad ? 0.86f + 0.078f * Along : 0.3f + 0.012f * Along) || Off >= Best) continue;
		if (GetWorld()->LineTraceSingleByChannel(Hit, From, Chest, ECC_GameTraceChannel3, Query) && Hit.GetActor() != *It) continue;
		Best = Off;
		Target = Chest;
	}
	Way = (Target - From).GetSafeNormal();
	Recoil = Held == EAusterityWeapon::Scatter ? 2.6f : 1.1f;
	Shake = FMath::Max(Shake, Held == EAusterityWeapon::Scatter ? 0.5f : 0.22f);
	Flash->SetWorldLocation(From);
	Flash->SetLightColor(Device.Colour);
	Flash->SetIntensity(6000);
	FAusterityPlay Kick;
	Kick.Part = EAusterityPart::RightArm;
	Kick.Rate = 1.5f;
	Kick.In = 0.02f;
	Figure->Play(TEXT("fire"), Kick);

	bool bTold = false;
	const auto Land = [&](const FHitResult& At, const FVector& Along, float Damage, float Force, float Dizzy) {
		AActor* Struck = At.GetActor();
		if (!bTold && Cast<IAusterityPerson>(Struck))
		{
			bTold = true;
			UAusterityEvents::Send(this, TEXT("feat"), Held == EAusterityWeapon::Scatter ? TEXT("scatter") : Held == EAusterityWeapon::Arc ? TEXT("arc") : TEXT("pulse"));
		}
		if (AAusterityPerson* Somebody = Cast<AAusterityPerson>(Struck))
		{
			Somebody->Struck(Damage, Along.GetSafeNormal2D() * Force, Force > 5, this);
			if (Dizzy > 0) Somebody->Daze(Dizzy);
			++Blows;
		}
		else if (IAusterityPerson* Other = Cast<IAusterityPerson>(Struck))
		{
			Other->Hurt(Damage, Along, this);
			++Blows;
		}
		else if (IAusterityVehicle* Car = Cast<IAusterityVehicle>(Struck)) Car->ApplyImpact(At.ImpactPoint, Along * Damage * 90, Damage / 200);
	};

	if (Held == EAusterityWeapon::Signal)
	{
		Send(TEXT("flareFire"), 1, From);
		AAusterityFlare::Fire(GetWorld(), From, Way, this);
		// A red star over the block does not go unnoticed.
		FHitResult Roof;
		UAusterityState* State = UAusterityState::Get(this);
		if (State && State->Stars() == 0 && !GetWorld()->LineTraceSingleByChannel(Roof, From, From + FVector(0, 0, 3000), ECC_Visibility, Query)) State->AddHeat(1);
		return;
	}
	if (Held == EAusterityWeapon::Scatter)
	{
		Send(TEXT("scatter"), 1, From);
		for (int32 Pellet = -2; Pellet <= 2; ++Pellet)
		{
			const FVector Fan = Way.RotateAngleAxis(FMath::RadiansToDegrees(0.066f) * Pellet, FVector::UpVector).RotateAngleAxis((Pellet & 1) * 1.6f, GetActorRightVector());
			const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, From, From + Fan * Range, ECC_GameTraceChannel3, Query);
			AAusterityBeam::Draw(GetWorld(), From, bHit ? Hit.ImpactPoint : From + Fan * Range, Device.Colour, 1.4f, 0.13f);
			if (bHit) Land(Hit, Fan, Pellet ? 64 / 2.f : 49, Pellet ? 6.7f : 7.5f, 0);
		}
		return;
	}
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, From, From + Way * Range, ECC_GameTraceChannel3, Query);
	const FVector End = bHit ? Hit.ImpactPoint : From + Way * Range;
	if (Held == EAusterityWeapon::Pulse)
	{
		Send(TEXT("pulse"), 1, From);
		AAusterityBeam::Draw(GetWorld(), From, End, Device.Colour, 2.1f, 0.16f);
		if (bHit) Land(Hit, Way, Device.Strength, 3.4f, 0);
		return;
	}
	Send(TEXT("arc"), 1, From);
	AAusterityBeam::Draw(GetWorld(), From, End, Device.Colour, 1.7f, 0.26f, true);
	if (!bHit) return;
	Land(Hit, Way, Device.Strength, 1.2f, 1.28f);
	// It jumps to two more people or cars close by.
	TArray<AActor*> Chain = {Hit.GetActor()};
	FVector Last = End;
	for (int32 Hop = 0; Hop < 2 && Cast<APawn>(Chain.Last()); ++Hop)
	{
		AActor* Next = nullptr;
		float Near = 850;
		for (TActorIterator<APawn> It(GetWorld()); It; ++It)
		{
			if (*It == this || Chain.Contains(*It) || IsFriend(*It) || (!IsHostile(*It) && !Cast<IAusterityVehicle>(*It))) continue;
			const float Gap = FVector::Dist(It->GetActorLocation(), Last);
			if (Gap < Near)
			{
				Near = Gap;
				Next = *It;
			}
		}
		if (!Next) break;
		const FVector To = Next->GetActorLocation() + FVector(0, 0, 20);
		AAusterityBeam::Draw(GetWorld(), Last, To, Device.Colour, 1.3f, 0.24f, true);
		Send(TEXT("shock"), 0.7f, To, Next);
		FHitResult Spark;
		Spark.HitObjectHandle = FActorInstanceHandle(Next);
		Spark.ImpactPoint = To;
		Land(Spark, (To - Last).GetSafeNormal(), Hop ? 34 : 40, 1.2f, 1.28f);
		Chain.Add(Next);
		Last = To;
	}
}

void AAusterityPlayer::Battle(float Dt)
{
	Stun = FMath::Max(0.f, Stun - Dt);
	Drive.Reset();
	Flash->SetIntensity(Flash->Intensity * FMath::Exp(-26 * Dt));
	if (DownFor >= 0)
	{
		DownFor += Dt;
		if (DownFor > 1.9f)
		{
			// Mara shouts, somebody helps him up, and it goes on.
			DownFor = -1;
			Life = 100;
			LastHurt = Clock;
			Stun = 1.1f;
			FAusterityPlay How;
			How.Rate = 1.9f;
			How.In = 0.2f;
			Figure->Play(TEXT("get_up"), How);
		}
		return;
	}
	if (Clock - LastHurt > 5) Life = FMath::Min(100.f, Life + 7.5f * Dt);

	const bool bAble = IsFree() && Stun <= 0 && !Load.IsValid() && !GetCharacterMovement()->IsFalling();
	Fight.Hold(bGuardDown && bAble, bAble && Fight.Punch <= 0, Clock);
	// Held down, one blow follows the other.
	if (bTrigger && bAble && !bGuardDown && !bHandsFull && !IsDevice(Held) && Fight.Punch <= 0 && Fight.Dodge <= 0) Fight.Press(false, Held == EAusterityWeapon::Spanner, Clock);
	const uint8 Events = Fight.Step(Dt, bAble, Clock);
	if (Events & FAusterityFight::Began) Begin();
	if (Events & FAusterityFight::Contact) Contact();

	if (Fight.Dodge > 0)
	{
		Drive = DodgeWay * FAusterityFight::DodgeSpeed * FMath::Pow(FMath::Sin(PI * Fight.Dodge), 0.62f);
	}
	else if (Fight.Punch > 0)
	{
		Drive = FVector::ZeroVector;
		if (const AActor* Target = Foe.Get())
		{
			const FVector To = Target->GetActorLocation() - GetActorLocation();
			Face(To.Rotation().Yaw, Dt, 24, 24);
			if (Fight.Punch < Fight.ContactAt())
			{
				// Close the distance before the blow lands.
				const float Left = FMath::Max(0.03f, (Fight.ContactAt() - Fight.Punch) * Fight.SwingTime);
				const float Gap = To.Size2D() / 100 - (Fight.bIron ? 1.28f : 1.01f);
				Drive = To.GetSafeNormal2D() * FMath::Clamp(Gap / Left, 0.f, Fight.bHeavy ? 7.3f : 8.2f);
			}
		}
		else if (Fight.Punch < 0.4f) Drive = GetActorForwardVector() * 1.3f;
	}

	// Devices.
	if (Reload > 0 && (Reload -= Dt) <= 0) Charge[int32(Held)] = AusterityDevice(Held).Cells;
	const bool bReady = bAble && IsDevice(Held) && Fight.Punch <= 0 && Fight.Dodge <= 0;
	const bool bWantsAim = bReady ? bAim || bTrigger : bAble && bHandsFull && bAim;
	AimBlend = FMath::Clamp(AimBlend + Dt * (bWantsAim ? 7.5f : -5.f), 0.f, 1.f);
	if (bReady && bTrigger && AimBlend > 0.62f && Clock > NextShot)
	{
		Fire();
		if (Held != EAusterityWeapon::Pulse) bTrigger = false;
	}
	if (Foe.IsValid())
	{
		const IAusterityPerson* Other = Cast<IAusterityPerson>(Foe.Get());
		if (!Other || Other->IsDown() || FVector::Dist2D(Foe->GetActorLocation(), GetActorLocation()) > 520) Foe = nullptr;
	}
}

void AAusterityPlayer::TakeCover()
{
	const bool bStill = Threat.IsValid() && Clock < ThreatUntil && IsFree() && Stun <= 0 && !bAim && !bTrigger && !bGuardDown && !bHandsFull && AimBlend < 0.1f && Fight.Punch <= 0 && Fight.Dodge <= 0
		&& !Load.IsValid() && !Errand && Wish().IsNearlyZero() && GetVelocity().Size2D() < 80 && !GetCharacterMovement()->IsFalling();
	if (!bStill)
	{
		bDucked = false;
		return;
	}
	if (Clock < NextCover) return;
	NextCover = Clock + 0.2f;
	const FVector Feet = GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	const FVector Way = (Threat->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(AusterityCover), false, this);
	Query.AddIgnoredActor(Threat.Get());
	const auto Blocked = [&](float Height) {
		const FVector From = Feet + FVector(0, 0, Height);
		return GetWorld()->LineTraceTestByChannel(From, From + Way * 130, ECC_Visibility, Query);
	};
	// A bonnet, a crate or a low wall. Behind anything taller he can stay on his feet.
	bDucked = Blocked(62) && !Blocked(145);
}

bool AAusterityPlayer::IsCoveredFrom(const AActor* From) const
{
	FCollisionQueryParams Query(SCENE_QUERY_STAT(AusterityCover), false, this);
	Query.AddIgnoredActor(From);
	const float Height = bDucked ? 62 : 115;
	const FVector Body = GetActorLocation() + FVector(0, 0, Height - GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	return GetWorld()->LineTraceTestByChannel(From->GetActorLocation() + FVector(0, 0, 52), Body, ECC_Visibility, Query);
}

void AAusterityPlayer::Hurt(float Damage, const FVector& Direction, AActor* From)
{
	const UAusterityState* State = UAusterityState::Get(this);
	if (IsDown() || Damage <= 0 || (State && State->bPlayerLocked) || Vaulting != EVault::None) return;
	const bool bClose = From && Cast<IAusterityPerson>(From) && FVector::Dist2D(From->GetActorLocation(), GetActorLocation()) < 240;
	if (!bClose && Cast<IAusterityPerson>(From) && Ride.Step == FAusterityRide::EStep::None && IsCoveredFrom(From)) return;
	if (bClose && Ride.Step == FAusterityRide::EStep::None)
	{
		const FVector To = (From->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
		const bool bFacing = FMath::Acos(FMath::Clamp(float(To | GetActorForwardVector()), -1.f, 1.f)) < 1.99f;
		FAusterityPlay How;
		How.In = 0.03f;
		AAusterityPerson* Attacker = Cast<AAusterityPerson>(From);
		switch (Fight.Defend(bFacing, Stun > 0, Clock))
		{
		case FAusterityFight::EDefence::Dodge:
			Foe = From;
			return;
		case FAusterityFight::EDefence::Parry:
			Foe = From;
			How.Rate = 1.2f;
			Figure->Play(TEXT("parry"), How);
			Send(Held == EAusterityWeapon::Spanner ? TEXT("ironGuard") : TEXT("parry"), 1, FVector::ZeroVector, From);
			UAusterityEvents::Send(this, TEXT("feat"), TEXT("parry"));
			Shake = FMath::Max(Shake, 0.4f);
			if (Attacker)
			{
				Attacker->Daze(FAusterityFight::ParryStun);
				Attacker->Shove(To * 1.54f);
			}
			return;
		case FAusterityFight::EDefence::Block:
			if (Clock < NextBlock) return;
			NextBlock = Clock + 0.24f;
			Life = FMath::Max(1.f, Life - FMath::CeilToFloat(Damage * FAusterityFight::BlockShare));
			LastHurt = Clock;
			Push += -To * 1.48f;
			Figure->Play(TEXT("guard_hit"), How);
			Send(Held == EAusterityWeapon::Spanner ? TEXT("ironGuard") : TEXT("block"), 0.8f, FVector::ZeroVector, From);
			return;
		default: break;
		}
	}
	if (Clock - LastHurt < 0.9f) return;
	LastHurt = Clock;
	Life = FMath::Max(0.f, Life - Damage);
	Shake = FMath::Max(Shake, FMath::Clamp(Damage / 40, 0.35f, 0.9f));
	Send(TEXT("hurt"), FMath::Clamp(Damage / 40, 0.3f, 1.f), FVector::ZeroVector, From);
	Figure->SetFace(TEXT("hurt"), 0.7f);
	if (Ride.Step != FAusterityRide::EStep::None)
	{
		// In a car the doors take most of it. Nobody falls out of the seat.
		Life = FMath::Max(1.f, Life);
		return;
	}
	Carry(nullptr);
	Fight.Interrupt();
	const FVector Way = Direction.GetSafeNormal2D();
	if (Life <= 0)
	{
		Fall(Way);
		return;
	}
	Stun = 0.22f;
	Push += Way * 2.4f;
	const float Ahead = Way | GetActorForwardVector(), Right = Way | GetActorRightVector();
	FAusterityPlay How;
	How.In = 0.03f;
	How.Rate = 1.7f;
	How.Part = GetVelocity().Size2D() > 200 ? EAusterityPart::Upper : EAusterityPart::Whole;
	Figure->Play(FMath::Abs(Right) > FMath::Abs(Ahead) ? (Right > 0 ? TEXT("hit_left") : TEXT("hit_right")) : Ahead < 0 ? TEXT("hit_front") : TEXT("hit_back"), How);
	if (From && Cast<IAusterityPerson>(From)) Foe = From;
}

void AAusterityPlayer::Bowled(const FVector& Velocity, AActor* By)
{
	if (IsDown() || Clock - LastHurt < 0.9f || Fight.IsEvading()) return;
	const float Hard = Velocity.Size2D();
	Hurt(Hard * 6.2f, Velocity.GetSafeNormal2D(), By);
	Push = Velocity.GetSafeNormal2D() * FMath::Min(8.f, Hard * 0.7f);
	UAusterityEvents::Send(this, TEXT("impact"), TEXT("person"), Hard, GetActorLocation(), By, this);
	if (!IsDown() && Hard > 5) Fall(Velocity.GetSafeNormal2D());
}

void AAusterityPlayer::Fall(const FVector& Direction)
{
	DownFor = 0;
	bAim = bGuardDown = bTrigger = false;
	Fight = FAusterityFight();
	Errand.Reset();
	Push = Direction * 2.2f;
	FAusterityPlay How;
	How.In = 0.06f;
	How.bHold = true;
	const bool bForward = (Direction | GetActorForwardVector()) > 0.2;
	Figure->Play(bForward ? TEXT("fall_forward") : TEXT("knockdown"), How);
	UAusterityEvents::Send(this, TEXT("impact"), TEXT("body"), 3, GetActorLocation() - FVector(0, 0, 80), this, this);
}
