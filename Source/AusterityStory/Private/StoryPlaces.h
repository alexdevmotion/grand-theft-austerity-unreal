#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

/** A pose from Data/world/anchors.json in Unreal units. */
struct FStoryPose
{
	FVector At = FVector::ZeroVector;
	float Yaw = 0;
	FTransform Transform() const { return FTransform(FRotator(0, Yaw, 0), At); }
};

/** Mission places. */
class FStoryPlaces
{
public:
	static const FStoryPlaces& Get();

	FStoryPose Site(const TCHAR* Name) const { return Read(TEXT("sites"), Name); }
	/** Any {x, z, yaw} by group and name, such as "stations" and "landing". */
	FStoryPose Read(const TCHAR* Group, const TCHAR* Name) const;
	TArray<FStoryPose> List(const TCHAR* Group) const;
	static FStoryPose Pose(const FJsonObject& Json);

	TArray<TPair<FName, FStoryPose>> Contacts;
	TSharedPtr<FJsonObject> Root;

private:
	FStoryPlaces();
};
