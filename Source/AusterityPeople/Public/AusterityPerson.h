#pragma once

#include "CoreMinimal.h"
#include "AusterityInterfaces.h"
#include "AusterityRide.h"
#include "GameFramework/Pawn.h"
#include "AusterityPerson.generated.h"

class UAusterityBody;
class UCapsuleComponent;
class UStaticMeshComponent;

/** What somebody is busy with when nobody disturbs them. */
UENUM(BlueprintType)
enum class EAusterityDuty : uint8
{
	/** Stand here. Story people and officers do this between orders. */
	Stand,
	/** Follow the pavements. */
	Stroll,
	/** At a stop or in a queue, facing Yaw. */
	Wait,
	/** Looking at goods in a window or on a counter. */
	Shop,
	Sit,
	/** Leaning on a balcony rail. */
	Watch,
	/** Out of the rain. */
	Shelter,
	/** With a birch broom, on the spot. */
	Sweep
};

/**
 * Anybody who is not the player: story characters, officers, drivers pulled from cars and passers-by. Walks with a light
 * mover of its own instead of a movement component, because there are many of them.
 */
UCLASS()
class AUSTERITYPEOPLE_API AAusterityPerson : public APawn, public IAusterityPerson, public IAusterityPassenger
{
	GENERATED_BODY()

public:
	AAusterityPerson();

	/** Cast id, "militia", or "crowd-0" to "crowd-9" for anybody. Set it before FinishSpawning. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Austerity") FName Person = TEXT("commuter");
	/** Uses the light mesh and is moved about by UAusterityCrowd. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Austerity") bool bPasserBy = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Austerity") EAusterityDuty Duty = EAusterityDuty::Stand;
	/** Boxing. Somebody else keeps the score: squares up to the player, is shaken by blows without weakening, never runs. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Austerity") bool bSparring = false;

	UAusterityBody* Body() const { return Figure; }
	bool IsOfficer() const { return bOfficer; }
	/** Would hit the player, or was asked to. */
	bool IsHostile() const;
	bool IsAfraid() const { return Fear > 0; }
	bool IsBusy() const { return Duty != EAusterityDuty::Stroll || Fear > 0 || IsDown() || Dizzy > 0 || Errand.IsSet(); }

	void SetDuty(EAusterityDuty Next, float Yaw, float Seconds = 0);
	/** A blow with a shove in m/s. */
	void Struck(float Damage, const FVector& Shove, bool bPowerful, AActor* By);
	/** Hit by something with wheels, m/s. */
	void Bowled(const FVector& Velocity, AActor* By);
	void Daze(float Seconds);
	void Shove(const FVector& MetresPerSecond);
	/** Something frightening happened over there. */
	void Alarm(const FVector& At, float Strength);
	/** Jump out of the way of this, m/s. */
	void Sidestep(const FVector& Way);

	/** Put a prop from SourceArt/People/Props in the right hand, for good when Seconds is 0. */
	void Hold(FName Prop, float Seconds = 0);

	/** Written by the crowd every frame: keep off other people. m/s. */
	FVector Avoid = FVector::ZeroVector;
	/** Written by the crowd: where the pavement goes next, or none. */
	TOptional<FVector> Path;
	float Pace = 1.35f;
	bool bHurry = false;

	// IAusterityPerson
	virtual FName PersonId() const override { return Person; }
	virtual float Health() const override { return Life; }
	virtual bool IsDown() const override { return Down >= 0; }
	virtual void Hurt(float Damage, const FVector& Direction, AActor* From) override;
	virtual void PlayGesture(FName Gesture, float Duration) override;
	virtual void LookAt(AActor* Target) override { Gaze = Target; }
	virtual void WalkTo(const FVector& Destination, bool bRun) override;

	// IAusterityPassenger
	virtual void BoardingEnded(AActor* Vehicle, EAusterityBoardingEnd End, const FTransform& Where) override;
	bool IsRiding() const { return Ride.Step != FAusterityRide::EStep::None; }

	// APawn
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual FVector GetVelocity() const override { return Velocity * 100; }
	virtual void GetActorEyesViewPoint(FVector& Location, FRotator& Rotation) const override;

	/** Who "crowd-3" or "militia" looks like. */
	static FName Dress(FName Id);

private:
	UPROPERTY() TObjectPtr<UCapsuleComponent> Capsule;
	UPROPERTY() TObjectPtr<UAusterityBody> Figure;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> InHand;

	FAusterityRide Ride;
	bool bOfficer = false, bHero = false;
	float Life = 100, Down = -1, Dizzy = 0, Fear = 0, Grudge = 0, Aiming = 0, Stay = 0;
	/** m/s. */
	FVector Velocity = FVector::ZeroVector, Pushed = FVector::ZeroVector, Danger = FVector::ZeroVector;
	float Falling = 0, Facing = 0, DutyYaw = 0, NextFidget = 3, NextGround = 0, Clock = 0, Stuck = 0, DownTime = 9;
	double Floor = 0;
	bool bFloor = false, bStays = false;
	TOptional<FVector> Errand;
	bool bErrandRun = false;
	FName Carries;
	float HoldLeft = 0;
	float ErrandLeft = 0;
	TWeakObjectPtr<AActor> Gaze, Attacker;
	TWeakObjectPtr<AActor> Notice;
	float NextNotice = 0;

	FVector Want(float Dt);
	void Travel(const FVector& Way, float Dt);
	void Settle(float Dt);
	void Attention(float Dt);
	void Fidget(float Dt);
	void Fall(const FVector& Direction, float Seconds, bool bStay);
	void Colours();
	bool FindFloor(const FVector& At, float Above, float Below, double& Out) const;
};
