#include "AwayMetro.h"

#include "AusterityAxes.h"
#include "AusterityData.h"
#include "AusterityLog.h"
#include "AwayBoard.h"
#include "AwayKit.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"

using namespace AusterityAxes;

namespace
{
	/** How far each leaf slides, m. */
	constexpr double Slide = 0.716;
	/** The world's own tunnels end here. Rings of ours carry on to where a train disappears. */
	constexpr int32 FirstRing = 24, LastRing = 39;
	constexpr float FadeTime = 0.36f;

	double Number(const TSharedPtr<FJsonObject>& From, const TCHAR* Key, double Fallback = 0)
	{
		double Value = Fallback;
		if (From) From->TryGetNumberField(Key, Value);
		return Value;
	}
}

AAusterityMetro::AAusterityMetro()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Hall = CreateDefaultSubobject<USceneComponent>(TEXT("Hall"));
	Hall->SetupAttachment(RootComponent);
	Hall->SetMobility(EComponentMobility::Movable);
}

void AAusterityMetro::BeginPlay()
{
	Super::BeginPlay();
	const bool bReady = Line.Load(Away::Json::parse(AwayKit::Read(TEXT("away/train.json"))), Away::Json::parse(AwayKit::Read(TEXT("world/transit.json"))),
		Away::Json::parse(AwayKit::Read(TEXT("away/metro.json"))));
	const TSharedPtr<FJsonObject> Transit = AusterityData::Load(TEXT("world/transit.json"));
	const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
	if (!bReady || !Transit || !Transit->TryGetArrayField(TEXT("metro"), Rows))
	{
		UE_LOG(LogAusterity, Error, TEXT("The metro has no timetable"));
		SetActorTickEnabled(false);
		return;
	}
	for (int32 I = 0; I < Rows->Num(); I++)
	{
		const TSharedPtr<FJsonObject> Row = (*Rows)[I]->AsObject(), Landing = Row->GetObjectField(TEXT("landing"));
		const TSharedPtr<FJsonObject>* Origin = nullptr;
		Row->TryGetObjectField(TEXT("origin"), Origin);
		FStop& Stop = Stops.AddDefaulted_GetRef();
		Stop.Name = Row->GetStringField(TEXT("name"));
		const double X = Number(Landing, TEXT("x")), Z = Number(Landing, TEXT("z"));
		Stop.Landing = FromRefGround(X, Z, Number(Landing, TEXT("y")));
		Stop.Yaw = YawFromRef(Number(Landing, TEXT("yaw")));
		Stop.Hall = Origin ? FVector(Number(*Origin, TEXT("x")), Number(*Origin, TEXT("y")), Number(*Origin, TEXT("z"))) : FVector(X, -40, Z);
		AAusterityAwaySpot* Door = AAusterityAwaySpot::Spawn(GetWorld(), FName(TEXT("metro"), I + 1), Stop.Landing + FVector(0, 0, 90),
			[this, I] { return Ride || Entering >= 0 ? FString() : FString::Printf(TEXT("M2 · %s · 1 leu"), *Stops[I].Name); },
			[this, I] { Enter(I); }, 390, 62);
		Door->Tags.Add(TEXT("Metro:Entrance"));
	}
	Spot = AAusterityAwaySpot::Spawn(GetWorld(), TEXT("rail"), FVector(0, 0, -1e6),
		[this] { return Ride && Leaving < 0 && Entering < 0 ? AwayKit::Text(Ride->Prompt()) : FString(); }, [this] { if (Ride) Ride->Use(); }, 620, 90);
	AwayKit::Bind(this, TEXT("cancel"), [this] { if (Ride && Leaving < 0) Ride->Leave(); });
	AwayKit::Bind(this, TEXT("call"), [this] {
		if (!Ride || Leaving >= 0) return;
		Ride->Skip();
	});
	if (UAusterityEvents* Events = UAusterityEvents::Get(this))
		Events->On(TEXT("metro.enter")).AddWeakLambda(this, [this](const FAusterityEvent& Event) { Enter(FMath::Clamp(int32(Event.Value), 0, Stops.Num() - 1)); });
	Load();
}

