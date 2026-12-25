#include "AwayMountain.h"

#include "AusterityAxes.h"
#include "AusterityLog.h"
#include "AwayBear.h"
#include "AwayBoard.h"
#include "AwayKit.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"

namespace
{
	constexpr double OnArrival = 27, Later = 74, EmptyDen = 75;
}

AAusterityMountain::AAusterityMountain()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Movable);
}

void AAusterityMountain::BeginPlay()
{
	Super::BeginPlay();
	const Away::Json Roads = Away::Json::parse(AwayKit::Read(TEXT("world/roads.json"))), Sheet = Away::Json::parse(AwayKit::Read(TEXT("away/mountain.json")));
	bReady = Land.Load(Roads, Sheet, AwayKit::Read(TEXT("away/mountain-heights.bin")));
	if (!bReady)
	{
		UE_LOG(LogAusterity, Error, TEXT("The mountain's data is not usable"));
		SetActorTickEnabled(false);
		return;
	}
	Desk.Emplace(this);
	Book = FAwayBook::Of(this);
	Bears.SetNum(AUS_BEAR_PACK);
	InHand = AwayKit::Mesh(*this, RootComponent, TEXT("/Game/Away/Mountain/bow.bow"));
	InHand->SetVisibility(false);
	Nocked = AwayKit::Mesh(*this, RootComponent, TEXT("/Game/Away/Mountain/arrow.arrow"));
	Nocked->SetVisibility(false);
	Load = AwayKit::Mesh(*this, RootComponent, TEXT("/Game/Away/Mountain/load_rescue.load_rescue"));
	Load->SetVisibility(false);
	BuildCable();
	Desks();
	if (UAusterityEvents* Events = UAusterityEvents::Get(this)) Events->On(TEXT("action")).AddUObject(this, &AAusterityMountain::OnFlare);
}

void AAusterityMountain::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UAusterityEvents* Events = UAusterityEvents::Get(this)) Events->On(TEXT("action")).RemoveAll(this);
	Desk.Reset();
	Super::EndPlay(Reason);
}

FVector AAusterityMountain::Place(Away::Point At, double Fallback) const
{
	const FVector Flat = AusterityAxes::FromRef(FVector(At.x, Fallback, At.z));
	return FVector(Flat.X, Flat.Y, AwayKit::Ground(*GetWorld(), Flat, Flat.Z, 400, 900));
}

FTransform AAusterityMountain::Road(double S, double Side) const
{
	double Yaw = 0, Y = 0;
	const Away::Point At = Land.On(S, Side, &Yaw, &Y);
	return FTransform(FRotator(0, AusterityAxes::YawFromRef(Yaw), 0), Place(At, Y));
}

void AAusterityMountain::Tick(float Dt)
{
	Super::Tick(Dt);
	Dt = FMath::Min(Dt, 0.1f);
	Clock += Dt;
	const AActor* Who = AwayKit::Traveller(this);
	if (!Who) return;
	if (!bBound && GetWorld()->GetFirstPlayerController() && GetWorld()->GetFirstPlayerController()->InputComponent)
	{
		bBound = true;
		AwayKit::Bind(this, TEXT("weapon_7"), [this] { Take(Tool == ETool::Bow ? ETool::None : ETool::Bow); });
		AwayKit::Bind(this, TEXT("weapon_8"), [this] { Take(Tool == ETool::Spray ? ETool::None : ETool::Spray); });
		for (const TCHAR* Other : { TEXT("weapon_1"), TEXT("weapon_2"), TEXT("weapon_3"), TEXT("weapon_4"), TEXT("weapon_5"), TEXT("weapon_6"), TEXT("weapon_next"), TEXT("weapon_previous"), TEXT("draw") })
			AwayKit::Bind(this, Other, [this] { Take(ETool::None); });
		AwayKit::Hold(this, TEXT("aim"), [this](bool bDown) { bAim = bDown; });
		AwayKit::Bind(this, TEXT("strike"), [this] { Release(); });
		AwayKit::Bind(this, TEXT("recharge"), [this] { if (Tool == ETool::Spray && Refill <= 0 && Cells < 5) Refill = 4.2f; });
		AwayKit::Bind(this, TEXT("call"), [this] { Recover(); });
		AwayKit::Bind(this, TEXT("cancel"), [this] {
			if (Race) Retire(TEXT("A.C.R.   /   Stage abandoned"));
			else if (Ride >= 0) Ride = CableSeconds;
		});
	}
	const bool bWas = bInside;
	bInside = Away::Mountain::Contains(Ref(Who->GetActorLocation()));
	Hang(Dt);
	if (!bInside)
	{
		if (bWas)
		{
			Take(ETool::None);
			for (AAusterityBear* Bear : Bears)
				if (Bear) Bear->Rest();
			FMemory::Memzero(Pack.Bears);
			bSettled = false;
			AwayBoard::Threats(this, {});
			AwayBoard::Hide(this);
			Load->SetVisibility(false);
			Folk->Clear();
		}
		if (Race) Retire(TEXT("A.C.R.   /   Stage abandoned"));
		return;
	}
	Folk->Tick(Who->GetActorLocation(), Clock);
	Prowl(Dt);
	Hunt(Dt);
	Fly(Dt);
	Mist(Dt);
	Drive(Dt);
	Carry();
	if (Panou && !Desk->IsOpen()) Panou.Reset();
	if (Panou)
	{
		const int32 Lit = Panou->State.lamp;
		const uint32 Calling = Panou->State.calling;
		// The rules refuse steps over 50 ms. Dt is at most 0.1 s here.
		for (int32 I = 0; I < 3; I++) Panou->Step(Dt / 3);
		if (Lit != Panou->State.lamp || Calling != Panou->State.calling) OpenLamps();
	}
}

