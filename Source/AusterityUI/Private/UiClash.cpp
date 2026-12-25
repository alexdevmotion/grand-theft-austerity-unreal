#include "UiClash.h"

#include "AusterityControls.h"
#include "AusterityInterfaces.h"
#include "AusterityState.h"
#include "Camera/PlayerCameraManager.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "UiHud.h"
#include "UiPrint.h"
#include "UiStage.h"

using namespace UiPrint;

namespace
{
	/** The word on the plate and the key that answers it. */
	struct FCall
	{
		FName Id, Control;
		const TCHAR* Words;
		bool bAlarm;
	};
	const FCall Calls[] = {
		{TEXT("guard"), TEXT("guard"), TEXT("Guard"), true},
		{TEXT("dodge"), TEXT("dodge"), TEXT("Dodge the shot"), true},
		{TEXT("cover"), NAME_None, TEXT("Pistol  /  Take cover"), true},
		{TEXT("move"), NAME_None, TEXT("Pistol  /  Keep moving"), true},
		{TEXT("counter"), TEXT("strike"), TEXT("Counter"), false},
		{TEXT("combo"), TEXT("strike"), TEXT("Quick combo"), false},
		{TEXT("break"), TEXT("heavy"), TEXT("Break the guard"), false},
		{TEXT("return"), NAME_None, TEXT("Return to the painted circle"), true},
		{TEXT("canvas"), NAME_None, TEXT("On the canvas"), false},
		{TEXT("won"), NAME_None, TEXT("Round won"), false},
	};
}

void FUiClash::Attach(const TSharedRef<FUiHud>& Hud, UUiStage* InStage)
{
	Stage = InStage;
	UAusterityEvents* Events = UAusterityEvents::Get(Stage);
	if (!Events) return;
	Events->On(TEXT("action")).AddSPLambda(&Hud.Get(), [this](const FAusterityEvent& Event) { OnAction(Event); });
	Events->On(TEXT("bout")).AddSPLambda(&Hud.Get(), [this](const FAusterityEvent& Event) { OnBout(Event); });
}

const AActor* FUiClash::Body() const
{
	const UAusterityState* State = Stage ? Stage->State() : nullptr;
	if (!State) return nullptr;
	if (const AActor* OnFoot = Cast<AActor>(State->PlayerOnFoot.Get())) return OnFoot;
	const APlayerController* Player = Stage->Player();
	return Player ? Player->GetPawn() : nullptr;
}

void FUiClash::Tell(const FString& What, bool bDefends)
{
	Word = What;
	bDefence = bDefends;
	WordAge = 0;
}

void FUiClash::OnAction(const FAusterityEvent& Event)
{
	const AActor* Us = Body();
	const AActor* Ride = Stage->State() ? Stage->State()->PlayerVehicle.Get() : nullptr;
	if (!Us) return;
	const FName Id = Event.Id;
	const auto Person = [](AActor* Actor) { return Cast<IAusterityPerson>(Actor) ? Actor : nullptr; };
	if (Event.Source == Us)
	{
		AActor* Them = Person(Event.Target);
		if (Them) { Other = Them; OtherAge = 0; }
		if (Id == TEXT("parry") || (Id == TEXT("ironGuard") && Event.Value >= 1))
		{
			Tell(TEXT("Parry"), true);
			Open = 0.9f;
			Blow = 0;
		}
		else if (Id == TEXT("block") || Id == TEXT("ironGuard")) { Tell(TEXT("Block"), true); Blow = 0; }
		else if (Id == TEXT("hurt")) { Blow = 0; Streak = 0; }
		else if (Them && (Id == TEXT("punch") || Id == TEXT("heavy") || Id == TEXT("ironHit")))
		{
			Streak = StreakAge < 1.1f && Streak < 3 ? Streak + 1 : 1;
			StreakAge = 0;
			const bool bHard = Event.Value >= 1;
			Tell(Open > 0 ? FString(TEXT("Counter")) : bHard && Streak == 3 ? FString(TEXT("Finish  × 3")) : bHard ? FString(TEXT("Heavy")) : FString::Printf(TEXT("Hit  × %d"), Streak), Open > 0);
			Open = 0;
		}
		else if (Id == TEXT("dodge") && (Blow > 0 || Shot > 0)) { Tell(TEXT("Dodge"), true); Blow = 0; }
		return;
	}
	if (Id == TEXT("block") && Other == Event.Source && StreakAge < 0.5f) Tell(TEXT("Blocked"), false);
	if (!Person(Event.Source) || (Event.Target != Us && (!Ride || Event.Target != Ride))) return;
	if (Id == TEXT("windup") || Id == TEXT("patrolAim")) { Other = Event.Source; OtherAge = 0; }
	if (Id == TEXT("windup")) Blow = BlowFor = FMath::Clamp(float(Event.Value), 0.1f, 1.5f);
	else if (Id == TEXT("patrolAim")) Shot = ShotFor = FMath::Max(0.6f, 1.31f - (Stage->State()->Stars() - 2) * 0.145f);
	else if (Id == TEXT("patrolFire")) Shot = 0;
}

