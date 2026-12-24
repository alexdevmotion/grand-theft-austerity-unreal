#include "AusterityHud.h"

#include "UiStage.h"

void AAusterityHud::BeginPlay()
{
	Super::BeginPlay();
	if (UUiStage* Stage = UUiStage::Get(this)) Stage->Attach(PlayerOwner);
}

void AAusterityHud::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UUiStage* Stage = UUiStage::Get(this)) Stage->Detach(PlayerOwner);
	Super::EndPlay(Reason);
}
