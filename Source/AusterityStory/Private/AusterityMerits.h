#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AusterityMerits.generated.h"

struct FAusterityEvent;

/**
 * The 48 medals. Marks only ever go up, so a new campaign never takes one back. They live in the Profile slot as progress by
 * medal, with the collections as bits in "sets".
 */
UCLASS()
class UAusterityMerits : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	struct FMedal
	{
		FName Id;
		FString Group, Title, Goal, Hint;
		int32 Total = 1;
	};

	static UAusterityMerits* Get(const UObject* Context);
	virtual void OnWorldBeginPlay(UWorld& World) override;
	virtual void Deinitialize() override;
	virtual void Tick(float Seconds) override;
	virtual TStatId GetStatId() const override;

	/** A new session: read the cabinet again. */
	void Open(bool bCity);
	const TArray<FMedal>& Medals() const { return Cabinet; }
	const FMedal* Medal(FName Id) const { return Cabinet.FindByPredicate([Id](const FMedal& Each) { return Each.Id == Id; }); }
	int32 Progress(FName Id) const { return Marks.FindRef(Id); }
	bool IsEarned(FName Id) const;
	int32 Count() const;
	/** Something worth a medal happened. */
	void Earn(FName Feat);
	/** Look at the campaign, the archive and the pocket book now. */
	void Observe();

private:
	TArray<FMedal> Cabinet;
	TMap<FName, int32> Marks;
	/** Bits of what is in each collection. */
	TMap<FName, int32> Sets;
	TArray<FVector> Stops;
	TArray<FName> Pending;
	FName Last;
	bool bOpen = false, bDirty = false;
	float Wait = 0, Announce = 0;
	/** The pursuit has reached five stars since the last calm. */
	bool bHunted = false;

	void Mark(FName Id, int32 Value = 1);
	void Collect(FName Id, int32 Index);
	void OnFeat(const FAusterityEvent& Event);
	void OnDetained(const FAusterityEvent& Event);
	void Save();
};
