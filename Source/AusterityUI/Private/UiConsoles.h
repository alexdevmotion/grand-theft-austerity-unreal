#pragma once

#include "CoreMinimal.h"

class FUiScreen;

/** Panels made of Bakelite, iron and glass instead of paper. */
namespace UiConsoles
{
	/** Null when the panel is not one of these. */
	TSharedPtr<FUiScreen> Make(FName Name, const FString& Model);
}
