#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "StoryJson.h"

/** Moving the player and telling the UI and audio, for the campaign and the 1989 life alike. */
namespace StoryWorld
{
	APawn* Player(const UObject* Context);
	bool IsDriving(const UObject* Context);
	/** Soles or tyres. */
	FVector Where(const UObject* Context);
	void PutOnFoot(const UObject* Context, const FVector& Ground, float Yaw);
	/** Straight behind the wheel. */
	void PutInCar(const UObject* Context, AActor* Vehicle);
	/** The nearest place a person fits, as the original searches in growing rings. */
	FVector Footing(const UObject* Context, const FVector& Ground);
	AActor* SpawnCar(const UObject* Context, int32 Style, const FTransform& At, bool bSettle = true, const FString& Edition = FString());
	void Fade(const UObject* Context, float Seconds);

	void Toast(const UObject* Context, const FString& Text, float Seconds = 2.7f);
	/** A slip in Ilie's hand. */
	void Receipt(const UObject* Context, const TSharedPtr<FJsonObject>& Slip, float Seconds);
	void Cue(const UObject* Context, FName Id);

	StoryJson::FObject SavePose(const FVector& At, const FRotator& Turn);
	/** No value when any number is missing or not finite, or the place is not in Romania. */
	TOptional<FTransform> LoadPose(const TSharedPtr<FJsonObject>& Json);
	/** Style, pose, damage and all. */
	StoryJson::FObject SaveCar(const AActor* Vehicle);
	AActor* LoadCar(const UObject* Context, const TSharedPtr<FJsonObject>& Json, const FTransform& Otherwise);
}

/** Holds the player at a place until the ground under it exists, then goes on. */
class FStoryArrival
{
public:
	void Start(const UObject* Context, const FVector& At, TFunction<void()> Then);
	/** True while the player is still being held. */
	bool Tick(const UObject* Context, float Seconds);
	bool IsActive() const { return bActive; }
	void Cancel() { bActive = false; }

private:
	bool bActive = false;
	FVector At = FVector::ZeroVector;
	float Waited = 0;
	TFunction<void()> Then;
};
