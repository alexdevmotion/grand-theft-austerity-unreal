#pragma once

#include "CoreMinimal.h"
#include "AusterityBodyAnim.h"
#include "Components/SkeletalMeshComponent.h"
#include "AusterityBody.generated.h"

struct FAusterityLine;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

/** One line of Data/people/cast.json. */
struct AUSTERITYPEOPLE_API FAusterityCastMember
{
	FName Id;
	FString Name;
	/** Metres. */
	float Height = 1.8f;
	bool bWoman = false;
	bool bElder = false;
	bool bCrowd = false;
	/** Voices that belong to this person, as FAusterityLine::Speaker spells them. */
	TArray<FString> Speakers;
	FString Walk = TEXT("walk");

	static const TArray<FAusterityCastMember>& All();
	static const FAusterityCastMember* Find(FName Id);
};

/** How a person is moving this frame. The owner fills it before the body ticks. */
struct FAusterityMotion
{
	/** World velocity, cm/s. */
	FVector Velocity = FVector::ZeroVector;
	bool bAirborne = false;
	bool bCrouch = false;
	bool bCarry = false;
	/** 0 to 1. */
	float Fight = 0;
	float Guard = 0;
	bool bIron = false;
	/** 0 to 1, right arm raised at the look direction. */
	float Aim = 0;
	/** Metres of water. */
	float Wade = 0;
	/** Rise over run underfoot, + is up. */
	float Slope = 0;
	bool bStairs = false;
};

struct FAusterityPlay
{
	float Rate = 1;
	float In = 0.12f;
	float Out = 0.2f;
	EAusterityPart Part = EAusterityPart::Whole;
	/** Stay on the last frame until something else plays. */
	bool bHold = false;
	float Start = 0;
	/** Seconds of the move, or 0 for all of it. */
	float End = 0;
	/** Loops play this long, or for ever when 0. */
	float Seconds = 0;
};

/**
 * A person's body: picks the moves for how it is travelling, layers gestures and blows over them, looks at things,
 * blinks, breathes, talks and gets wet. Players and townspeople use the same one.
 */
UCLASS(ClassGroup = Austerity)
class AUSTERITYPEOPLE_API UAusterityBody : public USkeletalMeshComponent
{
	GENERATED_BODY()

public:
	UAusterityBody();

	/** Dress as somebody from the cast. Returns false when there is no such mesh. */
	bool Become(FName Id);
	/** Change clothes without becoming somebody else. The meshes are SK_<person>_<outfit>. None, or one nobody has sewn, is what they always wear. */
	void Wear(FName Outfit);
	const FAusterityCastMember* Who() const { return Member; }
	float Scale() const { return BodyScale; }

	FAusterityMotion Motion;

	/** One move over the top of everything. A new one replaces the old one with a blend. */
	bool Play(FName Move, const FAusterityPlay& How = FAusterityPlay());
	void StopPlaying(float Out = 0.2f);
	bool IsPlaying(FName Move = NAME_None) const;
	/** Seconds into the current move. */
	float PlayTime() const { return Action.Move ? Action.Time : 0; }
	void SetPlayTime(float Time) { Action.Time = Time; }
	/** Replace standing and walking with a pose such as "sit", "drive" or "lean_wall". None goes back. */
	void SetBase(FName Move, float Blend = 0.3f);
	FName Base() const { return Held.Move ? Held.Move->Name : NAME_None; }

	void SetLook(const FVector& WorldPoint, float Weight = 1);
	void ClearLook() { LookWeight = 0; }
	/** Extra twist of the trunk against the feet, degrees right and up. */
	FVector2f Twist = FVector2f::ZeroVector;
	/** Hold a hand on something, in world space. Weight 0 lets go. Side 0 is left. */
	void Hold(int32 Side, const FTransform& WristInWorld, float Weight, bool bTurn = true);
	/** Moves the figure against its component, cm in component space. */
	FVector Offset = FVector::ZeroVector;

	/** Lips move for this long. */
	void Speak(float Seconds);
	bool IsSpeaking() const { return SpeakLeft > 0; }
	/** A named face: "calm", "smile", "worried", "angry", "effort", "hurt". */
	void SetFace(FName Mood, float Seconds = 0);
	/** 0 dry to 1 soaked, 0 bare to 1 snowed under. Rain and cover change them slowly by themselves. */
	float Wet = 0;
	float Snow = 0;
	bool bSheltered = false;
	/** Hides the face for the owner's own first-person view. */
	void SetFirstPerson(bool bOn);

	/** A joint in world space, from the last evaluated pose. */
	FVector Joint(FName Bone) const { return GetBoneLocation(Bone); }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void OnRegister() override;

	/** Townspeople far from the camera use one painted low-detail mesh. */
	bool bCrowdDetail = false;
	/** Traces under the feet. Off for the crowd. */
	bool bFeet = true;

private:
	struct FPlaying
	{
		const FAusterityMove* Move = nullptr;
		FAusterityPlay How;
		float Time = 0;
		float Weight = 0;
		float Left = 0;
		bool bLeaving = false;
	};
	const FAusterityCastMember* Member = nullptr;
	FName PersonId;
	float BodyScale = 1;
	FPlaying Action, Before, Held, HeldBefore;
	float HeldWeight = 0;

	float Speed = 0, Phase = 0, Clock = 0, Drift = 0;
	FVector2f Heading = FVector2f(1, 0);
	FVector LastVelocity = FVector::ZeroVector;
	float LastYaw = 0, TurnRate = 0;
	FVector2f Tilt = FVector2f::ZeroVector;
	/** 0 upright to 1 crouching. */
	float Duck = 0;
	FVector2f Hem = FVector2f::ZeroVector, HemSpeed = FVector2f::ZeroVector;
	FVector LookAt = FVector::ZeroVector;
	float LookWeight = 0;
	FVector2f Look = FVector2f::ZeroVector, Eyes = FVector2f::ZeroVector, Glance = FVector2f::ZeroVector;
	float NextGlance = 0, NextBlink = 1, Blink = -1;
	float SpeakLeft = 0, SpeakTime = 0, Jaw = 0;
	FName Mood;
	float MoodLeft = 0;
	TMap<FName, float> Face;
	float Ground[2] = {0, 0};
	FVector3f Slope[2] = {FVector3f::UpVector, FVector3f::UpVector};
	float FeetWeight = 0;
	FAusterityPoseInput::FReach Hands[2];
	bool bFirstPerson = false;
	float LastWet = -1, LastSnow = -1;

	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Shades;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Puffs;
	float PuffAge[3] = {9, 9, 9};
	int32 NextPuff = 0;
	float BreathPhase = 0;

	bool IsWoman() const { return Member && Member->bWoman; }
	const FAusterityMove* Find(FName Move) const { return FAusterityMoves::Get().Find(Move, IsWoman()); }
	void Locomotion(float Dt, FAusterityPoseInput& Out);
	void Actions(float Dt, FAusterityPoseInput& Out);
	void Attention(float Dt, FAusterityPoseInput& Out);
	void Expression(float Dt);
	void Weather(float Dt);
	void Feet(float Dt, FAusterityPoseInput& Out);
	void Breathe(float Dt, FAusterityPoseInput& Out);
	static void Advance(FPlaying& P, float Dt);
	void Heard(const FAusterityLine& Line);
	bool bListening = false;
};
