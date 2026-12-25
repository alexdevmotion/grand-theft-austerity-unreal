#include "UiConsoles.h"

#include "AusterityControls.h"
#include "AusterityState.h"
#include "UiPages.h"
#include "UiPanel.h"

using namespace UiPrint;

namespace
{
	/** Machines come with a sheet of paper: who is talking and what they want. */
	class FConsole : public FUiPanel
	{
	public:
		using FUiPanel::FUiPanel;

	protected:
		/** Centred on `Middle`. Returns its height. */
		float PaintCard(FUi& Ui, float X, float Middle, float Width, float Turn, const FString& Foot = FString(), const FString& FootEnglish = FString())
		{
			constexpr float Pad = 34;
			const float Inner = Width - 2 * Pad;
			const FUiText Lead = Typed(18.5f).Spaced(1.2f), Small = Copy(16, Fade(UiInk::Print, 0.68f));
			const float HeadTall = PaintHead(Ui, 0, 0, Inner, 56, false), SpeechTall = PaintSpeech(Ui, 0, 0, Inner, 21, false);
			const float MessageTall = PaintMessage(Ui, 0, 0, Inner, false);
			float FootTall = 0;
			if (!Foot.IsEmpty()) FootTall = 22 + Ui.Block(0, 0, Inner, Foot, Lead, false) + (bEnglish ? Ui.Block(0, 0, Inner, FootEnglish, Small, false) + 4 : 0);
			const float Height = 32 + HeadTall + 12 + SpeechTall + FootTall + (MessageTall ? MessageTall + 16 : 0) + 30;
			const float In = Drop(0.06f);
			Ui.Push(X + Width / 2 + Shake(), Middle + (1 - In) * 760, Turn + (1 - In) * -8);
			Ui.Push(-Width / 2, -Height / 2);
			Pile(Ui, 0, 0, Width, Height, 1, 9);
			Sheet(Ui, 0, 0, Width, Height, 21);
			Ui.Image(TEXT("tape"), Width / 2 - 62, -20, 124, 42, Ink(0xffffff, 0.8f));
			float Pen = 32;
			Pen += PaintHead(Ui, Pad, Pen, Inner, 56) + 12;
			Pen += PaintSpeech(Ui, Pad, Pen, Inner, 21);
			if (FootTall)
			{
				Rule(Ui, Pad, Pen + 9, Inner, Ink(0x182f36, 0.5f), 1.4f);
				const float Used = Ui.Block(Pad, Pen + 20, Inner, Foot, Lead);
				if (bEnglish) Ui.Block(Pad, Pen + 24 + Used, Inner, FootEnglish, Small);
				Pen += FootTall;
			}
			if (MessageTall) PaintMessage(Ui, Pad, Pen + 14, Inner);
			Ui.Pop();
			Ui.Pop();
			return Height;
		}

		/** White enamel with a blue edge, as on every door in the building. */
		static void Enamel(FUi& Ui, float X, float Y, const FString& Label, float Size, const FLinearColor& Edge = Ink(0x24466e))
		{
			const FUiText Style(EUiFace::Big, Size, Edge, 0.04f);
			const float Width = Ui.Measure(Label, Style) + Size * 1.1f, Height = Size * 1.5f;
			Ui.Shadow(X - Width / 2, Y - Height / 2 + 3, Width, Height, 10, 0.5f);
			Ui.Round(X - Width / 2, Y - Height / 2, Width, Height, 5, Edge);
			Ui.Round(X - Width / 2 + 3, Y - Height / 2 + 3, Width - 6, Height - 6, 3, Ink(0xf4f1e6));
			Ui.Text(X, Y + Size * 0.36f, Label, Style.Centre());
		}

		static void Screws(FUi& Ui, float X, float Y, float Width, float Height, float Inset = 22, float Size = 20)
		{
			const FVector2f At[] = {{X + Inset, Y + Inset}, {X + Width - Inset, Y + Inset}, {X + Width - Inset, Y + Height - Inset}, {X + Inset, Y + Height - Inset}};
			for (const FVector2f& Each : At) Ui.Sprite(TEXT("screw"), Each.X, Each.Y, Size, Size, UiMath::Hash(Each.X + Each.Y) * 180);
		}

		static void Lamp(FUi& Ui, float X, float Y, float Size, const FLinearColor& Color, float Power)
		{
			if (Power > 0.05f) Ui.Glow(X, Y, Size * 1.9f, Fade(Color, 0.6f * Power));
			const FLinearColor Off = Color * 0.22f;
			FLinearColor Lit = FMath::Lerp(Off, Color, Power);
			Lit.A = 1;
			Ui.Sprite(TEXT("lamp"), X, Y, Size, Size, 0, Lit);
		}

		float Dial() const
		{
			const UAusterityState* State = Stage->State();
			return State ? State->PanelDial : 0;
		}

		/** The knock, strike or verdict Story reported last. */
		struct FLast
		{
			int32 Seq = -1;
			int32 Side = 0;
			bool bOk = true;
			/** Seconds since it changed. */
			float Since = 100;
		} Last;

		/** True when something new just happened. */
		bool ReadLast()
		{
			const UiJson::FObject From = UiJson::Obj(Print, TEXT("last"));
			const int32 Seq = From ? int32(UiJson::Num(From, TEXT("seq"))) : 0;
			const bool bNew = Last.Seq >= 0 && Seq != Last.Seq;
			Last.Seq = Seq;
			if (!From) return false;
			Last.Side = UiJson::Num(From, TEXT("side"));
			Last.bOk = UiJson::Flag(From, TEXT("ok"), true);
			if (bNew) Last.Since = 0;
			return bNew;
		}

		virtual void Tick(float Seconds) override
		{
			FUiPanel::Tick(Seconds);
			Last.Since += Seconds;
		}
	};

	/** The stairwell of Scara B with its two heating risers. */
	class FPipes : public FConsole
	{
	public:
		using FConsole::FConsole;
		virtual bool AutoFocus() const override { return false; }

		virtual void Activate(FName Id) override
		{
			if (Id == TEXT("left")) Knock(0);
			else if (Id == TEXT("right")) Knock(1);
		}

		virtual bool Key(const FKey& Key, bool bRepeat) override
		{
			const bool bLeft = Key == EKeys::Left || Key == EKeys::A || Key == EKeys::One || Key == EKeys::Gamepad_LeftShoulder || Key == EKeys::Gamepad_DPad_Left;
			const bool bRight = Key == EKeys::Right || Key == EKeys::D || Key == EKeys::Two || Key == EKeys::Gamepad_RightShoulder || Key == EKeys::Gamepad_DPad_Right;
			if (!bLeft && !bRight) return FConsole::Key(Key, bRepeat);
			if (!bRepeat) Knock(bLeft ? 0 : 1);
			return true;
		}

	private:
		int32 Floor = 0;
		/** Where the last knock was made. The model may already be on the next floor. */
		int32 Rung = 0;

		void Knock(int32 Side)
		{
			if (Age > 0.25f) Send(TEXT("tap"), FString(), Side);
		}

		virtual float Dim() const override { return 0.86f; }

		virtual void Read() override
		{
			if (ReadLast()) Rung = Floor;
			Floor = UiJson::Num(Print, TEXT("floor"));
			if (Last.Since > 50) Rung = Floor;
		}

