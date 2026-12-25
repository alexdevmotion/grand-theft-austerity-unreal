#include "Streets.h"

#include "AusterityData.h"
#include "AusterityEvents.h"
#include "AusterityLog.h"
#include "AusterityState.h"
#include "Coach.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Figure.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Patrols.h"
#include "StreetsView.h"
#include "Trouble.h"

using namespace Streets;

namespace
{
	TAutoConsoleVariable<int32> CVarBodies(TEXT("streets.Bodies"), 12, TEXT("Traffic cars near the player that have real physics"));
	TAutoConsoleVariable<int32> CVarPopulation(TEXT("streets.Population"), 0, TEXT("Vehicles on the road. 0 takes the number from Data/streets/traffic.json"));

}

FStreets::FStreets(UWorld* InWorld) : World(InWorld), Traffic(Map), Kerb(InWorld, *this)
{
	if (UAusterityEvents* Events = UAusterityEvents::Get(World))
	{
		Events->On(TEXT("vehicle.takeover")).AddRaw(this, &FStreets::OnTakeover);
		Events->On(TEXT("vehicle.driver_out")).AddRaw(this, &FStreets::OnDriverOut);
		Events->On(TEXT("session.start")).AddRaw(this, &FStreets::OnSession);
		Events->On(TEXT("life.start")).AddRaw(this, &FStreets::OnSession);
		Events->On(TEXT("life.blackout")).AddRaw(this, &FStreets::OnPower);
	}
}

FStreets::~FStreets()
{
	if (UAusterityEvents* Events = UAusterityEvents::Get(World))
		for (const TCHAR* Name : { TEXT("vehicle.takeover"), TEXT("vehicle.driver_out"), TEXT("session.start"), TEXT("life.start"), TEXT("life.blackout") }) Events->On(Name).RemoveAll(this);
}

Json FStreets::ReadJson(const FString& Relative)
{
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *AusterityData::Path(Relative)))
	{
		UE_LOG(LogAusterity, Error, TEXT("Missing data file %s"), *Relative);
		return Json();
	}
	return Json::parse(std::string(reinterpret_cast<const char*>(Bytes.GetData()), Bytes.Num()));
}

bool FStreets::IsTraffic(const AActor* Actor) const
{
	if (!Actor) return false;
	for (const auto& Body : Bodies)
		if (Body.Value.Car.Actor.Get() == Actor) return true;
	return false;
}

bool FStreets::Load()
{
	const Json Roads = ReadJson(TEXT("world/roads.json"));
	FleetData = ReadJson(TEXT("streets/traffic.json"));
	if (!Roads || !FleetData || !Map.load(Roads))
	{
		UE_LOG(LogAusterity, Error, TEXT("Streets need Data/world/roads.json and Data/streets/traffic.json"));
		return false;
	}
	using Where = Streets::District;
	for (Where D : { Where::City, Where::Period, Where::Outer, Where::Mountain })
		for (const Shape& S : readFleet(FleetData, D))
			if (!ShapeOf(S.style)) Everything.push_back(S);
	Shape Van;
	Van.style = 31;
	Van.length = 5.04;
	Van.width = 2.12;
	Van.height = 2.43;
	Van.base = 3.184;
	Everything.push_back(Van);
	Shape Yellow;
	Yellow.style = 0;
	Yellow.length = 4.42;
	Yellow.width = 1.76;
	Everything.push_back(Yellow);

	Everything.push_back(busShape());
	Map.addBuses(ReadJson(TEXT("world/transit.json")));
	Walls.load(ReadJson(TEXT("world/collision.json")));

	Traffic.radius = FleetData["radius"].num(330);
	Traffic.reset(FleetData["population"]["city"].integer(160) + 40);
	Traffic.hidden = [this](const Vec& P, double Height) { return IsHidden(P, Height); };
	Traffic.onSound = [this](const Agent& A, Sound S) {
		const FVector At = StreetUnits::To(A.pose.at) + FVector(0, 0, 90);
		const int32 Slot = static_cast<int32>(&A - Traffic.agents.data());
		AActor* Source = Bodies.Contains(Slot) ? Bodies[Slot].Car.Actor.Get() : nullptr;
		const TCHAR* Id = S == Sound::Horn ? TEXT("horn") : S == Sound::LongHorn ? TEXT("long_horn") : S == Sound::Brakes ? TEXT("brakes") : S == Sound::Bell ? TEXT("tram_bell") : TEXT("shout");
		UAusterityEvents::Send(World, TEXT("traffic"), Id, A.shape.style, At, Source);
	};
	SetFleet();
	if (bTraffic) Kerb.Load(static_cast<uint32>(Year));
	Trouble = MakeUnique<FTrouble>(World, *this);
	Trouble->Load();
	Patrols = MakeUnique<FPatrols>(World, *this);
	if (!Patrols->Load()) Patrols.Reset();
	return true;
}

