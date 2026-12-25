#pragma once

#include "CoreMinimal.h"
#include "AusteritySimulation.h"
#include "AwayDesk.h"
#include "AwayFolk.h"
#include "Core/Pass.h"
#include "GameFramework/Actor.h"
#include "AwayMountain.generated.h"

class AAusterityBear;
class ACharacter;
class UStaticMeshComponent;

/** The Transfăgărășan: bears, what helps against them, four rally stages, the cable car and everybody's errands. */
UCLASS(NotBlueprintable, NotPlaceable)
class AAusterityMountain : public AActor
{
	GENERATED_BODY()

public:
	AAusterityMountain();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float Dt) override;

private:
	Away::Mountain Land;
	bool bReady = false, bInside = false, bBound = false;
	TOptional<FAwayDesk> Desk;
	TSharedPtr<FAwayBook> Book;
	FAusteritySimClock Beat;
	double Clock = 0;

	static Away::Point Ref(const FVector& At) { return { At.Y / 100, -At.X / 100 }; }
	FVector Place(Away::Point At, double Fallback) const;
	/** On the road, `Side` metres right of the middle. */
	FTransform Road(double S, double Side) const;

	// ---- Bears ----
	FAusteritySimBears Pack;
	UPROPERTY() TArray<TObjectPtr<AAusterityBear>> Bears;
	double NextSurvey = 0, Excused = 0, NextBump = 0;
	bool bSettled = false, bWasDown = false, bWarned = false;
	Away::Point Seen;
	void Survey(Away::Point Who);
	void Prowl(float Dt);
	void OnFlare(const struct FAusterityEvent& Event);
	/** The player may be hunted now. */
	bool IsQuarry(const AActor& Who, Away::Point At) const;
	void Threats() const;

	// ---- Bow and spray ----
	enum class ETool { None, Bow, Spray };
	ETool Tool = ETool::None;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> InHand;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Nocked;
	struct FArrow { TObjectPtr<UStaticMeshComponent> Shaft; FVector Velocity; float Age = 0; float Damage = 0; bool bStuck = false; };
	TArray<FArrow> Arrows;
	struct FCloud { FVector Nozzle; float Yaw = 0, Pitch = 0, Age = 0; TArray<TWeakObjectPtr<AAusterityBear>> Blinded; TArray<UStaticMeshComponent*> Puffs; };
	TArray<FCloud> Clouds;
	/** Keeps the parts of both lists above alive. */
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Loose;
	bool bAim = false;
	float Pull = 0, NextArrow = 0, NextSpray = 0, Refill = 0;
	int32 Cells = 5;
	void Take(ETool Next);
	void Release();
	void Hunt(float Dt);
	void Fly(float Dt);
	void Mist(float Dt);

	// ---- Rally ----
	TOptional<FAusteritySimPass> Race;
	TWeakObjectPtr<AActor> Club;
	uint32 LastNote = MAX_uint32;
	int32 Said = 4;
	uint32 LastSplit = 0;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Gates;
	void StartRace(uint32 Course);
	void Drive(float Dt);
	void Recover();
	void Retire(const TCHAR* Why);
	void Finish(uint32 Medal, int32 Lei);
	void SetGates();

	// ---- Cable car ----
	struct FCabin { TObjectPtr<USceneComponent> Hanger; TObjectPtr<USceneComponent> Swing; TObjectPtr<UStaticMeshComponent> Doors[2]; };
	FCabin Cabins[2];
	UPROPERTY() TArray<TObjectPtr<USceneComponent>> Rigging;
	TArray<FVector> Rope;
	TArray<double> Crossing;
	double Gauge = 3.1, Grip = 6.24, CableSeconds = 46;
	/** Where the first cabin is, 0 at the waterfall to 1 at the lake. The other one hangs opposite. */
	double Along = 0, Ride = -1;
	bool bUp = true, bRiding = false, bWasFirst = false;
	int32 Carrier = 0;
	void BuildCable();
	void Hang(float Dt);
	void Board(bool bUpwards);
	void Arrive();
	FVector RopeAt(double T, double Side) const;

	// ---- Desks ----
	TOptional<FAusteritySimDesk> Panou;
	/** Whoever is behind the counters, and the two hikers until they are found. */
	TOptional<FAwayFolk> Folk;
	void Desks();
	void Open(FName Which);
	void Stamp(FName Which);
	FAwayForm Form(FName Which);
	void Guide(FAwayForm& To, FName Which, const FString& How = FString());
	void Raids(FAwayForm& To, uint32 Course);
	void OpenLamps();
	void Letters();
	double Metres(FName Which) const;
	TMap<FName, FVector> Stops;
	TMap<FName, float> Facing;
	UPROPERTY() TArray<TObjectPtr<AActor>> Spots;
	/** The rescue case and the cheese are seen on his back. */
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Load;
	void Carry();
	void Report(const TCHAR* Medal, int32 SoFar = 0) const;
};