void FUiClash::OnBout(const FAusterityEvent& Event)
{
	const UiJson::FObject Card = UiJson::Parse(Event.Text);
	if (!Card)
	{
		Bout.Reset();
		return;
	}
	FBout Now;
	Now.Rival = UiJson::Str(Card, TEXT("rival"));
	Now.Nick = UiJson::Str(Card, TEXT("nick"));
	Now.Round = UiJson::Num(Card, TEXT("round"), 1);
	Now.Own = UiJson::Num(Card, TEXT("own"), 1);
	Now.Theirs = UiJson::Num(Card, TEXT("theirs"), 1);
	Now.Clock = UiJson::Num(Card, TEXT("clock"));
	Bout = Now;
	Cue = Event.Id;
	Closing = Event.Value;
}

void FUiClash::Tick(float Seconds)
{
	for (float* Each : {&WordAge, &StreakAge, &OtherAge}) *Each += Seconds;
	for (float* Each : {&Blow, &Shot, &Open}) *Each = FMath::Max(0.f, *Each - Seconds);
	if (Bout && (Bout->Age += Seconds) > 0.5f) Bout.Reset();
	const UAusterityState* State = Stage ? Stage->State() : nullptr;
	if (!State || Bout) return;
	const bool bDriving = State->PlayerVehicle.IsValid();
	Cue = NAME_None;
	Closing = 0;
	if (State->bPlayerLocked || State->HasPanel()) return;
	if (Blow > 0 && !bDriving) { Cue = TEXT("guard"); Closing = 1 - Blow / BlowFor; }
	else if (Shot > 0) { Cue = bDriving ? TEXT("move") : Shot <= 0.25f ? TEXT("dodge") : TEXT("cover"); Closing = 1 - Shot / ShotFor; }
	else if (Open > 0 && !bDriving) Cue = TEXT("counter");
}

/** Whoever last struck or was struck, and otherwise the nearest officer who could. */
void FUiClash::Find(FUi& Ui)
{
	Foe.Reset();
	const APlayerController* Player = Stage->Player();
	const UAusterityState* State = Stage->State();
	const AActor* Us = Body();
	if (!Player || !Player->PlayerCameraManager || !State || !Us || Bout || State->bPlayerLocked) return;
	// Behind the wheel only somebody with a pistol matters.
	if (State->PlayerVehicle.IsValid() && Shot <= 0) return;
	const auto Fits = [&](AActor* Actor, double Range)
	{
		const IAusterityPerson* Person = Cast<IAusterityPerson>(Actor);
		return Person && Actor != Us && !Person->IsDown() && FVector::Dist2D(Actor->GetActorLocation(), Us->GetActorLocation()) < Range;
	};
	AActor* Them = OtherAge < 7 && Fits(Other.Get(), Shot > 0 ? 6000 : 1400) ? Other.Get() : nullptr;
	if (!Them && State->Stars() > 0 && !State->PlayerVehicle.IsValid())
	{
		double Nearest = 645;
		for (TActorIterator<APawn> It(Player->GetWorld()); It; ++It)
			if (Fits(*It, Nearest) && Cast<IAusterityPerson>(*It)->PersonId().ToString().StartsWith(TEXT("milit")))
			{
				Nearest = FVector::Dist2D(It->GetActorLocation(), Us->GetActorLocation());
				Them = *It;
			}
	}
	if (!Them) return;
	FFoe Now;
	const float Life = Cast<IAusterityPerson>(Them)->Health();
	Now.Health = FMath::Clamp(Life > 1.001f ? Life / 100 : Life, 0.f, 1.f);
	Now.bWinding = Blow > 0 || Shot > 0;
	int32 Wide = 1, High = 1;
	Player->GetViewportSize(Wide, High);
	FVector2D Pixel;
	const bool bAhead = Player->ProjectWorldLocationToScreen(Them->GetActorLocation() + FVector(0, 0, 118), Pixel, true);
	Now.At = FVector2f(Pixel) * FVector2f(Ui.W / Wide, Ui.H / High);
	Now.bSeen = bAhead && Now.At.X > -20 && Now.At.X < Ui.W + 20 && Now.At.Y < Ui.H;
	Now.At = FVector2f(FMath::Clamp(Now.At.X, Ui.W * 0.07f, Ui.W * 0.93f), FMath::Clamp(Now.At.Y, Ui.H * 0.06f, Ui.H * 0.76f));
	Now.Side = FMath::FindDeltaAngleDegrees(Player->PlayerCameraManager->GetCameraRotation().Yaw, (Them->GetActorLocation() - Us->GetActorLocation()).Rotation().Yaw);
	Foe = Now;
}

