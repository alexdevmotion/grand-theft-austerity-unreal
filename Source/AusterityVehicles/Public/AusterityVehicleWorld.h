#pragma once

#include "CoreMinimal.h"
#include "AusterityCarTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "AusterityVehicleWorld.generated.h"

struct AusVehicleParams;
struct AusVehicleDerived;
struct FAusterityRoad;
struct FAusterityCarsOutput;
class AAusterityCar;
class FAusterityCarsCallback;

/** Everything about one registration that does not change while driving. */
struct AUSTERITYVEHICLES_API FAusterityCarModel
{
	int32 Style = 0;
	FString Name;
	/** Overall size, metres: length, width, height. */
	FVector Size = FVector(4.34, 1.64, 1.43);
	/** Height of a seated person's hips above their own origin, metres. */
	static constexpr double Hip = 0.52;
	/** Driver's hips, metres, in the car's frame (forward, right, up). The passenger seat mirrors it. */
	FVector Seat = FVector(0.1, -0.37, 0.45);
	/** Middle of the door opening along the car, and where a person stands beside it, metres. */
	double DoorX = -0.29;
	double DoorWidth = 0.95;
	double DoorHinge = 0.4;
	double Stand = 1.33;
	bool bHeavy = false;
	TSharedPtr<const AusVehicleParams, ESPMode::ThreadSafe> Params;
	TSharedPtr<const AusVehicleDerived, ESPMode::ThreadSafe> Derived;
	/** False while the numbers come from the built-in stand-in. */
	bool bFromFleet = false;
};

/** Runs the physics of every AAusterityCar in the world and keeps the shared road facts. */
UCLASS()
class AUSTERITYVEHICLES_API UAusterityVehicleWorld : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static constexpr int32 FleetCount = 32;
	static constexpr int32 MinistryVan = 31;

	static UAusterityVehicleWorld* Get(const UObject* WorldContext);
	static const FAusterityCarModel& Model(int32 Style);

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	/** Spawn a car with its wheels on the ground below Place. */
	UFUNCTION(BlueprintCallable, Category = "Austerity") AAusterityCar* SpawnCar(int32 Style, const FTransform& Place);

	void Add(AAusterityCar* Car);
	void Remove(AAusterityCar* Car);

	/** Standing water, metres deep in the middle. Add rain through UAusterityState::Rain. */
	UFUNCTION(BlueprintCallable, Category = "Austerity") void AddPuddle(const FVector& Centre, float RadiusCm, float DepthM);
	UFUNCTION(BlueprintCallable, Category = "Austerity") void ClearPuddles();
	/** Water film on open road, metres. Below 0 it follows the weather. */
	float FilmOverride = -1;

	/** Deep water: rivers, lakes and the reservoir. The top of the box is the surface. Meshes named water_* are found on their own. */
	void AddWater(const FBox& Where) { Water.Add(Where); }
	/** Centimetres of water over a point. 0 on dry land. */
	float WaterDepth(const FVector& Point) const;

	/** A free place for a car at the kerb near a point, or beside it where there is no road. */
	bool FindParking(const FVector& Near, const AAusterityCar& Car, FTransform& Out) const;
	/** The player asks for their car: the story's, or the last one they drove. Bound to T. */
	UFUNCTION(BlueprintCallable, Category = "Austerity") bool CallCar(APawn* Player);
	/** The car the player drove last, or the story's. */
	AAusterityCar* PlayerCar() const;
	/** Seconds of holding the key to repair a car. Better files and a spanner make it shorter. */
	UPROPERTY(BlueprintReadWrite, Category = "Austerity") float RepairSeconds = 2.5f;
	void NoteDriven(AAusterityCar* Car);

	/** Called for every physics step of every car, in order, on the game thread. */
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnCarStep, const FAusterityCarFrame&);
	FOnCarStep OnCarStep;

	const TArray<TObjectPtr<AAusterityCar>>& Cars() const { return Fleet; }

private:
	struct FPending;
	FAusterityCarsCallback* Callback = nullptr;
	FDelegateHandle PreTick, PostTick;
	TSharedPtr<FAusterityRoad, ESPMode::ThreadSafe> Road;
	TSharedPtr<FPending> Pending;
	UPROPERTY(Transient) TArray<TObjectPtr<AAusterityCar>> Fleet;
	TWeakObjectPtr<AAusterityCar> LastDriven;
	AAusterityCar* InReach(const APawn& Body) const;
	void ListenForService();
	/** Why T brings no car now, such as an event that must be left first. Empty when it may. */
	FString CallRefusal;
	/** The car a single press set the spanner to. */
	TWeakObjectPtr<AAusterityCar> OnTheJack;
	TArray<FBox> Water;
	/** Kerb lanes near the player are looked up here. Centimetres and yaw. */
	struct FKerb { FVector Place; float Yaw; };
	mutable TArray<FKerb> Kerbs;
	mutable bool bKerbs = false;
	bool bCallWas = false;
	int32 KnownMaterials = 0;
	int32 KnownWater = 0;
	double NextSurvey = 0;

	void BeforePhysics(class FPhysScene_Chaos* Scene, float Dt);
	void AfterPhysics(class FChaosScene* Scene);
	void SurveyMaterials();
	void SurveyWater();
	/** The call key: hold it by a car to repair, press it elsewhere to have the car brought. */
	void Serve(float Dt);
	void Unhook();
};
