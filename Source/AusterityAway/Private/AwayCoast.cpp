#include "AwayCoast.h"

#include "AusterityAxes.h"
#include "AusterityControls.h"
#include "AusterityLog.h"
#include "AwayBoard.h"
#include "AwayKit.h"
#include "Components/StaticMeshComponent.h"
#include "Core/Json.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	/** Everybody's distance, m, and the words over E. */
	struct FStop { const TCHAR *Id; double Radius; const TCHAR *Verb; };
	const FStop Counters[] = { { TEXT("seaClub"), 4.39, TEXT("Salvamar · Swimming & regatta") }, { TEXT("lakeClub"), 4.38, TEXT("Boats · Lake slalom") }, { TEXT("camp"), 5.18, TEXT("B.T.T. · Holiday desk") },
		{ TEXT("forum"), 3.64, TEXT("Hotel Forum · Check in") }, { TEXT("loudspeaker"), 4.65, TEXT("Radio Vacanța · Dedications") }, { TEXT("lostKey"), 2.66, TEXT("A brass key in the sand") },
		{ TEXT("catalin"), 3.61, TEXT("Cătălin · Meet at the Obelisk") }, { TEXT("discoteca"), 6.62, TEXT("Disco Ring · Dance") }, { TEXT("beach"), 5.21, TEXT("Join Dana · Beach volleyball") },
		{ TEXT("board"), 5.63, TEXT("Giant chess · Mate in two") } };
	/** The sand, the promenade and the lake, reference metres. */
	bool Holiday(const FVector& At)
	{
		const FVector Ref = AusterityAxes::ToRef(At);
		return Ref.X > 836 && Ref.X < 1282 && Ref.Z > 600 && Ref.Z < 1180;
	}
}

AAusterityCoast::AAusterityCoast()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Movable);
}

void AAusterityCoast::BeginPlay()
{
	Super::BeginPlay();
	Desk.Emplace(this);
	Board.Emplace(this);
	Book = FAwayBook::Of(this);
	Read();
	const auto Hidden = [this](const TCHAR* Path) {
		UStaticMeshComponent* Part = AwayKit::Mesh(*this, RootComponent, Path);
		Part->SetVisibility(false);
		return Part;
	};
	Key = Hidden(TEXT("/Game/Away/Coast/key.key"));
	Key->SetWorldLocationAndRotation(Stops.FindRef(TEXT("lostKey")) + FVector(0, 0, 3), FRotator(0, 92, 0));
	Ball = Hidden(TEXT("/Game/Away/Coast/volleyball.volleyball"));
	Mark = Hidden(TEXT("/Game/Away/Coast/ring.ring"));
	Ring = Hidden(TEXT("/Game/Away/Coast/ring.ring"));
	Glow = Ring->CreateDynamicMaterialInstance(0);
	Boat = Hidden(TEXT("/Game/Away/Coast/boat.boat"));
	for (auto& Oar : Oars) Oar = Hidden(TEXT("/Game/Away/Coast/oar.oar"));
	for (int32 I = 0; I < 2; I++)
	{
		Grips[I] = NewObject<USceneComponent>(this, I ? TEXT("GripRight") : TEXT("GripLeft"));
		Grips[I]->SetupAttachment(RootComponent);
		Grips[I]->SetMobility(EComponentMobility::Movable);
		Grips[I]->SetVisibility(false);
		Grips[I]->RegisterComponent();
	}
	for (int32 I = 0; I < 4; I++) Buoys[I] = Hidden(I % 2 ? TEXT("/Game/Away/Coast/buoy_right.buoy_right") : TEXT("/Game/Away/Coast/buoy_left.buoy_left"));
	Lamp = Hidden(TEXT("/Game/Away/Coast/lamp.lamp"));
	for (UStaticMeshComponent* Part : { Mark.Get(), Ring.Get(), Lamp.Get() }) Part->SetCastShadow(false);
	Team.SetNum(4);
	Populate();
	for (const FStop& One : Counters)
	{
		const FName Id = One.Id;
		if (!Stops.Contains(Id)) continue;
		const FString Verb = One.Verb;
		Spots.Add(AAusterityAwaySpot::Spawn(GetWorld(), Id, Stops[Id] + FVector(0, 0, 95), [this, Id, Verb] {
			if (IsBusy() || Desk->IsOpen() || (Id == TEXT("lostKey") && Book->Trip().key)) return FString();
			return Verb;
		}, [this, Id] { Open(Id); }, One.Radius * 100, 60));
	}
}