		virtual void Draw(FUi& Ui) override
		{
			const TArray<UiJson::FObject> Floors = UiJson::List(Print, TEXT("floors"));
			if (!Floors.Num()) return;
			const int32 Note = UiJson::Num(Print, TEXT("note"));
			constexpr float Card = 470, Wide = 920;
			const float Space = Ui.W - Card - Wide;
			const float X = Ui.W - Wide - FMath::Max(44.f, Space * 0.3f);
			const float Tall = FMath::Min(290.f, 900.f / Floors.Num());
			const float Top = (Ui.H - Tall * Floors.Num()) / 2 - 14;
			const float In = Stage->IsReduced() ? 1 : UiMath::EaseOut(Age / 0.5f);

			Ui.PushFade(In);
			Ui.Shadow(X, Top, Wide, Tall * Floors.Num(), 50, 0.8f);
			Ui.Box(X - 14, Top - 14, Wide + 28, Tall * Floors.Num() + 28, Ink(0x1b2424));
			const float Pipe[] = {X + 566, X + 700};
			for (int32 At = 0; At < Floors.Num(); ++At) Landing(Ui, X, Top + Tall * (Floors.Num() - 1 - At), Wide, Tall, At, Floors[At], Note);

			// The risers go through every floor, so they are painted last.
			for (int32 Side = 0; Side < 2; ++Side)
				for (int32 At = 0; At < Floors.Num(); ++At)
				{
					const float Y = Top + Tall * (Floors.Num() - 1 - At);
					Ui.WashAcross(Pipe[Side] + 14, Y, 46, Tall, Ink(0x000000, 0.42f), Ink(0x000000, 0));
					Riser(Ui, Pipe[Side], Y, Tall, At, Side);
				}
			for (int32 Side = 0; Side < 2; ++Side)
				for (int32 At = 0; At < Floors.Num(); ++At)
					Ui.Image(TEXT("flange"), Pipe[Side] - 36, Top + Tall * (At + 1) - 30, 72, 26);
			const TArray<UiJson::FObject> Names = UiJson::List(Print, TEXT("pipes"));
			for (int32 Side = 0; Side < 2; ++Side)
				if (Names.IsValidIndex(Side)) Enamel(Ui, Pipe[Side], Top + 24, Upper(UiJson::Str(Names[Side], TEXT("title"))), 21);

			// What to press, beside the pipe that will ring.
			const float Hand = Top + Tall * (Floors.Num() - 1 - Floor) + Tall * 0.56f;
			const bool bLeft = Ui.Item(TEXT("left"), Pipe[0] - 62, Top, 122, Tall * Floors.Num());
			const bool bRight = Ui.Item(TEXT("right"), Pipe[1] - 60, Top, 122, Tall * Floors.Num());
			const FUiText None(EUiFace::Body, 22);
			if (bLeft || bRight) Ui.Glow(Pipe[bRight], Hand, 90, Ink(0xffcb68, 0.35f));
			Hints(Ui, Pipe[0] - 40, Hand, {{TEXT("=←|LB"), FString()}}, None, EUiAlign::Right);
			Hints(Ui, Pipe[1] + 46, Hand, {{TEXT("=→|RB"), FString()}}, None);

			if (Last.Since < 2.4f) Sound(Ui, X, Top, Wide, Tall, Floors.Num(), Pipe);
			Ui.PopFade();

			PaintCard(Ui, FMath::Max(40.f, X - Card - FMath::Max(36.f, Space * 0.2f)), Ui.H * 0.47f, Card, -1.4f,
				UiJson::Str(Print, TEXT("consent")), UiJson::Str(Print, TEXT("consentEnglish")));
			Hints(Ui, X + Wide, Top + Tall * Floors.Num() + 40, {{TEXT("=← →|LB RB"), TEXT("Knock")}, BackOut(TEXT("Leave"))},
				FUiText(EUiFace::Body, 19).Haloed(0.5f), EUiAlign::Right);
		}

		void Landing(FUi& Ui, float X, float Y, float Wide, float Tall, int32 At, const UiJson::FObject& Model, int32 Note)
		{
			const FString Mood = UiJson::Str(Model, TEXT("state"));
			const bool bAsking = Mood == TEXT("asking"), bSigned = Mood == TEXT("signed");
			const uint32 Oil[] = {0x6f927f, 0x7d8a9c, 0xa88a63};
			const FLinearColor Low = Ink(Oil[At % 3]);
			Ui.WashDown(X, Y, Wide, Tall, Ink(0xd9d1ba), Ink(0xbfb69c));
			Ui.WashDown(X, Y + Tall * 0.46f, Wide, Tall * 0.54f, Low, Low * 0.82f);
			Ui.Box(X, Y + Tall * 0.46f - 3, Wide, 4, Low * 0.55f);
			Ui.Cover(TEXT("plaster"), X, Y, Wide, Tall, Ink(0xffffff, 0.2f), FVector2f(0.5f, UiMath::Hash(At)));
			Ui.Tile(TEXT("terrazzo"), X, Y + Tall - 20, Wide, 16, 0.5f);
			Ui.Box(X, Y + Tall - 4, Wide, 4, Ink(0x20292a));
			Ui.WashDown(X, Y, Wide, 26, Ink(0x000000, 0.4f), Ink(0x000000, 0));

			// A padded door. Behind it somebody has an opinion.
			const float DoorX = X + 46, DoorY = Y + Tall - 20 - 214;
			Ui.Box(DoorX - 9, DoorY - 9, 138, 223, Ink(0x4a3522));
			const uint32 Skin[] = {0x5b2a22, 0x2f3f33, 0x4a3a2a};
			Ui.WashDown(DoorX, DoorY, 120, 214, Ink(Skin[At % 3]), Ink(Skin[At % 3]) * 0.6f);
			for (int32 Row = 0; Row < 7; ++Row)
				for (int32 Column = 0; Column < 4; ++Column)
				{
					const float Px = DoorX + 15 + Column * 30, Py = DoorY + 14 + Row * 31;
					if (Column < 3 && Row < 6)
					{
						Ui.Line(Px, Py, Px + 30, Py + 31, 1.3f, Ink(0x000000, 0.3f));
						Ui.Line(Px + 30, Py, Px, Py + 31, 1.3f, Ink(0x000000, 0.3f));
					}
					Ui.Disc(Px, Py, 2.4f, Ink(0xc9a35a));
				}
			Ui.Disc(DoorX + 60, DoorY + 62, 7, Ink(0xc9a35a));
			Ui.Disc(DoorX + 60, DoorY + 62, 4.5f, bAsking ? Ink(0xffe39a) : Ink(0x14100c));
			if (bAsking) Ui.Glow(DoorX + 60, DoorY + 62, 34, Ink(0xffe39a, 0.55f));
			Ui.Disc(DoorX + 108, DoorY + 118, 6, Ink(0xd9c27c));
			Enamel(Ui, DoorX + 60, DoorY + 24, FString::FromInt(3 + At * 4), 17);

			// The floor, the code, the lift.
			Enamel(Ui, X + 296, Y + 38, Upper(UiJson::Str(Model, TEXT("label"))), 22);
			const TArray<double> Code = UiJson::Numbers(Model, TEXT("code"));
			const float Cell = 46, Gap = 8, Width = Code.Num() * (Cell + Gap) + 24;
			const float Tx = X + 296 - Width / 2, Ty = Y + 80;
			Ui.Push(Tx + Width / 2, Ty, At % 2 ? 1.6f : -1.2f);
			Sheet(Ui, -Width / 2, -4, Width, 104, 60 + At, 1, bAsking ? UiInk::White : Ink(0xd6cfbd));
			Ui.Image(TEXT("pushpin"), -13, -18, 26, 26);
			for (int32 Step = 0; Step < Code.Num(); ++Step)
			{
				const float Cx = -Width / 2 + 12 + Gap / 2 + Step * (Cell + Gap);
				const bool bDone = bSigned || (bAsking && Step < Note), bNext = bAsking && Step == Note;
				if (bNext) Ui.Round(Cx - 3, 13, Cell + 6, 78, 5, Ink(0xffd564, 0.55f + 0.3f * (Stage->IsReduced() ? 1 : FMath::Abs(FMath::Sin(Ui.Time * 3.4)))));
				for (int32 Side = 0; Side < 2; ++Side)
				{
					const float Px = Cx + 13 + Side * 20;
					Ui.Box(Px - 3.5f, 20, 7, 64, Ink(0x182f36, bDone ? 0.18f : 0.32f));
					if (int32(Code[Step]) != Side) continue;
					const FLinearColor Dot = Fade(UiInk::PrintRed, bDone ? 0.35f : bAsking ? 1.f : 0.6f);
					Ui.Disc(Px, 52, 10.5f, Dot);
					if (!bDone) Ui.Ring(Px, 52, 15, 2, Fade(Dot, 0.6f));
				}
				if (bDone)
				{
					const FVector2f Tick[] = {{Cx + 8, 54}, {Cx + 19, 68}, {Cx + 40, 34}};
					Ui.Stroke(Tick, 4, UiInk::Pencil);
				}
			}
			Ui.Pop();
			if (bSigned) Stamp(Ui, X + 300, Y + Tall - 66, TEXT("Semnat"), 36, -6, FMath::Min(Age, Rung == At && Floor != At ? Last.Since - 0.25f : 9.f), Ink(0x2c6b4c));
			else if (bAsking) Ui.Text(X + 296, Y + Tall - 58, TEXT("ASCULTĂ LA UȘĂ"), Caps(14, Ink(0xfff3cf)).Centre().Haloed(0.4f));

			const float Lift = X + 800;
			Ui.Box(Lift - 6, Y + Tall - 20 - 206, 100, 206, Ink(0x3d4a4b));
			Ui.WashAcross(Lift, Y + Tall - 20 - 200, 43, 200, Ink(0x93a09b), Ink(0x74827d));
			Ui.WashAcross(Lift + 45, Y + Tall - 20 - 200, 43, 200, Ink(0x8b9893), Ink(0x687671));
			Ui.Box(Lift + 14, Y + Tall - 190, 16, 74, Ink(0x1b2424));
			Ui.Box(Lift + 59, Y + Tall - 190, 16, 74, Ink(0x1b2424));
			Lamp(Ui, Lift + 44, Y + Tall - 252 + 8, 26, Ink(0xff4a30), !Last.bOk && Last.Since < 1.6f && Rung == At ? 1 : 0);
			if (Mood == TEXT("waiting")) Ui.Box(X, Y, Wide, Tall - 4, Ink(0x0a1214, 0.42f));
		}

