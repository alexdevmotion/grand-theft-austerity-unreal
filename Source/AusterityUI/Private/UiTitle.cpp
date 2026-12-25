#include "AusterityData.h"
#include "AusterityEvents.h"
#include "AusteritySave.h"
#include "AusterityState.h"
#include "Dom/JsonObject.h"
#include "Kismet/KismetSystemLibrary.h"
#include "UiMenu.h"
#include "UiPages.h"
#include "UiWorkshop.h"

using namespace UiPrint;

namespace
{
	const FUiText Row(EUiFace::Big, 37, UiInk::Cream, 0.012f);

	struct FEntry
	{
		FName Id;
		FString Label;
		FName Icon;
		FString Note;
	};

	/** The rows of a front page. The chosen one gets a brush stroke that paints itself in. */
	class FRows
	{
	public:
		float Since = 0;
		FName Shown;

		void Look(FName Focus, float Seconds)
		{
			Since += Seconds;
			if (Focus != Shown) { Shown = Focus; Since = 0; }
		}
		float Paint(FUi& Ui, float X, float Y, float Width, float Step, const TArray<FEntry>& Entries, float Size = 37) const
		{
			for (int32 At = 0; At < Entries.Num(); ++At)
			{
				const FEntry& Each = Entries[At];
				const float Top = Y + At * Step;
				const bool bOn = Ui.Item(Each.Id, X, Top, Width, Step - 2);
				if (bOn) UiMenu::Brush(Ui, X - 10, Top - 1, Width + 14, Step + 1, UiInk::Signal, 0.25f + Since / 0.12f);
				Ui.Sprite(Each.Icon, X + 50, Top + Step / 2, 34, 34, 0, bOn ? UiInk::Cream : UiInk::Gold);
				const float Base = Top + Step / 2 + Size * 0.36f;
				const float Used = Ui.Text(X + 98, Base, Upper(Each.Label), bOn ? Row.At(Size) : Row.At(Size).Haloed(0.45f));
				const float Room = Width - 98 - Used - (bOn ? 70 : 30);
				if (!Each.Note.IsEmpty() && Room > 60) Ui.Fit(X + 98 + Used + 22, Base - 2, Room, Each.Note, FUiText(EUiFace::Body, 19, bOn ? Ink(0xffe9c0) : UiInk::Gold).Haloed(bOn ? 0 : 0.5f));
				if (bOn) Ui.Sprite(TEXT("icon_chevron"), X + Width - 40, Top + Step / 2, 30, 30, 0, UiInk::Cream);
			}
			return Y + Entries.Num() * Step;
		}
	};

	/** Small entries in one line: achievements, settings and the rest. */
	void PaintOptions(FUi& Ui, float X, float Y, float Width, const TArray<FEntry>& Entries)
	{
		Ui.WashAcross(X, Y - 34, Width, 1.6f, Ink(0xf7f1e2, 0.42f), Ink(0xf7f1e2, 0.05f));
		const FUiText Style(EUiFace::Narrow, 25, UiInk::Cream, 0.02f);
		float Natural = 0;
		for (const FEntry& Each : Entries) Natural += 40 + Ui.Measure(Upper(Each.Label), Style);
		const float Gap = Entries.Num() > 1 ? FMath::Min(46.f, (Width - Natural) / (Entries.Num() - 1)) : 0;
		float Pen = X;
		for (const FEntry& Each : Entries)
		{
			const float Wide = 40 + Ui.Measure(Upper(Each.Label), Style);
			const bool bOn = Ui.Item(Each.Id, Pen - 12, Y - 22, Wide + 24, 46);
			if (bOn) UiMenu::Brush(Ui, Pen - 16, Y - 24, Wide + 32, 48, UiInk::Signal);
			Ui.Sprite(Each.Icon, Pen + 14, Y, 26, 26, 0, UiInk::Cream);
			Ui.Text(Pen + 38, Y + 9, Upper(Each.Label), Style.Haloed(bOn ? 0 : 0.5f));
			Pen += Wide + Gap;
		}
	}

	class FTitle : public FUiScreen
	{
	public:
		virtual FName Name() const override { return TEXT("title"); }
		virtual bool IsOpaque() const override { return true; }
		virtual bool Pauses() const override { return true; }
		virtual void Open() override
		{
			Saved = UiMenu::SavedStage(*Stage);
			Focus = TEXT("start");
		}
		virtual void Tick(float Seconds) override
		{
			if (Stage->Top() == this) Rows.Look(Focus, Seconds);
			// A campaign can appear while the title is up, from a cloud restore or a deleted file.
			if (Stage->Top() == this && FMath::FloorToInt(Age) != FMath::FloorToInt(Age - Seconds)) Saved = UiMenu::SavedStage(*Stage);
		}

		virtual void Activate(FName Id) override
		{
			if (Age < 0.3f || Stage->IsTravelling()) return;
			Stage->Cue(TEXT("key"));
			if (Id == TEXT("start"))
			{
				if (Saved.IsEmpty()) Stage->Travel(TEXT("Start=story"));
				else Stage->Travel(TEXT("Start=continue"));
			}
			else if (Id == TEXT("new"))
				Stage->Show(UiMenu::Ask(TEXT("Start over?"), FString::Printf(TEXT("Your story is at “%s”. The next checkpoint of a new one takes its place."), *UiMenu::StageTitle(Saved)),
					TEXT("Start a new story"), [Stage = Stage] { Stage->Travel(TEXT("Start=story")); }));
			else if (Id == TEXT("lifeMenu") || Id == TEXT("nightMenu") || Id == TEXT("streetJobs") || Id == TEXT("garage")) Stage->Show(UiPages::Chooser(Id));
			else if (Id == TEXT("achievements")) Stage->Show(UiMenu::Medals());
			else if (Id == TEXT("controls")) Stage->Show(UiPages::Settings(TEXT("controls")));
			else if (Id == TEXT("settings")) Stage->Show(UiPages::Settings());
			else if (Id == TEXT("credits")) Stage->Show(UiMenu::Credits());
			else if (Id == TEXT("quit")) Quit();
		}
		virtual void Back() override { Quit(); }