void AAusterityCoast::EndPlay(const EEndPlayReason::Type Reason)
{
	Desk.Reset();
	Board.Reset();
	Super::EndPlay(Reason);
}

void AAusterityCoast::Read()
{
	const Away::Json Anchors = Away::Json::parse(AwayKit::Read(TEXT("world/anchors.json"))), Sheet = Away::Json::parse(AwayKit::Read(TEXT("away/coast.json")));
	const auto At = [this](const Away::Json& From) {
		FVector Place = AusterityAxes::FromRef(FVector(From["x"].num(), From["y"].num(), From["z"].num()));
		Place.Z = AwayKit::Ground(*GetWorld(), Place, Place.Z, 250, 400);
		return Place;
	};
	for (const FStop& One : Counters)
		if (const Away::Json& From = Anchors["stations"][TCHAR_TO_UTF8(One.Id)]) Stops.Add(One.Id, At(From));
	Court = At(Anchors["coast"]["court"]);
	Stops.Add(TEXT("car"), At(Anchors["coast"]["car"]));
	for (const Away::Json& From : Anchors["coast"]["speakers"].items) Speakers.Add(At(From) + FVector(0, 0, 420));
	const Away::Json& Grid = Sheet["water"];
	Water.X = Grid["x"].num();
	Water.Z = Grid["z"].num();
	Water.Step = FMath::Max(0.5, Grid["step"].num(2));
	Water.W = Grid["w"].integer();
	Water.D = Grid["d"].integer();
	const std::string Raw = AwayKit::Read(TEXT("away/coast-water.bin"));
	if (Water.W > 1 && Water.D > 1 && Raw.size() == size_t(Water.W) * Water.D * 8)
	{
		Water.At.SetNumUninitialized(Water.W * Water.D * 4);
		FMemory::Memcpy(Water.At.GetData(), Raw.data(), Raw.size());
	}
	else UE_LOG(LogAusterity, Error, TEXT("The soundings of the sea are not usable"));
}

