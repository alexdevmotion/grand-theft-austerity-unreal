#include "StreetsCheck.h"

#include "AusterityLog.h"
#include "AusterityState.h"
#include "AusterityStreets.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Patrols.h"
#include "Streets.h"
#include "Trouble.h"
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
	TPimplPtr<FStreetsCheck> Check = MakePimpl<FStreetsCheck>();
	Check->Shots = Numbers(TEXT("StreetsShots="));
	Check->Chase = Numbers(TEXT("StreetsChase="));
	FString Suite;
	if (FParse::Value(FCommandLine::Get(), TEXT("StreetsSuite="), Suite, false))
	{
		TArray<FString> Runs;
		Suite.ParseIntoArray(Runs, TEXT(","));
		for (const FString& Run : Runs)
		{
			TArray<FString> Parts;
			TArray<double>& Values = Check->Queue.AddDefaulted_GetRef();
			Run.ParseIntoArray(Parts, TEXT(":"));
			for (const FString& Part : Parts) Values.Add(FCString::Atod(*Part));
		}
		if (Check->Queue.Num())
		{
			Check->Chase = Check->Queue[0];
			Check->Queue.RemoveAt(0);
		}
	}
	Check->At = Numbers(TEXT("StreetsAt="));
	FString Take;
	if (FParse::Value(FCommandLine::Get(), TEXT("StreetsTake="), Take, false))
	{
		TArray<FString> Kinds;
		Take.ParseIntoArray(Kinds, TEXT(","));
		Check->Take = MakePimpl<FTakeCheck>(MoveTemp(Kinds));
		Check->Take->Picture = [Owner = Check.Get()](const FString& Name) { Owner->Picture(*Name); };
	}
	FParse::Value(FCommandLine::Get(), TEXT("StreetsQuit="), Check->Quit);
	FParse::Value(FCommandLine::Get(), TEXT("StreetsPeriod="), Check->Year);
	Check->bBlackout = FParse::Param(FCommandLine::Get(), TEXT("StreetsBlackout"));
	if (Cam.IsEmpty() && Check->Shots.IsEmpty() && Check->Chase.IsEmpty() && !Check->Take && Check->Quit <= 0) return nullptr;
	Check->World = &World;
	if (Cam.Num() >= 5 || Check->Chase.Num() || Check->Take)
	{
		const bool bFixed = Cam.Num() >= 5;
		ACameraActor* Camera = World.SpawnActor<ACameraActor>(bFixed ? FVector(Cam[0], Cam[1], Cam[2]) * 100 : FVector::ZeroVector, bFixed ? FRotator(Cam[4], Cam[3], 0) : FRotator::ZeroRotator);
		Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
		Check->Camera = Camera;
	}
	return Check;
}

void FStreetsCheck::Begin(FStreets& Streets)
{
	Started = Time;
	const Streets::Vec Where = At.Num() >= 2 ? Streets::Vec{ At[0], At[1], 0 } : Streets::StreetMap::fromRef(-290, 0, 180);
	double S = 0;
	const double Yaw = At.Num() >= 3 ? FMath::DegreesToRadians(At[2]) : 0;
	const int Link = Streets.Map.nearest(Where, Yaw, 40, &S);
	Streets::Pose Start{ Where, Yaw };
	if (Link >= 0) Start = Streets.Map.links[Link].curve.sample(S);
	Streets.Traffic.clearRoad(Start.at, 25);
	const int32 Style = static_cast<int32>(Chase[0]);
	Car.Actor = FStreetCar::Spawn(World.Get(), Style, Start, 0);
	if (!Car.IsValid())
	{
		UE_LOG(LogAusterity, Error, TEXT("StreetsCheck: there is no car class yet"));
		Finish(Streets, TEXT("no car"));
		return;
	}
	Car.Car()->SetEngine(true);
	Car.Car()->SetDriver(EAusterityDriver::Player, nullptr);
	if (UAusterityState* State = UAusterityState::Get(World.Get()))
	{
		State->PlayerVehicle = Car.Actor;
		State->SetHeat(Chase.Num() > 1 ? static_cast<int32>(Chase[1]) : 3);
	}
	int32 Seed = 7;
	FParse::Value(FCommandLine::Get(), TEXT("StreetsSeed="), Seed);
	Driver.random.state = Seed;
	Streets.Patrols->Force.random.state = Seed * 31 + 5;
	Driver.giveUp = Chase.Num() > 2 ? Chase[2] : 1e9;
	Driver.grip = Style == 9 ? 3.6 : Style == 21 ? 7.2 : 5.6;
	Driver.braking = Style == 9 ? 3.8 : 5;
	Driver.top = Style == 9 ? 23 : Style == 21 ? 46 : 34;
	Driver.begin(Streets.Map, Start);
	if (Chase.Num() > 1 && Chase[1] >= 5) Streets.Patrols->Force.lineup();
	Trace = TEXT("time,stars,searching,x,y,speed,condition,pressure,escape,nearest,officers,cruisers,vans,roadblock,helicopter,shots\n");
}