		virtual void Paint(FUi& Ui) override
		{
			const FName Key = TEXT("key_apometru");
			// A very wide window crops the road, never Ilie's eyes. A tall one crops the neighbours before the meter meets the name.
			const FVector2f Focus0(FMath::Lerp(0.25f, 0.62f, UiMath::Ramp(Ui.W / Ui.H, 1.55f, 1.77f)), FMath::Lerp(0.28f, 0.02f, UiMath::Ramp(Ui.W / Ui.H, 1.8f, 2.2f)));
			// It breathes, slowly. The beacon on the Miliția's roof does not.
			const float Zoom = Ui.bReducedMotion ? 1.f : 1.018f + 0.018f * FMath::Sin(Ui.Time * 0.12);
			Ui.Cover(Key, 0, 0, Ui.W, Ui.H, UiInk::White, Focus0, Zoom);
			const FVector2f Natural = Ui.Art.Size(Key);
			if (Natural.X > 0)
			{
				const float Fit = FMath::Max(Ui.W / Natural.X, Ui.H / Natural.Y) * Zoom;
				const auto On = [&](float U, float V)
				{
					return FVector2f((U * Natural.X * Fit) - (Natural.X * Fit - Ui.W) * Focus0.X, (V * Natural.Y * Fit) - (Natural.Y * Fit - Ui.H) * Focus0.Y);
				};
				const FVector2f Beacon = On(0.3787f, 0.785f);
				const float Beat = Ui.bReducedMotion ? 0.5f : FMath::Pow(FMath::Max(0.f, FMath::Sin(float(Ui.Time) * 5.2f)), 6.f);
				Ui.Glow(Beacon.X, Beacon.Y, 150 + 90 * Beat, Ink(0x3f86ff, 0.25f + 0.65f * Beat));
				// A drop that has been falling since 1989.
				if (!Ui.bReducedMotion)
				{
					const float Fall = FMath::Frac(float(Ui.Time) / 2.6f) * 2.6f;
					const FVector2f Spout = On(0.6225f, 0.485f);
					const float Y = Spout.Y + 520 * Fall * Fall;
					if (Fall > 0.05f && Y < Ui.H * 0.63f) Ui.Sprite(TEXT("icon_drop"), Spout.X, Y, 17, 22, 0, Ink(0xcdf0ff, 0.85f));
				}
			}
			Ui.WashAcross(0, 0, Ui.W * 0.3f, Ui.H, Ink(0x061014, 0.86f), Ink(0x061014, 0.6f));
			Ui.WashAcross(Ui.W * 0.3f, 0, Ui.W * 0.24f, Ui.H, Ink(0x061014, 0.6f), Ink(0x061014, 0));
			if (!Ui.bReducedMotion)
				for (int32 At = 0; At < 34; ++At)
				{
					// Ash or snow. It is Bucharest, it could be either.
					const float Speed = 16 + UiMath::Hash(At) * 34, Depth = 0.4f + UiMath::Hash(At + 50);
					const float X = FMath::Frac(UiMath::Hash(At + 9) + float(Ui.Time) * 0.004f * Depth + 0.012f * FMath::Sin(float(Ui.Time) * 0.4f + At)) * Ui.W;
					const float Y = FMath::Frac(UiMath::Hash(At + 77) + float(Ui.Time) * Speed / 1400) * Ui.H;
					Ui.Disc(X, Y, 1.2f + Depth * 1.5f, Ink(0xfff1d8, 0.16f + 0.3f * UiMath::Hash(At + 5)));
				}

			const float In = Entered(0.5f);
			const float Left = 104 - (1 - In) * 60;
			Ui.PushFade(In);
			UiMenu::Masthead(Ui, Left, 76, TEXT("BUCUREȘTI  ——  ") + Upper(UiJson::Str(UiMenu::Words(), TEXT("dateline"))));
			Ui.Image(TEXT("logo"), Left - 8, 100, 680, 376);
			TArray<FEntry> List;
			if (Saved.IsEmpty()) List.Add({TEXT("start"), TEXT("New story"), TEXT("icon_start"), FString()});
			else
			{
				List.Add({TEXT("start"), TEXT("Continue"), TEXT("icon_start"), Saved == TEXT("free") ? FString(TEXT("Free roam")) : UiMenu::StageTitle(Saved)});
				List.Add({TEXT("new"), TEXT("New story"), TEXT("icon_new"), FString()});
			}
			List.Append({
				{TEXT("lifeMenu"), TEXT("București ’89"), TEXT("icon_lifemenu"), FString()},
				{TEXT("nightMenu"), TEXT("After dark"), TEXT("icon_nightmenu"), FString()},
				{TEXT("garage"), TEXT("Garage"), TEXT("icon_garage"), FString()},
				{TEXT("streetJobs"), TEXT("Street jobs"), TEXT("icon_streetjobs"), FString()},
			});
			const float Step = List.Num() > 5 ? 62 : 72;
			Rows.Paint(Ui, Left, 482, 610, Step, List, List.Num() > 5 ? 34 : 37);
			PaintOptions(Ui, Left, 916, 780, {
				{TEXT("achievements"), TEXT("Achievements"), TEXT("icon_achievements")}, {TEXT("controls"), TEXT("Controls"), TEXT("icon_controls")},
				{TEXT("settings"), TEXT("Settings"), TEXT("icon_settings")}, {TEXT("credits"), TEXT("Credits"), TEXT("icon_credits")}, {TEXT("quit"), TEXT("Quit"), TEXT("icon_quit")},
			});
			Ui.PopFade();
			UiMenu::Telejurnal(Ui, Headline(), Rows.Since, {{TEXT("=Enter|A"), TEXT("SELECT")}, {TEXT("=↑ ↓|↑ ↓"), TEXT("NAVIGATE")}});
		}

	private:
		FString Saved;
		FRows Rows;

		FString Headline() const
		{
			const FName On = Rows.Shown;
			if (On == TEXT("start") && !Saved.IsEmpty()) return UiMenu::Bulletin(*Stage, Saved);
			if (On == TEXT("credits")) return TEXT("Oamenii de mai jos au lucrat. Restul au semnat condica.");
			if (On == TEXT("quit")) return TEXT("Emisia se încheie. Vă rugăm să stingeți lumina și pe scară.");
			return UiJson::Str(UiJson::Obj(UiMenu::Words(), TEXT("headlines")), *On.ToString(), UiJson::Str(UiJson::Obj(UiMenu::Words(), TEXT("headlines")), TEXT("start")));
		}
		void Quit()
		{
			Stage->Show(UiMenu::Ask(TEXT("Leave the city?"), TEXT("Your story is saved at every checkpoint. The hot water is not."), TEXT("Quit the game"), [Stage = Stage]
			{
				UKismetSystemLibrary::QuitGame(Stage->Player(), Stage->Player(), EQuitPreference::Quit, false);
			}));
		}
	};

