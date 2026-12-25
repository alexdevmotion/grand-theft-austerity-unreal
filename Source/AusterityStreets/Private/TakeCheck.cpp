#include "TakeCheck.h"

#include "AusterityLog.h"
#include "AusterityState.h"
#include "Camera/CameraActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Figure.h"
#include "GameFramework/PlayerController.h"
#include "Patrols.h"
#include "Streets.h"

using namespace Streets;

APawn* FTakeCheck::Find(FStreets& Streets) const
{
	const Vec& Here = Streets.Traffic.focus;
	APawn* Best = nullptr;
	double Nearest = 60;
	const auto Consider = [&](APawn* Pawn, double Speed) {
		const double Range = Pawn ? dist(StreetUnits::From(Pawn->GetActorLocation()), Here) : 1e9;
		if (Range < Nearest && FMath::Abs(Speed) < 6) Nearest = Range, Best = Pawn;
	};
	if (Kinds[At] == TEXT("car"))
	{
		for (const auto& Entry : Streets.Bodies)
			if (!Streets.Traffic.agents[Entry.Key].patrol) Consider(Entry.Value.Car.Actor.Get(), Streets.Traffic.agents[Entry.Key].bodySpeed);
	}
	else
	{
		const Unit Wanted = Kinds[At] == TEXT("van") ? Unit::Van : Unit::Cruiser;
		for (int32 I = 0; I < Militia::Count; ++I)
			if (Streets.Patrols->Force.units[I].kind == Wanted && Streets.Patrols->Force.units[I].out()) Consider(Streets.Patrols->CarOf(I), Streets.Patrols->Force.units[I].speed);
	}
	return Best;
}

void FTakeCheck::End(FStreets& Streets, bool bGood, const TCHAR* How)
{
	const UAusterityState* State = UAusterityState::Get(Streets.World);
	const IAusterityVehicle* Vehicle = Cast<IAusterityVehicle>(Car.Get());
	Good += bGood;
	UE_LOG(LogAusterity, Display, TEXT("StreetsCheck: take %s: %s after %.1f s, style %d, %d stars, %d drivers on the run, driver pulled out %s"), *Kinds[At], How, Time - Since,
		Vehicle ? Vehicle->VehicleStatus().Style : -1, State ? State->Stars() : -1, Streets.Patrols->RunnerCount(), bPulled ? TEXT("by hand") : TEXT("unseen"));
	if (!bGood && Vehicle)
	{
		// Who stands in the way of the door.
		FString Crowd;
		for (TActorIterator<APawn> It(Streets.World); It; ++It)
		{
			const double Range = FVector::Dist2D(It->GetActorLocation(), Vehicle->DoorStand(-1).GetLocation());
			if (*It != Hero.Get() && Range < 450) Crowd += FString::Printf(TEXT(" %s %.1f m%s"), *It->GetName(), Range / 100, It->GetActorEnableCollision() ? TEXT("") : TEXT(" (no collision)"));
		}
		UE_LOG(LogAusterity, Display, TEXT("StreetsCheck: %.1f m/s, around the door:%s"), Car->GetVelocity().Size() / 100, *Crowd);
	}
	Next(EStep::Done);
}

