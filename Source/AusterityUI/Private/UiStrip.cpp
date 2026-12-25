#include "UiStrip.h"

#include "AusterityState.h"
#include "UiHud.h"
#include "UiPrint.h"
#include "UiStage.h"

using namespace UiPrint;

namespace
{
	/** Figures change width as they run. The plate should not. */
	FString Still(const FString& Words)
	{
		FString Out = Words;
		for (TCHAR& Each : Out)
			if (FChar::IsDigit(Each)) Each = TEXT('0');
		return Out;
	}
}

FUiStrip::FBoard FUiStrip::Read(const FString& Json)
{
	const UiJson::FObject Model = UiJson::Parse(Json);
	FBoard Out;
	Out.Badge = UiJson::Str(Model, TEXT("badge"));
	Out.Over = UiJson::Str(Model, TEXT("over"));
	Out.Title = UiJson::Str(Model, TEXT("title"));
	Out.Value = UiJson::Str(Model, TEXT("value"));
	Out.Right = UiJson::Str(Model, TEXT("right"));
	Out.RightUnder = UiJson::Str(Model, TEXT("rightUnder"));
	Out.Hint = UiJson::Str(Model, TEXT("hint"));
	Out.Tone = Ink(uint32(UiJson::Num(Model, TEXT("tone"), 0x0f2a56)));
	Out.Stops = UiJson::Strings(Model, TEXT("stops"));
	Out.At = UiJson::Num(Model, TEXT("at"), -1);
	Out.Progress = UiJson::Num(Model, TEXT("progress"), -1);
	Out.Count = UiJson::Num(Model, TEXT("count"), -1);
	const FString Bend = UiJson::Str(Model, TEXT("bend"));
	Out.Bend = Bend.IsEmpty() ? FName() : FName(Bend);
	Out.bLeft = UiJson::Flag(Model, TEXT("left"));
	Out.Metres = UiJson::Num(Model, TEXT("metres"));
	Out.Said = UiJson::Str(Model, TEXT("said"));
	Out.English = UiJson::Str(Model, TEXT("english"));
	return Out;
}

void FUiStrip::Attach(const TSharedRef<FUiHud>& Hud, UUiStage* InStage)
{
	Stage = InStage;
	UAusterityEvents* Events = UAusterityEvents::Get(Stage);
	if (!Events) return;
	Events->On(TEXT("strip")).AddSPLambda(&Hud.Get(), [this](const FAusterityEvent& Event)
	{
		const int32 Known = Boards.IndexOfByPredicate([&](const FBoard& Each) { return Each.Owner == Event.Id; });
		if (Event.Value <= 0)
		{
			if (Known != INDEX_NONE) Boards.RemoveAt(Known);
			return;
		}
		FBoard Next = Read(Event.Text);
		Next.Owner = Event.Id;
		if (Known == INDEX_NONE) { Boards.Add(MoveTemp(Next)); return; }
		const FBoard& Was = Boards[Known];
		Next.Age = Was.Age;
		Next.BendAge = Next.Bend == Was.Bend && Next.Said == Was.Said ? Was.BendAge : 0;
		Next.CountAge = Next.Count == Was.Count ? Was.CountAge : 0;
		Boards[Known] = MoveTemp(Next);
	});
	Events->On(TEXT("threat")).AddSPLambda(&Hud.Get(), [this](const FAusterityEvent& Event)
	{
		Threats.Reset();
		for (const UiJson::FObject& Each : UiJson::List(UiJson::Parse(Event.Text), TEXT("from")))
			Threats.Add({float(UiJson::Num(Each, TEXT("angle"))), float(UiJson::Num(Each, TEXT("near"))), UiJson::Flag(Each, TEXT("runs"))});
	});
}

void FUiStrip::Tick(float Seconds)
{
	for (FBoard& Each : Boards)
	{
		Each.Age += Seconds;
		Each.BendAge += Seconds;
		Each.CountAge += Seconds;
	}
}

void FUiStrip::Paint(FUi& Ui, float Edge, const FBox2f& Slip)
{
	Under = 0;
	if (Threats.Num()) PaintThreats(Ui);
	const FBoard* Now = Boards.Num() ? &Boards.Last() : nullptr;
	if (!Now) return;
	PaintPlate(Ui, *Now, Edge, Slip);
	if (Now->Count >= 0) PaintCount(Ui, *Now);
	else if (!Now->Bend.IsNone()) PaintBend(Ui, *Now);
}

