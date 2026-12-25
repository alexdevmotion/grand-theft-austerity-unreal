#pragma once

#include "CoreMinimal.h"
#include "AusterityState.h"
#include "Dom/JsonObject.h"
#include "StoryPlaces.h"

/** What Ilie can carry home. The order is the save's order. */
enum class ELifeItem : uint8 { Bread, Milk, Orange, Oil, Tinned, Cake, Fizz, Coffee, Pork, Kit, Count };
constexpr int32 LifeItems = int32(ELifeItem::Count);

struct FLifeGoods
{
	FName Id;
	FString Name;
	FString Unit;
	int32 Price = 0;
	int32 Hp = 0;
};

/** A number of each thing. Also used for changes, so it may be negative. */
struct FLifeBasket
{
	int32 N[LifeItems] = {};
	int32& operator[](ELifeItem Item) { return N[int32(Item)]; }
	int32 operator[](ELifeItem Item) const { return N[int32(Item)]; }
	static FLifeBasket Of(std::initializer_list<TPair<ELifeItem, int32>> Items)
	{
		FLifeBasket Out;
		for (const TPair<ELifeItem, int32>& Item : Items) Out[Item.Key] = Item.Value;
		return Out;
	}
};

struct FLifeOutfit
{
	FName Id;
	FString Name;
	FString Detail;
	int32 Price = 0;
	bool bOwned = false;
};

struct FLifeRoute
{
	FName Id;
	FString Title;
	FString Label;
	FString Hint;
	FString Guide;
	int32 Style = 0;
	double Clock = 12;
	FStoryPose Hero;
	FStoryPose Car;
	FStoryPose Goal;
	FStoryPose Lot;
};

struct FLifeStop
{
	FName Key;
	FString Name;
	FString Label;
	FStoryPose Landing;
};

struct FLifeSight
{
	FName Id;
	FString Name;
	FString Mark;
	FString Caption;
	FString Note;
	FStoryPose At;
};

struct FLifeQueueLayout
{
	/** Index 0 is the counter, the last one is the back of the line. */
	TArray<FStoryPose> Places;
	TArray<FStoryPose> Exit;
	double Serve = 2.4;
};

/** Data/story/life.json and english.json: prices, papers and places of the 1989 life, exactly as in the original. */
class FLifeData
{
public:
	static const FLifeData& Get();

	/** The subtitle of a Romanian text, or nothing. */
	FString English(const FString& Text) const;
	/** "Speaker|Text" with its recording, the credited name and the subtitle. */
	FAusterityLine Line(const FString& SpeakerAndText, int32 Priority = 50) const;
	FString Credit(const FString& Speaker) const;

	const FLifeGoods& Good(ELifeItem Item) const { return Goods[int32(Item)]; }
	int32 Cost(const FLifeBasket& Basket) const;
	FString Names(const FLifeBasket& Basket) const;
	int32 Price(const TCHAR* Name) const;
	int32 OutfitIndex(FName Id) const;
	const FLifeRoute* Route(FName Id) const;
	const FLifeStop* Stop(FName Key) const;
	static ELifeItem ItemOf(const FString& Id);

	TArray<FLifeGoods> Goods;
	TArray<FLifeBasket> Ration;
	TArray<FLifeBasket> Fruit;
	TArray<FLifeOutfit> Rack;
	TArray<FLifeRoute> Routes;
	TArray<FLifeStop> Stops;
	TArray<FLifeSight> Sights;
	TArray<TPair<FString, int32>> BottleNames;
	TArray<FStoryPose> BottlePlaces;
	FLifeQueueLayout RationLine;
	FLifeQueueLayout FruitLine;
	TSharedPtr<FJsonObject> Root;

private:
	FLifeData();
	TMap<FString, FString> Subtitles;
	TMap<FString, FString> Credits;
	struct FCue { FName Id; FString English; };
	TMap<FString, FCue> Cues;
};
