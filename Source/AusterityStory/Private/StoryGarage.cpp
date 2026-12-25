#include "StoryGarage.h"

#include "AusterityAxes.h"
#include "AusterityData.h"
#include "AusterityEvents.h"
#include "AusterityInterfaces.h"
#include "AusterityLife.h"
#include "AusteritySave.h"
#include "AusterityStory.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "StoryJson.h"
#include "StoryRules.h"
#include "StoryWorld.h"

using StoryJson::Child;
using StoryJson::Flag;
using StoryJson::Number;
using StoryJson::String;

namespace
{
	const TCHAR* const Section = TEXT("garage");
	const FName Right = TEXT("right"), Hard = TEXT("hard"), Soft = TEXT("soft"), Money = TEXT("cash"), Spare = TEXT("spare"), Petrol = TEXT("petrol");
	constexpr double Air0 = 18;
	constexpr double Near = 90;

	/** What the car lets a mechanic touch. The vehicles area is not linked here, so it is found by name. */
	struct FDials
	{
		float* Toe = nullptr;
		float* Fuel = nullptr;
		TArray<float>* Tyres = nullptr;

		explicit FDials(AActor* Car)
		{
			if (!Car) return;
			if (const FFloatProperty* Tank = FindFProperty<FFloatProperty>(Car->GetClass(), TEXT("Fuel"))) Fuel = Tank->ContainerPtrToValuePtr<float>(Car);
			const FStructProperty* Damage = FindFProperty<FStructProperty>(Car->GetClass(), TEXT("Damage"));
			if (!Damage) return;
			void* In = Damage->ContainerPtrToValuePtr<void>(Car);
			if (const FFloatProperty* Rod = FindFProperty<FFloatProperty>(Damage->Struct, TEXT("Toe"))) Toe = Rod->ContainerPtrToValuePtr<float>(In);
			const FArrayProperty* List = FindFProperty<FArrayProperty>(Damage->Struct, TEXT("Tyres"));
			if (List && CastField<FFloatProperty>(List->Inner)) Tyres = List->ContainerPtrToValuePtr<TArray<float>>(In);
		}
	};

	/** The front wheel on one side as the car draws it. */
	UStaticMeshComponent* FrontWheel(const AActor& Car, int32 Side)
	{
		UStaticMeshComponent* Found = nullptr;
		TInlineComponentArray<UStaticMeshComponent*> Parts(&Car);
		for (UStaticMeshComponent* Part : Parts)
		{
			const FVector At = Part->GetRelativeLocation();
			if (!Part->GetName().Contains(TEXT("Wheel")) || At.Y * Side < 30 || At.X < 40) continue;
			if (!Found || At.X > Found->GetRelativeLocation().X) Found = Part;
		}
		return Found;
	}
}

AAusterityGarage::AAusterityGarage()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

AActor* AAusterityGarage::Dacia() const
{
	const UAusterityStory* Story = UAusterityStory::Get(this);
	return Story ? Story->Dacia() : nullptr;
}

double AAusterityGarage::Setting(const TCHAR* Group, const TCHAR* Field) const
{
	const TSharedPtr<FJsonObject> From = Child(*Data, Group);
	return From ? Number(*From, Field) : 0;
}

TSharedPtr<FJsonObject> AAusterityGarage::Pick(const TCHAR* List, FName Id) const
{
	for (const TSharedPtr<FJsonObject>& Entry : StoryJson::Children(*Data, List))
		if (FName(String(*Entry, TEXT("id"))) == Id) return Entry;
	return nullptr;
}

void AAusterityGarage::Tell(const FString& Line)
{
	const TSharedPtr<FJsonObject> Lines = Child(*Data, TEXT("lines"));
	const TSharedPtr<FJsonObject> Json = Lines ? Child(*Lines, *Line) : nullptr;
	if (!Json) return;
	FAusterityLine Said;
	Said.Speaker = String(*Json, TEXT("speaker"));
	Said.Text = String(*Json, TEXT("text"));
	Said.English = String(*Json, TEXT("english"));
	if (Fane.IsValid() && Said.Speaker == TEXT("Nea Fănică"))
	{
		Said.SpeakerActor = Fane.Get();
		if (IAusterityPerson* Person = Cast<IAusterityPerson>(Fane.Get()))
		{
			Person->LookAt(StoryWorld::Player(this));
			Person->PlayGesture(TEXT("talk"), 3);
		}
	}
	UAusterityState::Get(this)->Say(Said);
}

void AAusterityGarage::Report(FName Id, double Value) const { UAusterityEvents::Send(this, TEXT("story.garage"), Id, Value, Bay.At, Dacia()); }

bool AAusterityGarage::IsAfter() const { return Now == AUS_STAGE_FREE; }

