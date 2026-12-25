#include "UiMenu.h"

#include "AusterityData.h"
#include "AusteritySave.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"

using namespace UiPrint;

const UiJson::FObject& UiMenu::Words()
{
	static const UiJson::FObject Loaded = []
	{
		UiJson::FObject Found = AusterityData::Load(TEXT("ui/menus.json"));
		return Found ? Found : UiJson::FObject(MakeShared<FJsonObject>());
	}();
	return Loaded;
}

TArray<UiJson::FObject> UiMenu::List(const TCHAR* Field) { return UiJson::List(Words(), Field); }

FString UiMenu::SavedStage(const UUiStage& Stage)
{
	const UAusteritySave* Save = Stage.Save();
	if (!Save) return FString();
	const UiJson::FObject Saved = Save->Section(EAusteritySlot::Campaign, TEXT("campaign"));
	if (!Saved) return FString();
	return UiJson::Str(UiJson::Obj(Saved, TEXT("rules")), TEXT("stage"), TEXT("brief"));
}

FString UiMenu::StageTitle(const FString& Id)
{
	static const UiJson::FObject Story = AusterityData::Load(TEXT("story/campaign.json"));
	if (!Story) return FString();
	for (const UiJson::FObject& Each : UiJson::List(Story, TEXT("stages")))
		if (UiJson::Str(Each, TEXT("id")) == Id) return UiJson::Str(Each, TEXT("title"));
	return FString();
}

FString UiMenu::Bulletin(const UUiStage& Stage, const FString& Id)
{
	if (Id == TEXT("free"))
	{
		const UiJson::FObject Saved = Stage.Save()->Section(EAusteritySlot::Campaign, TEXT("campaign"));
		const FString Supply = UiJson::Str(UiJson::Obj(Saved, TEXT("rules")), TEXT("supply"), TEXT("city"));
		return UiJson::Str(UiJson::Obj(Words(), TEXT("ending")), *Supply);
	}
	return UiJson::Str(UiJson::Obj(Words(), TEXT("bulletins")), *Id, UiJson::Str(UiJson::Obj(Words(), TEXT("headlines")), TEXT("start")));
}

void UiMenu::Masthead(FUi& Ui, float X, float Y, const FString& Text)
{
	const uint32 Flag[] = {0x2f64c8, 0xffcf4d, 0xe0372a};
	for (int32 At = 0; At < 3; ++At)
	{
		const FVector2f Band[] = {{X + 3 + At * 9.f, Y - 9}, {X + 12 + At * 9.f, Y - 9}, {X + 9 + At * 9.f, Y + 8}, {X + At * 9.f, Y + 8}};
		Ui.Poly(Band, Ink(Flag[At]));
	}
	Ui.Text(X + 46, Y + 6, Text, FUiText(EUiFace::Heavy, 17.5f, UiInk::Cream, 0.13f).Haloed(0.5f));
}

void UiMenu::Brush(FUi& Ui, float X, float Y, float Width, float Height, const FLinearColor& Color, float Grow)
{
	Grow = Ui.bReducedMotion ? 1 : FMath::Clamp(Grow, 0.02f, 1.f);
	Ui.Image(TEXT("strip"), X + 3, Y + 5, Width * Grow, Height, Ink(0x000000, 0.35f), FBox2f(FVector2f(0, 0), FVector2f(Grow, 1)));
	Ui.Image(TEXT("strip"), X, Y, Width * Grow, Height, Color, FBox2f(FVector2f(0, 0), FVector2f(Grow, 1)));
}

void UiMenu::Backdrop(FUi& Ui, FName Picture, FName Before, float Since, FVector2f Focus)
{
	const float In = Ui.bReducedMotion ? 1 : UiMath::Ramp(Since, 0, 0.45f);
	Ui.Box(0, 0, Ui.W, Ui.H, Ink(0x0b1418));
	if (In < 1 && !Before.IsNone()) Ui.Cover(Before, 0, 0, Ui.W, Ui.H, UiInk::White, Focus, 1.03f);
	Ui.Cover(Picture, 0, 0, Ui.W, Ui.H, Ink(0xffffff, In), Focus, Ui.bReducedMotion ? 1.f : 1.03f + 0.03f * FMath::Min(1.f, Since / 14));
	Ui.WashAcross(0, 0, Ui.W * 0.36f, Ui.H, Ink(0x081418, 0.94f), Ink(0x081418, 0.8f));
	Ui.WashAcross(Ui.W * 0.36f, 0, Ui.W * 0.34f, Ui.H, Ink(0x081418, 0.8f), Ink(0x081418, 0));
	Ui.WashDown(0, 0, Ui.W, 130, Ink(0x081418, 0.7f), Ink(0x081418, 0));
	Ui.WashDown(0, Ui.H - 230, Ui.W, 230, Ink(0x081418, 0), Ink(0x081418, 0.88f));
}