void FStreets::SetFleet()
{
	Traffic.fleet = readFleet(FleetData, District);
	const TCHAR* const Names[] = { TEXT("city"), TEXT("city"), TEXT("outer"), TEXT("mountain") };
	const int32 Fixed = CVarPopulation.GetValueOnGameThread();
	Traffic.population = Fixed > 0 ? Fixed : FleetData["population"][TCHAR_TO_UTF8(Names[static_cast<int32>(District)])].integer(160);
	Traffic.trams = District == Streets::District::City || District == Streets::District::Period ? 2 : 0;
	Traffic.buses = District == Streets::District::City || District == Streets::District::Period ? FleetData["buses"].integer(3) : 0;
	Traffic.density = [this](const Link& L) {
		const std::string& Name = Map.classes.empty() || L.tram ? std::string() : Map.classes[L.cls].name;
		if (Name == "pass") return 0.25;
		if (Name == "service") return 0.45;
		if (Name == "avenue" || Name == "seaside") return 0.7;
		return 1.0;
	};
	Fetch();
}

void FStreets::Fetch()
{
	static FStreamableManager Loader;
	static const Json Fleet = ReadJson(TEXT("vehicles/meshes.json"));
	TArray<FSoftObjectPath> Wanted;
	for (const auto& [Slug, Car] : Fleet["cars"].fields)
	{
		const int32 Style = Car["style"].integer(-1);
		const std::string Edition = Car["edition"].text;
		const bool bPatrol = Edition == "cruiser" || Edition == "patrol";
		bool bSeen = bPatrol;
		for (const Shape& S : Traffic.fleet) bSeen |= Edition.empty() && S.style == Style && S.weight > 0;
		if (!bSeen) continue;
		const FString Folder = UTF8_TO_TCHAR(Car["folder"].text.c_str());
		for (const Json& Part : Car["parts"].items)
		{
			const FString Mesh = UTF8_TO_TCHAR(Part["mesh"].text.c_str());
			if (!Mesh.IsEmpty() && FPackageName::DoesPackageExist(Folder / Mesh)) Wanted.AddUnique(FSoftObjectPath(Folder / Mesh + TEXT(".") + Mesh));
		}
	}
	// An officer is needed at once when one is needed at all.
	for (const TCHAR* Name : { TEXT("SK_militian"), TEXT("SK_militian_crowd"), TEXT("SM_Pistol") })
	{
		const FString Folder = TEXT("/Game/People/Meshes/");
		if (FPackageName::DoesPackageExist(Folder + Name)) Wanted.Add(FSoftObjectPath(Folder + Name + TEXT(".") + Name));
	}
	// The old mix may go once the new one is here.
	if (Wanted.Num()) Showroom = Loader.RequestAsyncLoad(MoveTemp(Wanted));
}

void FStreets::SetYear(int32 NewYear)
{
	if (Year == NewYear) return;
	Year = NewYear;
	District = DistrictHere();
	SetFleet();
	Clear();
	if (bTraffic) Kerb.Load(static_cast<uint32>(Year));
}

Streets::District FStreets::DistrictHere() const
{
	const int Edge = Map.nearestEdge(Traffic.focus);
	const std::string Name = Edge >= 0 && !Map.classes.empty() ? Map.classes[Map.edges[Edge].cls].name : std::string();
	if (Name == "pass") return Streets::District::Mountain;
	if (Year < 2000) return Streets::District::Period;
	// The ring road is where the blocks end.
	const bool bOutside = FMath::Max(FMath::Abs(Traffic.focus.x), FMath::Abs(Traffic.focus.y)) > 660;
	return bOutside || Name == "seaside" || Name == "causeway" ? Streets::District::Outer : Streets::District::City;
}

