#pragma once

#include "CoreMinimal.h"

/** One car from Data/vehicles/meshes.json, converted to Unreal axes. Lengths in centimetres, angles for FQuat(Axis, Angle). */
struct FAusterityCarMeshes
{
	struct FPart
	{
		FName Name;
		FString Mesh;
		FName Group;
		FName Parent;
		FVector Pivot = FVector::ZeroVector;
		FVector Axis = FVector::UpVector;
		float Open = 0;
		bool bBreakable = false;
		/** A bumper that can fall off. */
		bool bDetach = false;
		/** Hangs from the mirror. */
		bool bSwing = false;
		FBox Bounds = FBox(ForceInit);
	};
	struct FWheel
	{
		FName Part;
		FVector Centre = FVector::ZeroVector;
		float Radius = 30;
		float Width = 18;
	};
	struct FDoor
	{
		FName Part;
		int32 Side = -1;
		FVector Pivot = FVector::ZeroVector;
		FVector Stand = FVector::ZeroVector;
		/** 1 is fully open. Sliding doors use Slide in place of a turn. */
		FVector Axis = FVector::UpVector;
		float Open = 0;
		FVector Slide = FVector::ZeroVector;
	};
	struct FLamp
	{
		FName Part;
		FVector Position = FVector::ZeroVector;
		FVector Direction = FVector::ForwardVector;
		FName Parameter;
	};
	struct FMirror
	{
		FName Part;
		FName Name;
		FVector Centre = FVector::ZeroVector;
		FVector Normal = -FVector::ForwardVector;
		float Width = 0, Height = 0;
	};
	/** A part that turns about an axis by Sweep at full scale. */
	struct FTurn
	{
		FName Part;
		FVector Axis = FVector::ForwardVector;
		float Sweep = 0;
		float Max = 1;
	};

	FString Slug;
	FString Folder;
	FString Edition;
	int32 Style = 0;
	FVector Size = FVector(434, 164, 143);
	TArray<FPart> Parts;
	TArray<FWheel> Wheels;
	/** The front doors people use, and the rear ones that only open in the showroom. */
	TArray<FDoor> Doors, RearDoors;
	TArray<FLamp> Lamps;
	TArray<FMirror> Mirrors;
	TArray<FTurn> Wipers;
	FTurn Speed, Tach, Steering;
	FTurn Clutch, Brake, Throttle, Handbrake;
	/** Axis is unused: the lever leans back by LeverAlong and right by LeverAcross. */
	FName Lever;
	int32 LeverGears = 4;
	float LeverAlong = 0, LeverAcross = 0;
	FVector Eye = FVector(5, -36, 116);
	float EyeDown = 8;
	FVector Hip = FVector(10, -37, 50);
	TArray<TArray<FVector>> Hulls;

	static const TArray<FAusterityCarMeshes>& All();
	/** Edition "" is the plain car. "cruiser" and "patrol" are the Militia's. */
	static const FAusterityCarMeshes* Find(int32 Style, const FString& Edition = FString());
};
