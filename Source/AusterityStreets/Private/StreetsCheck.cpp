#include "StreetsCheck.h"

#include "AusterityLog.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "Streets.h"
#include "UnrealClient.h"

namespace
{
	TArray<double> Numbers(const TCHAR* Key)
	{
		FString Text;
		TArray<double> Out;
		if (!FParse::Value(FCommandLine::Get(), Key, Text, false)) return Out;
		TArray<FString> Parts;
		Text.ParseIntoArray(Parts, TEXT(","));
		for (const FString& Part : Parts) Out.Add(FCString::Atod(*Part));
		return Out;
	}
}

TPimplPtr<FStreetsCheck> FStreetsCheck::FromCommandLine(UWorld& World)
{
	const TArray<double> Cam = Numbers(TEXT("StreetsCam="));
	const TArray<double> Shots = Numbers(TEXT("StreetsShots="));
	double Quit = 0;
	FParse::Value(FCommandLine::Get(), TEXT("StreetsQuit="), Quit);
	if (Cam.IsEmpty() && Shots.IsEmpty() && Quit <= 0) return nullptr;
	TPimplPtr<FStreetsCheck> Check = MakePimpl<FStreetsCheck>();
	Check->World = &World;
	Check->Shots = Shots;
	Check->Quit = Quit;
	if (Cam.Num() >= 5)
	{
		ACameraActor* Camera = World.SpawnActor<ACameraActor>(FVector(Cam[0], Cam[1], Cam[2]) * 100, FRotator(Cam[4], Cam[3], 0));
		Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
		Check->Camera = Camera;
	}
	return Check;
}

void FStreetsCheck::Tick(FStreets& Streets, double Dt, double StreetsMs)
{
	Time += Dt;
	Frames++;
	Sum += StreetsMs;
	Worst = FMath::Max(Worst, StreetsMs);
	FrameSum += Dt * 1000;
	APlayerController* Player = World.IsValid() ? World->GetFirstPlayerController() : nullptr;
	if (Camera.IsValid() && Player && Player->GetViewTarget() != Camera.Get()) Player->SetViewTarget(Camera.Get());
	if (Taken < Shots.Num() && Time >= Shots[Taken])
	{
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Streets") / FString::Printf(TEXT("shot-%d.png"), Taken));
		FScreenshotRequest::RequestScreenshot(Path, false, false);
		UE_LOG(LogAusterity, Display, TEXT("StreetsCheck: shot %d at %.1f s"), Taken, Time);
		Taken++;
	}
	if (Time >= Report)
	{
		const Streets::TrafficStats& S = Streets.Traffic.stats;
		int32 Near = 0, All = 0;
		for (const Streets::Agent& A : Streets.Traffic.agents)
		{
			All += A.active;
			Near += A.active && Streets::dist(A.pose.at, Streets.Traffic.focus) < 180;
		}
		UE_LOG(LogAusterity, Display, TEXT("StreetsCheck: %.0f s, streets %.3f ms mean, %.3f ms worst, frame %.1f ms, %d vehicles, %d within 180 m, %d real, %.1f km, %d red lights, %d collisions, longest wait %.0f s"),
			Time, Sum / Frames, Worst, FrameSum / Frames, All, Near, Streets.Bodies.Num(), S.metres / 1000, S.redLights, S.collisions, S.longestWait);
		Sum = Worst = FrameSum = 0;
		Frames = 0;
		Report += 5;
	}
	if (Quit > 0 && Time >= Quit && Player) UKismetSystemLibrary::QuitGame(World.Get(), Player, EQuitPreference::Quit, false);
}
