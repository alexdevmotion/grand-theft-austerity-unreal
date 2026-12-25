#pragma once

#include "AusterityState.h"
#include "UiPanel.h"

/** Panels made of Bakelite, iron and glass instead of paper. */
namespace UiConsoles
{
	/** Null when the panel is not one of these. */
	TSharedPtr<FUiScreen> Make(FName Name, const FString& Model);
	/** The table games: țambal, typewriter, junction box, chess, tapes. */
	TSharedPtr<FUiScreen> MakeGame(FName Name, const FString& Model);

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
			const FUiText Lead = UiPrint::Typed(18.5f).Spaced(1.2f), Small = UiPrint::Copy(16, Fade(UiInk::Print, 0.68f));
			const float HeadTall = PaintHead(Ui, 0, 0, Inner, 56, false), SpeechTall = PaintSpeech(Ui, 0, 0, Inner, 21, false);
			const float MessageTall = PaintMessage(Ui, 0, 0, Inner, false);
			float FootTall = 0;
			if (!Foot.IsEmpty()) FootTall = 22 + Ui.Block(0, 0, Inner, Foot, Lead, false) + (bEnglish ? Ui.Block(0, 0, Inner, FootEnglish, Small, false) + 4 : 0);
			const float Height = 32 + HeadTall + 12 + SpeechTall + FootTall + (MessageTall ? MessageTall + 16 : 0) + 30;
			const float In = Drop(0.06f);
			Ui.Push(X + Width / 2 + Shake(), Middle + (1 - In) * 760, Turn + (1 - In) * -8);
			Ui.Push(-Width / 2, -Height / 2);
			UiPrint::Pile(Ui, 0, 0, Width, Height, 1, 9);
			UiPrint::Sheet(Ui, 0, 0, Width, Height, 21);
			Ui.Image(TEXT("tape"), Width / 2 - 62, -20, 124, 42, Ink(0xffffff, 0.8f));
			float Pen = 32;
			Pen += PaintHead(Ui, Pad, Pen, Inner, 56) + 12;
			Pen += PaintSpeech(Ui, Pad, Pen, Inner, 21);
			if (FootTall)
			{
				UiPrint::Rule(Ui, Pad, Pen + 9, Inner, Ink(0x182f36, 0.5f), 1.4f);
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

		/** Snow, a rolling picture and the curve of the glass. `Clear` is 0 to 1. */
		void Tube(FUi& Ui, float X, float Y, float Width, float Height, FName Feed, float Clear, float Bend)
		{
			const bool bCalm = Stage->IsReduced();
			Ui.PushClip(X, Y, Width, Height);
			Ui.Box(X, Y, Width, Height, Ink(0x0b1112));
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

		virtual void Tick(float Seconds) override
		{
			FUiPanel::Tick(Seconds);
			Last.Since += Seconds;
		}
	};
}
