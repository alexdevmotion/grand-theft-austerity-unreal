#pragma once

#include "CoreMinimal.h"
#include "LifeData.h"

/** Everything the household remembers. Flags are 0 or 1, sets are bits. */
struct FLifeBook
{
	FLifeBasket Bag;
	int32 Empties = 0;
	/** Bottle carriers already emptied, by number. */
	int32 Collected = 0;
	int32 Ration = 0;
	int32 Fruit = 0;
	int32 Shifts = 0;
	/** Shifts without a mistake. */
	int32 Checks = 0;
	int32 Spanner = 0;
	int32 Signal = 0;
	int32 Flares = 0;
	int32 Papers = 0;
	int32 Visits = 0;
	int32 Prints = 0;
	int32 TravelPrints = 0;
	int32 Metro = 0;
	int32 Parcel = 0;
	int32 Returned = 0;
	int32 Baskets = 0;
	int32 Ignat = 0;
	int32 Portions = 0;
	int32 Savings = 0;
	int32 Passbook = 0;
	int32 Outfits = 0;
	int32 Dressed = 0;
	int32 Wearing = 0;
	int32 Radio = 0;
	int32 Pot = 0;
	int32 Tuned = 0;
	int32 Packed = 0;
	int32 Dinners = 0;
	int32 Performances = 0;
	int32 BestConcert = 0;
	int32 Sundays = 0;
	int32 Holiday = 0;
	int32 Forum = 0;
	int32 HotelKey = 0;
	int32 SwimTime = 0;
	int32 LakeTime = 0;
	int32 SeaTime = 0;
	int32 VolleyWins = 0;
	int32 Mates = 0;
	int32 Dance = 0;
	int32 Summer = 0;
	int32 Requests = 0;
	int32 TrailBook = 0;
	int32 Salvage = 0;
	int32 RescueReturn = 0;
	int32 Crossings = 0;
	int32 Samplers = 0;
	int32 Dispatches = 0;
	int32 Cheese = 0;
	int32 Letter = 0;
	int32 Illustrated = 0;
	int32 Answered = 0;
	/** The 1989 repair: 0 unknown, 1 seen behind the panel, 2 parts gathered, 3 repaired. */
	int32 Repair = 0;
	/** Best rally times by stage, in hundredths. */
	int32 Rally[4] = {};
	struct FEntry { FString Label; int32 Lei = 0; };
	TArray<FEntry> History;
};

/**
 * One pocket: lei, coupons, goods and stamps. A receipt and what it pays for are one change, so nothing is paid twice.
 * The lei live in UAusterityState, which the campaign pays into as well.
 */
class FLifePocket
{
public:
	FLifePocket();

	TFunction<int32()> Purse;
	TFunction<void(int32 Delta, const FString& Reason)> Pay;
	const FLifeBook& Book() const { return Data; }
	int32 Lei() const { return Purse ? Purse() : 0; }
	int32 Count() const;
	int32 Revision = 0;

	void Reset();
	TSharedRef<FJsonObject> Save() const;
	void Load(const FJsonObject& Saved);

	bool CanPost(int32 Lei, const FLifeBasket& Change) const;
	bool Post(const FString& Label, int32 Lei, const FLifeBasket& Change = {}, TFunctionRef<void(FLifeBook&)> Stamp = [](FLifeBook&) {});

	bool HasBasket() const;
	bool HasSpanner() const { return Data.Spanner || Data.Checks > 0; }
	bool Owns(int32 Outfit) const { return (Data.Outfits >> Outfit & 1) != 0; }
	bool Eat(ELifeItem Item);
	bool CollectGlass(int32 Site);
	/** Whole lei only. An odd bottle stays in the bag. */
	bool ReturnGlass(bool bForBread);
	bool Buy(ELifeItem Item);
	bool Collect(bool bFruit, int32 Order);
	bool Wear(int32 Outfit, bool bShop);
	bool Household(bool bRadio);
	bool BuySpanner();
	bool BuySignal();
	bool Work(const FString& Label, int32 Net, bool bPerfect, int32 Sequence);
	bool Deliver();
	/** The parcel fee without the petrol. */
	bool FinishSunday(int32 Route, int32 Net);
	bool SaveAtCec(int32 Amount);
	bool StampPassbook(int32 Step);
	bool ReadPaper(int32 Index);
	bool Visit(int32 Index);
	int32 Photograph(int32 Index);
	bool ReachMetro(int32 Index, bool bEnter);
	bool RecoverParcel(int32 Index);
	int32 ReturnParcel(int32 Destination);
	bool Prepare(bool bPeas);
	bool Share();
	bool Feast();
	bool Serve(int32 Guest);

private:
	FLifeBook Data;
};
