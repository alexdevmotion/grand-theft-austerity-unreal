#include "AusterityStreets.h"

#include "AusterityEvents.h"
#include "AusterityLog.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Patrols.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Streets.h"
#include "StreetsCheck.h"
#include "StreetsView.h"
#include "StreetsYard.h"
#include "Trouble.h"

#if PLATFORM_MAC
#include <time.h>
#endif

DECLARE_STATS_GROUP(TEXT("Austerity streets"), STATGROUP_AusterityStreets, STATCAT_Advanced);
DECLARE_CYCLE_STAT(TEXT("Streets tick"), STAT_AusterityStreetsTick, STATGROUP_AusterityStreets);

namespace
{
	/** Time this thread has worked, ms. Other programs on the machine do not count. */
	double WorkMs()
	{
#if PLATFORM_MAC
		return clock_gettime_nsec_np(CLOCK_THREAD_CPUTIME_ID) * 1e-6;
#else
		return FPlatformTime::Seconds() * 1000;
#endif
	}
}

UAusterityStreets* UAusterityStreets::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UAusterityStreets>() : nullptr;
}

bool UAusterityStreets::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return Super::ShouldCreateSubsystem(Outer) && World && World->IsGameWorld();
}

TStatId UAusterityStreets::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UAusterityStreets, STATGROUP_Tickables); }

void UAusterityStreets::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	const bool bYard = FParse::Param(FCommandLine::Get(), TEXT("StreetsYard"));
	if (bYard) AAusterityStreetsYard::Build(World);
	if (bYard || World.GetMapName().Contains(TEXT("Romania"))) Start();
}

void UAusterityStreets::Start()
{
	Impl = MakePimpl<FStreets>(GetWorld());
	if (!Impl->Load())
	{
		Impl.Reset();
		return;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Impl->View = GetWorld()->SpawnActor<AAusterityStreetsView>(Params);
	Impl->View->Setup(Impl->Traffic);
	Check = FStreetsCheck::FromCommandLine(*GetWorld());
	bRunning = true;
	UE_LOG(LogAusterity, Log, TEXT("Streets: %d links, %d junctions"), static_cast<int32>(Impl->Map.links.size()), static_cast<int32>(Impl->Map.nodes.size()));
}

void UAusterityStreets::Deinitialize()
{
	bRunning = false;
	Check.Reset();
	Impl.Reset();
	Super::Deinitialize();
}

void UAusterityStreets::Tick(float Dt)
{
	Super::Tick(Dt);
	if (!bRunning || Dt <= 0) return;
	SCOPE_CYCLE_COUNTER(STAT_AusterityStreetsTick);
	TRACE_CPUPROFILER_EVENT_SCOPE(AusterityStreets);
	const double Before = WorkMs();
	Impl->Tick(Dt);
	if (Check) Check->Tick(*Impl, Dt, WorkMs() - Before);
}

void UAusterityStreets::SetYear(int32 Year)
{
	if (bRunning) Impl->SetYear(Year);
}

void UAusterityStreets::SetBlackout(bool bOut)
{
	if (bRunning) Impl->Trouble->CutPower(bOut);
}

bool UAusterityStreets::IsBlackout() const { return bRunning && Impl->Traffic.blackout; }

void UAusterityStreets::ClearRoad(const FVector& Where, float RadiusCm)
{
	if (bRunning) Impl->Traffic.clearRoad(StreetUnits::From(Where), RadiusCm * 0.01);
}

void UAusterityStreets::SetTraffic(bool bOn)
{
	if (!bRunning) return;
	Impl->bTraffic = bOn;
	Impl->Traffic.population = 0;
	if (bOn)
	{
		Impl->SetFleet();
		Impl->Kerb.Load(static_cast<uint32>(Impl->Year));
	}
	else Impl->Clear();
}

int32 UAusterityStreets::LightAhead(const FVector& Where, float YawDegrees) const
{
	if (!bRunning) return 0;
	const int Link = Impl->Map.nearest(StreetUnits::From(Where), FMath::DegreesToRadians(YawDegrees), 12);
	if (Link < 0) return 0;
	const Streets::Link& L = Impl->Map.links[Link];
	return static_cast<int32>(Impl->Map.light(L.end, L.northSouth, Impl->Traffic.time));
}

static FAutoConsoleCommandWithWorldAndArgs StreetsStats(TEXT("streets.Stats"), TEXT("Print what the traffic has done so far"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World) {
		const UAusterityStreets* Streets = UAusterityStreets::Get(World);
		if (!Streets || !Streets->Streets()) return;
		const Streets::TrafficStats& S = Streets->Streets()->Traffic.stats;
		UE_LOG(LogAusterity, Display, TEXT("Streets: %.1f km, %.1f m/s mean, %d red lights, %d collisions, longest wait %.0f s, %d recycled, %d horns, %d real cars"),
			S.metres / 1000, S.agentSeconds > 0 ? S.speedSum / S.agentSeconds : 0, S.redLights, S.collisions, S.longestWait, S.recycled, S.horns, Streets->Streets()->Bodies.Num());
	}));

static FAutoConsoleCommandWithWorldAndArgs StreetsBlackout(TEXT("streets.Blackout"), TEXT("1 cuts the power to the lights and trams, 0 restores it"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
		if (UAusterityStreets* Streets = UAusterityStreets::Get(World)) Streets->SetBlackout(!Args.Num() || Args[0] != TEXT("0"));
	}));

static FAutoConsoleCommandWithWorldAndArgs StreetsPatrol(TEXT("streets.Patrol"), TEXT("Park a patrol car on watch down the road, or the Ministry's van with the word van"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
		UAusterityStreets* Streets = UAusterityStreets::Get(World);
		const APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
		if (!Streets || !Streets->Streets() || !Streets->Streets()->Patrols || !Player || !Player->GetPawn()) return;
		Streets->Streets()->Patrols->Park(StreetUnits::From(Player->GetPawn()->GetActorLocation()), FMath::DegreesToRadians(Player->GetControlRotation().Yaw), Args.Num() && Args[0] == TEXT("van"));
	}));
