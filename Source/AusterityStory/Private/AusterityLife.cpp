#include "AusterityLife.h"

#include "AusterityNight.h"
#include "AusterityPlan.h"
#include "StoryGarage.h"

#include "AusterityAxes.h"
#include "AusterityControls.h"
#include "AusterityEvents.h"
#include "AusterityInterfaces.h"
#include "AusterityLog.h"
#include "AusteritySave.h"
#include "AusterityStory.h"
#include "EnhancedInputComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "LifeContacts.h"
#include "LifeData.h"
#include "StoryActors.h"
#include "StoryAfter.h"
#include "StoryCity.h"

using StoryJson::Child;
using StoryJson::Children;
using StoryJson::Number;
using StoryJson::String;

namespace
{
	const TCHAR* const SaveSection = TEXT("life");
}

UAusterityLife* UAusterityLife::Get(const UObject* Context)
{
	const UWorld* World = Context ? Context->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UAusterityLife>() : nullptr;
}

TStatId UAusterityLife::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UAusterityLife, STATGROUP_Tickables); }
UAusterityStory* UAusterityLife::Story() const { return UAusterityStory::Get(this); }

FStoryPose UAusterityLife::Station(FName Id)
{
	const FStoryPlaces& Places = FStoryPlaces::Get();
	if (Id == TEXT("father"))
		if (const TSharedPtr<FJsonObject> Village = Child(*FLifeData::Get().Root, TEXT("father"))) return FStoryPlaces::Pose(*Village);
	if (Id == TEXT("riser"))
		if (const TSharedPtr<FJsonObject> Hatch = Child(*FStoryAfter::Get().Riser, TEXT("at"))) return FStoryPlaces::Pose(*Hatch);
	if (const FLifeStop* Stop = FLifeData::Get().Stop(Id)) return Stop->Landing;
	return Places.Read(TEXT("stations"), *Id.ToString());
}

void UAusterityLife::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	UAusterityEvents* Events = UAusterityEvents::Get(this);
	if (!World.IsGameWorld() || !Events || !State()) return;
	for (const TCHAR* Name : { TEXT("life.travel"), TEXT("life.track"), TEXT("life.open") }) Events->On(Name).AddUObject(this, &UAusterityLife::OnRequest);
	Events->On(TEXT("player.detained")).AddUObject(this, &UAusterityLife::OnDetained);
	Events->On(TEXT("photo.print")).AddUObject(this, &UAusterityLife::OnPrint);
	for (const TCHAR* Name : { TEXT("metro.board"), TEXT("metro.arrive") }) Events->On(Name).AddUObject(this, &UAusterityLife::OnRails);
	State()->OnPanelAction.AddUObject(this, &UAusterityLife::OnPanelAction);
	Pocket.Purse = [this] { return State() ? State()->Money() : 0; };
	Pocket.Pay = [this](int32 Delta, const FString& Reason) { State()->AddMoney(Delta, Reason); };
}

void UAusterityLife::Deinitialize()
{
	if (UAusterityEvents* Events = UAusterityEvents::Get(this))
		for (const TCHAR* Name : { TEXT("life.travel"), TEXT("life.track"), TEXT("life.open"), TEXT("player.detained"), TEXT("photo.print"), TEXT("metro.board"), TEXT("metro.arrive") }) Events->On(Name).RemoveAll(this);
	if (UAusterityState* Shared = State()) Shared->OnPanelAction.RemoveAll(this);
	Super::Deinitialize();
}

// ---- Sessions ----

void UAusterityLife::LoadLife(const TSharedPtr<FJsonObject>& Saved)
{
	Pocket.Reset();
	Plate = -1;
	bFed = bSeated = bPortable = false;
	Tv = FTelevision();
	Channel = 0;
	Clock = 16.28;
	const TSharedPtr<FJsonObject> Book = Saved ? Child(*Saved, TEXT("book")) : nullptr;
	if (Book) Pocket.Load(*Book);
	const FLifeBook& Now = Pocket.Book();
	Milk.Reset(Now.Shifts, !Now.Ration);
	Fruit.Reset(Now.Shifts, !Now.Fruit);
	if (Saved)
	{
		if (const TSharedPtr<FJsonObject> Ticket = Child(*Saved, TEXT("milk"))) Milk.Load(*Ticket, Now.Shifts);
		if (const TSharedPtr<FJsonObject> Ticket = Child(*Saved, TEXT("fruit"))) Fruit.Load(*Ticket, Now.Shifts);
		Clock = FMath::Fmod(FMath::Max(0.0, Number(*Saved, TEXT("hour"), Clock)), 24);
		bFed = StoryJson::Flag(*Saved, TEXT("fed"));
		bSeated = StoryJson::Flag(*Saved, TEXT("seated"));
		bPortable = Now.Radio && StoryJson::Flag(*Saved, TEXT("portable"));
		const int32 Guest = Number(*Saved, TEXT("plate"), -1);
		if (Now.Ignat && Guest >= 0 && Guest < 3 && !(Now.Portions >> Guest & 1)) Plate = Guest;
	}
	Sunday.Clear();
	KeptSunday = Saved ? Child(*Saved, TEXT("sunday")) : nullptr;
	Tv.Dial = Now.Tuned ? 7 : 2;
	ClockedIn = Now.Shifts;
	SavedRevision = Pocket.Revision;
}

