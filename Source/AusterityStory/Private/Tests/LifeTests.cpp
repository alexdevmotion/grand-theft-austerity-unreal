#if WITH_DEV_AUTOMATION_TESTS

#include "AusterityEvents.h"
#include "AusterityInterfaces.h"
#include "AusterityLife.h"
#include "Components/TextRenderComponent.h"
#include "EngineUtils.h"
#include "LifeData.h"
#include "Misc/FileHelper.h"
#include "StoryActors.h"
#include "StoryAfter.h"
#include "StoryCity.h"
#include "StoryGarage.h"
#include "StoryNetwork.h"
#include "StoryJson.h"
#include "StoryPlaces.h"
#include "StoryWorld.h"
#include "StoryTestCity.h"

using namespace StoryTests;

namespace
{
	/** A day in 1989 played with E, the papers and the clock. Walking is replaced by standing at the next counter. */
	struct FDay : FTestCity
	{
		FAutomationTestBase& Test;
		UAusterityLife& Life;

		FDay(FAutomationTestBase& InTest, const FString& Folder) : FTestCity(Folder), Test(InTest), Life(*UAusterityLife::Get(World)) {}

		bool Until(TFunctionRef<bool()> Done, float Limit = 30)
		{
			for (float T = 0; T < Limit; T += 1.f / 30)
			{
				if (Done()) return true;
				Tick();
			}
			return Done();
		}
		void Start(const TCHAR* Route)
		{
			Test.TestTrue(FString(Route) + TEXT(" starts"), Life.BeginOuting(Route));
			Test.TestTrue(FString(Route) + TEXT(" arrives"), Until([this] { return !Life.IsArriving(); }));
			Run(0.2f);
		}
		void Stand(const FVector& At) { StoryWorld::PutOnFoot(World, At, 0); Tick(); }
		/** Go there and press E. */
		bool Press(FName Id, const FVector& At)
		{
			Stand(At);
			const bool bDone = Life.Use(Id);
			Test.TestTrue(Id.ToString() + TEXT(" answers E"), bDone);
			return bDone;
		}
		bool Press(FName Id) { return Press(Id, UAusterityLife::Station(Id).At); }
		void Pick(const FString& Title)
		{
			TArray<FString> Rows;
			for (const FLifeChoice& Choice : Life.Paper().Choices) Rows.Add(Choice.Title);
			Test.TestTrue(FString::Printf(TEXT("„%s” is on %s (%s)"), *Title, *Life.Page().ToString(), *FString::Join(Rows, TEXT(" | "))), Life.ChooseTitled(Title));
		}
		void Act(const TCHAR* Json) { State()->SendPanelAction(Json); }
		const FLifeBook& Book() const { return Life.Pocket.Book(); }
		int32 Has(ELifeItem Item) const { return Book().Bag[Item]; }
		/** Stand in line until the counter is free, moving up with the others. */
		void Queue(FLifeQueue& Line)
		{
			Test.TestTrue(TEXT("The line moves"), Until([&] {
				Stand(Line.Goal().At);
				return Line.IsReady();
			}, 40));
		}
		void Shift(FName Line, int32 Mistakes = 0)
		{
			Press(Line);
			Pick(TEXT("Start shift"));
			Test.TestTrue(TEXT("The line starts"), Until([this] { return Life.Shift.IsValid(); }, 6));
			while (Life.Shift.IsValid())
			{
				FLifeShift& Work = *Life.Shift;
				if (Work.IsMoving())
				{
					Tick();
					continue;
				}
				const FLifeShift::FPart& Part = Work.Part();
				bool bPass = Part.Holes == 4 && Part.Diameter >= 62 && Part.Diameter <= 66;
				if (Work.bPress && FMath::Abs(Work.Pointer() - Part.Target) > Work.Tolerance() * 0.6)
				{
					Tick();
					continue;
				}
				if (Mistakes-- > 0) bPass = !bPass;
				Act(Work.bPress ? TEXT("{\"act\":\"stamp\"}") : bPass ? TEXT("{\"act\":\"pass\"}") : TEXT("{\"act\":\"return\"}"));
			}
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLifeRulesTest, "Austerity.Story.Life.Rules", Flags)
bool FLifeRulesTest::RunTest(const FString&)
{
	int32 Lei = 75;
	FLifePocket Pocket;
	Pocket.Purse = [&Lei] { return Lei; };
	Pocket.Pay = [&Lei](int32 Delta, const FString&) { Lei += Delta; };
	TestTrue(TEXT("Peas for nine lei"), Pocket.Buy(ELifeItem::Tinned) && Lei == 66 && Pocket.Book().Bag[ELifeItem::Tinned] == 1);
	TestFalse(TEXT("Pork is not for sale"), Pocket.Buy(ELifeItem::Pork));
	TestFalse(TEXT("Oranges he does not have"), Pocket.Deliver());
	TestTrue(TEXT("A ration parcel"), Pocket.Collect(false, 0) && Lei == 57);
	TestFalse(TEXT("One parcel per shift"), Pocket.Collect(false, 0));
	Lei = 3;
	TestFalse(TEXT("Not on credit"), Pocket.Buy(ELifeItem::Cake));
	TestEqual(TEXT("and nothing is taken"), Lei, 3);
	TestTrue(TEXT("The shift restocks the shops"), Pocket.Work(TEXT("Control tehnic"), 80, true, 0) && Lei == 83 && !Pocket.Book().Ration && Pocket.HasSpanner());
	TestFalse(TEXT("The same shift is not paid twice"), Pocket.Work(TEXT("Control tehnic"), 80, true, 0));

	// The save keeps every number, and repairs a bad one on its own.
	const TSharedRef<FJsonObject> Saved = Pocket.Save();
	FLifePocket Second;
	Second.Load(*Saved);
	TestEqual(TEXT("Saved and loaded"), StoryJson::Text(Second.Save()), StoryJson::Text(Saved));
	Saved->SetNumberField(TEXT("papers"), 99);
	Saved->SetStringField(TEXT("savings"), TEXT("mult"));
	Saved->SetNumberField(TEXT("flares"), 6);
	Second.Load(*Saved);
	TestTrue(TEXT("Damaged numbers"), Second.Book().Papers == 0 && Second.Book().Savings == 0 && Second.Book().Flares == 0 && Second.Book().Bag[ELifeItem::Tinned] == 1);

	// A bag keeps its place for a while.
	FLifeQueue Line(false);
	Line.Reset(0, true);
	TestTrue(TEXT("Joins"), Line.Join() && Line.Ahead == Line.Seats());
	Line.Leave();
	double Waited = 0;
	while (!Line.IsReady()) { Line.Tick(0.1); Waited += 0.1; }
	TestTrue(TEXT("The bag moves up on its own"), FMath::IsNearlyEqual(Waited, Line.Seats() * Line.Layout().Serve, 1.5));
	FLifeQueue Kept(false);
	Kept.Reset(0, true);
	if (const TSharedPtr<FJsonObject> Ticket = Line.Save()) Kept.Load(*Ticket, 0);
	TestTrue(TEXT("The place is saved"), Kept.Status == FLifeQueue::EStatus::Held && Kept.IsReady());
	TestTrue(TEXT("Not yet lost"), [&] { for (double T = 0; T < 23; T += 0.1) if (Line.Tick(0.1) == FLifeQueue::EEvent::Lost) return false; return true; }());
	TestTrue(TEXT("Lost after 24 seconds"), [&] { for (double T = 0; T < 2; T += 0.1) if (Line.Tick(0.1) == FLifeQueue::EEvent::Lost) return true; return false; }());

	const TSharedRef<FJsonObject> None = MakeShared<FJsonObject>();
	for (const bool bDance : { false, true })
	{
		FLifeRhythm Song(bDance);
		for (int32 I = 0; I < Song.Notes.Num(); I++)
		{
			while (Song.Time < Song.Notes[I].At) Song.Tick(FMath::Min(0.02, Song.Notes[I].At - Song.Time + 1e-6));
			Song.Act(TEXT("hit"), *StoryJson::Make({ { TEXT("lane"), Song.Notes[I].Lane } }));
		}
		while (!Song.IsDone()) Song.Tick(0.1);
		TestTrue(TEXT("Every note on time"), Song.Notes.Num() > 20 && Song.Score() == 100 && Song.Slips == 0);
		TestEqual(TEXT("The grand prize"), Song.Prize(), bDance ? 0 : 135);
		FLifeRhythm Silent(bDance);
		while (!Silent.IsDone()) Silent.Tick(0.1);
		TestEqual(TEXT("Silence wins nothing"), Silent.Score() + Silent.Prize(), 0);
	}
	{
		FLifePress Press;
		Press.Act(TEXT("type"), *StoryJson::Make({ { TEXT("key"), TEXT("Q") } }));
		TestEqual(TEXT("A wrong key"), Press.Strikes, 1);
		while (!Press.IsDone())
		{
			const FString Letter = Press.Word().Mid(Press.Letters, 1);
			Press.Act(TEXT("type"), *StoryJson::Make({ { TEXT("key"), Letter } }));
			Press.Tick(0.1);
		}
		TestTrue(TEXT("Three words in time"), Press.Row == 3 && Press.Score() < 30);
	}
	for (const bool bSecond : { false, true })
	{
		// Turning each contact back by hand must light all three.
		FLifeSwitchboard Box(bSecond);
		static constexpr int32 Spins[2][12] = { { 1, 0, 3, 0, 0, 1, 2, 1, 0, 1, 0, 1 }, { 1, 3, 0, 3, 2, 2, 1, 1, 2, 1, 1, 0 } };
		TestTrue(TEXT("Dark at first"), Box.Lit() < 3);
		for (int32 Cell = 0; Cell < 12 && !Box.IsDone(); Cell++)
			for (int32 Turn = 0; Turn < (4 - Spins[bSecond][Cell]) % 4 && !Box.IsDone(); Turn++) Box.Act(TEXT("turn"), *StoryJson::Make({ { TEXT("cell"), Cell } }));
		TestTrue(TEXT("The block has light"), Box.IsDone());
	}
	for (int32 Study = 0; Study < 3; Study++)
	{
		FLifeChess Board(Study);
		for (int32 I = 0; I < 6 && !Board.IsDone(); I++)
		{
			Board.Act(TEXT("hint"), *None);
			const TSharedRef<FJsonObject> Print = Board.Print();
			const TSharedPtr<FJsonObject> Hint = StoryJson::Child(*Print, TEXT("hint"));
			Board.Act(TEXT("square"), *StoryJson::Make({ { TEXT("at"), StoryJson::Number(*Hint, TEXT("to")) } }));
			for (int32 T = 0; T < 40; T++) Board.Tick(0.1);
		}
		TestTrue(TEXT("Mate"), Board.IsDone());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLifeStartsTest, "Austerity.Story.Life.Starts", Flags)
bool FLifeStartsTest::RunTest(const FString&)
{
	const FString Folder = Scratch(TEXT("starts"));
	TestEqual(TEXT("Six outings"), FLifeData::Get().Routes.Num(), 6);
	for (const FLifeRoute& Route : FLifeData::Get().Routes)
	{
		const FString Name = Route.Id.ToString();
		FVector Kerb;
		{
			FDay Day(*this, Folder);
			Day.Start(*Name);
			TestEqual(Name + TEXT(": 75 lei"), Day.State()->Money(), 75);
			const IAusterityVehicle* Car = Cast<IAusterityVehicle>(Day.State()->StoryVehicle.Get());
			TestTrue(Name + TEXT(": its own car"), Car && Car->VehicleStatus().Style == Route.Style);
			TestTrue(Name + TEXT(": at the start"), FVector::Dist2D(StoryWorld::Where(Day.World), Route.Hero.At) < 100);
			TestEqual(Name + TEXT(": its card is up"), Day.State()->Objective().Title, Route.Title);
			TestEqual(Name + TEXT(": the clock"), Day.Life.ClockText().Left(2), FString::Printf(TEXT("%02d"), int32(Route.Clock)));
			TestFalse(Name + TEXT(": the campaign is off"), Day.Story()->IsRunning());
			Day.Life.Pocket.Buy(ELifeItem::Tinned);
			StoryWorld::PutInCar(Day.World, Day.State()->StoryVehicle.Get());
			Day.Tick();
			Kerb = StoryWorld::Where(Day.World);
			Day.Life.SaveOuting();
		}
		FDay Day(*this, Folder);
		TestTrue(Name + TEXT(": goes on"), Day.Life.ResumeOuting());
		Day.Until([&] { return !Day.Life.IsArriving(); });
		Day.Tick();
		TestTrue(Name + TEXT(": where it was left, in the car"), Day.Life.Outing() == Route.Id && Day.State()->PlayerVehicle.IsValid() && FVector::Dist2D(StoryWorld::Where(Day.World), Kerb) < 60);
		TestTrue(Name + TEXT(": with the shopping"), Day.State()->Money() == 66 && Day.Has(ELifeItem::Tinned) == 1);
	}
	// A damaged outing falls back to a fresh one.
	const FString File = Folder / TEXT("outing.save");
	TestTrue(TEXT("The outing has its own file"), IFileManager::Get().FileExists(*File));
	FFileHelper::SaveStringToFile(TEXT("cartelă udă"), *File);
	FFileHelper::SaveStringToFile(TEXT("cartelă udă"), *(File + TEXT(".previous")));
	FDay Day(*this, Folder);
	TestFalse(TEXT("Nothing to go on with"), Day.Life.ResumeOuting());
	UAusterityEvents::Send(Day.World, TEXT("session.request"), TEXT("outing"));
	Day.Until([&] { return Day.Life.Mode() == UAusterityLife::EMode::Outing && !Day.Life.IsArriving(); });
	TestTrue(TEXT("so a new day begins at the queue"), Day.Life.Outing() == TEXT("line") && Day.State()->Money() == 75);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLifeMilkTest, "Austerity.Story.Life.Queues", Flags)
bool FLifeMilkTest::RunTest(const FString&)
{
	FDay Day(*this, Scratch(TEXT("queues")));
	Day.Start(TEXT("line"));
	UAusterityLife& Life = Day.Life;
	Day.Press(TEXT("ration"), Life.Milk.Goal().At);
	TestTrue(TEXT("At the back of the milk line"), Life.Milk.Status == FLifeQueue::EStatus::Waiting && Life.Milk.Ahead == Life.Milk.Seats());
	Day.Run(3);
	TestTrue(TEXT("It moves"), Life.Milk.Ahead < Life.Milk.Seats());
	Day.Press(TEXT("ration"), Life.Milk.Goal().At);
	TestTrue(TEXT("The bottles hold the place"), Life.Milk.Status == FLifeQueue::EStatus::Held);
	Day.Press(TEXT("fruit"), Life.Fruit.Goal().At);
	Day.Queue(Life.Fruit);
	Day.Press(TEXT("fruit"), Life.Fruit.Goal().At);
	TestEqual(TEXT("Rodica's paper"), Life.Page(), FName(TEXT("fruit")));
	Life.Choose(0);
	TestTrue(TEXT("Two oranges"), Day.Has(ELifeItem::Orange) == 2 && Day.State()->Money() == 61);
	TestTrue(TEXT("The milk still waits"), Life.Milk.Status == FLifeQueue::EStatus::Held);
	Day.Press(TEXT("ration"), Life.Milk.Goal().At);
	Day.Queue(Life.Milk);
	Day.Press(TEXT("ration"), Life.Milk.Goal().At);
	Life.Choose(0);
	TestTrue(TEXT("Bread and milk"), Day.Has(ELifeItem::Bread) == 1 && Day.Has(ELifeItem::Milk) == 1 && Day.State()->Money() == 52);
	TestEqual(TEXT("Mioara is on the map"), Life.Tracked(), FName(TEXT("basket")));
	Day.Tick();
	TestEqual(TEXT("and on the card"), Day.State()->Objective().Title, FString(TEXT("Un drum pentru doi")));
	Day.Press(TEXT("basket"));
	Day.Pick(TEXT("Deliver the groceries"));
	TestTrue(TEXT("Paid for the errand"), Day.State()->Money() == 94 && Day.Book().Baskets == 1 && Day.Has(ELifeItem::Orange) == 1);
	Day.Tick();
	Day.Press(TEXT("ration"), UAusterityLife::Station(TEXT("ration")).At);
	TestEqual(TEXT("Sold out sends him to work"), Life.Tracked(), FName(TEXT("works")));

	// Bottles from the street for bread and money.
	for (int32 I = 0; I < 3; I++) Day.Press(FName(TEXT("bottles"), I + 1), FLifeData::Get().BottlePlaces[I].At - FVector(0, 0, FLifeData::Get().BottlePlaces[I].At.Z));
	TestEqual(TEXT("Ten empties"), Day.Book().Empties, 10);
	Day.Press(TEXT("returns"));
	Day.Pick(TEXT("La schimb"));
	Day.Press(TEXT("returns"));
	Day.Pick(TEXT("În numerar"));
	TestTrue(TEXT("A loaf and two lei"), Day.Book().Empties == 0 && Day.Has(ELifeItem::Bread) == 1 && Day.State()->Money() == 96);

	// A line left behind is lost.
	Life.Pocket.Work(TEXT("test"), 1, false, 0);
	Day.Tick();
	Day.Press(TEXT("ration"), Life.Milk.Goal().At);
	Day.Stand(Life.Milk.Goal().At + FVector(30000, 0, 0));
	TestTrue(TEXT("Walking off gives up the place"), Life.Milk.Status == FLifeQueue::EStatus::Idle);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLifeHomeTest, "Austerity.Story.Life.Home", Flags)
bool FLifeHomeTest::RunTest(const FString&)
{
	FDay Day(*this, Scratch(TEXT("home")));
	Day.Start(TEXT("line"));
	UAusterityLife& Life = Day.Life;
	Day.Press(TEXT("shelf"));
	Life.Choose(0);
	TestEqual(TEXT("Peas"), Day.Has(ELifeItem::Tinned), 1);
	Day.Press(TEXT("stove"));
	Day.Pick(TEXT("Mazăre scăzută"));
	TestTrue(TEXT("No oil, no supper"), Day.Book().Packed == 0 && !Life.Reply().IsEmpty());
	Life.Pocket.Post(FString(), 0, FLifeBasket::Of({ { ELifeItem::Oil, 1 } }));
	Day.Tick();
	Day.Pick(TEXT("Mazăre scăzută"));
	TestTrue(TEXT("Supper for two"), Day.Book().Packed == 1 && Day.Has(ELifeItem::Oil) == 0 && Life.Page().IsNone());
	Day.Press(TEXT("neighbour"));
	Day.Pick(TEXT("Poftă bună!"));
	TestTrue(TEXT("Anica gives two oranges"), Day.Has(ELifeItem::Orange) == 2 && Day.Book().Dinners == 1);
	Day.Press(TEXT("television"));
	Day.Pick(TEXT("Așteaptă ora 19"));
	TestEqual(TEXT("The evening programme"), Life.ClockText(), FString(TEXT("19:00")));
	for (int32 I = 0; I < 5; I++) Day.Pick(TEXT("→"));
	TestTrue(TEXT("A clear picture"), Day.Book().Tuned == 1 && Life.Paper().Text.Contains(TEXT("100%")));
	for (int32 I = 0; I < 3; I++) Day.Pick(TEXT("Mai târziu"));
	TestTrue(TEXT("20:39: the whole block goes dark"), Life.ClockText() == TEXT("20:39") && Life.Paper().Text.StartsWith(TEXT("Pană de curent")));
	Life.Close();
	Day.Press(TEXT("wireless"));
	Life.Choose(0);
	TestFalse(TEXT("The Gloria has batteries"), Life.Page().IsNone());
	Life.Close();
	Day.Press(TEXT("phone"));
	Day.Pick(TEXT("Libretul tatei"));
	TestEqual(TEXT("Dad's savings book"), Day.Book().Passbook, 1);
	Life.Close();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLifeWorkTest, "Austerity.Story.Life.Shift", Flags)
bool FLifeWorkTest::RunTest(const FString&)
{
	FDay Day(*this, Scratch(TEXT("shift")));
	Day.Start(TEXT("works"));
	Day.Life.Pocket.Collect(false, 0);
	const int32 Before = Day.State()->Money();
	const int32 Good = FLifeShift::Shipment(0).FilterByPredicate([](const FLifeShift::FPart& Part) { return Part.Holes == 4 && FMath::Abs(Part.Diameter - 64) <= 2; }).Num();
	Day.Shift(TEXT("inspection"));
	const int32 Wage = 24 + 8 * 7 + (Good >= 6 ? 30 : 0) + 18;
	TestEqual(TEXT("A perfect inspection"), Day.State()->Money() - Before, Wage);
	TestTrue(TEXT("wins the spanner and restocks the shops"), Day.Life.Pocket.HasSpanner() && Day.Book().Checks == 1 && !Day.Book().Ration && Day.Life.Page() == TEXT("slip"));
	Day.Life.Close();
	const int32 Then = Day.State()->Money();
	Day.Shift(TEXT("press"));
	TestTrue(TEXT("The press pays too"), Day.State()->Money() - Then == 24 + 56 + 30 + 18 && Day.Book().Shifts == 2);
	Day.Life.Close();
	const int32 Last = Day.State()->Money();
	Day.Press(TEXT("inspection"));
	Day.Pick(TEXT("Start shift"));
	Day.Until([&] { return Day.Life.Shift.IsValid(); });
	Day.Act(TEXT("{\"act\":\"cancel\"}"));
	TestTrue(TEXT("Leaving early pays nothing"), Day.State()->Money() == Last && Day.Book().Shifts == 2 && !Day.State()->HasPanel() && !Day.State()->bPlayerLocked);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLifeBookTest, "Austerity.Story.Life.Libret", Flags)
bool FLifeBookTest::RunTest(const FString&)
{
	FDay Day(*this, Scratch(TEXT("libret")));
	Day.Start(TEXT("promenade"));
	UAusterityLife& Life = Day.Life;
	Day.State()->SetMoney(300);
	Life.Pocket.StampPassbook(1);
	Day.Press(TEXT("bank"));
	Day.Pick(TEXT("Libretul tatei"));
	Day.Pick(TEXT("Operațiuni de cont"));
	Life.Choose(1);
	TestTrue(TEXT("200 lei at CEC"), Day.Book().Savings == 200 && Day.State()->Money() == 100);
	Day.Pick(TEXT("Libretul tatei"));
	Day.Pick(TEXT("Înscrie libretul"));
	TestEqual(TEXT("Entered in the draw"), Day.Book().Passbook, 2);
	Life.Close();
	Day.Press(TEXT("paper"));
	TestEqual(TEXT("The results"), Life.Page(), FName(TEXT("draw")));
	Life.Choose(0);
	TestTrue(TEXT("Another branch"), Day.Book().Passbook == 2 && !Life.Reply().IsEmpty());
	Life.Choose(1);
	TestTrue(TEXT("Another number"), Day.Book().Passbook == 2);
	Life.Choose(3);
	TestTrue(TEXT("Our number"), Day.Book().Passbook == 3 && Life.Paper().Title == TEXT("Am câștigat!"));
	Life.Close();
	Day.Press(TEXT("bank"));
	Day.Pick(TEXT("Libretul tatei"));
	Day.Pick(TEXT("Ridică mașina"));
	TestTrue(TEXT("The red Dacia, and the savings stay"), Day.Book().Passbook == 4 && Day.Book().Savings == 200 && Life.Tracked() == TEXT("car"));

	// Newspapers from tomorrow.
	Life.Untrack();
	const int32 Before = Day.State()->Money();
	Day.Press(TEXT("paper"));
	const TArray<TSharedPtr<FJsonObject>> Editions = StoryJson::Children(*FLifeData::Get().Root, TEXT("editions"));
	for (int32 I = 0; I < 4; I++)
	{
		TestEqual(TEXT("An undated clipping"), Life.Page(), FName(TEXT("paper")));
		const TSharedPtr<FJsonObject>* Issue = Editions.FindByPredicate([&](const TSharedPtr<FJsonObject>& Each) { return StoryJson::String(*Each, TEXT("headline")) == Life.Paper().Title; });
		if (!Issue) { AddError(TEXT("Unknown clipping")); break; }
		const FString Year = FString::FromInt(StoryJson::Number(**Issue, TEXT("year")));
		const int32 Wrong = Life.Paper().Choices.IndexOfByPredicate([&](const FLifeChoice& Choice) { return Choice.Title != Year; });
		Life.Choose(Wrong);
		TestFalse(TEXT("A clue"), Life.Reply().IsEmpty());
		Day.Pick(Year);
		Day.Pick(TEXT("Next clipping"));
	}
	TestTrue(TEXT("Four dates, 24 lei"), Day.Book().Papers == 15 && Day.State()->Money() == Before + 24);
	Life.Close();

	// The bus and the metro cost a leu each and lose nothing.
	const int32 Purse = Day.State()->Money();
	TestTrue(TEXT("The bus to the village"), Life.Travel(TEXT("ignat")));
	Day.Until([&] { return !Life.IsArriving(); });
	TestTrue(TEXT("arrives"), Day.State()->Money() == Purse - 1 && FVector::Dist2D(StoryWorld::Where(Day.World), FLifeData::Get().Stop(TEXT("ignat"))->Landing.At) < 400);
	const TArray<TSharedPtr<FJsonObject>> Metro = StoryJson::Children(*FLifeData::Get().Root, TEXT("metro"));
	for (int32 I = 0; I < 4; I++)
	{
		Day.Press(FName(TEXT("metro"), I + 1), FStoryPlaces::Pose(*Metro[I]).At);
		Day.Pick(StoryJson::String(*Metro[(I + 1) % 4], TEXT("name")));
		Day.Until([&] { return !Life.IsArriving(); });
		Day.Tick();
	}
	TestTrue(TEXT("All of Magistrala II"), Day.Book().Metro == 15 && Day.State()->Money() == Purse - 5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLifeIgnatTest, "Austerity.Story.Life.Ignat", Flags)
bool FLifeIgnatTest::RunTest(const FString&)
{
	const FString Folder = Scratch(TEXT("ignat"));
	{
		FDay Day(*this, Folder);
		Day.Start(TEXT("ignat"));
		Day.Press(TEXT("host"));
		TestEqual(TEXT("Veta gives a loaf"), Day.Has(ELifeItem::Bread), 1);
		Day.Life.Close();
		Day.Press(TEXT("pen"));
		Day.Pick(TEXT("Feed the pig"));
		Day.Press(TEXT("table"));
		Day.Pick(TEXT("Stai la masă"));
		TestTrue(TEXT("The pig is spared"), Day.Book().Ignat == 0);
		Day.Tick();
		TestTrue(TEXT("and the card knows"), Day.State()->Objective().Hint.Contains(TEXT("spared")));
	}
	FDay Day(*this, Folder);
	TestTrue(TEXT("The choice is still open later"), Day.Life.ResumeOuting());
	Day.Until([&] { return !Day.Life.IsArriving(); });
	Day.Press(TEXT("pen"));
	Day.Pick(TEXT("Sacrifice the pig"));
	Day.Pick(TEXT("Keep the pig"));
	TestEqual(TEXT("It asks twice"), Day.Book().Ignat, 0);
	Day.Press(TEXT("pen"));
	Day.Pick(TEXT("Sacrifice the pig"));
	Day.Pick(TEXT("Sacrifice the pig"));
	TestTrue(TEXT("Ignat"), Day.Book().Ignat == 1 && Day.Has(ELifeItem::Pork) == 2);
	Day.Tick();
	Day.Press(TEXT("table"));
	Day.Pick(TEXT("Serve Nea Petre"));
	for (const TCHAR* Guest : { TEXT("porter"), TEXT("well"), TEXT("fire") }) Day.Press(Guest);
	TestTrue(TEXT("Everyone has eaten"), Day.Book().Portions == 7 && Day.Has(ELifeItem::Pork) == 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLifeKeptTest, "Austerity.Story.Life.WithTheCampaign", Flags)
bool FLifeKeptTest::RunTest(const FString&)
{
	const FString Folder = Scratch(TEXT("kept"));
	{
		FDay Day(*this, Folder);
		Day.Story()->Begin();
		Day.Until([&] { return Day.Story()->IsRunning(); });
		TestTrue(TEXT("The household runs next to the story"), Day.Life.Mode() == UAusterityLife::EMode::Campaign);
		const FString Mission = Day.State()->Objective().Title;
		const int32 Lei = Day.State()->Money();
		TestTrue(TEXT("Same purse"), Day.Life.Pocket.Buy(ELifeItem::Tinned) && Day.State()->Money() == Lei - 9);
		Day.Run(1);
		TestEqual(TEXT("The mission stays on the card"), Day.State()->Objective().Title, Mission);
		Day.Life.Track(TEXT("returns"));
		Day.Run(0.2f);
		TestEqual(TEXT("until an errand is started"), Day.State()->Objective().Title, FString(TEXT("Sticle și borcane")));
		Day.Life.Untrack();
		Day.Story()->Checkpoint();
	}
	FDay Day(*this, Folder);
	TestTrue(TEXT("Loads"), Day.Story()->Continue());
	Day.Until([&] { return Day.Story()->IsRunning(); });
	TestTrue(TEXT("The bag came along"), Day.Has(ELifeItem::Tinned) == 1);
	TestFalse(TEXT("No outing was written"), IFileManager::Get().FileExists(*(Folder / TEXT("outing.save"))));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLifeSundayTest, "Austerity.Story.Life.Sunday", Flags)
bool FLifeSundayTest::RunTest(const FString&)
{
	using EPhase = FLifeSunday::EPhase;
	const FString Folder = Scratch(TEXT("sunday"));
	TestTrue(TEXT("Odd and even plates"), FLifeSunday::Parity(TEXT("1-B-2436")) == 0 && FLifeSunday::Parity(TEXT("B 107 PAC")) == 1);
	double Litres = 0;
	{
		FDay Day(*this, Folder);
		Day.Start(TEXT("works"));
		FLifeSunday& Sunday = Day.Life.Sunday;
		Day.Press(TEXT("peco"));
		Day.Pick(TEXT("Dacia mea"));
		TestEqual(TEXT("The car is in the bay"), Day.Life.Tracked(), FName(TEXT("car")));
		AActor* Car = nullptr;
		for (TActorIterator<AActor> It(Day.World); It; ++It)
			if (const IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(*It); Wheel && FVector::Dist2D(It->GetActorLocation(), FLifeSunday::Lane(-18).At) < 300) Car = *It;
		if (!TestNotNull(TEXT("There it stands"), Car)) return false;
		StoryWorld::PutInCar(Day.World, Car);
		Day.Tick();
		TestTrue(TEXT("At the tail of the line"), Sunday.CanJoin() && Sunday.Plate() == TEXT("1-B-8130"));
		Sunday.Use();
		TestEqual(TEXT("The coupon"), Day.Life.Page(), FName(TEXT("coupon")));
		Day.Pick(TEXT("Numere impare"));
		TestTrue(TEXT("Not on an odd Sunday"), Sunday.Phase() == EPhase::None && !Day.Life.Reply().IsEmpty());
		Day.Pick(TEXT("Numere pare"));
		TestTrue(TEXT("Three ahead"), Sunday.Phase() == EPhase::Queue && Sunday.Ahead() == 3 && Day.State()->bPlayerLocked);
		TestTrue(TEXT("The line moves on its own"), Day.Until([&] { return Sunday.Ahead() == 2; }, 6));
		Sunday.Use();
		Sunday.Use();
		TestTrue(TEXT("At the pump"), Sunday.Phase() == EPhase::Pump && FVector::Dist2D(Car->GetActorLocation(), FLifeSunday::Lane(0).At) < 60);
		Sunday.Use();
		Day.Run(1);
		Sunday.Use();
		TestTrue(TEXT("Five litres at least"), Sunday.Phase() == EPhase::Pump);
		Day.Until([&] { return Sunday.Litres() > 7; }, 6);
		Sunday.Use();
		TestTrue(TEXT("On the road"), Sunday.Phase() == EPhase::Drive && !Day.State()->bPlayerLocked);
		const FVector Goal = Sunday.Target().At;
		for (int32 I = 0; I < 400 && FVector::Dist2D(Car->GetActorLocation(), Goal) > 1000; I++)
		{
			const FVector Here = Car->GetActorLocation();
			Car->SetActorLocation(Here + (Goal - Here).GetSafeNormal2D() * 800, false, nullptr, ETeleportType::TeleportPhysics);
			Day.Tick();
			if (I == 60) Day.Life.SaveOuting();
		}
		TestTrue(TEXT("At the gate with fuel to spare"), Sunday.HasArrived() && Sunday.Remaining() > 1 && Sunday.Remaining() < 5);
		Day.Run(1);
		Litres = Sunday.Litres();
		Sunday.Use();
		TestTrue(TEXT("The bill adds up"), Day.Life.Page() == TEXT("waybill") && Day.State()->Money() == 75 + 153 + 25 - FMath::RoundToInt32(Litres * 9) && Day.Book().Sundays == 1);
	}
	// Half way there a saved errand goes on.
	const TSharedPtr<FJsonObject> Saved = StoryJson::Make({ { TEXT("litres"), 7.0 }, { TEXT("remaining"), 4.0 }, { TEXT("metres"), 800.0 }, { TEXT("clean"), true }, { TEXT("condition"), 90 } });
	FDay Later(*this, Folder);
	Later.Start(TEXT("works"));
	StoryWorld::PutInCar(Later.World, Later.State()->StoryVehicle.Get());
	Later.Tick();
	Later.Life.Sunday.Load(*Saved);
	TestTrue(TEXT("The errand goes on"), Later.Life.Sunday.Phase() == EPhase::Drive && Later.Life.Sunday.Remaining() == 4);
	Later.Life.Cancel();
	TestTrue(TEXT("X puts it down for free"), Later.Life.Sunday.Phase() == EPhase::None && Later.State()->Money() == 75);
	Saved->SetNumberField(TEXT("remaining"), 12);
	Later.Life.Sunday.Load(*Saved);
	TestTrue(TEXT("A forged coupon is worthless"), Later.Life.Sunday.Phase() == EPhase::None);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLifeFamilyTest, "Austerity.Story.Life.Family", Flags)
bool FLifeFamilyTest::RunTest(const FString&)
{
	FDay Day(*this, Scratch(TEXT("family")));
	Day.Start(TEXT("ignat"));
	FLifeFamily& Family = Day.Life.Family;
	const FStoryPose Gate = FLifeFamily::Gate();
	const auto Park = [&](const FString& Edition) {
		AActor* Car = StoryActors::SpawnCar(Day.World, 8, FTransform(FRotator(0, Gate.Yaw, 0), Gate.At + FVector(0, 0, 10)), Edition);
		StoryWorld::PutInCar(Day.World, Car);
		Day.Run(0.5f);
		return Car;
	};
	Day.State()->AddMoney(200, TEXT("test"));
	Day.Life.Pocket.SaveAtCec(200);
	for (int32 Step = 1; Step <= 4; Step++) Day.Life.Pocket.StampPassbook(Step);
	TestEqual(TEXT("The prize has been collected"), Day.Book().Passbook, 4);
	AActor* Other = Park(FString());
	TestFalse(TEXT("Any other car is just a car"), Family.IsNearby());
	Other->Destroy();
	AActor* Car = Park(TEXT("prize"));
	if (StoryActors::Read(Car, TEXT("Edition")) != TEXT("prize")) return AddInfo(TEXT("The stand-in car has no edition")), true;
	TestTrue(TEXT("The red one brings Dad to the gate"), Family.IsNearby() && !Family.Prompt().IsEmpty());
	const FVector Parked = Car->GetActorLocation();
	IAusterityVehicle* Body = Cast<IAusterityVehicle>(Car);
	Body->ApplyImpact(Parked + Car->GetActorForwardVector() * 200, Car->GetActorForwardVector() * -100000, 0.3f);
	const float Dented = Body->VehicleStatus().Condition;
	TestTrue(TEXT("The road has left its mark"), Dented < 99);
	TestTrue(TEXT("E"), Family.Use() && Family.IsActive() && Day.State()->bPlayerLocked && !Day.State()->PlayerVehicle.IsValid());
	TestTrue(TEXT("Before the lens the car is as new"), Body->VehicleStatus().Condition > 99);
	Family.Replay();
	int32 Lines = 0;
	const FDelegateHandle Ear = Day.State()->OnLine.AddLambda([&](const FAusterityLine& Line) { Lines += Line.Speaker == TEXT("Tata"); });
	Day.Run(FLifeFamily::Duration + 0.5f);
	Day.State()->OnLine.Remove(Ear);
	TestTrue(TEXT("Dad says his three lines and hands over the camera"), Lines == 3 && Family.IsReady());
	Family.Turn(1);
	Family.Load();
	Day.Tick();
	TestTrue(TEXT("Another angle, another film"), Family.Angle() == 1 && Family.Stock() == 1);
	Day.Life.Cancel();
	Day.Tick();
	TestTrue(TEXT("X leaves"), !Family.IsActive() && !Day.State()->bPlayerLocked);
	TestTrue(TEXT("The car is where it was parked"), FVector::Dist2D(Car->GetActorLocation(), Parked) < 60);
	TestTrue(TEXT("With its dents"), FMath::Abs(Body->VehicleStatus().Condition - Dented) < 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLifeUnireaTest, "Austerity.Story.Life.Unirea", Flags)
bool FLifeUnireaTest::RunTest(const FString&)
{
	FDay Day(*this, Scratch(TEXT("unirea")));
	UAusterityLife& Life = Day.Life;
	const FLifeData& Data = FLifeData::Get();
	Day.Start(TEXT("line"));
	Day.State()->SetMoney(2000);
	int32 Before = 2000;
	const auto Spent = [&] { const int32 Lei = Before - Day.State()->Money(); Before = Day.State()->Money(); return Lei; };

	// A free fitting, then the till, and the coat is in the wardrobe.
	const FName Came = Life.Outfit();
	Day.Press(TEXT("clothes"));
	Day.Pick(Data.Rack[1].Name);
	TestTrue(TEXT("Trying it on is free"), Spent() == 0 && !Life.Pocket.Owns(1) && Life.Page() == TEXT("clothes"));
	Day.Pick(Data.Rack[1].Name);
	TestTrue(TEXT("The second time he pays"), Spent() == Data.Rack[1].Price && Life.Pocket.Owns(1) && Life.Outfit() == Data.Rack[1].Id);
	Life.Show(TEXT("wardrobe"));
	Day.Pick(Data.Rack[FMath::Max(0, Data.OutfitIndex(Came))].Name);
	TestTrue(TEXT("His own coat is still there"), Life.Outfit() == Came && Spent() == 0);

	Day.Press(TEXT("electro"));
	Day.Pick(TEXT("Radio cu tranzistori"));
	TestTrue(TEXT("The radio plays at once"), Day.Book().Radio && Spent() == Data.Price(TEXT("radio")));
	Day.Press(TEXT("pots"));
	Day.Pick(TEXT("Cratiță emailată"));
	TestTrue(TEXT("A pot for the peas"), Day.Book().Pot && Spent() == Data.Price(TEXT("pot")));
	Day.Press(TEXT("pots"));
	Day.Pick(TEXT("Am deja una"));

	Day.Press(TEXT("cafe"));
	for (const ELifeItem Item : { ELifeItem::Cake, ELifeItem::Coffee })
	{
		if (Life.Page() != TEXT("cafe")) Day.Press(TEXT("cafe"));
		Day.Pick(Data.Good(Item).Name);
		TestTrue(Data.Good(Item).Name, Day.Has(Item) == 1 && Spent() == Data.Good(Item).Price);
	}
	Life.Show(TEXT("bag"));
	Day.Pick(Data.Good(ELifeItem::Coffee).Name);
	TestTrue(TEXT("Coffee is for running"), Day.Has(ELifeItem::Coffee) == 0 && Life.Page().IsNone());

	Day.Press(TEXT("parts"));
	Day.Pick(Data.Good(ELifeItem::Kit).Name);
	TestTrue(TEXT("A repair kit"), Day.Has(ELifeItem::Kit) == 1 && Spent() == Data.Good(ELifeItem::Kit).Price);
	if (Life.Page() != TEXT("parts")) Day.Press(TEXT("parts"));
	Day.Pick(TEXT("Cheie franceză"));
	TestTrue(TEXT("A spanner"), Life.Pocket.HasSpanner() && Spent() == Data.Price(TEXT("spanner")));
	Day.Press(TEXT("parts"));
	Day.Pick(TEXT("Pistol de semnalizare"));
	TestTrue(TEXT("Four flares"), Day.Book().Signal && Day.Book().Flares == 4 && Spent() == Data.Price(TEXT("signalKit")));

	// The first hire costs money. With 200 lei at CEC the next one does not.
	const TSharedPtr<FJsonObject> Rental = StoryJson::Children(*Data.Root, TEXT("rentals"))[0];
	Day.Press(TEXT("hire"));
	Day.Pick(StoryJson::String(*Rental, TEXT("name")));
	TestEqual(TEXT("Hired"), Spent(), int32(StoryJson::Number(*Rental, TEXT("price"))));
	TestTrue(TEXT("and marked on the map"), Life.Tracked() == TEXT("car") && Life.Pin().IsSet());
	Day.Press(TEXT("bank"));
	const TArray<FLifeChoice>& Sums = Life.Paper().Choices;
	const int32 Deposit = Sums.IndexOfByPredicate([](const FLifeChoice& Choice) { return Choice.Title == TEXT("Depunere") && Choice.Badge.StartsWith(TEXT("200")); });
	TestTrue(TEXT("A deposit of 200 lei"), Sums.IsValidIndex(Deposit));
	if (Sums.IsValidIndex(Deposit)) Life.Choose(Deposit);
	TestTrue(TEXT("In the savings book"), Day.Book().Savings == 200 && Spent() == 200);
	Life.Close();
	Day.Press(TEXT("hire"));
	Day.Pick(StoryJson::String(*Rental, TEXT("name")));
	TestEqual(TEXT("Free for a saver"), Spent(), 0);

	for (int32 I = 0; I < Data.Sights.Num(); I++)
	{
		Day.Press(FName(TEXT("sight"), I + 1), Data.Sights[I].At.At);
		TestTrue(Data.Sights[I].Name, Life.Page() == TEXT("postcard") && Life.Paper().Title == Data.Sights[I].Name && Day.Book().Visits >> I & 1);
		Life.Close();
	}
	TestEqual(TEXT("Eight postcards"), Day.Book().Visits, 255);

	// Two lei, a seat, and out again after the curtain call.
	Day.Press(TEXT("circus"));
	Day.Pick(TEXT("Ia loc"));
	TestTrue(TEXT("On his way to the seat"), Day.State()->bPlayerLocked);
	Day.Run(6);
	TestEqual(TEXT("A ticket to the circus"), Spent(), 2);
	TestTrue(TEXT("The curtain falls"), Day.Until([&] { return !Day.State()->bPlayerLocked; }, 40));

	// Every note of the hora.
	Day.Press(TEXT("concert"));
	Day.Pick(TEXT("Urcă pe scenă"));
	TestTrue(TEXT("The orchestra waits for him"), Day.Until([&] { return Life.Game.IsValid(); }, 8) && Day.State()->Panel() == TEXT("rhythm"));
	int32 Next = 0;
	Day.Until([&] {
		if (!Life.Game.IsValid()) return true;
		const FLifeRhythm& Song = *static_cast<const FLifeRhythm*>(Life.Game.Get());
		while (Song.Notes.IsValidIndex(Next) && Song.Notes[Next].At <= Song.Time + 0.02)
			Day.Act(*FString::Printf(TEXT("{\"act\":\"hit\",\"lane\":%d}"), Song.Notes[Next++].Lane));
		return false;
	}, 70);
	TestTrue(TEXT("The jury"), Life.Page() == TEXT("review") && Day.Book().BestConcert >= 90);
	TestTrue(TEXT("A prize"), Spent() < 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStoryRiserTest, "Austerity.Story.Riser", Flags)
bool FStoryRiserTest::RunTest(const FString&)
{
	const auto Campaign = [](FDay& Day) {
		Day.Story()->Begin();
		Day.Until([&] { return Day.Story()->IsRunning(); });
		Day.Run(0.2f);
	};
	const FString Folder = Scratch(TEXT("riser"));
	{
		// Somebody who never opens the outing finds Anica's repair.
		FDay Day(*this, Folder);
		Campaign(Day);
		TestEqual(TEXT("Still closed"), Day.Book().Repair, 0);
		Day.Press(TEXT("riser"));
		TestTrue(TEXT("Her name in pencil and a postcard"), Day.Life.Page() == TEXT("panel1989") && Day.Life.Paper().Text.Contains(TEXT("A., ap. 17")) && Day.Life.Paper().Text.Contains(TEXT("Costinești")));
		TestFalse(TEXT("With a subtitle"), Day.Life.Paper().English.IsEmpty());
		Day.Pick(TEXT("Un sfert de tură"));
		TestTrue(TEXT("It holds"), Day.Book().Repair == 3 && Day.Life.Page().IsNone());
		Day.Press(TEXT("neighbour"));
		TestTrue(TEXT("Anica knows about the elbow"), Day.Life.Paper().Text.StartsWith(TEXT("Cotul?")));
		Day.Life.Close();
		TestEqual(TEXT("The story did not move"), Day.Story()->Stage(), FName(TEXT("brief")));
	}
	{
		// The repair itself, in 1989.
		FDay Day(*this, Folder);
		Day.Start(TEXT("line"));
		Day.Press(TEXT("riser"));
		Day.Pick(TEXT("Vedem noi"));
		Day.Pick(TEXT("Apucă-te de treabă"));
		TestTrue(TEXT("Not without an elbow"), Day.Book().Repair == 1 && Day.Life.Reply().Contains(TEXT("elbow")));
		Day.Life.Close();
		Day.Shift(TEXT("inspection"));
		Day.Life.Close();
		Day.Press(TEXT("riser"));
		Day.Pick(TEXT("Apucă-te de treabă"));
		TestEqual(TEXT("A perfect shift brings both"), Day.Book().Repair, 2);
		Day.Pick(TEXT("Pune cotul"));
		TestFalse(TEXT("A cold bath for the wrong order"), Day.Life.Reply().IsEmpty());
		for (const TCHAR* Step : { TEXT("Închide turul"), TEXT("Pune cotul"), TEXT("Dă drumul pe retur") }) Day.Pick(Step);
		const int32 Lei = Day.State()->Money();
		Day.Pick(TEXT("Ilie, ap. 16"));
		TestTrue(TEXT("Signed, and nobody pays for it"), Day.Book().Repair == 3 && Day.State()->Money() == Lei);
		TestEqual(TEXT("The profile keeps the name"), FStoryAfter::Signature(Day.World), FString(TEXT("ilie")));
	}
	{
		FDay Day(*this, Folder);
		Day.Start(TEXT("line"));
		TestEqual(TEXT("A new outing starts with a cut riser"), Day.Book().Repair, 0);
	}
	// Fifty years later in another save.
	FDay Day(*this, Folder);
	Campaign(Day);
	Day.Press(TEXT("riser"));
	TestTrue(TEXT("The player's own name behind the cover"), Day.Life.Paper().Text.Contains(TEXT("I., ap. 16")));
	Day.Pick(TEXT("Un sfert de tură"));
	Day.Press(TEXT("neighbour"));
	TestTrue(TEXT("Anica held the torch"), Day.Life.Paper().Text.Contains(TEXT("lanterna")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStoryAfterTest, "Austerity.Story.Aftermath", Flags)
bool FStoryAfterTest::RunTest(const FString&)
{
	for (const FStoryAfterPlace& Place : FStoryAfter::Get().Places)
		for (const TPair<FName, TArray<FAusterityLine>>& Ending : Place.Lines)
			for (const FAusterityLine& Line : Ending.Value)
			{
				TestFalse(Place.Id.ToString() + TEXT(" has text and a subtitle"), Line.Text.IsEmpty() || Line.English.IsEmpty());
				const bool bHeard = Line.Speaker == TEXT("Ilie") || Line.Speaker == TEXT("Canal 0")
					|| Place.People.ContainsByPredicate([&](const FStoryAfterPlace::FNeighbour& Person) { return Person.Speaker == Line.Speaker && Person.In.Contains(Ending.Key); });
				TestTrue(Line.Speaker + TEXT(" stands at the ") + Place.Id.ToString(), bHeard);
			}
	const FString Folder = Scratch(TEXT("after"));
	const auto Load = [&](FDay& Day, const TCHAR* Supply, int32 Relays) {
		UAusteritySave::Get(Day.World)->SetSection(EAusteritySlot::Campaign, TEXT("campaign"), StoryJson::Make({
			{ TEXT("rules"), StoryJson::Make({ { TEXT("stage"), TEXT("free") }, { TEXT("supply"), Supply }, { TEXT("relays"), Relays } }) }, { TEXT("lei"), 300 }, { TEXT("coda"), true } }));
		TestTrue(TEXT("Loads"), Day.Story()->Continue());
		Day.Until([&] { return Day.Story()->IsRunning(); });
		Day.Run(1);
	};
	const auto Stands = [](const FDay& Day, const TCHAR* Model) {
		for (TActorIterator<AAusterityStoryProp> It(Day.World); It; ++It)
			if (It->GetComponentsByTag(UStaticMeshComponent::StaticClass(), Model).Num()) return true;
		return false;
	};
	const auto Visit = [&](FDay& Day, const TCHAR* Id) {
		const FStoryAfterPlace* Place = FStoryAfter::Get().Places.FindByPredicate([Id](const FStoryAfterPlace& Each) { return Each.Id == Id; });
		Day.Stand(Place->At.At);
		Day.Run(1);
		Day.Story()->Aftermath()->Talk(Id);
	};
	{
		FDay Day(*this, Folder);
		Load(Day, TEXT("city"), 0);
		AAusterityAftermath* After = Day.Story()->Aftermath();
		TestEqual(TEXT("The city has water"), After->Now(), FName(TEXT("city")));
		Visit(Day, TEXT("laundry"));
		TestTrue(TEXT("The laundry has opened"), Stands(Day, TEXT("NoticeOpen")) && After->Heard(TEXT("laundry")) == 1);
		Visit(Day, TEXT("tap"));
		TestTrue(TEXT("Nobody queues at Scara B"), !Stands(Day, TEXT("NoticeTap")) && After->Heard(TEXT("tap")) == 0);
		Visit(Day, TEXT("bath"));
		const float Before = After->Bath();
		Day.Run(3);
		TestTrue(TEXT("The bath fills"), After->Bath() > Before && Before > 0);
		Day.Story()->Checkpoint();
	}
	{
		FDay Day(*this, Folder);
		Day.Story()->Continue();
		Day.Until([&] { return Day.Story()->IsRunning(); });
		TestTrue(TEXT("Remembered with the checkpoint"), Day.Story()->Aftermath()->Heard(TEXT("laundry")) == 1 && Day.Story()->Aftermath()->Bath() > 0);
	}
	FDay Day(*this, Folder);
	Load(Day, TEXT("block"), 7);
	AAusterityAftermath* After = Day.Story()->Aftermath();
	Visit(Day, TEXT("tap"));
	TestTrue(TEXT("The only warm tap"), Stands(Day, TEXT("NoticeTap")) && After->Heard(TEXT("tap")) == 1);
	Visit(Day, TEXT("laundry"));
	TestTrue(TEXT("The laundry is shut"), Stands(Day, TEXT("NoticeShut")));
	Day.Story()->Share();
	Day.Run(1.5f);
	TestTrue(TEXT("Sharing opens it"), After->Now() == TEXT("city") && Stands(Day, TEXT("NoticeOpen")) && !Stands(Day, TEXT("NoticeShut")));
	return true;
}

/** The pipes: the theft can be read off the gauges, and the numbers are the ones the story has always quoted. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStoryNetworkTest, "Austerity.Story.Network", Flags)
bool FStoryNetworkTest::RunTest(const FString&)
{
	const FStoryNetwork& Network = FStoryNetwork::Get();
	const int32 Home = Network.Find(TEXT("scara-b")), Pool = Network.Find(TEXT("pool")), Plant = Network.Find(TEXT("plant"));
	TestEqual(TEXT("Eight manholes"), Network.Nodes.Num(), 8);
	if (Home < 0 || Pool < 0 || Plant != 0) return false;
	const auto Degrees = [&](FName Supply, double Eased = 0) { return FMath::RoundToInt32(Network.Solve(Supply, Eased)[Home].Celsius); };
	TestEqual(TEXT("Scara B before"), Degrees(NAME_None), 11);
	TestEqual(TEXT("Scara B with the city"), Degrees(TEXT("city")), 38);
	TestEqual(TEXT("Scara B alone"), Degrees(TEXT("block")), 60);
	TestTrue(TEXT("A quarter turn is lukewarm"), FMath::IsWithin(Degrees(NAME_None, 0.25), 20, 30));
	const TArray<FStoryNetwork::FFlow> Before = Network.Solve(NAME_None, 0);
	TestEqual(TEXT("The boiler is hot"), Before[Plant].Celsius, 92.0);
	int32 At = Plant;
	TArray<FName> Way;
	for (; At != INDEX_NONE; At = Network.Next(At, Before)) Way.Add(Network.Nodes[At].Id);
	TestTrue(TEXT("The loud pipe ends at the pool"), Way.Last() == TEXT("pool") && Way.Num() == 5);
	for (int32 I = 1; I < Network.Nodes.Num(); I++)
	{
		const FStoryNetwork::FNode& Node = Network.Nodes[I];
		TestTrue(Node.Label + TEXT(" is cooler than where it comes from"), Before[I].Celsius < Before[Node.From].Celsius && Node.From < I);
		TestEqual(Node.Label + TEXT(" has something said over it, always"), Node.Note.Num(), 3);
	}
	TestTrue(TEXT("Cold gauges point back"), Network.Reading(Home, Before).Contains(TEXT("from Obor, west")));
	TestTrue(TEXT("Hot ones point on"), Network.Reading(Network.Find(TEXT("magheru")), Before).Contains(TEXT("north-east to Dorobanți")));

	const FString Folder = Scratch(TEXT("network"));
	{
		FDay Day(*this, Folder);
		Day.Story()->Begin();
		Day.Until([&] { return Day.Story()->IsRunning() && !Day.Story()->IsArriving(); });
		AAusterityNetwork* Pipes = Day.Story()->Network();
		if (!TestNotNull(TEXT("There are pipes"), Pipes)) return false;
		Pipes->EaseValve();
		TestFalse(TEXT("Nobody knows which valve yet"), Pipes->IsEased());
		Pipes->ReadGauge(Home);
		Pipes->OpenBook();
		TestTrue(TEXT("Since when"), Day.Life.Page() == TEXT("valvebook") && Day.Life.Paper().Text.Contains(TEXT("Se desface luni")));
		TestTrue(TEXT("The page is copied"), Day.Life.ChooseTitled(TEXT("Copiază pagina")) && Pipes->HasCopied() && !Day.State()->HasPanel());
		Pipes->EaseValve();
		TestTrue(TEXT("Lukewarm"), Pipes->IsEased() && Pipes->Celsius(TEXT("scara-b")) > 20 && Pipes->News().Log.Num() == 2 && Pipes->News().Block > 20);
		Day.Story()->Checkpoint();
	}
	FDay Day(*this, Folder);
	Day.Story()->Continue();
	Day.Until([&] { return Day.Story()->IsRunning(); });
	const AAusterityNetwork* Pipes = Day.Story()->Network();
	TestTrue(TEXT("Remembered with the checkpoint"), Pipes->IsEased() && Pipes->HasRead(TEXT("scara-b")) && Pipes->HasRead(TEXT("book")));
	return true;
}

/** A paid staircase, a dead lift, a climb and a fuse. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStoryFavoursTest, "Austerity.Story.City", Flags)
bool FStoryFavoursTest::RunTest(const FString&)
{
	const FString Folder = Scratch(TEXT("city"));
	const auto Load = [&](FDay& Day, const TCHAR* Stage, float Dark, const TCHAR* Ride) {
		UAusteritySave::Get(Day.World)->SetSection(EAusteritySlot::Campaign, TEXT("campaign"), StoryJson::Make({
			{ TEXT("rules"), StoryJson::Make({ { TEXT("stage"), Stage } }) }, { TEXT("lei"), 30 }, { TEXT("city"), StoryJson::Make({ { TEXT("dark"), Dark }, { TEXT("ride"), Ride } }) } }));
		TestTrue(TEXT("Loads"), Day.Story()->Continue());
		Day.Until([&] { return Day.Story()->IsRunning() && !Day.Story()->IsArriving(); });
		Day.Run(0.5f);
		return Day.Story()->City();
	};
	{
		FDay Day(*this, Folder);
		AAusterityCity* City = Load(Day, TEXT("hold"), 0, TEXT("gone"));
		if (!TestNotNull(TEXT("There is a city"), City)) return false;
		Day.Stand(City->Stair()[0].At);
		City->CutThrough(0);
		TestTrue(TEXT("Twenty lei to the yard"), City->Crossings() == 1 && Day.State()->Money() == 10 && FVector::Dist2D(StoryWorld::Where(Day.World), City->Stair()[1].At) < 300);
		City->CutThrough(1);
		TestEqual(TEXT("Not straight back"), City->Crossings(), 1);
		Day.Run(26);
		City->CutThrough(1);
		TestTrue(TEXT("Not on ten lei either"), City->Crossings() == 1 && Day.State()->Money() == 10);
	}
	{
		FDay Day(*this, Folder);
		AAusterityCity* City = Load(Day, TEXT("hold"), 0, TEXT("home"));
		Day.Stand(City->Stair()[1].At);
		City->CutThrough(1);
		TestTrue(TEXT("A friend goes free"), City->Crossings() == 1 && Day.State()->Money() == 30);
	}
	{
		FDay Day(*this, Folder);
		AAusterityCity* City = Load(Day, TEXT("lift"), 200, TEXT("gone"));
		TestTrue(TEXT("The cut is remembered"), City->IsDark() && City->PocketMoney() == 5);
		Day.Stand(FStoryPlaces::Get().Site(TEXT("lift")).At);
		Day.Story()->Use();
		TestTrue(TEXT("The stairs take a while"), Day.Story()->Stage() == TEXT("lift"));
		TestTrue(TEXT("The stairs lead up too"), Day.Until([&] { return Day.Story()->Stage() == TEXT("desk"); }, 8));
		TestFalse(TEXT("The power is back at the console"), City->IsDark());
	}
	FDay Day(*this, Folder);
	AAusterityCity* City = Load(Day, TEXT("lift"), 200, TEXT("gone"));
	const int32 Stars = Day.State()->Stars();
	City->PutFuseBack();
	TestTrue(TEXT("Light, and a star"), !City->IsDark() && Day.State()->Stars() == Stars + 1);
	Day.Stand(FStoryPlaces::Get().Site(TEXT("lift")).At);
	Day.Story()->Use();
	TestTrue(TEXT("The lift works at once"), Day.Story()->Stage() == TEXT("desk"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStoryGarageTest, "Austerity.Story.Garage", Flags)
bool FStoryGarageTest::RunTest(const FString&)
{
	const FString Folder = Scratch(TEXT("garage"));
	using EFault = AAusterityGarage::EFault;
	const auto Load = [&](FDay& Day, const TCHAR* Stage, const StoryJson::FObject& Kept) {
		UAusteritySave::Get(Day.World)->SetSection(EAusteritySlot::Campaign, TEXT("campaign"), StoryJson::Make({
			{ TEXT("rules"), StoryJson::Make({ { TEXT("stage"), Stage } }) }, { TEXT("lei"), 100 }, { TEXT("coda"), true }, { TEXT("garage"), Kept } }));
		TestTrue(TEXT("Loads"), Day.Story()->Continue());
		Day.Until([&] { return Day.Story()->IsRunning() && !Day.Story()->IsArriving(); });
		Day.Run(0.5f);
		return Day.Story()->Garage();
	};
	{
		FDay Day(*this, Folder);
		TestTrue(TEXT("Sound before the escape"), Load(Day, TEXT("alex"), StoryJson::Make({}))->Fault() == EFault::Sound);
	}
	{
		FDay Day(*this, Folder);
		AAusterityGarage* Yard = Load(Day, TEXT("petition"), StoryJson::Make({}));
		TestTrue(TEXT("The patrols did it"), Yard->Fault() == EFault::Pulling && Yard->Strength() < 0);
		Yard->Shake();
		TestEqual(TEXT("No part for no diagnosis"), Day.State()->Money(), 100);
		Yard->Suspect(TEXT("tracking"));
		Yard->Offer(TEXT("cash"));
		Yard->Shake();
		TestEqual(TEXT("Twenty is not forty"), Day.State()->Money(), 100);
		Yard->Offer(TEXT("cash"));
		Yard->Shake();
		TestEqual(TEXT("Forty is"), Day.State()->Money(), 60);
		for (const TCHAR* Step : { TEXT("nuts"), TEXT("lift"), TEXT("swap"), TEXT("bleed"), TEXT("torque") }) Yard->Turn(Step);
		TestTrue(TEXT("The tracking was fine"), Yard->Fault() == EFault::Pulling && Day.State()->Money() == 60);
		Yard->Suspect(TEXT("right"));
		Yard->Offer(TEXT("spare"));
		Yard->Offer(TEXT("petrol"));
		Yard->Offer(TEXT("cash"));
		Yard->Shake();
		TestEqual(TEXT("A wheel, petrol and twenty lei"), Day.State()->Money(), 40);
		Yard->Turn(TEXT("lift"));
		Yard->Fit(TEXT("hard"));
		TestTrue(TEXT("Not before it is done"), Yard->Fault() == EFault::Pulling && !Yard->IsOnRamps());
		for (const TCHAR* Step : { TEXT("nuts"), TEXT("lift"), TEXT("swap"), TEXT("bleed"), TEXT("torque") }) Yard->Turn(Step);
		TestTrue(TEXT("One thing left"), Yard->Fault() == EFault::Pulling);
		Yard->Fit(TEXT("hard"));
		TestTrue(TEXT("Straight, nearly"), Yard->Fault() == EFault::Fixed && Yard->Strength() < 0 && Yard->Strength() > -0.02);
		Day.Story()->Checkpoint();
	}
	{
		FDay Day(*this, Folder);
		TestTrue(TEXT("Loads again"), Day.Story()->Continue());
		Day.Until([&] { return Day.Story()->IsRunning() && !Day.Story()->IsArriving(); });
		const AAusterityGarage* Yard = Day.Story()->Garage();
		TestTrue(TEXT("The hard one is still on"), Yard->Fault() == EFault::Fixed && Yard->Tyre() == TEXT("hard"));
	}
	FDay Day(*this, Folder);
	AAusterityGarage* Yard = Load(Day, TEXT("free"), StoryJson::Make({ { TEXT("state"), TEXT("fixed") }, { TEXT("tyre"), TEXT("soft") }, { TEXT("clean"), 3.4 }, { TEXT("air"), 0.3 } }));
	TestTrue(TEXT("A patched tyre pulls nowhere"), Yard->Strength() == 0 && Yard->CleanKm() > 3);
	Yard->CheckUp();
	TestTrue(TEXT("Careful drivers do not pay"), Day.State()->Money() == 100 && Yard->Save()->GetNumberField(TEXT("air")) == 0);
	Yard->Break();
	Yard->Offer(TEXT("cash"));
	Yard->Page();
	Yard->Shake();
	for (const TCHAR* Step : { TEXT("nuts"), TEXT("lift"), TEXT("swap"), TEXT("bleed"), TEXT("torque") }) Yard->Turn(Step);
	TestTrue(TEXT("A second time for twenty lei, on the same tyre"), Yard->Fault() == EFault::Fixed && Yard->Tyre() == TEXT("soft") && Day.State()->Money() == 80);
	return true;
}

#endif
