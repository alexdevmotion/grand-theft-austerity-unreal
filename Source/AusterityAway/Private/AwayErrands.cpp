// The cable car across the valley, and the people behind the desks along the road.
#include "AusterityAxes.h"
#include "AwayBoard.h"
#include "AwayKit.h"
#include "AwayMountain.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"

namespace
{
	struct FSign { const TCHAR *Id, *Title, *Verb, *Clerk; int32 Mark; };
	const FSign Signs[] = { { TEXT("control"), TEXT("Poarta A.C.R."), TEXT("Enter the rally"), TEXT("Mircea"), 0 }, { TEXT("hydro"), TEXT("Barajul Vidraru"), TEXT("Work at the exhibition"), TEXT("Lidia"), 1 },
		{ TEXT("chalet"), TEXT("Cabana Bâlea Lac"), TEXT("Talk to the innkeeper"), TEXT("Aurel"), 2 }, { TEXT("cableHigh"), TEXT("Telecabină · Lac"), TEXT("Descend to the waterfall"), TEXT("Sanda"), 2 },
		{ TEXT("rescue"), TEXT("Salvamont"), TEXT("Call in at Salvamont"), TEXT("Toma"), 3 }, { TEXT("cableLow"), TEXT("Telecabină · Cascadă"), TEXT("Ascend to the lake"), TEXT("Mitu"), 3 },
		{ TEXT("workshop"), TEXT("Cârțișoara"), TEXT("Visit the mechanic"), TEXT("Tanti Leana"), 4 }, { TEXT("villageBread"), TEXT("Pâine cu cartofi"), TEXT("Visit the village baker"), TEXT("Tanti Floarea"), 4 },
		{ TEXT("villagePost"), TEXT("Oficiul P.T.T.R."), TEXT("Send a postcard home"), TEXT("Liviu"), 4 }, { TEXT("hiker"), TEXT("Poteca de pe mal"), TEXT("Speak to the hikers"), TEXT("Ina"), -1 } };
	const FSign* Sign(FName Which)
	{
		for (const FSign& One : Signs)
			if (Which == One.Id) return &One;
		return nullptr;
	}
	struct FGreeting { const TCHAR *Title, *Detail, *Sent, *Answer; };
	const FGreeting Greetings[] = {
		{ TEXT("Despre munte"), TEXT("Pack a warm pullover"), TEXT("Peste noapte s-a lăsat frigul. Bine că mi-ai pus și puloverul acela mare în rucsac."), TEXT("Ți-am zis eu că sus e iarnă și-n iulie! Am întors mînecile de două ori, să nu-ți fie lungi.") },
		{ TEXT("Despre raliu"), TEXT("My stage in a Dacia"), TEXT("M-am dat cu Dacia la raliu. Să vezi cum se ține în curbe! N-am putut să-i spun tatei la telefon."), TEXT("I-am dat eu vestea lui taică-tău. A întrebat întîi de mașină, apoi de tine. Așa-l știi!") },
		{ TEXT("Despre Salvamont"), TEXT("The two hikers"), TEXT("I-am găsit pe amîndoi la lac. Cînd am anunțat cabana prin stație, m-au trecut toate apele."), TEXT("Ți-am pus vederea în vitrină lîngă fotografia de la nuntă. Să știe toată scara pe cine avem noi la 16.") },
		{ TEXT("Despre baraj"), TEXT("My shift at the model"), TEXT("La Vidraru m-au pus să le arăt copiilor macheta. Noroc că știu cu becurile, de la tabloul de pe scară."), TEXT("Ei, atunci vii direct la mine. Iar s-a dus siguranța și m-am săturat de stat pe întuneric!") } };
	const TCHAR* const NoMoney = TEXT("Not enough lei. The exhibition at Vidraru pays for a shift.");
}

// ---- The cable car ----

void AAusterityMountain::BuildCable()
{
	const Away::Json Sheet = Away::Json::parse(AwayKit::Read(TEXT("away/cable.json")));
	for (const Away::Json& At : Sheet["rope"].items) Rope.Add(AusterityAxes::FromRef(FVector(At.at(0).num(), At.at(1).num(), At.at(2).num())));
	for (const Away::Json& At : Sheet["crossing"].items) Crossing.Add(At.num());
	Gauge = Sheet["gauge"].num(Gauge) * 100;
	Grip = Sheet["grip"].num(Grip) * 100;
	CableSeconds = Sheet["seconds"].num(CableSeconds);
	if (Rope.Num() < 2 || Crossing.Num() < 2) return;
	const float Yaw = (Rope.Last() - Rope[0]).Rotation().Yaw;
	for (FCabin& Cabin : Cabins)
	{
		const auto Joint = [this](USceneComponent* Parent) {
			USceneComponent* Made = NewObject<USceneComponent>(this);
			Made->SetupAttachment(Parent);
			Made->SetMobility(EComponentMobility::Movable);
			Made->RegisterComponent();
			Rigging.Add(Made);
			return Made;
		};
		Cabin.Hanger = Joint(RootComponent);
		Cabin.Hanger->SetWorldRotation(FRotator(0, Yaw, 0));
		AwayKit::Mesh(*this, Cabin.Hanger, TEXT("/Game/Away/Mountain/cabin_carriage.cabin_carriage"));
		Cabin.Swing = Joint(Cabin.Hanger);
		for (const TCHAR* Part : { TEXT("/Game/Away/Mountain/cabin_body.cabin_body"), TEXT("/Game/Away/Mountain/cabin_glass.cabin_glass") }) AwayKit::Mesh(*this, Cabin.Swing, Part)->SetRelativeLocation(FVector(0, 0, -Grip));
		for (TObjectPtr<UStaticMeshComponent>& Door : Cabin.Doors) Door = AwayKit::Mesh(*this, Cabin.Swing, TEXT("/Game/Away/Mountain/cabin_door_0.cabin_door_0"));
	}
	Hang(0);
}

