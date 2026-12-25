#include "AusterityRide.h"

#include "AusterityBody.h"
#include "GameFramework/Actor.h"

namespace
{
	constexpr float HalfHeight = 90;
	/** Hips above the sole when seated at 1.8 m, and what the vehicle allows for them. */
	constexpr float SeatedHips = 60, AllowedHips = 52;

	/** The capsule stays upright. Only the figure leans with the vehicle. */
	void Put(AActor& Owner, UAusterityBody& Figure, const FVector& Middle, const FTransform& Feet)
	{
		Owner.SetActorLocationAndRotation(Middle + FVector(0, 0, HalfHeight), FRotator(0, Feet.Rotator().Yaw, 0), false, nullptr, ETeleportType::TeleportPhysics);
		Figure.SetWorldLocationAndRotation(Feet.GetLocation(), Feet.GetRotation());
	}

	void LetGo(UAusterityBody& Figure)
	{
		for (int32 Side = 0; Side < 2; ++Side) Figure.Hold(Side, FTransform::Identity, 0);
	}
}

void FAusterityRide::Show(AActor& Owner, UAusterityBody& Figure, const FAusterityBoardingPose& Pose, float Dt)
{
	const bool bFresh = Step != EStep::Through || Phase != Pose.Phase;
	Step = EStep::Through;
	Phase = Pose.Phase;
	const FQuat Heading = Car.IsValid() ? Car->GetActorQuat() : Owner.GetActorQuat();
	const float Scale = Figure.Scale();
	const FVector Feet = Pose.Body.GetLocation() + Heading.GetUpVector() * Pose.Seat * (AllowedHips - SeatedHips * Scale);
	if (bFresh)
	{
		LetGo(Figure);
		Figure.ClearLook();
		Figure.SetBase(NAME_None, 0.2f);
		bHauling = false;
		bTurned = false;
	}
	if (!bTurned)
	{
		Turn = Figure.GetComponentQuat();
		bTurned = true;
	}

	FAusterityPlay How;
	How.Rate = 0;
	How.In = 0.14f;
	How.Out = 0.2f;
	How.bHold = true;
	if (Pose.Phase == EAusterityBoarding::Pulled)
	{
		if (bFresh) Figure.Play(TEXT("dragged"), How);
		Figure.SetPlayTime(1.6f * Pose.Progress);
		Turn = FMath::QInterpTo(Turn, Pose.Body.GetRotation(), Dt, 14);
		Put(Owner, Figure, Pose.Body.GetLocation(), FTransform(Turn, Feet));
		return;
	}

	// Pulling somebody out first: lean in, take hold, step back.
	const bool bHaul = !Pose.HaulTarget.IsZero();
	if (bHaul)
	{
		if (!bHauling)
		{
			FAusterityPlay Pull;
			Pull.Rate = 1.6f / 1.2f;
			Pull.In = 0.14f;
			Pull.bHold = true;
			Figure.Play(TEXT("haul"), Pull);
		}
		bHauling = true;
		Turn = FMath::QInterpTo(Turn, Pose.Body.GetRotation(), Dt, 12);
		Put(Owner, Figure, Pose.Body.GetLocation(), FTransform(Turn, Feet));
		const FVector Aside = Turn.GetRightVector() * 13;
		Figure.Hold(0, FTransform(Turn, Pose.HaulTarget - Aside), Pose.Haul, false);
		Figure.Hold(1, FTransform(Turn, Pose.HaulTarget + Aside), Pose.Haul, false);
		return;
	}
	const bool bIn = Pose.Phase == EAusterityBoarding::Entering, bLeft = Pose.Side < 0;
	const FName Move = bIn ? (bLeft ? TEXT("enter_left") : TEXT("enter_right")) : (bLeft ? TEXT("exit_left") : TEXT("exit_right"));
	if (bFresh || bHauling || !Figure.IsPlaying(Move)) Figure.Play(Move, How);
	bHauling = false;
	const FAusterityMove* Clip = FAusterityMoves::Get().Find(Move, false);
	const float Time = (Clip ? Clip->Duration : 1.8f) * (bIn ? Pose.Progress : 1 - Pose.Progress);
	Figure.SetPlayTime(Time);

	// The move faces the way the vehicle does and carries the hips sideways through the door. The vehicle's own path has
	// the same timing, so taking the move's sideways part away leaves the feet planted.
	FVector Aside = FVector::ZeroVector;
	if (Clip)
	{
		FAusterityPose Now;
		FAusterityMoves::Get().Sample(*Clip, Time, Now);
		Aside = FVector(Now.Hips.X, Now.Hips.Y, 0) * Scale;
	}
	const FQuat Upright(FRotator(0, Heading.Rotator().Yaw, 0));
	Turn = FMath::QInterpTo(Turn, FQuat::Slerp(Upright, Heading, Pose.Seat), Dt, 11);
	Put(Owner, Figure, Pose.Body.GetLocation(), FTransform(Turn, Feet - Turn.RotateVector(Aside)));
	const int32 Near = bLeft ? 1 : 0;
	Figure.Hold(Near, FTransform(Turn, Pose.Hand), Pose.Grip, false);
	Figure.Hold(1 - Near, FTransform::Identity, 0);
}

