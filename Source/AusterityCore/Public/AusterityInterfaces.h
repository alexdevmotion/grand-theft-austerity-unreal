#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "AusterityInterfaces.generated.h"

class FJsonObject;

UINTERFACE(BlueprintType)
class AUSTERITYCORE_API UAusterityInteractable : public UInterface
{
	GENERATED_BODY()
};

/** Anything the player can use with E. */
class AUSTERITYCORE_API IAusterityInteractable
{
	GENERATED_BODY()

public:
	/** Where the prompt appears and how close the player must be. */
	virtual FVector InteractionPoint() const = 0;
	virtual float InteractionRadius() const { return 180.f; }
	/** Empty text means it cannot be used now. */
	virtual FText InteractionPrompt(const APawn* Player) const = 0;
	virtual void Interact(APawn* Player) = 0;
	/** Higher wins when several are in reach. The campaign objective uses 100. */
	virtual int32 InteractionPriority() const { return 0; }
};

UINTERFACE(BlueprintType)
class AUSTERITYCORE_API UAusterityVehicle : public UInterface
{
	GENERATED_BODY()
};

UENUM(BlueprintType)
enum class EAusterityDriver : uint8
{
	Nobody,
	Player,
	Civilian,
	Militia
};

/** Raw driver inputs. AI and replays use the same path as the player. */
USTRUCT(BlueprintType)
struct AUSTERITYCORE_API FAusterityDriveInput
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Steer = 0;
	/** For drivers other than the player, below 0 reverses. The player reverses by holding the brake at a standstill. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Throttle = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Brake = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Clutch = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bHandbrake = false;
	/** -1 down, +1 up, 0 none. Manual gearbox only. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Shift = 0;
	/** Keyboard input is ramped by the vehicle. Analogue input is used as given. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bDigital = false;
};

USTRUCT(BlueprintType)
struct AUSTERITYCORE_API FAusterityVehicleStatus
{
	GENERATED_BODY()

	/** Registration number in Data/vehicles/fleet.json. 31 is the Ministry van. */
	UPROPERTY(BlueprintReadOnly) int32 Style = 0;
	UPROPERTY(BlueprintReadOnly) float SpeedKmh = 0;
	UPROPERTY(BlueprintReadOnly) float Rpm = 0;
	UPROPERTY(BlueprintReadOnly) int32 Gear = 0;
	UPROPERTY(BlueprintReadOnly) float Throttle = 0;
	UPROPERTY(BlueprintReadOnly) float EngineLoad = 0;
	UPROPERTY(BlueprintReadOnly) float Slip = 0;
	/** 0 to 100. */
	UPROPERTY(BlueprintReadOnly) float Condition = 100;
	UPROPERTY(BlueprintReadOnly) float Fuel = 1;
	UPROPERTY(BlueprintReadOnly) bool bEngineOn = false;
	UPROPERTY(BlueprintReadOnly) bool bFlooded = false;
	/** 0 to 1 while somebody is repairing it. */
	UPROPERTY(BlueprintReadOnly) float Repair = 0;
	UPROPERTY(BlueprintReadOnly) EAusterityDriver Driver = EAusterityDriver::Nobody;
};

/** Where somebody is on the way into, out of or away from a vehicle. */
UENUM(BlueprintType)
enum class EAusterityBoarding : uint8
{
	/** The vehicle is still rolling. Stay where you are and watch it. */
	Stopping,
	/** Walk to Goal at Pace with your own movement and collision. The door is still shut. */
	Walking,
	/** Reach, step and sit. Progress runs 0 to 1. Put the body at Body every frame, without collision. */
	Entering,
	/** The same movement backwards. Progress runs 1 to 0. */
	Leaving,
	/** For the driver being pulled out. Progress runs 0 in the seat to 1 on the pavement. */
	Pulled
};

UENUM(BlueprintType)
enum class EAusterityBoardingEnd : uint8
{
	/** At the wheel. Attach yourself to the vehicle with your origin at Where. A player's controller already drives the vehicle. */
	Seated,
	/** Out, by the door. Detach, stand at Where and carry on. */
	Outside,
	/** Given up, or something got in the way. Stand at Where, which is on the ground outside unless you were leaving. */
	Cancelled
};

/** What a body must do this frame. The vehicle decides where it is, the body decides how that looks. */
USTRUCT(BlueprintType)
struct AUSTERITYCORE_API FAusterityBoardingPose
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) EAusterityBoarding Phase = EAusterityBoarding::Walking;
	/** Which door: -1 left, +1 right. The driver always sits on the left. */
	UPROPERTY(BlueprintReadOnly) int32 Side = -1;
	UPROPERTY(BlueprintReadOnly) FVector Goal = FVector::ZeroVector;
	/** cm/s. */
	UPROPERTY(BlueprintReadOnly) float Pace = 0;
	/** Between the feet when Seat is 0. When Seat is 1 the hips are 52 cm above it. */
	UPROPERTY(BlueprintReadOnly) FTransform Body;
	UPROPERTY(BlueprintReadOnly) float Progress = 0;
	/** 0 standing to 1 sitting. */
	UPROPERTY(BlueprintReadOnly) float Seat = 0;
	/** Outside handle or the edge of the open door, for the near hand, and how firmly it holds on. */
	UPROPERTY(BlueprintReadOnly) FVector Hand = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly) float Grip = 0;
	/** 0 to 1 while hauling the driver out. HaulTarget is the driver's chest. */
	UPROPERTY(BlueprintReadOnly) float Haul = 0;
	UPROPERTY(BlueprintReadOnly) FVector HaulTarget = FVector::ZeroVector;
};

