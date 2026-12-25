#pragma once

#include "CoreMinimal.h"
#include "AusterityCarTypes.h"
#include "Chaos/SimCallbackInput.h"
#include "Chaos/SimCallbackObject.h"
#include "CollisionQueryParams.h"
#include "PhysicsProxy/SingleParticlePhysicsProxyFwd.h"
#include "austerity_sim.h"

class UWorld;
class UPhysicalMaterial;

/** What the game thread asks of one car. Copied to the physics thread every frame. */
struct FAusterityCarControl
{
	int32 Car = INDEX_NONE;
	TSharedPtr<class FAusterityCarSim, ESPMode::ThreadSafe> Sim;
	Chaos::FSingleParticlePhysicsProxy* Proxy = nullptr;
	double Steer = 0, Throttle = 0, Brake = 0, Clutch = 0;
	double AidSteer = 0, AidTraction = 0, AidBrake = 0;
	uint32 Flags = 0;
	/** Counts of gear lever moves since the car was made. The physics thread takes the difference. */
	int32 ShiftsUp = 0, ShiftsDown = 0;
	float Front = 0, Rear = 0, Left = 0, Right = 0;
	float Fuel = 1;
	/** Overheated or flooded engines lose power, then stop. */
	float Health = 1;
	float Toe = 0;
	float Alignment[FAusterityCarFrame::MaxWheels] = {};
	float Tyres[FAusterityCarFrame::MaxWheels] = {};
	uint32 LostWheels = 0;
	/** Share of the car under water. */
	float Immersion = 0;
	/** Bumped by a reset, which starts the drivetrain afresh. */
	int32 Epoch = 0;
	/** Distant traffic samples the road less often around each wheel. */
	int32 RaysPerWheel = 7;
	bool bMayRest = false;
};

/** Standing water, in world centimetres. */
struct FAusterityPuddle
{
	FVector Centre = FVector::ZeroVector;
	float Radius = 0;
	/** Metres at the middle. */
	float Depth = 0;
};

/** What one step wants done to the body. Applied afterwards on one thread, because Chaos marks bodies dirty. */
struct FAusterityCarPush
{
	FVector Force = FVector::ZeroVector;
	FVector Torque = FVector::ZeroVector;
	bool bSleep = false;
	bool bPush = false;
};

/** Read-only road facts shared by every car. */
struct FAusterityRoad
{
	TMap<const UPhysicalMaterial*, uint8> Surfaces;
	TArray<FAusterityPuddle> Puddles;
	TMap<FIntPoint, TArray<int32>> Cells;
	static constexpr double Cell = 2000;

	float WaterAt(const FVector& Point, float Film) const;
};

/**
 * One car on the physics thread. Measures the road under each wheel, asks the Blood library for the
 * drivetrain and tyre forces, and applies them to the Chaos body.
 */
class FAusterityCarSim
{
public:
	FAusterityCarSim(const AusVehicleParams& InParams, const AusVehicleDerived& InDerived);

	void Step(const UWorld* World, const FAusterityRoad& Road, float Film, const Chaos::FRigidBodyHandle_Internal& Body,
		const FAusterityCarControl& Control, double Dt, FAusterityCarFrame& Out, FAusterityCarPush& Push);

	/** Hub position in the car's frame at a given compression, metres. */
	FVector Hub(int32 Wheel, double Compression) const;

	const AusVehicleParams Params;
	const AusVehicleDerived Derived;
	FCollisionQueryParams Query;
	FCollisionResponseParams Responses;

private:
	struct FWheel
	{
		double Compression = 0;
		double Ground = 0;
		double Rate = 0;
		bool bSeen = false;
		bool bEdge = false;
	};
	struct FTouch
	{
		bool bHit = false;
		FVector Point = FVector::ZeroVector;
		FVector Normal = FVector::UpVector;
		/** From the road to the hub through the point where the tyre really touches. */
		FVector Push = FVector::UpVector;
		double Needed = 0;
		uint8 Surface = AUS_SURFACE_ASPHALT;
	};

	FTouch Feel(const UWorld* World, const FAusterityRoad& Road, const FTransform& Pose, int32 Wheel, double Steer, int32 Rays) const;
	void Start();

	AusVehicleState State;
	AusVehicleOutput Output;
	AusVehicleContact Contact;
	AusDriverInput Input;
	FWheel Wheels[AUS_MAX_WHEELS];
	FVector LastVelocity = FVector::ZeroVector;
	double Still = 0;
	int64 Steps = 0;
	int32 ShiftsUp = 0, ShiftsDown = 0;
	int32 Epoch = 0;
	bool bStarted = false;
	bool bWarned = false;
};

struct FAusterityCarsInput : public Chaos::FSimCallbackInput
{
	TArray<FAusterityCarControl> Cars;
	TSharedPtr<const FAusterityRoad, ESPMode::ThreadSafe> Road;
	const UWorld* World = nullptr;
	/** Water film on open road, metres. */
	float Film = 0;

	void Reset()
	{
		Cars.Reset();
		Road.Reset();
		World = nullptr;
		Film = 0;
	}
};

struct FAusterityCarsOutput : public Chaos::FSimCallbackOutput
{
	TArray<FAusterityCarFrame> Cars;

	void Reset() { Cars.Reset(); }
	const FAusterityCarFrame* Find(int32 Car) const
	{
		return Cars.FindByPredicate([Car](const FAusterityCarFrame& Frame) { return Frame.Car == Car; });
	}
};

/** Runs every car at the fixed physics rate, whatever the frame rate. */
class FAusterityCarsCallback : public Chaos::TSimCallbackObject<FAusterityCarsInput, FAusterityCarsOutput>
{
private:
	virtual FName GetFNameForStatId() const override;
	virtual void OnPreSimulate_Internal() override;
};
