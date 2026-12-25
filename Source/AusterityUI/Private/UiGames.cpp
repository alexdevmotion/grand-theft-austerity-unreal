#include "AusterityControls.h"
#include "UiConsoles.h"

using namespace UiPrint;
using UiConsoles::FConsole;

namespace
{
	TSharedPtr<FJsonValue> Number(double Value) { return MakeShared<FJsonValueNumber>(Value); }

	/** Four lanes of falling notes, on the strings of a țambal or on a dance floor by the sea. */
	class FRhythm : public FConsole
	{
	public:
		using FConsole::FConsole;
		virtual bool AutoFocus() const override { return false; }
		virtual void Activate(FName Id) override
		{
			for (int32 Lane = 0; Lane < 4; ++Lane) if (Id == LaneItem(Lane)) Hit(Lane);
		}
		virtual bool Key(const FKey& Key, bool bRepeat) override
		{
			static const FKey Concert[4][2] = {{EKeys::A, EKeys::Gamepad_LeftShoulder}, {EKeys::S, EKeys::Gamepad_FaceButton_Left}, {EKeys::D, EKeys::Gamepad_FaceButton_Right}, {EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom}};
			static const FKey Dance[4][2] = {{EKeys::Left, EKeys::Gamepad_DPad_Left}, {EKeys::Up, EKeys::Gamepad_DPad_Up}, {EKeys::Down, EKeys::Gamepad_DPad_Down}, {EKeys::Right, EKeys::Gamepad_DPad_Right}};
			for (int32 Lane = 0; Lane < 4; ++Lane)
			{
				const FKey* Pair = bDance ? Dance[Lane] : Concert[Lane];
				if (Key != Pair[0] && Key != Pair[1]) continue;
				if (!bRepeat) Hit(Lane);
				return true;
			}
			return FConsole::Key(Key, bRepeat);
		}

	private:
		bool bDance = false;
		float Struck[4] = {9, 9, 9, 9};
		FString Verdict;
		bool bGood = true;

		static FName LaneItem(int32 Lane) { return FName(*FString::Printf(TEXT("lane%d"), Lane)); }
		void Hit(int32 Lane)
		{
			Struck[Lane] = 0;
			// Judged on arrival, so nothing comes before it.
			FConsole::Send(TEXT("hit"), {{TEXT("lane"), Number(Lane)}});
		}
		virtual float Dim() const override { return 0.9f; }
		virtual void Read() override
		{
			bDance = UiJson::Str(Print, TEXT("kind")) == TEXT("dance");
			ReadLast();
			const auto From = UiJson::Obj(Print, TEXT("last"));
			Verdict = UiJson::Str(From, TEXT("text"));
			bGood = UiJson::Str(From, TEXT("tone")) != TEXT("bad");
			Last.Side = UiJson::Num(From, TEXT("lane"));
		}
		virtual void Tick(float Seconds) override
		{
			FConsole::Tick(Seconds);
			for (float& Each : Struck) Each += Seconds;
		}

		static FLinearColor Tone(int32 Lane)
		{
			static const uint32 Tones[] = {0xff7a4d, 0xffcb68, 0x7fd8b4, 0x79b8ff};
			return Ink(Tones[Lane & 3]);
		}

