#include "AusterityNight.h"

#include "Algo/Count.h"
#include "AusterityAxes.h"
#include "AusterityControls.h"
#include "AusterityEvents.h"
#include "AusterityLife.h"
#include "AusterityLog.h"
#include "AusterityPlan.h"
#include "AusteritySave.h"
#include "AusterityStory.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "LifeData.h"

using StoryJson::Child;
using StoryJson::Children;
using StoryJson::Number;
using StoryJson::String;

namespace
{
	using EShape = AAusterityStoryProp::EShape;
	const TCHAR* const SaveSection = TEXT("night");
	const TMap<FName, double> Reaches = { { TEXT("fight"), 6.35 }, { TEXT("gallery"), 6 }, { TEXT("circuit"), 12.5 }, { TEXT("heist"), 10 } };
	const TMap<FName, int32> Prizes = { { TEXT("fight"), AUS_PRIZE_BOUT }, { TEXT("heist"), 180 }, { TEXT("gallery"), 72 }, { TEXT("circuit"), 210 } };
	/** The van is safe this many metres from the steelworks, once the stars are gone. */
	constexpr double Clearance = 650;
	constexpr int32 MinistryVan = 31;
	/** Loudspeakers of each bank: metres to the right and up. */
	const TArray<TArray<FVector2D>> Layouts = {
		{ { 0, 1.6 }, { 3.3, 2.45 }, { -3.3, 2.45 } },
		{ { -5.7, 2.4 }, { -2.8, 1.42 }, { 0, 2.82 }, { 2.8, 1.42 }, { 5.7, 2.4 } },
		{ { 0, 3.2 }, { -2.5, 2.1 }, { 2.5, 2.1 }, { -4.7, 3.7 }, { 4.7, 3.7 }, { -6.9, 1.35 }, { 6.9, 1.35 } },
	};
	const FName Boxers[] = { TEXT("doru"), TEXT("vera"), TEXT("anton") };
	const FLinearColor Dark(0.03f, 0.03f, 0.035f), Neon(0.9f, 0.1f, 0.45f), Green(0.05f, 0.8f, 0.3f);
}

void AAusterityLamp::Build(int32 InIndex)
{
	Index = InIndex;
	Part(EShape::Box, FVector(14, 0, 0), FVector(44, 78, 96), Dark, FRotator::ZeroRotator, true);
	Part(EShape::Cylinder, FVector(-10, 0, -16), FVector(56, 56, 8), FLinearColor(0.15f, 0.15f, 0.17f), FRotator(90, 0, 0));
	Shine(Part(EShape::Sphere, FVector(-14, 0, -16), FVector(20, 20, 20), Neon), Neon, 6);
	Part(EShape::Cylinder, FVector(-10, 0, 30), FVector(26, 26, 8), FLinearColor(0.2f, 0.2f, 0.22f), FRotator(90, 0, 0));
	Glow(FVector(-60, 0, 0), Neon, 700, 500);
	// Generous, like the original: a shot within a metre counts.
	UStaticMeshComponent* Shell = Part(EShape::Sphere, FVector::ZeroVector, FVector(190, 190, 190), Dark);
	Shell->SetVisibility(false);
	Shell->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Shell->SetCollisionObjectType(ECC_WorldDynamic);
	Shell->SetCollisionResponseToAllChannels(ECR_Ignore);
	Shell->SetCollisionResponseToChannel(ECC_GameTraceChannel3, ECR_Block);
}

void AAusterityLamp::Light()
{
	bLit = true;
	Shine(Part(EShape::Sphere, FVector(-14, 0, -16), FVector(34, 34, 34), Neon), FLinearColor(0.1f, 1.f, 0.9f), 9);
	Glow(FVector(-60, 0, 0), FLinearColor(0.1f, 1.f, 0.9f), 5000, 900);
	SetActorEnableCollision(false);
}

UAusterityNight* UAusterityNight::Get(const UObject* Context)
{
	const UWorld* World = Context ? Context->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UAusterityNight>() : nullptr;
}

TStatId UAusterityNight::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UAusterityNight, STATGROUP_Tickables); }
UAusterityLife* UAusterityNight::Life() const { return UAusterityLife::Get(this); }
UAusterityStory* UAusterityNight::Story() const { return UAusterityStory::Get(this); }
double UAusterityNight::Metres(const FVector& To) const { return FVector::Dist2D(StoryWorld::Where(this), To) / 100; }
void UAusterityNight::Toast(const FString& Text, float Seconds) const { StoryWorld::Toast(this, Text, Seconds); }
void UAusterityNight::Cue(const TCHAR* Id) const { StoryWorld::Cue(this, Id); }

FString UAusterityNight::ClockText(double Seconds)
{
	const int32 Ticks = FMath::RoundToInt32(Seconds * 100);
	return FString::Printf(TEXT("%d:%02d.%02d"), Ticks / 6000, Ticks / 100 % 60, Ticks % 100);
}

void UAusterityNight::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	UAusterityEvents* Events = UAusterityEvents::Get(this);
	if (!World.IsGameWorld() || !Events || !State()) return;
	for (const TSharedPtr<FJsonObject>& Json : Children(*FLifeData::Get().Root, TEXT("venues")))
	{
		FVenue& Next = Venues.AddDefaulted_GetRef();
		Next.Id = FName(String(*Json, TEXT("id")));
		Next.Title = String(*Json, TEXT("title"));
		Next.Site = String(*Json, TEXT("site"));
		Next.Sub = String(*Json, TEXT("sub"));
		Next.Style = Number(*Json, TEXT("style"));
		Next.Goal = FStoryPlaces::Pose(*Json);
		Next.Hero = FStoryPlaces::Pose(*Child(*Json, TEXT("hero")));
		Next.Car = FStoryPlaces::Pose(*Child(*Json, TEXT("car")));
		Next.bDriving = StoryJson::Flag(*Json, TEXT("driving"));
	}
	Lap = FStoryPlaces::Get().List(TEXT("lapGates"));
	for (const TCHAR* Name : { TEXT("night.track"), TEXT("night.cancel") }) Events->On(Name).AddUObject(this, &UAusterityNight::OnTrack);
	Events->On(TEXT("action")).AddUObject(this, &UAusterityNight::OnAction);
}

