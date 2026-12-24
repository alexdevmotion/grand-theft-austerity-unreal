#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "AusterityMoves.h"
#include "AusterityBodyAnim.generated.h"

class USkeletalMesh;

/** Which part of the body a layer moves. */
enum class EAusterityPart : uint8
{
	Whole,
	/** Spine and up, easing in over the lower spine. */
	Upper,
	Arms,
	LeftArm,
	RightArm,
	Num
};

/** Everything the pose needs. The body fills it on the game thread and the worker thread only reads it. */
struct FAusterityPoseInput
{
	struct FLayer
	{
		const FAusterityMove* Move = nullptr;
		float Time = 0;
		float Weight = 1;
		EAusterityPart Part = EAusterityPart::Whole;
	};
	struct FReach
	{
		/** Wrist in the body's space. */
		FVector3f At = FVector3f::ZeroVector;
		/** Turn of the hand away from the bind pose. */
		FQuat4f Turn = FQuat4f::Identity;
		float Weight = 0;
		bool bTurn = false;
	};
	TArray<FLayer, TInlineAllocator<8>> Layers;
	/** Body height over 1.8 m. */
	float Scale = 1;
	/** Tilt of the whole figure about its feet: roll into a corner, pitch into acceleration. Degrees. */
	FRotator3f Lean = FRotator3f::ZeroRotator;
	/** Extra turn of the trunk against the feet, spread over the spine. Degrees, + is right and up. */
	FVector2f Twist = FVector2f::ZeroVector;
	/** Where the head looks compared with the body. Degrees, + is right and up. */
	FVector2f Look = FVector2f::ZeroVector;
	/** The eyes on top of that. */
	FVector2f Eyes = FVector2f::ZeroVector;
	/** Ground under each ankle compared with the body's own floor, cm, and its slope. Left, right. */
	float Ground[2] = {0, 0};
	FVector3f Slope[2] = {FVector3f::UpVector, FVector3f::UpVector};
	float Feet = 0;
	FReach Hands[2];
	/** Moves the hips, cm in the body's space. */
	FVector3f Shift = FVector3f::ZeroVector;
	/** Coat hem swing from speed and wind, degrees: pitch (back) and roll (right). */
	FVector2f Hem = FVector2f::ZeroVector;
	/** Slow chest breathing, -1 to 1. */
	float Breath = 0;
	bool bSimple = false;
};

/** Bind pose of one mesh in its own space. Shared by everyone who wears it. */
struct FAusterityRig
{
	struct FBone
	{
		int32 Parent = INDEX_NONE;
		/** Index into the baked moves, or none for a bone that follows its parent. */
		int32 Move = INDEX_NONE;
		FQuat4f Turn;
		FVector3f At;
		FVector3f Local;
		FQuat4f LocalTurn;
		FVector3f LocalScale;
	};
	TArray<FBone> Bones;
	TArray<TArray<int32>> Below;
	int32 Hips = INDEX_NONE, Spine[3] = {INDEX_NONE, INDEX_NONE, INDEX_NONE}, Neck = INDEX_NONE, Head = INDEX_NONE;
	int32 Eye[2] = {INDEX_NONE, INDEX_NONE}, Arm[2], ForeArm[2], Hand[2], UpLeg[2], Leg[2], Foot[2], Toe[2];
	int32 Hem[6][2];
	float AnkleHeight = 9;

	static TSharedPtr<const FAusterityRig> For(const USkeletalMesh* Mesh);
	int32 Find(FName Name) const { const int32* At = Index.Find(Name); return At ? *At : INDEX_NONE; }
	TMap<FName, int32> Index;
};

struct FAusterityBodyProxy : public FAnimInstanceProxy
{
	FAusterityBodyProxy() = default;
	explicit FAusterityBodyProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

	FAusterityPoseInput In;
	TSharedPtr<const FAusterityRig> Rig;
};

/** Plays baked moves with a native pose graph. There are no animation assets to keep in step with the skeleton. */
UCLASS(Transient, NotBlueprintable)
class AUSTERITYPEOPLE_API UAusterityBodyAnim : public UAnimInstance
{
	GENERATED_BODY()

public:
	FAusterityPoseInput Next;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FAusterityBodyProxy(this); }
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) override { delete Proxy; }
};
