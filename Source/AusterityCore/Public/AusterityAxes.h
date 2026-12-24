#pragma once

#include "CoreMinimal.h"

/** The original game uses metres, +Y up and -Z forward. Unreal uses centimetres, +Z up and +X forward. */
namespace AusterityAxes
{
	constexpr double Metre = 100.0;

	inline FVector FromRef(double X, double Y, double Z) { return FVector(-Z, X, Y) * Metre; }
	inline FVector FromRef(const FVector& Ref) { return FromRef(Ref.X, Ref.Y, Ref.Z); }
	/** Ground position from the original's {x, z} pairs. */
	inline FVector FromRefGround(double X, double Z, double Y = 0) { return FromRef(X, Y, Z); }
	inline FVector ToRef(const FVector& Unreal) { return FVector(Unreal.Y, Unreal.Z, -Unreal.X) / Metre; }

	inline double YawFromRef(double Radians) { return -FMath::RadiansToDegrees(Radians); }
	inline double YawToRef(double Degrees) { return -FMath::DegreesToRadians(Degrees); }
	inline FRotator RotationFromRef(double Radians) { return FRotator(0, YawFromRef(Radians), 0); }

	/** Box size from the original's {w: x, height: y, d: z}. */
	inline FVector SizeFromRef(double Width, double Height, double Depth) { return FVector(Depth, Width, Height) * Metre; }
}
