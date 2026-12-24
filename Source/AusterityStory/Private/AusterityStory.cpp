#include "AusterityStory.h"

#include "AusterityAxes.h"
#include "AusterityEvents.h"
#include "AusterityInterfaces.h"
#include "AusterityLog.h"
#include "AusteritySave.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "StoryActors.h"
#include "StoryScript.h"
#include "StorySet.h"

namespace
{
	const TCHAR* const SaveSection = TEXT("campaign");
	/** The office floor over the lobby. */
	constexpr double Upstairs = 510;
	constexpr float LineSeconds = 7.4f;
	/** Give up on ground that never loads. */
	constexpr float Patience = 12;

	StoryJson::FObject SavePose(const FVector& At, const FRotator& Turn)
	{
		return StoryJson::Make({ { TEXT("x"), At.X }, { TEXT("y"), At.Y }, { TEXT("z"), At.Z }, { TEXT("pitch"), Turn.Pitch },
			{ TEXT("yaw"), Turn.Yaw }, { TEXT("roll"), Turn.Roll } });
	}

	/** No value when any number is missing or not finite, or the place is not in Romania. */
	TOptional<FTransform> LoadPose(const TSharedPtr<FJsonObject>& Json)
	{
		if (!Json) return {};
		double V[6];
		const TCHAR* const Names[] = { TEXT("x"), TEXT("y"), TEXT("z"), TEXT("pitch"), TEXT("yaw"), TEXT("roll") };
		for (int32 I = 0; I < 6; I++)
			if (!Json->TryGetNumberField(Names[I], V[I]) || !FMath::IsFinite(V[I]) || FMath::Abs(V[I]) > 2e6) return {};
		return FTransform(FRotator(V[3], V[4], V[5]), FVector(V[0], V[1], V[2]));
	}
}

UAusterityStory* UAusterityStory::Get(const UObject* Context)
{
	const UWorld* World = Context ? Context->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UAusterityStory>() : nullptr;
}

TStatId UAusterityStory::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UAusterityStory, STATGROUP_Tickables); }
FName UAusterityStory::Stage() const { return FStoryScript::StageName(Rules.State.stage); }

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
	}
	Super::Deinitialize();
}

void UAusterityStory::OnSession(const FAusterityEvent& Event)
{
	if (Event.Id == TEXT("continue") && Continue()) return;
	if (Event.Id == TEXT("story") || Event.Id == TEXT("new") || Event.Id == TEXT("continue")) Begin();
	else Stop();
}

// ---- Starting, stopping and arriving ----

