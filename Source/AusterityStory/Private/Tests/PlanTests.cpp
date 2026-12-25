#if WITH_DEV_AUTOMATION_TESTS

#include "AusterityAxes.h"
#include "AusterityEvents.h"
#include "AusterityLife.h"
#include "AusterityMerits.h"
#include "AusterityNight.h"
#include "AusterityPlan.h"
#include "EngineUtils.h"
#include "LifeData.h"
#include "StoryJson.h"
#include "StoryTestCity.h"

using namespace StoryTests;

namespace
{
	/** Jobs, tapes and nights with a car that goes where it is put. */
	struct FErrands : FTestCity
	{
		FAutomationTestBase& Test;
		UAusterityPlan& Plan;
		UAusterityNight& Night;
		UAusterityMerits& Merits;
		UAusterityLife& Life;
		TArray<FString> Heard;
		/** What the UI shows. */
		FString Model;

		FErrands(FAutomationTestBase& InTest, const FString& Folder)
			: FTestCity(Folder), Test(InTest), Plan(*UAusterityPlan::Get(World)), Night(*UAusterityNight::Get(World)), Merits(*UAusterityMerits::Get(World)), Life(*UAusterityLife::Get(World))
		{
			State()->OnPanel.AddLambda([this](FName, const FString& Json) { Model = Json; });
			State()->OnPanelUpdated.AddLambda([this](FName, const FString& Json) { Model = Json; });
			UAusterityEvents::Get(World)->On(NAME_None).AddLambda([this](const FAusterityEvent& Event) { Heard.Add(Event.Name.ToString() + TEXT(" ") + Event.Id.ToString()); });
		}