void FStreets::OnSession(const FAusterityEvent& Event)
{
	const FString Id = Event.Id.ToString();
	if (Event.Name == TEXT("life.start") || Id.StartsWith(TEXT("outing"))) SetYear(1989);
	else if (Id == TEXT("story") || Id == TEXT("free")) SetYear(2039);
}

void FStreets::OnPower(const FAusterityEvent& Event)
{
	if (Trouble) Trouble->CutPower(Event.Value > 0);
}

const Shape* FStreets::ShapeOf(int32 Style) const
{
	for (const Shape& S : Everything)
		if (S.style == Style) return &S;
	return nullptr;
}

AActor* FStreets::PlayerActor() const
{
	if (const UAusterityState* State = UAusterityState::Get(World))
	{
		if (AActor* Car = State->PlayerVehicle.Get()) return Car;
		if (AActor* Foot = State->PlayerOnFoot.Get()) return Foot;
	}
	const APlayerController* Controller = World->GetFirstPlayerController();
	return Controller ? Controller->GetPawn() : nullptr;
}

void FStreets::See()
{
	const APlayerController* Controller = World->GetFirstPlayerController();
	bHasEye = Controller != nullptr;
	if (!Controller) return;
	FRotator Facing;
	Controller->GetPlayerViewPoint(Eye, Facing);
	Look = Facing.Vector();
	const float Fov = Controller->PlayerCameraManager ? Controller->PlayerCameraManager->GetFOVAngle() : 90;
	// A margin for the time it takes to turn the head.
	ViewCosine = FMath::Cos(FMath::DegreesToRadians(FMath::Min(170.f, Fov * 0.5f + 16)));
}

bool FStreets::IsHidden(const Vec& Where, double Height) const
{
	if (!bHasEye) return true;
	const FVector At = StreetUnits::To(Where);
	const double Range = FVector::Dist(At, Eye);
	if (Range > 30000) return true;
	if (Range < 3500) return false;
	if (FVector::DotProduct((At - Eye) / Range, Look) < ViewCosine) return Range > 6000;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(StreetsHidden), false);
	for (const double Part : { 0.3, 0.95 })
	{
		FHitResult Hit;
		const bool bBlocked = World->LineTraceSingleByObjectType(Hit, Eye, At + FVector(0, 0, Height * Part * 100), FCollisionObjectQueryParams(ECC_WorldStatic), Params);
		if (!bBlocked) return false;
	}
	return true;
}

void FStreets::Survey()
{
	Others.Reset();
	for (TActorIterator<APawn> It(World); It; ++It)
	{
		AActor* Actor = *It;
		const bool bPerson = Actor->Implements<UAusterityPerson>();
		if (!bPerson && !Actor->Implements<UAusterityVehicle>()) continue;
		if (dist2(StreetUnits::From(Actor->GetActorLocation()), Traffic.focus) > 130 * 130) continue;
		Others.Add({ Actor, bPerson });
	}
}

void FStreets::CollectObstacles(const AActor* Player)
{
	Traffic.obstacles.clear();
	int32 Next = 1;
	const auto Add = [&](const AActor* Actor, bool bPerson, int32 Id) {
		if (Actor->IsHidden()) return;
		Obstacle O;
		O.id = Id;
		O.person = bPerson;
		O.box.at = StreetUnits::From(Actor->GetActorLocation());
		O.box.yaw = FMath::DegreesToRadians(Actor->GetActorRotation().Yaw);
		O.velocity = StreetUnits::From(Actor->GetVelocity());
		O.box.length = O.box.width = 0.6;
		if (bPerson) O.box.at.z -= 0.9;
		if (const IAusterityVehicle* Vehicle = Cast<IAusterityVehicle>(Actor))
		{
			const FAusterityVehicleStatus Status = Vehicle->VehicleStatus();
			const Shape* S = ShapeOf(Status.Style);
			O.box.length = S ? S->length : 4.4;
			O.box.width = S ? S->width : 1.75;
			O.parked = Status.Driver == EAusterityDriver::Nobody && dot(O.velocity, O.velocity) < 0.3;
		}
		Traffic.obstacles.push_back(O);
	};
	if (Player) Add(Player, Player->Implements<UAusterityPerson>() || !Player->Implements<UAusterityVehicle>(), 0);
	for (const FOther& Other : Others)
	{
		const AActor* Actor = Other.Actor.Get();
		if (!Actor || Actor == Player || (Other.bPerson && StreetPeople::IsRiding(Actor))) continue;
		if (!IsTraffic(Actor) && !(Patrols && Patrols->Owns(Actor)) && !Trouble->Owns(Actor)) Add(Actor, Other.bPerson, Next++);
	}
}

