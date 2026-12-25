#include "AusterityLife.h"

#include "AusterityEvents.h"
#include "AusterityInterfaces.h"
#include "AusterityLog.h"
#include "AusterityStory.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "LifeContacts.h"
#include "LifeData.h"
#include "StoryActors.h"

using StoryJson::Child;
using StoryJson::Children;
using StoryJson::Number;
using StoryJson::String;

/** What E does on the street of 1989, and the people who stand there. */

namespace
{
	/** Residents within this many metres exist. */
	constexpr double Near = 62, Far = 78;
	/** Metres from the shops beyond which a place in line is given up. */
	constexpr double Street = 80;
}

// ---- Places that answer E ----

void UAusterityLife::BuildPoints()
{
	ClearPoints();
	const FLifeData& Data = FLifeData::Get();
	UWorld* World = GetWorld();
	const auto Add = [&](FName Id, const FVector& At, double Radius, int32 Priority) {
		AAusterityStoryPoint* Point = AAusterityStoryPoint::Spawn(World, Id, At + FVector(0, 0, 110), [this, Id] { return Prompt(Id); }, [this, Id] { Use(Id); });
		Point->Reach = Radius * 100;
		Point->Priority = Priority;
		Points.Add(Point);
		return Point;
	};
	for (const FLifeContact& Contact : LifeContacts::All()) Add(Contact.Id, Station(Contact.Id).At, Contact.Radius, 50);
	for (int32 I = 0; I < Data.Sights.Num(); I++) Add(FName(TEXT("sight"), I + 1), Data.Sights[I].At.At, Data.Sights[I].Id == TEXT("village") ? 7 : 14, 10);
	const TArray<TSharedPtr<FJsonObject>> Metro = Children(*Data.Root, TEXT("metro"));
	// Where real trains run, their own stairs answer E. The paper ticket is for a level without them.
	UClass* Rails = FindObject<UClass>(nullptr, TEXT("/Script/AusterityAway.AusterityMetro"));
	if (!Rails || !UGameplayStatics::GetActorOfClass(World, Rails))
		for (int32 I = 0; I < Metro.Num(); I++) Add(FName(TEXT("metro"), I + 1), FStoryPlaces::Pose(*Metro[I]).At, 3.35, 55);
	Places[0] = Add(TEXT("ration"), Milk.Goal().At, 3.85, 60);
	Places[1] = Add(TEXT("fruit"), Fruit.Goal().At, 3.85, 60);
	for (int32 I = 0; I < Data.BottlePlaces.Num(); I++)
	{
		const FStoryPose& At = Data.BottlePlaces[I];
		Add(FName(TEXT("bottles"), I + 1), At.At - FVector(0, 0, 70), 1.77, 52);
		// A blue wire carrier with that many bottles in it.
		AAusterityStoryProp* Carrier = World->SpawnActor<AAusterityStoryProp>(At.At, FRotator(0, At.Yaw, 0));
		const FLinearColor Blue(0.03f, 0.12f, 0.4f), Glass(0.25f, 0.42f, 0.3f);
		Carrier->Part(AAusterityStoryProp::EShape::Box, FVector(0, 0, 3), FVector(24, 36, 3), Blue);
		for (const double Side : { -1.0, 1.0 })
		{
			Carrier->Part(AAusterityStoryProp::EShape::Box, FVector(Side * 12, 0, 12), FVector(1.5, 36, 2), Blue);
			Carrier->Part(AAusterityStoryProp::EShape::Box, FVector(0, Side * 18, 19), FVector(2, 1.5, 38), Blue);
		}
		Carrier->Part(AAusterityStoryProp::EShape::Cylinder, FVector(0, 0, 38), FVector(3, 3, 36), Blue, FRotator(0, 0, 90));
		for (int32 N = 0; N < Data.BottleNames[I].Value; N++)
		{
			const FVector Foot((N % 2 ? 6 : -6), (N / 2 - (Data.BottleNames[I].Value / 2 - 1) / 2.0) * 11, 0);
			Carrier->Part(AAusterityStoryProp::EShape::Cylinder, Foot + FVector(0, 0, 14), FVector(8, 8, 20), Glass);
			Carrier->Part(AAusterityStoryProp::EShape::Cylinder, Foot + FVector(0, 0, 28), FVector(3.4, 3.4, 9), Glass);
		}
		Carriers.Add(Carrier);
	}

	DressRiser();
	Family.Hang();
	AAusterityStoryPoint* Dad = AAusterityStoryPoint::Spawn(World, TEXT("father"), FLifeFamily::Gate().At + FVector(0, 0, 110),
		[this] { return StoryWorld::IsDriving(this) ? FString() : Family.Prompt(); }, [this] { Family.Use(); });
	Dad->Reach = 2500;
	Dad->Priority = 15;
	Points.Add(Dad);
	for (const TSharedPtr<FJsonObject>& Row : Children(*FStoryPlaces::Get().Root, TEXT("residents")))
	{
		FResident Resident;
		Resident.Ref = FName(String(*Row, TEXT("ref")));
		Resident.Outfit = String(*Row, TEXT("outfit"));
		Resident.Task = String(*Row, TEXT("task"));
		Resident.Seed = Number(*Row, TEXT("seed"));
		Resident.At = FStoryPlaces::Pose(*Row);
		if (bool bAfter; Row->TryGetBoolField(TEXT("after"), bAfter)) Resident.After = bAfter;
		Resident.Recipient = Number(*Row, TEXT("recipient"), -1);
		Residents.Add(Resident);
	}
}

