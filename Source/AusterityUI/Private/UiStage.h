#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "UiPainter.h"
#include "UiTape.h"
#include "UiStage.generated.h"

class APlayerController;
class FUiInput;
class SUiRoot;
class UAusterityControls;
class UAusteritySave;
class UAusteritySettings;
class UAusterityState;
class UUiStage;
struct FAusterityPreferences;

/** One page of the interface: a menu, a paper on the table, the map. */
class FUiScreen : public TSharedFromThis<FUiScreen>
{
public:
	virtual ~FUiScreen() = default;

	virtual FName Name() const = 0;
	virtual void Open() {}
	/** Real seconds, also while the game is paused. */
	virtual void Tick(float Seconds) {}
	virtual void Paint(FUi& Ui) = 0;
	virtual void Closed() {}

	/** An item was clicked, or accepted with the keyboard or pad. */
	virtual void Activate(FName Id) {}
	/** Left or right on an adjustable item. */
	virtual void Adjust(FName Id, int32 Step) {}
	/** Dragging or clicking inside an adjustable item. */
	virtual void Slide(FName Id, float T) {}
	/** Tab, page up and down, or the shoulder buttons. */
	virtual void Page(int32 Step) {}
	virtual void Back() {}
	/** Sees every key first. True stops it there. */
	virtual bool Key(const FKey& Key, bool bRepeat) { return false; }
	virtual void Released(const FKey& Key) {}
	virtual void Wheel(float Notches) { Scroll -= Notches * 90; }
	/** Mouse dragged with the left button, in design units. */
	virtual void Drag(FVector2f By) {}
	/** Takes the mouse away from the pointer: movement goes to Look, as in the game itself. */
	virtual bool TakesMouse() const { return false; }
	virtual void Look(FVector2f Delta) {}
	/** Sticks, once a frame. X is right and Y is up. */
	virtual void Sticks(FVector2f Left, FVector2f Right, float Seconds) {}

	/** Hides the world completely, so it need not be drawn. */
	virtual bool IsOpaque() const { return false; }
	/** Covers the pages below, but the world behind is part of it. */
	virtual bool ShowsWorld() const { return false; }
	virtual bool Pauses() const { return false; }
	virtual bool ShowsHud() const { return false; }
	/** Without the rest of the HUD, for pages that play while somebody speaks. */
	virtual bool ShowsSubtitles() const { return false; }
	/** How far subtitles keep off the bottom edge, as a share of the height, when the page has something to read there. */
	virtual float SubtitleLift() const { return 0; }
	virtual void PaintSubtitle(FUi& Ui, float Lift = 0) {}
	/** Panels belong to Story, which locks the player itself. */
	virtual bool Locks() const { return true; }
	/** Focus the first item when nothing has the focus. */
	virtual bool AutoFocus() const { return true; }

	UUiStage* Stage = nullptr;
	float Age = 0;
	/** 0 while open, up to 1 while going away. */
	float Leaving = 0;
	bool bLeaving = false;
	FName Focus;
	TArray<FUiItem> Items;
	float Scroll = 0;

	/** 0 to 1 over the opening, straight to 1 with reduced motion. */
	float Entered(float Seconds, float Delay = 0) const;
};

/** Owns everything on top of the picture. It lives as long as the game does, so a menu can cover a level change. */
UCLASS()
class UUiStage : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UUiStage* Get(const UObject* WorldContext);
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** From the HUD actor, once per level. */
	void Attach(APlayerController* Player);
	void Detach(APlayerController* Player);

	void Show(const TSharedRef<FUiScreen>& Screen);
	void Close(const FUiScreen* Screen);
	void CloseAll();
	/** Clears the glass and asks Story for one of its own pages, such as `life.open` `bag` or `plan.open` `plan`. */
	void AskStory(const TCHAR* Name, FName Id);
	bool IsOpen(FName Name) const;
	/** Any page over the game, even one on its way out. */
	bool HasPage() const { return Screens.Num() > 0; }
	/** The page that has the keyboard, if any. */
	FUiScreen* Top() const;

	/** Start another session. The card stays up until the level is ready. */
	void Travel(const FString& Options);
	bool IsTravelling() const { return Travelling >= 0; }

	void Cue(FName Sound, float Volume = 1);
	/** Call it when a page changes its mind about pausing, locking or covering the world. */
	void Settle();

	// For the pages.
	UAusterityState* State() const;
	UAusterityControls* Controls() const;
	UAusteritySettings* Settings() const;
	UAusteritySave* Save() const;
	APlayerController* Player() const { return Owner.Get(); }
	UUiArt& Art() const { return *Library; }
	bool IsReduced() const;
	/** Session name from the game mode: story, continue, outing, garage, course, free or title. */
	FName Session;
	bool bHudHidden = false;
	/** The camcorder and what it does to the picture. */
	FUiTape Tape;
	/** Frames drawn without a page, for proofs. */
	TSharedPtr<FUiScreen> Hud;

	// From the widget and the input processor.
	void Tick(float Seconds);
	void Paint(FUi& Ui);
	bool KeyDown(const FKey& Key, bool bRepeat);
	void KeyUp(const FKey& Key);
	bool Analog(const FKey& Key, float Value);
	/** True when nobody else should see the movement. */
	bool PointerMoved(FVector2f At, FVector2f Delta);
	bool PointerDown(FVector2f At, const FKey& Button);
	bool PointerUp(const FKey& Button);
	bool Wheel(float Notches);
	/** Window position to design units. */
	FVector2f ToDesign(FVector2f Desktop) const;

private:
	UPROPERTY() TObjectPtr<UUiArt> Library;
	TWeakObjectPtr<APlayerController> Owner;
	TSharedPtr<SUiRoot> Root;
	TSharedPtr<FUiInput> Input;
	TArray<TSharedRef<FUiScreen>> Screens;
	double Clock = 0;
	/** Smoothed seconds per frame, for the counter. */
	float Frame = 0;
	FVector2f Pointer = FVector2f(-1e6f, -1e6f);
	bool bPointing = false;
	FName Dragging;
	bool bDown = false;
	FVector2f Left = FVector2f::ZeroVector, Right = FVector2f::ZeroVector;
	float StickWait = 0;
	bool bModal = false;
	bool bLooking = false;
	bool bLocked = false;
	bool bPaused = false;
	/** View is a shift while it is held, and the map when it is only tapped. */
	bool bView = false, bViewUsed = false;
	float Travelling = -1;
	int32 TravelFrames = 0;
	/** The card stays up while the first pipelines compile and pictures arrive. Negative once it has gone. */
	float Arriving = -1;
	int32 ArriveFrames = 0;
	float CardFade = 0;
	FString TravelTo;

	void Move(FIntPoint Direction);
	bool Hotkey(const FKey& Key);
	const FUiItem* Under(const FUiScreen& Screen, FVector2f At) const;
	void OnPanel(FName Panel, const FString& Model);
	void OnPreferences(const FAusterityPreferences& Now);
	void PaintCard(FUi& Ui, float Alpha);
};