void UAusterityNight::Deinitialize()
{
	if (UAusterityEvents* Events = UAusterityEvents::Get(this))
		for (const TCHAR* Name : { TEXT("night.track"), TEXT("night.cancel"), TEXT("action") }) Events->On(Name).RemoveAll(this);
	Super::Deinitialize();
}

void UAusterityNight::Open(bool bCity)
{
	Put();
	Track(NAME_None);
	Quick = NAME_None;
	if (Lent.IsValid()) Lent->Destroy();
	if (!bCity) return Clear();
	Records.Reset();
	const UAusteritySave* Save = UAusteritySave::Get(this);
	if (const TSharedPtr<FJsonObject> Saved = Save ? Save->Section(EAusteritySlot::Profile, SaveSection) : nullptr)
		for (const FVenue& Each : Venues)
			if (const double Best = Number(*Saved, *Each.Id.ToString()); Best > 0 && Best < 1e5) Records.Add(Each.Id, Best);
	Build();
}

bool UAusterityNight::QuickStart(FName Id)
{
	const FVenue* At = Venue(Id);
	if (!At) return false;
	Story()->Stop();
	if (Lent.IsValid()) Lent->Destroy();
	Quick = Id;
	RetryUntil = 0;
	Life()->Visit(At->Hero, At->Car, At->Style, At->bDriving, [this, Id](AActor* Vehicle) {
		Lent = Vehicle;
		Track(Id);
		// There is nothing to walk to on the ring road and at the steelworks.
		if (Id == TEXT("circuit") || Id == TEXT("heist")) Begin(Id);
	});
	return true;
}

void UAusterityNight::Build()
{
	Clear();
	bOpen = true;
	for (const FVenue& Each : Venues)
	{
		const FName Id = Each.Id;
		if (Id == TEXT("circuit")) continue;
		AAusterityStoryPoint* Point = AAusterityStoryPoint::Spawn(GetWorld(), FName(TEXT("night:") + Id.ToString()), Each.Goal.At + FVector(0, 0, 110),
			[this, Id] { return IsActive() || StoryWorld::IsDriving(this) || UAusterityPlan::Get(this)->IsBusy() ? FString() : TEXT("Start ") + Venue(Id)->Title; }, [this, Id] {
				// The key that asks for another go reaches this place too.
				if (Life()->IsArriving()) return;
				if (!Quick.IsNone() && Now < RetryUntil) OnUse();
				else Begin(Id);
			});
		Point->Reach = Reaches[Id] * 100;
		Point->Priority = 8;
		Set.Add(Point);
	}
}

void UAusterityNight::Clear()
{
	for (AActor* Each : Set)
		if (Each) Each->Destroy();
	Set.Reset();
	for (const FFan& Fan : Fans)
		if (Fan.Body.IsValid()) Fan.Body->Destroy();
	Fans.Reset();
	DropWall();
	bOpen = false;
}

void UAusterityNight::OnTrack(const FAusterityEvent& Event)
{
	if (!bOpen) return;
	if (Event.Name == TEXT("night.cancel")) Cancel();
	else if (!IsActive()) Track(Event.Id);
}

void UAusterityNight::Track(FName Id)
{
	if (Id == Pinned || (!Id.IsNone() && !Venue(Id))) return;
	const FName Old = Pinned;
	Pinned = Id;
	if (!Old.IsNone()) UAusterityEvents::Send(this, TEXT("map.pin"), Old, 0);
	if (Id.IsNone()) return;
	Life()->Untrack();
	UAusterityPlan::Get(this)->Track(NAME_None);
	UAusterityEvents::Send(this, TEXT("map.pin"), Id, 1, Venue(Id)->Goal.At);
}

const UAusterityNight::FVenue* UAusterityNight::Near() const
{
	return Venues.FindByPredicate([this](const FVenue& Each) { return Metres(Each.Goal.At) < Reaches[Each.Id]; });
}

FString UAusterityNight::Blocked(const FVenue& At) const
{
	const bool bDriving = StoryWorld::IsDriving(this);
	if ((Story()->IsRunning() && Story()->IsRestricted()) || UAusterityPlan::Get(this)->IsBusy()) return TEXT("Finish the current mission first");
	if (State()->Stars()) return TEXT("Lose the patrols first");
	if (At.Id == TEXT("circuit"))
	{
		const AActor* Vehicle = State()->PlayerVehicle.Get();
		const IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(Vehicle);
		if (!Wheel) return TEXT("Bring a car to the gate");
		if (Wheel->VehicleStatus().Condition <= 0) return TEXT("Repair the car first");
		if (FMath::Abs(Wheel->VehicleStatus().SpeedKmh) > 9) return TEXT("Stop under the gate");
		if ((Vehicle->GetActorForwardVector() | FRotator(0, At.Goal.Yaw, 0).Vector()) < 0.5) return TEXT("Face west along the ring road");
	}
	else if (bDriving) return TEXT("Approach on foot");
	const IAusterityPerson* Body = Cast<IAusterityPerson>(StoryWorld::Player(this));
	return Body && Body->IsDown() ? TEXT("Wait for clear footing") : TEXT("");
}

void UAusterityNight::BindKeys()
{
	const APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	UAusterityControls* Controls = UAusterityControls::Get(this);
	UEnhancedInputComponent* Input = Controller ? Cast<UEnhancedInputComponent>(Controller->InputComponent) : nullptr;
	if (!Input || !Controls) return;
	bKeysBound = true;
	Input->BindAction(Controls->Action(TEXT("interact")), ETriggerEvent::Started, this, &UAusterityNight::OnUse);
	Input->BindActionValueLambda(Controls->Action(TEXT("cancel")), ETriggerEvent::Started, [this](const FInputActionValue&) { Cancel(); });
}

