#include "UiStage.h"

#include "AusterityControls.h"
#include "AusterityEvents.h"
#include "AusterityLog.h"
#include "AusteritySave.h"
#include "AusteritySettings.h"
#include "AusterityState.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameMapsSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "PipelineStateCache.h"
#include "UiGallery.h"
#include "UiGraphics.h"
#include "UiMenu.h"
#include "UiPages.h"
#include "UiRoot.h"
#include "UiRumble.h"

namespace
{
	constexpr float LeaveTime = 0.2f;

	FName FirstOf(const FUiScreen& Screen)
	{
		const FUiItem* First = Screen.Items.FindByPredicate([](const FUiItem& Item) { return Item.bEnabled; });
		return First ? First->Id : Screen.Items.Num() ? Screen.Items[0].Id : NAME_None;
	}
}

float FUiScreen::Entered(float Seconds, float Delay) const
{
	if (Stage && Stage->IsReduced()) return 1;
	return FMath::Clamp((Age - Delay) / Seconds, 0.f, 1.f);
}

UUiStage* UUiStage::Get(const UObject* WorldContext)
{
	const UGameInstance* Game = UGameplayStatics::GetGameInstance(WorldContext);
	return Game ? Game->GetSubsystem<UUiStage>() : nullptr;
}

void UUiStage::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UAusterityState>();
	Collection.InitializeDependency<UAusterityControls>();
	Collection.InitializeDependency<UAusteritySettings>();
	Collection.InitializeDependency<UAusterityEvents>();
	UiRumble::Listen(*this);
	Library = NewObject<UUiArt>(this);
	if (UAusterityState* Shared = State()) Shared->OnPanel.AddUObject(this, &UUiStage::OnPanel);
	if (UAusteritySettings* Live = Settings()) Live->OnChanged.AddUObject(this, &UUiStage::OnPreferences);
}

void UUiStage::Deinitialize()
{
	if (FSlateApplication::IsInitialized() && Input) FSlateApplication::Get().UnregisterInputPreProcessor(Input);
	if (UGameViewportClient* Client = GetGameInstance()->GetGameViewportClient(); Client && Root) Client->RemoveViewportWidgetContent(Root.ToSharedRef());
	Input.Reset();
	Root.Reset();
	Screens.Reset();
	Hud.Reset();
	Super::Deinitialize();
}

UAusterityState* UUiStage::State() const { return GetGameInstance()->GetSubsystem<UAusterityState>(); }
UAusterityControls* UUiStage::Controls() const { return GetGameInstance()->GetSubsystem<UAusterityControls>(); }
UAusteritySettings* UUiStage::Settings() const { return GetGameInstance()->GetSubsystem<UAusteritySettings>(); }
UAusteritySave* UUiStage::Save() const { return GetGameInstance()->GetSubsystem<UAusteritySave>(); }
bool UUiStage::IsReduced() const { const UAusteritySettings* Live = Settings(); return Live && Live->Current().bReducedMotion; }