		bool Until(TFunctionRef<bool()> Done, float Limit = 30)
		{
			for (float T = 0; T < Limit && !Done(); T += 1.f / 30) Tick();
			return Done();
		}
		void Ask(const TCHAR* Session)
		{
			UAusterityEvents::Send(World, TEXT("session.request"), Session);
			Test.TestTrue(FString(Session) + TEXT(" begins"), Until([this] { return !Life.IsArriving() && !Story()->IsArriving(); }));
			Tick();
		}
		void Stand(const FVector& At, float Yaw = 0) { StoryWorld::PutOnFoot(World, At, Yaw); Tick(); }
		bool Use(FName Id)
		{
			for (TActorIterator<AAusterityStoryPoint> It(World); It; ++It)
			{
				if (It->Id != Id || It->InteractionPrompt(StoryWorld::Player(World)).IsEmpty()) continue;
				It->Interact(StoryWorld::Player(World));
				return true;
			}
			Test.AddError(Id.ToString() + TEXT(" does not answer E"));
			return false;
		}
		AAusterityStandInCar* Seat(const FVector& At)
		{
			AAusterityStandInCar* Car = World->SpawnActor<AAusterityStandInCar>(At, FRotator::ZeroRotator);
			StoryWorld::PutInCar(World, Car);
			Tick();
			return Car;
		}
		void Roll(AActor* Car, const FVector& At)
		{
			Car->SetActorLocation(At, false, nullptr, ETeleportType::TeleportPhysics);
			Tick();
		}
		TSharedPtr<FJsonObject> Saved(const TCHAR* Section) { return UAusteritySave::Get(World)->Section(EAusteritySlot::Profile, Section); }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlanJobsTest, "Austerity.Story.Plan.Jobs", Flags)
bool FPlanJobsTest::RunTest(const FString&)
{
	const FString Folder = Scratch(TEXT("plan"));
	{
		FErrands City(*this, Folder);
		UAusterityPlan& Plan = City.Plan;
		City.Ask(TEXT("job:press"));
		TestEqual(TEXT("The kerb of the first job"), Plan.Tracked(), FName(TEXT("press")));
		TestEqual(TEXT("Its card is up"), City.State()->Objective().Title, FString(TEXT("Ediție specială")));
		TestEqual(TEXT("75 lei"), City.State()->Money(), 75);

		// The typewriter and the switchboard are table games.
		City.Use(TEXT("job:press"));
		if (!TestTrue(TEXT("The typewriter is open"), City.State()->Panel() == TEXT("typewriter") && City.Life.Game.IsValid())) return false;
		while (City.Life.Game.IsValid() && !City.Life.Game->IsDone())
		{
			const FLifePress& Press = static_cast<const FLifePress&>(*City.Life.Game);
			City.State()->SendPanelAction(StoryJson::Text(StoryJson::Make({ { TEXT("act"), TEXT("type") }, { TEXT("key"), Press.Word().Mid(Press.Letters, 1) } })));
			City.Tick();
		}
		City.Until([&] { return !City.State()->HasPanel(); }, 5);
		TestTrue(TEXT("Annex 1"), Plan.Archive.Has(TEXT("press")) && City.State()->Money() == 130);
		City.Use(TEXT("job:power"));
		static constexpr int32 Spins[12] = { 1, 0, 3, 0, 0, 1, 2, 1, 0, 1, 0, 1 };
		for (int32 Cell = 0; Cell < 12; Cell++)
			for (int32 Turn = 0; Turn < (4 - Spins[Cell]) % 4 && City.State()->Panel() == TEXT("switchboard"); Turn++)
				City.State()->SendPanelAction(StoryJson::Text(StoryJson::Make({ { TEXT("act"), TEXT("turn") }, { TEXT("cell"), Cell } })));
		City.Until([&] { return !City.State()->HasPanel(); }, 5);
		TestTrue(TEXT("Annex 2 and the lights of Obor"), Plan.Archive.Has(TEXT("power")) && City.State()->Money() == 210 && City.Heard.Contains(TEXT("city.lights obor")));

		// Three copies, a chase and a tape that minds the bumps.
		TestFalse(TEXT("No car, no ride"), Plan.Begin(TEXT("video")));
		AAusterityStandInCar* Car = City.Seat(FVector::ZeroVector);
		const auto Drive = [&] {
			Car->SpeedKmh = 50;
			while (Plan.Ride().IsSet() && Plan.Goal()) City.Roll(Car, *Plan.Goal());
		};
		TestTrue(TEXT("The copies"), Plan.Begin(TEXT("video")));
		City.Run(1);
		TestTrue(TEXT("The clock waits for the car"), Plan.Ride()->Time == 0);
		Car->SpeedKmh = 50;
		City.Tick();
		TestEqual(TEXT("Three stars from the kerb"), City.State()->Stars(), 3);
		Car->ApplyImpact(FVector::ZeroVector, FVector::ZeroVector, 0.2f);
		City.Tick();
		TestTrue(TEXT("A dent wears the tape"), FMath::IsNearlyEqual(Plan.Ride()->Tape, 100 - 20 * 1.14, 0.5));
		Drive();
		TestTrue(TEXT("Five stars and three copies"), City.State()->Stars() == 5 && Plan.Ride()->Index == 3);
		City.Run(0.5f);
		City.State()->SetHeat(0);
		City.Tick();
		TestTrue(TEXT("Annex 3"), Plan.Archive.Has(TEXT("video")) && !Plan.IsBusy() && City.State()->Money() == 320);
		Car->Condition = 100;

		// Three fares, one seat, and nobody moves before the horn.
		Car->SpeedKmh = 0;
		TestTrue(TEXT("The taxi"), Plan.Begin(TEXT("taxi")));
		for (int32 Stop = 0; Stop < 4 && Plan.Ride().IsSet(); Stop++)
		{
			Car->SpeedKmh = 40;
			// With the passenger's door to the pavement.
			const TSharedPtr<FJsonObject> Bay = StoryJson::Children(*FLifeData::Get().Root, TEXT("fares"))[Stop];
			const FVector Kerb = FStoryPlaces::Pose(*StoryJson::Child(*Bay, TEXT("stand"))).At - FStoryPlaces::Pose(*StoryJson::Child(*Bay, TEXT("at"))).At;
			Car->SetActorRotation(FRotator(0, Kerb.Rotation().Yaw - 90, 0));
			City.Roll(Car, *Plan.Goal());
			City.Run(0.5f);
			TestEqual(TEXT("Still waiting"), Plan.Ride()->Index, Stop);
			Car->SpeedKmh = 0;
			UAusterityEvents::Send(City.World, TEXT("vehicle.horn"), NAME_None, 1, Car->GetActorLocation(), Car);
			TestTrue(FString::Printf(TEXT("Stop %d is served"), Stop + 1), City.Until([&] { return !Plan.Ride().IsSet() || Plan.Ride()->Index > Stop; }, 25));
		}
		const double Tips = Plan.Archive.Record(TEXT("taxi"));
		TestTrue(TEXT("Annex 4, paid by the meter"), Tips > 90 && City.State()->Money() == 320 + FMath::RoundToInt32(Tips));

		// The state ghost, then his own.
		for (const bool bAgain : { false, true })
		{
			Car->SpeedKmh = 0;
			TestTrue(TEXT("The rally"), Plan.Begin(TEXT("rally")));
			Car->SpeedKmh = 60;
			City.Run(bAgain ? 1 : 2);
			Drive();
			TestTrue(TEXT("Annex 5"), Plan.Archive.Has(TEXT("rally")) && Plan.Archive.Ghost.IsSet() && Plan.Archive.Record(TEXT("rally")) < (bAgain ? 2 : 3));
		}
		TestTrue(TEXT("The plan is whole"), Plan.Archive.IsComplete());

		// Giving up and running out of time.
		Car->SpeedKmh = 0;
		Plan.Begin(TEXT("video"));
		UAusterityEvents::Send(City.World, TEXT("plan.cancel"));
		TestFalse(TEXT("X puts the job down"), Plan.IsBusy());
		City.State()->SetHeat(0);
		Plan.Begin(TEXT("rally"));
		Car->SpeedKmh = 60;
		TestTrue(TEXT("Three minutes and it is over"), City.Until([&] { return !Plan.IsBusy(); }, 185));

		// The midnight circuit.
		const TArray<FStoryPose> Race = FStoryPlaces::Get().List(TEXT("race"));
		TestTrue(TEXT("A circuit is on the map"), Race.Num() > 3);
		City.Run(1);
		TestTrue(TEXT("Medals for the jobs"), City.Merits.IsEarned(TEXT("jobs")) && City.Merits.IsEarned(TEXT("rally")) && City.Merits.IsEarned(TEXT("getaway")));
	}
	FErrands Later(*this, Folder);
	Later.Ask(TEXT("outing:line"));
	TestTrue(TEXT("The archive outlives the session"), Later.Plan.Archive.IsComplete() && Later.Plan.Archive.Ghost.IsSet());
	TestTrue(TEXT("and so do the medals"), Later.Merits.IsEarned(TEXT("jobs")));
	const TSharedPtr<FJsonObject> Cabinet = Later.Saved(TEXT("medals"));
	TestTrue(TEXT("in the shape the cabinet reads"), Cabinet && StoryJson::Number(*Cabinet, TEXT("jobs")) == 5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlanTapesTest, "Austerity.Story.Plan.Tapes", Flags)
bool FPlanTapesTest::RunTest(const FString&)
{
	FErrands City(*this, Scratch(TEXT("tapes")));
	UAusterityPlan& Plan = City.Plan;
	City.Ask(TEXT("outing:line"));
	UAusterityEvents::Send(City.World, TEXT("plan.track"), TEXT("vhs-1"));
	TestEqual(TEXT("Only the search circle is on the map"), City.State()->Objective().Title.Contains(TEXT("Lost tape")) || City.Until([&] { return City.State()->Objective().Title == TEXT("Lost tape 01"); }, 1), true);
	for (int32 I = 1; I <= 8; I++)
	{
		City.Use(FName(TEXT("tape"), I));
		TestTrue(FString::Printf(TEXT("Tape %d plays"), I), City.State()->Panel() == TEXT("cinema") && City.State()->bPlayerLocked);
		City.Run(1);
		City.State()->SendPanelAction(TEXT("{\"act\":\"cancel\"}"));
		TestTrue(TEXT("and comes out"), !City.State()->HasPanel() && !City.State()->bPlayerLocked && Plan.Archive.Tapes() == I);
	}
	TestTrue(TEXT("Radio 89,9 is on the dial"), Plan.Archive.HasRadio() && City.Heard.Contains(TEXT("radio pirate")));

	// The cinema wants its tracking set first.
	City.Use(TEXT("cinema"));
	TestTrue(TEXT("The projector runs"), City.State()->Panel() == TEXT("cinema"));
	City.Run(2);
	TestFalse(TEXT("but the picture rolls"), City.Heard.Last() == TEXT("tape vhs8"));
	City.Heard.Reset();
	const TSharedPtr<FJsonObject> Model = StoryJson::Parse(City.Model);
	const int32 Offset = StoryJson::Number(*StoryJson::Child(*Model, TEXT("print")), TEXT("offset"));
	for (int32 I = 0; I < FMath::Abs(Offset); I++) City.State()->SendPanelAction(Offset > 0 ? TEXT("{\"act\":\"track\",\"step\":-1}") : TEXT("{\"act\":\"track\",\"step\":1}"));
	TestTrue(TEXT("It holds after a moment at zero"), City.Until([&] { return City.Heard.ContainsByPredicate([](const FString& Each) { return Each.StartsWith(TEXT("tape vhs")); }); }, 3));
	TestTrue(TEXT("The reel ends by itself"), City.Until([&] { return !City.State()->HasPanel(); }, 16));

	// Three papers prove that he exists.
	for (const int32 Window : { 2, 1, 2, 1, 1 })
	{
		City.Use(FName(TEXT("window"), Window));
		City.Run(1);
	}
	TestEqual(TEXT("The certificate"), Plan.File, 3);
	TestTrue(TEXT("Medals"), City.Merits.IsEarned(TEXT("paper")) && City.Merits.IsEarned(TEXT("tapes")));

	// The state still has oranges, for those who honk three times.
	AAusterityStandInCar* Car = City.Seat(AusterityAxes::FromRefGround(-212, -56));
	for (int32 I = 0; I < 3; I++) UAusterityEvents::Send(City.World, TEXT("vehicle.horn"), NAME_None, 1, Car->GetActorLocation(), Car);
	TestTrue(TEXT("Oranges"), Plan.Archive.Has(TEXT("portocale")));

	// The midnight circuit.
	const TArray<FStoryPose> Race = FStoryPlaces::Get().List(TEXT("race"));
	City.Roll(Car, Race[0].At);
	TestTrue(TEXT("The clock starts"), Plan.StartCircuit());
	City.Run(1);
	while (Plan.RaceGate() >= 0) City.Roll(Car, *Plan.Goal());
	TestTrue(TEXT("A record"), Plan.Circuit > 1 && Plan.Circuit < 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNightTest, "Austerity.Story.Night", Flags)
bool FNightTest::RunTest(const FString&)
{
	const FString Folder = Scratch(TEXT("night"));
	{
		FErrands City(*this, Folder);
		UAusterityNight& Night = City.Night;
		const auto Say = [&City](const TCHAR* Id, AActor* Victim) {
			UAusterityEvents::Send(City.World, TEXT("action"), Id, 1, StoryWorld::Where(City.World), StoryWorld::Player(City.World), Victim);
		};

		City.Ask(TEXT("night:fight"));
		City.Use(TEXT("night:fight"));
		if (!TestTrue(TEXT("The bell"), Night.Active() == TEXT("fight") && Night.Rival() != nullptr)) return false;
		int32 Blows = 0;
		TestTrue(TEXT("Three rounds"), City.Until([&] {
			if (AActor* Rival = Night.Rival(); Rival && Night.Bout().live)
			{
				const FVector There = Rival->GetActorLocation();
				StoryWorld::PutOnFoot(City.World, There + FVector(120, 0, -There.Z), 180);
				if (Blows++ % 12 == 0) Say(Blows % 36 == 1 ? TEXT("heavy") : TEXT("punch"), Rival);
			}
			return !Night.IsActive();
		}, 240));
		TestTrue(TEXT("The scoreboard was kept"), City.Heard.ContainsByPredicate([](const FString& Each) { return Each.StartsWith(TEXT("bout ")); }));
		TestTrue(TEXT("Won, paid and timed"), Night.Wins == 1 && City.State()->Money() == 75 + 125 && Night.Record(TEXT("fight")) > 5);

		City.Ask(TEXT("night:gallery"));
		City.Use(TEXT("night:gallery"));
		TestEqual(TEXT("Three loudspeakers first"), Night.Lamps().Num(), 3);
		Say(TEXT("pulse"), nullptr);
		int32 Shots = 0;
		TestTrue(TEXT("Three banks"), City.Until([&] {
			// The last bank goes with the arc, three at a time.
			if (Night.Lamps().Num() == 7) Say(TEXT("arc"), nullptr);
			for (const TObjectPtr<AAusterityLamp>& Lamp : Night.Lamps())
				if (Lamp && !Lamp->bLit)
				{
					Lamp->Hurt(10, FVector::ForwardVector, StoryWorld::Player(City.World));
					Shots++;
					break;
				}
			return !Night.IsActive();
		}, 20));
		TestTrue(TEXT("Fifteen lit with fewer shots"), Night.Wins == 2 && Shots < 13 && City.State()->Money() == 75 + 72);

		City.Ask(TEXT("night:heist"));
		TestTrue(TEXT("The van waits"), Night.Active() == TEXT("heist") && Night.Van() != nullptr);
		StoryWorld::PutInCar(City.World, Night.Van());
		City.Tick();
		TestEqual(TEXT("Four stars"), City.State()->Stars(), 4);
		City.Roll(Night.Van(), Night.Van()->GetActorLocation() + FVector(0, 68000, 0));
		TestTrue(TEXT("Not with the patrols behind"), Night.IsActive());
		City.State()->SetHeat(0);
		City.Tick();
		TestTrue(TEXT("Delivered"), Night.Wins == 3 && City.State()->Money() == 75 + 180);

		City.Ask(TEXT("night:circuit"));
		TestTrue(TEXT("At the wheel under the first gate"), Night.Active() == TEXT("circuit") && City.State()->PlayerVehicle.IsValid());
		AAusterityStandInCar* Car = City.Seat(Night.Gates()[0].At);
		Car->SpeedKmh = 80;
		TestTrue(TEXT("A lap"), City.Until([&] {
			if (Night.IsActive()) City.Roll(Car, Night.Gates()[Night.Gate()].At);
			return !Night.IsActive();
		}, 30));
		TestTrue(TEXT("All four"), Night.Wins == 4 && City.State()->Money() == 75 + 210);
		City.Run(1);
		for (const TCHAR* Medal : { TEXT("contender"), TEXT("circuit"), TEXT("patrol"), TEXT("journey") }) TestTrue(FString(Medal) + TEXT(" medal"), City.Merits.IsEarned(Medal) || FString(Medal) == TEXT("journey"));
		TestEqual(TEXT("Grand tour"), City.Merits.Progress(TEXT("journey")), 4);
	}
	FErrands Later(*this, Folder);
	Later.Ask(TEXT("night:fight"));
	TestTrue(TEXT("The records stay"), Later.Night.Record(TEXT("fight")) > 5 && Later.Night.Record(TEXT("heist")) > 0);
	UAusterityEvents::Send(Later.World, TEXT("session.request"), TEXT("title"));
	Later.Tick();
	TestFalse(TEXT("Nothing runs behind the title"), Later.Night.IsActive() || Later.Plan.IsBusy() || Later.Life.Mode() != UAusterityLife::EMode::Off);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMeritsTest, "Austerity.Story.Merits", Flags)
bool FMeritsTest::RunTest(const FString&)
{
	const FString Folder = Scratch(TEXT("merits"));
	FErrands City(*this, Folder);
	UAusterityMerits& Merits = City.Merits;
	City.Ask(TEXT("outing:line"));
	TestEqual(TEXT("48 medals"), Merits.Medals().Num(), 48);
	TestEqual(TEXT("None at first"), Merits.Count(), 0);
	for (const TCHAR* Feat : { TEXT("pulse"), TEXT("pulse"), TEXT("arc"), TEXT("combo"), TEXT("made-up") }) UAusterityEvents::Send(City.World, TEXT("feat"), Feat);
	TestTrue(TEXT("Two of three emitters"), Merits.Progress(TEXT("spectrum")) == 2 && !Merits.IsEarned(TEXT("spectrum")) && Merits.IsEarned(TEXT("combo")));
	City.Life.Pocket.Work(TEXT("test"), 10, true, 0);
	City.Run(1);
	TestTrue(TEXT("The pocket book counts"), Merits.IsEarned(TEXT("norm")));
	// Every medal must have something that earns it, or be on the list of what is missing.
	UAusterityEvents::Send(City.World, TEXT("session.request"), TEXT("outing:line"));
	City.Run(1);
	TestTrue(TEXT("A new day takes nothing back"), Merits.IsEarned(TEXT("norm")) && Merits.Progress(TEXT("spectrum")) == 2);
	UAusteritySave* Save = UAusteritySave::Get(City.World);
	const TSharedRef<FJsonObject> Bad = MakeShared<FJsonObject>();
	Bad->SetNumberField(TEXT("combo"), 7);
	Bad->SetNumberField(TEXT("tapes"), 3);
	Bad->SetStringField(TEXT("jobs"), TEXT("toate"));
	Save->SetSection(EAusteritySlot::Profile, TEXT("medals"), Bad);
	Merits.Open(true);
	TestTrue(TEXT("Bad numbers cost one medal each"), !Merits.IsEarned(TEXT("combo")) && Merits.Progress(TEXT("tapes")) == 3 && Merits.Progress(TEXT("jobs")) == 0);
	return true;
}

#endif
