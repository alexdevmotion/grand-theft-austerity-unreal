#include "AusterityPlan.h"

#include "Algo/AnyOf.h"
#include "AusterityAxes.h"
#include "AusterityControls.h"
#include "AusterityEvents.h"
#include "AusterityInterfaces.h"
#include "AusterityLife.h"
#include "AusterityLog.h"
#include "AusterityNight.h"
#include "AusteritySave.h"
#include "AusterityStory.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "EnhancedInputComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "LifeData.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "StoryActors.h"

using StoryJson::Child;
using StoryJson::Children;
using StoryJson::Number;
using StoryJson::String;

namespace
{
	using EShape = AAusterityStoryProp::EShape;
	const TCHAR* const SaveSection = TEXT("plan");
	const FLinearColor Cyan(0.02f, 0.75f, 0.85f), Yellow(0.95f, 0.6f, 0.02f), Red(0.6f, 0.03f, 0.03f), Green(0.05f, 0.8f, 0.3f);
	/** Who sits in the taxi, in the order of the stops. */
	const FName Riders[] = { TEXT("mioara"), TEXT("doru"), TEXT("ana") };
	constexpr int32 FinalReel = 9;
	constexpr double ReelLength = 14.3, RepeatFee = 8;

	FVector Flat(const FJsonObject& Json) { return AusterityAxes::FromRefGround(Number(Json, TEXT("x")), Number(Json, TEXT("z"))); }
	/** The car the menu lends for each job. */
	int32 Suggested(FName Job)
	{
		static const TMap<FName, int32> Styles = { { TEXT("press"), 8 }, { TEXT("power"), 15 }, { TEXT("video"), 20 }, { TEXT("taxi"), 13 }, { TEXT("rally"), 21 } };
		return Styles.FindRef(Job);
	}

	/** The outside of a real car in one glowing colour, without weight or shadow. */
	AAusterityStoryProp* MakeGhost(UWorld* World, int32 Style)
	{
		AAusterityStoryProp* Ghost = World->SpawnActor<AAusterityStoryProp>();
		// Borrowed high above the city, where nothing meets it.
		AActor* Real = StoryActors::SpawnCar(World, Style, FTransform(FVector(0, 0, 60000)));
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Story/M_Story.M_Story"));
		const auto Coat = [&](const FLinearColor& Colour, float Glow) {
			UMaterialInstanceDynamic* Paint = UMaterialInstanceDynamic::Create(Base, Ghost);
			Paint->SetVectorParameterValue(TEXT("Color"), Colour);
			Paint->SetScalarParameterValue(TEXT("Glow"), Glow);
			Paint->SetScalarParameterValue(TEXT("Wear"), 0);
			return Paint;
		};
		if (Ghost && Real && Base)
		{
			UMaterialInstanceDynamic* const Pale = Coat(FLinearColor(0.3f, 0.8f, 0.9f), 1.4f);
			UMaterialInstanceDynamic* const Dark = Coat(FLinearColor(0.02f, 0.14f, 0.2f), 0.7f);
			static const TCHAR* const Inside[] = { TEXT("Interior"), TEXT("Dashboard"), TEXT("Seat"), TEXT("Pedal"), TEXT("Needle"), TEXT("SteeringWheel"), TEXT("GearLever"), TEXT("Handbrake"), TEXT("Pendant") };
			static const TCHAR* const Shaded[] = { TEXT("Glass"), TEXT("Windscreen"), TEXT("RearScreen"), TEXT("Tyre") };
			TInlineComponentArray<UStaticMeshComponent*> Parts(Real);
			for (const UStaticMeshComponent* Part : Parts)
			{
				const FString Name = Part->GetName();
				const auto Is = [&Name](const TCHAR* Word) { return Name.StartsWith(Word); };
				if (!Part->GetStaticMesh() || !Part->IsVisible() || Algo::AnyOf(Inside, Is)) continue;
				UStaticMeshComponent* Copy = NewObject<UStaticMeshComponent>(Ghost);
				Copy->SetupAttachment(Ghost->GetRootComponent());
				Copy->SetStaticMesh(Part->GetStaticMesh());
				Copy->SetRelativeTransform(Part->GetComponentTransform().GetRelativeTransform(Real->GetActorTransform()));
				Copy->SetCollisionProfileName(TEXT("NoCollision"));
				Copy->SetCastShadow(false);
				for (int32 Slot = 0; Slot < Copy->GetNumMaterials(); Slot++) Copy->SetMaterial(Slot, Algo::AnyOf(Shaded, Is) ? Dark : Pale);
				Copy->RegisterComponent();
				Ghost->AddInstanceComponent(Copy);
			}
		}
		if (Real) Real->Destroy();
		return Ghost;
	}
}

UAusterityPlan* UAusterityPlan::Get(const UObject* Context)
{
	const UWorld* World = Context ? Context->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UAusterityPlan>() : nullptr;
}

TStatId UAusterityPlan::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UAusterityPlan, STATGROUP_Tickables); }
UAusterityLife* UAusterityPlan::Life() const { return UAusterityLife::Get(this); }
UAusterityStory* UAusterityPlan::Story() const { return UAusterityStory::Get(this); }
void UAusterityPlan::Toast(const FString& Text, float Seconds) const { StoryWorld::Toast(this, Text, Seconds); }
void UAusterityPlan::Cue(const TCHAR* Id) const { StoryWorld::Cue(this, Id); }
void UAusterityPlan::Say(const FString& SpeakerAndText) const { State()->Say(FLifeData::Get().Line(SpeakerAndText)); }
double UAusterityPlan::Metres(const FVector& To) const { return FVector::Dist2D(StoryWorld::Where(this), To) / 100; }

double UAusterityPlan::Speed() const
{
	const IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(State()->PlayerVehicle.Get());
	return Wheel ? FMath::Abs(Wheel->VehicleStatus().SpeedKmh) / 3.6 : 0;
}

// ---- Sessions ----

void UAusterityPlan::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	UAusterityEvents* Events = UAusterityEvents::Get(this);
	if (!World.IsGameWorld() || !Events || !State()) return;
	Read();
	for (const TCHAR* Name : { TEXT("plan.track"), TEXT("plan.cancel") }) Events->On(Name).AddUObject(this, &UAusterityPlan::OnTrack);
	Events->On(TEXT("vehicle.horn")).AddUObject(this, &UAusterityPlan::OnHorn);
	State()->OnPanelAction.AddUObject(this, &UAusterityPlan::OnPanelAction);
	Life()->OnGame.Add([this](FName For, const FLifeGame& Done) {
		if (For == TEXT("job:press")) Finish(TEXT("press"), static_cast<const FLifePress&>(Done).Score());
		else if (For == TEXT("job:power")) Finish(TEXT("power"), static_cast<const FLifeSwitchboard&>(Done).Moves);
	});
}

void UAusterityPlan::Deinitialize()
{
	if (UAusterityEvents* Events = UAusterityEvents::Get(this))
		for (const TCHAR* Name : { TEXT("plan.track"), TEXT("plan.cancel"), TEXT("vehicle.horn") }) Events->On(Name).RemoveAll(this);
	if (UAusterityState* Shared = State()) Shared->OnPanelAction.RemoveAll(this);
	Super::Deinitialize();
}

