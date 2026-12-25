#include "LifePocket.h"

#include "StoryJson.h"

namespace
{
	constexpr int32 Most = 99999999;
	bool Valid(int64 Value, int64 Limit = Most) { return Value >= 0 && Value <= Limit; }

	struct FMark
	{
		const TCHAR* Name;
		int32 FLifeBook::* At;
		int32 Limit;
	};
	const FMark Marks[] = {
		{ TEXT("empties"), &FLifeBook::Empties, Most }, { TEXT("collected"), &FLifeBook::Collected, 4095 }, { TEXT("ration"), &FLifeBook::Ration, 1 },
		{ TEXT("fruit"), &FLifeBook::Fruit, 1 }, { TEXT("shifts"), &FLifeBook::Shifts, Most }, { TEXT("checks"), &FLifeBook::Checks, Most },
		{ TEXT("spanner"), &FLifeBook::Spanner, 1 }, { TEXT("signal"), &FLifeBook::Signal, 1 }, { TEXT("flares"), &FLifeBook::Flares, 12 },
		{ TEXT("papers"), &FLifeBook::Papers, 15 }, { TEXT("visits"), &FLifeBook::Visits, 255 }, { TEXT("prints"), &FLifeBook::Prints, 255 },
		{ TEXT("travelPrints"), &FLifeBook::TravelPrints, 255 }, { TEXT("metro"), &FLifeBook::Metro, 15 }, { TEXT("parcel"), &FLifeBook::Parcel, 4 },
		{ TEXT("returned"), &FLifeBook::Returned, 15 }, { TEXT("baskets"), &FLifeBook::Baskets, Most }, { TEXT("ignat"), &FLifeBook::Ignat, 1 },
		{ TEXT("portions"), &FLifeBook::Portions, 7 }, { TEXT("savings"), &FLifeBook::Savings, Most }, { TEXT("passbook"), &FLifeBook::Passbook, 4 },
		{ TEXT("outfits"), &FLifeBook::Outfits, 255 }, { TEXT("dressed"), &FLifeBook::Dressed, 1 }, { TEXT("wearing"), &FLifeBook::Wearing, 7 },
		{ TEXT("radio"), &FLifeBook::Radio, 1 }, { TEXT("pot"), &FLifeBook::Pot, 1 }, { TEXT("tuned"), &FLifeBook::Tuned, 1 },
		{ TEXT("packed"), &FLifeBook::Packed, 1 }, { TEXT("dinners"), &FLifeBook::Dinners, Most }, { TEXT("performances"), &FLifeBook::Performances, Most },
		{ TEXT("bestConcert"), &FLifeBook::BestConcert, 100 }, { TEXT("sundays"), &FLifeBook::Sundays, 3 }, { TEXT("holiday"), &FLifeBook::Holiday, 1 },
		{ TEXT("forum"), &FLifeBook::Forum, 1 }, { TEXT("hotelKey"), &FLifeBook::HotelKey, 2 }, { TEXT("swimTime"), &FLifeBook::SwimTime, Most },
		{ TEXT("lakeTime"), &FLifeBook::LakeTime, Most }, { TEXT("seaTime"), &FLifeBook::SeaTime, Most }, { TEXT("volleyWins"), &FLifeBook::VolleyWins, Most },
		{ TEXT("mates"), &FLifeBook::Mates, 7 }, { TEXT("dance"), &FLifeBook::Dance, 100 }, { TEXT("summer"), &FLifeBook::Summer, 1 },
		{ TEXT("requests"), &FLifeBook::Requests, Most }, { TEXT("trailBook"), &FLifeBook::TrailBook, 31 }, { TEXT("salvage"), &FLifeBook::Salvage, 3 },
		{ TEXT("rescueReturn"), &FLifeBook::RescueReturn, 1 }, { TEXT("crossings"), &FLifeBook::Crossings, Most }, { TEXT("samplers"), &FLifeBook::Samplers, Most },
		{ TEXT("dispatches"), &FLifeBook::Dispatches, Most }, { TEXT("cheese"), &FLifeBook::Cheese, 1 }, { TEXT("letter"), &FLifeBook::Letter, 4 },
		{ TEXT("illustrated"), &FLifeBook::Illustrated, 1 }, { TEXT("answered"), &FLifeBook::Answered, 1 }, { TEXT("repair"), &FLifeBook::Repair, 3 },
	};