void AAusterityMetro::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UAusterityEvents* Events = UAusterityEvents::Get(this)) Events->On(TEXT("metro.enter")).RemoveAll(this);
	Super::EndPlay(Reason);
}

void AAusterityMetro::Load()
{
	const TSharedRef<FJsonObject> Have = AwayKit::Book(this, TEXT("metro"));
	Book.parcel = FMath::Clamp(int32(Number(Have, TEXT("parcel"))), 0, 4);
	Book.returned = int32(Number(Have, TEXT("returned"))) & 15;
	Book.visited = int32(Number(Have, TEXT("visited"))) & 15;
}

void AAusterityMetro::Save()
{
	const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	Out->SetNumberField(TEXT("parcel"), Book.parcel);
	Out->SetNumberField(TEXT("returned"), Book.returned);
	Out->SetNumberField(TEXT("visited"), Book.visited);
	AwayKit::Keep(this, TEXT("metro"), Out);
}

// ---- Places ----

int32 AAusterityMetro::Here() const { return Ride ? Ride->Visual() : Target; }

FVector AAusterityMetro::World(const Away::Point& At, double Height) const
{
	const FVector& Middle = Stops[Here()].Hall;
	return FromRef(Middle.X + At.x, Middle.Y + Height, Middle.Z + At.z);
}

Away::Point AAusterityMetro::Frame(const FVector& At) const
{
	const FVector Ref = ToRef(At) - Stops[Here()].Hall;
	return {Ref.X, Ref.Z};
}