FVector AAusterityMountain::RopeAt(double T, double Side) const
{
	const double Far = FMath::Clamp(T, 0.0, 1.0) * (Rope.Num() - 1);
	const int32 I = FMath::Min(int32(Far), Rope.Num() - 2);
	const FVector Way = (Rope.Last() - Rope[0]).GetSafeNormal2D();
	return FMath::Lerp(Rope[I], Rope[I + 1], Far - I) + FVector(-Way.Y, Way.X, 0) * Side;
}

void AAusterityMountain::Hang(float Dt)
{
	if (Rope.Num() < 2) return;
	const double Was = Along;
	if (Ride >= 0)
	{
		Ride = FMath::Min(CableSeconds, Ride + Dt);
		const double Far = Ride / CableSeconds * (Crossing.Num() - 1);
		const int32 I = FMath::Min(int32(Far), Crossing.Num() - 2);
		const double Done = FMath::Lerp(Crossing[I], Crossing[I + 1], Far - I);
		// The two cabins hang on one rope: one comes as the other goes.
		Along = bUp == (Carrier == 0) ? Done : 1 - Done;
	}
	const double Pace = Dt > 0 ? (Along - Was) / Dt : 0;
	for (int32 I = 0; I < 2; I++)
	{
		FCabin& Cabin = Cabins[I];
		Cabin.Hanger->SetWorldLocation(RopeAt(I ? 1 - Along : Along, (I ? 1 : -1) * Gauge));
		// It leans back as it sets off and rocks a little over the valley.
		const double Open = Ride < 0 ? 0 : FMath::Clamp(FMath::Min(Ride, CableSeconds - Ride) / 6, 0.0, 1.0);
		Cabin.Swing->SetRelativeRotation(FRotator(1.4 * Open * FMath::Sin(Clock * 0.9 + I), 0, 1.1 * Open * FMath::Sin(Clock * 0.61 + I * 2)));
		const double Shut = Ride < 0 ? 0 : FMath::Clamp(FMath::Min(Ride, CableSeconds - Ride) / 1.1, 0.0, 1.0);
		for (int32 D = 0; D < 2; D++) Cabin.Doors[D]->SetRelativeLocation(FVector((D ? 1 : -1) * FMath::Lerp(98.0, 34.0, Shut), 0, -Grip));
	}
	if (Ride < 0) return;
	const FVector Here = Cabins[Carrier].Swing->GetComponentLocation();
	if (FMath::FloorToInt32(Ride * 5) != FMath::FloorToInt32((Ride - Dt) * 5))
	{
		FAusterityEvent Event;
		Event.Name = TEXT("mover");
		Event.Id = TEXT("telecabina");
		Event.Text = TEXT("cablecar");
		Event.Value = FMath::Abs(Pace) * FVector::Dist(Rope[0], Rope.Last()) / 100;
		Event.Location = Here;
		UAusterityEvents::Send(this, Event);
	}
	if (Ride - Dt < CableSeconds - 5 && Ride >= CableSeconds - 5)
	{
		if (bUp) AwayKit::Say(this, TEXT("passTop"), TEXT("Telecabină"), TEXT("Bâlea Lac. Nu uitați bagajele în cabină."), TEXT("Bâlea Lake. Do not forget your bags in the cabin."));
		else AwayKit::Say(this, TEXT("passBottom"), TEXT("Telecabină"), TEXT("Bâlea Cascadă. Coborâți pe partea cu peronul."), TEXT("Bâlea Falls. Leave on the platform side."));
	}
	FAwayBoard Board;
	Board.Badge = TEXT("T");
	Board.Colour = FLinearColor(0.5f, 0.03f, 0.02f);
	Board.Over = TEXT("Telecabină   /   Bâlea");
	Board.Title = bUp ? TEXT("Spre Bâlea Lac") : TEXT("Spre Bâlea Cascadă");
	Board.Value = FString::Printf(TEXT("%.0f m"), (Here.Z - Grip) / 100 + 0.0);
	Board.Progress = float(Ride / CableSeconds);
	Board.Hint = Ride < 7 ? TEXT("C  Inside or outside   ·   X  Skip the ride") : TEXT("");
	AwayBoard::Show(this, Board);
	if (Ride >= CableSeconds) Arrive();
}