void AAusterityCoast::Tick(float Dt)
{
	Super::Tick(Dt);
	Dt = FMath::Min(Dt, 0.1f);
	Clock += Dt;
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (!bBound && Player && Player->InputComponent)
	{
		bBound = true;
		AwayKit::Hold(this, TEXT("sprint"), [this](bool bDown) { bFast = bDown; });
		AwayKit::Hold(this, TEXT("jump"), [this](bool bDown) { bHold = bDown; });
		if (UAusterityControls* Controls = UAusterityControls::Get(this))
			if (UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(Player->InputComponent))
			{
				const TWeakObjectPtr<AAusterityCoast> Self = this;
				Input->BindActionValueLambda(Controls->Action(TEXT("move")), ETriggerEvent::Triggered, [Self](const FInputActionValue& Value) { if (Self.IsValid()) Self->Stick = Value.Get<FVector2D>(); });
				Input->BindActionValueLambda(Controls->Action(TEXT("move")), ETriggerEvent::Completed, [Self](const FInputActionValue&) { if (Self.IsValid()) Self->Stick = FVector2D::ZeroVector; });
			}
		AwayKit::Bind(this, TEXT("strike"), [this] {
			if (Match) Hear(Match->Tap(false));
			else if (Swim && Swim->State.started)
			{
				const FAusteritySimEvents Out = Swim->Stroke();
				for (const AusEvent& Event : Out)
					if (Event.kind == AUS_EV_SWIM && uint32(Event.a) >= AUS_SWIM_GOOD && uint32(Event.a) <= AUS_SWIM_LATE)
					{
						Beat = uint32(Event.a) == AUS_SWIM_GOOD ? Event.b > 1 ? FString::Printf(TEXT("Bravo! ×%d"), Event.b) : FString(TEXT("Bravo!")) : uint32(Event.a) == AUS_SWIM_LATE ? TEXT("Late") : TEXT("Early");
						BeatUntil = Clock + 0.6;
					}
			}
		});
		AwayKit::Bind(this, TEXT("heavy"), [this] { if (Match) Hear(Match->Tap(true)); });
		AwayKit::Bind(this, TEXT("interact"), [this] {
			if (Match) Hear(Match->Tap(false));
			else if (Swim && Swim->State.trial != AUS_SWIM_FREE)
			{
				bGuided = !bGuided;
				AwayKit::Toast(this, bGuided ? TEXT("W   /   Follow the line of buoys") : TEXT("A D   /   Manual steering"), 1.8f);
			}
		});
		AwayKit::Bind(this, TEXT("recharge"), [this] { if (Swim && Swim->State.trial != AUS_SWIM_FREE) Launch(Swim->State.trial, Swim->State.boat != 0, bSea); });
		AwayKit::Bind(this, TEXT("cancel"), [this] {
			if (Match) Whistle();
			else if (Swim) Ashore();
		});
	}
	const AActor* Who = AwayKit::Traveller(this);
	const bool bWas = bInside;
	bInside = Who && Holiday(Who->GetActorLocation());
	Key->SetVisibility(bInside && !Book->Trip().key);
	// The rules refuse steps over 50 ms, so a slow frame becomes several.
	const int32 Slices = FMath::CeilToInt32(Dt / 0.034f);
	for (int32 I = 0; I < Slices; I++)
	{
		if (Match) Play(Dt / Slices);
		if (Study) Step(Dt / Slices);
		if (Swim) Row(Dt / Slices);
	}
	if (Dance) Step(Dt);
	if (!bInside)
	{
		if (bWas)
		{
			AwayBoard::Hide(this);
			Folk->Clear();
		}
		return;
	}
	if (!bWas) NextNotice = Clock + 9;
	Announce();
	Mingle(Dt);
	if (!IsBusy())
	{
		Wade();
		Farewell();
	}
}

void AAusterityCoast::Report(const TCHAR* Medal, int32 SoFar) const { UAusterityEvents::Send(this, TEXT("feat"), Medal, SoFar); }

// ---- Radio Vacanța ----

/** The notice of the day comes round every minute or so, and a dedication is played from the nearest pole. */
void AAusterityCoast::Announce()
{
	if (Clock < NextNotice || Dance) return;
	const UAusterityState* State = UAusterityState::Get(this);
	if (!State || State->HasPanel()) return;
	NextNotice = Clock + 74;
	const auto Radio = [this](const TCHAR* Cue, const TCHAR* Text, const TCHAR* English) { AwayKit::Say(this, Cue, TEXT("Radio Vacanța"), Text, English, 30); };
	const AusTripState& Trip = Book->Trip();
	switch (Notice++ % 3)
	{
	case 0: Radio(TEXT("summerID"), TEXT("Radio Vacanța, Costinești! Salutare, plajă!"), TEXT("Radio Vacanța, Costinești! Hello, beach!")); NextNotice = Clock + 22; break;
	case 1:
		if (Trip.key < 2) Radio(TEXT("summerLost"), TEXT("Cătălin din Brașov, te așteaptă gașca la Obelisc. Cine a găsit cheia?"), TEXT("Cătălin from Brașov, your friends are waiting at the Obelisk. Who found the key?"));
		else Radio(TEXT("summerFound"), TEXT("S-a găsit cheia! Cătălin, data viitoare o legi de slip!"), TEXT("They found the key! Cătălin, tie it to your swim trunks next time!"));
		break;
	default: Radio(TEXT("summerCourt"), TEXT("La fileu mai lipsește un om. Cine intră în joc?"), TEXT("One more player needed at the net. Who’s in?")); break;
	}
}

/** The fifth stamp closes the summer, once. */
void AAusterityCoast::Farewell()
{
	if (Desk->IsOpen() || Book->Trip().stamps < 5 || Book->Trip().summer) return;
	if (!Book->Act(this, AUS_TRIP_SUMMER, 0, 0, TEXT("Bilet la mare · complet"))) return;
	AwayKit::Cue(this, TEXT("applause"));
	AwayKit::Toast(this, TEXT("Bilet la mare   /   Five stamps complete   ·   +55 lei"), 6);
	AwayKit::Say(this, NAME_None, TEXT("Radio Vacanța"), TEXT("Tovarășul Ilie are biletul complet. Ne vedem la anul!"), TEXT("Comrade Ilie has a full pass. See you next year!"));
}