	int32 AtHome()
	{
		int32 Bits = 0;
		const TArray<FLifeOutfit>& Rack = FLifeData::Get().Rack;
		for (int32 I = 0; I < Rack.Num(); I++) Bits |= Rack[I].bOwned << I;
		return Bits;
	}
	const FLifeBasket& Family()
	{
		static const FLifeBasket Basket = FLifeBasket::Of({ { ELifeItem::Bread, -1 }, { ELifeItem::Milk, -1 }, { ELifeItem::Orange, -1 } });
		return Basket;
	}
}

FLifePocket::FLifePocket() { Reset(); }

void FLifePocket::Reset()
{
	Data = FLifeBook();
	Data.Outfits = AtHome();
	Data.History.Add({ TEXT("Avans · pay advance"), 75 });
	Revision++;
}

TSharedRef<FJsonObject> FLifePocket::Save() const
{
	const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	const TSharedRef<FJsonObject> Bag = MakeShared<FJsonObject>();
	for (int32 I = 0; I < LifeItems; I++) Bag->SetNumberField(FLifeData::Get().Goods[I].Id.ToString(), Data.Bag.N[I]);
	Out->SetObjectField(TEXT("bag"), Bag);
	for (const FMark& Mark : Marks) Out->SetNumberField(Mark.Name, Data.*Mark.At);
	StoryJson::FList Times, Entries;
	for (const int32 Time : Data.Rally) Times.Add(Time);
	for (const FLifeBook::FEntry& Entry : Data.History) Entries.Add(StoryJson::Make({ { TEXT("label"), Entry.Label }, { TEXT("lei"), Entry.Lei } }));
	Out->SetField(TEXT("rally"), StoryJson::FValue(Times).Json);
	Out->SetField(TEXT("history"), StoryJson::FValue(Entries).Json);
	return Out;
}

/** Each number is checked on its own, so one bad field does not cost the household the rest. */
void FLifePocket::Load(const FJsonObject& Saved)
{
	Reset();
	const auto Read = [](const FJsonObject& Json, const TCHAR* Name, int32 Limit, int32 Otherwise) {
		const double Value = StoryJson::Number(Json, Name, -1);
		return Value >= 0 && Value <= Limit && FMath::Floor(Value) == Value ? int32(Value) : Otherwise;
	};
	if (const TSharedPtr<FJsonObject> Bag = StoryJson::Child(Saved, TEXT("bag")))
		for (int32 I = 0; I < LifeItems; I++) Data.Bag.N[I] = Read(*Bag, *FLifeData::Get().Goods[I].Id.ToString(), 99, 0);
	for (const FMark& Mark : Marks) Data.*Mark.At = Read(Saved, Mark.Name, Mark.Limit, Data.*Mark.At);
	const TArray<TSharedPtr<FJsonValue>>* Times = nullptr;
	if (Saved.TryGetArrayField(TEXT("rally"), Times))
		for (int32 I = 0; I < FMath::Min(4, Times->Num()); I++)
			if (double Time = 0; (*Times)[I]->TryGetNumber(Time) && Time > 0 && Time < Most) Data.Rally[I] = Time;
	Data.History.Reset();
	for (const TSharedPtr<FJsonObject>& Entry : StoryJson::Children(Saved, TEXT("history")))
		if (Data.History.Num() < 7) Data.History.Add({ StoryJson::String(*Entry, TEXT("label")).Left(60), int32(FMath::Clamp(StoryJson::Number(*Entry, TEXT("lei")), -double(Most), double(Most))) });
	// Stamps that need another one first.
	Data.Outfits |= AtHome();
	if (!Owns(Data.Wearing)) Data.Wearing = Data.Dressed = 0;
	if (!Data.Signal) Data.Flares = 0;
	if (!Data.Ignat) Data.Portions = 0;
	if (Data.Salvage < 3) Data.RescueReturn = 0;
	if (!Data.Letter) Data.Answered = Data.Illustrated = 0;
	if (Data.Parcel && Data.Returned >> (Data.Parcel - 1) & 1) Data.Parcel = 0;
	Revision++;
}