void AAusterityMountain::Board(bool bUpwards)
{
	ACharacter* Body = AwayKit::Walker(this);
	if (!Body || Ride >= 0 || Rope.Num() < 2) return;
	if (!Book->Act(this, AUS_TRIP_CABLE, bUpwards, 0, TEXT("Telecabină · Bâlea"))) return Desk->Reply(TEXT("A ticket is 5 lei. The road is free."));
	Desk->Close();
	Take(ETool::None);
	Report(TEXT("cable"));
	bUp = bUpwards;
	// Whichever cabin waits at this end.
	Carrier = (Along < 0.5) == bUp ? 0 : 1;
	Ride = 0;
	USceneComponent* Swing = Cabins[Carrier].Swing;
	Body->GetCharacterMovement()->StopMovementImmediately();
	Body->GetCharacterMovement()->DisableMovement();
	Body->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Body->AttachToComponent(Swing, FAttachmentTransformRules::KeepWorldTransform);
	Body->SetActorRelativeLocation(FVector(bUp ? 70 : -70, 0, -Grip + Body->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 6));
	const float Yaw = Cabins[Carrier].Hanger->GetComponentRotation().Yaw + (bUp ? 0 : 180);
	Body->SetActorRotation(FRotator(0, Yaw, 0));
	if (APlayerController* Player = GetWorld()->GetFirstPlayerController()) Player->SetControlRotation(FRotator(-8, Yaw, 0));
	UAusterityEvents::Send(this, TEXT("player.view"), TEXT("indoors"), 1);
	AwayKit::Fade(this, 1, 0, 0.6f);
	AwayKit::Cue(this, TEXT("door"));
	if (bUp) AwayKit::Say(this, TEXT("passUp"), TEXT("Telecabină"), TEXT("Pleacă telecabina pentru Bâlea Lac. Țineți-vă de bară, vă rog."), TEXT("The cable car for Bâlea Lake is leaving. Please hold the rail."));
	else AwayKit::Say(this, TEXT("passDown"), TEXT("Telecabină"), TEXT("Coborâm la Bâlea Cascadă. Îndepărtați-vă de uși, vă rog."), TEXT("Going down to Bâlea Falls. Please stand clear of the doors."));
}

void AAusterityMountain::Arrive()
{
	Along = bUp == (Carrier == 0) ? 1 : 0;
	Ride = -1;
	Excused = Clock + 3;
	AwayBoard::Hide(this);
	UAusterityEvents::Send(this, TEXT("player.view"), TEXT("indoors"), 0);
	const FName To = bUp ? TEXT("cableHigh") : TEXT("cableLow");
	// Out in front of the booth, with the back to it.
	const FVector Desk_ = Stops.FindRef(To), Out = FRotator(0, Facing.FindRef(To) + 180, 0).Vector();
	if (ACharacter* Body = AwayKit::Walker(this))
	{
		Body->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		Body->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Body->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		FVector Ground = Desk_ + Out * 395;
		Ground.Z = AwayKit::Ground(*GetWorld(), Ground, Ground.Z, 150, 600);
		AwayKit::Place(this, Ground, Out.Rotation().Yaw);
	}
	AwayKit::Fade(this, 1, 0, 0.6f);
	AwayKit::Cue(this, TEXT("door"));
	AwayKit::Toast(this, bUp ? TEXT("Bâlea Lac   /   Cabana") : TEXT("Bâlea Cascadă   /   Salvamont"), 3);
}

// ---- The desks ----

