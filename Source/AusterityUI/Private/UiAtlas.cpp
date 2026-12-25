#include "UiAtlas.h"

#include "AusterityAxes.h"
#include "AusterityData.h"
#include "UiPrint.h"

namespace
{
	struct FAtlas
	{
		TArray<UiAtlas::FSheet> Sheets;
		TArray<UiAtlas::FStop> Stops;
		TArray<FString> Names;
		TArray<TArray<double>> Rows;
		FVector2f Corner;
		float Step = 16;

		FAtlas()
		{
			const TSharedPtr<FJsonObject> Map = AusterityData::Load(TEXT("ui/map.json"));
			for (const auto& Each : UiJson::List(Map, TEXT("sheets")))
				Sheets.Add({FName(UiJson::Str(Each, TEXT("texture"))), FVector2f(UiJson::Num(Each, TEXT("x")), UiJson::Num(Each, TEXT("z"))), float(UiJson::Num(Each, TEXT("span"), 1))});
			const TSharedPtr<FJsonObject> Quarters = UiJson::Obj(Map, TEXT("districts"));
			Corner = FVector2f(UiJson::Num(Quarters, TEXT("x")), UiJson::Num(Quarters, TEXT("z")));
			Step = UiJson::Num(Quarters, TEXT("step"), 16);
			Names = UiJson::Strings(Quarters, TEXT("names"));
			const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
			if (Quarters->TryGetArrayField(TEXT("rows"), Values))
				for (const TSharedPtr<FJsonValue>& Value : *Values)
				{
					TArray<double>& Row = Rows.AddDefaulted_GetRef();
					for (const TSharedPtr<FJsonValue>& Number : Value->AsArray()) Row.Add(Number->AsNumber());
				}
			for (const auto& Each : UiJson::List(AusterityData::Load(TEXT("ui/menus.json")), TEXT("stops")))
			{
				UiAtlas::FStop& Stop = Stops.AddDefaulted_GetRef();
				Stop.Id = FName(UiJson::Str(Each, TEXT("key")));
				Stop.Label = UiJson::Str(Each, TEXT("label"));
				Stop.Name = UiJson::Str(Each, TEXT("name"), Stop.Label);
				Stop.Mark = FName(UiJson::Str(Each, TEXT("mark"), TEXT("star")));
				Stop.At = FVector2f(UiJson::Num(Each, TEXT("x")), UiJson::Num(Each, TEXT("z")));
				Stop.From = UiJson::Num(Each, TEXT("zoom"));
				Stop.Zoom = UiJson::Num(Each, TEXT("zoom")) > 2.2 ? 1 : 0;
			}
		}
	};

	const FAtlas& Atlas()
	{
		static const FAtlas Loaded;
		return Loaded;
	}
}

const TArray<UiAtlas::FSheet>& UiAtlas::Sheets() { return Atlas().Sheets; }
const TArray<UiAtlas::FStop>& UiAtlas::Stops() { return Atlas().Stops; }

const UiAtlas::FSheet& UiAtlas::Best(FVector2f At, float Margin)
{
	static const FSheet None{};
	const FSheet* Found = nullptr;
	for (const FSheet& Sheet : Sheets())
	{
		const FVector2f In = At - Sheet.Corner;
		const bool bInside = FMath::Min(In.X, In.Y) >= Margin && FMath::Max(In.X, In.Y) <= Sheet.Span - Margin;
		if (!Found || (bInside && Sheet.Span < Found->Span)) Found = &Sheet;
	}
	return Found ? *Found : None;
}

FVector2f UiAtlas::FromWorld(const FVector& Location)
{
	const FVector Ref = AusterityAxes::ToRef(Location);
	return FVector2f(Ref.X, Ref.Z);
}

FVector UiAtlas::ToWorld(FVector2f At)
{
	return AusterityAxes::FromRefGround(At.X, At.Y);
}

FString UiAtlas::District(FVector2f At)
{
	const FAtlas& Loaded = Atlas();
	const FIntPoint Cell(FMath::FloorToInt((At.X - Loaded.Corner.X) / Loaded.Step), FMath::FloorToInt((At.Y - Loaded.Corner.Y) / Loaded.Step));
	if (!Loaded.Rows.IsValidIndex(Cell.Y) || Cell.X < 0) return FString();
	int32 Along = 0;
	const TArray<double>& Row = Loaded.Rows[Cell.Y];
	for (int32 Run = 0; Run + 1 < Row.Num(); Run += 2)
		if ((Along += Row[Run + 1]) > Cell.X) return Loaded.Names.IsValidIndex(Row[Run]) ? Loaded.Names[Row[Run]] : FString();
	return FString();
}
