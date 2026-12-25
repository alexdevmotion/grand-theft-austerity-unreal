#include "UiPanel.h"

#include "AusterityControls.h"
#include "AusteritySettings.h"
#include "AusterityState.h"
#include "Dom/JsonObject.h"

using namespace UiPrint;

FUiPanel::FUiPanel(FName InPanel, const FString& InModel) : Panel(InPanel)
{
	Load(InModel);
}

void FUiPanel::Load(const FString& Json)
{
	Model = UiJson::Parse(Json);
	Print = UiJson::Obj(Model, TEXT("print"));
	Rev = UiJson::Num(Model, TEXT("rev"), 1);
	Issuer = UiJson::Str(Model, TEXT("issuer"));
	Title = UiJson::Str(Model, TEXT("title"));
	TitleEnglish = UiJson::Str(Model, TEXT("titleEnglish"));
	Speaker = UiJson::Str(Model, TEXT("speaker"));
	Text = UiJson::Str(Model, TEXT("text"));
	English = UiJson::Str(Model, TEXT("english"));
	Struck = UiJson::Str(Model, TEXT("stamp"));
	Balance = UiJson::Str(Model, TEXT("balance"));
	Message = UiJson::Str(Model, TEXT("message"));
	MessageEnglish = UiJson::Str(Model, TEXT("messageEnglish"));
	Tone = UiJson::Str(Model, TEXT("messageTone"));
	bCancel = UiJson::Flag(Model, TEXT("cancel"));
	bArm = UiJson::Flag(Model, TEXT("arm"));
	Choices.Reset();
	for (const UiJson::FObject& Each : UiJson::List(Model, TEXT("choices")))
	{
		FChoice& Choice = Choices.AddDefaulted_GetRef();
		Choice.Item = FName(*FString::Printf(TEXT("choice%d"), Choices.Num()));
		Choice.Id = UiJson::Str(Each, TEXT("id"));
		Choice.Title = UiJson::Str(Each, TEXT("title"));
		Choice.TitleEnglish = UiJson::Str(Each, TEXT("titleEnglish"));
		Choice.Detail = UiJson::Str(Each, TEXT("detail"));
		Choice.Badge = UiJson::Str(Each, TEXT("badge"));
		Choice.bSelected = UiJson::Flag(Each, TEXT("selected"));
		Choice.bEnabled = UiJson::Flag(Each, TEXT("enabled"), true);
	}
	ModelAge = 0;
}

void FUiPanel::Open()
{
	bEnglish = UAusteritySettings::Read(Stage).bEnglish;
	Read();
	if (UAusterityState* State = Stage->State())
	{
		const TSharedRef<FUiPanel> Self = StaticCastSharedRef<FUiPanel>(AsShared());
		State->OnPanelUpdated.AddSP(Self, &FUiPanel::OnUpdated);
		State->OnPanelClosed.AddSP(Self, &FUiPanel::OnClosed);
	}
	Stage->Cue(TEXT("paper"));
}

void FUiPanel::OnUpdated(FName Which, const FString& Json)
{
	if (Which != Panel || bLeaving) return;
	Load(Json);
	Read();
	if (Tone == TEXT("bad")) Stage->Cue(TEXT("denied"), 0.8f);
}

void FUiPanel::OnClosed(FName Which, const FString& Json)
{
	if (Which == Panel) Stage->Close(this);
}

void FUiPanel::Tick(float Seconds)
{
	ModelAge += Seconds;
	if (!bStampHeard && Age > 0.75f && !Struck.IsEmpty())
	{
		bStampHeard = true;
		Stage->Cue(TEXT("stamp"), 0.8f);
	}
}

void FUiPanel::Send(const FString& Act, const FString& Id, int32 Side)
{
	if (bLeaving) return;
	const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	Out->SetStringField(TEXT("act"), Act);
	if (!Id.IsEmpty()) Out->SetStringField(TEXT("id"), Id);
	if (Side >= 0) Out->SetNumberField(TEXT("side"), Side);
	// The answer may close this page.
	const TSharedRef<FUiScreen> Keep = AsShared();
	Stage->State()->SendPanelAction(UiJson::Write(Out));
}

void FUiPanel::Send(const FString& Act, std::initializer_list<TPair<FString, TSharedPtr<FJsonValue>>> Fields)
{
	if (bLeaving) return;
	const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	Out->SetStringField(TEXT("act"), Act);
	for (const auto& Each : Fields) Out->SetField(Each.Key, Each.Value);
	const TSharedRef<FUiScreen> Keep = AsShared();
	Stage->State()->SendPanelAction(UiJson::Write(Out));
}