int32 FLifePocket::Count() const
{
	int32 Total = 0;
	for (const int32 N : Data.Bag.N) Total += N;
	return Total;
}

bool FLifePocket::CanPost(int32 Delta, const FLifeBasket& Change) const
{
	if (!Valid(int64(Lei()) + Delta)) return false;
	for (int32 I = 0; I < LifeItems; I++)
		if (!Valid(Data.Bag.N[I] + Change.N[I], 99)) return false;
	return true;
}

bool FLifePocket::Post(const FString& Label, int32 Delta, const FLifeBasket& Change, TFunctionRef<void(FLifeBook&)> Stamp)
{
	if (!CanPost(Delta, Change)) return false;
	FLifeBook Next = Data;
	for (int32 I = 0; I < LifeItems; I++) Next.Bag.N[I] += Change.N[I];
	Stamp(Next);
	if (!Valid(Next.Empties)) return false;
	// Anica's oranges must always fit.
	if (Next.Packed && Next.Bag[ELifeItem::Orange] > 97 && Change[ELifeItem::Orange] > 0) return false;
	if (!Label.IsEmpty())
	{
		Next.History.Insert({ Label, Delta }, 0);
		Next.History.SetNum(FMath::Min(7, Next.History.Num()));
	}
	Data = MoveTemp(Next);
	Revision++;
	if (Delta && Pay) Pay(Delta, Label);
	return true;
}

bool FLifePocket::HasBasket() const { return CanPost(0, Family()); }

bool FLifePocket::Eat(ELifeItem Item)
{
	if (Item == ELifeItem::Oil || Item == ELifeItem::Kit) return false;
	const bool bBottle = Item == ELifeItem::Milk || Item == ELifeItem::Fizz;
	return Post(FString(), 0, FLifeBasket::Of({ { Item, -1 } }), [bBottle](FLifeBook& Next) { Next.Empties += bBottle; });
}

bool FLifePocket::CollectGlass(int32 Site)
{
	const TArray<TPair<FString, int32>>& Sites = FLifeData::Get().BottleNames;
	if (!Sites.IsValidIndex(Site) || Data.Collected >> Site & 1) return false;
	return Post(FString(), 0, {}, [&Sites, Site](FLifeBook& Next) {
		Next.Empties += Sites[Site].Value;
		Next.Collected |= 1 << Site;
	});
}

bool FLifePocket::ReturnGlass(bool bForBread)
{
	const int32 N = bForBread ? 6 : Data.Empties - Data.Empties % 2;
	if (!N || N > Data.Empties) return false;
	return Post(bForBread ? TEXT("Sticle · o pîine") : TEXT("Sticle și borcane"), bForBread ? 0 : N / 2,
		FLifeBasket::Of({ { ELifeItem::Bread, bForBread ? 1 : 0 } }), [N](FLifeBook& Next) { Next.Empties -= N; });
}

bool FLifePocket::Buy(ELifeItem Item)
{
	const FLifeGoods& Good = FLifeData::Get().Good(Item);
	return Good.Price && Post(Good.Name, -Good.Price, FLifeBasket::Of({ { Item, 1 } }));
}

bool FLifePocket::Collect(bool bFruit, int32 Order)
{
	const TArray<FLifeBasket>& Orders = bFruit ? FLifeData::Get().Fruit : FLifeData::Get().Ration;
	if (!Orders.IsValidIndex(Order) || (bFruit ? Data.Fruit : Data.Ration)) return false;
	return Post(bFruit ? TEXT("Fructe și legume") : TEXT("Alimentara"), -FLifeData::Get().Cost(Orders[Order]), Orders[Order],
		[bFruit](FLifeBook& Next) { (bFruit ? Next.Fruit : Next.Ration) = 1; });
}