void FStreetsCheck::Finish(FStreets& Streets, const TCHAR* Outcome)
{
	Decided = Time;
	Picture(*FString::Printf(TEXT("chase-%d-%d-%s"), static_cast<int32>(Chase[0]), Chase.Num() > 1 ? static_cast<int32>(Chase[1]) : 3, *FString(Outcome).Replace(TEXT(" "), TEXT("-"))));
	const Streets::MilitiaStats& S = Streets.Patrols->Force.stats;
	const FString Name = FString::Printf(TEXT("chase-%d-%d%s"), static_cast<int32>(Chase[0]), Chase.Num() > 1 ? static_cast<int32>(Chase[1]) : 3, Chase.Num() > 2 ? TEXT("-stops") : TEXT(""));
	FFileHelper::SaveStringToFile(Trace, *(FPaths::ProjectSavedDir() / TEXT("Streets") / Name + TEXT(".csv")));
	UE_LOG(LogAusterity, Display, TEXT("StreetsCheck: chase in style %d from %d stars: %s after %.1f s, %.2f km, peak %d stars, %d units sent, %d hits, %d roadblocks, %d shots, %d sightings, %.0f s unseen, nearest %.1f m, condition %.0f"),
		static_cast<int32>(Chase[0]), Chase.Num() > 1 ? static_cast<int32>(Chase[1]) : 3, Outcome, Time - Started, Travelled / 1000, Peak, S.deployed, S.hits, S.blocks, S.shots, S.sightings, S.lost, Nearest,
		Car.IsValid() ? Car.Car()->VehicleStatus().Condition : 0.f);
}

