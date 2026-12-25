#include "Patrols.h"

#include "AusterityAxes.h"
#include "AusterityEvents.h"
#include "AusterityLog.h"
#include "AusterityState.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "Figure.h"
#include "GameFramework/PlayerController.h"
#include "Helicopter.h"
#include "Streets.h"
#include "Tracer.h"

using namespace Streets;

namespace
{
	constexpr double RulesStep = 1.0 / AUS_RULES_HZ;
	const TCHAR* const Watch[] = { TEXT("vehicle.impact"), TEXT("impact"), TEXT("break"), TEXT("action"), TEXT("pursuit.calm"), TEXT("story.stage"), TEXT("session.start"), TEXT("session.request"), TEXT("vehicle.driver_out"), TEXT("vehicle.enter") };
}

FPatrols::FPatrols(UWorld* InWorld, FStreets& InStreets) : Walls(InStreets.Walls), Force(InStreets.Map, InStreets.Walls), World(InWorld), Streets(InStreets)
{
	Force.hidden = [this](const Vec& At, double Height) { return Streets.IsHidden(At, Height); };
	Force.onEvent = [this](const AusEvent& Event) { Heard(Event); };
	Force.onBlow = [this](int Unit, double Damage) {
		AActor* From = Bodies[Unit].Person.Get();
		AActor* Player = Streets.PlayerActor();
		IAusterityPerson* Person = Cast<IAusterityPerson>(Player);
		if (Person && From) Person->Hurt(Damage, (Player->GetActorLocation() - From->GetActorLocation()).GetSafeNormal2D(), From);
	};
	if (UAusterityEvents* Events = UAusterityEvents::Get(World))
	{
		Events->On(TEXT("vehicle.impact")).AddRaw(this, &FPatrols::OnImpact);
		Events->On(TEXT("impact")).AddRaw(this, &FPatrols::OnImpact);
		Events->On(TEXT("break")).AddRaw(this, &FPatrols::OnBreak);
		Events->On(TEXT("action")).AddRaw(this, &FPatrols::OnAction);
		Events->On(TEXT("pursuit.calm")).AddRaw(this, &FPatrols::OnCalm);
		Events->On(TEXT("story.stage")).AddRaw(this, &FPatrols::OnStage);
		Events->On(TEXT("session.start")).AddRaw(this, &FPatrols::OnSession);
		Events->On(TEXT("session.request")).AddRaw(this, &FPatrols::OnSession);
		Events->On(TEXT("vehicle.driver_out")).AddRaw(this, &FPatrols::OnEnter);
		Events->On(TEXT("vehicle.enter")).AddRaw(this, &FPatrols::OnEnter);
	}
}

FPatrols::~FPatrols()
{
	if (UAusterityEvents* Events = UAusterityEvents::Get(World))
		for (const TCHAR* Name : Watch) Events->On(Name).RemoveAll(this);
}

UAusterityState* FPatrols::State() const { return UAusterityState::Get(World); }

bool FPatrols::Load()
{
	return !Walls.blocks.empty();
}

int32 FPatrols::UnitOf(const AActor* Actor) const
{
	if (!Actor) return INDEX_NONE;
	for (int32 I = 0; I < Militia::Count; ++I)
		if (Bodies[I].Car.Actor.Get() == Actor || Bodies[I].Person.Get() == Actor) return I;
	return INDEX_NONE;
}

bool FPatrols::Owns(const AActor* Actor) const { return UnitOf(Actor) != INDEX_NONE; }

void FPatrols::Clear()
{
	for (FBody& Body : Bodies)
	{
		Body.Car.Destroy();
		if (Body.Person.IsValid()) Body.Person->Destroy();
		Body = FBody();
	}
	for (Patrol& P : Force.units) P.duty = Duty::None, P.lost = false;
	for (const FRunner& R : Runners) if (R.Actor.IsValid()) R.Actor->Destroy();
	Runners.Reset();
	for (const TWeakObjectPtr<AActor>& Left : Leftovers) if (Left.IsValid()) Left->Destroy();
	Leftovers.Reset();
	Force.block.up = false;
	Force.air.up = false;
}

// ---- What the world tells the rules ----

uint32 FPatrols::StageCode() const
{
	static const FName Names[] = { TEXT("brief"), TEXT("meter"), TEXT("load"), TEXT("escape"), TEXT("alex"), TEXT("nicu"), TEXT("evade"), TEXT("petition"), TEXT("tower"), TEXT("hold"), TEXT("gate"), TEXT("lift"), TEXT("desk"), TEXT("free") };
	for (int32 I = 0; I < static_cast<int32>(AUS_STAGE_COUNT); ++I)
		if (Names[I] == Stage) return I;
	return AUS_STAGE_FREE;
}