void AAusterityMountain::Desks()
{
	const Away::Json Anchors = Away::Json::parse(AwayKit::Read(TEXT("world/anchors.json")));
	const auto Read = [this](FName Id, const Away::Json& At) {
		if (!At) return;
		Stops.Add(Id, AusterityAxes::FromRef(FVector(At["x"].num(), At["y"].num(), At["z"].num())));
		Facing.Add(Id, AusterityAxes::YawFromRef(At["yaw"].num()));
	};
	for (const FSign& One : Signs)
	{
		const std::string Key = TCHAR_TO_UTF8(One.Id);
		const Away::Json& Here = Anchors["mountain"]["stops"][Key.c_str()];
		Read(One.Id, Here ? Here : Anchors["stations"][Key.c_str()]);
	}
	Read(TEXT("landing"), Anchors["stations"]["landing"]);
	for (const FSign& One : Signs)
	{
		const FName Id = One.Id;
		if (!Stops.Contains(Id)) continue;
		const FString Verb = One.Verb;
		Spots.Add(AAusterityAwaySpot::Spawn(GetWorld(), Id, Stops[Id] + FVector(0, 0, 95), [this, Id, Verb] {
			if (Ride >= 0 || Race || Desk->IsOpen()) return FString();
			if (Id == TEXT("hiker") && Book->Trip().rescue >= 3) return FString();
			return Verb;
		}, [this, Id] { Open(Id); }, Id == TEXT("hiker") ? 388 : 326, 60));
	}
	Folk.Emplace(this);
	Folk->Reach = 6000;
	for (const auto& [At, Who] : std::initializer_list<TPair<const TCHAR*, const TCHAR*>>{ { TEXT("control"), TEXT("anton") }, { TEXT("hydro"), TEXT("ema") }, { TEXT("chalet"), TEXT("tata") }, { TEXT("rescue"), TEXT("doru") },
		{ TEXT("workshop"), TEXT("veta") }, { TEXT("cableLow"), TEXT("worker") }, { TEXT("cableHigh"), TEXT("vera") } })
		if (const Away::Json& From = Anchors["mountain"]["clerks"][TCHAR_TO_UTF8(At)])
		{
			FAwayFolk::FOne One;
			One.Who = Who;
			One.At = AusterityAxes::FromRef(FVector(From["x"].num(), From["y"].num(), From["z"].num()));
			One.Yaw = AusterityAxes::YawFromRef(From["yaw"].num());
			Folk->Add(MoveTemp(One));
		}
	if (Stops.Contains(TEXT("hiker")))
		for (int32 I = 0; I < 2; I++)
		{
			FAwayFolk::FOne One;
			One.Who = I ? TEXT("nicu") : TEXT("ana");
			One.At = Stops[TEXT("hiker")] + FVector(60, I ? 85 : -45, 0);
			One.Yaw = I ? 200 : 160;
			One.Duty = I ? TEXT("Shelter") : TEXT("Stand");
			if (!I) One.Gestures = { TEXT("wave"), TEXT("cold") };
			One.When = [this] { return Book->Trip().rescue < 3; };
			Folk->Add(MoveTemp(One));
		}
	if (Stops.Contains(TEXT("landing")))
		Spots.Add(AAusterityAwaySpot::Spawn(GetWorld(), TEXT("letter"), Stops[TEXT("landing")] + FVector(0, 0, 95), [this] { return Book->Trip().letter && !Book->Trip().answered && !Desk->IsOpen() ? FString(TEXT("Cutia 16 · A letter from Anica")) : FString(); }, [this] { Letters(); }, 260, 58));
}

double AAusterityMountain::Metres(FName Which) const
{
	const AActor* Who = AwayKit::Traveller(this);
	return Who ? FVector::Dist2D(Who->GetActorLocation(), Stops.FindRef(Which)) / 100 : 0;
}

/** A row that puts the place on the GPS. */
void AAusterityMountain::Guide(FAwayForm& To, FName Which, const FString& How)
{
	const FSign* One = Sign(Which);
	const double Far = Metres(Which);
	To.Row(One->Title, How.IsEmpty() ? FString(One->Verb) : How, Far < 950 ? FString::Printf(TEXT("%.0f m"), Far) : FString::Printf(TEXT("%.2f km"), Far / 1000), [this, Which] {
		UAusterityEvents::Send(this, TEXT("map.pin"), Which, 1, Stops.FindRef(Which));
		Desk->Close();
	});
}

void AAusterityMountain::Stamp(FName Which)
{
	const FSign* One = Sign(Which);
	if (!One || One->Mark < 0 || Book->Trip().road_book >> One->Mark & 1) return;
	if (!Book->Act(this, AUS_TRIP_STAMP, One->Mark, 0, TEXT("Carnet de drum"))) return;
	AwayKit::Cue(this, TEXT("stamp"));
	const int32 Have = FMath::CountBits64(uint64(Book->Trip().road_book));
	Report(TEXT("mountainBook"), Have);
	AwayKit::Toast(this, Book->LastPay ? FString::Printf(TEXT("Carnet de drum   /   Five stamps   ·   +%d lei"), Book->LastPay) : FString::Printf(TEXT("Carnet de drum   /   %d of 5 stamps"), Have), 3.5f);
}

void AAusterityMountain::Open(FName Which)
{
	const UAusterityState* State = UAusterityState::Get(this);
	if (Ride >= 0 || Race || (State && State->HasPanel())) return;
	Take(ETool::None);
	Stamp(Which);
	Desk->Show(Form(Which));
}