void UAusterityStory::Begin()
{
	Stop();
	const FStoryPlaces& Places = FStoryPlaces::Get();
	const FStoryPose Home = Places.Read(TEXT("story"), TEXT("hero"));
	ArriveAt(Home.At, [this, Home] {
		Rules.Reset();
		State()->SetMoney(FStoryScript::Get().StartingLei);
		State()->SetHeat(0);
		Yellow = SpawnCar(0, FStoryPlaces::Get().Read(TEXT("story"), TEXT("dacia")).Transform());
		State()->StoryVehicle = Yellow;
		Car = Yellow;
		BuildSet();
		PutOnFoot(Home.At, Home.Yaw);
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
	const TOptional<FTransform> Hero = LoadPose(StoryJson::Child(*Saved, TEXT("hero")));
	const FVector At = Hero ? Hero->GetLocation() : FStoryPlaces::Get().Read(TEXT("story"), TEXT("hero")).At;
	ArriveAt(At, [this, Saved] { Restore(*Saved); });
	return true;
}

void UAusterityStory::Stop()
{
	Arrival.Reset();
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

/** Hold the player at the place until the ground under it exists, then go on. */
void UAusterityStory::ArriveAt(const FVector& At, TFunction<void()> Then)
{
	State()->bPlayerLocked = true;
	Arrival = FArrival{ At, 0, MoveTemp(Then) };
	PutOnFoot(At, 0);
}

void UAusterityStory::BuildSet()
{
	ClearSet();
	UWorld* World = GetWorld();
	Set = World->SpawnActor<AAusterityCampaignSet>();
	Set->Build();
	Marker = AAusterityStoryPoint::Spawn(World, TEXT("objective"), FVector::ZeroVector,
		[this] {
			const uint32 Now = Rules.State.stage;
			return IsDriving() || State()->HasPanel() ? FString() : FStoryScript::Get().Beat(Now, Rules.State.supply).Verb;
		},
		[this] { Use(); });
	Points.Add(Marker);

	const FStoryPlaces& Places = FStoryPlaces::Get();
	const TArray<FStoryPose> Kiosks = Places.List(TEXT("kiosks"));
	for (int32 I = 0; I < Kiosks.Num(); I++)
	{
		AAusterityStoryPoint* Point = AAusterityStoryPoint::Spawn(World, FName(TEXT("relay"), I + 1), Kiosks[I].At + FVector(0, 0, 110),
			[this, I] { return IsDriving() || Rules.Took(I) ? FString() : FString(TEXT("Pirate the radio relay")); },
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

	Points.Add(AAusterityStoryPoint::Spawn(World, TEXT("noticeboard"), Places.Read(TEXT("stations"), TEXT("landing")).At + FVector(0, 0, 130),
		[this] {
			if (Rules.State.stage != AUS_STAGE_FREE || IsDriving()) return FString();
			return FString(Rules.State.supply == AUS_SUPPLY_BLOCK && Rules.RelayCount() >= 3 ? TEXT("Dă și la vecini") : TEXT("Warm up"));
		},
		[this] {
			if (Rules.State.supply == AUS_SUPPLY_BLOCK && Rules.RelayCount() >= 3) Share();
			else WarmUp();
		}));
	const TArray<FStoryPose> Fountains = Places.List(TEXT("fountains"));
	for (int32 I = 0; I < Fountains.Num(); I++)
	{
		AAusterityStoryPoint* Point = AAusterityStoryPoint::Spawn(World, FName(TEXT("fountain"), I + 1), Fountains[I].At + FVector(0, 0, 100),
			[this] {
				const bool bWarm = Rules.State.stage == AUS_STAGE_FREE && Rules.State.supply == AUS_SUPPLY_CITY && !IsDriving() && SipWait <= 0;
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
}

/** Everything the current stage shows, on starting it and on loading it. */
void UAusterityStory::Present(bool bLoaded)
{
	const FStoryBeat& Beat = FStoryScript::Get().Beat(Rules.State.stage, Rules.State.supply);
	Set->Show(Rules);
	Set->PlaceMeter(Rules.State.stage, Player(), Car.Get());
	PlaceMarker();
	UpdateObjective();
	UAusterityEvents::Send(this, TEXT("story.stage"), Stage());
	SayLine(Beat.Line);
	Cue(TEXT("start"));
	if (bLoaded) UAusterityEvents::Send(this, TEXT("pursuit.calm"), NAME_None, 6);
	State()->bPlayerLocked = false;
}

// ---- Every frame ----

void UAusterityStory::Tick(float Seconds)
{
	Super::Tick(Seconds);
	if (Arrival)
	{
		Arrival->Waited += Seconds;
		TArray<const AActor*> Ignore{ Player() };
		if (!StoryActors::Ground(GetWorld(), Arrival->At, Ignore) && Arrival->Waited < Patience)
		{
			PutOnFoot(Arrival->At, 0);
			return;
		}
		if (Arrival->Waited >= Patience) UE_LOG(LogAusterity, Error, TEXT("No ground at %s after %.0f s"), *Arrival->At.ToString(), Patience);
		const TFunction<void()> Then = MoveTemp(Arrival->Then);
		Arrival.Reset();
		Then();
	}
	if (!bRunning) return;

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
			const FName Supply = Rules.State.supply == AUS_SUPPLY_BLOCK ? TEXT("block") : TEXT("city");
			UAusterityEvents::Send(this, TEXT("story.news"), Supply, 5.2);
			UAusterityEvents::Send(this, TEXT("water.rise"), NAME_None, 0, FStoryPlaces::Get().Read(TEXT("stations"), TEXT("landing")).At);
		}
	}
	if (Notice && !State()->HasPanel() && !IsDriving())
	{
		Revision = 1;
		State()->OpenPanel(TEXT("accounting"), StoryJson::Text(StoryPanels::Accounting(Rules, Notice->Minutes, Notice->Fines, 0, 0, Revision)),
			FAusterityPanelResult());
		State()->bPlayerLocked = true;
		Notice.Reset();
	}

	// The gate opens to a car at 25 km/h.
	RamSpeed = FMath::Max(0.0, RamSpeed - Seconds * 30);
	if (IsDriving())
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
	const IAusterityPerson* Body = Cast<IAusterityPerson>(Player());
	DownFor = Body && !IsDriving() && Body->Health() <= 0 ? DownFor + Seconds : 0;
	if (DownFor > 2.5f)
	{
		DownFor = 0;
		Detained();
	}
	UpdateObjective();
}

void UAusterityStory::LookAround()
{
	AusStoryWorld& Seen = Rules.World;
	Seen.driving = IsDriving() ? 1 : 0;
	Seen.in_transfer = 0;
	Seen.at_marker = 0;
	Seen.at_lift = 0;
	Seen.stars = State()->Stars();
	Seen.ministry_distance = Metres(TEXT("brief"));
	Seen.tower_distance = Metres(TEXT("tower"));
	const IAusterityPerson* Body = Cast<IAusterityPerson>(Player());
	Seen.health = Body ? Body->Health() : 100;
	if (AActor* Vehicle = State()->PlayerVehicle.Get(); Vehicle && Vehicle != Car)
	{
		Car = Vehicle;
		if (Set) Set->PlaceMeter(Rules.State.stage, Player(), Vehicle);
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
				Cue(TEXT("fail"));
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
				UAusterityEvents::Send(this, TEXT("pipes.tap"), Event.a ? TEXT("right") : TEXT("left"), Rules.State.floor + (bFinished ? 0 : 1), Where());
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
					Cue(TEXT("pipeReply"));
					UAusterityEvents::Send(this, TEXT("pipes.floor"), FName(*FString::FromInt(Event.a + 2)), 1);
				}
				break;
			case AUS_EV_FEED:
				Reply.Message.Empty();
				Reply.English.Empty();
				Cue(TEXT("ping"));
				break;
			case AUS_EV_OFF_BAND:
				Reply.Message = TEXT("Purici pe tot ecranul. Mai încearcă.");
				Reply.English = TEXT("Off frequency");
				Reply.bBad = true;
				Cue(TEXT("partMiss"));
				Toast(TEXT("Off frequency"), 0.7f);
				break;
			case AUS_EV_RELAY:
				Set->Show(Rules);
				Cue(TEXT("ping"));
				Toast(Event.b == 6 ? FString(TEXT("Airwaves liberated  /  6 of 6")) : FString::Printf(TEXT("Relay pirated  /  %d of 6"), Event.b));
				UAusterityEvents::Send(this, TEXT("story.relay"), FName(*FString::FromInt(Event.a)), Event.b);
				break;
			case AUS_EV_SHARED:
				if (Slips) Receipt(StoryJson::Child(*Slips, TEXT("redone")), 12);
				Set->Show(Rules);
				Cue(TEXT("waterOn"));
				UAusterityEvents::Send(this, TEXT("story.ending"), TEXT("city"), 1);
				break;
			case AUS_EV_SPRINT:
				if (IAusterityPlayerBody* Body = Cast<IAusterityPlayerBody>(Player())) Body->Warm(Event.value);
				UAusterityEvents::Send(this, TEXT("player.warm"), NAME_None, Event.value);
				break;
			case AUS_EV_FINE:
				Cue(TEXT("arrest"));
				Toast(TEXT("Detained   /   The neighbours paid your fine"), 4);
				if (Slips)
				{
					const TArray<TSharedPtr<FJsonObject>> Fines = StoryJson::Children(*Slips, TEXT("fines"));
					if (!Fines.IsEmpty()) Receipt(Fines[FMath::Clamp(Event.a - 1, 0, Fines.Num() - 1)], 9);
				}
				break;
			case AUS_EV_ACCOUNTS: Notice = FNotice{ Event.a, Event.b }; break;
			case AUS_EV_LIFT:
			{
				const FStoryPose Exit = FStoryPlaces::Get().Site(Event.a ? TEXT("down") : TEXT("lift"));
				if (const APlayerController* Controller = GetWorld()->GetFirstPlayerController(); Controller && Controller->PlayerCameraManager)
					Controller->PlayerCameraManager->StartCameraFade(1, 0, 0.9f, FLinearColor::Black);
				PutOnFoot(Exit.At + FVector(0, 0, Event.a ? Upstairs : 0), AusterityAxes::YawFromRef(Event.a ? -UE_HALF_PI : UE_HALF_PI));
				Cue(TEXT("door"));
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
	if (Old == AUS_STAGE_METER) Cue(TEXT("seal"));
	Set->Show(Rules);
	Set->PlaceMeter(Next, Player(), Car.Get());
	PlaceMarker();
	if (Script.Beat(Next, Supply).Act != Script.Beat(Old, 0).Act && Next != AUS_STAGE_FREE)
		UAusterityEvents::Send(this, TEXT("story.act"), FName(*FString::FromInt(Script.Beat(Next, Supply).Act + 1)));
	UAusterityEvents::Send(this, TEXT("story.stage"), Stage());
	Cue(Next == AUS_STAGE_FREE ? TEXT("waterOn") : Next == AUS_STAGE_TOWER ? TEXT("pipeVote") : TEXT("mission"));
	if (Next == AUS_STAGE_NICU && Slips) Receipt(StoryJson::Child(*Slips, TEXT("overleaf")), 12);
	if (Next == AUS_STAGE_TOWER) Toast(TEXT("Scara B   /   32 de semnături, 31 de locatari"), 4.5f);
	if (Next == AUS_STAGE_GATE) Toast(TEXT("Bazinul de protocol  /  Transmis în direct"));
	if (Next == AUS_STAGE_DESK) Toast(TEXT("Etajul 01  /  Dispecerat termic"));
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
	const FVector Here = Footing(Where());
	const APawn* Pawn = Player();
	PutOnFoot(Here, Pawn ? Pawn->GetActorRotation().Yaw : 0);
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
		if (IAusterityPlayerBody* Body = Cast<IAusterityPlayerBody>(Player())) Body->Board(Yellow.Get());
		else PutInCar(Yellow.Get());
		return;
	}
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
	Toast(FString::Printf(TEXT("Warm   /   %d s of sprint"), FMath::RoundToInt32(Events[0].value)));
	Apply(Events);
}

void UAusterityStory::Share() { Apply(Rules.Act(AUS_ACT_SHARE)); }

void UAusterityStory::ShowDispatch()
{
	if (!bRunning || State()->HasPanel()) return;
	Revision = 1;
	State()->OpenPanel(TEXT("dispatch"), StoryJson::Text(StoryPanels::Dispatch(Rules, Revision)), FAusterityPanelResult());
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
	if (Panel == AUS_PANEL_TUNER) Cue(TEXT("tune"));
	else if (Panel == AUS_PANEL_PIPES) UAusterityEvents::Send(this, TEXT("pipes.floor"), FName(*FString::FromInt(Rules.State.floor + 1)), 1);
	else Cue(TEXT("paper"));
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
		Cue(TEXT("stamp"));
		Apply(Rules.Act(AUS_ACT_TAKE_BILL));
	}
	else if (Panel == TEXT("meter_register") && Act == TEXT("choose"))
	{
		const int32 Row = Id == TEXT("pool") ? 1 : Id == TEXT("laundry") ? 2 : 0;
		if (Row == 1) Cue(TEXT("stamp"));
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
		Cue(TEXT("stamp"));
		Apply(Rules.Act(AUS_ACT_VALVES, Id == TEXT("block") ? AUS_SUPPLY_BLOCK : AUS_SUPPLY_CITY));
	}
}

void UAusterityStory::AnswerNotice(const FString& Choice)
{
	State()->bPlayerLocked = false;
	State()->ClosePanel(StoryJson::Text(StoryJson::Make({ { TEXT("result"), Choice } })));
	Cue(TEXT("ping"));
	if (Choice == TEXT("home"))
		UAusterityEvents::Send(this, TEXT("map.pin"), TEXT("home"), 1, FStoryPlaces::Get().Read(TEXT("stations"), TEXT("landing")).At);
	else if (Choice == TEXT("share"))
	{
		const TArray<FStoryPose> Kiosks = FStoryPlaces::Get().List(TEXT("kiosks"));
		const FVector Here = Where();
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
	Marker->Reach = Rules.State.stage == AUS_STAGE_GATE ? 380 : 305;
}

void UAusterityStory::UpdateObjective()
{
	const FStoryScript& Script = FStoryScript::Get();
	const uint32 Now = Rules.State.stage;
	const FStoryBeat& Beat = Script.Beat(Now, Rules.State.supply);
	FAusterityObjective Next;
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
		Next.Hint = IsDriving() ? FString::Printf(TEXT("%d m to clear the cordon. Head for Victoriei."),
				FMath::Max(0, FMath::CeilToInt32(AUS_ESCAPE_DISTANCE - Rules.World.ministry_distance)))
			: FString(TEXT("Get back in a car to clear the cordon."));
	else if (Now == AUS_STAGE_HOLD)
		Next.Hint = FString::Printf(TEXT("%d / 25 s   ·   %s"), FMath::FloorToInt32(Rules.State.signal),
			Rules.World.tower_distance > AUS_HOLD_RADIUS ? TEXT("Return to the tower!") : TEXT("Stay within 55 m. Dodge shots or use cover."));
	else if (Now == AUS_STAGE_PETITION && IsDriving())
		Next.Hint = TEXT("Drive to Alimentara. Or park, get out with F and press B for the bus.");
	const FAusterityObjective& Shown = State()->Objective();
	if (Shown.Id == Next.Id && Shown.Title == Next.Title && Shown.Hint == Next.Hint && FMath::Abs(Shown.Progress - Next.Progress) < 0.004f
		&& FVector::DistSquared(Shown.Marker, Next.Marker) < 2500)
		return;
	State()->SetObjective(Next);
}

// ---- Checkpoints ----

TSharedRef<FJsonObject> UAusterityStory::Capture() const
{
	const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	const APawn* Pawn = Player();
	Out->SetObjectField(TEXT("rules"), Rules.Save());
	Out->SetNumberField(TEXT("lei"), State()->Money());
	Out->SetNumberField(TEXT("stars"), State()->Stars());
	Out->SetBoolField(TEXT("driving"), IsDriving());
	Out->SetObjectField(TEXT("hero"), SavePose(Where(), FRotator(0, Pawn ? Pawn->GetActorRotation().Yaw : 0, 0)));
	if (const IAusterityPersistent* Body = Cast<IAusterityPersistent>(Pawn))
	{
		const TSharedRef<FJsonObject> Kept = MakeShared<FJsonObject>();
		Body->SaveState(*Kept);
		Out->SetObjectField(TEXT("body"), Kept);
	}
	const auto SaveCar = [](const AActor* Vehicle) {
		const TSharedRef<FJsonObject> Kept = MakeShared<FJsonObject>();
		if (const IAusterityPersistent* Keeper = Cast<IAusterityPersistent>(Vehicle)) Keeper->SaveState(*Kept);
		const IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(Vehicle);
		return StoryJson::Make({ { TEXT("style"), Wheel ? Wheel->VehicleStatus().Style : 0 },
			{ TEXT("pose"), SavePose(Vehicle->GetActorLocation(), Vehicle->GetActorRotation()) }, { TEXT("state"), Kept } });
	};
	if (Yellow.IsValid()) Out->SetObjectField(TEXT("dacia"), SaveCar(Yellow.Get()));
	if (Car.IsValid() && Car != Yellow) Out->SetObjectField(TEXT("car"), SaveCar(Car.Get()));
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

	// The Dacia first: another car may have been parked on its old place.
	const auto LoadCar = [this](const TSharedPtr<FJsonObject>& Json, const FTransform& Otherwise) {
		const TOptional<FTransform> Pose = LoadPose(Json ? StoryJson::Child(*Json, TEXT("pose")) : nullptr);
		const int32 Style = Json ? FMath::Clamp(FMath::RoundToInt32(StoryJson::Number(*Json, TEXT("style"))), 0, 31) : 0;
		AActor* Vehicle = SpawnCar(Style, Pose.Get(Otherwise), !Pose.IsSet());
		const TSharedPtr<FJsonObject> Condition = Json ? StoryJson::Child(*Json, TEXT("state")) : nullptr;
		if (IAusterityPersistent* Keeper = Cast<IAusterityPersistent>(Vehicle); Keeper && Condition) Keeper->LoadState(*Condition);
		return Vehicle;
	};
	const FTransform Kerb = Places.Read(TEXT("story"), TEXT("dacia")).Transform();
	Yellow = LoadCar(StoryJson::Child(Saved, TEXT("dacia")), Kerb);
	State()->StoryVehicle = Yellow;
	const TSharedPtr<FJsonObject> Other = StoryJson::Child(Saved, TEXT("car"));
	Car = Other && LoadPose(StoryJson::Child(*Other, TEXT("pose"))) ? LoadCar(Other, Kerb) : Yellow.Get();
	if (Car != Yellow) Car->Tags.Add(TEXT("StoryCar"));
	BuildSet();

	if (IAusterityPersistent* Body = Cast<IAusterityPersistent>(Player()))
		if (const TSharedPtr<FJsonObject> Condition = StoryJson::Child(Saved, TEXT("body"))) Body->LoadState(*Condition);
	const TOptional<FTransform> Hero = LoadPose(StoryJson::Child(Saved, TEXT("hero")));
	const FStoryPose Home = Places.Read(TEXT("story"), TEXT("hero"));
	const FStoryPose Office = Places.Site(TEXT("down"));
	const bool bUp = Rules.State.upstairs == 1;
	if (StoryJson::Flag(Saved, TEXT("driving")) && !bUp && Car.IsValid() && Hero) PutInCar(Car.Get());
	else if (Hero && (!bUp || Hero->GetLocation().Z > Upstairs - 200)) PutOnFoot(Hero->GetLocation(), Hero->Rotator().Yaw);
	else if (bUp) PutOnFoot(Office.At + FVector(0, 0, Upstairs), AusterityAxes::YawFromRef(-UE_HALF_PI));
	else PutOnFoot(Home.At, Home.Yaw);
	LookAround();
	{
		TGuardValue<bool> Applying(bApplying, true);
		State()->SetHeat(FMath::Clamp(FMath::RoundToInt32(StoryJson::Number(Saved, TEXT("stars"))), 0, 5));
	}
	Present(true);
	UE_LOG(LogAusterity, Display, TEXT("Story: restored %s"), *Stage().ToString());
}

// ---- Helpers ----

APawn* UAusterityStory::Player() const
{
	if (const UAusterityState* Shared = State(); Shared && Shared->PlayerOnFoot.IsValid()) return Shared->PlayerOnFoot.Get();
	return UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
}

bool UAusterityStory::IsDriving() const { return State() && State()->PlayerVehicle.IsValid(); }

FVector UAusterityStory::Where() const
{
	if (IsDriving()) return State()->PlayerVehicle->GetActorLocation();
	const APawn* Pawn = Player();
	return Pawn ? Pawn->GetActorLocation() - FVector(0, 0, Pawn->GetSimpleCollisionHalfHeight()) : FVector::ZeroVector;
}

double UAusterityStory::Metres(const TCHAR* Site) const { return FVector::Dist2D(Where(), FStoryPlaces::Get().Site(Site).At) / 100; }

void UAusterityStory::PutOnFoot(const FVector& Ground, float Yaw)
{
	APawn* Pawn = Player();
	if (!Pawn) return;
	if (IAusterityPlayerBody* Body = Cast<IAusterityPlayerBody>(Pawn))
	{
		Body->PlaceOnFoot(Ground, Yaw);
		return;
	}
	if (AActor* Vehicle = State()->PlayerVehicle.Get())
		if (IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(Vehicle)) Wheel->SetDriver(EAusterityDriver::Nobody, nullptr);
	State()->PlayerVehicle = nullptr;
	Pawn->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	Pawn->SetActorLocationAndRotation(Ground + FVector(0, 0, Pawn->GetSimpleCollisionHalfHeight()), FRotator(0, Yaw, 0), false, nullptr, ETeleportType::TeleportPhysics);
	if (AController* Controller = Pawn->GetController()) Controller->SetControlRotation(FRotator(0, Yaw, 0));
}

void UAusterityStory::PutInCar(AActor* Vehicle)
{
	APawn* Pawn = Player();
	IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(Vehicle);
	if (!Wheel || !Pawn) return;
	if (IAusterityPlayerBody* Body = Cast<IAusterityPlayerBody>(Pawn))
	{
		Body->PlaceInVehicle(Vehicle);
		return;
	}
	Wheel->SetDriver(EAusterityDriver::Player, Pawn);
	State()->PlayerVehicle = Vehicle;
	Pawn->AttachToActor(Vehicle, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
}

/** The nearest place a person fits, as the original searches in growing rings. */
FVector UAusterityStory::Footing(const FVector& Ground) const
{
	const FCollisionShape Body = FCollisionShape::MakeCapsule(34, 88);
	FCollisionQueryParams Parameters(SCENE_QUERY_STAT(StoryFooting), false, Player());
	const FCollisionObjectQueryParams Solid(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic) | ECC_TO_BITFIELD(ECC_Vehicle) | ECC_TO_BITFIELD(ECC_PhysicsBody) | ECC_TO_BITFIELD(ECC_Pawn));
	for (int32 Ring = 0; Ring < 30; Ring++)
		for (int32 I = 0, Count = 1 + Ring * 3; I < Count; I++)
		{
			const double Angle = UE_DOUBLE_TWO_PI * I / Count;
			FVector Try = Ground + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0) * Ring * 36;
			const TOptional<double> Floor = StoryActors::Ground(GetWorld(), Try, { Player() });
			if (!Floor) continue;
			Try.Z = *Floor;
			if (!GetWorld()->OverlapAnyTestByObjectType(Try + FVector(0, 0, 96), FQuat::Identity, Solid, Body, Parameters)) return Try;
		}
	return Ground;
}

AActor* UAusterityStory::SpawnCar(int32 Style, const FTransform& At, bool bSettle)
{
	FTransform Stand = At;
	if (bSettle)
		if (const TOptional<double> Floor = StoryActors::Ground(GetWorld(), At.GetLocation())) Stand.SetTranslation(FVector(At.GetLocation().X, At.GetLocation().Y, *Floor + 2));
	return StoryActors::SpawnCar(GetWorld(), Style, Stand);
}

void UAusterityStory::SayLine(const FAusterityLine& Line)
{
	if (Line.Text.IsEmpty()) return;
	FAusterityLine Spoken = Line;
	const TPair<const TCHAR*, FName> Voices[] = { { TEXT("Mara"), TEXT("mara") }, { TEXT("Alex"), TEXT("alex") }, { TEXT("Nicu"), TEXT("nicu") } };
	for (const auto& Voice : Voices)
		if (Line.Speaker.StartsWith(Voice.Key) && Set)
			// Across the city they are on the radio instead.
			if (AActor* Person = Set->Contact(Voice.Value); Person && !Person->IsHidden() && FVector::Dist(Person->GetActorLocation(), Where()) < 1800)
				Spoken.SpeakerActor = Person;
	LineLeft = LineSeconds;
	State()->Say(Spoken);
}

void UAusterityStory::Toast(const FString& Text, float Seconds) const
{
	FAusterityEvent Event;
	Event.Name = TEXT("toast");
	Event.Text = Text;
	Event.Value = Seconds;
	UAusterityEvents::Send(this, Event);
}

void UAusterityStory::Receipt(const TSharedPtr<FJsonObject>& Slip, float Seconds) const
{
	if (!Slip) return;
	FAusterityEvent Event;
	Event.Name = TEXT("receipt");
	Event.Text = StoryJson::Text(Slip.ToSharedRef());
	Event.Value = Seconds;
	UAusterityEvents::Send(this, Event);
}

void UAusterityStory::Cue(FName Id) const { UAusterityEvents::Send(this, TEXT("cue"), Id); }
