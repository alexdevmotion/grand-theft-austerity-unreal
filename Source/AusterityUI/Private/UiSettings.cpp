#include "AusterityControls.h"
#include "AusteritySettings.h"
#include "UiGraphics.h"
#include "UiMenu.h"
#include "UiPages.h"

using namespace UiPrint;

namespace
{
	struct FTab
	{
		FName Id;
		const TCHAR* Label;
		const TCHAR* Romanian;
	};
	const FTab Tabs[] = {
		{TEXT("picture"), TEXT("Picture"), TEXT("Imagine")},
		{TEXT("sound"), TEXT("Sound"), TEXT("Sunet")},
		{TEXT("subtitles"), TEXT("Subtitles"), TEXT("Subtitrare")},
		{TEXT("comfort"), TEXT("Camera"), TEXT("Privire")},
		{TEXT("driving"), TEXT("Driving"), TEXT("Condus")},
		{TEXT("controls"), TEXT("Controls"), TEXT("Comenzi")},
	};

	/** The form for changing how the city looks, sounds and behaves. Every change works at once. */
	class FSettings : public FUiScreen
	{
	public:
		explicit FSettings(FName Tab)
		{
			for (int32 At = 0; At < UE_ARRAY_COUNT(Tabs); ++At)
				if (Tabs[At].Id == Tab) Now = At;
		}
		virtual FName Name() const override { return TEXT("settings"); }
		virtual bool IsOpaque() const override { return true; }
		virtual bool Pauses() const override { return true; }

		virtual void Open() override
		{
			Prefs = Stage->Settings()->Current();
			Turn(Now);
			Stage->Cue(TEXT("paper"));
		}
		virtual void Closed() override { Commit(); }
		virtual void Back() override
		{
			if (!Listening.IsNone()) { Listening = NAME_None; return; }
			Stage->Close(this);
		}
		virtual void Page(int32 Step) override
		{
			Stage->Cue(TEXT("paper"), 0.6f);
			Turn((Now + Step + UE_ARRAY_COUNT(Tabs)) % UE_ARRAY_COUNT(Tabs));
		}
		virtual void Tick(float Seconds) override
		{
			Since += Seconds;
			Wait -= Seconds;
			if (bDirty && Wait <= 0) Commit();
			Heard += Seconds;
		}
		virtual void Wheel(float Notches) override
		{
			Scroll -= Notches * 104;
			bFollow = false;
		}
		virtual void Sticks(FVector2f Left, FVector2f Right, float Seconds) override
		{
			if (FMath::Abs(Right.Y) < 0.1f) return;
			Scroll -= Right.Y * Seconds * 1100;
			bFollow = false;
		}

		virtual void Activate(FName Id) override
		{
			const FString Text = Id.ToString();
			if (Text.StartsWith(TEXT("tab")))
			{
				Stage->Cue(TEXT("paper"), 0.6f);
				Turn(FCString::Atoi(*Text.Mid(3)));
				return;
			}
			if (Id == TEXT("reset"))
			{
				const TSharedRef<FSettings> Self = StaticCastSharedRef<FSettings>(AsShared());
				const bool bKeys = IsControls();
				Stage->Show(UiMenu::Ask(TEXT("Back to the factory settings?"), bKeys ? TEXT("Every key and pad button goes back to where it was.") : TEXT("This resets picture, sound, subtitles, camera and driving. Your keys and your story stay."),
					TEXT("Reset"), [Self, bKeys]
					{
						if (bKeys) Self->Stage->Controls()->ResetBindings();
						else
						{
							Self->Stage->Settings()->Reset();
							Self->Prefs = Self->Stage->Settings()->Current();
							Self->Turn(Self->Now);
						}
					}));
				return;
			}
			if (Text.StartsWith(TEXT("key:")) || Text.StartsWith(TEXT("pad:")))
			{
				Listening = Id;
				Heard = 0;
				Stage->Cue(TEXT("key"));
				return;
			}
			if (const FLine* Line = Lines.FindByPredicate([Id](const FLine& Each) { return Each.Id == Id; }))
			{
				Line->Step(Line->bToggle ? 0 : 1);
				Changed();
			}
		}
		virtual void Adjust(FName Id, int32 Step) override
		{
			if (const FLine* Line = Lines.FindByPredicate([Id](const FLine& Each) { return Each.Id == Id; }))
			{
				Line->Step(Step);
				Changed();
			}
		}
		virtual void Slide(FName Id, float T) override
		{
			const FLine* Line = Lines.FindByPredicate([Id](const FLine& Each) { return Each.Id == Id; });
			if (!Line) return;
			if (Line->Put)
			{
				// The item is the whole row and the ruler is only its right-hand part.
				const float On = (T - RulerFrom) / (RulerTo - RulerFrom);
				if (On > -0.06f && On < 1.06f) { Line->Put(FMath::Clamp(On, 0.f, 1.f)); Changed(false); }
			}
			else if (T > RulerFrom - 0.02f || Line->bToggle)
			{
				// One press is one step, however long the button is held.
				if (Slid == Id && Age - SlidAt < 0.4f) { SlidAt = Age; return; }
				Slid = Id;
				SlidAt = Age;
				Line->Step(Line->bToggle ? 0 : T < (RulerFrom + RulerTo) / 2 ? -1 : 1);
				Changed();
			}
		}
		virtual void Released(const FKey& Key) override { if (Key == EKeys::LeftMouseButton) Slid = NAME_None; }

