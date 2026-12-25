#include "AusterityTransfer.h"

#include "AusterityCar.h"
#include "AusterityState.h"
#include "AusterityVehicleWorld.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

namespace
{
	/** smoothstep between two times. */
	double Ease(double T, double From, double To)
	{
		const double U = FMath::Clamp((T - From) / (To - From), 0.0, 1.0);
		return U * U * (3 - 2 * U);
	}
	/** A little less than the player's own 32, or somebody who leans on a wall has no way out. */
	constexpr double Body = 31;
	/** The highest step on the way to a door, centimetres. */
	constexpr double Climb = 45;
	/** Less than this in so many seconds is no headway, centimetres. */
	constexpr double Headway = 40, Patience = 1.5;
	/** After so long on foot there is time for one more way at most. */
	constexpr double LastTry = 4.4;
	/** The least time to get through the door, seconds. */
	constexpr double Hurry = 0.35;
	const FCollisionObjectQueryParams Solid(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic) | ECC_TO_BITFIELD(ECC_Vehicle)
		| ECC_TO_BITFIELD(ECC_PhysicsBody) | ECC_TO_BITFIELD(ECC_Destructible));
	const FCollisionObjectQueryParams SolidAndPeople(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic) | ECC_TO_BITFIELD(ECC_Vehicle)
		| ECC_TO_BITFIELD(ECC_PhysicsBody) | ECC_TO_BITFIELD(ECC_Destructible) | ECC_TO_BITFIELD(ECC_Pawn));

	/** Object queries ignore responses, so leave out triggers and other things one can walk through. */
	bool Blocks(const UPrimitiveComponent* Thing)
	{
		return Thing && Thing->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block;
	}
}

FAusterityTransfer::FAusterityTransfer(AAusterityCar& InCar, AActor* InPerson, bool bInEntering, int32 InSide, AActor* InDriver, bool bInOccupied)
	: Person(InPerson), Driver(InDriver), bEntering(bInEntering), bOccupied(bInOccupied), Side(InSide > 0 ? 1 : -1), Car(InCar), Wanted(InSide)
{
	const UAusterityState* State = UAusterityState::Get(&Car);
	const APawn* Walker = Cast<APawn>(InPerson);
	bOwn = bEntering && !bOccupied && State && State->StoryVehicle.Get() == &Car && Walker && Cast<APlayerController>(Walker->GetController());
}

FTransform FAusterityTransfer::World(double X, double Y, double Z, double Yaw) const
{
	return FTransform(FRotator(0, Yaw, 0), FVector(X, Y, Z) * 100) * Car.GetActorTransform();
}

FVector FAusterityTransfer::StandAt(int32 At) const
{
	const FAusterityCarModel& Spec = Car.Model();
	return FVector(Spec.DoorX, At * Spec.Stand, 0) * 100;
}

FTransform FAusterityTransfer::Stand() const
{
	FVector Local = StandAt(Side);
	Local.Z = GroundUnder(Local);
	return FTransform(FRotator(0, Side < 0 ? 84.8 : -84.8, 0), Local) * Car.GetActorTransform();
}

double FAusterityTransfer::GroundUnder(const FVector& Local) const
{
	const FTransform Pose = Car.GetActorTransform();
	const FVector At = Pose.TransformPositionNoScale(FVector(Local.X, Local.Y, 0));
	FHitResult Hit;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(AusterityDoorGround), false, &Car);
	Query.AddIgnoredActor(Person.Get());
	Query.AddIgnoredActor(Driver.Get());
	if (!Car.GetWorld()->LineTraceSingleByObjectType(Hit, At + FVector(0, 0, 90), At - FVector(0, 0, 90),
		FCollisionObjectQueryParams(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic)), Query)) return 0;
	return Pose.InverseTransformPositionNoScale(Hit.ImpactPoint).Z;
}