/** Turn a real car into an instance again. False while that could be seen. */
bool FStreets::GiveBack(int32 Slot, FStreetBody& Body)
{
	Agent& A = Traffic.agents[Slot];
	const bool bSame = A.active && A.serial == Body.Serial;
	if (Body.Car.IsValid() && bSame)
	{
		const bool bSettled = FMath::Abs(A.off) < 0.7 && !A.dead;
		if (!bSettled && !IsHidden(A.pose.at, A.shape.height)) return false;
		if (!bSettled) Traffic.remove(Slot);
	}
	Body.Car.Destroy();
	if (A.active && bSame) Traffic.setBody(Slot, false);
	return true;
}

/** Real cars near the player, instances everywhere else. */
void FStreets::SwapBodies()
{
	MaxBodies = CVarBodies.GetValueOnGameThread();
	for (auto It = Bodies.CreateIterator(); It; ++It)
	{
		const Agent& A = Traffic.agents[It.Key()];
		const bool bStays = It.Value().Car.IsValid() && A.active && A.serial == It.Value().Serial && dist(A.pose.at, Traffic.focus) < BodyRelease;
		if (!bStays && GiveBack(It.Key(), It.Value())) It.RemoveCurrent();
	}
	if (!FStreetCar::CarClass()) return;
	// One new car a frame. Building one takes a moment.
	int32 Best = INDEX_NONE;
	double Nearest = BodyRange * BodyRange;
	for (int32 I = 0; I < static_cast<int32>(Traffic.agents.size()); ++I)
	{
		const Agent& A = Traffic.agents[I];
		if (!A.active || A.body || A.shape.kind == Kind::Tram || A.shape.kind == Kind::Bus || A.shadow >= 0) continue;
		const double Range = dist2(A.pose.at, Traffic.focus);
		if (Range < Nearest) Nearest = Range, Best = I;
	}
	if (Best == INDEX_NONE) return;
	if (Bodies.Num() >= MaxBodies)
	{
		// Make room if somebody much farther away holds one.
		int32 Farthest = INDEX_NONE;
		double Most = FMath::Square(FMath::Sqrt(Nearest) + 14);
		for (const auto& Entry : Bodies)
		{
			const double Range = dist2(Traffic.agents[Entry.Key].pose.at, Traffic.focus);
			if (Range > Most) Most = Range, Farthest = Entry.Key;
		}
		if (Farthest == INDEX_NONE || !GiveBack(Farthest, Bodies[Farthest])) return;
		Bodies.Remove(Farthest);
	}
	const Agent& A = Traffic.agents[Best];
	APawn* Pawn = FStreetCar::Spawn(World, A.shape.style, A.pose, A.v, A.patrol ? TEXT("cruiser") : nullptr);
	if (!Pawn) return;
	FStreetBody& Body = Bodies.Add(Best);
	Body.Car.Actor = Pawn;
	Body.Serial = A.serial;
	Body.Car.Car()->SetDriver(A.patrol ? EAusterityDriver::Militia : EAusterityDriver::Civilian, nullptr);
	Body.Car.Launch(A.v);
	Traffic.setBody(Best, true);
}

void FStreets::MoveCoaches()
{
	for (int32 I = 0; I < static_cast<int32>(Traffic.agents.size()); ++I)
	{
		const Agent& A = Traffic.agents[I];
		const double Range = A.active && !A.body ? dist(A.pose.at, Traffic.focus) : 1e9;
		TWeakObjectPtr<AAusterityCoach>* Found = Coaches.Find(I);
		if (Range > (Found ? 55 : 40))
		{
			if (!Found) continue;
			if (Found->IsValid()) (*Found)->Destroy();
			Coaches.Remove(I);
			continue;
		}
		if (!Found) Found = &Coaches.Add(I, World->SpawnActor<AAusterityCoach>());
		if (Found->IsValid()) (*Found)->Follow(A);
	}
}

