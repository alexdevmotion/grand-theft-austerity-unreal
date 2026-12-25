#include "AusterityBook.h"

#include "AusterityAxes.h"
#include "AusterityData.h"
#include "AusterityEvents.h"
#include "AusterityLife.h"
#include "AusterityNight.h"
#include "AusterityPlan.h"
#include "AusterityStory.h"
#include "Engine/World.h"
#include "LifeData.h"
#include "StoryWorld.h"

using StoryJson::Child;
using StoryJson::Children;
using StoryJson::Number;
using StoryJson::String;

namespace BookPages
{
	constexpr int32 CarsPerSheet = 7;
	/** Cars the registry leaves in the street before it takes the oldest back. */
	constexpr int32 Lent = 3;

	struct FRumour
	{
		const TCHAR* Id;
		const TCHAR* Title;
		const TCHAR* Hint;
		const TCHAR* Found;
		double X, Z;
	};
	const FRumour Rumours[] = {
		{ TEXT("portocale"), TEXT("Aprovizionare"), TEXT("Three short honks outside APROZAR. The queue remembers."), TEXT("Fresh oranges. First delivery since 1986."), 0, 0 },
		{ TEXT("viteza"), TEXT("Anul vitezei"), TEXT("A long boulevard. A speedometer stuck at 198.9."), TEXT("Y toggles the VHS camera."), 3.5, 132 },
		{ TEXT("protocol"), TEXT("Coloana oficială"), TEXT("Volga or 500 E. Two honks in front of the Palace."), TEXT("The red carpet belongs to the people."), 0, -395 },
	};
	const TCHAR* const Papers[] = { TEXT("Take a ticket at Ghișeul Unic."), TEXT("Take the ticket to APROZAR."), TEXT("Bring the invoice back to Ghișeul Unic."), TEXT("Approved. You exist.") };

	FVector Place(const FJsonObject& Json) { return AusterityAxes::FromRefGround(Number(Json, TEXT("x")), Number(Json, TEXT("z"))); }
}

UAusterityBook* UAusterityBook::Get(const UObject* Context)
{
	const UWorld* World = Context ? Context->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UAusterityBook>() : nullptr;
}

UAusterityPlan* UAusterityBook::Plan() const { return UAusterityPlan::Get(this); }
UAusterityNight* UAusterityBook::Night() const { return UAusterityNight::Get(this); }
UAusterityLife* UAusterityBook::Life() const { return UAusterityLife::Get(this); }

void UAusterityBook::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	UAusterityEvents* Events = UAusterityEvents::Get(this);
	if (!World.IsGameWorld() || !Events || !State()) return;
	Events->On(TEXT("plan.open")).AddUObject(this, &UAusterityBook::OnOpen);
	State()->OnPanelAction.AddUObject(this, &UAusterityBook::OnPanelAction);
}

void UAusterityBook::Deinitialize()
{
	if (UAusterityEvents* Events = UAusterityEvents::Get(this)) Events->On(TEXT("plan.open")).RemoveAll(this);
	if (UAusterityState* Shared = State()) Shared->OnPanelAction.RemoveAll(this);
	Super::Deinitialize();
}

void UAusterityBook::OnOpen(const FAusterityEvent& Event) { Open(Event.Id.IsNone() ? FName(TEXT("plan")) : Event.Id); }

void UAusterityBook::Open(FName Page)
{
	static const TSet<FName> Known = { TEXT("plan"), TEXT("night"), TEXT("tapes"), TEXT("city"), TEXT("protocol") };
	if (!Known.Contains(Page) || UAusterityStory::Get(this)->IsArriving()) return;
	if (!Current.IsNone()) return Turn(Page);
	if (State()->HasPanel()) return;
	Current = Page;
	Subject = NAME_None;
	Sheet = Revision = 0;
	Message.Empty();
	Write();
	State()->bPlayerLocked = true;
	StoryWorld::Cue(this, TEXT("paper"));
	State()->OpenPanel(TEXT("form"), StoryJson::Text(Model()), FAusterityPanelResult());
}

void UAusterityBook::Close()
{
	if (Current.IsNone()) return;
	Current = NAME_None;
	State()->bPlayerLocked = false;
	State()->ClosePanel(TEXT("{\"result\":\"cancel\"}"));
}

