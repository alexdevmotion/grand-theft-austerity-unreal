#pragma once

#include "CoreMinimal.h"
#include "AusterityCarTypes.generated.h"

/** Driving aids. They move the driver's own controls and never push the car. */
USTRUCT(BlueprintType)
struct AUSTERITYVEHICLES_API FAusterityAssists
{
	GENERATED_BODY()

	/** Less lock at speed and help with countersteer, 0 to 1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Steering = 0.6f;
	/** Eases the throttle when the driven wheels spin. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Traction = 0.3f;
	/** Eases the brake when a wheel locks. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Brakes = 0.7f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bManualGearbox = false;
	/** With the manual gearbox: the driver also works the clutch, and can stall. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bManualClutch = false;
	/** Analogue stick. 1 is linear, above 1 is finer around the centre. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float SteerCurve = 1.55f;
};

/** Damage with a direction. Each value is 0 (sound) to 1. */
USTRUCT(BlueprintType)
struct AUSTERITYVEHICLES_API FAusterityCarDamage
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Front = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Rear = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Left = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Right = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Roof = 0;
	/** Litres of coolant left, as a share of full. Falls when the radiator is holed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Coolant = 1;
	/** 0 cold, 0.5 normal, 1 boiling. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Temperature = 0;
	/** Bent track rod: the rack's straight-ahead moves by this many radians. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Toe = 0;
	/** Bent wheels and arms, one per wheel, radians of steer at that wheel. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<float> Alignment;
	/** 0 sound to 1 flat, one per wheel. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<float> Tyres;
	/** Wheels torn off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 LostWheels = 0;
	/** Lamps out: bit per lamp in the order of ELamp in the car body. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 LampsOut = 0;
	/** Glass gone: bit per pane. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 GlassOut = 0;

	float Worst() const { return FMath::Max(FMath::Max(Front, Rear), FMath::Max3(Left, Right, Roof)); }
};

/** One wheel as the physics step left it. Lengths in metres, angles in radians, forces in newtons. */
struct FAusterityWheelFrame
{
	float Compression = 0;
	float Steer = 0;
	float Angle = 0;
	float Speed = 0;
	float Load = 0;
	float SlipRatio = 0;
	float SlipAngle = 0;
	float Saturation = 0;
	float Aquaplane = 0;
	uint8 Surface = 0;
	bool bGrounded = false;
	/** Climbing or dropping off an edge, such as a kerb. */
	bool bEdge = false;
	FVector3f Contact = FVector3f::ZeroVector;
};

/** One car after one physics step, sent to the game thread. */
struct FAusterityCarFrame
{
	static constexpr int32 MaxWheels = 6;

	int32 Car = INDEX_NONE;
	int64 Step = 0;
	double Time = 0;
	FVector Position = FVector::ZeroVector;
	FQuat Rotation = FQuat::Identity;
	/** Metres and radians per second, in the car's own axes: forward, right, up. */
	FVector3f Velocity = FVector3f::ZeroVector;
	/** Roll (right side down), pitch (nose up), yaw (right). */
	FVector3f Spin = FVector3f::ZeroVector;
	/** What the driver feels, m/s2: forward, right, up, gravity included. */
	FVector3f Felt = FVector3f::ZeroVector;
	float Rpm = 0;
	float Clutch = 0;
	float Throttle = 0;
	float Brake = 0;
	/** Rack, -1 to 1. */
	float Steer = 0;
	float EngineTorque = 0;
	float EngineLoad = 0;
	float Boost = 0;
	float Slip = 0;
	float SteerFeedback = 0;
	/** Lean of the load on the roof, m/s2: forward, right. */
	float CargoX = 0, CargoY = 0;
	int32 Gear = 0;
	int32 WheelCount = 4;
	bool bShifting = false;
	bool bEngineOn = false;
	bool bStalled = false;
	bool bAsleep = false;
	FAusterityWheelFrame Wheels[MaxWheels];
};