bool AAusterityMountain::IsQuarry(const AActor& Who, Away::Point At) const
{
	const UAusterityState* State = UAusterityState::Get(this);
	if (!State || State->HasPanel() || State->bPlayerLocked || Clock < Excused || Race || Ride >= 0) return false;
	if (Land.InHaven(At) || Land.InTunnel(At)) return false;
	if (Land.Water(At.x, At.z) > 0.6 && !State->PlayerVehicle.IsValid()) return false;
	const IAusterityPerson* Person = Cast<IAusterityPerson>(&Who);
	return !Person || !Person->IsDown();
}

/** Bears nearest to him are awake, and nobody sees one appear. */
void AAusterityMountain::Survey(Away::Point Who)
{
	if (Clock < NextSurvey) return;
	NextSurvey = Clock + 0.5;
	const bool bArrived = !bSettled || std::hypot(Who.x - Seen.x, Who.z - Seen.z) > 60;
	Seen = Who;
	bSettled = true;
	TArray<int32> Free;
	TSet<uint32> Taken;
	for (int32 I = 0; I < int32(AUS_BEAR_PACK); I++)
	{
		AusBearState& State = Pack.Bears[I];
		if (!State.awake || !Bears[I])
		{
			Free.Add(I);
			continue;
		}
		const Away::Point At = Ref(Bears[I]->GetActorLocation());
		const double Gap = std::hypot(At.x - Who.x, At.z - Who.z);
		if (State.dead)
			for (Away::Mountain::Den& Den : Land.dens)
				if (uint32(Den.id) == State.den && Den.quiet <= 0) Den.quiet = Clock + EmptyDen;
		if (Gap > AUS_BEAR_REST || (State.dead && Gap > 90))
		{
			Bears[I]->Rest();
			State = {};
			Free.Add(I);
		}
		else Taken.Add(State.den);
	}
	if (Free.IsEmpty()) return;
	const double Nearest = bArrived ? OnArrival : Later;
	TArray<TPair<double, const Away::Mountain::Den*>> Near;
	for (Away::Mountain::Den& Den : Land.dens)
	{
		if (Den.quiet > 0 && Clock > Den.quiet) Den.quiet = 0;
		const double Gap = std::hypot(Den.at.x - Who.x, Den.at.z - Who.z);
		if (Gap < Nearest || Gap > AUS_BEAR_WAKE || Den.quiet > 0 || Taken.Contains(uint32(Den.id))) continue;
		Near.Emplace(Gap, &Den);
	}
	Near.Sort([](const auto& A, const auto& B) { return A.Key < B.Key; });
	for (int32 I = 0; I < FMath::Min(Near.Num(), Free.Num()); I++)
	{
		const Away::Mountain::Den& Den = *Near[I].Value;
		const int32 Slot = Free[I];
		const FVector Ground = Place(Den.at, Land.Height(Den.at.x, Den.at.z));
		if (!Pack.Wake(Slot, Den.id, Ground.X / 100, Ground.Y / 100)) continue;
		if (!Bears[Slot])
		{
			FActorSpawnParameters How;
			How.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Bears[Slot] = GetWorld()->SpawnActor<AAusterityBear>(Ground, FRotator::ZeroRotator, How);
		}
		if (Bears[Slot]) Bears[Slot]->Wake(Ground, FMath::RadiansToDegrees(Pack.Bears[Slot].yaw), Den.id);
	}
}

