#include "UiRoot.h"

#include "AusterityControls.h"
#include "AusteritySettings.h"
#include "AusterityState.h"
#include "Engine/Console.h"
#include "Engine/GameViewportClient.h"
#include "UiStage.h"

void SUiRoot::Construct(const FArguments& Args, UUiStage* InStage)
{
	Stage = InStage;
	SetVisibility(EVisibility::HitTestInvisible);
	SetCanTick(true);
}

void SUiRoot::Tick(const FGeometry& Geometry, const double Time, const float Seconds)
{
	if (UUiStage* Live = Stage.Get()) Live->Tick(FMath::Min(Seconds, 0.1f));
}

int32 SUiRoot::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull, FSlateWindowElementList& Out,
	int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	UUiStage* Live = Stage.Get();
	if (!Live || Geometry.GetLocalSize().GetMin() < 8) return Layer;
	FUi Ui(Geometry, Out, Layer, Live->Art(), Live->Controls());
	Live->Paint(Ui);
	return Ui.Flush();
}

bool FUiInput::Listening() const
{
	const UUiStage* Live = Stage.Get();
	if (!Live || !Live->GetGameInstance()) return false;
	const UGameViewportClient* Client = Live->GetGameInstance()->GetGameViewportClient();
	if (!Client || !Client->Viewport || !Client->Viewport->HasFocus()) return false;
	return !Client->ViewportConsole || !Client->ViewportConsole->ConsoleActive();
}

bool FUiInput::Latch(const FKey& Key, bool bDown)
{
	const UAusteritySettings* Settings = Stage->Settings();
	const UAusterityState* State = Stage->State();
	// A page or a car gives the keys another meaning, and the game has let go of everything by then.
	if (!Settings || !Settings->Current().bToggleHolds || Stage->HasPage() || !State || State->HasPanel() || State->PlayerVehicle.IsValid())
	{
		Held.Reset();
		return false;
	}
	EHeld* Now = Held.Find(Key);
	if (!Now)
	{
		if (!bDown || !Stage->Controls()) return false;
		for (const TCHAR* Each : {TEXT("sprint"), TEXT("walk"), TEXT("aim"), TEXT("guard"), TEXT("call")})
			if (const FAusterityBinding* Binding = Stage->Controls()->Find(Each); Binding && (Binding->Key == Key || Binding->Spare == Key || (Binding->Pad == Key && !Binding->bPadShift)))
			{
				Held.Add(Key, EHeld::FirstPress);
				break;
			}
		return false;
	}
	if (bDown)
	{
		if (*Now == EHeld::FirstPress) return false;
		*Now = EHeld::SecondPress;
		return true;
	}
	if (*Now == EHeld::FirstPress)
	{
		*Now = EHeld::Latched;
		return true;
	}
	Held.Remove(Key);
	return false;
}

bool FUiInput::HandleKeyDownEvent(FSlateApplication& App, const FKeyEvent& Event)
{
	if (!Listening() || Event.IsCommandDown()) return false;
	if (UAusterityControls* Controls = Stage->Controls()) Controls->NoteDevice(Event.GetKey().IsGamepadKey());
	return Stage->KeyDown(Event.GetKey(), Event.IsRepeat()) || Latch(Event.GetKey(), true);
}

bool FUiInput::HandleKeyUpEvent(FSlateApplication& App, const FKeyEvent& Event)
{
	// Let the game see every release, so nothing sticks when a page opens or closes.
	if (!Listening()) return false;
	Stage->KeyUp(Event.GetKey());
	return Latch(Event.GetKey(), false);
}

bool FUiInput::HandleAnalogInputEvent(FSlateApplication& App, const FAnalogInputEvent& Event)
{
	if (!Listening()) return false;
	if (Event.GetKey().IsGamepadKey())
	{
		// A worn stick rests off centre and a loose trigger never quite shuts. Only a push well past the player's own dead zone means the pad is in hand.
		const FAusterityPreferences& Choices = UAusteritySettings::Read(Stage.Get());
		const float Loose = FMath::Max3(Choices.LeftDeadZone, Choices.RightDeadZone, Choices.TriggerDeadZone);
		if (FMath::Abs(Event.GetAnalogValue()) > FMath::Clamp(Loose + 0.2f, 0.4f, 0.9f))
			if (UAusterityControls* Controls = Stage->Controls()) Controls->NoteDevice(true);
	}
	return Stage->Analog(Event.GetKey(), Event.GetAnalogValue());
}

bool FUiInput::HandleMouseMoveEvent(FSlateApplication& App, const FPointerEvent& Event)
{
	if (!Listening()) return false;
	if (Event.GetCursorDelta().SizeSquared() > 4)
		if (UAusterityControls* Controls = Stage->Controls()) Controls->NoteDevice(false);
	return Stage->PointerMoved(FVector2f(Event.GetScreenSpacePosition()), FVector2f(Event.GetCursorDelta()));
}

bool FUiInput::HandleMouseButtonDownEvent(FSlateApplication& App, const FPointerEvent& Event)
{
	if (!Listening()) return false;
	return Stage->PointerDown(FVector2f(Event.GetScreenSpacePosition()), Event.GetEffectingButton()) || Latch(Event.GetEffectingButton(), true);
}

bool FUiInput::HandleMouseButtonUpEvent(FSlateApplication& App, const FPointerEvent& Event)
{
	return Listening() && (Stage->PointerUp(Event.GetEffectingButton()) || Latch(Event.GetEffectingButton(), false));
}

bool FUiInput::HandleMouseWheelOrGestureEvent(FSlateApplication& App, const FPointerEvent& Event, const FPointerEvent* Gesture)
{
	return Listening() && Stage->Wheel(Event.GetWheelDelta());
}
