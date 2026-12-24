#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

/** Runtime JSON from Data/, staged beside the game. */
namespace AusterityData
{
	AUSTERITYCORE_API FString Path(const FString& Relative);
	/** Load an object such as "world/anchors.json". Returns null and logs an error if it is missing or malformed. */
	AUSTERITYCORE_API TSharedPtr<FJsonObject> Load(const FString& Relative);
	AUSTERITYCORE_API TArray<TSharedPtr<FJsonValue>> LoadArray(const FString& Relative);
}