void UAusterityNight::OnUse()
{
	if (!bOpen || IsActive() || State()->HasPanel()) return;
	if (!Quick.IsNone() && Now < RetryUntil)
	{
		RetryUntil = 0;
		QuickStart(Quick);
	}
	else if (const FVenue* At = Near(); At && At->Id == TEXT("circuit") && StoryWorld::IsDriving(this)) Begin(At->Id);
}

bool UAusterityNight::Begin(FName Id)
{
	const FVenue* At = Venue(Id);
	if (!At || IsActive()) return false;
	if (const FString Why = Blocked(*At); !Why.IsEmpty())
	{
		Toast(Why);
		return false;
	}
	if (Id == TEXT("heist"))
	{
		// Beside the loading bay, facing the road.
		const FVector Bay = AusterityAxes::FromRef(-638.65, 0, -150);
		// Another go must not drop the new van on the roof of the old one.
		FCollisionQueryParams Except(SCENE_QUERY_STAT(LoadingBay), false);
		if (AActor* Old = Spent.Get(); Old && State()->PlayerVehicle != Old && FVector::Dist2D(Old->GetActorLocation(), Bay) < 1500)
		{
			Except.AddIgnoredActor(Old);
			Old->Destroy();
		}
		if (!GetWorld()->OverlapAnyTestByObjectType(Bay + FVector(0, 0, 120), FQuat::Identity, FCollisionObjectQueryParams(ECC_Vehicle), FCollisionShape::MakeBox(FVector(260, 105, 60)), Except))
			Prize = StoryWorld::SpawnCar(this, MinistryVan, FTransform(FRotator(0, 180, 0), Bay));
		if (!Prize.IsValid())
		{
			Toast(TEXT("Loading bay blocked   /   Try again when clear"));
			return false;
		}
		bSeated = false;
	}
	// The card about the last attempt goes.
	UAusterityEvents::Send(this, TEXT("verdict"));
	Track(NAME_None);
	UAusterityPlan::Get(this)->Track(NAME_None);
	Running = Id;
	Started = Now;
	if (Id == TEXT("fight"))
	{
		const IAusterityPerson* Body = Cast<IAusterityPerson>(StoryWorld::Player(this));
		OwnHealth = Body ? Body->Health() : 100;
		UAusterityEvents::Send(this, TEXT("player.equip"), TEXT("fists"), 1);
		UAusterityEvents::Send(this, TEXT("player.heal"), NAME_None, 100);
		aus_fight_init(&Mirror);
		AusEvents Events;
		aus_events_init(&Events);
		Ring = {};
		aus_bout_begin(&Ring, &Mirror, &Events);
		Owed = NextGuard = NextStep = NextCard = 0;
		Chain = 0;
		HearRing(Events);
		return true;
	}
	if (Id == TEXT("gallery"))
	{
		Wave = -1;
		Lit = 0;
		NextWave = 0;
		UAusterityEvents::Send(this, TEXT("player.equip"), TEXT("pulse"), 1);
		// Lamps are straight ahead, over the water.
		StoryWorld::PutOnFoot(this, StoryWorld::Where(this), 180);
		NextBank();
	}
	if (Id == TEXT("circuit"))
	{
		NextGate = 0;
		bLaunched = false;
		ShowArches();
	}
	Cue(TEXT("mission"));
	return true;
}

/** Everything an event has put in the street goes away with it. */
void UAusterityNight::Put()
{
	if (Running == TEXT("fight")) UAusterityEvents::Send(this, TEXT("player.heal"), NAME_None, OwnHealth);
	if (Opponent.IsValid())
	{
		// The last one down stays down for a while.
		if (Running == TEXT("fight") && Ring.health <= 0) Opponent->SetLifeSpan(8);
		else Opponent->Destroy();
	}
	Opponent.Reset();
	// The player may still sit in the van. It stays as an ordinary car.
	if (Prize.IsValid() && State() && State()->PlayerVehicle != Prize) Prize->SetLifeSpan(20);
	if (Prize.IsValid()) Spent = Prize;
	Prize.Reset();
	for (AAusterityLamp* Lamp : Bank)
		if (Lamp) Lamp->Destroy();
	Bank.Reset();
	for (AAusterityStoryProp* Arch : Arches)
		if (Arch) Arch->Destroy();
	Arches.Reset();
	Running = NAME_None;
}

void UAusterityNight::Cancel(const FString& Why)
{
	if (!IsActive()) return;
	Put();
	Toast(Why);
}

void UAusterityNight::Finish(bool bWon, const FString& Why)
{
	const FVenue Done = *Venue(Running);
	const double Seconds = Elapsed();
	Put();
	FString Detail = Why;
	if (bWon)
	{
		Wins++;
		const double Value = FMath::RoundToDouble(Seconds * 100) / 100, Old = Record(Done.Id);
		const bool bBest = Old <= 0 || Value < Old;
		if (bBest)
		{
			Records.Add(Done.Id, Value);
			if (UAusteritySave* Save = UAusteritySave::Get(this))
			{
				const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
				for (const TPair<FName, double>& Each : Records) Out->SetNumberField(Each.Key.ToString(), Each.Value);
				Save->SetSection(EAusteritySlot::Profile, SaveSection, Out);
				if (!Save->Flush(EAusteritySlot::Profile)) UE_LOG(LogAusterity, Error, TEXT("The night records were not written"));
			}
		}
		const int32 Lei = Prizes[Done.Id];
		State()->AddMoney(Lei, Done.Title);
		Detail = (bBest ? TEXT("New best   ·   ") : TEXT("Time   ·   ")) + ClockText(Seconds) + FString::Printf(TEXT("   ·   +%d lei"), Lei);
		if (Done.Id == TEXT("fight")) UAusterityEvents::Send(this, TEXT("feat"), TEXT("contender"));
		if (Done.Id == TEXT("circuit")) UAusterityEvents::Send(this, TEXT("feat"), TEXT("circuit"));
		if (Story()->IsRunning()) Story()->SaveSoon();
	}
	if (!Quick.IsNone()) RetryUntil = Now + 8;
	if (!Quick.IsNone()) Detail += TEXT("   /   {interact} to go again");
	FAusterityEvent Verdict;
	Verdict.Name = TEXT("verdict");
	Verdict.Id = bWon ? TEXT("won") : TEXT("lost");
	Verdict.Value = 8;
	Verdict.Text = StoryJson::Text(StoryJson::Make({ { TEXT("case"), bWon ? TEXT("After dark   /   Complete") : TEXT("After dark   /   Try again") }, { TEXT("title"), Done.Title }, { TEXT("detail"), Detail } }));
	UAusterityEvents::Send(this, Verdict);
	Cue(bWon ? TEXT("win") : TEXT("fail"));
}