void UAusterityPlan::Read()
{
	const FJsonObject& Root = *FLifeData::Get().Root;
	for (const TSharedPtr<FJsonObject>& Json : Children(Root, TEXT("jobs")))
	{
		FJob& Next = Jobs.AddDefaulted_GetRef();
		Next.Id = FName(String(*Json, TEXT("id")));
		Next.Name = String(*Json, TEXT("name"));
		Next.Start = String(*Json, TEXT("start"));
		Next.Scrap = String(*Json, TEXT("scrap"));
		Next.Said = String(*Json, TEXT("said"));
		Next.Label = String(*Json, TEXT("label"));
		Next.Office = FStoryPlaces::Pose(*Json);
		Next.Goal = FStoryPlaces::Pose(*Child(*Json, TEXT("goal")));
		Next.bCar = StoryJson::Flag(*Json, TEXT("car"));
		Next.Fee = Number(*Json, TEXT("fee"));
		Next.Limit = Number(*Json, TEXT("limit"));
		for (const TSharedPtr<FJsonObject>& Point : Children(*Json, TEXT("route"))) Next.Route.Add(Flat(*Point));
	}
	const auto ReadTape = [](const FJsonObject& Json) {
		FTape Out;
		Out.Number = Number(Json, TEXT("n"));
		Out.Label = String(Json, TEXT("label"));
		Out.Clue = String(Json, TEXT("clue"));
		Out.Voice = String(Json, TEXT("voice"));
		Out.Transcript = String(Json, TEXT("transcript"));
		Out.English = String(Json, TEXT("english"));
		Out.At = FStoryPlaces::Pose(Json);
		if (const TSharedPtr<FJsonObject> Circle = Child(Json, TEXT("near"))) Out.Near = Flat(*Circle);
		return Out;
	};
	for (const TSharedPtr<FJsonObject>& Json : Children(Root, TEXT("tapes"))) Tapes.Add(ReadTape(*Json));
	Zero = ReadTape(*Child(Root, TEXT("coda")));
	for (const TSharedPtr<FJsonObject>& Json : Children(Root, TEXT("fares")))
		Stops.Add({ Flat(*Child(*Json, TEXT("at"))), Flat(*Child(*Json, TEXT("stand"))), String(*Json, TEXT("line")) });
	for (const TSharedPtr<FJsonValue>& Value : Root.GetArrayField(TEXT("rallySplits"))) Splits.Add(Value->AsNumber());
	Projector = FStoryPlaces::Pose(*Child(Root, TEXT("projector")));
	Booth = FStoryPlaces::Pose(*Child(Root, TEXT("booth")));
	for (const FStoryPose& Point : FStoryPlaces::Get().List(TEXT("race"))) Race.Add(Point.At);
	const TArray<TSharedPtr<FJsonObject>> Counters = Children(Root, TEXT("windows"));
	for (int32 I = 0; I < FMath::Min(2, Counters.Num()); I++) Windows[I] = FStoryPlaces::Pose(*Counters[I]);
}

void UAusterityPlan::Open(bool bCity)
{
	EndReveal();
	Cancel();
	Track(NAME_None);
	Quick = NAME_None;
	if (Lent.IsValid()) Lent->Destroy();
	if (!bCity) return Clear();

	const UAusteritySave* Save = UAusteritySave::Get(this);
	const TSharedPtr<FJsonObject> Saved = Save ? Save->Section(EAusteritySlot::Profile, SaveSection) : nullptr;
	Archive.Load(Saved ? Child(*Saved, TEXT("archive")) : nullptr);
	File = Saved ? FMath::Clamp(FMath::RoundToInt32(Number(*Saved, TEXT("file"))), 0, 3) : 0;
	Circuit = Saved ? FMath::Clamp(Number(*Saved, TEXT("circuit")), 0.0, 1e4) : 0;
	SavedRevision = Archive.Revision;
	Build();
	if (Archive.HasRadio()) UAusterityEvents::Send(this, TEXT("radio"), TEXT("pirate"), 1);
}

void UAusterityPlan::SaveProfile()
{
	UAusteritySave* Save = UAusteritySave::Get(this);
	if (!Save) return;
	SavedRevision = Archive.Revision;
	Save->SetSection(EAusteritySlot::Profile, SaveSection,
		StoryJson::Make({ { TEXT("archive"), Archive.Save() }, { TEXT("file"), File }, { TEXT("circuit"), Circuit } }));
	if (!Save->Flush(EAusteritySlot::Profile)) UE_LOG(LogAusterity, Error, TEXT("The archive was not written"));
}

bool UAusterityPlan::QuickStart(FName Id)
{
	const FJob* At = Job(Id);
	if (!At) return false;
	Story()->Stop();
	if (Lent.IsValid()) Lent->Destroy();
	Quick = Id;
	RetryUntil = 0;
	// The start line faces north at the Video Club and east everywhere else.
	const float Heading = Id == TEXT("video") ? 0 : 90;
	FStoryPose Hero = At->Goal, Kerb = At->Goal;
	Hero.Yaw = At->Office.Yaw;
	Kerb.Yaw = Heading;
	if (!At->bCar) Kerb = { At->Office.At + AusterityAxes::FromRef(5.7, 0, 6), 180 };
	// Another car may have been picked in the garage.
	const FURL& Url = GetWorld()->URL;
	const TCHAR* Picked = Id == FName(Url.GetOption(TEXT("Outing="), TEXT(""))) ? Url.GetOption(TEXT("Style="), nullptr) : nullptr;
	Life()->Visit(Hero, Kerb, Picked && At->bCar ? FMath::Clamp(FCString::Atoi(Picked), 0, 31) : Suggested(Id), At->bCar, [this, Id](AActor* Vehicle) {
		Lent = Vehicle;
		Track(Id);
	});
	return true;
}

// ---- What stands in the street ----

void UAusterityPlan::Build()
{
	Clear();
	bOpen = true;
	UWorld* World = GetWorld();
	const auto Point = [&](FName Id, const FVector& At, double Reach, int32 Priority, TFunction<FString()> Prompt, TFunction<void()> Use) {
		AAusterityStoryPoint* Made = AAusterityStoryPoint::Spawn(World, Id, At, [this, Prompt] { return StoryWorld::IsDriving(this) || IsBusy() ? FString() : Prompt(); }, MoveTemp(Use));
		Made->Reach = Reach;
		Made->Priority = Priority;
		Set.Add(Made);
	};
	for (const FJob& Each : Jobs)
	{
		const FName Id = Each.Id;
		Point(FName(TEXT("job:") + Id.ToString()), Each.Goal.At + FVector(0, 0, 105), Each.bCar ? 300 : 255, Each.bCar ? 5 : 25,
			// The two desks are games of București '89, which is asleep when the title's garage opens the city.
			[this, Id] { return !Job(Id)->bCar && Life()->Mode() == UAusterityLife::EMode::Off ? FString() : FString(Archive.Has(Id) ? TEXT("Replay ") : TEXT("")) + Job(Id)->Name + (Job(Id)->bCar ? TEXT(" · Bring a car") : TEXT("")); }, [this, Id] { if (!Life()->IsArriving()) Begin(Id); });
	}
	for (const FTape& Each : Tapes)
	{
		const int32 N = Each.Number;
		AAusterityStoryProp* Crate = World->SpawnActor<AAusterityStoryProp>(Each.At.At, FRotator(0, Each.At.Yaw, 0));
		Crate->Part(EShape::Box, FVector(0, 0, 20), FVector(38, 46, 40), FLinearColor(0.32f, 0.2f, 0.09f), FRotator::ZeroRotator, true);
		Crate->Part(EShape::Box, FVector(0, 0, 33), FVector(39, 47, 5), FLinearColor(0.2f, 0.12f, 0.05f));
		// A television with a cassette on top.
		Crate->Part(EShape::Box, FVector(-2, 0, 58), FVector(32, 40, 34), FLinearColor(0.03f, 0.03f, 0.035f));
		AAusterityStoryProp::Shine(Crate->Part(EShape::Box, FVector(-19, -3, 59), FVector(2, 28, 24), Cyan), Cyan * 0.5f, 3);
		Crate->Part(EShape::Box, FVector(0, 0, 77), FVector(11, 19, 3), FLinearColor(0.04f, 0.04f, 0.04f));
		Crate->Part(EShape::Box, FVector(0, 0, 78.6), FVector(8, 15, 0.4), FLinearColor(0.8f, 0.76f, 0.62f));
		Crate->Sign(Each.Label, FVector(-20.5, 0, 40), 180, 6, FColor(244, 223, 170));
		Crates.Add(N, Crate);
		Point(FName(TEXT("tape"), N), Each.At.At + FVector(0, 0, 74), 235, 22,
			[this, N] { return FString::Printf(TEXT("%s lost tape 0%d"), Archive.Has(FPlanArchive::Tape(N)) ? TEXT("Replay") : TEXT("Play"), N); }, [this, N] { PlayTape(N); });
	}
	Point(TEXT("cinema"), Booth.At + FVector(0, 0, 110), 265, 22,
		[this] { return FString(!Archive.Tapes() ? TEXT("Cinema Popular  ·  Bring a tape") : LastTape ? TEXT("Select another reel") : TEXT("Cinema Popular  ·  Start the projector")); }, [this] { Screen(); });
	const TArray<TSharedPtr<FJsonObject>> Counters = Children(*FLifeData::Get().Root, TEXT("windows"));
	for (int32 I = 0; I < Counters.Num(); I++)
	{
		TArray<FString> Verbs;
		Counters[I]->TryGetStringArrayField(TEXT("prompts"), Verbs);
		Point(FName(TEXT("window"), I + 1), Windows[I].At + FVector(0, 0, 120), 206, 24,
			[this, Verbs] { return Verbs.IsValidIndex(File) ? Verbs[File] : FString(); }, [this, I] { Stamp(I); });
	}
}