void AAusterityMetro::Build()
{
	if (bBuilt) return;
	bBuilt = true;
	const auto Path = [](const TCHAR* Name) { return FString::Printf(TEXT("/Game/Away/Train/%s.%s"), Name, Name); };
	for (int32 I = 0; I < 2; I++)
	{
		FTrain& Train = Trains[I];
		Train.Root = NewObject<USceneComponent>(this);
		Train.Root->SetupAttachment(RootComponent);
		Train.Root->SetMobility(EComponentMobility::Movable);
		Train.Root->RegisterComponent();
		const auto Part = [&](const TCHAR* Name, bool bSolid = false) { return AwayKit::Mesh(*this, Train.Root, *Path(Name), bSolid); };
		Part(TEXT("train_body"));
		Part(TEXT("train_glass"))->SetCastShadow(false);
		Part(I == 0 ? TEXT("train_signs_pipera") : TEXT("train_signs_imgb"))->SetCastShadow(false);
		for (int32 Car = 0; Car < 4; Car++) Train.Riders.Add(Part(*FString::Printf(TEXT("train_riders_%d"), Car)));
		for (int32 Side = 0; Side < 2; Side++)
		{
			Train.Leaf[Side] = Part(Side ? TEXT("train_leaf_plus") : TEXT("train_leaf_minus"));
			Train.Pane[Side] = Part(Side ? TEXT("train_pane_plus") : TEXT("train_pane_minus"));
			Train.Pane[Side]->SetCastShadow(false);
		}
		for (const TCHAR* Name : {TEXT("train_solid"), TEXT("train_gate")})
		{
			UStaticMeshComponent* Solid = Part(Name, true);
			Solid->SetHiddenInGame(true);
			Solid->SetCastShadow(false);
			// Trains push nobody: the platform's fence keeps people off the track.
			Solid->SetCollisionResponseToAllChannels(ECR_Ignore);
			Solid->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
			Solid->SetCollisionResponseToChannel(ECC_Camera, ECR_Block);
			Solid->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
			if (Name[6] == TEXT('g')) Train.Gate = Solid;
		}
		for (const Away::Car& Car : Line.cars)
			for (double Along : {0.22, 0.78})
			{
				UPointLightComponent* Lamp = NewObject<UPointLightComponent>(this);
				Lamp->SetupAttachment(Train.Root);
				Lamp->SetMobility(EComponentMobility::Movable);
				Lamp->SetRelativeLocation(FromRef(0, 1.92, FMath::Lerp(Car.minZ, Car.maxZ, Along)));
				Lamp->SetIntensityUnits(ELightUnits::Candelas);
				Lamp->SetIntensity(16);
				Lamp->SetAttenuationRadius(850);
				Lamp->SetLightColor(FLinearColor(0.9f, 1, 0.9f));
				Lamp->SetSourceRadius(12);
				Lamp->SetCastShadows(false);
				Lamp->RegisterComponent();
			}
		USpotLightComponent* Beam = NewObject<USpotLightComponent>(this);
		Beam->SetupAttachment(Train.Root);
		Beam->SetMobility(EComponentMobility::Movable);
		Beam->SetRelativeLocation(FromRef(0, 0.3, Line.cars[0].minZ - 2.6));
		Beam->SetIntensityUnits(ELightUnits::Candelas);
		Beam->SetIntensity(900);
		Beam->SetAttenuationRadius(6500);
		Beam->SetOuterConeAngle(28);
		Beam->SetInnerConeAngle(9);
		Beam->SetLightColor(FLinearColor(1, 0.92f, 0.76f));
		Beam->SetCastShadows(false);
		Beam->RegisterComponent();
	}

	UInstancedStaticMeshComponent* Rings = NewObject<UInstancedStaticMeshComponent>(this);
	Rings->SetupAttachment(Hall);
	Rings->SetMobility(EComponentMobility::Movable);
	Rings->SetForceDisableNanite(true);
	Rings->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Away/Metro/metro_ring.metro_ring")));
	Rings->SetCollisionProfileName(TEXT("NoCollision"));
	Rings->RegisterComponent();
	for (int32 I = FirstRing; I <= LastRing; I++)
		for (int32 Side : {-1, 1}) Rings->AddInstance(FTransform(FromRef(0, 0, Side * I * 6.0)));

	const auto Block = [this](double X, double Y, double Z, double W, double H, double D, bool bFloor) {
		UBoxComponent* Box = NewObject<UBoxComponent>(this);
		Box->SetupAttachment(Hall);
		Box->SetMobility(EComponentMobility::Movable);
		Box->SetRelativeLocation(FromRef(X, Y, Z));
		Box->SetBoxExtent(SizeFromRef(W, H, D) / 2);
		Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Box->SetCollisionObjectType(ECC_WorldStatic);
		Box->SetCollisionResponseToAllChannels(bFloor ? ECR_Block : ECR_Ignore);
		Box->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
		Box->SetCanEverAffectNavigation(false);
		Box->RegisterComponent();
		Fences.Add(Box);
		return Box;
	};
	// A floor a centimetre under the world's own, in case that is not there yet.
	Block(0, -0.26, 0, 2 * Line.edge, 0.5, 2 * Line.halfLength, true);
	for (int32 End : {-1, 1}) Block(0, 1.2, End * (Line.halfLength + 0.05), 2 * Line.edge, 2.4, 0.1, false);
	for (int32 I = 0; I < 2; I++)
	{
		// Along the edge everything is shut but the doorways of a train that can be boarded.
		const int32 Toward = I == 0 ? 1 : -1;
		TArray<double> Doors;
		for (const Away::Car& Car : Line.cars)
			for (double Door : Car.doors) Doors.Add(Door);
		Doors.Sort();
		const double X = Toward * (Line.edge + 0.06), Half = Line.doorWidth / 2;
		double From = -Line.halfLength;
		for (double Door : Doors)
		{
			Block(X, 1.2, Toward * (From + Door - Half) / 2, 0.06, 2.4, Door - Half - From, false);
			Gates[I].Add(Block(X, 1.2, Toward * Door, 0.06, 2.4, Line.doorWidth, false));
			From = Door + Half;
		}
		Block(X, 1.2, Toward * (From + Line.halfLength) / 2, 0.06, 2.4, Line.halfLength - From, false);
	}
	for (int32 I = 0; I < 4; I++)
	{
		UStaticMeshComponent* Thing = AwayKit::Mesh(*this, Hall, *FString::Printf(TEXT("/Game/Away/Metro/lost_%d.lost_%d"), I, I));
		Thing->SetVisibility(false);
		Lost.Add(Thing);
	}
}

