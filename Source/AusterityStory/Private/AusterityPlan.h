#pragma once

#include "CoreMinimal.h"
#include "AusterityState.h"
#include "PlanArchive.h"
#include "StoryJson.h"
#include "StoryPlaces.h"
#include "Subsystems/WorldSubsystem.h"
#include "AusterityPlan.generated.h"

class AAusterityStoryPoint;
class AAusterityStoryProp;
class FLifeGame;
class UAusterityLife;
class UAusterityStory;
struct FAusterityEvent;

/** One passenger seat and three fares in a row. The next one steps up while the last one is still getting out. */
class FPlanCab
{
public:
	struct FFare
	{
		TWeakObjectPtr<AActor> Body;
		FVector Home = FVector::ZeroVector;
		bool bAway = false;
	};
	enum class EStep : uint8 { Idle, Out, In };

	EStep Step = EStep::Idle;
	/** Index of the fare in the front seat, or none. */
	int32 Seated = INDEX_NONE;
	TArray<FFare> Fares;
	float Left = 0;
	bool bDoor = false;
	bool IsBusy() const { return Step != EStep::Idle; }
};

/**
 * Planul cincinal and the errands around it: five jobs, eight lost tapes, the cinema by the Palace, the certificate of
 * existence, the midnight circuit and the rumours. It runs in every session and keeps its archive in the Profile slot.
 */
UCLASS()
class UAusterityPlan : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static constexpr double BayRadius = 9, BoardingSpeed = 1.8, GateRadius = 12;

	static UAusterityPlan* Get(const UObject* Context);
	virtual void OnWorldBeginPlay(UWorld& World) override;
	virtual void Deinitialize() override;
	virtual void Tick(float Seconds) override;
	virtual TStatId GetStatId() const override;

	/** A new session. The archive comes back from the profile, the street is set again unless there is no city. */
	void Open(bool bCity);

	FPlanArchive Archive;
	/** 0 to 3 papers of Dosar cu șină. */
	int32 File = 0;
	/** Best midnight circuit, seconds, or 0. */
	double Circuit = 0;

	/** Put a job, a tape, "cinema", "file" or "circuit" on the GPS. None clears it. */
	void Track(FName Target);
	FName Tracked() const { return Pinned; }
	/** Stand at the job's kerb with the car it suggests, as the menu does. */
	bool QuickStart(FName Job);
	/** E at an office. */
	bool Begin(FName Job);
	void Cancel(const FString& Why = FString());
	/** The midnight circuit, from its flag. */
	bool StartCircuit();
	/** The driver used the horn. */
	void Horn();
	bool IsBusy() const { return Run.IsSet() || Racing >= 0 || Reel.IsSet(); }
	/** Why nothing can start here now, or nothing. */
	bool IsRestricted() const;
	TOptional<FAusterityObjective> Status() const;
	/** For the campaign's save. */
	void SaveProfile();

	struct FRun
	{
		FName Job;
		int32 Index = 0;
		double Time = 0;
		bool bStarted = false;
		double Penalty = 0;
		double Tape = 100;
		/** Condition of the car last frame, to charge for new dents. */
		double Condition = 100;
		FPlanRun Recording;
	};
	const TOptional<FRun>& Ride() const { return Run; }
	int32 RaceGate() const { return Racing; }
	/** Lei the taxi has earned so far. */
	int32 Tips() const;
	/** Where the current job, tape or race wants the player. */
	TOptional<FVector> Goal() const;

private:
	struct FJob
	{
		FName Id;
		FString Name, Start, Scrap, Said, Label;
		FStoryPose Office, Goal;
		bool bCar = false;
		int32 Fee = 0;
		double Limit = 0;
		TArray<FVector> Route;
	};
	struct FTape
	{
		int32 Number = 0;
		FString Label, Clue, Voice, Transcript, English;
		FStoryPose At;
		FVector Near = FVector::ZeroVector;
	};
	struct FFareStop
	{
		FVector At, Stand;
		FString Line;
	};
	struct FReel
	{
		int32 Tape = 0;
		bool bWall = false;
		/** The tracking is off until it is brought to 0. */
		bool bTuning = false;
		int32 Offset = 0;
		double Centred = 0;
		double Age = 0;
		double Shown = 0;
		int32 Revision = 0;
	};

	TArray<FJob> Jobs;
	TArray<FTape> Tapes;
	TArray<FFareStop> Stops;
	TArray<double> Splits;
	FTape Zero;
	FStoryPose Projector, Booth;
	TArray<FVector> Race;
	FStoryPose Windows[2];

	bool bOpen = false;
	FName Pinned;
	TOptional<FRun> Run;
	TOptional<FReel> Reel;
	int32 Racing = -1;
	double RaceTime = 0;
	/** The job this session was opened for. */
	FName Quick;
	double RetryUntil = 0;
	double Now = 0;
	double Fast = 0;
	int32 SavedRevision = 0;
	int32 LastTape = 0;
	TArray<double> Horns;
	double FruitAt = -30, BannerAt = -30;
	double ReceiptUntil = 0;
	FPlanCab Cab;

	UPROPERTY() TArray<TObjectPtr<AActor>> Set;
	UPROPERTY() TMap<int32, TObjectPtr<AAusterityStoryProp>> Crates;
	UPROPERTY() TArray<TObjectPtr<AAusterityStoryProp>> Gates;
	UPROPERTY() TObjectPtr<AAusterityStoryProp> Rival;
	UPROPERTY() TObjectPtr<AAusterityStoryProp> Wall;
	TWeakObjectPtr<AActor> Lent;

	UAusterityState* State() const { return UAusterityState::Get(this); }
	UAusterityLife* Life() const;
	UAusterityStory* Story() const;

	void Read();
	void Build();
	void Clear();
	void OnHorn(const FAusterityEvent& Event);
	void OnTrack(const FAusterityEvent& Event);
	void OnPanelAction(FName Panel, const FString& ActionJson);
	void OnUse();
	void BindKeys();
	bool bKeysBound = false;

	const FJob* Job(FName Id) const;
	const FTape* Tape(int32 Number) const;
	/** The office in reach, on foot or from the car it needs. */
	const FJob* Near() const;
	FString Blocked(const FJob& At) const;
	bool AtCircuit() const;

	void Finish(FName Id, double Value);
	void TickRun(float Seconds);
	void Damage(double Amount);
	void ShowGate(const FVector& At, const FVector& Next, const FString& Label, const FLinearColor& Colour, bool bBay);
	void HideGates();
	FTransform Pace(double Time) const;
	void MoveRival();

	bool TickCab(float Seconds);
	void MeetFare();
	void Strand(const TCHAR* Why);
	void ResetCab();
	void WalkFares();

	void PlayTape(int32 Number);
	void Screen();
	void Eject();
	void Adjust(int32 Step);
	void TickReel(float Seconds);
	void PresentReel();
	StoryJson::FObject ReelModel() const;

	void Stamp(int32 Window);

	/** The first time the lights of Obor come back, the camera shows the eight storeys that are out of the picture at the switchboard. */
	void TickReveal(float Seconds);
	void EndReveal();
	TWeakObjectPtr<class ACameraActor> Eye;
	/** Seconds since the lights came on, or below zero. */
	double Revealed = -1;
	FRotator Glance;
	bool bHandsOff = false;

	double Metres(const FVector& To) const;
	double Speed() const;
	void Toast(const FString& Text, float Seconds = 2.7f) const;
	void Cue(const TCHAR* Id) const;
	void Say(const FString& SpeakerAndText) const;
	void Honk(int32 Style);
};