UINTERFACE(BlueprintType)
class AUSTERITYCORE_API UAusterityPassenger : public UInterface
{
	GENERATED_BODY()
};

/** A body that can get into a vehicle. */
class AUSTERITYCORE_API IAusterityPassenger
{
	GENERATED_BODY()

public:
	/** Called once when a move begun with BeginBoarding, BeginLeaving, TakeSeat or a takeover ends. */
	virtual void BoardingEnded(AActor* Vehicle, EAusterityBoardingEnd End, const FTransform& Where) = 0;
};

class AUSTERITYCORE_API IAusterityVehicle
{
	GENERATED_BODY()

public:
	virtual FAusterityVehicleStatus VehicleStatus() const = 0;
	virtual void SetDriveInput(const FAusterityDriveInput& Input) = 0;
	virtual void SetDriver(EAusterityDriver Driver, AActor* DriverActor) = 0;
	virtual void SetEngine(bool bOn) = 0;
	/** Side is -1 for the left (driver) door and +1 for the right. */
	virtual FTransform DoorStand(int32 Side) const = 0;
	virtual FTransform Seat(int32 Side) const = 0;
	/** 0 closed, 1 open. */
	virtual void SetDoor(int32 Side, float Open) = 0;
	virtual void ApplyImpact(const FVector& Location, const FVector& Impulse, float Damage) = 0;
	virtual void Repair(float Amount) = 0;

	/**
	 * Get in at the wheel. The vehicle stops, picks a free door and the way round to it, and pulls out whoever is driving.
	 * Side prefers a door, 0 takes the nearest. False when it is too fast or nobody can get in, with a notice already shown.
	 */
	virtual bool BeginBoarding(AActor* Person, int32 Side = 0) { return false; }
	virtual bool BeginLeaving(AActor* Person, int32 Side = 0) { return false; }
	/** Change of mind while stopping or walking. Later it does nothing. */
	virtual void CancelBoarding(AActor* Person) {}
	/** Ask every frame while a move runs. False when Person is not on the move. */
	virtual bool BoardingPose(const AActor* Person, FAusterityBoardingPose& Out) const { return false; }
	/** Straight to the wheel with the doors shut. */
	virtual void TakeSeat(AActor* Person) {}
};

UINTERFACE(BlueprintType)
class AUSTERITYCORE_API UAusterityPerson : public UInterface
{
	GENERATED_BODY()
};

class AUSTERITYCORE_API IAusterityPerson
{
	GENERATED_BODY()

public:
	/** Cast id such as "ilie", "mara", "inspector". */
	virtual FName PersonId() const = 0;
	virtual float Health() const = 0;
	virtual bool IsDown() const = 0;
	virtual void Hurt(float Damage, const FVector& Direction, AActor* From) = 0;
	/** Named gesture from Data/people/gestures.json: "talk", "hand_over", "knock_pipe", "salute". */
	virtual void PlayGesture(FName Gesture, float Duration) = 0;
	virtual void LookAt(AActor* Target) = 0;
	virtual void WalkTo(const FVector& Destination, bool bRun) = 0;
};

UINTERFACE(BlueprintType)
class AUSTERITYCORE_API UAusterityPersistent : public UInterface
{
	GENERATED_BODY()
};

/** Anything a checkpoint must bring back exactly, such as a car with its damage or the player's health and clothes. */
class AUSTERITYCORE_API IAusterityPersistent
{
	GENERATED_BODY()

public:
	/** Story saves the pose. Write everything else that can have changed. */
	virtual void SaveState(FJsonObject& Out) const = 0;
	/** Missing or odd values must leave a usable actor. */
	virtual void LoadState(const FJsonObject& In) = 0;
};

UINTERFACE(BlueprintType)
class AUSTERITYCORE_API UAusterityPlayerBody : public UInterface
{
	GENERATED_BODY()
};

/** The player's pawn, for what moves it without input: checkpoints, lifts, an arrest. */
class AUSTERITYCORE_API IAusterityPlayerBody
{
	GENERATED_BODY()

public:
	/** Standing here at rest, out of any vehicle and back on their feet. Ground is under the soles. */
	virtual void PlaceOnFoot(const FVector& Ground, float Yaw) = 0;
	/** In the driver's seat with the doors shut, without the animation. */
	virtual void PlaceInVehicle(AActor* Vehicle) = 0;
	/** Walk to the driver's door and get in, as if the player had pressed F. */
	virtual void Board(AActor* Vehicle) { PlaceInVehicle(Vehicle); }
	/** Hold a thing in both hands. Null lets go. */
	virtual void Carry(AActor* Thing) {}
	/** Warm water: run faster for this long. */
	virtual void Warm(float Seconds) {}
};