bool FLifePocket::Wear(int32 Outfit, bool bShop)
{
	const TArray<FLifeOutfit>& Rack = FLifeData::Get().Rack;
	if (!Rack.IsValidIndex(Outfit) || (!bShop && !Owns(Outfit))) return false;
	const int32 Fee = Owns(Outfit) ? 0 : Rack[Outfit].Price;
	if (Data.Dressed && Outfit == Data.Wearing && !Fee) return true;
	return Post(Fee ? TEXT("Unirea · ") + Rack[Outfit].Name : FString(), -Fee, {}, [Outfit](FLifeBook& Next) {
		Next.Dressed = 1;
		Next.Wearing = Outfit;
		Next.Outfits |= 1 << Outfit;
	});
}

bool FLifePocket::Household(bool bRadio)
{
	if (bRadio ? Data.Radio : Data.Pot) return false;
	return Post(bRadio ? TEXT("Radio portabil") : TEXT("Cratiță emailată"), -FLifeData::Get().Price(bRadio ? TEXT("radio") : TEXT("pot")), {},
		[bRadio](FLifeBook& Next) { (bRadio ? Next.Radio : Next.Pot) = 1; });
}

bool FLifePocket::BuySpanner()
{
	return !HasSpanner() && Post(TEXT("Tehnometal · cheie"), -FLifeData::Get().Price(TEXT("spanner")), {}, [](FLifeBook& Next) { Next.Spanner = 1; });
}

bool FLifePocket::BuySignal()
{
	if (!Data.Signal)
		return Post(TEXT("Tehnometal · semnalizare"), -FLifeData::Get().Price(TEXT("signalKit")), {}, [](FLifeBook& Next) {
			Next.Signal = 1;
			Next.Flares = 4;
		});
	if (Data.Flares > FLifeData::Get().Price(TEXT("flareCapacity")) - 3) return false;
	return Post(TEXT("Tehnometal · rachete"), -FLifeData::Get().Price(TEXT("flares")), {}, [](FLifeBook& Next) { Next.Flares += 3; });
}

/** A paid shift is what restocks the shops and the bottle carriers. */
bool FLifePocket::Work(const FString& Label, int32 Net, bool bPerfect, int32 Sequence)
{
	if (Net <= 0 || Data.Shifts != Sequence) return false;
	return Post(Label, Net, {}, [bPerfect](FLifeBook& Next) {
		Next.Shifts++;
		Next.Checks += bPerfect;
		Next.Ration = Next.Fruit = Next.Collected = 0;
	});
}

bool FLifePocket::Deliver()
{
	return HasBasket() && Post(TEXT("Coș pentru vecini"), 42, Family(), [](FLifeBook& Next) { Next.Baskets++; });
}

bool FLifePocket::FinishSunday(int32 Route, int32 Net)
{
	if (Route < 0 || Route > 1 || Net < 0 || Net > 230) return false;
	return Post(Route ? TEXT("Casa Scînteii · șpalturi") : TEXT("Satul Nou · pachet"), Net, {}, [Route](FLifeBook& Next) { Next.Sundays |= 1 << Route; });
}

bool FLifePocket::SaveAtCec(int32 Amount)
{
	if (!Amount || !Valid(int64(Data.Savings) + Amount)) return false;
	return Post(Amount > 0 ? TEXT("CEC · depunere") : TEXT("CEC · restituire"), -Amount, {}, [Amount](FLifeBook& Next) { Next.Savings += Amount; });
}

/** The savings book, the entry, the result and the keys, one after the other. None of them touches the player's own deposit. */
bool FLifePocket::StampPassbook(int32 Step)
{
	static const TCHAR* const Labels[] = { TEXT(""), TEXT("Libretul tatei"), TEXT("CEC · înscris"), TEXT("Tragerea la sorți"), TEXT("Dacia 1300 · 1-B-2436") };
	if (Step < 1 || Step > 4 || Step != Data.Passbook + 1 || (Step > 1 && Data.Savings < 200)) return false;
	return Post(Labels[Step], 0, {}, [Step](FLifeBook& Next) { Next.Passbook = Step; });
}

bool FLifePocket::ReadPaper(int32 Index)
{
	return Valid(Index, 3) && !(Data.Papers >> Index & 1) && Post(TEXT("Ziare de mâine"), 6, {}, [Index](FLifeBook& Next) { Next.Papers |= 1 << Index; });
}