void FPatrols::ReadSuspect(AActor* Player, double Dt)
{
	Suspect& S = Force.suspect;
	const UAusterityState* Shared = State();
	const IAusterityVehicle* Vehicle = Cast<IAusterityVehicle>(Player);
	S.driving = Vehicle != nullptr;
	S.pose = StreetUnits::From(Player->GetActorTransform());
	S.velocity = StreetUnits::From(Player->GetVelocity());
	S.velocity.z = 0;
	S.length = S.width = 0.5;
	if (Vehicle)
	{
		const Shape* Size = Streets.ShapeOf(Vehicle->VehicleStatus().Style);
		S.length = Size ? Size->length : 4.4;
		S.width = Size ? Size->width : 1.75;
	}
	else S.pose.at.z -= 0.9;
	if (bWasDriving != S.driving) TransferLeft = 0.8;
	bWasDriving = S.driving;
	TransferLeft -= Dt;
	S.transfer = TransferLeft > 0;
	S.stage = StageCode();
	// Upstairs, in the metro or in a panel the chase waits outside.
	double Along = 0;
	const int Edge = Force.map.nearestEdge(S.pose.at, &Along);
	const double Street = Edge >= 0 ? Force.map.edges[Edge].curve.sample(Along).at.z : 0;
	S.sheltered = FMath::Abs(S.pose.at.z - Street) > 2.8 || (Shared && (Shared->HasPanel() || Shared->bPlayerLocked));
}

void FPatrols::ReadOthers()
{
	Force.others.clear();
	for (const Agent& A : Streets.Traffic.agents)
		if (A.active) Force.others.push_back({ A.box(), heading(A.pose.yaw) * A.v, false });
	for (const Obstacle& O : Streets.Traffic.obstacles)
		if (O.id > 0 && O.id < FStreets::PatrolIds) Force.others.push_back({ O.box, O.velocity, O.person });
}

void FPatrols::ReadUnits()
{
	const AActor* Player = Streets.PlayerActor();
	for (int32 I = 0; I < Militia::Count; ++I)
	{
		Patrol& P = Force.units[I];
		FBody& Body = Bodies[I];
		if (!P.out() || Body.Serial != P.serial) continue;
		if (P.motor())
		{
			if (!Body.Car.IsValid())
			{
				if (FStreetCar::CarClass()) Force.lose(I);
				continue;
			}
			const FAusterityVehicleStatus Status = Body.Car.Car()->VehicleStatus();
			if (Status.Driver == EAusterityDriver::Player || Body.Car.Actor.Get() == Player)
			{
				Surrender(Body.Car.Actor.Get(), Body.Car.Car()->DoorStand(-1), Body.Car.Driver.Get());
				continue;
			}
			if (Status.Condition <= 1 || Status.bFlooded)
			{
				Leftovers.Add(Body.Car.Actor.Get());
				Body.Car.Flag(TEXT("bSiren"), false);
				Body = FBody();
				Force.lose(I);
				continue;
			}
			P.pose = Body.Car.Pose();
			P.speed = Body.Car.Speed();
			P.velocity = Body.Car.Velocity();
			P.velocity.z = 0;
		}
		else if (IAusterityPerson* Person = Cast<IAusterityPerson>(Body.Person.Get()))
		{
			const float Life = Person->Health();
			if (Life < Body.Life - 0.5f)
			{
				Force.offence(AUS_CRIME_ASSAULT_OFFICER);
				P.stun = FMath::Max(P.stun, 0.45);
				P.swing = 0;
			}
			Body.Life = Life;
			if (Person->IsDown())
			{
				Leftovers.Add(Body.Person.Get());
				Body = FBody();
				Force.lose(I);
				continue;
			}
			if (!Body.Person->IsA<AAusterityStreetFigure>())
			{
				P.pose = StreetUnits::From(Body.Person->GetActorTransform());
				P.pose.at.z -= 0.9;
				P.velocity = StreetUnits::From(Body.Person->GetVelocity());
			}
		}
	}
}

void FPatrols::Yield(const AActor* Car, AActor* Taker)
{
	const int32 Unit = UnitOf(Car);
	if (Unit != INDEX_NONE) Bodies[Unit].Car.Taker = Taker;
}

void FPatrols::Surrender(const AActor* Car, const FTransform& Door, AActor* Officer)
{
	const int32 Unit = UnitOf(Car);
	if (Unit == INDEX_NONE) return;
	// Our car now. One of its crew is left in the road.
	FBody& Body = Bodies[Unit];
	if (Body.bSiren) UAusterityEvents::Send(World, TEXT("vehicle.siren"), Force.units[Unit].kind == Unit::Van ? TEXT("van") : TEXT("cruiser"), 0, Body.Car.Actor->GetActorLocation(), Body.Car.Actor.Get());
	Body.Car.Flag(TEXT("bSiren"), false);
	Streets.Kerb.Adopt(Body.Car.Actor.Get());
	Body = FBody();
	Force.lose(Unit);
	Force.offence(AUS_CRIME_PATROL_CAR);
	Force.calm(2.8);
	Eject(Door, true, Officer);
}