void FStreetsCheck::RunChase(FStreets& Streets, double Dt)
{
	if (Time < Begun) return;
	if (Started < 0) Begin(Streets);
	if (!Car.IsValid()) return;
	const Streets::Militia& Force = Streets.Patrols->Force;
	const Streets::Pose Now = Car.Pose();
	const double V = Car.Speed();
	const Streets::Shape* Size = Streets.ShapeOf(static_cast<int32>(Chase[0]));
	Driver.think(Streets.Map, Force, Now, V, Size ? Size->length : 4.3, Size ? Size->width : 1.7, Dt);
	Car.Hands.patience = 1.2;
	Car.Drive(Driver.aim, Decided >= 0 ? 0 : Driver.wish, Driver.push, Size ? Size->base : 2.5, Dt);
	Travelled += FMath::Abs(V) * Dt;
	Peak = FMath::Max(Peak, Force.rules.stars);
	double Near = 1e9;
	for (const Streets::Patrol& P : Force.units)
		if (P.duty == Streets::Duty::Chase && P.motor()) Near = FMath::Min(Near, Streets::dist(P.pose.at, Now.at));
	Nearest = FMath::Min(Nearest, Near);
	if (Time >= NextRow && Decided < 0)
	{
		NextRow = Time + 0.25;
		Trace += FString::Printf(TEXT("%.2f,%d,%d,%.1f,%.1f,%.2f,%.0f,%.3f,%.2f,%.1f,%d,%d,%d,%d,%d,%d\n"), Time - Started, Force.rules.stars, Force.searching(), Now.at.x, Now.at.y, V,
			Car.Car()->VehicleStatus().Condition, Force.rules.pressure, Force.rules.escape, FMath::Min(Near, 999.0), Force.out(Streets::Unit::Officer), Force.out(Streets::Unit::Cruiser), Force.out(Streets::Unit::Van), Force.rules.roadblock, Force.air.up, Force.stats.shots);
	}
	if (Decided < 0 && Time - Started > 1)
	{
		if (Force.stats.arrests > 0) Finish(Streets, TEXT("caught"));
		else if (Force.rules.stars == 0) Finish(Streets, TEXT("escaped"));
		else if (Quit > 0 && Time > Quit - 5 && Queue.IsEmpty()) Finish(Streets, TEXT("still running"));
	}
	if (Decided < 0 && Time - Started > 240) Finish(Streets, TEXT("still running"));
	if (Decided < 0 && Time > NextNote)
	{
		NextNote = Time + 5;
		FString Note;
		for (int32 I = 0; I < Streets::Militia::Count; ++I)
		{
			const Streets::Patrol& P = Force.units[I];
			if (P.out()) Note += FString::Printf(TEXT(" %s%d %.0f m %.0f/%.0f m/s%s%s"), P.kind == Streets::Unit::Officer ? TEXT("officer") : P.kind == Streets::Unit::Van ? TEXT("van") : TEXT("car"), I, Streets::dist(P.pose.at, Now.at), P.speed, P.wish, P.sees ? TEXT("*") : TEXT(""), P.duty == Streets::Duty::Block ? TEXT("#") : TEXT(""));
		}
		UE_LOG(LogAusterity, Display, TEXT("StreetsCheck: %.0f s, %d stars%s, %.0f m/s:%s"), Time - Started, Force.rules.stars, Force.searching() ? TEXT(" searching") : TEXT(""), V, *Note);
	}
	if (Decided < 0 && LitAt < 0 && Force.air.up && Force.air.lit) LitAt = Time;
	// Two seconds for the camera to look up from the far side of the car.
	const bool bLookUp = LitAt > 0 && !bLitShot && Force.air.up;
	if (bLookUp && Time > LitAt + 2) bLitShot = true, Picture(TEXT("helicopter"));
	if (Decided < 0 && !bBlockShot && Force.block.up && Streets::dist(Force.block.at.at, Now.at) < 60) bBlockShot = true, Picture(TEXT("roadblock"));
	if (Decided >= 0 && Time > Decided + 4)
	{
		// On to the next car, or let the city run until it is time to go.
		const bool bLast = Queue.IsEmpty();
		Fresh(Streets);
		if (bLast)
		{
			Chase.Reset();
			if (Quit < Time) Quit = Time;
			return;
		}
		Chase = Queue[0];
		Queue.RemoveAt(0);
		return;
	}
	// A camera of our own, so the test does not depend on anybody else's.
	const FVector Body = Car.Actor->GetActorLocation(), Nose = Car.Actor->GetActorForwardVector().GetSafeNormal2D();
	const FVector Air = StreetUnits::To(Force.air.pose.at), Under = (Air - Body).GetSafeNormal2D();
	const FVector Goal = bLookUp ? Body - Under * 900 + FVector(0, 0, 40) : Body - Nose * 780 + FVector(0, 0, 300);
	CameraAt = CameraAt.IsZero() ? Goal : FMath::VInterpTo(CameraAt, Goal, Dt, 6);
	if (Camera.IsValid()) Camera->SetActorLocationAndRotation(CameraAt, bLookUp ? ((Body - CameraAt).GetSafeNormal() + (Air - CameraAt).GetSafeNormal()).Rotation() : (Body + FVector(0, 0, 110) - CameraAt).Rotation());
}

