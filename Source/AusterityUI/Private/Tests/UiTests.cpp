#include "AusterityControls.h"
#include "AusterityData.h"
#include "AusteritySave.h"
#include "AusteritySettings.h"
#include "AusterityState.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UiAtlas.h"
#include "UiGraphics.h"
#include "UiMenu.h"
#include "UiPages.h"
#include "UiPrint.h"
#include "UiRoute.h"
#include "UiStage.h"
#include "UiStrip.h"
#include "UiTape.h"
#include "Widgets/SVirtualWindow.h"

#if WITH_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags Quick = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	/** A game with a Profile of its own, so nobody's settings are touched. */
	struct FScratch
	{
		UGameInstance* Game = NewObject<UGameInstance>(GEngine);
		FScratch()
		{
			Game->AddToRoot();
			Game->InitializeStandalone();
			const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("TestProgress/Interface"));
			IFileManager::Get().DeleteDirectory(*Folder, false, true);
			Get<UAusteritySave>()->SetDirectory(Folder);
		}
		~FScratch()
		{
			UWorld* World = Game->GetWorld();
			Game->Shutdown();
			if (World) { GEngine->DestroyWorldContext(World); World->DestroyWorld(false); }
			Game->RemoveFromRoot();
		}
		template <typename T> T* Get() const { return Game->GetSubsystem<T>(); }
	};

	/** The interface with nobody in front of it: pages are painted into a list that is thrown away, keys go in by hand. */
	struct FDesk
	{
		FScratch Scratch;
		UUiStage* Stage = Scratch.Get<UUiStage>();
		UAusterityState* State = Scratch.Get<UAusterityState>();
		FVector2D Size = FVector2D(1920, 1080);
		TArray<UiJson::FObject> Heard;

		FDesk()
		{
			State->OnPanelAction.AddLambda([this](FName, const FString& Json) { Heard.Add(UiJson::Parse(Json)); });
		}
		void Look() const
		{
			const TSharedRef<SVirtualWindow> Window = SNew(SVirtualWindow).Size(Size);
			FSlateWindowElementList Glass(Window);
			FUi Ui(FGeometry::MakeRoot(Size, FSlateLayoutTransform()), Glass, 0, Stage->Art(), Stage->Controls());
			Stage->Paint(Ui);
		}
		void Wait(float Seconds) const
		{
			for (float Left = Seconds; Left > 0; Left -= 0.1f) { Stage->Tick(0.1f); Look(); }
		}
		void Press(const FKey& Key) const
		{
			Stage->KeyDown(Key, false);
			Stage->KeyUp(Key);
			Look();
		}
		FString Act() const { return Heard.Num() ? UiJson::Str(Heard.Last(), TEXT("act")) : FString(); }
		FString Id() const { return Heard.Num() ? UiJson::Str(Heard.Last(), TEXT("id")) : FString(); }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAusterityUiGraphicsTest, "Austerity.UI.Graphics", Quick)
