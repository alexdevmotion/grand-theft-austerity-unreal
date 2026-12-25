#include "StoryCity.h"

#include "AusterityAxes.h"
#include "AusterityData.h"
#include "AusterityEvents.h"
#include "AusterityInterfaces.h"
#include "AusterityStory.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "StoryJson.h"
#include "StoryRules.h"
#include "StoryWorld.h"

using StoryJson::Child;
using StoryJson::Number;
using StoryJson::String;

namespace
{
	FVector At(double X, double Y, double Z) { return AusterityAxes::FromRef(X, Y, Z); }
	/** Models look towards the original's +z. */
	FRotator Facing(double RefYaw) { return FRotator(0, RefYaw, 0); }
	double Kmh(const AActor* Car) { return Car ? Car->GetVelocity().Size2D() * 0.036 : 0; }
	constexpr double Near = 90;
}

AAusterityCity::AAusterityCity()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.1f;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

double AAusterityCity::Value(const TCHAR* Group, const TCHAR* Field) const
{
	const TSharedPtr<FJsonObject> From = Child(*Data, Group);
	return From ? Number(*From, Field) : 0;
}

void AAusterityCity::Tell(const TCHAR* Line)
{
	const TSharedPtr<FJsonObject> Lines = Child(*Data, TEXT("lines"));
	const TSharedPtr<FJsonObject> Json = Lines ? Child(*Lines, Line) : nullptr;
	if (!Json) return;
	FAusterityLine Said;
	Said.Speaker = String(*Json, TEXT("speaker"));
	Said.Text = String(*Json, TEXT("text"));
	Said.English = String(*Json, TEXT("english"));
	if (Body.IsValid() && !Body->IsHidden() && Said.Speaker == TEXT("Nea Costel")) Said.SpeakerActor = Body.Get();
	UAusterityState::Get(this)->Say(Said);
}

bool AAusterityCity::IsBroadcasting() const { return Now == AUS_STAGE_TOWER || Now == AUS_STAGE_HOLD; }

int32 AAusterityCity::PocketMoney() const { return IsDark() ? FMath::RoundToInt32(Value(TEXT("cut"), TEXT("pocket"))) : 0; }

void AAusterityCity::BeginPlay()
{
	Super::BeginPlay();
	Data = AusterityData::Load(TEXT("story/city.json"));
	if (!Data) Data = MakeShared<FJsonObject>();
	if (const TSharedPtr<FJsonObject> Neighbour = Child(*Data, TEXT("neighbour")))
	{
		if (const TSharedPtr<FJsonObject> Spot = Child(*Neighbour, TEXT("at"))) Pick = FStoryPlaces::Pose(*Spot);
		if (const TSharedPtr<FJsonObject> Spot = Child(*Neighbour, TEXT("home"))) Home = FStoryPlaces::Pose(*Spot);
		HomeReach = Number(*Neighbour, TEXT("homeReach"), 70);
	}
	if (const TSharedPtr<FJsonObject> Stairs = Child(*Data, TEXT("stair")))
		for (const TSharedPtr<FJsonObject>& Spot : StoryJson::Children(*Stairs, TEXT("ends")))
		{
			Ends.Add(FStoryPlaces::Pose(*Spot));
			Doors.Add(Number(*Spot, TEXT("door")));
		}
	const TSharedPtr<FJsonObject> Cut = Child(*Data, TEXT("cut"));
	if (const TSharedPtr<FJsonObject> Spot = Cut ? Child(*Cut, TEXT("fuse")) : nullptr) FuseAt = At(Number(*Spot, TEXT("x")), Number(*Spot, TEXT("y")), Number(*Spot, TEXT("z")));

	const auto Free = [this] { return !StoryWorld::IsDriving(this) && !UAusterityState::Get(this)->HasPanel(); };
	const auto Add = [this](const TCHAR* Id, const FVector& Where, float Reach, TFunction<FString()> Prompt, TFunction<void()> Use) {
		AAusterityStoryPoint* Point = AAusterityStoryPoint::Spawn(GetWorld(), Id, Where, MoveTemp(Prompt), MoveTemp(Use));
		Point->Reach = Reach;
		Point->Priority = 45;
		Points.Add(Point);
	};
	Add(TEXT("city.neighbour"), Pick.At + FVector(0, 0, 110), 260,
		[this, Free] { return Free() && Now == AUS_STAGE_TOWER && Passenger == ERide::Waiting && Body.IsValid() ? FString(TEXT("Nea Costel needs a lift to the TV tower")) : FString(); }, [this] { Ask(); });
	for (int32 I = 0; I < Ends.Num(); I++)
		Add(I ? TEXT("city.yard") : TEXT("city.stair"), Ends[I].At + FVector(0, 0, 110), 230,
			[this, Free, I] {
				if (!Free() || !IsBroadcasting() || Rest > 0) return FString();
				if (Passenger == ERide::Home) return FString(I ? TEXT("Back through Costel’s staircase") : TEXT("Cut through Costel’s staircase to the yard"));
				return FString::Printf(TEXT("Give the administrator %d lei to cut through"), FMath::RoundToInt32(Value(TEXT("stair"), TEXT("fee"))));
			},
			[this, I] { CutThrough(I); });
	Add(TEXT("city.fuse"), FuseAt, 200,
		[this, Free] { return Free() && IsDark() && (Now == AUS_STAGE_GATE || Now == AUS_STAGE_LIFT) ? FString(TEXT("Put the fuse back. The whole street will see you")) : FString(); }, [this] { PutFuseBack(); });
}