void UAusterityLife::Open()
{
	BuildPoints();
	if (const int32 Worn = FLifeData::Get().OutfitIndex(Outfit()); Worn >= 0) Send(TEXT("player.outfit"), Outfit(), 1);
	if (bPortable) Send(TEXT("radio"), TEXT("portable"), 1);
}

void UAusterityLife::Join(const TSharedPtr<FJsonObject>& Saved)
{
	Stop();
	Running = EMode::Campaign;
	LoadLife(Saved);
	Open();
}

bool UAusterityLife::BeginOuting(FName Id)
{
	const FLifeRoute* Route = FLifeData::Get().Route(Id);
	if (!Route) return false;
	Stop();
	Running = EMode::Outing;
	Quick = Id;
	LoadLife(nullptr);
	Clock = Route->Clock;
	Arrive(Route->Hero, [this, Route] {
		State()->SetMoney(OutingLei);
		State()->SetHeat(0);
		Car = StoryWorld::SpawnCar(this, Route->Style, Route->Car.Transform());
		State()->StoryVehicle = Car;
		StoryWorld::PutOnFoot(this, Route->Hero.At, Route->Hero.Yaw);
		State()->bPlayerLocked = false;
		Open();
		SetHour(Route->Clock);
		Send(TEXT("life.start"), Route->Id);
		SaveOuting();
	});
	return true;
}

bool UAusterityLife::ResumeOuting()
{
	const UAusteritySave* Save = UAusteritySave::Get(this);
	const TSharedPtr<FJsonObject> Saved = Save ? Save->Section(EAusteritySlot::Outing, SaveSection) : nullptr;
	const FLifeRoute* Route = Saved ? FLifeData::Get().Route(FName(String(*Saved, TEXT("route")))) : nullptr;
	if (!Route) return false;
	Stop();
	Running = EMode::Outing;
	Quick = Route->Id;
	LoadLife(Saved);
	const TOptional<FTransform> Hero = StoryWorld::LoadPose(Child(*Saved, TEXT("hero")));
	const FStoryPose At = Hero ? FStoryPose{ Hero->GetLocation(), float(Hero->Rotator().Yaw) } : Route->Hero;
	Arrive(At, [this, Route, Saved, At] {
		State()->SetMoney(FMath::Clamp(Number(*Saved, TEXT("lei"), OutingLei), 0.0, 1e6));
		State()->SetHeat(0);
		Car = StoryWorld::LoadCar(this, Child(*Saved, TEXT("car")), Route->Car.Transform());
		State()->StoryVehicle = Car;
		if (IAusterityPersistent* Body = Cast<IAusterityPersistent>(StoryWorld::Player(this)))
			if (const TSharedPtr<FJsonObject> Condition = Child(*Saved, TEXT("body"))) Body->LoadState(*Condition);
		if (StoryJson::Flag(*Saved, TEXT("driving")) && Car.IsValid()) StoryWorld::PutInCar(this, Car.Get());
		else StoryWorld::PutOnFoot(this, At.At, At.Yaw);
		State()->bPlayerLocked = false;
		Open();
		SetHour(Clock);
		Send(TEXT("life.start"), Route->Id);
	});
	return true;
}

void UAusterityLife::Visit(const FStoryPose& Hero, const FStoryPose& Kerb, int32 Style, bool bDriving, TFunction<void(AActor*)> Then)
{
	Stop();
	Running = EMode::Campaign;
	LoadLife(nullptr);
	Arrive(Hero, [this, Hero, Kerb, Style, bDriving, Then] {
		State()->SetMoney(OutingLei);
		State()->SetHeat(0);
		AActor* Lent = StoryWorld::SpawnCar(this, Style, Kerb.Transform());
		State()->StoryVehicle = Lent;
		if (bDriving && Lent) StoryWorld::PutInCar(this, Lent);
		else StoryWorld::PutOnFoot(this, Hero.At, Hero.Yaw);
		State()->bPlayerLocked = false;
		Open();
		Then(Lent);
	});
}

void UAusterityLife::Stop()
{
	if (Running == EMode::Off) return;
	Arrival.Cancel();
	Family.Finish();
	Sunday.Clear();
	KeptSunday.Reset();
	Shift.Reset();
	Game.Reset();
	Approach.Reset();
	Audience.Reset();
	if (CurrentPage != NAME_None || GameFor != NAME_None)
	{
		State()->ClosePanel(TEXT("{\"result\":\"cancel\"}"));
		State()->bPlayerLocked = false;
	}
	CurrentPage = GameFor = NAME_None;
	Untrack();
	ClearPoints();
	if (Channel) Send(TEXT("life.radio"), TEXT("off"));
	if (Running == EMode::Outing && Car.IsValid()) Car->Destroy();
	Car.Reset();
	Quick = NAME_None;
	Running = EMode::Off;
}