// ---- The night shift ----

/** What the player's body reports: blows that landed on the rival, and how the rival's blows were met. */
void UAusterityNight::OnAction(const FAusterityEvent& Event)
{
	if (Event.Source != StoryWorld::Player(this)) return;
	if (Event.Id == TEXT("pulse") || Event.Id == TEXT("scatter") || Event.Id == TEXT("arc")) Weapon = Event.Id;
	if (Running != TEXT("fight")) return;
	if (Event.Id == TEXT("parry") || Event.Id == TEXT("ironGuard")) bParried = true;
	else if (Event.Id == TEXT("hurt")) bStruck = true;
	else if (Event.Target && Event.Target == Opponent.Get() && (Event.Id == TEXT("punch") || Event.Id == TEXT("heavy"))) Hit(Event.Id == TEXT("heavy"));
}

/** A third quick blow is the finisher. A strong one out of nowhere is a heavy. */
void UAusterityNight::Hit(bool bPowerful)
{
	Chain = Now - LastBlow < 1.15 ? Chain + 1 : 1;
	LastBlow = Now;
	const bool bFinish = bPowerful && Chain >= 3;
	Mirror.combo = FMath::Clamp(bFinish ? 3 : bPowerful ? 1 : Chain, 1, 3);
	Mirror.blow = Mirror.riposte > 0 ? AUS_BLOW_COUNTER : bFinish ? AUS_BLOW_FINISH : bPowerful ? AUS_BLOW_HEAVY : Chain == 2 ? AUS_BLOW_SECOND : AUS_BLOW_HIT;
	if (Chain >= 3 || bPowerful) Chain = 0;
	AusBlow Blow = {};
	AusEvents Events;
	aus_events_init(&Events);
	aus_bout_land(&Ring, &Mirror, &Blow, &Events);
	HearRing(Events);
}

/** A fresh opponent stands inside the circle, face to face. */
void UAusterityNight::StageRound(int32 Round)
{
	if (Opponent.IsValid()) Opponent->SetLifeSpan(0.6f);
	const FVector Middle = Venue(TEXT("fight"))->Goal.At, Here = StoryWorld::Where(this);
	const APawn* Pawn = StoryWorld::Player(this);
	const FVector In = FVector::Dist2D(Here, Middle) < 45 ? Pawn->GetActorForwardVector() : (Middle - Here).GetSafeNormal2D();
	FVector At = Here + In * 385;
	for (int32 I = 0; I < 12; I++)
	{
		const FVector Try = Here + In.RotateAngleAxis((I % 2 ? -1 : 1) * I * 15.5, FVector::UpVector) * 385;
		if (FVector::Dist2D(Try, Middle) > 680) continue;
		At = Try;
		break;
	}
	At.Z = StoryActors::Ground(GetWorld(), At).Get(At.Z);
	AActor* Body = StoryActors::SpawnPerson(GetWorld(), Boxers[FMath::Clamp(Round, 0, 2)], FTransform((Here - At).GetSafeNormal2D().Rotation(), At));
	// The ring keeps the score, so blows shake the body without wearing it down.
	StoryActors::Fill(Body, TEXT("bSparring"), TEXT("True"));
	// The Miliția looks the other way, also for the blow that ends the round.
	if (Body) Body->Tags.Add(TEXT("Sparring"));
	Opponent = Body;
	if (IAusterityPerson* Rival = Cast<IAusterityPerson>(Body)) Rival->LookAt(StoryWorld::Player(this));
	UAusterityEvents::Send(this, TEXT("action"), TEXT("bell"), 1, At);
}

void UAusterityNight::HearRing(const AusEvents& Events)
{
	IAusterityPerson* Rival = Cast<IAusterityPerson>(Opponent.Get());
	IAusterityPerson* Ilie = Cast<IAusterityPerson>(StoryWorld::Player(this));
	for (uint32 I = 0; I < Events.count; I++)
	{
		const AusEvent& Event = Events.items[I];
		switch (Event.kind)
		{
		case AUS_EV_ROUND: StageRound(Event.a); break;
		case AUS_EV_FOE_SWING:
			if (Rival) Rival->PlayGesture(Ring.heavy ? TEXT("overhand") : TEXT("punch"), Ring.swing_time);
			break;
		case AUS_EV_HURT:
		{
			// The mirror never guards. The real arms decide what comes through.
			bParried = bStruck = false;
			if (Ilie && Opponent.IsValid()) Ilie->Hurt(Event.value, (StoryWorld::Where(this) - Opponent->GetActorLocation()).GetSafeNormal2D(), Opponent.Get());
			if (bParried)
			{
				Ring.stunned = FMath::Max(Ring.stunned, 1.06);
				Ring.punch = Ring.guard = Ring.cover_until = Ring.braced_until = 0;
				Mirror.riposte = 0.9;
			}
			else if (!bStruck) Ring.cover_until = 0;
			break;
		}
		case AUS_EV_RIVAL_BLOCK:
			if (Rival) Rival->PlayGesture(TEXT("guard_hit"), 0.4f);
			UAusterityEvents::Send(this, TEXT("action"), TEXT("block"), 1, Opponent->GetActorLocation(), Opponent.Get());
			break;
		case AUS_EV_ROUND_OVER:
			UAusterityEvents::Send(this, TEXT("action"), TEXT("bell"), 1, StoryWorld::Where(this));
			if (Event.b && Rival && !Rival->IsDown())
			{
				StoryActors::Fill(Opponent.Get(), TEXT("bSparring"), TEXT("False"));
				Rival->Hurt(1000, (Opponent->GetActorLocation() - StoryWorld::Where(this)).GetSafeNormal2D(), StoryWorld::Player(this));
			}
			break;
		case AUS_EV_BOUT_END:
			if (Event.a == int32(AUS_BOUT_WON)) return Finish(true);
			if (Event.a == int32(AUS_BOUT_LOST)) return Finish(false, TEXT("Down for the count"));
			return Cancel(TEXT("You left the event"));
		default: break;
		}
		if (Running != TEXT("fight")) return;
		Rival = Cast<IAusterityPerson>(Opponent.Get());
	}
}