void AAusterityCity::Enter(uint32 Stage, bool bFresh)
{
	Now = Stage;
	if (bFresh && Stage == AUS_STAGE_GATE) CutIn = Value(TEXT("cut"), TEXT("after"));
	if (Stage != AUS_STAGE_GATE && Stage != AUS_STAGE_LIFT)
	{
		CutIn = -1;
		if (IsDark()) SetPower(true);
	}
	// He has found another way home by now.
	if (Stage > AUS_STAGE_HOLD && Passenger != ERide::Home)
	{
		if (Passenger == ERide::Seated) StepOut();
		Passenger = ERide::Gone;
	}
}

// ---- The neighbour ----

void AAusterityCity::Ask()
{
	if (Passenger != ERide::Waiting) return;
	Passenger = ERide::Asked;
	Boarding = 0;
	Tell(TEXT("ask"));
	if (IAusterityPerson* Person = Cast<IAusterityPerson>(Body.Get()))
	{
		Person->LookAt(StoryWorld::Player(this));
		Person->PlayGesture(TEXT("talk"), 3);
	}
	UAusterityEvents::Send(this, TEXT("story.city"), TEXT("asked"), 0, Pick.At, Body.Get());
}

void AAusterityCity::TickRide(float Seconds)
{
	AActor* Car = UAusterityState::Get(this)->PlayerVehicle.Get();
	IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(Car);
	if (Passenger == ERide::Asked && Body.IsValid())
	{
		if (!Wheel || Kmh(Car) > 4 || FVector::Dist2D(Car->GetActorLocation(), Body->GetActorLocation()) > 1800)
		{
			Boarding = 0;
			return;
		}
		FVector Door = Wheel->DoorStand(1).GetLocation();
		Door.Z = StoryActors::Ground(GetWorld(), Door, { Car }).Get(Door.Z);
		const double Away = FVector::Dist2D(Body->GetActorLocation(), Door) / 100;
		Boarding += Seconds;
		// He is not left behind by a lamp post.
		if (Away > 0.8 && Boarding < 14)
		{
			if (IAusterityPerson* Person = Cast<IAusterityPerson>(Body.Get())) Person->WalkTo(Door, false);
			return;
		}
		Body->SetActorHiddenInGame(true);
		Body->SetActorEnableCollision(false);
		Body->SetActorTickEnabled(false);
		Riding = Car;
		Passenger = ERide::Seated;
		UAusterityEvents::Send(this, TEXT("action"), TEXT("doorShut"), 1, Door, Car);
		UAusterityEvents::Send(this, TEXT("story.city"), TEXT("seated"), 0, Door, Car);
		Tell(TEXT("seated"));
	}
	else if (Passenger == ERide::Seated)
	{
		const FVector Here = StoryWorld::Where(this);
		if (!Riding.IsValid()) Passenger = ERide::Gone;
		else if (FVector::Dist2D(Riding->GetActorLocation(), Home.At) < HomeReach * 100 && Kmh(Riding.Get()) < 3)
		{
			StepOut();
			Passenger = ERide::Home;
			Tell(TEXT("home"));
			StoryWorld::Toast(this, TEXT("Nea Costel   /   The green door by the TV tower is open for you"), 5);
			UAusterityEvents::Send(this, TEXT("story.city"), TEXT("home"), 1, Home.At);
			if (UAusterityStory* Story = UAusterityStory::Get(this)) Story->SaveSoon();
		}
		else if (FVector::Dist2D(Riding->GetActorLocation(), Here) > 4500)
		{
			// Left alone in a car: he knows the tram.
			StepOut();
			Passenger = ERide::Gone;
			Tell(TEXT("gone"));
			UAusterityEvents::Send(this, TEXT("story.city"), TEXT("gone"), 0);
		}
	}
}

