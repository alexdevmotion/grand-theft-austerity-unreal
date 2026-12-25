#include "StoryAfter.h"

#include "AusterityAxes.h"
#include "AusterityData.h"
#include "AusterityEvents.h"
#include "AusteritySave.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/World.h"
#include "StoryJson.h"
#include "StoryWorld.h"

using StoryJson::Child;
using StoryJson::Children;
using StoryJson::Number;
using StoryJson::String;

namespace
{
	using EShape = AAusterityStoryProp::EShape;
	const TCHAR* const SaveSection = TEXT("riser");
	/** Metres at which a corner comes to life, and at which it is put away. */
	constexpr double Near = 85, Far = 110;
	/** Seconds to fill the tub with 38 degrees for everybody, and with 60 for one staircase. */
	constexpr float Slow = 150, Fast = 55;

	FVector At(double X, double Y, double Z) { return AusterityAxes::FromRef(X, Y, Z); }
	FVector Size(double W, double H, double D) { return AusterityAxes::SizeFromRef(W, H, D); }

	FAusterityLine ReadLine(const FJsonObject& Json)
	{
		FAusterityLine Line;
		Line.Speaker = String(Json, TEXT("speaker"));
		Line.Text = String(Json, TEXT("text"));
		Line.English = String(Json, TEXT("english"));
		return Line;
	}
}

// ---- Data ----

const FStoryAfter& FStoryAfter::Get()
{
	static const FStoryAfter After;
	return After;
}

FStoryAfter::FStoryAfter()
{
	const TSharedPtr<FJsonObject> Root = AusterityData::Load(TEXT("story/after.json"));
	Riser = Root ? Child(*Root, TEXT("riser")) : nullptr;
	if (!Riser) Riser = MakeShared<FJsonObject>();
	if (!Root) return;
	for (const TSharedPtr<FJsonObject>& Json : Children(*Root, TEXT("places")))
	{
		FStoryAfterPlace& Place = Places.AddDefaulted_GetRef();
		Place.Id = FName(String(*Json, TEXT("id")));
		const TSharedPtr<FJsonObject> Spot = Child(*Json, TEXT("at"));
		if (Spot) Place.At = FStoryPlaces::Pose(*Spot);
		Place.Reach = Number(*Json, TEXT("reach"), 3);
		if (const TSharedPtr<FJsonObject> View = Child(*Json, TEXT("view")))
		{
			Place.View.At = Place.At.At + At(Number(*View, TEXT("dx")), 0, Number(*View, TEXT("dz")));
			Place.View.Yaw = AusterityAxes::YawFromRef(Number(*View, TEXT("yaw")));
		}
		Place.Verb = String(*Json, TEXT("prompt"));
		for (const TCHAR* Ending : { TEXT("city"), TEXT("block") })
			for (const TSharedPtr<FJsonObject>& Line : Children(*Json, Ending)) Place.Lines.FindOrAdd(Ending).Add(ReadLine(*Line));
		for (const TSharedPtr<FJsonObject>& Neighbour : Children(*Json, TEXT("people")))
		{
			FStoryAfterPlace::FNeighbour& Person = Place.People.AddDefaulted_GetRef();
			Person.Speaker = String(*Neighbour, TEXT("speaker"));
			Person.Outfit = String(*Neighbour, TEXT("outfit"));
			Person.Seed = FMath::RoundToInt32(Number(*Neighbour, TEXT("seed")));
			Person.At.At = Place.At.At + At(Number(*Neighbour, TEXT("dx")), 0, Number(*Neighbour, TEXT("dz")));
			Person.At.Yaw = AusterityAxes::YawFromRef(Number(*Neighbour, TEXT("yaw")));
			TArray<FString> In;
			Neighbour->TryGetStringArrayField(TEXT("in"), In);
			for (const FString& Ending : In) Person.In.Add(FName(Ending));
		}
	}
}

FAusterityLine FStoryAfter::Note(const TCHAR* Group, const FString& Name) const
{
	const TSharedPtr<FJsonObject> From = Child(*Riser, Group);
	const TSharedPtr<FJsonObject> Found = From && !Name.IsEmpty() ? Child(*From, *Name) : From;
	return Found ? ReadLine(*Found) : FAusterityLine();
}