		virtual bool Key(const FKey& Key, bool bRepeat) override
		{
			if (Listening.IsNone())
			{
				bFollow |= !Key.IsMouseButton() && Key != EKeys::MouseScrollUp && Key != EKeys::MouseScrollDown;
				return false;
			}
			if (bRepeat || Heard < 0.12f) return true;
			const bool bPad = Listening.ToString().StartsWith(TEXT("pad:"));
			if (Key == EKeys::Escape || (Key == EKeys::Gamepad_Special_Right && !bPad)) { Listening = NAME_None; return true; }
			if (Key.IsGamepadKey() != bPad || Key.IsAxis1D() && !Key.IsButtonAxis() || Key == EKeys::Gamepad_Special_Left) return true;
			const FString Id = Listening.ToString().Mid(4);
			Stage->Controls()->Rebind(FName(Id), Key, bPad);
			Stage->Cue(TEXT("stamp"));
			Listening = NAME_None;
			return true;
		}

		virtual void Paint(FUi& Ui) override
		{
			Board(Ui);
			Ui.Cover(TEXT("key_blackout"), 0, 0, Ui.W, Ui.H, Ink(0xffffff, 0.13f), FVector2f(0.5f, 0.4f));
			const float In = Entered(0.3f);
			const float Wide = 1180, Tall = Ui.H - 210;
			const float X = FMath::Max(60.f, Ui.W / 2 - Wide / 2 - 170), Y = 138 + (1 - In) * 80;
			Ui.PushFade(In);
			UiMenu::Masthead(Ui, X, 56, TEXT("REGLAJE  /  SETTINGS"));

			// Dividers of a card index.
			float Pen = X + 26;
			for (int32 At = 0; At < UE_ARRAY_COUNT(Tabs); ++At)
			{
				const FUiText Style(EUiFace::Big, 25, UiInk::Print);
				const float Width = Ui.Measure(Tabs[At].Label, Style) + 50;
				const FName Id(*FString::Printf(TEXT("tab%d"), At));
				const bool bOver = Ui.Item(Id, Pen, Y - 50, Width, 50), bNow = At == Now;
				const FVector2f Shape[] = {{Pen + 9, Y - 50}, {Pen + Width - 9, Y - 50}, {Pen + Width + 4, Y + 2}, {Pen - 4, Y + 2}};
				Ui.Poly(Shape, bNow ? Ink(0xf3ead2) : bOver ? Ink(0xffd98a) : Ink(0xb9ab87));
				Ui.Text(Pen + Width / 2, Y - 16, Tabs[At].Label, Style.In(bNow ? UiInk::PrintRed : UiInk::Print).Centre());
				Pen += Width + 8;
			}
			Sheet(Ui, X, Y, Wide, Tall, 40 + Now);
			Ui.Text(X + 46, Y + 78, Upper(Tabs[Now].Romanian), Head(62));
			Ui.Text(X + Wide - 46, Y + 56, FString::Printf(TEXT("FORMULAR R%d  /  SE COMPLETEAZĂ CU MÂNA"), Now + 1), Caps(14).Right());
			Rule(Ui, X + 46, Y + 98, Wide - 92, UiInk::Print, 2.4f);
			if (IsControls()) PaintControls(Ui, X, Y + 98, Wide, Tall - 98);
			else PaintLines(Ui, X, Y + 98, Wide, Tall - 98);
			PaintNote(Ui, X + Wide + 34, Y + 60);
			Ui.PopFade();

			TArray<FHint> Row = {{TEXT("=↑ ↓|↑ ↓"), TEXT("Select")}};
			if (IsControls()) Row.Add({TEXT("=Enter|A"), TEXT("Change")});
			else Row.Add({TEXT("=← →|← →"), TEXT("Change")});
			Row.Append({{TEXT("=Tab|LB RB"), TEXT("Next page")}, BackOut(TEXT("Back"))});
			Hints(Ui, X, Ui.H - 40, Row, FUiText(EUiFace::Body, 19).Haloed(0.5f));
			if (!Listening.IsNone()) PaintListening(Ui);
		}

