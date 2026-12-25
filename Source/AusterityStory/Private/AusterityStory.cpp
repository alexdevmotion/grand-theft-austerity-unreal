#include "AusterityStory.h"

#include "AusterityAxes.h"
#include "AusterityEvents.h"
#include "AusterityInterfaces.h"
#include "AusterityLife.h"
#include "AusterityMerits.h"
#include "AusterityNight.h"
#include "AusterityPlan.h"
#include "AusterityLog.h"
#include "AusteritySave.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "LifeData.h"
#include "StoryActors.h"
#include "StoryAfter.h"
#include "StoryCity.h"
#include "StoryGarage.h"
#include "StoryNetwork.h"
#include "StoryScript.h"
#include "StorySet.h"
#include "StoryWorld.h"

namespace
{
	const TCHAR* const SaveSection = TEXT("campaign");
	/** The office floor over the lobby. */
	constexpr double Upstairs = 510;
	constexpr float LineSeconds = 7.4f;
}

UAusterityStory* UAusterityStory::Get(const UObject* Context)
{
	const UWorld* World = Context ? Context->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UAusterityStory>() : nullptr;
}

TStatId UAusterityStory::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UAusterityStory, STATGROUP_Tickables); }
FName UAusterityStory::Stage() const { return FStoryScript::StageName(Rules.State.stage); }
UAusterityLife* UAusterityStory::Life() const { return UAusterityLife::Get(this); }

bool UAusterityStory::IsRestricted() const
{
	if (!bRunning) return false;
	switch (Rules.State.stage)
	{
	case AUS_STAGE_ESCAPE:
	case AUS_STAGE_EVADE:
	case AUS_STAGE_HOLD:
	case AUS_STAGE_GATE:
	case AUS_STAGE_DESK: return true;
	default: return Rules.State.upstairs == 1;
	}
}

void UAusterityStory::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	UAusterityEvents* Events = UAusterityEvents::Get(this);
	if (!World.IsGameWorld() || !Events || !State()) return;
	Events->On(TEXT("session.start")).AddUObject(this, &UAusterityStory::OnSession);
	Events->On(TEXT("session.request")).AddUObject(this, &UAusterityStory::OnSession);
	Events->On(TEXT("player.detained")).AddUObject(this, &UAusterityStory::OnDetained);
	State()->OnPanelAction.AddUObject(this, &UAusterityStory::OnPanelAction);
	State()->OnStars.AddUObject(this, &UAusterityStory::OnStars);
}

void UAusterityStory::Deinitialize()
{
	if (UAusterityEvents* Events = UAusterityEvents::Get(this))
		for (const TCHAR* Name : { TEXT("session.start"), TEXT("session.request"), TEXT("player.detained") }) Events->On(Name).RemoveAll(this);
	if (UAusterityState* Shared = State())
	{
		Shared->OnPanelAction.RemoveAll(this);
		Shared->OnStars.RemoveAll(this);
		// The state outlives the level. A paper left open would keep every later one shut.
		Shared->ClosePanel(TEXT("{\"result\":\"cancel\"}"));
		Shared->bPlayerLocked = false;
	}
	Super::Deinitialize();
}

void UAusterityStory::OnSession(const FAusterityEvent& Event)
{
	// A menu in the running level asks for "outing:line". The title loads the level again with "?Start=outing?Outing=line".
	const FString Id = Event.Id.ToString();
	FString Kind = Id, Route;
	if (!Id.Split(TEXT(":"), &Kind, &Route) && Event.Name == TEXT("session.start"))
		if (const TCHAR* Asked = GetWorld()->URL.GetOption(TEXT("Outing="), nullptr)) Route = Asked;

	const bool bCity = Kind != TEXT("title") && Kind != TEXT("course");
	UAusterityMerits::Get(this)->Open(bCity);
	UAusterityPlan* Plan = UAusterityPlan::Get(this);
	UAusterityNight* Night = UAusterityNight::Get(this);
	Plan->Open(bCity);
	Night->Open(bCity);
	if (Kind == TEXT("continue") && Continue()) return;
	if (Kind == TEXT("story") || Kind == TEXT("new") || Kind == TEXT("continue")) return Begin();
	Stop();
	// The state outlives a level, and with it the card of whatever was played before. The test course writes its own.
	if (Kind != TEXT("course")) State()->SetObjective(FAusterityObjective());
	if (Kind != TEXT("outing") && Kind != TEXT("job") && Kind != TEXT("night")) return;
	const FName Place(Route);
	if (Plan->QuickStart(Place) || Night->QuickStart(Place) || Life()->BeginOuting(Place)) return;
	// "outing" alone goes back to the last one.
	if (!Life()->ResumeOuting()) Life()->BeginOuting(TEXT("line"));
}

// ---- Starting, stopping and arriving ----

void UAusterityStory::Begin()
{
	Stop();
	const FStoryPlaces& Places = FStoryPlaces::Get();
	const FStoryPose Home = Places.Read(TEXT("story"), TEXT("hero"));
	Arrival.Start(this, Home.At, [this, Home] {
		Rules.Reset();
		Coda.Reset(false);
		Epilogue = 0;
		State()->SetMoney(FStoryScript::Get().StartingLei);
		State()->SetHeat(0);
		Yellow = StoryWorld::SpawnCar(this, 0, FStoryPlaces::Get().Read(TEXT("story"), TEXT("dacia")).Transform());
		State()->StoryVehicle = Yellow;
		Car = Yellow;
		BuildSet();
		StoryWorld::PutOnFoot(this, Home.At, Home.Yaw);
		Life()->Join(nullptr);
		Present(false);
	});
}

bool UAusterityStory::HasCheckpoint() const
{
	const UAusteritySave* Save = UAusteritySave::Get(this);
	return Save && Save->Section(EAusteritySlot::Campaign, SaveSection).IsValid();
}

bool UAusterityStory::Continue()
{
	const UAusteritySave* Save = UAusteritySave::Get(this);
	const TSharedPtr<FJsonObject> Saved = Save ? Save->Section(EAusteritySlot::Campaign, SaveSection) : nullptr;
	if (!Saved) return false;
	Stop();
	const TOptional<FTransform> Hero = StoryWorld::LoadPose(StoryJson::Child(*Saved, TEXT("hero")));
	const FVector At = Hero ? Hero->GetLocation() : FStoryPlaces::Get().Read(TEXT("story"), TEXT("hero")).At;
	Arrival.Start(this, At, [this, Saved] { Restore(*Saved); });
	return true;
}

