#pragma once

#include "CoreMinimal.h"
#include "AusterityEvents.h"
#include "AusterityInterfaces.h"
#include "AusterityState.h"
#include "GameFramework/Actor.h"

#include <string>

#include "AwayKit.generated.h"

class ACharacter;
class USkeletalMeshComponent;
class UStaticMeshComponent;

/** Somewhere to press E. The rules behind it decide what it says and does. */
UCLASS(NotBlueprintable, NotPlaceable)
class AAusterityAwaySpot : public AActor, public IAusterityInteractable
{
	GENERATED_BODY()

public:
	AAusterityAwaySpot();
	static AAusterityAwaySpot* Spawn(UWorld* World, FName Id, const FVector& At, TFunction<FString()> Prompt, TFunction<void()> Use, float Reach = 300, int32 Priority = 60);

	virtual FVector InteractionPoint() const override { return GetActorLocation(); }
	virtual float InteractionRadius() const override { return Reach; }
	virtual FText InteractionPrompt(const APawn* Player) const override { return FText::FromString(Prompt ? Prompt() : FString()); }
	virtual void Interact(APawn* Player) override { if (Use) Use(); }
	virtual int32 InteractionPriority() const override { return Priority; }

	UPROPERTY(VisibleAnywhere, Category = "Austerity") FName Id;
	float Reach = 300;
	int32 Priority = 60;
	TFunction<FString()> Prompt;
	TFunction<void()> Use;
};

/** Small things that every part of this module needs. */
namespace AwayKit
{
	std::string Read(const TCHAR* Relative);
	inline FString Text(const std::string& From) { return UTF8_TO_TCHAR(From.c_str()); }

	/** The player's body when it is on foot, or null. */
	ACharacter* Walker(const UObject* Context);
	/** The player on foot or their car. */
	AActor* Traveller(const UObject* Context);
	bool IsDriving(const UObject* Context);
	/** Under the soles. */
	FVector Feet(const ACharacter& Body);
	/** The player is pushing the stick. Errands count too. */
	bool IsPushing(const ACharacter& Body);
	void Place(const UObject* Context, const FVector& Ground, float Yaw);
	void Walk(ACharacter& Body, const FVector& To, bool bRun = false);
	/** Highest solid thing under a point, or the fallback. */
	double Ground(const UWorld& World, const FVector& At, double Fallback, double Above = 300, double Below = 1500);

	void Cue(const UObject* Context, const TCHAR* Id);
	void Action(const UObject* Context, const TCHAR* Id, float Strength, const FVector& At, AActor* Source = nullptr);
	void Toast(const UObject* Context, const FString& Text, float Seconds = 4);
	void Say(const UObject* Context, FName Cue, const FString& Speaker, const FString& Romanian, const FString& English, int32 Priority = 45, float Seconds = 0, AActor* From = nullptr);
	void Fade(const UObject* Context, float From, float To, float Seconds);

	UStaticMeshComponent* Mesh(AActor& Owner, USceneComponent* Parent, const TCHAR* Path, bool bSolid = false);
	/** Somebody from the people area, or null before it is loaded. Duty is a name from EAusterityDuty. */
	AActor* Person(UWorld* World, FName Id, const TCHAR* Duty, const FVector& Ground, float Yaw, bool bPasserBy = false);
	/** The figure people see, by the name of its class: the area that owns it is not a dependency. */
	USkeletalMeshComponent* Seen(const AActor& Somebody);
	/** The player's own presses, whoever else listens to the same key. */
	void Bind(UObject* Owner, const TCHAR* Action, TFunction<void()> Do);
	/** True on the press and false on the release. */
	void Hold(UObject* Owner, const TCHAR* Action, TFunction<void(bool)> Do);

	TSharedRef<FJsonObject> Book(const UObject* Context, const TCHAR* Section);
	void Keep(const UObject* Context, const TCHAR* Section, const TSharedRef<FJsonObject>& Book);
}