void AAusterityCity::StepOut()
{
	if (const IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(Riding.Get()); Wheel && Body.IsValid())
	{
		FVector Door = Wheel->DoorStand(1).GetLocation();
		Door.Z = StoryActors::Ground(GetWorld(), Door, { Riding.Get() }).Get(Door.Z);
		Body->SetActorEnableCollision(true);
		Body->SetActorLocation(Door + FVector(0, 0, Body->GetSimpleCollisionHalfHeight()), false, nullptr, ETeleportType::TeleportPhysics);
		Body->SetActorHiddenInGame(false);
		Body->SetActorTickEnabled(true);
		if (IAusterityPerson* Person = Cast<IAusterityPerson>(Body.Get())) Person->WalkTo(StoryWorld::Footing(this, Ends.Num() ? Ends[0].At : Door), false);
	}
	Riding.Reset();
}

// ---- The staircase ----

void AAusterityCity::CutThrough(int32 End)
{
	if (!IsBroadcasting() || Rest > 0 || !Ends.IsValidIndex(1 - End)) return;
	const bool bFriend = Passenger == ERide::Home;
	const int32 Fee = FMath::RoundToInt32(Value(TEXT("stair"), TEXT("fee")));
	UAusterityState* State = UAusterityState::Get(this);
	if (!bFriend)
	{
		if (State->Money() < Fee) return StoryWorld::Toast(this, FString::Printf(TEXT("The administrator wants %d lei. You have %d"), Fee, State->Money()));
		State->AddMoney(-Fee, TEXT("Administrator · fond de rulment"));
	}
	Crossed++;
	Rest = Value(TEXT("stair"), TEXT("rest"));
	const FStoryPose& Out = Ends[1 - End];
	StoryWorld::Cue(this, TEXT("door"));
	StoryWorld::Fade(this, 1.6f);
	StoryWorld::PutOnFoot(this, StoryWorld::Footing(this, Out.At), Out.Yaw);
	// They saw him go in. Nobody saw him come out.
	UAusterityEvents::Send(this, TEXT("pursuit.calm"), NAME_None, Value(TEXT("stair"), TEXT("calm")));
	UAusterityEvents::Send(this, TEXT("story.city"), TEXT("through"), Crossed, Out.At);
	Tell(!bFriend ? TEXT("paid") : Crossed > 1 ? TEXT("again") : TEXT("through"));
}

// ---- The power ----

void AAusterityCity::SetPower(bool bOn)
{
	if (bOn != IsDark()) return;
	Dark = bOn ? 0 : Value(TEXT("cut"), TEXT("seconds"));
	CutIn = -1;
	UAusterityEvents::Send(this, TEXT("life.blackout"), NAME_None, bOn ? 0 : 1);
	UAusterityEvents::Send(this, TEXT("story.city"), bOn ? TEXT("power") : TEXT("cut"), Dark);
	Light(!bOn);
	SayIn = 5;
	Pending = bOn ? TEXT("back") : TEXT("cut");
}

void AAusterityCity::PutFuseBack()
{
	if (!IsDark()) return;
	SetPower(true);
	SayIn = -1;
	StoryWorld::Cue(this, TEXT("key"));
	Tell(TEXT("fuse"));
	UAusterityState::Get(this)->AddHeat(1);
}