	private:
		struct FLine
		{
			FName Id;
			FString Label, Note;
			TFunction<FString()> Value;
			TFunction<void(int32)> Step;
			/** Only a ruler has these. */
			TFunction<float()> Get;
			TFunction<void(float)> Put;
			bool bToggle = false;
			TFunction<bool()> On;
		};
		FAusterityPreferences Prefs;
		TArray<FLine> Lines;
		int32 Now = 0;
		float Since = 0, Wait = 0, Heard = 0, SlidAt = 0;
		bool bDirty = false, bFollow = true;
		FName Listening, Slid;
		static constexpr float RulerFrom = 0.56f, RulerTo = 0.84f;

		bool IsControls() const { return Tabs[Now].Id == TEXT("controls"); }

		void Changed(bool bTick = true)
		{
			bDirty = true;
			Wait = FMath::Max(Wait, bTick ? 0.f : 0.12f);
			if (bTick) Stage->Cue(TEXT("tick"));
		}
		void Commit()
		{
			if (!bDirty) return;
			bDirty = false;
			Wait = 0.12f;
			Stage->Settings()->Set(Prefs);
		}

		void Toggle(const TCHAR* Label, const TCHAR* Note, bool FAusterityPreferences::* Field)
		{
			FLine& Line = Lines.AddDefaulted_GetRef();
			Line.Id = FName(*FString::Printf(TEXT("line%d"), Lines.Num()));
			Line.Label = Label;
			Line.Note = Note;
			Line.bToggle = true;
			Line.On = [this, Field] { return Prefs.*Field; };
			Line.Value = [this, Field] { return FString(Prefs.*Field ? TEXT("DA") : TEXT("NU")); };
			Line.Step = [this, Field](int32) { Prefs.*Field = !(Prefs.*Field); };
		}
		void Ruler(const TCHAR* Label, const TCHAR* Note, float FAusterityPreferences::* Field, float From, float To, float By, TFunction<FString(float)> Print)
		{
			FLine& Line = Lines.AddDefaulted_GetRef();
			Line.Id = FName(*FString::Printf(TEXT("line%d"), Lines.Num()));
			Line.Label = Label;
			Line.Note = Note;
			const auto Snap = [From, To, By](float V) { return FMath::Clamp(From + FMath::RoundToFloat((V - From) / By) * By, From, To); };
			Line.Value = [this, Field, Print] { return Print(Prefs.*Field); };
			Line.Step = [this, Field, By, Snap](int32 Way) { Prefs.*Field = Snap(Prefs.*Field + Way * By); };
			Line.Get = [this, Field, From, To] { return (Prefs.*Field - From) / (To - From); };
			Line.Put = [this, Field, From, To, Snap](float T) { Prefs.*Field = Snap(FMath::Lerp(From, To, T)); };
		}
		void Pick(const TCHAR* Label, const TCHAR* Note, int32 FAusterityPreferences::* Field, TArray<FString> Names)
		{
			FLine& Line = Lines.AddDefaulted_GetRef();
			Line.Id = FName(*FString::Printf(TEXT("line%d"), Lines.Num()));
			Line.Label = Label;
			Line.Note = Note;
			Line.Value = [this, Field, Names] { return Names[FMath::Clamp(Prefs.*Field, 0, Names.Num() - 1)]; };
			Line.Step = [this, Field, Count = Names.Num()](int32 Way) { Prefs.*Field = (Prefs.*Field + Way + Count) % Count; };
		}

