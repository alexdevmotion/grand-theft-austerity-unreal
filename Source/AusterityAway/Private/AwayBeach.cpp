// Who is on the sand in August: guests on towels, the clerks of the resort, dancers at Ring, and thirteen beach balls.
#include "AusterityAxes.h"
#include "AwayCoast.h"
#include "AwayKit.h"
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/Json.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	const TCHAR* const Names[] = { TEXT("Luiza"), TEXT("Mihai"), TEXT("Geta"), TEXT("Gică"), TEXT("Nela"), TEXT("Costel"), TEXT("Cami"), TEXT("Florin"), TEXT("Lili"), TEXT("Dinu"), TEXT("Corina"), TEXT("Sandu"),
		TEXT("Anca"), TEXT("Dorel"), TEXT("Tina"), TEXT("Tavi"), TEXT("Lenuța"), TEXT("Radu"), TEXT("Alina"), TEXT("Marcel"), TEXT("Monica"), TEXT("Vali"), TEXT("Gabi"), TEXT("Paul"), TEXT("Ica"), TEXT("Mitică"),
		TEXT("Carmen"), TEXT("Marius"), TEXT("Oana"), TEXT("Nelu"), TEXT("Rodica") };
	/** What they talk about, and the place it leads to. */
	struct FHint { const TCHAR *Id, *Title, *Detail, *Line; };
	const FHint Hints[] = {
		{ TEXT("beach"), TEXT("La fileu"), TEXT("Join Dana for a doubles match"), TEXT("Suntem trei la volei. Pe hârtie suntem patru. Dumneata ești ăla de pe hârtie?") },
		{ TEXT("seaClub"), TEXT("La Salvamar"), TEXT("Race out to the wreck"), TEXT("Până la geamandură e voie. După geamandură trebuie să declari că te întorci.") },
		{ TEXT("board"), TEXT("La șah"), TEXT("Solve three puzzles by the lake"), TEXT("Am dat mat în două mutări. M-au pus să refac partida. Era planul pe cinci.") },
		{ TEXT("camp"), TEXT("La B.T.T."), TEXT("Get a summer pass and a Dacia"), TEXT("Cu sindicatul e mai ieftin. Dacă te întreabă, am venit cu toții în aceeași Dacie.") },
		{ TEXT("discoteca"), TEXT("La Ring"), TEXT("Find the open-air disco"), TEXT("Au zis să dansăm pe rând, să nu consumăm toți curent deodată.") },
		{ TEXT("forum"), TEXT("La Forum"), TEXT("Get a room and recover your health"), TEXT("Am cerut cameră cu vedere la mare. Mi-au dat o vedere cu marea.") },
		{ TEXT("loudspeaker"), TEXT("La Radio Vacanța"), TEXT("Send a dedication over the loudspeakers"), TEXT("Am cerut o dedicație pentru soacră-mea. Mi-au zis să vin cu ea în original.") },
		{ TEXT("lakeClub"), TEXT("La bărci"), TEXT("Slalom through the gates on the lake"), TEXT("Barca e a statului. Dacă o întorci cu fundul în sus, paguba e a ta.") },
	};
	/** Beside the middle of the floor, reference metres, and the turn from facing away from the sea. */
	const double Dancers[][3] = { { -2.31, -0.534, 0.114 }, { 2.25, -0.46, -0.13 }, { -4.32, 0.2, 0.624 }, { 4.12, -0.2, -0.63 }, { -1.218, -2.61, 0.3 }, { 1.317, -2.51, -0.14 }, { -3.61, -2.99, 0.471 }, { 3.55, -3.22, -0.44 }, { -3.82, 3.83, -1.62 }, { 3.44, 4.35, 1.28 } };
	/** Behind the counters, by the anchor's name. */
	struct FClerk { const TCHAR *At, *Who; };
	const FClerk Clerks[] = { { TEXT("clerk"), TEXT("vera") }, { TEXT("porter"), TEXT("mioara") }, { TEXT("dj"), TEXT("doru") }, { TEXT("sailor"), TEXT("worker") }, { TEXT("cox"), TEXT("ana") }, { TEXT("friend"), TEXT("commuter") } };
	constexpr float BallSize = 24;
	const FLinearColor Paints[] = { { 1, 0.16f, 0.08f }, { 0.1f, 0.35f, 1 }, { 1, 0.75f, 0.05f }, { 0.12f, 0.8f, 0.3f } };
}

bool AAusterityCoast::RingOpen() const
{
	const UAusterityState* State = UAusterityState::Get(this);
	const float Hour = State ? State->Clock : 0;
	return (Hour > 17.88f && Hour < 22.02f) || (Hour >= 13 && Hour <= 15.04f);
}