void UAusterityPlan::Clear()
{
	HideGates();
	ResetCab();
	for (AActor* Each : Set)
		if (Each) Each->Destroy();
	for (const auto& Each : Crates)
		if (Each.Value) Each.Value->Destroy();
	Set.Reset();
	Crates.Reset();
	bOpen = false;
}

/** Two posts, a banner and light. A bay is painted on the road instead. */
void UAusterityPlan::ShowGate(const FVector& At, const FVector& Next, const FString& Label, const FLinearColor& Colour, bool bBay)
{
	const FVector Along = (Next - At).GetSafeNormal2D();
	const float Yaw = Along.IsNearlyZero() ? 0 : Along.Rotation().Yaw;
	FVector Ground = At;
	Ground.Z = StoryActors::Ground(GetWorld(), At).Get(At.Z);
	AAusterityStoryProp* Gate = GetWorld()->SpawnActor<AAusterityStoryProp>(Ground, FRotator(0, Yaw, 0));
	if (bBay)
	{
		for (const double Side : { -130.0, 130.0 }) AAusterityStoryProp::Shine(Gate->Part(EShape::Box, FVector(0, Side, 1.5), FVector(640, 14, 2), Colour), Colour, 2);
		for (const double End : { -320.0, 320.0 }) AAusterityStoryProp::Shine(Gate->Part(EShape::Box, FVector(End, 0, 1.5), FVector(14, 274, 2), Colour), Colour, 2);
		Gate->Sign(Label, FVector(0, 0, 3), 0, 60, Colour.ToFColor(true))->SetRelativeRotation(FRotator(90, 180, 0));
		Gate->Glow(FVector(0, 0, 220), Colour, 900, 700);
	}
	else
	{
		for (const double Side : { -520.0, 520.0 })
		{
			AAusterityStoryProp::Shine(Gate->Part(EShape::Cylinder, FVector(0, Side, 210), FVector(16, 16, 420), Colour), Colour, 5);
			Gate->Glow(FVector(-40, Side * 0.92, 300), Colour, 2600, 1500);
		}
		Gate->Part(EShape::Box, FVector(0, 0, 440), FVector(8, 1056, 90), Colour * 0.35f);
		Gate->Sign(Label, FVector(-6, 0, 440), 180, 58, FColor::White);
		Gate->Sign(Label, FVector(6, 0, 440), 0, 58, FColor::White);
	}
	Gates.Add(Gate);
}

void UAusterityPlan::HideGates()
{
	for (AAusterityStoryProp* Gate : Gates)
		if (Gate) Gate->Destroy();
	Gates.Reset();
	if (Rival) Rival->Destroy();
	Rival = nullptr;
}

// ---- Asking and answering ----

const UAusterityPlan::FJob* UAusterityPlan::Job(FName Id) const { return Jobs.FindByPredicate([Id](const FJob& Each) { return Each.Id == Id; }); }
const UAusterityPlan::FTape* UAusterityPlan::Tape(int32 Number) const
{
	return Number == FinalReel ? &Zero : Tapes.FindByPredicate([Number](const FTape& Each) { return Each.Number == Number; });
}

const UAusterityPlan::FJob* UAusterityPlan::Near() const
{
	const bool bDriving = StoryWorld::IsDriving(this);
	for (const FJob& Each : Jobs)
		if (Metres(Each.Goal.At) < (Each.bCar ? 8.6 : bDriving ? 8 : 2.55)) return &Each;
	return nullptr;
}

bool UAusterityPlan::AtCircuit() const { return !Race.IsEmpty() && StoryWorld::IsDriving(this) && Metres(Race[0]) < 10; }

bool UAusterityPlan::IsRestricted() const
{
	const UAusterityNight* Night = UAusterityNight::Get(this);
	return (Story()->IsRunning() && Story()->IsRestricted()) || Story()->IsArriving() || (Night && Night->IsActive());
}

FString UAusterityPlan::Blocked(const FJob& At) const
{
	const bool bDriving = StoryWorld::IsDriving(this);
	const IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(State()->PlayerVehicle.Get());
	if (IsRestricted()) return TEXT("Finish the current chase or mission first");
	if (At.bCar && !bDriving) return TEXT("Bring a car to the kerb");
	if (!At.bCar && bDriving) return TEXT("Get out by the ") + At.Label;
	if (!At.bCar && State()->Stars()) return TEXT("Lose the Miliția first");
	if (At.bCar && Speed() > BoardingSpeed) return TEXT("Stop to start ") + At.Name;
	if (At.bCar && Wheel && Wheel->VehicleStatus().Condition <= 0) return TEXT("Hold T to repair first");
	return FString();
}

void UAusterityPlan::OnTrack(const FAusterityEvent& Event)
{
	if (!bOpen) return;
	if (Event.Name == TEXT("plan.cancel")) return Cancel(TEXT("Run cancelled"));
	if (!IsBusy()) Track(Event.Id);
}

void UAusterityPlan::Track(FName Target)
{
	if (Target == Pinned || (Run && !Target.IsNone())) return;
	const FName Old = Pinned;
	Pinned = Target;
	if (!Old.IsNone()) UAusterityEvents::Send(this, TEXT("map.pin"), Old, 0);
	if (Target.IsNone()) return;
	Life()->Untrack();
	UAusterityNight::Get(this)->Track(NAME_None);
	if (const TOptional<FVector> At = Goal()) UAusterityEvents::Send(this, TEXT("map.pin"), Target, 1, *At);
	else Pinned = NAME_None;
}

TOptional<FVector> UAusterityPlan::Goal() const
{
	if (Run)
	{
		const TArray<FVector>& Route = Job(Run->Job)->Route;
		return Route.IsValidIndex(Run->Index) ? TOptional<FVector>(Route[Run->Index]) : TOptional<FVector>();
	}
	if (Racing >= 0) return Race[Racing];
	if (const FJob* At = Job(Pinned)) return At->Goal.At;
	if (Pinned == TEXT("cinema")) return Booth.At;
	if (Pinned == TEXT("circuit")) return Race[0];
	if (Pinned == TEXT("file")) return File < 3 ? TOptional<FVector>(Windows[File == 1 ? 1 : 0].At) : TOptional<FVector>();
	for (const FTape& Each : Tapes)
		// Only the search circle is on the map. The crate shows itself from 15 m.
		if (Pinned == FPlanArchive::Tape(Each.Number)) return Metres(Each.At.At) < 15 ? Each.At.At : Each.Near;
	return {};
}

void UAusterityPlan::BindKeys()
{
	const APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	UAusterityControls* Controls = UAusterityControls::Get(this);
	UEnhancedInputComponent* Input = Controller ? Cast<UEnhancedInputComponent>(Controller->InputComponent) : nullptr;
	if (!Input || !Controls) return;
	bKeysBound = true;
	Input->BindAction(Controls->Action(TEXT("interact")), ETriggerEvent::Started, this, &UAusterityPlan::OnUse);
	Input->BindActionValueLambda(Controls->Action(TEXT("cancel")), ETriggerEvent::Started, [this](const FInputActionValue&) {
		if (Run || Racing >= 0) Cancel(TEXT("Run cancelled"));
	});
}

/** E from the driver's seat. On foot the points answer. */
void UAusterityPlan::OnUse()
{
	if (!bOpen || State()->HasPanel()) return;
	if (!Quick.IsNone() && Now < RetryUntil && !IsBusy())
	{
		RetryUntil = 0;
		QuickStart(Quick);
		return;
	}
	if (!StoryWorld::IsDriving(this) || IsBusy()) return;
	if (const FJob* At = Near()) Begin(At->Id);
	else StartCircuit();
}