TSharedRef<FJsonObject> UAusterityLife::Capture() const
{
	const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	Out->SetObjectField(TEXT("book"), Pocket.Save());
	Out->SetNumberField(TEXT("hour"), Clock);
	if (const TSharedPtr<FJsonObject> Ticket = Milk.Save()) Out->SetObjectField(TEXT("milk"), Ticket);
	if (const TSharedPtr<FJsonObject> Ticket = Fruit.Save()) Out->SetObjectField(TEXT("fruit"), Ticket);
	if (const TSharedPtr<FJsonObject> Errand = Sunday.Save()) Out->SetObjectField(TEXT("sunday"), Errand);
	Out->SetNumberField(TEXT("plate"), Plate);
	Out->SetBoolField(TEXT("fed"), bFed);
	Out->SetBoolField(TEXT("seated"), bSeated);
	Out->SetBoolField(TEXT("portable"), bPortable);
	if (Running != EMode::Outing) return Out;
	const APawn* Pawn = StoryWorld::Player(this);
	Out->SetStringField(TEXT("route"), Quick.ToString());
	Out->SetNumberField(TEXT("lei"), State()->Money());
	Out->SetObjectField(TEXT("hero"), StoryWorld::SavePose(StoryWorld::Where(this), FRotator(0, Pawn ? Pawn->GetActorRotation().Yaw : 0, 0)));
	Out->SetBoolField(TEXT("driving"), StoryWorld::IsDriving(this) && State()->PlayerVehicle == Car);
	if (Car.IsValid()) Out->SetObjectField(TEXT("car"), StoryWorld::SaveCar(Car.Get()));
	if (const IAusterityPersistent* Body = Cast<IAusterityPersistent>(Pawn))
	{
		const TSharedRef<FJsonObject> Kept = MakeShared<FJsonObject>();
		Body->SaveState(*Kept);
		Out->SetObjectField(TEXT("body"), Kept);
	}
	return Out;
}

void UAusterityLife::SaveOuting()
{
	UAusteritySave* Save = UAusteritySave::Get(this);
	if (Running != EMode::Outing || Arrival.IsActive() || !Save) return;
	SavedRevision = Pocket.Revision;
	SaveWait = 30;
	Save->SetSection(EAusteritySlot::Outing, SaveSection, Capture());
	if (!Save->Flush(EAusteritySlot::Outing)) UE_LOG(LogAusterity, Error, TEXT("The outing was not written"));
}

void UAusterityLife::Arrive(const FStoryPose& At, TFunction<void()> Then) { Arrival.Start(this, At.At, MoveTemp(Then)); }

// ---- Every frame ----

/** How long a repair by the road takes, and why T brings no car now. */
void UAusterityLife::TellGarage()
{
	// The stamped file and a spanner are worth the same seconds as in the original.
	const double Takes = (UAusterityPlan::Get(this)->File == 3 ? 1.25 : 2.5) * (Running != EMode::Off && Pocket.HasSpanner() ? 0.55 : 1);
	if (Takes != RepairTime) Send(TEXT("vehicle.repair_time"), NAME_None, RepairTime = Takes);
	const AAusterityGarage* Yard = Story()->Garage();
	const FString Rule = UAusterityNight::Get(this)->IsActive() ? TEXT("{cancel}   /   Leave the event to recover a vehicle")
		: Sunday.Phase() != FLifeSunday::EPhase::None ? TEXT("{cancel}   /   End the PECO run first")
		: Yard && Yard->IsOnRamps() ? TEXT("Nea Fănică   /   The Dacia is on the ramps") : TEXT("");
	if (Rule == CallRule) return;
	CallRule = Rule;
	FAusterityEvent Event;
	Event.Name = TEXT("vehicle.call_rule");
	Event.Text = Rule;
	UAusterityEvents::Send(this, Event);
}

