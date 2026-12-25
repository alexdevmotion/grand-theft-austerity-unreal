#include "StoryRunner.h"

#include "AusterityAxes.h"
#include "AusterityInterfaces.h"
#include "AusterityLog.h"
#include "AusteritySave.h"
#include "AusterityLife.h"
#include "AusterityStory.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "StoryActors.h"
#include "StoryAfter.h"
#include "StoryCity.h"
#include "StoryGarage.h"
#include "StoryNetwork.h"
#include "StoryJson.h"
#include "StoryPlaces.h"
#include "StoryScript.h"
#include "StoryWorld.h"
#include "UnrealClient.h"

namespace
{
	constexpr double Upstairs = 510;

	/** How far a number may be off. The city has run for a second or two by the time it is read back: bodies settle and heal, clocks go on, and patrols shove. */
	double Slack(const FString& Path, bool bAngle, bool bChased)
	{
		if (bAngle) return bChased ? 180 : 5;
		if (Path.Contains(TEXT(".hero."))) return bChased ? 450 : 25;
		if (Path.Contains(TEXT("pose"))) return 25;
		static const TPair<const TCHAR*, double> Ends[] = { { TEXT("clock"), 3 }, { TEXT("signal"), 3 }, { TEXT("hour"), 0.1 }, { TEXT("dark"), 12 }, { TEXT("warm"), 3 }, { TEXT("clean"), 0.05 }, { TEXT("best"), 0.05 } };
		for (const TPair<const TCHAR*, double>& End : Ends)
			if (Path.EndsWith(End.Key)) return End.Value;
		return Path.EndsWith(TEXT("health")) ? (bChased ? 60 : 15) : 0.01;
	}

	/** Differences between two saves. */
	void Compare(const FString& Path, const TSharedPtr<FJsonValue>& A, const TSharedPtr<FJsonValue>& B, TArray<FString>& Out, bool bChased)
	{
		// A final notice nobody has read yet goes up as soon as the save is loaded.
		if (Path.EndsWith(TEXT(".noticed"))) return;
		if (!A || !B)
		{
			Out.Add(Path + TEXT(" is missing"));
			return;
		}
		const TSharedPtr<FJsonObject>*Left, *Right;
		if (A->TryGetObject(Left) && B->TryGetObject(Right))
		{
			for (const auto& Field : (*Left)->Values)
			{
				const FString Key(Field.Key);
				Compare(Path + TEXT(".") + Key, Field.Value, (*Right)->TryGetField(Key), Out, bChased);
			}
			return;
		}
		double X, Y;
		if (A->Type == EJson::Number && B->Type == EJson::Number && A->TryGetNumber(X) && B->TryGetNumber(Y))
		{
			const bool bAngle = Path.EndsWith(TEXT("yaw")) || Path.EndsWith(TEXT("pitch")) || Path.EndsWith(TEXT("roll"));
			const double Off = bAngle ? FMath::Abs(FMath::FindDeltaAngleDegrees(X, Y)) : FMath::Abs(X - Y);
			if (Off > Slack(Path, bAngle, bChased)) Out.Add(FString::Printf(TEXT("%s was %.4f and came back as %.4f"), *Path, X, Y));
			return;
		}
		if (!FJsonValue::CompareEqual(*A, *B)) Out.Add(Path + TEXT(" differs"));
	}
}

FStoryRunner::FStoryRunner(UWorld* InWorld, const FOptions& InOptions) : World(InWorld), Options(InOptions)
{
	UAusterityEvents::Get(InWorld)->On(NAME_None).AddRaw(this, &FStoryRunner::OnEvent);
	State()->OnLine.AddRaw(this, &FStoryRunner::OnLine);
	Script();
}

FStoryRunner::~FStoryRunner()
{
	if (!World.IsValid()) return;
	if (UAusterityEvents* Events = UAusterityEvents::Get(World.Get())) Events->On(NAME_None).RemoveAll(this);
	if (State()) State()->OnLine.RemoveAll(this);
}

UAusterityStory* FStoryRunner::Story() const { return UAusterityStory::Get(World.Get()); }
UAusterityState* FStoryRunner::State() const { return UAusterityState::Get(World.Get()); }
APawn* FStoryRunner::Player() const { return StoryWorld::Player(World.Get()); }

void FStoryRunner::OnEvent(const FAusterityEvent& Event)
{
	Heard.Add(FName(Event.Name.ToString() + TEXT(":") + Event.Id.ToString()));
	if (Event.Name == TEXT("story.stage") && Options.OnStage) Options.OnStage(Event.Id);
}

void FStoryRunner::OnLine(const FAusterityLine& Line)
{
	Lines.Add(Line.CueId);
	Record(TEXT("line ") + Line.CueId.ToString() + TEXT(": ") + Line.Speaker + TEXT(": ") + Line.Text);
}

void FStoryRunner::Record(const FString& What)
{
	const APawn* Pawn = Player();
	const AActor* Body = State()->PlayerVehicle.IsValid() ? State()->PlayerVehicle.Get() : static_cast<const AActor*>(Pawn);
	const FVector At = Body ? Body->GetActorLocation() : FVector::ZeroVector;
	Trace.Add(StoryJson::Text(StoryJson::Make({
		{ TEXT("t"), FMath::RoundToDouble(Clock * 100) / 100 }, { TEXT("what"), What }, { TEXT("stage"), Story()->Stage() },
		{ TEXT("stars"), State()->Stars() }, { TEXT("lei"), State()->Money() }, { TEXT("driving"), State()->PlayerVehicle.IsValid() },
		{ TEXT("panel"), State()->Panel() }, { TEXT("signal"), Story()->Campaign().State.signal },
		{ TEXT("x"), FMath::RoundToDouble(At.X) }, { TEXT("y"), FMath::RoundToDouble(At.Y) }, { TEXT("z"), FMath::RoundToDouble(At.Z) } })));
}

void FStoryRunner::Check(bool bOk, const FString& What)
{
	Record((bOk ? TEXT("ok: ") : TEXT("FAILED: ")) + What);
	if (!bOk) Failures.Add(What);
}

void FStoryRunner::Add(const FString& Name, TFunction<void()> Do, TFunction<bool()> Done, float Limit)
{
	Steps.Add({ Name, MoveTemp(Do), MoveTemp(Done), Limit });
}

bool FStoryRunner::Tick(float Seconds)
{
	Clock += Seconds;
	while (Steps.IsValidIndex(Index))
	{
		FStep& Step = Steps[Index];
		if (!bEntered)
		{
			bEntered = true;
			Spent = 0;
			if (Step.Do) Step.Do();
			// One thing per frame, so the game can answer.
			return true;
		}
		Spent += Seconds;
		if (Step.Done && !Step.Done())
		{
			if (Spent < Step.Limit) return true;
			Check(false, FString::Printf(TEXT("%s: gave up after %.0f s at stage %s"), *Step.Name, Step.Limit, *Story()->Stage().ToString()));
			return false;
		}
		Index++;
		bEntered = false;
	}
	if (!bFinished) Record(TEXT("finished"));
	bFinished = true;
	return false;
}

void FStoryRunner::MoveOnFoot(const FVector& Ground, float Yaw)
{
	Shortcuts.Add(TEXT("walks between places by teleport"));
	Hold = [this, Ground, Yaw] { StoryWorld::PutOnFoot(World.Get(), Ground, Yaw); };
	Sent = Ground;
	Held = 0;
	Hold();
}

void FStoryRunner::MoveCar(const FVector& Ground, float Yaw)
{
	Shortcuts.Add(TEXT("drives between places by teleport"));
	Hold = [this, Ground, Yaw] {
		if (AActor* Vehicle = State()->PlayerVehicle.Get())
			Vehicle->SetActorLocationAndRotation(Ground + FVector(0, 0, 10), FRotator(0, Yaw, 0), false, nullptr, ETeleportType::TeleportPhysics);
	};
	Sent = Ground;
	Held = 0;
	Hold();
}

