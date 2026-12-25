#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "LifeData.h"

/**
 * One line at a counter. The player holds a place in person or leaves a bag in it, and both lines keep moving on their own.
 * It knows the rules and the people's order. The life subsystem moves the actual people.
 */
class FLifeQueue
{
public:
	enum class EStatus : uint8 { Idle, Waiting, Held, Closed };
	enum class EEvent : uint8 { None, Forward, YourTurn, Lost };
	/** Seconds a bag keeps the first place. */
	static constexpr double Grace = 24;

	explicit FLifeQueue(bool bInFruit);

	void Reset(int32 Shifts, bool bStocked);
	bool Join();
	void Leave();
	void Cancel();
	void Close();
	EEvent Tick(double Seconds);

	TSharedPtr<FJsonObject> Save() const;
	void Load(const FJsonObject& Saved, int32 Shifts);

	const FLifeQueueLayout& Layout() const { return bFruit ? FLifeData::Get().FruitLine : FLifeData::Get().RationLine; }
	int32 Seats() const { return Layout().Places.Num() - 1; }
	/** The player's place, or the back of the line. */
	const FStoryPose& Goal() const { return Layout().Places[FMath::Clamp(Ahead, 0, Seats())]; }
	bool IsActive() const { return Status == EStatus::Waiting || Status == EStatus::Held; }
	bool IsReady() const { return IsActive() && Ahead == 0; }
	int32 SecondsLeft() const { return FMath::CeilToInt32(Left + FMath::Max(0.0, Ahead * Layout().Serve - Clock)); }
	const TCHAR* Name() const { return bFruit ? TEXT("Fructe și legume") : TEXT("Alimentara"); }

	const bool bFruit;
	EStatus Status = EStatus::Idle;
	int32 Ahead = 0;
	int32 Cycle = -1;
	/** Counts the visits, so the neighbours do not repeat themselves. */
	int32 Exchange = -1;

private:
	double Clock = 0;
	double Left = Grace;
};