void UiMenu::Telejurnal(FUi& Ui, const FString& Line, float Since, TConstArrayView<FHint> Keys)
{
	constexpr float Tall = 68;
	const float Y = Ui.H - Tall;
	Ui.Box(0, Y, Ui.W, Tall, Ink(0x070f11, 0.96f));
	Ui.Box(0, Y, Ui.W, 1.5f, Ink(0xf7f1e2, 0.22f));
	const FVector2f Tab[] = {{0, Y}, {352, Y}, {328, Ui.H}, {0, Ui.H}};
	Ui.Poly(Tab, UiInk::Signal);
	Ui.Image(TEXT("icon_telejurnal"), 102, Y + 18, 32, 32, UiInk::Cream);
	Ui.Text(150, Y + 45, TEXT("TELEJURNAL"), FUiText(EUiFace::Big, 30, UiInk::Cream, 0.03f));
	const FUiText Small(EUiFace::Heavy, 16, UiInk::Cream, 0.09f);
	const float Used = Hints(Ui, Ui.W - 72, Y + Tall / 2, Keys, Small, EUiAlign::Right);
	const float Room = Ui.W - 72 - Used - 40 - 396;
	// It arrives letter by letter, like everything on the wire.
	const int32 Shown = Ui.bReducedMotion ? Line.Len() : FMath::Min(Line.Len(), int32(Since * 90));
	const FUiText Style(EUiFace::Body, 22);
	const float Natural = Ui.Measure(Line, Style);
	Ui.Text(396, Y + 42, Line.Left(Shown), Style.At(Natural > Room ? 22 * Room / Natural : 22));
}

namespace
{
	class FAsk : public FUiScreen
	{
	public:
		FString Title, Body, YesLabel;
		TFunction<void()> Yes;
		virtual FName Name() const override { return TEXT("ask"); }
		virtual bool Pauses() const override { return true; }
		virtual void Open() override { Stage->Cue(TEXT("paper")); }
		virtual void Back() override { Stage->Close(this); }
		virtual void Activate(FName Id) override
		{
			if (Age < 0.2f || bLeaving) return;
			const TSharedRef<FUiScreen> Keep = AsShared();
			Stage->Cue(Id == TEXT("yes") ? TEXT("stamp") : TEXT("key"));
			Stage->Close(this);
			if (Id == TEXT("yes") && Yes) Yes();
		}
		virtual void Paint(FUi& Ui) override
		{
			const float In = Entered(0.25f);
			Ui.Box(0, 0, Ui.W, Ui.H, Ink(0x081418, 0.66f * In));
			constexpr float Wide = 620, Pad = 44;
			const FUiText Words = Copy(21).Spaced(1.35f);
			const float Tall = 196 + Ui.Block(0, 0, Wide - 2 * Pad, Body, Words, false) + 78;
			Ui.Push(Ui.W / 2, Ui.H / 2 + (1 - In) * 60, 0.5f);
			Ui.Push(-Wide / 2, -Tall / 2);
			Pile(Ui, 0, 0, Wide, Tall, 2, 3);
			Sheet(Ui, 0, 0, Wide, Tall, 33);
			Ui.Text(Pad, 50, TEXT("CERERE TIP  •  FORMULAR 7 BIS"), Caps(14));
			Rule(Ui, Pad, 64, Wide - 2 * Pad, UiInk::PrintRed, 1.8f);
			Ui.Fit(Pad, 122, Wide - 2 * Pad, Upper(Title), Head(52));
			const float Used = Ui.Block(Pad, 146, Wide - 2 * Pad, Body, Words);
			const float Y = 146 + Used + 34;
			const auto Button = [&](FName Id, float X, float Width, const FString& Label, const FLinearColor& Color)
			{
				const bool bOn = Ui.Item(Id, X, Y, Width, 58);
				if (bOn) Ui.Box(X, Y, Width, 58, Color);
				Ui.Frame(X, Y, Width, 58, bOn ? 0 : 2.f, Color);
				Ui.Fit(X + 20, Y + 39, Width - 40, Label, FUiText(EUiFace::Big, 29, bOn ? UiInk::Cream : Color));
			};
			// The harmless answer first.
			Button(TEXT("no"), Pad, 220, TEXT("Not now"), UiInk::Print);
			Button(TEXT("yes"), Pad + 240, Wide - 2 * Pad - 240, YesLabel, UiInk::PrintRed);
			Ui.Pop();
			Ui.Pop();
		}
	};