void AAusterityMountain::Prowl(float Dt)
{
	AActor* Who = AwayKit::Traveller(this);
	const bool bDriving = AwayKit::IsDriving(this);
	const FVector Here = Who->GetActorLocation();
	const Away::Point At = Ref(Here);
	Survey(At);

	// The nearest point of his car's body, as a bear feels for it.
	FBox Shell(ForceInit);
	const FTransform Frame = Who->GetActorTransform();
	if (bDriving) Shell = Who->CalculateComponentsBoundingBoxInLocalSpace(false);
	const auto Touch = [&](const FVector& From) {
		if (!bDriving || !Shell.IsValid) return Here;
		FVector Local = Frame.InverseTransformPositionNoScale(From);
		Local = FVector(FMath::Clamp(Local.X, Shell.Min.X, Shell.Max.X), FMath::Clamp(Local.Y, Shell.Min.Y, Shell.Max.Y), FMath::Clamp(Local.Z, 20.0, 90.0));
		return Frame.TransformPositionNoScale(Local);
	};
	const FVector Speed = Who->GetVelocity();
	const bool bHeavy = bDriving && Shell.IsValid && Shell.GetSize().X > 560;

	FAusteritySimPackInput Input;
	Input.quarry = IsQuarry(*Who, At);
	Input.driving = bDriving;
	Input.car_speed = Speed.Size2D() / 100;
	Input.x = Here.X / 100;
	Input.y = Here.Y / 100;
	const ACharacter* Walker = AwayKit::Walker(this);
	Input.lift = Walker && !bDriving ? FMath::Max(0.0, (AwayKit::Feet(*Walker).Z - AwayKit::Ground(*GetWorld(), Here, Here.Z - 90)) / 100) : 0;
	for (int32 I = 0; I < int32(AUS_BEAR_PACK); I++)
	{
		const AAusterityBear* Bear = Bears[I];
		if (!Pack.Bears[I].awake || !Bear) continue;
		AusBearInput& Sense = Pack.Senses[I];
		const FVector Is = Bear->GetActorLocation(), Goal = Touch(Is);
		const Away::Point Spot = Ref(Is), Ahead = Ref(Is + Bear->GetActorForwardVector() * 180);
		Sense.helpless = Bear->IsHelpless();
		Sense.blocked = Land.Water(Ahead.x, Ahead.z) > 0 || FMath::Abs(Land.Height(Ahead.x, Ahead.z) - Land.Height(Spot.x, Spot.z)) > 3.4;
		Sense.x = Is.X / 100;
		Sense.y = Is.Y / 100;
		Sense.target_x = Goal.X / 100;
		Sense.target_y = Goal.Y / 100;
		Sense.health = Bear->Health();
		if (Bears[I]->bProvoked)
		{
			Bears[I]->bProvoked = false;
			Pack.Provoke(I);
		}
	}
	uint32 Cues[AUS_BEAR_PACK] = {};
	for (int32 Left = Beat.Advance(Dt); Left > 0; Left--)
	{
		Pack.Step(Input);
		for (int32 I = 0; I < int32(AUS_BEAR_PACK); I++) Cues[I] |= Pack.Bears[I].cue;
	}
	for (int32 I = 0; I < int32(AUS_BEAR_PACK); I++)
	{
		const AusBearState& State = Pack.Bears[I];
		AAusterityBear* Bear = Bears[I];
		if (!State.awake || !Bear) continue;
		AAusterityBear::FOrder Order;
		Order.Velocity = FVector(State.velocity_x, State.velocity_y, 0) * 100;
		Order.Yaw = FMath::RadiansToDegrees(State.yaw);
		Order.Accel = State.accel * 100;
		Order.bRear = State.mood == AUS_BEAR_WARN;
		Order.bHunting = State.mood == AUS_BEAR_CHARGE || State.mood == AUS_BEAR_WARN;
		Order.Swipe = State.swipe;
		const FVector Is = Bear->GetActorLocation(), Gap = Touch(Is) - Is;
		Bear->Follow(Order, Land, Gap.SizeSquared2D() < FMath::Square(11000.0), Dt);
		if (Cues[I] & AUS_BEAR_ROARS)
		{
			Bear->Roar();
			AwayKit::Action(this, TEXT("bearRoar"), 1, Is + FVector(0, 0, 60), Bear);
		}
		if (Cues[I] & AUS_BEAR_SNARLS) AwayKit::Action(this, TEXT("bearSnarl"), 1, Is, Bear);
		if (Cues[I] & AUS_BEAR_SWIPES) AwayKit::Action(this, TEXT("bearSwipe"), 1, Is, Bear);
		if (Cues[I] & AUS_BEAR_HITS)
		{
			const FVector Way = Gap.GetSafeNormal2D();
			if (IAusterityVehicle* Car = Cast<IAusterityVehicle>(Who); Car && bDriving)
			{
				Car->ApplyImpact(Touch(Is), Way * 9000, bHeavy ? 0.045f : float(AUS_BEAR_DENT));
				UAusterityEvents::Send(this, TEXT("vehicle.impact"), NAME_None, 4, Touch(Is), Who, Bear);
			}
			else if (IAusterityPerson* Person = Cast<IAusterityPerson>(Who)) Person->Hurt(float(AUS_BEAR_BITE), Way, Bear);
		}
		// A bumper in the ribs hurts both.
		if (bDriving && Bear->Health() > 0 && Gap.Size2D() < 60)
		{
			const double Closing = (Speed | -Gap.GetSafeNormal2D()) / 100;
			const double Hard = Closing > 2.8 ? aus_crash_severity(AUS_HIT_BEAR, Closing, 1000, 240, 0, bHeavy) : 0;
			if (Hard > 0 && Clock > NextBump)
			{
				NextBump = Clock + 0.6;
				Bear->Hurt(float(Hard) * 150, Speed.GetSafeNormal2D(), Who);
				Bear->Shove(Speed * 0.7);
				if (IAusterityVehicle* Car = Cast<IAusterityVehicle>(Who)) Car->ApplyImpact(Is, -Speed, float(Hard) * 0.3f);
				UAusterityEvents::Send(this, TEXT("impact"), TEXT("body"), Closing, Is, Who, Bear);
			}
		}
	}
	if (Pack.State.warned && !bWarned)
	{
		bWarned = true;
		AwayKit::Toast(this, TEXT("Urși!   /   7  Bow   ·   8  Bear spray"), 5);
	}
	Threats();

	const IAusterityPerson* Person = Cast<IAusterityPerson>(Who);
	const bool bDown = Person && Person->IsDown();
	if (bDown && !bWasDown && Pack.State.hunters)
	{
		// No fine and no stars. The mountain men come with whistles and lamps.
		Pack.Rescue();
		Excused = Clock + 9;
		AwayKit::Cue(this, TEXT("whistle"));
		AwayKit::Toast(this, TEXT("Salvamont drove the bears off   /   7  Bow   ·   8  Bear spray"), 5);
	}
	bWasDown = bDown;
}