	/** București ’89, After dark and Street jobs: a numbered list over the picture of the place. */
	class FChooser : public FUiScreen
	{
	public:
		explicit FChooser(FName InKind) : Kind(InKind)
		{
			const auto Words = [](const UiJson::FObject& From, const TCHAR* Field) { return UiJson::Str(From, Field); };
			if (Kind == TEXT("lifeMenu"))
			{
				const TCHAR* Sides[] = {TEXT("Food queues"), TEXT("Factory work"), TEXT("Shops & papers"), TEXT("Winter feast"), TEXT("Black Sea"), TEXT("Rally & hiking")};
				Heading = TEXT("BUCUREȘTI");
				Year = TEXT("’89");
				Over = TEXT("ROMÂNIA  /  1989");
				bResume = true;
				for (const UiJson::FObject& Each : UiMenu::List(TEXT("outings")))
				{
					const FString Id = Words(Each, TEXT("id"));
					const UiJson::FObject Help = UiJson::Obj(UiMenu::Words(), TEXT("help"));
					Places.Add({Id, Words(Each, TEXT("title")), Sides[Places.Num() % 6], Words(Each, TEXT("location")), Words(Each, TEXT("label")), Words(Each, TEXT("guide")), UiJson::Str(Help, *Id), FName(TEXT("life_") + Id)});
				}
			}
			else if (Kind == TEXT("nightMenu"))
			{
				Heading = TEXT("AFTER DARK");
				Over = TEXT("BUCUREȘTI 2039  /  DUPĂ ORA 22");
				bUpright = true;
				for (const UiJson::FObject& Each : UiMenu::List(TEXT("night")))
				{
					FPlace& Place = Places.Add_GetRef({Words(Each, TEXT("id")), Words(Each, TEXT("title")), Words(Each, TEXT("sport")), Words(Each, TEXT("site")), Words(Each, TEXT("title")), Words(Each, TEXT("sub")), FString(), FName(TEXT("night_") + Words(Each, TEXT("id")))});
					Place.Label = Words(Each, TEXT("sport"));
				}
			}
			else
			{
				Heading = TEXT("STREET JOBS");
				Over = TEXT("PLANUL CINCINAL  /  2036 – 2040");
				bUpright = true;
				for (const UiJson::FObject& Each : UiMenu::List(TEXT("jobs")))
				{
					FPlace& Place = Places.Add_GetRef({Words(Each, TEXT("id")), Words(Each, TEXT("name")), Words(Each, TEXT("type")), TEXT("Planul cincinal"), Words(Each, TEXT("name")), Words(Each, TEXT("brief")), Words(Each, TEXT("start")), FName(TEXT("job_") + Words(Each, TEXT("id"))), Words(Each, TEXT("scrap"))});
					Place.Style = UiJson::Num(Each, TEXT("style"), -1);
				}
			}
		}
		virtual FName Name() const override { return TEXT("chooser"); }
		virtual bool IsOpaque() const override { return true; }
		virtual bool Pauses() const override { return true; }
		virtual void Back() override { Stage->Close(this); }
		virtual void Open() override
		{
			// The last day of 1989 waits where it was left.
			const UAusteritySave* Save = Stage->Save();
			if (Save) Tally(*Save);
			const FString Left = bResume && Save ? UiJson::Str(Save->Section(EAusteritySlot::Outing, TEXT("life")), TEXT("route")) : FString();
			const FPlace* Was = Places.FindByPredicate([&](const FPlace& Each) { return Each.Id == Left; });
			if (!Was || Left.IsEmpty()) return;
			FPlace Again = *Was;
			Again.Id = TEXT("resume");
			Again.Side = TEXT("Continue");
			Again.Help = TEXT("Your lei, your bag and your place in line are as you left them. Any other start begins a new day.");
			Places.Insert(Again, 0);
		}
		virtual bool Key(const FKey& Key, bool bRepeat) override
		{
			if (bRepeat || (Key != EKeys::G && Key != EKeys::Gamepad_FaceButton_Left) || Places[Shown].Style < 0) return false;
			Stage->Cue(TEXT("key"));
			Stage->Show(UiPages::CarFor(FName(Places[Shown].Id), Places[Shown].Title, Places[Shown].Style));
			return true;
		}
		virtual void Activate(FName Id) override
		{
			if (Age < 0.25f || Stage->IsTravelling()) return;
			Stage->Cue(TEXT("stamp"));
			if (Id == TEXT("resume")) Stage->Travel(TEXT("Start=outing"));
			else Stage->Travel(FString::Printf(TEXT("Start=%s?Outing=%s"), Kind == TEXT("lifeMenu") ? TEXT("outing") : Kind == TEXT("nightMenu") ? TEXT("night") : TEXT("job"), *Id.ToString()));
		}
		virtual void Tick(float Seconds) override
		{
			Since += Seconds;
			const int32 Now = Places.IndexOfByPredicate([&](const FPlace& Each) { return FName(Each.Id) == Focus; });
			if (Now >= 0 && Now != Shown)
			{
				Before = Places[Shown].Picture;
				Shown = Now;
				Since = 0;
			}
		}

