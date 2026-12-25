#pragma once

#include "Core/Incidents.h"
#include "CoreMinimal.h"

struct FStreets;
class UWorld;

/** What the city does to its own streets: accidents, queues that spill over the kerb and power cuts. */
class FTrouble
{
public:
	FTrouble(UWorld* InWorld, FStreets& InStreets);
	~FTrouble();

	Streets::Incidents City;
	/** How dark it is, 0 to 1, for the lamps. */
	float Night = 0.7f;
	/** Somebody asked for a blackout, whatever the weather says. */
	bool bForcedDark = false;

	void Load();
	/** Before the traffic moves: what is in its way, and room for a player who is stuck. */
	void Block(double Dt, const AActor* Player);
	/** After it has moved. */
	void Tick(double Dt);
	void Clear();
	/** One of the people standing around it. */
	bool Owns(const AActor* Actor) const;
	/** Switch the city's mains, lamps and signals alike. */
	void CutPower(bool bOut);

private:
	struct FScene
	{
		int32 Link = INDEX_NONE;
		TArray<TWeakObjectPtr<AActor>> People;
	};
	UWorld* World;
	FStreets& Streets;
	TArray<FScene> Scenes;
	double NextLook = 0, NextGesture = 0, NextCut = 0, CutLeft = 0;

	void Crowd();
	void ReadWeather();
	void Leave(FScene& Scene);
	AActor* Weather() const;
};