void UAusterityLife::ClearPoints()
{
	for (AAusterityStoryPoint* Point : Points)
		if (Point) Point->Destroy();
	Points.Reset();
	Family.TakeDown();
	if (Riser) Riser->Destroy();
	Riser = nullptr;
	for (AActor* Carrier : Carriers)
		if (Carrier) Carrier->Destroy();
	Carriers.Reset();
	for (const FResident& Resident : Residents)
		if (AActor* Body = Resident.Body.Get()) Body->Destroy();
	Residents.Reset();
	for (TArray<FCustomer>& Row : Crowd)
	{
		for (const FCustomer& Customer : Row)
			if (AActor* Body = Customer.Body.Get()) Body->Destroy();
		Row.Reset();
	}
	Places[0] = Places[1] = nullptr;
}

/** Empty when E means nothing here now. */
FString UAusterityLife::Prompt(FName Id) const
{
	if (!IsQuiet()) return FString();
	const FLifeBook& Book = Pocket.Book();
	const FString Plain = Id.GetPlainNameString();
	const int32 Number = Id.GetNumber() - 1;
	const bool bLine = Id == TEXT("ration") || Id == TEXT("fruit");
	// Somebody in line does not wander off to another counter with the same key.
	if (Waiting()) return bLine && Waiting() == &Line(Id == TEXT("fruit")) ? LinePrompt(Id == TEXT("fruit")) : FString();
	if (Plate >= 0)
	{
		const TArray<TSharedPtr<FJsonObject>> Guests = Children(*FLifeData::Get().Root, TEXT("neighbours"));
		return Guests.IsValidIndex(Plate) && Id == FName(String(*Guests[Plate], TEXT("id"))) ? TEXT("Serve ") + String(*Guests[Plate], TEXT("name")) : FString();
	}
	if (bLine) return LinePrompt(Id == TEXT("fruit"));
	if (Plain == TEXT("bottles"))
		return Book.Collected >> Number & 1 ? FString() : FString::Printf(TEXT("Pick up %d empties"), FLifeData::Get().BottleNames[Number].Value);
	if (Plain == TEXT("sight")) return TEXT("Postcard · ") + FLifeData::Get().Sights[Number].Name;
	if (Plain == TEXT("metro"))
		return FString::Printf(TEXT("M2 · %s · 1 leu%s"), *String(*Children(*FLifeData::Get().Root, TEXT("metro"))[Number], TEXT("name")), Holding() ? TEXT(" · Leave queue") : TEXT(""));
	if (Id == TEXT("well") && DrinkWait > 0) return FString();
	if ((Id == TEXT("pen") || Id == TEXT("host")) && Book.Ignat) return FString();
	const FLifeContact* Contact = LifeContacts::Find(Id);
	if (!Contact || Contact->Verb.IsEmpty()) return FString();
	const FStoryPose At = Station(Id);
	return Metres(At.At) <= Contact->Radius + 0.3 && Sees(At.At) ? Contact->Verb : FString();
}

bool UAusterityLife::Use(FName Id)
{
	if (Prompt(Id).IsEmpty()) return false;
	const FString Plain = Id.GetPlainNameString();
	const int32 Number = Id.GetNumber() - 1;
	if (Id == TEXT("ration") || Id == TEXT("fruit")) UseLine(Id == TEXT("fruit"));
	else if (Plate >= 0) Serve();
	else if (Plain == TEXT("bottles")) CollectBottles(Number);
	else if (Plain == TEXT("sight")) OpenCard(Number, true);
	else if (Plain == TEXT("metro"))
	{
		Edition = Number;
		if (const FString Why = CannotTravel(); !Why.IsEmpty()) Toast(Why);
		else Show(TEXT("metro"));
	}
	else if (Id == TEXT("well")) Draw();
	else if (Id == TEXT("riser")) OpenRiser();
	else
	{
		if (Id == TEXT("host") && Pocket.Visit(7) && Pocket.Post(FString(), 0, FLifeBasket::Of({ { ELifeItem::Bread, 1 } }))) Toast(TEXT("Veta gave you a loaf   /   I   Open bag"), 5);
		if (Id == TEXT("concert")) Pocket.Visit(3);
		if (Id == TEXT("clothes") || Id == TEXT("fitting") || Id == TEXT("electro") || Id == TEXT("pots")) Pocket.Visit(6);
		if (PinId == Id || (PinAt && Metres(*PinAt) < 10)) Untrack();
		Show(Id == TEXT("fitting") ? FName(TEXT("clothes")) : Id == TEXT("paper") && Pocket.Book().Passbook == 2 ? FName(TEXT("draw")) : Id);
	}
	return true;
}

// ---- Queues ----

const FLifeQueue* UAusterityLife::Waiting() const
{
	return Milk.Status == FLifeQueue::EStatus::Waiting ? &Milk : Fruit.Status == FLifeQueue::EStatus::Waiting ? &Fruit : nullptr;
}

const FLifeQueue* UAusterityLife::Holding() const
{
	return Milk.Status == FLifeQueue::EStatus::Held ? &Milk : Fruit.Status == FLifeQueue::EStatus::Held ? &Fruit : nullptr;
}

FString UAusterityLife::LinePrompt(bool bFruit) const
{
	const FLifeQueue& Queue = Line(bFruit);
	switch (Queue.Status)
	{
	case FLifeQueue::EStatus::Waiting:
		if (Queue.IsReady()) return Metres(Queue.Goal().At) < 2.6 ? TEXT("Collect your parcel") : TEXT("Leave a bag to hold this place");
		return bFruit ? TEXT("Leave a bag to hold this place") : TEXT("Leave bottles to hold this place");
	case FLifeQueue::EStatus::Held: return TEXT("Take your place back");
	case FLifeQueue::EStatus::Closed: return PinId == TEXT("basket") && Pocket.HasBasket() ? FString() : FString(TEXT("Restock with a paid shift"));
	default: return bFruit ? TEXT("Queue for oranges") : TEXT("Queue for milk and bread");
	}
}