void UAusterityLife::Tick(float Seconds)
{
	Super::Tick(Seconds);
	TellGarage();
	if (Running == EMode::Off)
	{
		// Jobs and night events are open in the city from the title's garage too.
		if (!Story()->IsRunning() && !Story()->IsArriving()) ShowCard();
		return;
	}
	if (Arrival.Tick(this, Seconds)) return;
	if (!bKeysBound) BindKeys();
	// Each second on the street is a minute on the household clocks. The programme waits while nobody watches it.
	if (!State()->HasPanel() || CurrentPage == TEXT("broadcast") || CurrentPage == TEXT("wireless"))
	{
		const int32 Before = Minute();
		Clock = FMath::Fmod(Clock + Seconds / 60, 24);
		if (CurrentPage == TEXT("broadcast") && Minute() != Before) Show(TEXT("broadcast"));
		if (Before == 98 && Minute() == 99) Send(TEXT("life.blackout"), NAME_None, 1);
		else if (Before == 110 && Minute() == 111) Send(TEXT("life.blackout"), NAME_None, 0);
	}
	DrinkWait = FMath::Max(0.f, DrinkWait - Seconds);
	if (KeptSunday)
	{
		Sunday.Load(*KeptSunday);
		KeptSunday.Reset();
	}
	Sunday.Tick(Seconds);
	Family.Tick(Seconds);
	TickLines(Seconds);
	MovePeople(Seconds);

	if (Approach)
	{
		const FStoryPose Bench = Station(Approach->Line);
		Approach->Left -= Seconds;
		if (Metres(Bench.At) < 0.5 || Approach->Left <= 0)
		{
			const FName LineName = Approach->Line;
			Approach.Reset();
			StoryWorld::PutOnFoot(this, Bench.At, Bench.Yaw);
			StartWork(LineName);
		}
	}
	if (Audience)
	{
		const float Before = *Audience, Curtain = Number(*FLifeData::Get().Root, TEXT("circusSeconds"), 24);
		*Audience += Seconds;
		if (Before < Curtain - 3 && *Audience >= Curtain - 3) Cue(TEXT("applause"));
		if (*Audience >= Curtain) Cancel();
	}
	if (Shift)
	{
		State()->PanelDial = Shift->bPress ? Shift->Pointer() : Shift->Remaining();
		const int32 Index = Shift->Index;
		const TOptional<bool> Missed = Shift->Tick(Seconds);
		if (Missed) Cue(TEXT("partMiss"));
		if (Shift->IsComplete()) ClockOut();
		else if (Missed || Shift->Index != Index) Present();
	}
	if (Game)
	{
		State()->PanelDial = Game->Dial();
		const bool bChanged = Game->Tick(Seconds);
		if (Game->IsDone()) FinishGame();
		else if (bChanged) Present();
	}
	if (State()->Stars() > 0 && (Shift || Game || Approach || Audience)) Cancel();
	if (Plate >= 0 && (StoryWorld::IsDriving(this) || Metres(Station(TEXT("table")).At) > 78)) Cancel();
	if (PinAt && !LifeContacts::Find(PinId) && Metres(*PinAt) < 4) Untrack();

	if (CurrentPage != NAME_None && FormRevision != Pocket.Revision && !Shift && !Game) Show(CurrentPage);

	SaveWait -= Seconds;
	const bool bCalm = State()->Stars() == 0 && !State()->HasPanel();
	if (Running == EMode::Outing && bCalm && (SavedRevision != Pocket.Revision || SaveWait <= 0)) SaveOuting();
	// Without a campaign the card on the HUD is this one, after a quick job too.
	if (Running == EMode::Outing || !Story()->IsRunning()) ShowCard();
	else if (bCalm && SavedRevision != Pocket.Revision)
	{
		SavedRevision = Pocket.Revision;
		if (Story()) Story()->SaveSoon();
	}
}

void UAusterityLife::ShowCard()
{
	TOptional<FAusterityObjective> Next = Errand();
	const FAusterityObjective& Shown = State()->Objective();
	if (!Next)
	{
		// The test course writes a card of its own.
		if (Running == EMode::Off && Shown.Id != TEXT("plan") && Shown.Id != TEXT("night")) return;
		Next.Emplace();
	}
	if (Shown.Id != Next->Id || Shown.Title != Next->Title || Shown.Hint != Next->Hint || Shown.Act != Next->Act || !Shown.Marker.Equals(Next->Marker, 50)) State()->SetObjective(*Next);
}

void UAusterityLife::BindKeys()
{
	const APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	UAusterityControls* Controls = UAusterityControls::Get(this);
	UEnhancedInputComponent* Input = Controller ? Cast<UEnhancedInputComponent>(Controller->InputComponent) : nullptr;
	if (!Input || !Controls) return;
	bKeysBound = true;
	Controls->Attach(const_cast<APlayerController*>(Controller));
	Input->BindAction(Controls->Action(TEXT("bag")), ETriggerEvent::Started, this, &UAusterityLife::OnBagKey);
	Input->BindAction(Controls->Action(TEXT("bus")), ETriggerEvent::Started, this, &UAusterityLife::OnBusKey);
	Input->BindAction(Controls->Action(TEXT("cancel")), ETriggerEvent::Started, this, &UAusterityLife::OnCancelKey);
	Input->BindAction(Controls->Action(TEXT("interact")), ETriggerEvent::Started, this, &UAusterityLife::OnUseKey);
	Input->BindAction(Controls->Action(TEXT("portable_radio")), ETriggerEvent::Started, this, &UAusterityLife::OnRadioKey);
}

void UAusterityLife::OnBagKey() { if (Running != EMode::Off && !State()->HasPanel()) OpenBag(); }
// On the road the same key looks back.
void UAusterityLife::OnBusKey() { if (Running != EMode::Off && !State()->HasPanel() && !StoryWorld::IsDriving(this)) OpenBus(); }
void UAusterityLife::OnCancelKey() { if (Running != EMode::Off && !State()->HasPanel()) Cancel(); }
/** From the driver's seat. On foot the points answer E. */
void UAusterityLife::OnUseKey() { if (Running != EMode::Off && !State()->HasPanel() && StoryWorld::IsDriving(this) && !Sunday.Use()) Family.Use(); }
void UAusterityLife::OnRadioKey() { if (Running != EMode::Off && !StoryWorld::IsDriving(this)) ToggleRadio(); }

void UAusterityLife::OnRequest(const FAusterityEvent& Event)
{
	if (Running == EMode::Off) return;
	if (Event.Name == TEXT("life.open")) Event.Id == TEXT("bus") ? OpenBus() : OpenBag();
	else if (Event.Name == TEXT("life.track")) Event.Id.IsNone() ? Untrack() : Track(Event.Id);
	else if (const FString Why = CannotTravel(); !Why.IsEmpty()) Toast(Why);
	else Travel(Event.Id);
}