void AAusterityGarage::BeginPlay()
{
	Super::BeginPlay();
	Data = AusterityData::Load(TEXT("story/garage.json"));
	if (!Data) Data = MakeShared<FJsonObject>();
	const auto Place = [this](const TCHAR* Name, FStoryPose& Into) {
		if (const TSharedPtr<FJsonObject> Spot = Child(*Data, Name)) Into = FStoryPlaces::Pose(*Spot);
	};
	Place(TEXT("fane"), Stand);
	Place(TEXT("bay"), Bay);
	Place(TEXT("board"), Board);
	const UAusteritySave* File = UAusteritySave::Get(this);
	const TSharedPtr<FJsonObject> Kept = File ? File->Section(EAusteritySlot::Profile, Section) : nullptr;
	bKnown = Kept && Kept->HasField(TEXT("tyre"));

	const auto Free = [this] { return !StoryWorld::IsDriving(this) && !UAusterityState::Get(this)->HasPanel(); };
	Counter = AAusterityStoryPoint::Spawn(GetWorld(), TEXT("garage"), Stand.At + FVector(0, 0, 110),
		[this, Free] {
			if (!Free() || !Fane.IsValid()) return FString();
			if (State == EFault::Sound) return FString(TEXT("Talk to nea Fănică"));
			return FString(State == EFault::Fixed ? TEXT("Nea Fănică’s service book") : TEXT("Tell nea Fănică about the brakes"));
		},
		[this] { Visit(); });
	Counter->Reach = 260;
	Counter->Priority = 45;
	Nose = AAusterityStoryPoint::Spawn(GetWorld(), TEXT("garage.wheels"), Stand.At,
		[this, Free] {
			if (!Free() || !Dacia() || bOnRamps) return FString();
			if (State == EFault::Pulling && bNoticed) return FString(TEXT("Feel both front wheels"));
			return FString(State == EFault::Fixed && Rubber == Soft && bSpare && Air > 0.25 ? TEXT("Fit the spare. The patch is going") : TEXT(""));
		},
		[this] {
			if (State == EFault::Pulling) return Feel();
			bSpare = false;
			Air = 0;
			if (const FDials Dials(Dacia()); Dials.Tyres && Dials.Tyres->IsValidIndex(1)) (*Dials.Tyres)[1] = 0;
			Rubber = Hard;
			StoryWorld::Fade(this, 1.2f);
			StoryWorld::Cue(this, TEXT("key"));
			Tell(TEXT("spare"));
			Report(TEXT("spare"));
			UAusterityStory::Get(this)->SaveSoon();
		});
	Nose->Reach = 135;
	Nose->Priority = 45;
}

void AAusterityGarage::Enter(uint32 Stage, bool bFresh)
{
	Now = Stage;
	// All that braking in front of the Militia. A checkpoint from before this existed gets it too.
	if (State == EFault::Sound && Stage >= AUS_STAGE_PETITION) Break();
}

void AAusterityGarage::Break()
{
	if (State == EFault::Pulling) return;
	bWorn = State == EFault::Fixed;
	State = EFault::Pulling;
	bNoticed = bPart = false;
	Guess = NAME_None;
	Ruled.Reset();
	Done = Hits = 0;
	Cash = 0;
	Goods.Reset();
	Remark.Reset();
	RemarkEnglish.Reset();
	Report(TEXT("pull"));
}

// ---- On the road ----

double AAusterityGarage::Strength() const
{
	if (State == EFault::Pulling) return Setting(TEXT("pull"), TEXT("toe"));
	// Hard rubber grips less than its neighbour until the road has taken the shine off.
	if (State == EFault::Fixed && Rubber == Hard && Clean < Setting(TEXT("wear"), TEXT("scrub")))
		return Setting(TEXT("pull"), TEXT("hard")) * (1 + UAusterityState::Get(this)->Rain);
	return 0;
}

void AAusterityGarage::LetGo()
{
	if (Applied == 0) return;
	if (const FDials Dials(Dacia()); Dials.Toe) *Dials.Toe -= Applied;
	Applied = 0;
}