void AAusterityCoast::Populate()
{
	const Away::Json Anchors = Away::Json::parse(AwayKit::Read(TEXT("world/anchors.json"))), Sheet = Away::Json::parse(AwayKit::Read(TEXT("away/coast.json")));
	const Away::Json& Shore89 = Anchors["coast"];
	const auto Where = [](const Away::Json& At) { return AusterityAxes::FromRef(FVector(At["x"].num(), At["y"].num(), At["z"].num())); };
	Folk.Emplace(this);
	for (const FClerk& One : Clerks)
		if (const Away::Json& At = Shore89[TCHAR_TO_UTF8(One.At)])
		{
			FAwayFolk::FOne Who;
			Who.Who = One.Who;
			Who.At = Where(At);
			Who.Yaw = AusterityAxes::YawFromRef(At["yaw"].num());
			Folk->Add(MoveTemp(Who));
		}
	const FVector Floor = Where(Shore89["dance"]);
	int32 Number = 0;
	for (const auto& One : Dancers)
	{
		FAwayFolk::FOne Who;
		Who.Who = *FString::Printf(TEXT("crowd-%d"), Number++);
		Who.At = Floor + AusterityAxes::FromRef(FVector(One[0], 0, One[1]));
		Who.Yaw = AusterityAxes::YawFromRef(PI + One[2]);
		Who.Gestures = { TEXT("cheer"), TEXT("clap"), TEXT("laugh"), TEXT("wave") };
		Who.Every = 2.4f;
		Who.When = [this] { return RingOpen(); };
		Folk->Add(MoveTemp(Who));
	}
	for (const Away::Json& From : Sheet["guests"].items)
	{
		const Away::Json& Home = From["home"];
		const bool bTowel = From["towel"].num() != 0;
		const int32 Seed = From["seed"].integer();
		FAwayFolk::FOne Who;
		Who.Who = *FString::Printf(TEXT("crowd-%d"), Seed % 10);
		Who.At = Where(Home);
		Who.Yaw = AusterityAxes::YawFromRef(Home["yaw"].num() + (bTowel ? PI : 0));
		Who.bLying = bTowel;
		if (!bTowel) Who.Gestures = { TEXT("talk"), TEXT("talk_calm"), TEXT("laugh"), TEXT("explain"), TEXT("nod"), TEXT("point") };
		Guests.Add({ Folk->Add(MoveTemp(Who)), Names[Seed % UE_ARRAY_COUNT(Names)] });
	}
	for (const Away::Json& From : Sheet["balls"].items) Pitches.Add(Where(From));
	Balls.SetNum(Pitches.Num());
	Chat = AAusterityAwaySpot::Spawn(GetWorld(), TEXT("plaja"), FVector(0, 0, -1e6), [this] {
		if (IsBusy() || Desk->IsOpen()) return FString();
		return AtBall != INDEX_NONE ? FString(TEXT("Kick the beach ball")) : Beside != INDEX_NONE ? TEXT("Talk to ") + Guests[Beside].Name : FString();
	}, [this] {
		if (AtBall != INDEX_NONE) Kick(AtBall);
		else if (Beside != INDEX_NONE && !IsBusy()) Desk->Show(Talk(Beside));
	}, 260, 40);
}