void UAusterityBook::Turn(FName Next)
{
	Current = Next;
	Subject = NAME_None;
	Sheet = 0;
	Message.Empty();
	StoryWorld::Cue(this, TEXT("paper"));
	Present();
}

void UAusterityBook::Present()
{
	Revision++;
	Write();
	State()->UpdatePanel(StoryJson::Text(Model()));
}

void UAusterityBook::Reply(const FString& Words, bool bGood)
{
	Message = Words;
	bGoodNews = bGood;
	StoryWorld::Cue(this, bGood ? TEXT("tick") : TEXT("fail"));
	Present();
}

void UAusterityBook::OnPanelAction(FName Panel, const FString& ActionJson)
{
	if (Current.IsNone() || Panel != TEXT("form")) return;
	const TSharedPtr<FJsonObject> Action = StoryJson::Parse(ActionJson);
	if (!Action) return;
	const FString Act = String(*Action, TEXT("act"));
	if (Act == TEXT("cancel")) return Close();
	const int32 Row = FCString::Atoi(*String(*Action, TEXT("id"), TEXT("-1")));
	if (Act != TEXT("choose") || !Rows.IsValidIndex(Row) || !Rows[Row].bEnabled) return;
	// Do writes the next page over this row.
	const TFunction<void()> Do = Rows[Row].Do;
	Do();
}

bool UAusterityBook::IsBusy() const { return Plan()->IsBusy() || Plan()->IsRestricted() || Life()->Sunday.Phase() != FLifeSunday::EPhase::None; }
FString UAusterityBook::Away(const FVector& To) const { return FString::Printf(TEXT("%d m"), FMath::RoundToInt32(FVector::Dist2D(StoryWorld::Where(this), To) / 100)); }

/** A second choice takes the pin out again. */
void UAusterityBook::Pin(FName Id, bool bNight)
{
	const bool bOut = Id == (bNight ? Night()->Tracked() : Plan()->Tracked());
	if (bNight) Night()->Track(bOut ? FName() : Id);
	else Plan()->Track(bOut ? FName() : Id);
	Reply(bOut ? TEXT("GPS off") : TEXT("GPS on   /   Esc to go"), true);
}

// ---- The pages ----

void UAusterityBook::Write()
{
	Rows.Reset();
	Slips.Reset();
	Text.Empty();
	English.Empty();
	if (Current == TEXT("night")) WriteNight();
	else if (Current == TEXT("tapes")) WriteTapes();
	else if (Current == TEXT("city")) WriteCity();
	else if (Current == TEXT("protocol")) WriteProtocol();
	else WritePlan();
	if (Current != TEXT("plan")) Rows.Add({ TEXT("Planul cincinal"), TEXT("Back to the first page"), TEXT(""), [this] { Turn(TEXT("plan")); } });
}