void AAusterityCoast::Sleep(float Hour)
{
	if (!Book->Act(this, AUS_TRIP_ROOM, 0, 0, TEXT("Hotel Forum · cazare"))) return Desk->Reply(TEXT("You need 12 lei or a B.T.T. pass."));
	Desk->Close();
	UAusterityEvents::Send(this, TEXT("sky.hour"), NAME_None, Hour);
	UAusterityEvents::Send(this, TEXT("player.heal"), NAME_None, 100);
	UAusterityEvents::Send(this, TEXT("player.warm"), NAME_None, 60);
	AwayKit::Fade(this, 1, 0, 1.4f);
	AwayKit::Cue(this, TEXT("door"));
	AwayKit::Toast(this, FString::Printf(TEXT("Forum   /   %02d:%02d   ·   Full health & a minute of sprint"), int32(Hour), int32(FMath::Frac(Hour) * 60)), 4);
}

/** The blue Dacia with the luggage rack waits by the holiday desk. */
void AAusterityCoast::Fetch()
{
	const FVector At = Stops.FindRef(TEXT("car"));
	FHitResult Hit;
	if (GetWorld()->SweepSingleByObjectType(Hit, At + FVector(0, 0, 130), At + FVector(0, 0, 131), FQuat::Identity, FCollisionObjectQueryParams(ECC_Vehicle), FCollisionShape::MakeSphere(160)))
		return Desk->Reply(TEXT("There is a car in its place. Move it and try again."));
	AActor* Car = AwayDesk::Car(GetWorld(), 29, At, 0);
	if (!Car) return Desk->Reply(TEXT("The Dacia is out today."));
	UAusterityEvents::Send(this, TEXT("map.pin"), TEXT("car"), 1, At);
	Desk->Close();
	AwayKit::Toast(this, TEXT("Dacia 1310 TX   /   In the lane by the B.T.T. desk"), 4);
}

// ---- Papers ----

void AAusterityCoast::Guide(FAwayForm& To, FName Which, const TCHAR* Title, const FString& Detail, const FString& Badge)
{
	To.Row(Title, Detail, Badge, [this, Which] {
		UAusterityEvents::Send(this, TEXT("map.pin"), Which, 1, Stops.FindRef(Which));
		Desk->Close();
	});
}

void AAusterityCoast::Open(FName Which)
{
	const UAusterityState* State = UAusterityState::Get(this);
	if (IsBusy() || (State && (State->HasPanel() || State->bPlayerLocked)) || AwayKit::IsDriving(this)) return;
	Desk->Show(Form(Which));
}

