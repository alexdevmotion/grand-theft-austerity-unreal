#pragma once

#if WITH_DEV_AUTOMATION_TESTS

#include "AusteritySave.h"
#include "AusterityState.h"
#include "AusterityStory.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/DefaultPawn.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "StoryActors.h"

namespace StoryTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	/** An empty city: one floor, an office above it and a pawn. Everything else comes from the story's stand-ins or real classes. */
	struct FTestCity
	{
		UGameInstance* Instance = nullptr;
		UWorld* World = nullptr;

		explicit FTestCity(const FString& Folder)
		{
			Instance = NewObject<UGameInstance>(GEngine);
			Instance->AddToRoot();
			Instance->InitializeStandalone(TEXT("StoryTestWorld"));
			World = Instance->GetWorld();
			World->GetSubsystem<UAusterityStory>();
			UAusteritySave::Get(World)->SetDirectory(Folder);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			World->GetWorldSettings()->NotifyBeginPlay();
			AAusterityStoryProp* Floor = World->SpawnActor<AAusterityStoryProp>();
			for (UStaticMeshComponent* Slab : {
					 Floor->Part(AAusterityStoryProp::EShape::Box, FVector(0, 0, -50), FVector(900000, 900000, 100), FLinearColor::Gray, FRotator::ZeroRotator, true),
					 Floor->Part(AAusterityStoryProp::EShape::Box, FVector(-22700, -27500, 500), FVector(2400, 1600, 20), FLinearColor::Gray, FRotator::ZeroRotator, true) })
			{
				Slab->SetMobility(EComponentMobility::Static);
				Slab->SetCollisionProfileName(TEXT("BlockAll"));
			}
			ADefaultPawn* Pawn = World->SpawnActor<ADefaultPawn>(FVector(0, 0, 100), FRotator::ZeroRotator);
			UAusterityState::Get(World)->PlayerOnFoot = Pawn;
		}

		~FTestCity()
		{
			World->EndPlay(EEndPlayReason::Quit);
			Instance->Shutdown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
			Instance->RemoveFromRoot();
		}

		void Tick(float Seconds = 1.f / 30)
		{
			World->Tick(LEVELTICK_All, Seconds);
			GFrameCounter++;
		}
		void Run(float Seconds)
		{
			for (float T = 0; T < Seconds; T += 1.f / 30) Tick();
		}
		UAusterityStory* Story() const { return UAusterityStory::Get(World); }
		UAusterityState* State() const { return UAusterityState::Get(World); }
	};

	inline FString Scratch(const TCHAR* Name)
	{
		const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Tests/story") / Name);
		IFileManager::Get().DeleteDirectory(*Folder, false, true);
		return Folder;
	}
}

#endif