void FStreets::Hum()
{
	const double Now = World->GetTimeSeconds();
	if (Now < NextHum) return;
	NextHum = Now + 0.2;
	for (const Agent& A : Traffic.agents)
	{
		if (!A.active || (A.shape.kind != Kind::Tram && A.shape.kind != Kind::Bus) || dist2(A.pose.at, Traffic.focus) > 120 * 120) continue;
		FAusterityEvent Event;
		Event.Name = TEXT("mover");
		Event.Id = FName(TEXT("street"), A.serial);
		Event.Value = A.v;
		Event.Location = StreetUnits::To(A.pose.at) + FVector(0, 0, 100);
		Event.Text = A.shape.kind == Kind::Tram ? TEXT("tram") : TEXT("bus");
		UAusterityEvents::Send(World, Event);
	}
}

void FStreets::DriveBodies(double Dt)
{
	int32 Taken = INDEX_NONE;
	const AActor* Player = PlayerActor();
	const bool bOnFoot = Player && !Player->Implements<UAusterityVehicle>();
	for (auto& Entry : Bodies)
	{
		Agent& A = Traffic.agents[Entry.Key];
		FStreetCar& Car = Entry.Value.Car;
		if (!Car.IsValid()) continue;
		const FAusterityVehicleStatus Status = Car.Car()->VehicleStatus();
		if (Car.Taker.IsValid())
		{
			// It stops by itself while somebody opens the door. If they think better of it, the driver goes on.
			A.dead = Car.IsBeingTaken() || Status.Driver == EAusterityDriver::Nobody;
			if (A.dead && Status.Driver != EAusterityDriver::Player) continue;
			if (!A.dead) Car.Taker.Reset();
		}
		if (Status.Driver == EAusterityDriver::Civilian || Status.Driver == EAusterityDriver::Militia)
		{
			// Whoever can be reached on foot has somebody in the seat.
			const double Range = dist(A.pose.at, Traffic.focus);
			if (bOnFoot && Range < 13) Car.Crew(A.patrol ? TEXT("militian") : TEXT("commuter"));
			else if (Range > 22 || !bOnFoot) Car.Uncrew();
			Car.Drive(A.aim, A.wish, A.a, A.shape.base, Dt);
			Car.Indicate(A.indicator);
			Car.Flag(TEXT("bHeadlamps"), Trouble->Night > 0.12f || Traffic.rain > 0.5);
		}
		else if (Status.Driver == EAusterityDriver::Player) Taken = Entry.Key;
		else A.dead = true;
	}
	if (Taken == INDEX_NONE) return;
	// Nobody told us, so the driver is still to be stood on the pavement.
	const FTransform Door = Bodies[Taken].Car.Car()->DoorStand(-1);
	AActor* Driver = Bodies[Taken].Car.Driver.Get();
	const bool bPatrol = Traffic.agents[Taken].patrol;
	const FVector Where = Door.GetLocation();
	Lose(Taken);
	if (!Patrols) return;
	Patrols->Eject(Door, bPatrol, Driver);
	Patrols->Offence(bPatrol ? AUS_CRIME_PATROL_CAR : AUS_CRIME_TAKEOVER, Where, false);
	Patrols->Force.calm(2.8);
}

/** The slot goes back to the traffic and the car belongs to whoever took it. */
void FStreets::Lose(int32 Slot)
{
	FStreetBody Body;
	Bodies.RemoveAndCopyValue(Slot, Body);
	Traffic.setBody(Slot, false);
	Traffic.remove(Slot);
	Kerb.Adopt(Body.Car.Actor.Get());
}

APawn* FStreets::Enlist(int32 Slot)
{
	FStreetBody Body;
	if (Bodies.RemoveAndCopyValue(Slot, Body))
	{
		Traffic.setBody(Slot, false);
		Body.Car.Uncrew();
		Body.Car.Indicate(0);
	}
	Traffic.remove(Slot);
	return Body.Car.Actor.Get();
}

void FStreets::OnTakeover(const FAusterityEvent& Event)
{
	for (auto& Entry : Bodies)
		if (Entry.Value.Car.Actor.Get() == Event.Source.Get()) Entry.Value.Car.Taker = Event.Target;
	if (Patrols) Patrols->Yield(Event.Source.Get(), Event.Target.Get());
}