void UAusterityLife::UseLine(bool bFruit)
{
	FLifeQueue& Queue = Line(bFruit);
	if (Queue.Status == FLifeQueue::EStatus::Closed)
	{
		Track(TEXT("works"));
		return Toast(TEXT("Card stamped   /   Factory marked on the map"));
	}
	if (Queue.Status == FLifeQueue::EStatus::Waiting)
	{
		if (Queue.IsReady() && Metres(Queue.Goal().At) < 2.6) return Show(bFruit ? TEXT("fruit") : TEXT("ration"));
		Queue.Leave();
		Cue(TEXT("queue"));
		return Toast(bFruit ? TEXT("Bag left at Fructe   /   E to take your place back") : TEXT("Bottles left in line   /   E by your bag to return"));
	}
	const bool bBack = Queue.Status == FLifeQueue::EStatus::Held;
	if (!Queue.Join()) return;
	Untrack();
	Cue(TEXT("queue"));
	Say(bBack ? TEXT("Tanti Mioara|Hai, că n-ai pierdut rândul!") : bFruit ? TEXT("Rodica|Se dau câte două. Una pentru copii, una de pus în brad.") : LifeContacts::Gossip(0));
	if (IAusterityPerson* Body = Cast<IAusterityPerson>(StoryWorld::Player(this))) Body->WalkTo(Queue.Goal().At, false);
}

void UAusterityLife::TickLines(float Seconds)
{
	const FLifeBook& Book = Pocket.Book();
	const double Away = Metres(Station(TEXT("basket")).At);
	for (const bool bFruit : { false, true })
	{
		FLifeQueue& Queue = Line(bFruit);
		const bool bStocked = !(bFruit ? Book.Fruit : Book.Ration);
		if (Queue.Cycle != Book.Shifts) Queue.Reset(Book.Shifts, bStocked);
		else if (!bStocked && Queue.Status != FLifeQueue::EStatus::Closed) Queue.Close();
		if (AAusterityStoryPoint* Point = Places[bFruit])
		{
			const FVector At = (Queue.Status == FLifeQueue::EStatus::Closed ? Station(bFruit ? TEXT("fruit") : TEXT("ration")) : Queue.Goal()).At;
			Point->SetActorLocation(At + FVector(0, 0, 110));
			// Whoever stands in line can leave a bag from wherever the line has brought them.
			Point->Reach = Queue.Status == FLifeQueue::EStatus::Waiting ? 460 : Queue.IsActive() ? 350 : Queue.Status == FLifeQueue::EStatus::Closed ? 265 : 385;
			if (PinId == (bFruit ? TEXT("fruit") : TEXT("ration"))) PinAt = At;
		}
		if (!Queue.IsActive()) continue;
		if (Away > Street || State()->Stars() || StoryWorld::IsDriving(this))
		{
			Queue.Cancel();
			Toast(FString(TEXT("Gave up your place at ")) + Queue.Name());
			continue;
		}
		bool bIn = Queue.Status == FLifeQueue::EStatus::Waiting;
		if (bIn && !State()->HasPanel())
		{
			double Gap = Metres(Queue.Goal().At);
			for (int32 I = Queue.Ahead; I < Queue.Layout().Places.Num(); I++) Gap = FMath::Min(Gap, Metres(Queue.Layout().Places[I].At));
			if (Gap > 3)
			{
				Queue.Leave();
				bIn = false;
				Cue(TEXT("queue"));
				Toast(bFruit ? TEXT("Bag left at Fructe   /   E to take your place back") : TEXT("Bottles left in line   /   E by your bag to return"));
			}
		}
		// The seller does not count while the paper is on the counter.
		if (Queue.IsReady() && State()->HasPanel()) continue;
		const FLifeQueue::EEvent Event = Queue.Tick(Seconds);
		if (Event == FLifeQueue::EEvent::Lost)
		{
			Toast(TEXT("Your turn passed   /   Join the back of the line"));
			continue;
		}
		if (Event == FLifeQueue::EEvent::None) continue;
		if (Event == FLifeQueue::EEvent::YourTurn)
		{
			Cue(TEXT("queue"));
			Toast(FString(TEXT("Your turn at ")) + Queue.Name(), 3);
		}
		else if (bIn && !bFruit)
		{
			const TCHAR* Talk = LifeContacts::Exchange(Queue.Ahead, Queue.Exchange, Book.Fruit != 0);
			Say(Talk ? Talk : LifeContacts::Gossip(Queue.Seats() - Queue.Ahead));
		}
		if (bIn)
			if (IAusterityPerson* Body = Cast<IAusterityPerson>(StoryWorld::Player(this))) Body->WalkTo(Queue.Goal().At, false);
	}
}

// ---- People ----