/** The people who wait at this station, and the thing somebody forgot there. */
void AAusterityMetro::Dress(int32 Station)
{
	if (Dressed == Station) return;
	Dressed = Station;
	for (AActor* Somebody : People)
		if (Somebody) Somebody->Destroy();
	People.Reset();
	Hall->SetWorldLocation(FromRef(Stops[Station].Hall));
	const FVector& Middle = Stops[Station].Hall;
	const TSharedPtr<FJsonObject> Transit = AusterityData::Load(TEXT("world/transit.json"));
	const TSharedPtr<FJsonObject> Platform = Transit ? Transit->GetObjectField(TEXT("platform")) : nullptr;
	const TArray<TSharedPtr<FJsonValue>>* Waiting = nullptr;
	if (Platform && Platform->TryGetArrayField(TEXT("commuters"), Waiting))
		for (int32 I = 0; I < Waiting->Num(); I++)
		{
			const TSharedPtr<FJsonObject> One = (*Waiting)[I]->AsObject();
			const FVector At = FromRef(Middle.X + Number(One, TEXT("x")), Middle.Y, Middle.Z + Number(One, TEXT("z")));
			if (AActor* Somebody = AwayKit::Person(GetWorld(), FName(*FString::Printf(TEXT("crowd-%d"), (Station * 3 + I * 2) % 10)), TEXT("Wait"), At, YawFromRef(Number(One, TEXT("yaw"))))) People.Add(Somebody);
		}
}

// ---- Down and up ----

void AAusterityMetro::Enter(int32 Station)
{
	if (Ride || Entering >= 0) return;
	UAusterityState* State = UAusterityState::Get(this);
	if (!State || !AwayKit::Walker(this)) return;
	if (State->Stars() > 0) return AwayKit::Toast(this, TEXT("Not with the Miliția behind you."), 3);
	if (State->Money() < Line.fare) return AwayKit::Toast(this, TEXT("The turnstile wants one leu."), 3);
	Target = Station;
	Entering = 0;
	State->AddMoney(-Line.fare, TEXT("Metrou"));
	AwayKit::Cue(this, TEXT("ticket"));
	AwayKit::Fade(this, 0, 1, FadeTime);
	State->bPlayerLocked = true;
}

void AAusterityMetro::Out()
{
	if (Leaving >= 0) return;
	Leaving = 0;
	AwayKit::Fade(this, 0, 1, FadeTime);
	if (UAusterityState* State = UAusterityState::Get(this)) State->bPlayerLocked = true;
}

void AAusterityMetro::Tick(float Dt)
{
	Super::Tick(Dt);
	UAusterityState* State = UAusterityState::Get(this);
	if (!State || Dt <= 0) return;
	if (Entering >= 0 && (Entering += Dt) > FadeTime + 0.05f && !Ride)
	{
		Build();
		Load();
		Dress(Target);
		Ride = MakeUnique<Away::Journey>(Line, Target, Book);
		const Away::Point At = Line.spawn;
		AwayKit::Place(this, World(At), 0);
		if (APlayerController* Player = GetWorld()->GetFirstPlayerController()) Player->SetControlRotation(FRotator(-2, Target == Line.Last() ? -19 : 19, 0));
		UAusterityEvents::Send(this, TEXT("acoustics"), TEXT("hall"), 1);
		UAusterityEvents::Send(this, TEXT("player.view"), TEXT("indoors"), 1);
		State->bPlayerLocked = false;
		AwayKit::Fade(this, 1, 0, 0.5f);
		Entering = -1;
		Save();
	}
	if (Leaving >= 0 && (Leaving += Dt) > FadeTime + 0.05f && Ride)
	{
		const FStop& Stop = Stops[Ride->station];
		if (InHand) if (IAusterityPlayerBody* Hands = Cast<IAusterityPlayerBody>(AwayKit::Walker(this))) Hands->Carry(InHand);
		End();
		// He came down facing the stairs and comes up with his back to them.
		AwayKit::Place(this, Stop.Landing, Stop.Yaw + 180);
		State->bPlayerLocked = false;
		AwayKit::Fade(this, 1, 0, 0.5f);
		return;
	}
	if (Ride) Underground(Dt);
	else Catch(Dt);
}

