#include "UiMenu.h"

using namespace UiPrint;

namespace
{
	/** The window of Electronica: thirty-five sets, one channel. */
	class FTelecast : public FUiScreen
	{
	protected:
		/** `Card` is 0 to 11 on the sheet, four across. */
		static void Set(FUi& Ui, FName Sheet, int32 Card, float X, float Y, float Wide, float Seed, float Noise, float Power)
		{
			const float High = Wide * 0.8f;
			const bool bWood = UiMath::Hash(Seed) > 0.45f;
			Ui.Shadow(X - Wide / 2, Y - High / 2, Wide, High, Wide * 0.05f, 0.7f);
			Ui.Round(X - Wide / 2, Y - High / 2, Wide, High, Wide * 0.035f, bWood ? Ink(0x3a2114) : Ink(0x1f2426));
			Ui.PushClip(X - Wide * 0.49f, Y - High * 0.487f, Wide * 0.98f, High * 0.974f);
			if (bWood) Ui.Cover(TEXT("wood"), X - Wide / 2, Y - High / 2, Wide, High, Ink(0xc9a68c), FVector2f(UiMath::Hash(Seed + 3), UiMath::Hash(Seed + 4)), 1.4f);
			else Ui.Cover(TEXT("bakelite"), X - Wide / 2, Y - High / 2, Wide, High, UiMath::Hash(Seed + 8) > 0.5f ? Ink(0x8c8c88) : UiInk::White, FVector2f(UiMath::Hash(Seed + 3), 0.5f));
			Ui.PopClip();
			// The tube takes the left, the knobs the right, as on every set in the block.
			const float Sw = Wide * 0.735f, Sh = Sw * 0.75f, Sx = X - Wide * 0.455f, Sy = Y - Sh / 2;
			Ui.Round(Sx - Wide * 0.018f, Sy - Wide * 0.018f, Sw + Wide * 0.036f, Sh + Wide * 0.036f, Wide * 0.045f, Ink(0x0a0c0d));
			Ui.PushClip(Sx, Sy, Sw, Sh);
			Ui.Box(Sx, Sy, Sw, Sh, Ink(0x05080a));
			if (Power > 0.01f)
			{
				const FBox2f Uv(FVector2f((Card % 4) / 4.f + 0.001f, (Card / 4) / 3.f + 0.001f), FVector2f((Card % 4 + 1) / 4.f - 0.001f, (Card / 4 + 1) / 3.f - 0.001f));
				const int32 Bands = Noise > 0.02f ? 12 : 1;
				for (int32 Band = 0; Band < Bands; ++Band)
				{
					const float A = float(Band) / Bands, B = float(Band + 1) / Bands;
					const float Slip = Noise > 0.02f ? (UiMath::Hash(Band * 3.3f + Seed + FMath::FloorToFloat(Ui.Time * 20)) - 0.5f) * Noise * Sw * 0.5f : 0;
					Ui.Image(Sheet, Sx + Slip, Sy + A * Sh, Sw, (B - A) * Sh + 0.5f, Ink(0xffffff, Power),
						FBox2f(FVector2f(Uv.Min.X, FMath::Lerp(Uv.Min.Y, Uv.Max.Y, A)), FVector2f(Uv.Max.X, FMath::Lerp(Uv.Min.Y, Uv.Max.Y, B))));
				}
				if (Noise > 0.02f)
				{
					const float Beat = FMath::FloorToFloat(Ui.Time * 24) + Seed;
					Ui.Image(TEXT("snow"), Sx, Sy, Sw, Sh, Ink(0xffffff, Noise * 0.75f), FBox2f(FVector2f(UiMath::Hash(Beat), UiMath::Hash(Beat + 1)) * 0.4f, FVector2f(0.6f, 0.45f) + FVector2f(UiMath::Hash(Beat), UiMath::Hash(Beat + 1)) * 0.4f));
				}
			}
			Ui.PopClip();
			Ui.Image(TEXT("crt"), Sx, Sy, Sw, Sh);
			const float Kx = X + Wide * 0.402f;
			Ui.Sprite(TEXT("knob"), Kx, Y - High * 0.28f, Wide * 0.13f, Wide * 0.13f, UiMath::Hash(Seed + 1) * 300);
			Ui.Sprite(TEXT("knob"), Kx, Y - High * 0.07f, Wide * 0.1f, Wide * 0.1f, UiMath::Hash(Seed + 2) * 300);
			for (int32 Slot = 0; Slot < 6; ++Slot) Ui.Box(Kx - Wide * 0.052f, Y + High * (0.12f + Slot * 0.05f), Wide * 0.105f, High * 0.02f, Ink(0x000000, 0.6f));
		}

