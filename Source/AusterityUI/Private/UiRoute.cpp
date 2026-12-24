#include "UiRoute.h"

#include "AusterityData.h"
#include "UiPrint.h"

namespace
{
	struct FStreet
	{
		int32 A = 0, B = 0;
		float Length = 0;
		TArray<FVector2f> Points;
	};
	struct FCity
	{
		TArray<FVector2f> Corners;
		TArray<TArray<int32>> At;
		TArray<FStreet> Streets;

		FCity()
		{
			const TSharedPtr<FJsonObject> Roads = AusterityData::Load(TEXT("world/roads.json"));
			TMap<FString, int32> Names;
			for (const auto& Node : UiJson::List(Roads, TEXT("nodes")))
			{
				Names.Add(UiJson::Str(Node, TEXT("id")), Corners.Num());
				Corners.Emplace(UiJson::Num(Node, TEXT("x")), UiJson::Num(Node, TEXT("z")));
			}
			At.SetNum(Corners.Num());
			for (const auto& Edge : UiJson::List(Roads, TEXT("edges")))
			{
				const int32* A = Names.Find(UiJson::Str(Edge, TEXT("a")));
				const int32* B = Names.Find(UiJson::Str(Edge, TEXT("b")));
				const TArray<TSharedPtr<FJsonValue>>* Points = nullptr;
				if (!A || !B || !Edge->TryGetArrayField(TEXT("pts"), Points)) continue;
				FStreet Street{*A, *B};
				for (const TSharedPtr<FJsonValue>& Point : *Points)
				{
					const TArray<TSharedPtr<FJsonValue>>& Axes = Point->AsArray();
					if (Axes.Num() > 2) Street.Points.Emplace(Axes[0]->AsNumber(), Axes[2]->AsNumber());
				}
				if (Street.Points.Num() < 2) continue;
				Street.Length = UiRoute::Length(Street.Points);
				At[*A].Add(Streets.Num());
				At[*B].Add(Streets.Num());
				Streets.Add(MoveTemp(Street));
			}
		}
	};

	struct FFoot
	{
		int32 Street = INDEX_NONE;
		int32 Segment = 0;
		FVector2f Point = FVector2f::ZeroVector;
		/** From the A end. */
		float Along = 0;
	};

	FFoot Nearest(const FCity& City, FVector2f To)
	{
		FFoot Best;
		float Least = MAX_flt;
		for (int32 Index = 0; Index < City.Streets.Num(); ++Index)
		{
			const TArray<FVector2f>& Points = City.Streets[Index].Points;
			float Along = 0;
			for (int32 At = 0; At + 1 < Points.Num(); ++At)
			{
				const FVector2f Step = Points[At + 1] - Points[At];
				const float T = FMath::Clamp(FVector2f::DotProduct(To - Points[At], Step) / FMath::Max(0.001f, Step.SizeSquared()), 0.f, 1.f);
				const FVector2f Point = Points[At] + Step * T;
				const float Square = FVector2f::DistSquared(Point, To);
				if (Square < Least)
				{
					Least = Square;
					Best = {Index, At, Point, Along + Step.Size() * T};
				}
				Along += Step.Size();
			}
		}
		return Best;
	}

	/** Part of a street from a point on it to one of its ends. */
	void Walk(const FStreet& Street, const FFoot& From, bool bToB, TArray<FVector2f>& Out)
	{
		Out.Add(From.Point);
		if (bToB) for (int32 At = From.Segment + 1; At < Street.Points.Num(); ++At) Out.Add(Street.Points[At]);
		else for (int32 At = From.Segment; At >= 0; --At) Out.Add(Street.Points[At]);
	}

	TOptional<FVector2f> Pinned;
}

TOptional<FVector2f> UiRoute::Pin() { return Pinned; }
void UiRoute::SetPin(TOptional<FVector2f> At) { Pinned = At; }

float UiRoute::Length(TConstArrayView<FVector2f> Route)
{
	float Out = 0;
	for (int32 At = 0; At + 1 < Route.Num(); ++At) Out += FVector2f::Distance(Route[At], Route[At + 1]);
	return Out;
}

TArray<FVector2f> UiRoute::Find(FVector2f From, FVector2f To)
{
	static const FCity City;
	TArray<FVector2f> Out = {From};
	const FFoot Start = Nearest(City, From), End = Nearest(City, To);
	const float Direct = FVector2f::Distance(From, To);
	// Close by, or both off the road: straight there.
	if (Start.Street == INDEX_NONE || End.Street == INDEX_NONE || Direct < 30 ||
		FVector2f::Distance(Start.Point, From) + FVector2f::Distance(End.Point, To) > Direct * 1.2f)
	{
		Out.Add(To);
		return Out;
	}
	if (Start.Street == End.Street)
	{
		const FStreet& Street = City.Streets[Start.Street];
		Out.Add(Start.Point);
		if (Start.Segment < End.Segment) for (int32 At = Start.Segment + 1; At <= End.Segment; ++At) Out.Add(Street.Points[At]);
		else for (int32 At = Start.Segment; At > End.Segment; --At) Out.Add(Street.Points[At]);
		Out.Add(End.Point);
		Out.Add(To);
		return Out;
	}
	TArray<float> Cost;
	TArray<int32> Via;
	Cost.Init(MAX_flt, City.Corners.Num());
	Via.Init(INDEX_NONE, City.Corners.Num());
	TArray<TPair<float, int32>> Open;
	const auto Less = [](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key < B.Key; };
	const auto Reach = [&](int32 Corner, float Next, int32 Street)
	{
		if (Next >= Cost[Corner]) return;
		Cost[Corner] = Next;
		Via[Corner] = Street;
		Open.HeapPush({Next, Corner}, Less);
	};
	const FStreet& First = City.Streets[Start.Street];
	const FStreet& Last = City.Streets[End.Street];
	Reach(First.A, Start.Along, INDEX_NONE);
	Reach(First.B, First.Length - Start.Along, INDEX_NONE);
	while (Open.Num())
	{
		TPair<float, int32> Next;
		Open.HeapPop(Next, Less);
		if (Next.Key > Cost[Next.Value]) continue;
		for (const int32 Index : City.At[Next.Value])
		{
			const FStreet& Street = City.Streets[Index];
			Reach(Street.A == Next.Value ? Street.B : Street.A, Next.Key + Street.Length, Index);
		}
	}
	const float ByA = Cost[Last.A] + End.Along, ByB = Cost[Last.B] + Last.Length - End.Along;
	if (FMath::Min(ByA, ByB) >= MAX_flt / 2)
	{
		Out.Add(To);
		return Out;
	}
	TArray<FVector2f> Back = {To};
	const bool bA = ByA < ByB;
	Walk(Last, End, !bA, Back);
	int32 Corner = bA ? Last.A : Last.B;
	for (int32 Guard = 0; Via[Corner] != INDEX_NONE && Guard < 400; ++Guard)
	{
		const FStreet& Street = City.Streets[Via[Corner]];
		const bool bFromB = Street.B == Corner;
		for (int32 At = 0; At < Street.Points.Num(); ++At) Back.Add(Street.Points[bFromB ? Street.Points.Num() - 1 - At : At]);
		Corner = bFromB ? Street.A : Street.B;
	}
	Walk(First, Start, Corner == First.B, Out);
	for (int32 At = Back.Num() - 1; At >= 0; --At)
		if (!Out.Last().Equals(Back[At], 0.1f)) Out.Add(Back[At]);
	return Out;
}
