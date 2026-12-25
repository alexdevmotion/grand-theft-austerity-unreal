#pragma once

#include "CoreMinimal.h"
#include "AusterityEvents.h"
#include "AusterityState.h"
#include "Subsystems/WorldSubsystem.h"
#include "StoryRunner.generated.h"

class UAusterityStory;

/**
 * Plays the campaign the way a player would: goes to the marker, presses E, answers the papers, drives off.
 * It checks every stage on the way and writes a trace. The automation tests and the running game share it.
 * What it does not do like a player is listed in Shortcuts.
 */
class FStoryRunner
{
public:
	struct FOptions
	{
		bool bBlock = false;
		/** The outing to București ’89 instead: mend the riser, then find it in the campaign. */
		bool bThen = false;
		/** Dad, the red Dacia and one photograph instead. */
		bool bPortrait = false;
		/** The gauges from Scara B to Primăverii and one valve instead. */
		bool bHeat = false;
		/** The brakes of the yellow Dacia instead, from the pull to the red hubcap. */
		bool bGarage = false;
		/** Load the checkpoint from disk after every stage and compare. */
		bool bReload = false;
		/** Give up here, for a short run. */
		FName StopAt;
		/** Called on entering each stage. */
		TFunction<void(FName)> OnStage;
		/** Called when something is worth a picture. */
		TFunction<void(FName)> OnView;
	};

	FStoryRunner(UWorld* InWorld, const FOptions& InOptions);
	~FStoryRunner();

	/** False when the run is over. */
	bool Tick(float Seconds);
	bool Passed() const { return Failures.IsEmpty() && bFinished; }

	TArray<FString> Failures;
	/** One JSON object per line. */
	TArray<FString> Trace;
	TSet<FString> Shortcuts;
	TArray<FName> Heard;
	TArray<FName> Lines;

private:
	struct FStep
	{
		FString Name;
		TFunction<void()> Do;
		TFunction<bool()> Done;
		float Limit = 20;
	};
	TWeakObjectPtr<UWorld> World;
	FOptions Options;
	TArray<FStep> Steps;
	int32 Index = 0;
	bool bEntered = false;
	bool bFinished = false;
	float Spent = 0;
	double Clock = 0;
	double Note = 0, Aside = 0, Placed = -1, Kmh = 0;
	bool bBraking = false;
	int32 Tapped = 0;
	/** The red Dacia of the portrait. */
	TWeakObjectPtr<AActor> Gift;
	float Paced = 0;
	/** Metres left to the door when the second window shouted. */
	double Walked = -1;
	TSharedPtr<FJsonObject> Before;
	/** Puts whoever was teleported back where they were sent. */
	TFunction<void()> Hold;
	FVector Sent = FVector::ZeroVector;
	float Held = 0;

	void Script();
	void Add(const FString& Name, TFunction<void()> Do, TFunction<bool()> Done = nullptr, float Limit = 20);
	/** Walk or drive to a site and press E at the marker. */
	void AddUse(const FString& Name, FName Panel);
	void AddArrive(FName Stage, int32 Stars, int32 Lei);
	void AddReload(FName Stage);
	void AddHomecoming();
	/** Stand in front of what the ending has left behind and press E. */
	void AddVisit(FName Place, bool bExpected = true);
	void AddRiser();
	/** One shift, one spanner, one elbow. */
	void AddRepair();
	void AddPortrait();
	/** Follow the hot water to whoever has it. */
	void AddTrail();
	/** The neighbour at Scara B who wants to go to the TV tower. */
	void AddNeighbour();
	void AddGarage();
	void Traffic(bool bOn);
	/** Up to 50 km/h on the boulevard and a hard stop with the wheel held straight. Leaves the turn in degrees in Note, below 0 is left. */
	void AddBraking(const FString& Name, TFunction<void(double)> Judge);
	/** Read one gauge, by the id of its manhole. */
	void AddGauge(FName Node);
	/** The E a player would press here. */
	void PressUse(const FString& Name);
	void Check(bool bOk, const FString& What);
	void Record(const FString& What);
	void MoveOnFoot(const FVector& Ground, float Yaw = 0);
	void MoveCar(const FVector& Ground, float Yaw);
	bool Settled(float Seconds);
	void Send(const TCHAR* ActionJson);

	UAusterityStory* Story() const;
	UAusterityState* State() const;
	APawn* Player() const;
	void OnEvent(const FAusterityEvent& Event);
	void OnLine(const FAusterityLine& Line);
};

/** Runs the player above in the real game: -AusterityPlaythrough=city|block|1989|portrait|heat|garage [-AusterityReload] [-AusterityStopAt=stage] [-AusterityShots]. Join several with "+" to play them one after another. */
UCLASS()
class UAusterityPlaythrough : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float Seconds) override;
	virtual TStatId GetStatId() const override;

private:
	TSharedPtr<FStoryRunner> Runner;
	/** Still to play. */
	TArray<FString> Queue;
	bool bAllPassed = true;
	FString Folder;
	bool bShots = false;
	float ShotDue = -1;
	FString ShotName;
	float QuitIn = -1;

	void Play(const FString& Ending);
};