		/** Hollow pipes sway, iron shines, painted steel hardly moves. */
		void Riser(FUi& Ui, float Middle, float Y, float Tall, int32 At, int32 Side)
		{
			static const FName Skins[] = {TEXT("pipe_iron"), TEXT("pipe_steel"), TEXT("pipe_long")};
			const float Half = At % 3 == 1 ? 27 : At % 3 == 2 ? 19 : 23;
			const bool bRings = Last.bOk && Last.Since < 1.7f && Side == Last.Side && Rung == At && !Stage->IsReduced();
			const FLinearColor Tint = Rung == At && Last.bOk && Side == Last.Side && Last.Since < 0.5f ? FMath::Lerp(UiInk::White, Ink(0xffe2a0), 1 - Last.Since / 0.5f) : Ink(0xe6e6e6);
			if (!bRings)
			{
				Ui.Image(Skins[At % 3], Middle - Half, Y, Half * 2, Tall, Tint);
				return;
			}
			constexpr int32 Slices = 24;
			const auto Sway = [&](float T)
			{
				if (At % 3 == 2) return FMath::Sin(T * PI * 3) * FMath::Sin(Last.Since * 15) * 9 * FMath::Exp(-Last.Since * 1.7f);
				if (At % 3 == 0) return FMath::Sin(T * PI * 8) * FMath::Sin(Last.Since * 62) * 3.2f * FMath::Exp(-Last.Since * 4);
				return FMath::Sin(T * PI) * FMath::Sin(Last.Since * 38) * 2.5f * FMath::Exp(-Last.Since * 13);
			};
			for (int32 Slice = 0; Slice < Slices; ++Slice)
			{
				const float A = float(Slice) / Slices, B = float(Slice + 1) / Slices, Sa = Sway(A), Sb = Sway(B);
				const FVector2f Corners[] = {{Middle - Half + Sa, Y + A * Tall}, {Middle + Half + Sa, Y + A * Tall}, {Middle + Half + Sb, Y + B * Tall}, {Middle - Half + Sb, Y + B * Tall}};
				Ui.Quad(Skins[At % 3], Corners, Tint, FBox2f(FVector2f(0, A), FVector2f(1, B)));
			}
		}

		/** The sound as a picture. Every floor has its own, so the code can be learnt with the speakers off. */
		void Sound(FUi& Ui, float X, float Top, float Wide, float Tall, int32 Count, const float (&Pipe)[2])
		{
			const float T = Last.Since;
			const float Y = Top + Tall * (Count - 1 - Rung) + Tall * 0.56f;
			const float At = Pipe[Last.Side & 1];
			const auto Word = [&](const FString& Text, float Wx, float Wy, float Size, float Turn, const FLinearColor& Color, float For)
			{
				if (T > For) return;
				const float In = Ui.bReducedMotion ? 1 : UiMath::Land(T / 0.16f);
				Ui.Push(Wx, Wy, Turn, FMath::Max(0.1f, In));
				Ui.PushFade(1 - UiMath::Ramp(T, For * 0.6f, For));
				Ui.Text(3, 4, Text, FUiText(EUiFace::Big, Size, Ink(0x10181a, 0.8f), 0.03f).Centre());
				Ui.Text(0, 0, Text, FUiText(EUiFace::Big, Size, Color, 0.03f).Centre().Haloed(0.5f));
				Ui.PopFade();
				Ui.Pop();
			};
			if (!Last.bOk)
			{
				// Somebody has called the lift.
				const float Lx = X + 844, Ly = Top + Tall * (Count - 1 - Rung) + Tall - 244;
				for (int32 Ring = 0; Ring < 3; ++Ring)
				{
					const float Phase = FMath::Frac(T * 2.2f + Ring / 3.f);
					Ui.Ring(Lx, Ly, 18 + Phase * 60, 4, Ink(0xff4a30, (1 - Phase) * (1 - UiMath::Ramp(T, 0.9f, 1.5f))));
				}
				Word(TEXT("DRRRING!"), X + 756, Ly + 104, 66, -9, Ink(0xff7a5c), 1.9f);
				return;
			}
			const float Climb = Y - T * 1150;
			switch (Rung % 3)
			{
			case 0:
				// Cast iron: thin, quick, bright, and it carries to the roof.
				for (int32 Ring = 0; Ring < 5; ++Ring)
				{
					const float Out = T * 1.5f - Ring * 0.11f;
					if (Out > 0 && Out < 1) Ui.Ring(At, Y, 24 + Out * 118, 3, Ink(0xffe39a, 1 - Out));
				}
				for (int32 Ray = 0; Ray < 10 && T < 0.3f; ++Ray)
				{
					const float Angle = Ray * 2 * PI / 10, From = 34 + T * 150, To = From + 26 * (1 - T / 0.3f);
					Ui.Line(At + FMath::Cos(Angle) * From, Y + FMath::Sin(Angle) * From, At + FMath::Cos(Angle) * To, Y + FMath::Sin(Angle) * To, 3.4f, Ink(0xfff3cf));
				}
				Word(Last.Side ? TEXT("TING!") : TEXT("TANG!"), At + (Last.Side ? 92 : -100), Y - 74, 58, Last.Side ? 7 : -7, Ink(0xffe39a), 1.5f);
				break;
			case 1:
				// Under six coats of paint: one short thump.
				for (int32 Ring = 0; Ring < 2; ++Ring)
				{
					const float Out = T * 3.4f - Ring * 0.28f;
					if (Out > 0 && Out < 1) Ui.Ring(At, Y, 30 + Out * 34, 15 * (1 - Out) + 2, Ink(0xbfe6da, (1 - Out) * 0.9f));
				}
				Word(Last.Side ? TEXT("TAC") : TEXT("TOC"), At + (Last.Side ? 78 : -84), Y - 62, 52, 0, Ink(0xcdeee4), 0.95f);
				break;
			default:
				// The long one hums: slow waves with the whole riser swaying.
				for (int32 Ring = 0; Ring < 3; ++Ring)
				{
					const float Out = T * 0.62f - Ring * 0.2f;
					if (Out <= 0 || Out >= 1) continue;
					TArray<FVector2f> Wave;
					for (int32 Step = 0; Step <= 40; ++Step)
					{
						const float A = Step * 2 * PI / 40;
						Wave.Add({At + FMath::Cos(A) * (30 + Out * 96), Y + FMath::Sin(A) * (54 + Out * 150)});
					}
					Ui.Stroke(Wave, 6, Ink(0x9fc4ff, (1 - Out) * 0.75f), true);
				}
				Word(Last.Side ? TEXT("DIIING…") : TEXT("DUUUM…"), At + (Last.Side ? 96 : -124), Y - 66, 58, Last.Side ? 4 : -4, Ink(0xb8d3ff), 2.3f);
			}
			if (T < 0.9f && Rung % 3 != 1)
				for (int32 Up = 0; Up < 4; ++Up)
				{
					const float Band = Climb + Up * 34;
					if (Band > Top && Band < Y) Ui.Glow(At, Band, 44 - Up * 6, Ink(Rung % 3 ? 0x9fc4ff : 0xffe39a, 0.7f - Up * 0.15f));
				}
		}
	};

	/** Nicu's monitor at the TV tower. */
	class FTuner : public FConsole
	{
	public:
		using FConsole::FConsole;
		virtual bool AutoFocus() const override { return false; }
		virtual void Activate(FName Id) override { Lock(); }

		virtual bool Key(const FKey& Key, bool bRepeat) override
		{
			if (Key == EKeys::E || Key == EKeys::SpaceBar || Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom)
			{
				if (!bRepeat) Lock();
				return true;
			}
			return FConsole::Key(Key, bRepeat);
		}

	private:
		int32 Held = 0;
		float SinceLock = 100;

		void Lock()
		{
			if (Age > 0.25f) Send(TEXT("lock"));
		}
		virtual float Dim() const override { return 0.86f; }
		virtual void Read() override
		{
			int32 Now = 0;
			for (const UiJson::FObject& Each : UiJson::List(Print, TEXT("channels"))) Now += UiJson::Flag(Each, TEXT("locked"));
			if (Now > Held && Rev > 1) SinceLock = 0;
			Held = Now;
		}
		virtual void Tick(float Seconds) override
		{
			FConsole::Tick(Seconds);
			SinceLock += Seconds;
		}

		static FName Picture(const FString& Name, double Time)
		{
			if (Name == TEXT("changing")) return TEXT("feed_changing");
			const int32 Frame = int32(Time * 6) % 8;
			return FName(*FString::Printf(TEXT("feed_%s_%d"), *Name, Frame));
		}