void UAusterityBook::WritePlan()
{
	const FPlanArchive& Archive = Plan()->Archive;
	const bool bBusy = IsBusy();
	Title = TEXT("Planul cincinal");
	Text = Archive.IsComplete() ? TEXT("The Party’s keys are yours. Open Protocol to order a car on the street.")
								: TEXT("The Party buried its perks in the five-year plan. Pick a job to set GPS. Bring back all five pages for the Ministry fleet.");
	Slips.Emplace(TEXT("Stolen annexes"), FString::Printf(TEXT("%d / 5"), Archive.Annexes()));
	const FName Running = Plan()->Ride() ? Plan()->Ride()->Job : NAME_None;
	for (const TSharedPtr<FJsonObject>& Job : Children(*FLifeData::Get().Root, TEXT("jobs")))
	{
		const FName Id(String(*Job, TEXT("id")));
		const bool bCar = StoryJson::Flag(*Job, TEXT("car")), bPinned = Plan()->Tracked() == Id;
		const TSharedPtr<FJsonObject> Goal = Child(*Job, TEXT("goal"));
		const double Best = Archive.Record(Id);
		FString Badge = Best > 0 ? FPlanArchive::Stamp(Id, Best) : Away(BookPages::Place(Goal ? *Goal : *Job));
		if (Id == TEXT("rally") && Archive.HasMedal()) Badge = TEXT("★ ") + Badge;
		else if (Archive.Has(Id)) Badge = TEXT("✓ ") + Badge;
		const FString How = Running == Id ? TEXT("In progress") : bPinned ? TEXT("GPS on") : bCar ? TEXT("Drive") : TEXT("On foot");
		Rows.Add({ String(*Job, TEXT("name")), How + TEXT("   /   ") + String(*Job, bPinned || Archive.Has(Id) ? TEXT("brief") : TEXT("start")), Badge, [this, Id] { Pin(Id, false); }, !bBusy, bPinned });
	}
	if (Running != NAME_None) Rows.Add({ TEXT("Renunță"), TEXT("Give up this run"), TEXT("X"), [this] { Plan()->Cancel(TEXT("Run cancelled")); Present(); } });
	const auto Count = [](int32 Have, int32 Of) { return FString::Printf(TEXT("%d / %d"), Have, Of); };
	int32 Nights = 0;
	for (const TCHAR* Each : { TEXT("fight"), TEXT("heist"), TEXT("gallery"), TEXT("circuit") }) Nights += Night()->Record(Each) > 0;
	Rows.Add({ TEXT("După program"), TEXT("Four night events around the ring road"), Count(Nights, 4), [this] { Turn(TEXT("night")); } });
	Rows.Add({ TEXT("Casete pierdute"), TEXT("Eight tapes and Cinema Popular"), Count(Archive.Tapes(), 8), [this] { Turn(TEXT("tapes")); } });
	Rows.Add({ TEXT("Prin oraș"), TEXT("Dosar cu șină, the midnight circuit and street rumours"), TEXT(""), [this] { Turn(TEXT("city")); } });
	Rows.Add({ TEXT("Garajul de protocol"), Archive.IsComplete() ? TEXT("Order a Ministry car to the kerb") : TEXT("Recover all five annexes for the Ministry fleet"),
		Archive.IsComplete() ? Count(Fleet.Num(), Fleet.Num()) : Count(Archive.Annexes(), 5), [this] { Turn(TEXT("protocol")); }, Archive.IsComplete() });
	if (Archive.IsComplete() && Fleet.IsEmpty()) Rows.Last().Badge = TEXT("★");
}

void UAusterityBook::WriteNight()
{
	const bool bBusy = IsBusy() || Night()->IsActive();
	Title = TEXT("După program");
	Text = TEXT("Choose an event to set GPS. Bring a car to the airport. Start the others on foot.");
	for (const TSharedPtr<FJsonObject>& Venue : Children(*FLifeData::Get().Root, TEXT("venues")))
	{
		const FName Id(String(*Venue, TEXT("id")));
		const bool bPinned = Night()->Tracked() == Id;
		const double Best = Night()->Record(Id);
		const FString How = Night()->Active() == Id ? TEXT("In progress") : bPinned ? TEXT("GPS on") : String(*Venue, TEXT("sport"));
		Rows.Add({ String(*Venue, TEXT("title")), String(*Venue, TEXT("site")) + TEXT("   /   ") + How + (bPinned ? TEXT("   /   ") + String(*Venue, TEXT("sub")) : FString()),
			Best > 0 ? TEXT("★ ") + UAusterityNight::ClockText(Best) : Away(BookPages::Place(*Venue)), [this, Id] { Pin(Id, true); }, !bBusy, bPinned });
	}
	if (Night()->IsActive()) Rows.Add({ TEXT("Renunță"), TEXT("Leave the event"), TEXT("X"), [this] { Night()->Cancel(); Present(); } });
}