FString FStoryAfter::Signature(const UObject* Context)
{
	const UAusteritySave* Save = UAusteritySave::Get(Context);
	const TSharedPtr<FJsonObject> Kept = Save ? Save->Section(EAusteritySlot::Profile, SaveSection) : nullptr;
	const FString By = Kept ? String(*Kept, TEXT("by")) : FString();
	return By == TEXT("ilie") || By == TEXT("anica") || By == TEXT("block") ? By : FString();
}

void FStoryAfter::Sign(const UObject* Context, const FString& By)
{
	UAusteritySave* Save = UAusteritySave::Get(Context);
	if (!Save) return;
	Save->SetSection(EAusteritySlot::Profile, SaveSection, StoryJson::Make({ { TEXT("by"), By } }));
	Save->Flush(EAusteritySlot::Profile);
}

// ---- The street ----

AAusterityAftermath::AAusterityAftermath()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.1f;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AAusterityAftermath::Set(FName Next)
{
	if (Next == Ending && Points.Num()) return;
	const TArray<FStoryAfterPlace>& Places = FStoryAfter::Get().Places;
	Stage.SetNum(Places.Num());
	for (int32 I = 0; I < Places.Num(); I++) Arrange(I, false);
	Ending = Next;
	Wait = 0;
	if (Points.Num() || Ending.IsNone()) return;
	for (const FStoryAfterPlace& Place : Places)
	{
		const FName Id = Place.Id;
		AAusterityStoryPoint* Point = AAusterityStoryPoint::Spawn(GetWorld(), FName(*(TEXT("after.") + Id.ToString())), Place.At.At + FVector(0, 0, 110),
			[this, &Place] { return Place.Lines.Contains(Ending) && !StoryWorld::IsDriving(this) ? Place.Verb : FString(); }, [this, Id] { Talk(Id); });
		Point->Reach = Place.Reach * 100;
		Point->Priority = 35;
		Points.Add(Point);
	}
}

void AAusterityAftermath::Talk(FName Id)
{
	const TArray<FStoryAfterPlace>& Places = FStoryAfter::Get().Places;
	const int32 Index = Places.IndexOfByPredicate([Id](const FStoryAfterPlace& Place) { return Place.Id == Id; });
	if (!Places.IsValidIndex(Index)) return;
	const TArray<FAusterityLine>* Lines = Places[Index].Lines.Find(Ending);
	if (!Lines || Lines->IsEmpty()) return;
	int32& Count = Seen.FindOrAdd(Id);
	FAusterityLine Line = (*Lines)[Count % Lines->Num()];
	Count++;
	if (AActor* Voice = Stage[Index].Voices.FindRef(Line.Speaker).Get())
	{
		Line.SpeakerActor = Voice;
		if (IAusterityPerson* Person = Cast<IAusterityPerson>(Voice))
		{
			Person->LookAt(StoryWorld::Player(this));
			Person->PlayGesture(TEXT("talk"), 3);
		}
	}
	if (Id == TEXT("bath")) StoryWorld::Cue(this, TEXT("well"));
	else if (Line.Speaker == TEXT("Canal 0")) StoryWorld::Cue(this, TEXT("tune"));
	UAusterityState::Get(this)->Say(Line);
	UAusterityEvents::Send(this, TEXT("story.after"), Id, Count, Places[Index].At.At);
}

void AAusterityAftermath::Tick(float Seconds)
{
	Super::Tick(Seconds);
	if (Ending.IsNone()) return;
	const bool bBlock = Ending == TEXT("block");
	Level = FMath::Min(1.f, Level + Seconds / (bBlock ? Fast : Slow));
	if (Water) Water->SetRelativeLocation(At(0, 0.06 + 0.4 * Level, 1.3));
	Wait -= Seconds;
	if (Wait > 0) return;
	Wait = 0.7f;
	const FVector Here = StoryWorld::Where(this);
	const TArray<FStoryAfterPlace>& Places = FStoryAfter::Get().Places;
	for (int32 I = 0; I < Places.Num(); I++)
	{
		const double Range = FVector::Dist2D(Here, Places[I].At.At) / 100;
		if (!Stage[I].bHere && Range < Near && Places[I].Lines.Contains(Ending) && StoryActors::Ground(GetWorld(), Places[I].At.At)) Arrange(I, true);
		else if (Stage[I].bHere && Range > Far) Arrange(I, false);
	}
}