void UAusterityLife::MovePeople(float Seconds)
{
	const FLifeData& Data = FLifeData::Get();
	const FLifeBook& Book = Pocket.Book();
	for (int32 I = 0; I < Carriers.Num(); I++)
		if (Carriers[I]) Carriers[I]->SetActorHiddenInGame((Book.Collected >> I & 1) != 0);

	CrowdWait -= Seconds;
	if (CrowdWait > 0) return;
	// One new face at a time keeps the frame even.
	CrowdWait = 0.12f;
	bool bSpawned = false;
	for (FResident& Resident : Residents)
	{
		const double Range = Metres(Resident.At.At);
		const bool bHere = (!Resident.After || *Resident.After == (Book.Ignat != 0)) && (Resident.Recipient < 0 || Resident.Recipient == Expecting);
		AActor* Body = Resident.Body.Get();
		if (Body && (!bHere || Range > Far))
		{
			Body->Destroy();
			Resident.Body.Reset();
		}
		else if (!Body && bHere && Range < Near && !bSpawned)
		{
			if (!StoryActors::Ground(GetWorld(), Resident.At.At) || !StoryActors::HasRoom(GetWorld(), Resident.At.At)) continue;
			Resident.Body = StoryActors::SpawnPerson(GetWorld(), Resident.Ref, Resident.At.Transform(), Resident.Outfit, Resident.Seed, Resident.Task);
			bSpawned = true;
		}
		else if (Body && Range < 4.8)
		{
			if (!Resident.bLooking)
				if (IAusterityPerson* Person = Cast<IAusterityPerson>(Body)) Person->LookAt(StoryWorld::Player(this));
			Resident.bLooking = true;
		}
		else if (Body && Resident.bLooking)
		{
			Resident.bLooking = false;
			if (IAusterityPerson* Person = Cast<IAusterityPerson>(Body)) Person->LookAt(nullptr);
		}
	}

	const double Away = Metres(Station(TEXT("basket")).At);
	for (const bool bFruit : { false, true })
	{
		TArray<FCustomer>& Row = Crowd[bFruit];
		const FLifeQueue& Queue = Line(bFruit);
		if (Away > Far)
		{
			for (const FCustomer& Customer : Row)
				if (AActor* Body = Customer.Body.Get()) Body->Destroy();
			Row.Reset();
			continue;
		}
		if (Away > Near) continue;
		Row.SetNum(Queue.Seats());
		for (int32 I = 0; I < Row.Num(); I++)
		{
			FCustomer& Customer = Row[I];
			const int32 Slot = I - (Queue.Seats() - Queue.Ahead);
			AActor* Body = Customer.Body.Get();
			if (!Body)
			{
				if (bSpawned || Slot < 0 || Queue.Status == FLifeQueue::EStatus::Closed) continue;
				const FStoryPose At = Queue.Layout().Places[Slot];
				if (!StoryActors::Ground(GetWorld(), At.At) || !StoryActors::HasRoom(GetWorld(), At.At)) continue;
				// The two just ahead of Ilie are the ones who talk.
				const FName Ref = !bFruit && I == Row.Num() - 1 ? FName(TEXT("Nae")) : !bFruit && I == Row.Num() - 2 ? FName(TEXT("Viorica")) : FName(bFruit ? TEXT("shopper") : TEXT("neighbour"), I + 2);
				Customer.Body = StoryActors::SpawnPerson(GetWorld(), Ref, At.Transform(), I % 3 == 1 ? TEXT("postman") : TEXT("neighbour"), 20 + I + (bFruit ? 9 : 0), TEXT("chat"));
				Customer.Exit = -1;
				Customer.Goal = At.At;
				bSpawned = true;
				continue;
			}
			FVector Goal;
			if (Slot >= 0)
			{
				Goal = Queue.Layout().Places[Slot].At;
				Customer.Exit = -1;
			}
			else
			{
				// Served: into the exit aisle, out of the second door and away from the line.
				const TArray<FStoryPose>& Exit = Queue.Layout().Exit;
				if (Customer.Exit < 0) Customer.Exit = 0;
				else if (Exit.IsValidIndex(Customer.Exit) && FVector::Dist2D(Body->GetActorLocation(), Exit[Customer.Exit].At) < 70) Customer.Exit++;
				if (!Exit.IsValidIndex(Customer.Exit))
				{
					Body->Destroy();
					Customer.Body.Reset();
					continue;
				}
				Goal = Exit[Customer.Exit].At;
			}
			if (!Goal.Equals(Customer.Goal, 5))
			{
				Customer.Goal = Goal;
				if (IAusterityPerson* Person = Cast<IAusterityPerson>(Body)) Person->WalkTo(Goal, false);
			}
		}
	}
}

// ---- What the choices do ----

bool UAusterityLife::Paid(int32 Lei)
{
	if (Pocket.Lei() >= Lei) return true;
	Error(FString::Printf(TEXT("You need %d more lei. Try a shift at 23 August."), Lei - Pocket.Lei()));
	return false;
}

void UAusterityLife::Purchase(ELifeItem Item)
{
	const FLifeGoods& Good = FLifeData::Get().Good(Item);
	if (!Paid(Good.Price)) return;
	if (!Pocket.Buy(Item)) return Error(TEXT("Bag full"));
	Receipt(FString::Printf(TEXT("%s   /   −%d lei   ·   I   Bag"), *Good.Name, Good.Price));
}

void UAusterityLife::PurchaseOrder(bool bFruit, int32 Order)
{
	const TArray<FLifeBasket>& Orders = bFruit ? FLifeData::Get().Fruit : FLifeData::Get().Ration;
	FLifeQueue& Queue = Line(bFruit);
	if (!Orders.IsValidIndex(Order) || !Queue.IsReady()) return;
	const int32 Lei = FLifeData::Get().Cost(Orders[Order]);
	if (!Paid(Lei)) return;
	if (!Pocket.Collect(bFruit, Order)) return Error(TEXT("No room for this parcel"));
	Queue.Close();
	if (!bFruit) Send(TEXT("feat"), TEXT("provisions"));
	Receipt(FString::Printf(TEXT("Cartelă ștampilată   /   −%d lei   ·   I   Bag"), Lei));
	Untrack();
	if (Pocket.HasBasket())
	{
		Track(TEXT("basket"));
		Say(TEXT("Tanti Mioara|Când ai de toate, adu-mi și mie sacoșa!"));
	}
}