void UAusterityNight::TickRing(float Seconds)
{
	constexpr double Step = 1.0 / AUS_RULES_HZ;
	const FVector Middle = Venue(TEXT("fight"))->Goal.At;
	for (Owed = FMath::Min(Owed + Seconds, 0.25); Owed >= Step && Running == TEXT("fight"); Owed -= Step)
	{
		const IAusterityPerson* Ilie = Cast<IAusterityPerson>(StoryWorld::Player(this));
		IAusterityPerson* Rival = Cast<IAusterityPerson>(Opponent.Get());
		if (!Rival) return Cancel(TEXT("You left the event"));
		AusEvents Events;
		aus_events_init(&Events);
		AusFightInput Idle;
		aus_fight_input_init(&Idle);
		Idle.bout = 1 + Ring.live;
		aus_fight_step(&Mirror, &Idle, &Events, Step);
		if (Ilie) Mirror.health = Ilie->IsDown() ? 0 : FMath::Max(1.f, Ilie->Health());
		// Somebody without the sparring switch gives up in their own time.
		if (Rival->IsDown() && Ring.live) Ring.health = 0;

		const FVector Here = StoryWorld::Where(this), There = Opponent->GetActorLocation();
		const FVector Line = (There - Here).GetSafeNormal2D();
		AusBoutInput Input;
		aus_bout_input_init(&Input);
		Input.clear = 1;
		Input.left = StoryWorld::IsDriving(this) || State()->Stars() > 0;
		Input.distance = FVector::Dist2D(Here, There) / 100;
		Input.angle = FMath::Acos(FMath::Clamp(Line | StoryWorld::Player(this)->GetActorForwardVector(), -1.0, 1.0));
		Input.from_centre = FVector::Dist2D(Here, Middle) / 100;
		const double Before = Ring.punch;
		aus_bout_step(&Ring, &Mirror, &Input, &Events, Step);
		// The library may start a blow without saying so.
		bool bSaid = false;
		for (uint32 I = 0; I < Events.count; I++) bSaid |= Events.items[I].kind == AUS_EV_FOE_SWING;
		if (Before <= 0 && Ring.punch > 0 && !bSaid) Rival->PlayGesture(TEXT("punch"), Ring.swing_time);
		HearRing(Events);
	}
	IAusterityPerson* Rival = Cast<IAusterityPerson>(Opponent.Get());
	if (Running == TEXT("fight") && Now >= NextCard)
	{
		// The scoreboard. The interface takes it down when it stops coming.
		NextCard = Now + 0.05;
		static const TCHAR* const Names[] = { TEXT("Doru"), TEXT("Vera"), TEXT("Anton") };
		static const TCHAR* const Nicks[] = { TEXT("The Conductor"), TEXT("The Switch"), TEXT("The Foreman") };
		static const TMap<uint32, FName> Cues = { { AUS_HINT_RETURN, TEXT("return") }, { AUS_HINT_ROUND_WON, TEXT("won") }, { AUS_HINT_CANVAS, TEXT("canvas") },
			{ AUS_HINT_COUNTER, TEXT("counter") }, { AUS_HINT_GUARD, TEXT("guard") }, { AUS_HINT_COMBO, TEXT("combo") }, { AUS_HINT_BREAK, TEXT("break") } };
		const int32 Round = FMath::Clamp(int32(Ring.round), 0, 2);
		const IAusterityPerson* Ilie = Cast<IAusterityPerson>(StoryWorld::Player(this));
		FAusterityEvent Card;
		Card.Name = TEXT("bout");
		Card.Id = Cues.FindRef(Ring.hint);
		Card.Value = Ring.warning;
		Card.Text = StoryJson::Text(StoryJson::Make({ { TEXT("rival"), Names[Round] }, { TEXT("nick"), Nicks[Round] }, { TEXT("round"), Round + 1 }, { TEXT("clock"), Elapsed() },
			{ TEXT("own"), Ilie ? Ilie->Health() / 100 : 0.f }, { TEXT("theirs"), Ring.health_max > 0 ? FMath::Clamp(Ring.health / Ring.health_max, 0.0, 1.0) : 0.0 } }));
		UAusterityEvents::Send(this, Card);
	}
	if (Running != TEXT("fight") || !Rival || Rival->IsDown() || Now < NextStep) return;
	NextStep = Now + 0.08;
	const FVector There = Opponent->GetActorLocation();
	const FVector Way = (StoryWorld::Where(this) - There).GetSafeNormal2D().RotateAngleAxis(FMath::RadiansToDegrees(Ring.walk_turn), FVector::UpVector);
	if (Ring.walk_speed > 0.05) Rival->WalkTo(There + Way * FMath::Max(30.0, Ring.walk_speed * 45), Ring.walk_speed > 1.7);
	if (Ring.guard > 0.5 && Now > NextGuard && Ring.punch <= 0)
	{
		NextGuard = Now + 0.5;
		Rival->PlayGesture(TEXT("guard"), 0.55f);
	}
}

// ---- Motorcade ----

