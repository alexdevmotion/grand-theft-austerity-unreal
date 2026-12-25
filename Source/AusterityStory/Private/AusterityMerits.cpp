#include "AusterityMerits.h"

#include "AusterityAxes.h"
#include "AusterityEvents.h"
#include "AusterityInterfaces.h"
#include "AusterityLife.h"
#include "AusterityLog.h"
#include "AusterityNight.h"
#include "AusterityPlan.h"
#include "AusteritySave.h"
#include "AusterityState.h"
#include "AusterityStory.h"
#include "Engine/World.h"
#include "LifeData.h"

using StoryJson::Child;
using StoryJson::Children;
using StoryJson::Number;
using StoryJson::String;

namespace
{
	const TCHAR* const Slot = TEXT("medals");
	const FName Collections[] = { TEXT("spectrum"), TEXT("journey"), TEXT("relays"), TEXT("tripleGold") };
	const FName Emitters[] = { TEXT("pulse"), TEXT("scatter"), TEXT("arc") };
	bool IsSet(FName Id) { return MakeArrayView(Collections).Contains(Id); }
}

UAusterityMerits* UAusterityMerits::Get(const UObject* Context)
{
	const UWorld* World = Context ? Context->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UAusterityMerits>() : nullptr;
}

TStatId UAusterityMerits::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UAusterityMerits, STATGROUP_Tickables); }

void UAusterityMerits::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	UAusterityEvents* Events = UAusterityEvents::Get(this);
	if (!World.IsGameWorld() || !Events) return;
	const FJsonObject& Root = *FLifeData::Get().Root;
	for (const TSharedPtr<FJsonObject>& Json : Children(Root, TEXT("medals")))
	{
		FMedal& Next = Cabinet.AddDefaulted_GetRef();
		Next.Id = FName(String(*Json, TEXT("id")));
		Next.Group = String(*Json, TEXT("group"));
		Next.Title = String(*Json, TEXT("title"));
		Next.Goal = String(*Json, TEXT("goal"));
		Next.Hint = String(*Json, TEXT("hint"));
		Next.Total = FMath::Max(1, FMath::RoundToInt32(Number(*Json, TEXT("total"), 1)));
	}
	for (const TSharedPtr<FJsonObject>& Json : Children(Root, TEXT("outerStops"))) Stops.Add(AusterityAxes::FromRefGround(Number(*Json, TEXT("x")), Number(*Json, TEXT("z"))));
	Events->On(TEXT("feat")).AddUObject(this, &UAusterityMerits::OnFeat);
	Events->On(TEXT("player.detained")).AddUObject(this, &UAusterityMerits::OnDetained);
}

void UAusterityMerits::Deinitialize()
{
	if (UAusterityEvents* Events = UAusterityEvents::Get(this))
		for (const TCHAR* Name : { TEXT("feat"), TEXT("player.detained") }) Events->On(Name).RemoveAll(this);
	Super::Deinitialize();
}

void UAusterityMerits::Open(bool bCity)
{
	// A medal won in the last moment of the session before.
	if (bOpen && bDirty) Save();
	Marks.Reset();
	Sets.Reset();
	Pending.Reset();
	Last = NAME_None;
	bHunted = false;
	const UAusteritySave* File = UAusteritySave::Get(this);
	if (const TSharedPtr<FJsonObject> Saved = File ? File->Section(EAusteritySlot::Profile, Slot) : nullptr)
	{
		const TSharedPtr<FJsonObject> Bits = Child(*Saved, TEXT("sets"));
		for (const FMedal& Each : Cabinet)
		{
			const bool bSet = IsSet(Each.Id);
			const double Value = bSet ? (Bits ? Number(*Bits, *Each.Id.ToString()) : 0) : Number(*Saved, *Each.Id.ToString());
			// One bad number costs one medal and not the cabinet.
			if (!(Value > 0) || Value != FMath::FloorToDouble(Value) || Value > (bSet ? (1 << Each.Total) - 1 : Each.Total)) continue;
			if (bSet) Sets.Add(Each.Id, int32(Value));
			Marks.Add(Each.Id, bSet ? FMath::CountBits64(uint64(Value)) : int32(Value));
		}
		if (const FName Id(String(*Saved, TEXT("last"))); IsEarned(Id)) Last = Id;
	}
	bOpen = bCity;
	bDirty = false;
}

bool UAusterityMerits::IsEarned(FName Id) const
{
	const FMedal* Found = Medal(Id);
	return Found && Progress(Id) >= Found->Total;
}

int32 UAusterityMerits::Count() const
{
	int32 Out = 0;
	for (const FMedal& Each : Cabinet) Out += IsEarned(Each.Id);
	return Out;
}