FAwayForm AAusterityMountain::Form(FName Which)
{
	const AusTripState& Trip = Book->Trip();
	FAwayForm Out;
	const FSign* One = Sign(Which);
	Out.Page = Which.ToString();
	Out.Issuer = FString::Printf(TEXT("%s  /  %s"), One ? One->Title : TEXT("Transfăgărășan"), One ? One->Clerk : TEXT(""));
	Out.Title = One ? One->Title : TEXT("");
	Out.Speaker = One ? One->Clerk : TEXT("");
	const auto Map = [&] {
		Out.Row(TEXT("Carnet de drum"), TEXT("All stops · earn 55 lei for five stamps"), FString::Printf(TEXT("%d / 5"), FMath::CountBits64(uint64(Trip.road_book))), [this] { Desk->Show(Form(TEXT("mountains"))); });
	};
	const auto Done = [this](const TCHAR* Cue, const FString& Notice) {
		Desk->Close();
		AwayKit::Cue(this, Cue);
		if (!Notice.IsEmpty()) AwayKit::Toast(this, Notice, 3.5f);
	};
	if (Which == TEXT("mountains"))
	{
		Out.Issuer = TEXT("Oficiul de Turism · Transfăgărășan");
		Out.Title = TEXT("Carnet de drum");
		Out.Stamp = FString::Printf(TEXT("%d / 5"), FMath::CountBits64(uint64(Trip.road_book)));
		Out.Text = FString(Trip.road_book == 31 ? TEXT("Five stamps complete · 55 lei collected.") : TEXT("Visit all five turnouts for 55 lei. E at any desk for a stamp."))
			+ (Trip.rescue == 1 ? TEXT(" You have the rescue case.") : Trip.rescue == 2 ? TEXT(" Radio the rescue team.") : Trip.cheese ? TEXT(" You have Leana’s cheese.") : TEXT(""));
		if (Trip.rescue == 1) Guide(Out, TEXT("hiker"), TEXT("Salvamont · search the lake shore"));
		for (const TCHAR* Stop : { TEXT("control"), TEXT("hydro"), TEXT("chalet"), TEXT("cableHigh"), TEXT("rescue"), TEXT("cableLow"), TEXT("workshop") }) Guide(Out, Stop);
	}
	else if (Which == TEXT("control"))
	{
		Out.Title = TEXT("Raliul Făgărașului");
		Out.Text = TEXT("„Numărul, vă rog!” Choose a stage. Follow the co-driver, brake before the bend and cross every time control. No entry fee. The club lends the Dacia.");
		for (uint32 I = 0; I < AUS_COURSE_COUNT; I++) Raids(Out, I);
		Map();
	}
	else if (Which == TEXT("hydro"))
	{
		Out.Text = TEXT("„Ia să vedem dacă ții minte!” Run the exhibition model for visiting school groups. Watch the lamps and repeat three patterns.");
		Out.Row(TEXT("Macheta barajului"), TEXT("Copy the lights with 1 to 4"), TEXT("30–48 lei"), [this] {
			Panou.Emplace(Book->Trip().desks);
			AwayKit::Cue(this, TEXT("whistle"));
			OpenLamps();
		});
		Guide(Out, TEXT("chalet"));
		Raids(Out, 1);
		Map();
	}
	else if (Which == TEXT("chalet"))
	{
		Out.Text = Trip.rescue == 2 ? TEXT("„I-ai găsit?” Tell the patrol Ina and her friend are safe.") : Trip.cheese ? TEXT("„De la Leana? Tocmai la țanc!” Hand Aurel the delivery from the village.") : TEXT("„Închide ușa, că trage!” Warm up by the stove and watch the clouds roll over the lake.");
		if (Trip.rescue == 2)
			Out.Row(TEXT("Prin stație"), TEXT("Report to Salvamont by radio"), TEXT("+72 lei"), [this, Done] {
				if (!Book->Act(this, AUS_TRIP_RESCUE, 3, 0, TEXT("Salvamont · Bâlea"))) return;
				Report(TEXT("saved"));
				Done(TEXT("win"), TEXT("Salvamont   /   +72 lei   ·   Return ticket stamped"));
			});
		if (Trip.cheese)
			Out.Row(TEXT("Brânză de burduf"), TEXT("Unload the village delivery"), TEXT("+58 lei"), [this, Done] {
				if (!Book->Act(this, AUS_TRIP_CHEESE, 1, 0, TEXT("Cârțișoara · burduf"))) return;
				Report(TEXT("cheese"));
				Done(TEXT("stamp"), TEXT("Brânză de burduf   /   Delivered   ·   +58 lei"));
			});
		Out.Row(TEXT("Ciorbă de fasole"), TEXT("Bean soup with smoked pork · +42 health"), TEXT("7 lei"), [this, Done] {
			if (!Book->Act(this, AUS_TRIP_CHALET, 0, 0, TEXT("Ciorbă de fasole"))) return Desk->Reply(NoMoney);
			UAusterityEvents::Send(this, TEXT("player.heal"), NAME_None, 42);
			Done(TEXT("bite"), TEXT("Ciorbă cu afumătură   /   +42 health"));
		});
		Out.Row(TEXT("Ceai de afine"), TEXT("Bilberry tea · 65 s sprint boost"), TEXT("3 lei"), [this, Done] {
			if (!Book->Act(this, AUS_TRIP_CHALET, 1, 0, TEXT("Ceai de afine"))) return Desk->Reply(NoMoney);
			UAusterityEvents::Send(this, TEXT("player.warm"), NAME_None, 65);
			Done(TEXT("bite"), TEXT("Ceai de afine   /   Sprint boost · 65 s"));
		});
		Guide(Out, Trip.rescue == 1 ? TEXT("hiker") : TEXT("cableHigh"));
		Raids(Out, 2);
		Map();
	}
	else if (Which == TEXT("cableHigh") || Which == TEXT("cableLow"))
	{
		const bool bUpwards = Which == TEXT("cableLow");
		const bool bFree = Trip.rescue == 1 || Trip.rescue == 2 || (!bUpwards && Trip.free_return);
		Out.Text = bUpwards ? TEXT("„Țineți-vă de bară!” Three quarters of a minute over the valley, to the chalet by the lake.") : TEXT("„Coborâm?” The red cabin goes down to the waterfall and the Salvamont post.");
		Out.Row(bUpwards ? TEXT("Urcă la lac") : TEXT("Coboară la cascadă"), bFree ? TEXT("Your ticket is already stamped") : TEXT("46 s across the valley"), bFree ? TEXT("Gratuit") : TEXT("5 lei"), [this, bUpwards] { Board(bUpwards); });
		Guide(Out, bUpwards ? TEXT("rescue") : TEXT("chalet"));
		Map();
	}
	else if (Which == TEXT("rescue"))
	{
		Out.Text = !Trip.rescue ? TEXT("„S-a lăsat ceața pe lac.” Two hikers have missed their check-in. Take the rescue case uphill. Look for the trail sign on the north shore.")
			: Trip.rescue == 3 ? TEXT("„Sunt amândoi la cabană. Mulțumim!” Both hikers made it back to the chalet.") : TEXT("The patrol is waiting for news from the lake.");
		if (!Trip.rescue)
			Out.Row(TEXT("Trusa Salvamont"), TEXT("Carry the case · cable car included"), TEXT("+72 lei"), [this, Done] {
				if (!Book->Act(this, AUS_TRIP_RESCUE, 1)) return;
				Done(TEXT("stamp"), FString());
				AwayKit::Say(this, NAME_None, TEXT("Toma"), TEXT("O iei pe potecă de la cabană. Să-mi dai de veste când îi găsești!"), TEXT("Take the path from the chalet. Let me know when you find them!"));
				UAusterityEvents::Send(this, TEXT("map.pin"), TEXT("cableLow"), 1, Stops.FindRef(TEXT("cableLow")));
			});
		Guide(Out, TEXT("cableLow"));
		Guide(Out, TEXT("workshop"));
		Map();
	}
	else if (Which == TEXT("hiker"))
	{
		Out.Text = Trip.rescue >= 2 ? TEXT("„Încet, dar sigur.” Our friends at the chalet are waiting for us.")
			: Trip.rescue == 1 ? TEXT("„De la Toma veniți?” Ina spots the orange rescue case. Her friend is sheltering below the trail sign.") : TEXT("„Mai vine cineva?” Two hikers are waiting for the Salvamont patrol. The post is beside the waterfall.");
		if (Trip.rescue == 1)
			Out.Row(TEXT("Dă-le trusa"), TEXT("Give them the case and mark the chalet"), FString(), [this, Done] {
				if (!Book->Act(this, AUS_TRIP_RESCUE, 2)) return;
				Done(TEXT("mission"), FString());
				AwayKit::Say(this, NAME_None, TEXT("Ina"), TEXT("Bine că ne-ai găsit! Anunță-l pe Aurel la cabană, noi venim încet."), TEXT("Thank goodness you found us! Tell Aurel at the chalet, we will follow slowly."));
				UAusterityEvents::Send(this, TEXT("map.pin"), TEXT("chalet"), 1, Stops.FindRef(TEXT("chalet")));
			});
		else Guide(Out, Trip.rescue >= 2 ? TEXT("chalet") : TEXT("rescue"));
		Map();
	}
	else if (Which == TEXT("workshop"))
	{
		Out.Text = TEXT("„Avem lapte, brânză și bujii.” Leana keeps a spare toolbox and supplies the kitchen at Bâlea Lac.");
		if (!Trip.cheese)
			Out.Row(TEXT("Brânză de burduf"), TEXT("Take a delivery up to the chalet"), TEXT("+58 lei"), [this, Done] {
				if (!Book->Act(this, AUS_TRIP_CHEESE, 0)) return;
				Done(TEXT("paper"), FString());
				AwayKit::Say(this, NAME_None, TEXT("Tanti Leana"), TEXT("Să-i spui lui Aurel să-mi trimită și burdufurile goale."), TEXT("Tell Aurel to send my empty skins back too."));
				UAusterityEvents::Send(this, TEXT("map.pin"), TEXT("chalet"), 1, Stops.FindRef(TEXT("chalet")));
			});
		else Guide(Out, TEXT("chalet"), TEXT("Deliver the cheese"));
		Out.Row(TEXT("Un set de bujii"), TEXT("Leana mends the car parked outside"), TEXT("12 lei"), [this, Done] {
			UAusterityState* State = UAusterityState::Get(this);
			AActor* Car = State->Hands.Car.Get();
			if (!Car || FVector::Dist(Car->GetActorLocation(), Stops.FindRef(TEXT("workshop"))) > 2500)
			{
				Car = nullptr;
				TArray<FOverlapResult> Near;
				GetWorld()->OverlapMultiByObjectType(Near, Stops.FindRef(TEXT("workshop")), FQuat::Identity, FCollisionObjectQueryParams(ECC_Vehicle), FCollisionShape::MakeSphere(2500));
				for (const FOverlapResult& Hit : Near)
					if (Cast<IAusterityVehicle>(Hit.GetActor())) Car = Hit.GetActor();
			}
			IAusterityVehicle* Wheels = Cast<IAusterityVehicle>(Car);
			if (!Wheels) return Desk->Reply(TEXT("Park the car in front of the workshop."));
			if (State->Money() < 12) return Desk->Reply(NoMoney);
			State->AddMoney(-12, TEXT("Cârțișoara · bujii"));
			Wheels->Repair(100);
			Done(TEXT("stamp"), TEXT("Tanti Leana   /   The car is as new   ·   −12 lei"));
		});
		Guide(Out, TEXT("villageBread"));
		Guide(Out, TEXT("villagePost"));
		Raids(Out, 3);
		Map();
	}
	else if (Which == TEXT("villagePost"))
	{
		if (Trip.letter) Out.Text = FString::Printf(TEXT("„V-am pus-o la cutie.” The postcard has gone to Anica at No. 17. „%s”"), Greetings[FMath::Min(Trip.letter - 1, 3u)].Sent);
		else
		{
			Out.Text = TEXT("„Aveți adresa?” Send a postcard to Anica next door. Pick a story to tell her.");
			bool bRaced = false;
			for (const auto& Tape : Book->Tapes) bRaced |= Tape[0] != 0;
			// Only what really happened to this household.
			const bool Topics[] = { true, bRaced, Trip.rescue == 3, Trip.desks > 0 };
			for (int32 I = 0; I < 4; I++)
				if (Topics[I])
					Out.Row(Greetings[I].Title, Greetings[I].Detail, TEXT("2 lei"), [this, Done, I] {
						if (!Book->Act(this, AUS_TRIP_POSTCARD, I, 0, TEXT("P.T.T.R. · ilustrată"))) return Desk->Reply(TEXT("Two lei covers the postcard and stamp."));
						Done(TEXT("stamp"), TEXT("Drum bun, vedere!   /   Look for an answer by the noticeboard in Scara B"));
					});
		}
		Guide(Out, TEXT("villageBread"));
		Guide(Out, TEXT("workshop"));
		Map();
	}
	else if (Which == TEXT("villageBread"))
	{
		const bool bStamped = Trip.road_book & 1;
		Out.Text = bStamped ? TEXT("„Vă trec pe foaia de drum.” Floarea will take your travel slip. One village loaf uses the same coupon as the whole milk-line order at home.")
			: TEXT("„Buletinul, vă rog.” You live in București. Bring your road book stamped at the A.C.R. gate to use a coupon here.");
		if (bStamped)
			Out.Row(TEXT("O pâine cu cartofi"), TEXT("Use the Alimentara coupon · one loaf"), TEXT("4 lei"), [this, Done] {
				if (!Book->Act(this, AUS_TRIP_BREAD, 0, 0, TEXT("Cârțișoara · pâine"))) return Desk->Reply(TEXT("Check your bag and set aside four lei."));
				// The bag is the household's. Whoever keeps it puts the loaf in.
				UAusterityEvents::Send(this, TEXT("life.goods"), TEXT("bread"), 1);
				Done(TEXT("stamp"), TEXT("O pâine cu cartofi   /   −4 lei   ·   Food coupon used"));
			});
		else Guide(Out, TEXT("control"), TEXT("Collect the A.C.R. stamp"));
		Guide(Out, TEXT("villagePost"));
		Guide(Out, TEXT("workshop"));
		Map();
	}
	return Out;
}

