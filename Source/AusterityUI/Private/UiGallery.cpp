#include "UiGallery.h"

#include "AusterityLog.h"
#include "AusteritySave.h"
#include "AusterityState.h"
#include "Dom/JsonObject.h"
#include "Engine/TextureRenderTarget2D.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RenderingThread.h"
#include "Slate/WidgetRenderer.h"
#include "TextureCompiler.h"
#include "UiHud.h"
#include "UiMenu.h"
#include "UiPages.h"
#include "UiPrint.h"
#include "UiRoute.h"
#include "UiStage.h"
#include "Widgets/SLeafWidget.h"

#if !UE_BUILD_SHIPPING
namespace
{
	/** One page over a still, painted like the real thing. */
	class SUiProof : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SUiProof) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&, UUiStage* InStage, TSharedPtr<FUiScreen> InScreen, FName InBack)
		{
			Stage = InStage;
			Screen = InScreen;
			Back = InBack;
		}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(64, 64); }
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull, FSlateWindowElementList& Out,
			int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override
		{
			FUi Ui(Geometry, Out, Layer, Stage->Art(), Stage->Controls());
			Ui.Time = 3.1;
			if (!Screen->IsOpaque()) Ui.Cover(Back, 0, 0, Ui.W, Ui.H);
			if (Screen->ShowsHud() && Stage->Hud) Stage->Hud->Paint(Ui);
			Ui.Items.Reset();
			Ui.Focus = Screen->Focus;
			Screen->Paint(Ui);
			Screen->Items = Ui.Items;
			if (Screen->AutoFocus() && Screen->Focus.IsNone())
				if (const FUiItem* First = Ui.Items.FindByPredicate([](const FUiItem& Item) { return Item.bEnabled; })) Screen->Focus = First->Id;
			return Ui.Flush();
		}

	private:
		UUiStage* Stage = nullptr;
		TSharedPtr<FUiScreen> Screen;
		FName Back;
	};

	struct FProof
	{
		FString Name;
		TSharedRef<FUiScreen> Screen;
		FName Back;
		/** A second model that arrives this long before the picture, to catch something moving. */
		FString Then;
		float Pose = 0;
		/** When to press the shutter, for pages that play on their own. */
		float Second = 3;
		/** What Story would keep in PanelDial. */
		float Dial = -1;
	};

	TSharedRef<FUiHud> Posed(const UiJson::FObject& Samples, int32 Which)
	{
		const TSharedRef<FUiHud> Hud = MakeShared<FUiHud>();
		Hud->bPosed = true;
		Hud->Objective.Act = TEXT("Lista de întreținere");
		Hud->Objective.Title = TEXT("The bill for Scara B");
		Hud->Objective.Hint = TEXT("Meet Mara Scărescu by the red SIGILAT sign at the Ministry gate. Press {interact} to read the bill.");
		Hud->Objective.bHasMarker = true;
		Hud->Objective.Marker = FVector(-22600, -28600, 0);
		Hud->ObjectiveAge = 3;
		Hud->District = TEXT("Cotroceni");
		Hud->Here = FVector2f(-289.7f, 290);
		Hud->Heading = Hud->Facing = 12;
		Hud->Route = {{-289.7f, 290}, {-300, 280}, {-300, 226}, {-286, 226}};
		Hud->Mark = FUiHud::FMark{FVector2f(1100, 470), 64};
		Hud->Line.Speaker = TEXT("Mara");
		Hud->Line.Text = TEXT("Nouă sute șaptezeci și doi de metri cubi. Ilie, tu stai singur.");
		Hud->Line.English = TEXT("Nine hundred and seventy-two cubic metres. Ilie, you live alone.");
		Hud->LineFor = 5;
		Hud->LineAge = 1;
		if (Which == 0) { Hud->Prompt = TEXT("Read the maintenance bill"); Hud->PromptAge = Hud->BoardingAge = 1; Hud->Boarding = TEXT("Get in"); }
		if (Which == 1)
		{
			Hud->bDriving = true;
			Hud->Vehicle.SpeedKmh = 74;
			Hud->Vehicle.Gear = 3;
			Hud->Vehicle.Condition = 28;
			Hud->Vehicle.Fuel = 0.08f;
			Hud->Wear = {0.7f, 0.1f, 0, 0.35f};
			Hud->RideName = TEXT("Dacia 1300");
			Hud->RideAge = 1;
			Hud->Stars = 3;
			Hud->StarsAge = 5;
			Hud->Health = 0.62f;
			Hud->Militia = {{-270, 330}, {-320, 300}};
			Hud->Lei = 285;
			Hud->LeiDelta = 45;
			Hud->LeiReason = TEXT("Chetă pe scară");
			Hud->LeiAge = 1;
			Hud->Mark = FUiHud::FMark{FVector2f(1550, 520), 1240, true, 0};
			Hud->Toast = TEXT("A checkpoint was saved. The Ministry was not told.");
			Hud->ToastAge = 1;
			Hud->ToastFor = 4;
			Hud->Objective.Act = TEXT("Duș în direct");
			Hud->Objective.Title = TEXT("Keep Canal 0 on the air");
			Hud->Objective.Hint = TEXT("Stay near the tower.");
			Hud->Objective.Id = TEXT("hold");
			Hud->Objective.Progress = 0.44f;
			Hud->Line.Speaker = TEXT("Radio Bloc");
			Hud->Line.Text = TEXT("Vezi că-ți vin din spate. Două Dacii și un ARO.");
			Hud->Line.English = TEXT("They’re coming up behind you. Two Dacias and an ARO.");
		}
		if (Which >= 3)
		{
			const bool bWon = Which == 3;
			Hud->LineFor = 0;
			Hud->KeysAge = 1;
			Hud->Keys = bWon ? TArray<UiPrint::FHint>{{TEXT("call"), TEXT("Hold to repair")}, {TEXT("vehicle"), TEXT("Get out")}}
				: TArray<UiPrint::FHint>{{TEXT("strike"), TEXT("Shoot")}, {TEXT("aim"), TEXT("Aim")}, {TEXT("recharge"), TEXT("Recharge")}, {TEXT("draw"), TEXT("Stow")}};
			Hud->Prompt = Hud->Boarding = FString();
			Hud->bDriving = bWon;
			Hud->Vehicle.SpeedKmh = 88;
			Hud->Vehicle.Gear = 4;
			Hud->Vehicle.Condition = 90;
			Hud->Vehicle.Fuel = 0.8f;
			Hud->Station = TEXT("Radio Plan 102,4");
			Hud->StationAge = 1;
			Hud->Health = bWon ? 1 : 0.08f;
			Hud->HealthAge = 1;
			Hud->Verdict = bWon ? FUiHud::FVerdict{true, TEXT("Escaped   /   Miliția"), TEXT("Dosar clasat"), TEXT("84.26 s"), 1}
				: FUiHud::FVerdict{false, TEXT("Detained   /   Miliția"), TEXT("Reținut"), TEXT("41.70 s"), 1};
		}
		if (Which >= 5)
		{
			// The ring, a street fight in front, and a pistol behind while a filter comes up.
			Hud->Verdict.Reset();
			Hud->Station.Reset();
			Hud->Keys.Reset();
			Hud->Health = 0.7f;
			Hud->bDriving = Which == 7;
			Hud->Mark.Reset();
			FUiClash& Clash = Hud->Clash;
			Clash.WordAge = 0.2f;
			if (Which == 5)
			{
				Hud->Objective.Act = TEXT("The night shift   /   Round 2 of 3");
				Hud->Objective.Title = TEXT("Vera  /  The Switch");
				Hud->Objective.Hint = TEXT("Break a guard with V.");
				Hud->bUpstairs = true;
				Hud->Here = FVector2f(-277, 224);
				Clash.Bout = FUiClash::FBout{TEXT("Vera"), TEXT("The Switch"), 2, 0.7f, 0.36f, 47.3f};
				Clash.Cue = TEXT("guard");
				Clash.Closing = 0.7f;
				Clash.Word = TEXT("Finish  × 3");
			}
			else
			{
				Hud->Stars = 2;
				Hud->StarsAge = 5;
				Clash.Cue = Which == 6 ? TEXT("counter") : TEXT("move");
				Clash.Closing = 0.5f;
				Clash.Word = TEXT("Parry");
				Clash.bDefence = true;
				if (Which == 7) Clash.WordAge = 9;
				Clash.Foe = FUiClash::FFoe{FVector2f(1180, 390), 0.55f, Which == 6, Which == 7, 160};
			}
			Hud->bRecording = Which == 6;
			if (Which == 7) Hud->Filter = FUiHud::FFilter{FVector::ZeroVector, true, 2, 142, 142};
			if (Which == 8)
			{
				// Mending a car at the kerb.
				Clash = FUiClash();
				Hud->Stars = 0;
				Hud->Repair = 0.43f;
				Hud->PatientName = TEXT("Dacia 1300");
			}
		}
		if (Which >= 9)
		{
			// Away from the streets: the metro, a stage of the pass with the next bend, its start, and the sand with bears in the reeds.
			Hud->Clash = FUiClash();
			Hud->Stars = 0;
			Hud->bDriving = Which == 10 || Which == 11;
			const TArray<UiJson::FObject> Strips = UiJson::List(Samples, TEXT("strips"));
			if (Strips.IsValidIndex(Which - 9)) Hud->Strip.Boards = {FUiStrip::Read(UiJson::Write(Strips[Which - 9].ToSharedRef()))};
			for (FUiStrip::FBoard& Each : Hud->Strip.Boards) Each.Age = Each.BendAge = Each.CountAge = 0.5f;
			if (Which == 10) { Hud->Toast = UiPrint::Keyed(TEXT("Sector 3   /   −0.42 s   ·   T  Back on the road"), true); Hud->ToastAge = 1; Hud->ToastFor = 4; }
			Hud->bOnPass = Which == 10;
			Hud->Slope = 7;
			Hud->Climbed = 214;
			if (Which == 12) Hud->Strip.Threats = {{-70, 0.4f, false}, {130, 0.9f, true}};
		}
		if (Which == 2)
		{
			Hud->Stars = 2;
			Hud->bSearching = true;
			Hud->StarsAge = 5;
			Hud->Health = 0.2f;
			Hud->LineFor = 0;
			Hud->Receipt = UiJson::Obj(Samples, TEXT("receipt"));
			Hud->ReceiptFor = 9;
			Hud->ReceiptAge = 3;
			Hud->HealthAge = 0.4f;
			Hud->Hands.Held = TEXT("pulse");
			Hud->Hands.Cells = 7;
			Hud->Hands.Size = 12;
			Hud->Hands.bAiming = true;
			Hud->DrawnAge = 1;
			Hud->Medals = {{TEXT("shift"), 7}};
			Hud->MedalAge = 2;
			Hud->Solved = TEXT("The bill for Scara B");
			Hud->SolvedAge = 0.8f;
			Hud->Sound = TEXT("[siren]");
			Hud->SoundAge = 0.5f;
		}
		return Hud;
	}
}