void FPatrols::Rounds()
{
	Traffic& Cars = Streets.Traffic;
	const bool bWanted = Force.rules.stars > 0;
	int32 Out = 0;
	for (int32 I = 0; I < static_cast<int32>(Cars.agents.size()); ++I)
	{
		Agent& A = Cars.agents[I];
		if (!A.active || !A.patrol) continue;
		Out++;
		if (!bWanted || A.dead || dist(A.pose.at, Force.suspect.pose.at) > 130) continue;
		// It heard the call. From here on it is one of the units, in the same car.
		const int32 Unit = Force.join(A.pose, A.v);
		if (Unit == INDEX_NONE) continue;
		FBody& Body = Bodies[Unit];
		Body = FBody();
		Body.Serial = Force.units[Unit].serial;
		Body.Car.Actor = Streets.Enlist(I);
		if (!Body.Car.IsValid()) Body.Serial--;
		Body.Car.Hands.patience = 0.9;
	}
	const double Now = World->GetTimeSeconds();
	if (Out || bWanted || !Streets.bTraffic || Now < NextRound) return;
	NextRound = Now + 3;
	const Shape* Cruiser = Streets.ShapeOf(8);
	if (!Cruiser) return;
	for (Agent& A : Cars.agents)
	{
		if (!A.active || A.body || A.shape.kind != Kind::Car || A.shadow >= 0 || A.shape.length < Cruiser->length - 0.15) continue;
		const double Range = dist(A.pose.at, Force.suspect.pose.at);
		if (Range < 70 || Range > 220 || !Streets.IsHidden(A.pose.at, 1.5)) continue;
		const double Weight = A.shape.weight;
		A.shape = *Cruiser;
		A.shape.weight = Weight;
		A.patrol = true;
		return;
	}
}

void FPatrols::AddToTraffic()
{
	Streets.Traffic.sirens.clear();
	for (int32 I = 0; I < Militia::Count; ++I)
	{
		const Patrol& P = Force.units[I];
		if (!P.out()) continue;
		Streets.Traffic.obstacles.push_back({ FStreets::PatrolIds + I, P.box(), P.velocity, !P.motor(), P.duty == Duty::Watch });
		if (P.siren) Streets.Traffic.sirens.push_back({ P.pose, P.speed });
	}
	for (const FRunner& R : Runners) Streets.Traffic.obstacles.push_back({ FStreets::PatrolIds + 50, { R.At, R.Yaw, 0.6, 0.6 }, heading(R.Yaw) * 4, true, false });
}

// ---- What the rules tell the world ----

void FPatrols::MoveUnits(double Dt)
{
	for (int32 I = 0; I < Militia::Count; ++I)
	{
		Patrol& P = Force.units[I];
		FBody& Body = Bodies[I];
		if (!P.out() || Body.Serial != P.serial)
		{
			Body.Car.Destroy();
			if (Body.Person.IsValid()) Body.Person->Destroy();
			Body = FBody();
			if (!P.out()) continue;
			Body.Serial = P.serial;
			P.pose.at.z = StreetPeople::Ground(World, StreetUnits::To(P.pose.at), nullptr) * 0.01;
			if (P.motor())
			{
				const bool bVan = P.kind == Unit::Van;
				Body.Car.Actor = FStreetCar::Spawn(World, bVan ? 31 : 8, P.pose, P.speed, bVan ? TEXT("patrol") : TEXT("cruiser"));
				Body.Car.Hands.patience = 0.9;
				if (Body.Car.IsValid()) Body.Car.Car()->SetDriver(EAusterityDriver::Militia, nullptr);
				Body.Car.Launch(P.speed);
			}
			else Body.Person = StreetPeople::Spawn(World, TEXT("militian"), StreetUnits::To(P.pose.at), FMath::RadiansToDegrees(P.pose.yaw));
		}
		if (P.motor()) DriveUnit(I, Dt);
		else WalkUnit(I, Dt);
	}
}