/** The dam in miniature: four lamps to copy, three rounds. */
void AAusterityMountain::OpenLamps()
{
	if (!Panou) return;
	const AusDeskState& Now = Panou->State;
	static const TCHAR* const Names[] = { TEXT("Barajul"), TEXT("Priza de apă"), TEXT("Turbina"), TEXT("Linia de 220 kV") };
	FAwayForm Out;
	Out.Page = TEXT("panou");
	Out.Issuer = TEXT("Barajul Vidraru · Expoziție");
	Out.Title = TEXT("Macheta barajului");
	Out.Speaker = TEXT("Lidia");
	Out.Stamp = FString::Printf(TEXT("%u / 3"), FMath::Min(Now.round + 1, 3u));
	Out.Text = Now.calling ? TEXT("„Uită-te la becuri!” Watch the order.") : FString::Printf(TEXT("„Acum tu!” Repeat it: %u of %u."), Now.pointer, Now.length);
	for (int32 I = 0; I < 4; I++)
		Out.Row(Names[I], I == Now.lamp ? TEXT("● ● ●") : TEXT(""), I == Now.lamp ? TEXT("APRINS") : TEXT(""), [this, I] {
			if (!Panou || Panou->State.calling) return;
			const FAusteritySimEvents Heard = Panou->Press(I);
			for (const AusEvent& Event : Heard)
			{
				if (Event.kind != AUS_EV_RELAY_DESK) continue;
				if (uint32(Event.a) == AUS_DESK_DONE)
				{
					const int32 Pay = Event.b;
					Panou.Reset();
					Book->Act(this, AUS_TRIP_DESK, Pay, 0, TEXT("Vidraru · machetă"));
					Report(TEXT("circuitBoard"));
					AwayKit::Cue(this, TEXT("shift"));
					FAwayForm Card;
					Card.Page = TEXT("generator");
					Card.Issuer = TEXT("Barajul Vidraru · Expoziție");
					Card.Title = TEXT("Schimb încheiat");
					Card.Stamp = FString::Printf(TEXT("+%d lei"), Book->LastPay);
					Card.Text = TEXT("All three patterns matched. The next group is already at the exhibition.");
					Card.Row(TEXT("Încă o dată"), TEXT("Try the next shift"), FString(), [this] { Desk->Show(Form(TEXT("hydro"))); });
					Card.Row(TEXT("La revedere"), TEXT("Return to the dam"), FString(), [this] { Desk->Close(); });
					Desk->Show(MoveTemp(Card));
					return;
				}
				AwayKit::Cue(this, uint32(Event.a) == AUS_DESK_MISS ? TEXT("partMiss") : uint32(Event.a) == AUS_DESK_ROUND ? TEXT("stamp") : TEXT("tick"));
			}
			OpenLamps();
		}, !Now.calling);
	Out.Row(TEXT("Mai arată o dată"), TEXT("Show the pattern again"), FString(), [this] {
		if (Panou) Panou->Replay();
		OpenLamps();
	}, !Now.calling);
	Desk->Refresh(MoveTemp(Out));
}

