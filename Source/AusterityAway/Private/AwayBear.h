#pragma once

#include "CoreMinimal.h"
#include "AusterityInterfaces.h"
#include "Core/Pass.h"
#include "GameFramework/Pawn.h"
#include "AwayBear.generated.h"

class UCapsuleComponent;
class UPoseableMeshComponent;

/** One brown bear. The pack decides what it wants, this is its weight, its hide and its pain. */
UCLASS(NotBlueprintable, NotPlaceable)
class AAusterityBear : public APawn, public IAusterityPerson
{
	GENERATED_BODY()

public:
	AAusterityBear();
	virtual void BeginPlay() override;

	/** What the pack wants of it this frame. Speeds in cm/s. */
	struct FOrder
	{
		FVector Velocity = FVector::ZeroVector;
		float Yaw = 0, Accel = 900;
		bool bRear = false, bHunting = false;
		/** The swipe, 0 to 1. */
		float Swipe = 0;
	};
	void Wake(const FVector& Ground, float Yaw, int32 InSeed);
	void Rest();
	void Follow(const FOrder& Order, const Away::Mountain& Land, bool bNear, float Dt);
	void Roar() { Voice = 1; }
	/** Dazed by light, mist or a blow. */
	void Stun(float Seconds) { Stunned = FMath::Max(Stunned, Seconds); }
	/** Run over or thrown back, cm/s. */
	void Shove(const FVector& Push) { Slide += Push; }
	bool IsHelpless() const { return Stunned > 0 || Life <= 0; }
	bool IsAwake() const { return bAwake; }
	FVector Feet() const;

	virtual FName PersonId() const override { return TEXT("bear"); }
	virtual float Health() const override { return Life; }
	virtual bool IsDown() const override { return !bAwake || Life <= 0; }
	virtual void Hurt(float Damage, const FVector& Direction, AActor* From) override;
	virtual void PlayGesture(FName, float) override {}
	virtual void LookAt(AActor*) override {}
	virtual void WalkTo(const FVector&, bool) override {}

	/** Pain it has not answered yet. The pack turns it on whoever did it. */
	bool bProvoked = false;
	UPROPERTY(VisibleAnywhere, Category = "Austerity") TObjectPtr<UCapsuleComponent> Body;
	UPROPERTY(VisibleAnywhere, Category = "Austerity") TObjectPtr<UPoseableMeshComponent> Hide;

private:
	Away::Skeleton Frame;
	Away::Stance Stance;
	/** Where the importer put every joint, and which quarter turn leads there from the original's axes. */
	struct FJoint { int32 Bone = INDEX_NONE, Parent = -1; FMatrix Bind = FMatrix::Identity; FVector Rest = FVector::ZeroVector; };
	FJoint Joints[Away::Skeleton::Count];
	TArray<FTransform> Bind, Now;
	int32 Quarter = 0;
	bool bReady = false, bAwake = false;
	int32 Seed = 0;
	float Life = 100, Stunned = 0, Voice = 0, Ache = 0, Fallen = 0, Paw = 1;
	bool bSwiping = false;
	double Clock = 0;
	FVector Velocity = FVector::ZeroVector, Slide = FVector::ZeroVector;
	FRotator Lean = FRotator::ZeroRotator;
	void Rig();
	void Draw(float Dt);
	FVector Turn(double X, double Y, double Z) const;
};
