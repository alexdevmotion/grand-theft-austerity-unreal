#include "LifeShift.h"

FLifeShift::FLifeShift(bool bInPress, int32 InSequence)
	: bPress(bInPress), Sequence(InSequence), Shipped(Shipment(InSequence)), Pace(FMath::Min(1.33, 1 + 0.045 * InSequence))
{
}

/** The original's generator, number for number: on some shifts there are not enough good parts for the quota. */
TArray<FLifeShift::FPart> FLifeShift::Shipment(int32 Sequence)
{
	uint32 Seed = 0x97a4eu ^ (uint32(Sequence + 11) * 0x9e3779b9u);
	const auto Next = [&Seed] {
		Seed = Seed * 1664525u + 1013904223u;
		return Seed / 4294967296.0;
	};
	TArray<FPart> Out;
	for (int32 I = 0; I < Parts; I++)
	{
		FPart Part;
		Part.Diameter = 62 + FMath::FloorToInt32(Next() * 5);
		Part.Target = 0.25 + 0.5 * Next();
		Part.Speed = (1.4 + I * 0.12 + 0.25 * Next()) * (1 + FMath::Min(Sequence, 7) * 0.026);
		Out.Add(Part);
	}
	int32 Order[Parts - 1];
	for (int32 I = 0; I < Parts - 1; I++) Order[I] = I + 1;
	for (int32 I = Parts - 2; I > 0; I--) Swap(Order[I], Order[FMath::FloorToInt32(Next() * (I + 1))]);
	Out[Order[0]].Diameter = Next() < 0.5 ? 61 : 69;
	Out[Order[1]].Holes = 3;
	if (Sequence % 2 == 0) Out[Order[2]].Diameter = 68;
	return Out;
}

FLifeShift::FWage FLifeShift::Wage() const
{
	FWage Out;
	if (Decisions < PartsForPay) return Out;
	Out.Base = 24;
	Out.Piecework = Correct * 7;
	Out.Bonus = (Passed >= Quota ? 30 : 0) + (IsPerfect() ? 18 : 0);
	return Out;
}

TOptional<bool> FLifeShift::Decide(ELifeVerdict Verdict)
{
	if (IsComplete() || Transfer > 0) return {};
	if (Verdict != ELifeVerdict::Miss && bPress != (Verdict == ELifeVerdict::Stamp)) return {};
	const FPart& Now = Part();
	const bool bGood = bPress ? FMath::Abs(Pointer() - Now.Target) <= Tolerance() : Now.Holes == 4 && FMath::Abs(64 - Now.Diameter) <= 2;
	const bool bMissed = Verdict == ELifeVerdict::Miss;
	const bool bApproved = Verdict == ELifeVerdict::Pass || (Verdict == ELifeVerdict::Stamp && bGood);
	const bool bRight = !bMissed && (bPress ? bGood : bApproved == bGood);
	Passed += bApproved;
	Decisions += !bMissed;
	Correct += bRight;
	Transfer = Slide;
	bLastRight = bRight;
	Feedback = bMissed ? TEXT("Missed the part")
		: bPress ? (bGood ? TEXT("Good impression") : TEXT("Outside the die"))
		: bRight ? (bApproved ? TEXT("Passed inspection") : TEXT("Fault caught"))
		: bApproved ? TEXT("Fault sent through") : TEXT("Good part returned");
	return bRight;
}

TOptional<bool> FLifeShift::Tick(double Seconds)
{
	if (IsComplete()) return {};
	if (Transfer > 0)
	{
		Transfer = FMath::Max(0.0, Transfer - Seconds);
		if (Transfer <= 0)
		{
			Index++;
			Clock = 0;
		}
		return {};
	}
	Clock += Seconds;
	if (Index > 0 && Clock > Deadline()) return Decide(ELifeVerdict::Miss);
	return {};
}
