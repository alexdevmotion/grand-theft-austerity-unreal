// Fast checks that need no map. Tools/smoke.sh runs these before every landing.

#include "AusterityAxes.h"
#include "AusterityData.h"
#include "AusterityEvents.h"
#include "AusteritySave.h"
#include "AusterityState.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "austerity_sim.h"

#if WITH_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags Quick = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	/** A game instance with its subsystems and an empty world, thrown away afterwards. */
	struct FScratchGame
	{
		UGameInstance* Game;
		FString Folder;

		explicit FScratchGame(const TCHAR* Name)
		{
			Game = NewObject<UGameInstance>(GEngine);
			Game->AddToRoot();
			Game->InitializeStandalone();
			Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("TestProgress") / Name);
			IFileManager::Get().DeleteDirectory(*Folder, false, true);
			Save()->SetDirectory(Folder);
		}
		~FScratchGame()
		{
			UWorld* World = Game->GetWorld();
			Game->Shutdown();
			if (World) { GEngine->DestroyWorldContext(World); World->DestroyWorld(false); }
			Game->RemoveFromRoot();
		}
		UAusteritySave* Save() const { return Game->GetSubsystem<UAusteritySave>(); }
		/** Forget what is in memory, so the next read comes from the disk. */
		void Reopen() const { Save()->SetDirectory(Folder); }

		void Write(EAusteritySlot Slot, const TCHAR* Stage) const
		{
			const TSharedRef<FJsonObject> Section = MakeShared<FJsonObject>();
			Section->SetStringField(TEXT("stage"), Stage);
			Save()->SetSection(Slot, TEXT("test"), Section);
			Save()->Flush(Slot);
		}
		FString Read(EAusteritySlot Slot) const
		{
			FString Stage;
			if (const TSharedPtr<FJsonObject> Section = Save()->Section(Slot, TEXT("test"))) Section->TryGetStringField(TEXT("stage"), Stage);
			return Stage;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAusterityAxesTest, "Austerity.Core.Axes", Quick)