/** Room for the whole swing of the door and for whoever stands beside the sill. */
bool FAusterityTransfer::DoorClear(int32 At, bool bCountPeople, double Slack) const
{
	const FAusterityCarModel& Spec = Car.Model();
	const double Wide = (bOccupied ? (Spec.bHeavy ? 1.66 : 1.52) : 1.02 + Spec.DoorWidth - 0.95) - Slack;
	const double Rear = bOccupied ? 0.92 : 0;
	const double Deep = 1.68 + FMath::Max(0.0, Spec.DoorWidth - 0.95);
	const FVector Centre(Spec.DoorHinge - Deep * 0.405 - Rear / 2, At * (Spec.Size.Y / 2 + (Wide + Slack) / 2 - 0.02), 0.85);
	const FVector Half((Deep + Rear - Slack) / 2, Wide / 2, 0.5);
	const FTransform Pose = Car.GetActorTransform();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(AusterityDoor), false, &Car);
	Query.AddIgnoredActor(Person.Get());
	Query.AddIgnoredActor(Driver.Get());
	TArray<FOverlapResult> Things;
	Car.GetWorld()->OverlapMultiByObjectType(Things, Pose.TransformPositionNoScale(Centre * 100), Pose.GetRotation(),
		bCountPeople ? SolidAndPeople : Solid, FCollisionShape::MakeBox(Half * 100), Query);
	return !Things.ContainsByPredicate([](const FOverlapResult& Thing) { return Blocks(Thing.GetComponent()); });
}

bool FAusterityTransfer::PathFree(const FVector& From, const FVector& To) const
{
	const FTransform Pose = Car.GetActorTransform();
	const double Low = GroundUnder(From), High = GroundUnder(To);
	// The top of a concrete barrier is no ground to walk on.
	if (High - Low > Climb) return false;
	const auto Foot = [&](const FVector& Local, double Ground) { return Pose.TransformPositionNoScale(FVector(Local.X, Local.Y, Ground + 98)); };
	FCollisionQueryParams Query(SCENE_QUERY_STAT(AusterityDoorPath), false, Person.Get());
	Query.AddIgnoredActor(Driver.Get());
	TArray<FHitResult> Hits;
	Car.GetWorld()->SweepMultiByObjectType(Hits, Foot(From, Low), Foot(To, High), FQuat::Identity, Solid, FCollisionShape::MakeCapsule(Body, 62), Query);
	return !Hits.ContainsByPredicate([](const FHitResult& Hit) { return Blocks(Hit.GetComponent()); });
}

bool FAusterityTransfer::Route(int32 At, TArray<FVector>& Out, double& Length, int32& Kind) const
{
	const FVector Size = Car.Model().Size * 100;
	const FVector End = StandAt(At);
	FVector Here = Car.GetActorTransform().InverseTransformPositionNoScale(Person->GetActorLocation());
	Here.Z = 0;
	const double Y = Size.Y / 2 + 56, X = Size.X / 2 + 56;
	Length = TNumericLimits<double>::Max();
	int32 Next = At > 0 ? 8 : 0;
	const auto Consider = [&](TArray<FVector> Points)
	{
		const int32 This = Next++;
		if (Tried & (1u << This)) return;
		double Total = 0;
		FVector Last = Here;
		for (const FVector& Point : Points)
		{
			if (!PathFree(Last, Point)) return;
			Total += FVector::Dist2D(Last, Point);
			Last = Point;
		}
		if (Total >= Length) return;
		Length = Total;
		Kind = This;
		Out = MoveTemp(Points);
	};
	Consider({End});
	// Round the nearer bumper when the person and the free door are on opposite sides.
	for (const double Bumper : {X, -X})
	{
		const FVector Corner(Bumper, At * Y, 0);
		Consider({Corner, End});
		Consider({FVector(Bumper, -At * Y, 0), Corner, End});
	}
	if (Out.IsEmpty())
	{
		// Something cuts across the diagonal and both bumpers. Try each square turn beside the car.
		Consider({FVector(End.X, Here.Y, 0), End});
		Consider({FVector(Here.X, End.Y, 0), End});
	}
	return Out.Num() > 0;
}

