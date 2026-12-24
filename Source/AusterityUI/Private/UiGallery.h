#pragma once

#include "CoreMinimal.h"

class UUiStage;

/** Prints every page to PNG at several window sizes, for looking at: -UiGallery=<folder> [-UiOnly=bill,hud] [-UiSizes=1920x1080] */
namespace UiGallery
{
	/** True when the command line asked for it. The game quits afterwards. */
	bool Run(UUiStage& Stage);
}