/** Fotoclub pays once for each view in a book, 10 lei and 45 more for the full roll. */
void UAusterityLife::OnPrint(const FAusterityEvent& Event)
{
	if (Running == EMode::Off) return;
	static const FName Roll[] = { TEXT("press"), TEXT("arch"), TEXT("committee"), TEXT("concert"), TEXT("hotel"), TEXT("theatre"), TEXT("unirea"), TEXT("village") };
	static const FName Road[] = { TEXT("semnal"), TEXT("epava"), TEXT("forum"), TEXT("radio"), TEXT("fulger"), TEXT("cabana"), TEXT("cascada"), TEXT("streza") };
	int32 Frame = MakeArrayView(Roll).Find(Event.Id);
	if (Frame == INDEX_NONE)
	{
		Frame = MakeArrayView(Road).Find(Event.Id);
		if (Frame == INDEX_NONE) return;
		Frame += 12;
	}
	if (const int32 Lei = Pocket.Photograph(Frame)) Toast(FString::Printf(TEXT("Fotoclub   /   +%d lei"), Lei));
}

/** The trains under the city belong to AusterityAway, which has taken the fare. The book only keeps the stations. */
void UAusterityLife::OnRails(const FAusterityEvent& Event)
{
	if (Running != EMode::Off) Pocket.ReachMetro(FMath::RoundToInt32(Event.Value), false);
}

/** The campaign has its own arrests. On an outing the neighbours pay and the day goes on. */
void UAusterityLife::OnDetained(const FAusterityEvent&)
{
	if (Running != EMode::Outing) return;
	Cancel();
	const FVector Here = StoryWorld::Footing(this, StoryWorld::Where(this));
	const APawn* Pawn = StoryWorld::Player(this);
	StoryWorld::PutOnFoot(this, Here, Pawn ? Pawn->GetActorRotation().Yaw : 0);
	UAusterityEvents::Send(this, TEXT("pursuit.calm"), TEXT("detained"), 9);
	State()->SetHeat(0);
	Cue(TEXT("arrest"));
	Toast(TEXT("Detained   /   The neighbours paid your fine"), 4);
}

// ---- Papers ----

void UAusterityLife::Show(FName Next)
{
	const bool bNew = Next != CurrentPage;
	if (CurrentPage.IsNone() && State()->HasPanel()) return;
	if (bNew)
	{
		Fitting = -1;
		static const TSet<FName> Papers = { TEXT("paper"), TEXT("article"), TEXT("postcard"), TEXT("bag"), TEXT("statement"), TEXT("passbook"), TEXT("draw"), TEXT("bus") };
		Cue(Next == TEXT("neighbour") ? TEXT("knock") : Next == TEXT("phone") ? TEXT("dial") : Papers.Contains(Next) ? TEXT("paper") : TEXT("key"));
	}
	Message.Empty();
	Form = Write(Next);
	FormRevision = Pocket.Revision;
	const bool bOpen = !CurrentPage.IsNone();
	CurrentPage = Next;
	if (!bOpen || bNew) PaperRevision = 0;
	if (!bOpen)
	{
		Lock(true);
		State()->OpenPanel(TEXT("form"), StoryJson::Text(Model()), FAusterityPanelResult());
	}
	else Present();
}

void UAusterityLife::Close()
{
	if (CurrentPage.IsNone()) return;
	// Walking away from the till leaves the bag in the first place.
	if (CurrentPage == TEXT("ration") || CurrentPage == TEXT("fruit")) Line(CurrentPage == TEXT("fruit")).Leave();
	if (CurrentPage == TEXT("clothes")) Send(TEXT("player.outfit"), Outfit(), 1);
	CurrentPage = NAME_None;
	Lock(false);
	State()->ClosePanel(TEXT("{\"result\":\"cancel\"}"));
}

void UAusterityLife::Lock(bool bHold) { State()->bPlayerLocked = bHold; }

void UAusterityLife::Choose(int32 Row)
{
	if (CurrentPage.IsNone() || !Form.Choices.IsValidIndex(Row)) return;
	// The choice usually writes the next paper over this one.
	const TFunction<void()> Do = Form.Choices[Row].Do;
	Do();
}

bool UAusterityLife::ChooseTitled(const FString& Title)
{
	const int32 Row = Form.Choices.IndexOfByPredicate([&Title](const FLifeChoice& Choice) { return Choice.Title == Title; });
	if (CurrentPage.IsNone() || Row < 0) return false;
	Choose(Row);
	return true;
}

void UAusterityLife::Error(const FString& Text)
{
	Message = Text;
	bGoodNews = false;
	Cue(TEXT("fail"));
	if (!CurrentPage.IsNone()) Present();
}

void UAusterityLife::Present()
{
	PaperRevision++;
	State()->UpdatePanel(StoryJson::Text(Model()));
}