	class FCredits : public FUiScreen
	{
	public:
		virtual FName Name() const override { return TEXT("credits"); }
		virtual bool IsOpaque() const override { return true; }
		virtual bool Pauses() const override { return true; }
		virtual bool AutoFocus() const override { return false; }
		virtual void Back() override { Stage->Close(this); }
		virtual void Open() override
		{
			// Game first, then the people, the sound and the tools: the order of the original's page.
			for (const TCHAR* File : {TEXT("game"), TEXT("people"), TEXT("audio"), TEXT("interface"), TEXT("engine")})
			{
				FString Text;
				if (!FFileHelper::LoadFileToString(Text, *AusterityData::Path(FString::Printf(TEXT("ui/notices/%s.txt"), File)))) continue;
				if (Notices.Num()) Notices.Append({FString(), FString(), FString()});
				TArray<FString> Lines;
				Text.ParseIntoArrayLines(Lines, false);
				Notices.Append(Lines);
			}
		}
		virtual bool Key(const FKey& Key, bool bRepeat) override
		{
			if (Key == EKeys::Down || Key == EKeys::Gamepad_DPad_Down || Key == EKeys::Gamepad_LeftStick_Down) Scroll += 120;
			else if (Key == EKeys::Up || Key == EKeys::Gamepad_DPad_Up || Key == EKeys::Gamepad_LeftStick_Up) Scroll -= 120;
			else return false;
			return true;
		}
		virtual void Page(int32 Step) override { Scroll += Step * 760; }
		virtual void Drag(FVector2f By) override { Scroll -= By.Y; }
		virtual void Sticks(FVector2f Left, FVector2f Right, float Seconds) override { Scroll -= Right.Y * Seconds * 1600; }

		virtual void Paint(FUi& Ui) override
		{
			Board(Ui);
			const float Wide = 1080, X = (Ui.W - Wide) / 2, Pad = 84, Inner = Wide - 2 * Pad;
			const FUiText Licence = Typed(16.5f).Spaced(1.3f);
			const auto* Parts = &UiJson::Obj(UiMenu::Words(), TEXT("credits"))->Values;
			if (Laid != Inner)
			{
				Laid = Inner;
				Rows.Reset();
				for (const FString& Line : Notices)
				{
					if (Line.IsEmpty()) Rows.Add(FString());
					else Rows.Append(Ui.Wrap(Line, Inner, Licence));
				}
			}
			const float Row = 21.5f, Head0 = 250;
			float People = Head0;
			for (const auto& Each : *Parts) People += Ui.Block(0, 0, Inner - 270, Each.Value->AsString(), Copy(23), false) + 20;
			const float Total = People + 90 + Rows.Num() * Row + 120;
			Scroll = FMath::Clamp(Scroll, 0.f, FMath::Max(0.f, Total - Ui.H + 120));

			Ui.PushClip(0, 0, Ui.W, Ui.H);
			const float Top = 60 - Scroll;
			Ui.Shadow(X, FMath::Max(-60.f, Top), Wide, FMath::Min(Total, Ui.H + 200), 50, 0.8f);
			// The paper is one long roll, so it repeats.
			for (float At = Top; At < Top + Total; At += 760)
				if (At < Ui.H && At > -760) Ui.Image(TEXT("paper"), X, At, Wide, FMath::Min(760.f, Top + Total - At), UiInk::White, FBox2f(FVector2f(0, 0), FVector2f(1, FMath::Min(1.f, (Top + Total - At) / 760))));
			Ui.Text(X + Pad, Top + 66, TEXT("BLOCUL 32  /  SCARA B  /  ANEXĂ"), Caps(15));
			Rule(Ui, X + Pad, Top + 82, Inner, UiInk::PrintRed, 2);
			Ui.Text(X + Pad, Top + 158, TEXT("CINE A LUCRAT"), Head(78));
			Ui.Text(X + Pad + 2, Top + 190, TEXT("Who worked on this. The full notices and licences follow."), Copy(20, Fade(UiInk::Print, 0.7f)));
			float Pen = Top + Head0;
			for (const auto& Each : *Parts)
			{
				Ui.Text(X + Pad, Pen + 22, FString(Each.Key), Copy(19, UiInk::PrintRed));
				Pen += Ui.Block(X + Pad + 270, Pen, Inner - 270, Each.Value->AsString(), Copy(23)) + 20;
			}
			Pen += 40;
			Rule(Ui, X + Pad, Pen, Inner, UiInk::Print, 2);
			Pen += 40;
			const int32 First = FMath::Max(0, int32(-Pen / Row) - 1);
			for (int32 At = First; At < Rows.Num() && Pen + At * Row < Ui.H + Row; ++At)
				if (!Rows[At].IsEmpty()) Ui.Text(X + Pad, Pen + At * Row + 16, Rows[At], Licence);
			Ui.PopClip();
			const float Bar = (Ui.H - 160) * Ui.H / FMath::Max(Total, Ui.H);
			Ui.Round(X + Wide + 24, 60 + (Ui.H - 160 - Bar) * Scroll / FMath::Max(1.f, Total - Ui.H + 120), 6, Bar, 3, Ink(0xf7f1e2, 0.6f));
			Hints(Ui, 96, Ui.H - 50, {{TEXT("=↑ ↓|↑ ↓"), TEXT("Read")}, BackOut(TEXT("Back"))}, FUiText(EUiFace::Body, 19).Haloed(0.5f));
		}

