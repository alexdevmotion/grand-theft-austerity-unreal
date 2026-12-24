#include "AusterityGameMode.h"

#include "AusterityData.h"
#include "AusterityEvents.h"
#include "AusterityLog.h"
#include "EngineUtils.h"
#include "GameFramework/DefaultPawn.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	template <typename T>
	TSubclassOf<T> ClassFrom(const TSharedPtr<FJsonObject>& Startup, const TCHAR* Field, UClass* Fallback)
	{
		FString Path;
		if (Startup && Startup->TryGetStringField(Field, Path) && !Path.IsEmpty())
		{
			if (UClass* Found = LoadClass<T>(nullptr, *Path)) return Found;
			UE_LOG(LogAusterity, Warning, TEXT("Startup class %s is not available yet"), *Path);
		}
		return Fallback;
	}
}

AAusterityGameMode::AAusterityGameMode()
{
	DefaultPawnClass = ADefaultPawn::StaticClass();
}

void AAusterityGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	const FString Requested = UGameplayStatics::ParseOption(Options, TEXT("Start"));
	if (!Requested.IsEmpty()) Session = FName(Requested);
	const TSharedPtr<FJsonObject> Startup = AusterityData::Load(TEXT("startup.json"));
	DefaultPawnClass = ClassFrom<APawn>(Startup, TEXT("pawn"), ADefaultPawn::StaticClass());
	PlayerControllerClass = ClassFrom<APlayerController>(Startup, TEXT("controller"), APlayerController::StaticClass());
	HUDClass = ClassFrom<AHUD>(Startup, TEXT("hud"), AHUD::StaticClass());
}

AActor* AAusterityGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
		if (It->PlayerStartTag == Session) return *It;
	return Super::ChoosePlayerStart_Implementation(Player);
}

void AAusterityGameMode::StartPlay()
{
	Super::StartPlay();
	// Story, UI and the rest take it from here.
	UAusterityEvents::Send(this, TEXT("session.start"), Session);
}