/** The street under a teleport loads a moment later. Until it does, nobody falls through it. */
bool FStoryRunner::Settled(float Seconds)
{
	if (Hold && !StoryActors::Ground(World.Get(), Sent, { Player(), State()->PlayerVehicle.Get() }))
	{
		Hold();
		Held = Spent;
		return false;
	}
	return Spent - Held > Seconds;
}

void FStoryRunner::Send(const TCHAR* ActionJson)
{
	Record(FString(TEXT("panel action ")) + ActionJson);
	State()->SendPanelAction(ActionJson);
}

void FStoryRunner::AddArrive(FName Stage, int32 Stars, int32 Lei)
{
	Add(TEXT("reach ") + Stage.ToString(), nullptr, [this, Stage] { return Story()->Stage() == Stage; }, 60);
	Add(TEXT("check ") + Stage.ToString(), [this, Stage, Stars, Lei] {
		const FStoryBeat& Beat = FStoryScript::Get().Beat(FStoryScript::StageOf(Stage), Story()->Campaign().State.supply);
		Check(State()->Objective().Id == Stage && State()->Objective().Title == Beat.Title, FString::Printf(TEXT("%s: the objective card is up (%s, \"%s\")"), *Stage.ToString(), *State()->Objective().Id.ToString(), *State()->Objective().Title));
		if (Stars >= 0) Check(State()->Stars() == Stars, FString::Printf(TEXT("%s: %d stars, expected %d"), *Stage.ToString(), State()->Stars(), Stars));
		if (Lei >= 0) Check(State()->Money() == Lei, FString::Printf(TEXT("%s: %d lei, expected %d"), *Stage.ToString(), State()->Money(), Lei));
		if (Stage != TEXT("free")) Check(Lines.Contains(Beat.Line.CueId), Stage.ToString() + TEXT(": its line was said"));
		Check(Heard.Contains(FName(TEXT("story.stage:") + Stage.ToString())), Stage.ToString() + TEXT(": the stage event was sent"));
	});
	if (Options.bReload && Stage != TEXT("brief")) AddReload(Stage);
}

void FStoryRunner::AddReload(FName Stage)
{
	Add(TEXT("reload ") + Stage.ToString(), [this] {
		UAusteritySave* Save = UAusteritySave::Get(World.Get());
		// Forget what is in memory, so this reads the file.
		Save->SetDirectory(FPaths::GetPath(Save->FileFor(EAusteritySlot::Campaign)));
		Before = Save->Section(EAusteritySlot::Campaign, TEXT("campaign"));
		Check(Before.IsValid(), TEXT("the checkpoint is on disk"));
		State()->SetHeat(1);
		State()->SetMoney(1);
		Check(Story()->Continue(), TEXT("continue accepts the checkpoint"));
	}, [this] { return Story()->IsRunning() && !Story()->IsArriving(); }, 30);
	Add(TEXT("compare ") + Stage.ToString(), [this, Stage] {
		TArray<FString> Off;
		if (Before) Compare(TEXT("save"), MakeShared<FJsonValueObject>(Before), MakeShared<FJsonValueObject>(Story()->Capture()), Off, State()->Stars() > 0);
		Check(Off.IsEmpty(), Stage.ToString() + TEXT(": came back as it was") + (Off.IsEmpty() ? FString() : TEXT(" (") + FString::Join(Off, TEXT("; ")) + TEXT(")")));
	});
}

void FStoryRunner::PressUse(const FString& Name)
{
	// Through the same interface the player's E goes through.
	AActor* Best = nullptr;
	int32 Highest = -1;
	TArray<AActor*> Usable;
	UGameplayStatics::GetAllActorsWithInterface(World.Get(), UAusterityInteractable::StaticClass(), Usable);
	for (AActor* Actor : Usable)
	{
		const IAusterityInteractable* Thing = Cast<IAusterityInteractable>(Actor);
		if (!Thing || Thing->InteractionPrompt(Player()).IsEmpty()) continue;
		if (FVector::Dist(Thing->InteractionPoint(), Player()->GetActorLocation()) > Thing->InteractionRadius()) continue;
		if (Thing->InteractionPriority() > Highest)
		{
			Highest = Thing->InteractionPriority();
			Best = Actor;
		}
	}
	Check(Best != nullptr, Name + TEXT(": something here answers E"));
	if (!Best) return;
	IAusterityInteractable* Thing = Cast<IAusterityInteractable>(Best);
	Record(TEXT("E: ") + Thing->InteractionPrompt(Player()).ToString());
	Thing->Interact(Player());
}

void FStoryRunner::AddUse(const FString& Name, FName Panel)
{
	Add(Name + TEXT(": go"), [this] {
		if (const TOptional<FVector> At = Story()->Target()) MoveOnFoot(*At + FVector(-60, -60, 0));
	}, [this] { return Settled(0.4f); }, 40);
	Add(Name + TEXT(": use"), [this, Name] { PressUse(Name); });
	if (!Panel.IsNone())
		Add(Name + TEXT(": paper"), nullptr, [this, Panel] { return State()->Panel() == Panel; }, 5);
}