void UAusterityLife::Consume(ELifeItem Item)
{
	const FLifeGoods& Good = FLifeData::Get().Good(Item);
	if (Item == ELifeItem::Oil)
	{
		Track(TEXT("ignat"));
		return Toast(TEXT("Trade oil for bread at the village table"));
	}
	if (Item == ELifeItem::Kit)
	{
		AActor* Ride = State()->PlayerVehicle.Get();
		if (!Ride)
			for (AActor* Other : { Car.Get(), State()->StoryVehicle.Get() })
				if (Other && Metres(Other->GetActorLocation()) < 4.5) Ride = Other;
		IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(Ride);
		if (!Wheel || FMath::Abs(Wheel->VehicleStatus().SpeedKmh) > 4 || Wheel->VehicleStatus().Condition >= 100) return Error(TEXT("Stand by a damaged, stationary car"));
		if (!Pocket.Post(FString(), 0, FLifeBasket::Of({ { ELifeItem::Kit, -1 } }))) return;
		Close();
		Wheel->Repair(1);
		UAusterityEvents::Send(this, TEXT("action"), TEXT("repair"), 1, Ride->GetActorLocation(), Ride);
		return Toast(TEXT("Trusă   /   The car is as good as it ever was"));
	}
	const bool bBoost = Item == ELifeItem::Coffee || Item == ELifeItem::Fizz;
	const IAusterityPerson* Body = Cast<IAusterityPerson>(StoryWorld::Player(this));
	const double Health = Body ? Body->Health() : 100;
	if (Health >= 100 && !bBoost) return Error(TEXT("You are at full health"));
	if (!Pocket.Eat(Item)) return;
	Close();
	const double Recovered = FMath::Min(100 - Health, double(Good.Hp * (Item == ELifeItem::Tinned && Pocket.Book().Pot ? 2 : 1)));
	Heal(Recovered);
	if (bBoost) Warm(45);
	Cue(TEXT("bite"));
	Toast(Good.Name + (Recovered > 0 ? FString::Printf(TEXT("   /   +%d health"), FMath::RoundToInt32(Recovered)) : FString()) + (bBoost ? TEXT("   ·   45 s sprint boost") : TEXT("")));
}

/** At Unirea the first choice is a free fitting and the second goes to the till. */
void UAusterityLife::Wear(int32 Index)
{
	const TArray<FLifeOutfit>& Rack = FLifeData::Get().Rack;
	const bool bShop = CurrentPage == TEXT("clothes");
	if (!Rack.IsValidIndex(Index) || (!bShop && CurrentPage != TEXT("wardrobe"))) return;
	const int32 Fee = Pocket.Owns(Index) ? 0 : Rack[Index].Price;
	if (bShop && Fitting != Index)
	{
		Fitting = Index;
		Message.Empty();
		Send(TEXT("player.outfit"), Rack[Index].Id, 0);
		Cue(TEXT("key"));
		return Present();
	}
	if (!Paid(Fee)) return;
	if (!Pocket.Wear(Index, bShop)) return Error(TEXT("Visit the Confecții counter at Unirea"));
	Close();
	Send(TEXT("player.outfit"), Rack[Index].Id, 1);
	if (Pocket.Book().Outfits == (1 << Rack.Num()) - 1) Send(TEXT("feat"), TEXT("wardrobe"));
	Cue(Fee ? TEXT("till") : TEXT("key"));
	Toast(Rack[Index].Name + (Fee ? FString::Printf(TEXT("   /   −%d lei   ·   I   Wardrobe"), Fee) : FString(TEXT("   /   Equipped"))));
}

void UAusterityLife::BuyHousehold(bool bRadio)
{
	const int32 Fee = FLifeData::Get().Price(bRadio ? TEXT("radio") : TEXT("pot"));
	if (!Paid(Fee) || !Pocket.Household(bRadio)) return;
	Receipt(FString::Printf(TEXT("%s   ·   −%d lei"), bRadio ? TEXT("Radio Plan   /   H   On or off") : TEXT("Menaj   /   Peas restore 30 health"), Fee));
	if (bRadio) ToggleRadio();
}

void UAusterityLife::ToggleRadio()
{
	if (!Pocket.Book().Radio) return;
	bPortable = !bPortable;
	if (bPortable && Channel) Channel = 0;
	Cue(TEXT("tune"));
	Send(TEXT("radio"), TEXT("portable"), bPortable);
	Toast(bPortable ? TEXT("Radio Plan   /   Shift H   Next song") : TEXT("Radio oprit"));
}

void UAusterityLife::EquipSpanner()
{
	const bool bOwned = Pocket.HasSpanner();
	const int32 Fee = FLifeData::Get().Price(TEXT("spanner"));
	if (StoryWorld::IsDriving(this)) return Error(TEXT("Step out to equip it. Faster repairs already apply."));
	if (!bOwned)
	{
		if (CurrentPage != TEXT("parts") || !Paid(Fee)) return;
		if (!Pocket.BuySpanner()) return Error(TEXT("Check your balance and try again"));
		Cue(TEXT("till"));
	}
	Close();
	Send(TEXT("player.equip"), TEXT("spanner"), 1);
	Toast(TEXT("Cheie franceză") + (bOwned ? FString() : FString::Printf(TEXT("   /   −%d lei"), Fee)) + TEXT("   ·   V   Sweep   /   T   Faster repairs"), 3.3f);
}

