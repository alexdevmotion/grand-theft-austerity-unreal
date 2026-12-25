#pragma once

#include "CoreMinimal.h"
#include "AusterityCar.h"
#include "AusteritySpring.h"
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
	/** The turntable's damaged car: lamps and glass gone where it was hit, without a sound. */
	void Exhibit(AAusterityCar& Car, bool bDented);
	/** Leave a wheel to roll away on its own. */
	void ShedWheel(AAusterityCar& Car, int32 Index, const FVector& Push);
	/** Open a rear door, the bonnet or the boot in the showroom, 0 to 1. */
	void OpenPanel(FName Name, float Open);
	const FAusterityCarMeshes* Sheet() const { return Meshes; }

	/** Centimetres, in the car's frame. */
	FVector DriverEye() const { return Eye; }
	FVector BonnetEye() const { return Bonnet; }
	/** How far below the horizon the front edge of the bonnet lies from there, in degrees. 0 when there is no bonnet. */
	double BonnetEdge() const { return BonnetFall; }
	UStaticMeshComponent* Part(FName Name) const { return Parts.FindRef(Name); }

private:
	UPROPERTY(Transient) TMap<FName, TObjectPtr<UStaticMeshComponent>> Parts;
	UPROPERTY(Transient) TMap<TObjectPtr<UMaterialInterface>, TObjectPtr<UMaterialInstanceDynamic>> Paints;
	UPROPERTY(Transient) TArray<TObjectPtr<USpotLightComponent>> Beams;
	/** Lamps and glass that can break, with their bit in FAusterityCarDamage. */
	struct FFragile { FName Part; FVector Centre; int32 Bit; bool bLamp; };
	TArray<FFragile> Fragile;
	/** Which lamps feed the two beams. */
	int32 HeadBits[2] = {0, 0};
	const FAusterityCarMeshes* Meshes = nullptr;
	TMap<FName, float> Shown;
	FVector Eye = FVector(5, -36, 116);
	FVector Bonnet = FVector(95, 0, 112);
	double BonnetFall = 0;
	/** Where each wheel is drawn at rest, and its compression there. */
	FVector WheelRest[FAusterityCarFrame::MaxWheels];
	float RestCompression[FAusterityCarFrame::MaxWheels] = {};
	FAusterityWheelFrame Dummy;
	float SpeedNeedle = 0, SpeedRate = 0, TachNeedle = 0, TachRate = 0;
	float WiperPhase = 0, BlinkPhase = 0, BeaconPhase = 0;
	/** The lever moves a moment after the hand decides. Along, across. */
	FVector2D Stick = FVector2D::ZeroVector;
	float ClutchFoot = 0;
	FAusteritySpring Dangle;
	FName Hanging, Bumpers[2];
	FBox BumperBox[2];
	float Glow = 0;
	bool bStandIn = true;

	UStaticMeshComponent* AddPart(AAusterityCar& Car, FName Name, UStaticMesh* Mesh, USceneComponent* Parent, const FVector& At);
	FName WheelName(int32 Index) const;
	/** Spawn a copy of a part, with its children, as a loose body. */
	AActor* Drop(AAusterityCar& Car, FName Name, const FVector& Push, float Mass);
	void AddStandIn(AAusterityCar& Car, const FAusterityCarModel& Model);
	void Clear();
	/** Set a scalar on every material of the car when it changes. */
	void Tell(FName Parameter, float Value);
};