void FStoryRunner::Script()
{
	const FStoryPlaces& Places = FStoryPlaces::Get();
	const auto Site = [&Places](const TCHAR* Name) { return Places.Site(Name).At; };
	const auto Stop = [this](const TCHAR* Stage) { return !Options.StopAt.IsNone() && Options.StopAt == Stage; };

	if (Options.bThen) return AddRepair();
	if (Options.bPortrait) return AddPortrait();
	Add(TEXT("start"), nullptr, [this] { return Story()->IsRunning() && !Story()->IsArriving(); }, 60);
	AddArrive(TEXT("brief"), 0, 75);
	if (Options.bHeat) return AddTrail();
	if (Options.bGarage) return AddGarage();

	AddUse(TEXT("bill"), TEXT("bill"));
	Add(TEXT("bill: put it back"), [this] { Send(TEXT("{\"act\":\"cancel\"}")); });
	Add(TEXT("bill: still at Mara"), [this] {
		Check(!State()->HasPanel() && Story()->Stage() == TEXT("brief"), TEXT("leaving the bill keeps the stage"));
	});
	AddUse(TEXT("bill again"), TEXT("bill"));
	Add(TEXT("bill: take"), [this] { Send(TEXT("{\"act\":\"choose\",\"id\":\"take\"}")); });
	AddArrive(TEXT("meter"), 0, 75);
	AddUse(TEXT("meter"), NAME_None);
	AddArrive(TEXT("load"), 1, 75);

	Add(TEXT("load: drive off"), [this] { Story()->Use(); }, [this] { return State()->PlayerVehicle.IsValid(); }, 20);
	AddArrive(TEXT("escape"), 1, 75);
	Add(TEXT("escape: 170 m"), [this, Site] { MoveCar(Site(TEXT("brief")) + FVector(17000, 0, 0), 0); }, [this] { return Settled(0.5f); }, 40);
	Add(TEXT("escape: not yet"), [this] { Check(Story()->Stage() == TEXT("escape"), TEXT("170 m does not clear the cordon")); });
	Add(TEXT("escape: 181 m"), [this, Site] { MoveCar(Site(TEXT("brief")) + FVector(18100, 0, 0), 0); });
	AddArrive(TEXT("alex"), 1, 120);
	if (Stop(TEXT("alex"))) return;

	Add(TEXT("alex: park"), [this, Site] { MoveCar(Site(TEXT("alex")) + FVector(-600, 300, 0), 90); }, [this] { return Settled(0.5f); }, 40);
	AddUse(TEXT("register"), TEXT("meter_register"));
	Add(TEXT("register: kitchen"), [this] { Send(TEXT("{\"act\":\"choose\",\"id\":\"kitchen\"}")); });
	Add(TEXT("register: refused"), [this] {
		Check(State()->Panel() == TEXT("meter_register") && Story()->Stage() == TEXT("alex"), TEXT("a wrong serial keeps the register open"));
		Send(TEXT("{\"act\":\"choose\",\"id\":\"pool\"}"));
	});
	AddArrive(TEXT("nicu"), 2, 120);
	Add(TEXT("nicu: overleaf"), [this] { Check(Heard.Contains(TEXT("receipt:None")), TEXT("the back of the register is in his hand")); });

	AddUse(TEXT("invoice"), NAME_None);
	AddArrive(TEXT("evade"), 3, 120);
	Add(TEXT("evade: lose them"), nullptr, [this] {
		if (Spent > 45 && State()->Stars() > 0)
		{
			Shortcuts.Add(TEXT("clears the stars itself when no patrol gives up within 45 s"));
			State()->SetHeat(0);
		}
		return Story()->Stage() != TEXT("evade");
	}, 90);
	AddArrive(TEXT("petition"), 0, 120);

	AddUse(TEXT("pipes"), TEXT("pipes"));
	Add(TEXT("pipes: floor 1"), [this] {
		Send(TEXT("{\"act\":\"tap\",\"side\":0}"));
		Send(TEXT("{\"act\":\"tap\",\"side\":1}"));
		Check(Story()->Campaign().State.floor == 1, TEXT("the first floor has signed"));
		Send(TEXT("{\"act\":\"tap\",\"side\":1}"));
		Send(TEXT("{\"act\":\"tap\",\"side\":0}"));
		Check(Story()->Campaign().State.floor == 1 && Story()->Campaign().State.note == 0, TEXT("a wrong knock restarts this floor only"));
		Send(TEXT("{\"act\":\"cancel\"}"));
	});
	AddUse(TEXT("pipes again"), TEXT("pipes"));
	Add(TEXT("pipes: finish"), [this] {
		Check(Story()->Campaign().State.floor == 1, TEXT("signed floors stay signed"));
		Tapped = 0;
	}, [this] {
		static const int32 Rest[] = { 1, 1, 0, 0, 0, 1, 0 };
		if (Spent < Tapped * 0.35f) return false;
		if (Tapped < UE_ARRAY_COUNT(Rest)) Send(Rest[Tapped++] ? TEXT("{\"act\":\"tap\",\"side\":1}") : TEXT("{\"act\":\"tap\",\"side\":0}"));
		return Story()->Stage() == TEXT("tower");
	});
	AddArrive(TEXT("tower"), 0, 210);
	// One ending has a friend by the tower. The other pays the administrator.
	if (!Options.bBlock) AddNeighbour();
	const int32 Fee = Options.bBlock ? 20 : 0;

	AddUse(TEXT("tuner"), TEXT("tuner"));
	Add(TEXT("tuner: lock"), nullptr, [this] {
		if (Story()->Stage() == TEXT("hold")) return true;
		const AusStoryView View = Story()->Campaign().View();
		// The needle is read from where the UI reads it.
		if (State()->Panel() == TEXT("tuner") && FMath::Abs(State()->PanelDial - View.band) < View.band_half * 0.7) Send(TEXT("{\"act\":\"lock\"}"));
		return false;
	}, 40);
	AddArrive(TEXT("hold"), 4, 210);
	Add(TEXT("stair: go"), [this] { MoveOnFoot(Story()->City()->Stair()[0].At + FVector(40, 0, 0), 180); }, [this] { return Settled(1); }, 40);
	Add(TEXT("stair: through"), [this, Fee] {
		const int32 Purse = State()->Money();
		if (Options.OnView) Options.OnView(TEXT("city-stair"));
		PressUse(TEXT("stair"));
		Hold = nullptr;
		Check(Story()->City()->Crossings() == 1 && FVector::Dist2D(StoryWorld::Where(World.Get()), Story()->City()->Stair()[1].At) < 500, TEXT("the staircase comes out in the yard"));
		Check(State()->Money() == Purse - Fee, FString::Printf(TEXT("the staircase costs %d lei"), Fee));
		Check(Heard.Contains(TEXT("pursuit.calm:None")), TEXT("the Miliția lose him"));
	}, [this] { return Spent > 1.2f; });
	Add(TEXT("hold: ten seconds"), nullptr, [this] { return Story()->Campaign().State.signal >= 10; }, 20);
	Add(TEXT("hold: walk away"), [this, Site] {
		Note = Story()->Campaign().State.signal;
		MoveOnFoot(Site(TEXT("tower")) + FVector(7000, 0, 0));
	}, [this] { return Settled(2); }, 40);
	Add(TEXT("hold: signal falls"), [this, Site] {
		const double Now = Story()->Campaign().State.signal;
		Check(Now < Note - 0.9 && Now > Note - 2, FString::Printf(TEXT("the signal decays outside 55 m (%.2f to %.2f)"), Note, Now));
		MoveOnFoot(Site(TEXT("tower")) + FVector(500, 0, 0));
	});
	AddArrive(TEXT("gate"), 5, 210 - Fee);
	Add(TEXT("cut: wait"), [this] { MoveOnFoot(AusterityAxes::FromRef(-151, 0, -152), 180); }, [this] { return Story()->City()->IsDark() && Spent > 6; }, 20);
	Add(TEXT("cut: candles"), [this] {
		Check(Heard.Contains(TEXT("life.blackout:None")), TEXT("the broadcast is answered with a power cut"));
		if (Options.OnView) Options.OnView(TEXT("city-candles"));
	}, [this] { return Spent > 1.5f; });
	Add(TEXT("hold: on air"), [this] {
		Check(Lines.Contains(TEXT("storyAir0")) && Lines.Contains(TEXT("storyAir1")) && Lines.Contains(TEXT("storyAir2")), TEXT("all three cuts were heard on air"));
	});

	if (Options.bBlock) AddUse(TEXT("gate by hand"), NAME_None);
	else
	{
		Add(TEXT("gate: take the car"), [this] {
			Shortcuts.Add(TEXT("the car is brought to the gate"));
			StoryWorld::PutInCar(World.Get(), Story()->Dacia());
		}, [this] { return State()->PlayerVehicle.IsValid(); });
		Add(TEXT("gate: too slow"), [this, Site] {
			MoveCar(Site(TEXT("gate")) + FVector(0, -800, 0), 90);
			Story()->Ram(6.5, FVector(0, 650, 0));
			Check(Story()->Stage() == TEXT("gate"), TEXT("23 km/h does not open the gate"));
			Story()->Ram(7.0, FVector(0, 700, 0));
		});
	}
	AddArrive(TEXT("lift"), 0, 210 - Fee);
	if (Options.bBlock)
	{
		Add(TEXT("fuse: go"), [this] { MoveOnFoot(Story()->City()->Fuse() * FVector(1, 1, 0) + FVector(0, 90, 0), -90); }, [this] { return Settled(1); }, 40);
		Add(TEXT("fuse: back in"), [this] {
			if (Options.OnView) Options.OnView(TEXT("city-fuse"));
			PressUse(TEXT("fuse"));
			Check(!Story()->City()->IsDark() && State()->Stars() > 0, TEXT("the fuse brings the light back, and a star"));
		}, [this] { return Spent > 1.5f; });
	}
	else Add(TEXT("lift: dead"), [this] { Check(Story()->City()->IsDark(), TEXT("the lift has no power, so he takes the stairs")); });
	AddUse(TEXT("lift"), NAME_None);
	AddArrive(TEXT("desk"), Options.bBlock ? -1 : 0, 210 - Fee);
	Add(TEXT("desk: upstairs"), [this] {
		Check(Player()->GetActorLocation().Z > Upstairs - 20, TEXT("the lift went up"));
	});
	AddUse(TEXT("valves"), TEXT("valves"));
	Add(TEXT("valves: choose"), [this] {
		Send(Options.bBlock ? TEXT("{\"act\":\"choose\",\"id\":\"block\"}") : TEXT("{\"act\":\"choose\",\"id\":\"city\"}"));
	});
	AddArrive(TEXT("free"), 0, 450 - Fee);
	Add(TEXT("cut: over"), [this] { Check(!Story()->City()->IsDark(), TEXT("the power is back by the end")); });
	Add(TEXT("ending: notice"), nullptr, [this] { return State()->Panel() == TEXT("accounting"); }, 25);
	Add(TEXT("ending: checks"), [this] {
		Check(Heard.Contains(Options.bBlock ? TEXT("story.ending:block") : TEXT("story.ending:city")), TEXT("the ending was announced"));
		Check(Lines.Contains(Options.bBlock ? TEXT("storyBlock") : TEXT("storyFree")), TEXT("Mama called"));
		Send(TEXT("{\"act\":\"choose\",\"id\":\"walk\"}"));
		Check(!State()->HasPanel(), TEXT("the notice was put away"));
	});
	if (Options.bBlock)
	{
		const TArray<FStoryPose> Kiosks = Places.List(TEXT("kiosks"));
		Add(TEXT("free: down"), [this] { Story()->RideLift(); }, [this] { return Story()->Campaign().State.upstairs == 0; });
		for (const TCHAR* Place : { TEXT("tap"), TEXT("laundry"), TEXT("argument"), TEXT("bank") }) AddVisit(Place);
		for (int32 I = 0; I < 3; I++)
		{
			Add(FString::Printf(TEXT("relay %d: go"), I), [this, At = Kiosks[I].At] { MoveOnFoot(At + FVector(-120, 0, 0)); }, [this] { return Settled(0.4f); }, 40);
			Add(FString::Printf(TEXT("relay %d"), I), [this, I] { Story()->TakeRelay(I); });
		}
		Add(TEXT("share"), [this] {
			Check(Story()->Campaign().RelayCount() == 3, TEXT("three relays are pirated"));
			Story()->Share();
			Check(Story()->Campaign().State.supply == AUS_SUPPLY_CITY, TEXT("the block shares its water"));
		});
	}
	Add(TEXT("free: warm"), [this] {
		if (Story()->Campaign().State.upstairs) Story()->RideLift();
		Story()->WarmUp();
		Check(Heard.Contains(TEXT("player.warm:None")), TEXT("the hot water warms him"));
	});
	AddHomecoming();
	AddRiser();
	for (const TCHAR* Place : { TEXT("bath"), TEXT("laundry"), TEXT("argument"), TEXT("bank") }) AddVisit(Place);
	AddVisit(TEXT("tap"), false);
	for (const TCHAR* Node : { TEXT("scara-b"), TEXT("pool") }) AddGauge(Node);
	if (Options.bReload) AddReload(TEXT("free"));
}