void UAusterityLife::EquipSignal()
{
	const FLifeData& Data = FLifeData::Get();
	const FLifeBook& Book = Pocket.Book();
	if (StoryWorld::IsDriving(this)) return Error(TEXT("Step out to equip it."));
	if (CurrentPage == TEXT("parts"))
	{
		if (Book.Flares > Data.Price(TEXT("flareCapacity")) - 3) return Error(TEXT("Make room on the belt for three flares."));
		if (!Paid(Data.Price(Book.Signal ? TEXT("flares") : TEXT("signalKit")))) return;
		if (!Pocket.BuySignal()) return Error(TEXT("Check your wallet and try again"));
		Cue(TEXT("till"));
	}
	else if (!Book.Signal) return;
	Close();
	Send(TEXT("player.equip"), TEXT("signal"), Pocket.Book().Flares);
	Toast(TEXT("Pistol de semnalizare   /   Dazzles patrols in sight"), 3.2f);
}

void UAusterityLife::Bank(int32 Amount)
{
	if (!Pocket.SaveAtCec(Amount)) return Error(Amount > 0 ? TEXT("Not enough cash") : TEXT("Not enough on deposit"));
	Cue(TEXT("stamp"));
	Show(TEXT("bank"));
	Message = FString::Printf(TEXT("%s %d lei"), Amount > 0 ? TEXT("Deposited") : TEXT("Withdrew"), FMath::Abs(Amount));
	bGoodNews = true;
	Present();
}

/** Delivered to the kerb, as the original's nearest clear road. */
AActor* UAusterityLife::Deliver(int32 Style, const FString& Trim)
{
	TArray<FStoryPose> Kerbs;
	for (const FLifeRoute& Route : FLifeData::Get().Routes) Kerbs.Add(Route.Car);
	Kerbs.Add(Station(TEXT("father")));
	Kerbs.Add(FStoryPlaces::Get().Read(TEXT("story"), TEXT("dacia")));
	Kerbs.Sort([this](const FStoryPose& A, const FStoryPose& B) { return Metres(A.At) < Metres(B.At); });
	const FStoryPose Kerb = Kerbs[0];
	if (Metres(Kerb.At) > 120 || StoryWorld::IsDriving(this)) return nullptr;
	// An old hire on the same spot goes back to the depot.
	if (AActor* Old = Hired.Get(); Old && FVector::Dist2D(Old->GetActorLocation(), Kerb.At) < 700) Old->Destroy();
	FTransform At = Kerb.Transform();
	const FCollisionObjectQueryParams Moving(ECC_TO_BITFIELD(ECC_Vehicle) | ECC_TO_BITFIELD(ECC_PhysicsBody) | ECC_TO_BITFIELD(ECC_WorldDynamic) | ECC_TO_BITFIELD(ECC_WorldStatic));
	const FVector Along = At.GetRotation().GetForwardVector();
	bool bClear = false;
	for (const double Step : { 0.0, 700.0, -700.0, 1400.0, -1400.0, 2100.0 })
	{
		At.SetTranslation(Kerb.At + Along * Step);
		if (GetWorld()->OverlapAnyTestByObjectType(At.GetLocation() + FVector(0, 0, 110), At.GetRotation(), Moving, FCollisionShape::MakeBox(FVector(230, 95, 60)))) continue;
		bClear = true;
		break;
	}
	if (!bClear) return nullptr;
	AActor* Vehicle = StoryWorld::SpawnCar(this, Style, At, true, Trim);
	Hired = Vehicle;
	if (Vehicle) TrackPlace(TEXT("car"), Vehicle->GetActorLocation());
	return Vehicle;
}

/** The pick-up bay is the tail of the petrol queue. */
bool UAusterityLife::BringToPeco(int32 Style, const FString& Trim, int32 Fee)
{
	if (StoryWorld::IsDriving(this) || Metres(Station(TEXT("peco")).At) > 3.81 || !Sunday.IsLaneClear()) return false;
	if (Fee && !Pocket.Post(TEXT("PECO · mașină de drum"), -Fee)) return false;
	AActor* Vehicle = StoryWorld::SpawnCar(this, Style, FLifeSunday::Lane(-18).Transform(), true, Trim);
	if (!Vehicle) return false;
	Hired = Vehicle;
	Close();
	TrackPlace(TEXT("car"), Vehicle->GetActorLocation());
	return true;
}

void UAusterityLife::Rent(int32 Style, int32 Fee)
{
	if (!Paid(Fee)) return;
	AActor* Vehicle = Deliver(Style, FString());
	if (!Vehicle) return Error(TEXT("The street is full. Try again when clear."));
	FString Name = TEXT("Închirieri auto");
	for (const TSharedPtr<FJsonObject>& Rental : Children(*FLifeData::Get().Root, TEXT("rentals")))
		if (int32(Number(*Rental, TEXT("style"))) == Style) Name = String(*Rental, TEXT("name"));
	Pocket.Post(TEXT("O.N.T. · ") + Name, -Fee);
	Receipt(Name + TEXT(" delivered   /   ") + (Fee ? FString::Printf(TEXT("−%d lei"), Fee) : FString(TEXT("CEC"))));
}

bool UAusterityLife::CollectDacia()
{
	if (!Deliver(8, TEXT("prize"))) return false;
	if (Pocket.Book().Passbook == 3) Pocket.StampPassbook(4);
	Send(TEXT("feat"), TEXT("libret"));
	return true;
}

int32 UAusterityLife::NextPaper() const
{
	for (const int32 I : { 2, 0, 3, 1 })
		if (!(Pocket.Book().Papers >> I & 1)) return I;
	return -1;
}

void UAusterityLife::OpenPaper(int32 Index, bool bKiosk)
{
	Edition = Index;
	bAtKiosk = bKiosk;
	Show(TEXT("article"));
}