StoryJson::FObject UAusterityLife::Model() const
{
	using namespace StoryJson;
	const FLifeData& Data = FLifeData::Get();
	if (Shift || Game)
	{
		TSharedPtr<FJsonObject> Print;
		FString Title, Note, Issuer;
		if (Shift)
		{
			const FLifeShift::FPart& Part = Shift->Part();
			Title = Shift->bPress ? TEXT("Presa mecanică") : TEXT("Control tehnic");
			Issuer = TEXT("Întreprinderea 23 August · Schimbul doi");
			Note = Shift->Feedback;
			Print = Make({ { TEXT("line"), Shift->bPress ? TEXT("press") : TEXT("inspection") }, { TEXT("index"), Shift->Index }, { TEXT("count"), FLifeShift::Parts },
				{ TEXT("passed"), Shift->Passed }, { TEXT("quota"), FLifeShift::Quota }, { TEXT("correct"), Shift->Correct },
				{ TEXT("part"), Make({ { TEXT("diameter"), Part.Diameter }, { TEXT("holes"), Part.Holes } }) }, { TEXT("limits"), FList{ 62, 66 } }, { TEXT("holes"), 4 },
				{ TEXT("target"), Part.Target }, { TEXT("tolerance"), Shift->Tolerance() }, { TEXT("remaining"), Shift->Remaining() }, { TEXT("seconds"), Shift->Deadline() },
				{ TEXT("moving"), Shift->IsMoving() }, { TEXT("last"), Make({ { TEXT("ok"), Shift->bLastRight }, { TEXT("seq"), Shift->Decisions } }) } });
		}
		else
		{
			Print = Game->Print();
			Title = Game->Title();
			Note = Game->Message;
		}
		return Make({ { TEXT("panel"), Shift ? FName(TEXT("shift")) : Game->Panel() }, { TEXT("rev"), PaperRevision + 1 }, { TEXT("issuer"), Issuer }, { TEXT("title"), Title }, { TEXT("message"), Note },
			{ TEXT("messageTone"), Note.IsEmpty() ? TEXT("") : Shift && Shift->bLastRight ? TEXT("good") : TEXT("bad") }, { TEXT("cancel"), true }, { TEXT("choices"), FList{} },
			{ TEXT("print"), Print.ToSharedRef() } });
	}
	FList Rows, Slips;
	for (int32 I = 0; I < Form.Choices.Num(); I++)
	{
		const FLifeChoice& Choice = Form.Choices[I];
		Rows.Add(Make({ { TEXT("id"), FString::FromInt(I) }, { TEXT("title"), Choice.Title }, { TEXT("titleEnglish"), Data.English(Choice.Title) }, { TEXT("detail"), Choice.Detail },
			{ TEXT("badge"), Choice.Badge }, { TEXT("enabled"), true }, { TEXT("selected"), I == Fitting } }));
	}
	for (const TPair<FString, FString>& Each : Form.Slips) Slips.Add(Make({ { TEXT("label"), Each.Key }, { TEXT("value"), Each.Value } }));
	const FObject Print = Form.Print ? Form.Print.ToSharedRef() : MakeShared<FJsonObject>();
	if (!Slips.IsEmpty()) Print->SetField(TEXT("slips"), FValue(Slips).Json);
	return Make({ { TEXT("panel"), TEXT("form") }, { TEXT("page"), CurrentPage }, { TEXT("rev"), PaperRevision + 1 }, { TEXT("issuer"), Form.Issuer }, { TEXT("title"), Form.Title },
		{ TEXT("titleEnglish"), Form.EnglishTitle.IsEmpty() ? Data.English(Form.Title) : Form.EnglishTitle }, { TEXT("speaker"), Form.Speaker }, { TEXT("text"), Form.Text },
		{ TEXT("english"), Form.English.IsEmpty() ? Data.English(Form.Text) : Form.English }, { TEXT("stamp"), Form.Stamp }, { TEXT("balance"), FString::Printf(TEXT("%d lei"), Pocket.Lei()) },
		{ TEXT("message"), Message }, { TEXT("messageTone"), Message.IsEmpty() ? TEXT("") : bGoodNews ? TEXT("good") : TEXT("bad") }, { TEXT("cancel"), true }, { TEXT("arm"), false },
		{ TEXT("choices"), Rows }, { TEXT("print"), Print } });
}

void UAusterityLife::OnPanelAction(FName Panel, const FString& ActionJson)
{
	if (Running == EMode::Off) return;
	const TSharedPtr<FJsonObject> Action = StoryJson::Parse(ActionJson);
	if (!Action) return;
	const FString Act = String(*Action, TEXT("act"));
	if (Shift && Panel == TEXT("shift"))
	{
		if (Act == TEXT("cancel")) return Cancel();
		const TOptional<bool> Right = Shift->Decide(Act == TEXT("pass") ? ELifeVerdict::Pass : Act == TEXT("return") ? ELifeVerdict::Return : ELifeVerdict::Stamp);
		if (!Right) return;
		Cue(*Right ? TEXT("partPass") : TEXT("partMiss"));
		Present();
	}
	else if (Game && Panel == Game->Panel())
	{
		if (Act == TEXT("cancel")) return Cancel();
		if (const FName Sound = Game->Act(Act, *Action); !Sound.IsNone()) StoryWorld::Cue(this, Sound);
		if (Game->IsDone()) FinishGame();
		else Present();
	}
	else if (!CurrentPage.IsNone() && Panel == TEXT("form"))
	{
		if (Act == TEXT("cancel")) Close();
		else if (Act == TEXT("choose")) Choose(FCString::Atoi(*String(*Action, TEXT("id"), TEXT("-1"))));
	}
}

// ---- Small talk ----