void UUiStage::Attach(APlayerController* Player)
{
	Owner = Player;
	if (Controls() && Player) Controls()->Attach(Player);
	UGameViewportClient* Client = GetGameInstance()->GetGameViewportClient();
	if (!Client || !FSlateApplication::IsInitialized()) return;
	if (!Input)
	{
		Input = MakeShared<FUiInput>(this);
		FSlateApplication::Get().RegisterInputPreProcessor(Input, 0);
	}
	// The camera of the photo mode and the garage moves while the city stands still. Without this the engine keeps the last history and every edge crawls.
	if (Player) Player->GetWorld()->bIsCameraMoveableWhenPaused = true;
	if (!Root) SAssignNew(Root, SUiRoot, this);
	// A level change may have cleared the viewport.
	Client->RemoveViewportWidgetContent(Root.ToSharedRef());
	Client->AddViewportWidgetContent(Root.ToSharedRef(), 100);
	if (Settings()) OnPreferences(Settings()->Current());
	Session = NAME_None;
	if (const AGameModeBase* Mode = Player ? Player->GetWorld()->GetAuthGameMode() : nullptr)
		Session = FName(UGameplayStatics::ParseOption(Mode->OptionsString, TEXT("Start")));
	Screens.Reset();
	bModal = bLooking = bLocked = bPaused = false;
	Hud = UiPages::Hud();
	Hud->Stage = this;
	Hud->Open();
	Travelling = -1;
	// Automated runs look at the city from their first frame.
	Arriving = !FApp::IsUnattended() || FParse::Param(FCommandLine::Get(), TEXT("UiCard")) ? 0.f : -1.f;
	ArriveFrames = 0;
	CardFade = Arriving < 0 ? 0 : 1;
	if (Session == TEXT("title")) Show(UiPages::Title());
	// Automated runs start on the pavement. -UiOpening shows it to them as well.
	else if (Session == TEXT("story") && (!FApp::IsUnattended() || FParse::Param(FCommandLine::Get(), TEXT("UiOpening")))) Show(UiMenu::Opening());
	Settle();
	if (UiGallery::Run(*this)) FPlatformMisc::RequestExit(false);
}

void UUiStage::Detach(APlayerController* Player)
{
	if (Owner != Player) return;
	Screens.Reset();
	Hud.Reset();
	Owner.Reset();
}

void UUiStage::Show(const TSharedRef<FUiScreen>& Screen)
{
	Screen->Stage = this;
	Screens.Add(Screen);
	bDown = false;
	Dragging = NAME_None;
	Screen->Open();
	Settle();
}

void UUiStage::Close(const FUiScreen* Screen)
{
	for (const TSharedRef<FUiScreen>& Each : Screens)
		if (&Each.Get() == Screen && !Each->bLeaving)
		{
			Each->bLeaving = true;
			Each->Closed();
		}
	Settle();
}

void UUiStage::CloseAll()
{
	for (const TSharedRef<FUiScreen>& Each : TArray<TSharedRef<FUiScreen>>(Screens)) Close(&Each.Get());
}

void UUiStage::AskStory(const TCHAR* Name, FName Id)
{
	CloseAll();
	Cue(TEXT("paper"));
	FAusterityEvent Event;
	Event.Name = Name;
	Event.Id = Id;
	UAusterityEvents::Send(this, Event);
}

bool UUiStage::IsOpen(FName Name) const
{
	return Screens.ContainsByPredicate([Name](const TSharedRef<FUiScreen>& Each) { return !Each->bLeaving && Each->Name() == Name; });
}

FUiScreen* UUiStage::Top() const
{
	for (int32 At = Screens.Num() - 1; At >= 0; --At)
		if (!Screens[At]->bLeaving) return &Screens[At].Get();
	return nullptr;
}

void UUiStage::Settle()
{
	APlayerController* Player = Owner.Get();
	UGameViewportClient* Client = GetGameInstance()->GetGameViewportClient();
	const FUiScreen* Front = Top();
	bool bPause = false, bLock = false, bOpaque = IsTravelling();
	for (const TSharedRef<FUiScreen>& Each : Screens)
	{
		if (Each->bLeaving) continue;
		bPause |= Each->Pauses();
		bLock |= Each->Locks();
		// The last one that covers the window decides.
		if (Each->IsOpaque()) bOpaque = !Each->ShowsWorld() || IsTravelling();
	}
	if (Client) Client->bDisableWorldRendering = bOpaque;
	UAusterityState* Shared = State();
	if (Shared && bLock != bLocked)
	{
		bLocked = bLock;
		if (bLock) Shared->bPlayerLocked = true;
		else if (!Shared->HasPanel()) Shared->bPlayerLocked = false;
	}
	if (!Player) return;
	if (bPause != bPaused)
	{
		bPaused = bPause;
		UGameplayStatics::SetGamePaused(Player, bPause);
	}
	const bool bLook = Front && Front->TakesMouse();
	if ((Front != nullptr) == bModal && bLook == bLooking) return;
	bModal = Front != nullptr;
	bLooking = bLook;
	if (bModal) Player->FlushPressedKeys();
	if (bModal && !bLooking)
	{
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Player->SetInputMode(Mode);
	}
	else
	{
		Player->SetInputMode(FInputModeGameOnly());
		Player->SetShowMouseCursor(false);
		bPointing = false;
	}
}

