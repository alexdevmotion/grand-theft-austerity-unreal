#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include <austerity_sim.h>

/** The campaign rules from the sim library, with their fixed step and their save shape. Knows nothing about the level. */
class FStoryRules
{
public:
	FStoryRules();

	void Reset();
	TArray<AusEvent> Act(uint32 Action, int32 Arg = 0, double Value = 0);
	/** Advance by any frame time. Rules run at their own rate. */
	TArray<AusEvent> Step(double Seconds);
	AusStoryView View() const;

	TSharedRef<FJsonObject> Save() const;
	void Load(const FJsonObject& Saved);

	bool Took(int32 Relay) const { return (State.relays >> Relay & 1) != 0; }
	int32 RelayCount() const { return FMath::CountBits(State.relays); }

	AusStoryState State;
	/** What the level says about the player. Fill it in before Act and Step. */
	AusStoryWorld World;

private:
	double Owed = 0;
};