		virtual void Draw(FUi& Ui) override
		{
			const TArray<UiJson::FObject> Notes = UiJson::List(Print, TEXT("notes")), Lanes = UiJson::List(Print, TEXT("lanes"));
			const float Song = Dial(), Length = FMath::Max(1.0, UiJson::Num(Print, TEXT("length"), 44));
			constexpr float Card = 420, Wide = 860, High = 860, Ahead = 2.1f;
			const float Space = Ui.W - Card - Wide;
			const float X = Ui.W - Wide - FMath::Max(60.f, Space * 0.36f), Y = (Ui.H - High) / 2 - 16;
			const float Lane = (Wide - 120) / 4, Line = Y + High - 172, Top = Y + 44;
			Ui.PushFade(Entered(0.3f));
			Ui.Shadow(X, Y, Wide, High, 60, 0.85f);
			if (bDance)
			{
				// Coloured bulbs over the concrete of the open-air ring.
				Ui.Round(X, Y, Wide, High, 14, Ink(0x14202c));
				Ui.PushClip(X + 8, Y + 8, Wide - 16, High - 16);
				Ui.Cover(TEXT("terrazzo"), X + 8, Y + 8, Wide - 16, High - 16, Ink(0x3a4c62));
				for (int32 At = 0; At < 4; ++At) Ui.Glow(X + 60 + Lane * (At + 0.5f), Y + 60, 300, Fade(Tone(At), 0.24f));
				Ui.PopClip();
			}
			else
			{
				Ui.Round(X, Y, Wide, High, 14, Ink(0x24130a));
				Ui.PushClip(X + 8, Y + 8, Wide - 16, High - 16);
				Ui.Cover(TEXT("wood"), X + 8, Y + 8, Wide - 16, High - 16, Ink(0xd9b48a));
				Ui.WashAcross(X + 8, Y + 8, 90, High - 16, Ink(0x000000, 0.5f), Ink(0x000000, 0));
				Ui.WashAcross(X + Wide - 98, Y + 8, 90, High - 16, Ink(0x000000, 0), Ink(0x000000, 0.5f));
				Ui.PopClip();
			}

			for (int32 At = 0; At < 4; ++At)
			{
				const float Cx = X + 60 + Lane * (At + 0.5f), Ring = FMath::Exp(-Struck[At] * 7);
				const bool bHot = Ui.Item(LaneItem(At), Cx - Lane / 2 + 4, Top, Lane - 8, High - 60);
				if (bHot) Ui.Box(Cx - Lane / 2 + 4, Top, Lane - 8, High - 88, Ink(0xffffff, 0.03f));
				if (bDance) Ui.Box(Cx - Lane / 2 + 6, Top, Lane - 12, Line - Top + 50, Ink(0x0b1118, 0.45f));
				else
					// Each course of a țambal is three strings, and they shiver when struck.
					for (int32 String = -1; String <= 1; ++String)
					{
						const float Shiver = Ui.bReducedMotion ? 0 : FMath::Sin(Ui.Time * 90 + String) * Ring * 4;
						Ui.Box(Cx + String * 11 - 1 + Shiver, Top, 2.4f, High - 88, Ink(0xf0dfae, 0.75f));
						Ui.Box(Cx + String * 11 + 2 + Shiver, Top, 1.4f, High - 88, Ink(0x000000, 0.35f));
					}
				if (Ring > 0.02f) Ui.WashDown(Cx - Lane / 2 + 6, Line - 260, Lane - 12, 260, Fade(Tone(At), 0), Fade(Tone(At), 0.42f * Ring));
			}
			// The line the notes are played on.
			Ui.Box(X + 40, Line - 3, Wide - 80, 6, Ink(0x000000, 0.5f));
			Ui.Box(X + 40, Line - 2, Wide - 80, 3, UiInk::Cream);

			for (const UiJson::FObject& Each : Notes)
			{
				const float When = UiJson::Num(Each, TEXT("at")), To = When - Song;
				if (To > Ahead || To < -0.8f) continue;
				const int32 Which = UiJson::Num(Each, TEXT("lane")), Grade = UiJson::Num(Each, TEXT("grade"));
				const float Cx = X + 60 + Lane * (Which + 0.5f), Cy = Line - To / Ahead * (Line - Top);
				if (Grade > 0)
				{
					const float Burst = UiMath::Ramp(-To, -0.1f, 0.4f);
					Ui.Ring(Cx, Line, 30 + Burst * 46, Grade > 1 ? 7 : 4, Fade(Grade > 1 ? UiInk::Cream : Tone(Which), 1 - Burst));
					continue;
				}
				const bool bGone = Grade < 0 || To < -0.25f;
				const FLinearColor Color = bGone ? Ink(0x6d6a66, 0.55f) : Tone(Which);
				if (Cy > Line + 96) continue;
				Ui.Disc(Cx + 2, Cy + 5, 31, Ink(0x000000, bGone ? 0.2f : 0.45f));
				Ui.Disc(Cx, Cy, 30, Color);
				Ui.Disc(Cx, Cy, 24, Color * 0.72f);
				if (bDance) Arrow(Ui, Cx, Cy, Which, 14, UiInk::Cream);
				else
				{
					// The cotton-wrapped head of the hammer.
					Ui.Arc(Cx, Cy, 17, 290, 70, 5, Ink(0xffffff, 0.55f));
					Ui.Disc(Cx, Cy, 7, Fade(UiInk::Cream, 0.8f));
				}
			}

			const bool bPad = Ui.Controls && Ui.Controls->IsPad();
			static const TCHAR* const Pads[] = {TEXT("LB"), TEXT("X"), TEXT("B"), TEXT("A")};
			for (int32 At = 0; At < 4; ++At)
			{
				const float Cx = X + 60 + Lane * (At + 0.5f), Down = FMath::Exp(-Struck[At] * 12) * 6;
				Ui.Round(Cx - 56, Line + 52, 112, 72, 9, Ink(0x0a0d0e, 0.8f));
				Ui.Round(Cx - 54, Line + 48 + Down, 108, 66, 9, Tone(At));
				Ui.Round(Cx - 50, Line + 51 + Down, 100, 54, 7, Tone(At) * 0.78f);
				if (bDance) Arrow(Ui, Cx, Line + 78 + Down, At, 15, UiInk::Cream);
				else Ui.Fit(Cx, Line + 90 + Down, 92, bPad ? FString(Pads[At]) : Lanes.IsValidIndex(At) ? UiJson::Str(Lanes[At], TEXT("label")) : FString(), FUiText(EUiFace::Heavy, 30, UiInk::Night).Centre());
			}
			if (Last.Since < 0.7f && !Verdict.IsEmpty())
				Ui.Text(X + 60 + Lane * (Last.Side + 0.5f), Line - 58 - (Ui.bReducedMotion ? 0 : Last.Since * 40), Verdict, FUiText(EUiFace::Heavy, 27, Fade(bGood ? UiInk::Cream : Ink(0xff8a6c), 1 - UiMath::Ramp(Last.Since, 0.4f, 0.7f))).Centre().Haloed(0.8f));

			// How far into the song.
			Ui.Box(X + 40, Y + High - 28, Wide - 80, 6, Ink(0x000000, 0.5f));
			Ui.Box(X + 40, Y + High - 28, (Wide - 80) * FMath::Clamp(Song / Length, 0.f, 1.f), 6, UiInk::Gold);
			Ui.PopFade();

			const int32 Hits = UiJson::Num(Print, TEXT("hits")), Total = UiJson::Num(Print, TEXT("total")), Streak = UiJson::Num(Print, TEXT("streak"));
			PaintCard(Ui, FMath::Max(36.f, X - Card - FMath::Max(30.f, Space * 0.22f)), Ui.H * 0.46f, Card, -1.4f,
				FString::Printf(TEXT("%d%%   ·   %d / %d   ·   × %d"), FMath::RoundToInt32(UiJson::Num(Print, TEXT("score"))), Hits, Total, Streak), TEXT("Score, notes played, and the streak you are on"));
			Hints(Ui, X + Wide, Y + High + 32, {BackOut(TEXT("Leave the stage"))}, FUiText(EUiFace::Body, 19).Haloed(0.5f), EUiAlign::Right);
		}

		static void Arrow(FUi& Ui, float X, float Y, int32 Which, float Size, const FLinearColor& Color)
		{
			static const float Turns[] = {-90, 0, 180, 90};
			Ui.Push(X, Y, Turns[Which & 3]);
			const FVector2f Head[] = {{0, -Size}, {Size, 2}, {-Size, 2}};
			Ui.Poly(Head, Color);
			Ui.Box(-Size * 0.36f, 0, Size * 0.72f, Size, Color);
			Ui.Pop();
		}
	};

	/** The front page nobody authorised, on Mara's father's machine. */
	class FTypewriter : public FConsole
	{
	public:
		using FConsole::FConsole;
		virtual bool AutoFocus() const override { return false; }
		virtual void Activate(FName Id) override
		{
			const FString Name = Id.ToString();
			if (Name.StartsWith(TEXT("type-"))) Type(Name.Right(1));
		}
		virtual bool Key(const FKey& Key, bool bRepeat) override
		{
			const FKey Face[] = {EKeys::Gamepad_FaceButton_Bottom, EKeys::Gamepad_FaceButton_Right, EKeys::Gamepad_FaceButton_Left, EKeys::Gamepad_FaceButton_Top};
			for (int32 At = 0; At < 4; ++At)
				if (Key == Face[At]) { if (!bRepeat) Type(Offers()[At]); return true; }
			const FString Name = Key.GetFName().ToString();
			if (!Key.IsGamepadKey() && Name.Len() == 1 && FChar::IsAlpha(Name[0]))
			{
				if (!bRepeat) Type(Name);
				return true;
			}
			return FConsole::Key(Key, bRepeat);
		}

	private:
		int32 Row = 0, Letters = 0;
		FString Word, Struck;