/** Marks round the middle of the view: which way they come from, and how close. */
void AAusterityMountain::Threats() const
{
	TArray<FAwayThreat> Out;
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	const AActor* Who = AwayKit::Traveller(this);
	if (Player && Who)
		for (int32 I = 0; I < int32(AUS_BEAR_PACK); I++)
		{
			const AusBearState& State = Pack.Bears[I];
			if (!State.awake || State.dead || !Bears[I] || (State.mood != AUS_BEAR_WARN && State.mood != AUS_BEAR_CHARGE)) continue;
			const FVector To = Bears[I]->GetActorLocation() - Who->GetActorLocation();
			Out.Add({ float(FRotator::NormalizeAxis(To.Rotation().Yaw - Player->GetControlRotation().Yaw)), float(FMath::Clamp(1.15 - To.Size2D() / 5600, 0.25, 1.0)), State.mood == AUS_BEAR_CHARGE });
		}
	AwayBoard::Threats(this, Out);
}

void AAusterityMountain::OnFlare(const FAusterityEvent& Event)
{
	if (!bInside || Event.Id != TEXT("flareBloom")) return;
	for (int32 I = 0; I < int32(AUS_BEAR_PACK); I++)
	{
		if (!Pack.Bears[I].awake || !Bears[I]) continue;
		const double Gap = FVector::Dist(Bears[I]->GetActorLocation(), Event.Location) / 1150;
		if (Gap > 1) continue;
		Bears[I]->Stun(1.3f + 2.9f * float(1 - Gap));
		Pack.Scare(I);
	}
}

void AAusterityMountain::Report(const TCHAR* Medal, int32 SoFar) const { UAusterityEvents::Send(this, TEXT("feat"), Medal, SoFar); }
