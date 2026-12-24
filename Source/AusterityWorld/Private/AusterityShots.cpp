#include "AusterityAxes.h"
#include "AusterityLog.h"
#include "AusterityWeather.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Containers/Ticker.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RenderTimer.h"
#include "DynamicRHI.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UnrealClient.h"

/**
 * Austerity.Shots <file.json> visits a list of views, waits for the picture to settle, saves each one and quits.
 * [{"name", "x", "y", "z", "yaw", "pitch", "fov", "weather", "hour", "wait"}] with the pose in the original's metres.
 * Logs the mean frame, game, render and GPU time of the last second of every wait.
 */
namespace
{
	struct FTour
	{
		TArray<TSharedPtr<FJsonValue>> Views;
		TWeakObjectPtr<UWorld> World;
		TWeakObjectPtr<ACameraActor> Camera;
		FString Folder;
		int32 Index = -1;
		float Left = 0;
		int32 Frames = 0;
		double Frame = 0, Gpu = 0, Game = 0, Render = 0;
		bool bTaken = false;

		void Go(int32 Next)
		{
			Index = Next;
			bTaken = false;
			Frames = 0;
			Frame = Gpu = Game = Render = 0;
			const TSharedPtr<FJsonObject> V = Views[Index]->AsObject();
			const auto N = [&V](const TCHAR* Key, double Fallback) { double Out; return V->TryGetNumberField(Key, Out) ? Out : Fallback; };
			Left = N(TEXT("wait"), 6);
			Camera->SetActorLocationAndRotation(AusterityAxes::FromRef(FVector(N(TEXT("x"), 0), N(TEXT("y"), 1.7), N(TEXT("z"), 0))),
				FRotator(N(TEXT("pitch"), 0), N(TEXT("yaw"), 0), 0));
			Camera->GetCameraComponent()->SetFieldOfView(N(TEXT("fov"), 75));
			Camera->GetCameraComponent()->bConstrainAspectRatio = false;
			if (AAusterityWeather* W = AAusterityWeather::Get(World.Get()))
			{
				FString Preset;
				if (V->TryGetStringField(TEXT("weather"), Preset)) W->SetPreset(FName(Preset), 0);
				if (V->HasField(TEXT("hour"))) W->SetHour(N(TEXT("hour"), 12));
			}
			FString Command;
			if (V->TryGetStringField(TEXT("exec"), Command)) GEngine->Exec(World.Get(), *Command);
			if (APlayerController* P = UGameplayStatics::GetPlayerController(World.Get(), 0)) P->PlayerCameraManager->SetGameCameraCutThisFrame();
		}

		bool Tick(float Delta)
		{
			if (!World.IsValid() || !Camera.IsValid()) return false;
			Left -= Delta;
			if (APlayerController* P = UGameplayStatics::GetPlayerController(World.Get(), 0))
			{
				if (P->GetViewTarget() != Camera.Get()) P->SetViewTarget(Camera.Get());
				if (P->GetHUD()) P->GetHUD()->bShowHUD = false;
			}
			if (Left < 1 && Left > 0)
			{
				Frames++;
				Frame += Delta * 1000;
				Gpu += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
				Game += FPlatformTime::ToMilliseconds(GGameThreadTime);
				Render += FPlatformTime::ToMilliseconds(GRenderThreadTime);
			}
			if (Left <= 0 && !bTaken)
			{
				bTaken = true;
				const FString Name = Views[Index]->AsObject()->GetStringField(TEXT("name"));
				const double F = FMath::Max(1, Frames);
				UE_LOG(LogAusterity, Display, TEXT("shot %s frame %.1f ms, game %.1f, render %.1f, gpu %.1f"), *Name, Frame / F, Game / F, Render / F, Gpu / F);
				FScreenshotRequest::RequestScreenshot(Folder / Name + TEXT(".png"), false, false);
			}
			if (Left <= -.5f)
			{
				if (Views.IsValidIndex(Index + 1)) Go(Index + 1);
				else
				{
					FPlatformMisc::RequestExit(false);
					return false;
				}
			}
			return true;
		}
	};

	FAutoConsoleCommandWithWorldAndArgs Shots(TEXT("Austerity.Shots"), TEXT("Austerity.Shots <file.json>"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			FString Text;
			const FString File = Args.Num() ? FPaths::Combine(FPaths::ProjectDir(), Args[0]) : FString();
			const TSharedRef<FTour> Tour = MakeShared<FTour>();
			if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Tour->Views) || !Tour->Views.Num())
			{
				UE_LOG(LogAusterity, Error, TEXT("No views in %s"), *File);
				return;
			}
			Tour->World = World;
			Tour->Folder = FPaths::ProjectSavedDir() / TEXT("Shots");
			Tour->Camera = World->SpawnActor<ACameraActor>();
			Tour->Go(0);
			// The first view also waits for shaders and textures.
			Tour->Left += 10;
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Tour](float Delta) { return Tour->Tick(Delta); }));
		}));
}
