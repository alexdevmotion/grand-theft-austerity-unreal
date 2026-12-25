#pragma once

#include "CoreMinimal.h"
#include "AusterityState.h"
#include "LifeForm.h"
#include "StoryActors.h"
#include "StoryJson.h"
#include "StoryNetwork.generated.h"

/** Data/story/network.json: the pipes under Bucharest as a tree of manholes, and how warm the water is at each of them. */
class FStoryNetwork
{
public:
	struct FNode
	{
		FName Id;
		FString Label;
		FVector At = FVector::ZeroVector;
		/** The manhole the water comes from. */
		int32 From = INDEX_NONE;
		/** Cubic metres an hour its own customer takes with the valve open, and the district around it. */
		double Load = 0, City = 0;
		/** What Ilie says over it, by "stolen", "city" or "block". */
		TMap<FName, FAusterityLine> Note;
	};
	struct FFlow
	{
		double Celsius = 0;
		/** Cubic metres an hour that arrive here. */
		double Flow = 0;
	};

	static const FStoryNetwork& Get();
	TArray<FNode> Nodes;
	TSharedPtr<FJsonObject> Book, Root;

	int32 Find(FName Id) const;
	/** The boiler warms what is asked of it, and slow water cools on the way. `Supply` is nothing, "city" or "block"; `Eased` is the share the pool's valve was shut. */
	TArray<FFlow> Solve(FName Supply, double Eased) const;
	/** Where most of the water goes from here, or nowhere. */
	int32 Next(int32 Node, const TArray<FFlow>& Flow) const;
	/** One line for a gauge: degrees, volume, and where to follow the pipe. */
	FString Reading(int32 Node, const TArray<FFlow>& Flow) const;

private:
	FStoryNetwork();
	double Source = 92, Back = 16, Ground = 8, Boiler = 0, Loss = 0, Share = 0, Trickle = 0, Surge = 1, Ease = 0;
};

/** What the dispatch screen knows about it. */
struct FStoryNetworkNews
{
	TArray<StoryJson::FValue> Log;
	int32 Block = 11;
};

/**
 * Eight manholes with a gauge each. Steam, wet concrete and frost show where the hot water goes, the gauges say how much,
 * and the valve book at Primăverii says since when.
 */
UCLASS(NotBlueprintable, NotPlaceable)
class AAusterityNetwork : public AActor
{
	GENERATED_BODY()

public:
	AAusterityNetwork();
	/** "city", "block" or nothing before the choice. */
	void Set(FName Supply);
	void ReadGauge(int32 Node);
	void OpenBook();
	/** The page of the valve book, for the paper on screen. */
	FLifeForm Page();
	void CopyPage();
	/** A quarter turn on the pool's valve. */
	void EaseValve();

	bool HasRead(FName Id) const { return Seen.Contains(Id); }
	bool HasCopied() const { return bCopied; }
	bool IsEased() const { return bEased; }
	double Celsius(FName Id) const;
	FStoryNetworkNews News() const;

	TSharedRef<FJsonObject> Save() const;
	void Load(const FJsonObject& Saved);

	virtual void BeginPlay() override;
	virtual void Tick(float Seconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	FName Supply;
	bool bCopied = false, bEased = false;
	TSet<FName> Seen;
	TArray<FStoryNetwork::FFlow> Flow;
	/** Degrees as the street shows them. Concrete takes its time. */
	TArray<double> Felt;
	float Wait = 0;

	struct FHere
	{
		TWeakObjectPtr<AAusterityStoryProp> Dress;
		TWeakObjectPtr<UStaticMeshComponent> Needle, Wet, Frost, Steam, Wheel;
	};
	TArray<FHere> Stage;
	UPROPERTY() TArray<TObjectPtr<AAusterityStoryPoint>> Points;

	void Solve();
	void Arrange(int32 Node, bool bHere);
	void Warm(int32 Node);
	void Tell(const TSharedPtr<FJsonObject>& Line);
	void Report(FName Id) const;
};
