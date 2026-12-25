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

/** Mission scenery: models from /Game/Story, and painted shapes for what is too simple to need one. */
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
	/** SM_`Name` of /Game/Story. Its origin and axes are the ones it was modelled with, the original's. */
	class UStaticMeshComponent* Model(const TCHAR* Name, const FVector& At = FVector::ZeroVector, const FRotator& Turn = FRotator::ZeroRotator, bool bSolid = false);
	/** Something nobody sees and nobody walks through. */
	void Block(const FVector& Centre, const FVector& Size);
	/** Paint one slot again, and let it shine. */
	static void Shine(class UStaticMeshComponent* Mesh, const FLinearColor& Colour, float Strength, FName Slot = NAME_None);
	class UTextRenderComponent* Sign(const FString& Text, const FVector& At, float Yaw, float Height, const FColor& Colour);
	/** Candela and centimetres. */
	class UPointLightComponent* Glow(const FVector& At, const FLinearColor& Colour, float Intensity, float Radius);
	/** A loose ball. */
	class UStaticMeshComponent* Roll(const FVector& At, float Size, const FLinearColor& Colour);
	void Show(bool bVisible);

private:
	/** The engine's shapes and its picture material. The cooker only packs what a class refers to. */
	UPROPERTY() TArray<TObjectPtr<UObject>> Packed;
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
	virtual void ApplyImpact(const FVector&, const FVector&, float Damage) override { Condition = FMath::Max(0.f, Condition - Damage * 100); }
	virtual void Repair(float Amount) override { Condition = FMath::Min(100.f, Condition + Amount * 100); }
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
	AActor* SpawnCar(UWorld* World, int32 Style, const FTransform& At, const FString& Edition = FString());
	/** Outfit, seed and task are for people without an entry in the cast. Each is used if the actor has a property of that name. */
	AActor* SpawnPerson(UWorld* World, FName Person, const FTransform& At, const FString& Outfit = FString(), int32 Seed = 0, const FString& Task = FString());
	/** The people and vehicles areas are not linked here, so their actors are prepared by property name. */
	void Fill(AActor* Actor, const TCHAR* Name, const FString& Value);
	/** The other way round. Empty when there is no such property. */
	FString Read(const AActor* Actor, const TCHAR* Name);
	/** Whether a person fits here without standing inside a car or a loose thing. */
	bool HasRoom(const UWorld* World, const FVector& Ground);
	/** Height of the ground here, or no value while the level is still loading around it. */
	TOptional<double> Ground(const UWorld* World, const FVector& At, const TArray<const AActor*>& Ignore = {});
}