void AAusterityMetro::Catch(float Dt)
{
	const ACharacter* Body = AwayKit::Walker(this);
	if (!Body || Entering >= 0) return;
	const FVector Feet = AwayKit::Feet(*Body);
	if (Feet.Z > -800)
	{
		Under = 0;
		if (Body->GetCharacterMovement()->IsMovingOnGround()) Safe = Feet;
		return;
	}
	// The hall is no floor to stay on either, once the visit is over.
	FHitResult Floor;
	const FCollisionQueryParams Skip(NAME_None, false, Body);
	const bool bFloor = GetWorld()->LineTraceSingleByChannel(Floor, Feet + FVector(0, 0, 20), Feet - FVector(0, 0, 200), ECC_Visibility, Skip);
	Under = bFloor && Floor.GetActor() != this ? 0 : Under + Dt;
	if (Under < 1 || Safe.IsZero()) return;
	Under = 0;
	UE_LOG(LogAusterity, Warning, TEXT("He was under the world at %s"), *Feet.ToCompactString());
	AwayKit::Place(this, Safe, Body->GetActorRotation().Yaw);
}

/** The ride is over, wherever he is now. */
void AAusterityMetro::End()
{
	// Without a ride he gets up where he is now, not in the aisle of a train he has left.
	Ride.Reset();
	if (ACharacter* Body = AwayKit::Walker(this)) Rise(*Body);
	Leaving = -1;
	Way.Reset();
	UAusterityEvents::Send(this, TEXT("acoustics"), TEXT("hall"), 0);
	UAusterityEvents::Send(this, TEXT("player.view"), TEXT("indoors"), 0);
	AwayBoard::Hide(this);
	Spot->SetActorLocation(FVector(0, 0, -1e6));
	for (AActor* Somebody : People)
		if (Somebody) Somebody->Destroy();
	People.Reset();
	Dressed = -1;
	Save();
}

// ---- One frame below ----

void AAusterityMetro::Underground(float Dt)
{
	ACharacter* Body = AwayKit::Walker(this);
	if (!Body) return;
	const FVector Feet = AwayKit::Feet(*Body);
	// Something else took him away: an arrest, a hospital, a story.
	Away::Rider Me;
	Me.at = Frame(Feet);
	if (FMath::Abs(Feet.Z - World({}).Z) > 1500 || FMath::Abs(Me.at.x) > 40) return End();
	Me.yaw = YawToRef(Body->GetControlRotation().Yaw);
	Me.moving = AwayKit::IsPushing(*Body) && Way.IsEmpty();
	const int32 Before = Ride->aboard;
	const Away::Point Local = Before >= 0 ? Ride->Inside(Before, Me.at) : Away::Point();
	Ride->Step(Dt, Me);

	bool bCarry = false;
	for (const Away::RailNote& Note : Ride->notes) bCarry |= Note.kind == Away::Rail::Jump || Note.kind == Away::Rail::Skip;
	const int32 Station = Ride->Visual();
	if (Dressed != Station) Dress(Station);
	Move(*Body, Before, Local, bCarry);
	Hear(*Body);
	if (!Ride) return;
	Follow(*Body, Dt);
	ShowBoard();
	ShowLost(Body);
	const Away::Point Focus = Ride->Focus();
	Spot->SetActorLocation(World(Focus, 1.0));

	if (Speaking > 0 && (Speaking -= Dt) <= 0 && !Reply[0].IsEmpty())
	{
		const FString Next = Reply[0];
		Reply[0].Reset();
		Speak(*Next, 45);
	}
}