void UAusterityStory::Stop()
{
	Arrival.Cancel();
	Life()->Stop();
	Notice.Reset();
	if (bRunning && State())
	{
		State()->ClosePanel(TEXT("{\"result\":\"cancel\"}"));
		State()->bPlayerLocked = false;
	}
	bRunning = bFlowing = bSaveDue = false;
	ClearSet();
	if (Yellow.IsValid()) Yellow->Destroy();
	if (Car.IsValid() && Car->GetOwner() == nullptr && Car != Yellow && Car->Tags.Contains(TEXT("StoryCar"))) Car->Destroy();
	Yellow.Reset();
	Car.Reset();
}

void UAusterityStory::BuildSet()
{
	ClearSet();
	UWorld* World = GetWorld();
	Set = World->SpawnActor<AAusterityCampaignSet>();
	Set->Build();
	After = World->SpawnActor<AAusterityAftermath>();
	Pipes = World->SpawnActor<AAusterityNetwork>();
	Favours = World->SpawnActor<AAusterityCity>();
	Yard = World->SpawnActor<AAusterityGarage>();
	Marker = AAusterityStoryPoint::Spawn(World, TEXT("objective"), FVector::ZeroVector,
		[this] {
			const uint32 Now = Rules.State.stage;
			if (StoryWorld::IsDriving(this) || State()->HasPanel()) return FString();
			if (Now == AUS_STAGE_LIFT && Favours && Favours->IsDark()) return FString(TEXT("The lift has no power. Take the stairs"));
			return FStoryScript::Get().Beat(Now, Rules.State.supply).Verb;
		},
		[this] { Use(); });
	Points.Add(Marker);

	const FStoryPlaces& Places = FStoryPlaces::Get();
	const TArray<FStoryPose> Kiosks = Places.List(TEXT("kiosks"));
	for (int32 I = 0; I < Kiosks.Num(); I++)
	{
		AAusterityStoryPoint* Point = AAusterityStoryPoint::Spawn(World, FName(TEXT("relay"), I + 1), Kiosks[I].At + FVector(0, 0, 110),
			[this, I] { return StoryWorld::IsDriving(this) || Rules.Took(I) ? FString() : FString(TEXT("Pirate the radio relay")); },
			[this, I] { TakeRelay(I); });
		Point->Reach = 330;
		Point->Priority = 40;
		Points.Add(Point);
	}
	for (const bool bUp : { false, true })
	{
		const FVector At = Places.Site(bUp ? TEXT("down") : TEXT("lift")).At + FVector(0, 0, 110 + (bUp ? Upstairs : 0));
		AAusterityStoryPoint* Point = AAusterityStoryPoint::Spawn(World, bUp ? TEXT("lift.up") : TEXT("lift.down"), At,
			[this, bUp] {
				const bool bHere = Rules.State.stage == AUS_STAGE_FREE && (Rules.State.upstairs == 1) == bUp;
				return !bHere ? FString() : FString(bUp ? TEXT("Lift to street") : TEXT("Lift to dispatch"));
			},
			[this] { RideLift(); });
		Point->Reach = 270;
		Point->Priority = 90;
		Points.Add(Point);
	}
	AAusterityStoryPoint* Screen = AAusterityStoryPoint::Spawn(World, TEXT("dispatch"), Places.Site(TEXT("desk")).At + FVector(-260, 0, Upstairs + 130),
		[this] { return FString(TEXT("Read the network screen")); }, [this] { ShowDispatch(); });
	Screen->Reach = 200;
	Screen->Priority = 20;
	Points.Add(Screen);

	const TArray<FStoryPose> Fountains = Places.List(TEXT("fountains"));
	for (int32 I = 0; I < Fountains.Num(); I++)
	{
		AAusterityStoryPoint* Point = AAusterityStoryPoint::Spawn(World, FName(TEXT("fountain"), I + 1), Fountains[I].At + FVector(0, 0, 100),
			[this] {
				const bool bWarm = Rules.State.stage == AUS_STAGE_FREE && Rules.State.supply == AUS_SUPPLY_CITY && !StoryWorld::IsDriving(this) && SipWait <= 0;
				return bWarm ? FString(TEXT("Warm up")) : FString();
			},
			// Two banks share each of the four fountains.
			[this, I] { WarmUp(I / 2 + 1); });
		Point->Priority = 30;
		Points.Add(Point);
	}
	bRunning = true;
}

void UAusterityStory::ClearSet()
{
	for (AActor* Point : Points)
		if (Point) Point->Destroy();
	Points.Reset();
	Marker = nullptr;
	if (Set) Set->Destroy();
	Set = nullptr;
	if (After) After->Destroy();
	After = nullptr;
	if (Pipes) Pipes->Destroy();
	Pipes = nullptr;
	if (Favours) Favours->Destroy();
	Favours = nullptr;
	if (Yard) Yard->Destroy();
	Yard = nullptr;
}

/** Everything the current stage shows, on starting it and on loading it. */
void UAusterityStory::Present(bool bLoaded)
{
	const FStoryBeat& Beat = FStoryScript::Get().Beat(Rules.State.stage, Rules.State.supply);
	Set->Show(Rules);
	Set->PlaceMeter(Rules.State.stage, StoryWorld::Player(this), Car.Get());
	PlaceMarker();
	UpdateObjective();
	UAusterityEvents::Send(this, TEXT("story.stage"), Stage());
	SayLine(Beat.Line);
	ShowAftermath();
	if (Favours) Favours->Enter(Rules.State.stage, false);
	if (Yard) Yard->Enter(Rules.State.stage, false);
	StoryWorld::Cue(this, TEXT("start"));
	if (bLoaded) UAusterityEvents::Send(this, TEXT("pursuit.calm"), NAME_None, 6);
	State()->bPlayerLocked = false;
}

// ---- Every frame ----

