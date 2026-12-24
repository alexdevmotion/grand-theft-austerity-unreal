#pragma once

#include "CoreMinimal.h"
#include "StoryActors.h"
#include "StoryRules.h"
#include "StorySet.generated.h"

/** The campaign's people and props, and which of them each stage shows. */
UCLASS(NotBlueprintable, NotPlaceable)
class AAusterityCampaignSet : public AActor
{
	GENERATED_BODY()

public:
	void Build();
	void Show(const FStoryRules& Rules);
	/** The gate gives way in front of a car. */
	void BreakGate(const FVector& Velocity);
	/** Closest point of the gate's box to this one. */
	FBox Gate() const;
	/** Put the meter in the player's hands, on the car's seat or back under the stairs. */
	void PlaceMeter(uint32 Stage, APawn* Player, AActor* Car);
	/** Valve wheels in the dispatch office, 0 shut to 1 open. */
	void TurnWheel(bool bBlock, float Open);

	AActor* Contact(FName Id) const;
	/** A window of Scara B opens and somebody leans out. The high one first, then the low one. */
	AActor* OpenWindow(bool bHigh);

	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	UPROPERTY() TMap<FName, TObjectPtr<AActor>> People;
	UPROPERTY() TObjectPtr<AAusterityStoryProp> Stand;
	UPROPERTY() TObjectPtr<AAusterityStoryProp> Meter;
	UPROPERTY() TObjectPtr<AAusterityStoryProp> Barrier;
	UPROPERTY() TObjectPtr<AAusterityStoryProp> Console;
	UPROPERTY() TObjectPtr<AAusterityStoryProp> Wheels[2];
	UPROPERTY() TArray<TObjectPtr<AAusterityStoryProp>> Lamps;
	UPROPERTY() TObjectPtr<AAusterityStoryProp> Windows[2];

	AAusterityStoryProp* Prop(const FVector& At, float Yaw = 0);
};
