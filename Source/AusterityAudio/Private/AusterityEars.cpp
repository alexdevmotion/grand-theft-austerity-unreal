#include "AusterityEars.h"

#include "AusterityInterfaces.h"
#include "AusterityState.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

void FAusterityEars::Tick(UWorld& World, float Dt)
{
	const UAusterityState* State = UAusterityState::Get(&World);
	Car = State ? State->PlayerVehicle.Get() : nullptr;
	Body = State ? State->PlayerOnFoot.Get() : nullptr;
	bDriving = Car.IsValid();
	if (APlayerController* Player = World.GetFirstPlayerController())
	{
		FVector Next, Front, Side;
		Player->GetAudioListenerPosition(Next, Front, Side);
		// A cut or a respawn is not speed.
		const FVector Step = Next - At;
		Velocity = bPlaced && Dt > 0 && Step.SizeSquared() < FMath::Square(1200.0) ? FMath::Lerp(Velocity, Step / Dt, FMath::Min(1.f, Dt * 12)) : FVector::ZeroVector;
		At = Next;
		Ahead = Front;
		Right = Side;
		if (!bPlaced) ProbeAt = 0;
		bPlaced = true;
		if (!Body.IsValid()) Body = Player->GetPawn();
	}
	bCockpit = false;
	if (const IAusterityVehicle* Vehicle = Cast<IAusterityVehicle>(Car.Get()))
		// Eyes are about 70 cm over the hip point.
		bCockpit = FVector::Dist(Vehicle->Seat(-1).GetLocation() + FVector(0, 0, 60), At) < 95 || FVector::Dist(Vehicle->Seat(1).GetLocation() + FVector(0, 0, 60), At) < 95;

	ProbeAt -= Dt;
	if (ProbeAt <= 0)
	{
		ProbeAt = 0.25f;
		const FName Found = Probe(World);
		// A tunnel is louder than the inside of a car.
		const FName Kind = Forced.Num() ? Forced.Last() : bCockpit && Found != TEXT("tunnel") ? FName(TEXT("car")) : Found;
		if (Kind != Goal.Kind) Goal = FAusterityRoom::Preset(Kind);
	}
	Room = FAusterityRoom::Blend(Room, Goal, 1 - FMath::Exp(-Dt / 0.22f));
	const float Want = bCockpit ? 1240 : bIndoors ? 960 : bDriving ? 4950 : 15500;
	Outside *= FMath::Pow(Want / Outside, 1 - FMath::Exp(-Dt / 0.12f));
}

void FAusterityEars::Force(FName Kind, bool bEnter)
{
	Forced.Remove(Kind);
	if (bEnter) Forced.Add(Kind);
	ProbeAt = 0;
}

FCollisionQueryParams FAusterityEars::Ignore(const AActor* Owner) const
{
	FCollisionQueryParams Query(SCENE_QUERY_STAT(AusterityEars), false);
	if (const AActor* Mine = Body.Get()) Query.AddIgnoredActor(Mine);
	if (const AActor* Mine = Car.Get()) Query.AddIgnoredActor(Mine);
	if (Owner) Query.AddIgnoredActor(Owner);
	return Query;
}

FName FAusterityEars::Probe(UWorld& World)
{
	const FCollisionQueryParams Query = Ignore();
	FHitResult Hit;
	bRoof = World.LineTraceSingleByChannel(Hit, At, At + FVector(0, 0, 1800), ECC_Visibility, Query);
	const double Height = bRoof ? Hit.Distance / 100 : 100;
	double Reach[8];
	int32 Walls = 0, Close = 0, Open = 0;
	double Mean = 0;
	for (int32 I = 0; I < 8; I++)
	{
		const double Angle = I * UE_DOUBLE_PI / 4;
		const FVector Way(FMath::Cos(Angle), FMath::Sin(Angle), 0);
		Reach[I] = World.LineTraceSingleByChannel(Hit, At, At + Way * 4500, ECC_Visibility, Query) ? Hit.Distance / 100 : 45;
		Walls += Reach[I] < 44;
		Close += Reach[I] < 14;
		Open += Reach[I] >= 40;
		Mean += Reach[I] / 8;
	}
	// Under an awning or a tree is still outside. A room is closed nearly all the way round.
	bIndoors = bRoof && Height < 12 && Close >= 6;
	if (bIndoors) return Mean < 5.2 ? (Height > 3.4 ? TEXT("stairwell") : TEXT("room")) : TEXT("hall");
	if (bRoof && Height < 9 && Walls >= 4 && Open >= 1) return TEXT("tunnel");
	if (bRoof && Height < 12 && Walls >= 6) return TEXT("hall");
	return Walls >= 5 ? TEXT("street") : TEXT("outdoor");
}

float FAusterityEars::Blocked(UWorld& World, const FVector& Source, const AActor* Owner) const
{
	const FCollisionQueryParams Query = Ignore(Owner);
	FHitResult Hit;
	const FVector Near = Source + (At - Source).GetSafeNormal() * 12;
	if (!World.LineTraceSingleByChannel(Hit, At, Near, ECC_Visibility, Query)) return 0;
	// Something is in the way. Sound still comes over a wall or a parked van.
	const FVector Over(0, 0, 260);
	const bool bOver = !World.LineTraceSingleByChannel(Hit, At + Over, Near + Over, ECC_Visibility, Query)
		&& !World.LineTraceSingleByChannel(Hit, At, At + Over, ECC_Visibility, Query);
	return bOver ? 0.35f : 1;
}