		void Type(const FString& Letter)
		{
			if (Age < 0.25f || Letter.IsEmpty()) return;
			Struck = Letter.ToUpper();
			FConsole::Send(TEXT("type"), {{TEXT("key"), MakeShared<FJsonValueString>(Struck)}});
		}
		/** What the four face buttons type: the right letter among three wrong ones. */
		TArray<FString> Offers() const
		{
			const TCHAR* Rest = TEXT("EAIRTNSLCOUPMD");
			const TCHAR Right = Word.IsValidIndex(Letters) ? Word[Letters] : TCHAR('A');
			TArray<FString> Out;
			for (int32 At = 0; Out.Num() < 3; ++At)
			{
				const TCHAR Next = Rest[(At + Row * 5 + Letters * 3) % 14];
				if (Next != Right) Out.Add(FString::Chr(Next));
			}
			Out.Insert(FString::Chr(Right), (Row * 7 + Letters * 5 + 2) % 4);
			return Out;
		}
		virtual float Dim() const override { return 0.9f; }
		virtual void Read() override
		{
			Row = UiJson::Num(Print, TEXT("row"));
			Letters = UiJson::Num(Print, TEXT("letters"));
			Word = UiJson::Str(Print, TEXT("word"));
			if (ReadLast()) Struck = UiJson::Str(UiJson::Obj(Print, TEXT("last")), TEXT("key"));
		}

		virtual void Draw(FUi& Ui) override
		{
			const bool bPad = Ui.Controls && Ui.Controls->IsPad();
			const float In = Drop(), Cx = Ui.W / 2, Base = Ui.H - 330;
			const float Jolt = Last.Since < 0.14f && !Ui.bReducedMotion ? (Last.bOk ? 3 : FMath::Sin(Last.Since * 90) * 9) : 0;

			// The page stands in the carriage, which has moved along with the letters.
			const float Carriage = (Word.Len() / 2.f - Letters) * 13;
			Ui.Push(Cx + (Last.bOk ? Carriage : Carriage + Jolt), Base + (1 - In) * 500, 0);
			constexpr float Half = 440, Tall = 690;
			Sheet(Ui, -Half, -Tall, Half * 2, Tall + 40, 44);
			Ui.Fit(0, -Tall + 104, Half * 2 - 100, UiJson::Str(Print, TEXT("masthead")), Head(104, UiInk::PrintRed).Centre());
			Rule(Ui, -Half + 50, -Tall + 122, Half * 2 - 100, UiInk::Print, 3);
			Ui.Text(0, -Tall + 146, UiJson::Str(Print, TEXT("motto")), Caps(15, UiInk::Print).Centre());
			Rule(Ui, -Half + 50, -Tall + 158, Half * 2 - 100, UiInk::Print, 1.2f);
			const TArray<UiJson::FObject> Lines = UiJson::List(Print, TEXT("headlines"));
			float Pen = -Tall + 206;
			for (int32 At = 0; At < Lines.Num(); ++At)
			{
				const bool bNow = At == Row, bDone = UiJson::Flag(Lines[At], TEXT("done"));
				Ui.PushFade(bNow || bDone ? 1 : 0.5f);
				// The approved headline, struck out.
				const FString Lie = UiJson::Str(Lines[At], TEXT("lie"));
				const float Used = Ui.Text(-Half + 56, Pen, Lie, FUiText(EUiFace::Heavy, 22, Fade(UiInk::Print, 0.65f), 0.05f));
				if (bNow || bDone) Ui.Line(-Half + 50, Pen - 8, -Half + 62 + Used, Pen - 9, 4, UiInk::PrintRed);
				const FUiText Copy34 = Typed(31);
				Ui.Text(-Half + 56, Pen + 46, UiJson::Str(Lines[At], TEXT("text")), Copy34);
				const FString Full = UiJson::Str(Lines[At], TEXT("word"));
				const int32 Known = bDone ? Full.Len() : int32(UiJson::Num(Lines[At], TEXT("typed")));
				float Px = -Half + 56;
				for (int32 Letter = 0; Letter < Full.Len(); ++Letter)
				{
					const bool bFresh = bNow && Letter == Known - 1 && Last.Since < 0.2f;
					Ui.Box(Px, Pen + 104, 34, 3, Fade(UiInk::Print, 0.8f));
					if (Letter < Known) Ui.Text(Px + 17, Pen + 98 + (bFresh && !Ui.bReducedMotion ? -4 : 0), FString::Chr(Full[Letter]), Typed(46, bDone ? UiInk::PrintRed : UiInk::Print).Centre());
					else Ui.Box(Px + 1, Pen + 62, 32, 38, Ink(0x11181a));
					if (bNow && Letter == Known && (Ui.bReducedMotion || FMath::Frac(Ui.Time * 1.6f) < 0.6f)) Ui.Frame(Px - 2, Pen + 59, 38, 47, 3, UiInk::PrintRed);
					Px += 40;
				}
				if (bDone) Stamp(Ui, Half - 120, Pen + 70, TEXT("Bun de tipar"), 25, -7, 9);
				Ui.PopFade();
				Pen += 150;
			}
			Ui.Pop();

			// The machine.
			const float My = Base + (1 - In) * 700;
			Ui.Round(Cx - 560, My - 26, 1120, 52, 26, Ink(0x15191a));
			Ui.WashDown(Cx - 550, My - 22, 1100, 18, Ink(0xffffff, 0.22f), Ink(0xffffff, 0));
			for (const float Side : {-1.f, 1.f}) { Ui.Round(Cx + Side * 588 - 30, My - 36, 60, 72, 10, Ink(0x0d1011)); for (int32 Rib = -2; Rib <= 2; ++Rib) Ui.Box(Cx + Side * 588 + Rib * 10 - 1, My - 32, 2, 64, Ink(0xffffff, 0.12f)); }
			Ui.Round(Cx - 500, My + 22, 1000, 340, 26, Ink(0x1e2d2b));
			Ui.PushClip(Cx - 494, My + 28, 988, 330);
			Ui.Tile(TEXT("hammered"), Cx - 494, My + 28, 988, 330, 0.6f, Ink(0x3c5a55));
			Ui.WashDown(Cx - 494, My + 28, 988, 60, Ink(0xffffff, 0.16f), Ink(0xffffff, 0));
			Ui.PopClip();
			Ui.Text(Cx, My + 62, TEXT("CONSUL · MODEL 1983 · SERIE DECLARATĂ LA MILIȚIE"), Caps(14, Ink(0xe7d9a8)).Centre());

			// What is left of the ribbon, on its two spools.
			const float Ribbon = FMath::Clamp(Dial(), 0.f, 1.f);
			for (const float Side : {-1.f, 1.f})
			{
				const float Full = Side < 0 ? Ribbon : 1 - Ribbon;
				Ui.Disc(Cx + Side * 432, My + 78, 44, Ink(0x0d1112));
				Ui.Disc(Cx + Side * 432, My + 78, 12 + 28 * Full, Ribbon < 0.25f && Side < 0 ? UiInk::Signal : Ink(0x531b17));
				Ui.Disc(Cx + Side * 432, My + 78, 9, Ink(0xaeb6b4));
			}
			if (bPad)
			{
				const TArray<FString> Four = Offers();
				static const TCHAR* const Names[] = {TEXT("A"), TEXT("B"), TEXT("X"), TEXT("Y")};
				for (int32 At = 0; At < 4; ++At)
				{
					const float Kx = Cx + (At - 1.5f) * 180;
					Cap(Ui, Kx, My + 170, Four[At], 46, Struck == Four[At] && Last.Since < 0.13f, false);
					Hints(Ui, Kx, My + 246, {{FString(TEXT("=")) + Names[At], FString()}}, FUiText(EUiFace::Body, 22), EUiAlign::Centre);
				}
			}
			else
			{
				// QWERTZ, as sold here.
				const TCHAR* const Rows[] = {TEXT("QWERTZUIOP"), TEXT("ASDFGHJKL"), TEXT("YXCVBNM")};
				for (int32 Line = 0; Line < 3; ++Line)
				{
					const FString Keys = Rows[Line];
					for (int32 At = 0; At < Keys.Len(); ++At)
					{
						const FString Letter = FString::Chr(Keys[At]);
						const float Kx = Cx + (At - (Keys.Len() - 1) / 2.f) * 74 + (Line == 2 ? -20 : 0), Ky = My + 122 + Line * 68;
						const bool bHot = Ui.Item(FName(TEXT("type-") + Letter), Kx - 34, Ky - 32, 68, 64);
						Cap(Ui, Kx, Ky, Letter, 29, Struck == Letter && Last.Since < 0.13f, bHot);
					}
				}
			}
			float Hx = 44;
			PaintSlip(Ui, Hx);
			Hints(Ui, Ui.W - 44, Ui.H - 40, {{bPad ? TEXT("=|A B X Y") : TEXT("=A–Z|"), TEXT("Type the missing word")}, BackOut(TEXT("Leave it"))}, FUiText(EUiFace::Body, 19).Haloed(0.5f), EUiAlign::Right);
		}