void UAusterityBook::WriteTapes()
{
	const FPlanArchive& Archive = Plan()->Archive;
	const bool bBusy = IsBusy() || Night()->IsActive();
	Title = TEXT("Casete pierdute");
	Text = Archive.HasRadio() ? TEXT("Radio 89,9 is on the dial. R in cars, U on foot.") : TEXT("Find eight VHS tapes to tune in to Radio 89,9. Look for an open wooden crate.");
	for (const TSharedPtr<FJsonObject>& Tape : Children(*FLifeData::Get().Root, TEXT("tapes")))
	{
		const FName Id(String(*Tape, TEXT("id")));
		const bool bFound = Archive.Has(Id), bPinned = Plan()->Tracked() == Id;
		const int32 At = Number(*Tape, TEXT("n"));
		if (Subject == Id && bFound)
		{
			Text = String(*Tape, TEXT("transcript"));
			English = String(*Tape, TEXT("english"));
		}
		const TSharedPtr<FJsonObject> Near = Child(*Tape, TEXT("near"));
		Rows.Add({ bFound ? String(*Tape, TEXT("label")) : FString::Printf(TEXT("Caseta %02d"), At), bFound ? String(*Tape, TEXT("voice")) : (bPinned ? TEXT("GPS search area   /   ") : TEXT("")) + String(*Tape, TEXT("clue")),
			bFound ? FString(TEXT("✓")) : Away(BookPages::Place(Near ? *Near : *Tape)), [this, Id, bFound] {
				Subject = Id;
				if (!bFound) return Pin(Id, false);
				Message.Empty();
				Present();
			},
			bFound || !bBusy, bPinned || (bFound && Subject == Id) });
	}
	if (Archive.Tapes()) Rows.Add({ TEXT("Cinema Popular"), TEXT("Show a tape on the wall of the Palace"), Plan()->Tracked() == TEXT("cinema") ? TEXT("GPS") : TEXT(""), [this] { Pin(TEXT("cinema"), false); }, !bBusy, Plan()->Tracked() == TEXT("cinema") });
}

void UAusterityBook::WriteCity()
{
	const FPlanArchive& Archive = Plan()->Archive;
	const bool bBusy = IsBusy() || Night()->IsActive();
	Title = TEXT("Prin oraș");
	Text = TEXT("Papers to stamp, a race against the clock and what people say in the queue.");
	const int32 File = FMath::Clamp(Plan()->File, 0, 3);
	Rows.Add({ TEXT("Dosar cu șină"), BookPages::Papers[File], FString::Printf(TEXT("%d / 3"), File), [this] { Pin(TEXT("file"), false); }, !bBusy && File < 3, Plan()->Tracked() == TEXT("file") });
	Rows.Add({ TEXT("Midnight circuit"), TEXT("Cross six gates. Drive to the flag to start."), Plan()->Circuit > 0 ? FString::Printf(TEXT("★ %.2f s"), Plan()->Circuit) : FString(), [this] { Pin(TEXT("circuit"), false); }, !bBusy,
		Plan()->Tracked() == TEXT("circuit") });
	const TArray<TSharedPtr<FJsonObject>> Windows = Children(*FLifeData::Get().Root, TEXT("windows"));
	for (const BookPages::FRumour& Each : BookPages::Rumours)
	{
		const FName Id(Each.Id);
		const bool bFound = Archive.Has(Id);
		const FVector At = Id == TEXT("portocale") && Windows.IsValidIndex(1) ? BookPages::Place(*Windows[1]) : AusterityAxes::FromRefGround(Each.X, Each.Z);
		Rows.Add({ Each.Title, bFound ? Each.Found : Each.Hint, bFound ? FString(TEXT("★")) : Away(At), [this, Id, At] {
				Plan()->Track(NAME_None);
				Night()->Track(NAME_None);
				Life()->TrackPlace(Id, At);
				Reply(TEXT("GPS on   /   Esc to go"), true);
			},
			!bBusy });
	}
}

void UAusterityBook::WriteProtocol()
{
	if (Fleet.IsEmpty())
	{
		struct FEntry
		{
			int32 Slot;
			FCar Car;
		};
		TArray<FEntry> Known;
		if (const TSharedPtr<FJsonObject> Root = AusterityData::Load(TEXT("vehicles/fleet.json")))
			for (const TSharedPtr<FJsonObject>& Json : Children(*Root, TEXT("vehicles")))
				if (const TSharedPtr<FJsonObject> Garage = Child(*Json, TEXT("garage")); Garage && Garage->HasField(TEXT("slot")))
					Known.Add({ int32(Number(*Garage, TEXT("slot"))), { int32(Number(*Json, TEXT("style"))), String(*Json, TEXT("garage_name"), *String(*Json, TEXT("name"))) } });
		Known.Sort([](const FEntry& A, const FEntry& B) { return A.Slot < B.Slot; });
		for (const FEntry& Each : Known) Fleet.Add(Each.Car);
	}
	Title = TEXT("Garajul de protocol");
	const FString Why = CannotOrder();
	Text = Why.IsEmpty() ? TEXT("Pick a car for kerbside delivery.") : TEXT("Order on foot after the opening escape, outside a chase or timed run.");
	const int32 Sheets = FMath::DivideAndRoundUp(Fleet.Num(), BookPages::CarsPerSheet);
	Slips.Emplace(TEXT("Cars"), FString::FromInt(Fleet.Num()));
	for (int32 I = Sheet * BookPages::CarsPerSheet; I < FMath::Min((Sheet + 1) * BookPages::CarsPerSheet, Fleet.Num()); I++)
	{
		const FCar Car = Fleet[I];
		Rows.Add({ Car.Name, TEXT("Kerbside delivery"), FString::Printf(TEXT("%02d"), I + 1), [this, Car] {
				if (const FString No = CannotOrder(); !No.IsEmpty()) return Reply(No, false);
				if (!Order(Car.Style)) return Reply(TEXT("No parking space. Find an open street."), false);
				Reply(Car.Name + TEXT(" is waiting by the kerb."), true);
			},
			Why.IsEmpty() });
	}
	if (Sheets > 1) Rows.Add({ TEXT("Pagina următoare"), TEXT("Next page"), FString::Printf(TEXT("%d / %d"), Sheet + 1, Sheets), [this, Sheets] {
			Sheet = (Sheet + 1) % Sheets;
			Message.Empty();
			StoryWorld::Cue(this, TEXT("paper"));
			Present();
		} });
}

