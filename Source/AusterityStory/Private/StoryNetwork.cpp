#include "StoryNetwork.h"

#include "AusterityAxes.h"
#include "AusterityData.h"
#include "AusterityEvents.h"
#include "AusterityLife.h"
#include "AusterityStory.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "StoryWorld.h"

using StoryJson::Child;
using StoryJson::Children;
using StoryJson::Number;
using StoryJson::String;

namespace
{
	/** Metres at which a manhole appears, and at which it is put away. */
	constexpr double Near = 90, Far = 115;
	const FName Stolen(TEXT("stolen")), Pool(TEXT("pool")), Home(TEXT("scara-b")), Valves(TEXT("victoriei"));

	FVector At(double X, double Y, double Z) { return AusterityAxes::FromRef(X, Y, Z); }

	FAusterityLine ReadLine(const FJsonObject& Json)
	{
		FAusterityLine Line;
		Line.Speaker = String(Json, TEXT("speaker"));
		Line.Text = String(Json, TEXT("text"));
		Line.English = String(Json, TEXT("english"));
		return Line;
	}

	/** The way from one manhole to the next, in words. */
	const TCHAR* Heading(const FVector& From, const FVector& To)
	{
		const FVector Way = AusterityAxes::ToRef(To) - AusterityAxes::ToRef(From);
		static const TCHAR* const Names[] = { TEXT("east"), TEXT("south-east"), TEXT("south"), TEXT("south-west"), TEXT("west"), TEXT("north-west"), TEXT("north"), TEXT("north-east") };
		return Names[(FMath::RoundToInt32(FMath::Atan2(Way.Z, Way.X) / (PI / 4)) + 8) % 8];
	}
}

// ---- The pipes ----

const FStoryNetwork& FStoryNetwork::Get()
{
	static const FStoryNetwork Network;
	return Network;
}

FStoryNetwork::FStoryNetwork()
{
	Root = AusterityData::Load(TEXT("story/network.json"));
	if (!Root) Root = MakeShared<FJsonObject>();
	Book = Child(*Root, TEXT("book"));
	if (!Book) Book = MakeShared<FJsonObject>();
	if (const TSharedPtr<FJsonObject> Model = Child(*Root, TEXT("model")))
	{
		Source = Number(*Model, TEXT("source"), Source);
		Back = Number(*Model, TEXT("back"), Back);
		Ground = Number(*Model, TEXT("ground"), Ground);
		Boiler = Number(*Model, TEXT("boiler"));
		Loss = Number(*Model, TEXT("loss"));
		Share = Number(*Model, TEXT("share"));
		Trickle = Number(*Model, TEXT("trickle"));
		Surge = Number(*Model, TEXT("surge"), 1);
		Ease = Number(*Model, TEXT("eased"));
	}
	for (const TSharedPtr<FJsonObject>& Json : Children(*Root, TEXT("nodes")))
	{
		FNode Node;
		Node.Id = FName(String(*Json, TEXT("id")));
		Node.Label = String(*Json, TEXT("label"));
		if (const TSharedPtr<FJsonObject> Spot = Child(*Json, TEXT("at"))) Node.At = At(Number(*Spot, TEXT("x")), Number(*Spot, TEXT("y")), Number(*Spot, TEXT("z")));
		// Listed from the boiler outwards, so the parent is already here.
		Node.From = Find(FName(String(*Json, TEXT("from"))));
		Node.Load = Number(*Json, TEXT("load"));
		Node.City = Number(*Json, TEXT("city"));
		if (const TSharedPtr<FJsonObject> Notes = Child(*Json, TEXT("note")))
			for (const TCHAR* State : { TEXT("stolen"), TEXT("city"), TEXT("block") })
				if (const TSharedPtr<FJsonObject> Note = Child(*Notes, State)) Node.Note.Add(State, ReadLine(*Note));
		Nodes.Add(MoveTemp(Node));
	}
}

int32 FStoryNetwork::Find(FName Id) const
{
	return Nodes.IndexOfByPredicate([Id](const FNode& Node) { return Node.Id == Id; });
}