void AAusterityGarage::Drive(float Seconds, AActor& Car)
{
	const IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(&Car);
	if (!Wheel || Seconds <= 0) return;
	const FAusterityVehicleStatus Is = Wheel->VehicleStatus();
	const float Speed = FVector::DotProduct(Car.GetVelocity(), Car.GetActorForwardVector()) / 100;
	const double Braking = FMath::Clamp((LastSpeed - Speed) / Seconds, 0.0, 12.0);
	LastSpeed = Speed;
	const FVector Here = Car.GetActorLocation();
	const double Moved = LastAt.IsZero() ? 0 : FVector::Dist2D(Here, LastAt) / 100;
	LastAt = Here;
	const bool bDriven = Is.Driver != EAusterityDriver::Nobody;
	const FDials Dials(&Car);

	// The pads heat what they hold.
	const double Work = bDriven && Speed > 1 && Braking > 1.5 ? Braking * Speed * Seconds * Setting(TEXT("pull"), TEXT("heat")) : 0;
	Hot[0] = FMath::Min(Hot[0] + Work, 170.0);
	Hot[1] = FMath::Min(Hot[1] + Work * (State == EFault::Pulling ? 0.05 : 0.9), 170.0);
	for (double& Side : Hot) Side *= FMath::Exp(-Seconds / 260);

	const double Pressed = bDriven && Speed > Setting(TEXT("pull"), TEXT("speed")) ? FMath::Clamp((Braking - 1.6) / 3.5, 0.0, 1.0) : 0;
	double Next = FMath::FInterpTo(Applied, Strength() * Pressed, Seconds, 9.0);
	if (FMath::Abs(Next) < 1e-4) Next = 0;
	if (Dials.Toe) *Dials.Toe += Next - Applied;
	Applied = Next;

	if (State == EFault::Pulling && !bNoticed)
	{
		Pulled = Pressed > 0.35 ? Pulled + Seconds : 0;
		const UAusterityStory* Story = UAusterityStory::Get(this);
		if (Pulled > 0.7 && Story && Story->MayTalk())
		{
			bNoticed = true;
			Tell(bWorn ? TEXT("wornOut") : TEXT("pull"));
			StoryWorld::Toast(this, TEXT("The Dacia pulls left when it brakes   /   Feel the front wheels, or ask nea Fănică at Scara B"), 6);
			Report(TEXT("noticed"));
		}
	}

	// A jump is a checkpoint or a lift, not driving.
	if (bDriven && Moved < 6 && State == EFault::Fixed)
	{
		Clean += Moved / 1000;
		Best = FMath::Max(Best, Clean);
		if (Rubber == Soft) Air = FMath::Min(Air + Moved / 1000 * Setting(TEXT("wear"), TEXT("leak")), 0.55);
	}
	if (Rubber == Soft && Dials.Tyres && Dials.Tyres->IsValidIndex(1))
	{
		float& Flat = (*Dials.Tyres)[1];
		// A quick repair elsewhere pumps this one up as well.
		if (Flat < Air - 0.02) Air = Flat;
		else Flat = FMath::Max(Flat, float(Air));
	}

	if (LastCondition >= 0 && LastCondition - Is.Condition > Setting(TEXT("wear"), TEXT("knock")) && State == EFault::Fixed)
	{
		Clean = 0;
		if (++Hits >= Setting(TEXT("wear"), TEXT("knocks"))) Break();
		else Report(TEXT("knock"), Hits);
	}
	LastCondition = Is.Condition;
}

void AAusterityGarage::Feel()
{
	const FString Reading = FString::Printf(TEXT("Front left %.0f °C   ·   front right %.0f °C"), Air0 + Hot[0], Air0 + Hot[1]);
	StoryWorld::Toast(this, Reading, 7);
	if (Hot[0] < 14) Tell(TEXT("cold"));
	else Tell(TEXT("felt"));
	Report(TEXT("felt"), Hot[0] - Hot[1]);
}

// ---- At the ramps ----

int32 AAusterityGarage::Price() const
{
	if (bWorn) return FMath::RoundToInt32(Setting(TEXT("prices"), TEXT("worn")));
	const TSharedPtr<FJsonObject> Part = Pick(TEXT("suspects"), Guess);
	const int32 Full = Part ? FMath::RoundToInt32(Number(*Part, TEXT("price"))) : 0;
	return bKnown ? FMath::RoundToInt32(Full * 0.75) : Full;
}

int32 AAusterityGarage::Worth() const
{
	int32 Sum = Cash;
	for (const FName Thing : Goods)
		if (const TSharedPtr<FJsonObject> Entry = Pick(TEXT("goods"), Thing)) Sum += FMath::RoundToInt32(Number(*Entry, TEXT("worth")));
	return Sum;
}

void AAusterityGarage::Again() { UAusterityLife::Get(this)->Show(TEXT("garage")); }

void AAusterityGarage::Visit()
{
	if (State == EFault::Sound) return Tell(TEXT("early"));
	if (UAusterityState::Get(this)->Stars() > 0) return Tell(TEXT("wanted"));
	if (State == EFault::Pulling)
	{
		if (!bNoticed) Tell(TEXT("tryIt"));
		else if (bKnown && Guess.IsNone() && Ruled.IsEmpty()) Tell(TEXT("again"));
		const AActor* Car = Dacia();
		if (!Car || FVector::Dist2D(Car->GetActorLocation(), Bay.At) > 3500)
		{
			StoryWorld::Toast(this, TEXT("Bring the yellow Dacia here first   /   Park it next to the ramps"), 5);
			return Tell(TEXT("bring"));
		}
		if (bPart && Done >= 2) Raise();
	}
	Again();
}

void AAusterityGarage::Suspect(FName Side)
{
	if (State != EFault::Pulling || bPart || !Pick(TEXT("suspects"), Side)) return;
	Guess = Side;
	Remark.Reset();
	RemarkEnglish.Reset();
	Report(TEXT("suspect"));
}