bool FLifePocket::Visit(int32 Index)
{
	return Valid(Index, 7) && !(Data.Visits >> Index & 1) && Post(FString(), 0, {}, [Index](FLifeBook& Next) { Next.Visits |= 1 << Index; });
}

/** 0 to 7 are the sights of București, 12 to 19 the views on the road. */
int32 FLifePocket::Photograph(int32 Index)
{
	const bool bTravel = Index >= 12;
	const int32 Frame = bTravel ? Index - 12 : Index;
	int32 FLifeBook::* const Roll = bTravel ? &FLifeBook::TravelPrints : &FLifeBook::Prints;
	if (!Valid(Index, 19) || !Valid(Frame, 7) || Data.*Roll >> Frame & 1) return 0;
	const int32 Prints = Data.*Roll | 1 << Frame;
	const int32 Award = Prints == 255 ? 55 : 10;
	return Post(Prints == 255 ? TEXT("Fotoclub · seria completă") : TEXT("Fotoclub · vedere"), Award, {}, [Roll, Prints](FLifeBook& Next) { Next.*Roll = Prints; }) ? Award : 0;
}

bool FLifePocket::ReachMetro(int32 Index, bool bEnter)
{
	if (!Valid(Index, 3)) return false;
	if (!bEnter && Data.Metro >> Index & 1) return true;
	return Post(bEnter ? TEXT("Metrou · Magistrala II") : TEXT(""), bEnter ? -1 : 0, {}, [Index](FLifeBook& Next) { Next.Metro |= 1 << Index; });
}

bool FLifePocket::RecoverParcel(int32 Index)
{
	return Valid(Index, 3) && !Data.Parcel && !(Data.Returned >> Index & 1) && Post(FString(), 0, {}, [Index](FLifeBook& Next) { Next.Parcel = Index + 1; });
}

int32 FLifePocket::ReturnParcel(int32 Destination)
{
	const int32 Parcel = Data.Parcel;
	if (!Parcel || Destination != Parcel % 4) return 0;
	const int32 Returned = Data.Returned | 1 << (Parcel - 1);
	const int32 Bonus = Returned == 15 ? 63 : 23;
	return Post(TEXT("Obiecte pierdute"), Bonus, {}, [Returned](FLifeBook& Next) {
		Next.Parcel = 0;
		Next.Returned = Returned;
	}) ? Bonus : 0;
}

bool FLifePocket::Prepare(bool bPeas)
{
	if (Data.Packed || Data.Bag[ELifeItem::Orange] > 97) return false;
	const bool bPot = Data.Pot != 0;
	const FLifeBasket Ingredients = bPeas ? FLifeBasket::Of({ { ELifeItem::Tinned, -1 }, { ELifeItem::Oil, bPot ? 0 : -1 } })
		: FLifeBasket::Of({ { ELifeItem::Bread, -1 }, { ELifeItem::Milk, -1 } });
	return Post(TEXT("Cină pentru doi"), 0, Ingredients, [bPeas, bPot](FLifeBook& Next) {
		Next.Packed = 1;
		Next.Empties += bPeas && bPot ? 0 : 1;
	});
}

bool FLifePocket::Share()
{
	if (!Data.Packed) return false;
	return Post(TEXT("Vecina de la 17"), 0, FLifeBasket::Of({ { ELifeItem::Orange, 2 } }), [](FLifeBook& Next) {
		Next.Packed = 0;
		Next.Dinners++;
	});
}

bool FLifePocket::Feast()
{
	return !Data.Ignat && Post(TEXT("Ignat · 20 decembrie"), 0, FLifeBasket::Of({ { ELifeItem::Pork, 2 } }), [](FLifeBook& Next) { Next.Ignat = 1; });
}

bool FLifePocket::Serve(int32 Guest)
{
	if (!Data.Ignat || !Valid(Guest, 2) || Data.Portions >> Guest & 1) return false;
	const int32 Portions = Data.Portions | 1 << Guest;
	return Post(Portions == 7 ? TEXT("Masa de Ignat") : TEXT(""), 0, FLifeBasket::Of({ { ELifeItem::Pork, Portions == 7 ? 1 : 0 } }),
		[Portions](FLifeBook& Next) { Next.Portions = Portions; });
}
