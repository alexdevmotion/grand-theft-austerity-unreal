// The player's side of getting in, sitting and getting out. The car runs the move and keeps the controller while driving.
#include "AusterityPlayer.h"

#include "AusterityBody.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"

void AAusterityPlayer::Board(AActor* Vehicle)
{
	IAusterityVehicle* Car = Cast<IAusterityVehicle>(Vehicle);
	if (!Car || Ride.Step != FAusterityRide::EStep::None || IsDown() || Vaulting != EVault::None) return;
	Ride.Car = Vehicle;
	if (!Car->BeginBoarding(this))
	{
		Ride.Car.Reset();
		return;
	}
	Ride.Step = FAusterityRide::EStep::Approach;
	Carry(nullptr);
	Draw(EAusterityWeapon::Fists);
	bAim = bGuardDown = false;
	Fight = FAusterityFight();
	Errand.Reset();
}

void AAusterityPlayer::PlaceInVehicle(AActor* Vehicle)
{
	IAusterityVehicle* Car = Cast<IAusterityVehicle>(Vehicle);
	if (!Car || (Ride.Step == FAusterityRide::EStep::Seated && Ride.Car.Get() == Vehicle)) return;
	if (Ride.Step != FAusterityRide::EStep::None || IsDown() || Vaulting != EVault::None) PlaceOnFoot(GetActorLocation() - FVector(0, 0, 90), GetActorRotation().Yaw);
	Carry(nullptr);
	// The car moves the player's controller over only when this body has it.
	if (APlayerController* Player = GetWorld()->GetFirstPlayerController(); Player && !Controller) Player->Possess(this);
	Car->TakeSeat(this);
}

void AAusterityPlayer::BoardingEnded(AActor* Vehicle, EAusterityBoardingEnd End, const FTransform& Where)
{
	UCharacterMovementComponent* Legs = GetCharacterMovement();
	if (End == EAusterityBoardingEnd::Seated && Vehicle)
	{
		SetSolid(false);
		Legs->StopMovementImmediately();
		Legs->SetMovementMode(MOVE_None);
		HideFor(false);
		Ride.Sit(*this, *Figure, *Vehicle, Where);
		return;
	}
	const bool bWalking = Ride.Step == FAusterityRide::EStep::Approach;
	if (bWalking)
	{
		// A change of mind on the way there. Nothing has moved.
		Ride = FAusterityRide();
		return;
	}
	const FVector Feet = Where.GetLocation();
	Facing = Ride.Stand(*this, *Figure, &Feet);
	SetSolid(true);
	Legs->SetMovementMode(MOVE_Walking);
	Legs->StopMovementImmediately();
}

void AAusterityPlayer::Riding(float Dt)
{
	if (Ride.Step == FAusterityRide::EStep::None) return;
	IAusterityVehicle* Car = Ride.Vehicle();
	if (!Car)
	{
		// The car went away with us in it.
		APlayerController* Player = GetWorld()->GetFirstPlayerController();
		BoardingEnded(nullptr, EAusterityBoardingEnd::Outside, FTransform(GetActorLocation() - FVector(0, 0, 90)));
		if (Player && !Player->GetPawn()) Player->Possess(this);
		return;
	}
	FAusterityBoardingPose Pose;
	if (!Car->BoardingPose(this, Pose))
	{
		if (Ride.Step == FAusterityRide::EStep::Seated) Ride.Drive(*this, *Figure);
		else Ride = FAusterityRide();
		return;
	}
	UCharacterMovementComponent* Legs = GetCharacterMovement();
	switch (Pose.Phase)
	{
	case EAusterityBoarding::Stopping:
		if (Ride.Step == FAusterityRide::EStep::Seated) Ride.Drive(*this, *Figure);
		else Face((Ride.Car->GetActorLocation() - GetActorLocation()).Rotation().Yaw, Dt, 10, 10);
		return;
	case EAusterityBoarding::Walking:
	{
		const FVector To = Pose.Goal - GetActorLocation();
		Legs->MaxWalkSpeed = Pose.Pace;
		Legs->MaxAcceleration = 2600;
		AddMovementInput(To.GetSafeNormal2D(), 1);
		Face(To.Rotation().Yaw, Dt, 14, 14);
		return;
	}
	default:
		if (Ride.Step != FAusterityRide::EStep::Through)
		{
			SetSolid(false);
			Legs->StopMovementImmediately();
			Legs->SetMovementMode(MOVE_None);
			DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
			HideFor(false);
		}
		Ride.Show(*this, *Figure, Pose, Dt);
	}
}