void AAusterityGarage::Offer(FName Thing)
{
	if (Thing == Money)
	{
		const int32 Note = 20;
		Cash = Cash + Note > FMath::Min(UAusterityState::Get(this)->Money(), 80) ? 0 : Cash + Note;
	}
	else if (Goods.Remove(Thing) == 0 && Pick(TEXT("goods"), Thing) && (Thing != Spare || bSpare)) Goods.Add(Thing);
	Remark.Reset();
	RemarkEnglish.Reset();
}

void AAusterityGarage::Shake()
{
	if (bPart || Guess.IsNone()) return;
	const int32 Gap = Price() - Worth();
	UAusterityState* Wallet = UAusterityState::Get(this);
	const auto Answer = [this](const TCHAR* Line) {
		const TSharedPtr<FJsonObject> Lines = Child(*Data, TEXT("lines"));
		const TSharedPtr<FJsonObject> Json = Lines ? Child(*Lines, Line) : nullptr;
		if (!Json) return;
		Remark = String(*Json, TEXT("text"));
		RemarkEnglish = String(*Json, TEXT("english"));
	};
	if (Gap > 0 || Wallet->Money() < Cash)
	{
		Answer(Gap > 30 ? TEXT("farOff") : TEXT("nearly"));
		return StoryWorld::Cue(this, TEXT("fail"));
	}
	if (Cash) Wallet->AddMoney(-Cash, TEXT("Nea Fănică · piese"));
	if (Goods.Contains(Spare)) bSpare = false;
	if (const FDials Dials(Dacia()); Goods.Contains(Petrol) && Dials.Fuel) *Dials.Fuel = FMath::Max(0.05f, *Dials.Fuel - float(Setting(TEXT("prices"), TEXT("litres"))));
	bPart = true;
	Done = 0;
	Answer(TEXT("deal"));
	StoryWorld::Cue(this, TEXT("cash"));
	Report(TEXT("deal"), Worth());
	Cash = 0;
	Goods.Reset();
	UAusterityStory::Get(this)->SaveSoon();
}

void AAusterityGarage::Turn(FName Step)
{
	const TArray<TSharedPtr<FJsonObject>> Steps = StoryJson::Children(*Data, TEXT("steps"));
	if (!bPart || !Steps.IsValidIndex(Done)) return;
	const int32 Which = Steps.IndexOfByPredicate([Step](const TSharedPtr<FJsonObject>& Entry) { return FName(String(*Entry, TEXT("id"))) == Step; });
	if (Which < Done) return;
	if (Which > Done)
	{
		// He explains, and nothing is lost but time.
		Remark = String(*Steps[Which], TEXT("early"));
		RemarkEnglish = String(*Steps[Which], TEXT("earlyEnglish"));
		return StoryWorld::Cue(this, TEXT("fail"));
	}
	Remark = String(*Steps[Which], TEXT("done"));
	RemarkEnglish = String(*Steps[Which], TEXT("doneEnglish"));
	StoryWorld::Cue(this, Step == TEXT("bleed") ? TEXT("pipeRight") : TEXT("key"));
	if (Step == TEXT("lift")) Raise();
	Report(Step, ++Done);
	if (Done < Steps.Num()) return;
	Lower();
	bPart = false;
	if (Guess != Right && !bWorn)
	{
		// The new part is fine. So was the old one.
		Ruled.Add(Guess);
		Guess = NAME_None;
		Done = 0;
		bNoticed = true;
		UAusterityLife::Get(this)->Close();
		Tell(TEXT("wrong"));
		Report(TEXT("wrong"));
	}
	else if (bWorn && !Rubber.IsNone()) Fit(Rubber);
	UAusterityStory::Get(this)->SaveSoon();
}

void AAusterityGarage::Fit(FName Choice)
{
	if (!Pick(TEXT("tyres"), Choice)) return;
	const bool bRepair = State == EFault::Pulling;
	const TArray<TSharedPtr<FJsonObject>> Steps = StoryJson::Children(*Data, TEXT("steps"));
	if (bRepair && Done < Steps.Num()) return;
	Rubber = Choice;
	Air = 0;
	LetGo();
	if (const FDials Dials(Dacia()); Dials.Tyres && Dials.Tyres->IsValidIndex(1)) (*Dials.Tyres)[1] = 0;
	State = EFault::Fixed;
	Hits = 0;
	Clean = 0;
	bCalled = false;
	UAusterityLife::Get(this)->Close();
	StoryWorld::Fade(this, 1.4f);
	StoryWorld::Cue(this, TEXT("doorShut"));
	Tell(bRepair ? Choice == Hard ? TEXT("fitHard") : TEXT("fitSoft") : TEXT("swap"));
	StoryWorld::Toast(this, TEXT("The Dacia brakes straight   /   The red hubcap is a loan"), 5);
	Report(TEXT("fixed"), Choice == Hard ? 1 : 2);
	if (UAusteritySave* File = UAusteritySave::Get(this))
	{
		// The escapes of the night garage are kept in the same section.
		const TSharedPtr<FJsonObject> Old = File->Section(EAusteritySlot::Profile, Section);
		const TSharedRef<FJsonObject> Next = Old ? MakeShared<FJsonObject>(*Old) : MakeShared<FJsonObject>();
		Next->SetStringField(TEXT("tyre"), Choice.ToString());
		Next->SetNumberField(TEXT("best"), Best);
		File->SetSection(EAusteritySlot::Profile, Section, Next);
		File->Flush(EAusteritySlot::Profile);
	}
	UAusterityStory::Get(this)->SaveSoon();
}

