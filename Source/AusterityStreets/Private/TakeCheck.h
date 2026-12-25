#pragma once

#include "CoreMinimal.h"

class AAusterityStreetFigure;
class ACameraActor;
struct FStreets;

/**
 * Takes occupied cars the way the player does, from the command line: -StreetsTake=car,patrol,van
 * Each one has to end with the figure at the wheel, the driver on the pavement and the right number of stars.
 */
class FTakeCheck
{
public:
	explicit FTakeCheck(TArray<FString> InKinds) : Kinds(MoveTemp(InKinds)) {}
	/** True when all of them are done. */
	bool Tick(FStreets& Streets, double Dt, ACameraActor* Camera);
	TFunction<void(const FString&)> Picture;

private:
	enum class EStep : uint8 { Begin, Look, Board, Drive, Done };
	TArray<FString> Kinds;
	EStep Step = EStep::Begin;
	TWeakObjectPtr<AAusterityStreetFigure> Hero;
	TWeakObjectPtr<APawn> Car;
	double Time = 0, Since = 0;
	int32 At = 0, Good = 0, Moved = 0;
	bool bPulled = false;

	APawn* Find(FStreets& Streets) const;
	void Next(EStep To) { Step = To, Since = Time; }
	void End(FStreets& Streets, bool bGood, const TCHAR* How);
};