		/** Snow, a rolling picture and the curve of the glass. `Clear` is 0 to 1. */
		void Tube(FUi& Ui, float X, float Y, float Width, float Height, const FString& Name, float Clear, float Bend)
		{
			const bool bCalm = Stage->IsReduced();
			Ui.PushClip(X, Y, Width, Height);
			Ui.Box(X, Y, Width, Height, Ink(0x0b1112));
			const FName Feed = Picture(Name, bCalm ? 0 : Ui.Time);
			if (Clear > 0.02f)
			{
				// Out of tune the picture tears into bands and rolls.
				const float Off = 1 - Clear;
				const float Roll = bCalm ? 0 : FMath::Frac(Ui.Time * 0.7f) * Height * UiMath::Ramp(Off, 0.45f, 1) * (Bend < 0 ? -1 : 1);
				const int32 Bands = Off < 0.02f ? 1 : 24;
				for (int32 Copy = -1; Copy <= 1; ++Copy)
				{
					if (Copy && FMath::Abs(Roll) < 0.5f) continue;
					for (int32 Band = 0; Band < Bands; ++Band)
					{
						const float A = float(Band) / Bands, B = float(Band + 1) / Bands;
						const float Slip = Off < 0.02f ? 0 : (UiMath::Hash(Band * 7.1f + (bCalm ? 0 : FMath::FloorToFloat(Ui.Time * 14))) - 0.5f) * Off * Off * 130;
						Ui.Image(Feed, X + Slip, Y + A * Height + Roll + Copy * Height, Width, (B - A) * Height + 0.6f, FMath::Lerp(Ink(0x93a0a0), UiInk::White, Clear), FBox2f(FVector2f(0, A), FVector2f(1, B)));
					}
				}
			}
			const float Snow = 1 - Clear;
			if (Snow > 0.02f)
			{
				const float Beat = FMath::FloorToFloat(Ui.Time * (bCalm ? 3 : 24));
				Ui.Push(X - UiMath::Hash(Beat) * 256, Y - UiMath::Hash(Beat + 9) * 256);
				Ui.Tile(TEXT("snow"), 0, 0, Width + 256, Height + 256, 1, Ink(0xdfe8e6, FMath::Pow(Snow, 0.7f) * 0.92f));
				Ui.Pop();
				if (!bCalm)
				{
					const float Bar = FMath::Frac(Ui.Time * 0.31f) * (Height + 160) - 160;
					Ui.WashDown(X, Y + Bar, Width, 80, Ink(0xffffff, 0), Ink(0xffffff, 0.12f * Snow));
				}
			}
			Ui.PopClip();
			Ui.Image(TEXT("crt"), X - 2, Y - 2, Width + 4, Height + 4);
		}

		virtual void Draw(FUi& Ui) override
		{
			const TArray<UiJson::FObject> Channels = UiJson::List(Print, TEXT("channels"));
			const int32 Channel = UiJson::Num(Print, TEXT("channel"));
			if (!Channels.Num()) return;
			const UiJson::FObject Now = Channels[FMath::Clamp(Channel, 0, Channels.Num() - 1)];
			const float Needle = FMath::Clamp(Dial(), 0.f, 1.f);
			const float Band = UiJson::Num(Now, TEXT("band"), 0.5), Half = UiJson::Num(Print, TEXT("halfWidth"), 0.085);
			const float Off = FMath::Abs(Needle - Band);
			const bool bIn = Off <= Half;
			const float Clear = 1 - UiMath::EaseInOut(UiMath::Ramp(Off, Half * 0.75f, Half * 3.2f));

			constexpr float Card = 440, Wide = 1080, High = 806;
			const float Space = Ui.W - Card - Wide;
			const float X = Ui.W - Wide - FMath::Max(36.f, Space * 0.32f), Y = (Ui.H - High) / 2 - 18;
			Ui.PushFade(Entered(0.35f));

			// Veneer outside, Bakelite in front.
			Ui.Shadow(X, Y, Wide, High, 60, 0.85f);
			Ui.Round(X, Y, Wide, High, 26, Ink(0x2a160c));
			Ui.PushClip(X + 6, Y + 6, Wide - 12, High - 12);
			Ui.Cover(TEXT("wood"), X + 6, Y + 6, Wide - 12, High - 12);
			Ui.PopClip();
			Ui.Round(X + 26, Y + 26, Wide - 52, High - 52, 20, Ink(0x1c0b08));
			Ui.PushClip(X + 30, Y + 30, Wide - 60, High - 60);
			Ui.Cover(TEXT("bakelite"), X + 30, Y + 30, Wide - 60, High - 60);
			Ui.WashDown(X + 30, Y + 30, Wide - 60, 90, Ink(0xffffff, 0.13f), Ink(0xffffff, 0));
			Ui.PopClip();
			Screws(Ui, X + 26, Y + 26, Wide - 52, High - 52, 24, 18);

			// The tube.
			const float Sx = X + 66, Sy = Y + 66, Sw = 720, Sh = 405;
			Ui.Round(Sx - 18, Sy - 18, Sw + 36, Sh + 36, 34, Ink(0x0c0706));
			Ui.Round(Sx - 12, Sy - 12, Sw + 24, Sh + 24, 28, Ink(0x2b2622));
			const bool bShowLocked = SinceLock < 0.9f && Channel > 0;
			const FString Feed = UiJson::Str(bShowLocked ? Channels[Channel - 1] : Now, TEXT("picture"));
			Tube(Ui, Sx, Sy, Sw, Sh, Feed, bShowLocked ? 1 : Clear, Needle - Band);
			const FUiText Screen = FUiText(EUiFace::Heavy, 21, Ink(0xe9fff4), 0.08f).Haloed(0.7f);
			Ui.Text(Sx + 28, Sy + 44, UiJson::Str(Now, TEXT("caption")), Screen);
			if (bIn && !bShowLocked) Ui.Text(Sx + Sw - 28, Sy + 44, TEXT("SEMNAL"), Screen.In(Ink(0x9dffb0)).Right());
			Ui.Fit(Sx + 28, Sy + Sh - 26, Sw - 56, Upper(UiJson::Str(Now, TEXT("name"))), FUiText(EUiFace::Big, 34, UiInk::Cream).Haloed(0.7f));
			if (bShowLocked) Stamp(Ui, Sx + Sw / 2, Sy + Sh / 2, TEXT("Prins"), 78, -8, SinceLock, Ink(0x9dffb0), false);

			// The three feeds.
			for (int32 At = 0; At < Channels.Num(); ++At)
			{
				const float Mx = Sx + Sw + 48, My = Sy - 6 + At * 140, Mw = 200, Mh = 112;
				const bool bHeld = UiJson::Flag(Channels[At], TEXT("locked"));
				Ui.Round(Mx - 7, My - 7, Mw + 14, Mh + 14, 12, Ink(0x0c0706));
				Tube(Ui, Mx, My, Mw, Mh, UiJson::Str(Channels[At], TEXT("picture")), bHeld ? 1 : 0, 0);
				if (!bHeld) Ui.Box(Mx, My, Mw, Mh, Ink(0x0b1112, At == Channel ? 0.35f : 0.7f));
				Ui.Text(Mx + 12, My + 22, UiJson::Str(Channels[At], TEXT("caption")), FUiText(EUiFace::Heavy, 13, Ink(0xe9fff4), 0.06f).Haloed(0.7f));
				Lamp(Ui, Mx + Mw - 16, My + Mh - 16, 24, bHeld ? Ink(0x6dff7e) : Ink(0xffb53d), bHeld ? 1 : At == Channel ? 0.8f : 0);
				if (At == Channel) Ui.RoundFrame(Mx - 7, My - 7, Mw + 14, Mh + 14, 12, 3, UiInk::Gold);
			}

			// The scale, lit from behind.
			const float Lx = X + 66, Ly = Y + 534, Lw = 720, Lh = 150;
			const bool bOver = Ui.Item(TEXT("lock"), Lx - 10, Ly - 10, Lw + 20, Lh + 20);
			Ui.Round(Lx - 10, Ly - 10, Lw + 20, Lh + 20, 14, Ink(0x0c0706));
			Ui.PushClip(Lx, Ly, Lw, Lh);
			Ui.WashDown(Lx, Ly, Lw, Lh, Ink(0xf3e2ae), Ink(0xdcbf78));
			Ui.Glow(Lx + Lw / 2, Ly + Lh, 420, Ink(0xfff6d8, 0.7f));
			const float From = Lx + 40, Span = Lw - 80;
			Ui.Box(From + (Band - Half) * Span, Ly + 40, 2 * Half * Span, 58, bIn ? Ink(0x4fae62) : Ink(0x4fae62, 0.62f));
			Ui.Frame(From + (Band - Half) * Span, Ly + 40, 2 * Half * Span, 58, 2, Ink(0x1f5a30));
			Ui.Box(From, Ly + 98, Span, 2.4f, Ink(0x3a2412));
			for (int32 Tick = 0; Tick <= 60; ++Tick)
			{
				const bool bLong = Tick % 10 == 0;
				const float Tx = From + Span * Tick / 60;
				Ui.Box(Tx - 0.8f, Ly + 98 - (bLong ? 24 : Tick % 5 ? 9 : 15), 1.8f, bLong ? 24 : Tick % 5 ? 9 : 15, Ink(0x3a2412));
				if (bLong) Ui.Text(Tx, Ly + 126, FString::FromInt(48 + Tick / 10 * 2), Typed(17, Ink(0x3a2412)).Centre());
			}
			Ui.Text(Lx + 16, Ly + 26, TEXT("MHz"), Typed(15, Ink(0x3a2412)));
			Ui.Text(Lx + Lw - 16, Ly + 26, TEXT("ELECTRONICA  •  SPORT"), Caps(12, Ink(0x3a2412)).Right());
			Ui.Box(From + Needle * Span + 2, Ly + 6, 4, Lh - 12, Ink(0x000000, 0.25f));
			Ui.Box(From + Needle * Span - 2.2f, Ly + 4, 4.4f, Lh - 8, Ink(0xd6311d));
			Ui.PopClip();
			Ui.WashDown(Lx, Ly, Lw, 30, Ink(0xffffff, 0.35f), Ink(0xffffff, 0.02f));
			if (bOver) Ui.RoundFrame(Lx - 10, Ly - 10, Lw + 20, Lh + 20, 14, 3, UiInk::Gold);

			Ui.Sprite(TEXT("knob"), X + Wide - 164, Y + 606, 190, 190, -140 + Needle * 280);
			for (int32 Slot = 0; Slot < 9; ++Slot) Ui.Round(X + 84 + Slot * 24, Y + 716, 10, 34, 5, Ink(0x0c0706, 0.85f));
			Ui.Text(X + 66 + Lw, Y + 742, TEXT("CANAL 0  /  RELEU 3"), Caps(14, Ink(0xe8cf9a)).Right());
			Ui.PopFade();

			PaintCard(Ui, FMath::Max(28.f, X - Card - FMath::Max(24.f, Space * 0.2f)), Ui.H * 0.47f, Card, -1.6f);
			Hints(Ui, X + Wide, Y + High + 38, {{TEXT("=E|A"), TEXT("Lock the signal while the needle is in the green")}, BackOut(TEXT("Leave"))},
				FUiText(EUiFace::Body, 19).Haloed(0.5f), EUiAlign::Right);
		}
	};