void FUiClash::Paint(FUi& Ui, float Edge, bool bToast)
{
	if (Stage) Find(Ui);
	if (Bout) PaintCorners(Ui, Edge);
	else if (Foe) PaintFoe(Ui, Edge);
	PaintWord(Ui, bToast || Bout);
	PaintCue(Ui);
}

/** Ilie in the blue corner. The bars empty towards the clock, so the one who is losing shrinks from the outside. */
void FUiClash::PaintCorners(FUi& Ui, float Edge) const
{
	const float Width = FMath::Min(Ui.W - 2 * (Edge + 420), 1080.f), Half = Width / 2, Middle = 92;
	const auto Corner = [&](float Way, const FString& Name, const FString& Nick, float Life, const FLinearColor& Tone)
	{
		const float Out = Way * Half, In = Way * Middle, Long = Half - Middle;
		const float Left = FMath::Min(Out, In);
		Ui.Wash(Left - 16, 0, Long + 32, 66, Fade(UiInk::Night, Way < 0 ? 0 : 0.75f), Fade(UiInk::Night, Way < 0 ? 0.75f : 0), Fade(UiInk::Night, 0.85f), Fade(UiInk::Night, 0.85f));
		const FUiText Big = Head(42, UiInk::Cream).Haloed(0.4f), Small = Caps(13.5f, Fade(UiInk::Cream, 0.85f));
		const float Said = Ui.Text(Out, 40, Upper(Name), Way < 0 ? Big : Big.Right());
		Ui.Text(Out - Way * (Said + 14), 38, Upper(Nick), Way < 0 ? Small : Small.Right());
		// Slanted like the ropes.
		const auto Bar = [&](float From, float To, float Y, float Tall, const FLinearColor& Color)
		{
			const float Lean = Tall * 0.34f * Way;
			Ui.Poly({FVector2f(From + Lean, Y), FVector2f(To + Lean, Y), FVector2f(To, Y + Tall), FVector2f(From, Y + Tall)}, Color);
		};
		Bar(Left - 3, Left + Long + 3, 50, 22, Ink(0x0b1417));
		Bar(Left, Left + Long, 53, 16, Ink(0x1c333c));
		const float Full = Long * FMath::Clamp(Life, 0.f, 1.f);
		Way < 0 ? Bar(In - Full, In, 53, 16, Tone) : Bar(In, In + Full, 53, 16, Tone);
	};
	Ui.Push(Ui.W / 2, Edge - 4);
	Corner(-1, TEXT("Ilie"), TEXT("Blue corner"), Bout->Own, Ink(0x62c0fc));
	Corner(1, Bout->Rival, Bout->Nick, Bout->Theirs, Ink(0xff694e));
	Ui.Poly({FVector2f(-84, 0), FVector2f(84, 0), FVector2f(74, 76), FVector2f(-74, 76)}, Ink(0x08131a, 0.96f));
	Ui.Text(0, 34, FString::Printf(TEXT("RUNDA %d"), Bout->Round), Head(30, UiInk::Gold).Centre());
	Ui.Text(0, 62, FString::Printf(TEXT("%d:%04.1f"), int32(Bout->Clock) / 60, FMath::Fmod(Bout->Clock, 60.f)), FUiText(EUiFace::Heavy, 20, UiInk::Cream).Centre());
	Ui.Pop();
}