void UAusterityLife::Say(const TCHAR* SpeakerAndText)
{
	FAusterityLine Spoken = FLifeData::Get().Line(SpeakerAndText);
	const FString Speaker = FString(SpeakerAndText).Left(FString(SpeakerAndText).Find(TEXT("|")));
	for (const FResident& Resident : Residents)
		if (Resident.Ref.ToString() == Speaker && Resident.Body.IsValid()) Spoken.SpeakerActor = Resident.Body.Get();
	State()->Say(Spoken);
}

void UAusterityLife::Cue(const TCHAR* Id) { StoryWorld::Cue(this, Id); }
void UAusterityLife::Toast(const FString& Text, float Seconds) { StoryWorld::Toast(this, Text, Seconds); }
void UAusterityLife::Send(const TCHAR* Name, FName Id, double Value) { UAusterityEvents::Send(this, Name, Id, Value, StoryWorld::Where(this)); }
void UAusterityLife::Heal(double Health) { Send(TEXT("player.heal"), NAME_None, Health); }

void UAusterityLife::Warm(float Seconds)
{
	if (IAusterityPlayerBody* Body = Cast<IAusterityPlayerBody>(StoryWorld::Player(this))) Body->Warm(Seconds);
	Send(TEXT("player.warm"), NAME_None, Seconds);
}

void UAusterityLife::Receipt(const FString& Text)
{
	Close();
	Cue(TEXT("till"));
	Toast(Text, 3.8f);
}

// ---- The day ----

void UAusterityLife::SetHour(double Hours)
{
	Clock = FMath::Fmod(FMath::Max(0.0, Hours), 24);
	Send(TEXT("sky.hour"), NAME_None, Clock);
}

FString UAusterityLife::ClockText() const
{
	const int32 Minutes = FMath::FloorToInt32(Clock * 60 + 0.00001);
	return FString::Printf(TEXT("%02d:%02d"), Minutes / 60 % 24, Minutes % 60);
}

double UAusterityLife::Metres(const FVector& To) const { return FVector::Dist2D(StoryWorld::Where(this), To) / 100; }

/** Not through a wall: the flat is on the other side of the shop. */
bool UAusterityLife::Sees(const FVector& At) const
{
	FCollisionQueryParams Parameters(SCENE_QUERY_STAT(LifeSight), false, StoryWorld::Player(this));
	return !GetWorld()->LineTraceTestByObjectType(StoryWorld::Where(this) + FVector(0, 0, 142), At + FVector(0, 0, 142), FCollisionObjectQueryParams(ECC_WorldStatic), Parameters);
}

bool UAusterityLife::IsQuiet() const
{
	if (Running == EMode::Off || Arrival.IsActive() || StoryWorld::IsDriving(this) || State()->Stars() || State()->HasPanel() || Approach || Audience) return false;
	return Running == EMode::Outing || !Story() || !Story()->IsRestricted();
}

FName UAusterityLife::Lot() const
{
	const FVector Here = StoryWorld::Where(this);
	const FVector Ref = AusterityAxes::ToRef(Here);
	if (FMath::Max(FMath::Abs(Ref.X), FMath::Abs(Ref.Z)) < 525) return NAME_None;
	for (const FLifeRoute& Route : FLifeData::Get().Routes)
		if (FVector::Dist2D(Here, Route.Lot.At) / 100 < (Route.Id == TEXT("ignat") ? 85 : Route.Id == TEXT("sea") ? 260 : 46)) return Route.Id;
	return NAME_None;
}

FName UAusterityLife::Outfit() const
{
	const FLifeBook& Book = Pocket.Book();
	const TArray<FLifeOutfit>& Rack = FLifeData::Get().Rack;
	if (!Book.Dressed && Quick == TEXT("pass")) return TEXT("munte");
	if (!Book.Dressed && Quick == TEXT("sea")) return TEXT("vacanta");
	if (!Book.Dressed && !Quick.IsNone()) return TEXT("palton");
	return Rack.IsValidIndex(Book.Wearing) ? Rack[Book.Wearing].Id : FName(TEXT("courier"));
}

void UAusterityLife::TrackPlace(FName Id, const FVector& At)
{
	UAusterityPlan::Get(this)->Track(NAME_None);
	UAusterityNight::Get(this)->Track(NAME_None);
	PinId = Id;
	PinAt = At;
	UAusterityEvents::Send(this, TEXT("map.pin"), Id, 1, At);
}

void UAusterityLife::Track(FName Id)
{
	Close();
	const FStoryPose At = Id == TEXT("ration") ? Milk.Goal() : Id == TEXT("fruit") ? Fruit.Goal() : Station(Id);
	TrackPlace(Id, At.At);
}

void UAusterityLife::Untrack()
{
	if (!PinAt) return;
	const FName Old = PinId;
	PinAt.Reset();
	PinId = NAME_None;
	UAusterityEvents::Send(this, TEXT("map.pin"), Old, 0);
}

FString UAusterityLife::CannotTravel() const
{
	if (Running == EMode::Off || Arrival.IsActive()) return TEXT("Get to a quiet street first.");
	if (StoryWorld::IsDriving(this)) return TEXT("Step out of the vehicle first.");
	if (State()->Stars()) return TEXT("Lose the patrols first.");
	if (Shift || Game || Approach || Audience || (Running == EMode::Campaign && Story() && Story()->IsRestricted())) return TEXT("Get to a quiet street first.");
	return FString();
}