/** Parks at Scara B, turns the engine off and walks to the door. Both windows must have shouted before he gets there. */
void FStoryRunner::AddHomecoming()
{
	const FStoryPlaces& Places = FStoryPlaces::Get();
	const FVector Door = Places.Read(TEXT("stations"), TEXT("landing")).At + FVector(0, 220, 0);
	FStoryPose Kerb;
	for (const TSharedPtr<FJsonObject>& Outing : StoryJson::Children(*Places.Root, TEXT("outings")))
		if (StoryJson::String(*Outing, TEXT("id")) == TEXT("line"))
			if (const TSharedPtr<FJsonObject> Spot = StoryJson::Child(*Outing, TEXT("car"))) Kerb = FStoryPlaces::Pose(*Spot);
	Add(TEXT("home: drive"), [this, Kerb] {
		StoryWorld::PutInCar(World.Get(), Story()->Dacia());
		MoveCar(Kerb.At, Kerb.Yaw);
		if (IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(Story()->Dacia())) Wheel->SetEngine(true);
	}, [this] { return Settled(3); }, 40);
	Add(TEXT("home: engine off"), [this] {
		Check(!Lines.Contains(TEXT("codaWater")), TEXT("nobody shouts while the engine runs"));
		Cast<IAusterityVehicle>(Story()->Dacia())->SetEngine(false);
	}, [this] { return Spent > 1; });
	Add(TEXT("home: step out"), [this, Kerb] {
		Check(Story()->Ending().Now() == FStoryCoda::EStep::Quiet, TEXT("the metal ticks before anybody speaks"));
		Check(State()->Objective().Id == Story()->Stage(), TEXT("the ending keeps its card outside the shop"));
		MoveOnFoot(Kerb.At + FVector(0, -190, 0), -90);
	});
	Add(TEXT("home: walk to the stairwell"), [this] { Walked = -1; Paced = 0; }, [this, Door] {
		const FVector Here = StoryWorld::Where(World.Get());
		const double Left = FVector::Dist2D(Here, Door);
		if (Lines.Contains(TEXT("codaShut")) && Walked < 0) Walked = Left / 100;
		if (Left < 60) return true;
		const double Step = 190 * (Spent - Paced);
		Paced = Spent;
		const FVector Way = (Door - Here).GetSafeNormal2D();
		if (Step > 0) StoryWorld::PutOnFoot(World.Get(), Here + Way * FMath::Min(Step, Left), Way.Rotation().Yaw);
		return false;
	}, 40);
	Add(TEXT("home: both windows"), [this] {
		Check(Lines.Contains(TEXT("codaWater")), TEXT("a window shouts that there is water"));
		Check(Lines.Contains(TEXT("codaShut")) && Walked > 1, FString::Printf(TEXT("another one answers before the stairwell (%.1f m from the door)"), Walked));
		Check(Lines.Find(TEXT("codaWater")) < Lines.Find(TEXT("codaShut")), TEXT("in that order"));
	});
}

void FStoryRunner::AddVisit(FName Id, bool bExpected)
{
	const FStoryAfterPlace* Place = FStoryAfter::Get().Places.FindByPredicate([Id](const FStoryAfterPlace& Each) { return Each.Id == Id; });
	if (!Place)
	{
		Failures.Add(TEXT("No place called ") + Id.ToString());
		return;
	}
	const FString Name = TEXT("after: ") + Id.ToString();
	Add(Name + TEXT(": go"), [this, Place] { MoveOnFoot(Place->View.At, Place->View.Yaw); }, [this] { return Settled(3); }, 40);
	if (!bExpected)
		return Add(Name + TEXT(": gone"), [this, Id, Name] {
			const int32 Said = Story()->Aftermath()->Heard(Id);
			Story()->Aftermath()->Talk(Id);
			Check(Story()->Aftermath()->Heard(Id) == Said, Name + TEXT(": nobody is left here"));
		});
	Add(Name + TEXT(": talk"), [this, Id, Name] {
		Note = Story()->Aftermath()->Heard(Id);
		PressUse(Name);
		Check(Story()->Aftermath()->Heard(Id) == Note + 1, Name + TEXT(": somebody has something to say"));
		if (Options.OnView) Options.OnView(FName(*(TEXT("after-") + Story()->Aftermath()->Now().ToString() + TEXT("-") + Id.ToString())));
	}, [this] { return Spent > 1.5f; });
}

