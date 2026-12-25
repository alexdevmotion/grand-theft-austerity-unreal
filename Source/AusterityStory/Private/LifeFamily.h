#pragma once

#include "CoreMinimal.h"
#include "AusterityState.h"
#include "StoryPlaces.h"
#include "UObject/StrongObjectPtr.h"

class AActor;
class ACameraActor;
class UAusterityLife;

/**
 * "S-o vadă și tata": Dad's red Dacia stops at the gate in Satul Nou, he comes out to look at it, and there is one photograph.
 * From src/life/homecoming.ts and render/life/homecoming.ts. The print hangs at No. 16 from then on.
 */
class FLifeFamily
{
public:
	/** Seconds of the scene before the camera is handed over. */
	static constexpr double Duration = 20.4;

	explicit FLifeFamily(UAusterityLife& InLife) : Life(InLife) {}

	static FStoryPose Gate();
	static FString Print();
	static bool HasPrint();

	bool IsActive() const { return bActive; }
	bool IsReady() const { return Time >= Duration; }
	double Seconds() const { return Time; }
	int32 Angle() const { return Pose; }
	int32 Stock() const { return Film; }
	/** The red Dacia at the gate, with nothing else going on. */
	bool IsNearby() const;
	FString Prompt() const;
	/** E. True when it meant something here. */
	bool Use();
	void Skip();
	void Turn(int32 Step);
	void Load();
	void Replay();
	void Expose();
	void Finish();
	void Tick(double Seconds);
	TOptional<FAusterityObjective> Status() const;

	/** The prints beside the telephone and above the radio. Safe to call again. */
	void Hang();
	void TakeDown();

private:
	UAusterityLife& Life;
	bool bActive = false;
	double Time = 0;
	int32 Said = 0;
	int32 Pose = 0;
	int32 Film = 0;
	/** Seconds since the shutter, until the file is there. */
	double Shutter = -1;
	bool bKept = false;
	/** The car the player drove last. */
	TWeakObjectPtr<AActor> Driven;
	TWeakObjectPtr<AActor> Car;
	TWeakObjectPtr<AActor> Father;
	TWeakObjectPtr<ACameraActor> Lens;
	FTransform Parked;
	/** What the road did to the car. It is put away while the car stands before the lens. */
	TSharedPtr<class FJsonObject> Dents;
	TArray<TWeakObjectPtr<AActor>> Frames;

	void Keys();
	void Look();
	AActor* Prize() const;
};