bool UAusterityPlan::StartCircuit()
{
	if (!AtCircuit() || IsBusy() || IsRestricted()) return false;
	Track(NAME_None);
	Racing = 1;
	RaceTime = 0;
	Cue(TEXT("start"));
	ShowGate(Race[1], Race[2], TEXT("MIEZUL NOPȚII"), Green, false);
	return true;
}

// ---- The jobs ----

bool UAusterityPlan::Begin(FName Id)
{
	const FJob* At = Job(Id);
	if (!At || IsBusy() || State()->HasPanel()) return false;
	if (const FString Why = Blocked(*At); !Why.IsEmpty())
	{
		Toast(Why);
		return false;
	}
	Track(NAME_None);
	// The card about the last attempt goes.
	UAusterityEvents::Send(this, TEXT("verdict"));
	Cue(TEXT("mission"));
	if (Id == TEXT("press")) return Life()->Play(TEXT("job:press"), MakeUnique<FLifePress>());
	if (Id == TEXT("power")) return Life()->Play(TEXT("job:power"), MakeUnique<FLifeSwitchboard>(Archive.Has(Id)));
	const IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(State()->PlayerVehicle.Get());
	Run.Emplace();
	Run->Job = Id;
	Run->Condition = Wheel ? Wheel->VehicleStatus().Condition : 100;
	Run->Recording.Style = Wheel ? Wheel->VehicleStatus().Style : 0;
	if (Id == TEXT("taxi")) ResetCab();
	Say(Id == TEXT("video") ? TEXT("Video Club|Să nu derulezi, Ilie. Pe primele minute sunt desene. După ele e lista de scutiri.")
		: Id == TEXT("taxi") ? TEXT("Dispecerat|Prima clientă are o plasă de rafie. Claxonează când ai oprit, altfel urcă în tramvai.")
							 : TEXT("Automobil Club|Avem un timp oficial. A fost publicat ieri. Cursa începe azi."));
	const TArray<FVector>& Route = At->Route;
	ShowGate(Route[0], Route[1], Id == TEXT("taxi") ? TEXT("TAXI") : Id == TEXT("video") ? TEXT("COPIA 1") : TEXT("RALIUL R.S.R."), Id == TEXT("taxi") ? Yellow : Id == TEXT("video") ? Cyan : Red,
		Id == TEXT("taxi"));
	if (Id == TEXT("rally")) MoveRival();
	return true;
}

int32 UAusterityPlan::Tips() const
{
	const double Limit = Job(TEXT("taxi"))->Limit;
	return Run ? FMath::Max(1, FMath::RoundToInt32((Limit - Run->Time) * 1.25 + 90 - Run->Penalty)) : 0;
}

void UAusterityPlan::Cancel(const FString& Why)
{
	if (Reel) return Eject();
	if (Racing >= 0)
	{
		Racing = -1;
		HideGates();
		if (!Why.IsEmpty()) Toast(TEXT("Circuit cancelled"));
		return;
	}
	if (!Run) return;
	const FName Id = Run->Job;
	Run.Reset();
	HideGates();
	if (Id == TEXT("taxi")) ResetCab();
	if (Why.IsEmpty()) return;
	const bool bAgain = Quick == Id;
	if (bAgain) RetryUntil = Now + 8;
	Toast(Why + (bAgain ? TEXT("  /  E to try again") : TEXT("  /  M to reroute")), bAgain ? 8 : 4);
	Cue(TEXT("fail"));
}

void UAusterityPlan::Finish(FName Id, double Value)
{
	const FJob& Done = *Job(Id);
	const bool bWhole = Archive.IsComplete(), bKnown = Archive.Has(Id);
	const bool bRecord = Archive.Score(Id, Value, Run ? &Run->Recording : nullptr);
	// The desk jobs take seconds. In full for every repeat they would be the only work worth doing.
	const bool bDesk = Id == TEXT("press") || Id == TEXT("power");
	const int32 Fee = Id == TEXT("taxi") ? FMath::RoundToInt32(Value) : bDesk && bKnown && !bRecord ? RepeatFee : Done.Fee;
	Run.Reset();
	HideGates();
	SaveProfile();
	State()->AddMoney(Fee, Done.Name);
	UAusterityEvents::Send(this, TEXT("job"), Id, Value, StoryWorld::Where(this));
	Say(Done.Said);
	Toast(Done.Name + TEXT("   /   ") + FPlanArchive::Stamp(Id, Value) + (bRecord && bKnown ? TEXT("   /   Personal best") : TEXT("")), 5);
	if (!bKnown)
	{
		// "ANEXA 1   /   Din 1983, bunicul…"
		FString Head, Text;
		Done.Scrap.Split(TEXT("/"), &Head, &Text);
		Text.TrimStartAndEndInline();
		StoryWorld::Receipt(this, StoryJson::Make({ { TEXT("office"), TEXT("PLANUL CINCINAL  •  ARHIVA") }, { TEXT("id"), Head.TrimStartAndEnd() }, { TEXT("name"), Done.Name.ToUpper() },
			{ TEXT("copy"), Text }, { TEXT("english"), FLifeData::Get().English(Text) }, { TEXT("stamp"), TEXT("RECUPERAT") } }), 14);
	}
	if (!bWhole && Archive.IsComplete()) Toast(TEXT("All five annexes recovered   /   Planul cincinal"), 7);
	if (Id == TEXT("power") && !bKnown)
	{
		UAusterityEvents::Send(this, TEXT("city.lights"), TEXT("obor"), 8, Done.Office.At);
		Revealed = 0;
	}
	if (Story()->IsRunning()) Story()->SaveSoon();
}

void UAusterityPlan::Damage(double Amount)
{
	if (!Run->bStarted || Amount <= 0) return;
	if (Run->Job == TEXT("video") && Run->Index < 3)
	{
		Run->Tape = FMath::Max(0.0, Run->Tape - Amount * 1.14);
		if (Amount > 3) UAusterityEvents::Send(this, TEXT("tape"), TEXT("hit"), Amount);
	}
	else if (Run->Job == TEXT("taxi")) Run->Penalty += Amount * 1.28;
}

void UAusterityPlan::TickRun(float Seconds)
{
	const FJob& Current = *Job(Run->Job);
	const IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(State()->PlayerVehicle.Get());
	if (!Wheel || IsRestricted()) return Cancel(TEXT("Run cancelled"));
	const AActor* Vehicle = State()->PlayerVehicle.Get();
	const FAusterityVehicleStatus Status = Wheel->VehicleStatus();
	if (!Run->bStarted)
	{
		if (Status.Throttle < 0.1f && Speed() < 2) return;
		Run->bStarted = true;
		if (Run->Job == TEXT("video")) State()->SetHeat(FMath::Max(3, State()->Stars()));
	}
	Run->Time += Seconds;
	Damage(Run->Condition - Status.Condition);
	Run->Condition = Status.Condition;

	const bool bShake = Run->Job == TEXT("video") && Run->Index == Current.Route.Num();
	if (bShake)
	{
		if (!State()->Stars()) Finish(TEXT("video"), Run->Time);
		return;
	}
	if (Run->Time > Current.Limit || Run->Tape <= 0) return Cancel(Run->Tape <= 0 ? TEXT("The tape snapped") : TEXT("Out of time"));
	if (Run->Job == TEXT("rally"))
	{
		while (Run->Time * 10 >= Run->Recording.Samples.Num() / 3) Run->Recording.Sample(Vehicle->GetActorLocation(), Vehicle->GetActorRotation().Yaw);
		MoveRival();
	}
	if (Run->Job == TEXT("taxi"))
	{
		if (!TickCab(Seconds)) return;
		if (Run->Index == Stops.Num() - 1) return Finish(TEXT("taxi"), Tips());
		Say(Stops[Run->Index].Line);
	}
	else if (Metres(Current.Route[Run->Index]) > GateRadius) return;

	Cue(TEXT("ping"));
	if (Run->Job == TEXT("video"))
	{
		State()->SetHeat(FMath::Max(State()->Stars(), Run->Index < 2 ? 4 : 5));
		Say(FLifeData::Get().Root->GetArrayField(TEXT("copyLines"))[Run->Index]->AsString());
	}
	else if (Run->Job == TEXT("rally"))
	{
		const TArray<double>& Against = Archive.Ghost ? Archive.Ghost->Splits : Splits;
		const double Delta = Run->Time - Against[Run->Index];
		Run->Recording.Splits.Add(FMath::RoundToDouble(Run->Time * 100) / 100);
		Toast(FString::Printf(TEXT("%s%.2f s   /   %s"), Delta > 0 ? TEXT("+") : TEXT(""), Delta, Archive.Ghost ? TEXT("Personal best") : TEXT("State ghost")), 1.8f);
		if (Run->Index == Current.Route.Num() - 1) return Finish(TEXT("rally"), Run->Time);
	}
	Run->Index++;
	const TObjectPtr<AAusterityStoryProp> Ghost = Rival;
	Rival = nullptr;
	HideGates();
	Rival = Ghost;
	if (!Current.Route.IsValidIndex(Run->Index)) return;
	const FVector Here = Current.Route[Run->Index];
	const FVector Next = Current.Route.IsValidIndex(Run->Index + 1) ? Current.Route[Run->Index + 1] : Here * 2 - Current.Route[Run->Index - 1];
	ShowGate(Here, Next, Run->Job == TEXT("taxi") ? FString(TEXT("TAXI")) : Run->Job == TEXT("video") ? FString::Printf(TEXT("COPIA %d"), Run->Index + 1) : FString(TEXT("RALIUL R.S.R.")),
		Run->Job == TEXT("taxi") ? Yellow : Run->Job == TEXT("video") ? Cyan : Red, Run->Job == TEXT("taxi"));
}

