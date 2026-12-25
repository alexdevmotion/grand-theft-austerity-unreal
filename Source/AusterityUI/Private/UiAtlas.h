#pragma once

#include "CoreMinimal.h"

/** The drawn maps, in the original's metres: X east and Y south (its z). */
namespace UiAtlas
{
	struct FSheet
	{
		FName Picture;
		FVector2f Corner;
		float Span = 1;
	};
	struct FStop
	{
		FName Id;
		FString Label;
		FString Name;
		FName Mark;
		FVector2f At;
		/** 0 is always shown, 1 only when the map is close. */
		int32 Zoom = 0;
		/** The big map shows it from this enlargement on. 0 for the places everybody knows. */
		float From = 0;
	};

	const TArray<FSheet>& Sheets();
	/** The most detailed sheet with this much ground around the point. */
	const FSheet& Best(FVector2f At, float Margin);
	const TArray<FStop>& Stops();
	FVector2f FromWorld(const FVector& Location);
	FVector ToWorld(FVector2f At);
	/** "Cotroceni", "Primăverii" and so on. */
	FString District(FVector2f At);
}