void UAusterityMerits::Mark(FName Id, int32 Value)
{
	const FMedal* Found = Medal(Id);
	if (!Found) return;
	Value = FMath::Min(Value, Found->Total);
	if (Value <= Progress(Id)) return;
	Marks.Add(Id, Value);
	bDirty = true;
	if (Value < Found->Total) return;
	Last = Id;
	Pending.Add(Id);
}

void UAusterityMerits::Collect(FName Id, int32 Index)
{
	const FMedal* Found = Medal(Id);
	if (!Found || Index < 0 || Index >= Found->Total) return;
	const int32 Next = Sets.FindRef(Id) | 1 << Index;
	Sets.Add(Id, Next);
	Mark(Id, FMath::CountBits64(uint64(Next)));
}

void UAusterityMerits::Earn(FName Feat)
{
	if (const int32 Emitter = MakeArrayView(Emitters).Find(Feat); Emitter != INDEX_NONE) Collect(TEXT("spectrum"), Emitter);
	else
	{
		static const TSet<FName> Feats = { TEXT("combo"), TEXT("parry"), TEXT("contender"), TEXT("takeover"), TEXT("patrol"), TEXT("circuit"), TEXT("provisions"), TEXT("norm"), TEXT("getaway") };
		if (Feats.Contains(Feat)) Mark(Feat);
	}
}

void UAusterityMerits::OnFeat(const FAusterityEvent& Event)
{
	if (!bOpen) return;
	// What the coast, the pass, the metro and the water keep in their own books arrives as a count.
	static const TMap<FName, FName> Away = [] {
		TMap<FName, FName> Names{ { TEXT("metro"), TEXT("subway") } };
		for (const TCHAR* Id : { TEXT("subway"), TEXT("property"), TEXT("forumKey"), TEXT("doubles"), TEXT("checkmate"), TEXT("ringDance"), TEXT("swimTime"), TEXT("lakeTime"), TEXT("seaTime"),
			TEXT("tripleGold"), TEXT("cable"), TEXT("circuitBoard"), TEXT("saved"), TEXT("mountainBook"), TEXT("cheese"), TEXT("stageDriver"), TEXT("passDriver"), TEXT("raceGold") })
			Names.Add(Id, Id);
		return Names;
	}();
	if (const FName* Id = Away.Find(Event.Id)) Mark(*Id, Event.Value > 0 ? FMath::RoundToInt32(Event.Value) : Medal(*Id) ? Medal(*Id)->Total : 1);
	else Earn(Event.Id);
}

void UAusterityMerits::OnDetained(const FAusterityEvent&) { bHunted = false; }