bool FAusterityTransfer::Plan()
{
	TArray<int32, TInlineAllocator<2>> Sides;
	Sides.Add(Wanted > 0 ? 1 : -1);
	Sides.Add(-Sides[0]);
	double Shortest = TNumericLimits<double>::Max();
	bool bFound = false;
	// On the way out a door with nobody in front of it comes first. A person may still step aside, a wall does not.
	if (!bEntering)
		for (const bool bCountPeople : {true, false})
			for (const int32 At : Sides)
				if (!bFound && DoorClear(At, bCountPeople, 0))
				{
					Side = At;
					bFound = true;
				}
	for (const int32 At : Sides)
	{
		if (!bEntering || !DoorClear(At, false, 0)) continue;
		TArray<FVector> Points;
		double Length = 0;
		int32 Kind = 0;
		if (!Route(At, Points, Length, Kind) || Length >= Shortest) continue;
		Shortest = Length;
		Side = At;
		Way = Kind;
		Path = MoveTemp(Points);
		bFound = true;
		// Pulling somebody out is easiest from their own side.
		if (Wanted || (bOccupied && Path.Num() == 1)) break;
	}
	if (!bFound && bOwn && !Tried)
	{
		// Nothing leads to a door. Walk straight at the nearer one, which soon ends in the seat.
		Side = Car.GetActorTransform().InverseTransformPositionNoScale(Person->GetActorLocation()).Y > 0 ? 1 : -1;
		Way = Side > 0 ? 8 : 0;
		Path = {StandAt(Side)};
		bFound = true;
	}
	if (!bFound) return false;
	Closest = TNumericLimits<double>::Max();
	SinceProgress = Waiting = 0;
	Pace = bOccupied && Path.Num() == 1 ? 585 : 375;
	bStopping = false;
	Elapsed = 0;
	return true;
}

FAusterityTransfer::EStep FAusterityTransfer::Otherwise(const TCHAR* Why)
{
	Tried |= 1u << Way;
	if (Walked < LastTry && Plan()) return EStep::Going;
	if (bOwn) return EStep::Seated;
	Trouble = Why;
	return EStep::Cancelled;
}

float FAusterityTransfer::Opening() const
{
	if (IsApproaching()) return 0;
	return Ease(T(), 0, 0.31) - Ease(T(), 0.68, 1);
}

FAusterityTransfer::EStep FAusterityTransfer::Tick(float Dt)
{
	const double Speed = Car.GetVelocity().Size() / 100;
	if (!Person.IsValid()) return EStep::Cancelled;
	const double Left = Deadline - Car.GetWorld()->GetTimeSeconds();
	if (bOwn && IsApproaching() && Left < Hurry && Speed < 1.8) return EStep::Seated;
	const auto Give = [this](const TCHAR* Why) { Trouble = Why; return EStep::Cancelled; };
	if (bStopping)
	{
		Elapsed += Dt;
		if (Elapsed > (bEntering ? 3.2 : 4.0)) return Give(TEXT("Couldn't stop safely"));
		if (Speed > 0.3) return EStep::Going;
		if (!Plan()) return Give(bOccupied ? TEXT("Driver's side blocked. Move to a clear door") : TEXT("Doors blocked. Try the other side"));
		return EStep::Going;
	}
	if (Speed > 1.8 && !(bEntering && T() > 0.72)) return Give(bEntering ? TEXT("Approach the door again") : TEXT("Exit blocked"));
	if (Path.Num())
	{
		const FVector Goal = Car.GetActorTransform().TransformPositionNoScale(Path[0]);
		const double Away = FVector::Dist2D(Person->GetActorLocation(), Goal);
		Walked += Dt;
		if (Away < Closest - Headway)
		{
			Closest = Away;
			SinceProgress = 0;
		}
		else SinceProgress += Dt;
		if (SinceProgress > Patience) return Otherwise(TEXT("Approach the door again"));
		if (Away > (Path.Num() > 1 ? 45 : 22)) return EStep::Going;
		if (Path.Num() == 1)
		{
			// Give a passer-by at the sill time to step clear.
			if (!DoorClear(Side, true, 0))
			{
				Waiting += Dt;
				SinceProgress = 0;
				return Waiting < 1.2 ? EStep::Going : Otherwise(TEXT("Door blocked"));
			}
		}
		Path.RemoveAt(0);
		Closest = TNumericLimits<double>::Max();
		SinceProgress = 0;
		if (Path.IsEmpty())
		{
			const FTransform Ideal = Through(0);
			Start = Person->GetActorLocation() - Ideal.GetLocation();
			Start.Z = 0;
			StartYaw = FMath::FindDeltaAngleDegrees(Ideal.Rotator().Yaw, Person->GetActorRotation().Yaw);
		}
		return EStep::Going;
	}

	const bool bHeavy = Car.Model().bHeavy;
	// Somebody standing in the swing stops the door. Never push them aside with it.
	if (T() > 0.02 && T() < 0.7 && !DoorClear(Side, true, 0.11))
	{
		if (bOwn) return EStep::Seated;
		if (bEntering) return Give(TEXT("Door blocked"));
		// There is another door, as long as the legs are not through this one.
		if (bTurned || T() < 0.6 || !DoorClear(-Side, true, 0)) return Give(TEXT("Exit blocked"));
		bTurned = true;
		Side = -Side;
		Elapsed = 0;
		return EStep::Going;
	}
	double Length = bOccupied ? (bHeavy ? 1.35 : 0.92) : bHeavy ? 1.64 : 1.16;
	// Late at the door of the own car means quick through it.
	if (bOwn) Length = FMath::Min(Length, FMath::Max(Left, 0.05) / FMath::Max(1 - Elapsed, 0.05));
	Elapsed += Dt / Length;
	if (bOccupied && Pull < 1 && Elapsed >= 0.31)
	{
		Elapsed = 0.31;
		Pull = FMath::Min(1.0, Pull + Dt / ((bHeavy ? 1.48 : 1.12) + (Side > 0 ? 0.24 : 0)));
	}
	if (Elapsed < 1) return EStep::Going;
	return bEntering ? EStep::Seated : EStep::Outside;
}