void FAusterityRide::Sit(AActor& Owner, UAusterityBody& Figure, AActor& Vehicle, const FTransform& Where)
{
	Car = &Vehicle;
	Step = EStep::Seated;
	bLooked = false;
	Figure.SetBase(TEXT("drive"), 0.15f);
	Figure.StopPlaying(0.2f);
	Figure.ClearLook();
	Figure.bSheltered = true;
	LetGo(Figure);
	const FVector Up = Where.GetRotation().GetUpVector();
	Place = FTransform(Where.GetRotation(), Where.GetLocation() + Up * (AllowedHips - SeatedHips * Figure.Scale())).GetRelativeTransform(Vehicle.GetActorTransform());
	Owner.AttachToActor(&Vehicle, FAttachmentTransformRules::KeepWorldTransform);
	Drive(Owner, Figure);
}

void FAusterityRide::Drive(AActor& Owner, UAusterityBody& Figure)
{
	const AActor* Body = Car.Get();
	if (!Body) return;
	const FTransform Feet = Place * Body->GetActorTransform();
	Owner.SetActorLocationAndRotation(Feet.GetLocation() + Feet.GetRotation().GetUpVector() * HalfHeight, Feet.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
	Figure.SetRelativeLocationAndRotation(FVector(0, 0, -HalfHeight), FRotator::ZeroRotator);

	// Hands on the rim, if the vehicle shows one.
	if (!bLooked)
	{
		bLooked = true;
		for (UActorComponent* Part : Body->GetComponents())
			if (Part && Part->ComponentHasTag(TEXT("SteeringWheel"))) Rim = Cast<USceneComponent>(Part);
	}
	const USceneComponent* Wheel = Rim.Get();
	if (!Wheel) return;
	const FBoxSphereBounds Bounds = Wheel->CalcBounds(FTransform::Identity);
	const float Radius = FMath::Clamp(Bounds.BoxExtent.GetMax(), 13.0, 26.0);
	const FVector Middle = Wheel->GetComponentTransform().TransformPosition(Bounds.Origin), Ahead = Body->GetActorForwardVector();
	const FVector Up = (Body->GetActorUpVector() * 0.85 + Ahead * 0.5).GetSafeNormal();
	const float Lock = FMath::Clamp(Wheel->GetRelativeRotation().Roll, -70.0, 70.0);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const float Angle = FMath::DegreesToRadians((Side ? 1 : -1) * 78 + Lock * 0.6f);
		const FVector Grip = Middle + (Body->GetActorRightVector() * FMath::Sin(Angle) + Up * FMath::Cos(Angle)) * Radius - Ahead * 6;
		Figure.Hold(Side, FTransform(Body->GetActorQuat(), Grip), 1, false);
	}
}

float FAusterityRide::Stand(AActor& Owner, UAusterityBody& Figure, const FVector* Where)
{
	const bool bThrough = Step == EStep::Through;
	const FVector Feet = Where ? *Where : Owner.GetActorLocation() - FVector(0, 0, HalfHeight);
	const float Yaw = Figure.GetComponentRotation().Yaw;
	LetGo(Figure);
	Figure.bSheltered = false;
	Figure.SetBase(NAME_None, 0.2f);
	// The moves end with the hips beside their own origin. Hand that over to the capsule in the same frame.
	Figure.StopPlaying(bThrough ? 0 : 0.2f);
	Owner.DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	Figure.SetRelativeLocationAndRotation(FVector(0, 0, -HalfHeight), FRotator::ZeroRotator);
	Owner.SetActorLocationAndRotation(Feet + FVector(0, 0, HalfHeight + 2), FRotator(0, Yaw, 0), false, nullptr, ETeleportType::TeleportPhysics);
	*this = FAusterityRide();
	return Yaw;
}
