#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AusterityStreet.generated.h"

class UInstancedStaticMeshComponent;
class UPointLightComponent;
class USpotLightComponent;
class UStaticMesh;

/** One thing that shines. The nearest ones get a real light, the rest only their bright glass. */
struct FAusterityLamp
{
	FVector At = FVector::ZeroVector;
	FLinearColor Colour = FLinearColor::White;
	float Lumens = 1200;
	float Radius = 1400;
	/** Half angle of the cone. 0 shines all round. */
	float Cone = 0;
	float Shimmer = 0;
	/** Candles and fires keep burning in a blackout. */
	bool bMains = true;
	/** Indoors lamps burn all day. */
	bool bNightOnly = false;
	/** Candles: lit while the mains are down. */
	bool bBlackout = false;
	FName Prop;
};

/**
 * Street furniture, trees and lamps. Placed from Data/world/placements.json and lamps.json as instances.
 * A vehicle that hits a prop hard enough tears it out: the prop becomes a loose body and the vehicle pays for it in momentum.
 * Sends "prop_broken" with the prop's id and the energy in kJ.
 */
UCLASS()
class AUSTERITYWORLD_API AAusterityStreet : public AActor
{
	GENERATED_BODY()

public:
	AAusterityStreet();
	static AAusterityStreet* Get(const UObject* WorldContext);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Break one prop by id. Returns false when it is already down or unknown. */
	UFUNCTION(BlueprintCallable, Category = "Austerity") bool Break(FName Id, FVector Velocity);
	UFUNCTION(BlueprintCallable, Category = "Austerity") bool IsBroken(FName Id) const { return Broken.Contains(Id); }
	const TSet<FName>& BrokenProps() const { return Broken; }
	/** Every mesh this actor places. Held here so that they load with the level and are packaged with the game. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Austerity") TArray<TObjectPtr<UStaticMesh>> Kit;
	/** For loading a save. Breaks without a sound. */
	void RestoreBroken(const TArray<FName>& Ids);

private:
	struct FKind { float Energy; float Mass; };
	struct FPlace { FName Id; int32 Batch; int32 Item; };
	struct FBatch { TObjectPtr<UInstancedStaticMeshComponent> Mesh; TObjectPtr<UStaticMesh> Loose; FName Kind; TArray<FName> Ids; TArray<FTransform> Waiting; };

	int32 Batch(UStaticMesh* Mesh, FName Kind, bool bCollide);
	void Put(int32 BatchIndex, FName Id, const FTransform& Where);
	/** Hand every waiting transform to the engine at once. One at a time takes minutes. */
	void Flush();
	void LoadProps();
	void LoadLamps();
	void LoadScatter();
	void LoadClutter();
	void LoadFires();
	/** A fire goes out when the wreck or drum it burns in is knocked away. */
	void Quench(FName Prop);
	void LoadRides();
	void TurnRides();
	void HitProps();
	void ShareLights(float DeltaSeconds);
	static const FKind& KindOf(FName Kind);

	TArray<FBatch> Batches;
	TMap<const UPrimitiveComponent*, int32> BatchOf;
	TMap<FName, TArray<FPlace>> Places;
	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> Held;
	UPROPERTY() TArray<TObjectPtr<USpotLightComponent>> Spots;
	UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> Points;
	UPROPERTY() TArray<TObjectPtr<AActor>> Loose;
	TArray<FAusterityLamp> Lamps;
	TArray<int32> SpotLamp, PointLamp;
	TSet<FName> Broken;
	TMap<FName, int32> Fires;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Flames;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Smoke;
	struct FRide { FVector At; float Yaw = 0, Spin = 0; double Radius = 0; int32 Ring = 0, First = 0; FVector2f Bob = FVector2f::ZeroVector; bool bUpright = false; };
	TArray<FRide> Rides;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Turning;
	float RideClock = 0, RideSpeed = 1;
	TArray<TWeakObjectPtr<AActor>> Vehicles;
	float VehicleClock = 0, LightClock = 0;
};