void AAusterityGarage::Pump()
{
	Air = 0;
	if (const FDials Dials(Dacia()); Dials.Tyres && Dials.Tyres->IsValidIndex(1)) (*Dials.Tyres)[1] = 0;
	StoryWorld::Cue(this, TEXT("pipeRight"));
	Report(TEXT("pump"));
}

/** For whoever brings it back without a scratch he does the dents as well. */
void AAusterityGarage::CheckUp()
{
	if (State != EFault::Fixed || Clean < Setting(TEXT("wear"), TEXT("careful"))) return;
	if (IAusterityVehicle* Car = Cast<IAusterityVehicle>(Dacia())) Car->Repair(1);
	Hits = 0;
	Air = 0;
	UAusterityLife::Get(this)->Close();
	StoryWorld::Fade(this, 1.4f);
	Tell(TEXT("careful"));
	Report(TEXT("careful"), Clean);
	UAusterityStory::Get(this)->SaveSoon();
}

FLifeForm AAusterityGarage::Page()
{
	FLifeForm Out;
	Out.Issuer = TEXT("Scara B   /   Atelierul din curte");
	Out.Speaker = TEXT("Nea Fănică");
	const auto Leave = [this, &Out] { Out.Row(TEXT("Mai trec eu"), TEXT("Come back later. Everything stays as it is"), [this] { UAusterityLife::Get(this)->Close(); }); };
	const auto Say = [this, &Out](const TCHAR* Key) {
		const TSharedPtr<FJsonObject> Pages = Child(*Data, TEXT("pages"));
		const TSharedPtr<FJsonObject> Json = Pages ? Child(*Pages, Key) : nullptr;
		if (!Json) return;
		Out.Title = String(*Json, TEXT("title"));
		Out.EnglishTitle = String(*Json, TEXT("englishTitle"));
		Out.Text = Remark.IsEmpty() ? String(*Json, TEXT("text")) : Remark;
		Out.English = Remark.IsEmpty() ? String(*Json, TEXT("english")) : RemarkEnglish;
	};
	const TArray<TSharedPtr<FJsonObject>> Steps = StoryJson::Children(*Data, TEXT("steps"));

	if (State == EFault::Fixed)
	{
		Say(TEXT("book"));
		const TSharedPtr<FJsonObject> On = Pick(TEXT("tyres"), Rubber);
		Out.Slips.Emplace(TEXT("Front right tyre"), On ? String(*On, TEXT("name")) : FString());
		Out.Slips.Emplace(TEXT("Without a scratch"), FString::Printf(TEXT("%.1f km   ·   best %.1f km"), Clean, Best));
		Out.Slips.Emplace(TEXT("Knocks on the caliper"), FString::Printf(TEXT("%d of %.0f"), Hits, Setting(TEXT("wear"), TEXT("knocks"))));
		if (Rubber == Soft) Out.Slips.Emplace(TEXT("Pressure"), FString::Printf(TEXT("%.1f bar"), 1.8 * (1 - Air)));
		const double Careful = Setting(TEXT("wear"), TEXT("careful"));
		if (Clean >= Careful) Out.Row(TEXT("Revizia omului atent"), TEXT("Dents out, paint touched up. Careful drivers pay nothing"), TEXT("0 lei"), [this] { CheckUp(); });
		if (Rubber == Soft && Air > 0.02) Out.Row(TEXT("Umflă roata"), TEXT("Pump up the patched tyre"), TEXT("0 lei"), [this] { Pump(); Again(); });
		const FName Other = Rubber == Soft ? Hard : Soft;
		if (const TSharedPtr<FJsonObject> Swap = Pick(TEXT("tyres"), Other))
			Out.Row(TEXT("Schimbă cauciucul"), TEXT("Put on the ") + String(*Swap, TEXT("short")), TEXT("15 lei"), [this, Other] {
				UAusterityState* Wallet = UAusterityState::Get(this);
				if (Wallet->Money() < 15) return UAusterityLife::Get(this)->Error(TEXT("You need 15 lei"));
				Wallet->AddMoney(-15, TEXT("Nea Fănică · vulcanizare"));
				Fit(Other);
			});
		Leave();
		return Out;
	}

	if (Guess.IsNone() && !bWorn)
	{
		Say(TEXT("diagnosis"));
		if (Hot[0] > 14) Out.Slips.Emplace(TEXT("Front left / front right"), FString::Printf(TEXT("%.0f °C   /   %.0f °C"), Air0 + Hot[0], Air0 + Hot[1]));
		for (const TSharedPtr<FJsonObject>& Entry : StoryJson::Children(*Data, TEXT("suspects")))
		{
			const FName Id(String(*Entry, TEXT("id")));
			if (!Ruled.Contains(Id)) Out.Row(String(*Entry, TEXT("title")), String(*Entry, TEXT("detail")), [this, Id] { Suspect(Id); Again(); });
		}
		Leave();
		return Out;
	}

	if (!bPart && Done < Steps.Num())
	{
		if (Guess.IsNone()) Guess = Right;
		const TSharedPtr<FJsonObject> Part = Pick(TEXT("suspects"), Guess);
		Say(bWorn ? TEXT("wornPart") : TEXT("barter"));
		Out.Slips.Emplace(TEXT("The part"), String(*Part, TEXT("part")));
		Out.Slips.Emplace(TEXT("He wants"), FString::Printf(TEXT("about %d lei, in anything"), Price()));
		Out.Slips.Emplace(TEXT("On the table"), FString::Printf(TEXT("worth %d"), Worth()));
		Out.Row(TEXT("Bani"), TEXT("Twenty more. All the way round takes them back"), FString::Printf(TEXT("%d lei"), Cash), [this] { Offer(Money); Again(); });
		for (const TSharedPtr<FJsonObject>& Entry : StoryJson::Children(*Data, TEXT("goods")))
		{
			const FName Id(String(*Entry, TEXT("id")));
			if (Id == Spare && !bSpare) continue;
			Out.Row(String(*Entry, TEXT("title")), String(*Entry, TEXT("detail")), Goods.Contains(Id) ? TEXT("✓") : TEXT(""), [this, Id] { Offer(Id); Again(); });
		}
		Out.Row(TEXT("Bate palma"), TEXT("Shake hands on it"), [this] { Shake(); Again(); });
		if (!bWorn) Out.Row(TEXT("Stai, că nu asta e"), TEXT("Wait. It’s something else"), [this] { Guess = NAME_None; Remark.Reset(); RemarkEnglish.Reset(); Again(); });
		Leave();
		return Out;
	}

	if (Done < Steps.Num())
	{
		Say(TEXT("ramps"));
		// Not in the order they are done.
		for (const FString& Id : { FString(TEXT("lift")), FString(TEXT("bleed")), FString(TEXT("nuts")), FString(TEXT("torque")), FString(TEXT("swap")) })
		{
			const int32 I = Steps.IndexOfByPredicate([&Id](const TSharedPtr<FJsonObject>& Entry) { return String(*Entry, TEXT("id")) == Id; });
			if (I < 0) continue;
			Out.Row(String(*Steps[I], TEXT("title")), String(*Steps[I], TEXT("detail")), I < Done ? TEXT("✓") : TEXT(""), [this, Step = FName(Id)] {
				Turn(Step);
				if (UAusterityLife::Get(this)->Page() == TEXT("garage")) Again();
			});
		}
		Leave();
		return Out;
	}

	Say(TEXT("tyre"));
	for (const TSharedPtr<FJsonObject>& Entry : StoryJson::Children(*Data, TEXT("tyres")))
		Out.Row(String(*Entry, TEXT("title")), String(*Entry, TEXT("detail")), [this, Id = FName(String(*Entry, TEXT("id")))] { Fit(Id); });
	return Out;
}