/** An enamel sign, as over a platform. */
void FUiStrip::PaintPlate(FUi& Ui, const FBoard& Now, float Edge, const FBox2f& Slip)
{
	const FUiText Name = Head(45, UiInk::Cream), Over = Caps(14.5f, UiInk::Gold), Big = Head(48, UiInk::Gold), Small(EUiFace::Heavy, 20, UiInk::Cream);
	const bool bLine = Now.Stops.Num() > 1;
	const float Side = FMath::Max3(Ui.Measure(Still(Now.Value), Big), Ui.Measure(Still(Now.Right), Small), Ui.Measure(Still(Now.RightUnder), Small));
	const float Middle = FMath::Max3(Ui.Measure(Still(Now.Title), Name), Ui.Measure(Upper(Now.Over), Over), bLine ? 480.f : 220.f);
	constexpr float Plaque = 104;
	const float Width = Plaque + 24 + Middle + (Side > 0 ? 44 + Side : 0) + 28, Tall = bLine ? 146 : 98;
	// In the middle, or beside the slip, and clear of the stars.
	const float From = Slip.Max.X > 0 ? Slip.Max.X + 26 : Edge, Room = FMath::Max(300.f, Ui.W - Edge - 200 - From);
	const float Fits = FMath::Min(1.f, Room / Width);
	const float X = FMath::Max((Ui.W - Width * Fits) / 2, From);
	const float In = Ui.bReducedMotion ? 1 : UiMath::EaseOut(Now.Age / 0.4f);
	Under = Edge + Tall * Fits;

	Ui.PushFade(In);
	Ui.Push(X, Edge - 4 - (1 - In) * 30, 0, Fits);
	Ui.Shadow(0, 5, Width, Tall, 22, 0.6f);
	Ui.Round(0, 0, Width, Tall, 9, Ink(0x0e191d, 0.94f));
	Ui.PushClip(0, 0, Plaque, Tall);
	Ui.Round(0, 0, Plaque + 20, Tall, 9, Now.Tone);
	Ui.WashDown(0, 0, Plaque, Tall, Ink(0xffffff, 0.12f), Ink(0x000000, 0.2f));
	Ui.PopClip();
	Ui.RoundFrame(5, 5, Width - 10, Tall - 10, 6, 1.6f, Ink(0xf5ecd8, 0.3f));
	Ui.Fit(Plaque / 2, Tall / 2 + 20, Plaque - 22, Now.Badge, Head(56, UiInk::White).Centre());

	const float Left = Plaque + 24, Right = Width - 28;
	Ui.Text(Left, 32, Upper(Now.Over), Over);
	Ui.Text(Left, 76, Now.Title, Name);
	if (!Now.Value.IsEmpty()) Ui.Text(Right, 68, Now.Value, Big.Right());
	// Left-aligned inside their column, so running figures stay where they are.
	if (!Now.Right.IsEmpty()) Ui.Text(Right - Side, 40, Now.Right, Small);
	if (!Now.RightUnder.IsEmpty()) Ui.Text(Right - Side, 70, Now.RightUnder, Small.In(Ink(0xf5ecd8, 0.7f)));
	if (bLine)
	{
		const float A = Left + 34, Step = (Right - 34 - A) / (Now.Stops.Num() - 1), Y = 100;
		Ui.Line(A, Y, A + Step * (Now.Stops.Num() - 1), Y, 4, Ink(0xf5ecd8, 0.35f));
		for (int32 At = 0; At < Now.Stops.Num(); ++At)
		{
			const bool bHere = Now.At >= 0 && FMath::Abs(Now.At - At) < 0.02f;
			Ui.Disc(A + Step * At, Y, 7, UiInk::Cream);
			Ui.Disc(A + Step * At, Y, 4, Ink(0x0e191d));
			Ui.Text(A + Step * At, Y + 28, Now.Stops[At], FUiText(EUiFace::Heavy, 15, bHere ? UiInk::Gold : Ink(0xf5ecd8, 0.75f)).Centre());
		}
		if (Now.At >= 0) Ui.Round(A + Step * Now.At - 13, Y - 7, 26, 14, 4, UiInk::Gold);
	}
	if (Now.Progress >= 0)
	{
		Ui.Box(Left, Tall - 13, Right - Left, 4, Ink(0xf5ecd8, 0.2f));
		Ui.Box(Left, Tall - 13, (Right - Left) * FMath::Clamp(Now.Progress, 0.f, 1.f), 4, UiInk::Gold);
	}
	Ui.Pop();

	if (!Now.Hint.IsEmpty())
	{
		const TArray<FHint> Row = Spoken(Now.Hint, Stage && Stage->State() && Stage->State()->PlayerVehicle.IsValid());
		const FUiText Style(EUiFace::Body, 20, UiInk::Cream);
		Ui.PushFade(0);
		const float Long = Hints(Ui, 0, 0, Row, Style);
		Ui.PopFade();
		const float Mid = X + Width * Fits / 2;
		Ui.Round(Mid - Long / 2 - 20, Under + 10, Long + 40, 42, 21, Ink(0x0e191d, 0.78f));
		Hints(Ui, Mid, Under + 31, Row, Style, EUiAlign::Centre);
		Under += 54;
	}
	Ui.PopFade();
}

