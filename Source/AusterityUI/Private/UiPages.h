#pragma once

#include "CoreMinimal.h"

class FUiScreen;
class UUiStage;

/** Every page there is. */
namespace UiPages
{
	TSharedRef<FUiScreen> Hud();
	TSharedRef<FUiScreen> Panel(FName Name, const FString& Model);
	TSharedRef<FUiScreen> Title();
	/** `lifeMenu`, `nightMenu`, `streetJobs` or `garage`. */
	TSharedRef<FUiScreen> Chooser(FName Kind);
	/** The garage, to pick a car for a street job. */
	TSharedRef<FUiScreen> CarFor(FName Job, const FString& Title, int32 Suggested);
	TSharedRef<FUiScreen> Pause();
	/** `bInGame` returns to the pause menu. */
	TSharedRef<FUiScreen> Settings(FName Tab = NAME_None);
	TSharedRef<FUiScreen> Map();
	TSharedRef<FUiScreen> Buses();
	TSharedRef<FUiScreen> Photo();
	TSharedRef<FUiScreen> Album();
	/** The player's own print of a landmark, by the name on its postcard. None when there is no print yet. */
	FName PrintOf(UUiStage& Stage, const FString& Landmark);
}
