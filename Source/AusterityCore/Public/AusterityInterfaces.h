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
	UPROPERTY(BlueprintReadOnly) EAusterityDriver Driver = EAusterityDriver::Nobody;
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