void AAusterityGarage::Raise()
{
	AActor* Car = Dacia();
	if (!Car || bOnRamps) return;
	const UStaticMeshComponent* Wheels[2] = { FrontWheel(*Car, -1), FrontWheel(*Car, 1) };
	const double Ahead = Wheels[1] ? Wheels[1]->GetRelativeLocation().X : 122, Out = Wheels[1] ? Wheels[1]->GetRelativeLocation().Y : 66;
	FStoryPose At = Bay;
	At.At.Z = StoryActors::Ground(GetWorld(), Bay.At, { Car }).Get(Bay.At.Z);
	const FTransform Floor(FRotator(0, At.Yaw, 0), At.At);
	FActorSpawnParameters Parameters;
	Parameters.Owner = this;
	AAusterityStoryProp* Prop = GetWorld()->SpawnActor<AAusterityStoryProp>(At.At, FRotator(0, At.Yaw, 0), Parameters);
	if (!Prop) return;
	Ramps = Prop;
	const double High = Setting(TEXT("ramp"), TEXT("height")) * 100;
	for (const int32 Side : { -1, 1 })
	{
		Prop->Model(TEXT("CarRamp"), FVector(Ahead, Out * Side, 0));
		Prop->Block(FVector(Ahead, Out * Side, High / 2), FVector(44, 34, High));
	}
	bOnRamps = true;
	StoryWorld::Fade(this, 1.2f);
	const double Nose0 = FMath::RadiansToDegrees(FMath::Atan2(High, Ahead * 2));
	Car->SetActorLocationAndRotation(Floor.TransformPosition(FVector(0, 0, High / 2 + 6)), FRotator(Nose0, At.Yaw, 0), false, nullptr, ETeleportType::ResetPhysics);
	LastAt = FVector::ZeroVector;
}