/** The body's place on its way through the doorway, 0 outside to 1 at the wheel. */
FTransform FAusterityTransfer::Through(double At) const
{
	const FAusterityCarModel& Spec = Car.Model();
	const double Reach = Ease(At, 0.11, 0.37), Slide = Ease(At, 0.36, 0.78);
	// From the right-hand door one slides across the bench to the wheel.
	const double Across = Side > 0 ? Ease(At, 0.73, 1) : 0;
	const double SeatY = FMath::Abs(Spec.Seat.Y), Floor = Spec.Seat.Z - FAusterityCarModel::Hip;
	const double In = Spec.bHeavy ? 0.24 : 0.18;
	const double Y = (Spec.Stand - In * Reach - (Spec.Stand - In - SeatY) * Slide) * Side - 2 * SeatY * Across;
	const double X = Spec.DoorX + (Spec.Seat.X - Spec.DoorX) * (0.75 * Reach + 0.25 * Slide);
	const double Rise = Spec.bHeavy ? 0.46 * Ease(At, 0.12, 0.38) + 0.54 * Ease(At, 0.4, 0.7) : Ease(At, 0.21, 0.79);
	const double Ground = Rise < 1 ? GroundUnder(FVector(X, Side * FMath::Max(FMath::Abs(Y), Spec.Size.Y / 2 + 0.2), 0) * 100) / 100 : 0;
	return World(X, Y, FMath::Lerp(Ground, Floor, Rise), -Side * (1 - Slide) * 84.8);
}