bool FAusterityAxesTest::RunTest(const FString&)
{
	TestEqual(TEXT("forward is -Z in the original and +X here"), AusterityAxes::FromRef(0, 0, -1), FVector(100, 0, 0));
	TestEqual(TEXT("right stays right"), AusterityAxes::FromRef(1, 0, 0), FVector(0, 100, 0));
	TestEqual(TEXT("up is up"), AusterityAxes::FromRef(0, 1, 0), FVector(0, 0, 100));
	const FVector There(-286.5, 1.25, 226.75);
	TestEqual(TEXT("round trip"), AusterityAxes::ToRef(AusterityAxes::FromRef(There)), There);
	// Yaw 90 degrees to the left faces -X in the original, which is -Y here.
	TestEqual(TEXT("yaw"), AusterityAxes::RotationFromRef(HALF_PI).Vector(), AusterityAxes::FromRef(-1, 0, 0) / 100, 1e-4f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAusterityDataTest, "Austerity.Core.Data", Quick)
bool FAusterityDataTest::RunTest(const FString&)
{
	TArray<FString> Files;
	const FString Folder = AusterityData::Path(TEXT(""));
	IFileManager::Get().FindFilesRecursive(Files, *Folder, TEXT("*.json"), true, false);
	TestTrue(TEXT("there is data"), Files.Num() > 0);
	for (const FString& File : Files)
	{
		FString Text;
		TSharedPtr<FJsonValue> Value;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(FFileHelper::LoadFileToString(Text, *File) ? Text : FString());
		if (!FJsonSerializer::Deserialize(Reader, Value)) AddError(FString::Printf(TEXT("%s: %s"), *File, *Reader->GetErrorMessage()));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAusterityBloodTest, "Austerity.Core.Blood", Quick)
bool FAusterityBloodTest::RunTest(const FString&)
{
	TestEqual(TEXT("the linked library matches the header"), aus_abi_version(), AUS_ABI_VERSION);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAusteritySaveTest, "Austerity.Core.SaveRecovery", Quick)
bool FAusteritySaveTest::RunTest(const FString&)
{
	const FScratchGame Game(TEXT("recovery"));
	const FString File = Game.Folder / TEXT("campaign.save");
	TestFalse(TEXT("nothing saved yet"), Game.Save()->Has(EAusteritySlot::Campaign));
	Game.Write(EAusteritySlot::Campaign, TEXT("meter"));
	Game.Write(EAusteritySlot::Campaign, TEXT("escape"));
	Game.Reopen();
	TestEqual(TEXT("a save survives a restart"), Game.Read(EAusteritySlot::Campaign), FString(TEXT("escape")));

	// The power went while the next save was being written.
	FFileHelper::SaveStringToFile(FString(TEXT("half a fi")), *(File + TEXT(".writing")));
	Game.Reopen();
	TestEqual(TEXT("an interrupted write changes nothing"), Game.Read(EAusteritySlot::Campaign), FString(TEXT("escape")));

	// The file itself is damaged.
	AddExpectedMessage(TEXT("is damaged"), ELogVerbosity::Warning);
	FString Text;
	FFileHelper::LoadFileToString(Text, *File);
	FFileHelper::SaveStringToFile(Text.LeftChop(12) + TEXT("############"), *File);
	Game.Reopen();
	TestEqual(TEXT("a damaged file falls back to the previous save"), Game.Read(EAusteritySlot::Campaign), FString(TEXT("meter")));
	TestTrue(TEXT("the damaged file is kept for a look"), IFileManager::Get().FileExists(*(File + TEXT(".damaged"))));

	// After the recovery the game must be able to save again, and lose nothing.
	Game.Write(EAusteritySlot::Campaign, TEXT("alex"));
	Game.Reopen();
	TestEqual(TEXT("saving works after a recovery"), Game.Read(EAusteritySlot::Campaign), FString(TEXT("alex")));

	Game.Save()->Clear(EAusteritySlot::Campaign);
	Game.Reopen();
	TestFalse(TEXT("a cleared slot stays clear"), Game.Save()->Has(EAusteritySlot::Campaign));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAusterityIsolationTest, "Austerity.Core.SlotIsolation", Quick)
bool FAusterityIsolationTest::RunTest(const FString&)
{
	const FScratchGame Game(TEXT("isolation"));
	Game.Write(EAusteritySlot::Campaign, TEXT("petition"));
	const FString File = Game.Folder / TEXT("campaign.save");
	const FDateTime Written = IFileManager::Get().GetTimeStamp(*File);
	FString Before, After;
	FFileHelper::LoadFileToString(Before, *File);
	Game.Write(EAusteritySlot::Outing, TEXT("line"));
	Game.Write(EAusteritySlot::Profile, TEXT("records"));
	Game.Save()->Clear(EAusteritySlot::Outing);
	FFileHelper::LoadFileToString(After, *File);
	TestEqual(TEXT("an outing and a garage record leave the campaign file alone"), After, Before);
	TestTrue(TEXT("and do not even touch it"), IFileManager::Get().GetTimeStamp(*File) == Written);
	Game.Reopen();
	TestEqual(TEXT("the campaign still loads"), Game.Read(EAusteritySlot::Campaign), FString(TEXT("petition")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAusterityStateTest, "Austerity.Core.State", Quick)
bool FAusterityStateTest::RunTest(const FString&)
{
	const FScratchGame Game(TEXT("state"));
	UAusterityState* State = Game.Game->GetSubsystem<UAusterityState>();
	int32 Told = 0;
	State->OnStars.AddLambda([&](int32, bool) { Told++; });
	State->AddHeat(9);
	TestEqual(TEXT("five stars is the most"), State->Stars(), 5);
	State->SetSearching(true);
	State->SetHeat(0);
	TestFalse(TEXT("nobody searches at zero stars"), State->IsSearching());
	TestEqual(TEXT("each change is told once"), Told, 3);
	State->SetMoney(10);
	State->AddMoney(-25, TEXT("fine"));
	TestEqual(TEXT("a fine cannot make a debt"), State->Money(), 0);

	FString Result;
	State->OpenPanel(TEXT("first"), TEXT("{}"), FAusterityPanelResult::CreateLambda([&](const FString& Json)
	{
		Result = Json;
		State->OpenPanel(TEXT("second"), TEXT("{}"), FAusterityPanelResult());
	}));
	State->ClosePanel(TEXT("done"));
	TestEqual(TEXT("the result reaches the opener"), Result, FString(TEXT("done")));
	TestEqual(TEXT("a callback may open the next panel"), State->Panel(), FName(TEXT("second")));
	return true;
}

#endif