FAwayForm AAusterityCoast::Form(FName Which)
{
	const AusTripState& Trip = Book->Trip();
	const int32 Fee = FAwayBook::Shifts(this) ? 28 : 62;
	FAwayForm Out;
	Out.Page = Which == TEXT("camp") ? TEXT("camp") : Which.ToString();
	const auto Programme = [&] { Out.Row(TEXT("Programul taberei"), TEXT("Find the beach, hotel and late shows"), FString::Printf(TEXT("%u / 5"), Trip.stamps), [this] { Desk->Show(Form(TEXT("holiday"))); }); };
	const auto Bed = [&] { Guide(Out, TEXT("forum"), TEXT("Hotel Forum"), TEXT("Rest until sunrise, noon or the evening dance")); };
	const auto Net = [&] { Guide(Out, TEXT("beach"), TEXT("Volei pe plajă"), TEXT("Play a doubles match with Dana"), Trip.volley_wins ? TEXT("Won") : TEXT("GPS")); };
	const auto Club = [&] { Guide(Out, TEXT("discoteca"), TEXT("Disco Ring"), TEXT("Dance to Ora de bronz"), Trip.dance ? FString::Printf(TEXT("%u%%"), Trip.dance) : TEXT("GPS")); };
	const auto Lost = [&] {
		if (Trip.key == 1) Guide(Out, TEXT("catalin"), TEXT("Camera 208"), TEXT("Bring the key to Cătălin at the Obelisk"));
		else if (!Trip.key) Guide(Out, TEXT("lostKey"), TEXT("Cheia din nisip"), TEXT("Look north, opposite the wreck of the Evangelia"));
		else Guide(Out, TEXT("loudspeaker"), TEXT("Radio Vacanța"), TEXT("Ask Gelu for a dedication · 1 leu"));
	};
	const auto Car = [&] { Out.Row(TEXT("Dacia 1310 TX"), TEXT("Call the blue car with the luggage rack"), TEXT("B.T.T."), [this] { Fetch(); }); };
	if (Which == TEXT("camp"))
	{
		Out.Issuer = TEXT("Biroul de Turism pentru Tineret");
		Out.Title = Trip.pass ? TEXT("Bun venit la mare!") : TEXT("Bilet la mare");
		Out.Speaker = TEXT("Nadia");
		Out.Text = Trip.pass ? TEXT("„Cu biletul ăsta vă cazați la Forum.” Show your pass at the hotel. Ask me for the blue Dacia any time.")
			: Fee == 28 ? TEXT("„De la uzină? Vă trec la sindicat.” Your pay slip cuts the fare. A room, entry to Ring and the blue Dacia all summer.")
			: TEXT("„Cu sindicatul sau pe cont propriu?” A pass covers Hotel Forum, Disco Ring and the blue Dacia. Work a factory shift for a discount.");
		Out.Stamp = Trip.pass ? TEXT("B.T.T.") : TEXT("");
		if (Trip.pass) Bed();
		else
			Out.Row(Fee == 28 ? TEXT("Bilet prin sindicat") : TEXT("Pe cont propriu"), Fee == 28 ? TEXT("Union rate · reduced from 62 lei") : TEXT("Buy the summer pass · 28 lei after a shift"), FString::Printf(TEXT("%d lei"), Fee), [this] {
				if (!Book->Act(this, AUS_TRIP_PASS, 0, 0, TEXT("B.T.T. · Costinești"))) return Desk->Reply(TEXT("Not enough lei. A paid shift at 23 August brings the price down to 28 lei."));
				AwayKit::Cue(this, TEXT("till"));
				Desk->Show(Form(TEXT("camp")));
				Desk->Reply(TEXT("Paid · Your room and Dacia are covered."), true);
			});
		Programme();
		Net();
		if (Trip.key == 1) Lost();
		else Guide(Out, TEXT("loudspeaker"), TEXT("Radio Vacanța"), TEXT("Hear the lost property notice"));
		if (Trip.pass) Car();
	}
	else if (Which == TEXT("holiday"))
	{
		Out.Issuer = TEXT("Costinești · August 1989");
		Out.Title = TEXT("Bilet la mare");
		Out.Stamp = FString::Printf(TEXT("%u / 5"), Trip.stamps);
		Out.Text = TEXT("Stay at Forum, find the lost key, beat the beach team, solve three diagrams and score 65% at Ring.");
		if (Trip.pass) Car();
		else Guide(Out, TEXT("camp"), TEXT("Biroul B.T.T."), TEXT("Room, club and a Dacia"), FString::Printf(TEXT("%d lei"), Fee));
		Bed();
		Net();
		if (Trip.key) Lost();
		else Guide(Out, TEXT("loudspeaker"), TEXT("Anunț la radio"), TEXT("A room key is missing. Talk to Gelu."));
		Guide(Out, TEXT("board"), TEXT("Șah la lac"), TEXT("Three problems in the lakeside garden"), FString::Printf(TEXT("%d / 3"), FMath::CountBits64(uint64(Trip.mates))));
		Club();
		Guide(Out, TEXT("seaClub"), TEXT("Salvamar"), TEXT("Swim, race or row to the wreck"), Trip.trials[AUS_SWIM_SCHOOL] && Trip.trials[AUS_SWIM_REGATTA] ? TEXT("Stamped") : TEXT("GPS"));
		Guide(Out, TEXT("lakeClub"), TEXT("Baza nautică"), TEXT("Try the slalom on the lagoon"), Trip.trials[AUS_SWIM_LAGOON] ? TEXT("Stamped") : TEXT("GPS"));
	}
	else if (Which == TEXT("forum"))
	{
		Out.Issuer = TEXT("Costinești · Recepție");
		Out.Title = TEXT("Hotel Forum");
		Out.Speaker = TEXT("Silvia");
		Out.Text = Trip.pass ? TEXT("„V-am păstrat camera cu vedere la mare.” Rest as long as you like on your B.T.T. pass.") : TEXT("„Mai avem o cameră.” A bed costs 12 lei. A holiday pass covers every stay.");
		const FString Pay = Trip.pass ? TEXT("Included") : TEXT("12 lei");
		Out.Row(TEXT("Răsăritul"), TEXT("06:15 · Sunrise by the wreck"), Pay, [this] { Sleep(6.25f); });
		Out.Row(TEXT("La plajă"), TEXT("11:30 · A clear morning on the sand"), Pay, [this] { Sleep(11.5f); });
		Out.Row(TEXT("Seară de dans"), TEXT("20:15 · In time for Disco Ring"), Pay, [this] { Sleep(20.25f); });
		Programme();
	}
	else if (Which == TEXT("loudspeaker"))
	{
		Out.Issuer = TEXT("Radio Vacanța · Stație de amplificare");
		Out.Title = TEXT("La microfon");
		Out.Speaker = TEXT("Gelu");
		Out.Text = Trip.key == 2 ? TEXT("„Ați auzit? Și-a găsit cheia!” One leu for a dedication. Stand by a speaker and listen for your request.")
			: Trip.key == 1 ? TEXT("„Ai găsit-o? E la Obelisc, cu gașca.” Take it to Cătălin from Brașov.") : TEXT("„Cătălin din Brașov a pierdut cheia.” He last had it by the shipwreck. Look for the wooden tag on the sand.");
		if (Trip.key < 2) Lost();
		Out.Row(TEXT("O dedicație pentru Dana"), TEXT("Play “Ultimul tren spre mare” for your teammate"), TEXT("1 leu"), [this] {
			if (!Book->Act(this, AUS_TRIP_DEDICATION, 0, 0, TEXT("Radio Vacanța · dedicație"))) return Desk->Reply(TEXT("You need 1 leu for a request."));
			Desk->Close();
			AwayKit::Toast(this, TEXT("For Dana   /   Listen to the loudspeaker"), 4);
			AwayKit::Say(this, TEXT("summerDana"), TEXT("Radio Vacanța"), TEXT("Pentru Dana, de la băiatul cu chitara albastră. Ultimul tren spre mare!"), TEXT("For Dana, from the boy with the blue guitar. Last Train to the Sea!"), 50);
			// The song itself comes from the pole nearest to him, for as long as it lasts.
			const AActor* Who = AwayKit::Traveller(this);
			const FVector* Pole = Algo::MinElementBy(Speakers, [Who](const FVector& At) { return Who ? FVector::DistSquared(At, Who->GetActorLocation()) : 0.0; });
			// Audio looks at an actor once, when it appears, so the horn comes with its tag after Gelu has spoken.
			FTimerHandle Later;
			if (Pole)
				GetWorldTimerManager().SetTimer(Later, FTimerDelegate::CreateWeakLambda(this, [this, At = *Pole] {
					AActor* Horn = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform(At));
					if (!Horn) return;
					Horn->Tags.Add(TEXT("Audio:relay"));
					USceneComponent* Point = NewObject<USceneComponent>(Horn);
					Horn->SetRootComponent(Point);
					Point->RegisterComponent();
					Horn->SetActorLocation(At);
					Horn->SetLifeSpan(88);
				}), 5, false);
			NextNotice = Clock + 110;
		});
		Net();
		Programme();
	}
	else if (Which == TEXT("lostKey"))
	{
		Out.Issuer = TEXT("Hotel Forum · 208");
		Out.Title = TEXT("Cheia lui Cătălin");
		Out.Text = TEXT("Sun-bleached wood, a brass key and a room number. The tag is still warm from the sand.");
		Out.Row(TEXT("Ia cheia"), TEXT("Pick it up and find Cătălin by the Obelisk"), FString(), [this] {
			if (!Book->Act(this, AUS_TRIP_KEY)) return;
			Desk->Close();
			AwayKit::Cue(this, TEXT("key"));
			AwayKit::Toast(this, TEXT("Forum 208   /   Meet Cătălin at the Obelisk"), 4);
			UAusterityEvents::Send(this, TEXT("map.pin"), TEXT("catalin"), 1, Stops.FindRef(TEXT("catalin")));
		});
	}
	else if (Which == TEXT("catalin"))
	{
		Out.Issuer = TEXT("La Obelisc · Brașov");
		Out.Title = TEXT("Camera 208");
		Out.Speaker = TEXT("Cătălin");
		Out.Text = Trip.key == 2 ? TEXT("„Să trăiești! Eu o căutam în mare.” Thanks for saving my deposit. We’re heading to Ring tonight.")
			: Trip.key == 1 ? TEXT("„Asta e! Două sute opt!” That’s the one. I thought I’d have to sleep on the beach.")
			: TEXT("„Am scotocit nisipul toată ziua.” I had it with me this morning, opposite the wreck. Room 208. Can you look?");
		if (Trip.key == 1)
			Out.Row(TEXT("Poftim cheia"), TEXT("Give Cătălin his key"), TEXT("+24 lei"), [this] {
				if (!Book->Act(this, AUS_TRIP_KEY_BACK, 0, 0, TEXT("Cheia de la 208"))) return;
				Report(TEXT("forumKey"));
				AwayKit::Cue(this, TEXT("delivered"));
				Desk->Show(Form(TEXT("catalin")));
				Desk->Reply(TEXT("Key returned   /   +24 lei"), true);
			});
		else Lost();
		Club();
		Programme();
	}
	else if (Which == TEXT("discoteca"))
	{
		Out.Issuer = TEXT("Disco Ring · 128 BPM");
		Out.Title = TEXT("Ora de bronz");
		Out.Text = TEXT("Follow the arrows on the beat with WASD or the cursor keys. Eight beats to warm up. Reach 65% to win 32 lei once.");
		Out.Row(TEXT("La dans!"), TEXT("30 seconds · watch the lit square"), Trip.pass ? TEXT("B.T.T.") : TEXT("3 lei"), [this] {
			if (!Book->Act(this, AUS_TRIP_DISCO, 0, 0, TEXT("Disco Ring"))) return Desk->Reply(TEXT("Entry is 3 lei. A B.T.T. pass covers it."));
			const float Hour = UAusterityState::Get(this)->Clock;
			if (!((Hour >= 13 && Hour < 15) || (Hour >= 18 && Hour < 22))) UAusterityEvents::Send(this, TEXT("sky.hour"), NAME_None, 20.25);
			ShowDance();
		});
		Programme();
	}
	else if (Which == TEXT("board"))
	{
		Out.Issuer = TEXT("Șah în aer liber · Alb la mutare");
		Out.Title = TEXT("Șah pe malul lacului");
		Out.Text = TEXT("Mate as White. Choose a piece, then a lit square. H gives a hint. Each diagram pays 12 lei on the first solution.");
		static const TCHAR* const Titles[] = { TEXT("1 · Last rank"), TEXT("2 · The knight’s reach"), TEXT("3 · The last train") };
		for (int32 I = 0; I < 3; I++)
			Out.Row(Titles[I], I == 2 ? TEXT("Mate in 2") : TEXT("Mate in 1"), Trip.mates >> I & 1 ? TEXT("Solved") : TEXT("+12 lei"), [this, I] {
				Study.Emplace(I);
				ShowBoard();
			});
	}
	else if (Which == TEXT("beach"))
	{
		Out.Issuer = TEXT("Cupa B.T.T. · 2 × 2");
		Out.Title = TEXT("Volei pe plajă");
		Out.Text = TEXT("Dana covers the right. Move with WASD or let Ilie chase the ball. Tap J to play it, then V for a spike on Dana’s set. First to five wins.");
		Out.Row(TEXT("Hai, Ilie!"), TEXT("Play with Dana against Ana and Mircea"), Trip.volley_wins ? TEXT("Rematch") : TEXT("+45 lei"), [this] { Serve(); });
		Programme();
	}
	else
	{
		const bool bAtSea = Which == TEXT("seaClub");
		Out.Issuer = bAtSea ? TEXT("Salvamar · Costinești") : TEXT("B.T.T. · Sporturi nautice");
		Out.Speaker = bAtSea ? TEXT("Romică") : TEXT("Corina");
		Out.Title = bAtSea ? TEXT("Bucurie, turism, tinerețe") : TEXT("Bărci de agrement");
		Out.Text = FString(bAtSea ? TEXT("„Ai grijă la geamanduri!” Swim, row or race round the wreck.") : TEXT("„În jurul bărcilor cu pânze.” Weave between the sailboats."))
			+ (Trip.pass ? TEXT(" Your B.T.T. pass covers the boat.") : TEXT(" Boat hire is 3 lei. The trials are free."));
		Out.Row(bAtSea ? TEXT("Până la epavă") : TEXT("O plimbare pe lac"), TEXT("Free rowing · W to row, A and D to turn"), Trip.pass ? TEXT("B.T.T.") : TEXT("3 lei"), [this, bAtSea] {
			if (!Book->Act(this, AUS_TRIP_BOAT, 0, 0, TEXT("Barcă cu rame"))) return Desk->Reply(TEXT("Boat hire is 3 lei. The trials are free."));
			Launch(AUS_SWIM_FREE, true, bAtSea);
		});
		struct FTrial { uint32 Id; const TCHAR* Name; int32 Marks, Pay; uint32 Gold; };
		static const FTrial School = { AUS_SWIM_SCHOOL, TEXT("Școala de înot"), 6, 22, 3500 }, Lagoon = { AUS_SWIM_LAGOON, TEXT("Slalom pe lac"), 12, 35, 4800 }, Regatta = { AUS_SWIM_REGATTA, TEXT("Regata Costinești"), 14, 72, 10400 };
		const auto Course = [&](const FTrial& One) {
			const uint32 Best = Trip.trials[One.Id];
			Out.Row(One.Name, FString::Printf(TEXT("%d buoys · %s"), One.Marks, *(Best ? TEXT("Best ") + AwayDesk::Clock(Best) : TEXT("Gold at ") + AwayDesk::Clock(One.Gold))), Best ? Best <= One.Gold ? FString(TEXT("Aur")) : FString(TEXT("Stamped")) : FString::Printf(TEXT("+%d lei"), One.Pay),
				[this, Id = One.Id, bAtSea] { Launch(Id, Id != AUS_SWIM_SCHOOL, bAtSea); });
		};
		if (bAtSea)
		{
			Course(Regatta);
			Course(School);
			Guide(Out, TEXT("lakeClub"), TEXT("Baza de pe lac"), TEXT("Find the lagoon slalom"));
		}
		else
		{
			Course(Lagoon);
			Guide(Out, TEXT("seaClub"), TEXT("La Salvamar"), TEXT("Find the sea regatta and swimming school"));
		}
		Programme();
	}
	return Out;
}

/** What the match, the diagram or the dance came to. */
void AAusterityCoast::Done(const TCHAR* Again, const FString& Title, const FString& Text, const FString& Stamp, bool bWon)
{
	FAwayForm Out;
	Out.Page = TEXT("verdict");
	Out.Issuer = TEXT("Costinești · B.T.T.");
	Out.Title = Title;
	Out.Text = Text;
	Out.Stamp = Stamp;
	const FName Which = Again;
	Out.Row(Which == TEXT("board") ? TEXT("Altă problemă") : TEXT("Încă o dată"), Which == TEXT("board") ? TEXT("Choose another diagram") : TEXT("Play again"), FString(), [this, Which] { Desk->Show(Form(Which)); });
	Out.Row(TEXT("Pe plajă"), TEXT("Back to the beach"), FString(), [this] { Desk->Close(); });
	Out.Row(TEXT("Programul taberei"), TEXT("What else is on?"), FString(), [this] { Desk->Show(Form(TEXT("holiday"))); });
	AwayKit::Cue(this, bWon ? TEXT("applause") : TEXT("paper"));
	Desk->Show(MoveTemp(Out));
}