		virtual void Paint(FUi& Ui) override
		{
			const FPlace& Now = Places[Shown];
			if (!bUpright) UiMenu::Backdrop(Ui, Now.Picture, Before, Since);
			else
			{
				// Tall posters: one pasted up large, the wall behind it dark.
				Board(Ui);
				Ui.Cover(Now.Picture, 0, 0, Ui.W, Ui.H, Ink(0xffffff, 0.2f), FVector2f(0.5f, 0.3f));
				Ui.WashAcross(0, 0, Ui.W * 0.6f, Ui.H, Ink(0x081418, 0.96f), Ink(0x081418, 0.35f));
				const FVector2f Size = Ui.Art.Size(Now.Picture);
				const float High = 880, Wide = Size.Y > 0 ? High * Size.X / Size.Y : 600;
				const float Land = Ui.bReducedMotion ? 1 : UiMath::EaseOut(Since / 0.35f);
				const float X = Ui.W - FMath::Max(120.f, (Ui.W - 860 - Wide) * 0.5f) - Wide / 2, Y = Ui.H / 2 - 6;
				if (!Before.IsNone() && Land < 1) Ui.Sprite(Before, X, Y, Wide, High, 1.4f);
				Ui.PushFade(Land);
				Ui.Push(X, Y + (1 - Land) * 60, (Shown % 2 ? -1.3f : 1.4f) + (1 - Land) * 5);
				Ui.Shadow(-Wide / 2 - 12, -High / 2 - 12, Wide + 24, High + 24, 40, 0.8f);
				Ui.Box(-Wide / 2 - 12, -High / 2 - 12, Wide + 24, High + 24, Ink(0xf1e8d0));
				Ui.Image(Now.Picture, -Wide / 2, -High / 2, Wide, High);
				Ui.Sprite(TEXT("tape"), -Wide / 2 + 20, -High / 2, 150, 48, -38);
				Ui.Sprite(TEXT("tape"), Wide / 2 - 20, -High / 2, 150, 48, 40);
				if (Now.bDone)
				{
					const FString Seal = bHero && Now.Id == TEXT("rally") ? TEXT("Erou al volanului") : TEXT("Recuperat");
					Ui.Round(-190, High / 2 - 142, 380, 92, 4, Ink(0xf1e8d0, 0.94f));
					Stamp(Ui, 0, High / 2 - 96, Seal, bHero && Now.Id == TEXT("rally") ? 38 : 50, -3, Since);
				}
				Ui.Pop();
				Ui.PopFade();
			}

			const float In = Entered(0.35f), Left = 104 - (1 - In) * 60, Wide = 690;
			Ui.PushFade(In);
			UiMenu::Masthead(Ui, Left, 74, Over);
			const float Used = Ui.Text(Left - 4, 206, Heading, Head(118, UiInk::Cream).Haloed(0.4f));
			if (!Year.IsEmpty()) Ui.Text(Left + Used + 18, 206, Year, Head(118, UiInk::Gold).Haloed(0.4f));
			int32 Have = 0;
			for (const FPlace& Each : Places) Have += Each.bDone;
			if (Have)
			{
				Ui.Text(Left + Wide, 176, FString::Printf(TEXT("%02d / %02d"), Have, Places.Num()), Head(54, UiInk::Gold).Right().Haloed(0.4f));
				Ui.Text(Left + Wide, 203, Have == Places.Num() ? TEXT("FLEET UNLOCKED") : TEXT("ANNEXES RECOVERED"), Caps(14, UiInk::Cream).Right());
			}
			const float Step = Places.Num() > 6 ? 63 : 74, Mid = Step / 2;
			float Y = 250;
			for (int32 At = 0; At < Places.Num(); ++At, Y += Step)
			{
				const bool bOn = Ui.Item(FName(Places[At].Id), Left - 18, Y, Wide + 18, Step - 2) || (At == Shown && Focus.IsNone());
				if (bOn) Ui.Box(Left - 18, Y, Wide + 18, Step - 2, UiInk::Gold);
				else Ui.Box(Left, Y + Step - 2, Wide, 1.4f, Ink(0xf7f1e2, 0.28f));
				const FLinearColor Front = bOn ? UiInk::Night : UiInk::Cream;
				Ui.Text(Left + 4, Y + Mid + 7, FString::Printf(TEXT("%02d"), At + 1), FUiText(EUiFace::Heavy, 20, bOn ? Front : UiInk::Gold));
				Ui.Text(Left + 52, Y + Mid + 13, Upper(Places[At].Title), FUiText(EUiFace::Big, 40, Front, 0.01f).Haloed(bOn ? 0 : 0.4f));
				Ui.Text(Left + Wide - 18, Y + Mid + 6, Upper(Places[At].Side), FUiText(EUiFace::Heavy, 15, Front, 0.09f).Right());
			}
			Y += 34;
			Ui.Text(Left, Y + 14, Upper(Now.Area), FUiText(EUiFace::Heavy, 18, UiInk::Gold, 0.11f));
			if (!Now.Best.IsEmpty()) Ui.Text(Left + Wide - 18, Y + 14, TEXT("Best  ") + Now.Best, FUiText(EUiFace::Typed, 24, UiInk::Gold).Right().Haloed(0.4f));
			Ui.Text(Left, Y + 56, Upper(Now.Label), Head(38, UiInk::Cream));
			Y += 74;
			Y += Ui.Block(Left, Y, Wide - 20, Now.Guide, FUiText(EUiFace::Body, 22).Spaced(1.32f).Haloed(0.4f)) + 10;
			if (!Now.Help.IsEmpty()) Y += Ui.Block(Left, Y, Wide - 20, Now.Help, FUiText(EUiFace::Body, 19, Ink(0xf7f1e2, 0.78f)).Spaced(1.32f).Haloed(0.4f)) + 10;
			if (!Now.Scrap.IsEmpty() && Y < Ui.H - 220) Ui.Block(Left, Y + 8, Wide - 20, Now.Scrap, FUiText(EUiFace::Typed, 18, Ink(0xffe0a0, 0.9f)).Spaced(1.3f));
			Ui.PopFade();
			TArray<FHint> Keys = {Arrows(TEXT("Choose")), {TEXT("=Enter|A"), TEXT("Go")}};
			if (Now.Style >= 0) Keys.Add({TEXT("=G|X"), TEXT("Change car")});
			Keys.Add(BackOut(TEXT("Back")));
			Hints(Ui, Left, Ui.H - 50, Keys, FUiText(EUiFace::Body, 19).Haloed(0.5f));
		}

	private:
		struct FPlace
		{
			FString Id, Title, Side, Area, Label, Guide, Help;
			FName Picture;
			FString Scrap, Best;
			bool bDone = false;
			/** The car the job lends, below zero when the work is done on foot. */
			int32 Style = -1;
		};

		/** Best times, and which annexes of the plan have been recovered. */
		void Tally(const UAusteritySave& Save)
		{
			const bool bNight = Kind == TEXT("nightMenu");
			if (!bNight && Kind != TEXT("streetJobs")) return;
			const UiJson::FObject Archive = bNight ? nullptr : UiJson::Obj(Save.Section(EAusteritySlot::Profile, TEXT("plan")), TEXT("archive"));
			const UiJson::FObject Bests = bNight ? UiJson::FObject(Save.Section(EAusteritySlot::Profile, TEXT("night"))) : UiJson::Obj(Archive, TEXT("best"));
			const TArray<FString> Done = UiJson::Strings(Archive, TEXT("done"));
			for (FPlace& Place : Places)
			{
				Place.bDone = Done.Contains(Place.Id);
				if (Place.bDone) Place.Side = TEXT("Recovered");
				const double Best = UiJson::Num(Bests, *Place.Id);
				if (Best <= 0) continue;
				const int32 Ticks = FMath::RoundToInt32(Best * 100);
				Place.Best = bNight ? FString::Printf(TEXT("%d:%02d.%02d"), Ticks / 6000, Ticks / 100 % 60, Ticks % 100)
					: Place.Id == TEXT("power") ? FString::Printf(TEXT("%.0f turns"), Best)
					: Place.Id == TEXT("taxi") ? FString::Printf(TEXT("%.0f lei"), Best) : FString::Printf(TEXT("%.2f s"), Best);
				bHero |= Place.Id == TEXT("rally") && Best < 57;
			}
		}

		FName Kind;
		FString Heading, Year, Over;
		bool bUpright = false, bResume = false, bHero = false;
		TArray<FPlace> Places;
		int32 Shown = 0;
		FName Before;
		float Since = 100;
	};