/** The repair of 1989, found on the way home. */
void FStoryRunner::AddRiser()
{
	const FStoryPose Hatch = UAusterityLife::Station(TEXT("riser"));
	Add(TEXT("riser: go"), [this, Hatch] { MoveOnFoot(Hatch.At + FVector(-75, -70, 0), 28); }, [this] { return Settled(1); }, 40);
	Add(TEXT("riser: open"), [this] { PressUse(TEXT("riser")); }, [this] { return State()->Panel() == TEXT("form") && Spent > 1; }, 5);
	Add(TEXT("riser: read"), [this] {
		Check(UAusterityLife::Get(World.Get())->Page() == TEXT("panel1989"), TEXT("a name in pencil and a postcard behind the cover"));
		if (Options.OnView) Options.OnView(TEXT("riser-paper"));
	}, [this] { return Spent > 1.5f; });
	Add(TEXT("riser: quarter turn"), [this] {
		Check(UAusterityLife::Get(World.Get())->ChooseTitled(TEXT("Un sfert de tură")), TEXT("the elbow takes a quarter turn"));
		if (Options.OnView) Options.OnView(TEXT("riser"));
	}, [this] { return Spent > 1.5f; });
	Add(TEXT("riser: held"), [this] { Check(UAusterityLife::Get(World.Get())->Pocket.Book().Repair == 3 && !State()->HasPanel(), TEXT("and holds")); });
}

void FStoryRunner::AddRepair()
{
	const auto Life = [this]() -> UAusterityLife& { return *UAusterityLife::Get(World.Get()); };
	const auto View = [this](const TCHAR* Name) { if (Options.OnView) Options.OnView(Name); };
	const auto Go = [this](const TCHAR* Id, const FVector& Off, float Yaw) {
		const FVector At = UAusterityLife::Station(Id).At + Off;
		Add(FString(Id) + TEXT(": go"), [this, At, Yaw] { MoveOnFoot(At, Yaw); }, [this] { return Settled(1.5f); }, 40);
		Add(FString(Id) + TEXT(": E"), [this, Name = FString(Id)] { PressUse(Name); }, [this] { return State()->HasPanel() && Spent > 1; }, 5);
	};
	const auto Pick = [this, Life](const TCHAR* Title) {
		Add(Title, [this, Life, Title] { Check(Life().ChooseTitled(Title), FString::Printf(TEXT("„%s” is on the paper"), Title)); }, [this] { return Spent > 0.6f; });
	};
	const auto Shot = [this, View](const TCHAR* Name) { Add(Name, [View, Name] { View(Name); }, [this] { return Spent > 1.5f; }); };

	Add(TEXT("1989: arrive"), [this, Life] {
		if (!Life().IsThen()) Check(Life().BeginOuting(TEXT("line")), TEXT("the queue at Alimentara starts"));
	}, [Life] { return Life().IsThen() && !Life().IsArriving(); }, 90);
	Shot(TEXT("then-start"));
	const FVector Step(-60, 0, 0);
	Go(TEXT("riser"), Step, 0);
	Shot(TEXT("then-cut"));
	Pick(TEXT("Vedem noi"));
	Pick(TEXT("Apucă-te de treabă"));
	Add(TEXT("1989: no elbow yet"), [this, Life] {
		Check(Life().Pocket.Book().Repair == 1 && Life().Reply().Contains(TEXT("elbow")), TEXT("nobody mends a riser without an elbow"));
		Life().Close();
	});
	Go(TEXT("inspection"), Step, 0);
	Pick(TEXT("Start shift"));
	Add(TEXT("1989: the shift starts"), nullptr, [Life] { return Life().Shift.IsValid(); }, 8);
	Shot(TEXT("then-shift"));
	Add(TEXT("1989: eight pieces"), nullptr, [this, Life] {
		if (!Life().Shift.IsValid()) return true;
		const FLifeShift& Work = *Life().Shift;
		if (Work.IsMoving()) return false;
		const FLifeShift::FPart& Part = Work.Part();
		Send(Part.Holes == 4 && Part.Diameter >= 62 && Part.Diameter <= 66 ? TEXT("{\"act\":\"pass\"}") : TEXT("{\"act\":\"return\"}"));
		return false;
	}, 90);
	Add(TEXT("1989: paid"), [this, Life, View] {
		Check(Life().Pocket.Book().Shifts > 0 && Life().Pocket.HasSpanner(), TEXT("a perfect shift brings the elbow and the spanner"));
		View(TEXT("then-payslip"));
	}, [this] { return Spent > 1.5f; });
	Add(TEXT("1989: leave the factory"), [Life] { Life().Close(); });
	Go(TEXT("riser"), Step, 0);
	Pick(TEXT("Apucă-te de treabă"));
	Pick(TEXT("Pune cotul"));
	Add(TEXT("1989: a cold bath"), [this, Life] { Check(!Life().Reply().IsEmpty(), TEXT("the wrong order gets him wet")); });
	Pick(TEXT("Închide turul"));
	Pick(TEXT("Pune cotul"));
	Shot(TEXT("then-order"));
	Pick(TEXT("Dă drumul pe retur"));
	Pick(TEXT("Ilie, ap. 16"));
	Shot(TEXT("then-mended"));
	Add(TEXT("1989: signed"), [this] {
		Check(UAusterityLife::Get(World.Get())->Pocket.Book().Repair == 3 && FStoryAfter::Signature(World.Get()) == TEXT("ilie"), TEXT("the profile keeps the name in pencil"));
		Story()->Begin();
	}, [this] { return Story()->IsRunning() && !Story()->IsArriving(); }, 60);
	AddArrive(TEXT("brief"), 0, 75);
	AddRiser();
	Add(TEXT("2039: his own name"), [this] { Check(UAusterityLife::Get(World.Get())->RiserHand() == TEXT("ilie"), TEXT("the campaign finds the name from 1989")); });
}

void FStoryRunner::AddNeighbour()
{
	const auto City = [this] { return Story()->City(); };
	Add(TEXT("neighbour: go"), [this, City] { MoveOnFoot(City()->Kerb() + FVector(20, -170, 0), 90); }, [this] { return Settled(4); }, 40);
	Add(TEXT("neighbour: ask"), [this, City] {
		PressUse(TEXT("neighbour"));
		Check(City()->Ride() == AAusterityCity::ERide::Asked, TEXT("Nea Costel wants to go to the TV tower"));
		if (Options.OnView) Options.OnView(TEXT("city-costel"));
	}, [this] { return Spent > 1.5f; });
	Add(TEXT("neighbour: a car"), [this, City] {
		Shortcuts.Add(TEXT("the car is brought to the neighbour"));
		StoryWorld::PutInCar(World.Get(), Story()->Dacia());
		MoveCar(City()->Kerb() + FVector(-350, 330, 0), 180);
	}, [City] { return City()->Ride() == AAusterityCity::ERide::Seated; }, 45);
	Add(TEXT("neighbour: drive"), [this, City] {
		Check(City()->Ride() == AAusterityCity::ERide::Seated, TEXT("he gets in"));
		MoveCar(FStoryPlaces::Get().Site(TEXT("tower")).At + FVector(0, -900, 0), 0);
	}, [this, City] { return City()->Ride() == AAusterityCity::ERide::Home && Settled(1.5f); }, 60);
	Add(TEXT("neighbour: home"), [this] { Check(Heard.Contains(TEXT("story.city:home")), TEXT("he is home, and owes Ilie a staircase")); });
}

void FStoryRunner::AddGauge(FName Id)
{
	const FStoryNetwork& Network = FStoryNetwork::Get();
	const int32 Node = Network.Find(Id);
	if (Node == INDEX_NONE)
	{
		Failures.Add(TEXT("No manhole called ") + Id.ToString());
		return;
	}
	const FString Name = TEXT("heat: ") + Id.ToString();
	Add(Name + TEXT(": go"), [this, Where = Network.Nodes[Node].At] { MoveOnFoot(Where + FVector(-170, -20, 0), 14); }, [this] { return Settled(4); }, 40);
	Add(Name + TEXT(": gauge"), [this, Id, Name] {
		PressUse(Name);
		Check(Story()->Network()->HasRead(Id), Name + TEXT(": the gauge was read"));
		if (Options.OnView) Options.OnView(FName(*(TEXT("heat-") + Id.ToString() + FString::Printf(TEXT("-%d"), FMath::RoundToInt32(Story()->Network()->Celsius(Id))))));
	}, [this] { return Spent > 2; });
}

