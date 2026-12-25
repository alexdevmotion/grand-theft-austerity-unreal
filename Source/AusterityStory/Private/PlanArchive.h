#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

/** A recorded rally run: ten poses a second as whole centimetres and milliradians in the original's axes. */
struct FPlanRun
{
	int32 Style = 0;
	TArray<int32> Samples;
	TArray<double> Splits;

	void Sample(const FVector& At, double YawDegrees);
	/** Where the car was at this time. */
	FTransform At(double Seconds) const;
	double Length() const { return Samples.Num() / 30.0; }
};

/**
 * The underground archive: annexes, tapes, rumours and records. It belongs to the player and not to a campaign, so it lives
 * in the Profile slot. A damaged entry is left out and the rest stays.
 */
class FPlanArchive
{
public:
	static const TArray<FName>& Jobs();
	static bool IsTape(FName Id) { return Id.ToString().StartsWith(TEXT("vhs-")); }
	static FName Tape(int32 Number) { return FName(*FString::Printf(TEXT("vhs-%d"), Number)); }

	void Load(const TSharedPtr<FJsonObject>& Saved);
	TSharedRef<FJsonObject> Save() const;

	bool Has(FName Id) const { return Done.Contains(Id); }
	/** True the first time. */
	bool Discover(FName Id);
	/** True for a record. The first finish is one. */
	bool Score(FName Job, double Value, const FPlanRun* Run = nullptr);
	double Record(FName Job) const { const double* Found = Best.Find(Job); return Found ? *Found : 0; }

	int32 Annexes() const;
	int32 Tapes() const;
	bool IsComplete() const { return Annexes() == Jobs().Num(); }
	/** All eight tapes put Radio 89,9 on the dial. */
	bool HasRadio() const { return Tapes() == 8; }
	bool HasMedal() const { return Record(TEXT("rally")) > 0 && Record(TEXT("rally")) < 57; }
	/** "19.84 s", "12 turns" or "164 lei". */
	static FString Stamp(FName Job, double Value);

	TOptional<FPlanRun> Ghost;
	int32 Revision = 0;

private:
	TSet<FName> Done;
	TMap<FName, double> Best;
	static bool IsEligible(FName Id);
};