	/** Two wheels, one tank of warm water. */
	class FValves : public FConsole
	{
	public:
		using FConsole::FConsole;

	private:
		/** The gauges swing towards what the player is looking at. */
		float Heat[2] = {8, 8};
		float Turn[2] = {0, 0};
		virtual float Dim() const override { return 0.88f; }

		virtual void Tick(float Seconds) override
		{
			FConsole::Tick(Seconds);
			const TArray<UiJson::FObject> Circuits = UiJson::List(Print, TEXT("circuits"));
			for (int32 At = 0; At < FMath::Min(2, Circuits.Num()); ++At)
			{
				const FChoice* Choice = Find(UiJson::Str(Circuits[At], TEXT("id")));
				const bool bOn = Choice && Focus == Choice->Item;
				const float To = bOn ? UiJson::Num(Circuits[At], TEXT("celsius")) : 8;
				Heat[At] = Stage->IsReduced() ? To : FMath::FInterpTo(Heat[At], To, Seconds, 4);
				Turn[At] = Stage->IsReduced() ? 0 : FMath::FInterpTo(Turn[At], bOn ? 34 : 0, Seconds, 5);
			}
		}

		const FChoice* Find(const FString& Id) const { return Choices.FindByPredicate([&](const FChoice& Each) { return Each.Id == Id; }); }

		virtual void Draw(FUi& Ui) override
		{
			const TArray<UiJson::FObject> Circuits = UiJson::List(Print, TEXT("circuits"));
			constexpr float Card = 460, Wide = 1060, High = 890;
			const float Space = Ui.W - Card - Wide;
			const float X = Ui.W - Wide - FMath::Max(36.f, Space * 0.32f), Y = (Ui.H - High) / 2 - 20;
			Ui.PushFade(Entered(0.35f));
			Ui.Shadow(X, Y, Wide, High, 60, 0.85f);
			Ui.Round(X, Y, Wide, High, 18, Ink(0x18211f));
			Ui.Round(X + 5, Y + 5, Wide - 10, High - 10, 14, Ink(0x60776a));
			Ui.PushClip(X + 8, Y + 8, Wide - 16, High - 16);
			Ui.Tile(TEXT("hammered"), X + 8, Y + 8, Wide - 16, High - 16, 0.6f, Ink(0x7f9a8a));
			Ui.WashDown(X + 8, Y + 8, Wide - 16, High - 16, Ink(0xffffff, 0.1f), Ink(0x000000, 0.32f));
			Ui.PopClip();
			Screws(Ui, X, Y, Wide, High, 28, 24);

			// The pool, and one pipe that has to be shared.
			const UiJson::FObject Source = UiJson::Obj(Print, TEXT("source"));
			const float Middle = X + Wide / 2, Main = Y + 128;
			const float Column[] = {X + Wide * 0.25f, X + Wide * 0.75f};
			const FLinearColor Cold = Ink(0x8fb0bd);
			Ui.Box(Column[0] - 26, Main + 14, Column[1] - Column[0] + 52, 44, Ink(0x000000, 0.28f));
			for (int32 Slice = 0; Slice < 8; ++Slice)
			{
				const float A = Column[0] + (Column[1] - Column[0]) * Slice / 8, B = Column[0] + (Column[1] - Column[0]) * (Slice + 1) / 8;
				const FVector2f Lying[] = {{A, Main + 26}, {A, Main - 26}, {B, Main - 26}, {B, Main + 26}};
				Ui.Quad(TEXT("pipe_steel"), Lying, Ink(0xd8d8d8), FBox2f(FVector2f(0, 0), FVector2f(1, 0.7f)));
			}
			Enamel(Ui, Middle, Y + 56, Upper(UiJson::Str(Source, TEXT("label"))), 27);
			Lamp(Ui, Middle + 116, Y + 56, 30, Ink(0xff4a30), 0.9f);
			Ui.Text(Middle + 142, Y + 62, Upper(UiJson::Str(Source, TEXT("state"))), Caps(16, UiInk::Cream).Haloed(0.4f));
			Ui.Text(Middle, Y + High - 30, Upper(UiJson::Str(Print, TEXT("prompt"))), Caps(17, UiInk::Cream).Centre().Haloed(0.4f));

			for (int32 At = 0; At < FMath::Min(2, Circuits.Num()); ++At)
			{
				const float Cx = Column[At];
				const FString Id = UiJson::Str(Circuits[At], TEXT("id"));
				const FChoice* Choice = Find(Id);
				const bool bOn = Choice && Ui.Item(Choice->Item, Cx - 236, Y + 160, 472, High - 220, Choice->bEnabled);
				const float Celsius = UiJson::Num(Circuits[At], TEXT("celsius"));
				const FLinearColor Warm = Celsius > 50 ? Ink(0xff7a4d) : Ink(0xffc45e);
				const float Hot = UiMath::Ramp(Heat[At], 10, Celsius);
				if (bOn) Ui.Round(Cx - 236, Y + 176, 472, High - 236, 14, Ink(0x101a18, 0.36f));

				Ui.WashAcross(Cx + 16, Main, 50, 520, Ink(0x000000, 0.4f), Ink(0x000000, 0));
				Ui.Image(TEXT("pipe_steel"), Cx - 26, Main - 20, 52, 300, FMath::Lerp(Ink(0xd8d8d8), Warm, Hot * 0.5f));
				Ui.Image(TEXT("pipe_steel"), Cx - 26, Main + 280, 52, 290, FMath::Lerp(Ink(0xd8d8d8), Warm, Hot * 0.5f));
				Ui.Image(TEXT("flange"), Cx - 42, Main + 18, 84, 34);

				// How hot it will be.
				const float Gy = Y + 292;
				Ui.Sprite(TEXT("gauge"), Cx, Gy, 226, 226);
				const auto Angle = [](float Degrees) { return -135 + 270 * FMath::Clamp(Degrees / 90, 0.f, 1.f); };
				Ui.Arc(Cx - 5, Gy - 5, 62, Angle(Celsius - 5), Angle(Celsius + 5), 9, Fade(Warm, 0.9f));
				for (int32 Mark = 0; Mark <= 90; Mark += 30)
				{
					const float Rad = FMath::DegreesToRadians(Angle(Mark) - 90);
					Ui.Text(Cx - 5 + FMath::Cos(Rad) * 48, Gy + 1 + FMath::Sin(Rad) * 48, FString::FromInt(Mark), Typed(14).Centre());
				}
				Ui.Text(Cx - 5, Gy + 50, FString::Printf(TEXT("%d °C"), FMath::RoundToInt(Heat[At])), Head(25).Centre());
				Ui.Push(Cx - 5, Gy - 5, Angle(Heat[At]));
				const FVector2f Hand[] = {{-4, 14}, {-1.4f, -70}, {1.4f, -70}, {4, 14}};
				Ui.Poly(Hand, Ink(0xb3231a));
				Ui.Disc(0, 0, 8, Ink(0x20292a));
				Ui.Pop();
				Ui.Sprite(TEXT("glass"), Cx - 4, Gy - 4, 200, 200, 0, Ink(0xffffff, 0.55f));

				// The wheel itself.
				const float Wy = Y + 548;
				if (bOn) Ui.Glow(Cx, Wy, 230, Fade(Warm, 0.4f));
				Ui.Sprite(TEXT("wheel"), Cx, Wy, 300, 300, Turn[At] * (At ? 1 : -1), Ink(At ? 0xd94a35 : 0x3f8fc0));
				Enamel(Ui, Cx, Y + 424, Upper(UiJson::Str(Circuits[At], TEXT("label"))), 23);

				if (!Choice) continue;
				const float Py = Y + 700, Pw = 440, Px = Cx - Pw / 2;
				Ui.Shadow(Px, Py + 3, Pw, 122, 14, 0.5f);
				Ui.Box(Px, Py, Pw, 122, bOn ? UiInk::Cream : Ink(0x14201e));
				Ui.Frame(Px, Py, Pw, 122, bOn ? 4 : 2, bOn ? Warm : Ink(0xf7f1e2, 0.4f));
				const FLinearColor Front = bOn ? UiInk::Print : UiInk::Cream;
				Ui.RoundFrame(Px + 16, Py + 18, 32, 32, 3, 1.8f, Front);
				Ui.Text(Px + 32, Py + 41.5f, FString::FromInt(Choices.IndexOfByPredicate([&](const FChoice& Each) { return Each.Id == Id; }) + 1), FUiText(EUiFace::Heavy, 20, Front).Centre());
				Ui.Fit(Px + 62, Py + 46, Pw - 80, Choice->Title, Head(33, Front));
				const FString Sub = bEnglish && !Choice->TitleEnglish.IsEmpty() ? Choice->TitleEnglish + TEXT(". ") + Choice->Detail : Choice->Detail;
				Ui.Block(Px + 62, Py + 58, Pw - 80, Sub, Copy(17, Fade(Front, 0.85f)));
			}
			Ui.PopFade();
			PaintCard(Ui, FMath::Max(28.f, X - Card - FMath::Max(24.f, Space * 0.2f)), Ui.H * 0.47f, Card, -1.4f);
			Hints(Ui, X + Wide, Y + High + 34, {{TEXT("=← →|← →"), TEXT("Choose a wheel")}, Accept(TEXT("Open it")), BackOut(TEXT("Step back"))},
				FUiText(EUiFace::Body, 19).Haloed(0.5f), EUiAlign::Right);
		}
	};

