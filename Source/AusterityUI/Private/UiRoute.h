#pragma once

#include "CoreMinimal.h"

/** The way there along the streets of Data/world/roads.json, and the pin the player put on the map. */
namespace UiRoute
{
	/** Original metres. Starts at `From` and ends at `To`. */
	TArray<FVector2f> Find(FVector2f From, FVector2f To);
	float Length(TConstArrayView<FVector2f> Route);
	TOptional<FVector2f> Pin();
	void SetPin(TOptional<FVector2f> At);
}