/** The state car has a rolling start and twelve free metres. Times are at the near edge of each gate. */
FTransform UAusterityPlan::Pace(double Time) const
{
	if (Archive.Ghost) return Archive.Ghost->At(Time);
	struct FKey { double T, X, Z, VX, VZ; };
	static const FKey Keys[] = { { 0, 149, 303.5, 8, 0 }, { 3, 199, 303.5, 21, 0 }, { 7.6, 263, 303.5, 13, 0 }, { 9.5, 288.55, 303.5, 14, 0 }, { 11.16, 303.5, 288.55, 0, -14 },
		{ 20, 303.5, 51.45, 0, -31 }, { 31.9, 303.5, -246.2, 0, -20 }, { 34.4, 303.5, -288.55, 0, -14 }, { 36.06, 288.55, -303.5, -14, 0 }, { 46, 35.45, -303.5, -30, 0 },
		{ 57, -288.55, -303.5, -28, 0 }, { 58.8, -338, -303.5, -26, 0 } };
	if (Time <= 0) return FTransform(AusterityAxes::RotationFromRef(-UE_DOUBLE_HALF_PI), AusterityAxes::FromRefGround(Keys[0].X, Keys[0].Z));
	int32 I = 1;
	while (I < UE_ARRAY_COUNT(Keys) - 1 && Keys[I].T < Time) I++;
	const FKey &A = Keys[I - 1], &B = Keys[I];
	const double D = B.T - A.T, U = FMath::Min((Time - A.T) / D, 1.0);
	const auto Place = [&](double From, double To, double Out, double In) {
		return From + (To - From) * U * U * (3 - 2 * U) + D * U * (1 - U) * ((1 - U) * Out - U * In);
	};
	const auto Way = [&](double From, double To, double Out, double In) {
		return (To - From) * 6 * U * (1 - U) + D * ((3 * U * U - 4 * U + 1) * Out + (3 * U * U - 2 * U) * In);
	};
	const double Yaw = FMath::Atan2(-Way(A.X, B.X, A.VX, B.VX), -Way(A.Z, B.Z, A.VZ, B.VZ));
	return FTransform(AusterityAxes::RotationFromRef(Yaw), AusterityAxes::FromRefGround(Place(A.X, B.X, A.VX, B.VX), Place(A.Z, B.Z, A.VZ, B.VZ)));
}

/** A pale car with no substance. It cannot be hit. */
void UAusterityPlan::MoveRival()
{
	const double Last = (Archive.Ghost ? Archive.Ghost->Splits : Splits).Last();
	if (Run->Time > Last + 1.35)
	{
		if (Rival) Rival->Show(false);
		return;
	}
	if (!Rival)
	{
		// The car that set the time: the player's own, or the state's Dacia 1410 Sport.
		Rival = MakeGhost(GetWorld(), Archive.Ghost ? Archive.Ghost->Style : 16);
		if (!Rival) return;
		Rival->Glow(FVector(-260, 0, 80), FLinearColor(0.35f, 0.8f, 0.9f), 1500, 500);
	}
	FTransform At = Pace(Run->Time);
	FVector Ground = At.GetLocation();
	Ground.Z = StoryActors::Ground(GetWorld(), Ground).Get(Rival->GetActorLocation().Z);
	Rival->SetActorLocationAndRotation(Ground, At.GetRotation());
	// Driving through it must not fill the windscreen.
	const double Off = FVector::Dist2D(Ground, StoryWorld::Where(this));
	Rival->Show(Off > 380 && Off < 15100);
}

// ---- Ultima tură ----

void UAusterityPlan::ResetCab()
{
	for (const FPlanCab::FFare& Fare : Cab.Fares)
		if (Fare.Body.IsValid()) Fare.Body->Destroy();
	if (IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(State() ? State()->PlayerVehicle.Get() : nullptr); Wheel && Cab.bDoor) Wheel->SetDoor(1, 0);
	Cab = FPlanCab();
}

/** The next fare waits on the kerb before the car is in sight. */
void UAusterityPlan::MeetFare()
{
	const int32 Index = Run->Index;
	if (Index >= Stops.Num() - 1 || Cab.Fares.Num() > Index) return;
	const FVector Stand = StoryWorld::Footing(this, Stops[Index].Stand);
	FPlanCab::FFare& Fare = Cab.Fares.AddDefaulted_GetRef();
	Fare.Home = Stand;
	Fare.Body = StoryActors::SpawnPerson(GetWorld(), Riders[Index % 3], FTransform((Stops[Index].At - Stand).GetSafeNormal2D().Rotation(), Stand));
	if (IAusterityPerson* Person = Cast<IAusterityPerson>(Fare.Body.Get())) Person->PlayGesture(TEXT("wave"), 2.4f);
}

void UAusterityPlan::Strand(const TCHAR* Why)
{
	if (IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(State()->PlayerVehicle.Get()); Wheel && Cab.bDoor) Wheel->SetDoor(1, 0);
	Cab.bDoor = false;
	Cab.Step = FPlanCab::EStep::Idle;
	Toast(Why, 2.4f);
}