void AAusterityMountain::Letters()
{
	const uint32 Letter = Book->Trip().letter;
	if (!Letter || Book->Trip().answered) return;
	FAwayForm Out;
	Out.Page = TEXT("reply");
	Out.Issuer = TEXT("Blocul 32 · Scara B   /   Cutia 16");
	Out.Title = TEXT("Bilet de la Anica");
	Out.Speaker = TEXT("Tanti Anica");
	Out.Text = FString::Printf(TEXT("„%s”"), Greetings[FMath::Min(Letter - 1, 3u)].Answer);
	Out.English = TEXT("A note in your letter box. She’s left your card tucked inside.");
	Out.Row(TEXT("Deschide pachețelul"), TEXT("A parcel from No. 17"), TEXT("Anica"), [this] {
		if (!Book->Act(this, AUS_TRIP_ANSWER)) return Desk->Reply(TEXT("Leave room for a pastry, then come back."));
		UAusterityEvents::Send(this, TEXT("life.goods"), TEXT("cake"), 1);
		Desk->Close();
		AwayKit::Cue(this, TEXT("paper"));
		AwayKit::Say(this, NAME_None, TEXT("Tanti Anica"), TEXT("E de la cofetăria de peste drum. Mănânc-o tu, că eu n-am voie!"), TEXT("It’s from the pastry shop across the road. You eat it, I’m not allowed!"));
		AwayKit::Toast(this, TEXT("Un pachețel   /   Amandină ×1"), 3.5f);
	});
	Out.Row(TEXT("Pune la loc"), TEXT("Keep the letters"), FString(), [this] { Desk->Close(); });
	Desk->Show(MoveTemp(Out));
}

/** The case or the cheese rides on his back until it is handed over. */
void AAusterityMountain::Carry()
{
	const ACharacter* Body = AwayKit::Walker(this);
	const TCHAR* What = Book->Trip().rescue == 1 ? TEXT("/Game/Away/Mountain/load_rescue.load_rescue") : Book->Trip().cheese ? TEXT("/Game/Away/Mountain/load_cheese.load_cheese") : nullptr;
	const bool bSeen = What && Body && Ride < 0;
	if (Load->IsVisible() != bSeen) Load->SetVisibility(bSeen);
	if (!bSeen) return;
	if (UStaticMesh* Shape = LoadObject<UStaticMesh>(nullptr, What); Load->GetStaticMesh() != Shape) Load->SetStaticMesh(Shape);
	const FRotator Turn(0, Body->GetActorRotation().Yaw, 0);
	Load->SetWorldLocationAndRotation(Body->GetActorLocation() - Turn.Vector() * 24 + FVector(0, 0, 50), Turn);
}