		/** What Mara wants, if there is room beside the page. */
		void PaintSlip(FUi& Ui, float X)
		{
			const float Room = Ui.W / 2 - 500 - X;
			if (Room > 330) PaintCard(Ui, X, Ui.H * 0.3f, FMath::Min(Room, 420.f), -1.8f);
		}
		static void Cap(FUi& Ui, float X, float Y, const FString& Letter, float Radius, bool bDown, bool bHot)
		{
			const float Sink = bDown ? 7 : 0;
			Ui.Disc(X, Y + 8, Radius + 2, Ink(0x000000, 0.45f));
			Ui.Disc(X, Y + Sink, Radius + 2, bHot ? UiInk::Gold : Ink(0xb9c0bd));
			Ui.Disc(X, Y + Sink, Radius - 1, Ink(0x131819));
			Ui.Arc(X, Y + Sink, Radius - 6, 300, 60, 2, Ink(0xffffff, 0.2f));
			Ui.Text(X, Y + Sink + Radius * 0.36f, Letter, FUiText(EUiFace::Heavy, Radius, UiInk::Cream).Centre());
		}
	};

	/** Electrica's junction box: turn the contacts until the bulbs burn. */
	class FSwitchboard : public FConsole
	{
	public:
		using FConsole::FConsole;
		virtual bool AutoFocus() const override { return false; }
		virtual void Activate(FName Id) override
		{
			const FString Name = Id.ToString();
			if (Name.StartsWith(TEXT("cell-"))) FConsole::Send(TEXT("turn"), {{TEXT("cell"), Number(FCString::Atoi(*Name.RightChop(5)))}});
		}
		virtual bool Key(const FKey& Key, bool bRepeat) override
		{
			FIntPoint By(0, 0);
			if (Key == EKeys::Left || Key == EKeys::A || Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Gamepad_LeftStick_Left) By.X = -1;
			else if (Key == EKeys::Right || Key == EKeys::D || Key == EKeys::Gamepad_DPad_Right || Key == EKeys::Gamepad_LeftStick_Right) By.X = 1;
			else if (Key == EKeys::Up || Key == EKeys::W || Key == EKeys::Gamepad_DPad_Up || Key == EKeys::Gamepad_LeftStick_Up) By.Y = -1;
			else if (Key == EKeys::Down || Key == EKeys::S || Key == EKeys::Gamepad_DPad_Down || Key == EKeys::Gamepad_LeftStick_Down) By.Y = 1;
			else if (Key == EKeys::E || Key == EKeys::SpaceBar || Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom)
			{
				if (!bRepeat && Age > 0.25f) FConsole::Send(TEXT("turn"));
				return true;
			}
			else return FConsole::Key(Key, bRepeat);
			FConsole::Send(TEXT("focus"), {{TEXT("dx"), Number(By.X)}, {TEXT("dy"), Number(By.Y)}});
			return true;
		}

	private:
		TArray<int32> Masks;
		TArray<float> Turning;
		virtual float Dim() const override { return 0.88f; }
		virtual void Read() override
		{
			const TArray<UiJson::FObject> Cells = UiJson::List(Print, TEXT("cells"));
			const bool bFirst = Masks.Num() != Cells.Num();
			if (bFirst) { Masks.SetNumZeroed(Cells.Num()); Turning.Init(1, Cells.Num()); }
			for (int32 At = 0; At < Cells.Num(); ++At)
			{
				const int32 Mask = UiJson::Num(Cells[At], TEXT("mask"));
				if (!bFirst && Mask != Masks[At]) Turning[At] = 0;
				Masks[At] = Mask;
			}
		}
		virtual void Tick(float Seconds) override
		{
			FConsole::Tick(Seconds);
			for (float& Each : Turning) Each = Stage->IsReduced() ? 1 : FMath::Min(1.f, Each + Seconds / 0.16f);
		}