/** True when this stop is done. */
bool UAusterityPlan::TickCab(float Seconds)
{
	const FFareStop& Stop = Stops[Run->Index];
	const double Gap = Metres(Stop.At);
	if (Gap < 82) MeetFare();
	WalkFares();
	if (!Cab.IsBusy()) return false;
	if (Gap > BayRadius || Speed() > BoardingSpeed)
	{
		Strand(TEXT("Stop in the yellow bay and honk again"));
		return false;
	}
	IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(State()->PlayerVehicle.Get());
	FVector Door = Wheel->DoorStand(1).GetLocation();
	Door.Z = StoryActors::Ground(GetWorld(), Door, { State()->PlayerVehicle.Get() }).Get(Door.Z);
	const auto Swing = [&](bool bOpenDoor) {
		if (Cab.bDoor == bOpenDoor) return;
		Cab.bDoor = bOpenDoor;
		Wheel->SetDoor(1, bOpenDoor ? 1 : 0);
		UAusterityEvents::Send(this, TEXT("action"), bOpenDoor ? TEXT("doorOpen") : TEXT("doorShut"), 1, Door, State()->PlayerVehicle.Get());
	};
	Cab.Left -= Seconds;
	const bool bLast = Run->Index == Stops.Num() - 1;
	if (Cab.Step == FPlanCab::EStep::Out)
	{
		Swing(true);
		if (Cab.Left > 0) return false;
		FPlanCab::FFare& Fare = Cab.Fares[Cab.Seated];
		if (AActor* Body = Fare.Body.Get())
		{
			Body->SetActorEnableCollision(true);
			Body->SetActorLocation(Door + FVector(0, 0, Body->GetSimpleCollisionHalfHeight()), false, nullptr, ETeleportType::TeleportPhysics);
			Body->SetActorHiddenInGame(false);
			Body->SetActorTickEnabled(true);
			// Along the pavement, out of the way of the next one.
			const FVector Aside = (Stop.Stand - Stop.At).GetSafeNormal2D().RotateAngleAxis(-90, FVector::UpVector) * 310;
			Fare.Home = StoryWorld::Footing(this, Stop.Stand + Aside);
			Fare.bAway = true;
			if (IAusterityPerson* Person = Cast<IAusterityPerson>(Body)) Person->WalkTo(Fare.Home, false);
		}
		Cab.Seated = INDEX_NONE;
		if (bLast)
		{
			Swing(false);
			Cab.Step = FPlanCab::EStep::Idle;
			return true;
		}
		Cab.Step = FPlanCab::EStep::In;
		Cab.Left = 14;
	}
	AActor* Body = Cab.Fares.IsValidIndex(Run->Index) ? Cab.Fares[Run->Index].Body.Get() : nullptr;
	IAusterityPerson* Person = Cast<IAusterityPerson>(Body);
	if (!Person || Person->IsDown())
	{
		Strand(TEXT("Wait for your passenger to get up"));
		return false;
	}
	// Whoever got out first makes room at the door. Two people walking at each other would only stand there.
	const bool bCrowded = Cab.Fares.ContainsByPredicate([&](const FPlanCab::FFare& Fare) {
		return Fare.bAway && Fare.Body.IsValid() && FVector::Dist2D(Fare.Body->GetActorLocation(), Door) < 170;
	});
	if (bCrowded && Cab.Left > 10) return false;
	const double Away = FVector::Dist2D(Body->GetActorLocation(), Door) / 100;
	if (Away < 2.4) Swing(true);
	if (Away < 0.75)
	{
		Body->SetActorHiddenInGame(true);
		Body->SetActorEnableCollision(false);
		Body->SetActorTickEnabled(false);
		Swing(false);
		Cab.Seated = Run->Index;
		Cab.Step = FPlanCab::EStep::Idle;
		return true;
	}
	if (Cab.Left <= 0)
	{
		// Nobody walks round the bonnet into the traffic.
		const bool bFarSide = FVector::Dist2D(Stop.Stand, Door) > FVector::Dist2D(Stop.Stand, State()->PlayerVehicle->GetActorLocation());
		Strand(bFarSide ? TEXT("The passenger door faces the road. Turn the car round and honk.") : TEXT("Passenger blocked. Pull closer and honk."));
	}
	else Person->WalkTo(Door, false);
	return false;
}

void UAusterityPlan::WalkFares()
{
	for (FPlanCab::FFare& Fare : Cab.Fares)
		if (Fare.bAway && Fare.Body.IsValid() && Metres(Fare.Body->GetActorLocation()) > 62)
		{
			Fare.Body->Destroy();
			Fare.bAway = false;
		}
}

void UAusterityPlan::OnHorn(const FAusterityEvent& Event)
{
	if (Event.Value > 0 && Event.Source && Event.Source == State()->PlayerVehicle.Get()) Horn();
}

void UAusterityPlan::Horn()
{
	if (!bOpen || !StoryWorld::IsDriving(this)) return;
	if (Run && Run->Job == TEXT("taxi") && Run->bStarted && Metres(Stops[Run->Index].At) <= BayRadius)
	{
		if (Speed() > BoardingSpeed) return Toast(TEXT("Stop before you honk"));
		if (Cab.IsBusy()) return;
		Cab.Step = Cab.Seated == INDEX_NONE ? FPlanCab::EStep::In : FPlanCab::EStep::Out;
		Cab.Left = Cab.Seated == INDEX_NONE ? 14 : 0.8f;
		return;
	}
	if (Speed() > 2) return;
	const IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(State()->PlayerVehicle.Get());
	Horns.RemoveAll([this](double At) { return Now - At >= 2.6; });
	Horns.Add(Now);
	const FVector Ref = AusterityAxes::ToRef(StoryWorld::Where(this));
	const int32 Style = Wheel ? Wheel->VehicleStatus().Style : 0;
	const AActor* Vehicle = State()->PlayerVehicle.Get();
	if (Horns.Num() == 3 && Metres(Windows[1].At) < 27 && Now - FruitAt > 14)
	{
		Horns.Reset();
		FruitAt = Now;
		if (Archive.Discover(TEXT("portocale"))) SaveProfile();
		Say(TEXT("APROZAR|S-au băgat portocale! Vă rugăm să păstrați ordinea din 1986."));
		Cue(TEXT("win"));
		// The crate goes over.
		for (int32 I = 0; I < 26; I++)
		{
			AAusterityStoryProp* Orange = GetWorld()->SpawnActor<AAusterityStoryProp>();
			Orange->Roll(Windows[1].At + FVector(FMath::FRandRange(-70., 70.), FMath::FRandRange(-70., 70.), 110 + I * 7), 9, FLinearColor(0.95f, 0.3f, 0.02f));
			Orange->SetLifeSpan(20);
		}
	}
	else if (Horns.Num() == 2 && FMath::Abs(Ref.X) < 25 && Ref.Z < -382 && (Style == 14 || Style == 19) && Now - BannerAt > 20)
	{
		Horns.Reset();
		BannerAt = Now;
		if (Archive.Discover(TEXT("protocol"))) SaveProfile();
		Say(TEXT("Protocol|Să trăiți, domnule ministru! V-am adus covorul. Trotoarul e la licitație."));
		Cue(TEXT("stamp"));
		AAusterityStoryProp* Carpet = GetWorld()->SpawnActor<AAusterityStoryProp>(StoryWorld::Footing(this, Vehicle->GetActorLocation()), FRotator(0, Vehicle->GetActorRotation().Yaw, 0));
		Carpet->SetActorLocation(FVector(Vehicle->GetActorLocation().X, Vehicle->GetActorLocation().Y, Carpet->GetActorLocation().Z));
		Carpet->Part(EShape::Box, FVector(900, 0, 1), FVector(1300, 190, 2), Red);
		for (const double Side : { -110.0, 110.0 })
			for (int32 I = 0; I < 5; I++)
			{
				Carpet->Part(EShape::Cylinder, FVector(320 + I * 290, Side, 48), FVector(6, 6, 96), FLinearColor(0.7f, 0.45f, 0.08f));
				Carpet->Part(EShape::Sphere, FVector(320 + I * 290, Side, 99), FVector(11, 11, 11), FLinearColor(0.7f, 0.45f, 0.08f));
			}
		Carpet->SetLifeSpan(20);
	}
}

// ---- Tapes and the pavement cinema ----

void UAusterityPlan::PlayTape(int32 Number)
{
	if (IsBusy() || State()->HasPanel()) return;
	LastTape = Number;
	if (Archive.Discover(FPlanArchive::Tape(Number))) SaveProfile();
	if (Pinned == FPlanArchive::Tape(Number)) Track(NAME_None);
	Reel.Emplace();
	Reel->Tape = Number;
	State()->bPlayerLocked = true;
	State()->PanelDial = 0;
	State()->OpenPanel(TEXT("cinema"), StoryJson::Text(ReelModel()), FAusterityPanelResult());
	UAusterityEvents::Send(this, TEXT("tape"), FName(*FString::Printf(TEXT("vhs%d"), Number)), 1);
}