void AAusterityMetro::Move(ACharacter& Body, int32 Aboard, const Away::Point& Local, bool bCarry)
{
	UAusterityState* State = UAusterityState::Get(this);
	for (int32 I = 0; I < 2; I++)
	{
		FTrain& Train = Trains[I];
		const Away::Service& Service = Ride->trains[size_t(I)];
		const FVector At = World({Service.direction * Line.track, Service.Z()});
		if (bCarry && I == Aboard)
		{
			// The coach and the man go together. His feet must not sweep through a kilometre of Bucharest.
			UPrimitiveComponent* Floor = Body.GetMovementBase();
			Body.SetBase(static_cast<UPrimitiveComponent*>(nullptr));
			Train.Root->SetWorldLocationAndRotation(At, FRotator(0, Service.direction > 0 ? 0 : 180, 0), false, nullptr, ETeleportType::TeleportPhysics);
			if (!bSeated)
			{
				const FVector Stand = World(Ride->Outside(I, Local));
				Body.SetActorLocation(FVector(Stand.X, Stand.Y, Body.GetActorLocation().Z - AwayKit::Feet(Body).Z + Stand.Z + 2), false, nullptr, ETeleportType::TeleportPhysics);
				if (Floor) Body.SetBase(Floor);
			}
		}
		else Train.Root->SetWorldLocationAndRotation(At, FRotator(0, Service.direction > 0 ? 0 : 180, 0));
		const double Gap = Service.Doors();
		for (int32 Side = 0; Side < 2; Side++)
		{
			const FVector Open = FromRef(0, 0, (Side ? 1 : -1) * Slide * Gap);
			Train.Leaf[Side]->SetRelativeLocation(Open);
			Train.Pane[Side]->SetRelativeLocation(Open);
		}
		const bool bShut = Gap < 0.55;
		if (Train.Gate->IsCollisionEnabled() != bShut) Train.Gate->SetCollisionEnabled(bShut ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		const bool bPass = Service.Doors() > 0.55 && (Ride->aboard >= 0 || !Ride->IsEnd(I));
		for (UBoxComponent* Gate : Gates[I])
			if (Gate->IsCollisionEnabled() == bPass) Gate->SetCollisionEnabled(bPass ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);

		// Trains are not actors of their own, so tell audio where the nearest coach is.
		if ((Train.MoverIn -= GetWorld()->GetDeltaSeconds()) <= 0)
		{
			Train.MoverIn = 0.2f;
			FAusterityEvent Event;
			Event.Name = TEXT("mover");
			Event.Id = I == 0 ? TEXT("m2-pipera") : TEXT("m2-imgb");
			Event.Text = TEXT("metro");
			Event.Value = Service.Speed();
			const Away::Point Ear = Ride->Inside(I, Frame(Body.GetActorLocation()));
			Event.Location = World(Ride->Outside(I, {0, FMath::Clamp(Ear.z, Line.cars[0].minZ, Line.cars[3].maxZ)}), 0.4);
			UAusterityEvents::Send(this, Event);
		}
	}
	if (State && bWasMoving != (Ride->aboard >= 0))
	{
		bWasMoving = Ride->aboard >= 0;
		// Fences are for the platform. In a coach the walls do the work.
		Body.GetCharacterMovement()->bFastAttachedMove = bWasMoving;
	}
}

void AAusterityMetro::Hear(ACharacter& Body)
{
	using Away::Rail;
	std::vector<Away::RailNote> Notes;
	Notes.swap(Ride->notes);
	for (const Away::RailNote& Note : Notes)
		switch (Note.kind)
		{
		case Rail::Say: AwayKit::Toast(this, AwayKit::Text(Note.id), Note.value); break;
		case Rail::Cue: AwayKit::Cue(this, *AwayKit::Text(Note.id)); break;
		case Rail::Call: Speak(FName(*AwayKit::Text(Note.id)), Note.value > 0 ? 44 : 40); break;
		case Rail::Board:
			UAusterityEvents::Send(this, TEXT("metro.board"), Note.value > 0 ? TEXT("pipera") : TEXT("imgb"), Ride->station);
			break;
		case Rail::Alight:
			Way.Reset();
			UAusterityEvents::Send(this, TEXT("metro.alight"), NAME_None, Note.value);
			break;
		case Rail::Arrive:
			UAusterityEvents::Send(this, TEXT("metro.arrive"), NAME_None, Note.value);
			if (Book.visited == 15) UAusterityEvents::Send(this, TEXT("feat"), TEXT("metro"));
			Save();
			break;
		case Rail::Walk:
			Way.Reset();
			for (const Away::Point& P : Note.way) Way.Add(FVector(P.x, P.z, Ride->aboard));
			// Points in a train travel with it.
			for (FVector& P : Way)
				if (Ride->aboard >= 0)
				{
					const Away::Point In = Ride->Inside(Ride->aboard, {P.X, P.Y});
					P.X = In.x;
					P.Y = In.z;
				}
			Stuck = 0;
			break;
		case Rail::Put: AwayKit::Place(this, World(Note.way[0]), Body.GetControlRotation().Yaw); break;
		case Rail::Street: Out(); break;
		case Rail::Skip: AwayKit::Fade(this, 1, 0, 0.55f); break;
		case Rail::Sit: Sit(Body, Note.way[0]); break;
		case Rail::Stand: Rise(Body); break;
		case Rail::Found:
			AwayKit::Toast(this, AwayKit::Text(Note.id), 5.6f);
			Save();
			break;
		case Rail::Returned:
			if (UAusterityState* State = UAusterityState::Get(this)) State->AddMoney(int32(Note.value), TEXT("Obiecte pierdute"));
			// The owner speaks in two breaths.
			Reply[0] = AwayKit::Text(Note.id) + TEXT("B");
			if (const Away::Call* First = Line.Find(Note.id + "A")) Speaking = First->seconds + 0.15f;
			Speak(FName(*(AwayKit::Text(Note.id) + TEXT("A"))), 45);
			Save();
			break;
		case Rail::Jump: break;
		}
}

/** Walk the way that the rules gave, one corner after another. */
void AAusterityMetro::Follow(ACharacter& Body, float Dt)
{
	if (Way.IsEmpty()) return;
	const FVector Next = Way[0];
	const FVector To = World(Next.Z >= 0 ? Ride->Outside(int32(Next.Z), {Next.X, Next.Y}) : Away::Point{Next.X, Next.Y});
	const FVector Off = To - AwayKit::Feet(Body);
	Stuck += Dt;
	if (Off.Size2D() < 26 || Stuck > 3)
	{
		if (Stuck > 3) UE_LOG(LogAusterity, Verbose, TEXT("Metro: gave up a corner %.0f cm away"), Off.Size2D());
		Way.RemoveAt(0);
		Stuck = 0;
		return;
	}
	AwayKit::Walk(Body, To);
}

void AAusterityMetro::Sit(ACharacter& Body, const Away::Point& At)
{
	bSeated = true;
	Way.Reset();
	Body.GetCharacterMovement()->StopMovementImmediately();
	Body.GetCharacterMovement()->DisableMovement();
	Body.SetActorEnableCollision(false);
	const double High = Body.GetActorLocation().Z - AwayKit::Feet(Body).Z;
	const Away::Point In = Ride->Inside(Ride->aboard, At);
	// Backs are to the windows.
	const float Yaw = (In.x < 0 ? 90 : -90) + (Ride->trains[size_t(Ride->aboard)].direction > 0 ? 0 : 180);
	Body.SetActorLocationAndRotation(World(At) + FVector(0, 0, High), FRotator(0, Yaw, 0), false, nullptr, ETeleportType::TeleportPhysics);
	Body.AttachToComponent(Trains[Ride->aboard].Root, FAttachmentTransformRules::KeepWorldTransform);
	if (APlayerController* Player = GetWorld()->GetFirstPlayerController()) Player->SetControlRotation(FRotator(-4, Yaw, 0));
	if (IAusterityPerson* Person = Cast<IAusterityPerson>(&Body)) Person->PlayGesture(TEXT("sit"), 600);
	UAusterityEvents::Send(this, TEXT("player.sit"), TEXT("bench"), 1);
}

void AAusterityMetro::Rise(ACharacter& Body)
{
	if (!bSeated) return;
	bSeated = false;
	Body.DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	Body.SetActorEnableCollision(true);
	Body.GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	if (Ride && Ride->aboard >= 0)
	{
		// Up and a step into the aisle.
		const Away::Point In = Ride->Inside(Ride->aboard, Frame(Body.GetActorLocation()));
		const FVector Stand = World(Ride->Outside(Ride->aboard, {In.x < 0 ? -0.22 : 0.02, In.z}));
		Body.SetActorLocation(FVector(Stand.X, Stand.Y, Body.GetActorLocation().Z + 3), false, nullptr, ETeleportType::TeleportPhysics);
	}
	if (IAusterityPerson* Person = Cast<IAusterityPerson>(&Body)) Person->PlayGesture(TEXT("stand_up"), 0.6f);
	UAusterityEvents::Send(this, TEXT("player.sit"), TEXT("bench"), 0);
}

// ---- What he reads and hears ----

void AAusterityMetro::Speak(FName Cue, int32 Priority)
{
	const Away::Call* Call = Line.Find(TCHAR_TO_UTF8(*Cue.ToString()));
	if (!Call) return;
	AwayKit::Say(this, Cue, Cue.ToString().StartsWith(TEXT("m2Owner")) ? TEXT("Obiecte pierdute") : TEXT("Metrou"), AwayKit::Text(Call->text), AwayKit::Text(Call->english), Priority, Call->seconds + 0.4f);
}

void AAusterityMetro::ShowBoard()
{
	FAwayBoard Board;
	Board.Badge = TEXT("M2");
	const int32 In = Ride->aboard;
	const Away::Service* Service = In >= 0 ? &Ride->trains[size_t(In)] : nullptr;
	const bool bRolling = Service && Service->Rolling() && !Ride->IsEnd(In);
	Board.Over = bRolling ? FString::Printf(TEXT("Stația următoare · %s"), *AwayKit::Text(Away::Journey::Side(Service->direction)))
		: Service ? FString::Printf(TEXT("În tren · %s"), *AwayKit::Text(Away::Journey::Side(Service->direction))) : FString(TEXT("Metroul București"));
	Board.Title = AwayKit::Text(Ride->Stop(Ride->station + (bRolling ? Service->direction : 0)));
	if (Service) Board.Value = AwayKit::Text(Ride->Board(In));
	else
	{
		Board.Right = TEXT("1  Pipera · ") + AwayKit::Text(Ride->Board(0));
		Board.RightUnder = TEXT("2  Depoul I.M.G.B. · ") + AwayKit::Text(Ride->Board(1));
	}
	for (const FStop& Stop : Stops) Board.Stops.Add(Stop.Name);
	Board.At = Ride->station + (Service ? Service->direction * FMath::RoundToFloat(Service->Progress() * 40) / 40 : 0);
	Board.Hint = AwayKit::Text(Ride->Guidance());
	if (Book.parcel)
	{
		const Away::Item& Mine = Line.items[size_t(Book.parcel - 1)];
		Board.Hint += FString::Printf(TEXT("   ·   %s for %s"), *AwayKit::Text(Mine.brief), *AwayKit::Text(Line.stops[size_t(Mine.to)]));
	}
	AwayBoard::Show(this, Board);
}

void AAusterityMetro::ShowLost(ACharacter* Body)
{
	const int32 Station = Ride->Visual();
	for (int32 I = 0; I < Lost.Num(); I++)
	{
		const bool bBench = I == Station && Book.parcel != I + 1 && !(Book.returned & (1 << I));
		const bool bHand = Book.parcel == I + 1;
		Lost[I]->SetVisibility(bBench || bHand);
		if (bBench) Lost[I]->SetRelativeLocationAndRotation(FromRef(Line.leftBehind.x, 0.46, Line.leftBehind.z), FRotator(0, 83, 0));
		else if (bHand && Body)
		{
			const FRotator Turn(0, Body->GetActorRotation().Yaw, 0);
			Lost[I]->SetWorldLocationAndRotation(AwayKit::Feet(*Body) + Turn.RotateVector(FVector(6, 30, 42)), Turn + FRotator(0, 90, 0));
		}
	}
}
