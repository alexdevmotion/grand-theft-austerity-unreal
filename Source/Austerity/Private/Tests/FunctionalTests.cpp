// Runs every script in Tests/functional in the real map, with the same key events a player sends.
//   Tools/ue test Austerity.Functional                 all of them
//   Tools/ue test Austerity.Functional.escape          one

#include "AusterityHarness.h"
#include "AusteritySave.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Tests/AutomationCommon.h"

#if WITH_AUTOMATION_TESTS

namespace
{
	UAusterityHarness* LiveHarness()
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
			if ((Context.WorldType == EWorldType::PIE || Context.WorldType == EWorldType::Game) && Context.World() && Context.World()->HasBegunPlay())
				return UAusterityHarness::Get(Context.World());
		return nullptr;
	}
}

class FPlayScript : public IAutomationLatentCommand
{
public:
	FPlayScript(FAutomationTestBase* InTest, const FString& InFile) : Test(InTest), File(InFile) {}

	virtual bool Update() override
	{
		UAusterityHarness* Harness = LiveHarness();
		if (!bStarted)
		{
			if (Begun == 0) Begun = FPlatformTime::Seconds();
			if (!Harness)
			{
				if (FPlatformTime::Seconds() - Begun < 180) return false;
				Test->AddError(TEXT("The map never started"));
				return true;
			}
			// Tests must not read or write the player's own saves.
			const FString Scratch = FPaths::ProjectSavedDir() / TEXT("TestProgress") / FPaths::GetBaseFilename(File);
			IFileManager::Get().DeleteDirectory(*Scratch, false, true);
			if (UAusteritySave* Save = UAusteritySave::Get(Harness->GetWorld())) Save->SetDirectory(Scratch);
			bStarted = true;
			if (!Harness->Play(File)) { Test->AddError(TEXT("Cannot play ") + File); return true; }
			return false;
		}
		if (!Harness) { Test->AddError(TEXT("The game ended while the script was playing")); return true; }
		if (Harness->IsRunning()) return false;
		for (const FString& Problem : Harness->Problems()) Test->AddError(Problem);
		return true;
	}

private:
	FAutomationTestBase* Test;
	FString File;
	double Begun = 0;
	bool bStarted = false;
};

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FAusterityFunctional, "Austerity.Functional",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

void FAusterityFunctional::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Tests/functional"));
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(Folder / TEXT("*.json")), true, false);
	Files.Sort();
	for (const FString& File : Files)
	{
		Names.Add(FPaths::GetBaseFilename(File));
		Commands.Add(Folder / File);
	}
}

bool FAusterityFunctional::RunTest(const FString& File)
{
	FString Text, Start = TEXT("story");
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root))
	{
		AddError(TEXT("Malformed ") + File);
		return false;
	}
	AutomationOpenMap(TEXT("/Game/Maps/Romania"), true);
	ADD_LATENT_AUTOMATION_COMMAND(FPlayScript(this, File));
	return true;
}

#endif