void FPatrols::DriveUnit(int32 Unit, double Dt)
{
	Patrol& P = Force.units[Unit];
	FBody& Body = Bodies[Unit];
	if (!Body.Car.IsValid())
	{
		// No car in the build yet: slide along so the chase can still be watched and tested.
		const Vec To = P.aim - P.pose.at;
		P.pose.yaw = wrap(P.pose.yaw + clamp(wrap(FMath::Atan2(To.y, To.x) - P.pose.yaw), -1.4 * Dt, 1.4 * Dt));
		P.speed += clamp(P.wish - P.speed, -8 * Dt, 4 * Dt);
		P.velocity = heading(P.pose.yaw) * P.speed;
		P.pose.at = Walls.slide(P.pose.at + P.velocity * Dt, 0.9);
		return;
	}
	if (Body.Car.IsBeingTaken()) return;
	const double Range = dist(P.pose.at, Force.suspect.pose.at);
	if (!Force.suspect.driving && Range < 13 && FMath::Abs(P.speed) < 4) Body.Car.Crew(TEXT("militian"));
	else if (Range > 22 || Force.suspect.driving) Body.Car.Uncrew();
	Body.Car.Drive(P.aim, P.wish, P.push, P.base, Dt);
	if (Body.bSiren != P.siren)
	{
		Body.bSiren = P.siren;
		Body.Car.Flag(TEXT("bSiren"), P.siren);
		UAusterityEvents::Send(World, TEXT("vehicle.siren"), P.kind == Unit::Van ? TEXT("van") : TEXT("cruiser"), P.siren ? 1 : 0, Body.Car.Actor->GetActorLocation(), Body.Car.Actor.Get());
	}
}

void FPatrols::WalkUnit(int32 Unit, double Dt)
{
	Patrol& P = Force.units[Unit];
	AActor* Person = Bodies[Unit].Person.Get();
	// The arm goes back before the blow lands, so there is time to guard. Militia lands it at 0.46 of the swing.
	if (const bool bSwings = P.swing > 0; bSwings != Bodies[Unit].bSwinging)
	{
		Bodies[Unit].bSwinging = bSwings;
		const double Whole = 0.92 - 0.035 * Force.rules.stars;
		if (IAusterityPerson* Officer = bSwings ? Cast<IAusterityPerson>(Person) : nullptr)
		{
			Officer->PlayGesture(TEXT("punch"), Whole);
			UAusterityEvents::Send(World, TEXT("action"), TEXT("windup"), 0.46 * Whole, Person->GetActorLocation(), Person, Streets.PlayerActor());
		}
	}
	const Vec Way = P.aim - P.pose.at;
	const double Left = FMath::Sqrt(dot(Way, Way)), Pace = Left > 0.05 ? FMath::Min(P.wish, Left / FMath::Max(Dt, 0.001)) : 0;
	const Vec Go = Left > 0.05 ? Way * (Pace / Left) : Vec{};
	P.pose.yaw = wrap(P.pose.yaw + clamp(wrap(P.face - P.pose.yaw), -7 * Dt, 7 * Dt));
	const bool bOwn = !Person || Person->IsA<AAusterityStreetFigure>();
	if (bOwn)
	{
		P.pose.at = Walls.slide(P.pose.at + Go * Dt, 0.32);
		P.velocity = Go;
		P.speed = Pace;
		const FVector Feet = StreetUnits::To(P.pose.at);
		P.pose.at.z = FMath::FInterpTo(P.pose.at.z, StreetPeople::Ground(World, Feet, Person) * 0.01, Dt, 12);
	}
	if (Person) StreetPeople::Stand(Person, StreetUnits::To(P.pose.at), FMath::RadiansToDegrees(P.pose.yaw), StreetUnits::To(Go));
}

void FPatrols::Park(const Vec& Near, double Yaw, bool bVan)
{
	double S = 0;
	const int Link = Streets.Map.nearest(Near, Yaw, 40, &S);
	const Pose Post = Link >= 0 ? Streets.Map.links[Link].curve.sample(S + 14) : Pose{ Near + Vec{ 14, 0, 0 }, 0 };
	Streets.Traffic.clearRoad(Post.at, 12);
	Force.watch(Post, bVan ? Militia::FirstVan : Militia::FirstCruiser);
}

void FPatrols::Eject(const FTransform& Door, bool bOfficer, AActor* Body)
{
	const Vec At = Walls.slide(StreetUnits::From(Door.GetLocation()), 0.4);
	const double Away = bearing(Force.suspect.pose.at, At);
	if (bOfficer)
	{
		// Shaken for a moment, then part of the chase.
		for (int32 I = 0; I < Militia::Officers; ++I)
		{
			Patrol& P = Force.units[I];
			if (P.out() || P.lost) continue;
			Force.stand(I, { At, Away + Pi }, 1.15);
			if (!Body) return;
			Bodies[I] = FBody();
			Bodies[I].Serial = P.serial;
			Bodies[I].Person = Body;
			return;
		}
	}
	FRunner& Runner = Runners.AddDefaulted_GetRef();
	Runner.At = At;
	Runner.Yaw = Away;
	Runner.Stun = 0.7;
	Runner.Left = 14;
	Runner.Actor = Body ? Body : StreetPeople::Spawn(World, bOfficer ? FName(TEXT("militian")) : FName(TEXT("commuter")), StreetUnits::To(At), FMath::RadiansToDegrees(Away));
	UAusterityEvents::Send(World, TEXT("traffic"), TEXT("shout"), 0, Door.GetLocation(), Runner.Actor.Get());
}