		virtual void Draw(FUi& Ui) override
		{
			const TArray<UiJson::FObject> Cells = UiJson::List(Print, TEXT("cells")), Bulbs = UiJson::List(Print, TEXT("bulbs"));
			const int32 Columns = FMath::Max(1, int32(UiJson::Num(Print, TEXT("columns"), 4))), Rows = FMath::Max(1, int32(UiJson::Num(Print, TEXT("rows"), 3)));
			const int32 Selected = UiJson::Num(Print, TEXT("selected"));
			constexpr float Card = 420, Wide = 1060, High = 800, Cell = 176;
			const float Space = Ui.W - Card - Wide;
			const float X = Ui.W - Wide - FMath::Max(44.f, Space * 0.33f), Y = (Ui.H - High) / 2 - 16;
			Ui.PushFade(Entered(0.3f));
			Ui.Shadow(X, Y, Wide, High, 60, 0.85f);
			Ui.Round(X, Y, Wide, High, 12, Ink(0x202a2b));
			Ui.PushClip(X + 6, Y + 6, Wide - 12, High - 12);
			Ui.Tile(TEXT("hammered"), X + 6, Y + 6, Wide - 12, High - 12, 0.6f, Ink(0x7b8a80));
			Ui.WashDown(X + 6, Y + 6, Wide - 12, High - 12, Ink(0xffffff, 0.1f), Ink(0x000000, 0.4f));
			Ui.PopClip();
			Screws(Ui, X, Y, Wide, High, 26, 24);
			Enamel(Ui, X + 270, Y + 66, TEXT("ELECTRICA · CUTIE DE JONCȚIUNE"), 26, UiInk::PrintRed);
			// Lightning, as on every door you should not open.
			const FVector2f Sign[] = {{X + Wide - 126, Y + 30}, {X + Wide - 82, Y + 106}, {X + Wide - 170, Y + 106}};
			Ui.Poly(Sign, Ink(0xf2c230));
			Ui.Stroke(Sign, 4, Ink(0x141414), true);
			const FVector2f Bolt[] = {{X + Wide - 122, Y + 54}, {X + Wide - 136, Y + 80}, {X + Wide - 122, Y + 78}, {X + Wide - 130, Y + 99}};
			Ui.Stroke(Bolt, 5, Ink(0x141414));

			const float Gx = X + 128, Gy = Y + 150;
			Ui.Round(Gx - 18, Gy - 18, Columns * Cell + 36, Rows * Cell + 36, 8, Ink(0x0e1314));
			const FLinearColor Dead = Ink(0x59605d), Live = Ink(0xffb545);
			const float Hum = Ui.bReducedMotion ? 1 : 0.85f + 0.15f * FMath::Sin(Ui.Time * 31);
			const auto Wire = [&](TConstArrayView<FVector2f> Points, bool bLive)
			{
				if (bLive) Ui.Stroke(Points, 30, Fade(Live, 0.16f * Hum));
				Ui.Stroke(Points, 19, Ink(0x050808));
				Ui.Stroke(Points, 13, bLive ? Live : Dead);
				if (bLive) Ui.Stroke(Points, 4, Ink(0xfff3cf, Hum));
			};
			// The feed comes in from the left on the second row.
			const FVector2f Feed[] = {{X + 30, Gy + Cell * 1.5f}, {Gx - 2, Gy + Cell * 1.5f}};
			Wire(Feed, true);
			Ui.Text(X + 30, Gy + Cell * 1.5f - 26, TEXT("220 V"), FUiText(EUiFace::Heavy, 19, Live));

			for (int32 At = 0; At < Cells.Num(); ++At)
			{
				const float Cx = Gx + (At % Columns + 0.5f) * Cell, Cy = Gy + (At / Columns + 0.5f) * Cell;
				const bool bHot = Ui.Item(FName(*FString::Printf(TEXT("cell-%d"), At)), Cx - Cell / 2 + 3, Cy - Cell / 2 + 3, Cell - 6, Cell - 6);
				const bool bOn = UiJson::Flag(Cells[At], TEXT("live"));
				Ui.Round(Cx - Cell / 2 + 5, Cy - Cell / 2 + 5, Cell - 10, Cell - 10, 9, Ink(0x35200f));
				Ui.PushClip(Cx - Cell / 2 + 7, Cy - Cell / 2 + 7, Cell - 14, Cell - 14);
				Ui.Cover(TEXT("bakelite"), Cx - Cell / 2 + 7, Cy - Cell / 2 + 7, Cell - 14, Cell - 14, Ink(0xffffff, 0.8f));
				Ui.PopClip();
				if (bOn) Ui.Glow(Cx, Cy, Cell * 0.7f, Fade(Live, 0.22f * Hum));
				Ui.Push(Cx, Cy, (UiMath::EaseOut(Turning.IsValidIndex(At) ? Turning[At] : 1) - 1) * 90);
				const FVector2f Ends[] = {{0, -Cell / 2 + 6}, {Cell / 2 - 6, 0}, {0, Cell / 2 - 6}, {-Cell / 2 + 6, 0}};
				for (int32 Side = 0; Side < 4; ++Side)
					if (Masks.IsValidIndex(At) && Masks[At] >> Side & 1)
					{
						const FVector2f Leg[] = {FVector2f::ZeroVector, Ends[Side]};
						Wire(Leg, bOn);
						Ui.Disc(Ends[Side].X * 0.9f, Ends[Side].Y * 0.9f, 10, bOn ? Ink(0xffe1a0) : Ink(0x8d9490));
					}
				Ui.Disc(0, 0, 25, Ink(0x050808));
				Ui.Disc(0, 0, 21, bOn ? Live : Ink(0x767d79));
				Ui.Box(-15, -3, 30, 6, Ink(0x1a1d1c));
				Ui.Pop();
				if (At == Selected || bHot) Ui.RoundFrame(Cx - Cell / 2 + 3, Cy - Cell / 2 + 3, Cell - 6, Cell - 6, 10, At == Selected ? 5 : 2, UiInk::Gold);
			}
			for (int32 At = 0; At < Bulbs.Num(); ++At)
			{
				const float Bx = Gx + Columns * Cell + 92, By = Gy + (At + 0.5f) * Cell;
				const bool bLit = UiJson::Flag(Bulbs[At], TEXT("lit"));
				const FVector2f Lead[] = {{Gx + Columns * Cell + 2, By}, {Bx - 34, By}};
				Wire(Lead, bLit);
				Lamp(Ui, Bx, By, 78, Ink(0xffd77a), bLit ? Hum : 0);
				Ui.Text(Bx, By + 66, UiJson::Str(Bulbs[At], TEXT("label")), FUiText(EUiFace::Heavy, 19, bLit ? UiInk::Cream : Fade(UiInk::Cream, 0.6f)).Centre().Haloed(0.5f));
			}
			Ui.PopFade();
			PaintCard(Ui, FMath::Max(30.f, X - Card - FMath::Max(26.f, Space * 0.2f)), Ui.H * 0.46f, Card, -1.5f, FString::Printf(TEXT("Răsuciri: %d"), int32(UiJson::Num(Print, TEXT("moves")))), TEXT("Turns so far. Nobody is counting. Officially."));
			Hints(Ui, X + Wide, Y + High + 34, {{TEXT("=↑ ↓ ← →|D-pad"), TEXT("Pick a contact")}, {TEXT("=E|A"), TEXT("Turn it")}, BackOut(TEXT("Close the box"))}, FUiText(EUiFace::Body, 19).Haloed(0.5f), EUiAlign::Right);
		}
	};