TArray<FStoryNetwork::FFlow> FStoryNetwork::Solve(FName Supply, double Eased) const
{
	const bool bBefore = Supply.IsNone(), bCity = Supply == TEXT("city");
	const double Closed = FMath::Clamp(Eased, 0.0, 1.0);
	TArray<FFlow> Out;
	for (const FNode& Node : Nodes)
	{
		double Take = Node.Load;
		if (Node.Id == Pool) Take *= bBefore ? 1 - Closed : 0;
		else if (Node.Id == Home) Take *= Surge * (bBefore ? Trickle + Closed * Ease : 1);
		Out.Add({ Ground, Take + Node.City * (bCity ? 1 : Share) });
	}
	for (int32 I = Nodes.Num() - 1; I > 0; I--)
		if (Out.IsValidIndex(Nodes[I].From)) Out[Nodes[I].From].Flow += Out[I].Flow;
	for (int32 I = 0; I < Nodes.Num(); I++)
	{
		const int32 From = Nodes[I].From;
		if (From == INDEX_NONE)
		{
			Out[I].Celsius = FMath::Min(Source, Back + Boiler / FMath::Max(Out[I].Flow, 1.0));
			continue;
		}
		const double Metres = FVector::Dist2D(Nodes[I].At, Nodes[From].At) / 100;
		Out[I].Celsius = Ground + (Out[From].Celsius - Ground) * FMath::Exp(-Loss * Metres / FMath::Max(Out[I].Flow, 0.1));
	}
	return Out;
}

int32 FStoryNetwork::Next(int32 Node, const TArray<FFlow>& Flow) const
{
	int32 Best = INDEX_NONE;
	for (int32 I = 0; I < Nodes.Num(); I++)
		if (Nodes[I].From == Node && (Best == INDEX_NONE || Flow[I].Flow > Flow[Best].Flow)) Best = I;
	return Best;
}

FString FStoryNetwork::Reading(int32 Node, const TArray<FFlow>& Flow) const
{
	if (!Nodes.IsValidIndex(Node) || !Flow.IsValidIndex(Node)) return FString();
	const FFlow& Here = Flow[Node];
	const FString Sound = Here.Flow > 60 ? TEXT("roars") : Here.Flow > 12 ? TEXT("runs") : Here.Flow > 0.5 ? TEXT("trickles") : TEXT("stands");
	FString Way;
	const int32 On = Next(Node, Flow), From = Nodes[Node].From;
	if (On != INDEX_NONE && Here.Flow > 12) Way = FString::Printf(TEXT("%s %s to %s"), *Sound, Heading(Nodes[Node].At, Nodes[On].At), *Nodes[On].Label);
	else if (From != INDEX_NONE) Way = FString::Printf(TEXT("%s in from %s, %s"), *Sound, *Nodes[From].Label, Heading(Nodes[Node].At, Nodes[From].At));
	else Way = Sound;
	return FString::Printf(TEXT("%s   /   %d °C, %d m³ an hour. It %s"), *Nodes[Node].Label, FMath::RoundToInt32(Here.Celsius), FMath::RoundToInt32(Here.Flow), *Way);
}

// ---- The street ----

AAusterityNetwork::AAusterityNetwork()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.1f;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AAusterityNetwork::BeginPlay()
{
	Super::BeginPlay();
	const FStoryNetwork& Network = FStoryNetwork::Get();
	Stage.SetNum(Network.Nodes.Num());
	Solve();
	for (const FStoryNetwork::FFlow& Here : Flow) Felt.Add(Here.Celsius);
	const auto Free = [this] { return !StoryWorld::IsDriving(this) && !UAusterityState::Get(this)->HasPanel(); };
	const auto Add = [this](const FString& Id, const FVector& Where, TFunction<FString()> Prompt, TFunction<void()> Use) {
		AAusterityStoryPoint* Point = AAusterityStoryPoint::Spawn(GetWorld(), FName(*(TEXT("heat.") + Id)), Where + FVector(0, 0, 95), MoveTemp(Prompt), MoveTemp(Use));
		Point->Reach = 190;
		Point->Priority = 28;
		Points.Add(Point);
	};
	for (int32 I = 0; I < Network.Nodes.Num(); I++)
	{
		const FStoryNetwork::FNode& Node = Network.Nodes[I];
		const bool bValve = Node.Id == Valves;
		const auto CanEase = [this, bValve] { return bValve && bCopied && !bEased && Supply.IsNone(); };
		Add(Node.Id.ToString(), Node.At,
			[Free, CanEase] { return !Free() ? FString() : CanEase() ? FString(TEXT("Give valve 3 a quarter turn")) : FString(TEXT("Read the gauge")); },
			[this, I, CanEase] {
				if (CanEase()) EaseValve();
				else ReadGauge(I);
			});
		if (Node.Id != Pool) continue;
		const TSharedPtr<FJsonObject> Spot = Child(*Network.Book, TEXT("at"));
		if (Spot) Add(TEXT("book"), Node.At + At(Number(*Spot, TEXT("dx")), 0, Number(*Spot, TEXT("dz"))),
			[Free] { return Free() ? FString(TEXT("Open the valve book")) : FString(); }, [this] { OpenBook(); });
	}
}