void FPatrols::MoveRunners(double Dt)
{
	for (int32 I = Runners.Num() - 1; I >= 0; --I)
	{
		FRunner& R = Runners[I];
		R.Left -= Dt;
		R.Stun -= Dt;
		AActor* Actor = R.Actor.Get();
		const IAusterityPerson* Person = Cast<IAusterityPerson>(Actor);
		if (Person && Person->IsDown())
		{
			Leftovers.Add(Actor);
			Runners.RemoveAtSwap(I);
			continue;
		}
		if (!Actor || (R.Left < 5 && Streets.IsHidden(R.At, 1.7)) || R.Left < -40)
		{
			if (Actor) Actor->Destroy();
			Runners.RemoveAtSwap(I);
			continue;
		}
		if (R.Stun > 0) continue;
		if (R.Left < 9 && R.Call <= 0)
		{
			// Far enough. Now the Miliția hear about it.
			R.Call = 1;
			R.Stun = 3.4;
			if (IAusterityPerson* Caller = Cast<IAusterityPerson>(Actor)) Caller->PlayGesture(TEXT("phone"), 3.2f);
			StreetPeople::Stand(Actor, StreetUnits::To(R.At), FMath::RadiansToDegrees(R.Yaw), FVector::ZeroVector);
			continue;
		}
		// Runs to the nearest pavement, then along the walls, then only walks.
		const double Pace = R.Left > 9 ? 4.8 : 1.5;
		double Best = Far, Yaw = R.Yaw;
		for (const double Turn : { 0.0, 0.6, -0.6, 1.2, -1.2, 2.0, -2.0, 3.0 })
		{
			const Vec To = R.At + heading(R.Yaw + Turn) * 4;
			double Cost = FMath::Abs(Turn), Along = 0, Side = 0;
			const int Edge = Force.map.nearestEdge(To, &Along, &Side);
			if (Edge >= 0 && FMath::Abs(Side) < Force.map.edges[Edge].half) Cost += 2.5;
			if (!Walls.way(R.At, To, 0.35)) Cost += 8;
			// Round the cars, first of all the one just left.
			const Box Step{ R.At + heading(R.Yaw + Turn) * 1.4, R.Yaw + Turn, 2.4, 0.8 };
			const Suspect& S = Force.suspect;
			if (S.driving && overlap(Step, { S.pose.at, S.pose.yaw, S.length, S.width })) Cost += 7;
			for (const Bystander& O : Force.others)
				if (!O.person && dist2(O.box.at, R.At) < 60 && overlap(Step, O.box)) Cost += 7;
			if (Cost < Best) Best = Cost, Yaw = R.Yaw + Turn;
		}
		R.Yaw = wrap(R.Yaw + clamp(wrap(Yaw - R.Yaw), -4 * Dt, 4 * Dt));
		if (Actor->IsA<AAusterityStreetFigure>())
		{
			R.At = Walls.slide(R.At + heading(R.Yaw) * (Pace * Dt), 0.32);
			R.At.z = StreetPeople::Ground(World, StreetUnits::To(R.At), Actor) * 0.01;
		}
		else R.At = StreetUnits::From(Actor->GetActorLocation()) - Vec{ 0, 0, 0.9 };
		StreetPeople::Stand(Actor, StreetUnits::To(R.At), FMath::RadiansToDegrees(R.Yaw), StreetUnits::To(heading(R.Yaw) * Pace));
	}
}

void FPatrols::Tidy()
{
	for (int32 I = Leftovers.Num() - 1; I >= 0; --I)
	{
		AActor* Actor = Leftovers[I].Get();
		const bool bGone = !Actor || (dist(StreetUnits::From(Actor->GetActorLocation()), Force.suspect.pose.at) > 45 && Streets.IsHidden(StreetUnits::From(Actor->GetActorLocation()), 1.5));
		if (!bGone) continue;
		if (Actor) Actor->Destroy();
		Leftovers.RemoveAtSwap(I);
	}
}

void FPatrols::Say(const TCHAR* CueId, const TCHAR* Line) const
{
	if (UAusterityState* Shared = State()) Shared->Say(World, CueId, Line, 60);
}

void FPatrols::Cue(const TCHAR* Id) const { UAusterityEvents::Send(World, TEXT("cue"), Id); }

