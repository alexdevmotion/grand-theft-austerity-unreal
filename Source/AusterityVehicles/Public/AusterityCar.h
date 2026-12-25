#pragma once

#include "CoreMinimal.h"
#include "AusterityCarTypes.h"
#include "AusterityInterfaces.h"
#include "GameFramework/Pawn.h"
#include "AusterityCar.generated.h"

struct FAusterityCarControl;
struct FAusterityCarModel;
class FAusterityCarSim;
class UAusterityCarBody;
class UAusterityCarCamera;
class UAusterityCarMirrors;
class UAusterityChassis;

UENUM(BlueprintType)
enum class EAusterityView : uint8
{
	Chase,
	Cockpit,
	Bonnet
};

/** Which way a turn signal blinks. */
UENUM(BlueprintType)
enum class EAusterityIndicator : uint8
{
	Off,
	Left,
	Right,
	Hazard
};

DECLARE_MULTICAST_DELEGATE_FourParams(FAusterityCarHit, const FVector& /*Where*/, const FVector& /*Impulse N s*/, float /*Severity 0-1*/, AActor* /*Other*/);

/**
 * A car: one Chaos body, wheels that feel the road, and the Blood library for the drivetrain and tyres.
 * Players, traffic, the Militia and recorded inputs all drive it through SetDriveInput.
 */
UCLASS()
class AUSTERITYVEHICLES_API AAusterityCar : public APawn, public IAusterityVehicle, public IAusterityPersistent
{
	GENERATED_BODY()

public:
	AAusterityCar();

	/** Registration number in Data/vehicles/fleet.json. Set before BeginPlay, or call SetStyle. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Austerity") int32 Style = 0;
	/** Tells cars that share a style apart: "cruiser" and "patrol" for the Militia, "prize" for the family. Empty is the plain car. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Austerity") FString Edition;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Austerity") FAusterityAssists Assists;
	UPROPERTY(BlueprintReadOnly, Category = "Austerity") FAusterityCarDamage Damage;
	/** The story's Dacia and the family car never leave with the traffic. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Austerity") bool bKeep = false;
	/** On the turntable: nobody drives it and nothing happens to it. */
	bool bExhibit = false;

	UFUNCTION(BlueprintCallable, Category = "Austerity") void SetStyle(int32 NewStyle);
	const FAusterityCarModel& Model() const;

	// IAusterityVehicle
	virtual FAusterityVehicleStatus VehicleStatus() const override;
	virtual void SetDriveInput(const FAusterityDriveInput& Input) override;
	virtual void SetDriver(EAusterityDriver NewDriver, AActor* DriverActor) override;
	virtual void SetEngine(bool bOn) override;
	virtual FTransform DoorStand(int32 Side) const override;
	/** The driver's hip point. Side -1 is the wheel, +1 the passenger. */
	virtual FTransform Seat(int32 Side) const override;
	virtual void SetDoor(int32 Side, float Open) override;
	virtual void ApplyImpact(const FVector& Location, const FVector& Impulse, float DamageAmount) override;
	virtual void Repair(float Amount) override;
	virtual bool BeginBoarding(AActor* Person, int32 Side = 0) override;
	virtual bool BeginLeaving(AActor* Person, int32 Side = 0) override;
	virtual void CancelBoarding(AActor* Person) override;
	virtual bool BoardingPose(const AActor* Person, FAusterityBoardingPose& Out) const override;
	virtual void TakeSeat(AActor* Person) override;

	// IAusterityPersistent
	virtual void SaveState(FJsonObject& Out) const override;
	virtual void LoadState(const FJsonObject& In) override;

	/** What the physics step last measured, at the moment shown on screen. */
	const FAusterityCarFrame& Frame() const { return Shown; }
	bool IsHandbrakeOn() const { return bHandbrake; }
	float DoorOpen(int32 Side) const { return Doors[Side > 0 ? 1 : 0]; }
	AActor* DriverActor() const { return DriverRef.Get(); }
	UAusterityCarBody* Body() const { return Dress; }
	UAusterityCarCamera* CarCamera() const { return Camera; }
	FVector ForwardVelocity() const;

	/** Stand the car still on its wheels at a place, undamaged state kept. */
	UFUNCTION(BlueprintCallable, Category = "Austerity") void Place(const FTransform& Where);

	UFUNCTION(BlueprintCallable, Category = "Austerity") void SetView(EAusterityView NewView);
	EAusterityView View() const { return CurrentView; }

