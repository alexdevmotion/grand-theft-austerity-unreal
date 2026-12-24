#include "AusteritySettings.h"

#include "AusteritySave.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GenericPlatform/GenericPlatformMisc.h"
#include "HAL/PlatformMisc.h"
#include "JsonObjectConverter.h"

UAusteritySettings* UAusteritySettings::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UAusteritySettings>() : nullptr;
}

const FAusterityPreferences& UAusteritySettings::Read(const UObject* WorldContext)
{
	static const FAusterityPreferences Fallback;
	const UAusteritySettings* Settings = Get(WorldContext);
	return Settings ? Settings->Preferences : Fallback;
}

FAusterityPreferences UAusteritySettings::Defaults()
{
	FAusterityPreferences Fresh;
	// Somebody whose Mac speaks Romanian needs no translation underneath.
	for (const FString& Language : FPlatformMisc::GetPreferredLanguages())
		if (Language.StartsWith(TEXT("ro")) || Language.StartsWith(TEXT("mo"))) Fresh.bEnglish = false;
	return Fresh;
}

void UAusteritySettings::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Preferences = Defaults();
	const UAusteritySave* Save = Collection.InitializeDependency<UAusteritySave>();
	if (const TSharedPtr<FJsonObject> Saved = Save->Section(EAusteritySlot::Profile, TEXT("preferences")))
	{
		// A field added since the save keeps its default.
		FAusterityPreferences Loaded = Preferences;
		if (FJsonObjectConverter::JsonObjectToUStruct(Saved.ToSharedRef(), &Loaded)) Preferences = Loaded;
	}
}

void UAusteritySettings::Set(const FAusterityPreferences& Next)
{
	Preferences = Next;
	if (UAusteritySave* Save = GetGameInstance()->GetSubsystem<UAusteritySave>())
	{
		const TSharedRef<FJsonObject> Saved = MakeShared<FJsonObject>();
		if (FJsonObjectConverter::UStructToJsonObject(FAusterityPreferences::StaticStruct(), &Preferences, Saved))
		{
			Save->SetSection(EAusteritySlot::Profile, TEXT("preferences"), Saved);
			Save->Flush(EAusteritySlot::Profile);
		}
	}
	OnChanged.Broadcast(Preferences);
}

void UAusteritySettings::Reset()
{
	Set(Defaults());
}