bool UAusterityLife::Travel(FName Key)
{
	const FLifeStop* Stop = FLifeData::Get().Stop(Key);
	if (!Stop || !CannotTravel().IsEmpty()) return false;
	Close();
	if (Pocket.Lei()) Pocket.Post(TEXT("Bilet I.T.B."), -1);
	// Everybody whose tram has stopped is on this bus, and one of them works here.
	const int32 Lifted = Story() && Story()->City() ? FMath::Min(Story()->City()->PocketMoney(), Pocket.Lei()) : 0;
	if (Lifted > 0) Pocket.Post(TEXT("Buzunar · autobuz"), -Lifted);
	Milk.Cancel();
	Fruit.Cancel();
	Plate = -1;
	Cue(TEXT("door"));
	StoryWorld::Fade(this, 3);
	const FStoryPose At = Stop->Landing;
	Arrive(At, [this, At, Lifted, Name = Stop->Name] {
		StoryWorld::PutOnFoot(this, StoryWorld::Footing(this, At.At), At.Yaw);
		State()->bPlayerLocked = false;
		Cue(TEXT("door"));
		Toast(Lifted > 0 ? FString::Printf(TEXT("%s   /   Packed. Somebody got off with your %d lei"), *Name, Lifted) : Name + TEXT("   /   I.T.B."), 3);
		if (PinAt && Metres(*PinAt) < 4) Untrack();
		if (Running == EMode::Outing) SaveOuting();
		else if (Story()) Story()->SaveSoon();
	});
	return true;
}

void UAusterityLife::TakeMetro(int32 From, int32 To)
{
	const TArray<TSharedPtr<FJsonObject>> Stations = Children(*FLifeData::Get().Root, TEXT("metro"));
	if (!Stations.IsValidIndex(From) || !Stations.IsValidIndex(To)) return;
	if (!Pocket.ReachMetro(From, true)) return Error(TEXT("You need a one-leu coin. The bus to work is free without one."));
	Pocket.ReachMetro(To, false);
	Close();
	Milk.Cancel();
	Fruit.Cancel();
	Plate = -1;
	Cue(TEXT("ticket"));
	Send(TEXT("acoustics"), TEXT("metro"), 1);
	StoryWorld::Fade(this, 4);
	FStoryPose At = FStoryPlaces::Pose(*Stations[To]);
	At.Yaw = FRotator::NormalizeAxis(At.Yaw + 180);
	const FString Name = String(*Stations[To], TEXT("name"));
	if (Pocket.Book().Metro == 15) Send(TEXT("feat"), TEXT("metro"));
	Arrive(At, [this, At, Name] {
		StoryWorld::PutOnFoot(this, StoryWorld::Footing(this, At.At), At.Yaw);
		State()->bPlayerLocked = false;
		Send(TEXT("acoustics"), TEXT("metro"), 0);
		Cue(TEXT("door"));
		Toast(Name + TEXT("   /   Ieșire"), 3);
		if (Running == EMode::Outing) SaveOuting();
		else if (Story()) Story()->SaveSoon();
	});
}

void UAusterityLife::OpenBag()
{
	const IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(State()->PlayerVehicle.Get());
	const bool bRolling = Wheel && FMath::Abs(Wheel->VehicleStatus().SpeedKmh) > 4;
	if (bRolling || State()->Stars() || Approach || Audience || Shift || Game || (Running == EMode::Campaign && Story() && Story()->IsRestricted()))
		return Toast(TEXT("Stop somewhere safe to open your bag"));
	Show(TEXT("bag"));
}

void UAusterityLife::OpenBus()
{
	const FString Why = CannotTravel();
	if (Why.IsEmpty()) Show(TEXT("bus"));
	else Toast(Why);
}

/** X: put away whatever is going on, from the shift to the place in line. */
void UAusterityLife::Cancel()
{
	if (Family.IsActive()) return Family.Finish();
	if (Sunday.Phase() != FLifeSunday::EPhase::None) return Sunday.Stop();
	Approach.Reset();
	if (Shift)
	{
		// The last answer has already decided the pay.
		if (Shift->Index == FLifeShift::Parts - 1 && Shift->IsMoving())
		{
			Shift->Tick(FLifeShift::Slide);
			return ClockOut();
		}
		Shift.Reset();
		Lock(false);
		State()->ClosePanel(TEXT("{\"result\":\"cancel\"}"));
		return Toast(TEXT("Clocked out early   /   No pay"));
	}
	if (Game)
	{
		const bool bConcert = GameFor == TEXT("concert");
		Game.Reset();
		GameFor = NAME_None;
		Lock(false);
		State()->ClosePanel(TEXT("{\"result\":\"cancel\"}"));
		if (bConcert) Toast(TEXT("Rehearsal ended   /   E to play again"));
		return;
	}
	if (Audience)
	{
		Audience.Reset();
		Lock(false);
		Send(TEXT("life.circus"), NAME_None, 0);
		return;
	}
	if (!CurrentPage.IsNone()) return Close();
	if (Plate >= 0)
	{
		Plate = -1;
		return Untrack();
	}
	for (FLifeQueue* Queue : { &Milk, &Fruit })
		if (Queue->IsActive())
		{
			Queue->Cancel();
			return Toast(FString(TEXT("Gave up your place at ")) + Queue->Name());
		}
	Untrack();
}