void FStoryRunner::AddTrail()
{
	for (const TCHAR* Node : { TEXT("scara-b"), TEXT("obor"), TEXT("magheru"), TEXT("dorobanti"), TEXT("pool") }) AddGauge(Node);
	const FStoryNetwork& Network = FStoryNetwork::Get();
	const TSharedPtr<FJsonObject> Spot = StoryJson::Child(*Network.Book, TEXT("at"));
	const FVector Shelf = Network.Nodes[Network.Find(TEXT("pool"))].At + AusterityAxes::FromRef(StoryJson::Number(*Spot, TEXT("dx")), 0, StoryJson::Number(*Spot, TEXT("dz")));
	Add(TEXT("heat: to the book"), [this, Shelf] { MoveOnFoot(Shelf + FVector(-95, 60, 0), -20); }, [this] { return Settled(1.5f); }, 40);
	Add(TEXT("heat: the book"), [this] {
		Story()->Network()->EaseValve();
		Check(!Story()->Network()->IsEased(), TEXT("nobody knows which valve it is yet"));
		PressUse(TEXT("book"));
		Check(UAusterityLife::Get(World.Get())->Page() == TEXT("valvebook"), TEXT("the valve book opens"));
		if (Options.OnView) Options.OnView(TEXT("heat-book"));
	}, [this] { return Spent > 2; });
	Add(TEXT("heat: copy"), [this] { Check(UAusterityLife::Get(World.Get())->ChooseTitled(TEXT("Copiază pagina")) && Story()->Network()->HasCopied(), TEXT("the page is copied")); }, [this] { return Spent > 1; });
	Add(TEXT("heat: to the valve"), [this, Where = Network.Nodes[Network.Find(TEXT("victoriei"))].At] { MoveOnFoot(Where + FVector(-170, -20, 0), 0); }, [this] { return Settled(4); }, 40);
	Add(TEXT("heat: a quarter turn"), [this] {
		Note = Story()->Network()->Celsius(TEXT("scara-b"));
		PressUse(TEXT("valve 3"));
		Check(Story()->Network()->IsEased() && Story()->Network()->Celsius(TEXT("scara-b")) > Note + 8, TEXT("Scara B goes from cold to lukewarm"));
		if (Options.OnView) Options.OnView(TEXT("heat-valve"));
	}, [this] { return Spent > 2; });
	AddGauge(TEXT("scara-b"));
	Add(TEXT("heat: dispatch knows"), [this] { Check(Story()->Network()->News().Log.Num() == 2 && Story()->Network()->News().Block > 20, TEXT("the dispatch log has noticed")); });
	if (Options.bReload) AddReload(TEXT("brief"));
}

/** The Dacia's brakes are on trial here, not the other drivers. */
void FStoryRunner::Traffic(bool bOn)
{
	UClass* Class = FindObject<UClass>(nullptr, TEXT("/Script/AusterityStreets.AusterityStreets"));
	UObject* Streets = Class ? World->GetSubsystemBase(Class) : nullptr;
	UFunction* Switch = Streets ? Streets->FindFunction(TEXT("SetTraffic")) : nullptr;
	if (Switch) Streets->ProcessEvent(Switch, &bOn);
}

void FStoryRunner::AddBraking(const FString& Name, TFunction<void(double)> Judge)
{
	const auto Yard = [this] { return Story()->Garage(); };
	Add(Name + TEXT(": to the boulevard"), [this, Yard] {
		Shortcuts.Add(TEXT("a stand-in driver holds the wheel straight, so that only the brakes can turn the car, on a street without traffic"));
		Traffic(false);
		MoveOnFoot(Yard()->Bench() + FVector(300, 500, 0), 90);
		Placed = -1;
	}, [this] {
		if (Placed >= 0) return Spent - Placed > 2.5;
		// Once the street is there, and nobody is in the way or about to run into it.
		if (!Settled(2.5f)) return false;
		AActor* Car = Story()->Dacia();
		const FVector Start = AusterityAxes::FromRef(627.4, 0, 52);
		const TOptional<double> Floor = StoryActors::Ground(World.Get(), Start, { Car });
		TArray<AActor*> Others;
		UGameplayStatics::GetAllActorsWithInterface(World.Get(), UAusterityVehicle::StaticClass(), Others);
		const bool bBusy = Others.ContainsByPredicate([Car, &Start](const AActor* Other) {
			const FVector Off = Other->GetActorLocation() - Start;
			return Other != Car && FMath::Abs(Off.Y) < 230 && Off.X > -2500 && Off.X < 11000;
		});
		if (!Floor || (bBusy && Spent < 45)) return false;
		Car->SetActorLocationAndRotation(FVector(Start.X, Start.Y, *Floor + 8), FRotator::ZeroRotator, false, nullptr, ETeleportType::ResetPhysics);
		Placed = Spent;
		return false;
	}, 70);
	Add(Name + TEXT(": brake"), [this] {
		bBraking = false;
		IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(Story()->Dacia());
		Wheel->SetDriver(EAusterityDriver::Civilian, nullptr);
		Wheel->SetEngine(true);
	}, [this] {
		AActor* Car = Story()->Dacia();
		IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(Car);
		const float Fast = Wheel->VehicleStatus().SpeedKmh;
		FAusterityDriveInput Feet;
		// On a busy machine the physics fall behind the clock, so the patience is for a slow computer and not for a slow car.
		if (!bBraking && (Fast > 50 || Spent > 45))
		{
			bBraking = true;
			Note = Car->GetActorRotation().Yaw;
			Aside = Car->GetActorLocation().Y;
			Kmh = Fast;
			Record(FString::Printf(TEXT("brakes at %.0f km/h"), Fast));
		}
		(bBraking ? Feet.Brake : Feet.Throttle) = bBraking ? 0.75f : 1;
		Wheel->SetDriveInput(Feet);
		if (!bBraking || FMath::Abs(Fast) > 1.5f) return false;
		Note = FRotator::NormalizeAxis(Car->GetActorRotation().Yaw - Note);
		Aside = Car->GetActorLocation().Y - Aside;
		return true;
	}, 70);
	Add(Name + TEXT(": how straight"), [this, Judge, Name] {
		IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(Story()->Dacia());
		FAusterityDriveInput Feet;
		Feet.Brake = 1;
		Wheel->SetDriveInput(Feet);
		Wheel->SetDriver(EAusterityDriver::Nobody, nullptr);
		Traffic(true);
		Check(Kmh > 40, TEXT("the Dacia got up to speed"));
		Record(FString::Printf(TEXT("%s: turned %.2f degrees, %.0f cm aside, front brakes %.0f and %.0f degrees"), *Name, Note, Aside, Story()->Garage()->Warmth(0), Story()->Garage()->Warmth(1)));
		Judge(Note);
	});
}