void AAusterityCity::Climb(TFunction<void()> Then)
{
	if (Climbing > 0) return;
	Climbing = Value(TEXT("cut"), TEXT("climb"));
	Upstairs = MoveTemp(Then);
	UAusterityState::Get(this)->bPlayerLocked = true;
	StoryWorld::Fade(this, Climbing + 1);
	StoryWorld::Cue(this, TEXT("door"));
	Tell(TEXT("stairs"));
	UAusterityEvents::Send(this, TEXT("story.city"), TEXT("stairs"), 1);
}

/** Candles at the windows round the tower and the Ministry. */
void AAusterityCity::Light(bool bOn)
{
	if (Candles.IsValid()) Candles->Destroy();
	Candles = nullptr;
	if (!bOn) return;
	FActorSpawnParameters Parameters;
	Parameters.Owner = this;
	AAusterityStoryProp* Prop = GetWorld()->SpawnActor<AAusterityStoryProp>(FVector::ZeroVector, FRotator::ZeroRotator, Parameters);
	if (!Prop) return;
	Candles = Prop;
	int32 Index = 0;
	for (const TSharedPtr<FJsonObject>& Window : StoryJson::Children(*Data, TEXT("windows")))
	{
		const FVector Where = At(Number(*Window, TEXT("x")), Number(*Window, TEXT("y")), Number(*Window, TEXT("z")));
		const FRotator Turn = Facing(Number(*Window, TEXT("yaw")));
		Prop->Model(Index % 2 ? TEXT("CandleWindowB") : TEXT("CandleWindowA"), Where, Turn);
		if (Index++ % 2 == 0) Prop->Glow(Where + Turn.RotateVector(At(0, 0, 0.6)), FLinearColor(1, 0.62f, 0.28f), 2.5f, 520);
	}
}

void AAusterityCity::Dress()
{
	const FVector Here = StoryWorld::Where(this);
	FActorSpawnParameters Parameters;
	Parameters.Owner = this;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const auto Close = [&Here](const FVector& Where) { return FVector::Dist2D(Here, Where) < Near * 100; };
	const bool bWaits = Now == AUS_STAGE_TOWER && (Passenger == ERide::Waiting || Passenger == ERide::Asked);
	if (bWaits && !Body.IsValid() && Close(Pick.At) && StoryActors::Ground(GetWorld(), Pick.At))
	{
		const TSharedPtr<FJsonObject> Neighbour = Child(*Data, TEXT("neighbour"));
		FStoryPose Stand = Pick;
		Stand.At = StoryWorld::Footing(this, Pick.At);
		Body = StoryActors::SpawnPerson(GetWorld(), TEXT("costel"), Stand.Transform(), String(*Neighbour, TEXT("outfit")), FMath::RoundToInt32(Number(*Neighbour, TEXT("seed"))), TEXT("wait"));
		const TSharedPtr<FJsonObject> Lent = Child(*Neighbour, TEXT("car"));
		const TSharedPtr<FJsonObject> Spot = Lent ? Child(*Lent, TEXT("at")) : nullptr;
		if (Spot && !bLent)
		{
			bLent = true;
			Trabant = StoryWorld::SpawnCar(this, FMath::RoundToInt32(Number(*Lent, TEXT("style"))), FStoryPlaces::Pose(*Spot).Transform());
		}
	}
	else if (!bWaits && Passenger != ERide::Seated && Body.IsValid() && !Close(Body->GetActorLocation())) Body->Destroy();

	for (int32 I = 0; I < Ends.Num() && I < 2; I++)
	{
		const FVector Wall(Ends[I].At.X, Ends[I].At.Y, 0);
		const bool bNear = IsBroadcasting() && Close(Wall);
		if (bNear && !DoorProps[I].IsValid())
		{
			const FVector Ref = AusterityAxes::ToRef(Ends[I].At);
			const TOptional<double> Ground = StoryActors::Ground(GetWorld(), Ends[I].At);
			if (!Ground) continue;
			FVector Where = At(Ref.X, 0, Doors[I]);
			Where.Z = *Ground;
			AAusterityStoryProp* Prop = GetWorld()->SpawnActor<AAusterityStoryProp>(Where, Facing(I ? 0 : 180), Parameters);
			if (!Prop) continue;
			DoorProps[I] = Prop;
			Prop->Model(TEXT("StairDoor"));
			Prop->Glow(At(0, 2.5, 0.5), FLinearColor(0.7f, 1, 0.75f), 3, 420);
		}
		else if (!bNear && DoorProps[I].IsValid()) DoorProps[I]->Destroy();
	}

	const bool bFuse = (Now == AUS_STAGE_GATE || Now == AUS_STAGE_LIFT) && Close(FuseAt);
	if (bFuse && !FuseBox.IsValid())
	{
		if (AAusterityStoryProp* Prop = GetWorld()->SpawnActor<AAusterityStoryProp>(FuseAt, Facing(-90), Parameters))
		{
			FuseBox = Prop;
			Prop->Model(TEXT("FuseBox"));
			Prop->Glow(At(0, 0.35, 0.4), FLinearColor(1, 0.25f, 0.15f), 0.8f, 180);
		}
	}
	else if (!bFuse && FuseBox.IsValid()) FuseBox->Destroy();
}