void AAusterityGarage::Lower()
{
	if (!bOnRamps) return;
	bOnRamps = false;
	AActor* Car = Dacia();
	if (Car && FVector::Dist2D(Car->GetActorLocation(), Bay.At) < 400)
	{
		// Backed off, onto level ground.
		const FVector Back = Bay.At - FRotator(0, Bay.Yaw, 0).Vector() * 150;
		const double Floor = StoryActors::Ground(GetWorld(), Back, { Car, Ramps.Get() }).Get(Back.Z);
		Car->SetActorLocationAndRotation(FVector(Back.X, Back.Y, Floor + 6), FRotator(0, Bay.Yaw, 0), false, nullptr, ETeleportType::ResetPhysics);
	}
	if (Ramps.IsValid()) Ramps->SetLifeSpan(0.05f);
	Ramps.Reset();
	LastAt = FVector::ZeroVector;
}

/** The hubcap that everybody in Scara B knows. */
void AAusterityGarage::Wear()
{
	AActor* Car = Dacia();
	const bool bOn = State == EFault::Fixed && Car;
	if (!bOn && Cap.IsValid()) Cap->DestroyComponent();
	if (!bOn || Cap.IsValid()) return;
	UStaticMeshComponent* Wheel = FrontWheel(*Car, 1);
	UStaticMesh* Mesh = Wheel ? LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Story/SM_RedCap.SM_RedCap")) : nullptr;
	if (!Mesh) return;
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(Car, NAME_None, RF_Transient);
	Part->SetStaticMesh(Mesh);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->ComponentTags.Add(TEXT("RedCap"));
	Part->SetupAttachment(Wheel);
	const FBox Tyre0 = Wheel->GetStaticMesh() ? Wheel->GetStaticMesh()->GetBoundingBox() : FBox(FVector(-28, -8, -28), FVector(28, 8, 28));
	Part->SetRelativeLocationAndRotation(FVector(0, Tyre0.Max.Y - 1.5, 0), FRotator(0, -90, 0));
	Part->RegisterComponent();
	Cap = Part;
}

void AAusterityGarage::Dress()
{
	const FVector Here = StoryWorld::Where(this);
	const bool bNear = FVector::Dist2D(Here, Stand.At) < Near * 100;
	FActorSpawnParameters Parameters;
	Parameters.Owner = this;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (bNear && !Fane.IsValid() && StoryActors::Ground(GetWorld(), Stand.At))
	{
		FStoryPose At = Stand;
		At.At = StoryWorld::Footing(this, Stand.At);
		const TSharedPtr<FJsonObject> Who = Child(*Data, TEXT("fane"));
		Fane = StoryActors::SpawnPerson(GetWorld(), TEXT("fanica"), At.Transform(), String(*Who, TEXT("outfit")), FMath::RoundToInt32(Number(*Who, TEXT("seed"))), TEXT("wait"));
	}
	else if (!bNear && Fane.IsValid()) Fane->Destroy();
	if (bNear && !Sign.IsValid())
	{
		if (const TOptional<double> Floor = StoryActors::Ground(GetWorld(), Board.At))
		{
			// Models look along their own -X.
			AAusterityStoryProp* Prop = GetWorld()->SpawnActor<AAusterityStoryProp>(FVector(Board.At.X, Board.At.Y, *Floor), FRotator(0, Board.Yaw + 180, 0), Parameters);
			if (Prop) Prop->Model(TEXT("TyreStand"), FVector::ZeroVector, FRotator::ZeroRotator, true);
			Sign = Prop;
		}
	}
	else if (!bNear && Sign.IsValid()) Sign->Destroy();
	Wear();

	// Weeks later he knows it from the street.
	const AActor* Car = Dacia();
	if (IsAfter() && !bCalled && Car && Fane.IsValid() && FVector::Dist2D(Car->GetActorLocation(), Stand.At) < 1600)
	{
		const UAusterityStory* Story = UAusterityStory::Get(this);
		if (!Story || !Story->MayTalk() || UAusterityState::Get(this)->HasPanel()) return;
		bCalled = true;
		Tell(State != EFault::Fixed ? TEXT("laterPulling") : Clean >= Setting(TEXT("wear"), TEXT("careful")) ? TEXT("laterCareful") : Rubber == Hard ? TEXT("laterHard") : TEXT("laterSoft"));
		Report(TEXT("recognised"), State == EFault::Fixed ? 1 : 0);
	}
}