/** Three on each of the six stands. A few always shout, most of them after a good blow. */
void UAusterityNight::TickFans()
{
	const FVector Middle = Venue(TEXT("fight"))->Goal.At;
	const double Off = Metres(Middle);
	if (Off > 70)
	{
		for (const FFan& Fan : Fans)
			if (Fan.Body.IsValid()) Fan.Body->Destroy();
		return Fans.Reset();
	}
	static const int32 Stands[] = { 1, 3, 4, 5, 6, 7 };
	if (Off < 58 && Fans.Num() < 3 * UE_ARRAY_COUNT(Stands))
	{
		// One in a frame. Two rows of the original's five places, and other ones on each stand.
		const int32 Index = Fans.Num(), Stand = Index / 3, Place = (Stand * 2 + Index % 3 * 2) % 5 - 2;
		const double Yaw = Stands[Stand] * UE_DOUBLE_PI / 4, X = 1.33 * Place, Z = Place % 2 ? -11.6 : -10.64;
		FFan& Fan = Fans.AddDefaulted_GetRef();
		Fan.At = Middle + AusterityAxes::FromRef(X * FMath::Cos(Yaw) + Z * FMath::Sin(Yaw), Place % 2 ? 0.945 : 0.58, Z * FMath::Cos(Yaw) - X * FMath::Sin(Yaw));
		AActor* Body = StoryActors::SpawnPerson(GetWorld(), FName(*FString::Printf(TEXT("crowd-%d"), Index % 10)), FTransform((Middle - Fan.At).GetSafeNormal2D().Rotation(), Fan.At));
		if (IAusterityPerson* Person = Cast<IAusterityPerson>(Body)) Person->LookAt(StoryWorld::Player(this));
		Fan.Body = Body;
	}
	const IAusterityPerson* Rival = Cast<IAusterityPerson>(Opponent.Get());
	const bool bCheering = Running == TEXT("fight") && ((Rival && Rival->IsDown()) || Now - LastBlow < 0.6);
	for (int32 I = 0; I < Fans.Num(); I++)
	{
		IAusterityPerson* Person = Cast<IAusterityPerson>(Fans[I].Body.Get());
		if (!Person || Person->IsDown() || Now < Fans[I].Next || !(I % 4 == 0 || (bCheering && I % 3))) continue;
		Fans[I].Next = Now + FMath::FRandRange(2.2, 3.8);
		Person->PlayGesture(I % 2 ? TEXT("clap") : TEXT("cheer"), 2);
	}
}

void UAusterityNight::TickHeist()
{
	const IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(Prize.Get());
	if (!Wheel || Wheel->VehicleStatus().Condition <= 0) return Finish(false, TEXT("Van out of action"));
	const bool bDriving = StoryWorld::IsDriving(this), bInside = State()->PlayerVehicle == Prize;
	if (!bSeated)
	{
		if (bInside)
		{
			bSeated = true;
			State()->SetHeat(4);
			UAusterityEvents::Send(this, TEXT("feat"), TEXT("patrol"));
		}
		else if (bDriving || Metres(Prize->GetActorLocation()) > 55) Cancel(TEXT("You left the van behind"));
	}
	else if (!bInside) Finish(false, TEXT("Van abandoned"));
	else if (!State()->Stars() && Metres(Venue(TEXT("heist"))->Goal.At) >= Clearance) Finish(true);
}

// ---- Sound check ----

void UAusterityNight::NextBank()
{
	for (AAusterityLamp* Lamp : Bank)
		if (Lamp) Lamp->Destroy();
	Bank.Reset();
	NextWave = 0;
	if (++Wave == Layouts.Num()) return Finish(true);
	for (int32 I = 0; I < Layouts[Wave].Num(); I++)
	{
		AAusterityLamp* Lamp = GetWorld()->SpawnActor<AAusterityLamp>();
		Lamp->Build(I);
		Lamp->OnStruck = [this](AAusterityLamp* Which) { Struck(Which); };
		Bank.Add(Lamp);
	}
	TickGallery();
}

void UAusterityNight::Struck(AAusterityLamp* First)
{
	if (NextWave > 0) return;
	const auto Light = [this](AAusterityLamp* Lamp) {
		Lamp->Light();
		Lit++;
		Cue(TEXT("ping"));
	};
	Light(First);
	if (!Weapon.IsNone()) UAusterityEvents::Send(this, TEXT("feat"), Weapon);
	// The arc jumps to two more speakers close by.
	AAusterityLamp* Last = First;
	for (int32 Hop = 0; Weapon == TEXT("arc") && Hop < 2; Hop++)
	{
		AAusterityLamp* Next = nullptr;
		double Best = 570;
		for (AAusterityLamp* Lamp : Bank)
			if (const double Gap = FVector::Dist(Lamp->GetActorLocation(), Last->GetActorLocation()); !Lamp->bLit && Gap <= Best)
			{
				Best = Gap;
				Next = Lamp;
			}
		if (!Next) break;
		UAusterityEvents::Send(this, TEXT("action"), TEXT("shock"), 0.7, Next->GetActorLocation());
		Light(Next);
		Last = Next;
	}
	if (!Bank.ContainsByPredicate([](const AAusterityLamp* Lamp) { return !Lamp->bLit; })) NextWave = Now + 0.64;
}

void UAusterityNight::DropWall()
{
	if (Wall) Wall->Destroy();
	Wall = nullptr;
	for (AAusterityLamp* Lamp : Resting)
		if (Lamp) Lamp->Destroy();
	Resting.Reset();
}

