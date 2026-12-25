#pragma once

#include "AusterityMix.h"
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "AusteritySoundBook.generated.h"

class USoundWave;
struct FStreamableHandle;

struct FAusterityCaption
{
	float Start = 0, End = 0;
	FString Text, English;
};

/** One row of Data/audio/cues.json. */
struct FAusterityCue
{
	FName Id;
	FString Bank, Speaker, Text, English;
	FSoftObjectPath Asset;
	float Duration = 0;
	float Level = 1;
	bool bLoop = false;
	/** The recording may be missing from this build. */
	bool bLocal = false;
	EAusterityBus Bus = EAusterityBus::Effects;
	/** Words sung or spoken inside a longer recording. */
	TArray<FAusterityCaption> Captions;
};

/** Every recording by name. */
UCLASS()
class UAusteritySoundBook : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UAusteritySoundBook* Get(const UObject* WorldContext);
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	const FAusterityCue* Find(FName Id) const { return Cues.Find(Id); }
	/** The sound, wired to its fader. Null when the recording is not in this build. */
	USoundWave* Wave(FName Id);
	bool Has(FName Id) { return Wave(Id) != nullptr; }
	int32 Num() const { return Cues.Num(); }
	const TMap<FName, FAusterityCue>& All() const { return Cues; }

private:
	TMap<FName, FAusterityCue> Cues;
	UPROPERTY(Transient) TMap<FName, TObjectPtr<USoundWave>> Waves;
	TSet<FName> Absent;
	TSharedPtr<FStreamableHandle> Loading;
};