void AAusterityGarage::Tick(float Seconds)
{
	Super::Tick(Seconds);
	if (!Data) return;
	if (AActor* Car = Dacia())
	{
		Drive(Seconds, *Car);
		Nose->SetActorLocation(Car->GetActorLocation() + Car->GetActorForwardVector() * 235 + FVector(0, 0, 70));
		// He may drive off the ramps when he likes. If he walks away, it is taken down for him, so that he can call it.
		if (bOnRamps && (FVector::Dist2D(Car->GetActorLocation(), Bay.At) > 500 || FVector::Dist2D(StoryWorld::Where(this), Bay.At) > 6000)) Lower();
	}
	if ((Wait -= Seconds) > 0) return;
	Wait = 0.3f;
	Dress();
}

TSharedRef<FJsonObject> AAusterityGarage::Save() const
{
	StoryJson::FList Out;
	for (const FName Side : Ruled) Out.Add(Side.ToString());
	return StoryJson::Make({ { TEXT("state"), State == EFault::Fixed ? TEXT("fixed") : State == EFault::Pulling ? TEXT("pulling") : TEXT("sound") },
		{ TEXT("noticed"), bNoticed }, { TEXT("part"), bPart }, { TEXT("worn"), bWorn }, { TEXT("spare"), bSpare }, { TEXT("called"), bCalled },
		{ TEXT("guess"), Guess.IsNone() ? FString() : Guess.ToString() }, { TEXT("tyre"), Rubber.IsNone() ? FString() : Rubber.ToString() }, { TEXT("ruled"), Out },
		{ TEXT("done"), Done }, { TEXT("hits"), Hits }, { TEXT("clean"), FMath::RoundToDouble(Clean * 100) / 100 }, { TEXT("best"), FMath::RoundToDouble(Best * 100) / 100 },
		{ TEXT("air"), FMath::RoundToDouble(Air * 1000) / 1000 } });
}

void AAusterityGarage::Load(const FJsonObject& Saved)
{
	const FString Kept = String(Saved, TEXT("state"));
	State = Kept == TEXT("fixed") ? EFault::Fixed : Kept == TEXT("pulling") ? EFault::Pulling : EFault::Sound;
	bNoticed = Flag(Saved, TEXT("noticed"));
	bPart = Flag(Saved, TEXT("part"));
	bWorn = Flag(Saved, TEXT("worn"));
	bSpare = !Saved.HasField(TEXT("spare")) || Flag(Saved, TEXT("spare"));
	bCalled = Flag(Saved, TEXT("called"));
	const FName Side(String(Saved, TEXT("guess"))), Choice(String(Saved, TEXT("tyre")));
	Guess = Pick(TEXT("suspects"), Side) ? Side : NAME_None;
	Rubber = Pick(TEXT("tyres"), Choice) ? Choice : NAME_None;
	// Half a repair without its first half is no repair.
	if (State == EFault::Fixed && Rubber.IsNone()) Rubber = Hard;
	if (Guess.IsNone()) bPart = false;
	Ruled.Reset();
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (Saved.TryGetArrayField(TEXT("ruled"), List))
		for (const TSharedPtr<FJsonValue>& Entry : *List)
			if (FString Name; Entry->TryGetString(Name) && FName(Name) != Right && Pick(TEXT("suspects"), FName(Name))) Ruled.Add(FName(Name));
	const int32 Steps = StoryJson::Children(*Data, TEXT("steps")).Num();
	Done = FMath::Clamp(FMath::RoundToInt32(Number(Saved, TEXT("done"))), 0, Steps);
	if (!bPart && Done < Steps) Done = 0;
	// The car is saved standing on level ground, so it goes up again.
	if (bPart && Done > 1) Done = 1;
	Hits = FMath::Clamp(FMath::RoundToInt32(Number(Saved, TEXT("hits"))), 0, 99);
	Clean = FMath::Clamp(Number(Saved, TEXT("clean")), 0.0, 1e5);
	Best = FMath::Clamp(Number(Saved, TEXT("best")), Clean, 1e5);
	Air = FMath::Clamp(Number(Saved, TEXT("air")), 0.0, 0.55);
}

void AAusterityGarage::EndPlay(const EEndPlayReason::Type Reason)
{
	LetGo();
	if (Cap.IsValid()) Cap->DestroyComponent();
	for (const TWeakObjectPtr<AAusterityStoryProp>& Prop : { Sign, Ramps })
		if (Prop.IsValid()) Prop->Destroy();
	if (Fane.IsValid()) Fane->Destroy();
	if (Nose) Nose->Destroy();
	if (Counter) Counter->Destroy();
	Super::EndPlay(Reason);
}
