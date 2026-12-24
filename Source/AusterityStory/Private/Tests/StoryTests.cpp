#if WITH_DEV_AUTOMATION_TESTS

#include "AusterityData.h"
#include "AusterityLog.h"
#include "AusteritySave.h"
#include "AusterityStory.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/DefaultPawn.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "StoryActors.h"
#include "StoryCoda.h"
#include "StoryJson.h"
#include "StoryRunner.h"
#include "StoryScript.h"

namespace
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	/** An empty city: one floor, an office above it and a pawn. Everything else comes from the story's stand-ins or real classes. */
	struct FTestCity
	{
		UGameInstance* Instance = nullptr;
		UWorld* World = nullptr;

		explicit FTestCity(const FString& Folder)
		{
			Instance = NewObject<UGameInstance>(GEngine);
			Instance->AddToRoot();
			Instance->InitializeStandalone(TEXT("StoryTestWorld"));
			World = Instance->GetWorld();
			World->GetSubsystem<UAusterityStory>();
			UAusteritySave::Get(World)->SetDirectory(Folder);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			World->GetWorldSettings()->NotifyBeginPlay();
			AAusterityStoryProp* Floor = World->SpawnActor<AAusterityStoryProp>();
			for (UStaticMeshComponent* Slab : {
					 Floor->Part(AAusterityStoryProp::EShape::Box, FVector(0, 0, -50), FVector(200000, 200000, 100), FLinearColor::Gray, FRotator::ZeroRotator, true),
					 Floor->Part(AAusterityStoryProp::EShape::Box, FVector(-22700, -27500, 500), FVector(2400, 1600, 20), FLinearColor::Gray, FRotator::ZeroRotator, true) })
			{
				Slab->SetMobility(EComponentMobility::Static);
				Slab->SetCollisionProfileName(TEXT("BlockAll"));
			}
			ADefaultPawn* Pawn = World->SpawnActor<ADefaultPawn>(FVector(0, 0, 100), FRotator::ZeroRotator);
			UAusterityState::Get(World)->PlayerOnFoot = Pawn;
		}

		~FTestCity()
		{
			World->EndPlay(EEndPlayReason::Quit);
			Instance->Shutdown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
			Instance->RemoveFromRoot();
		}

		void Tick(float Seconds = 1.f / 30)
		{
			World->Tick(LEVELTICK_All, Seconds);
			GFrameCounter++;
		}
		void Run(float Seconds)
		{
			for (float T = 0; T < Seconds; T += 1.f / 30) Tick();
		}
		UAusterityStory* Story() const { return UAusterityStory::Get(World); }
		UAusterityState* State() const { return UAusterityState::Get(World); }
	};

	FString Scratch(const TCHAR* Name)
	{
		const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Tests/story") / Name);
		IFileManager::Get().DeleteDirectory(*Folder, false, true);
		return Folder;
	}

	bool Play(FAutomationTestBase& Test, const TCHAR* Name, FStoryRunner::FOptions Options)
	{
		const FString Folder = Scratch(Name);
		FTestCity City(Folder);
		City.Story()->Begin();
		FStoryRunner Runner(City.World, Options);
		for (int32 I = 0; I < 30 * 600; I++)
		{
			City.Tick();
			if (!Runner.Tick(1.f / 30)) break;
		}
		FFileHelper::SaveStringArrayToFile(Runner.Trace, *(Folder / TEXT("trace.jsonl")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		for (const FString& Failure : Runner.Failures) Test.AddError(Failure);
		Test.TestTrue(TEXT("The run reached its end"), Runner.Passed());
		return Runner.Passed();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStoryScriptTest, "Austerity.Story.Script", Flags)
bool FStoryScriptTest::RunTest(const FString&)
{
	const FStoryScript& Script = FStoryScript::Get();
	const TSharedPtr<FJsonObject> Cues = AusterityData::Load(TEXT("audio/cues.json"));
	TestTrue(TEXT("The audio cues are readable"), Cues.IsValid());
	const FString Known = Cues ? StoryJson::Text(Cues.ToSharedRef()) : FString();
	const auto CheckLine = [&](const FAusterityLine& Line, const FString& Where) {
		TestFalse(Where + TEXT(" has text"), Line.Text.IsEmpty());
		TestFalse(Where + TEXT(" has English"), Line.English.IsEmpty());
		TestTrue(Where + TEXT(" has a voice: ") + Line.CueId.ToString(), Known.Contains(TEXT("\"") + Line.CueId.ToString() + TEXT("\"")));
	};
	for (uint32 Stage = 0; Stage < AUS_STAGE_COUNT; Stage++)
	{
		const FStoryBeat& Beat = Script.Beat(Stage, AUS_SUPPLY_CITY);
		TestEqual(TEXT("Stage order"), Beat.Id, FStoryScript::StageName(Stage));
		TestFalse(TEXT("Title"), Beat.Title.IsEmpty() || Beat.Hint.IsEmpty());
		CheckLine(Beat.Line, Beat.Id.ToString());
	}
	CheckLine(Script.Beat(AUS_STAGE_FREE, AUS_SUPPLY_BLOCK).Line, TEXT("The block ending"));
	CheckLine(Script.Retry, TEXT("Detained"));
	TestEqual(TEXT("On-air cuts"), Script.OnAir.Num(), 3);
	TestEqual(TEXT("Heat reports"), Script.Heat.Num(), 6);
	TestEqual(TEXT("The last beat"), Script.Water.Text, FString(TEXT("S-a dat apă!")));
	TestEqual(TEXT("The answer"), Script.Shut.Text, FString(TEXT("Închide, că se duce!")));
	for (const FAusterityLine& Line : Script.OnAir) CheckLine(Line, TEXT("On air"));
	for (const FAusterityLine& Line : Script.Heat) CheckLine(Line, TEXT("Radio Bloc"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStoryCodaTest, "Austerity.Story.Coda", Flags)
bool FStoryCodaTest::RunTest(const FString&)
{
	using EBeat = FStoryCoda::EBeat;
	FStoryCoda Coda;
	FStoryCoda::FSeen Seen;
	Seen.bWater = true;
	Seen.bEngineOn = true;
	Seen.CarToDoor = 24;
	Seen.PlayerToDoor = 24;
	const auto Until = [&](double Limit) {
		for (double T = 0; T < Limit; T += 0.05)
			if (const EBeat Beat = Coda.Tick(0.05, Seen); Beat != EBeat::None) return Beat;
		return EBeat::None;
	};
	TestTrue(TEXT("A running engine ends nothing"), Until(30) == EBeat::None);
	Seen.bEngineOn = false;
	TestTrue(TEXT("Parked"), Until(1) == EBeat::Parked);
	TestTrue(TEXT("Silence first"), Until(4) == EBeat::None);
	Seen.SpeedKmh = 20;
	TestTrue(TEXT("Driving off takes it back"), Until(10) == EBeat::None && Coda.Now() == FStoryCoda::EStep::Waiting);
	Seen.SpeedKmh = 0;
	TestTrue(TEXT("Parked again"), Until(1) == EBeat::Parked);
	Seen.bOnFoot = true;
	TestTrue(TEXT("The first window"), Until(5) == EBeat::Water);
	TestTrue(TEXT("The second one takes its time"), Until(3) == EBeat::None);
	Seen.PlayerToDoor = 8;
	TestTrue(TEXT("and answers near the door"), Until(1) == EBeat::Shut);
	TestTrue(TEXT("Once is enough"), Until(60) == EBeat::None && Coda.IsDone());

	// Somebody in a hurry still hears both before the door.
	Coda.Reset(false);
	Seen.PlayerToDoor = 23;
	TArray<double> At;
	for (; Seen.PlayerToDoor > 0; Seen.PlayerToDoor -= 6.4 * 0.05)
		if (const EBeat Beat = Coda.Tick(0.05, Seen); Beat == EBeat::Water || Beat == EBeat::Shut) At.Add(Seen.PlayerToDoor);
	TestTrue(TEXT("Sprinting: both before the door"), At.Num() == 2 && At.Last() > 1.5);

	Seen = {};
	Seen.CarToDoor = 20;
	Seen.bOnFoot = true;
	Coda.Reset(false);
	TestTrue(TEXT("Not before there is water"), Until(30) == EBeat::None);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStoryCityTest, "Austerity.Story.Campaign.City", Flags)
bool FStoryCityTest::RunTest(const FString&) { return Play(*this, TEXT("city"), {}); }

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStoryBlockTest, "Austerity.Story.Campaign.Block", Flags)
bool FStoryBlockTest::RunTest(const FString&)
{
	FStoryRunner::FOptions Options;
	Options.bBlock = true;
	return Play(*this, TEXT("block"), Options);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStoryReloadTest, "Austerity.Story.Checkpoints.Every", Flags)
bool FStoryReloadTest::RunTest(const FString&)
{
	FStoryRunner::FOptions Options;
	Options.bReload = true;
	const bool bCity = Play(*this, TEXT("reload-city"), Options);
	Options.bBlock = true;
	return Play(*this, TEXT("reload-block"), Options) && bCity;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStoryDamageTest, "Austerity.Story.Checkpoints.Damaged", Flags)
bool FStoryDamageTest::RunTest(const FString&)
{
	const FString Folder = Scratch(TEXT("damaged"));
	FString File;
	int32 Condition = 0;
	{
		FTestCity City(Folder);
		City.Story()->Begin();
		TestFalse(TEXT("A new story does not write a save"), City.Story()->HasCheckpoint());
		FStoryRunner::FOptions Options;
		Options.StopAt = TEXT("alex");
		FStoryRunner Runner(City.World, Options);
		for (int32 I = 0; I < 30 * 120 && Runner.Tick(1.f / 30); I++) City.Tick();
		TestTrue(TEXT("Reached Alex"), Runner.Passed());
		// A dented car, saved with the next checkpoint.
		if (IAusterityVehicle* Dacia = Cast<IAusterityVehicle>(City.Story()->Dacia())) Dacia->ApplyImpact(FVector::ZeroVector, FVector::ZeroVector, 37);
		City.Story()->Checkpoint();
		if (const IAusterityVehicle* Dacia = Cast<IAusterityVehicle>(City.Story()->Dacia())) Condition = FMath::RoundToInt32(Dacia->VehicleStatus().Condition);
		File = UAusteritySave::Get(City.World)->FileFor(EAusteritySlot::Campaign);
	}
	TestTrue(TEXT("The save is on disk"), IFileManager::Get().FileExists(*File));
	FString Good;
	FFileHelper::LoadFileToString(Good, *File);

	const auto Load = [&](const FString& Case, const FString& Stage, int32 Lei) {
		FTestCity City(Folder);
		const bool bLoaded = City.Story()->Continue();
		City.Run(1);
		TestEqual(Case + TEXT(": loads"), bLoaded, !Stage.IsEmpty());
		if (!bLoaded) return;
		TestEqual(Case + TEXT(": stage"), City.Story()->Stage().ToString(), Stage);
		TestEqual(Case + TEXT(": lei"), City.State()->Money(), Lei);
		if (const IAusterityVehicle* Dacia = Cast<IAusterityVehicle>(City.Story()->Dacia()))
			TestEqual(Case + TEXT(": the car's dents"), FMath::RoundToInt32(Dacia->VehicleStatus().Condition), Condition);
		TestTrue(Case + TEXT(": in the car"), City.State()->PlayerVehicle.IsValid());
	};
	IFileManager& Files = IFileManager::Get();
	Load(TEXT("Good save"), TEXT("alex"), 120);

	// The power went while writing: half a temporary file next to the good one.
	FFileHelper::SaveStringToFile(Good.Left(Good.Len() / 2), *(File + TEXT(".writing")));
	Load(TEXT("Interrupted write"), TEXT("alex"), 120);

	// The power went between the two renames: only the previous save and the temporary one exist.
	Files.Move(*(File + TEXT(".previous")), *File, true);
	Load(TEXT("Interrupted rename"), TEXT("alex"), 120);
	Files.Delete(*(File + TEXT(".writing")));

	// A flipped byte: the previous save takes over.
	FString Bad = Good;
	Bad[Bad.Len() / 2] = Bad[Bad.Len() / 2] == 'x' ? 'y' : 'x';
	FFileHelper::SaveStringToFile(Bad, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	Load(TEXT("Damaged file"), TEXT("alex"), 120);
	TestTrue(TEXT("The damaged file is kept for a look"), Files.FileExists(*(File + TEXT(".damaged"))));

	// Nothing readable at all.
	FFileHelper::SaveStringToFile(TEXT("apă rece"), *File);
	FFileHelper::SaveStringToFile(TEXT("apă rece"), *(File + TEXT(".previous")));
	Load(TEXT("Nothing left"), TEXT(""), 0);

	// Readable, but with impossible values in it.
	{
		FTestCity City(Folder);
		const TSharedRef<FJsonObject> Odd = StoryJson::Make({
			{ TEXT("rules"), StoryJson::Make({ { TEXT("stage"), TEXT("desk") }, { TEXT("upstairs"), false }, { TEXT("relays"), 9999 }, { TEXT("signal"), -4 } }) },
			{ TEXT("lei"), -50 }, { TEXT("stars"), 77 }, { TEXT("driving"), true }, { TEXT("hero"), TEXT("Militari") } });
		UAusteritySave::Get(City.World)->SetSection(EAusteritySlot::Campaign, TEXT("campaign"), Odd);
		TestTrue(TEXT("Odd values load"), City.Story()->Continue());
		City.Run(1);
		TestEqual(TEXT("A broken desk save goes back to the lift"), City.Story()->Stage(), FName(TEXT("lift")));
		TestTrue(TEXT("Lei and stars are in range"), City.State()->Money() == 0 && City.State()->Stars() <= 5);
		TestFalse(TEXT("On foot at home"), City.State()->PlayerVehicle.IsValid());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStoryArrestTest, "Austerity.Story.Detained", Flags)
bool FStoryArrestTest::RunTest(const FString&)
{
	FTestCity City(Scratch(TEXT("detained")));
	City.Story()->Begin();
	City.Run(0.5);
	const TSharedRef<FJsonObject> Saved = StoryJson::Make({
		{ TEXT("rules"), StoryJson::Make({ { TEXT("stage"), TEXT("hold") }, { TEXT("signal"), 16.5 }, { TEXT("cuts"), 2 }, { TEXT("clock"), 300 } }) },
		{ TEXT("lei"), 210 }, { TEXT("stars"), 4 } });
	UAusteritySave::Get(City.World)->SetSection(EAusteritySlot::Campaign, TEXT("campaign"), Saved);
	TestTrue(TEXT("Loads the broadcast"), City.Story()->Continue());
	City.Run(0.2);
	const double Before = City.Story()->Campaign().State.signal;
	City.Story()->Detained();
	TestEqual(TEXT("The broadcast keeps its stage"), City.Story()->Stage(), FName(TEXT("hold")));
	TestTrue(TEXT("It costs ten seconds of signal"), FMath::IsNearlyEqual(City.Story()->Campaign().State.signal, Before - 10, 0.01));
	TestEqual(TEXT("Four stars stay"), City.State()->Stars(), 4);
	TestEqual(TEXT("The neighbours paid"), City.State()->Money(), 210);
	TestEqual(TEXT("One fine"), int32(City.Story()->Campaign().State.fines), 1);
	return true;
}

#endif