	/** Autobaza: every registration the city has on file, with its technical sheet. */
	class FGarage : public FUiScreen
	{
	public:
		FGarage() = default;
		/** With somewhere to be, there is only a car to choose. */
		FGarage(FName InJob, const FString& InErrand, int32 InSuggested) : Job(InJob), Errand(InErrand), Suggested(InSuggested) {}
		virtual FName Name() const override { return TEXT("garage"); }
		virtual bool IsOpaque() const override { return true; }
		/** The room behind the list is really there, once a car stands in it. */
		virtual bool ShowsWorld() const override { return Workshop.IsValid(); }
		virtual bool Pauses() const override { return true; }
		virtual void Back() override { Stage->Close(this); }
		virtual void Closed() override { Workshop.Reset(); }
		virtual void Open() override
		{
			const UiJson::FObject Fleet = AusterityData::Load(TEXT("vehicles/fleet.json"));
			const TArray<UiJson::FObject> Known = UiJson::List(Fleet, TEXT("vehicles"));
			const UiJson::FObject Meshes = UiJson::Obj(AusterityData::Load(TEXT("vehicles/meshes.json")), TEXT("cars"));
			for (const UiJson::FObject& Each : UiMenu::List(TEXT("garage")))
			{
				FCar& Car = Cars.AddDefaulted_GetRef();
				Car.Style = UiJson::Num(Each, TEXT("style"));
				Car.Name = UiJson::Str(Each, TEXT("name"));
				Car.Kind = UiJson::Str(Each, TEXT("kind"));
				Car.Note = UiJson::Str(Each, TEXT("note"));
				Car.Item = FName(*FString::Printf(TEXT("car%d"), Cars.Num()));
				if (const UiJson::FObject* Sheet = Known.FindByPredicate([&](const UiJson::FObject& One) { return int32(UiJson::Num(One, TEXT("style"), -1)) == Car.Style; })) 
				{
					Car.Sheet = *Sheet;
					if (const UiJson::FObject Size = UiJson::Obj(UiJson::Obj(Meshes, *UiJson::Str(Car.Sheet, TEXT("mesh"))), TEXT("size")))
					{
						Car.Length = UiJson::Num(Size, TEXT("d"), Car.Length);
						Car.Tall = UiJson::Num(Size, TEXT("height"), Car.Tall);
						Car.bHeavy = UiJson::Flag(Size, TEXT("heavy"));
					}
				}
			}
			if (Job.IsNone()) Modes = UiJson::Strings(UiMenu::Words(), TEXT("drives"));
			if (Cars.Num())
			{
				Shown = FMath::Max(0, Cars.IndexOfByPredicate([&](const FCar& Each) { return Each.Style == Suggested; }));
				Focus = Cars[Shown].Item;
			}
			Workshop = FUiWorkshop::Open(Stage->Player());
			Present();
		}
		virtual bool Key(const FKey& Key, bool bRepeat) override
		{
			if (bRepeat) return false;
			if (Key == EKeys::F || Key == EKeys::Gamepad_LeftTrigger) { Jump(16, 22); return true; }
			if (Key == EKeys::C || Key == EKeys::Gamepad_RightTrigger) { Jump(22, Cars.Num()); return true; }
			if (!Workshop) return false;
			if (Key == EKeys::D || Key == EKeys::Gamepad_FaceButton_Left) { Workshop->ToggleDoor(); Stage->Cue(TEXT("tick")); return true; }
			if (Key == EKeys::X || Key == EKeys::Gamepad_FaceButton_Top) { Workshop->ToggleDamage(); Stage->Cue(TEXT("tick")); return true; }
			return false;
		}
		virtual void Drag(FVector2f By) override { if (Workshop) Workshop->Turn(By.X * 0.3f, By.Y * 0.15f); }
		virtual void Sticks(FVector2f Left, FVector2f Right, float Seconds) override { if (Workshop && Right.Size() > 0.15f) Workshop->Turn(-Right.X * 130 * Seconds, Right.Y * 40 * Seconds); }
		virtual void Activate(FName Id) override
		{
			if (Age < 0.25f || Stage->IsTravelling() || !Cars.IsValidIndex(Shown)) return;
			Stage->Cue(TEXT("stamp"));
			if (!Job.IsNone()) Stage->Travel(FString::Printf(TEXT("Start=job?Outing=%s?Style=%d"), *Job.ToString(), Cars[Shown].Style));
			else if (OnCourse()) Stage->Travel(FString::Printf(TEXT("Start=course?Style=%d"), Cars[Shown].Style));
			else Stage->Travel(FString::Printf(TEXT("Start=garage?Style=%d?Mode=%s"), Cars[Shown].Style, Modes.IsValidIndex(Mode) ? *Modes[Mode] : TEXT("Sunset")));
		}
		virtual void Adjust(FName Id, int32 Step) override { Page(Step); }
		virtual void Page(int32 Step) override
		{
			if (!Modes.Num()) return;
			Mode = (Mode + Step + Modes.Num()) % Modes.Num();
			Stage->Cue(TEXT("tick"));
		}
		virtual void Tick(float Seconds) override
		{
			Since += Seconds;
			const int32 Now = Cars.IndexOfByPredicate([&](const FCar& Each) { return Each.Item == Focus; });
			if (Now >= 0 && Now != Shown) { Shown = Now; Since = 0; bStale = true; }
			// Holding the arrow runs down the list. The car is fetched where it stops.
			if (bStale && Since > 0.14f) Present();
			if (Workshop) Workshop->Tick(Seconds, Stage->IsReduced());
			const float To = FMath::Clamp((Shown - 5) * 54.f, 0.f, FMath::Max(0.f, Cars.Num() * 54.f - 700));
			Scroll = Stage->IsReduced() ? To : FMath::FInterpTo(Scroll, To, Seconds, 12);
		}
		virtual void Wheel(float Notches) override
		{
			if (Workshop && Pointing > 720) { Workshop->Zoom(-Notches * 0.08f); return; }
			if (Cars.Num()) Focus = Cars[FMath::Clamp(Shown - FMath::RoundToInt(Notches), 0, Cars.Num() - 1)].Item;
		}

		virtual void Paint(FUi& Ui) override
		{
			Pointing = Ui.Pointer.X;
			// With the real car behind it the sheet moves aside.
			const float Small = Workshop ? 0.64f : 1;
			const float Side = Workshop ? Ui.W - 760 * Small - 56 : Ui.W - 760 - FMath::Max(80.f, (Ui.W - 1560) * 0.35f);
			const float Centre = (500 + Side) / 2;
			if (Workshop)
			{
				Workshop->Aim((Centre - Ui.W / 2) / (Ui.W / 2), Ui.W / Ui.H, (Side - 500) / Ui.W);
				const float Dark = 1 - Entered(0.45f, 0.25f);
				if (Dark > 0) Ui.Box(0, 0, Ui.W, Ui.H, Ink(0x081418, Dark));
				Ui.WashAcross(0, 0, 760, Ui.H, Ink(0x081418, 0.88f), Ink(0x081418, 0));
				Ui.WashDown(0, Ui.H - 190, Ui.W, 190, Ink(0x081418, 0), Ink(0x081418, 0.8f));
			}
			else if (!bLeaving)
			{
				Ui.Box(0, 0, Ui.W, Ui.H, Ink(0x10181a));
				Ui.Cover(TEXT("night_circuit"), 0, 0, Ui.W, Ui.H, Ink(0xffffff, 0.24f), FVector2f(0.5f, 0.62f));
				Ui.WashAcross(0, 0, Ui.W, Ui.H, Ink(0x081418, 0.9f), Ink(0x081418, 0.25f));
			}
			const float In = Entered(0.35f), Left = 104 - (1 - In) * 60, Wide = Workshop ? 400 : 600;
			Ui.PushFade(In);
			UiMenu::Masthead(Ui, Left, 74, TEXT("AUTOBAZA  /  EVIDENȚA VEHICULELOR"));
			Ui.Text(Left - 3, 192, TEXT("GARAGE"), Head(108, UiInk::Cream));
			Ui.PushClip(Left - 20, 226, Wide + 40, 702);
			for (int32 At = 0; At < Cars.Num(); ++At)
			{
				const float Y = 228 + At * 54 - Scroll;
				if (Y < 160 || Y > 940) continue;
				const bool bOn = Ui.Item(Cars[At].Item, Left - 16, Y, Wide + 16, 52, true, true);
				if (bOn) Ui.Box(Left - 16, Y, Wide + 16, 52, UiInk::Gold);
				const FLinearColor Front = bOn ? UiInk::Night : UiInk::Cream;
				Ui.Text(Left, Y + 34, FString::Printf(TEXT("%02d"), At + 1), FUiText(EUiFace::Heavy, 18, bOn ? Front : UiInk::Gold));
				Ui.Fit(Left + 46, Y + 37, Wide - 60, Cars[At].Name, FUiText(EUiFace::Big, 29, Front).Haloed(bOn ? 0 : 0.4f));
			}
			Ui.PopClip();
			if (Cars.IsValidIndex(Shown))
			{
				Ui.Push(Side, Workshop ? 210 : 96, 0, Small);
				PaintSheet(Ui, 0, 0, Cars[Shown]);
				Ui.Pop();
				if (Workshop) PaintNote(Ui, Centre, Ui.H - 128, Cars[Shown]);
			}
			Ui.PopFade();
			TArray<FHint> Keys = {Arrows(TEXT("Choose"))};
			if (Modes.Num()) Keys.Add({TEXT("=← →|LB RB"), TEXT("Drive")});
			Keys.Add({TEXT("=Enter|A"), TEXT("Take the keys")});
			if (Workshop)
			{
				Keys.Add({TEXT("=Mouse|RS"), TEXT("Walk round it")});
				Keys.Add({TEXT("=D|X"), Workshop->IsDoorOpen() ? TEXT("Shut the door") : TEXT("Open the door")});
				Keys.Add({TEXT("=X|Y"), Workshop->IsDamaged() ? TEXT("Repair it") : TEXT("Damage it")});
			}
			Keys.Add({TEXT("=F|LT"), Shown >= 16 && Shown < 22 ? TEXT("To the top") : TEXT("Fast cars")});
			Keys.Add({TEXT("=C|RT"), Shown >= 22 ? TEXT("To the top") : TEXT("Classics")});
			Keys.Add(BackOut(TEXT("Back")));
			Hints(Ui, Left, Ui.H - 50, Keys, FUiText(EUiFace::Body, 19).Haloed(0.5f));
		}