void UUiStage::Cue(FName Sound, float Volume)
{
	FAusterityEvent Event;
	Event.Name = TEXT("cue");
	Event.Id = Sound;
	Event.Value = Volume;
	UAusterityEvents::Send(this, Event);
}

void UUiStage::Travel(const FString& Options)
{
	TravelTo = Options;
	Travelling = 0;
	TravelFrames = 0;
	Settle();
}

void UUiStage::OnPreferences(const FAusterityPreferences& Now)
{
	// Automated runs keep the window they were given.
	UiGraphics::Apply(Now, !FApp::IsUnattended() && !GIsEditor);
}

void UUiStage::OnPanel(FName Panel, const FString& Model)
{
	Show(UiPages::Panel(Panel, Model));
}

// Every frame

void UUiStage::Tick(float Seconds)
{
	Clock += Seconds;
	Frame = FMath::Lerp(Frame, Seconds, Frame > 0 ? 0.05f : 1.f);
	if (Travelling >= 0)
	{
		Travelling += Seconds;
		// The card has to be on the glass before the level load stops everything.
		if (TravelFrames >= 3 && Travelling > 0.35f && !TravelTo.IsEmpty() && Owner.IsValid())
		{
			const FString Options = MoveTemp(TravelTo);
			TravelTo.Reset();
			FString Map = GetDefault<UGameMapsSettings>()->GetGameDefaultMap();
			if (!FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(Map))) Map = Owner->GetWorld()->GetOutermost()->GetName();
			UE_LOG(LogAusterity, Log, TEXT("Opening %s with %s"), *Map, *Options);
			UGameplayStatics::SetGamePaused(this, false);
			UGameplayStatics::OpenLevel(Owner->GetWorld(), FName(FPackageName::ObjectPathToPackageName(Map)), true, Options);
		}
	}
	if (Arriving >= 0)
	{
		// One long frame says nothing about how long the player has waited.
		Arriving += FMath::Min(Seconds, 0.1f);
		++ArriveFrames;
		const FUiScreen* Cover = Top();
		const bool bCovered = Cover && Cover->IsOpaque() && !Cover->ShowsWorld();
		const bool bBusy = !bCovered && (IsAsyncLoading() || PipelineStateCache::NumActivePrecacheRequests() > 0);
		if (ArriveFrames > (bCovered ? 3 : 12) && Arriving > (bBusy ? 6.f : bCovered ? 0.15f : 0.6f))
		{
			UE_LOG(LogAusterity, Log, TEXT("The city was ready after %.1f s and %d frames"), Arriving, ArriveFrames);
			Arriving = -1;
		}
	}
	else if (CardFade > 0) CardFade = FMath::Max(0.f, CardFade - Seconds / 0.45f);
	if (Hud) { Hud->Age += Seconds; Hud->Tick(Seconds); }
	Tape.Tick(*this, Seconds);
	for (const TSharedRef<FUiScreen>& Each : TArray<TSharedRef<FUiScreen>>(Screens))
	{
		// Canal 0 does not go on the air behind the card.
		if (Arriving >= 0) break;
		Each->Age += Seconds;
		Each->Tick(Seconds);
		if (Each->bLeaving) Each->Leaving = IsReduced() ? 1 : FMath::Min(1.f, Each->Leaving + Seconds / LeaveTime);
	}
	Screens.RemoveAll([](const TSharedRef<FUiScreen>& Each) { return Each->bLeaving && Each->Leaving >= 1; });

	FUiScreen* Front = Top();
	if (Front)
	{
		Front->Sticks(Left, Right, Seconds);
		// The stick walks the page like the arrows do, and repeats while held.
		const float Tilt = FMath::Max(FMath::Abs(Left.X), FMath::Abs(Left.Y));
		if (Tilt < 0.5f) StickWait = 0;
		else if ((StickWait -= Seconds) <= 0)
		{
			StickWait = StickWait < -1 ? 0.16f : 0.34f;
			const FKey Key = FMath::Abs(Left.X) > FMath::Abs(Left.Y) ? (Left.X > 0 ? EKeys::Gamepad_LeftStick_Right : EKeys::Gamepad_LeftStick_Left)
				: (Left.Y > 0 ? EKeys::Gamepad_LeftStick_Up : EKeys::Gamepad_LeftStick_Down);
			KeyDown(Key, false);
		}
	}
	if (APlayerController* Player = Owner.Get(); Player && bModal)
		Player->SetShowMouseCursor(Front && !bLooking && !(Controls() && Controls()->IsPad()));
}

