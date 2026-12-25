#pragma once

#include "CoreMinimal.h"
#include "AusterityState.h"
#include "StoryActors.h"
#include "StoryPlaces.h"
#include "StoryAfter.generated.h"

/** One corner of the city that shows what the player decided. */
struct FStoryAfterPlace
{
	struct FNeighbour
	{
		FString Speaker;
		FString Outfit;
		int32 Seed = 0;
		FStoryPose At;
		TSet<FName> In;
	};

	FName Id;
	FStoryPose At;
	double Reach = 3;
	FString Verb;
	/** Where to stand for a good look at it. */
	FStoryPose View;
	TArray<FNeighbour> People;
	/** Lines by ending, "city" or "block". */
	TMap<FName, TArray<FAusterityLine>> Lines;
};

/** Data/story/after.json: the repair of 1989 and the street after each ending. */
class FStoryAfter
{
public:
	static const FStoryAfter& Get();
	TArray<FStoryAfterPlace> Places;
	TSharedPtr<FJsonObject> Riser;

	/** {"text", "english"} under the riser, such as "notes" and "anica", or "card" alone. */
	FAusterityLine Note(const TCHAR* Group, const FString& Name) const;
	/** Who signed the repair in the saved outing: "ilie", "anica", "block", or nothing. */
	static FString Signature(const UObject* Context);
	static void Sign(const UObject* Context, const FString& By);

private:
	FStoryAfter();
};

/**
 * What the ending leaves behind: a bath filling at No. 16, the laundry open or shut, the queue at the only warm tap,
 * the river banks, and a radio that nobody in Scara B agrees with.
 */
UCLASS(NotBlueprintable, NotPlaceable)
class AAusterityAftermath : public AActor
{
	GENERATED_BODY()

public:
	AAusterityAftermath();
	/** "city", "block" or nothing before there is water. */
	void Set(FName Ending);
	FName Now() const { return Ending; }
	/** E at a place. */
	void Talk(FName Place);
	int32 Heard(FName Place) const { return Seen.FindRef(Place); }
	/** 0 empty to 1 full. */
	float Bath() const { return Level; }

	TSharedRef<FJsonObject> Save() const;
	void Load(const FJsonObject& Saved);

	virtual void Tick(float Seconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	FName Ending;
	float Level = 0;
	float Wait = 0;
	TMap<FName, int32> Seen;

	struct FHere
	{
		TMap<FString, TWeakObjectPtr<AActor>> Voices;
		TArray<TWeakObjectPtr<AActor>> Bodies;
		TWeakObjectPtr<AAusterityStoryProp> Dress;
		bool bHere = false;
	};
	TArray<FHere> Stage;
	UPROPERTY() TArray<TObjectPtr<AAusterityStoryPoint>> Points;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Water;

	void Arrange(int32 Index, bool bHere);
	void Dress(const FStoryAfterPlace& Place, AAusterityStoryProp& Prop);
};