	private:
		TArray<FString> Notices, Rows;
		float Laid = 0;
	};

	class FMedals : public FUiScreen
	{
	public:
		virtual FName Name() const override { return TEXT("medals"); }
		virtual bool IsOpaque() const override { return true; }
		virtual bool Pauses() const override { return true; }
		virtual void Back() override { Stage->Close(this); }
		virtual void Page(int32 Step) override { Scroll += Step * 520; Focus = NAME_None; }

		virtual void Paint(FUi& Ui) override
		{
			Board(Ui);
			const TArray<UiJson::FObject> Groups = UiMenu::List(TEXT("medals"));
			const UAusteritySave* Save = Stage->Save();
			const UiJson::FObject Won = Save ? Save->Section(EAusteritySlot::Profile, TEXT("medals")) : nullptr;
			int32 Total = 0, Have = 0;
			const auto Count = [&](const UiJson::FObject& Medal) { return Won ? int32(UiJson::Num(Won, *UiJson::Str(Medal, TEXT("id")))) : 0; };
			for (const UiJson::FObject& Group : Groups)
				for (const UiJson::FObject& Medal : UiJson::List(Group, TEXT("medals")))
				{
					++Total;
					Have += Count(Medal) >= UiJson::Num(Medal, TEXT("total"), 1);
				}
			const float Left = 96, List = Ui.W - Left - 96 - 500 - 60;
			UiMenu::Masthead(Ui, Left, 74, TEXT("DULAPUL CU MEDALII"));
			Ui.Text(Left, 160, TEXT("ACHIEVEMENTS"), Head(84, UiInk::Cream));
			Ui.Text(Left + List, 158, FString::Printf(TEXT("%d / %d"), Have, Total), Head(60, UiInk::Gold).Right());

			// Two shelves a row, four medals a shelf.
			const float Top = 200, View = Ui.H - Top - 96;
			const float Shelf = (List - 40) / 2, Tall = 172;
			const float Longest = FMath::DivideAndRoundUp(Groups.Num(), 2) * (Tall + 22);
			UiJson::FObject Picked;
			int32 PickedCount = 0;
			Ui.PushClip(Left - 12, Top, List + 24, View);
			for (int32 At = 0; At < Groups.Num(); ++At)
			{
				const float X = Left + (At % 2) * (Shelf + 40), Y = Top + 10 + At / 2 * (Tall + 22) - Scroll;
				Ui.PushClip(X, Y, Shelf, Tall);
				Ui.Cover(TEXT("wood"), X, Y, Shelf, Tall, Ink(0x8f7a6a), FVector2f(0.5f, UiMath::Hash(At)));
				Ui.PopClip();
				Ui.Box(X + 8, Y + 38, Shelf - 16, Tall - 52, Ink(0x3d1512));
				Ui.WashDown(X + 8, Y + 38, Shelf - 16, 40, Ink(0x000000, 0.55f), Ink(0x000000, 0));
				Ui.Text(X + 16, Y + 26, Upper(UiJson::Str(Groups[At], TEXT("group"))), Caps(15, Ink(0xffe0a0)));
				const TArray<UiJson::FObject> Medals = UiJson::List(Groups[At], TEXT("medals"));
				const float Cell = (Shelf - 16) / FMath::Max(1, Medals.Num());
				for (int32 Each = 0; Each < Medals.Num(); ++Each)
				{
					const FString Id = UiJson::Str(Medals[Each], TEXT("id"));
					const float Mx = X + 8 + Cell * (Each + 0.5f), My = Y + 38 + (Tall - 52) / 2;
					const bool bWon = Count(Medals[Each]) >= UiJson::Num(Medals[Each], TEXT("total"), 1);
					const bool bOn = Ui.Item(FName(Id), Mx - Cell / 2 + 3, Y + 40, Cell - 6, Tall - 56);
					if (bOn)
					{
						Picked = Medals[Each];
						PickedCount = Count(Picked);
						Ui.Glow(Mx, My, 96, Ink(0xffcb68, 0.6f));
						Ui.RoundFrame(Mx - Cell / 2 + 3, Y + 41, Cell - 6, Tall - 58, 5, 2.4f, UiInk::Gold);
						// Keep the one in hand on the shelf that shows.
						if (Y < Top) Scroll -= (Top - Y) * 0.2f + 1;
						if (Y + Tall > Top + View) Scroll += (Y + Tall - Top - View) * 0.2f + 1;
					}
					Ui.Sprite(FName(TEXT("medal_") + Id), Mx, My, 100, 100, 0, bWon ? UiInk::White : Ink(0x4d3a38, 0.75f));
				}
			}
			Ui.PopClip();
			Scroll = FMath::Clamp(Scroll, 0.f, FMath::Max(0.f, Longest - View));

			// The certificate.
			const float Cx = Ui.W - 96 - 500, Cy = 206;
			Ui.Push(Cx + 250, Cy + 330, 0.8f);
			Sheet(Ui, -250, -330, 500, 640, 8);
			Ui.Frame(-228, -308, 456, 596, 3, UiInk::PrintRed);
			Ui.Frame(-220, -300, 440, 580, 1, UiInk::PrintRed);
			Ui.Text(0, -262, TEXT("DIPLOMĂ DE FRUNTAȘ"), Caps(17).Centre());
			if (Picked)
			{
				const int32 Wanted = UiJson::Num(Picked, TEXT("total"), 1);
				const bool bWon = PickedCount >= Wanted;
				Ui.Sprite(FName(TEXT("medal_") + UiJson::Str(Picked, TEXT("id"))), 0, -128, 210, 210, 0, bWon ? UiInk::White : Ink(0x8d8576, 0.55f));
				const FString Called = UiJson::Str(Picked, TEXT("title"));
				Ui.Fit(-Ui.Measure(Called, Head(44)) * FMath::Min(1.f, 400 / FMath::Max(1.f, Ui.Measure(Called, Head(44)))) / 2, 22, 400, Called, Head(44));
				float Pen = 48;
				Pen += Ui.Block(-190, Pen, 380, UiJson::Str(Picked, TEXT("goal")), Copy(21).Centre()) + 14;
				if (!bWon) Ui.Block(-190, Pen, 380, UiJson::Str(Picked, TEXT("hint")), Copy(18, Fade(UiInk::Print, 0.68f)).Centre());
				if (Wanted > 1) Ui.Text(0, 212, FString::Printf(TEXT("%d / %d"), FMath::Min(PickedCount, Wanted), Wanted), Head(34, UiInk::PrintRed).Centre());
				if (bWon) Stamp(Ui, 110, 236, TEXT("Acordat"), 34, -8, 9);
				else Ui.Text(0, 262, TEXT("Neacordat"), Hand(28).Centre());
			}
			Ui.Pop();
			Hints(Ui, Left, Ui.H - 46, {Arrows(TEXT("Browse")), BackOut(TEXT("Back"))}, FUiText(EUiFace::Body, 19).Haloed(0.5f));
		}
	};
}

TSharedRef<FUiScreen> UiMenu::Ask(const FString& Title, const FString& Body, const FString& YesLabel, TFunction<void()> Yes)
{
	const TSharedRef<FAsk> Out = MakeShared<FAsk>();
	Out->Title = Title;
	Out->Body = Body;
	Out->YesLabel = YesLabel;
	Out->Yes = MoveTemp(Yes);
	return Out;
}

TSharedRef<FUiScreen> UiMenu::Medals() { return MakeShared<FMedals>(); }
TSharedRef<FUiScreen> UiMenu::Credits() { return MakeShared<FCredits>(); }