void AAusterityNetwork::Solve() { Flow = FStoryNetwork::Get().Solve(Supply, bEased ? 0.25 : 0); }

void AAusterityNetwork::Set(FName Next)
{
	if (Next == Supply) return;
	Supply = Next;
	Solve();
}

double AAusterityNetwork::Celsius(FName Id) const
{
	const int32 Node = FStoryNetwork::Get().Find(Id);
	return Flow.IsValidIndex(Node) ? Flow[Node].Celsius : 0;
}

void AAusterityNetwork::Report(FName Id) const { UAusterityEvents::Send(this, TEXT("story.trail"), Id, Seen.Num()); }

void AAusterityNetwork::ReadGauge(int32 Node)
{
	const FStoryNetwork& Network = FStoryNetwork::Get();
	if (!Network.Nodes.IsValidIndex(Node)) return;
	const FStoryNetwork::FNode& Here = Network.Nodes[Node];
	Seen.Add(Here.Id);
	StoryWorld::Cue(this, Flow[Node].Flow > 12 ? TEXT("pipeReply") : TEXT("pipeLeft"));
	StoryWorld::Toast(this, Network.Reading(Node, Flow), 6);
	const UAusterityStory* Story = UAusterityStory::Get(this);
	const FAusterityLine* Note = Here.Note.Find(Supply.IsNone() ? Stolen : Supply);
	// A gauge does not interrupt a phone call.
	if (Note && Story && Story->MayTalk()) UAusterityState::Get(this)->Say(*Note);
	Report(Here.Id);
}

void AAusterityNetwork::Tell(const TSharedPtr<FJsonObject>& Line)
{
	if (Line) UAusterityState::Get(this)->Say(ReadLine(*Line));
}

void AAusterityNetwork::OpenBook()
{
	Seen.Add(TEXT("book"));
	Report(TEXT("book"));
	UAusterityLife::Get(this)->Show(TEXT("valvebook"));
}

FLifeForm AAusterityNetwork::Page()
{
	const FStoryNetwork& Network = FStoryNetwork::Get();
	FLifeForm Out;
	Out.Issuer = TEXT("I.D.G.B.   /   Căminul Primăverii");
	Out.Title = TEXT("Registru de manevră · Racord 3");
	Out.EnglishTitle = TEXT("Valve log · Branch 3");
	StoryJson::FList Rows;
	const auto Entry = [&](const FString& Year, const FJsonObject& Json) {
		const FString Text = String(Json, TEXT("text")), English = String(Json, TEXT("english"));
		Out.Text += (Out.Text.IsEmpty() ? TEXT("") : TEXT("\n")) + Year + TEXT("   ") + Text;
		Out.English += (Out.English.IsEmpty() ? TEXT("") : TEXT("\n")) + Year + TEXT("   ") + English;
		Rows.Add(StoryJson::Make({ { TEXT("year"), Year }, { TEXT("text"), Text }, { TEXT("english"), English } }));
	};
	for (const TSharedPtr<FJsonObject>& Json : StoryJson::Children(*Network.Book, TEXT("entries"))) Entry(String(*Json, TEXT("year")), *Json);
	const TSharedPtr<FJsonObject> Last = Child(*Network.Book, TEXT("last"));
	if (const TSharedPtr<FJsonObject> Now = Last && !Supply.IsNone() ? Child(*Last, *Supply.ToString()) : nullptr) Entry(TEXT("2039"), *Now);
	Out.Print = StoryJson::Make({ { TEXT("book"), Rows } });
	if (!bCopied && Supply.IsNone())
		Out.Row(TEXT("Copiază pagina"), TEXT("Fifty years of “temporary”"), [this] {
			UAusterityLife::Get(this)->Close();
			CopyPage();
		});
	Out.Row(TEXT("Pune registrul la loc"), TEXT("Put the book back"), [this] { UAusterityLife::Get(this)->Close(); });
	return Out;
}

