#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Templates/PimplPtr.h"
#include "AusterityAudio.generated.h"

struct FAusterityAudioParts;
struct FAusterityEvent;
struct FAusterityRig;

/**
 * The sound of one level. It listens to the lines, the events and the state in AusterityCore, finds vehicles by their
 * interface and places by their tags, and plays everything. Other modules never call it.
 */
UCLASS()
class UAusterityAudio : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UAusterityAudio* Get(const UObject* WorldContext);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override;
	virtual void OnWorldBeginPlay(UWorld& World) override;
	virtual void Deinitialize() override;
	virtual void Tick(float Dt) override;
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual TStatId GetStatId() const override;

	/** What is playing, for the console, tests and the parity report. */
	FString Describe() const;
	FAusterityRig* Rig() const;
	FAusterityAudioParts* Parts() const { return Impl.Get(); }

private:
	TPimplPtr<FAusterityAudioParts> Impl;
	FDelegateHandle Spawned, LevelAdded, Lines, Events, Stars, Sliders;
	TArray<TWeakObjectPtr<AActor>> Late;
	double ScanAt = 0;
	TWeakObjectPtr<UObject> Keys;

	void Heard(const FAusterityEvent& Event);
	void Watch(AActor* Actor);
	void BindKeys();
	void ReadSliders();
	void See(float Dt);
};