void FPatrols::Heard(const AusEvent& Event)
{
	AActor* Officer = Event.a >= 0 && Event.a < Militia::Officers ? Bodies[Event.a].Person.Get() : nullptr;
	const FVector Muzzle = Officer ? Officer->GetActorLocation() + FVector(0, 0, 50) : FVector::ZeroVector;
	switch (Event.kind)
	{
	case AUS_EV_WANTED:
		// The story has its own reporter.
		if (!bStory && Event.b != Event.a)
		{
			static const TCHAR* const Cues[] = { TEXT("storyHeat0"), TEXT("storyHeat1"), TEXT("storyHeat2"), TEXT("storyHeat3"), TEXT("storyHeat4"), TEXT("storyHeat5") };
			static const TCHAR* const Lines[] = {
				TEXT("Radio Bloc|Gata, au plecat. Să nu uite cineva să stingă lumina pe scară."), TEXT("Radio Bloc|O stea. Te-a trecut doamna de la doi în tabel."),
				TEXT("Radio Bloc|Două stele. Ai deranjat un director în pauza de masă."), TEXT("Radio Bloc|Trei stele! Vin dubele. Pe banii tăi, evident."),
				TEXT("Radio Bloc|Patru stele! S-au aprins toate becurile din minister."), TEXT("Radio Bloc|Cinci stele. Acum ești și pe grupul de părinți.") };
			const int32 Stars = FMath::Clamp(Event.b, 0, 5);
			if (Event.b > Event.a || Event.b == 0) Say(Cues[Stars], Lines[Stars]);
		}
		break;
	case AUS_EV_SPOTTED: Cue(TEXT("spotted")); break;
	case AUS_EV_ESCAPED: Cue(TEXT("escaped")); break;
	case AUS_EV_ARREST: Arrest(); break;
	case AUS_EV_ROADBLOCK:
		if (Force.block.up)
		{
			const bool bRight = Force.block.side > 0;
			UAusterityEvents::Send(World, TEXT("roadblock"), bRight ? TEXT("right") : TEXT("left"), Event.value, StreetUnits::To(Force.block.at.at));
			if (bRight) Say(TEXT("right"), TEXT("Miliția|Atenție, baraj! E liber pe dreapta."));
			else Say(TEXT("left"), TEXT("Miliția|Atenție, baraj! E liber pe stânga."));
		}
		break;
	case AUS_EV_AIM:
		if (IAusterityPerson* Person = Cast<IAusterityPerson>(Officer)) Person->PlayGesture(TEXT("aim"), Event.value + 0.25);
		UAusterityEvents::Send(World, TEXT("action"), TEXT("patrolAim"), 1, Muzzle, Officer, Streets.PlayerActor());
		break;
	case AUS_EV_SHOT: Shoot(Event.a, Event.value); break;
	default: break;
	}
}

void FPatrols::Shoot(int32 Officer, double Damage)
{
	AActor* From = Bodies[Officer].Person.Get();
	AActor* Player = Streets.PlayerActor();
	if (!From || !Player) return;
	const FVector Muzzle = From->GetActorLocation() + StreetUnits::To(heading(Force.bearingOfAim)) * 0.5 + FVector(0, 0, 52);
	FVector Way = StreetUnits::To(heading(Force.bearingOfAim)).GetSafeNormal();
	const FVector Chest = Player->GetActorLocation() + FVector(0, 0, Force.suspect.driving ? 60 : 25);
	Way.Z = (Chest.Z - Muzzle.Z) / FMath::Max(100.0, FVector::Dist2D(Chest, Muzzle));
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PatrolShot), true, From);
	const FVector End = Muzzle + Way * 6000;
	const bool bHit = World->LineTraceSingleByChannel(Hit, Muzzle, End, ECC_Visibility, Params);
	const FVector Stop = bHit ? Hit.ImpactPoint : End;
	UAusterityEvents::Send(World, TEXT("action"), TEXT("patrolFire"), 1, Muzzle, From, Player);
	AAusterityTracer::Draw(World, Muzzle, Stop, FLinearColor(1, 0.8f, 0.45f), 0.09f);
	// Whoever or whatever stands in the line takes it.
	const Vec Miss = Force.suspect.pose.at - Force.units[Officer].pose.at;
	const double Aside = FMath::Abs(dot(Miss, rightOf(Force.bearingOfAim)));
	const bool bBodyInLine = !Force.suspect.driving && Aside < 0.42 && !Force.suspect.dodging && (!bHit || Hit.Distance > (dist(Force.suspect.pose.at, Force.units[Officer].pose.at) - 0.9) * 100);
	if (bHit ? Hit.GetActor() == Player || bBodyInLine : bBodyInLine)
	{
		UAusterityEvents::Send(World, TEXT("action"), TEXT("patrolImpact"), 1, Stop, From, Player);
		if (IAusterityVehicle* Vehicle = Cast<IAusterityVehicle>(Player)) Vehicle->ApplyImpact(Stop, Way * 9000, aus_fire_car_severity(Force.rules.stars));
		else if (IAusterityPerson* Person = Cast<IAusterityPerson>(Player)) Person->Hurt(Damage, Way.GetSafeNormal2D(), From);
	}
	else if (bHit) UAusterityEvents::Send(World, TEXT("action"), TEXT("patrolImpact"), 0.4, Stop, From, Hit.GetActor());
}

