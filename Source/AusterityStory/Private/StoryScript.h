#pragma once

#include "CoreMinimal.h"
#include "AusterityState.h"
#include "Dom/JsonObject.h"

/** One stage as the original wrote it. */
struct FStoryBeat
{
	FName Id;
	int32 Act = 0;
	FString Title;
	FString Hint;
	/** What E does at the marker. Empty when nothing is used there. */
	FString Verb;
	FAusterityLine Line;
	FString Payer;
};

/** Data/story/campaign.json: exact lines and numbers from the original. */
class FStoryScript
{
public:
	static const FStoryScript& Get();

	/** Supply decides which ending the last beat tells. */
	const FStoryBeat& Beat(uint32 Stage, uint32 Supply) const;
	static int32 StageOf(FName Id);
	static FName StageName(uint32 Stage);

	TArray<FString> Acts;
	TArray<FAusterityLine> OnAir;
	/** Radio Bloc on each star count, 0 to 5. */
	TArray<FAusterityLine> Heat;
	FAusterityLine Retry;
	FAusterityLine Shared;
	/** Shouted from the windows of Scara B once there is water. */
	FAusterityLine Water;
	FAusterityLine Shut;
	int32 StartingLei = 75;
	/** The papers, the pipes and the slips keep their JSON shape. */
	TSharedPtr<FJsonObject> Root;

private:
	FStoryScript();
	TArray<FStoryBeat> Beats;
	FStoryBeat Block;
};