/** The equaliser across the quay beats all evening, and higher with every speaker that is lit. */
void UAusterityNight::TickWall()
{
	const FVector Quay = Venue(TEXT("gallery"))->Goal.At, Ref = AusterityAxes::ToRef(Quay);
	const double Off = Metres(Quay);
	if (Off > 150) return DropWall();
	constexpr int32 Columns = 82, Rows = 26;
	constexpr double Wide = 1720, High = 508, Foot = 23;
	if (!Wall)
	{
		if (Off > 141) return;
		Wall = GetWorld()->SpawnActor<AAusterityStoryProp>(AusterityAxes::FromRef(Ref.X, 0, Ref.Z + 14.078), FRotator::ZeroRotator);
		if (!Wall) return;
		Wall->Part(EShape::Box, FVector(-3, 0, Foot + High / 2), FVector(6, Wide, High), FLinearColor(0.007f, 0.011f, 0.033f));
		const auto Many = [this](const FLinearColor& Colour, float Glow) {
			UInstancedStaticMeshComponent* Mesh = NewObject<UInstancedStaticMeshComponent>(Wall);
			Mesh->SetupAttachment(Wall->GetRootComponent());
			Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Mesh->SetCollisionProfileName(TEXT("NoCollision"));
			Mesh->SetCastShadow(false);
			Mesh->RegisterComponent();
			Wall->AddInstanceComponent(Mesh);
			AAusterityStoryProp::Shine(Mesh, Colour, Glow);
			return Mesh;
		};
		// Blue at the foot, pink at the top.
		Bars[0] = Many(FLinearColor(0.02f, 0.53f, 0.78f), 3);
		Bars[1] = Many(FLinearColor(0.48f, 0.28f, 0.6f), 3);
		Bars[2] = Many(FLinearColor(0.95f, 0.03f, 0.41f), 3);
		for (const auto& Band : Bars)
			for (int32 I = 0; I < Columns; I++) Band->AddInstance(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(0.001)));
		// Dark lines cut the bars into lamps.
		UInstancedStaticMeshComponent* Lines = Many(FLinearColor(0.007f, 0.011f, 0.033f), 0);
		for (int32 I = 1; I < Rows; I++) Lines->AddInstance(FTransform(FQuat::Identity, FVector(2.2, 0, Foot + High * I / Rows), FVector(0.01, Wide / 100, 0.04)));
		for (int32 I = 0; I < 5; I++)
		{
			AAusterityLamp* Lamp = GetWorld()->SpawnActor<AAusterityLamp>();
			if (!Lamp) break;
			Lamp->Build(I);
			// Nobody can hit or aim at one of these.
			Lamp->bLit = true;
			Lamp->SetActorEnableCollision(false);
			Resting.Add(Lamp);
		}
	}
	const bool bPlaying = Running == TEXT("gallery");
	for (int32 I = 0; I < Resting.Num(); I++)
	{
		if (Resting[I]->IsHidden() != bPlaying) Resting[I]->SetActorHiddenInGame(bPlaying);
		Resting[I]->SetActorLocationAndRotation(AusterityAxes::FromRef(Ref.X + (I - 2) * 3.49, 2.37 + 0.7 * FMath::Sin(Now * 1.58 + I * 1.3), Ref.Z + 11.86), FRotator(0, 180, 0));
	}
	if (Now < NextBeat) return;
	NextBeat = Now + 0.05;
	const double Share = bPlaying && Bank.Num() ? double(Algo::CountIf(Bank, [](const AAusterityLamp* Lamp) { return Lamp && Lamp->bLit; })) / Bank.Num() : 0;
	static const double Edges[] = { 0, 0.2, 0.4, 1 };
	TArray<FTransform> Next[3];
	for (int32 I = 0; I < Columns; I++)
	{
		const double X = double(I) / Columns;
		double Level = 0.24 + 0.21 * FMath::Sin(X * 14 + Now * 2) * FMath::Cos(Now * 0.93 + X * 6) + 0.047 * FMath::Sin(X * 47 - Now * 6) + 0.16 * FMath::Abs(FMath::Sin(X * 103 + Now * 3)) + 0.31 * Share;
		Level = FMath::Clamp(FMath::CeilToDouble(Level * Rows) / Rows, 1.0 / Rows, 1.0);
		for (int32 Band = 0; Band < 3; Band++)
		{
			const double Low = Edges[Band], Top = FMath::Clamp(Level, Low, Edges[Band + 1]);
			Next[Band].Emplace(FQuat::Identity, FVector(1, (X + 0.5 / Columns - 0.5) * Wide, Foot + High * (Low + Top) / 2), FVector(0.02, 0.15, FMath::Max(1e-3, (Top - Low) * High / 100)));
		}
	}
	for (int32 Band = 0; Band < 3; Band++)
		if (Bars[Band].IsValid()) Bars[Band]->BatchUpdateInstancesTransforms(0, Next[Band], false, true, true);
}

void UAusterityNight::TickGallery()
{
	if (Running != TEXT("gallery")) return;
	const FStoryPose& Quay = Venue(TEXT("gallery"))->Goal;
	if (StoryWorld::IsDriving(this) || State()->Stars() || Metres(Quay.At) > 8) return Cancel(TEXT("You left the event"));
	if (NextWave > 0 && Now > NextWave) return NextBank();
	const FVector Ref = AusterityAxes::ToRef(Quay.At);
	for (AAusterityLamp* Lamp : Bank)
	{
		const FVector2D& At = Layouts[Wave][Lamp->Index];
		Lamp->SetActorLocationAndRotation(AusterityAxes::FromRef(Ref.X + At.X + FMath::Sin(Now * 1.74 + Lamp->Index) * Wave * 0.31, At.Y + 0.23 * FMath::Cos(Now * 1.95 + Lamp->Index * 1.8), Ref.Z + 11.6 + Lamp->Index % 2 * 0.67),
			FRotator(0, 180, 0));
	}
}

// ---- Outer circuit ----

void UAusterityNight::ShowArches()
{
	for (AAusterityStoryProp* Arch : Arches)
		if (Arch) Arch->Destroy();
	Arches.Reset();
	for (int32 I = NextGate; I < FMath::Min(NextGate + 2, Lap.Num()); I++)
	{
		FVector Ground = Lap[I].At;
		Ground.Z = StoryActors::Ground(GetWorld(), Ground).Get(Ground.Z);
		AAusterityStoryProp* Arch = GetWorld()->SpawnActor<AAusterityStoryProp>(Ground, FRotator(0, Lap[I].Yaw, 0));
		for (const double Side : { -560.0, 560.0 })
		{
			AAusterityStoryProp::Shine(Arch->Part(EShape::Cylinder, FVector(0, Side, 230), FVector(14, 14, 460), Green), Green, I == NextGate ? 5 : 1.5f);
			Arch->Glow(FVector(-40, Side * 0.92, 320), Green, I == NextGate ? 3200 : 1100, 1500);
		}
		Arch->Part(EShape::Box, FVector(0, 0, 470), FVector(8, 1134, 70), Green * 0.3f);
		Arch->Sign(FString::Printf(TEXT("CENTURA  %02d / %d"), I + 1, Lap.Num()), FVector(-6, 0, 470), 180, 46, FColor::White);
		Arches.Add(Arch);
	}
}

