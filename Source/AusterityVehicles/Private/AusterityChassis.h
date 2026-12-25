#pragma once

#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"
#include "AusterityChassis.generated.h"

struct FAusterityCarModel;

/** The rigid body of a car: the two hulls from meshes.json, one up to the waist and one for the cabin. Three boxes where there is no mesh. */
UCLASS()
class UAusterityChassis : public UPrimitiveComponent
{
	GENERATED_BODY()

public:
	UAusterityChassis();
	/** Hulls are corner points in the car's frame, centimetres. */
	void Shape(const FAusterityCarModel& Model, TConstArrayView<TArray<FVector>> Hulls = {});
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
