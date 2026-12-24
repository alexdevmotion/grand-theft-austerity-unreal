#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "AusterityHud.generated.h"

/** Puts the interface on the player's screen for as long as the level lasts. The drawing is in UUiStage. */
UCLASS()
class AUSTERITYUI_API AAusterityHud : public AHUD
{
	GENERATED_BODY()

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
};