void UUiStage::Paint(FUi& Ui)
{
	Ui.Time = Clock;
	Ui.bReducedMotion = IsReduced();
	if (bPointing) Ui.Pointer = Pointer;
	if (IsTravelling())
	{
		++TravelFrames;
		PaintCard(Ui, 1);
		return;
	}
	bool bHud = true;
	for (const TSharedRef<FUiScreen>& Each : Screens)
		if (!Each->bLeaving && !Each->ShowsHud()) bHud = false;
	if (Hud && bHud) Hud->Paint(Ui);
	int32 First = 0;
	for (int32 At = 0; At < Screens.Num(); ++At)
		if (Screens[At]->IsOpaque() && !Screens[At]->bLeaving && Screens[At]->Entered(0.25f) >= 1) First = At;
	const FUiScreen* Front = Top();
	for (int32 At = First; At < Screens.Num(); ++At)
	{
		FUiScreen& Each = Screens[At].Get();
		Ui.Items.Reset();
		Ui.Focus = &Each == Front ? Each.Focus : NAME_None;
		Ui.PushFade(1 - Each.Leaving);
		Each.Paint(Ui);
		Ui.PopFade();
		Each.Items = Ui.Items;
		if (&Each == Front && Each.AutoFocus() && !Each.Items.ContainsByPredicate([&](const FUiItem& Item) { return Item.Id == Each.Focus; }))
			Each.Focus = FirstOf(Each);
	}
	if (Hud && !bHud && Front && Front->ShowsSubtitles()) Hud->PaintSubtitle(Ui, Front->SubtitleLift());
	if (CardFade > 0) PaintCard(Ui, CardFade);
	if (Settings() && Settings()->Current().bFrameRate && Frame > 0)
		Ui.Text(Ui.W - 24, 24, FString::Printf(TEXT("%.0f fps   %.1f ms"), 1 / Frame, Frame * 1000), FUiText(EUiFace::Typed, 17, UiInk::Cream).Right().Haloed());
}