		void Turn(int32 To)
		{
			using P = FAusterityPreferences;
			Now = To;
			Since = 0;
			Scroll = 0;
			bFollow = true;
			Lines.Reset();
			const auto Percent = [](float V) { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(V * 100)); };
			const auto Degrees = [](float V) { return FString::Printf(TEXT("%d°"), FMath::RoundToInt(V)); };
			const FName Page = Tabs[Now].Id;
			if (Page == TEXT("picture"))
			{
				Pick(TEXT("Quality"), TEXT("Mac 60 is tuned for a steady 60 frames a second at the full resolution of the built-in display. Cinema adds shadows, reflections and distance, and runs slower."), &P::Quality, UiGraphics::Names());
				Ruler(TEXT("Render scale"), TEXT("How much of the resolution is drawn before it is sharpened up to the display. Preset lets the quality decide."), &P::RenderScale, 45, 100, 5,
					[](float V) { return V < 45.5f ? FString(TEXT("Preset")) : FString::Printf(TEXT("%d%%"), FMath::RoundToInt(V)); });
				// The bottom of the ruler means the preset, which is stored as 0.
				Lines.Last().Get = [this] { return Prefs.RenderScale < 46 ? 0.f : (Prefs.RenderScale - 45) / 55; };
				Lines.Last().Step = [this](int32 Way) { const float Next = FMath::Clamp((Prefs.RenderScale < 46 ? 45 : Prefs.RenderScale) + Way * 5, 45.f, 100.f); Prefs.RenderScale = Next < 46 ? 0 : Next; };
				Lines.Last().Put = [this](float T) { const float Next = 45 + FMath::RoundToFloat(T * 11) * 5; Prefs.RenderScale = Next < 46 ? 0 : Next; };
				Ruler(TEXT("Brightness"), TEXT("Set it so that the darkest lamp on the test card is only just visible."), &P::Brightness, 0.6f, 1.5f, 0.05f, Percent);
				Ruler(TEXT("Field of view"), TEXT("On foot and behind the car. A wider view feels faster."), &P::FieldOfView, 60, 110, 1, Degrees);
				Ruler(TEXT("Field of view from the seat"), TEXT("In the driver’s seat and in first person."), &P::SeatFieldOfView, 60, 100, 1, Degrees);
				Toggle(TEXT("Motion blur"), TEXT("Smears fast movement, as a film camera does."), &P::bMotionBlur);
				Toggle(TEXT("Full screen"), TEXT("Off puts the game in a window."), &P::bFullscreen);
				Toggle(TEXT("VSync"), TEXT("Waits for the display, so the picture never tears."), &P::bVSync);
				Toggle(TEXT("Show frame rate"), TEXT("A small counter in the corner."), &P::bFrameRate);
			}
			else if (Page == TEXT("sound"))
			{
				Ruler(TEXT("Everything"), TEXT("The volume of the whole game."), &P::Master, 0, 1, 0.05f, Percent);
				Ruler(TEXT("Music and radio"), TEXT("The score, the car radio and the pocket set."), &P::Music, 0, 1, 0.05f, Percent);
				Ruler(TEXT("Voices"), TEXT("Everybody who speaks, on the street or on Canal 0."), &P::Voices, 0, 1, 0.05f, Percent);
				Ruler(TEXT("Effects"), TEXT("Steps, doors, rain, pipes and the neighbours."), &P::Effects, 0, 1, 0.05f, Percent);
				Ruler(TEXT("Engines"), TEXT("Engines, tyres and exhausts."), &P::Engines, 0, 1, 0.05f, Percent);
			}
			else if (Page == TEXT("subtitles"))
			{
				Toggle(TEXT("Subtitles"), TEXT("Every line, in Romanian, exactly as it is spoken."), &P::bSubtitles);
				Toggle(TEXT("English"), TEXT("The English translation under each Romanian line and on every paper."), &P::bEnglish);
				Toggle(TEXT("Names"), TEXT("Who is speaking."), &P::bSpeakerNames);
				Ruler(TEXT("Size"), TEXT("The size of subtitles and captions."), &P::SubtitleSize, 0.8f, 1.8f, 0.1f, Percent);
				Ruler(TEXT("Background"), TEXT("How dark the box behind the words is."), &P::SubtitleBackground, 0, 1, 0.05f, Percent);
				Toggle(TEXT("Sound captions"), TEXT("Writes down sounds that matter, such as a siren behind you or a knock on the pipe."), &P::bSoundCaptions);
			}
			else if (Page == TEXT("comfort"))
			{
				Ruler(TEXT("Mouse speed"), TEXT("How far the camera turns when the mouse moves."), &P::MouseSpeed, 0.2f, 3, 0.1f, Percent);
				Ruler(TEXT("Stick speed"), TEXT("How fast the right stick turns the camera."), &P::StickSpeed, 0.2f, 3, 0.1f, Percent);
				Toggle(TEXT("Invert look"), TEXT("Push forward to look down."), &P::bInvertLook);
				Ruler(TEXT("Camera shake"), TEXT("Bumps, engines, impacts. 0% keeps the camera still."), &P::CameraShake, 0, 1.5f, 0.1f, Percent);
				Toggle(TEXT("Reduced motion"), TEXT("No shaking, no swaying, no papers flying in. The game plays the same."), &P::bReducedMotion);
				Toggle(TEXT("Press instead of hold"), TEXT("Running, aiming, guarding and repairs start and stop with one press."), &P::bToggleHolds);
				Toggle(TEXT("Vibration"), TEXT("Lets the controller rumble."), &P::bVibration);
				Ruler(TEXT("Left stick dead zone"), TEXT("Raise it if the car or Ilie drifts by itself."), &P::LeftDeadZone, 0, 0.5f, 0.01f, Percent);
				Ruler(TEXT("Right stick dead zone"), TEXT("Raise it if the camera drifts by itself."), &P::RightDeadZone, 0, 0.5f, 0.01f, Percent);
				Ruler(TEXT("Trigger dead zone"), TEXT("How far a trigger moves before the car notices."), &P::TriggerDeadZone, 0, 0.4f, 0.01f, Percent);
			}
			else if (Page == TEXT("driving"))
			{
				const TArray<FString> Help = {TEXT("Off"), TEXT("Light"), TEXT("Full")};
				Pick(TEXT("Stability"), TEXT("Catches a slide with the brakes. Off is how the Dacia left the factory."), &P::StabilityHelp, Help);
				Pick(TEXT("Countersteer"), TEXT("Turns the wheel into a slide for you. It helps most on a keyboard."), &P::CountersteerHelp, Help);
				Toggle(TEXT("Anti-lock brakes"), TEXT("Keeps the wheels turning under hard braking, so the car still steers."), &P::bAntiLock);
				Toggle(TEXT("Manual gearbox"), TEXT("You change gear. See Controls for the keys."), &P::bManualGearbox);
			}
			if (!IsControls()) Focus = Lines[0].Id;
			else if (Stage->Controls()->Bindings().Num()) Focus = FName(TEXT("key:") + Stage->Controls()->Bindings()[0].Id.ToString());
		}

