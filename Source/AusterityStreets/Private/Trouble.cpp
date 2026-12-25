#include "Trouble.h"

#include "AusterityInterfaces.h"
#include "AusterityLog.h"
#include "AusterityState.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Figure.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Patrols.h"
#include "Streets.h"

using namespace Streets;

namespace
{
	constexpr double PeopleRange = 95, PeopleRelease = 120;
	/** Obstacles below the patrols' and above everybody else's. */
	constexpr int32 TroubleIds = 900;
	const TCHAR* const Crowded[] = { TEXT("mioara"), TEXT("commuter"), TEXT("tata"), TEXT("veta"), TEXT("worker"), TEXT("doru"), TEXT("ana"), TEXT("anton"), TEXT("vera") };
}

FTrouble::FTrouble(UWorld* InWorld, FStreets& InStreets) : City(InStreets.Map, InStreets.Traffic, InStreets.Kerb.Lot), World(InWorld), Streets(InStreets) {}
FTrouble::~FTrouble() { Clear(); }

void FTrouble::Load()
{
	const Json Anchors = FStreets::ReadJson(TEXT("world/anchors.json"));
	City.shops.clear();
	for (const Json& K : Anchors["kiosks"].items) City.shops.push_back(StreetMap::fromRef(K["x"].num(), 0, K["z"].num()));
	City.random.state = static_cast<uint32_t>(FPlatformTime::Cycles()) | 1;
	City.hidden = [this](const Vec& P, double Height) { return Streets.IsHidden(P, Height); };
	City.onStart = [this](const Incident& I) {
		Streets.Kerb.Refresh();
		UE_LOG(LogAusterity, Log, TEXT("Streets: %s at %s"), I.kind == Trouble::Crash ? TEXT("an accident") : TEXT("a queue on the road"), *StreetUnits::To(I.at.at).ToCompactString());
	};
	City.onEnd = [this](const Incident& I) {
		Streets.Kerb.Refresh();
		for (int32 N = Scenes.Num() - 1; N >= 0; --N)
		{
			if (Scenes[N].Link != I.link) continue;
			Leave(Scenes[N]);
			Scenes.RemoveAt(N);
		}
	};
	NextCut = 500 + FMath::FRand() * 400;
}

void FTrouble::Leave(FScene& Scene)
{
	for (const TWeakObjectPtr<AActor>& One : Scene.People)
		if (One.IsValid()) One->Destroy();
	Scene.People.Reset();
}

void FTrouble::Clear()
{
	City.clear();
	for (FScene& Scene : Scenes) Leave(Scene);
	Scenes.Reset();
}

bool FTrouble::Owns(const AActor* Actor) const
{
	for (const FScene& Scene : Scenes)
		if (Scene.People.Contains(Actor)) return true;
	return false;
}

void FTrouble::Block(double Dt, const AActor* Player)
{
	std::vector<Obstacle>& Out = Streets.Traffic.obstacles;
	for (const Incident& I : City.active)
	{
		Obstacle O;
		O.id = TroubleIds;
		O.parked = true;
		if (I.kind == Trouble::Queue)
		{
			O.box = { local(I.at, 0, 0.7), I.at.yaw, I.length, 1.4 };
			Out.push_back(O);
		}
		for (const int Index : I.cars)
		{
			if (Index < 0) continue;
			const Parked& Car = Streets.Kerb.Lot.cars[Index];
			O.id++;
			O.box = { Car.pose.at, Car.pose.yaw, Car.shape.length, Car.shape.width };
			Out.push_back(O);
		}
	}
	const UAusterityState* State = UAusterityState::Get(World);
	const IAusterityVehicle* Vehicle = Cast<IAusterityVehicle>(Player);
	if (!Vehicle || !State || State->Stars() > 0) return;
	const Vec Velocity = StreetUnits::From(Player->GetVelocity());
	City.assist(Dt, StreetUnits::From(Player->GetActorTransform()), std::sqrt(dot(Velocity, Velocity)), FMath::Abs(Vehicle->VehicleStatus().Throttle) > 0.25f);
}

AActor* FTrouble::Weather() const
{
	UClass* Class = FindObject<UClass>(nullptr, TEXT("/Script/AusterityWorld.AusterityWeather"));
	if (!Class) return nullptr;
	const TActorIterator<AActor> It(World, Class);
	return It ? *It : nullptr;
}

void FTrouble::CutPower(bool bOut)
{
	bForcedDark = bOut;
	AActor* Sky = Weather();
	UFunction* Function = Sky ? Sky->FindFunction(TEXT("SetPower")) : nullptr;
	if (!Function) return;
	struct
	{
		bool bOn;
		float Seconds;
	} Arguments{ !bOut, 0.4f };
	if (Function->ParmsSize == sizeof(Arguments)) Sky->ProcessEvent(Function, &Arguments);
}