/** The next bend, from the co-driver's notebook. */
void FUiStrip::PaintBend(FUi& Ui, const FBoard& Now) const
{
	const FUiText Far = Head(54), Said(EUiFace::Heavy, 22, UiInk::Print), Gloss = Copy(17, Ink(0x182f36, 0.7f));
	const FString Metres = FString::Printf(TEXT("%d m"), FMath::RoundToInt32(Now.Metres));
	const float Words = FMath::Max3(Ui.Measure(Still(Metres), Far), Ui.Measure(Now.Said, Said), Ui.Measure(Now.English, Gloss));
	const float Width = 118 + Words + 30;
	constexpr float Tall = 118;
	const float In = Ui.bReducedMotion ? 1 : UiMath::EaseOut(Now.BendAge / 0.25f);
	const bool bHard = Now.Bend == TEXT("hairpin") || Now.Bend == TEXT("tight");
	Ui.PushFade(In);
	Ui.Push(Ui.W / 2, Under + 18 + (1 - In) * 20, Ui.bReducedMotion ? 0 : -0.8f);
	Sheet(Ui, -Width / 2, 0, Width, Tall, 5, 0.97f, Ink(0xf5ecd8));
	Ui.Box(-Width / 2, 0, 104, Tall, Now.Bend == TEXT("hairpin") ? UiInk::PrintRed : bHard ? UiInk::Gold : UiInk::Print);
	// Drawn on a grid of 64, as in the notes.
	TArray<FVector2f> Road, Tip;
	const auto Bow = [&](FVector2f A, FVector2f B, FVector2f C)
	{
		for (int32 At = 1; At <= 8; ++At)
		{
			const float T = At / 8.f;
			Road.Add(A * (1 - T) * (1 - T) + B * 2 * T * (1 - T) + C * T * T);
		}
	};
	if (Now.Bend == TEXT("hairpin"))
	{
		Road = {{14, 56}, {14, 24}};
		Bow({14, 24}, {14, 8}, {32, 8});
		Bow({32, 8}, {50, 8}, {50, 24});
		Road.Add({50, 46});
		Tip = {{38, 35}, {50, 48}, {60, 35}};
	}
	else if (Now.Bend == TEXT("tight")) { Road = {{17, 57}, {17, 15}, {54, 15}}; Tip = {{43, 5}, {54, 15}, {43, 27}}; }
	else if (Now.Bend == TEXT("right"))
	{
		Road = {{19, 58}, {19, 42}};
		Bow({19, 42}, {19, 22}, {38, 22});
		Road.Add({53, 22});
		Tip = {{40, 9}, {54, 22}, {40, 35}};
	}
	else { Road = {{32, 57}, {32, 10}}; Tip = {{15, 27}, {32, 10}, {49, 27}}; }
	const FVector2f Corner(-Width / 2 + 52, Tall / 2);
	for (TArray<FVector2f>* Each : {&Road, &Tip})
	{
		for (FVector2f& Point : *Each) Point = Corner + (Point - FVector2f(32, 32)) * FVector2f(Now.bLeft ? -1.15f : 1.15f, 1.15f);
		Ui.Stroke(*Each, 9, Now.Bend == TEXT("tight") ? UiInk::Print : UiInk::Cream);
	}
	const float X = -Width / 2 + 122;
	Ui.Text(X, 52, Metres, Far);
	Ui.Text(X, 80, Now.Said, Said);
	Ui.Text(X, 103, Now.English, Gloss);
	Ui.Pop();
	Ui.PopFade();
}

void FUiStrip::PaintCount(FUi& Ui, const FBoard& Now) const
{
	const float Beat = Ui.bReducedMotion ? 1 : FMath::Lerp(1.35f, 1.f, UiMath::EaseOut(Now.CountAge / 0.22f));
	Ui.PushFade(Now.Count ? 1 : 1 - UiMath::Ramp(Now.CountAge, 0.55f, 0.88f));
	Ui.Push(Ui.W / 2, Ui.H * 0.4f, 0, Beat);
	Ui.Glow(0, -50, 260, Ink(0x050809, 0.55f));
	if (Now.Count) Ui.Text(0, 30, FString::FromInt(Now.Count), Head(230, UiInk::Gold).Centre().Haloed(0.7f));
	else Ui.Text(0, 10, TEXT("START"), Head(170, Ink(0x9dffb0)).Centre().Haloed(0.7f));
	Ui.Pop();
	Ui.PopFade();
}

/** Amber while it warns, red when it comes. Closer is wider. */
void FUiStrip::PaintThreats(FUi& Ui) const
{
	for (const FThreat& Each : Threats)
	{
		const float Half = 6 + 10 * Each.Near, Pulse = Each.bRuns && !Ui.bReducedMotion ? 0.75f + 0.25f * FMath::Sin(Ui.Time * 14) : 1;
		const FLinearColor Tone = Each.bRuns ? Ink(0xff5238) : UiInk::Gold;
		for (int32 Ring = 0; Ring < (Each.bRuns ? 3 : 2); ++Ring)
		{
			const float Reach = 212 + Ring * 13;
			Ui.Arc(Ui.W / 2, Ui.H / 2, Reach, Each.Angle - Half + Ring * 2, Each.Angle + Half - Ring * 2, 10, Ink(0x0b1417, 0.5f));
			Ui.Arc(Ui.W / 2, Ui.H / 2, Reach, Each.Angle - Half + Ring * 2, Each.Angle + Half - Ring * 2, 6, Fade(Tone, (0.5f + 0.5f * Each.Near) * Pulse * (1 - Ring * 0.22f)));
		}
	}
}