void FStreets::OnDriverOut(const FAusterityEvent& Event)
{
	const bool bOfficer = Event.Id == TEXT("militia");
	FTransform Door(FRotator(0, Event.Value, 0), Event.Location);
	if (const AActor* Car = Event.Source.Get(); Car && !Event.Target)
	{
		// Nobody was seen at the wheel, so somebody new appears. Not in the swing of the door, which would stop at them.
		const FVector Right = Car->GetActorRightVector().GetSafeNormal2D();
		Door.AddToTranslation(Right * (((Event.Location - Car->GetActorLocation()) | Right) < 0 ? -135 : 135));
	}
	for (const auto& Entry : Bodies)
	{
		if (Entry.Value.Car.Actor.Get() != Event.Source.Get()) continue;
		Lose(Entry.Key);
		if (!Patrols) return;
		Patrols->Eject(Door, bOfficer, Event.Target.Get());
		Patrols->Offence(bOfficer ? AUS_CRIME_PATROL_CAR : AUS_CRIME_TAKEOVER, Event.Location, false);
		Patrols->Force.calm(2.8);
		return;
	}
	if (Patrols) Patrols->Surrender(Event.Source.Get(), Door, Event.Target.Get());
}

void FStreets::Clear()
{
	for (auto& Entry : Bodies)
		Entry.Value.Car.Destroy();
	Bodies.Reset();
	for (auto& Entry : Coaches)
		if (Entry.Value.IsValid()) Entry.Value->Destroy();
	Coaches.Reset();
	if (Trouble) Trouble->Clear();
	Kerb.Clear();
	if (Patrols) Patrols->Clear();
	const double Time = Traffic.time;
	Traffic.reset(static_cast<int>(Traffic.agents.size()));
	Traffic.time = Time;
	bFilled = false;
}

void FStreets::Tick(float Dt)
{
	AActor* Player = PlayerActor();
	See();
	if (!Player && !bHasEye) return;
	Traffic.focus = StreetUnits::From(Player ? Player->GetActorLocation() : Eye);
	if (const UAusterityState* State = UAusterityState::Get(World)) Traffic.rain = State->Rain;
	Map.blackout = Traffic.blackout;

	const double Now = World->GetTimeSeconds();
	if (Now >= NextSurvey)
	{
		NextSurvey = Now + 0.3;
		Survey();
		// Whoever is on the road stays there. The new mix comes in out of sight.
		if (const Streets::District Here = DistrictHere(); Here != District && bTraffic)
		{
			District = Here;
			SetFleet();
		}
	}
	CollectObstacles(Player);
	if (Patrols) Patrols->AddToTraffic();
	else Traffic.sirens.clear();
	if (bTraffic) Trouble->Block(FMath::Min(Dt, 0.1f), Player);
	if (bTraffic && !bFilled)
	{
		bFilled = true;
		Traffic.fill();
	}
	for (auto& Entry : Bodies)
	{
		if (!Entry.Value.Car.IsValid()) continue;
		Agent& A = Traffic.agents[Entry.Key];
		A.bodyPose = Entry.Value.Car.Pose();
		A.bodySpeed = Entry.Value.Car.Speed();
	}
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(Dt * 45), 1, 4);
	const double Step = FMath::Min(Dt, 0.1f) / Steps;
	for (int32 I = 0; I < Steps; ++I) Traffic.step(Step);
	SwapBodies();
	DriveBodies(Dt);
	MoveCoaches();
	Hum();
	if (bTraffic)
	{
		Trouble->Tick(FMath::Min(Dt, 0.1f));
		Kerb.Tick();
	}
	if (Patrols) Patrols->Tick(FMath::Min(Dt, 0.1f), Player);

	if (AAusterityStreetsView* Picture = View.Get())
	{
		TSet<int32> Skip;
		for (const auto& Entry : Bodies) Skip.Add(Entry.Key);
		Picture->Show(Traffic, Skip, Trouble->Night > 0.12f || Traffic.rain > 0.5);
		if (Pictured != Kerb.Version)
		{
			Pictured = Kerb.Version;
			Picture->ShowParked(Kerb.Lot.cars, Kerb.Shown);
		}
	}
}
