#pragma once

#include "CoreMinimal.h"

/** A weight on a spring. */
struct FAusteritySpring
{
	FVector Value = FVector::ZeroVector;
	FVector Rate = FVector::ZeroVector;

	/** Damping 1 settles without overshoot. Small implicit steps, so 30 and 120 fps settle alike. */
	void Follow(const FVector& Goal, double Hz, double Damping, double Dt)
	{
		const double W = 2 * PI * Hz;
		const int32 Parts = FMath::Clamp(FMath::CeilToInt32(Dt * 240), 1, 24);
		const double H = Dt / Parts;
		for (int32 Part = 0; Part < Parts; ++Part)
		{
			Rate = (Rate + (Goal - Value) * (W * W * H)) / (1 + 2 * Damping * W * H + W * W * H * H);
			Value += Rate * H;
		}
	}
};