void FTrouble::ReadWeather()
{
	static const TCHAR* const Path = TEXT("/Game/World/Materials/MPC_World.MPC_World");
	UMaterialParameterCollection* Set = FindObject<UMaterialParameterCollection>(nullptr, Path);
	const UMaterialParameterCollectionInstance* Values = Set ? World->GetParameterCollectionInstance(Set) : nullptr;
	float Power = 1;
	if (Values)
	{
		Values->GetScalarParameterValue(TEXT("Power"), Power);
		Values->GetScalarParameterValue(TEXT("Night"), Night);
	}
	Streets.Traffic.blackout = bForcedDark || Power < 0.35f;
}

void FTrouble::Crowd()
{
	for (int32 N = Scenes.Num() - 1; N >= 0; --N)
	{
		const auto Found = std::find_if(City.active.begin(), City.active.end(), [&](const Incident& I) { return I.link == Scenes[N].Link; });
		if (Found != City.active.end() && dist(Found->at.at, Streets.Traffic.focus) < PeopleRelease) continue;
		Leave(Scenes[N]);
		Scenes.RemoveAt(N);
	}
	for (const Incident& I : City.active)
	{
		if (dist(I.at.at, Streets.Traffic.focus) > PeopleRange || Scenes.ContainsByPredicate([&](const FScene& S) { return S.Link == I.link; })) continue;
		FScene& Scene = Scenes.AddDefaulted_GetRef();
		Scene.Link = I.link;
		const auto Put = [&](const TCHAR* Who, double Along, double Side, double Yaw) {
			FVector Feet = StreetUnits::To(local(I.at, Along, Side));
			Feet.Z = StreetPeople::Ground(World, Feet, nullptr);
			if (AActor* One = StreetPeople::Spawn(World, Who, Feet, FMath::RadiansToDegrees(I.at.yaw + Yaw))) Scene.People.Add(One);
		};
		if (I.kind == Trouble::Queue)
		{
			// The line follows the kerb and bulges into the lane, everybody facing the shop end.
			for (int32 K = 0; K < 9; ++K)
			{
				const double Along = I.length * 0.5 - 0.5 - K * 0.95;
				Put(Crowded[(K + I.link) % UE_ARRAY_COUNT(Crowded)], Along, 1.5 - 1.1 * FMath::Sin(K / 8.0 * PI) + 0.12 * (K % 3), (K % 4 == 2) ? 1.9 : 0.1 * (K % 3));
			}
		}
		else
		{
			// Two drivers between the bumper and the pavement, each sure it was the other one.
			Put(TEXT("doru"), 1.1, 2.2, PI * 0.92);
			Put(TEXT("anton"), -0.1, 2.1, -0.1);
		}
	}
}

void FTrouble::Tick(double Dt)
{
	const UAusterityState* State = UAusterityState::Get(World);
	if (State)
	{
		const FAusterityObjective& Goal = State->Objective();
		City.hasGoal = Goal.bHasMarker;
		if (Goal.bHasMarker) City.goal = StreetUnits::From(Goal.Marker);
		City.quiet = State->Stars() > 0 || State->bPlayerLocked;
	}
	City.step(Dt);

	const double Now = World->GetTimeSeconds();
	if (Now >= NextLook)
	{
		NextLook = Now + 0.4;
		ReadWeather();
		Crowd();
	}
	if (Now >= NextGesture)
	{
		NextGesture = Now + 1.6 + FMath::FRand() * 2;
		for (const FScene& Scene : Scenes)
		{
			if (!Scene.People.Num()) continue;
			IAusterityPerson* One = Cast<IAusterityPerson>(Scene.People[FMath::RandHelper(Scene.People.Num())].Get());
			if (One && !One->IsDown()) One->PlayGesture(Scene.People.Num() == 2 ? TEXT("argue") : TEXT("shrug"), 1.8f);
		}
	}

	// The mains go now and then, for about a minute, when nobody is being chased.
	if (CutLeft > 0)
	{
		CutLeft -= Dt;
		if (CutLeft <= 0) CutPower(false);
	}
	else if (!City.quiet && (NextCut -= Dt) < 0)
	{
		NextCut = 600 + FMath::FRand() * 600;
		if (!Streets.Traffic.blackout && Night > 0.4f)
		{
			CutLeft = 35 + FMath::FRand() * 35;
			CutPower(true);
		}
	}
}
