#include "UiTape.h"

#include "AusteritySave.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UiPrint.h"
#include "UiStage.h"

bool FUiTape::Toggle(UUiStage& Stage)
{
	const UAusteritySave* Save = Stage.Save();
	if (!bOn && !(Save && UiJson::Strings(UiJson::Obj(Save->Section(EAusteritySlot::Profile, TEXT("plan")), TEXT("archive")), TEXT("done")).Contains(TEXT("viteza")))) return false;
	bOn = !bOn;
	return true;
}

void FUiTape::Tick(UUiStage& Stage, float Seconds)
{
	Scuff = FMath::Max(0.f, Scuff - Seconds);
	const float Amount = bOn ? 1 : Stage.IsReduced() ? 0 : FMath::SmoothStep(0.f, 0.46f, Scuff);
	APlayerController* Player = Stage.Player();
	UWorld* World = Player ? Player->GetWorld() : nullptr;
	if (!World) return;
	if (Amount > 0 && (!Lens.IsValid() || Lens->GetWorld() != World))
	{
		UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/UI/Workshop/M_Tape.M_Tape"), nullptr, LOAD_Quiet | LOAD_NoWarn);
		if (!Material) return;
		FActorSpawnParameters How;
		How.ObjectFlags |= RF_Transient;
		APostProcessVolume* Volume = World->SpawnActor<APostProcessVolume>(How);
		if (!Volume) return;
		UMaterialInstanceDynamic* Film = UMaterialInstanceDynamic::Create(Material, Volume);
		Volume->bUnbound = true;
		Volume->Priority = 100;
		Volume->Settings.AddBlendable(Film, 1);
		Lens = Volume;
		Look = Film;
	}
	if (!Lens.IsValid() || !Look.IsValid()) return;
	Lens->bEnabled = Amount > 0;
	Look->SetScalarParameterValue(TEXT("Amount"), Amount);
	// Kept small, or the grain runs out of digits after an hour.
	Look->SetScalarParameterValue(TEXT("Clock"), FMath::Fmod(float(World->GetRealTimeSeconds()), 97.f));
}
