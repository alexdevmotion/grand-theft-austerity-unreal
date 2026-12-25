#include "AusteritySoundBook.h"

#include "AusterityData.h"
#include "AusterityLog.h"
#include "Engine/GameInstance.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "Misc/PackageName.h"
#include "Sound/SoundSubmix.h"
#include "Sound/SoundWave.h"

UAusteritySoundBook* UAusteritySoundBook::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UAusteritySoundBook>() : nullptr;
}

void UAusteritySoundBook::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UAusterityMix>();
	const TSharedPtr<FJsonObject> File = AusterityData::Load(TEXT("audio/cues.json"));
	const TSharedPtr<FJsonObject>* Rows = nullptr;
	if (!File || !File->TryGetObjectField(TEXT("cues"), Rows)) return;
	for (const auto& [Key, Value] : (*Rows)->Values)
	{
		const TSharedPtr<FJsonObject>& Row = Value->AsObject();
		FAusterityCue& Cue = Cues.Add(FName(FString(Key)));
		Cue.Id = FName(FString(Key));
		Cue.Bank = Row->GetStringField(TEXT("bank"));
		Cue.Speaker = Row->GetStringField(TEXT("speaker"));
		Cue.Text = Row->GetStringField(TEXT("text"));
		Cue.English = Row->GetStringField(TEXT("english"));
		const FString Asset = Row->GetStringField(TEXT("asset"));
		Cue.Asset = FSoftObjectPath(Asset + TEXT(".") + FPackageName::GetShortName(Asset));
		Cue.Duration = Row->GetNumberField(TEXT("duration"));
		Cue.Level = Row->GetNumberField(TEXT("level"));
		Cue.bLoop = Row->HasTypedField<EJson::Array>(TEXT("loop"));
		Row->TryGetBoolField(TEXT("local"), Cue.bLocal);
		const FString Group = Row->GetStringField(TEXT("group"));
		Cue.Bus = Group == TEXT("voices") ? EAusterityBus::Voices : Group == TEXT("music") ? EAusterityBus::Music
			: Group == TEXT("radio") ? (Cue.Text.IsEmpty() ? EAusterityBus::Radio : EAusterityBus::Voices)
			: Group == TEXT("ambience") ? EAusterityBus::Ambience : EAusterityBus::Effects;
		const TArray<TSharedPtr<FJsonValue>>* Captions = nullptr;
		if (Row->TryGetArrayField(TEXT("captions"), Captions))
			for (const TSharedPtr<FJsonValue>& Each : *Captions)
			{
				const TSharedPtr<FJsonObject>& C = Each->AsObject();
				Cue.Captions.Add({ float(C->GetNumberField(TEXT("start"))), float(C->GetNumberField(TEXT("end"))), C->GetStringField(TEXT("text")), C->GetStringField(TEXT("english")) });
			}
	}
	// Load them all quietly at the start, so the first punch does not wait for the disk. Long ones stream their own data later.
	TArray<FSoftObjectPath> Paths;
	for (const auto& [Id, Cue] : Cues)
		if (FPackageName::DoesPackageExist(Cue.Asset.GetLongPackageName())) Paths.Add(Cue.Asset);
		else Absent.Add(Id);
	int32 Missing = 0;
	for (FName Id : Absent) Missing += !Cues[Id].bLocal;
	UE_LOG(LogAusterity, Display, TEXT("Audio: %d cues, %d recordings here, %d kept out of the build, %d missing"), Cues.Num(), Paths.Num(), Absent.Num() - Missing, Missing);
	if (Missing) UE_LOG(LogAusterity, Warning, TEXT("Audio: run Tools/ue py Tools/unreal/build_audio.py"));
	if (Paths.Num() && UAssetManager::IsInitialized()) Loading = UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(Paths));
}

USoundWave* UAusteritySoundBook::Wave(FName Id)
{
	if (const TObjectPtr<USoundWave>* Ready = Waves.Find(Id)) return *Ready;
	FAusterityCue* Cue = Cues.Find(Id);
	if (!Cue)
	{
		if (!Id.IsNone() && !Absent.Contains(Id))
		{
			Absent.Add(Id);
			UE_LOG(LogAusterity, Warning, TEXT("Audio: no cue called %s"), *Id.ToString());
		}
		return nullptr;
	}
	if (Absent.Contains(Id)) return nullptr;
	USoundWave* Wave = Cast<USoundWave>(Cue->Asset.TryLoad());
	if (!Wave)
	{
		Absent.Add(Id);
		return nullptr;
	}
	if (const UAusterityMix* Mix = GetGameInstance()->GetSubsystem<UAusterityMix>()) Wave->SoundSubmixObject = Mix->Bus(Cue->Bus);
	Wave->bLooping = Cue->bLoop;
	// A recording imported from Local/ can be a little longer or shorter than the one in the repository.
	if (Wave->Duration > 0) Cue->Duration = Wave->Duration;
	return Waves.Add(Id, Wave);
}
