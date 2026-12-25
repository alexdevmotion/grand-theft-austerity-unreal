#pragma once

#include "CoreMinimal.h"

/** People who have a place of their own: clerks behind counters, dancers, sunbathers. Only those near the player exist. */
class FAwayFolk
{
public:
	struct FOne
	{
		FName Who;
		FVector At = FVector::ZeroVector;
		float Yaw = 0;
		/** From EAusterityDuty. */
		const TCHAR* Duty = TEXT("Stand");
		/** On his back on a towel, his head behind him. */
		bool bLying = false;
		/** Now and then one of these gestures, when there are any. */
		TArray<FName> Gestures;
		float Every = 9;
		/** Away when this says no. */
		TFunction<bool()> When;
		TWeakObjectPtr<AActor> Body;
		double Next = 0;
	};
	explicit FAwayFolk(AActor* InOwner) : Owner(InOwner) {}
	int32 Add(FOne One) { return Everybody.Add(MoveTemp(One)); }
	/** Somebody new each time at the most, and nobody appears in plain sight if it can be helped: Reach is in cm. */
	void Tick(const FVector& Eye, double Clock);
	void Clear();
	FOne& operator[](int32 I) { return Everybody[I]; }
	int32 Num() const { return Everybody.Num(); }
	double Reach = 5200;
	int32 Most = 16;

private:
	TWeakObjectPtr<AActor> Owner;
	TArray<FOne> Everybody;
	double Look = 0;
};
