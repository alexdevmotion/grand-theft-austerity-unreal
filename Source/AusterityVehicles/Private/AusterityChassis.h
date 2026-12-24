#pragma once

#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"
#include "AusterityChassis.generated.h"

struct FAusterityCarModel;

/** The rigid body of a car: a low box for the floor and sills, a tapered box for the bonnet and boot, one for the cabin. */
UCLASS()
class UAusterityChassis : public UPrimitiveComponent
{
	GENERATED_BODY()

public:
	UAusterityChassis();
	void Shape(const FAusterityCarModel& Model);
	virtual UBodySetup* GetBodySetup() override;
	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;
	virtual void OnCreatePhysicsState() override;

private:
	UPROPERTY(Transient) TObjectPtr<UBodySetup> Setup;
	FBox Box = FBox(FVector(-217, -82, 20), FVector(217, 82, 143));
	double Mass = 1000;
	/** kg m2 about forward, right and up. */
	FVector Inertia = FVector(400, 1500, 1700);
	/** Metres. */
	FVector Centre = FVector(0, 0, 0.55);
};