void UAusterityStory::Tick(float Seconds)
{
	Super::Tick(Seconds);
	if (Arrival.Tick(this, Seconds)) return;
	if (!bRunning) return;
	Trace(Seconds);

	LineLeft = FMath::Max(0.f, LineLeft - Seconds);
	SipWait = FMath::Max(0.f, SipWait - Seconds);
	LookAround();
	Apply(Rules.Step(Seconds));
	if (Rules.State.panel == AUS_PANEL_TUNER) State()->PanelDial = Rules.State.needle;

	if (Rules.State.stage == AUS_STAGE_FREE && !bFlowing)
	{
		const float Open = Rules.View().valve;
		State()->PanelDial = Open;
		Set->TurnWheel(Rules.State.supply == AUS_SUPPLY_BLOCK, Open);
		if (Open >= 1)
		{
			bFlowing = true;
			ShowAftermath();
			const FName Supply = Rules.State.supply == AUS_SUPPLY_BLOCK ? TEXT("block") : TEXT("city");
			UAusterityEvents::Send(this, TEXT("story.news"), Supply, 5.2);
			UAusterityEvents::Send(this, TEXT("water.rise"), NAME_None, 0, FStoryPlaces::Get().Read(TEXT("stations"), TEXT("landing")).At);
		}
	}
	PlayCoda(Seconds);
	if (bSaveDue && !bApplying) Checkpoint();
	if (Notice && !State()->HasPanel() && !StoryWorld::IsDriving(this))
	{
		Revision = 1;
		const FPlanArchive& Archive = UAusterityPlan::Get(this)->Archive;
		State()->OpenPanel(TEXT("accounting"), StoryJson::Text(StoryPanels::Accounting(Rules, Notice->Minutes, Notice->Fines, Archive.Annexes(), Archive.Tapes(), Revision)),
			FAusterityPanelResult());
		State()->bPlayerLocked = true;
		Notice.Reset();
	}

	// The gate opens to a car at 25 km/h.
	RamSpeed = FMath::Max(0.0, RamSpeed - Seconds * 30);
	if (StoryWorld::IsDriving(this))
		if (AActor* Vehicle = State()->PlayerVehicle.Get())
		{
			const IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(Vehicle);
			RamSpeed = FMath::Max(RamSpeed, Wheel ? FMath::Abs(Wheel->VehicleStatus().SpeedKmh) / 3.6 : 0);
			if (Rules.State.stage == AUS_STAGE_GATE)
			{
				const FBox Body = Vehicle->GetComponentsBoundingBox(false).ExpandBy(FVector(35, 35, 0));
				if (Set->Gate().Intersect(Body)) Ram(RamSpeed, Vehicle->GetVelocity());
			}
		}

	// Flat on the ground is an arrest too. Nobody is left lying in the street.
	const IAusterityPerson* Body = Cast<IAusterityPerson>(StoryWorld::Player(this));
	DownFor = Body && !StoryWorld::IsDriving(this) && Body->Health() <= 0 ? DownFor + Seconds : 0;
	if (DownFor > 2.5f)
	{
		DownFor = 0;
		Detained();
	}
	UpdateObjective();
}

/** The laundry, the bath and the queues follow the water. */
void UAusterityStory::ShowAftermath()
{
	if (!After) return;
	const bool bWater = Rules.State.stage == AUS_STAGE_FREE && bFlowing;
	const FName Supply = !bWater ? FName() : Rules.State.supply == AUS_SUPPLY_BLOCK ? FName(TEXT("block")) : FName(TEXT("city"));
	After->Set(Supply);
	if (Pipes) Pipes->Set(Supply);
}

/** Nothing points at it. The notice only says where home is. */
void UAusterityStory::Trace(float Seconds)
{
	static const bool bScripted = FCString::Strifind(FCommandLine::Get(), TEXT("-AusterityPlay=")) != nullptr;
	if (!bScripted || (TraceWait -= Seconds) > 0) return;
	TraceWait = 0.5f;
	const FVector Here = AusterityAxes::ToRef(StoryWorld::Where(this));
	const IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(State()->PlayerVehicle.Get());
	UE_LOG(LogAusterity, Display, TEXT("Story: at %.1f %.1f, %s, %d stars"), Here.X, Here.Z,
		Wheel ? *FString::Printf(TEXT("%.0f km/h, %.0f%%"), Wheel->VehicleStatus().SpeedKmh, Wheel->VehicleStatus().Condition) : TEXT("on foot"), State()->Stars());
}

void UAusterityStory::PlayCoda(float Seconds)
{
	Epilogue = FMath::Max(0.f, Epilogue - Seconds);
	if (Coda.IsDone() || Rules.State.stage != AUS_STAGE_FREE) return;
	const FVector Landing = FStoryPlaces::Get().Read(TEXT("stations"), TEXT("landing")).At;
	const FVector Door = Landing + AusterityAxes::FromRef(2.2, 0, 0);
	IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(Car.Get());
	FStoryCoda::FSeen Seen;
	Seen.bWater = bFlowing && State()->Stars() == 0;
	Seen.bOnFoot = !StoryWorld::IsDriving(this);
	Seen.PlayerToDoor = FVector::Dist2D(StoryWorld::Where(this), Door) / 100;
	if (Wheel)
	{
		const FAusterityVehicleStatus Status = Wheel->VehicleStatus();
		Seen.bEngineOn = Status.bEngineOn;
		Seen.SpeedKmh = FMath::Abs(Status.SpeedKmh);
		Seen.CarToDoor = FVector::Dist2D(Car->GetActorLocation(), Door) / 100;
	}
	switch (Coda.Tick(Seconds, Seen))
	{
	case FStoryCoda::EBeat::Parked:
		if (Seen.bOnFoot) Wheel->SetEngine(false);
		UAusterityEvents::Send(this, TEXT("vehicle.cooling"), NAME_None, 40, Car->GetActorLocation(), Car.Get());
		UAusterityEvents::Send(this, TEXT("pursuit.calm"), NAME_None, 60);
		break;
	case FStoryCoda::EBeat::Water:
	{
		UAusterityEvents::Send(this, TEXT("water.rise"), NAME_None, 0, Landing);
		FAusterityLine Line = FStoryScript::Get().Water;
		Line.SpeakerActor = Set->OpenWindow(true);
		SayLine(Line);
		break;
	}
	case FStoryCoda::EBeat::Shut:
	{
		FAusterityLine Line = FStoryScript::Get().Shut;
		Line.SpeakerActor = Set->OpenWindow(false);
		SayLine(Line);
		Epilogue = 10;
		bSaveDue = true;
		break;
	}
	default: break;
	}
}