	/** The mimic board of the heating network. It has not been wrong since 1974, only ignored. */
	class FDispatch : public FConsole
	{
	public:
		using FConsole::FConsole;

	private:
		virtual float Dim() const override { return 0.9f; }

		virtual void Draw(FUi& Ui) override
		{
			const float Wide = FMath::Min(Ui.W - 90, 1720.f), High = 940;
			const float X = (Ui.W - Wide) / 2, Y = (Ui.H - High) / 2 - 18;
			Ui.PushFade(Entered(0.3f));
			Ui.Shadow(X, Y, Wide, High, 60, 0.85f);
			Ui.Round(X, Y, Wide, High, 14, Ink(0x141b1c));
			Ui.Round(X + 5, Y + 5, Wide - 10, High - 10, 10, Ink(0x4d5a58));
			Ui.PushClip(X + 8, Y + 8, Wide - 16, High - 16);
			Ui.Tile(TEXT("hammered"), X + 8, Y + 8, Wide - 16, High - 16, 0.6f, Ink(0x6b7b78));
			Ui.PopClip();
			Screws(Ui, X, Y, Wide, High, 24, 22);
			Ui.Text(X + 60, Y + 48, Upper(Issuer), Caps(15, Ink(0xffd48a)));
			Ui.Fit(X + 60, Y + 100, Wide * 0.6f, Upper(Title), Head(52, UiInk::Cream));
			if (bEnglish) Ui.Text(X + 62, Y + 128, TitleEnglish, Copy(18, Ink(0xf7f1e2, 0.75f)));

			// Glass over painted squares.
			const float LogWide = 430;
			const float Bx = X + 50, By = Y + 150, Bw = Wide - 100 - LogWide - 30, Bh = High - 200;
			Ui.Box(Bx - 6, By - 6, Bw + 12, Bh + 12, Ink(0x0b1112));
			Ui.WashDown(Bx, By, Bw, Bh, Ink(0x14312d), Ink(0x0f2422));
			for (float At = 0; At < Bw; At += 44) Ui.Box(Bx + At, By, 1, Bh, Ink(0x7fd8c0, 0.09f));
			for (float At = 0; At < Bh; At += 44) Ui.Box(Bx, By + At, Bw, 1, Ink(0x7fd8c0, 0.09f));

			const TArray<UiJson::FObject> Nodes = UiJson::List(Print, TEXT("nodes"));
			const auto Place = [&](const UiJson::FObject& Node)
			{
				return FVector2f(Bx + 130 + UiJson::Num(Node, TEXT("x")) * (Bw - 260), By + 70 + UiJson::Num(Node, TEXT("y")) * (Bh - 160));
			};
			const auto Heat = [](float Warm) { return Warm < 0.5f ? FMath::Lerp(Ink(0x4f8fc4), Ink(0xe8b04a), Warm * 2) : FMath::Lerp(Ink(0xe8b04a), Ink(0xff5a36), Warm * 2 - 1); };
			for (const UiJson::FObject& Pipe : UiJson::List(Print, TEXT("pipes")))
			{
				const UiJson::FObject* From = Nodes.FindByPredicate([&](const UiJson::FObject& Each) { return UiJson::Str(Each, TEXT("id")) == UiJson::Str(Pipe, TEXT("from")); });
				const UiJson::FObject* To = Nodes.FindByPredicate([&](const UiJson::FObject& Each) { return UiJson::Str(Each, TEXT("id")) == UiJson::Str(Pipe, TEXT("to")); });
				if (!From || !To) continue;
				const FVector2f A = Place(*From), B = Place(*To);
				const float Bend = (A.X + B.X) / 2;
				const FVector2f Path[] = {A, {Bend, A.Y}, {Bend, B.Y}, B};
				const bool bOpen = UiJson::Flag(Pipe, TEXT("open"));
				const FLinearColor Tint = Heat(UiJson::Num(Pipe, TEXT("warm")));
				Ui.Stroke(Path, 17, Ink(0x061010));
				Ui.Stroke(Path, 11, bOpen ? Tint * 0.45f + FLinearColor(0, 0, 0, 0.55f) : Ink(0x35474a));
				if (bOpen) Ui.Dashes(Path, 5, 16, 14, Tint, Stage->IsReduced() ? 0 : float(-Ui.Time * 46));
				else
				{
					// A closed valve.
					const FVector2f V = FMath::Abs(B.Y - A.Y) > 60 ? FVector2f(Bend, (A.Y + B.Y) / 2) : (A + B) / 2;
					Ui.Disc(V.X, V.Y, 19, Ink(0x061010));
					Ui.Disc(V.X, V.Y, 15, Ink(0xd6311d));
					Ui.Box(V.X - 10, V.Y - 2.5f, 20, 5, UiInk::Cream);
				}
			}
			for (const UiJson::FObject& Node : Nodes)
			{
				const FVector2f P = Place(Node);
				const float Celsius = UiJson::Num(Node, TEXT("celsius"));
				const FLinearColor Tint = Heat(UiMath::Ramp(Celsius, 8, 70));
				const bool bOurs = UiJson::Str(Node, TEXT("id")).Contains(TEXT("scara-b"));
				const FString Remark = UiJson::Str(Node, TEXT("note")), Label = UiJson::Str(Node, TEXT("label"));
				const FUiText Name(EUiFace::Narrow, 20, UiInk::Cream);
				const float Width = FMath::Clamp(Ui.Measure(Label, Name) + 40, 178.f, 262.f);
				Ui.Shadow(P.X - Width / 2, P.Y - 46, Width, 92, 16, 0.6f);
				Ui.Round(P.X - Width / 2, P.Y - 46, Width, 92, 6, Ink(0x0a1516));
				Ui.RoundFrame(P.X - Width / 2, P.Y - 46, Width, 92, 6, bOurs ? 3.5f : 2, bOurs ? UiInk::Gold : Fade(Tint, 0.9f));
				Ui.Fit(P.X - Width / 2 + 16, P.Y - 18, Width - 32, Label, Name);
				const float Used = Ui.Text(P.X - Width / 2 + 16, P.Y + 30, FString::Printf(TEXT("%d"), FMath::RoundToInt(Celsius)), FUiText(EUiFace::Big, 44, Tint));
				Ui.Text(P.X - Width / 2 + 22 + Used, P.Y + 30, TEXT("°C"), FUiText(EUiFace::Big, 22, Tint));
				const float Flow = UiJson::Num(Node, TEXT("flow"));
				Lamp(Ui, P.X + Width / 2 - 24, P.Y + 20, 28, Flow > 0.05f ? Ink(0x6dff7e) : Ink(0xff4a30), Flow > 0.05f ? 0.45f + 0.55f * Flow : 1);
				if (!Remark.IsEmpty())
				{
					// Somebody in dispatch has a pen and a conscience.
					Ui.Push(P.X + Width / 2 - 20, P.Y + 62, -3);
					Sheet(Ui, -96, -20, 192, 42, Celsius, 1, Ink(0xf6e58f));
					Ui.Fit(-84, 10, 170, Remark, Hand(23, UiInk::Pencil));
					Ui.Pop();
				}
			}
			Ui.Cover(TEXT("crt"), Bx, By, Bw, Bh, Ink(0xffffff, 0.5f));

			// The log, on the printer's own paper.
			const float Lx = X + Wide - 50 - LogWide, Ly = Y + 60;
			const TArray<UiJson::FObject> Log = UiJson::List(Print, TEXT("log"));
			const FUiText Line = Typed(18.5f).Spaced(1.22f), Small = Copy(16, Fade(UiInk::Print, 0.68f));
			Sheet(Ui, Lx, Ly, LogWide, High - 110, 5, 1, Ink(0xf1efdf));
			Ui.Box(Lx - 12, Ly - 10, LogWide + 24, 22, Ink(0x1d2324));
			Ui.Text(Lx + 28, Ly + 48, TEXT("JURNAL DE TURĂ"), Caps(15));
			Rule(Ui, Lx + 28, Ly + 62, LogWide - 56, UiInk::PrintRed, 1.8f);
			float Pen = Ly + 80;
			for (const UiJson::FObject& Each : Log)
			{
				const FString Words = UiJson::Str(Each, TEXT("text")), Meaning = UiJson::Str(Each, TEXT("english"));
				const float Tall = Ui.Block(0, 0, LogWide - 130, Words, Line, false) + (bEnglish ? Ui.Block(0, 0, LogWide - 130, Meaning, Small, false) : 0) + 20;
				if (Pen + Tall > Ly + High - 130) break;
				Ui.Text(Lx + 28, Pen + 18, UiJson::Str(Each, TEXT("time")), Typed(18.5f, UiInk::PrintRed));
				const float Used = Ui.Block(Lx + 100, Pen, LogWide - 130, Words, Line);
				if (bEnglish) Ui.Block(Lx + 100, Pen + Used, LogWide - 130, Meaning, Small);
				Pen += Tall;
			}
			if (!Text.IsEmpty()) PaintSpeech(Ui, Lx + 28, Pen + 14, LogWide - 56, 20);
			Ui.PopFade();
			Hints(Ui, X + Wide, Y + High + 32, {BackOut()}, FUiText(EUiFace::Body, 19).Haloed(0.5f), EUiAlign::Right);
		}
	};