void FStoryRunner::AddGarage()
{
	const auto Yard = [this] { return Story()->Garage(); };
	const auto Life = [this] { return UAusterityLife::Get(World.Get()); };
	const auto View = [this](const TCHAR* Name) { if (Options.OnView) Options.OnView(Name); };
	const auto Pick = [this, Life](const TCHAR* Name, const TCHAR* Title) {
		Add(FString(TEXT("garage: ")) + Name, [this, Life, Title] { Check(Life()->ChooseTitled(Title), FString(TEXT("there is a row ")) + Title); }, [this] { return Spent > 0.6f; });
	};
	const auto Ask = [this, Yard](const TCHAR* Name) {
		Add(FString(TEXT("garage: to ")) + Name, [this, Yard] {
			const FVector Bay = Yard()->Yard();
			AActor* Car = Story()->Dacia();
			Car->SetActorLocationAndRotation(FVector(Bay.X - 200, Bay.Y, StoryActors::Ground(World.Get(), Bay, { Car }).Get(Bay.Z) + 8), FRotator::ZeroRotator, false, nullptr, ETeleportType::ResetPhysics);
			MoveOnFoot(Yard()->Bench() + FVector(150, -40, 0), 180);
		}, [this] { return Settled(3); }, 40);
		Add(FString(TEXT("garage: ")) + Name, [this] { PressUse(TEXT("nea Fănică")); }, [this] { return Spent > 1; });
	};
	Add(TEXT("garage: nothing wrong yet"), [this, Yard] {
		Check(Yard()->Fault() == AAusterityGarage::EFault::Sound, TEXT("the Dacia starts sound"));
	});
	AddBraking(TEXT("garage: sound"), [this](double Turn) { Check(FMath::Abs(Turn) < 1, TEXT("a sound Dacia brakes straight")); });
	Add(TEXT("garage: the caliper"), [this, Yard] {
		Shortcuts.Add(TEXT("the caliper seizes at once, the story does it after the patrols are lost"));
		Yard()->Break();
	});
	AddBraking(TEXT("garage: pulls"), [this, Yard](double Turn) {
		Check(Turn < -1.5, TEXT("the car turns left under braking"));
		Check(Yard()->Warmth(0) > Yard()->Warmth(1) + 12, TEXT("the left brake did all the work"));
	});
	AddBraking(TEXT("garage: pulls again"), [this](double Turn) { Check(Turn < -1.5, TEXT("it does it every time")); });
	Add(TEXT("garage: to the wheels"), [this] {
		const AActor* Car = Story()->Dacia();
		MoveOnFoot(Car->GetActorLocation() + Car->GetActorForwardVector() * 300, Car->GetActorRotation().Yaw + 180);
	}, [this] { return Settled(1.5f); }, 30);
	Add(TEXT("garage: feel them"), [this, View] {
		PressUse(TEXT("wheels"));
		Check(Heard.Contains(TEXT("story.garage:felt")), TEXT("warm hand, cold hand"));
		View(TEXT("garage-1-wheels"));
	}, [this] { return Spent > 1.5f; });
	Ask(TEXT("the diagnosis"));
	Add(TEXT("garage: the question"), [this, Life, View] {
		Check(Life()->Page() == TEXT("garage"), TEXT("nea Fănică asks which wheel"));
		View(TEXT("garage-2-diagnosis"));
	}, [this] { return Spent > 1; });
	// Wrong first. It costs money and leaves the pull.
	Pick(TEXT("guess the tracking"), TEXT("Direcția nu e dreaptă"));
	Pick(TEXT("a note"), TEXT("Bani"));
	Pick(TEXT("too little"), TEXT("Bate palma"));
	Add(TEXT("garage: he refuses"), [this] { Check(!Heard.Contains(TEXT("story.garage:deal")), TEXT("20 lei do not buy it")); });
	Pick(TEXT("petrol"), TEXT("Cinci litri de benzină"));
	Pick(TEXT("shake"), TEXT("Bate palma"));
	Add(TEXT("garage: a deal"), [this] { Check(Heard.Contains(TEXT("story.garage:deal")) && State()->Money() == 55, TEXT("20 lei and five litres do")); });
	for (const TCHAR* Step : { TEXT("Slăbește piulițele"), TEXT("Urcă pe rampe"), TEXT("Schimbă piesa"), TEXT("Scoate aerul din frâne"), TEXT("Strânge în cruce și coboară") }) Pick(Step, Step);
	Add(TEXT("garage: no better"), [this, Yard, Life] {
		Check(Yard()->Fault() == AAusterityGarage::EFault::Pulling && Yard()->Strength() < 0 && Life()->Page().IsNone(), TEXT("the wrong part changes nothing"));
	});
	Ask(TEXT("the second opinion"));
	Pick(TEXT("guess the right one"), TEXT("Etrierul din dreapta nu mai strânge"));
	Pick(TEXT("a note again"), TEXT("Bani"));
	Pick(TEXT("two notes"), TEXT("Bani"));
	Pick(TEXT("the spare"), TEXT("Roata de rezervă"));
	Add(TEXT("garage: the table"), [View] { View(TEXT("garage-3-barter")); }, [this] { return Spent > 1; });
	Pick(TEXT("shake again"), TEXT("Bate palma"));
	Pick(TEXT("lift too early"), TEXT("Urcă pe rampe"));
	Add(TEXT("garage: he explains"), [this, Yard] { Check(!Yard()->IsOnRamps(), TEXT("nobody lifts a wheel with tight nuts")); });
	Pick(TEXT("nuts"), TEXT("Slăbește piulițele"));
	Pick(TEXT("lift"), TEXT("Urcă pe rampe"));
	Add(TEXT("garage: on the ramps"), [this, Yard, Life] {
		Life()->Close();
		Check(Yard()->IsOnRamps(), TEXT("the Dacia is on the ramps"));
		MoveOnFoot(Yard()->Yard() + FVector(-60, -430, 0), 65);
	}, [this] { return Spent > 2.5f; });
	Add(TEXT("garage: it stays up"), [this, View] {
		const FRotator Lean = Story()->Dacia()->GetActorRotation();
		Record(FString::Printf(TEXT("on the ramps: nose up %.1f degrees, roll %.1f"), Lean.Pitch, Lean.Roll));
		Check(Lean.Pitch > 2 && FMath::Abs(Lean.Roll) < 3, TEXT("nose up and level"));
		View(TEXT("garage-4-ramps"));
	}, [this] { return Spent > 1; });
	Add(TEXT("garage: back to him"), [this, Yard] { MoveOnFoot(Yard()->Bench() + FVector(150, -40, 0), 180); }, [this] { return Settled(1); }, 30);
	Add(TEXT("garage: go on"), [this] { PressUse(TEXT("nea Fănică")); }, [this] { return Spent > 1; });
	for (const TCHAR* Step : { TEXT("Schimbă piesa"), TEXT("Scoate aerul din frâne"), TEXT("Strânge în cruce și coboară") }) Pick(Step, Step);
	Add(TEXT("garage: two tyres"), [View] { View(TEXT("garage-5-tyres")); }, [this] { return Spent > 1; });
	Pick(TEXT("the patched one"), TEXT("Cea peticită"));
	Add(TEXT("garage: fixed"), [this, Yard] {
		Check(Yard()->Fault() == AAusterityGarage::EFault::Fixed && Yard()->Tyre() == TEXT("soft") && State()->Money() == 15, TEXT("a used caliper, a patched tyre, 40 lei and no spare"));
	}, [this] { return Spent > 1.5f; });
	Add(TEXT("garage: the red hubcap"), [this] {
		const AActor* Car = Story()->Dacia();
		Check(Car->GetComponentsByTag(UActorComponent::StaticClass(), TEXT("RedCap")).Num() == 1, TEXT("one red hubcap"));
		MoveOnFoot(Car->GetActorLocation() + Car->GetActorForwardVector() * 190 - Car->GetActorRightVector() * 340, Car->GetActorRotation().Yaw + 62);
	}, [this] { return Settled(1.5f); }, 30);
	Add(TEXT("garage: look at it"), [View] { View(TEXT("garage-6-redcap")); }, [this] { return Spent > 1.2f; });
	AddBraking(TEXT("garage: repaired"), [this](double Turn) { Check(FMath::Abs(Turn) < 1, TEXT("it brakes straight again")); });
	if (Options.bReload) AddReload(TEXT("brief"));
}