void UAusterityStory::LookAround()
{
	AusStoryWorld& Seen = Rules.World;
	Seen.driving = StoryWorld::IsDriving(this) ? 1 : 0;
	Seen.in_transfer = 0;
	Seen.at_marker = 0;
	Seen.at_lift = 0;
	Seen.stars = State()->Stars();
	Seen.ministry_distance = Metres(TEXT("brief"));
	Seen.tower_distance = Metres(TEXT("tower"));
	const IAusterityPerson* Body = Cast<IAusterityPerson>(StoryWorld::Player(this));
	Seen.health = Body ? Body->Health() : 100;
	if (AActor* Vehicle = State()->PlayerVehicle.Get(); Vehicle && Vehicle != Car)
	{
		Car = Vehicle;
		if (Set) Set->PlaceMeter(Rules.State.stage, StoryWorld::Player(this), Vehicle);
	}
}

// ---- What the rules decided ----

void UAusterityStory::Apply(const TArray<AusEvent>& Events)
{
	if (Events.IsEmpty()) return;
	const FStoryScript& Script = FStoryScript::Get();
	const TSharedPtr<FJsonObject> Slips = StoryJson::Child(*Script.Root, TEXT("receipts"));
	{
		TGuardValue<bool> Applying(bApplying, true);
		for (const AusEvent& Event : Events)
		{
			switch (Event.kind)
			{
			case AUS_EV_STAGE: EnterStage(Event.a, Event.b); break;
			case AUS_EV_PAY: State()->AddMoney(Event.a, Script.Beat(Rules.State.stage, Rules.State.supply).Payer); break;
			case AUS_EV_STARS: State()->SetHeat(Event.a); break;
			case AUS_EV_CALM: UAusterityEvents::Send(this, TEXT("pursuit.calm"), NAME_None, Event.value); break;
			case AUS_EV_LINE:
				switch (Event.a)
				{
				case AUS_LINE_ON_AIR: if (Script.OnAir.IsValidIndex(Event.b)) SayLine(Script.OnAir[Event.b]); break;
				case AUS_LINE_DETAINED: SayLine(Script.Retry); break;
				case AUS_LINE_SHARED: SayLine(Script.Shared); break;
				default: SayLine(Script.Beat(Rules.State.stage, Rules.State.supply).Line);
				}
				break;
			case AUS_EV_SAVE: bSaveDue = true; break;
			case AUS_EV_PANEL: OpenPanel(Event.a); break;
			case AUS_EV_PANEL_DONE:
				State()->bPlayerLocked = false;
				State()->ClosePanel(StoryJson::Text(StoryJson::Make({ { TEXT("result"), Answer.IsEmpty() ? TEXT("cancel") : *Answer } })));
				if (Event.a == AUS_PANEL_PIPES) UAusterityEvents::Send(this, TEXT("pipes.floor"), FName(*FString::FromInt(FMath::Min(Rules.State.floor + 1, 3u))), 0);
				break;
			case AUS_EV_WRONG_SERIAL:
			{
				const TArray<TSharedPtr<FJsonObject>> Refusals = StoryJson::Children(*Script.Root, TEXT("rejections"));
				const int32 Which = Event.a == 0 ? 0 : 1;
				if (Refusals.IsValidIndex(Which))
				{
					Reply.Message = StoryJson::String(*Refusals[Which], TEXT("text"));
					Reply.English = StoryJson::String(*Refusals[Which], TEXT("english"));
				}
				Reply.bBad = true;
				Reply.Struck[FMath::Clamp(Event.a, 0, 2)] = true;
				StoryWorld::Cue(this, TEXT("fail"));
				break;
			}
			case AUS_EV_PIPE:
			{
				Reply.Side = Event.a;
				Reply.bKnockOk = Event.b == 1;
				Reply.Sequence++;
				Reply.Message.Empty();
				Reply.English.Empty();
				// Rules have already moved on when the knock finished a floor.
				const bool bFinished = Events.ContainsByPredicate([](const AusEvent& Other) { return Other.kind == AUS_EV_FLOOR; });
				UAusterityEvents::Send(this, TEXT("pipes.tap"), Event.a ? TEXT("right") : TEXT("left"), Rules.State.floor + (bFinished ? 0 : 1), StoryWorld::Where(this));
				if (!Reply.bKnockOk)
					if (const TSharedPtr<FJsonObject> Risers = StoryJson::Child(*Script.Root, TEXT("risers")))
						if (const TSharedPtr<FJsonObject> Wrong = StoryJson::Child(*Risers, TEXT("wrong")))
						{
							Reply.Message = StoryJson::String(*Wrong, TEXT("text"));
							Reply.English = StoryJson::String(*Wrong, TEXT("english"));
							Reply.bBad = true;
						}
				break;
			}
			case AUS_EV_FLOOR:
				UAusterityEvents::Send(this, TEXT("pipes.floor"), FName(*FString::FromInt(Event.a + 1)), 0);
				if (Event.a + 1 < int32(AUS_FLOOR_COUNT))
				{
					StoryWorld::Cue(this, TEXT("pipeReply"));
					UAusterityEvents::Send(this, TEXT("pipes.floor"), FName(*FString::FromInt(Event.a + 2)), 1);
				}
				break;
			case AUS_EV_FEED:
				Reply.Message.Empty();
				Reply.English.Empty();
				StoryWorld::Cue(this, TEXT("ping"));
				break;
			case AUS_EV_OFF_BAND:
				Reply.Message = TEXT("Purici pe tot ecranul. Mai încearcă.");
				Reply.English = TEXT("Off frequency");
				Reply.bBad = true;
				StoryWorld::Cue(this, TEXT("partMiss"));
				StoryWorld::Toast(this, TEXT("Off frequency"), 0.7f);
				break;
			case AUS_EV_RELAY:
				Set->Show(Rules);
				StoryWorld::Cue(this, TEXT("ping"));
				StoryWorld::Toast(this, Event.b == 6 ? FString(TEXT("Airwaves liberated  /  6 of 6")) : FString::Printf(TEXT("Relay pirated  /  %d of 6"), Event.b));
				UAusterityEvents::Send(this, TEXT("story.relay"), FName(*FString::FromInt(Event.a)), Event.b);
				break;
			case AUS_EV_SHARED:
				if (Slips) StoryWorld::Receipt(this, StoryJson::Child(*Slips, TEXT("redone")), 12);
				Set->Show(Rules);
				ShowAftermath();
				StoryWorld::Cue(this, TEXT("waterOn"));
				UAusterityEvents::Send(this, TEXT("story.ending"), TEXT("city"), 1);
				break;
			case AUS_EV_SPRINT:
				if (IAusterityPlayerBody* Body = Cast<IAusterityPlayerBody>(StoryWorld::Player(this))) Body->Warm(Event.value);
				UAusterityEvents::Send(this, TEXT("player.warm"), NAME_None, Event.value);
				break;
			case AUS_EV_FINE:
				StoryWorld::Cue(this, TEXT("arrest"));
				StoryWorld::Toast(this, TEXT("Detained   /   The neighbours paid your fine"), 4);
				if (Slips)
				{
					const TArray<TSharedPtr<FJsonObject>> Fines = StoryJson::Children(*Slips, TEXT("fines"));
					if (!Fines.IsEmpty()) StoryWorld::Receipt(this, Fines[FMath::Clamp(Event.a - 1, 0, Fines.Num() - 1)], 9);
				}
				break;
			case AUS_EV_ACCOUNTS: Notice = FNotice{ Event.a, Event.b }; break;
			case AUS_EV_LIFT:
			{
				const FStoryPose Exit = FStoryPlaces::Get().Site(Event.a ? TEXT("down") : TEXT("lift"));
				StoryWorld::Fade(this, 0.9f);
				StoryWorld::PutOnFoot(this, Exit.At + FVector(0, 0, Event.a ? Upstairs : 0), AusterityAxes::YawFromRef(Event.a ? -UE_HALF_PI : UE_HALF_PI));
				StoryWorld::Cue(this, TEXT("door"));
				break;
			}
			default: break;
			}
		}
	}
	if (State()->HasPanel() && Rules.State.panel >= 0 && !Events.ContainsByPredicate([](const AusEvent& Event) { return Event.kind == AUS_EV_PANEL; }))
		RefreshPanel();
	Answer.Empty();
	if (bSaveDue) Checkpoint();
}

