#pragma once

#include "CoreMinimal.h"
#include "LifeForm.h"
#include "StoryActors.h"
#include "StoryPlaces.h"
#include "StoryGarage.generated.h"

/**
 * The family garage, Data/story/garage.json. After the escape the yellow Dacia pulls left under braking. Two hands on the front
 * wheels tell which side is not working, nea Fănică at Scara B has a used part, a price that is open to discussion and a pair of ramps,
 * and one of two bad tyres has to go on. What was chosen stays with the car: how it brakes, a red hubcap, and what Fănică says weeks later.
 * Nobody has to do any of it. Quick repairs mend the body and never this.
 */
UCLASS(NotBlueprintable, NotPlaceable)
class AAusterityGarage : public AActor
{
	GENERATED_BODY()

public:
	enum class EFault : uint8 { Sound, Pulling, Fixed };

	AAusterityGarage();
	void Enter(uint32 Stage, bool bFresh);
	/** The caliper seizes. */
	void Break();
	/** Both hands on the front wheels. */
	void Feel();
	/** E at Fănică. */
	void Visit();
	FLifeForm Page();

	void Suspect(FName Side);
	/** Put something on the table or take it back. Cash goes up by the note and starts again. */
	void Offer(FName Thing);
	void Shake();
	void Turn(FName Step);
	void Fit(FName Tyre);
	void Pump();
	void CheckUp();

	EFault Fault() const { return State; }
	FName Tyre() const { return Rubber; }
	double CleanKm() const { return Clean; }
	/** What the brakes add to the straight-ahead now, in radians. Below 0 is left. */
	double Pull() const { return Applied; }
	/** Degrees at a front wheel, 0 left or 1 right. */
	double Warmth(int32 Side) const { return 18 + Hot[Side ? 1 : 0]; }
	bool IsOnRamps() const { return bOnRamps; }
	/** How far they would pull at full braking. */
	double Strength() const;
	FVector Yard() const { return Bay.At; }
	FVector Bench() const { return Stand.At; }
	/** Take the pull out of the car, so that a checkpoint does not keep it. */
	void LetGo();

	TSharedRef<FJsonObject> Save() const;
	void Load(const FJsonObject& Saved);

	virtual void BeginPlay() override;
	virtual void Tick(float Seconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	TSharedPtr<FJsonObject> Data;
	uint32 Now = 0;
	EFault State = EFault::Sound;
	bool bNoticed = false, bPart = false, bWorn = false, bSpare = true, bKnown = false, bCalled = false, bOnRamps = false;
	FName Guess, Rubber;
	TSet<FName> Ruled;
	/** On the table. */
	int32 Cash = 0;
	TSet<FName> Goods;
	int32 Done = 0;
	FString Remark, RemarkEnglish;
	/** Degrees above the air, front left and front right. */
	double Hot[2] = {};
	double Clean = 0, Best = 0, Air = 0;
	int32 Hits = 0;
	double Applied = 0, Pulled = 0;
	float LastSpeed = 0, LastCondition = -1, Wait = 0;
	FVector LastAt = FVector::ZeroVector;
	FStoryPose Stand, Bay, Board;

	TWeakObjectPtr<AActor> Fane;
	TWeakObjectPtr<AAusterityStoryProp> Sign, Ramps;
	TWeakObjectPtr<UStaticMeshComponent> Cap;
	UPROPERTY() TObjectPtr<AAusterityStoryPoint> Nose;
	UPROPERTY() TObjectPtr<AAusterityStoryPoint> Counter;

	AActor* Dacia() const;
	double Setting(const TCHAR* Group, const TCHAR* Field) const;
	TSharedPtr<FJsonObject> Pick(const TCHAR* List, FName Id) const;
	int32 Price() const;
	int32 Worth() const;
	void Drive(float Seconds, AActor& Car);
	void Dress();
	void Wear();
	void Raise();
	void Lower();
	void Tell(const FString& Line);
	void Report(FName Id, double Value = 0) const;
	void Again();
	bool IsAfter() const;
};