/** Cinema Popular: a projector on the pavement and the wall of the Palace. */
void UAusterityPlan::Screen()
{
	if (IsBusy() || State()->HasPanel() || IsRestricted()) return;
	if (State()->Stars()) return Toast(TEXT("Lose the Miliția first"));
	const bool bFinal = Archive.IsComplete() && Archive.HasRadio();
	TArray<int32> Reels;
	for (const FTape& Each : Tapes)
		if (Archive.Has(FPlanArchive::Tape(Each.Number))) Reels.Add(Each.Number);
	if (bFinal) Reels.Add(FinalReel);
	if (Reels.IsEmpty()) return Toast(TEXT("Find a lost VHS first  /  M then V for clues"), 4);
	const bool bAfter = Wall != nullptr;
	const int32 Old = Reels.Find(LastTape);
	const int32 Next = bAfter && Old != INDEX_NONE ? Reels[(Old + 1) % Reels.Num()] : bFinal ? FinalReel : Old != INDEX_NONE ? LastTape : Reels[0];
	Track(NAME_None);
	LastTape = Next;
	Reel.Emplace();
	Reel->Tape = Next;
	Reel->bWall = true;
	Reel->bTuning = !bAfter;
	Reel->Offset = bAfter ? 0 : Next % 2 ? -4 : 4;
	if (!Wall) Wall = GetWorld()->SpawnActor<AAusterityStoryProp>(Projector.At, FRotator(0, Projector.Yaw, 0));
	StoryWorld::PutOnFoot(this, Booth.At, Projector.Yaw);
	State()->bPlayerLocked = true;
	State()->PanelDial = 0;
	State()->OpenPanel(TEXT("cinema"), StoryJson::Text(ReelModel()), FAusterityPanelResult());
	Cue(TEXT("tune"));
	if (!Reel->bTuning) UAusterityEvents::Send(this, TEXT("tape"), FName(*FString::Printf(TEXT("vhs%d"), Next)), 1);
}

void UAusterityPlan::Adjust(int32 Step)
{
	if (!Reel || !Reel->bTuning) return;
	Reel->Offset = FMath::Clamp(Reel->Offset + FMath::Clamp(Step, -1, 1), -6, 6);
	Reel->Centred = 0;
	Cue(Reel->Offset == 0 ? TEXT("ping") : TEXT("tune"));
	PresentReel();
}

void UAusterityPlan::Eject()
{
	const FReel Out = *Reel;
	Reel.Reset();
	State()->bPlayerLocked = false;
	UAusterityEvents::Send(this, TEXT("tape"), FName(*FString::Printf(TEXT("vhs%d"), Out.Tape)), 0);
	State()->ClosePanel(TEXT("{\"result\":\"done\"}"));
	if (Out.bWall) return;
	if (!Archive.HasRadio()) return Toast(FString::Printf(TEXT("%d / 8 tapes  ·  M then V for clues"), Archive.Tapes()), 4);
	Toast(TEXT("Radio 89,9 unlocked  /  R in cars · U on foot"), 4);
	UAusterityEvents::Send(this, TEXT("radio"), TEXT("pirate"), 1);
}

void UAusterityPlan::TickReel(float Seconds)
{
	Reel->Age += Seconds;
	if (Reel->bTuning)
	{
		if (Reel->Offset != 0 || Reel->Age < 1.38) return;
		Reel->Centred += Seconds;
		if (Reel->Centred < 0.35) return;
		Reel->bTuning = false;
		Cue(TEXT("mission"));
		UAusterityEvents::Send(this, TEXT("tape"), FName(*FString::Printf(TEXT("vhs%d"), Reel->Tape)), 1);
		return PresentReel();
	}
	Reel->Shown += Seconds;
	State()->PanelDial = Reel->Shown;
	if (!Reel->bWall) return;
	if (Reel->Tape == FinalReel && Reel->Shown >= 10.8 && Archive.Discover(TEXT("anexa-zero")))
	{
		SaveProfile();
		Toast(TEXT("Anexa zero  /  Look for the lit windows on state screens."), 7);
		Cue(TEXT("stamp"));
	}
	if (Reel->Shown >= ReelLength) Eject();
}

void UAusterityPlan::PresentReel()
{
	Reel->Revision++;
	State()->UpdatePanel(StoryJson::Text(ReelModel()));
}

StoryJson::FObject UAusterityPlan::ReelModel() const
{
	using namespace StoryJson;
	const FTape& On = *Tape(Reel->Tape);
	FList Rows;
	if (!Reel->bTuning)
		Rows.Add(Make({ { TEXT("id"), TEXT("eject") }, { TEXT("title"), TEXT("Scoate caseta") }, { TEXT("titleEnglish"), TEXT("Eject the tape") }, { TEXT("detail"), TEXT("") }, { TEXT("badge"), TEXT("") }, { TEXT("enabled"), true } }));
	return Make({ { TEXT("panel"), TEXT("cinema") }, { TEXT("rev"), Reel->Revision + 1 }, { TEXT("issuer"), Reel->bWall ? TEXT("Cinema Popular") : TEXT("Arhiva subterană") },
		{ TEXT("title"), On.Label }, { TEXT("speaker"), On.Voice }, { TEXT("text"), On.Transcript }, { TEXT("english"), On.English }, { TEXT("cancel"), true }, { TEXT("choices"), Rows },
		{ TEXT("print"), Make({ { TEXT("place"), Reel->bWall ? TEXT("wall") : TEXT("crate") }, { TEXT("number"), On.Number }, { TEXT("label"), On.Label }, { TEXT("voice"), On.Voice },
			{ TEXT("transcript"), On.Transcript }, { TEXT("transcriptEnglish"), On.English }, { TEXT("tuning"), Reel->bTuning }, { TEXT("offset"), Reel->Offset }, { TEXT("found"), Archive.Tapes() } }) } });
}

void UAusterityPlan::OnPanelAction(FName Panel, const FString& ActionJson)
{
	if (!Reel || Panel != TEXT("cinema")) return;
	const TSharedPtr<FJsonObject> Action = StoryJson::Parse(ActionJson);
	if (!Action) return;
	const FString Act = String(*Action, TEXT("act"));
	if (Act == TEXT("cancel") || (Act == TEXT("choose") && !Reel->bTuning)) Eject();
	else if (Act == TEXT("track")) Adjust(FMath::RoundToInt32(Number(*Action, TEXT("step"))));
}

// ---- Dosar cu șină ----

/** Only first visits in order move the file on. Reprints are free. */
void UAusterityPlan::Stamp(int32 Window)
{
	if (Now < ReceiptUntil) return;
	const bool bOffice = Window == 0;
	const int32 Old = File;
	const TCHAR* Paper = bOffice ? (File == 3 ? TEXT("duplicate") : File == 2 ? TEXT("certificate") : TEXT("ticket")) : File == 1 || File == 2 ? TEXT("invoice") : TEXT("bananas");
	if (File == 0 && bOffice) File = 1;
	else if (File == 1 && !bOffice) File = 2;
	else if (File == 2 && bOffice) File = 3;
	Cue(TEXT("stamp"));
	ReceiptUntil = Now + 0.9;
	if (const TSharedPtr<FJsonObject> Papers = Child(*FLifeData::Get().Root, TEXT("papers"))) StoryWorld::Receipt(this, Child(*Papers, Paper), 6.1f);
	if (File == Old) return;
	SaveProfile();
	const bool bPinned = Pinned == TEXT("file");
	if (bPinned) Track(NAME_None);
	if (File == 3) Toast(TEXT("Approved! You exist."), 5);
	else if (bPinned) Track(TEXT("file"));
}

// ---- The lights of Obor ----

void UAusterityPlan::TickReveal(float Seconds)
{
	APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	const APawn* Pawn = StoryWorld::Player(this);
	if (!Controller || !Pawn) return EndReveal();
	// The box is still being put away.
	if (State()->HasPanel() && !Eye.IsValid()) return;
	if (!Eye.IsValid())
	{
		if (Revealed > 0) return EndReveal();
		Eye = GetWorld()->SpawnActor<ACameraActor>();
		if (!Eye.IsValid()) return EndReveal();
		Eye->GetCameraComponent()->SetConstraintAspectRatio(false);
		Glance = Controller->GetControlRotation();
		bHandsOff = false;
		Controller->SetViewTarget(Eye.Get());
	}
	Revealed += Seconds;
	// Back at once for anybody who moves or looks around. The key that turned the last fuse does not count.
	const bool bKey = Controller->IsInputKeyDown(EKeys::AnyKey);
	bHandsOff |= !bKey;
	if (Revealed >= 4.4 || (bKey && bHandsOff) || State()->HasPanel() || StoryWorld::IsDriving(this) || !Controller->GetControlRotation().Equals(Glance, 0.2)) return EndReveal();
	const double F = FMath::SmoothStep(0.0, 1.0, Revealed / 3.64);
	const FVector From = AusterityAxes::FromRef(203 + 5.2 * F, 3.54 + 0.16 * F, 59 - 3 * F), To = AusterityAxes::FromRef(187, 5.9 + 6.8 * F, 51.7 - 1.7 * F);
	Eye->SetActorLocationAndRotation(From, (To - From).Rotation());
	int32 Wide = 16, High = 9;
	Controller->GetViewportSize(Wide, High);
	// The original's angle is the vertical one.
	Eye->GetCameraComponent()->SetFieldOfView(FMath::RadiansToDegrees(2 * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(61 + 9 * F) / 2) * Wide / FMath::Max(High, 1))));
}