		/** Keeps the row in hand on the sheet. */
		void Follow(FUi& Ui, float RowTop, float RowTall, float Top, float View)
		{
			if (!bFollow) return;
			const float Pull = Ui.bReducedMotion ? 1 : 0.25f;
			if (RowTop < Top + 60) Scroll -= (Top + 60 - RowTop) * Pull;
			if (RowTop + RowTall > Top + View - 60) Scroll += (RowTop + RowTall - Top - View + 60) * Pull;
		}

		void ResetRow(FUi& Ui, float X, float Y, float Wide, const TCHAR* Label)
		{
			const bool bOn = Ui.Item(TEXT("reset"), X, Y, Wide, 46);
			if (bOn) Ui.Box(X, Y, Wide, 46, UiInk::PrintRed);
			Ui.Frame(X, Y, Wide, 46, 2, UiInk::PrintRed);
			Ui.Text(X + Wide / 2, Y + 31, Label, FUiText(EUiFace::Big, 23, bOn ? UiInk::Cream : UiInk::PrintRed).Centre());
		}

		void PaintLines(FUi& Ui, float X, float Y, float Wide, float Tall)
		{
			const float Pad = 46, Inner = Wide - 2 * Pad;
			const float Step = FMath::Min(66.f, (Tall - 96) / Lines.Num());
			float Pen = Y + 8;
			for (const FLine& Line : Lines)
			{
				const bool bOn = Ui.Item(Line.Id, X + Pad - 18, Pen, Inner + 36, Step - 2, true, true);
				if (bOn)
				{
					Ui.Box(X + Pad - 18, Pen, Inner + 36, Step - 2, Ink(0x142a31));
					Ui.Box(X + Pad - 18, Pen, 5, Step - 2, UiInk::Gold);
				}
				else Ui.Box(X + Pad, Pen + Step - 2, Inner, 1.2f, Ink(0x182f36, 0.22f));
				const FLinearColor Front = bOn ? UiInk::Cream : UiInk::Print;
				const float Middle = Pen + Step / 2 - 1;
				Ui.Fit(X + Pad + 4, Middle + 9, Inner * 0.5f, Line.Label, FUiText(EUiFace::Body, 25, Front));
				const float Rx = X + Pad - 18 + (Inner + 36) * RulerFrom, Rw = (Inner + 36) * (RulerTo - RulerFrom);
				const float Right = X + Pad + Inner - 4;
				if (Line.Get)
				{
					// A wooden ruler with a brass slide.
					const float T = FMath::Clamp(Line.Get(), 0.f, 1.f);
					Ui.Box(Rx, Middle - 3, Rw, 6, Fade(Front, 0.28f));
					Ui.Box(Rx, Middle - 3, Rw * T, 6, bOn ? UiInk::Gold : UiInk::PrintRed);
					for (int32 Mark = 0; Mark <= 10; ++Mark) Ui.Box(Rx + Rw * Mark / 10 - 0.6f, Middle + 7, 1.4f, Mark % 5 ? 5 : 9, Fade(Front, 0.45f));
					Ui.Round(Rx + Rw * T - 7, Middle - 15, 14, 30, 3, bOn ? UiInk::Gold : UiInk::Print);
					Ui.Box(Rx + Rw * T - 1, Middle - 10, 2, 20, bOn ? UiInk::Print : UiInk::Cream);
					Ui.Text(Right, Middle + 9, Line.Value(), FUiText(EUiFace::Big, 27, Front).Right());
				}
				else if (Line.bToggle)
				{
					// Tick the box, as on any form.
					const bool bYes = Line.On();
					Ui.RoundFrame(Right - 32, Middle - 16, 32, 32, 3, 2.4f, Front);
					if (bYes)
					{
						const FVector2f Tick[] = {{Right - 27, Middle - 1}, {Right - 17, Middle + 11}, {Right + 5, Middle - 22}};
						Ui.Stroke(Tick, 5, bOn ? UiInk::Gold : UiInk::Pencil);
					}
					Ui.Text(Right - 48, Middle + 9, bYes ? TEXT("On") : TEXT("Off"), FUiText(EUiFace::Big, 25, Fade(Front, bYes ? 1 : 0.6f)).Right());
				}
				else
				{
					const float Mid = (Rx + Right) / 2;
					Ui.Text(Mid, Middle + 9, Line.Value(), FUiText(EUiFace::Big, 28, Front).Centre());
					Ui.Text(Rx + 6, Middle + 9, TEXT("←"), FUiText(EUiFace::Body, 26, Fade(Front, bOn ? 1 : 0.4f)));
					Ui.Text(Right, Middle + 9, TEXT("→"), FUiText(EUiFace::Body, 26, Fade(Front, bOn ? 1 : 0.4f)).Right());
				}
				Pen += Step;
			}
			ResetRow(Ui, X + Pad, Y + Tall - 70, 300, TEXT("Factory settings"));
		}

