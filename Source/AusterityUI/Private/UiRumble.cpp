#include "UiRumble.h"

#include "AusterityControls.h"
#include "AusterityEvents.h"
#include "AusteritySettings.h"
#include "AusterityState.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "UiStage.h"

namespace
{
	/** Both motors 0 to 1, then milliseconds. */
	struct FPulse { float Strong, Weak, Time; };

	void Play(UUiStage& Stage, const FPulse& Pulse)
	{
		const UAusteritySettings* Settings = Stage.Settings();
		APlayerController* Player = Stage.Player();
		if (!Player || !Settings || !Settings->Current().bVibration || !Stage.Controls() || !Stage.Controls()->IsPad()) return;
		const float Seconds = Pulse.Time / 1000;
		Player->PlayDynamicForceFeedback(Pulse.Strong, Seconds, true, false, true, false);
		Player->PlayDynamicForceFeedback(Pulse.Weak, Seconds, false, true, false, true);
	}

	/** Something the player did, or that was done to the player on foot. */
	void Act(UUiStage& Stage, const FAusterityEvent& Event)
	{
		static const TMap<FName, FPulse> Pulses = {
			{TEXT("parry"), {0.31f, 0.89f, 65}}, {TEXT("block"), {0.24f, 0.45f, 57}}, {TEXT("hurt"), {0.62f, 0.32f, 120}}, {TEXT("punch"), {0.24f, 0.45f, 57}}, {TEXT("heavy"), {0.71f, 0.45f, 98}},
			{TEXT("ironHit"), {0.71f, 0.73f, 98}}, {TEXT("pulse"), {0.14f, 0.46f, 48}}, {TEXT("scatter"), {0.58f, 0.68f, 92}}, {TEXT("arc"), {0.2f, 0.83f, 108}}, {TEXT("signal"), {0.82f, 0.65f, 129}},
			{TEXT("doorShut"), {0.21f, 0.11f, 64}}, {TEXT("land"), {0.19f, 0.07f, 54}},
		};
		const UAusterityState* State = Stage.State();
		if (!State || !Event.Source || Event.Source != Cast<AActor>(State->PlayerOnFoot.Get())) return;
		if (const FPulse* Pulse = Pulses.Find(Event.Id)) Play(Stage, *Pulse);
	}

	/** Bodywork and shins. */
	void Hit(UUiStage& Stage, const FAusterityEvent& Event)
	{
		const UAusterityState* State = Stage.State();
		const AActor* Body = State ? (State->PlayerVehicle.IsValid() ? State->PlayerVehicle.Get() : Cast<AActor>(State->PlayerOnFoot.Get())) : nullptr;
		if (!Body || (Event.Source != Body && Event.Target != Body) || Event.Value < 1.2) return;
		const float Hard = FMath::Min(30.f, float(Event.Value) * 1.6f);
		Play(Stage, {FMath::Min(0.89f, 0.22f + Hard * 0.029f), 0.32f, FMath::Min(154.f, 58 + Hard * 3)});
	}
}

void UiRumble::Listen(UUiStage& Stage)
{
	UAusterityEvents* Events = Stage.GetGameInstance()->GetSubsystem<UAusterityEvents>();
	if (!Events) return;
	Events->On(TEXT("action")).AddWeakLambda(&Stage, [&Stage](const FAusterityEvent& Event) { Act(Stage, Event); });
	Events->On(TEXT("impact")).AddWeakLambda(&Stage, [&Stage](const FAusterityEvent& Event) { Hit(Stage, Event); });
}
