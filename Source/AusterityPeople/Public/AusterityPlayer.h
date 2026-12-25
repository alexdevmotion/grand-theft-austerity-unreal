#pragma once

#include "CoreMinimal.h"
#include "AusterityFight.h"
#include "AusterityInterfaces.h"
#include "AusterityRide.h"
#include "GameFramework/Character.h"
#include "AusterityPlayer.generated.h"

class UAusterityBody;
struct FInputActionValue;

/**
 * Ilie on foot. One body serves both views. The class is split by subject: this file's walking, looking and using
 * things in AusterityPlayer.cpp, cars in AusterityPlayerCar.cpp and fighting in AusterityPlayerFight.cpp.
 */
UCLASS()
class AUSTERITYPEOPLE_API AAusterityPlayer : public ACharacter, public IAusterityPerson, public IAusterityPlayerBody, public IAusterityPassenger, public IAusterityPersistent
{
	GENERATED_BODY()

public:
	AAusterityPlayer(const FObjectInitializer& Initializer);

	/** Cast id. Who the player looks like. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Austerity") FName Person = TEXT("ilie");

	UAusterityBody* Body() const { return Figure; }
	const FAusterityFight& Fighting() const { return Fight; }
	EAusterityWeapon Weapon() const { return Held; }
	/** Charges left in a device, and its size. */
	int32 Cells(EAusterityWeapon Device) const { return Charge[int32(Device)]; }
	/** What the interact key would use now. */
	AActor* Focus() const { return FocusActor.Get(); }
	bool IsFirstPerson() const { return bFirstPerson; }
	void SetFirstPerson(bool bOn);
	bool IsBoarding() const { return Ride.Step != FAusterityRide::EStep::None; }
	bool IsSeated() const { return Ride.Step == FAusterityRide::EStep::Seated; }
	/** Down behind something low while somebody aims at him. */
	bool IsDucked() const { return bDucked; }
	/** Blows and shots that reached somebody, for tests. */
	int32 Blows = 0;

	/** Presses that a script or a test can make too. */
	void Strike(bool bHeavy);
	void Guard(bool bDown) { bGuardDown = bDown; }
	void Dodge();
	void Aim(bool bDown);
	void Trigger(bool bDown) { bTrigger = bDown; }
	void Draw(EAusterityWeapon Next);
	/** "fists", "pulse", "scatter", "arc", "spanner" or "signal", with this many flares for the last one. */
	void Equip(FName Weapon, int32 Flares);
	void Move(const FVector2D& Way, bool bRun) { Scripted = Way; bScriptedRun = bRun; }
	/** Run into by something with wheels, m/s. */
	void Bowled(const FVector& Velocity, AActor* By);
	bool UseFocus();
	bool Leap();

	// IAusterityPerson
	virtual FName PersonId() const override { return Person; }
	virtual float Health() const override { return Life; }
	virtual bool IsDown() const override { return DownFor >= 0; }
	virtual void Hurt(float Damage, const FVector& Direction, AActor* From) override;
	virtual void PlayGesture(FName Gesture, float Duration) override;
	virtual void LookAt(AActor* Target) override { Gaze = Target; }
	virtual void WalkTo(const FVector& Destination, bool bRun) override;

	// IAusterityPlayerBody
	virtual void PlaceOnFoot(const FVector& Ground, float Yaw) override;
	virtual void PlaceInVehicle(AActor* Vehicle) override;
	virtual void Board(AActor* Vehicle) override;
	virtual void Carry(AActor* Thing) override;
	virtual void Warm(float Seconds) override;

	// IAusterityPassenger
	virtual void BoardingEnded(AActor* Vehicle, EAusterityBoardingEnd End, const FTransform& Where) override;

	// IAusterityPersistent
	virtual void SaveState(FJsonObject& Out) const override;
	virtual void LoadState(const FJsonObject& In) override;

	// APawn
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float Dt) override;
	virtual void SetupPlayerInputComponent(UInputComponent* Component) override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void CalcCamera(float Dt, FMinimalViewInfo& Out) override;
	virtual void Landed(const FHitResult& Hit) override;