bool FAusterityUiGraphicsTest::RunTest(const FString&)
{
	const TArray<UiJson::FObject> Presets = UiJson::List(AusterityData::Load(TEXT("ui/graphics.json")), TEXT("presets"));
	TestEqual(TEXT("three presets"), Presets.Num(), 3);
	const auto Groups = [](const UiJson::FObject& Preset)
	{
		TArray<FString> Out;
		for (const auto& Pair : UiJson::Obj(Preset, TEXT("vars"))->Values)
			if (const FString Name(Pair.Key); Name.StartsWith(TEXT("sg."))) Out.Add(Name);
		Out.Sort();
		return Out;
	};
	float Before = 0;
	for (const UiJson::FObject& Each : Presets)
	{
		TestTrue(TEXT("every preset names the same groups, so none is left over from the last one"), Groups(Each) == Groups(Presets[0]));
		const float Scale = UiJson::Num(Each, TEXT("scale"));
		TestTrue(TEXT("each preset draws more than the last"), Scale > Before && Scale <= 100);
		Before = Scale;
		for (const auto& Pair : UiJson::Obj(Each, TEXT("vars"))->Values)
			TestNotNull(*FString::Printf(TEXT("%s exists"), *FString(Pair.Key)), IConsoleManager::Get().FindConsoleVariable(*FString(Pair.Key)));
	}

	// A group writes r.Shadow.DistanceScale too, and the exception is written down before it.
	IConsoleVariable* Shadows = IConsoleManager::Get().FindConsoleVariable(TEXT("sg.ShadowQuality"));
	IConsoleVariable* Reach = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Shadow.DistanceScale"));
	if (!TestTrue(TEXT("the group and one of its variables"), Shadows && Reach)) return false;
	const FString Was = Shadows->GetString();
	const auto Press = [](const TCHAR* Json) { UiGraphics::ApplyVars(UiJson::Parse(Json)); };
	Press(TEXT(R"({"sg.ShadowQuality": "1"})"));
	const float Low = Reach->GetFloat();
	Press(TEXT(R"({"sg.ShadowQuality": "3"})"));
	const float High = Reach->GetFloat();
	TestNotEqual(TEXT("the group moves it"), Low, High);
	Press(TEXT(R"({"r.Shadow.DistanceScale": "0.42", "sg.ShadowQuality": "1"})"));
	TestEqual(TEXT("the single variable comes after its group"), Reach->GetFloat(), 0.42f);
	TestEqual(TEXT("and the group is set"), Shadows->GetInt(), 1);
	Press(TEXT(R"({"r.Shadow.DistanceScale": "0.42", "sg.ShadowQuality": "1"})"));
	TestEqual(TEXT("the same preset again changes nothing"), Reach->GetFloat(), 0.42f);
	Press(TEXT(R"({"sg.ShadowQuality": "1"})"));
	TestEqual(TEXT("a preset without it gives it back to the group"), Reach->GetFloat(), Low);
	Press(TEXT(R"({"r.Shadow.DistanceScale": "0.42", "sg.ShadowQuality": "1"})"));
	Press(TEXT(R"({"sg.ShadowQuality": "3"})"));
	TestEqual(TEXT("also when the group changes with it"), Reach->GetFloat(), High);
	Press(*FString::Printf(TEXT("{\"r.Shadow.DistanceScale\": \"%g\", \"sg.ShadowQuality\": \"3\"}"), High));
	AddExpectedMessagePlain(TEXT("was ignored as it is lower priority"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, -1);
	Shadows->Set(TEXT("1"), ECVF_SetByGameSetting);
	TestEqual(TEXT("a value that the group had anyway is held as well"), Reach->GetFloat(), High);
	Press(TEXT("{}"));
	Shadows->Set(*Was, ECVF_SetByGameSetting);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAusterityUiSettingsTest, "Austerity.UI.Settings", Quick)
bool FAusterityUiSettingsTest::RunTest(const FString&)
{
	const FScratch Scratch;
	UAusteritySettings* Settings = Scratch.Get<UAusteritySettings>();
	int32 Heard = 0;
	Settings->OnChanged.AddLambda([&Heard](const FAusterityPreferences&) { ++Heard; });
	FAusterityPreferences Next = Settings->Current();
	Next.Quality = 2;
	Next.Music = 0.25f;
	Next.SubtitleSize = 1.4f;
	Next.bReducedMotion = true;
	Settings->Set(Next);
	TestEqual(TEXT("everybody hears about it once"), Heard, 1);
	const UiJson::FObject Saved = Scratch.Get<UAusteritySave>()->Section(EAusteritySlot::Profile, TEXT("preferences"));
	if (!TestTrue(TEXT("written to the Profile"), Saved.IsValid())) return false;
	TestEqual(TEXT("quality"), int32(UiJson::Num(Saved, TEXT("quality"))), 2);
	TestEqual(TEXT("music"), float(UiJson::Num(Saved, TEXT("music"))), 0.25f);
	TestTrue(TEXT("reduced motion"), UiJson::Flag(Saved, TEXT("bReducedMotion")));

	UAusterityControls* Controls = Scratch.Get<UAusterityControls>();
	const FKey Interact = Controls->Find(TEXT("interact"))->Key;
	FName Other;
	for (const FAusterityBinding& Each : Controls->Bindings())
		if (Each.Id != TEXT("interact") && Each.Group == Controls->Find(TEXT("interact"))->Group && Each.Key.IsValid()) { Other = Each.Id; break; }
	if (!TestFalse(TEXT("a second control in the group"), Other.IsNone())) return false;
	const FKey Theirs = Controls->Find(Other)->Key;
	Controls->Rebind(TEXT("interact"), Theirs, false);
	TestEqual(TEXT("the new key"), Controls->Find(TEXT("interact"))->Key, Theirs);
	TestEqual(TEXT("the other one swaps"), Controls->Find(Other)->Key, Interact);
	Controls->ResetBindings();
	TestEqual(TEXT("back to E"), Controls->Find(TEXT("interact"))->Key, Interact);
	return true;
}

/** Keys in somebody else's sentence, and the plate at the top. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAusterityUiStripTest, "Austerity.UI.Strip", Quick)
bool FAusterityUiStripTest::RunTest(const FString&)
{
	TestEqual(TEXT("letters become controls"), UiPrint::Keyed(TEXT("Urși!   /   7  Bow   ·   8  Bear spray"), false), FString(TEXT("Urși!   /   {weapon_7} Bow   ·   {weapon_8} Bear spray")));
	TestEqual(TEXT("at the wheel the same letter is another control"), UiPrint::Keyed(TEXT("Radio   /   R   Tune"), true), FString(TEXT("Radio   /   {radio} Tune")));
	TestEqual(TEXT("a sentence stays a sentence"), UiPrint::Keyed(TEXT("A checkpoint was saved. The Ministry was not told."), false), FString(TEXT("A checkpoint was saved. The Ministry was not told.")));
	const TPair<const TCHAR*, const TCHAR*> Hints[] = {
		{TEXT("Get out with F and hand over the invoice."), TEXT("Get out with {vehicle} and hand over the invoice.")},
		{TEXT("Meet Mara. Press E to read the bill."), TEXT("Meet Mara. Press {interact} to read the bill.")},
		{TEXT("Hold J for a three-hit combo."), TEXT("Hold {strike} for a three-hit combo.")},
		{TEXT("Time G to parry, then hit back."), TEXT("Time {guard} to parry, then hit back.")},
		{TEXT("Wait here or press E to leave a bag."), TEXT("Wait here or press {interact} to leave a bag.")},
		{TEXT("Follow the green gates. X to give up."), TEXT("Follow the green gates. {cancel} to give up.")},
		{TEXT("T calls your rental until you change cars."), TEXT("{call} calls your rental until you change cars.")},
		{TEXT("Turn round, or T for the road"), TEXT("Turn round, or {call} for the road")},
		{TEXT("Copy the lights with 1 to 4"), TEXT("Copy the lights with 1 to 4")},
		{TEXT("Open the map and press V for tape locations."), TEXT("Open the map and press V for tape locations.")},
		{TEXT("Anica lives at No. 17. A full tank buys a detour."), TEXT("Anica lives at No. 17. A full tank buys a detour.")},
	};
	for (const auto& Each : Hints) TestEqual(Each.Key, UiPrint::Keyed(Each.Key, false), FString(Each.Value));
	const TArray<UiPrint::FHint> Row = UiPrint::Spoken(TEXT("Turn round   ·   T  Back on the road, +5 s"), true);
	TestTrue(TEXT("a hint in two parts"), Row.Num() == 2 && Row[0] == UiPrint::FHint{TEXT("="), TEXT("Turn round")} && Row[1] == UiPrint::FHint{TEXT("call"), TEXT("Back on the road, +5 s")});
	const FUiStrip::FBoard Board = FUiStrip::Read(TEXT(R"({"title": "1:42.36", "stops": ["A", "B"], "at": 0.5, "bend": "hairpin", "left": true, "metres": 84})"));
	TestTrue(TEXT("the plate"), Board.Title == TEXT("1:42.36") && Board.Stops.Num() == 2 && Board.At == 0.5f && Board.Progress < 0 && Board.Count < 0);
	TestTrue(TEXT("the bend"), Board.Bend == TEXT("hairpin") && Board.bLeft && Board.Metres == 84);
	return true;
}

/** The camcorder is the prize for 198.9 km/h, and Story writes that down with the jobs. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAusterityUiCamcorderTest, "Austerity.UI.Camcorder", Quick)
bool FAusterityUiCamcorderTest::RunTest(const FString&)
{
	const FScratch Scratch;
	UUiStage& Stage = *Scratch.Get<UUiStage>();
	UAusteritySave* Save = Scratch.Get<UAusteritySave>();
	const auto Done = [&](const TCHAR* Json) { Save->SetSection(EAusteritySlot::Profile, TEXT("plan"), UiJson::Parse(Json).ToSharedRef()); };
	FUiTape Tape;
	Done(TEXT(R"({"archive": {"done": ["press", "video"], "best": {}}})"));
	TestFalse(TEXT("nothing to film with"), Tape.Toggle(Stage));
	Done(TEXT(R"({"archive": {"done": ["press", "viteza"], "best": {}}})"));
	TestTrue(TEXT("on after 198.9 km/h"), Tape.Toggle(Stage) && Tape.IsOn());
	TestTrue(TEXT("and off again"), Tape.Toggle(Stage) && !Tape.IsOn());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAusterityUiMapTest, "Austerity.UI.Map", Quick)
bool FAusterityUiMapTest::RunTest(const FString&)
{
	const FVector2f Ministry(-289.7f, 290), University(602, -4);
	const TArray<FVector2f> Route = UiRoute::Find(Ministry, University);
	if (!TestTrue(TEXT("streets lead there"), Route.Num() > 4)) return false;
	TestEqual(TEXT("from here"), Route[0], Ministry);
	TestEqual(TEXT("to the pin"), Route.Last(), University);
	const float Straight = FVector2f::Distance(Ministry, University), Driven = UiRoute::Length(Route);
	TestTrue(*FString::Printf(TEXT("%.0f m by road for %.0f m as the crow flies"), Driven, Straight), Driven >= Straight && Driven < Straight * 2.2f);
	TestTrue(TEXT("places to go"), UiAtlas::Stops().Num() > 20);
	for (const UiAtlas::FStop& Each : UiAtlas::Stops())
	{
		const UiAtlas::FSheet& Sheet = UiAtlas::Best(Each.At, 0);
		const FVector2f In = (Each.At - Sheet.Corner) / Sheet.Span;
		TestTrue(*FString::Printf(TEXT("%s is on the paper"), *Each.Label), In.X >= 0 && In.Y >= 0 && In.X <= 1 && In.Y <= 1);
	}
	return true;
}

/** Plays Story's half of docs/panels.md against every panel in SourceArt/UI/proofs.json. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAusterityUiPanelsTest, "Austerity.UI.Panels", Quick)
bool FAusterityUiPanelsTest::RunTest(const FString&)
{
	FString Json;
	if (!FFileHelper::LoadFileToString(Json, *(FPaths::ProjectDir() / TEXT("SourceArt/UI/proofs.json")))) return true;
	const UiJson::FObject Panels = UiJson::Obj(UiJson::Parse(Json), TEXT("panels"));
	if (!TestTrue(TEXT("models to try"), Panels->Values.Num() > 20) || !FSlateApplication::IsInitialized()) return false;
	// What a console without rows says to a key.
	struct FTry { const TCHAR* Panel; FKey Key; const TCHAR* Act; };
	const FTry Tries[] = {
		{TEXT("pipes"), EKeys::Left, TEXT("tap")}, {TEXT("pipes"), EKeys::D, TEXT("tap")}, {TEXT("pipes"), EKeys::Gamepad_RightShoulder, TEXT("tap")},
		{TEXT("tuner"), EKeys::E, TEXT("lock")}, {TEXT("tuner"), EKeys::Gamepad_FaceButton_Bottom, TEXT("lock")},
		{TEXT("shift"), EKeys::A, TEXT("pass")}, {TEXT("shift"), EKeys::Gamepad_RightShoulder, TEXT("return")},
		{TEXT("press"), EKeys::SpaceBar, TEXT("strike")},
		{TEXT("rhythm"), EKeys::SpaceBar, TEXT("hit")}, {TEXT("dance"), EKeys::Up, TEXT("hit")},
		{TEXT("typewriter"), EKeys::P, TEXT("type")},
		{TEXT("switchboard"), EKeys::Right, TEXT("focus")}, {TEXT("switchboard"), EKeys::E, TEXT("turn")},
		{TEXT("chess"), EKeys::Up, TEXT("focus")}, {TEXT("chess"), EKeys::E, TEXT("square")}, {TEXT("chess"), EKeys::H, TEXT("hint")},
		{TEXT("cinema_tuning"), EKeys::Left, TEXT("track")},
	};
	for (const auto& Each : Panels->Values)
	{
		const FString Name(Each.Key);
		const UiJson::FObject Model = Each.Value->AsObject();
		const FName Panel(UiJson::Str(Model, TEXT("panel")));
		const auto Say = [&](const TCHAR* What) { return FString::Printf(TEXT("%s: %s"), *Name, What); };
		FDesk Desk;
		int32 Results = 0;
		const auto Open = [&](const UiJson::FObject& Now)
		{
			Desk.State->OpenPanel(Panel, UiJson::Write(Now.ToSharedRef()), FAusterityPanelResult::CreateLambda([&Results](const FString&) { ++Results; }));
		};
		Open(Model);
		if (!TestTrue(*Say(TEXT("opens")), Desk.Stage->IsOpen(TEXT("panel")))) continue;
		// The key that ended the last scene is still down.
		Desk.Look();
		Desk.Stage->KeyDown(EKeys::E, true);
		Desk.Press(EKeys::E);
		TestEqual(*Say(TEXT("a key already down says nothing")), Desk.Heard.Num(), 0);
		for (const FVector2D& Size : {FVector2D(3024, 1964), FVector2D(2560, 1080), FVector2D(1280, 1024), FVector2D(1920, 1080)}) { Desk.Size = Size; Desk.Wait(0.3f); }
		TestEqual(*Say(TEXT("nothing is said by itself")), Desk.Heard.Num(), 0);

		const TArray<UiJson::FObject> Rows = UiJson::List(Model, TEXT("choices"));
		if (Rows.Num() && UiJson::Flag(Model, TEXT("arm")))
		{
			Desk.Press(EKeys::E);
			TestEqual(*Say(TEXT("waits for the arrows")), Desk.Heard.Num(), 0);
			Desk.Press(EKeys::Down);
			Desk.Press(EKeys::E);
			TestEqual(*Say(TEXT("answers after them")), Desk.Act(), FString(TEXT("choose")));
		}
		static const FKey Digits[] = {EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine};
		for (int32 At = 0; At < Rows.Num() && At < 9; ++At)
		{
			Desk.Heard.Reset();
			Desk.Press(Digits[At]);
			if (UiJson::Flag(Rows[At], TEXT("enabled"), true)) TestEqual(*Say(TEXT("a number picks its row")), Desk.Id(), UiJson::Str(Rows[At], TEXT("id")));
			else TestEqual(*Say(TEXT("a closed row is not sent")), Desk.Heard.Num(), 0);
			TestTrue(*Say(TEXT("one action for one press")), Desk.Heard.Num() <= 1);
		}
		for (const FTry& Try : Tries)
		{
			if (Name != Try.Panel) continue;
			Desk.Heard.Reset();
			Desk.Press(Try.Key);
			TestEqual(*Say(*FString::Printf(TEXT("%s is heard once"), *Try.Key.ToString())), Desk.Heard.Num(), 1);
			TestEqual(*Say(*Try.Key.ToString()), Desk.Act(), FString(Try.Act));
		}
		for (const FKey& Out : {EKeys::Escape, EKeys::Gamepad_FaceButton_Right})
		{
			// The concert plays its third string on that button.
			if (Out == EKeys::Gamepad_FaceButton_Right && (Name == TEXT("rhythm") || Name == TEXT("typewriter"))) continue;
			Desk.Heard.Reset();
			Desk.Press(Out);
			TestEqual(*Say(*FString::Printf(TEXT("%s leaves only where Story allows it"), *Out.ToString())), Desk.Act(), FString(UiJson::Flag(Model, TEXT("cancel")) ? TEXT("cancel") : TEXT("")));
		}
		TestTrue(*Say(TEXT("only Story closes it")), Desk.Stage->IsOpen(TEXT("panel")) && !Results);
		if (const UiJson::FObject Then = UiJson::Obj(Model, TEXT("then")); Then && Then->Values.Num())
		{
			Desk.State->UpdatePanel(UiJson::Write(Then.ToSharedRef()));
			Desk.Wait(1);
		}
		Desk.State->ClosePanel(TEXT("{\"result\":\"test\"}"));
		Desk.Wait(0.6f);
		TestTrue(*Say(TEXT("and then it is gone")), !Desk.Stage->HasPage() && Results == 1);
	}
	return true;
}

/** Everything that can be clicked can be reached with the arrows or the pad's cross alone. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAusterityUiReachTest, "Austerity.UI.Reach", Quick)
bool FAusterityUiReachTest::RunTest(const FString&)
{
	if (!FSlateApplication::IsInitialized()) return false;
	struct FPage { const TCHAR* Name; TFunction<TSharedRef<FUiScreen>()> Make; };
	const FPage Pages[] = {
		{TEXT("title"), [] { return UiPages::Title(); }},
		{TEXT("outings"), [] { return UiPages::Chooser(TEXT("lifeMenu")); }},
		{TEXT("night"), [] { return UiPages::Chooser(TEXT("nightMenu")); }},
		{TEXT("jobs"), [] { return UiPages::Chooser(TEXT("streetJobs")); }},
		{TEXT("medals"), [] { return UiMenu::Medals(); }},
		{TEXT("ask"), [] { return UiMenu::Ask(TEXT("Start over?"), TEXT("Body"), TEXT("Yes"), nullptr); }},
		{TEXT("pause"), [] { return UiPages::Pause(); }},
		{TEXT("picture"), [] { return UiPages::Settings(); }},
		{TEXT("sound"), [] { return UiPages::Settings(TEXT("sound")); }},
		{TEXT("subtitles"), [] { return UiPages::Settings(TEXT("subtitles")); }},
		{TEXT("comfort"), [] { return UiPages::Settings(TEXT("comfort")); }},
		{TEXT("driving"), [] { return UiPages::Settings(TEXT("driving")); }},
		{TEXT("controls"), [] { return UiPages::Settings(TEXT("controls")); }},
		{TEXT("album"), [] { return UiPages::Album(); }},
	};
	const FKey Ways[] = {EKeys::Down, EKeys::Up, EKeys::Gamepad_DPad_Right, EKeys::Gamepad_DPad_Left};
	for (const FPage& Page : Pages)
	{
		FDesk Desk;
		const TSharedRef<FUiScreen> Screen = Page.Make();
		Desk.Stage->Show(Screen);
		Desk.Wait(1.5f);
		if (!TestTrue(*FString::Printf(TEXT("%s: something has the focus"), Page.Name), !Screen->Focus.IsNone())) continue;
		TSet<FName> Seen;
		const auto Note = [&] { for (const FUiItem& Item : Screen->Items) if (Item.bEnabled) Seen.Add(Item.Id); };
		Note();
		TArray<FName> Reached = {Screen->Focus};
		for (int32 At = 0; At < Reached.Num() && At < 400; ++At)
			for (const FKey& Way : Ways)
			{
				Screen->Focus = Reached[At];
				Desk.Wait(0.2f);
				const FUiItem* From = Screen->Items.FindByPredicate([&](const FUiItem& Item) { return Item.Id == Reached[At]; });
				// Sideways changes a setting, and nothing here should touch the console.
				if (!From || (From->bAdjust && Way.IsGamepadKey())) continue;
				Desk.Press(Way);
				Note();
				Reached.AddUnique(Screen->Focus);
			}
		for (const FName Each : Seen) TestTrue(*FString::Printf(TEXT("%s: %s can be reached"), Page.Name, *Each.ToString()), Reached.Contains(Each));
		AddInfo(FString::Printf(TEXT("%s: %d of %d"), Page.Name, Reached.Num(), Seen.Num()));
		Screen->Focus = Reached[0];
		Desk.Press(EKeys::Gamepad_FaceButton_Right);
		Desk.Wait(0.6f);
		if (FCString::Strcmp(Page.Name, TEXT("title"))) TestFalse(*FString::Printf(TEXT("%s: B goes back"), Page.Name), Desk.Stage->Top() == &Screen.Get());
	}
	return true;
}

#endif