	/** Three studies on the stone tables behind the beach. */
	class FChess : public FConsole
	{
	public:
		using FConsole::FConsole;
		virtual bool AutoFocus() const override { return false; }
		virtual void Activate(FName Id) override
		{
			const FString Name = Id.ToString();
			if (Name.StartsWith(TEXT("square-"))) FConsole::Send(TEXT("square"), {{TEXT("at"), Number(FCString::Atoi(*Name.RightChop(7)))}});
		}
		virtual bool Key(const FKey& Key, bool bRepeat) override
		{
			FIntPoint By(0, 0);
			if (Key == EKeys::Left || Key == EKeys::A || Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Gamepad_LeftStick_Left) By.X = -1;
			else if (Key == EKeys::Right || Key == EKeys::D || Key == EKeys::Gamepad_DPad_Right || Key == EKeys::Gamepad_LeftStick_Right) By.X = 1;
			else if (Key == EKeys::Up || Key == EKeys::W || Key == EKeys::Gamepad_DPad_Up || Key == EKeys::Gamepad_LeftStick_Up) By.Y = 1;
			else if (Key == EKeys::Down || Key == EKeys::S || Key == EKeys::Gamepad_DPad_Down || Key == EKeys::Gamepad_LeftStick_Down) By.Y = -1;
			else
			{
				const TCHAR* Act = nullptr;
				if (Key == EKeys::E || Key == EKeys::SpaceBar || Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom) Act = TEXT("square");
				else if (Key == EKeys::H || Key == EKeys::Gamepad_FaceButton_Top) Act = TEXT("hint");
				else if (Key == EKeys::R || Key == EKeys::Gamepad_FaceButton_Left) Act = TEXT("restart");
				if (!Act) return FConsole::Key(Key, bRepeat);
				if (!bRepeat && Age > 0.25f) FConsole::Send(Act);
				return true;
			}
			FConsole::Send(TEXT("focus"), {{TEXT("dx"), Number(By.X)}, {TEXT("dy"), Number(By.Y)}});
			return true;
		}

	private:
		/** Where each piece stands on the glass, so it slides. */
		TMap<int32, FVector2f> Stood;
		int32 Study = -1;
		virtual float Dim() const override { return 0.86f; }
		static FVector2f Square(int32 At) { return FVector2f(At % 8, 7 - At / 8); }
		virtual void Read() override
		{
			const int32 Next = UiJson::Num(Print, TEXT("study"));
			if (Next != Study) Stood.Reset();
			Study = Next;
		}
		virtual void Tick(float Seconds) override
		{
			FConsole::Tick(Seconds);
			TSet<int32> Alive;
			for (const UiJson::FObject& Each : UiJson::List(Print, TEXT("pieces")))
			{
				const int32 Id = UiJson::Num(Each, TEXT("id"));
				const FVector2f Goal = Square(UiJson::Num(Each, TEXT("at")));
				Alive.Add(Id);
				FVector2f& At = Stood.FindOrAdd(Id, Goal);
				const FVector2f Next = FMath::Lerp(At, Goal, FMath::Min(1.f, Seconds * 11));
				At = Stage->IsReduced() || Next.Equals(Goal, 0.004f) ? Goal : Next;
			}
			for (auto It = Stood.CreateIterator(); It; ++It) if (!Alive.Contains(It.Key())) It.RemoveCurrent();
		}

		static void Piece(FUi& Ui, TCHAR Kind, float X, float Y, float Size, const FLinearColor& Fill, const FLinearColor& Edge)
		{
			// Turned wood seen from the front. Everything stands on the same foot.
			const auto Shape = [&](std::initializer_list<FVector2f> Points)
			{
				TArray<FVector2f> Out;
				for (const FVector2f& Each : Points) Out.Emplace(X + Each.X * Size, Y + Each.Y * Size);
				Ui.Poly(Out, Fill);
				Ui.Stroke(Out, FMath::Max(1.5f, Size * 0.035f), Edge, true);
			};
			const auto Ball = [&](float Bx, float By, float Radius)
			{
				Ui.Disc(X + Bx * Size, Y + By * Size, Radius * Size + FMath::Max(1.f, Size * 0.025f), Edge);
				Ui.Disc(X + Bx * Size, Y + By * Size, Radius * Size - FMath::Max(0.5f, Size * 0.01f), Fill);
			};
			Ui.Disc(X + Size * 0.05f, Y + Size * 0.4f, Size * 0.34f, Ink(0x000000, 0.25f));
			switch (FChar::ToLower(Kind))
			{
			case 'p':
				Shape({{-0.12f, -0.02f}, {0.12f, -0.02f}, {0.2f, 0.28f}, {-0.2f, 0.28f}});
				Ball(0, -0.12f, 0.145f);
				break;
			case 'r':
				Shape({{-0.17f, -0.14f}, {0.17f, -0.14f}, {0.22f, 0.28f}, {-0.22f, 0.28f}});
				Shape({{-0.25f, -0.28f}, {0.25f, -0.28f}, {0.23f, -0.12f}, {-0.23f, -0.12f}});
				for (const float At : {-0.19f, 0.f, 0.19f}) Shape({{At - 0.06f, -0.38f}, {At + 0.06f, -0.38f}, {At + 0.06f, -0.27f}, {At - 0.06f, -0.27f}});
				break;
			case 'n':
				Shape({{-0.08f, -0.1f}, {0.18f, -0.22f}, {0.23f, 0.28f}, {-0.2f, 0.28f}});
				Shape({{-0.3f, -0.08f}, {0.02f, -0.36f}, {0.16f, -0.26f}, {0.12f, -0.06f}, {-0.22f, 0.04f}});
				Shape({{0.0f, -0.34f}, {0.05f, -0.46f}, {0.13f, -0.3f}});
				Ui.Disc(X - Size * 0.04f, Y - Size * 0.2f, Size * 0.028f, Edge);
				break;
			case 'b':
				Shape({{-0.1f, 0.0f}, {0.1f, 0.0f}, {0.21f, 0.28f}, {-0.21f, 0.28f}});
				Shape({{0, -0.36f}, {0.13f, -0.2f}, {0.15f, -0.08f}, {0.08f, 0.03f}, {-0.08f, 0.03f}, {-0.15f, -0.08f}, {-0.13f, -0.2f}});
				Ball(0, -0.4f, 0.045f);
				Ui.Line(X + Size * 0.02f, Y - Size * 0.1f, X + Size * 0.09f, Y - Size * 0.23f, FMath::Max(1.5f, Size * 0.04f), Edge);
				break;
			case 'q':
				for (int32 At = 0; At < 5; ++At)
				{
					const float Px = (At - 2) * 0.135f, Py = -0.34f + FMath::Abs(At - 2) * 0.04f;
					Shape({{Px, Py}, {Px * 0.6f + 0.07f, -0.02f}, {Px * 0.6f - 0.07f, -0.02f}});
					Ball(Px, Py - 0.03f, 0.036f);
				}
				Shape({{-0.17f, -0.05f}, {0.17f, -0.05f}, {0.22f, 0.28f}, {-0.22f, 0.28f}});
				break;
			default:
				Shape({{-0.05f, -0.46f}, {0.05f, -0.46f}, {0.05f, -0.22f}, {-0.05f, -0.22f}});
				Shape({{-0.12f, -0.4f}, {0.12f, -0.4f}, {0.12f, -0.32f}, {-0.12f, -0.32f}});
				Shape({{-0.22f, -0.22f}, {0.22f, -0.22f}, {0.15f, 0.04f}, {-0.15f, 0.04f}});
				Shape({{-0.14f, 0.02f}, {0.14f, 0.02f}, {0.22f, 0.28f}, {-0.22f, 0.28f}});
			}
			Shape({{-0.27f, 0.27f}, {0.27f, 0.27f}, {0.3f, 0.4f}, {-0.3f, 0.4f}});
		}