		/** What the row does, and a sample where words are not enough. */
		void PaintNote(FUi& Ui, float X, float Y)
		{
			const float Wide = FMath::Min(330.f, Ui.W - X - 40);
			if (Wide < 200) return;
			const FLine* Line = Lines.FindByPredicate([&](const FLine& Each) { return Each.Id == Focus; });
			FString Title, Words;
			if (Line) { Title = Line->Label; Words = Line->Note; }
			else if (IsControls())
			{
				Title = TEXT("Keys");
				Words = TEXT("Choose a box and press the new key. If something in the same group already has it, the two swap. The grey keys always work as well.");
			}
			if (Title.IsEmpty()) return;
			const FUiText Body = Typed(18.5f).Spaced(1.3f);
			const float Tall = 86 + Ui.Block(0, 0, Wide - 52, Words, Body, false) + 26;
			Ui.Push(X + Wide / 2, Y + Tall / 2, 1.6f);
			Sheet(Ui, -Wide / 2, -Tall / 2, Wide, Tall, 90, 1, Ink(0xf6e9b4));
			Ui.Image(TEXT("pushpin"), -20, -Tall / 2 - 16, 40, 40);
			Ui.Fit(-Wide / 2 + 26, -Tall / 2 + 58, Wide - 52, Title, FUiText(EUiFace::Big, 29, UiInk::PrintRed));
			Ui.Block(-Wide / 2 + 26, -Tall / 2 + 76, Wide - 52, Words, Body);
			Ui.Pop();

			const float Py = Y + Tall + 34;
			if (Tabs[Now].Id == TEXT("subtitles"))
			{
				// The very first line of the game, as it will look.
				const float Size = Prefs.SubtitleSize * 0.72f;
				Ui.PushClip(X, Py, Wide, 330);
				Ui.Cover(TEXT("life_line"), X, Py, Wide, 330);
				if (Prefs.bSubtitles)
				{
					const FUiText Romanian = FUiText(EUiFace::Body, 29 * Size, UiInk::White).Spaced(1.24f).Centre(), English = FUiText(EUiFace::Body, 22 * Size, Ink(0xc9d3d0)).Spaced(1.26f).Centre();
					const FString First = TEXT("Suntem la televizor! Zic că avem apă caldă."), Second = TEXT("We’re on TV! They say we’ve got hot water.");
					const float Inner = Wide - 44;
					const float A = Ui.Block(0, 0, Inner, First, Romanian, false), B = Prefs.bEnglish ? Ui.Block(0, 0, Inner, Second, English, false) + 4 : 0, C = Prefs.bSpeakerNames ? 24 * Size + 4 : 0;
					const float Box = A + B + C + 24 * Size, Top = Py + 330 - 14 - Box;
					Ui.Round(X + 12, Top, Wide - 24, Box, 5, Ink(0x0a1214, Prefs.SubtitleBackground));
					const float Halo = Prefs.SubtitleBackground < 0.5f ? 0.85f : 0;
					if (C > 0) Ui.Text(X + Wide / 2, Top + 24 * Size, TEXT("MAMA"), FUiText(EUiFace::Heavy, 15 * Size, UiInk::Gold, 0.13f).Centre());
					Ui.Block(X + 22, Top + 10 * Size + C, Inner, First, Romanian.Haloed(Halo));
					if (B > 0) Ui.Block(X + 22, Top + 10 * Size + C + A + 3, Inner, Second, English.Haloed(Halo));
				}
				Ui.PopClip();
				Ui.Frame(X, Py, Wide, 330, 3, Ink(0xf1e8d0));
			}
			else if (Line && Line->Label == TEXT("Brightness"))
			{
				Ui.Box(X, Py, Wide, 170, UiInk::Black);
				for (int32 At = 0; At < 5; ++At)
				{
					const float Value = 0.004f * FMath::Pow(2.6f, float(At));
					Ui.Disc(X + Wide * (At + 0.5f) / 5, Py + 85, Wide * 0.075f, FLinearColor(Value, Value, Value * 0.9f, 1));
				}
				Ui.Frame(X, Py, Wide, 170, 3, Ink(0xf1e8d0));
			}
			else if (Line && Line->Label == TEXT("Quality")) Ui.Block(X + 4, Py, Wide - 8, UiGraphics::Describe(Prefs), FUiText(EUiFace::Typed, 17, UiInk::Cream).Spaced(1.35f));
		}