void FUiPanel::Activate(FName Id)
{
	const FChoice* Choice = Choices.FindByPredicate([Id](const FChoice& Each) { return Each.Item == Id; });
	if (!Choice || !Choice->bEnabled || Age < 0.25f) return;
	Stage->Cue(TEXT("key"), 0.7f);
	Send(TEXT("choose"), FString(Choice->Id));
}

void FUiPanel::Back()
{
	if (bCancel) Send(TEXT("cancel"));
}

bool FUiPanel::Key(const FKey& Key, bool bRepeat)
{
	static const FKey Digits[] = {EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine};
	for (int32 At = 0; At < UE_ARRAY_COUNT(Digits); ++At)
		if (Key == Digits[At])
		{
			if (!bRepeat && Choices.IsValidIndex(At) && Choices[At].bEnabled)
			{
				Focus = Choices[At].Item;
				Activate(Focus);
			}
			return true;
		}
	return false;
}

void FUiPanel::Paint(FUi& Ui)
{
	const float In = Entered(0.3f);
	const float Dark = Dim() * In;
	Ui.Box(0, 0, Ui.W, Ui.H, Ink(0x0a1012, Dark * 0.55f));
	Ui.WashAcross(0, 0, Ui.W, Ui.H, Ink(0x0a1012, Dark * 0.1f), Ink(0x0a1012, Dark));
	Draw(Ui);
}

float FUiPanel::Shake() const
{
	if (Tone != TEXT("bad") || ModelAge > 0.4f || Stage->IsReduced()) return 0;
	return FMath::Sin(ModelAge * 46) * 11 * (1 - ModelAge / 0.4f);
}

float FUiPanel::Drop(float Delay) const
{
	if (Rev > 1 && Age > 1) return 1;
	return Stage->IsReduced() ? 1 : UiMath::EaseOut((Age - Delay) / 0.42f);
}

float FUiPanel::PaintHead(FUi& Ui, float X, float Y, float Width, float Size, bool bDraw)
{
	float Used = 0;
	if (!Issuer.IsEmpty())
	{
		if (bDraw)
		{
			Ui.Fit(X, Y + 13, Width, Upper(Issuer), Caps(14.5f));
			Rule(Ui, X, Y + 27, Width, UiInk::PrintRed, 1.8f);
		}
		Used = 40;
	}
	const FString Big = Upper(Title);
	FUiText Style = Head(Size).Spaced(0.96f);
	const float Natural = Ui.Measure(Big, Style);
	if (Natural > Width) Style.Size = FMath::Max(Size * 0.72f, Size * Width / Natural);
	for (const FString& Line : Ui.Wrap(Big, Width + 2, Style))
	{
		if (bDraw) Ui.Text(X, Y + Used + Style.Size * 0.82f, Line, Style);
		Used += Style.Size * 0.94f;
	}
	if (bEnglish && !TitleEnglish.IsEmpty())
	{
		if (bDraw) Ui.Text(X + 1, Y + Used + 21, TitleEnglish, Copy(18, Fade(UiInk::Print, 0.68f)));
		Used += 31;
	}
	return Used;
}

float FUiPanel::PaintSpeech(FUi& Ui, float X, float Y, float Width, float Size, bool bDraw)
{
	float Used = 0;
	if (!Speaker.IsEmpty())
	{
		if (bDraw) Ui.Fit(X, Y + 13, Width, Upper(Speaker), Caps(13.5f));
		Used += 21;
	}
	if (!Text.IsEmpty()) Used += Ui.Block(X, Y + Used, Width, Text, Copy(Size), bDraw) + 3;
	if (bEnglish && !English.IsEmpty()) Used += Ui.Block(X, Y + Used, Width, English, Copy(Size * 0.8f, Fade(UiInk::Print, 0.7f)), bDraw) + 3;
	return Used;
}

float FUiPanel::PaintMessage(FUi& Ui, float X, float Y, float Width, bool bDraw)
{
	if (Message.IsEmpty()) return 0;
	const FLinearColor Tint = Tone == TEXT("good") ? Ink(0x2c6b4c) : UiInk::PrintRed;
	const FUiText Main = Copy(21, Tint), Under = Copy(17, Fade(Tint, 0.8f));
	const float Inner = Width - 30;
	const float Tall = Ui.Block(0, 0, Inner, Message, Main, false) + (bEnglish && !MessageEnglish.IsEmpty() ? Ui.Block(0, 0, Inner, MessageEnglish, Under, false) : 0) + 18;
	if (bDraw)
	{
		Ui.PushFade(UiMath::Ramp(ModelAge, 0, 0.12f));
		Ui.Box(X, Y, Width, Tall, Fade(Tint, 0.1f));
		Ui.Box(X, Y, 4, Tall, Tint);
		const float Used = Ui.Block(X + 18, Y + 9, Inner, Message, Main);
		if (bEnglish && !MessageEnglish.IsEmpty()) Ui.Block(X + 18, Y + 9 + Used, Inner, MessageEnglish, Under);
		Ui.PopFade();
	}
	return Tall;
}