bool UiGallery::Run(UUiStage& Stage)
{
	FString Folder, Only, Sizes = TEXT("3024x1964,1920x1080,2560x1080"), Backdrop;
	if (!FParse::Value(FCommandLine::Get(), TEXT("UiGallery="), Folder)) return false;
	FParse::Value(FCommandLine::Get(), TEXT("UiOnly="), Only, false);
	// An empty list swallows the next argument, which is no reason to print nothing.
	if (Only.StartsWith(TEXT("-"))) Only.Reset();
	FParse::Value(FCommandLine::Get(), TEXT("UiSizes="), Sizes, false);
	FName Back = TEXT("life_capital");
	if (FParse::Value(FCommandLine::Get(), TEXT("UiBackdrop="), Backdrop))
		if (UTexture2D* Still = FImageUtils::ImportFileAsTexture2D(Backdrop)) { Back = TEXT("backdrop"); Stage.Art().Put(Back, Still); }

	// A packaged game has no SourceArt, so there the samples come from the checkout.
	FString Json, Where = FPaths::ProjectDir() / TEXT("SourceArt/UI/proofs.json");
	FParse::Value(FCommandLine::Get(), TEXT("UiProofs="), Where);
	FFileHelper::LoadFileToString(Json, *Where);
	const UiJson::FObject Samples = UiJson::Parse(Json);
	if (UAusterityState* State = Stage.State()) State->PanelDial = UiJson::Num(Samples, TEXT("dial"));

	// Somebody who has been out at night. Kept in memory, put back at the end.
	UAusteritySave* Save = Stage.Save();
	TMap<FString, UiJson::FObject> Kept;
	const UiJson::FObject Profile = UiJson::Obj(Samples, TEXT("profile"));
	if (Save)
		for (const auto& Each : Profile->Values)
		{
			const FString Name(Each.Key);
			Kept.Add(Name, Save->Section(EAusteritySlot::Profile, Name));
			Save->SetSection(EAusteritySlot::Profile, Name, Each.Value->AsObject().ToSharedRef());
		}

	TArray<FProof> Proofs;
	for (int32 Which = 0; Which < 13; ++Which) Proofs.Add({FString::Printf(TEXT("hud%d"), Which), Posed(Samples, Which), Back});
	const UiJson::FObject Panels = UiJson::Obj(Samples, TEXT("panels"));
	for (const auto& Each : Panels->Values)
	{
		const UiJson::FObject Model = Each.Value->AsObject();
		Proofs.Add({FString(Each.Key), UiPages::Panel(FName(UiJson::Str(Model, TEXT("panel"))), UiJson::Write(Model.ToSharedRef())), Back});
		Proofs.Last().Dial = UiJson::Num(Model, TEXT("dial"), -1);
		if (const UiJson::FObject Then = UiJson::Obj(Model, TEXT("then")))
		{
			Proofs.Last().Then = UiJson::Write(Then.ToSharedRef());
			Proofs.Last().Pose = UiJson::Num(Model, TEXT("pose"), 0.2);
		}
	}
	Proofs.Append({
		{TEXT("title"), UiPages::Title(), Back},
		{TEXT("outings"), UiPages::Chooser(TEXT("lifeMenu")), Back},
		{TEXT("night"), UiPages::Chooser(TEXT("nightMenu")), Back},
		{TEXT("jobs"), UiPages::Chooser(TEXT("streetJobs")), Back},
		{TEXT("garage"), UiPages::Chooser(TEXT("garage")), Back},
		{TEXT("medals"), UiMenu::Medals(), Back},
		{TEXT("credits"), UiMenu::Credits(), Back},
		{TEXT("ask"), UiMenu::Ask(TEXT("Start over?"), TEXT("Your story is at “Break the cordon”. The next checkpoint of a new one takes its place."), TEXT("Start a new story"), nullptr), Back},
		{TEXT("pause"), UiPages::Pause(), Back},
		{TEXT("settings"), UiPages::Settings(), Back},
		{TEXT("settings_sound"), UiPages::Settings(TEXT("sound")), Back},
		{TEXT("settings_subtitles"), UiPages::Settings(TEXT("subtitles")), Back},
		{TEXT("settings_comfort"), UiPages::Settings(TEXT("comfort")), Back},
		{TEXT("settings_driving"), UiPages::Settings(TEXT("driving")), Back},
		{TEXT("settings_controls"), UiPages::Settings(TEXT("controls")), Back},
		{TEXT("map"), UiPages::Map(), Back},
		{TEXT("buses"), UiPages::Buses(), Back},
		{TEXT("photo"), UiPages::Photo(), Back},
		{TEXT("album"), UiPages::Album(), Back},
	});

	TArray<FString> Wanted, Windows;
	for (const float Second : {0.9f, 2.2f, 3.6f, 7.f})
	{
		FProof& Shot = Proofs.Add_GetRef({FString::Printf(TEXT("opening%d"), FMath::FloorToInt(Second)), UiMenu::Opening(), Back});
		Shot.Second = Second;
	}
	Proofs.Add_GetRef({TEXT("news"), UiMenu::News(TEXT("city"), 5), Back}).Second = 2.2f;
	Only.ParseIntoArray(Wanted, TEXT(","));
	Sizes.ParseIntoArray(Windows, TEXT(","));
	IFileManager::Get().MakeDirectory(*Folder, true);
	FWidgetRenderer* Renderer = new FWidgetRenderer(true, true);
	for (const FProof& Proof : Proofs)
	{
		if (Wanted.Num() && !Wanted.ContainsByPredicate([&](const FString& Each) { return Proof.Name.StartsWith(Each); })) continue;
		const TSharedRef<FUiScreen> Screen = Proof.Screen;
		Screen->Stage = &Stage;
		if (UAusterityState* State = Stage.State()) State->PanelDial = Proof.Dial >= 0 ? Proof.Dial : UiJson::Num(Samples, TEXT("dial"));
		// Somewhere to go, for the route.
		if (Proof.Name == TEXT("map")) UiRoute::SetPin(FVector2f(602, -4));
		Screen->Open();
		// Normally long enough for every entrance to finish.
		for (int32 Beat = 0; Screen->Name() != TEXT("hud") && Beat < FMath::RoundToInt(Proof.Second * 10); ++Beat)
		{
			Screen->Age += 0.1f;
			Screen->Tick(0.1f);
		}
		if (!Proof.Then.IsEmpty())
		{
			Stage.State()->OnPanelUpdated.Broadcast(FName(UiJson::Str(UiJson::Parse(Proof.Then), TEXT("panel"))), Proof.Then);
			Screen->Tick(Proof.Pose);
		}
		for (const FString& Window : Windows)
		{
			FString Wide, High;
			if (!Window.Split(TEXT("x"), &Wide, &High)) continue;
			const FVector2D Size(FCString::Atoi(*Wide), FCString::Atoi(*High));
			UTextureRenderTarget2D* Target = FWidgetRenderer::CreateTargetFor(Size, TF_Bilinear, false);
			Target->AddToRoot();
			const TSharedRef<SUiProof> Widget = SNew(SUiProof, &Stage, Screen, Proof.Back);
			// Twice more than needed: the first pass loads pictures and fills the glyph atlas, the second settles the focus.
			for (int32 Pass = 0; Pass < 3; ++Pass)
			{
				Renderer->DrawWidget(Target, Widget, Size, 0.f);
#if WITH_EDITOR
				FTextureCompilingManager::Get().FinishAllCompilation();
#endif
				FlushRenderingCommands();
			}
			TArray<FColor> Pixels;
			Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels);
			for (FColor& Pixel : Pixels) Pixel.A = 255;
			TArray64<uint8> Png;
			FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, Png);
			const FString File = Folder / FString::Printf(TEXT("%s-%s.png"), *Proof.Name, *Window);
			FFileHelper::SaveArrayToFile(Png, *File);
			UE_LOG(LogAusterity, Display, TEXT("Printed %s"), *File);
			Target->RemoveFromRoot();
		}
	}
	for (const TPair<FString, UiJson::FObject>& Each : Kept) Save->SetSection(EAusteritySlot::Profile, Each.Key, Each.Value ? Each.Value.ToSharedRef() : MakeShared<FJsonObject>());
	BeginCleanup(Renderer);
	FlushRenderingCommands();
	return true;
}
#else
bool UiGallery::Run(UUiStage& Stage) { return false; }
#endif
