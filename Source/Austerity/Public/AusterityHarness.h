#pragma once

#include "CoreMinimal.h"
#include "AusterityEvents.h"
#include "Containers/Ticker.h"
#include "Dom/JsonObject.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "AusterityHarness.generated.h"

class ACameraActor;

/**
 * Plays the game from a JSON script: real key events, teleports, an automatic driver, scripted cameras, screenshots,
 * expectations and per-frame timings. docs/testing.md lists the steps.
 *
 *   -AusterityPlay=<script>    play a script, then quit with exit code 1 if anything failed
 *   -AusterityPerf=<route>     the same, for a route in Tests/perf
 *   -AusterityCheck            start, look for missing data, classes and the sim library, take a picture, quit
 *   -AusterityOut=<folder>     where results go (default Saved/Harness/<name>)
 *
 * A script is a path, or a name in Tests/functional or Tests/perf.
 */
UCLASS()
class AUSTERITY_API UAusterityHarness : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UAusterityHarness* Get(const UObject* WorldContext);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Start a script. Returns false if it cannot be read. */
	bool Play(const FString& Script);
	void Stop();
	bool IsRunning() const { return Running; }
	const TArray<FString>& Problems() const { return Failures; }
	FString Output() const { return OutDir; }

private:
	struct FFrame
	{
		float Time, Frame, Game, Render, Rhi, Gpu, Speed, ScreenFraction;
		uint32 MemoryMb, FreeMb, SwapMb;
		uint64 SwapIoMb;
		int32 Draws, Primitives;
		FVector Ref;
		int16 Segment;
	};
	struct FHeard
	{
		FName Name, Id;
		double Value = 0;
	};

	bool Running = false;
	bool QuitWhenDone = false;
	FString Name, OutDir;
	TArray<TSharedPtr<FJsonValue>> Steps;
	TSharedPtr<FJsonObject> Step;
	int32 Index = -1;
	double StepStart = 0, ScriptStart = 0, LastTime = 0, Limit = 600;
	/** Loading has its own limit and does not count against the script. */
	double LoadStart = 0, LoadLimit = 1800, LoadSeconds = 0, UpAt = 0;
	/** The script asked to end at its first failure. */
	bool bStrict = false;
	int32 Calm = 0;
	bool Loading = false;
	TWeakObjectPtr<const UWorld> LoadedWorld, Leaving;
	bool StepBegun = false;
	TArray<FString> Failures, Log;
	TArray<FFrame> Frames;
	TArray<FString> Segments;
	TArray<FHeard> Heard;
	TSet<FKey> Down;
	FTSTicker::FDelegateHandle Ticker;
	FDelegateHandle EventHandle;

	/** Automatic driver and camera path, in Unreal centimetres. */
	TArray<FVector> Path;
	double Along = 0, Reached = 0;
	/** Seconds without progress on the way, and seconds standing still. */
	double StuckFor = 0, StillFor = 0;
	/** Seconds left of backing away from an obstacle. */
	double Backing = 0;
	int32 Tries = 0;
	bool bStopping = false;
	/** How far the automatic driver goes round something, to the right of its path. */
	double Swerve = 0;
	/** Which key of a fight is down, and for how much longer. */
	int32 Move = -1;
	double MoveLeft = 0;
	FKey MoveKey;
	TWeakObjectPtr<ACameraActor> Camera;
	FVector StepOrigin = FVector::ZeroVector;

	bool Tick(float Dt);
	void Finish();
	void Fail(const FString& Why);
	void Note(const FString& What);

	void Begin();
	/** True when the step is over. */
	bool Run(double Elapsed, double Dt);
	bool Meets(const FJsonObject& Want, FString& Why) const;
	void Record(double Now, double Dt);
	void WriteResults();
	void Check();

	/** The nearest one still standing with an id from "people". */
	AActor* Opponent(const FJsonObject& Who) const;
	void Press(const FKey& Key, bool bDown);
	void Axis(const FKey& Key, float Value, double Dt);
	void Steer(class IAusterityVehicle& Car, const struct FAusterityDriveInput& Input, double Dt);
	void ReleaseAll();
	void Teleport(const FJsonObject& Where);
	void MoveBeside(const FString& Driver, int32 Side);
	void Shot(const FString& Label);
	bool BuildPath(const FJsonObject& From);
	FTransform PathAt(double Distance, double& Total) const;
	void DriveAlong(double Dt, double Kmh);
	void GoRound(const AActor& Parked, const FVector& From);
	void FlyAlong(double Dt, const FJsonObject& How);
	AActor* Vehicle() const;
	AActor* PlayerActor() const;
};