StoryJson::FObject UAusterityBook::Model() const
{
	using namespace StoryJson;
	const FLifeData& Data = FLifeData::Get();
	FList Choices, Figures;
	for (int32 I = 0; I < Rows.Num(); I++)
		Choices.Add(Make({ { TEXT("id"), FString::FromInt(I) }, { TEXT("title"), Rows[I].Title }, { TEXT("titleEnglish"), Data.English(Rows[I].Title) }, { TEXT("detail"), Rows[I].Detail }, { TEXT("badge"), Rows[I].Badge },
			{ TEXT("enabled"), Rows[I].bEnabled }, { TEXT("selected"), Rows[I].bSelected } }));
	for (const TPair<FString, FString>& Each : Slips) Figures.Add(Make({ { TEXT("label"), Each.Key }, { TEXT("value"), Each.Value } }));
	const FObject Print = Make({ { TEXT("slips"), Figures } });
	return Make({ { TEXT("panel"), TEXT("form") }, { TEXT("page"), FName(*(TEXT("book-") + Current.ToString())) }, { TEXT("rev"), Revision + 1 }, { TEXT("issuer"), TEXT("București  /  Arhiva subterană") }, { TEXT("title"), Title },
		{ TEXT("titleEnglish"), Data.English(Title) }, { TEXT("speaker"), TEXT("") }, { TEXT("text"), Text }, { TEXT("english"), English }, { TEXT("message"), Message },
		{ TEXT("messageTone"), Message.IsEmpty() ? TEXT("") : bGoodNews ? TEXT("good") : TEXT("bad") }, { TEXT("cancel"), true }, { TEXT("arm"), false }, { TEXT("choices"), Choices }, { TEXT("print"), Print } });
}

// ---- The Party's garage ----

FString UAusterityBook::CannotOrder() const
{
	if (!Plan()->Archive.IsComplete()) return TEXT("Recover all five annexes for the Ministry fleet.");
	if (StoryWorld::IsDriving(this)) return TEXT("Step out of the vehicle first.");
	if (State()->Stars()) return TEXT("Lose the patrols first.");
	if (IsBusy() || Night()->IsActive()) return TEXT("Finish the current mission first.");
	const UAusterityStory* Story = UAusterityStory::Get(this);
	if (Story->IsRunning() && Story->Campaign().State.stage < AUS_STAGE_ALEX) return TEXT("Order on foot once the streets are quiet and you’ve cleared the opening cordon.");
	return FString();
}

