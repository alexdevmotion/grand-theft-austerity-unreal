#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "AusterityGameMode.generated.h"

/**
 * Starts the requested session. Pick one with "?Start=story|continue|outing|garage|course|free" on the URL.
 * The pawn, HUD and controller classes come from Data/startup.json, so areas can land independently.
 */
UCLASS()
class AUSTERITY_API AAusterityGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AAusterityGameMode();
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
	virtual void StartPlay() override;

private:
	FName Session = TEXT("story");
};