void UUiStage::PaintCard(FUi& Ui, float Alpha)
{
	Ui.PushFade(Alpha);
	Ui.Box(0, 0, Ui.W, Ui.H, Ink(0x0b1012));
	Ui.Cover(TEXT("terrazzo"), 0, 0, Ui.W, Ui.H, Ink(0xffffff, 0.05f));
	Ui.Push(Ui.W / 2, Ui.H / 2, -1.2f);
	Ui.Shadow(-330, -120, 660, 240, 40, 0.8f);
	Ui.Image(TEXT("paper"), -330, -120, 660, 240, UiInk::White, FBox2f(FVector2f(0.1f, 0.1f), FVector2f(0.9f, 0.4f)));
	Ui.Frame(-312, -102, 624, 204, 2, UiInk::PrintRed);
	Ui.Text(0, -52, TEXT("GHIȘEUL 3  ·  RELAȚII CU PUBLICUL"), FUiText(EUiFace::Heavy, 17, UiInk::PrintRed, 0.13f).Centre());
	Ui.Text(0, 22, TEXT("Vă rugăm să așteptați"), FUiText(EUiFace::Big, 62, UiInk::Print).Centre());
	Ui.Text(0, 68, TEXT("Tovarășa e în pauză. The clerk is on her break."), FUiText(EUiFace::Typed, 19, UiInk::Print).Centre());
	Ui.Pop();
	Ui.PopFade();
}

// Input

FVector2f UUiStage::ToDesign(FVector2f Desktop) const
{
	if (!Root) return FVector2f(-1e6f, -1e6f);
	const FGeometry& Geometry = Root->GetTickSpaceGeometry();
	const FVector2f Size(Geometry.GetLocalSize());
	const float Unit = FMath::Max(0.01f, FMath::Min(Size.Y / 1080.f, Size.X / 1620.f));
	return FVector2f(Geometry.AbsoluteToLocal(Desktop)) / Unit;
}

const FUiItem* UUiStage::Under(const FUiScreen& Screen, FVector2f At) const
{
	for (int32 Index = Screen.Items.Num() - 1; Index >= 0; --Index)
		if (Screen.Items[Index].Box.IsInsideOrOn(At)) return &Screen.Items[Index];
	return nullptr;
}

bool UUiStage::PointerMoved(FVector2f Desktop, FVector2f Delta)
{
	if (bLooking)
	{
		if (FUiScreen* Front = Top()) Front->Look(Delta);
		return true;
	}
	const FVector2f At = ToDesign(Desktop);
	const FVector2f By = bPointing ? At - Pointer : FVector2f::ZeroVector;
	Pointer = At;
	if (!bModal) return false;
	bPointing = true;
	FUiScreen* Front = Top();
	if (!Front) return false;
	if (!Dragging.IsNone())
	{
		if (const FUiItem* Item = Front->Items.FindByPredicate([&](const FUiItem& Each) { return Each.Id == Dragging; }))
			Front->Slide(Dragging, FMath::Clamp((At.X - Item->Box.Min.X) / Item->Box.GetSize().X, 0.f, 1.f));
		return false;
	}
	if (bDown) { Front->Drag(By); return false; }
	if (By.SizeSquared() < 0.2f) return false;
	if (const FUiItem* Item = Under(*Front, At))
		if (Front->Focus != Item->Id)
		{
			Front->Focus = Item->Id;
			Cue(TEXT("tick"), 0.35f);
		}
	return false;
}

bool UUiStage::PointerDown(FVector2f Desktop, const FKey& Button)
{
	if (IsTravelling()) return true;
	if (!bModal) return Hotkey(Button);
	FUiScreen* Front = Top();
	if (!Front) return false;
	Pointer = ToDesign(Desktop);
	bPointing = true;
	if (Front->Key(Button, false)) return true;
	if (Button == EKeys::RightMouseButton) { Front->Back(); return true; }
	if (Button != EKeys::LeftMouseButton) return true;
	bDown = true;
	if (const FUiItem* Item = Under(*Front, Pointer))
	{
		const FUiItem Hit = *Item;
		Front->Focus = Hit.Id;
		if (Hit.bAdjust)
		{
			Dragging = Hit.Id;
			Front->Slide(Hit.Id, FMath::Clamp((Pointer.X - Hit.Box.Min.X) / Hit.Box.GetSize().X, 0.f, 1.f));
		}
		else
		{
			bDown = false;
			if (Hit.bEnabled) Front->Activate(Hit.Id);
			else Cue(TEXT("denied"), 0.6f);
		}
	}
	return true;
}