void AAusterityAftermath::Arrange(int32 Index, bool bHere)
{
	FHere& Now = Stage[Index];
	const FStoryAfterPlace& Place = FStoryAfter::Get().Places[Index];
	if (!bHere)
	{
		for (const TWeakObjectPtr<AActor>& Body : Now.Bodies)
			if (Body.IsValid()) Body->Destroy();
		if (Now.Dress.IsValid())
		{
			if (Place.Id == TEXT("bath")) Water = nullptr;
			Now.Dress->Destroy();
		}
		Now = FHere();
		return;
	}
	Now.bHere = true;
	FActorSpawnParameters Parameters;
	Parameters.Owner = this;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AAusterityStoryProp* Prop = GetWorld()->SpawnActor<AAusterityStoryProp>(Place.At.At, FRotator::ZeroRotator, Parameters))
	{
		Now.Dress = Prop;
		// People waiting in line are heard before they are seen.
		if (Place.Id == TEXT("tap") || (Place.Id == TEXT("laundry") && Ending == TEXT("city"))) Prop->Tags.Add(TEXT("Audio:chatter"));
		Dress(Place, *Prop);
	}
	for (const FStoryAfterPlace::FNeighbour& Person : Place.People)
	{
		if (!Person.In.Contains(Ending)) continue;
		AActor* Body = StoryActors::SpawnPerson(GetWorld(), FName(*FString::Printf(TEXT("after%d"), Person.Seed)), Person.At.Transform(), Person.Outfit, Person.Seed,
			Person.Speaker.IsEmpty() ? TEXT("greet") : TEXT("chat"));
		if (!Body) continue;
		Now.Bodies.Add(Body);
		if (!Person.Speaker.IsEmpty()) Now.Voices.Add(Person.Speaker, Body);
	}
}