void UAusterityStory::EnterStage(uint32 Old, uint32 Next)
{
	const FStoryScript& Script = FStoryScript::Get();
	const TSharedPtr<FJsonObject> Slips = StoryJson::Child(*Script.Root, TEXT("receipts"));
	const uint32 Supply = Rules.State.supply;
	UE_LOG(LogAusterity, Display, TEXT("Story: %s -> %s"), *FStoryScript::StageName(Old).ToString(), *Stage().ToString());
	if (Old == AUS_STAGE_METER) StoryWorld::Cue(this, TEXT("seal"));
	Set->Show(Rules);
	Set->PlaceMeter(Next, StoryWorld::Player(this), Car.Get());
	PlaceMarker();
	UpdateObjective();
	if (Favours) Favours->Enter(Next, true);
	if (Yard) Yard->Enter(Next, true);
	if (Script.Beat(Next, Supply).Act != Script.Beat(Old, 0).Act && Next != AUS_STAGE_FREE)
		UAusterityEvents::Send(this, TEXT("story.act"), FName(*FString::FromInt(Script.Beat(Next, Supply).Act + 1)));
	UAusterityEvents::Send(this, TEXT("story.stage"), Stage());
	StoryWorld::Cue(this, Next == AUS_STAGE_FREE ? TEXT("waterOn") : Next == AUS_STAGE_TOWER ? TEXT("pipeVote") : TEXT("mission"));
	if (Next == AUS_STAGE_NICU && Slips) StoryWorld::Receipt(this, StoryJson::Child(*Slips, TEXT("overleaf")), 12);
	if (Next == AUS_STAGE_TOWER) StoryWorld::Toast(this, TEXT("Scara B   /   32 de semnături, 31 de locatari"), 4.5f);
	if (Next == AUS_STAGE_GATE) StoryWorld::Toast(this, TEXT("Bazinul de protocol  /  Transmis în direct"));
	if (Next == AUS_STAGE_DESK) StoryWorld::Toast(this, TEXT("Etajul 01  /  Dispecerat termic"));
	if (Next == AUS_STAGE_FREE)
	{
		bFlowing = false;
		UAusterityEvents::Send(this, TEXT("story.ending"), Supply == AUS_SUPPLY_BLOCK ? TEXT("block") : TEXT("city"));
	}
	Reply = FStoryPanelReply();
	bSaveDue = true;
}

void UAusterityStory::OnStars(int32 Stars, bool bSearching)
{
	static int32 Last = 0;
	const int32 Before = Last;
	Last = Stars;
	// Radio Bloc comments, but never over somebody with something to say.
	if (!bRunning || bApplying || LineLeft > 0 || Stars == Before) return;
	const TArray<FAusterityLine>& Reports = FStoryScript::Get().Heat;
	if (Reports.IsValidIndex(Stars)) State()->Say(Reports[Stars]);
}

void UAusterityStory::OnDetained(const FAusterityEvent&) { Detained(); }

void UAusterityStory::Detained()
{
	if (!bRunning || Rules.State.upstairs) return;
	LookAround();
	const FVector Here = StoryWorld::Footing(this, StoryWorld::Where(this));
	const APawn* Pawn = StoryWorld::Player(this);
	StoryWorld::PutOnFoot(this, Here, Pawn ? Pawn->GetActorRotation().Yaw : 0);
	UAusterityEvents::Send(this, TEXT("pursuit.calm"), TEXT("detained"), 9);
	Apply(Rules.Act(AUS_ACT_DETAINED));
}

// ---- What the player did ----

void UAusterityStory::Use()
{
	if (!bRunning || State()->HasPanel()) return;
	LookAround();
	if (Rules.State.stage == AUS_STAGE_LOAD)
	{
		// E belongs to the marker, so it means the story's car even when another one is closer.
		if (IAusterityPlayerBody* Body = Cast<IAusterityPlayerBody>(StoryWorld::Player(this))) Body->Board(Yellow.Get());
		else StoryWorld::PutInCar(this, Yellow.Get());
		return;
	}
	if (Rules.State.stage == AUS_STAGE_LIFT && Favours && Favours->IsDark())
		return Favours->Climb([this] {
			LookAround();
			// Unless he was fetched off the stairs.
			Rules.World.at_marker = Metres(TEXT("lift")) < 6;
			Apply(Rules.Act(AUS_ACT_USE));
			if (bRunning) Rules.World.at_marker = 0;
		});
	Rules.World.at_marker = 1;
	Apply(Rules.Act(AUS_ACT_USE));
	if (bRunning) Rules.World.at_marker = 0;
}