		void PaintControls(FUi& Ui, float X, float Y, float Wide, float Tall)
		{
			const float Pad = 46, Inner = Wide - 2 * Pad, View = Tall - 132, Top = Y + 44;
			const float KeyX = X + Pad + Inner * 0.42f, KeyW = Inner * 0.2f, AlsoX = KeyX + KeyW + 14, PadX = X + Pad + Inner * 0.78f, PadW = Inner * 0.22f;
			Ui.Text(KeyX + KeyW / 2, Y + 30, TEXT("KEYBOARD, MOUSE"), Caps(13.5f).Centre());
			Ui.Text(PadX + PadW / 2, Y + 30, TEXT("CONTROLLER"), Caps(13.5f).Centre());
			Ui.PushClip(X + 10, Top, Wide - 20, View);
			const float Row = 48;
			float Pen = Top + 4 - Scroll;
			const float Start = Pen;
			FString Group;
			for (const FAusterityBinding& Each : Stage->Controls()->Bindings())
			{
				if (Each.Group != Group)
				{
					Group = Each.Group;
					Ui.Text(X + Pad, Pen + 44, Upper(Group), Head(29, UiInk::PrintRed));
					Rule(Ui, X + Pad, Pen + 54, Inner, UiInk::PrintRed, 1.6f);
					Pen += 60;
				}
				if (Pen > Top - Row && Pen < Top + View)
				{
					Ui.Fit(X + Pad + 4, Pen + 32, Inner * 0.4f, Each.Label, Copy(22));
					Ui.Box(X + Pad, Pen + Row - 1, Inner, 1.1f, Ink(0x182f36, 0.18f));
				}
				Cell(Ui, FName(TEXT("key:") + Each.Id.ToString()), KeyX, Pen, KeyW, Row, UAusterityControls::KeyName(Each.Key), Top, View);
				if (Each.Spare.IsValid()) Ui.Text(AlsoX, Pen + 31, UAusterityControls::KeyName(Each.Spare), Copy(17, Fade(UiInk::Print, 0.55f)));
				const FString Button = Each.Pad.IsValid() ? (Each.bPadShift ? TEXT("View + ") : TEXT("")) + UAusterityControls::KeyName(Each.Pad) : FString();
				if (Each.Axis.IsNone() || Each.Pad.IsValid()) Cell(Ui, FName(TEXT("pad:") + Each.Id.ToString()), PadX, Pen, PadW, Row, Button, Top, View);
				else Ui.Text(PadX + PadW / 2, Pen + 31, TEXT("Stick"), Copy(17, Fade(UiInk::Print, 0.55f)).Centre());
				Pen += Row;
			}
			const float Total = Pen - Start + 20;
			Ui.PopClip();
			Scroll = FMath::Clamp(Scroll, 0.f, FMath::Max(0.f, Total - View));
			const float Bar = View * View / FMath::Max(Total, View);
			Ui.Round(X + Wide - 22, Top + (View - Bar) * Scroll / FMath::Max(1.f, Total - View), 6, Bar, 3, Ink(0x182f36, 0.45f));
			Ui.WashDown(X + 10, Top + View - 26, Wide - 40, 26, Ink(0xe9dfc3, 0), Ink(0xe9dfc3, 0.9f));
			ResetRow(Ui, X + Pad, Y + Tall - 70, 300, TEXT("Default controls"));
		}