/** Both kerbs of the closest street, nearest first, as the original looks for a space. Avenues are every 100 m. */
bool UAusterityBook::FindKerb(FTransform& Out) const
{
	const FVector Here = StoryWorld::Where(this), Ref = AusterityAxes::ToRef(Here);
	const bool bRing = FMath::Max(FMath::Abs(Ref.X), FMath::Abs(Ref.Z)) > 450;
	struct FSpot
	{
		double X, Z, Yaw, Gap;
	};
	TArray<FSpot> Spots;
	const auto Add = [&](double X, double Z, double Yaw) { Spots.Add({ X, Z, Yaw, FMath::Square(X - Ref.X) + FMath::Square(Z - Ref.Z) }); };
	const double Shifts[] = { 0, 3, -3, 6, -6, 9, -9, 12, -12, 16, -16, 20, -20, 26, -26 };
	if (bRing)
	{
		// The straights of the ring road. Its corners are too tight for parking.
		const bool bVertical = FMath::Abs(Ref.X) > FMath::Abs(Ref.Z);
		const double Middle = 632 * FMath::Sign(bVertical ? Ref.X : Ref.Z), Along = FMath::Clamp(bVertical ? Ref.Z : Ref.X, -470., 470.);
		for (const double Shift : Shifts)
			for (const double Lane : { 5.65, -5.65 })
				if (bVertical) Add(Middle + Lane, Along + Shift, Lane < 0 ? UE_DOUBLE_PI : 0);
				else Add(Along + Shift, Middle + Lane, -UE_DOUBLE_HALF_PI + (Lane < 0 ? UE_DOUBLE_PI : 0));
	}
	else
	{
		const double Px = FMath::Clamp(Ref.X, -400., 400.), Pz = FMath::Clamp(Ref.Z, -400., 400.);
		const double Gx = FMath::RoundToDouble(Px / 100) * 100, Gz = FMath::RoundToDouble(Pz / 100) * 100;
		const bool bVertical = FMath::Abs(Gx - Px) < FMath::Abs(Gz - Pz);
		const double Side = (bVertical ? Ref.X - Gx : Ref.Z - Gz) < 0 ? -1 : 1;
		for (const double Shift : Shifts)
			for (const double Lane : { Side * 5.7, Side * 2.35, -Side * 5.7, -Side * 2.35 })
			{
				const double X = bVertical ? Gx + Lane : Px + Shift, Z = bVertical ? Pz + Shift : Gz + Lane;
				if (FMath::Max(FMath::Abs(X), FMath::Abs(Z)) <= 408) Add(X, Z, (bVertical ? 0 : -UE_DOUBLE_HALF_PI) + (Lane < 0 ? UE_DOUBLE_PI : 0));
			}
	}
	Spots.Sort([](const FSpot& A, const FSpot& B) { return A.Gap < B.Gap; });
	const FCollisionObjectQueryParams Solid(ECC_TO_BITFIELD(ECC_Vehicle) | ECC_TO_BITFIELD(ECC_PhysicsBody) | ECC_TO_BITFIELD(ECC_WorldDynamic) | ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_Pawn));
	for (const FSpot& Spot : Spots)
	{
		if (Spot.Gap < FMath::Square(2.65)) continue;
		FVector At = AusterityAxes::FromRefGround(Spot.X, Spot.Z);
		const TOptional<double> Ground = StoryActors::Ground(GetWorld(), At);
		if (!Ground) continue;
		At.Z = *Ground;
		const FRotator Turn(0, AusterityAxes::YawFromRef(Spot.Yaw), 0);
		// A lorry's width with room for a door.
		if (GetWorld()->OverlapAnyTestByObjectType(At + FVector(0, 0, 130), Turn.Quaternion(), Solid, FCollisionShape::MakeBox(FVector(330, 125, 75)))) continue;
		Out = FTransform(Turn, At);
		return true;
	}
	return false;
}

AActor* UAusterityBook::Order(int32 Style)
{
	FTransform At;
	if (!CannotOrder().IsEmpty() || !FindKerb(At)) return nullptr;
	AActor* Vehicle = StoryWorld::SpawnCar(this, Style, At);
	if (!Vehicle) return nullptr;
	Ordered.RemoveAll([](const TWeakObjectPtr<AActor>& Each) { return !Each.IsValid(); });
	Ordered.Add(Vehicle);
	for (int32 I = 0; I < Ordered.Num() && Ordered.Num() > BookPages::Lent; I++)
		if (AActor* Old = Ordered[I].Get(); Old != Vehicle && Old != State()->PlayerVehicle && FVector::Dist2D(Old->GetActorLocation(), StoryWorld::Where(this)) > 6000)
		{
			Old->Destroy();
			Ordered.RemoveAt(I--);
		}
	Life()->TrackPlace(TEXT("car"), Vehicle->GetActorLocation());
	return Vehicle;
}