void AAusterityNetwork::CopyPage()
{
	if (bCopied) return;
	bCopied = true;
	StoryWorld::Cue(this, TEXT("paper"));
	Tell(Child(*FStoryNetwork::Get().Root, TEXT("told")));
	Report(TEXT("copied"));
	UAusterityStory::Get(this)->SaveSoon();
}

void AAusterityNetwork::EaseValve()
{
	if (bEased || !bCopied || !Supply.IsNone()) return;
	bEased = true;
	Solve();
	StoryWorld::Cue(this, TEXT("pipeRight"));
	StoryWorld::Toast(this, FString::Printf(TEXT("Valve 3   /   A quarter turn. Scara B goes up to %d °C"), FMath::RoundToInt32(Celsius(Home))), 5);
	Tell(Child(*FStoryNetwork::Get().Root, TEXT("eased")));
	Report(TEXT("eased"));
	UAusterityStory::Get(this)->SaveSoon();
}

FStoryNetworkNews AAusterityNetwork::News() const
{
	FStoryNetworkNews Out;
	Out.Block = FMath::RoundToInt32(Celsius(Home));
	const TSharedPtr<FJsonObject> Log = Child(*FStoryNetwork::Get().Root, TEXT("log"));
	for (const TCHAR* Id : { TEXT("copied"), TEXT("eased") })
		if (const TSharedPtr<FJsonObject> Entry = Log && (Id == FString(TEXT("copied")) ? bCopied : bEased) ? Child(*Log, Id) : nullptr) Out.Log.Add(StoryJson::FObject(Entry.ToSharedRef()));
	return Out;
}

void AAusterityNetwork::Tick(float Seconds)
{
	Super::Tick(Seconds);
	for (int32 I = 0; I < Felt.Num(); I++)
	{
		Felt[I] = FMath::FInterpTo(Felt[I], Flow[I].Celsius, Seconds, 0.35);
		if (Stage[I].Dress.IsValid()) Warm(I);
	}
	Wait -= Seconds;
	if (Wait > 0) return;
	Wait = 0.7f;
	const FVector Here = StoryWorld::Where(this);
	for (int32 I = 0; I < Stage.Num(); I++)
	{
		const double Range = FVector::Dist2D(Here, FStoryNetwork::Get().Nodes[I].At) / 100;
		if (!Stage[I].Dress.IsValid() && Range < Near) Arrange(I, true);
		else if (Stage[I].Dress.IsValid() && Range > Far) Arrange(I, false);
	}
}

