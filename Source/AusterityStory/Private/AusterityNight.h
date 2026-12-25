#pragma once

#include "CoreMinimal.h"
#include "AusterityInterfaces.h"
#include "AusterityState.h"
#include "StoryActors.h"
#include "StoryPlaces.h"
#include "Subsystems/WorldSubsystem.h"
#include <austerity_sim.h>
#include "AusterityNight.generated.h"

class UAusterityLife;
class UAusterityStory;
struct FAusterityEvent;

/** A floating loudspeaker at Portul Liber. Any emitter lights it up. */
UCLASS(NotBlueprintable, NotPlaceable)
class AAusterityLamp : public AAusterityStoryProp, public IAusterityPerson
{
	GENERATED_BODY()

public:
	void Build(int32 InIndex);
	void Light();
	int32 Index = 0;
	bool bLit = false;
	TFunction<void(AAusterityLamp*)> OnStruck;

	virtual FName PersonId() const override { return TEXT("speaker"); }
	virtual float Health() const override { return bLit ? 0 : 100; }
	virtual bool IsDown() const override { return bLit; }
	virtual void Hurt(float, const FVector&, AActor*) override { if (!bLit && OnStruck) OnStruck(this); }
	virtual void PlayGesture(FName, float) override {}
	virtual void LookAt(AActor*) override {}
	virtual void WalkTo(const FVector&, bool) override {}
};

/**
 * După program: three rounds at Luna Park, the Ministry van at Uzinele Roșii, the loudspeakers at Portul Liber and a flying
 * lap of the ring road. The boxing rules come from the sim library.
 */
UCLASS()
class UAusterityNight : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UAusterityNight* Get(const UObject* Context);
	virtual void OnWorldBeginPlay(UWorld& World) override;
	virtual void Deinitialize() override;
	virtual void Tick(float Seconds) override;
	virtual TStatId GetStatId() const override;

	/** A new session. */
	void Open(bool bCity);
	/** "fight", "heist", "gallery" or "circuit", or None. */
	FName Active() const { return Running; }
	bool IsActive() const { return !Running.IsNone(); }
	void Track(FName Event);
	FName Tracked() const { return Pinned; }
	bool QuickStart(FName Event);
	bool Begin(FName Event);
	void Cancel(const FString& Why = TEXT("Event abandoned"));
	TOptional<FAusterityObjective> Status() const;
	/** Best time in seconds, or 0. */
	double Record(FName Event) const { return Records.FindRef(Event); }

	/** For tests and the HUD. */
	const AusBoutState& Bout() const { return Ring; }
	AActor* Rival() const { return Opponent.Get(); }
	AActor* Van() const { return Prize.Get(); }
	const TArray<TObjectPtr<AAusterityLamp>>& Lamps() const { return Bank; }
	int32 Gate() const { return NextGate; }
	const TArray<FStoryPose>& Gates() const { return Lap; }
	int32 Wins = 0;

	static FString ClockText(double Seconds);

private:
	struct FVenue
	{
		FName Id;
		FString Title, Site, Sub;
		int32 Style = 0;
		FStoryPose Goal, Hero, Car;
		bool bDriving = false;
	};
	TArray<FVenue> Venues;
	TArray<FStoryPose> Lap;
	TMap<FName, double> Records;

	bool bOpen = false;
	FName Running, Pinned, Quick;
	double Now = 0, Started = 0, RetryUntil = 0;
	TWeakObjectPtr<AActor> Lent;
	UPROPERTY() TArray<TObjectPtr<AActor>> Set;
	UPROPERTY() TArray<TObjectPtr<AAusterityStoryProp>> Arches;

	// The ring
	AusBoutState Ring = {};
	AusFightState Mirror = {};
	double Owed = 0;
	TWeakObjectPtr<AActor> Opponent;
	/** Blows of the running combination and when the last one landed. */
	int32 Chain = 0;
	double LastBlow = -10;
	bool bParried = false, bStruck = false;
	double NextGuard = 0, NextStep = 0, NextCard = 0;
	double OwnHealth = 100;
	/** Who watches from the stands. They are there while the player is near. */
	struct FFan
	{
		FVector At;
		TWeakObjectPtr<AActor> Body;
		double Next = 0;
	};
	TArray<FFan> Fans;

	// The van
	TWeakObjectPtr<AActor> Prize;
	bool bSeated = false;
	/** The one of the last attempt, which stands about for a while. */
	TWeakObjectPtr<AActor> Spent;

	// The loudspeakers
	UPROPERTY() TArray<TObjectPtr<AAusterityLamp>> Bank;
	int32 Wave = 0, Lit = 0;
	double NextWave = 0;
	FName Weapon;
	/** The equaliser behind them, and the five that hover there before anybody has started. */
	UPROPERTY() TObjectPtr<AAusterityStoryProp> Wall;
	UPROPERTY() TArray<TObjectPtr<AAusterityLamp>> Resting;
	TWeakObjectPtr<class UInstancedStaticMeshComponent> Bars[3];
	double NextBeat = 0;

	// The lap
	int32 NextGate = 0;
	bool bLaunched = false;

	UAusterityState* State() const { return UAusterityState::Get(this); }
	UAusterityLife* Life() const;
	UAusterityStory* Story() const;
	const FVenue* Venue(FName Id) const { return Venues.FindByPredicate([Id](const FVenue& Each) { return Each.Id == Id; }); }
	const FVenue* Near() const;
	FString Blocked(const FVenue& At) const;
	double Elapsed() const { return Running == TEXT("circuit") && !bLaunched ? 0 : Now - Started; }

	void OnTrack(const FAusterityEvent& Event);
	void OnAction(const FAusterityEvent& Event);
	void OnUse();
	void BindKeys();
	bool bKeysBound = false;
	void Build();
	void Clear();
	void Put();
	void Finish(bool bWon, const FString& Why = FString());

	void TickRing(float Seconds);
	void TickFans();
	void HearRing(const AusEvents& Events);
	void StageRound(int32 Round);
	void Hit(bool bPowerful);
	void TickHeist();
	void NextBank();
	void Struck(AAusterityLamp* Lamp);
	void TickGallery();
	void TickWall();
	void DropWall();
	void TickLap();
	void ShowArches();
	double Metres(const FVector& To) const;
	void Toast(const FString& Text, float Seconds = 2.7f) const;
	void Cue(const TCHAR* Id) const;
};