void FPatrols::Arrest()
{
	bAnswered = false;
	AActor* Player = Streets.PlayerActor();
	UAusterityEvents::Send(World, TEXT("player.detained"), NAME_None, 0, Player ? Player->GetActorLocation() : FVector::ZeroVector, Player);
	UE_LOG(LogAusterity, Log, TEXT("Streets: Ilie is detained, %s"), bAnswered ? TEXT("the story has answered") : TEXT("nobody answers for it"));
	if (bAnswered) return;
	// Outside the story nobody else answers: the neighbours pay and it starts again.
	Force.detained();
	Cue(TEXT("arrest"));
	Say(TEXT("storyRetry"), TEXT("Mara Scărescu|Am strâns bani de amendă. Hai, Ilie, încă o dată!"));
}

void FPatrols::OnCalm(const FAusterityEvent& Event)
{
	bAnswered = true;
	if (Event.Id == TEXT("detained"))
	{
		Force.detained();
		bGridDue = bGridRules;
		// The garage asks for the next five stars in the same breath, so the old ones have to be out by now.
		if (UAusterityState* Shared = State(); Shared && bGridRules) Shared->SetHeat(ShownStars = Force.rules.stars);
	}
	Force.calm(Event.Value);
}

void FPatrols::OnEnter(const FAusterityEvent& Event)
{
	if (Event.Name == TEXT("vehicle.driver_out"))
	{
		Prize = Event.Source;
		bPrizePatrol = Event.Id == TEXT("militia");
	}
	else if (Prize.IsValid() && Prize == Event.Source)
	{
		Prize.Reset();
		UAusterityEvents::Send(World, TEXT("feat"), bPrizePatrol ? TEXT("patrol") : TEXT("takeover"), 1, Event.Location, Event.Source, Event.Target);
	}
}

void FPatrols::OnStage(const FAusterityEvent& Event) { Stage = Event.Id; }

void FPatrols::OnSession(const FAusterityEvent& Event)
{
	const FString Id = Event.Id.ToString();
	bStory = Id == TEXT("story") || Id == TEXT("continue") || Id == TEXT("new");
	if (!bStory) Stage = NAME_None;
	bGridRules = bGridDue = Id == TEXT("garage") && FCString::Stricmp(World->URL.GetOption(TEXT("Mode="), TEXT("")), TEXT("Pursuit")) == 0;
}

// ---- Crimes ----

void FPatrols::Offence(uint32 Crime, const FVector& Where, bool bNeedsWitness)
{
	if (bNeedsWitness && Force.rules.stars == 0)
	{
		// Somebody has to see it: a driver, a passer-by or a patrol.
		const Vec At = StreetUnits::From(Where);
		bool bSeen = false;
		for (const Bystander& O : Force.others)
		{
			const double Range = dist(O.box.at, At);
			if (Range > (O.person ? 40 : 28) || Range < 0.1) continue;
			bSeen = Walls.clear(O.box.at, At);
			if (bSeen) break;
		}
		for (const Patrol& P : Force.units) bSeen |= P.out() && dist(P.pose.at, At) < 60 && Walls.clear(P.pose.at, At);
		if (!bSeen) return;
	}
	Force.offence(Crime);
}

void FPatrols::OnImpact(const FAusterityEvent& Event)
{
	const AActor* Player = Streets.PlayerActor();
	if (!Player || (Event.Source != Player && Event.Target != Player)) return;
	const AActor* Other = Event.Source == Player ? Event.Target.Get() : Event.Source.Get();
	const bool bOwnCar = Event.Name == TEXT("vehicle.impact");
	// A change of speed felt inside the car, or a closing speed. Both become the original's 0 to 1.
	const double Severity = bOwnCar ? clamp((Event.Value - 1.1) / 13, 0, 1.14) : FMath::Pow(clamp((Event.Value - 2.7) / 29, 0, 1.2), 1.37);
	const int32 Unit = UnitOf(Other);
	if (Cast<IAusterityPerson>(Other))
	{
		if (Force.suspect.speed() > 2.4) Offence(Unit != INDEX_NONE ? AUS_CRIME_RUN_OVER_OFFICER : AUS_CRIME_RUN_OVER, Event.Location, false);
		if (Unit != INDEX_NONE) Force.units[Unit].stun = FMath::Max(Force.units[Unit].stun, 1.5);
		return;
	}
	if (Unit != INDEX_NONE)
	{
		Force.bumped(Unit, Severity);
		if (Force.rules.stars == 0 && Severity > 0.02) Offence(AUS_CRIME_DAMAGE, Event.Location, false);
		return;
	}
	if (!bOwnCar) return;
	if (Severity > 0.46) Offence(AUS_CRIME_CRASH, Event.Location, true);
	else if (Severity > 0.08 && Streets.IsTraffic(Other)) Offence(AUS_CRIME_DAMAGE, Event.Location, true);
}

