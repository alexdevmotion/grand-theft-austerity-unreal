#pragma once

#include "CoreMinimal.h"
#include "Framework/Application/IInputProcessor.h"
#include "Widgets/SLeafWidget.h"

class UUiStage;

/** The one widget. It covers the window and prints whatever the stage has. */
class SUiRoot : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SUiRoot) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& Args, UUiStage* InStage);
	virtual void Tick(const FGeometry& Geometry, const double Time, const float Seconds) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull, FSlateWindowElementList& Out,
		int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1920, 1080); }

private:
	TWeakObjectPtr<UUiStage> Stage;
};

/** Sees input before the viewport does, so an open page can keep it. */
class FUiInput : public IInputProcessor
{
public:
	explicit FUiInput(UUiStage* InStage) : Stage(InStage) {}

	virtual void Tick(const float Seconds, FSlateApplication& App, TSharedRef<ICursor> Cursor) override {}
	virtual bool HandleKeyDownEvent(FSlateApplication& App, const FKeyEvent& Event) override;
	virtual bool HandleKeyUpEvent(FSlateApplication& App, const FKeyEvent& Event) override;
	virtual bool HandleAnalogInputEvent(FSlateApplication& App, const FAnalogInputEvent& Event) override;
	virtual bool HandleMouseMoveEvent(FSlateApplication& App, const FPointerEvent& Event) override;
	virtual bool HandleMouseButtonDownEvent(FSlateApplication& App, const FPointerEvent& Event) override;
	virtual bool HandleMouseButtonUpEvent(FSlateApplication& App, const FPointerEvent& Event) override;
	virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication& App, const FPointerEvent& Event) override { return HandleMouseButtonDownEvent(App, Event); }
	virtual bool HandleMouseWheelOrGestureEvent(FSlateApplication& App, const FPointerEvent& Event, const FPointerEvent* Gesture) override;
	virtual const TCHAR* GetDebugName() const override { return TEXT("Austerity"); }

private:
	TWeakObjectPtr<UUiStage> Stage;
	bool Listening() const;

	/** For "Press instead of hold": which keys the game believes are still down, and how far along each is. */
	enum class EHeld : uint8 { FirstPress, Latched, SecondPress };
	TMap<FKey, EHeld> Held;
	/** True when the game must not see this press or release. */
	bool Latch(const FKey& Key, bool bDown);
};