void FStoryRunner::AddPortrait()
{
	const auto Life = [this]() -> UAusterityLife& { return *UAusterityLife::Get(World.Get()); };
	const auto View = [this](const TCHAR* Name) { if (Options.OnView) Options.OnView(Name); };
	const FStoryPose Gate = FLifeFamily::Gate();
	Add(TEXT("portrait: arrive"), [this, Life] {
		if (!Life().IsThen()) Check(Life().BeginOuting(TEXT("ignat")), TEXT("Ignat in Satul Nou starts"));
	}, [Life] { return Life().IsThen() && !Life().IsArriving(); }, 90);
	Add(TEXT("portrait: the red Dacia"), [this, Life, Gate] {
		Shortcuts.Add(TEXT("the savings book is stamped and the red Dacia is brought to the gate"));
		State()->AddMoney(200, TEXT("CEC"));
		Life().Pocket.SaveAtCec(200);
		for (int32 Step = 1; Step <= 4; Step++) Life().Pocket.StampPassbook(Step);
		IFileManager::Get().Delete(*FLifeFamily::Print());
		// Seven metres short of the gate: the car of this start is parked right in front of it.
		const FRotator Along(0, Gate.Yaw, 0);
		Gift = StoryWorld::SpawnCar(World.Get(), 8, FTransform(Along, Gate.At - Along.Vector() * 700), true, TEXT("prize"));
		StoryWorld::PutInCar(World.Get(), Gift.Get());
	}, [this, Life] { return Spent > 3 && Life().Family.IsNearby(); }, 20);
	Add(TEXT("portrait: not a scratch"), [this] {
		const IAusterityVehicle* Body = Cast<IAusterityVehicle>(Gift.Get());
		Check(Body && Body->VehicleStatus().Condition > 99, TEXT("the red Dacia arrives without a dent"));
	});
	Add(TEXT("portrait: E"), [this, Life] { Check(Life().Family.Use() && Life().Family.IsActive(), TEXT("Dad comes out to the gate")); });
	const TPair<double, const TCHAR*> Cuts[] = { { 1.6, TEXT("portrait-1-car") }, { 4.2, TEXT("portrait-2-dad") }, { 9.6, TEXT("portrait-3-newspaper") }, { 15.2, TEXT("portrait-4-come") } };
	for (const TPair<double, const TCHAR*>& Cut : Cuts)
		Add(Cut.Value, nullptr, [this, View, Life, When = Cut.Key, Name = Cut.Value] {
			// Measured from the caption clock of the scene, which a picture does not stop.
			if (Life().Family.Seconds() < When) return false;
			View(Name);
			return true;
		}, 30);
	Add(TEXT("portrait: ready"), nullptr, [Life] { return Life().Family.IsReady(); }, 30);
	Add(TEXT("portrait: shutter"), [this, Life] { Life().Family.Expose(); }, [Life] { return FLifeFamily::HasPrint(); }, 10);
	Add(TEXT("portrait: leave"), [this, Life, View] {
		Check(FLifeFamily::HasPrint(), TEXT("the print is on disk"));
		View(TEXT("portrait-5-print"));
	}, [this] { return Spent > 1.5f; });
	Add(TEXT("portrait: home"), [this, Life] {
		Life().Family.Finish();
		MoveOnFoot(AusterityAxes::FromRef(593.3, 0, 1.15), 0);
	}, [this] { return Settled(3); }, 40);
	Add(TEXT("portrait: beside the telephone"), [View] { View(TEXT("portrait-6-home")); }, [this] { return Spent > 1.5f; });
}

// ---- In the running game ----

bool UAusterityPlaythrough::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* InWorld = Cast<UWorld>(Outer);
	return Super::ShouldCreateSubsystem(Outer) && InWorld && InWorld->IsGameWorld() && FCString::Strifind(FCommandLine::Get(), TEXT("-AusterityPlaythrough="));
}

TStatId UAusterityPlaythrough::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UAusterityPlaythrough, STATGROUP_Tickables); }

void UAusterityPlaythrough::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	FString Endings;
	FParse::Value(FCommandLine::Get(), TEXT("AusterityPlaythrough="), Endings);
	bShots = FParse::Param(FCommandLine::Get(), TEXT("AusterityShots"));
	Endings.ParseIntoArray(Queue, TEXT("+"));
	if (Queue.IsEmpty()) return;
	const FString First = Queue[0];
	Queue.RemoveAt(0);
	Play(First);
}

void UAusterityPlaythrough::Play(const FString& Ending)
{
	FString StopAt;
	FParse::Value(FCommandLine::Get(), TEXT("AusterityStopAt="), StopAt);
	FString Out;
	Folder = (FParse::Value(FCommandLine::Get(), TEXT("AusterityOut="), Out) ? Out : FPaths::ProjectSavedDir()) / TEXT("Playthrough") / Ending;
	IFileManager::Get().MakeDirectory(*Folder, true);
	// Never over the player's own campaign.
	UAusteritySave* Save = UAusteritySave::Get(this);
	Save->SetDirectory(Folder / TEXT("save"));
	for (const EAusteritySlot Slot : { EAusteritySlot::Campaign, EAusteritySlot::Outing, EAusteritySlot::Profile }) Save->Clear(Slot);
	FStoryRunner::FOptions Options;
	Options.bThen = Ending == TEXT("1989");
	Options.bPortrait = Ending == TEXT("portrait");
	Options.bHeat = Ending == TEXT("heat");
	Options.bGarage = Ending == TEXT("garage");
	Options.bBlock = Ending == TEXT("block");
	Options.bReload = FParse::Param(FCommandLine::Get(), TEXT("AusterityReload"));
	if (!StopAt.IsEmpty()) Options.StopAt = FName(StopAt);
	Options.OnStage = [this](FName Stage) {
		ShotName = Stage.ToString();
		ShotDue = 1.2f;
	};
	Options.OnView = [this](FName View) {
		ShotName = View.ToString();
		ShotDue = 0.8f;
	};
	Runner = MakeShared<FStoryRunner>(GetWorld(), Options);
}

void UAusterityPlaythrough::Deinitialize()
{
	Runner.Reset();
	Super::Deinitialize();
}

void UAusterityPlaythrough::Tick(float Seconds)
{
	Super::Tick(Seconds);
	if (ShotDue > 0 && (ShotDue -= Seconds) <= 0 && bShots)
		FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(Folder / ShotName + TEXT(".png")), true, false);
	if (QuitIn > 0)
	{
		if ((QuitIn -= Seconds) > 0) return;
		if (Queue.IsEmpty()) return FPlatformMisc::RequestExitWithStatus(false, bAllPassed ? 0 : 1);
		const FString Next = Queue[0];
		Queue.RemoveAt(0);
		Runner.Reset();
		// As the menu does, without loading the level again.
		UAusterityStory* Story = UAusterityStory::Get(this);
		Story->Stop();
		UAusterityState::Get(this)->SetHeat(0);
		Play(Next);
		if (Next != TEXT("1989") && Next != TEXT("portrait")) Story->Begin();
		return;
	}
	// The last picture of a stage must not show the next one.
	if (bShots && ShotDue > 0) return;
	if (!Runner || Runner->Tick(Seconds)) return;
	TArray<FString> Out = Runner->Trace;
	for (const FString& Shortcut : Runner->Shortcuts) Out.Add(StoryJson::Text(StoryJson::Make({ { TEXT("shortcut"), Shortcut } })));
	Out.Add(StoryJson::Text(StoryJson::Make({ { TEXT("passed"), Runner->Passed() }, { TEXT("failures"), Runner->Failures.Num() } })));
	FFileHelper::SaveStringArrayToFile(Out, *(Folder / TEXT("trace.jsonl")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	for (const FString& Failure : Runner->Failures) UE_LOG(LogAusterity, Error, TEXT("Playthrough: %s"), *Failure);
	UE_LOG(LogAusterity, Display, TEXT("Playthrough %s, trace in %s"), Runner->Passed() ? TEXT("PASSED") : TEXT("FAILED"), *Folder);
	bAllPassed &= Runner->Passed();
	QuitIn = 1.5f;
}
