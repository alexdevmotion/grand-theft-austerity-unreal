#include "Kerb.h"

#include "AusterityLog.h"
#include "AusterityState.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Patrols.h"
#include "Streets.h"

using namespace Streets;

namespace
{
	TAutoConsoleVariable<int32> CVarParked(TEXT("streets.Parked"), 6, TEXT("Parked cars near the player that have real physics"));
	constexpr double Reach = 26, Release = 42, Sight = 240;
}

FKerb::~FKerb() { Clear(); }

void FKerb::Load(uint32 Seed)
{
	Clear();
	if (Lot.clearings.empty())
	{
		Lot.mind(FStreets::ReadJson(TEXT("world/anchors.json")), FStreets::ReadJson(TEXT("world/transit.json")), FStreets::ReadJson(TEXT("world/landmarks.json")),
			FStreets::ReadJson(TEXT("world/props.json")), FStreets::ReadJson(TEXT("world/lamps.json")));
		// The Miliția's own place by the Ministry.
		Lot.clearings.push_back({ StreetMap::fromRef(-294.4, 0, 231.8), 9 });
	}
	Lot.lay(Streets.Map, Streets.Walls, Streets.Traffic.fleet, Seed);
	Version++;
	UE_LOG(LogAusterity, Log, TEXT("Streets: %d parked cars"), static_cast<int32>(Lot.cars.size()));
}

void FKerb::Clear()
{
	for (auto& Entry : Real)
		if (Entry.Value.Actor.IsValid()) Entry.Value.Actor->Destroy();
	Real.Reset();
	Shown.clear();
	Gathered = { 1e9, 1e9, 0 };
	Version++;
}

bool FKerb::Owns(const AActor* Actor) const
{
	for (const auto& Entry : Real)
		if (Entry.Value.Actor.Get() == Actor) return true;
	return false;
}

void FKerb::Tick()
{
	const double Now = World->GetTimeSeconds();
	if (Now < Next) return;
	Next = Now + 0.12;
	const Vec& Here = Streets.Traffic.focus;
	const auto Find = [this](int32 Index) { return std::find(Shown.begin(), Shown.end(), Index); };

	const AActor* Player = Streets.PlayerActor();
	for (auto It = Real.CreateIterator(); It; ++It)
	{
		Parked& Spot = Lot.cars[It.Key()];
		APawn* Car = It.Value().Actor.Get();
		const IAusterityVehicle* Vehicle = Cast<IAusterityVehicle>(Car);
		if (!Vehicle)
		{
			Spot.gone = true;
			It.RemoveCurrent();
			continue;
		}
		if (Spot.gone)
		{
			// Somebody came for the wreck.
			Car->Destroy();
			It.RemoveCurrent();
			continue;
		}
		if (Car == Player || Vehicle->VehicleStatus().Driver != EAusterityDriver::Nobody)
		{
			// Somebody drove it away. It only matters if a neighbour saw it.
			Spot.gone = true;
			if (Streets.Patrols && Car == Player) Streets.Patrols->Offence(AUS_CRIME_TAKEOVER, Car->GetActorLocation(), true);
			Abandoned.Add(Car);
			It.RemoveCurrent();
			continue;
		}
		if (dist(Spot.pose.at, Here) < Release) continue;
		// Knocked about: leave it where it is until nobody looks.
		const bool bMoved = FVector::DistSquared(Car->GetActorLocation(), It.Value().Left) > 40 * 40;
		if (bMoved && !Streets.IsHidden(StreetUnits::From(Car->GetActorLocation()), 1.5)) continue;
		Car->Destroy();
		if (bMoved) Spot.gone = true;
		else Shown.push_back(It.Key());
		Version++;
		It.RemoveCurrent();
	}

	const UAusterityState* State = UAusterityState::Get(World);
	for (int32 I = Abandoned.Num() - 1; I >= 0; --I)
	{
		AActor* Car = Abandoned[I].Get();
		const bool bOurs = Car && (Car == Player || (State && (State->PlayerVehicle.Get() == Car || State->StoryVehicle.Get() == Car)));
		if (Car && (bOurs || dist(StreetUnits::From(Car->GetActorLocation()), Here) < 220)) continue;
		if (Car) Car->Destroy();
		Abandoned.RemoveAtSwap(I);
	}

	if (dist2(Here, Gathered) > 30 * 30)
	{
		Gathered = Here;
		std::vector<int> Near;
		Lot.near(Here, Sight, Near);
		Shown.clear();
		for (const int I : Near)
			if (!Real.Contains(I)) Shown.push_back(I);
		Version++;
	}

	if (!FStreetCar::CarClass() || Real.Num() >= CVarParked.GetValueOnGameThread()) return;
	int32 Best = INDEX_NONE;
	double Nearest = Reach * Reach;
	for (const int I : Shown)
	{
		const double Range = dist2(Lot.cars[I].pose.at, Here);
		if (Range < Nearest) Nearest = Range, Best = I;
	}
	if (Best == INDEX_NONE) return;
	const Parked& Spot = Lot.cars[Best];
	APawn* Car = FStreetCar::Spawn(World, Spot.shape.style, Spot.pose, 0);
	if (!Car) return;
	FStreetCar Held;
	Held.Actor = Car;
	Held.Stop();
	if (Spot.wreck)
	{
		Held.Hazards();
		const FVector Nose = Car->GetActorForwardVector() * Spot.dent;
		Held.Car()->ApplyImpact(Car->GetActorLocation() + Nose * Spot.shape.length * 50 + FVector(0, 0, 45), Nose * -400, 0.5f);
	}
	FReal& Entry = Real.Add(Best);
	Entry.Actor = Car;
	Entry.Left = Car->GetActorLocation();
	Shown.erase(Find(Best));
	Version++;
}