	private:
		struct FCar
		{
			int32 Style = 0;
			FString Name, Kind, Note;
			float Length = 4.3f, Tall = 1.4f;
			bool bHeavy = false;
			FName Item;
			UiJson::FObject Sheet;
		};
		FName Job;
		FString Errand;
		int32 Suggested = 0;
		TArray<FCar> Cars;
		TUniquePtr<FUiWorkshop> Workshop;
		bool bStale = false;
		float Pointing = 0;
		TArray<FString> Modes;
		/** The fourth choice is a yard of its own, not a drive through the city. */
		bool OnCourse() const { return Modes.IsValidIndex(Mode) && Modes[Mode] == TEXT("Poligonul"); }

		/** To the fast ones or the old ones, and home again from among them. */
		void Jump(int32 First, int32 End)
		{
			const int32 To = Shown >= First && Shown < End ? 0 : First;
			if (Cars.IsValidIndex(To)) Focus = Cars[To].Item;
			Stage->Cue(TEXT("tick"));
		}

		void Present()
		{
			bStale = false;
			if (!Workshop || !Cars.IsValidIndex(Shown)) return;
			const FCar& Car = Cars[Shown];
			if (!Workshop->Show(Car.Style, Car.Length, Car.Tall, Car.bHeavy)) Workshop.Reset();
			Stage->Settle();
		}

		/** What the last owner wrote in the logbook. */
		void PaintNote(FUi& Ui, float X, float Y, const FCar& Car)
		{
			const FUiText Hand(EUiFace::Hand, 31, UiInk::Cream);
			Ui.Text(X, Y - 34, Upper(Car.Kind), Caps(15, UiInk::Gold).Centre().Haloed(0.6f));
			Ui.Fit(X, Y + 4, 760, Car.Note, Hand.Centre().Haloed(0.6f));
		}
		int32 Shown = 0, Mode = 0;
		float Since = 100;

