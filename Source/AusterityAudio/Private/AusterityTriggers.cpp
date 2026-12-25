#include "AusterityTriggers.h"

#include "AusterityData.h"
#include "AusterityLog.h"

namespace
{
	TArray<FName> Names(const TSharedPtr<FJsonObject>& Row, const TCHAR* Field)
	{
		TArray<FName> Out;
		const TArray<TSharedPtr<FJsonValue>>* Many = nullptr;
		FString One;
		if (Row->TryGetArrayField(Field, Many))
			for (const TSharedPtr<FJsonValue>& Each : *Many) Out.Add(FName(Each->AsString()));
		else if (Row->TryGetStringField(Field, One)) Out.Add(FName(One));
		return Out;
	}

	void Pitch(const TSharedPtr<FJsonObject>& Row, float& Centre, float& Spread)
	{
		const TArray<TSharedPtr<FJsonValue>>* Pair = nullptr;
		double Plain = 1;
		if (Row->TryGetArrayField(TEXT("pitch"), Pair) && Pair->Num() == 2)
		{
			Centre = (*Pair)[0]->AsNumber();
			Spread = (*Pair)[1]->AsNumber();
		}
		else if (Row->TryGetNumberField(TEXT("pitch"), Plain)) Centre = Plain;
	}

	FAusterityLayer Layer(const TSharedPtr<FJsonObject>& Row)
	{
		FAusterityLayer L;
		L.Cues = Names(Row, TEXT("cue"));
		Row->TryGetNumberField(TEXT("level"), L.Level);
		Pitch(Row, L.Pitch, L.Spread);
		Row->TryGetNumberField(TEXT("delay"), L.Delay);
		Row->TryGetNumberField(TEXT("duration"), L.Duration);
		Row->TryGetNumberField(TEXT("min"), L.Min);
		Row->TryGetNumberField(TEXT("max"), L.Max);
		Row->TryGetNumberField(TEXT("range"), L.Range);
		Row->TryGetBoolField(TEXT("2d"), L.bFlat);
		L.bForce = Row->HasField(TEXT("scale"));
		return L;
	}
}

FName FAusterityLayer::Pick() const { return Cues.IsEmpty() ? NAME_None : Cues[FMath::RandHelper(Cues.Num())]; }
float FAusterityLayer::Vary() const { return Pitch * (1 + Spread * FMath::FRandRange(-1.f, 1.f)); }

bool FAusterityBed::IsOpen(float Hour) const
{
	return Open.IsEmpty() || Open.ContainsByPredicate([Hour](const FVector2f& Span) { return Hour >= Span.X && Hour <= Span.Y; });
}

float FAusterityBed::Reach() const
{
	float Most = Cue.IsNone() ? 0 : Radius;
	for (const FAusterityShot& Shot : Shots) Most = FMath::Max(Most, Shot.Sound.Range);
	return Most;
}

bool FAusterityTriggers::Load()
{
	const TSharedPtr<FJsonObject> File = AusterityData::Load(TEXT("audio/triggers.json"));
	if (!File) return false;
	for (const auto& [Event, Rows] : File->GetObjectField(TEXT("events"))->Values)
	{
		TMap<FName, TArray<FAusterityLayer>>& Out = Events.Add(FName(FString(Event)));
		TMap<FName, FName> Same;
		for (const auto& [Id, Layers] : Rows->AsObject()->Values)
		{
			// "van": "metal" sounds the same as metal.
			if (Layers->Type == EJson::String) Same.Add(FName(FString(Id)), FName(Layers->AsString()));
			else
				for (const TSharedPtr<FJsonValue>& Each : Layers->AsArray()) Out.FindOrAdd(FName(FString(Id))).Add(Layer(Each->AsObject()));
		}
		for (const auto& [Id, Other] : Same)
			if (const TArray<FAusterityLayer>* Layers = Out.Find(Other))
			{
				TArray<FAusterityLayer> Copy = *Layers;
				Out.Add(Id, MoveTemp(Copy));
			}
	}
	for (const auto& [Id, Value] : File->GetObjectField(TEXT("beds"))->Values)
	{
		const TSharedPtr<FJsonObject>& Row = Value->AsObject();
		FAusterityBed& Bed = Beds.Add(FName(FString(Id)));
		FString Cue;
		float Spread;
		if (Row->TryGetStringField(TEXT("cue"), Cue)) Bed.Cue = FName(Cue);
		Row->TryGetNumberField(TEXT("level"), Bed.Level);
		Row->TryGetNumberField(TEXT("radius"), Bed.Radius);
		Pitch(Row, Bed.Pitch, Spread);
		const TArray<TSharedPtr<FJsonValue>>* Hours = nullptr;
		if (Row->TryGetArrayField(TEXT("open"), Hours))
			for (const TSharedPtr<FJsonValue>& Each : *Hours) Bed.Open.Add(FVector2f(Each->AsArray()[0]->AsNumber(), Each->AsArray()[1]->AsNumber()));
		const TArray<TSharedPtr<FJsonValue>>* Shots = nullptr;
		if (Row->TryGetArrayField(TEXT("shots"), Shots))
			for (const TSharedPtr<FJsonValue>& Each : *Shots)
			{
				const TSharedPtr<FJsonObject>& S = Each->AsObject();
				FAusterityShot& Shot = Bed.Shots.AddDefaulted_GetRef();
				Shot.Sound = Layer(S);
				S->TryGetNumberField(TEXT("radius"), Shot.Sound.Range);
				const TArray<TSharedPtr<FJsonValue>>& Every = S->GetArrayField(TEXT("every"));
				Shot.Least = Every[0]->AsNumber();
				Shot.Most = Every[1]->AsNumber();
				S->TryGetBoolField(TEXT("order"), Shot.bInOrder);
			}
	}
	for (const auto& [Who, Value] : File->GetObjectField(TEXT("motifs"))->Values)
	{
		const TArray<TSharedPtr<FJsonValue>>& Row = Value->AsArray();
		FAusterityMotif& Motif = Motifs.Add(FString(Who));
		Motif.Instrument = FName(Row[0]->AsString());
		Motif.Root = Row[1]->AsNumber();
		for (const TSharedPtr<FJsonValue>& Note : Row[2]->AsArray()) Motif.Notes.Add(Note->AsNumber());
		Motif.Step = Row[3]->AsNumber();
	}
	const TSharedPtr<FJsonObject>& Radio = File->GetObjectField(TEXT("radio"));
	for (const TSharedPtr<FJsonValue>& Each : Radio->GetArrayField(TEXT("songs")))
	{
		const TSharedPtr<FJsonObject>& Song = Each->AsObject();
		const FString Link = Song->GetStringField(TEXT("link"));
		Songs.Add({ Song->GetStringField(TEXT("title")), FName(Song->GetStringField(TEXT("music"))), Link.IsEmpty() ? NAME_None : FName(Link) });
	}
	for (const TSharedPtr<FJsonValue>& Each : Radio->GetArrayField(TEXT("pirate"))) Pirate.Add(FName(Each->AsString()));
	return true;
}

const TArray<FAusterityLayer>* FAusterityTriggers::Find(FName Event, FName Id) const
{
	const TMap<FName, TArray<FAusterityLayer>>* Rows = Events.Find(Event);
	if (!Rows) return nullptr;
	const TArray<FAusterityLayer>* Row = Rows->Find(Id);
	return Row ? Row : Rows->Find(TEXT("*"));
}
