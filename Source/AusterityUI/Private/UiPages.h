#pragma once

#include "CoreMinimal.h"

class FUiScreen;

/** Every page there is. */
namespace UiPages
{
	TSharedRef<FUiScreen> Hud();
	TSharedRef<FUiScreen> Panel(FName Name, const FString& Model);
	TSharedRef<FUiScreen> Title();
	/** `lifeMenu`, `nightMenu`, `streetJobs` or `garage`. */
	TSharedRef<FUiScreen> Chooser(FName Kind);
	TSharedRef<FUiScreen> Pause();
	/** `bInGame` returns to the pause menu. */
	TSharedRef<FUiScreen> Settings(FName Tab = NAME_None);
	TSharedRef<FUiScreen> Map();
	TSharedRef<FUiScreen> Buses();
	TSharedRef<FUiScreen> Bag();
	TSharedRef<FUiScreen> Photo();
	TSharedRef<FUiScreen> Album();
}