void AAusterityCoast::Mingle(float Dt)
{
	const AActor* Who = AwayKit::Traveller(this);
	if (!Who) return;
	const FVector Eye = Who->GetActorLocation();
	Folk->Tick(Eye, Clock);
	// Dana, Mircea and Ana wait at the net for a fourth, across and along the court as the original placed them.
	static const double Places[][3] = { {}, { 2.52, 4.15, 0.16 }, { -2.18, -4.54, PI + 0.14 }, { 1.75, -3.96, PI - 0.24 } };
	if (!Match && FVector::Dist2D(Court, Eye) < 5500)
		for (int32 I = 1; I < 4; I++)
			if (!Team[I])
			{
				Team[I] = AwayKit::Person(GetWorld(), Mates[I], TEXT("Stand"), OnCourt(Places[I][0], Places[I][1]), AusterityAxes::YawFromRef(Places[I][2]));
				break;
			}

	for (int32 I = 0; I < Balls.Num(); I++)
	{
		USphereComponent* One = Balls[I];
		const FVector At = One ? One->GetComponentLocation() : Pitches[I];
		const double Off = FVector::Dist2D(At, Eye);
		// One that drifts out to sea is back on its pitch when he returns.
		if (One && (Off > 6600 || At.Z < Pitches[I].Z - 400))
		{
			One->DestroyComponent();
			Balls[I] = nullptr;
			continue;
		}
		if (One || FVector::Dist2D(Pitches[I], Eye) > 5200) continue;
		One = NewObject<USphereComponent>(this);
		One->InitSphereRadius(BallSize);
		One->SetMobility(EComponentMobility::Movable);
		One->SetWorldLocation(Pitches[I] + FVector(0, 0, BallSize + 4));
		One->SetCollisionProfileName(TEXT("PhysicsActor"));
		One->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		One->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		One->SetCanEverAffectNavigation(false);
		One->RegisterComponent();
		One->SetMassOverrideInKg(NAME_None, 0.4f);
		One->SetLinearDamping(0.45f);
		One->SetAngularDamping(0.8f);
		One->SetSimulatePhysics(true);
		UStaticMeshComponent* Skin = AwayKit::Mesh(*this, One, TEXT("/Game/Away/Coast/volleyball.volleyball"));
		Skin->SetRelativeScale3D(FVector(BallSize / 10.5));
		if (UMaterialInstanceDynamic* Paint = Skin->CreateDynamicMaterialInstance(0)) Paint->SetVectorParameterValue(TEXT("Tint"), Paints[I % UE_ARRAY_COUNT(Paints)]);
		Balls[I] = One;
	}

	Beside = AtBall = INDEX_NONE;
	const ACharacter* Body = AwayKit::Walker(this);
	if (!Body || IsBusy()) return Chat->SetActorLocation(FVector(0, 0, -1e6)), void();
	const FVector Feet = AwayKit::Feet(*Body);
	double Best = 123;
	for (int32 I = 0; I < Balls.Num(); I++)
	{
		if (!Balls[I]) continue;
		const FVector Off = Balls[I]->GetComponentLocation() - Feet;
		const double Range = Off.Size2D();
		if (Range > 160 || Off.Z > 110) continue;
		// Walked into, it rolls ahead of the shoe.
		if (const double Pace = Body->GetVelocity().Size2D(); Range < BallSize + 30 && Pace > 40 && (Off.GetSafeNormal2D() | Body->GetVelocity().GetSafeNormal2D()) > 0)
			if (Balls[I]->GetPhysicsLinearVelocity().Size2D() < Pace) Balls[I]->SetPhysicsLinearVelocity(Off.GetSafeNormal2D() * Pace * 1.35 + FVector(0, 0, 60));
		if (Range < Best) { Best = Range; AtBall = I; }
	}
	Best = 255;
	for (int32 I = 0; I < Guests.Num() && AtBall == INDEX_NONE; I++)
	{
		const AActor* Somebody = (*Folk)[Guests[I].Folk].Body.Get();
		const IAusterityPerson* Person = Cast<IAusterityPerson>(Somebody);
		if (!Person || Person->IsDown()) continue;
		if (const double Range = FVector::Dist2D(Somebody->GetActorLocation(), Feet); Range < Best) { Best = Range; Beside = I; }
	}
	Chat->SetActorLocation(AtBall != INDEX_NONE ? Balls[AtBall]->GetComponentLocation() : Beside != INDEX_NONE ? (*Folk)[Guests[Beside].Folk].At + FVector(0, 0, 60) : FVector(0, 0, -1e6));
}

void AAusterityCoast::Kick(int32 Which)
{
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (!Balls.IsValidIndex(Which) || !Balls[Which] || !Player) return;
	if (IAusterityPerson* Person = Cast<IAusterityPerson>(AwayKit::Walker(this))) Person->PlayGesture(TEXT("kick"), 0.5f);
	Balls[Which]->SetPhysicsLinearVelocity(FRotator(0, Player->GetControlRotation().Yaw, 0).Vector() * 1080 + FVector(0, 0, 415));
	Balls[Which]->SetPhysicsAngularVelocityInDegrees(FVector(260, 410, 90));
	AwayKit::Action(this, TEXT("serveBall"), 0.8f, Balls[Which]->GetComponentLocation());
}

FAwayForm AAusterityCoast::Talk(int32 Which)
{
	const FHint& Hint = Hints[Which % UE_ARRAY_COUNT(Hints)];
	FAwayForm Out;
	Out.Page = TEXT("plaja");
	Out.Issuer = TEXT("Costinești · Plaja Tineretului");
	Out.Title = TEXT("De vorbă pe plajă");
	Out.Speaker = Guests[Which].Name;
	Out.Text = FString::Printf(TEXT("„%s”"), Hint.Line);
	Guide(Out, Hint.Id, Hint.Title, Hint.Detail);
	if (!Book->Trip().key) Guide(Out, TEXT("lostKey"), TEXT("Cheia de la 208"), TEXT("Look in the sand opposite the wreck"));
	else if (Book->Trip().key == 1) Guide(Out, TEXT("catalin"), TEXT("La Obelisc"), TEXT("Return the key to Cătălin"));
	Out.Row(TEXT("Pe plajă"), TEXT("Back to the beach"), FString(), [this] { Desk->Close(); });
	return Out;
}