		void Cell(FUi& Ui, FName Id, float X, float Y, float Wide, float Row, const FString& Label, float Top, float View)
		{
			const bool bOn = Ui.Item(Id, X, Y + 3, Wide, Row - 7);
			if (bOn) Follow(Ui, Y, Row, Top, View);
			if (Y < Top - Row || Y > Top + View) return;
			if (bOn) Ui.Box(X, Y + 3, Wide, Row - 7, Ink(0x142a31));
			Ui.Frame(X, Y + 3, Wide, Row - 7, bOn ? 0 : 1.6f, Ink(0x182f36, 0.5f));
			const FUiText Style(EUiFace::Big, 23, bOn ? UiInk::Gold : Label.IsEmpty() ? Ink(0x182f36, 0.4f) : UiInk::Print);
			const FString Shown = Label.IsEmpty() ? TEXT("—") : Label;
			const float Natural = Ui.Measure(Shown, Style);
			Ui.Text(X + Wide / 2, Y + 31, Shown, Style.At(FMath::Min(23.f, 23 * (Wide - 16) / FMath::Max(1.f, Natural))).Centre());
		}

		void PaintListening(FUi& Ui)
		{
			const FAusterityBinding* Which = Stage->Controls()->Find(FName(Listening.ToString().Mid(4)));
			const bool bPad = Listening.ToString().StartsWith(TEXT("pad:"));
			Ui.Box(0, 0, Ui.W, Ui.H, Ink(0x061014, 0.7f));
			Ui.Push(Ui.W / 2, Ui.H / 2, -1);
			Sheet(Ui, -330, -130, 660, 260, 14);
			Ui.Text(0, -74, Upper(Which ? Which->Label : FString()), Caps(18).Centre());
			Ui.Text(0, 0, bPad ? TEXT("PRESS A BUTTON") : TEXT("PRESS A KEY"), Head(68).Centre());
			Ui.Text(0, 50, bPad ? TEXT("on the controller") : TEXT("on the keyboard or the mouse"), Copy(21).Centre());
			Ui.Text(0, 96, TEXT("Esc keeps the old one"), Typed(18, Fade(UiInk::Print, 0.7f)).Centre());
			Ui.Pop();
		}
	};
}

TSharedRef<FUiScreen> UiPages::Settings(FName Tab) { return MakeShared<FSettings>(Tab); }