/** One order at a time, on a crooked plate above the prompt. */
void FUiClash::PaintCue(FUi& Ui) const
{
	const FCall* Call = nullptr;
	for (const FCall& Each : Calls)
		if (Each.Id == Cue) Call = &Each;
	if (!Call) return;
	const FString Words = FString(Call->Words).ToUpper();
	const FUiText Style = Head(34, Call->bAlarm ? UiInk::White : UiInk::Print);
	const FName Control = Call->Control == TEXT("strike") && Stage && Stage->State() && Stage->State()->Hands.Size > 0 ? FName(TEXT("heavy")) : Call->Control;
	const float Key = Control.IsNone() ? 0 : Ui.Key(0, 0, Control, 36, false) + 14;
	const float Width = Key + Ui.Measure(Words, Style) + 56;
	const float Beat = Call->bAlarm && !Ui.bReducedMotion ? 1 + 0.05f * FMath::Max(0.f, Closing - 0.4f) : 1;
	Ui.Push(Ui.W / 2, Ui.H * 0.665f, -1.5f, Beat);
	Ui.Shadow(-Width / 2, -26, Width, 56, 18, 0.5f);
	Ui.Poly({FVector2f(-Width / 2 + 10, -28), FVector2f(Width / 2, -28), FVector2f(Width / 2 - 10, 28), FVector2f(-Width / 2, 28)}, Call->bAlarm ? Ink(0xc8321f) : UiInk::Gold);
	if (Key) Ui.Key(-Width / 2 + 28, 0, Control, 36);
	Ui.Text(-Width / 2 + 28 + Key, 12, Words, Style);
	if (Call->bAlarm && Closing > 0) Ui.Box(-Width / 2 + 2, 23, (Width - 14) * FMath::Clamp(Closing, 0.f, 1.f), 5, UiInk::White);
	Ui.Pop();
}

void FUiClash::PaintWord(FUi& Ui, bool bLow) const
{
	constexpr float For = 0.61f;
	if (Word.IsEmpty() || WordAge > For) return;
	const float In = Ui.bReducedMotion ? 1 : UiMath::EaseOut(WordAge / 0.13f), Out = UiMath::Ramp(WordAge, For * 0.72f, For);
	Ui.PushFade(FMath::Min(UiMath::Ramp(WordAge, 0, 0.09f), 1 - Out));
	Ui.Push(Ui.W / 2, Ui.H * (bLow ? 0.31f : 0.24f) - (Ui.bReducedMotion ? 0 : Out * 16), FMath::Lerp(5.f, -4.f, In), FMath::Lerp(1.38f, 1.f, In));
	Ui.Text(0, 0, Word.ToUpper(), Head(52, bDefence ? UiInk::Cyan : UiInk::Gold).Centre().Haloed(0.9f));
	Ui.Pop();
	Ui.PopFade();
}

void FUiClash::PaintFoe(FUi& Ui, float Edge) const
{
	const FFoe& Now = *Foe;
	const FLinearColor Tone = Now.bWinding ? UiInk::Gold : Ink(0xff694e);
	if (Now.bSeen)
	{
		constexpr float Width = 92;
		const float X = Now.At.X, Y = Now.At.Y - 24;
		Ui.Poly({FVector2f(X - Width / 2 + 4, Y - 1), FVector2f(X + Width / 2 + 4, Y - 1), FVector2f(X + Width / 2, Y + 12), FVector2f(X - Width / 2, Y + 12)}, Ink(0x0b1417, 0.9f));
		Ui.Box(X - Width / 2 + 4, Y + 2, (Width - 6) * Now.Health, 7, Ink(0xff694e));
		const float Size = Now.bWinding ? 14 : 9;
		Ui.Poly({FVector2f(X - Size, Y + 17), FVector2f(X + Size, Y + 17), FVector2f(X, Y + 17 + Size)}, Tone);
		return;
	}
	const bool bRear = FMath::Abs(Now.Side) > 130, bLeft = Now.Side < 0;
	const FString Where = bRear ? TEXT("BEHIND") : bLeft ? TEXT("LEFT") : TEXT("RIGHT");
	const float X = bLeft ? Edge + 34 : Ui.W - Edge - 34, Y = Ui.H * 0.45f, Way = bLeft ? -1 : 1;
	Ui.Poly({FVector2f(X + Way * 26, Y), FVector2f(X, Y - 24), FVector2f(X, Y + 24)}, Tone);
	const FUiText Style = Head(38, Now.bWinding ? UiInk::Gold : UiInk::Cream).Haloed(0.8f);
	const float Px = X - Way * 16;
	Ui.Text(Px, Y + 6, Where, bLeft ? Style : Style.Right());
	const TArray<FHint> Turn = {{TEXT("face"), TEXT("Face")}};
	if (!Ui.Controls || Ui.Controls->Glyph(TEXT("face")).IsEmpty()) return;
	const FUiText Small(EUiFace::Body, 18, UiInk::Cream);
	const EUiAlign Align = bLeft ? EUiAlign::Left : EUiAlign::Right;
	Ui.PushFade(0);
	const float Room = Hints(Ui, Px, Y + 34, Turn, Small, Align);
	Ui.PopFade();
	Ui.Round(bLeft ? Px - 8 : Px - Room - 8, Y + 14, Room + 16, 38, 7, Ink(0x10181a, 0.82f));
	Hints(Ui, Px, Y + 34, Turn, Small, Align);
}
