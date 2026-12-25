#pragma once

#include "AusterityInterfaces.h"
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AusterityAudioProof.generated.h"

class FAusterityBusRecorder;
class UAusterityAudio;

/** A car with no body: the takes below say what its engine does. */
UCLASS(NotPlaceable, Transient)
class AAusterityAudioProofCar : public AActor, public IAusterityVehicle
{
	GENERATED_BODY()

public:
	AAusterityAudioProofCar();
	virtual FAusterityVehicleStatus VehicleStatus() const override { return Status; }
	virtual void SetDriveInput(const FAusterityDriveInput&) override {}
	virtual void SetDriver(EAusterityDriver Next, AActor*) override { Status.Driver = Next; }
	virtual void SetEngine(bool bOn) override { Status.bEngineOn = bOn; }
	virtual FTransform DoorStand(int32 Side) const override { return Seat(Side); }
	virtual void SetDoor(int32, float) override {}
	virtual void ApplyImpact(const FVector&, const FVector&, float) override {}
	virtual void Repair(float) override {}
	virtual FTransform Seat(int32 Side) const override { return FTransform(FVector(20, 36.0 * Side, 50)) * GetActorTransform(); }
	virtual FVector GetVelocity() const override { return GetActorForwardVector() * Status.SpeedKmh / 0.036; }

	void Go(float Kmh, float Rpm, int32 Gear, float Throttle, float Load, float Slip = 0);

	FAusterityVehicleStatus Status;

	UPROPERTY() bool bSiren = false;
	UPROPERTY() bool bHorn = false;
};

/**
 * Plays a written scene and records every bus to Saved/Audio/<take>, because nobody can listen at night.
 *
 *   Tools/audio/proof.sh [take ...]
 */
UCLASS(NotPlaceable, Transient)
class AAusterityAudioProof : public AActor
{
	GENERATED_BODY()

public:
	AAusterityAudioProof();
	/** Starts the takes named with -AudioProof=mix+drive. `listen` stages nothing and records the game as it is played. */
	static void Begin(UWorld& World);
	virtual void Tick(float Dt) override;

private:
	struct FStep
	{
		float At;
		FString Name;
		TFunction<void()> Do;
	};
	TArray<FString> Takes;
	FString Take;
	TArray<FStep> Steps;
	TArray<TPair<float, FString>> Marks;
	int32 Next = 0;
	float Clock = 0, Length = 0, Every = 0;
	bool bRecording = false;
	TFunction<void(float)> Always;
	TArray<TSharedPtr<FAusterityBusRecorder>> Recorders;

	UPROPERTY() TArray<TObjectPtr<AAusterityAudioProofCar>> Cars;
	UPROPERTY() TObjectPtr<AAusterityAudioProofCar> Mine;

	bool IsListening() const { return Take == TEXT("listen"); }
	void At(float Seconds, const TCHAR* Name, TFunction<void()> Do);
	void Write();
	void Start();
	void Finish();
	AAusterityAudioProofCar* Car(int32 Style, const FVector& Where, float Yaw = 0);
	void Listen(const FVector& Where, float Yaw = 0);
	UAusterityAudio* Audio() const;
};
