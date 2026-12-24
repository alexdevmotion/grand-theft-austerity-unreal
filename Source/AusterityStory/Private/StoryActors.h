#pragma once

#include "CoreMinimal.h"
#include "AusterityInterfaces.h"
#include "GameFramework/Actor.h"
#include "StoryActors.generated.h"

/** A place in the story that answers E. */
UCLASS(NotBlueprintable, NotPlaceable)
class AAusterityStoryPoint : public AActor, public IAusterityInteractable
{
	GENERATED_BODY()

public:
	AAusterityStoryPoint();
	static AAusterityStoryPoint* Spawn(UWorld* World, FName Id, const FVector& At, TFunction<FString()> Prompt, TFunction<void()> Use);

	virtual FVector InteractionPoint() const override { return GetActorLocation(); }
	virtual float InteractionRadius() const override { return Reach; }
	virtual FText InteractionPrompt(const APawn* Player) const override;
	virtual void Interact(APawn* Player) override;
	virtual int32 InteractionPriority() const override { return Priority; }

	FName Id;
	/** The original's 3.05 m. */
	float Reach = 305;
	int32 Priority = 100;

private:
	TFunction<FString()> Prompt;
	TFunction<void()> Use;
};

/** Mission scenery made of plain shapes until art replaces it. */
UCLASS(NotBlueprintable, NotPlaceable)
class AAusterityStoryProp : public AActor
{
	GENERATED_BODY()

public:
	AAusterityStoryProp();
	enum class EShape : uint8 { Box, Cylinder, Sphere };
	/** Centre and size in centimetres, in the prop's own space. */
	class UStaticMeshComponent* Part(EShape Shape, const FVector& Centre, const FVector& Size, const FLinearColor& Colour,
		const FRotator& Turn = FRotator::ZeroRotator, bool bSolid = false);
	class UTextRenderComponent* Sign(const FString& Text, const FVector& At, float Yaw, float Height, const FColor& Colour);
	void Show(bool bVisible);
};

/** A box on wheels that keeps the campaign playable before the vehicles area has landed. */
UCLASS(NotBlueprintable, NotPlaceable)
class AAusterityStandInCar : public AAusterityStoryProp, public IAusterityVehicle, public IAusterityPersistent
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	virtual FAusterityVehicleStatus VehicleStatus() const override;
	virtual void SetDriveInput(const FAusterityDriveInput& Input) override {}
	virtual void SetDriver(EAusterityDriver Next, AActor*) override { Driver = Next; }
	virtual void SetEngine(bool bOn) override { bEngine = bOn; }
	virtual FTransform DoorStand(int32 Side) const override;
	virtual FTransform Seat(int32 Side) const override;
	virtual void SetDoor(int32, float) override {}
	virtual void ApplyImpact(const FVector&, const FVector&, float Damage) override { Condition = FMath::Max(0.f, Condition - Damage); }
	virtual void Repair(float Amount) override { Condition = FMath::Min(100.f, Condition + Amount); }
	virtual void SaveState(FJsonObject& Out) const override;
	virtual void LoadState(const FJsonObject& In) override;

	UPROPERTY() int32 Style = 0;
	float Condition = 100;
	/** Set by tests that need a moving car. */
	float SpeedKmh = 0;

private:
	EAusterityDriver Driver = EAusterityDriver::Nobody;
	bool bEngine = false;
};

/** Someone to talk to before the people area has landed. */
UCLASS(NotBlueprintable, NotPlaceable)
class AAusterityStandInPerson : public AAusterityStoryProp, public IAusterityPerson
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	virtual FName PersonId() const override { return Person; }
	virtual float Health() const override { return 100; }
	virtual bool IsDown() const override { return false; }
	virtual void Hurt(float, const FVector&, AActor*) override {}
	virtual void PlayGesture(FName, float) override {}
	virtual void LookAt(AActor*) override {}
	virtual void WalkTo(const FVector&, bool) override {}

	UPROPERTY() FName Person;
};

namespace StoryActors
{
	/** The real car or person when its module is loaded, a stand-in otherwise. */
	AActor* SpawnCar(UWorld* World, int32 Style, const FTransform& At);
	AActor* SpawnPerson(UWorld* World, FName Person, const FTransform& At);
	/** Height of the ground here, or no value while the level is still loading around it. */
	TOptional<double> Ground(const UWorld* World, const FVector& At, const TArray<const AActor*>& Ignore = {});
}