	/** A shift at 23 August: inspection, then the press. */
	class FShift : public FConsole
	{
	public:
		using FConsole::FConsole;
		virtual bool AutoFocus() const override { return false; }
		virtual void Activate(FName Id) override
		{
			if (Age > 0.25f) Send(Id.ToString());
		}
		virtual bool Key(const FKey& Key, bool bRepeat) override
		{
			const TCHAR* Act = nullptr;
			if (bPress && (Key == EKeys::SpaceBar || Key == EKeys::E || Key == EKeys::Enter || Key == EKeys::Gamepad_FaceButton_Bottom)) Act = TEXT("strike");
			if (!bPress && (Key == EKeys::A || Key == EKeys::Left || Key == EKeys::Gamepad_LeftShoulder || Key == EKeys::Gamepad_DPad_Left)) Act = TEXT("pass");
			if (!bPress && (Key == EKeys::D || Key == EKeys::Right || Key == EKeys::Gamepad_RightShoulder || Key == EKeys::Gamepad_DPad_Right)) Act = TEXT("return");
			if (!Act) return FConsole::Key(Key, bRepeat);
			if (!bRepeat) Activate(Act);
			return true;
		}

	private:
		bool bPress = false;
		virtual float Dim() const override { return 0.86f; }
		virtual void Read() override
		{
			bPress = UiJson::Str(Print, TEXT("line")) == TEXT("press");
			ReadLast();
		}

		virtual void Draw(FUi& Ui) override
		{
			constexpr float Card = 420, Wide = 1100, High = 820;
			const float Space = Ui.W - Card - Wide;
			const float X = Ui.W - Wide - FMath::Max(36.f, Space * 0.32f), Y = (Ui.H - High) / 2 - 18;
			Ui.PushFade(Entered(0.3f));
			Ui.Shadow(X, Y, Wide, High, 60, 0.85f);
			Ui.Round(X, Y, Wide, High, 16, Ink(0x18211f));
			Ui.Round(X + 5, Y + 5, Wide - 10, High - 10, 12, Ink(0x5d7480));
			Ui.PushClip(X + 8, Y + 8, Wide - 16, High - 16);
			Ui.Tile(TEXT("hammered"), X + 8, Y + 8, Wide - 16, High - 16, 0.6f, Ink(0x7d95a0));
			Ui.WashDown(X + 8, Y + 8, Wide - 16, High - 16, Ink(0xffffff, 0.08f), Ink(0x000000, 0.35f));
			Ui.PopClip();
			Screws(Ui, X, Y, Wide, High, 26, 22);

			// The plan: one lamp for each part, and the clock.
			const int32 Count = UiJson::Num(Print, TEXT("count"), 8), Index = UiJson::Num(Print, TEXT("index")), Passed = UiJson::Num(Print, TEXT("passed")), Quota = UiJson::Num(Print, TEXT("quota"));
			const float Seconds = FMath::Max(0.5f, float(UiJson::Num(Print, TEXT("seconds"), 6)));
			const float Remaining = FMath::Clamp(UiJson::Num(Print, TEXT("remaining"), 1) - ModelAge / Seconds, 0.0, 1.0);
			Ui.Box(X + 56, Y + 40, Wide - 112, 84, Ink(0x10181a));
			Ui.Text(X + 80, Y + 72, TEXT("PLAN"), Caps(14, Ink(0xffd48a)));
			Ui.Text(X + 80, Y + 108, FString::Printf(TEXT("%d / %d"), Passed, Quota), FUiText(EUiFace::Big, 36, Passed >= Quota ? Ink(0x9dffb0) : UiInk::Cream));
			for (int32 At = 0; At < Count; ++At) Lamp(Ui, X + 250 + At * 46, Y + 82, 32, At < Index ? Ink(0x6dff7e) : Ink(0xffb53d), At < Index ? 0.8f : At == Index ? 1 : 0);
			const float Tx = X + 290 + Count * 46, Tw = X + Wide - 80 - Tx;
			Ui.Text(Tx, Y + 72, TEXT("TIMP"), Caps(14, Ink(0xffd48a)));
			Ui.Box(Tx, Y + 86, Tw, 16, Ink(0x33403f));
			Ui.Box(Tx, Y + 86, Tw * Remaining, 16, Remaining < 0.3f ? Ink(0xff603d) : Ink(0xffcb68));
			if (bPress) PaintPress(Ui, X, Y, Wide, High);
			else PaintInspection(Ui, X, Y, Wide, High);
			Ui.PopFade();
			PaintCard(Ui, FMath::Max(28.f, X - Card - FMath::Max(24.f, Space * 0.2f)), Ui.H * 0.47f, Card, -1.4f);
			Hints(Ui, X + Wide, Y + High + 36, {BackOut(TEXT("Leave without pay"))}, FUiText(EUiFace::Body, 19).Haloed(0.5f), EUiAlign::Right);
		}

		static void Part(FUi& Ui, float X, float Y, float Radius, int32 Holes)
		{
			Ui.Disc(X + 7, Y + 10, Radius, Ink(0x000000, 0.35f));
			Ui.Disc(X, Y, Radius, Ink(0x5f676a));
			Ui.Disc(X, Y, Radius - 4, Ink(0xaab2b2));
			Ui.Ring(X, Y, Radius * 0.9f, 2, Ink(0x7b8385));
			Ui.Ring(X, Y, Radius * 0.42f, 3, Ink(0x7b8385));
			for (int32 At = 0; At < Holes; ++At)
			{
				const float Angle = 2 * PI * At / FMath::Max(1, Holes) - PI / 2;
				const float Hx = X + FMath::Cos(Angle) * Radius * 0.66f, Hy = Y + FMath::Sin(Angle) * Radius * 0.66f;
				Ui.Disc(Hx, Hy, Radius * 0.12f, Ink(0x5f676a));
				Ui.Disc(Hx, Hy, Radius * 0.1f, Ink(0x141b1c));
			}
			Ui.Disc(X, Y, Radius * 0.24f, Ink(0x5f676a));
			Ui.Disc(X, Y, Radius * 0.21f, Ink(0x141b1c));
			Ui.Arc(X, Y, Radius * 0.82f, 290, 340, Radius * 0.07f, Ink(0xffffff, 0.4f));
		}

