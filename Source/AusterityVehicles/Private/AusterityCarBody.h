#pragma once

#include "CoreMinimal.h"
#include "AusterityCar.h"
#include "Components/ActorComponent.h"
#include "AusterityCarBody.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class USpotLightComponent;
class UStaticMesh;
class UStaticMeshComponent;
struct FAusterityCarMeshes;
struct FAusterityCarModel;

/** Everything you see of a car: panels, wheels, doors, lamps, needles and wipers, put together from Data/vehicles/meshes.json. */
UCLASS()
class UAusterityCarBody : public UActorComponent
{
	GENERATED_BODY()

public:
	UAusterityCarBody();
	void Dress(AAusterityCar& Car, const FAusterityCarModel& Model);
	void Animate(AAusterityCar& Car, float Dt);
	void SetView(EAusterityView View);
	/** Bend and break what a hit reaches. Where and Push are in the car's frame. */
	void Crumple(AAusterityCar& Car, const FVector& Where, const FVector& Push, float Amount);
	void ShowDamage(AAusterityCar& Car);
	void Mend(AAusterityCar& Car);

	/** Centimetres, in the car's frame. */
	FVector DriverEye() const { return Eye; }
	FVector BonnetEye() const { return Bonnet; }
	UStaticMeshComponent* Part(FName Name) const { return Parts.FindRef(Name); }

private:
	UPROPERTY(Transient) TMap<FName, TObjectPtr<UStaticMeshComponent>> Parts;
	UPROPERTY(Transient) TMap<TObjectPtr<UMaterialInterface>, TObjectPtr<UMaterialInstanceDynamic>> Paints;
	UPROPERTY(Transient) TArray<TObjectPtr<USpotLightComponent>> Beams;
	const FAusterityCarMeshes* Meshes = nullptr;
	TMap<FName, float> Shown;
	FVector Eye = FVector(5, -36, 116);
	FVector Bonnet = FVector(95, 0, 112);
	/** Where each wheel is drawn at rest, and its compression there. */
	FVector WheelRest[FAusterityCarFrame::MaxWheels];
	float RestCompression[FAusterityCarFrame::MaxWheels] = {};
	FAusterityWheelFrame Dummy;
	float SpeedNeedle = 0, SpeedRate = 0, TachNeedle = 0, TachRate = 0;
	float WiperPhase = 0, BlinkPhase = 0;
	float Glow = 0;
	bool bStandIn = true;

	UStaticMeshComponent* AddPart(AAusterityCar& Car, FName Name, UStaticMesh* Mesh, USceneComponent* Parent, const FVector& At);
	void AddStandIn(AAusterityCar& Car, const FAusterityCarModel& Model);
	void Clear();
	/** Set a scalar on every material of the car when it changes. */
	void Tell(FName Parameter, float Value);
};