void UAusterityPlan::EndReveal()
{
	Revealed = -1;
	if (!Eye.IsValid()) return;
	APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	if (Controller && Controller->GetViewTarget() == Eye.Get()) Controller->SetViewTarget(Controller->GetPawn());
	Eye->Destroy();
	Eye.Reset();
}

// ---- Every frame ----

void UAusterityPlan::Tick(float Seconds)
{
	Super::Tick(Seconds);
	if (!bOpen || Story()->IsArriving()) return;
	Now += Seconds;
	if (!bKeysBound) BindKeys();
	if (Reel) TickReel(Seconds);
	if (Run) TickRun(Seconds);
	if (Revealed >= 0) TickReveal(Seconds);
	if (Racing >= 0)
	{
		RaceTime += Seconds;
		if (!StoryWorld::IsDriving(this) || IsRestricted()) Cancel(TEXT("Circuit cancelled"));
		else if (Metres(Race[Racing]) < GateRadius)
		{
			Cue(TEXT("ping"));
			HideGates();
			if (++Racing == Race.Num())
			{
				const bool bRecord = Circuit <= 0 || RaceTime < Circuit;
				if (bRecord) Circuit = RaceTime;
				Racing = -1;
				Toast(FString::Printf(TEXT("%s  /  %.2f s"), bRecord ? TEXT("Personal best") : TEXT("Finish"), RaceTime), 5);
				SaveProfile();
			}
			else ShowGate(Race[Racing], Race.IsValidIndex(Racing + 1) ? Race[Racing + 1] : Race[Racing] * 2 - Race[Racing - 1], TEXT("MIEZUL NOPȚII"), Green, false);
		}
	}
	if (Wall && !Reel && Metres(Projector.At) > 108)
	{
		Wall->Destroy();
		Wall = nullptr;
	}
	Fast = Speed() * 3.6 >= 198.9 ? Fast + Seconds : 0;
	if (Fast >= 0.25 && Archive.Discover(TEXT("viteza")))
	{
		SaveProfile();
		Toast(TEXT("198.9 km/h   /   {camcorder} to toggle VHS camera"), 5);
		Cue(TEXT("ping"));
	}
	if (!Pinned.IsNone() && !IsBusy())
	{
		const TOptional<FVector> At = Goal();
		const bool bReached = At && !Job(Pinned) && Pinned != TEXT("file") && !FPlanArchive::IsTape(Pinned) && Metres(*At) < 4;
		if (!At || bReached) Track(NAME_None);
	}
}

TOptional<FAusterityObjective> UAusterityPlan::Status() const
{
	if (!bOpen) return {};
	FAusterityObjective Out;
	Out.Id = TEXT("plan");
	if (const TOptional<FVector> At = Goal())
	{
		Out.bHasMarker = true;
		Out.Marker = *At;
	}
	const auto Card = [&Out](const FString& Label, const FString& Title, const FString& Hint) -> TOptional<FAusterityObjective> {
		Out.Act = Label;
		Out.Title = Title;
		Out.Hint = Hint;
		return Out;
	};
	if (Racing >= 0) return Card(FString::Printf(TEXT("Midnight circuit   /   Gate %d of %d"), Racing, Race.Num() - 1), FString::Printf(TEXT("%.1f s"), RaceTime), TEXT("Follow the green gates. X to give up."));
	if (!Run)
	{
		if (const FJob* At = Near(); At && StoryWorld::IsDriving(this) && !IsRestricted() && Pinned.IsNone())
		{
			if (!At->bCar) return {};
			Out.bHasMarker = false;
			return Card(TEXT("Planul cincinal"), At->Name, Speed() > BoardingSpeed ? TEXT("Stop at the kerb.") : TEXT("Press E to start."));
		}
		if (AtCircuit() && !IsRestricted()) return Card(TEXT("Piața Unirii"), TEXT("Midnight circuit"), TEXT("Press E to start the clock."));
		if (const FJob* At = Job(Pinned)) return Card(FString::Printf(TEXT("Planul cincinal  /  0%d"), int32(At - Jobs.GetData()) + 1), At->Name, At->Start);
		if (Pinned == TEXT("cinema")) return Card(TEXT("Programul II  /  Secret screening"), TEXT("Cinema Popular"), TEXT("Cross to the projector on the pavement facing the Palace. Press E on foot."));
		if (Pinned == TEXT("circuit")) return Card(TEXT("City"), TEXT("Midnight circuit"), TEXT("Bring a car to the chequered flag and press E."));
		if (Pinned == TEXT("file"))
		{
			static const TCHAR* const Steps[] = { TEXT("Take a number at Ghișeul Unic, south of AFI Park 1."), TEXT("Pick up a dosar cu șină at APROZAR in Piața Victoriei."), TEXT("Bring the file back to Ghișeul Unic at AFI."), TEXT("") };
			return Card(FString::Printf(TEXT("Dosar cu șină  /  %d of 3"), File + 1), TEXT("Certificate of existence"), Steps[File]);
		}
		for (const FTape& Each : Tapes)
			if (Pinned == FPlanArchive::Tape(Each.Number))
				return Card(FString::Printf(TEXT("Casete  /  %d of 8"), Archive.Tapes()), FString::Printf(TEXT("Lost tape 0%d"), Each.Number),
					Metres(Each.At.At) < 15 ? FString(TEXT("Signal locked. Walk up to the crate and press E.")) : Each.Clue);
		return {};
	}
	const FJob& On = *Job(Run->Job);
	if (!Run->bStarted)
		return Card(FString::Printf(TEXT("Ready   /   %.0f s"), On.Limit), On.Name,
			FString(TEXT("Accelerate to start. ")) + (Run->Job == TEXT("rally") ? (Archive.Ghost ? TEXT("Head east. Race your best time.") : TEXT("Head east. The minister’s son gets a 12 m lead."))
				: Run->Job == TEXT("taxi") ? TEXT("Honk at a full stop in each bay.") : TEXT("Drive north. Keep the tape intact.")));
	const FString Left = FString::Printf(TEXT("%.1f s"), FMath::Max(0.0, On.Limit - Run->Time));
	if (Run->Job == TEXT("video") && Run->Index == On.Route.Num())
		return Card(On.Name + TEXT("  /  3 copies safe"), TEXT("Lose the Miliția"), TEXT("Break contact. The clock keeps running for your record."));
	if (Run->Job == TEXT("taxi"))
		return Card(On.Name + FString::Printf(TEXT("   ·   Stop %d of 4"), Run->Index + 1), FString::Printf(TEXT("%d lei  /  "), Tips()) + Left,
			Cab.IsBusy() ? TEXT("Wait for the passenger door to close.") : TEXT("Stop at the yellow bay and honk. Keep the right door clear."));
	if (Run->Job == TEXT("video"))
		return Card(On.Name + FString::Printf(TEXT("   ·   Copy %d of 3"), Run->Index + 1), Left + FString::Printf(TEXT("   /   %d%% tape"), FMath::CeilToInt32(Run->Tape)), TEXT("Drive through the cyan gate. Impacts damage the tape."));
	static const TCHAR* const Turns[] = { TEXT("Left at the gate"), TEXT("Straight north"), TEXT("Left at the gate"), TEXT("Straight west"), TEXT("Finish ahead") };
	return Card(On.Name + FString::Printf(TEXT("  /  %d of 5"), Run->Index + 1), FString::Printf(TEXT("%.1f s"), Run->Time),
		FString(Turns[FMath::Min(Run->Index, 4)]) + (Archive.Ghost ? TEXT("   ·   Best ") : TEXT("   ·   State ghost ")) + FString::Printf(TEXT("%.2f s"), (Archive.Ghost ? Archive.Ghost->Splits : Splits).Last()));
}