		/** `Zoom` 1 shows the whole wall. The set in the middle carries `Card`. */
		static void Wall(FUi& Ui, FName Sheet, int32 Card, float Zoom, float Power)
		{
			Ui.Box(0, 0, Ui.W, Ui.H, Ink(0x050809));
			const float Cell = Ui.H / 3.35f;
			// Zoomed in, the middle tube fills the glass of the window.
			Ui.Push(Ui.W / 2 + Cell * 0.0875f * Zoom, Ui.H / 2, 0, Zoom);
			const int32 Side = FMath::CeilToInt(Ui.W / Cell / 2 / Zoom + 0.6f), Rows = FMath::CeilToInt(Ui.H / Cell / 0.82f / 2 / Zoom + 0.6f);
			for (int32 Row = -Rows; Row <= Rows; ++Row)
				for (int32 Column = -Side; Column <= Side; ++Column)
				{
					const bool bMiddle = !Row && !Column;
					const float Seed = Row * 13.7f + Column * 5.1f + 60;
					const bool bLag = !bMiddle && UiMath::Hash(Seed + 20) > 0.55f;
					int32 Show = Card;
					if (bLag) Show = 3 + int32(UiMath::Hash(Seed + 31) * 8.99f);
					Set(Ui, Sheet, Show, Column * Cell, Row * Cell * 0.82f, Cell * 0.97f, Seed, !bMiddle && UiMath::Hash(Seed + 40) > 0.88f && !Ui.bReducedMotion ? 0.5f : 0, Power);
				}
			Ui.Pop();
			Ui.Image(TEXT("vignette"), 0, 0, Ui.W, Ui.H, Ink(0x000000, 0.6f));
		}

		/** A flash of lost signal when the picture changes. */
		static void Cut(FUi& Ui, float Since)
		{
			if (Since < 0 || Since > 0.14f || Ui.bReducedMotion) return;
			Ui.Tile(TEXT("snow"), -UiMath::Hash(Since) * 200, 0, Ui.W + 200, Ui.H, 1.6f, Ink(0xffffff, 0.75f * (1 - Since / 0.14f)));
		}

		static void SkipKey(FUi& Ui)
		{
			const FUiText Style(EUiFace::Heavy, 15, Ink(0xdfdfd8), 0.13f);
			const FString Words = TEXT("PRESS ANY KEY TO SKIP");
			const float Wide = Ui.Measure(Words, Style) + 26;
			Ui.Box(Ui.W - 60 - Wide, Ui.H - 60, Wide, 34, Ink(0x080d11, 0.72f));
			Ui.Text(Ui.W - 47 - Wide + 0, Ui.H - 37, Words, Style);
		}
	};

	/** Canal 0 says the water is on. Then the city it is talking about. */
	class FOpening : public FTelecast
	{
		static constexpr float Ident = 1.35f, Claim = 2.75f, Off = 4.9f, End = 11.2f;

	public:
		virtual FName Name() const override { return TEXT("opening"); }
		virtual bool IsOpaque() const override { return Age < Off; }
		virtual bool AutoFocus() const override { return false; }
		virtual bool ShowsSubtitles() const override { return true; }
		/** Off the station's name while it fills the glass, down again as the wall comes into view. */
		virtual float SubtitleLift() const override { return 0.115f * (1 - UiMath::EaseInOut((Age - Claim) / 1.5f)); }
		virtual void Open() override { Stage->Cue(TEXT("tvOn")); }
		virtual bool Key(const FKey& Key, bool bRepeat) override
		{
			if (!bRepeat && Age > 0.3f && Key != EKeys::MouseScrollUp && Key != EKeys::MouseScrollDown) Stage->Close(this);
			return true;
		}
		virtual void Tick(float Seconds) override
		{
			const float Was = Age - Seconds;
			if (Was < Off && Age >= Off)
			{
				Stage->Cue(TEXT("tvOff"));
				Stage->Settle();
			}
			if (Age > End) Stage->Close(this);
		}