		virtual void Draw(FUi& Ui) override
		{
			constexpr float Card = 440, Cell = 100, Board = Cell * 8, Rim = 46;
			const float Wide = Board + Rim * 2, Space = Ui.W - Card - Wide;
			const float X = Ui.W - Wide - FMath::Max(50.f, Space * 0.36f), Y = (Ui.H - Wide) / 2 - 16;
			const float Bx = X + Rim, By = Y + Rim;
			Ui.PushFade(Entered(0.3f));
			// The board somebody's uncle varnished, on the concrete table in the park.
			Ui.Shadow(X, Y, Wide, Wide, 60, 0.85f);
			Ui.Round(X, Y, Wide, Wide, 12, Ink(0x2a160c));
			Ui.PushClip(X + 3, Y + 3, Wide - 6, Wide - 6);
			Ui.Cover(TEXT("wood"), X + 3, Y + 3, Wide - 6, Wide - 6);
			Ui.PopClip();
			Ui.Frame(X + 12, Y + 12, Wide - 24, Wide - 24, 1.4f, Ink(0xd8b878, 0.45f));
			Ui.Box(Bx - 4, By - 4, Board + 8, Board + 8, Ink(0x39403f));
			const int32 Cursor = UiJson::Num(Print, TEXT("cursor"), -1), Selected = UiJson::Num(Print, TEXT("selected"), -1);
			const auto Before = UiJson::Obj(Print, TEXT("previous")), Hint = UiJson::Obj(Print, TEXT("hint"));
			const TArray<double> Targets = UiJson::Numbers(Print, TEXT("targets"));
			for (int32 At = 0; At < 64; ++At)
			{
				const FVector2f Place = Square(At) * Cell + FVector2f(Bx, By);
				const bool bDark = (At % 8 + At / 8) % 2 == 0;
				const bool bHot = Ui.Item(FName(*FString::Printf(TEXT("square-%d"), At)), Place.X, Place.Y, Cell, Cell);
				Ui.Box(Place.X, Place.Y, Cell, Cell, bDark ? Ink(0x6f8580) : Ink(0xe6dec6));
				Ui.Image(TEXT("terrazzo"), Place.X, Place.Y, Cell, Cell, Ink(0xffffff, 0.12f), FBox2f(FVector2f((At % 8) / 8.f, (At / 8) / 8.f), FVector2f((At % 8 + 1) / 8.f, (At / 8 + 1) / 8.f)));
				if (Before && (At == int32(UiJson::Num(Before, TEXT("from"), -1)) || At == int32(UiJson::Num(Before, TEXT("to"), -1)))) Ui.Box(Place.X, Place.Y, Cell, Cell, Ink(0xffcb68, 0.3f));
				if (Hint && (At == int32(UiJson::Num(Hint, TEXT("from"), -1)) || At == int32(UiJson::Num(Hint, TEXT("to"), -1)))) Ui.Frame(Place.X + 4, Place.Y + 4, Cell - 8, Cell - 8, 6, Ink(0x3a4a86));
				if (At == Selected) Ui.Box(Place.X, Place.Y, Cell, Cell, Ink(0xff603d, 0.42f));
				if (bHot) Ui.Box(Place.X, Place.Y, Cell, Cell, Ink(0xffffff, 0.12f));
			}
			for (int32 At = 0; At < 8; ++At)
			{
				const FUiText Small = FUiText(EUiFace::Heavy, 19, Ink(0xe8cf9a)).Centre();
				Ui.Text(Bx + (At + 0.5f) * Cell, Y + Wide - 15, FString::Chr(TCHAR('a' + At)), Small);
				Ui.Text(X + 23, By + (7.5f - At) * Cell + 7, FString::FromInt(At + 1), Small);
			}
			for (const UiJson::FObject& Each : UiJson::List(Print, TEXT("pieces")))
			{
				const FVector2f* At = Stood.Find(UiJson::Num(Each, TEXT("id")));
				const FVector2f Place = (At ? *At : Square(UiJson::Num(Each, TEXT("at")))) * Cell + FVector2f(Bx, By);
				const FString Kind = UiJson::Str(Each, TEXT("kind"), TEXT("p"));
				const bool bWhite = UiJson::Flag(Each, TEXT("white"));
				Piece(Ui, Kind[0], Place.X + Cell / 2, Place.Y + Cell / 2 + 4, Cell * 0.98f, bWhite ? Ink(0xfbf3dc) : Ink(0x27506f), bWhite ? Ink(0x5c4a30) : Ink(0x0b1c29));
			}
			for (const double To : Targets)
			{
				const FVector2f Place = (Square(int32(To)) + FVector2f(0.5f, 0.5f)) * Cell + FVector2f(Bx, By);
				Ui.Ring(Place.X, Place.Y, 38, 5, Ink(0xff603d, 0.8f));
			}
			if (Cursor >= 0)
			{
				const FVector2f Place = Square(Cursor) * Cell + FVector2f(Bx, By);
				Ui.Frame(Place.X, Place.Y, Cell, Cell, 6, UiInk::Gold);
				Ui.Frame(Place.X + 6, Place.Y + 6, Cell - 12, Cell - 12, 1.5f, UiInk::Night);
			}
			if (UiJson::Flag(Print, TEXT("won"))) Stamp(Ui, Bx + Board / 2, By + Board / 2, TEXT("Șah mat"), 104, -9, ModelAge);
			Ui.PopFade();
			const int32 Moves = UiJson::Num(Print, TEXT("movesLeft"));
			PaintCard(Ui, FMath::Max(30.f, X - Card - FMath::Max(26.f, Space * 0.2f)), Ui.H * 0.46f, Card, -1.4f,
				FString::Printf(TEXT("Studiul %d din %d. Mat în %d."), Study + 1, int32(UiJson::Num(Print, TEXT("studies"), 3)), Moves), Moves == 1 ? TEXT("One move left. White to play.") : TEXT("White to play."));
			Hints(Ui, X + Wide, Y + Wide + 34, {{TEXT("=E|A"), TEXT("Take or put down")}, {TEXT("=H|Y"), TEXT("Ask the old men")}, {TEXT("=R|X"), TEXT("Set it up again")}, BackOut(TEXT("Leave"))}, FUiText(EUiFace::Body, 19).Haloed(0.5f), EUiAlign::Right);
		}
	};