private:
	enum class EVault : uint8 { None, Over, Up };

	UPROPERTY() TObjectPtr<UAusterityBody> Figure;
	/** What he has on, by its id in the rack of Data/story/life.json. None is the courier's jacket. */
	FName Outfit;
	void Wear(FName Next);
	/** Casts the whole man's shadow while the head is hidden from his own eyes. */
	UPROPERTY() TObjectPtr<USkeletalMeshComponent> Shade;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> InHand;
	UPROPERTY() TObjectPtr<class UPointLightComponent> Flash;

	// ---- Walking and looking ----
	FVector2D Stick = FVector2D::ZeroVector, Scripted = FVector2D::ZeroVector;
	bool bScriptedRun = false, bSprint = false, bStroll = false, bFirstPerson = false;
	float Facing = 0, WarmLeft = 0, Slow = 0, StepPhase = 0, Coyote = 0;
	TWeakObjectPtr<AActor> FocusActor, NearCar, Gaze, Load;
	TWeakObjectPtr<AActor> Glance;
	float NextFocus = 0, NextGlance = 0;
	TOptional<FVector> Errand;
	bool bErrandRun = false;
	float ErrandLeft = 0;
	/** Movement that is not the player's own: a lunge, a dodge, a shove. World m/s. */
	FVector Push = FVector::ZeroVector;
	TOptional<FVector> Drive;
	EVault Vaulting = EVault::None;
	float VaultTime = 0, VaultLength = 1;
	FVector VaultFrom, VaultTop, VaultTo;

	bool IsLocked() const;
	/** Hands and feet are free. */
	bool IsFree() const;
	FVector Wish() const;
	void Walk(float Dt);
	void Face(float Yaw, float Dt, float Rate, float Limit);
	void Vault(float Dt);
	void Seek(float Dt);
	void Steps(float Dt);
	void Attention(float Dt);
	void SetSolid(bool bSolid);
	void OnLookMouse(const FInputActionValue& Value);
	void OnLookStick(const FInputActionValue& Value);
	void OnVehicle();

	// ---- Camera ----
	FVector ArmPivot = FVector::ZeroVector;
	float ArmLength = 341, ArmSide = 43, ArmField = 80, Indoors = 0, ArmPitch = 0, Shake = 0, Recoil = 0;
	FVector EyeLocal = FVector(12, 0, 68);
	bool bArmReady = false, bBodyHidden = false;
	/** A car's cockpit camera sits where his eyes are. His own choice of view stays as it is. */
	bool bEyesLent = false;
	/** The body is without its head now. */
	bool bHeadless = false;
	/** The view is out of his own eyes, not merely chosen to be: doors, vaults and falls are seen from behind. */
	bool AtHisEyes() const;
	/** The head goes only while the camera is inside it. */
	void MindHead();
	void Eye(float Dt, FMinimalViewInfo& Out);
	void Arm(float Dt, FMinimalViewInfo& Out);
	void HideFor(bool bHidden);
	/** The body that only throws his shadow in first person wears what he wears. */
	void DressShade();

	// ---- Cars ----
	FAusterityRide Ride;
	void Riding(float Dt);

	// ---- Fighting ----
	FAusterityFight Fight;
	EAusterityWeapon Held = EAusterityWeapon::Fists, Pocket = EAusterityWeapon::Pulse;
	int32 Charge[6] = {0, 12, 5, 7, 0, 6};
	float Life = 100, LastHurt = -100, Stun = 0, DownFor = -1, NextShot = 0, NextBlock = 0, Reload = 0, AimBlend = 0;
	bool bGuardDown = false, bAim = false, bTrigger = false;
	/** Another area has put something in his hands, such as a bow or oars: no punches, and aiming draws nothing. */
	bool bHandsFull = false;
	/** Where that thing is held: its owner's components called GripLeft and GripRight, while they are visible. */
	TWeakObjectPtr<USceneComponent> Grips[2];
	/** His own choice of view while a ride has another. */
	TOptional<bool> ViewBefore;
	TWeakObjectPtr<AActor> Foe;
	FVector DodgeWay = FVector::ZeroVector;
	float Clock = 0;
	/** Seconds until the mouse turns the view: after he was put somewhere, and after a panel. */
	float MouseRest = 0;
	int32 LastMelee = 0;
	void Battle(float Dt);
	void Begin();
	void Contact();
	void Fire();
	void Reloading();
	AActor* PickFoe(float Range, const FVector& Way, float Cone) const;
	FVector Muzzle() const;
	void Fall(const FVector& Direction);
	void Send(const TCHAR* Id, float Strength, const FVector& At = FVector::ZeroVector, AActor* Target = nullptr);
	void ShowHeld();

	// ---- Cover ----
	/** Whoever aimed or fired at him last, and until when he minds. */
	TWeakObjectPtr<AActor> Threat;
	float ThreatUntil = 0, NextCover = 0;
	bool bDucked = false;
	void TakeCover();
	/** Something solid stands between him and a shot from there. */
	bool IsCoveredFrom(const AActor* From) const;
};