		void PaintInspection(FUi& Ui, float X, float Y, float Wide, float High)
		{
			const UiJson::FObject Piece = UiJson::Obj(Print, TEXT("part"));
			const float Diameter = UiJson::Num(Piece, TEXT("diameter"));
			const TArray<double> Limits = UiJson::Numbers(Print, TEXT("limits"));
			const float Cx = X + Wide / 2, Cy = Y + 380;
			// The belt.
			Ui.WashDown(X + 40, Cy - 168, Wide - 80, 336, Ink(0x2a3032), Ink(0x1b2022));
			const float Slide = Stage->IsReduced() ? 1 : UiMath::EaseOut(ModelAge / 0.26f);
			for (float At = FMath::Fmod(Slide * 60, 60.f); At < Wide - 80; At += 60) Ui.Box(X + 40 + At, Cy - 168, 2, 336, Ink(0xffffff, 0.05f));
			const float Radius = 118 * Diameter / 64;
			const float Px = Cx + (1 - Slide) * -520;
			Part(Ui, Px, Cy, Radius, UiJson::Num(Piece, TEXT("holes")));

			// Callipers with the measure on them.
			if (Slide > 0.95f)
			{
				const FLinearColor Steel = Ink(0xe8ece6);
				Ui.Box(Cx - Radius - 3, Cy - 150, 3, 150, Steel);
				Ui.Box(Cx + Radius, Cy - 150, 3, 150, Steel);
				Ui.Box(Cx - Radius, Cy - 146, Radius * 2, 3, Steel);
				Ui.Round(Cx - 62, Cy - 166, 124, 40, 5, UiInk::Cream);
				Ui.Text(Cx, Cy - 135, FString::Printf(TEXT("Ø %g"), Diameter), Head(33).Centre());
			}

			// What the drawing asks for.
			Ui.Push(X + 180, Cy, -3);
			Sheet(Ui, -112, -120, 224, 236, 71);
			Ui.Image(TEXT("tape"), -44, -136, 88, 32, Ink(0xffffff, 0.8f));
			Ui.Text(0, -84, TEXT("GABARIT"), Caps(14).Centre());
			if (Limits.Num() > 1) Ui.Text(0, -26, FString::Printf(TEXT("Ø %g – %g"), Limits[0], Limits[1]), Head(40).Centre());
			Rule(Ui, -84, -4, 168, UiInk::Print, 1.6f);
			const int32 Want = UiJson::Num(Print, TEXT("holes"));
			Ui.Text(0, 40, FString::Printf(TEXT("%d GĂURI"), Want), Head(40).Centre());
			for (int32 At = 0; At < Want; ++At) Ui.Ring((At - (Want - 1) / 2.f) * 28, 76, 9, 3, UiInk::Print);
			Ui.Pop();

			if (Last.Since < 0.7f) Stamp(Ui, Cx + 330, Cy - 20, Last.bOk ? TEXT("Corect") : TEXT("Greșit"), 46, -8, Last.Since, Last.bOk ? Ink(0x9dffb0) : Ink(0xff7a5c), false);
			Bin(Ui, TEXT("pass"), X + 56, Y + High - 226, 476, TEXT("TRECE"), TEXT("Within limits. Pass it."), TEXT("=A|LB"), Ink(0x3f8a58));
			Bin(Ui, TEXT("return"), X + Wide - 532, Y + High - 226, 476, TEXT("REBUT"), TEXT("Out of limits. Send it back."), TEXT("=D|RB"), Ink(0xb3402f));
		}

		static void Bin(FUi& Ui, FName Id, float X, float Y, float Wide, const TCHAR* Name, const TCHAR* Detail, const TCHAR* Key, const FLinearColor& Color)
		{
			const bool bOn = Ui.Item(Id, X, Y, Wide, 160);
			Ui.Shadow(X, Y, Wide, 160, 18, 0.6f);
			Ui.Round(X, Y, Wide, 160, 8, bOn ? Color * 1.25f : Color);
			Ui.WashDown(X + 8, Y + 8, Wide - 16, 40, Ink(0x000000, 0.4f), Ink(0x000000, 0.05f));
			Ui.RoundFrame(X, Y, Wide, 160, 8, bOn ? 4 : 2, bOn ? UiInk::Gold : Ink(0x000000, 0.5f));
			Hints(Ui, X + 28, Y + 92, {{Key, FString()}}, FUiText(EUiFace::Body, 28));
			Ui.Text(X + 118, Y + 98, Name, Head(56, UiInk::Cream));
			Ui.Text(X + 118, Y + 130, Detail, Copy(19, UiInk::Cream));
		}

		void PaintPress(FUi& Ui, float X, float Y, float Wide, float High)
		{
			const float Needle = FMath::Clamp(Dial(), 0.f, 1.f), Target = UiJson::Num(Print, TEXT("target"), 0.5), Reach = UiJson::Num(Print, TEXT("tolerance"), 0.1);
			const bool bIn = FMath::Abs(Needle - Target) <= Reach;
			// The press, with the plate waiting under it.
			const float Cx = X + 300, Base = Y + High - 90;
			const float Blow = Last.Since < 0.5f && !Stage->IsReduced() ? FMath::Sin(FMath::Clamp(Last.Since / 0.5f, 0.f, 1.f) * PI) : 0;
			Ui.Box(Cx - 210, Y + 160, 420, 90, Ink(0x2c3a41));
			Ui.Box(Cx - 210, Y + 160, 46, Base - Y - 160, Ink(0x35464e));
			Ui.Box(Cx + 164, Y + 160, 46, Base - Y - 160, Ink(0x35464e));
			Ui.WashAcross(Cx - 40, Y + 250, 80, 150 + Blow * 136, Ink(0x8f999b), Ink(0x4d5759));
			Ui.Round(Cx - 118, Y + 390 + Blow * 136, 236, 74, 6, Ink(0x4d5759));
			Ui.Box(Cx - 118, Y + 452 + Blow * 136, 236, 12, Ink(0xffcb68));
			Part(Ui, Cx, Base - 96, 60, 4);
			Ui.Box(Cx - 230, Base - 40, 460, 40, Ink(0x232d31));
			Ui.Text(Cx, Y + 216, TEXT("PRESA NR. 4"), Head(36, Ink(0xffd48a)).Centre());

			// The scale the needle runs along.
			const float Gx = X + 556, Gy = Y + 200, Gw = 480, Gh = 250;
			const bool bOver = Ui.Item(TEXT("strike"), Gx, Gy, Gw, High - 290);
			Ui.Round(Gx - 8, Gy - 8, Gw + 16, Gh + 16, 12, Ink(0x10181a));
			Ui.WashDown(Gx, Gy, Gw, Gh, Ink(0xf3e2ae), Ink(0xdcbf78));
			const float From = Gx + 36, Span = Gw - 72;
			Ui.Box(From + (Target - Reach) * Span, Gy + 60, 2 * Reach * Span, 110, bIn ? Ink(0x4fae62) : Ink(0x4fae62, 0.6f));
			Ui.Box(From + Target * Span - 1.5f, Gy + 60, 3, 110, Ink(0x1f5a30));
			Ui.Box(From, Gy + 170, Span, 3, Ink(0x3a2412));
			for (int32 Tick = 0; Tick <= 40; ++Tick) Ui.Box(From + Span * Tick / 40 - 0.9f, Gy + 170 - (Tick % 10 ? 12 : 30), 2, Tick % 10 ? 12 : 30, Ink(0x3a2412));
			for (int32 Tick = 0; Tick <= 4; ++Tick) Ui.Text(From + Span * Tick / 4, Gy + 204, FString::FromInt(Tick * 25), Typed(18, Ink(0x3a2412)).Centre());
			Ui.Text(Gx + Gw / 2, Gy + 36, TEXT("TONE FORȚĂ"), Caps(15, Ink(0x3a2412)).Centre());
			Ui.Box(From + Needle * Span - 3, Gy + 14, 6, Gh - 28, Ink(0xd6311d));
			Ui.Round(Gx, Gy + Gh + 40, Gw, 130, 10, bOver ? Ink(0xd6452f) : Ink(0xa4352a));
			Ui.RoundFrame(Gx, Gy + Gh + 40, Gw, 130, 10, bOver ? 4 : 2, bOver ? UiInk::Gold : Ink(0x000000, 0.5f));
			Hints(Ui, Gx + 26, Gy + Gh + 104, {{TEXT("=Space|A"), FString()}}, FUiText(EUiFace::Body, 28));
			Ui.Text(Gx + Gw - 34, Gy + Gh + 112, TEXT("PRESEAZĂ"), Head(58, UiInk::Cream).Right());
			Ui.Text(Gx + Gw - 34, Gy + Gh + 142, TEXT("Strike while the needle is in the green"), Copy(18, UiInk::Cream).Right());
			if (Last.Since < 0.8f) Stamp(Ui, Cx, Y + 330, Last.bOk ? TEXT("Bun") : TEXT("Rebut"), 62, -8, Last.Since, Last.bOk ? Ink(0x9dffb0) : Ink(0xff7a5c), false);
		}
	};
}

TSharedPtr<FUiScreen> UiConsoles::Make(FName Name, const FString& Model)
{
	if (Name == TEXT("pipes")) return MakeShared<FPipes>(Name, Model);
	if (Name == TEXT("tuner")) return MakeShared<FTuner>(Name, Model);
	if (Name == TEXT("valves")) return MakeShared<FValves>(Name, Model);
	if (Name == TEXT("dispatch")) return MakeShared<FDispatch>(Name, Model);
	if (Name == TEXT("shift")) return MakeShared<FShift>(Name, Model);
	return nullptr;
}