void UAusterityNight::TickLap()
{
	const IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(State()->PlayerVehicle.Get());
	if (!Wheel) return Cancel();
	if (!bLaunched && FMath::Abs(Wheel->VehicleStatus().SpeedKmh) > 3)
	{
		bLaunched = true;
		Started = Now;
	}
	if (!bLaunched || Metres(Lap[NextGate].At) >= 11.5) return;
	if (++NextGate == Lap.Num()) return Finish(true);
	Cue(TEXT("ping"));
	ShowArches();
}

// ---- Every frame ----

void UAusterityNight::Tick(float Seconds)
{
	Super::Tick(Seconds);
	if (!bOpen) return;
	Now += Seconds;
	if (!bKeysBound) BindKeys();
	TickFans();
	TickWall();
	if (Running == TEXT("fight")) TickRing(Seconds);
	else if (Running == TEXT("heist")) TickHeist();
	else if (Running == TEXT("gallery")) TickGallery();
	else if (Running == TEXT("circuit")) TickLap();
	if (!Pinned.IsNone() && Quick.IsNone() && Metres(Venue(Pinned)->Goal.At) < 4) Track(NAME_None);
}

TOptional<FAusterityObjective> UAusterityNight::Status() const
{
	const FVenue* At = Venue(IsActive() ? Running : Pinned);
	const FVenue* Close = Near();
	if (!At && Close && !(Story()->IsRunning() && Story()->IsRestricted())) At = Close;
	if (!bOpen || !At) return {};
	FAusterityObjective Out;
	Out.Id = TEXT("night");
	Out.Act = At->Site;
	Out.Title = At->Title;
	Out.Hint = At->Sub;
	Out.bHasMarker = At != Close;
	Out.Marker = At->Goal.At;
	if (!IsActive())
	{
		if (At == Close) Out.Hint += At->Id == TEXT("circuit") ? (StoryWorld::IsDriving(this) ? TEXT(" Press E to start.") : TEXT(" Bring a car.")) : TEXT("");
		return Out;
	}
	if (Running == TEXT("circuit"))
	{
		Out.Act = FString::Printf(TEXT("Outer circuit   /   Gate %d of %d"), NextGate + 1, Lap.Num());
		Out.Title = FString::Printf(TEXT("%d:%04.1f"), int32(Elapsed()) / 60, FMath::Fmod(Elapsed(), 60.0));
		Out.Hint = bLaunched ? TEXT("Follow the green gates around the ring road.") : TEXT("Accelerate to start the clock.");
		Out.bHasMarker = true;
		Out.Marker = Lap[NextGate].At;
	}
	else if (Running == TEXT("heist"))
	{
		const double Gap = Metres(At->Goal.At);
		Out.Act = FString::Printf(TEXT("Motorcade   /   %d s"), int32(Elapsed()));
		Out.Title = bSeated ? TEXT("Lose the patrols") : TEXT("Take the van");
		Out.Hint = !bSeated ? FString(TEXT("Find the blue van by the steelworks. Press F."))
			: Gap < Clearance ? FString::Printf(TEXT("Get clear of the steelworks   ·   %d m to go"), FMath::CeilToInt32((Clearance - Gap) / 10) * 10)
							  : FString(TEXT("Keep the van and shake the Miliția."));
		Out.bHasMarker = !bSeated && Prize.IsValid();
		if (Prize.IsValid()) Out.Marker = Prize->GetActorLocation();
	}
	else if (Running == TEXT("fight"))
	{
		static const TCHAR* const Names[] = { TEXT("Doru  /  The Conductor"), TEXT("Vera  /  The Switch"), TEXT("Anton  /  The Foreman") };
		static const TCHAR* const Tips[] = { TEXT("Hold J for a three-hit combo."), TEXT("Break a guard with V."), TEXT("Time G to parry, then hit back.") };
		const int32 Round = FMath::Clamp(int32(Ring.round), 0, 2);
		Out.Act = FString::Printf(TEXT("The night shift   /   Round %d of 3"), Round + 1);
		Out.Title = Names[Round];
		switch (Ring.hint)
		{
		case AUS_HINT_RETURN: Out.Hint = TEXT("Return to the painted circle."); break;
		case AUS_HINT_ROUND_WON: Out.Hint = TEXT("Round won."); break;
		case AUS_HINT_CANVAS: Out.Hint = TEXT("On the canvas."); break;
		case AUS_HINT_COUNTER: Out.Hint = TEXT("Counter now!"); break;
		case AUS_HINT_GUARD: Out.Hint = TEXT("Guard now!"); break;
		case AUS_HINT_COMBO: Out.Hint = TEXT("J   /   Quick combo"); break;
		case AUS_HINT_BREAK: Out.Hint = TEXT("V   /   Break guard"); break;
		default: Out.Hint = Tips[Round]; break;
		}
		Out.Progress = Ring.health_max > 0 ? FMath::Clamp(Ring.health / Ring.health_max, 0.0, 1.0) : -1;
		Out.bHasMarker = false;
	}
	else
	{
		static const TCHAR* const Tips[] = { TEXT("Aim for the glowing cones."), TEXT("Try 3 to sweep the bank."), TEXT("Try 4 to link three speakers.") };
		Out.Act = FString::Printf(TEXT("Sound check   /   %d s"), int32(Elapsed()));
		Out.Title = FString::Printf(TEXT("%d / 15   ·   Bank %d"), Lit, Wave + 1);
		Out.Hint = NextWave > 0 ? (Wave == 2 ? TEXT("All channels live.") : TEXT("Bank clear.")) : Tips[FMath::Clamp(Wave, 0, 2)];
		Out.bHasMarker = false;
	}
	return Out;
}