void UAusterityStory::Ram(double MetresPerSecond, const FVector& Velocity)
{
	if (Rules.State.stage != AUS_STAGE_GATE || MetresPerSecond < AUS_GATE_SPEED) return;
	LookAround();
	const TArray<AusEvent> Events = Rules.Act(AUS_ACT_RAM_GATE, 0, MetresPerSecond);
	if (Events.IsEmpty()) return;
	// Take the pieces before the stage hides the gate.
	Set->BreakGate(Velocity.GetSafeNormal() * MetresPerSecond * 100);
	UAusterityEvents::Send(this, TEXT("impact"), TEXT("metal"), MetresPerSecond, Set->Gate().GetCenter(), State()->PlayerVehicle.Get());
	Apply(Events);
}

void UAusterityStory::TakeRelay(int32 Relay)
{
	LookAround();
	Apply(Rules.Act(AUS_ACT_RELAY, Relay));
}

void UAusterityStory::RideLift()
{
	LookAround();
	Rules.World.at_lift = 1;
	Apply(Rules.Act(AUS_ACT_LIFT));
}

void UAusterityStory::WarmUp(int32 Fountain)
{
	if (SipWait > 0) return;
	const TArray<AusEvent> Events = Rules.Act(AUS_ACT_WARM, Fountain);
	if (Events.IsEmpty()) return;
	SipWait = 3.2f;
	StoryWorld::Toast(this, FString::Printf(TEXT("Warm   /   %d s of sprint"), FMath::RoundToInt32(Events[0].value)));
	Apply(Events);
	if (!Fountain) return;
	StoryWorld::Cue(this, TEXT("well"));
	SayLine(FLifeData::Get().Line(TEXT("Ilie|Au dat drumul și la fântâni. Mâine vin cu covorul.")));
}

void UAusterityStory::Share() { Apply(Rules.Act(AUS_ACT_SHARE)); }

void UAusterityStory::ShowDispatch()
{
	if (!bRunning || State()->HasPanel()) return;
	Revision = 1;
	State()->OpenPanel(TEXT("dispatch"), StoryJson::Text(StoryPanels::Dispatch(Rules, Revision, Pipes ? Pipes->News() : FStoryNetworkNews())), FAusterityPanelResult());
	State()->bPlayerLocked = true;
}

// ---- Panels ----

void UAusterityStory::OpenPanel(int32 Panel)
{
	Reply = FStoryPanelReply();
	Revision = 1;
	State()->PanelDial = 0;
	State()->bPlayerLocked = true;
	State()->OpenPanel(StoryPanels::Name(Panel), StoryJson::Text(StoryPanels::Campaign(Rules, Reply, Revision)), FAusterityPanelResult());
	if (Panel == AUS_PANEL_TUNER) StoryWorld::Cue(this, TEXT("tune"));
	else if (Panel == AUS_PANEL_PIPES) UAusterityEvents::Send(this, TEXT("pipes.floor"), FName(*FString::FromInt(Rules.State.floor + 1)), 1);
	else StoryWorld::Cue(this, TEXT("paper"));
}

void UAusterityStory::RefreshPanel()
{
	State()->UpdatePanel(StoryJson::Text(StoryPanels::Campaign(Rules, Reply, ++Revision)));
}

void UAusterityStory::OnPanelAction(FName Panel, const FString& ActionJson)
{
	if (!bRunning) return;
	const TSharedPtr<FJsonObject> Action = StoryJson::Parse(ActionJson);
	if (!Action) return;
	const FString Act = StoryJson::String(*Action, TEXT("act")), Id = StoryJson::String(*Action, TEXT("id"));
	if (Panel == TEXT("accounting"))
	{
		if (Act == TEXT("choose")) AnswerNotice(Id);
		return;
	}
	if (Panel == TEXT("dispatch"))
	{
		State()->bPlayerLocked = false;
		State()->ClosePanel(TEXT("{\"result\":\"cancel\"}"));
		return;
	}
	if (Rules.State.panel < 0 || Panel != StoryPanels::Name(Rules.State.panel)) return;
	LookAround();
	if (Act == TEXT("cancel")) Apply(Rules.Act(AUS_ACT_LEAVE_PANEL));
	else if (Panel == TEXT("bill") && Id == TEXT("take"))
	{
		Answer = TEXT("take");
		StoryWorld::Cue(this, TEXT("stamp"));
		Apply(Rules.Act(AUS_ACT_TAKE_BILL));
	}
	else if (Panel == TEXT("meter_register") && Act == TEXT("choose"))
	{
		const int32 Row = Id == TEXT("pool") ? 1 : Id == TEXT("laundry") ? 2 : 0;
		if (Row == 1) StoryWorld::Cue(this, TEXT("stamp"));
		Answer = TEXT("match");
		Apply(Rules.Act(AUS_ACT_REGISTER, Row));
	}
	else if (Panel == TEXT("pipes") && Act == TEXT("tap"))
	{
		Answer = TEXT("signed");
		Apply(Rules.Act(AUS_ACT_PIPE, StoryJson::Number(*Action, TEXT("side")) > 0.5 ? 1 : 0));
	}
	else if (Panel == TEXT("tuner") && Act == TEXT("lock"))
	{
		Answer = TEXT("locked");
		Apply(Rules.Act(AUS_ACT_TUNE));
	}
	else if (Panel == TEXT("valves") && (Id == TEXT("city") || Id == TEXT("block")))
	{
		Answer = Id;
		StoryWorld::Cue(this, TEXT("stamp"));
		Apply(Rules.Act(AUS_ACT_VALVES, Id == TEXT("block") ? AUS_SUPPLY_BLOCK : AUS_SUPPLY_CITY));
	}
}

