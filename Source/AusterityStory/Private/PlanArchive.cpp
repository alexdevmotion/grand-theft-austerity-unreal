#include "PlanArchive.h"

#include "AusterityAxes.h"
#include "StoryJson.h"

using StoryJson::Child;
using StoryJson::Number;

void FPlanRun::Sample(const FVector& At, double YawDegrees)
{
	const FVector Ref = AusterityAxes::ToRef(At);
	Samples.Add(FMath::RoundToInt32(Ref.X * 100));
	Samples.Add(FMath::RoundToInt32(Ref.Z * 100));
	Samples.Add(FMath::RoundToInt32(FMath::UnwindRadians(AusterityAxes::YawToRef(YawDegrees)) * 1000));
}

FTransform FPlanRun::At(double Seconds) const
{
	const int32 Count = Samples.Num() / 3;
	if (!Count) return FTransform::Identity;
	const double Place = FMath::Clamp(Seconds * 10, 0.0, double(Count - 1));
	const int32 I = FMath::FloorToInt32(Place), J = FMath::Min(I + 1, Count - 1);
	const double Share = Place - I;
	const double X = FMath::Lerp(double(Samples[I * 3]), double(Samples[J * 3]), Share) / 100;
	const double Z = FMath::Lerp(double(Samples[I * 3 + 1]), double(Samples[J * 3 + 1]), Share) / 100;
	const double Turn = FMath::UnwindRadians((Samples[J * 3 + 2] - Samples[I * 3 + 2]) / 1000.0);
	return FTransform(AusterityAxes::RotationFromRef(Samples[I * 3 + 2] / 1000.0 + Turn * Share), AusterityAxes::FromRefGround(X, Z));
}

const TArray<FName>& FPlanArchive::Jobs()
{
	static const TArray<FName> All = { TEXT("press"), TEXT("power"), TEXT("video"), TEXT("taxi"), TEXT("rally") };
	return All;
}

bool FPlanArchive::IsEligible(FName Id)
{
	static const TSet<FName> Rest = { TEXT("portocale"), TEXT("viteza"), TEXT("protocol"), TEXT("anexa-zero") };
	if (Jobs().Contains(Id) || Rest.Contains(Id)) return true;
	for (int32 I = 1; I <= 8; I++)
		if (Id == Tape(I)) return true;
	return false;
}

void FPlanArchive::Load(const TSharedPtr<FJsonObject>& Saved)
{
	Done.Reset();
	Best.Reset();
	Ghost.Reset();
	if (!Saved) return;
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (Saved->TryGetArrayField(TEXT("done"), List))
		for (const TSharedPtr<FJsonValue>& Value : *List)
			if (FString Id; Value && Value->TryGetString(Id) && IsEligible(FName(Id))) Done.Add(FName(Id));
	if (const TSharedPtr<FJsonObject> Scores = Child(*Saved, TEXT("best")))
		for (const FName Job : Jobs())
			if (const double Value = Number(*Scores, *Job.ToString()); Has(Job) && Value > 0 && Value <= 1e6) Best.Add(Job, Value);

	const TSharedPtr<FJsonObject> Tape = Child(*Saved, TEXT("ghost"));
	const double Rally = Record(TEXT("rally"));
	if (!Tape || Rally <= 0) return;
	FPlanRun Run;
	Run.Style = Number(*Tape, TEXT("style"), -1);
	const TArray<TSharedPtr<FJsonValue>>* Samples = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* Splits = nullptr;
	if (Run.Style < 0 || Run.Style > 31 || !Tape->TryGetArrayField(TEXT("samples"), Samples) || !Tape->TryGetArrayField(TEXT("splits"), Splits)) return;
	if (Samples->Num() < 6 || Samples->Num() > 5406 || Samples->Num() % 3 || Splits->Num() != 5) return;
	for (int32 I = 0; I < Samples->Num(); I++)
	{
		double Value = 0;
		if (!(*Samples)[I] || !(*Samples)[I]->TryGetNumber(Value) || !(FMath::Abs(Value) <= (I % 3 == 2 ? 3142 : 120000))) return;
		Run.Samples.Add(FMath::RoundToInt32(Value));
	}
	for (int32 I = 0; I < 5; I++)
	{
		double Value = 0;
		if (!(*Splits)[I] || !(*Splits)[I]->TryGetNumber(Value) || !(Value > (I ? Run.Splits[I - 1] : 0)) || Value > 181) return;
		Run.Splits.Add(Value);
	}
	// The recording must be of the run that holds the record.
	if (FMath::Abs(Run.Length() - Rally) > 0.24 || FMath::Abs(Run.Splits[4] - Rally) > 0.02) return;
	Ghost = MoveTemp(Run);
}

TSharedRef<FJsonObject> FPlanArchive::Save() const
{
	using namespace StoryJson;
	FList Ids;
	for (const FName Id : Done) Ids.Add(Id);
	const FObject Scores = MakeShared<FJsonObject>();
	for (const TPair<FName, double>& Each : Best) Scores->SetNumberField(Each.Key.ToString(), Each.Value);
	const FObject Out = Make({ { TEXT("done"), Ids }, { TEXT("best"), Scores } });
	if (Ghost)
	{
		FList Samples, Splits;
		for (const int32 Value : Ghost->Samples) Samples.Add(Value);
		for (const double Value : Ghost->Splits) Splits.Add(Value);
		Out->SetObjectField(TEXT("ghost"), Make({ { TEXT("style"), Ghost->Style }, { TEXT("samples"), Samples }, { TEXT("splits"), Splits } }));
	}
	return Out;
}

bool FPlanArchive::Discover(FName Id)
{
	if (!IsEligible(Id) || Has(Id)) return false;
	Done.Add(Id);
	Revision++;
	return true;
}

bool FPlanArchive::Score(FName Job, double Value, const FPlanRun* Run)
{
	if (!Jobs().Contains(Job) || !FMath::IsFinite(Value) || Value <= 0 || Value > 1e6) return false;
	const double Next = FMath::Max(0.01, FMath::RoundToDouble(Value * 100) / 100);
	const double Old = Record(Job);
	if (Old > 0 && !(Job == TEXT("taxi") ? Next > Old : Next < Old)) return false;
	Done.Add(Job);
	Best.Add(Job, Next);
	if (Job == TEXT("rally") && Run) Ghost = *Run;
	Revision++;
	return true;
}

int32 FPlanArchive::Annexes() const
{
	int32 Count = 0;
	for (const FName Job : Jobs()) Count += Has(Job);
	return Count;
}

int32 FPlanArchive::Tapes() const
{
	int32 Count = 0;
	for (const FName Id : Done) Count += IsTape(Id);
	return Count;
}

FString FPlanArchive::Stamp(FName Job, double Value)
{
	if (Job == TEXT("power")) return FString::Printf(TEXT("%d turns"), FMath::RoundToInt32(Value));
	if (Job == TEXT("taxi")) return FString::Printf(TEXT("%d lei"), FMath::RoundToInt32(Value));
	return FString::Printf(TEXT("%.2f s"), Value);
}