void AAusterityCity::Tick(float Seconds)
{
	Super::Tick(Seconds);
	if (!Data) return;
	Rest = FMath::Max(0.f, Rest - Seconds);
	TickRide(Seconds);
	Dress();
	const UAusterityStory* Story = UAusterityStory::Get(this);
	if (CutIn > 0 && (CutIn -= Seconds) <= 0) SetPower(false);
	else if (Dark > 0 && (Dark -= Seconds) <= 0)
	{
		Dark = 0.01f;
		SetPower(true);
	}
	// After whoever is talking has finished.
	if (SayIn > 0 && (SayIn = FMath::Max(0.f, SayIn - Seconds)) <= 0)
	{
		if (Story && Story->MayTalk()) Tell(*Pending);
		else SayIn = 2;
	}
	if (Climbing > 0 && (Climbing -= Seconds) <= 0)
	{
		UAusterityState::Get(this)->bPlayerLocked = false;
		const TFunction<void()> Then = MoveTemp(Upstairs);
		Upstairs = nullptr;
		if (Then) Then();
	}
}

TSharedRef<FJsonObject> AAusterityCity::Save() const
{
	// On his way to the car or in it he counts as waiting: the drive starts again where he stands.
	const TCHAR* Ride = Passenger == ERide::Home ? TEXT("home") : Passenger == ERide::Gone ? TEXT("gone") : TEXT("waiting");
	return StoryJson::Make({ { TEXT("ride"), Ride }, { TEXT("crossed"), Crossed }, { TEXT("lent"), bLent && (Passenger == ERide::Home || Passenger == ERide::Gone) }, { TEXT("dark"), CutIn > 0 ? Value(TEXT("cut"), TEXT("seconds")) : Dark } });
}

void AAusterityCity::Load(const FJsonObject& Saved)
{
	const FString Kept = String(Saved, TEXT("ride"));
	Passenger = Kept == TEXT("home") ? ERide::Home : Kept == TEXT("gone") ? ERide::Gone : ERide::Waiting;
	Crossed = FMath::Clamp(FMath::RoundToInt32(Number(Saved, TEXT("crossed"))), 0, 9999);
	bLent = Passenger != ERide::Waiting && StoryJson::Flag(Saved, TEXT("lent"));
	const float Left = FMath::Clamp(Number(Saved, TEXT("dark")), 0.0, Value(TEXT("cut"), TEXT("seconds")));
	if (Left > 1)
	{
		SetPower(false);
		Dark = Left;
		SayIn = -1;
	}
}

void AAusterityCity::EndPlay(const EEndPlayReason::Type Reason)
{
	if (IsDark()) UAusterityEvents::Send(this, TEXT("life.blackout"), NAME_None, 0);
	Dark = 0;
	for (const TWeakObjectPtr<AAusterityStoryProp>& Prop : { Candles, FuseBox, DoorProps[0], DoorProps[1] })
		if (Prop.IsValid()) Prop->Destroy();
	if (Body.IsValid()) Body->Destroy();
	// His Trabant goes home with him, unless Ilie is in it.
	if (Trabant.IsValid() && Trabant != UAusterityState::Get(this)->PlayerVehicle) Trabant->Destroy();
	for (AAusterityStoryPoint* Point : Points)
		if (Point) Point->Destroy();
	Points.Reset();
	Super::EndPlay(Reason);
}
