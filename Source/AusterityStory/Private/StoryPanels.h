#pragma once

#include "CoreMinimal.h"
#include "StoryJson.h"
#include "StoryRules.h"

struct FStoryNetworkNews;

/** What the player last did in the open panel, for its reply line and its animation. */
struct FStoryPanelReply
{
	FString Message;
	FString English;
	bool bBad = false;
	/** Pipe knocks. */
	int32 Side = 0;
	bool bKnockOk = true;
	int32 Sequence = 0;
	/** Register entries Alex has rejected. */
	bool Struck[3] = { false, false, false };
};

/** JSON models for the campaign's papers and consoles. The shapes are in docs/panels.md. */
namespace StoryPanels
{
	/** The name of an AUS_PANEL_* on UAusterityState. */
	FName Name(int32 Panel);
	StoryJson::FObject Campaign(const FStoryRules& Rules, const FStoryPanelReply& Reply, int32 Revision);
	/** The notice on the board after the ending. */
	StoryJson::FObject Accounting(const FStoryRules& Rules, int32 Minutes, int32 Fines, int32 JobsDone, int32 TapesFound, int32 Revision);
	/** The heating network, before the choice and after it. */
	StoryJson::FObject Dispatch(const FStoryRules& Rules, int32 Revision, const FStoryNetworkNews& News);
}