void FPatrols::OnAction(const FAusterityEvent& Event)
{
	const AActor* Player = Streets.PlayerActor();
	if (!Player || Event.Source != Player) return;
	if (Event.Id == TEXT("flareFire")) Offence(AUS_CRIME_FLARE, Player->GetActorLocation(), true);
	static const FName Blows[] = { TEXT("punch"), TEXT("heavy"), TEXT("ironHit"), TEXT("shock") };
	const AActor* Victim = Event.Target.Get();
	if (!MakeArrayView(Blows).Contains(Event.Id) || !Cast<IAusterityPerson>(Victim)) return;
	// Officers feel it themselves. Whoever is hit always tells somebody, except an opponent in the ring.
	if (UnitOf(Victim) == INDEX_NONE && !Victim->ActorHasTag(TEXT("Sparring"))) Offence(AUS_CRIME_ASSAULT, Victim->GetActorLocation(), true);
}

void FPatrols::OnBreak(const FAusterityEvent& Event)
{
	const AActor* Player = Streets.PlayerActor();
	if (Player && Force.suspect.driving && (Event.Source == Player || Event.Target == Player) && (Event.Id == TEXT("pole") || Event.Id == TEXT("signal"))) Offence(AUS_CRIME_POLE, Event.Location, true);
}

// ---- One frame ----

void FPatrols::Tick(double Dt, AActor* Player)
{
	const double Before = FPlatformTime::Seconds();
	UAusterityState* Shared = State();
	if (!Player || !Shared) return;
	ReadSuspect(Player, Dt);
	ReadOthers();
	ReadUnits();
	Force.rain = Shared->Rain;
	// The story and the console set stars on the shared state.
	if (Shared->Stars() != ShownStars) Force.setStars(ShownStars = Shared->Stars());
	if (bGridDue && Force.rules.stars == 5 && Force.suspect.driving && !Force.suspect.transfer)
	{
		bGridDue = false;
		Streets.Traffic.clearRoad(Force.suspect.pose.at, 55);
		Force.grid();
	}

	if (Force.rules.stars == 0 && !Force.units[Militia::FirstCruiser].out() && World->GetTimeSeconds() > NextWatch)
	{
		// A patrol car waits by the Ministry, as in the original.
		NextWatch = World->GetTimeSeconds() + 5;
		const Pose Post{ StreetUnits::From(AusterityAxes::FromRef(-294.4, 0, 231.8)), -(Pi - 0.145) };
		if (dist(Post.at, Force.suspect.pose.at) < 220 && dist(Post.at, Force.suspect.pose.at) > 8 && Streets.IsHidden(Post.at, 1.5)) Force.watch(Post);
	}

	const bool bWaiting = Force.waiting();
	Behind = FMath::Min(Behind + Dt, 0.1);
	while (Behind >= RulesStep)
	{
		Behind -= RulesStep;
		Force.step(RulesStep);
	}
	if (bWaiting && !Force.waiting() && Force.rules.stars) UAusterityEvents::Send(World, TEXT("pursuit.launch"), NAME_None, 0, Player->GetActorLocation(), Player);
	// Whoever answered an arrest may have set the stars for the next try.
	if (Shared->Stars() != ShownStars) Force.setStars(Shared->Stars());
	ShownStars = Force.rules.stars;
	if (Shared->Stars() != ShownStars) Shared->SetHeat(ShownStars);
	if (bShownSearching != Force.searching())
	{
		bShownSearching = Force.searching();
		Shared->SetSearching(bShownSearching);
	}
	Rounds();
	MoveUnits(Dt);
	MoveRunners(Dt);
	Tidy();
	if (Force.air.up && !Machine.IsValid()) Machine = World->SpawnActor<AAusterityHelicopter>();
	if (Machine.IsValid())
	{
		if (Force.air.up) Machine->Show(Force.air, Dt);
		else Machine->Destroy();
	}
	LastMs = (FPlatformTime::Seconds() - Before) * 1000;
}