	UPROPERTY(BlueprintReadWrite, Category = "Austerity") bool bHeadlamps = false;
	UPROPERTY(BlueprintReadWrite, Category = "Austerity") bool bWipers = false;
	UPROPERTY(BlueprintReadWrite, Category = "Austerity") bool bHorn = false;
	UPROPERTY(BlueprintReadWrite, Category = "Austerity") bool bSiren = false;
	UPROPERTY(BlueprintReadWrite, Category = "Austerity") EAusterityIndicator Indicator = EAusterityIndicator::Off;
	/** 0 clear to 1 misted over, inside of the windscreen. */
	UPROPERTY(BlueprintReadWrite, Category = "Austerity") float Mist = 0;
	/** Litres are a share of the tank here, 0 to 1. */
	UPROPERTY(BlueprintReadWrite, Category = "Austerity") float Fuel = 1;

	FAusterityCarHit OnHit;

	/** Share of the car under water, 0 to 1. */
	float Submerged() const { return Immersion; }
	bool NeedsRepair() const;
	/** Can somebody stand by one of the front doors? */
	bool HasFreeDoor(const AActor* Who) const;
	/** Work on the car for this long. Everything is straight once the time adds up to Seconds. */
	void Mend(float Dt, float Seconds);
	/** 0 to 1 while somebody is working on it. */
	float RepairProgress() const { return Mending; }
	/** The breakdown lorry puts the same car, with its dents, on its wheels at a place. */
	void Tow(const FTransform& Where, const TCHAR* Why = nullptr);

	// For UAusterityVehicleWorld.
	int32 SimId() const { return Id; }
	bool PrepareControl(FAusterityCarControl& Out);
	void Receive(const FAusterityCarFrame& From, const FAusterityCarFrame* To, float Alpha);

	// APawn
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float Dt) override;
	virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void UnPossessed() override;
	virtual void CalcCamera(float Dt, FMinimalViewInfo& Out) override;
	virtual FVector GetVelocity() const override;

private:
	UPROPERTY() TObjectPtr<UAusterityChassis> Chassis;
	UPROPERTY() TObjectPtr<UAusterityCarBody> Dress;
	UPROPERTY() TObjectPtr<UAusterityCarCamera> Camera;
	UPROPERTY() TObjectPtr<UAusterityCarMirrors> Mirrors;

	TSharedPtr<FAusterityCarSim, ESPMode::ThreadSafe> Sim;
	TSharedPtr<class FAusterityTransfer> Transfer;
	/** World time when the player first asked for the own car, and when last. Asking again does not start the wait again. */
	double FirstAsked = -100, LastAsked = -100;
	FAusterityCarFrame Shown;
	FAusterityDriveInput Drive;
	FAusterityDriveInput Keys;
	TWeakObjectPtr<AActor> DriverRef;
	EAusterityDriver Driver = EAusterityDriver::Nobody;
	EAusterityView CurrentView = EAusterityView::Chase;
	bool bEyes = false;
	float Doors[2] = {0, 0};
	float DoorGoal[2] = {0, 0};
	float ParkedFor = 0;
	float Immersion = 0;
	/** Seconds in the water, stuck in it, breathing it and drying out. */
	float Wading = 0, Stranded = 0, Gulp = 0, Drying = 0;
	/** The last dry places, oldest first. */
	TArray<FTransform> Ashore;
	float Mending = 0, LastMend = -10;
	float Thump = 0, Rattle = 0;
	uint64 LargeMotor = 0, SmallMotor = 0;
	float LastHit = -10;
	int32 Id = 0;
	int32 Epoch = 0;
	int32 ShiftsUp = 0, ShiftsDown = 0;
	bool bEngine = false;
	bool bFlooded = false;
	bool bHandbrake = true;
	bool bHornWas = false, bSirenWas = false;
	EAusterityIndicator IndicatorWas = EAusterityIndicator::Off;
	/** Wheels on an edge, a rail or a pothole in the last frame. */
	uint32 Crossing = 0;
	float LastJoint = 0;
	float NextShift = 0;

	void ReadPlayer();
	void MoveDoors(float Dt);
	void EndTransfer(EAusterityBoardingEnd End);
	void ReleaseDriver();
	void Tell(AActor* Person, EAusterityBoardingEnd End, const FTransform& Where);
	void Notice(const TCHAR* Text) const;
	FTransform SeatOrigin() const;
	void Wear(float Dt);
	void LendEyes(bool bOn);
	void Signal();
	void Swim(float Dt);
	void HurtWheel(int32 Wheel, float Amount, const FVector& Push);
	void Rumble(float Dt);
	UFUNCTION() void OnBodyHit(UPrimitiveComponent* Mine, AActor* Other, UPrimitiveComponent* Theirs, FVector Impulse, const FHitResult& Hit);
};