		virtual void Paint(FUi& Ui) override
		{
			const FName Sheet = TEXT("channels_city");
			if (Age < Off)
			{
				const float Near = 3.35f / (0.97f * 0.735f * 0.75f) * 1.04f;
				const float Fit = FMath::Max(Near, Ui.W / (Ui.H / 3.35f * 0.97f * 0.735f) * 1.02f);
				const float Pull = UiMath::EaseInOut((Age - Claim) / 1.5f);
				const float Zoom = Ui.bReducedMotion ? (Age < Claim ? Fit : 1.12f) : FMath::Exp(FMath::Lerp(FMath::Loge(Fit), FMath::Loge(1.12f), Pull));
				Wall(Ui, Sheet, Age < Ident ? 0 : 1, Zoom, UiMath::Ramp(Age, 0.12f, 0.3f));
				Cut(Ui, Age - Ident);
				if (Age < 0.3f)
				{
					// The tube warms up from a line.
					Ui.Box(0, 0, Ui.W, Ui.H, Ink(0x030506, 1 - UiMath::Ramp(Age, 0.14f, 0.3f)));
					const float Wide = Ui.W * UiMath::EaseOut(Age / 0.14f);
					Ui.Box((Ui.W - Wide) / 2, Ui.H / 2 - 2, Wide, 4, Ink(0xffffff, 1 - UiMath::Ramp(Age, 0.16f, 0.28f)));
				}
				if (Age > Off - 0.12f)
				{
					const float Shut = UiMath::Ramp(Age, Off - 0.12f, Off);
					Ui.Box(0, 0, Ui.W, Ui.H * 0.5f * Shut, Ink(0x030506));
					Ui.Box(0, Ui.H * (1 - 0.5f * Shut), Ui.W, Ui.H * 0.5f * Shut, Ink(0x030506));
				}
				SkipKey(Ui);
				return;
			}
			// The pavement of Cotroceni, with the date on it.
			const float T = Age - Off, Out = UiMath::Ramp(Age, End - 0.5f, End);
			Ui.Box(0, 0, Ui.W, Ui.H, Ink(0x030506, 1 - UiMath::Ramp(T, 0, 0.7f)));
			const float Bar = 76 * (1 - Out);
			Ui.WashDown(0, Ui.H * 0.4f, Ui.W, Ui.H * 0.6f, Ink(0x020a10, 0), Ink(0x020a10, 0.78f * (1 - Out)));
			Ui.Box(0, 0, Ui.W, Bar, Ink(0x05090a));
			Ui.Box(0, Ui.H - Bar, Ui.W, Bar, Ink(0x05090a));
			Ui.PushFade(UiMath::Ramp(T, 0.35f, 0.9f) * (1 - Out));
			const float Left = 96, Base = Ui.H - 288;
			Ui.Text(Left, Base - 124, Upper(TEXT("București   /   ") + UiJson::Str(UiMenu::Words(), TEXT("dateline"))), FUiText(EUiFace::Heavy, 22, UiInk::Gold, 0.16f).Haloed(0.6f));
			Ui.Text(Left - 4, Base, TEXT("COTROCENI"), Head(136, UiInk::Cream).Haloed(0.6f));
			const FUiText Words = FUiText(EUiFace::Body, 26).Spaced(1.35f).Haloed(0.7f);
			Ui.Text(Left, Base + 48, TEXT("Fifty years after the Revolution, the Party is back. So are ration cards."), Words);
			if (T > 1.5f || Ui.bReducedMotion)
			{
				Ui.PushFade(Ui.bReducedMotion ? 1 : UiMath::Ramp(T, 1.5f, 1.9f));
				Ui.Text(Left, Base + 84, TEXT("There’s an app now. It says you’ve had a hot shower."), Words);
				Ui.PopFade();
			}
			Ui.PopFade();
			if (Out <= 0) SkipKey(Ui);
		}
	};

	/** The same wall after the valves. */
	class FNews : public FTelecast
	{
	public:
		FName Supply;
		float For = 3.4f;
		virtual FName Name() const override { return TEXT("news"); }
		virtual bool IsOpaque() const override { return true; }
		/** Story keeps the player where it wants them. */
		virtual bool Locks() const override { return false; }
		virtual bool AutoFocus() const override { return false; }
		virtual bool ShowsSubtitles() const override { return true; }
		virtual bool Key(const FKey& Key, bool bRepeat) override
		{
			if (!bRepeat && Age > 0.4f) Stage->Close(this);
			return true;
		}
		virtual void Tick(float Seconds) override { if (Age > For) Stage->Close(this); }
		virtual void Paint(FUi& Ui) override
		{
			const FName Sheet = Supply == TEXT("block") ? TEXT("channels_block") : TEXT("channels_city");
			const float Fit = FMath::Max(3.35f / (0.97f * 0.735f * 0.75f) * 1.04f, Ui.W / (Ui.H / 3.35f * 0.97f * 0.735f) * 1.02f);
			const float Pull = UiMath::EaseInOut((Age - 1.2f) / 1.5f);
			Wall(Ui, Sheet, Age < 0.35f ? 7 : 2, Ui.bReducedMotion ? 1.12f : FMath::Exp(FMath::Lerp(FMath::Loge(Fit), FMath::Loge(1.12f), Pull)), 1);
			Cut(Ui, Age);
			Cut(Ui, Age - 0.35f);
			SkipKey(Ui);
		}
	};
}

TSharedRef<FUiScreen> UiMenu::Opening() { return MakeShared<FOpening>(); }
TSharedRef<FUiScreen> UiMenu::News(FName Supply, float Seconds)
{
	const TSharedRef<FNews> Out = MakeShared<FNews>();
	Out->Supply = Supply;
	Out->For = FMath::Clamp(Seconds, 1.f, 3.4f);
	return Out;
}