	/** A tape from the archive, on the set by the crate or thrown on the wall across from the Palace. */
	class FCinema : public FConsole
	{
	public:
		using FConsole::FConsole;
		virtual bool AutoFocus() const override { return false; }
		virtual void Activate(FName Id) override { Track(Id == TEXT("back") ? -1 : 1); }
		virtual bool Key(const FKey& Key, bool bRepeat) override
		{
			const bool bLeft = Key == EKeys::Left || Key == EKeys::A || Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Gamepad_LeftStick_Left || Key == EKeys::Gamepad_LeftShoulder;
			const bool bRight = Key == EKeys::Right || Key == EKeys::D || Key == EKeys::Gamepad_DPad_Right || Key == EKeys::Gamepad_LeftStick_Right || Key == EKeys::Gamepad_RightShoulder;
			if (!bLeft && !bRight) return FConsole::Key(Key, bRepeat);
			Track(bLeft ? -1 : 1);
			return true;
		}

	private:
		void Track(int32 Step)
		{
			if (UiJson::Flag(Print, TEXT("tuning"))) FConsole::Send(TEXT("track"), {{TEXT("step"), Number(Step)}});
		}
		virtual float Dim() const override { return 0.94f; }

		virtual void Draw(FUi& Ui) override
		{
			const bool bWall = UiJson::Str(Print, TEXT("place")) != TEXT("crate");
			const int32 Tape = UiJson::Num(Print, TEXT("number"), 1);
			const bool bTuning = UiJson::Flag(Print, TEXT("tuning"));
			const float Offset = UiJson::Num(Print, TEXT("offset"));
			const float Clear = bTuning ? 1 - FMath::Clamp(0.3f + FMath::Abs(Offset) * 0.14f, 0.f, 0.92f) : 1;
			const FName Picture(*FString::Printf(TEXT("tape_%d"), Tape));
			const float Sh = bWall ? 700 : 600, Sw = Sh * 4 / 3, Sx = Ui.W / 2 - Sw / 2, Sy = bWall ? 60 : 84;
			Ui.PushFade(Entered(0.35f));
			if (bWall)
			{
				Ui.Cover(TEXT("plaster"), 0, 0, Ui.W, Ui.H, Ink(0x2b2e30));
				Ui.Image(TEXT("vignette"), 0, 0, Ui.W, Ui.H, Ink(0x000000, 0.75f));
				Ui.Glow(Ui.W / 2, Sy + Sh / 2, Sw * 0.85f, Ink(0xbfd3e6, 0.25f));
			}
			else
			{
				Ui.Shadow(Sx - 70, Sy - 54, Sw + 140, Sh + 124, 60, 0.9f);
				Ui.Round(Sx - 70, Sy - 54, Sw + 140, Sh + 124, 26, Ink(0x2a160c));
				Ui.PushClip(Sx - 64, Sy - 48, Sw + 128, Sh + 112);
				Ui.Cover(TEXT("wood"), Sx - 64, Sy - 48, Sw + 128, Sh + 112);
				Ui.PopClip();
				Ui.Round(Sx - 26, Sy - 24, Sw + 52, Sh + 48, 36, Ink(0x0c0706));
			}
			Tube(Ui, Sx, Sy, Sw, Sh, Picture, Clear, Offset);
			const float Time = Dial();
			const FUiText Osd(EUiFace::Typed, 30, Ink(0xe9fff4));
			if (!bTuning)
			{
				const FVector2f Triangle[] = {{Sx + 42, Sy + 36}, {Sx + 62, Sy + 48}, {Sx + 42, Sy + 60}};
				Ui.Poly(Triangle, Ink(0xe9fff4));
			}
			Ui.Text(Sx + (bTuning ? 40 : 78), Sy + 60, bTuning ? TEXT("TRACKING") : TEXT("PLAY"), Osd.Haloed(0.8f));
			Ui.Text(Sx + Sw - 40, Sy + 60, FString::Printf(TEXT("%02d:%02d"), int32(Time) / 60, int32(Time) % 60), Osd.Right().Haloed(0.8f));
			if (bTuning)
			{
				// Three quarters of every tape's life was spent on this bar.
				const float Mx = Sx + Sw / 2, My = Sy + Sh - 62;
				Ui.Box(Mx - 220, My - 2, 440, 4, Ink(0xe9fff4, 0.7f));
				Ui.Box(Mx - 2, My - 16, 4, 32, Ink(0xe9fff4));
				Ui.Round(Mx + FMath::Clamp(Offset, -6.f, 6.f) * 34 - 9, My - 14, 18, 28, 3, UiInk::Gold);
				Ui.Item(TEXT("back"), Mx - 300, My - 40, 280, 80);
				Ui.Item(TEXT("on"), Mx + 20, My - 40, 280, 80);
			}
			// The label on the cassette and what is said on it.
			const float Ly = Sy + Sh + (bWall ? 34 : 88);
			Ui.Fit(Ui.W / 2, Ly + 28, Sw, FString::Printf(TEXT("%d. %s"), Tape, *UiJson::Str(Print, TEXT("label"))), Head(38, UiInk::Gold).Centre());
			if (!bTuning)
			{
				const FUiText Said = FUiText(EUiFace::Body, 27).Spaced(1.25f).Centre(), Under = FUiText(EUiFace::Body, 21, Fade(UiInk::Cream, 0.72f)).Spaced(1.25f).Centre();
				const float Long = FMath::Min(1300.f, Ui.W - 160);
				Ui.Text(Ui.W / 2, Ly + 62, UiJson::Str(Print, TEXT("voice")), Caps(17, UiInk::Cream).Centre());
				const float Used = Ui.Block((Ui.W - Long) / 2, Ly + 76, Long, UiJson::Str(Print, TEXT("transcript")), Said);
				if (bEnglish) Ui.Block((Ui.W - Long) / 2, Ly + 84 + Used, Long, UiJson::Str(Print, TEXT("transcriptEnglish")), Under);
			}
			Ui.PopFade();
			TArray<FHint> Row;
			if (bTuning) Row.Add({TEXT("=← →|D-pad"), TEXT("Bring the picture in")});
			Row.Add(BackOut(TEXT("Eject")));
			Hints(Ui, Ui.W - 44, Ui.H - 34, Row, FUiText(EUiFace::Body, 19).Haloed(0.5f), EUiAlign::Right);
		}
	};
}

TSharedPtr<FUiScreen> UiConsoles::MakeGame(FName Name, const FString& Model)
{
	if (Name == TEXT("rhythm")) return MakeShared<FRhythm>(Name, Model);
	if (Name == TEXT("typewriter")) return MakeShared<FTypewriter>(Name, Model);
	if (Name == TEXT("switchboard")) return MakeShared<FSwitchboard>(Name, Model);
	if (Name == TEXT("chess")) return MakeShared<FChess>(Name, Model);
	if (Name == TEXT("cinema")) return MakeShared<FCinema>(Name, Model);
	return nullptr;
}