void UAusterityStory::AnswerNotice(const FString& Choice)
{
	State()->bPlayerLocked = false;
	State()->ClosePanel(StoryJson::Text(StoryJson::Make({ { TEXT("result"), Choice } })));
	StoryWorld::Cue(this, TEXT("ping"));
	if (Choice == TEXT("home"))
		UAusterityEvents::Send(this, TEXT("map.pin"), TEXT("home"), 1, FStoryPlaces::Get().Read(TEXT("stations"), TEXT("landing")).At);
	else if (Choice == TEXT("share"))
	{
		const TArray<FStoryPose> Kiosks = FStoryPlaces::Get().List(TEXT("kiosks"));
		const FVector Here = StoryWorld::Where(this);
		int32 Best = INDEX_NONE;
		for (int32 I = 0; I < Kiosks.Num(); I++)
			if (!Rules.Took(I) && (Best < 0 || FVector::Dist2D(Kiosks[I].At, Here) < FVector::Dist2D(Kiosks[Best].At, Here))) Best = I;
		if (Best >= 0) UAusterityEvents::Send(this, TEXT("map.pin"), TEXT("relay"), 1, Kiosks[Best].At);
	}
	else UAusterityEvents::Send(this, TEXT("story.lead"), FName(Choice));
}

// ---- Objective ----

TOptional<FVector> UAusterityStory::Target() const
{
	const FStoryPlaces& Places = FStoryPlaces::Get();
	switch (Rules.State.stage)
	{
	case AUS_STAGE_BRIEF: return Places.Site(TEXT("brief")).At;
	case AUS_STAGE_METER: return Places.Site(TEXT("meter")).At;
	case AUS_STAGE_LOAD: return Yellow.IsValid() ? Yellow->GetActorLocation() : TOptional<FVector>();
	// Not a goal yet, but it is where Mara sends him.
	case AUS_STAGE_ESCAPE:
	case AUS_STAGE_ALEX: return Places.Site(TEXT("alex")).At;
	case AUS_STAGE_NICU: return Places.Site(TEXT("nicu")).At;
	case AUS_STAGE_PETITION: return Places.Read(TEXT("stations"), TEXT("neighbour")).At;
	case AUS_STAGE_TOWER:
	case AUS_STAGE_HOLD: return Places.Site(TEXT("tower")).At;
	case AUS_STAGE_GATE: return Places.Site(TEXT("gate")).At;
	case AUS_STAGE_LIFT: return Places.Site(TEXT("lift")).At;
	case AUS_STAGE_DESK: return Places.Site(TEXT("desk")).At + FVector(0, 0, Upstairs);
	default: return {};
	}
}

void UAusterityStory::PlaceMarker()
{
	if (!Marker) return;
	Marker->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	const TOptional<FVector> At = Target();
	if (At) Marker->SetActorLocation(*At + FVector(0, 0, 110));
	if (Rules.State.stage == AUS_STAGE_LOAD && Yellow.IsValid()) Marker->AttachToActor(Yellow.Get(), FAttachmentTransformRules::KeepWorldTransform);
	// The yellow car is offered from as far as any other car, or E does nothing where F is on the screen.
	Marker->Reach = Rules.State.stage == AUS_STAGE_GATE ? 380 : Rules.State.stage == AUS_STAGE_LOAD ? 480 : 305;
}

void UAusterityStory::UpdateObjective()
{
	const FStoryScript& Script = FStoryScript::Get();
	const uint32 Now = Rules.State.stage;
	const FStoryBeat& Beat = Script.Beat(Now, Rules.State.supply);
	FAusterityObjective Next;
	// Coming home at the end, the shop next door does not take the card before both windows have shouted.
	const FVector Landing = FStoryPlaces::Get().Read(TEXT("stations"), TEXT("landing")).At;
	const bool bHomecoming = Epilogue > 0 || (!Coda.IsDone() && FVector::Dist2D(StoryWorld::Where(this), Landing) < 15000);
	const TOptional<FAusterityObjective> Errand = IsRestricted() ? TOptional<FAusterityObjective>() : Life()->Errand(Rules.State.stage != AUS_STAGE_FREE || bHomecoming);
	Next.Id = Stage();
	Next.Act = Script.Acts.IsValidIndex(Beat.Act) ? Script.Acts[Beat.Act] : FString();
	Next.Title = Beat.Title;
	Next.Hint = Beat.Hint;
	Next.Progress = Rules.View().progress;
	if (const TOptional<FVector> At = Target())
	{
		Next.bHasMarker = true;
		Next.Marker = *At;
	}
	if (Now == AUS_STAGE_ESCAPE)
		Next.Hint = StoryWorld::IsDriving(this) ? FString::Printf(TEXT("%d m to clear the cordon. Head for Victoriei."),
				FMath::Max(0, FMath::CeilToInt32(AUS_ESCAPE_DISTANCE - Rules.World.ministry_distance)))
			: FString(TEXT("Get back in a car to clear the cordon."));
	else if (Now == AUS_STAGE_HOLD)
		Next.Hint = FString::Printf(TEXT("%d / 25 s   ·   %s"), FMath::FloorToInt32(Rules.State.signal),
			Rules.World.tower_distance > AUS_HOLD_RADIUS ? TEXT("Return to the tower!") : TEXT("Stay within 55 m. Dodge shots or use cover."));
	else if (Now == AUS_STAGE_PETITION && StoryWorld::IsDriving(this))
		Next.Hint = TEXT("Drive to Alimentara. Or park, get out with F and press B for the bus.");
	if (Errand) Next = *Errand;
	const FAusterityObjective& Shown = State()->Objective();
	if (Shown.Id == Next.Id && Shown.Act == Next.Act && Shown.Title == Next.Title && Shown.Hint == Next.Hint && FMath::Abs(Shown.Progress - Next.Progress) < 0.004f
		&& FVector::DistSquared(Shown.Marker, Next.Marker) < 2500)
		return;
	State()->SetObjective(Next);
}

// ---- Checkpoints ----