bool UUiStage::PointerUp(const FKey& Button)
{
	bDown = false;
	Dragging = NAME_None;
	if (FUiScreen* Front = Top()) Front->Released(Button);
	return bModal;
}

bool UUiStage::Wheel(float Notches)
{
	if (!bModal) return false;
	if (FUiScreen* Front = Top())
		if (!Front->Key(Notches > 0 ? EKeys::MouseScrollUp : EKeys::MouseScrollDown, false)) Front->Wheel(Notches);
	return true;
}

bool UUiStage::Analog(const FKey& Key, float Value)
{
	const auto Dead = [](float V) { return FMath::Abs(V) < 0.18f ? 0.f : V; };
	if (Key == EKeys::Gamepad_LeftX) Left.X = Dead(Value);
	else if (Key == EKeys::Gamepad_LeftY) Left.Y = Dead(Value);
	else if (Key == EKeys::Gamepad_RightX) Right.X = Dead(Value);
	else if (Key == EKeys::Gamepad_RightY) Right.Y = Dead(Value);
	return bModal;
}

void UUiStage::KeyUp(const FKey& Key)
{
	if (FUiScreen* Front = Top()) Front->Released(Key);
	// View opens the map only when it was not used as a shift for another button.
	if (Key == EKeys::Gamepad_Special_Left)
	{
		const bool bTapped = bView && !bViewUsed && !bModal;
		bView = false;
		if (bTapped)
			if (const FAusterityBinding* Map = Controls()->Find(TEXT("map")); Map && Map->Pad == Key) Hotkey(Map->Key);
	}
}

bool UUiStage::KeyDown(const FKey& Key, bool bRepeat)
{
	if (IsTravelling()) return true;
	FUiScreen* Front = Top();
	if (!Front) return !bRepeat && Hotkey(Key);
	if (Front->Key(Key, bRepeat)) return true;

	const bool bUp = Key == EKeys::Up || Key == EKeys::W || Key == EKeys::Gamepad_DPad_Up || Key == EKeys::Gamepad_LeftStick_Up;
	const bool bDownKey = Key == EKeys::Down || Key == EKeys::S || Key == EKeys::Gamepad_DPad_Down || Key == EKeys::Gamepad_LeftStick_Down;
	const bool bLeft = Key == EKeys::Left || Key == EKeys::A || Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Gamepad_LeftStick_Left;
	const bool bRight = Key == EKeys::Right || Key == EKeys::D || Key == EKeys::Gamepad_DPad_Right || Key == EKeys::Gamepad_LeftStick_Right;
	if (bUp || bDownKey || bLeft || bRight)
	{
		Move(FIntPoint(int32(bRight) - int32(bLeft), int32(bDownKey) - int32(bUp)));
		return true;
	}
	if (Key == EKeys::Tab || Key == EKeys::PageDown || Key == EKeys::Gamepad_RightShoulder) Front->Page(1);
	else if (Key == EKeys::PageUp || Key == EKeys::Gamepad_LeftShoulder) Front->Page(-1);
	else if (!bRepeat && (Key == EKeys::Enter || Key == EKeys::SpaceBar || Key == EKeys::E || Key == EKeys::Gamepad_FaceButton_Bottom))
	{
		if (const FUiItem* Item = Front->Items.FindByPredicate([&](const FUiItem& Each) { return Each.Id == Front->Focus; }))
		{
			if (Item->bEnabled) Front->Activate(Front->Focus);
			else Cue(TEXT("denied"), 0.6f);
		}
	}
	else if (!bRepeat && (Key == EKeys::Escape || Key == EKeys::BackSpace || Key == EKeys::Gamepad_FaceButton_Right || Key == EKeys::Gamepad_Special_Right)) Front->Back();
	return true;
}