		void PaintSheet(FUi& Ui, float X, float Y, const FCar& Car)
		{
			constexpr float Wide = 760, Tall = 856, Pad = 46;
			const float Inner = Wide - 2 * Pad;
			const UiJson::FObject Facts = UiJson::Obj(Car.Sheet, TEXT("facts")), Tuned = UiJson::Obj(Car.Sheet, TEXT("tuned"));
			const float Flip = Ui.bReducedMotion ? 1 : UiMath::EaseOut(Since / 0.25f);
			Ui.Push(X + Wide / 2, Y + Tall / 2, 0.7f);
			Ui.Push(-Wide / 2, -Tall / 2);
			Pile(Ui, 0, 0, Wide, Tall, 3, Shown);
			Sheet(Ui, 0, 0, Wide, Tall, Car.Style + 2);
			Ui.PushFade(Flip);
			Ui.Text(Pad, 58, TEXT("I.D.M.S.  /  FIȘĂ TEHNICĂ"), Caps(15));
			Ui.Text(Wide - Pad, 58, FString::Printf(TEXT("NR. %04d"), 1100 + Car.Style * 37), Caps(15).Right());
			Rule(Ui, Pad, 74, Inner, UiInk::PrintRed, 2);
			Ui.Fit(Pad, 146, Inner, Upper(Car.Name), Head(68));
			const auto Line = [&](float At, const TCHAR* Name, const TCHAR* English, const FString& Value)
			{
				const float Used = Ui.Text(Pad, At, Name, Typed(20));
				const float Gloss = Ui.Text(Pad + Used + 10, At, English, Copy(16, Fade(UiInk::Print, 0.6f)));
				const float Sum = Ui.Text(Wide - Pad, At, Value, FUiText(EUiFace::Big, 27, UiInk::Print).Right());
				Leader(Ui, Pad + Used + Gloss + 22, At - 3, Inner - Used - Gloss - Sum - 36, Ink(0x182f36, 0.45f));
			};
			const float Kw = UiJson::Num(Facts, TEXT("power_kw"));
			const FString Drive = UiJson::Str(Facts, TEXT("drive"));
			const int32 Gears = UiJson::Numbers(Facts, TEXT("gears")).Num();
			const float Mass = UiJson::Num(Facts, TEXT("kerb_kg"));
			Line(196, TEXT("Putere"), TEXT("Power"), FString::Printf(TEXT("%d CP  /  %d kW"), FMath::RoundToInt32(Kw * 1.35962f), FMath::RoundToInt32(Kw)));
			Line(234, TEXT("Cuplu"), TEXT("Torque"), FString::Printf(TEXT("%d Nm  /  %s rpm"), FMath::RoundToInt32(UiJson::Num(Facts, TEXT("torque_nm"))), *UiMath::Lei(UiJson::Num(Facts, TEXT("torque_rpm")))));
			Line(272, TEXT("Cilindree"), TEXT("Displacement"), UiMath::Lei(UiJson::Num(Facts, TEXT("engine_cc"))) + TEXT(" cm³"));
			Line(310, TEXT("Masă"), TEXT("Kerb weight"), UiMath::Lei(Mass) + TEXT(" kg"));
			Line(348, TEXT("Tracțiune"), TEXT("Driven wheels"), Drive == TEXT("front") ? TEXT("față") : Drive == TEXT("rear") ? TEXT("spate") : TEXT("integrală"));
			Line(386, TEXT("Cutie"), TEXT("Gearbox"), FString::Printf(TEXT("%d + R"), Gears));
			Line(424, TEXT("Viteză maximă"), TEXT("Top speed"), FString::Printf(TEXT("%d km/h"), FMath::RoundToInt32(UiJson::Num(Facts, TEXT("top_kmh")))));

			// The curve from the test bench.
			const float Gx = Pad + 44, Gy = 462, Gw = Inner - 90, Gh = 210;
			const UiJson::FObject Holder = Tuned;
			TArray<FVector2f> Curve;
			if (Holder)
			{
				const TArray<TSharedPtr<FJsonValue>>* Points = nullptr;
				if (Holder->TryGetArrayField(TEXT("torque"), Points))
					for (const TSharedPtr<FJsonValue>& Each : *Points)
						if (Each->AsArray().Num() > 1) Curve.Add(FVector2f(Each->AsArray()[0]->AsNumber(), Each->AsArray()[1]->AsNumber()));
			}
			for (int32 At = 0; At <= 14; ++At) Ui.Box(Gx + Gw * At / 14, Gy, 1, Gh, Ink(0xa4352a, At % 7 ? 0.18f : 0.4f));
			for (int32 At = 0; At <= 7; ++At) Ui.Box(Gx, Gy + Gh * At / 7, Gw, 1, Ink(0xa4352a, 0.18f));
			if (Curve.Num() > 1)
			{
				const float Last = Curve.Last().X;
				float Peak = 1, Best = 1;
				for (const FVector2f& Each : Curve) { Peak = FMath::Max(Peak, Each.Y); Best = FMath::Max(Best, Each.X * Each.Y); }
				TArray<FVector2f> Torque, Power;
				for (int32 At = 0; At + 1 < Curve.Num(); ++At)
					for (int32 Step = 0; Step < 8; ++Step)
					{
						const FVector2f Point = FMath::Lerp(Curve[At], Curve[At + 1], Step / 8.f);
						Torque.Add({Gx + Gw * Point.X / Last, Gy + Gh - Gh * 0.92f * Point.Y / Peak});
						Power.Add({Gx + Gw * Point.X / Last, Gy + Gh - Gh * 0.92f * Point.X * Point.Y / Best});
					}
				const int32 Drawn = Ui.bReducedMotion ? Torque.Num() : FMath::Clamp(int32(Torque.Num() * UiMath::Ramp(Since, 0.1f, 0.6f)), 0, Torque.Num());
				if (Drawn > 1)
				{
					Ui.Stroke(MakeArrayView(Power.GetData(), Drawn), 3.4f, UiInk::PrintRed);
					Ui.Stroke(MakeArrayView(Torque.GetData(), Drawn), 3.4f, UiInk::Pencil);
				}
				Ui.Text(Gx, Gy + Gh + 22, TEXT("0"), Typed(15));
				Ui.Text(Gx + Gw, Gy + Gh + 22, UiMath::Lei(Last) + TEXT(" rpm"), Typed(15).Right());
				Ui.Text(Gx + Gw / 2 - 60, Gy + Gh + 22, TEXT("CP"), Typed(16, UiInk::PrintRed));
				Ui.Text(Gx + Gw / 2 + 20, Gy + Gh + 22, TEXT("Nm"), Typed(16, UiInk::Pencil));
			}
			Ui.PopFade();

			// What the keys are for.
			const float My = 734, Each = Inner / FMath::Max(1, Modes.Num());
			Ui.Text(Pad, My - 8, TEXT("SCOPUL DEPLASĂRII"), Caps(14));
			const UAusteritySave* Save = Stage->Save();
			const double Best = Save && Modes.IsValidIndex(Mode) && Modes[Mode] == TEXT("Pursuit") ? UiJson::Num(Save->Section(EAusteritySlot::Profile, TEXT("garage")), *FString::Printf(TEXT("escape%d"), Cars[Shown].Style)) : 0;
			Ui.Text(Pad + Inner - 14, My - 8, Best > 0 ? FString::Printf(TEXT("Best escape %.1f s"), Best) : FString(TEXT("Your story stays as it is")), Typed(16).Right());
			for (int32 At = 0; At < Modes.Num(); ++At)
			{
				const float Mx = Pad + Each * At;
				Ui.Frame(Mx, My + 6, Each - 14, 52, 2, UiInk::Print);
				if (At == Mode) Ui.Box(Mx, My + 6, Each - 14, 52, UiInk::Print);
				Ui.Fit(Mx + (Each - 14) / 2, My + 42, Each - 30, Modes[At], FUiText(EUiFace::Big, 27, At == Mode ? UiInk::Cream : UiInk::Print).Centre());
			}
			if (OnCourse()) Ui.Fit(Pad, My + 86, Inner - 14, TEXT("Handling course: cones, wet lane, kerb, emergency stop"), Copy(18, Fade(UiInk::Print, 0.75f)));
			if (!Job.IsNone())
			{
				Ui.Box(Pad, My + 6, Inner - 14, 52, UiInk::Print);
				Ui.Fit(Pad + (Inner - 14) / 2, My + 42, Inner - 60, Errand, FUiText(EUiFace::Big, 27, UiInk::Cream).Centre());
			}
			Ui.Pop();
			Ui.Pop();
		}
	};

	/** The city stops. The objective stays on the table. */
	class FPause : public FUiScreen
	{
	public:
		virtual FName Name() const override { return TEXT("pause"); }
		virtual bool Pauses() const override { return true; }
		virtual void Open() override
		{
			Stage->Cue(TEXT("paper"));
			Focus = TEXT("resume");
			Saved = UiMenu::SavedStage(*Stage);
		}
		virtual void Back() override { Stage->Close(this); }
		virtual bool Key(const FKey& Key, bool bRepeat) override
		{
			if (Key != EKeys::Gamepad_Special_Right || Age < 0.2f) return false;
			Back();
			return true;
		}
		virtual void Tick(float Seconds) override { if (Stage->Top() == this) Rows.Look(Focus, Seconds); }
		virtual void Activate(FName Id) override
		{
			if (Age < 0.2f || Stage->IsTravelling()) return;
			Stage->Cue(TEXT("key"));
			const TSharedRef<FUiScreen> Keep = AsShared();
			if (Id == TEXT("resume")) Stage->Close(this);
			else if (Id == TEXT("map")) Stage->Show(UiPages::Map());
			else if (Id == TEXT("bag")) Stage->AskStory(TEXT("life.open"), TEXT("bag"));
			else if (Id == TEXT("plan")) Stage->AskStory(TEXT("plan.open"), TEXT("plan"));
			else if (Id == TEXT("photo")) { Stage->Close(this); Stage->Show(UiPages::Photo()); }
			else if (Id == TEXT("album")) Stage->Show(UiPages::Album());
			else if (Id == TEXT("checkpoint"))
				Stage->Show(UiMenu::Ask(TEXT("Back to the checkpoint?"), FString::Printf(TEXT("You go back to “%s”, with the car, the lei and the stars you had there."), *UiMenu::StageTitle(Saved)),
					TEXT("Go back"), [Stage = Stage] { Stage->Travel(TEXT("Start=continue")); }));
			else if (Id == TEXT("achievements")) Stage->Show(UiMenu::Medals());
			else if (Id == TEXT("controls")) Stage->Show(UiPages::Settings(TEXT("controls")));
			else if (Id == TEXT("settings")) Stage->Show(UiPages::Settings());
			else if (Id == TEXT("title"))
				Stage->Show(UiMenu::Ask(TEXT("Leave for the title?"), IsStory() ? TEXT("Your story is saved up to the last checkpoint.") : Stage->Session.ToString().StartsWith(TEXT("outing")) ? TEXT("Your day in 1989 waits where you left it. Your story is not touched.") : TEXT("This one ends here. Your story is not touched."),
					TEXT("Leave"), [Stage = Stage] { Stage->Travel(TEXT("Start=title")); }));
		}

