#pragma once

#include "AusterityInterfaces.h"
#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "Figure.generated.h"

class UCapsuleComponent;
class UStaticMeshComponent;

/** A plain figure for officers and drivers until AAusterityPerson is there. The street rules walk it. */
UCLASS(NotPlaceable, Transient)
class AAusterityStreetFigure : public APawn, public IAusterityPerson, public IAusterityPassenger
{
	GENERATED_BODY()

public:
	AAusterityStreetFigure();

	/** Cast id: "militian" wears the uniform. Same property name as AAusterityPerson. */
	UPROPERTY() FName Person = TEXT("commuter");

	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual FVector GetVelocity() const override { return Velocity; }

	virtual FName PersonId() const override { return Person; }
	virtual float Health() const override { return Life; }
	virtual bool IsDown() const override { return Life <= 0; }
	virtual void Hurt(float Damage, const FVector& Direction, AActor* From) override;
	virtual void PlayGesture(FName Gesture, float Duration) override;
	virtual void LookAt(AActor*) override {}
	virtual void WalkTo(const FVector&, bool) override {}
	virtual void BoardingEnded(AActor* Vehicle, EAusterityBoardingEnd End, const FTransform& Where) override;

	/** Feet on the ground at a place, facing a way, this tick. */
	void Stand(const FVector& Feet, float Yaw, const FVector& NewVelocity);
	/** Follow this car's lead into the seat. */
	void Board(AActor* Vehicle) { Ride = Vehicle; }

private:
	UPROPERTY() TObjectPtr<UCapsuleComponent> Capsule;
	UPROPERTY() TObjectPtr<USceneComponent> Body;
	UPROPERTY() TObjectPtr<USceneComponent> Arm;
	UPROPERTY() TArray<TObjectPtr<USceneComponent>> Legs;
	FVector Velocity = FVector::ZeroVector;
	float Life = 100, Stride = 0, Raise = 0, RaiseLeft = 0, Fall = 0;
	/** The car this one sits in or is being pulled out of, and how far down in the seat. */
	TWeakObjectPtr<AActor> Ride;
	float Sit = 0;

	UStaticMeshComponent* Part(USceneComponent* Parent, const TCHAR* Shape, const FVector& At, const FVector& Size, const FLinearColor& Colour);
};

/** Spawns people by cast id, with the real ones as soon as their module has them. */
namespace StreetPeople
{
	/** The people module is here. It seats somebody in every car that is driven. */
	bool HasCrowd();
	/** Sits in or climbs through a car, so it is no obstacle of its own. */
	bool IsRiding(const AActor* Actor);
	AActor* Spawn(UWorld* World, FName Id, const FVector& Feet, float Yaw);
	void Stand(AActor* Actor, const FVector& Feet, float Yaw, const FVector& Velocity);
	/** Height of the ground under a point, or the point's own height. */
	double Ground(const UWorld* World, const FVector& At, const AActor* Ignore);
}