void UAusterityMerits::Observe()
{
	const UAusterityState* State = UAusterityState::Get(this);
	const UAusterityStory* Story = UAusterityStory::Get(this);
	const UAusterityLife* Life = UAusterityLife::Get(this);
	const UAusterityPlan* Plan = UAusterityPlan::Get(this);
	if (Story->IsRunning())
	{
		const AusStoryState& Now = Story->Campaign().State;
		if (Now.stage >= AUS_STAGE_METER) Mark(TEXT("shift"));
		if (Now.stage >= AUS_STAGE_ALEX) Mark(TEXT("backup"));
		if (Now.stage >= AUS_STAGE_GATE) Mark(TEXT("broadcast"));
		if (Now.stage == AUS_STAGE_FREE) Mark(TEXT("house"));
		for (int32 I = 0; I < 6; I++)
			if (Story->Campaign().Took(I)) Collect(TEXT("relays"), I);
	}

	Mark(TEXT("paper"), Plan->File);
	if (Plan->Circuit > 0) Mark(TEXT("midnight"));
	Mark(TEXT("jobs"), Plan->Archive.Annexes());
	Mark(TEXT("tapes"), Plan->Archive.Tapes());
	if (Plan->Archive.HasMedal()) Mark(TEXT("rally"));

	if (Life->Mode() != UAusterityLife::EMode::Off)
	{
		const FLifeBook& Book = Life->Pocket.Book();
		const auto Bits = [](int32 Value) { return FMath::CountBits64(uint64(Value)); };
		Mark(TEXT("calendar"), Bits(Book.Papers & 15));
		Mark(TEXT("feast"), Bits(Book.Portions & 7));
		if (Book.Tuned) Mark(TEXT("tuning"));
		if (Book.Dinners) Mark(TEXT("supper"));
		if (Book.BestConcert >= 45) Mark(TEXT("festival"));
		Mark(TEXT("album"), Bits(Book.Visits & 255));
		Mark(TEXT("subway"), Bits(Book.Metro & 15));
		Mark(TEXT("property"), Bits(Book.Returned & 15));
		Mark(TEXT("prints"), Bits(Book.Prints & 255));
		if (Book.Passbook == 4) Mark(TEXT("prize"));
		if (Book.HotelKey == 2) Mark(TEXT("forumKey"));
		if (Book.VolleyWins) Mark(TEXT("doubles"));
		Mark(TEXT("checkmate"), Bits(Book.Mates & 7));
		if (Book.Dance >= 65) Mark(TEXT("ringDance"));
		if (Book.Checks) Mark(TEXT("norm"));
		if (Book.Ration || Book.Baskets) Mark(TEXT("provisions"));
		const TSharedPtr<FJsonObject> Waters = Child(*FLifeData::Get().Root, TEXT("waters"));
		const TPair<FName, int32> Times[] = { { TEXT("swimTime"), Book.SwimTime }, { TEXT("lakeTime"), Book.LakeTime }, { TEXT("seaTime"), Book.SeaTime } };
		for (int32 I = 0; I < 3; I++)
		{
			if (Times[I].Value <= 0) continue;
			Mark(Times[I].Key);
			const TSharedPtr<FJsonObject> Course = Waters ? Child(*Waters, *Times[I].Key.ToString()) : nullptr;
			if (Course && Times[I].Value <= FMath::RoundToInt32(Number(*Course, TEXT("gold")) * 100)) Collect(TEXT("tripleGold"), I);
		}
		if (Book.Crossings) Mark(TEXT("cable"));
		if (Book.Samplers) Mark(TEXT("circuitBoard"));
		if (Book.Salvage == 3) Mark(TEXT("saved"));
		Mark(TEXT("mountainBook"), Bits(Book.TrailBook & 31));
		if (Book.Dispatches) Mark(TEXT("cheese"));
		int32 Gold = 0;
		const TArray<TSharedPtr<FJsonObject>> Courses = Children(*FLifeData::Get().Root, TEXT("courses"));
		for (int32 I = 0; I < FMath::Min(4, Courses.Num()); I++)
		{
			if (Book.Rally[I] <= 0) continue;
			Mark(TEXT("stageDriver"));
			if (I == 3) Mark(TEXT("passDriver"));
			Gold += Book.Rally[I] <= FMath::RoundToInt32(Number(*Courses[I], TEXT("gold")) * 100);
		}
		Mark(TEXT("raceGold"), Gold);
	}

	const FVector Here = StoryWorld::Where(this);
	if (const IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(State->PlayerVehicle.Get()); Wheel && FMath::Abs(Wheel->VehicleStatus().SpeedKmh) >= 160) Mark(TEXT("redline"));
	// Each roadside venue counts as well as its timing gate on the ring.
	if (!IsEarned(TEXT("journey")))
		for (int32 I = 0; I < Stops.Num(); I++)
			if (FVector::Dist2D(Here, Stops[I]) <= 9500) Collect(TEXT("journey"), I);
	// Five stars outside a mission, shaken off without a night in the cells.
	if (Story->IsRunning() && Story->IsRestricted()) bHunted = false;
	else if (State->Stars() == 5) bHunted = true;
	else if (State->Stars() == 0 && bHunted)
	{
		bHunted = false;
		Mark(TEXT("getaway"));
	}
}

void UAusterityMerits::Save()
{
	bDirty = false;
	UAusteritySave* File = UAusteritySave::Get(this);
	if (!File) return;
	const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>(), Bits = MakeShared<FJsonObject>();
	for (const TPair<FName, int32>& Each : Marks) Out->SetNumberField(Each.Key.ToString(), Each.Value);
	for (const TPair<FName, int32>& Each : Sets) Bits->SetNumberField(Each.Key.ToString(), Each.Value);
	Out->SetObjectField(TEXT("sets"), Bits);
	if (!Last.IsNone()) Out->SetStringField(TEXT("last"), Last.ToString());
	File->SetSection(EAusteritySlot::Profile, Slot, Out);
	if (!File->Flush(EAusteritySlot::Profile)) UE_LOG(LogAusterity, Error, TEXT("The medals were not written"));
}

void UAusterityMerits::Tick(float Seconds)
{
	Super::Tick(Seconds);
	if (!bOpen || UAusterityStory::Get(this)->IsArriving() || UAusterityLife::Get(this)->IsArriving()) return;
	if ((Wait -= Seconds) <= 0)
	{
		Wait = 0.25f;
		Observe();
	}
	if (bDirty) Save();
	if ((Announce -= Seconds) > 0 || Pending.IsEmpty() || UAusterityState::Get(this)->HasPanel()) return;
	const FMedal& Next = *Medal(Pending[0]);
	Pending.RemoveAt(0);
	Announce = 4.2f;
	StoryWorld::Cue(this, TEXT("medal"));
	StoryWorld::Toast(this, FString::Printf(TEXT("%s   /   Achievement  %d of %d"), *Next.Title, Count(), Cabinet.Num()), 4);
	UAusterityEvents::Send(this, TEXT("medal"), Next.Id, Count());
}