		virtual void Paint(FUi& Ui) override
		{
			const float In = Entered(0.22f);
			Ui.Box(0, 0, Ui.W, Ui.H, Ink(0x061014, 0.42f * In));
			Ui.WashAcross(0, 0, Ui.W * 0.55f, Ui.H, Ink(0x061014, 0.94f * In), Ink(0x061014, 0));
			const float Left = 104 - (1 - In) * 70;
			Ui.PushFade(In);
			UiMenu::Masthead(Ui, Left, 76, TEXT("BUCUREȘTI  ——  ") + (IsStory() ? Upper(UiJson::Str(UiMenu::Words(), TEXT("dateline"))) : FString(TEXT("PAUZĂ DE MASĂ"))));
			Ui.Text(Left - 4, 214, TEXT("PAUZĂ"), Head(130, UiInk::Cream));
			TArray<FEntry> List = {
				{TEXT("resume"), TEXT("Resume"), TEXT("icon_start"), FString()},
				{TEXT("map"), TEXT("Map"), TEXT("icon_map"), FString()},
				{TEXT("plan"), TEXT("Jobs, tapes and night events"), TEXT("icon_streetjobs"), FString()},
				{TEXT("photo"), TEXT("Photo mode"), TEXT("icon_camera"), FString()},
				{TEXT("album"), TEXT("Fotoclub album"), TEXT("icon_camera"), FString()},
			};
			// Night events and street jobs are played without the household.
			if (IsStory() || Stage->Session.ToString().StartsWith(TEXT("outing"))) List.Insert({TEXT("bag"), TEXT("Bag and wallet"), TEXT("icon_bag"), FString()}, 2);
			if (IsStory() && !Saved.IsEmpty()) List.Add({TEXT("checkpoint"), TEXT("Last checkpoint"), TEXT("icon_new"), UiMenu::StageTitle(Saved)});
			List.Add({TEXT("title"), IsStory() ? TEXT("Leave to title") : TEXT("End outing"), TEXT("icon_enddrive"), FString()});
			Rows.Paint(Ui, Left, 262, 610, 68, List);
			PaintOptions(Ui, Left, 830, 640, {
				{TEXT("achievements"), TEXT("Achievements"), TEXT("icon_achievements")}, {TEXT("controls"), TEXT("Controls"), TEXT("icon_controls")}, {TEXT("settings"), TEXT("Settings"), TEXT("icon_settings")},
			});
			Ui.PopFade();
			PaintTask(Ui, In);
			const FString Line = IsStory() && !Saved.IsEmpty() ? UiMenu::Bulletin(*Stage, Saved) : UiJson::Str(UiJson::Obj(UiMenu::Words(), TEXT("headlines")), TEXT("lifeMenu"));
			UiMenu::Telejurnal(Ui, Line, Age, {{TEXT("=Enter|A"), TEXT("SELECT")}, {TEXT("=Esc|B"), TEXT("RESUME")}});
		}

	private:
		FRows Rows;
		FString Saved;

		bool IsStory() const { return Stage->Session.IsNone() || Stage->Session == TEXT("story") || Stage->Session == TEXT("continue"); }

		/** What has to be done, and which of the four acts it belongs to. */
		void PaintTask(FUi& Ui, float In)
		{
			const UAusterityState* State = Stage->State();
			if (!State || State->Objective().Title.IsEmpty()) return;
			const FAusterityObjective& Task = State->Objective();
			constexpr float Wide = 520, Pad = 40;
			const float Inner = Wide - 2 * Pad;
			const FUiText Hint = Copy(20).Spaced(1.32f);
			const float Tall = 236 + Ui.Block(0, 0, Inner, Task.Hint, Hint, false) + 96;
			Ui.Push(Ui.W - 110 - Wide / 2 + (1 - In) * 200, Ui.H * 0.43f, 2.2f + (1 - In) * 8);
			Ui.Push(-Wide / 2, -Tall / 2);
			Pile(Ui, 0, 0, Wide, Tall, 2, 6);
			Sheet(Ui, 0, 0, Wide, Tall, 27);
			Ui.Sprite(TEXT("clip"), Wide / 2, 2, 150, 76);
			Ui.Fit(Pad, 76, Inner, Upper(Task.Act), Caps(15));
			Rule(Ui, Pad, 92, Inner, UiInk::PrintRed, 1.8f);
			const FUiText Big = Head(46).Spaced(1.0f);
			const float Used = Ui.Block(Pad, 106, Inner, Task.Title, Big);
			Ui.Block(Pad, 122 + Used, Inner, Task.Hint, Hint);
			// Lei and stars, from the wallet and the street.
			Rule(Ui, Pad, Tall - 74, Inner, UiInk::Print, 1.6f);
			Ui.Text(Pad, Tall - 34, UiMath::Lei(State->Money()) + TEXT(" lei"), Head(34));
			for (int32 At = 0; At < 5; ++At) Ui.Sprite(TEXT("icon_star"), Wide - Pad - 14 - (4 - At) * 32, Tall - 44, 28, 28, 0, At < State->Stars() ? UiInk::PrintRed : Ink(0x182f36, 0.22f));
			Ui.Pop();
			Ui.Pop();
		}
	};
}

TSharedRef<FUiScreen> UiPages::Title() { return MakeShared<FTitle>(); }
TSharedRef<FUiScreen> UiPages::Pause() { return MakeShared<FPause>(); }
TSharedRef<FUiScreen> UiPages::Chooser(FName Kind)
{
	if (Kind == TEXT("garage")) return MakeShared<FGarage>();
	return MakeShared<FChooser>(Kind);
}
TSharedRef<FUiScreen> UiPages::CarFor(FName Job, const FString& Title, int32 Suggested) { return MakeShared<FGarage>(Job, Title, Suggested); }