void FAusterityTransfer::Pose(FAusterityBoardingPose& Out) const
{
	const FAusterityCarModel& Spec = Car.Model();
	const FTransform Place = Car.GetActorTransform();
	Out = FAusterityBoardingPose();
	Out.Side = Side;
	Out.Progress = T();
	Out.Phase = bStopping ? EAusterityBoarding::Stopping : Path.Num() ? EAusterityBoarding::Walking : bEntering ? EAusterityBoarding::Entering : EAusterityBoarding::Leaving;
	if (Path.Num())
	{
		Out.Goal = Place.TransformPositionNoScale(Path[0]);
		const double Away = FVector::Dist2D(Person.IsValid() ? Person->GetActorLocation() : Out.Goal, Out.Goal);
		Out.Pace = Path.Num() > 1 ? Pace : FMath::Min(Pace, FMath::Max(Away * 6, 70.0));
		Out.Body = Person.IsValid() ? Person->GetActorTransform() : Stand();
		return;
	}
	const double At = T();
	Out.Seat = Ease(At, 0.21, 0.79);
	Out.Body = Through(At);
	const double Fade = 1 - Ease(At, 0, 0.24);
	if (bEntering && Fade > 0)
	{
		Out.Body.AddToTranslation(Start * Fade);
		Out.Body.ConcatenateRotation(FRotator(0, StartYaw * Fade, 0).Quaternion());
	}
	// The hand goes to the handle, follows the edge of the door out and lets go to sit.
	const double Open = Opening() * 1.12;
	const double Handle = Spec.DoorHinge - FMath::Cos(Open) * (Spec.DoorWidth + 0.06);
	Out.Hand = Place.TransformPositionNoScale(FVector(Handle, Side * (Spec.Size.Y / 2 - 0.03 + FMath::Sin(Open) * (Spec.DoorWidth + 0.06)),
		Spec.bHeavy ? 1.35 : 0.86) * 100);
	Out.Grip = Ease(At, 0, 0.09) * (1 - Ease(At, 0.3, 0.42));
	if (!bOccupied || Pull <= 0 || Pull >= 1) return;
	// Lean in, brace beside the sill, then step back and clear the way.
	const double Lean = Ease(Pull, 0, 0.16) * (1 - Ease(Pull, 0.7, 1));
	const double Back = Ease(Pull, 0.18, 0.57);
	const double Brace = Spec.bHeavy ? 0.115 : FMath::Max(0.255, 0.71 - (Spec.Size.Y / 2 - FMath::Abs(Spec.Seat.Y)));
	const double Load = Ease(Pull, 0.22, 0.41) * (1 - Ease(Pull, 0.47, 0.615));
	const double Y = Side * (Spec.Size.Y / 2 + FMath::Lerp(Brace, 1.09, Back) - 0.07 * Load);
	const double X = Spec.Seat.X - FMath::Lerp(Spec.bHeavy ? 0.05 : 0.2, 0.04, Ease(Pull, 0.34, 0.62));
	const FTransform Haul = World(X, Y, GroundUnder(FVector(X, Y, 0) * 100) / 100, -Side * FMath::RadiansToDegrees(1.32 + 1.16 * Ease(Pull, 0.45, 0.74)));
	Out.Body.Blend(FTransform(Out.Body), Haul, Lean);
	Out.Seat *= 1 - Lean;
	Out.Grip = 0;
	Out.Haul = Lean * (1 - Ease(Pull, 0.5, 0.72));
	FAusterityBoardingPose Them;
	DriverPose(Them);
	Out.HaulTarget = Them.Body.TransformPosition(FVector(8, 0, FMath::Lerp(128.0, 98.0, double(Them.Seat))));
}

void FAusterityTransfer::DriverPose(FAusterityBoardingPose& Out) const
{
	const FAusterityCarModel& Spec = Car.Model();
	Out = FAusterityBoardingPose();
	Out.Phase = EAusterityBoarding::Pulled;
	Out.Side = Side;
	Out.Progress = Pull;
	const double SeatY = FMath::Abs(Spec.Seat.Y), Floor = Spec.Seat.Z - FAusterityCarModel::Hip;
	// Out of the far door the driver is dragged across the bench first.
	const double Crossing = Side > 0 ? Ease(Pull, 0.015, 0.33) : 0;
	const double Free = Ease(Pull, Side > 0 ? 0.28 : 0.225, 0.766);
	const double Turn = Ease(Pull, Side > 0 ? 0.23 : 0.1, 0.53);
	const double Step = Ease(Pull, 0.34, 1);
	const double Rear = Spec.DoorHinge - (1.68 + FMath::Max(0.0, Spec.DoorWidth - 0.95)) * 0.905 - 0.92 * 0.5;
	const double Y = FMath::Lerp(SeatY * (2 * Crossing - 1), Side * (Spec.Size.Y / 2 + 0.68), Free);
	const double X = FMath::Lerp(Spec.Seat.X + 0.074 * Turn, Rear, Step);
	Out.Seat = 1 - Ease(Pull, 0.25, 0.69);
	const double Rise = Spec.bHeavy ? 1 - 0.5 * (Ease(Pull, 0.28, 0.52) + Ease(Pull, 0.52, 0.74)) : Out.Seat;
	const double Ground = Rise < 1 ? GroundUnder(FVector(X, Side * FMath::Max(FMath::Abs(Y), Spec.Size.Y / 2 + 0.2), 0) * 100) / 100 : 0;
	Out.Body = World(X, Y, FMath::Lerp(Ground, Floor, Rise), Side * FMath::RadiansToDegrees(1.52 * Turn + 1.4 * Ease(Pull, 0.49, 0.96)));
}
