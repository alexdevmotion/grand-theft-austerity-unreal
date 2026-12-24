#pragma once

#include "CoreMinimal.h"

/** One baked move from Data/people/moves.bin (made by Tools/ref-export/people/clips.ts). */
struct AUSTERITYPEOPLE_API FAusterityMove
{
	FName Name;
	int32 Frames = 0;
	float Duration = 0;
	bool bLoop = false;
	/** Ground speed in cm/s at 1.8 m, ahead / right / up. */
	FVector Travel = FVector::ZeroVector;
	const int16* Data = nullptr;
};

/** A whole-body pose as each bone's turn away from the bind pose, in the body's own space. It fits every skeleton. */
struct AUSTERITYPEOPLE_API FAusterityPose
{
	/** Hips offset from the bind pose in cm at 1.8 m. */
	FVector3f Hips = FVector3f::ZeroVector;
	TArray<FQuat4f, TInlineAllocator<56>> Turns;
};

class AUSTERITYPEOPLE_API FAusterityMoves
{
public:
	static const FAusterityMoves& Get();

	/** Null when nobody has baked it. The women's set falls back to the men's. */
	const FAusterityMove* Find(FName Name, bool bWoman) const;
	const TArray<FName>& Bones() const { return BoneNames; }
	int32 Num() const { return Sets[0].Num(); }

	void Sample(const FAusterityMove& Move, float Time, FAusterityPose& Out) const;
	/** Mask is one weight per bone, or null for the whole body. */
	static void Blend(FAusterityPose& Into, const FAusterityPose& From, float Weight, const float* Mask = nullptr);

private:
	FAusterityMoves();
	TArray<FName> BoneNames;
	TArray64<uint8> File;
	TMap<FName, FAusterityMove> Sets[2];
};