void FStreetsCheck::Fresh(FStreets& Streets)
{
	// A clean sheet and a new city around it.
	UAusterityState* State = UAusterityState::Get(World.Get());
	State->PlayerVehicle = nullptr;
	State->SetHeat(0);
	if (Car.IsValid()) Car.Actor->Destroy();
	Streets.Patrols->Force.setStars(0);
	Streets.Patrols->Force.stats = {};
	Streets.Clear();
	Driver = {};
	Started = Decided = -1;
	Begun = Time + 1;
	CameraAt = FVector::ZeroVector;
	const Streets::Vec Back = At.Num() >= 2 ? Streets::Vec{ At[0], At[1], 4 } : Streets::StreetMap::fromRef(-290, 4, 180);
	if (Camera.IsValid()) Camera->SetActorLocationAndRotation(StreetUnits::To(Back), FRotator(-8, 0, 0));
	Nearest = 1e9;
	Travelled = 0;
	Peak = 0;
}

void FStreetsCheck::Picture(const TCHAR* Name) const
{
	FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Streets") / Name + TEXT(".png")), false, false);
}

void FStreetsCheck::Tick(FStreets& Streets, double Dt, double StreetsMs)
{
	Time += Dt;
	Frames++;
	Sum += StreetsMs;
	PatrolSum += Streets.Patrols ? Streets.Patrols->LastMs : 0;
	Worst = FMath::Max(Worst, StreetsMs);
	FrameSum += Dt * 1000;
	UAusterityStreets* Owner = UAusterityStreets::Get(World.Get());
	if (Year) Owner->SetYear(Year), Year = 0;
	if (bBlackout) Owner->SetBlackout(true), bBlackout = false;
	APlayerController* Player = World.IsValid() ? World->GetFirstPlayerController() : nullptr;
	if (Camera.IsValid() && Player && Player->GetViewTarget() != Camera.Get()) Player->SetViewTarget(Camera.Get());
	if (Take && Take->Tick(Streets, Dt, Camera.Get()))
	{
		Take.Reset();
		Fresh(Streets);
		if (Chase.IsEmpty() && Quit < Time) Quit = Time + 1;
	}
	if (!Take && Chase.Num() && Streets.Patrols) RunChase(Streets, Dt);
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
		int32 Near = 0, All = 0, Stuck = 0;
		for (const Streets::Agent& A : Streets.Traffic.agents)
		{
			All += A.active;
			Stuck += A.active && A.standing > 90;
			Near += A.active && Streets::dist(A.pose.at, Streets.Traffic.focus) < 180;
		}
		UE_LOG(LogAusterity, Display, TEXT("StreetsCheck: %.0f s, streets %.3f ms mean (patrols %.3f), %.3f ms worst, frame %.1f ms, %d vehicles, %d within 180 m, %d real, %.1f km, %d red lights, %d collisions, longest wait %.0f s"),
			Time, Sum / Frames, PatrolSum / Frames, Worst, FrameSum / Frames, All, Near, Streets.Bodies.Num(), S.metres / 1000, S.redLights, S.collisions, S.longestWait);
		Soak += FString::Printf(TEXT("%.0f,%.3f,%.3f,%.3f,%.1f,%d,%d,%d,%d,%.1f,%d,%d,%d,%.0f,%d,%d\n"), Time, Sum / Frames, Worst, PatrolSum / Frames, FrameSum / Frames, All, Near, Streets.Bodies.Num(), Streets.Kerb.RealCars(), S.metres / 1000,
			S.redLights, S.collisions, Stuck, S.longestWait, static_cast<int32>(Streets.Trouble->City.active.size()), Streets.Traffic.blackout);
		if (Report >= 30) FFileHelper::SaveStringToFile(Soak, *(FPaths::ProjectSavedDir() / TEXT("Streets/soak.csv")));
		Sum = Worst = FrameSum = PatrolSum = 0;
		Frames = 0;
		Report += 5;
	}
	if (Quit > 0 && Time >= Quit && Player) UKismetSystemLibrary::QuitGame(World.Get(), Player, EQuitPreference::Quit, false);
}