void UAusterityLife::DatePaper(int32 Index, int32 Year)
{
	const TArray<TSharedPtr<FJsonObject>> Editions = Children(*FLifeData::Get().Root, TEXT("editions"));
	if (!Editions.IsValidIndex(Index)) return;
	if (int32(Number(*Editions[Index], TEXT("year"))) != Year) return Error(String(*Editions[Index], TEXT("clue")));
	if (!Pocket.ReadPaper(Index)) return;
	if (Pocket.Book().Papers == 15) Send(TEXT("feat"), TEXT("press"));
	OpenPaper(Index, true);
	Message = TEXT("Filed   /   +6 lei");
	bGoodNews = true;
	Present();
}

void UAusterityLife::OpenCard(int32 Sight, bool bVisit)
{
	Edition = Sight;
	if (bVisit)
	{
		if (Pocket.Visit(Sight)) Cue(TEXT("stamp"));
		if (Pocket.Book().Visits == 255) Send(TEXT("feat"), TEXT("album"));
		if (PinAt && Metres(*PinAt) < 30) Untrack();
	}
	Show(TEXT("postcard"));
}

void UAusterityLife::DeliverBasket()
{
	if (!Pocket.Deliver()) return Error(TEXT("Bring bread, milk and an orange from the two queues."));
	Receipt(TEXT("Coș pentru vecini   /   +42 lei"));
	Untrack();
	Say(TEXT("Tanti Mioara|Mulțumesc, maică! Stai să-ți dau și banii de drum."));
	Send(TEXT("feat"), TEXT("basket"));
}

// ---- Shift, circus and stage ----

void UAusterityLife::ClockIn(FName LineName)
{
	const FStoryPose Bench = Station(LineName);
	if (Metres(Bench.At) > 6 || State()->Stars() || StoryWorld::IsDriving(this)) return;
	if (LineName == TEXT("circus") && !Paid(2)) return;
	Close();
	Untrack();
	Approach = FApproach{ LineName, 3.4f };
	Lock(true);
	if (IAusterityPerson* Body = Cast<IAusterityPerson>(StoryWorld::Player(this))) Body->WalkTo(Bench.At, false);
	else Approach->Left = 0;
}

void UAusterityLife::StartWork(FName LineName)
{
	if (LineName == TEXT("circus"))
	{
		if (!Pocket.Post(TEXT("Bilet la circ"), -2)) return Lock(false);
		Audience = 0;
		Cue(TEXT("paper"));
		return Send(TEXT("life.circus"), NAME_None, 1);
	}
	if (LineName == TEXT("concert")) return PlayGame(LineName, MakeUnique<FLifeRhythm>(false));
	Cue(TEXT("whistle"));
	Shift = MakeUnique<FLifeShift>(LineName == TEXT("press"), Pocket.Book().Shifts);
	PaperRevision = 0;
	State()->PanelDial = Shift->bPress ? Shift->Pointer() : 1;
	Lock(true);
	State()->OpenPanel(TEXT("shift"), StoryJson::Text(Model()), FAusterityPanelResult());
}

void UAusterityLife::ClockOut()
{
	const TUniquePtr<FLifeShift> Work = MoveTemp(Shift);
	const FLifeShift::FWage Wage = Work->Wage();
	Slip = FWage{ Wage, Work->IsPerfect(), Work->bPress };
	Lock(false);
	State()->ClosePanel(StoryJson::Text(StoryJson::Make({ { TEXT("result"), TEXT("done") }, { TEXT("lei"), Wage.Net() } })));
	const bool bPaid = Pocket.Work(Work->bPress ? TEXT("Presa mecanică") : TEXT("Control tehnic"), Wage.Net(), Work->IsPerfect(), Work->Sequence);
	Cue(bPaid ? TEXT("shift") : TEXT("fail"));
	if (bPaid && Work->IsPerfect()) Send(TEXT("feat"), TEXT("norm"));
	Show(TEXT("slip"));
}

void UAusterityLife::PlayGame(FName For, TUniquePtr<FLifeGame> Next)
{
	if (State()->HasPanel()) Close();
	Game = MoveTemp(Next);
	GameFor = For;
	PaperRevision = 0;
	State()->PanelDial = Game->Dial();
	Lock(true);
	State()->OpenPanel(Game->Panel(), StoryJson::Text(Model()), FAusterityPanelResult());
}

void UAusterityLife::FinishGame()
{
	const TUniquePtr<FLifeGame> Done = MoveTemp(Game);
	const FName For = GameFor;
	GameFor = NAME_None;
	Lock(false);
	const FLifeRhythm* Song = For == TEXT("concert") || For == TEXT("dance") ? static_cast<const FLifeRhythm*>(Done.Get()) : nullptr;
	State()->ClosePanel(StoryJson::Text(StoryJson::Make({ { TEXT("result"), TEXT("done") }, { TEXT("score"), Song ? Song->Score() : 100 } })));
	if (For == TEXT("concert"))
	{
		Review = FReview{ Song->Rating(), Song->Good + Song->Perfect, Song->Notes.Num(), Song->Perfect, Song->Best, Song->Slips, Song->Score(), Song->Prize() };
		const int32 Score = Song->Score();
		const bool bPosted = Pocket.Post(Review->Prize ? TEXT("Premiu · Hora tramvaielor") : TEXT(""), Review->Prize, {}, [Score](FLifeBook& Next) {
			Next.Performances++;
			Next.BestConcert = FMath::Max(Next.BestConcert, Score);
		});
		if (Review->Prize) Send(TEXT("feat"), TEXT("concert"));
		Show(TEXT("review"));
		if (!bPosted) Error(TEXT("No room for the prize in your wallet."));
		else if (Review->Prize) Cue(TEXT("applause"));
	}
	else
		for (const auto& Tell : OnGame) Tell(For, *Done);
}

