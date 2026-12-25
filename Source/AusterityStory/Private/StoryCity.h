#pragma once

#include "CoreMinimal.h"
#include "AusterityState.h"
#include "StoryActors.h"
#include "StoryPlaces.h"
#include "StoryCity.generated.h"

/**
 * A city that improvises, Data/story/city.json. Nea Costel wants a lift to the TV tower, and lends his Trabant for it.
 * Whoever drove him home may cut through his staircase during the broadcast; for anybody else the administrator has a price.
 * The broadcast is answered with a power cut: dark streets, candles at the windows, a packed bus and a dead lift,
 * which leaves the stairs, or the fuse and one more star. Nothing here can hold up the story.
 */
UCLASS(NotBlueprintable, NotPlaceable)
class AAusterityCity : public AActor
{
	GENERATED_BODY()

public:
	enum class ERide : uint8 { Waiting, Asked, Seated, Home, Gone };

	AAusterityCity();
	/** `bFresh` when the story has just moved on, not when it was loaded. */
	void Enter(uint32 Stage, bool bFresh);
	/** E at the neighbour. */
	void Ask();
	/** E at one end of the staircase, 0 on the street or 1 in the yard. */
	void CutThrough(int32 End);
	/** The way up while the lift is dead. `Then` when he is there. */
	void Climb(TFunction<void()> Then);
	void PutFuseBack();
	void SetPower(bool bOn);

	bool IsDark() const { return Dark > 0; }
	ERide Ride() const { return Passenger; }
	int32 Crossings() const { return Crossed; }
	/** What a packed bus costs. */
	int32 PocketMoney() const;
	const TArray<FStoryPose>& Stair() const { return Ends; }
	FVector Kerb() const { return Pick.At; }
	FVector Fuse() const { return FuseAt; }

	TSharedRef<FJsonObject> Save() const;
	void Load(const FJsonObject& Saved);

	virtual void BeginPlay() override;
	virtual void Tick(float Seconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	TSharedPtr<FJsonObject> Data;
	uint32 Now = 0;
	ERide Passenger = ERide::Waiting;
	int32 Crossed = 0;
	/** Seconds the power stays off, and seconds until it goes. */
	float Dark = 0, CutIn = -1;
	float Rest = 0, Boarding = 0, SayIn = -1, Climbing = -1;
	bool bLent = false;
	FString Pending;
	TFunction<void()> Upstairs;
	FStoryPose Pick, Home;
	double HomeReach = 0;
	TArray<FStoryPose> Ends;
	TArray<double> Doors;
	FVector FuseAt = FVector::ZeroVector;

	TWeakObjectPtr<AActor> Body, Trabant, Riding;
	TWeakObjectPtr<AAusterityStoryProp> Candles, FuseBox;
	TWeakObjectPtr<AAusterityStoryProp> DoorProps[2];
	UPROPERTY() TArray<TObjectPtr<AAusterityStoryPoint>> Points;

	double Value(const TCHAR* Group, const TCHAR* Field) const;
	void Tell(const TCHAR* Line);
	void TickRide(float Seconds);
	void StepOut();
	void Light(bool bOn);
	bool IsBroadcasting() const;
	/** Things that only exist near the player. */
	void Dress();
};
