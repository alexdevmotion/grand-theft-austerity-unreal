#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

enum class ELifeVerdict : uint8 { Pass, Return, Stamp, Miss };

/** One shift at Uzina 23 August: eight parts, a quota of six. The shipment depends only on how many shifts were paid before. */
class FLifeShift
{
public:
	static constexpr int32 Parts = 8;
	static constexpr int32 Quota = 6;
	static constexpr int32 PartsForPay = 4;
	/** Seconds the conveyor takes between two parts. */
	static constexpr double Slide = 0.71;

	struct FPart
	{
		int32 Diameter = 64;
		int32 Holes = 4;
		double Target = 0.5;
		double Speed = 1;
	};
	struct FWage
	{
		int32 Base = 0;
		int32 Piecework = 0;
		int32 Bonus = 0;
		int32 Net() const { return Base + Piecework + Bonus; }
	};

	FLifeShift(bool bInPress, int32 InSequence);
	static TArray<FPart> Shipment(int32 Sequence);

	/** Whether the answer was right, or nothing when no answer is wanted now. */
	TOptional<bool> Decide(ELifeVerdict Verdict);
	/** False when a part went by unanswered. */
	TOptional<bool> Tick(double Seconds);

	const FPart& Part() const { return Shipped[FMath::Min(Parts - 1, Index)]; }
	double Deadline() const { return (bPress ? 4.4 : 5.2) / Pace; }
	/** Where the press needle is, 0 to 1. */
	double Pointer() const { return 0.5 - 0.5 * FMath::Cos(Clock * Part().Speed); }
	double Tolerance() const { return (Index < 2 ? 0.17 : 0.125) / Pace; }
	/** The first part waits for the player. */
	double Remaining() const { return Index == 0 ? 1 : FMath::Clamp(1 - Clock / Deadline(), 0.0, 1.0); }
	bool IsComplete() const { return Index >= Parts; }
	bool IsMoving() const { return Transfer > 0; }
	bool IsPerfect() const { return Correct == Parts; }
	FWage Wage() const;

	const bool bPress;
	const int32 Sequence;
	int32 Index = 0;
	int32 Passed = 0;
	int32 Correct = 0;
	int32 Decisions = 0;
	bool bLastRight = true;
	FString Feedback;

private:
	TArray<FPart> Shipped;
	const double Pace;
	double Clock = 0;
	double Transfer = 0;
};