void AAusterityAftermath::Dress(const FStoryAfterPlace& Place, AAusterityStoryProp& Prop)
{
	const bool bBlock = Ending == TEXT("block");
	const FLinearColor Zinc(0.42f, 0.45f, 0.46f), Iron(0.09f, 0.1f, 0.1f), Wood(0.2f, 0.11f, 0.05f), Linen(0.75f, 0.74f, 0.68f), Rubber(0.25f, 0.03f, 0.02f), Copper(0.5f, 0.2f, 0.09f);
	const FLinearColor Pails[] = { FLinearColor(0.05f, 0.14f, 0.42f), FLinearColor(0.5f, 0.05f, 0.04f), FLinearColor(0.65f, 0.6f, 0.5f), Zinc };
	const auto Pail = [&](double X, double Z, int32 Colour) {
		Prop.Part(EShape::Cylinder, At(X, 0.15, Z), FVector(29, 29, 30), Pails[Colour % 4]);
		Prop.Part(EShape::Cylinder, At(X, 0.302, Z), FVector(26, 26, 0.6), FLinearColor(0.1f, 0.2f, 0.22f));
	};
	if (Place.Id == TEXT("bath"))
	{
		// There is no bathroom at No. 16, so the zinc tub stands in the kitchen like it always has.
		const double Z = 1.3;
		Prop.Part(EShape::Box, At(0, 0.05, Z), Size(1.5, 0.04, 0.68), Zinc, FRotator::ZeroRotator, true);
		for (const double Side : { -1.0, 1.0 })
		{
			Prop.Part(EShape::Box, At(0, 0.29, Z + Side * 0.33), Size(1.5, 0.52, 0.03), Zinc, FRotator::ZeroRotator, true);
			Prop.Part(EShape::Box, At(Side * 0.74, 0.29, Z), Size(0.03, 0.52, 0.68), Zinc, FRotator::ZeroRotator, true);
			Prop.Part(EShape::Cylinder, At(0, 0.55, Z + Side * 0.33), FVector(4, 4, 152), Zinc, FRotator(0, 0, 90));
		}
		Water = Prop.Part(EShape::Box, At(0, 0.06 + 0.4 * Level, Z), Size(1.44, 0.02, 0.62), bBlock ? FLinearColor(0.3f, 0.45f, 0.45f) : FLinearColor(0.12f, 0.3f, 0.34f));
		// A hose from the kitchen tap, over the rim.
		Prop.Part(EShape::Cylinder, At(-0.95, 0.6, Z + 0.1), FVector(3.4, 3.4, 58), Rubber, FRotator(0, 0, 78));
		Prop.Part(EShape::Cylinder, At(-0.67, 0.5, Z + 0.1), FVector(3.4, 3.4, 22), Rubber);
		Prop.Part(EShape::Box, At(0.55, 0.59, Z), Size(0.32, 0.05, 0.12), Linen);
		Prop.Glow(At(0, 1.7, Z), FLinearColor(1, 0.75f, 0.45f), 2.2f, 340);
	}
	else if (Place.Id == TEXT("laundry"))
	{
		// The kiosk's street side is 1.4 m behind the counter.
		Prop.Part(EShape::Box, At(-1.37, 2.72, 0), Size(0.08, 0.5, 4.6), bBlock ? FLinearColor(0.12f, 0.12f, 0.12f) : FLinearColor(0.03f, 0.2f, 0.34f));
		Prop.Sign(TEXT("SPĂLĂTORIA NR. 32"), At(-1.31, 2.72, 0), 90, 34, bBlock ? FColor(150, 146, 136) : FColor(250, 240, 210));
		Prop.Part(EShape::Box, At(-1.34, 1.72, 1.55), Size(0.03, 0.42, 1.3), Linen);
		Prop.Sign(bBlock ? TEXT("ÎNCHIS\nN-AVEM APĂ CALDĂ") : TEXT("DESCHIS\nAPĂ CALDĂ ORA 6-22"), At(-1.31, 1.72, 1.55), 90, 13, bBlock ? FColor(150, 20, 18) : FColor(20, 70, 40));
		if (bBlock)
		{
			// Bundles nobody has washed.
			for (int32 I = 0; I < 5; I++) Prop.Part(EShape::Sphere, At(-1.0 + (I % 2) * 0.2, 0.24 + (I / 3) * 0.36, -1.9 + (I % 3) * 0.62), FVector(58, 50, 46), I % 2 ? Linen : FLinearColor(0.3f, 0.1f, 0.12f));
			return;
		}
		// Sheets on the line, and light behind them.
		for (const double Z : { 2.9, 6.5 }) Prop.Part(EShape::Cylinder, At(-0.6, 1.1, Z), FVector(6, 6, 220), Iron, FRotator::ZeroRotator, true);
		Prop.Part(EShape::Cylinder, At(-0.6, 2.12, 4.7), FVector(1.2, 1.2, 360), Linen, FRotator(90, 0, 0));
		for (int32 I = 0; I < 3; I++) Prop.Part(EShape::Box, At(-0.6, 1.5, 3.55 + I * 1.15), Size(0.02, 1.2, 0.95), I == 1 ? FLinearColor(0.5f, 0.62f, 0.7f) : Linen);
		for (int32 I = 0; I < 3; I++) Prop.Part(EShape::Sphere, At(0.95 + I * 1.1, 0.22, 1.05), FVector(48, 42, 42), I % 2 ? FLinearColor(0.35f, 0.12f, 0.1f) : Linen);
		Prop.Glow(At(-0.9, 2.35, 0), FLinearColor(1, 0.78f, 0.5f), 14, 900);
	}
	else if (Place.Id == TEXT("tap"))
	{
		// A pipe out of the cellar window with a brass tap on it, and buckets in the order of arrival.
		Prop.Part(EShape::Cylinder, At(-1.5, 0.55, 0), FVector(5, 5, 110), Copper, FRotator::ZeroRotator, true);
		Prop.Part(EShape::Cylinder, At(-2.1, 0.22, 0), FVector(5, 5, 120), Copper, FRotator(0, 0, 90));
		Prop.Part(EShape::Cylinder, At(-1.38, 1.02, 0), FVector(4, 4, 24), FLinearColor(0.45f, 0.28f, 0.08f), FRotator(0, 0, 90));
		Prop.Part(EShape::Cylinder, At(-1.27, 0.66, 0), FVector(1.6, 1.6, 70), FLinearColor(0.5f, 0.62f, 0.65f));
		Prop.Part(EShape::Box, At(-1.5, 1.42, 0), Size(0.03, 0.3, 0.62), Linen);
		Prop.Sign(TEXT("60 °C\nCÂTE DOUĂ GĂLEȚI"), At(-1.47, 1.42, 0), 90, 9, FColor(150, 20, 18));
		for (int32 I = 0; I < 9; I++) Pail(-0.85 + (I % 2) * 0.38, -0.2 - I * 0.68, I * 3 + 1);
		Prop.Glow(At(-1.1, 2.3, 0), FLinearColor(1, 0.72f, 0.42f), 9, 800);
	}
	else if (Place.Id == TEXT("bank"))
	{
		Prop.Part(EShape::Box, At(0, 0.42, 1.7), Size(1.7, 0.06, 0.42), Wood, FRotator::ZeroRotator, true);
		for (const double Side : { -0.7, 0.7 }) Prop.Part(EShape::Box, At(Side, 0.2, 1.7), Size(0.08, 0.4, 0.38), Iron);
		Prop.Part(EShape::Box, At(-0.4, 0.48, 1.7), Size(0.5, 0.06, 0.3), bBlock ? FLinearColor(0.2f, 0.25f, 0.32f) : FLinearColor(0.6f, 0.12f, 0.1f));
		if (!bBlock) Prop.Part(EShape::Cylinder, At(0.45, 0.6, 1.7), FVector(10, 10, 30), FLinearColor(0.55f, 0.08f, 0.06f));
		Pail(0.95, 1.5, bBlock ? 3 : 0);
	}
	else if (Place.Id == TEXT("argument"))
	{
		// The radio from somebody's kitchen, on a folding table.
		Prop.Part(EShape::Box, At(-1.6, 0.72, 0), Size(0.7, 0.04, 1.1), Wood, FRotator::ZeroRotator, true);
		for (const double X : { -1.88, -1.32 })
			for (const double Z : { -0.45, 0.45 }) Prop.Part(EShape::Box, At(X, 0.36, Z), Size(0.04, 0.72, 0.04), Iron);
		Prop.Part(EShape::Box, At(-1.65, 0.89, 0), Size(0.22, 0.3, 0.56), FLinearColor(0.22f, 0.09f, 0.03f));
		Prop.Part(EShape::Box, At(-1.53, 0.92, 0.1), Size(0.02, 0.18, 0.28), FLinearColor(0.55f, 0.46f, 0.3f));
		Prop.Part(EShape::Box, At(-1.53, 0.8, 0), Size(0.02, 0.05, 0.48), FLinearColor(1, 0.65f, 0.25f));
		Prop.Part(EShape::Cylinder, At(-1.65, 1.3, -0.2), FVector(0.8, 0.8, 55), Iron);
		Prop.Glow(At(-1.3, 1.3, 0), FLinearColor(1, 0.7f, 0.4f), 3, 420);
	}
}