float FUiPanel::PaintChoices(FUi& Ui, float X, float Y, float Width, bool bDraw)
{
	float Used = 0;
	for (int32 At = 0; At < Choices.Num(); ++At)
	{
		const FChoice& Each = Choices[At];
		const FUiText Name(EUiFace::Big, 28);
		const FUiText Note = FUiText(EUiFace::Body, 17.5f).Spaced(1.28f);
		const float Badge = Each.Badge.IsEmpty() ? 0 : Ui.Measure(Each.Badge, FUiText(EUiFace::Big, 24)) + 26;
		const float Inner = Width - 66 - 18 - Badge;
		const FString Sub = bEnglish && !Each.TitleEnglish.IsEmpty() ? (Each.Detail.IsEmpty() ? Each.TitleEnglish : Each.TitleEnglish + TEXT(". ") + Each.Detail) : Each.Detail;
		const float Under = Sub.IsEmpty() ? 0 : Ui.Block(0, 0, Inner, Sub, Note, false);
		const float Tall = 46 + (Under ? Under + 8 : 6);
		if (bDraw)
		{
			const bool bOn = Ui.Item(Each.Item, X, Y + Used, Width, Tall, Each.bEnabled);
			const FLinearColor Front = bOn ? UiInk::Cream : UiInk::Print;
			const float Fainter = Each.bEnabled ? 1 : 0.45f;
			if (bOn)
			{
				Ui.Shadow(X, Y + Used + 3, Width, Tall, 14, 0.35f);
				Ui.Box(X, Y + Used, Width, Tall, Ink(0x142a31));
				Ui.Box(X, Y + Used, 5, Tall, UiInk::Gold);
			}
			else
			{
				Ui.Box(X, Y + Used, Width, Tall, Ink(0x182f36, 0.05f));
				Ui.Frame(X, Y + Used, Width, Tall, 1.5f, Ink(0x182f36, 0.45f * Fainter));
			}
			Ui.PushFade(Fainter);
			Ui.RoundFrame(X + 18, Y + Used + Tall / 2 - 16, 32, 32, 3, 1.8f, Front);
			if (Each.bSelected)
			{
				const float Middle = Y + Used + Tall / 2;
				Ui.Round(X + 18, Middle - 16, 32, 32, 3, UiInk::Gold);
				Ui.Line(X + 26, Middle + 1, X + 32, Middle + 8, 4, Ink(0x142a31));
				Ui.Line(X + 32, Middle + 8, X + 44, Middle - 9, 4, Ink(0x142a31));
			}
			else Ui.Text(X + 34, Y + Used + Tall / 2 + 7.5f, FString::FromInt(At + 1), FUiText(EUiFace::Heavy, 20, Front).Centre());
			Ui.Fit(X + 66, Y + Used + 32, Inner, Each.Title, Name.In(Front));
			if (Under) Ui.Block(X + 66, Y + Used + 39, Inner, Sub, Note.In(Fade(Front, 0.8f)));
			if (!Each.bEnabled) Ui.Line(X + 64, Y + Used + 23, X + 70 + FMath::Min(Inner, Ui.Measure(Each.Title, Name)), Y + Used + 23, 2.4f, UiInk::PrintRed);
			if (Badge) Ui.Text(X + Width - 18, Y + Used + Tall / 2 + 8, Each.Badge, FUiText(EUiFace::Big, 24, bOn ? UiInk::Gold : UiInk::PrintRed).Right());
			Ui.PopFade();
		}
		Used += Tall + 8;
	}
	return Used ? Used - 8 : 0;
}

void FUiPanel::PaintKeys(FUi& Ui, float X, float Y, EUiAlign Align, const FString& AcceptLabel)
{
	TArray<FHint> Row;
	if (Choices.Num() > 1 || bArm) Row.Add(Arrows());
	if (Choices.Num()) Row.Add(Accept(AcceptLabel));
	if (bCancel) Row.Add(BackOut());
	Hints(Ui, X, Y, Row, FUiText(EUiFace::Body, 19, UiInk::Cream).Haloed(0.5f), Align);
}