void UUiStage::Move(FIntPoint Direction)
{
	FUiScreen* Front = Top();
	if (!Front || !Front->Items.Num()) return;
	bPointing = false;
	const FUiItem* From = Front->Items.FindByPredicate([&](const FUiItem& Each) { return Each.Id == Front->Focus; });
	if (!From)
	{
		Front->Focus = FirstOf(*Front);
		Cue(TEXT("tick"), 0.35f);
		return;
	}
	if (From->bAdjust && Direction.X)
	{
		Front->Adjust(From->Id, Direction.X);
		return;
	}
	// The nearest one that way. Straight ahead counts more than beside.
	const FVector2f Way(Direction.X, Direction.Y);
	const FUiItem* Best = nullptr;
	float BestCost = MAX_flt;
	for (int32 Pass = 0; Pass < 2 && !Best; ++Pass)
		for (const FUiItem& Each : Front->Items)
		{
			if (&Each == From) continue;
			FVector2f By = Each.Box.GetCenter() - From->Box.GetCenter();
			// Nothing further that way: come round from the other end, in the same column only.
			if (Pass == 1)
			{
				if (Direction.X) break;
				if (FMath::Abs(By.X) > FMath::Max(Each.Box.GetSize().X, From->Box.GetSize().X) * 0.6f) continue;
				By += Way * 1e5f;
			}
			const float Ahead = FVector2f::DotProduct(By, Way);
			if (Ahead < 2) continue;
			// Overlapping rows are in line, however wide they are.
			const float Beside = Direction.X
				? FMath::Max(0.f, FMath::Max(Each.Box.Min.Y - From->Box.Max.Y, From->Box.Min.Y - Each.Box.Max.Y))
				: FMath::Max(0.f, FMath::Max(Each.Box.Min.X - From->Box.Max.X, From->Box.Min.X - Each.Box.Max.X));
			const float Cost = Ahead + Beside * 4 + FMath::Abs(FVector2f::CrossProduct(By, Way)) * 0.15f;
			if (Beside > 0 && Direction.X) continue;
			if (Cost < BestCost) { BestCost = Cost; Best = &Each; }
		}
	if (!Best) return;
	Front->Focus = Best->Id;
	Cue(TEXT("tick"), 0.35f);
}

bool UUiStage::Hotkey(const FKey& Key)
{
	const UAusterityControls* Keys = Controls();
	if (!Keys || !Owner.IsValid() || !Hud) return false;
	if (Key == EKeys::Gamepad_Special_Left)
	{
		bView = true;
		bViewUsed = false;
		return false;
	}
	const auto Is = [&](const TCHAR* Id)
	{
		const FAusterityBinding* Binding = Keys->Find(Id);
		if (!Binding) return false;
		if (Key.IsGamepadKey()) return Binding->Pad == Key && Binding->bPadShift == bView && Key != EKeys::Gamepad_Special_Left;
		return Binding->Key == Key || Binding->Spare == Key;
	};
	if (Key.IsGamepadKey()) bViewUsed = true;
	if (Is(TEXT("hud"))) { bHudHidden = !bHudHidden; return true; }
	if (Is(TEXT("camcorder")) && Tape.Toggle(*this))
	{
		UAusterityEvents::Send(this, TEXT("cue"), TEXT("shutter"));
		FAusterityEvent Notice;
		Notice.Name = TEXT("toast");
		Notice.Text = Tape.IsOn() ? TEXT("REC   /   VHS-C") : TEXT("Live feed");
		Notice.Value = 1.25;
		UAusterityEvents::Send(this, Notice);
		return true;
	}
	if (Is(TEXT("pause"))) { Show(UiPages::Pause()); return true; }
	// Story or a cinematic has the stick.
	if (State() && State()->bPlayerLocked) return false;
	if (Is(TEXT("map"))) { Show(UiPages::Map()); return true; }
	if (Is(TEXT("photo"))) { Show(UiPages::Photo()); return true; }
	// The bag and the bus ticket are Story's papers. It listens for those keys itself.
	return false;
}