TSharedRef<FJsonObject> AAusterityAftermath::Save() const
{
	const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>(), Counts = MakeShared<FJsonObject>();
	for (const TPair<FName, int32>& Place : Seen) Counts->SetNumberField(Place.Key.ToString(), Place.Value);
	Out->SetObjectField(TEXT("heard"), Counts);
	Out->SetNumberField(TEXT("bath"), Level);
	return Out;
}

void AAusterityAftermath::Load(const FJsonObject& Saved)
{
	Seen.Reset();
	const TSharedPtr<FJsonObject> Counts = Child(Saved, TEXT("heard"));
	for (const FStoryAfterPlace& Place : FStoryAfter::Get().Places)
		if (const int32 Count = Counts ? FMath::Clamp(FMath::RoundToInt32(Number(*Counts, *Place.Id.ToString())), 0, 9999) : 0) Seen.Add(Place.Id, Count);
	Level = FMath::Clamp(Number(Saved, TEXT("bath")), 0.0, 1.0);
}

void AAusterityAftermath::EndPlay(const EEndPlayReason::Type Reason)
{
	for (int32 I = 0; I < Stage.Num(); I++) Arrange(I, false);
	for (AAusterityStoryPoint* Point : Points)
		if (Point) Point->Destroy();
	Points.Reset();
	Super::EndPlay(Reason);
}