bool UAusterityLife::Play(FName For, TUniquePtr<FLifeGame> Next)
{
	if (Running == EMode::Off || State()->HasPanel()) return false;
	PlayGame(For, MoveTemp(Next));
	return true;
}

// ---- Satul Nou ----

void UAusterityLife::Feed()
{
	if (!Pocket.Post(FString(), 0, FLifeBasket::Of({ { ELifeItem::Bread, -1 } })))
		return Error(Pocket.Book().Visits & 128 ? TEXT("Bring a loaf from Alimentara") : TEXT("Ask Veta for a loaf at the gate"));
	Close();
	bFed = true;
	Cue(TEXT("bite"));
	Say(TEXT("Nea Petre|Îți mai dăm o bucată, să nu zici că te-am uitat."));
	if (!Pocket.Book().Ignat) Track(TEXT("table"));
}

void UAusterityLife::SitDown()
{
	if (CurrentPage != TEXT("table") || !bFed || Pocket.Book().Ignat) return;
	Close();
	Untrack();
	Heal(100);
	bSeated = true;
	Cue(TEXT("applause"));
	Toast(TEXT("Masa din curte   /   Full health   ·   B for the bus home"), 6);
	Say(TEXT("Tanti Veta|Lasă-l să mai crească. Azi mâncăm fasole."));
	Send(TEXT("feat"), TEXT("spared"));
	if (Running == EMode::Outing) SaveOuting();
}

void UAusterityLife::Trade()
{
	if (!Pocket.Post(TEXT("Schimb · sat"), 0, FLifeBasket::Of({ { ELifeItem::Oil, -1 }, { ELifeItem::Bread, 2 } }))) return Error(TEXT("Bring oil from the milk queue or make room in your bag"));
	Receipt(TEXT("Two loaves   /   I   Open bag"));
}

void UAusterityLife::Celebrate()
{
	if (Pocket.Book().Ignat || CurrentPage != TEXT("confirm")) return;
	if (!Pocket.CanPost(0, FLifeBasket::Of({ { ELifeItem::Pork, 2 } }))) return Error(TEXT("Make room in your bag"));
	Close();
	Untrack();
	StoryWorld::Fade(this, 4.15f);
	Pocket.Feast();
	Cue(TEXT("ignat"));
	const FStoryPose Table = Station(TEXT("table"));
	StoryWorld::PutOnFoot(this, StoryWorld::Footing(this, Table.At - Table.Transform().GetRotation().GetForwardVector() * 260), Table.Yaw);
	Say(TEXT("Tanti Veta|Hai la masă! Am pus o farfurie și pentru tine."));
	Track(TEXT("table"));
}

void UAusterityLife::TakePlate(int32 Guest)
{
	if (Pocket.Book().Portions >> Guest & 1) return;
	Close();
	Plate = Guest;
	const TArray<TSharedPtr<FJsonObject>> Guests = Children(*FLifeData::Get().Root, TEXT("neighbours"));
	Track(FName(String(*Guests[Guest], TEXT("id"))));
}

void UAusterityLife::Serve()
{
	const TArray<TSharedPtr<FJsonObject>> Guests = Children(*FLifeData::Get().Root, TEXT("neighbours"));
	if (!Guests.IsValidIndex(Plate) || !Pocket.Serve(Plate)) return;
	Say(*(String(*Guests[Plate], TEXT("name")) + TEXT("|") + String(*Guests[Plate], TEXT("response"))));
	if (Pocket.Book().Portions == 7)
	{
		Plate = -1;
		Untrack();
		Cue(TEXT("applause"));
		Toast(TEXT("Poftă bună   /   One extra portion for the road"), 5);
		Heal(100);
		Send(TEXT("feat"), TEXT("pomana"));
		return;
	}
	Plate = 0;
	while (Pocket.Book().Portions >> Plate & 1) Plate++;
	Cue(TEXT("bite"));
	Track(FName(String(*Guests[Plate], TEXT("id"))));
}

void UAusterityLife::Draw()
{
	DrinkWait = 3.12f;
	Cue(TEXT("well"));
	Warm(16);
	Toast(TEXT("Apă rece   /   16 s sprint boost"));
	Say(TEXT("Lenuța|Vezi să nu verși pe jos. Se face polei până diseară."));
}

// ---- Bottles ----

void UAusterityLife::CollectBottles(int32 Site)
{
	const FVector At = FLifeData::Get().BottlePlaces[Site].At;
	if (!Pocket.CollectGlass(Site)) return Toast(TEXT("Already collected   /   I   Bag"));
	UAusterityEvents::Send(this, TEXT("action"), TEXT("bottles"), 1, At);
	if (PinId == FName(TEXT("bottles"), Site + 1) || (!PinAt && !Holding())) Track(TEXT("returns"));
	Toast(FString::Printf(TEXT("Sticle și borcane   /   %d in bag   ·   Return at Alimentara"), Pocket.Book().Empties));
}

void UAusterityLife::Redeem(bool bBread)
{
	const int32 N = Pocket.Book().Empties;
	if (N < (bBread ? 6 : 2)) return Error(bBread ? TEXT("Nina needs six empties for a loaf.") : TEXT("Bring a pair of empty bottles or jars."));
	if (!Pocket.ReturnGlass(bBread)) return Error(TEXT("Check your bag and try again."));
	Close();
	UAusterityEvents::Send(this, TEXT("action"), TEXT("returns"), 1, Station(TEXT("returns")).At);
	Toast(FString::Printf(TEXT("%s   ·   %d left in bag"), bBread ? TEXT("Pîine   /   1 loaf for 6 empties") : *FString::Printf(TEXT("Ambalaje   /   +%d lei"), N / 2), Pocket.Book().Empties));
	if (PinId == TEXT("returns")) Untrack();
}
