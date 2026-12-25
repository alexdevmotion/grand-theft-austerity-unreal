#include "AusteritySave.h"

#include "AusterityLog.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/Base64.h"
#include "Misc/SecureHash.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
	FString Encode(const TSharedRef<FJsonObject>& Object)
	{
		FString Text;
		FJsonSerializer::Serialize(Object, TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text));
		return Text;
	}

	/** First line is the MD5 of the rest. */
	TSharedPtr<FJsonObject> Decode(const FString& Path)
	{
		FString Raw, Hash, Body;
		if (!FFileHelper::LoadFileToString(Raw, *Path) || !Raw.Split(TEXT("\n"), &Hash, &Body)) return nullptr;
		if (FMD5::HashAnsiString(*FBase64::Encode(Body)) != Hash) return nullptr;
		TSharedPtr<FJsonObject> Object;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Body), Object) || !Object) return nullptr;
		double Saved = 0;
		if (!Object->TryGetNumberField(TEXT("version"), Saved) || Saved > UAusteritySave::Version) return nullptr;
		return Object;
	}
}

UAusteritySave* UAusteritySave::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UAusteritySave>() : nullptr;
}

void UAusteritySave::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (!Directory.IsEmpty()) return;
	Directory = FPaths::ProjectSavedDir() / TEXT("Progress");
	// A scripted run (docs/testing.md) starts as a new player and leaves the real one's progress alone.
	// Decided here, because the settings and the controls read their saves before the script starts.
	const TCHAR* Line = FCommandLine::Get();
	FString Script, Out;
	if (GIsEditor || !(FParse::Value(Line, TEXT("AusterityPlay="), Script) || FParse::Value(Line, TEXT("AusterityPerf="), Script) || FParse::Param(Line, TEXT("AusterityCheck")))) return;
	Directory = (FParse::Value(Line, TEXT("AusterityOut="), Out) ? Out : FPaths::ProjectSavedDir()) / TEXT("ScriptProgress");
	IFileManager::Get().DeleteDirectory(*Directory, false, true);
}

void UAusteritySave::SetDirectory(const FString& Path)
{
	Directory = Path;
	Slots.Reset();
}

FString UAusteritySave::File(EAusteritySlot Slot) const
{
	static const TCHAR* Names[] = { TEXT("profile"), TEXT("campaign"), TEXT("outing") };
	return Directory / Names[static_cast<int32>(Slot)] + TEXT(".save");
}

UAusteritySave::FSlot& UAusteritySave::Open(EAusteritySlot Slot) const
{
	if (FSlot* Existing = Slots.Find(Slot)) return *Existing;
	FSlot& Next = Slots.Add(Slot);
	const FString Path = File(Slot);
	TSharedPtr<FJsonObject> Root = Decode(Path);
	if (!Root && IFileManager::Get().FileExists(*Path))
	{
		UE_LOG(LogAusterity, Warning, TEXT("%s is damaged, trying the previous save"), *Path);
		IFileManager::Get().Move(*(Path + TEXT(".damaged")), *Path, true);
	}
	if (!Root) Root = Decode(Path + TEXT(".previous"));
	const TSharedPtr<FJsonObject>* Sections = nullptr;
	if (Root && Root->TryGetObjectField(TEXT("sections"), Sections)) Next.Sections = *Sections;
	return Next;
}

bool UAusteritySave::Has(EAusteritySlot Slot) const
{
	const FSlot& Opened = Open(Slot);
	return Opened.Sections && Opened.Sections->Values.Num() > 0;
}

TSharedPtr<FJsonObject> UAusteritySave::Section(EAusteritySlot Slot, const FString& Name) const
{
	const FSlot& Opened = Open(Slot);
	const TSharedPtr<FJsonObject>* Found = nullptr;
	return Opened.Sections && Opened.Sections->TryGetObjectField(Name, Found) ? *Found : nullptr;
}

void UAusteritySave::SetSection(EAusteritySlot Slot, const FString& Name, const TSharedRef<FJsonObject>& Value)
{
	FSlot& Opened = Open(Slot);
	if (!Opened.Sections) Opened.Sections = MakeShared<FJsonObject>();
	Opened.Sections->SetObjectField(Name, Value);
}

bool UAusteritySave::Flush(EAusteritySlot Slot)
{
	FSlot& Opened = Open(Slot);
	if (!Opened.Sections) return false;
	const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("version"), Version);
	Root->SetObjectField(TEXT("sections"), Opened.Sections);
	const FString Body = Encode(Root);
	const FString Path = File(Slot), Temporary = Path + TEXT(".writing");
	IFileManager& Files = IFileManager::Get();
	Files.MakeDirectory(*Directory, true);
	if (!FFileHelper::SaveStringToFile(FMD5::HashAnsiString(*FBase64::Encode(Body)) + TEXT("\n") + Body, *Temporary,
			FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		UE_LOG(LogAusterity, Error, TEXT("Could not write %s"), *Temporary);
		return false;
	}
	if (Files.FileExists(*Path)) Files.Move(*(Path + TEXT(".previous")), *Path, true);
	return Files.Move(*Path, *Temporary, true);
}

void UAusteritySave::Clear(EAusteritySlot Slot)
{
	Slots.Remove(Slot);
	const FString Path = File(Slot);
	for (const TCHAR* Suffix : { TEXT(""), TEXT(".previous"), TEXT(".writing") })
		IFileManager::Get().Delete(*(Path + Suffix), false, true, true);
}
