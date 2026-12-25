#pragma once

#include "AusterityEvents.h"
#include "UiPainter.h"

class UUiStage;

/**
 * What a fight says on the glass: the two corners of a boxing match, the cue to guard, dodge or hit back, what the last blow did,
 * a bar over the head of whoever is on you and the side they are on when they are not in the picture.
 */
class FUiClash
{
public:
	void Attach(const TSharedRef<class FUiHud>& Hud, UUiStage* InStage);
	void Tick(float Seconds);
	/** Behind the slips and the prompt. */
	void Paint(FUi& Ui, float Edge, bool bToast);
	/** A boxing match is on. Its corners take the place of the bar on the slip. */
	bool InRing() const { return Bout.IsSet(); }

	struct FBout
	{
		FString Rival, Nick;
		int32 Round = 1;
		float Own = 1, Theirs = 1, Clock = 0;
		float Age = 0;
	};
	TOptional<FBout> Bout;

	/** `guard` `counter` `combo` `break` `return` `canvas` `won` in the ring, `guard` `counter` `cover` `move` `dodge` in the street. */
	FName Cue;
	/** 0 to 1 as the blow or the shot comes closer. */
	float Closing = 0;

	FString Word;
	bool bDefence = false;
	float WordAge = 100;

	struct FFoe
	{
		/** Over the head, design units. */
		FVector2f At = FVector2f::ZeroVector;
		float Health = 1;
		bool bSeen = true, bWinding = false;
		/** Degrees from where the camera looks, right is positive. */
		float Side = 0;
	};
	TOptional<FFoe> Foe;

private:
	UUiStage* Stage = nullptr;
	TWeakObjectPtr<AActor> Other;
	float OtherAge = 100;
	/** Seconds left and in all, of a blow, a shot and the moment after a parry. */
	float Blow = 0, BlowFor = 1, Shot = 0, ShotFor = 1, Open = 0;
	int32 Streak = 0;
	float StreakAge = 100;

	void OnAction(const FAusterityEvent& Event);
	void OnBout(const FAusterityEvent& Event);
	void Tell(const FString& What, bool bDefends);
	const AActor* Body() const;
	void Find(FUi& Ui);

	void PaintCorners(FUi& Ui, float Edge) const;
	void PaintCue(FUi& Ui) const;
	void PaintWord(FUi& Ui, bool bToast) const;
	void PaintFoe(FUi& Ui, float Edge) const;
};