bool FTakeCheck::Tick(FStreets& Streets, double Dt, ACameraActor* Camera)
{
	Time += Dt;
	UWorld* World = Streets.World;
	APlayerController* Player = World->GetFirstPlayerController();
	UAusterityState* State = UAusterityState::Get(World);
	if (!Player || !State || !Streets.Patrols || At >= Kinds.Num()) return At >= Kinds.Num();
	AActor* Seen = Car.IsValid() ? Cast<AActor>(Car.Get()) : Hero.Get();
	if (Camera && Seen)
	{
		const FVector Middle = Seen->GetActorLocation(), Side = Seen->GetActorRightVector().GetSafeNormal2D(), Nose = Seen->GetActorForwardVector().GetSafeNormal2D();
		Camera->SetActorLocationAndRotation(Middle - Side * 520 + Nose * 300 + FVector(0, 0, 230), (Side * 520 - Nose * 300 - FVector(0, 0, 160)).Rotation());
	}
	switch (Step)
	{
	case EStep::Begin:
	{
		if (Time < 3) return false;
		if (!Hero.IsValid())
		{
			const Vec Start = local({ StreetMap::fromRef(-290, 0, 180), 0 }, 0, 0);
			Hero = Cast<AAusterityStreetFigure>(World->SpawnActor<AAusterityStreetFigure>(StreetUnits::To(Start) + FVector(0, 0, 90), FRotator::ZeroRotator));
			Hero->Person = TEXT("ilie");
		}
		Player->Possess(Hero.Get());
		State->PlayerOnFoot = Hero.Get();
		State->PlayerVehicle.Reset();
		State->SetHeat(0);
		if (Kinds[At] != TEXT("car"))
		{
			// A patrol parked across the street with its crew in it.
			const Vec Here = StreetUnits::From(Hero->GetActorLocation());
			double S = 0;
			const int Link = Streets.Map.nearest(Here, 0, 40, &S);
			const Pose Post = Link >= 0 ? Streets.Map.links[Link].curve.sample(S + 14) : Pose{ Here + Vec{ 14, 0, 0 }, 0 };
			Streets.Traffic.clearRoad(Post.at, 12);
			Streets.Patrols->Force.watch(Post, Kinds[At] == TEXT("van") ? Militia::FirstVan : Militia::FirstCruiser);
		}
		bPulled = false;
		Car.Reset();
		Next(EStep::Look);
		break;
	}
	case EStep::Look:
	{
		if (Time - Since > 90) End(Streets, false, TEXT("nothing to take"));
		if (Time - Since < 2) break;
		APawn* Target = Find(Streets);
		IAusterityVehicle* Vehicle = Cast<IAusterityVehicle>(Target);
		if (!Vehicle) break;
		// Two steps from the door, and the driver in the seat before the hand is on the handle.
		const FTransform Door = Vehicle->DoorStand(-1);
		const FVector Feet = Door.GetLocation() - Target->GetActorRightVector().GetSafeNormal2D() * 90;
		Hero->Stand(FVector(Feet.X, Feet.Y, StreetPeople::Ground(World, Feet, Target)), Door.Rotator().Yaw, FVector::ZeroVector);
		if (++Moved < 12) break;
		Moved = 0;
		if (!Vehicle->BeginBoarding(Hero.Get(), 0)) break;
		Hero->Board(Target);
		Car = Target;
		Next(EStep::Board);
		break;
	}
	case EStep::Board:
	{
		const IAusterityVehicle* Vehicle = Cast<IAusterityVehicle>(Car.Get());
		FAusterityBoardingPose Pose;
		if (!Vehicle) End(Streets, false, TEXT("the car went away"));
		else if (Vehicle->VehicleStatus().Driver == EAusterityDriver::Player) Next(EStep::Drive);
		else if (Time - Since > 14 || !Vehicle->BoardingPose(Hero.Get(), Pose)) End(Streets, false, TEXT("gave up"));
		else if (Pose.Haul > 0.45f && !bPulled) bPulled = true, Picture(FString::Printf(TEXT("take-%s-pull"), *Kinds[At]));
		break;
	}
	case EStep::Drive:
	{
		if (IAusterityVehicle* Vehicle = Cast<IAusterityVehicle>(Car.Get()))
		{
			// The test has its own foot. A controller would read the keyboard instead.
			if (AController* Hands = Car->GetController()) Hands->UnPossess();
			FAusterityDriveInput Input;
			Input.Throttle = Time - Since > 2 ? 0.6f : 0;
			Vehicle->SetDriveInput(Input);
			if (Moved == 0 && Time - Since > 1.2) Moved = 1, Picture(FString::Printf(TEXT("take-%s-run"), *Kinds[At]));
			if (Time - Since < 4.5) break;
			Moved = 0;
			const bool bRolls = Car->GetVelocity().Size() > 200;
			End(Streets, bRolls && State->Stars() > 0, bRolls ? TEXT("driving away") : TEXT("sitting still"));
		}
		else End(Streets, false, TEXT("the car went away"));
		break;
	}
	case EStep::Done:
	{
		if (Time - Since < 1.5) break;
		State->SetHeat(0);
		State->PlayerVehicle.Reset();
		Player->UnPossess();
		if (Hero.IsValid()) Hero->Destroy();
		Hero.Reset();
		if (Car.IsValid()) Car->Destroy();
		Streets.Patrols->Force.setStars(0);
		Streets.Clear();
		Next(EStep::Begin);
		if (++At < Kinds.Num()) break;
		UE_LOG(LogAusterity, Display, TEXT("StreetsCheck: %d of %d cars taken"), Good, Kinds.Num());
		return true;
	}
	}
	return false;
}