void AAusterityNetwork::Arrange(int32 Node, bool bHere)
{
	FHere& Now = Stage[Node];
	if (Now.Dress.IsValid()) Now.Dress->Destroy();
	Now = FHere();
	if (!bHere) return;
	const FStoryNetwork::FNode& Place = FStoryNetwork::Get().Nodes[Node];
	const TOptional<double> Ground = StoryActors::Ground(GetWorld(), Place.At);
	if (!Ground) return;
	FActorSpawnParameters Parameters;
	Parameters.Owner = this;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAusterityStoryProp* Prop = GetWorld()->SpawnActor<AAusterityStoryProp>(FVector(Place.At.X, Place.At.Y, *Ground), FRotator::ZeroRotator, Parameters);
	if (!Prop) return;
	Now.Dress = Prop;
	Prop->Model(TEXT("Manhole"));
	Now.Wet = Prop->Model(TEXT("WetPatch"));
	Now.Frost = Prop->Model(TEXT("FrostPatch"));
	const FVector Post = At(0.72, 0, 0);
	Prop->Model(TEXT("GaugePost"), Post, FRotator::ZeroRotator, true);
	Now.Needle = Prop->Model(TEXT("GaugeNeedle"), Post + At(0, 0.98, 0.066));
	Prop->Glow(Post + At(0, 1.12, 0.32), FLinearColor(1, 0.8f, 0.5f), 0.5f, 150);
	if (Place.Id == Valves) Now.Wheel = Prop->Model(TEXT("StreetValve"), At(-0.95, 0, 0), FRotator::ZeroRotator, true);
	if (Place.Id == Pool)
		if (const TSharedPtr<FJsonObject> Spot = Child(*FStoryNetwork::Get().Book, TEXT("at")))
		{
			const FVector Shelf = At(Number(*Spot, TEXT("dx")), 0, Number(*Spot, TEXT("dz")));
			Prop->Model(TEXT("ValveBook"), Shelf, FRotator::ZeroRotator, true);
			Prop->Glow(Shelf + At(0, 1.7, 0.5), FLinearColor(1, 0.75f, 0.45f), 2, 260);
		}
	// The world's own smoke, small and white.
	UStaticMeshComponent* Steam = NewObject<UStaticMeshComponent>(Prop);
	Steam->SetupAttachment(Prop->GetRootComponent());
	Steam->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/World/Weather/smoke.smoke")));
	Steam->SetRelativeLocation(At(0, 0.05, 0));
	Steam->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Steam->SetCastShadow(false);
	Steam->RegisterComponent();
	Prop->AddInstanceComponent(Steam);
	if (UMaterialInstanceDynamic* White = Steam->GetNumMaterials() ? Steam->CreateDynamicMaterialInstance(0) : nullptr)
		White->SetVectorParameterValue(TEXT("Tint"), FLinearColor(0.75f, 0.78f, 0.8f));
	Now.Steam = Steam;
	Warm(Node);
}

/** Steam, wet concrete, frost and the needle, all from one number. */
void AAusterityNetwork::Warm(int32 Node)
{
	const FHere& Now = Stage[Node];
	const double Heat = FMath::Clamp((Felt[Node] - 18) / 70, 0.0, 1.0);
	if (Now.Steam.IsValid())
	{
		Now.Steam->SetVisibility(Heat > 0.08);
		Now.Steam->SetRelativeScale3D(FVector(0.05 + 0.11 * Heat));
	}
	if (Now.Wet.IsValid())
	{
		Now.Wet->SetVisibility(Heat > 0.03);
		const double Spread = 0.5 + 0.7 * Heat;
		Now.Wet->SetRelativeScale3D(FVector(Spread, Spread, 1));
	}
	if (Now.Frost.IsValid()) Now.Frost->SetVisibility(Felt[Node] < 14);
	// 0 to 120 degrees over three quarters of the dial, clockwise as seen by the reader.
	if (Now.Needle.IsValid()) Now.Needle->SetRelativeRotation(FRotator(0, 0, -135 + 270 * FMath::Clamp(Felt[Node] / 120, 0.0, 1.0)));
	if (Now.Wheel.IsValid()) Now.Wheel->SetRelativeRotation(FRotator(0, bEased ? 90 : 0, 0));
}

TSharedRef<FJsonObject> AAusterityNetwork::Save() const
{
	const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	TArray<TSharedPtr<FJsonValue>> Read;
	for (const FName Id : Seen) Read.Add(MakeShared<FJsonValueString>(Id.ToString()));
	Out->SetArrayField(TEXT("read"), Read);
	Out->SetBoolField(TEXT("copied"), bCopied);
	Out->SetBoolField(TEXT("eased"), bEased);
	return Out;
}

void AAusterityNetwork::Load(const FJsonObject& Saved)
{
	Seen.Reset();
	TArray<FString> Read;
	Saved.TryGetStringArrayField(TEXT("read"), Read);
	for (const FString& Id : Read)
		if (Id == TEXT("book") || FStoryNetwork::Get().Find(FName(Id)) != INDEX_NONE) Seen.Add(FName(Id));
	bCopied = StoryJson::Flag(Saved, TEXT("copied"));
	bEased = bCopied && StoryJson::Flag(Saved, TEXT("eased"));
	Solve();
	for (int32 I = 0; I < Felt.Num(); I++) Felt[I] = Flow[I].Celsius;
}

void AAusterityNetwork::EndPlay(const EEndPlayReason::Type Reason)
{
	for (int32 I = 0; I < Stage.Num(); I++) Arrange(I, false);
	for (AAusterityStoryPoint* Point : Points)
		if (Point) Point->Destroy();
	Points.Reset();
	Super::EndPlay(Reason);
}
