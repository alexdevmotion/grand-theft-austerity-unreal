#include "UiRoot.h"

#include "AusterityControls.h"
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

bool FUiInput::HandleKeyDownEvent(FSlateApplication& App, const FKeyEvent& Event)
{
	if (!Listening() || Event.IsCommandDown()) return false;
	if (UAusterityControls* Controls = Stage->Controls()) Controls->NoteDevice(Event.GetKey().IsGamepadKey());
	return Stage->KeyDown(Event.GetKey(), Event.IsRepeat());
}

bool FUiInput::HandleKeyUpEvent(FSlateApplication& App, const FKeyEvent& Event)
{
	// Let the game see every release, so nothing sticks when a page opens or closes.
	if (Listening()) Stage->KeyUp(Event.GetKey());
	return false;
}

bool FUiInput::HandleAnalogInputEvent(FSlateApplication& App, const FAnalogInputEvent& Event)
{
	if (!Listening()) return false;
	if (FMath::Abs(Event.GetAnalogValue()) > 0.35f && Event.GetKey().IsGamepadKey())
		if (UAusterityControls* Controls = Stage->Controls()) Controls->NoteDevice(true);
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
	return Stage->PointerDown(FVector2f(Event.GetScreenSpacePosition()), Event.GetEffectingButton());
}

bool FUiInput::HandleMouseButtonUpEvent(FSlateApplication& App, const FPointerEvent& Event)
{
	return Listening() && Stage->PointerUp(Event.GetEffectingButton());
}

bool FUiInput::HandleMouseWheelOrGestureEvent(FSlateApplication& App, const FPointerEvent& Event, const FPointerEvent* Gesture)
{
	return Listening() && Stage->Wheel(Event.GetWheelDelta());
}