TSharedRef<FJsonObject> UAusterityStory::Capture() const
{
	const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	const APawn* Pawn = StoryWorld::Player(this);
	Out->SetObjectField(TEXT("rules"), Rules.Save());
	Out->SetBoolField(TEXT("coda"), Coda.IsDone());
	if (After && bFlowing) Out->SetObjectField(TEXT("after"), After->Save());
	if (Pipes) Out->SetObjectField(TEXT("network"), Pipes->Save());
	if (Favours) Out->SetObjectField(TEXT("city"), Favours->Save());
	if (Yard)
	{
		Yard->LetGo();
		Out->SetObjectField(TEXT("garage"), Yard->Save());
	}
	if (Life()->Mode() == UAusterityLife::EMode::Campaign) Out->SetObjectField(TEXT("life"), Life()->Capture());
	Out->SetNumberField(TEXT("lei"), State()->Money());
	Out->SetNumberField(TEXT("stars"), State()->Stars());
	Out->SetBoolField(TEXT("driving"), StoryWorld::IsDriving(this));
	Out->SetObjectField(TEXT("hero"), StoryWorld::SavePose(StoryWorld::Where(this), FRotator(0, Pawn ? Pawn->GetActorRotation().Yaw : 0, 0)));
	if (const IAusterityPersistent* Body = Cast<IAusterityPersistent>(Pawn))
	{
		const TSharedRef<FJsonObject> Kept = MakeShared<FJsonObject>();
		Body->SaveState(*Kept);
		Out->SetObjectField(TEXT("body"), Kept);
	}
	if (Yellow.IsValid()) Out->SetObjectField(TEXT("dacia"), StoryWorld::SaveCar(Yellow.Get()));
	if (Car.IsValid() && Car != Yellow) Out->SetObjectField(TEXT("car"), StoryWorld::SaveCar(Car.Get()));
	return Out;
}

void UAusterityStory::Checkpoint()
{
	bSaveDue = false;
	UAusteritySave* Save = UAusteritySave::Get(this);
	if (!bRunning || !Save) return;
	Save->SetSection(EAusteritySlot::Campaign, SaveSection, Capture());
	if (Save->Flush(EAusteritySlot::Campaign)) UAusterityEvents::Send(this, TEXT("story.checkpoint"), Stage());
	else UE_LOG(LogAusterity, Error, TEXT("Checkpoint %s was not written"), *Stage().ToString());
}

void UAusterityStory::Restore(const FJsonObject& Saved)
{
	const FStoryPlaces& Places = FStoryPlaces::Get();
	const TSharedPtr<FJsonObject> Kept = StoryJson::Child(Saved, TEXT("rules"));
	Rules.Load(Kept ? *Kept : *MakeShared<FJsonObject>());
	State()->SetMoney(FMath::Clamp(StoryJson::Number(Saved, TEXT("lei"), FStoryScript::Get().StartingLei), 0.0, 1e6));
	bFlowing = Rules.State.stage == AUS_STAGE_FREE;
	Coda.Reset(StoryJson::Flag(Saved, TEXT("coda")));
	Epilogue = 0;

	// The Dacia first: another car may have been parked on its old place.
	const FTransform Kerb = Places.Read(TEXT("story"), TEXT("dacia")).Transform();
	Yellow = StoryWorld::LoadCar(this, StoryJson::Child(Saved, TEXT("dacia")), Kerb);
	State()->StoryVehicle = Yellow;
	const TSharedPtr<FJsonObject> Other = StoryJson::Child(Saved, TEXT("car"));
	Car = Other && StoryWorld::LoadPose(StoryJson::Child(*Other, TEXT("pose"))) ? StoryWorld::LoadCar(this, Other, Kerb) : Yellow.Get();
	if (Car != Yellow) Car->Tags.Add(TEXT("StoryCar"));
	BuildSet();
	if (const TSharedPtr<FJsonObject> Street = StoryJson::Child(Saved, TEXT("after"))) After->Load(*Street);
	if (const TSharedPtr<FJsonObject> Trail = StoryJson::Child(Saved, TEXT("network"))) Pipes->Load(*Trail);
	if (const TSharedPtr<FJsonObject> Help = StoryJson::Child(Saved, TEXT("city"))) Favours->Load(*Help);
	if (const TSharedPtr<FJsonObject> Repairs = StoryJson::Child(Saved, TEXT("garage"))) Yard->Load(*Repairs);

	if (IAusterityPersistent* Body = Cast<IAusterityPersistent>(StoryWorld::Player(this)))
		if (const TSharedPtr<FJsonObject> Condition = StoryJson::Child(Saved, TEXT("body"))) Body->LoadState(*Condition);
	const TOptional<FTransform> Hero = StoryWorld::LoadPose(StoryJson::Child(Saved, TEXT("hero")));
	const FStoryPose Home = Places.Read(TEXT("story"), TEXT("hero"));
	const FStoryPose Office = Places.Site(TEXT("down"));
	const bool bUp = Rules.State.upstairs == 1;
	if (StoryJson::Flag(Saved, TEXT("driving")) && !bUp && Car.IsValid() && Hero) StoryWorld::PutInCar(this, Car.Get());
	else if (Hero && (!bUp || Hero->GetLocation().Z > Upstairs - 200)) StoryWorld::PutOnFoot(this, Hero->GetLocation(), Hero->Rotator().Yaw);
	else if (bUp) StoryWorld::PutOnFoot(this, Office.At + FVector(0, 0, Upstairs), AusterityAxes::YawFromRef(-UE_HALF_PI));
	else StoryWorld::PutOnFoot(this, Home.At, Home.Yaw);
	Life()->Join(StoryJson::Child(Saved, TEXT("life")));
	LookAround();
	{
		TGuardValue<bool> Applying(bApplying, true);
		State()->SetHeat(FMath::Clamp(FMath::RoundToInt32(StoryJson::Number(Saved, TEXT("stars"))), 0, 5));
	}
	Present(true);
	UE_LOG(LogAusterity, Display, TEXT("Story: restored %s"), *Stage().ToString());
}

// ---- Helpers ----

double UAusterityStory::Metres(const TCHAR* Site) const { return FVector::Dist2D(StoryWorld::Where(this), FStoryPlaces::Get().Site(Site).At) / 100; }

void UAusterityStory::SayLine(const FAusterityLine& Line)
{
	if (Line.Text.IsEmpty()) return;
	FAusterityLine Spoken = Line;
	const TPair<const TCHAR*, FName> Voices[] = { { TEXT("Mara"), TEXT("mara") }, { TEXT("Alex"), TEXT("alex") }, { TEXT("Nicu"), TEXT("nicu") } };
	for (const auto& Voice : Voices)
		if (Line.Speaker.StartsWith(Voice.Key) && Set)
			// Across the city they are on the radio instead.
			if (AActor* Person = Set->Contact(Voice.Value); Person && !Person->IsHidden() && FVector::Dist(Person->GetActorLocation(), StoryWorld::Where(this)) < 1800)
				Spoken.SpeakerActor = Person;
	LineLeft = LineSeconds;
	State()->Say(Spoken);
}
