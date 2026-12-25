#pragma once

#include "CoreMinimal.h"

struct FAusterityPreferences;

/** Turns the Picture page into console variables. The presets are data: Data/ui/graphics.json. */
namespace UiGraphics
{
	TArray<FString> Names();
	/** A line or two for the page: what this machine will draw. */
	FString Describe(const FAusterityPreferences& Prefs);
	/** `bWindow` also changes full screen and VSync. Automated runs keep the window they were given. */
	void Apply(const FAusterityPreferences& Prefs, bool bWindow);
}
