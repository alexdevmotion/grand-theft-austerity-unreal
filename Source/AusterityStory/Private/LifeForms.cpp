#include "AusterityLife.h"

#include "AusterityStory.h"
#include "LifeData.h"
#include "StoryCity.h"
#include "StoryGarage.h"
#include "StoryNetwork.h"

using StoryJson::Child;
using StoryJson::Children;
using StoryJson::Number;
using StoryJson::String;

/** Every counter of București ’89, word for word from src/life/counters.ts, home.ts, passbook.ts and bottles.ts. */

namespace
{
	FString Lei(int32 N) { return FString::Printf(TEXT("%d %s"), N, N == 1 ? TEXT("leu") : TEXT("lei")); }
	int32 Bits(int32 Set) { return FMath::CountBits64(uint64(uint32(Set))); }

	struct FBookResult { const TCHAR* Branch; const TCHAR* Serial; };
	const FBookResult Results[] = { { TEXT("14"), TEXT("184 297") }, { TEXT("24"), TEXT("184 279") }, { TEXT("24"), TEXT("148 297") },
		{ TEXT("24"), TEXT("184 297") }, { TEXT("42"), TEXT("184 297") }, { TEXT("24"), TEXT("184 927") } };
	const TCHAR* const BookSteps[] = {
		TEXT("At home, check the papers beside the rotary phone in No. 16."),
		TEXT("Take Dad’s passbook to Sanda. Keep 200 lei in your own savings account until she hands over the keys."),
		TEXT("Vasile has the winning numbers at the newsstand across from the CEC branch."),
		TEXT("That’s our number! Bring the newspaper and the book back to Sanda."),
		TEXT("Dad is at the gate in Satul Nou. Stop nearby in the red 1300 and press E to take a family picture."),
	};
	const TCHAR* const LineNames[] = { TEXT("Control tehnic"), TEXT("Presa mecanică") };
}

FLifeChoice UAusterityLife::To(FName Next, const TCHAR* Title, const FString& Detail, const FString& Badge)
{
	return { Title, Detail, Badge, [this, Next] { Show(Next); } };
}

FLifeChoice UAusterityLife::Leave(const TCHAR* Title, const TCHAR* Detail)
{
	return { Title, Detail, FString(), [this] { Close(); } };
}

FLifeChoice UAusterityLife::Guide(FName Counter, const FString& Title, const FString& Detail, const FString& Badge)
{
	return { Title, Detail, Badge, [this, Counter] { Track(Counter); } };
}

FString UAusterityLife::Effect(ELifeItem Item) const
{
	if (Item == ELifeItem::Kit) return TEXT("Fully repair a parked car");
	if (Item == ELifeItem::Oil) return TEXT("Trade for bread at the village table");
	const int32 Heal = FLifeData::Get().Good(Item).Hp * (Item == ELifeItem::Tinned && Pocket.Book().Pot ? 2 : 1);
	return FString::Printf(TEXT("+%d health%s"), Heal, Item == ELifeItem::Coffee || Item == ELifeItem::Fizz ? TEXT(" · sprint boost") : TEXT(""));
}

FLifeChoice UAusterityLife::Sell(ELifeItem Item)
{
	const FLifeGoods& Good = FLifeData::Get().Good(Item);
	return { Good.Name, Good.Unit + TEXT(" · ") + Effect(Item), Lei(Good.Price), [this, Item] { Purchase(Item); } };
}

FLifeForm UAusterityLife::Write(FName For)
{
	const FLifeData& Data = FLifeData::Get();
	const FLifeBook& Book = Pocket.Book();
	const FString Card = FString::Printf(TEXT("%04d"), Book.Shifts + 1);
	FLifeForm Out;

	if (For == TEXT("bus")) return WriteBus();
	if (For == TEXT("panel1989")) return WriteRiser();
	if (For == TEXT("valvebook") && Story()->Network()) return Story()->Network()->Page();
	if (For == TEXT("garage") && Story()->Garage()) return Story()->Garage()->Page();
	if (For == TEXT("metro")) return WriteMetro();
	if (For == TEXT("returns") || For == TEXT("bottles")) return WriteBottles(For == TEXT("returns"));
	if (For == TEXT("peco") || For == TEXT("coupon") || For == TEXT("waybill")) return WritePeco(For);
	if (For == TEXT("passbook") || For == TEXT("cec") || For == TEXT("draw")) return WriteBook(For);
	for (const TCHAR* Room : { TEXT("landing"), TEXT("neighbour"), TEXT("stove"), TEXT("television"), TEXT("broadcast"), TEXT("wireless"), TEXT("phone") })
		if (For == Room) return WriteHome(For);

	if (For == TEXT("evening"))
	{
		Out = { TEXT("Bilete · Decembrie"), TEXT("Program de seară"), FString(),
			TEXT("Tonight the circus is at Luna Park. Across the city, a band of tram drivers takes to the stage.") };
		Out.Add(Guide(TEXT("marquee"), TEXT("Circul de Stat"), TEXT("Acrobats · north of Alimentara"), TEXT("2 lei")));
		Out.Add(Guide(TEXT("concert"), TEXT("Hora tramvaielor"), TEXT("Play țambal · Sala Palatului")));
		Out.Add(To(TEXT("bag"), TEXT("Înapoi"), TEXT("Back to your bag")));
	}
	else if (For == TEXT("marquee"))
	{
		Out = { TEXT("Circul de Stat · Luna Park"), TEXT("La mare înălțime"), FString(),
			TEXT("The acrobats are next. Walk into the tent and take a seat to your right. The usher collects two lei at your seat.") };
		Out.Add(Guide(TEXT("circus"), TEXT("Rândul I"), TEXT("Find a front-row seat")));
		Out.Add(Leave(TEXT("Mai târziu"), TEXT("Back to the street")));
	}
	else if (For == TEXT("circus"))
	{
		Out = { TEXT("Circul de Stat · Rândul I"), TEXT("La mare înălțime"), FString(),
			TEXT("The best view is from the front row. Watch the aerial number and stay for the curtain call.") };
		Out.Row(TEXT("Ia loc"), TEXT("Take your seat · 24 seconds"), TEXT("2 lei"), [this] { ClockIn(TEXT("circus")); });
		Out.Add(Leave(TEXT("Mai târziu"), TEXT("Stand up")));
	}
	else if (For == TEXT("concert"))
	{
		Out = { TEXT("Sala Palatului · Cîntarea României"), TEXT("Hora tramvaielor"), FString(),
			TEXT("The tram drivers have a whole orchestra and nobody on țambal. Join in after four clicks. Tap A, S, D or Space when the matching note reaches its key."),
			Book.Performances ? FString::Printf(TEXT("Best · %d%%"), Book.BestConcert) : FString(TEXT("I.T.B. · 44 seconds")) };
		Out.Row(TEXT("Urcă pe scenă"), TEXT("Score 45% to win a prize · extra taps cost points"), TEXT("30 – 135 lei"), [this] { ClockIn(TEXT("concert")); });
		Out.Add(Leave(TEXT("Mai târziu"), TEXT("Back to the square")));
	}
	else if (For == TEXT("review") && Review)
	{
		const FReview& R = *Review;
		Out = { TEXT("Sala Palatului · Rezultate"), R.Rating, FString(),
			FString::Printf(TEXT("%d of %d notes · %d perfect · %d in a row · %d wrong keys. %s"), R.Hits, R.Total, R.Perfect, R.Best, R.Slips,
				R.Prize ? TEXT("The festival committee has paid your prize.") : TEXT("Try again and reach 45% for a prize.")),
			FString::Printf(TEXT("%d%% · %s"), R.Score, R.Prize ? *(TEXT("+") + Lei(R.Prize)) : TEXT("No prize")) };
		Out.Add(Leave(TEXT("Mulțumesc"), TEXT("Back to the square")));
		Out.Row(TEXT("Bis!"), FString::Printf(TEXT("Play again · best %d%%"), Book.BestConcert), TEXT("44 s"), [this] { ClockIn(TEXT("concert")); });
	}
	else if (For == TEXT("bag"))
	{
		Out.Issuer = TEXT("Gospodărie · seria B ") + Card;
		Out.Title = TEXT("Sacoșa mea");
		Out.Text = Pocket.Count() || Book.Empties ? TEXT("Use a purchase or open the family records.")
			: TEXT("The bag is empty. Try the milk queue or visit the cake shop at Universitate.");
		for (int32 I = 0; I < LifeItems; I++)
			if (Book.Bag.N[I] > 0)
			{
				const ELifeItem Item = ELifeItem(I);
				Out.Row(Data.Good(Item).Name, Effect(Item), FString::Printf(TEXT("× %d"), Book.Bag.N[I]), [this, Item] { Consume(Item); });
			}
		Out.Add(To(TEXT("bottles"), TEXT("Sticle și borcane"), TEXT("Empties for cash or bread · Alimentara"), FString::Printf(TEXT("× %d"), Book.Empties)));
		Out.Add(Guide(Book.Packed ? TEXT("neighbour") : TEXT("landing"), TEXT("Acasă la bloc"),
			Book.Packed ? TEXT("Deliver Anica’s supper · No. 17") : TEXT("Scara B · behind the fruit stand")));
		Out.Add(To(TEXT("statement"), TEXT("Carnet de economii"), TEXT("Cash, receipts & savings"), Lei(Book.Savings)));
		Out.Add(To(TEXT("passbook"), Book.Passbook == 4 ? TEXT("Dacia tatei") : TEXT("Libretul tatei"),
			Book.Passbook == 4 ? TEXT("Red Dacia 1300 · visit Dad") : TEXT("Dad’s savings book · Dacia draw"), Book.Passbook == 4 ? TEXT("1-B-2436") : TEXT("CEC")));
		const int32 Worn = FMath::Max(0, Data.OutfitIndex(Outfit()));
		Out.Add(To(TEXT("wardrobe"), TEXT("Dulapul meu"), Data.Rack[Worn].Name + TEXT(" · outfits & equipment"),
			FString::Printf(TEXT("%d / %d"), Bits(Book.Outfits), Data.Rack.Num())));
		Out.Add(To(TEXT("collection"), TEXT("Ziare de mâine"), TEXT("Newspapers from the kiosk"), FString::Printf(TEXT("%d / 4"), Bits(Book.Papers))));
		Out.Add(To(TEXT("evening"), TEXT("Program de seară"), TEXT("Acrobats & an open-air concert")));
		Out.Add(To(TEXT("guide"), TEXT("Vederi din București"), TEXT("Postcards & your photos"), FString::Printf(TEXT("%d / 8"), Bits(Book.Visits))));
	}
	else if (For == TEXT("clothes") || For == TEXT("wardrobe"))
	{
		const bool bShop = For == TEXT("clothes");
		Out.Issuer = bShop ? TEXT("Magazinul Unirea · Confecții") : TEXT("Gospodărie · Confecții");
		Out.Title = bShop ? TEXT("Cabina de probă") : TEXT("Dulapul meu");
		Out.Text = bShop ? FString::Printf(TEXT("Click a row or press 1–%d for a free fitting. Choose it again to pay at the till."), Data.Rack.Num())
			: FString(TEXT("Wear a coat you own. ")) + (Book.Radio ? TEXT("H plays Radio Plan on foot. ") : TEXT("")) + (Book.Pot ? TEXT("Your pot stretches the peas into a hot meal.") : TEXT(""));
		for (int32 I = 0; I < Data.Rack.Num(); I++)
		{
			if (!bShop && !Pocket.Owns(I)) continue;
			const FLifeOutfit& Coat = Data.Rack[I];
			Out.Row(Coat.Name, Coat.Detail, Coat.Id == Outfit() ? FString(TEXT("Wearing")) : Pocket.Owns(I) ? FString(TEXT("Owned")) : Lei(Coat.Price), [this, I] { Wear(I); });
		}
		if (!bShop)
		{
			if (Pocket.HasSpanner()) Out.Row(TEXT("Cheie franceză"), TEXT("Equip spanner · faster repairs"), TEXT("5"), [this] { EquipSpanner(); });
			else Out.Add(Guide(TEXT("parts"), TEXT("Tehnometal"), TEXT("Get a spanner or earn one on a perfect shift")));
			const bool bLoaded = Book.Signal && Book.Flares;
			Out.Row(TEXT("Pistol de semnalizare"), Book.Signal ? (Book.Flares ? FString::Printf(TEXT("Signal pistol · %d flares"), Book.Flares) : FString(TEXT("Out of flares · mark Tehnometal")))
					: FString(TEXT("Take a police car or visit Tehnometal")),
				bLoaded ? TEXT("6") : TEXT("GPS"), [this, bLoaded] { if (bLoaded) EquipSignal(); else Track(TEXT("parts")); });
			Out.Add(Guide(TEXT("see-unirea"), TEXT("Magazinul Unirea"), TEXT("Try on new outfits or buy a radio")));
			Out.Add(To(TEXT("bag"), TEXT("Sacoșa mea"), TEXT("Return to your bag")));
		}
	}
	else if (For == TEXT("electro"))
	{
		Out = { TEXT("Magazinul Unirea · Electrice"), TEXT("Radio portabil"), FString(),
			Book.Radio ? TEXT("Your radio goes wherever you do. H plays Radio Plan on foot. Shift + H skips a song.")
				: TEXT("Take the factory brass band, dance hall and morning bulletin with you. Listen on foot with H.") };
		if (Book.Radio)
			Out.Row(bPortable ? TEXT("Oprește radioul") : TEXT("Ascultă Radio Plan"), TEXT("Toggle the radio"), [this] {
				Close();
				ToggleRadio();
			});
		else Out.Row(TEXT("Radio cu tranzistori"), TEXT("Portable receiver · batteries included"), Lei(Data.Price(TEXT("radio"))), [this] { BuyHousehold(true); });
		Out.Add(Guide(TEXT("clothes"), TEXT("Confecții"), TEXT("Try on a coat across the aisle")));
	}
	else if (For == TEXT("pots"))
	{
		Out = { TEXT("Magazinul Unirea · Menaj"), TEXT("Menaj"), FString(),
			TEXT("One enamel pot and a little patience. Tinned peas restore 30 health instead of 15 once you own a pot.") };
		if (Book.Pot) Out.Add(Leave(TEXT("Am deja una"), TEXT("Your enamel pot is in the cupboard")));
		else Out.Row(TEXT("Cratiță emailată"), TEXT("Cream enamel · blue rim"), Lei(Data.Price(TEXT("pot"))), [this] { BuyHousehold(false); });
		Out.Add(Guide(TEXT("electro"), TEXT("Electrice"), TEXT("Listen to the transistor radios")));
	}
	else if (For == TEXT("statement"))
	{
		Out = { TEXT("Casa de Economii și Consemnațiuni"), TEXT("Extras de cont"), FString(),
			FString::Printf(TEXT("Cash %s   ·   CEC %s   ·   Paid shifts %d"), *Lei(Pocket.Lei()), *Lei(Book.Savings), Book.Shifts) };
		for (const FLifeBook::FEntry& Entry : Book.History)
			Out.Slips.Emplace(Entry.Label, Entry.Lei ? FString::Printf(TEXT("%+d lei"), Entry.Lei) : FString(TEXT("✓")));
		Out.Add(To(TEXT("bag"), TEXT("Sacoșa mea"), TEXT("Return to your bag")));
	}
	else if (For == TEXT("collection"))
	{
		Out = { TEXT("Raftul cu ziare"), TEXT("Ziare de mâine"), FString(), TEXT("Read a clipping again or visit Vasile at Universitate.") };
		const TArray<TSharedPtr<FJsonObject>> Editions = Children(*Data.Root, TEXT("editions"));
		for (int32 I = 0; I < Editions.Num(); I++)
			if (Book.Papers >> I & 1)
				Out.Row(String(*Editions[I], TEXT("headline")), String(*Editions[I], TEXT("day")), FString::FromInt(Number(*Editions[I], TEXT("year"))), [this, I] { OpenPaper(I, false); });
		Out.Add(Guide(TEXT("paper"), TEXT("La chioșc"), TEXT("Locate the newsstand")));
		Out.Add(To(TEXT("bag"), TEXT("Sacoșa mea"), TEXT("Return to your bag")));
	}
	else if (For == TEXT("guide"))
	{
		Out = { TEXT("O.N.T. Carpați"), TEXT("Vederi din București"), FString(),
			TEXT("Walk up for a postcard. Press P in the street to photograph it. The club pays 10 lei per view, plus 45 for the whole set.") };
		for (int32 I = 0; I < Data.Sights.Num(); I++)
		{
			const FLifeSight& Sight = Data.Sights[I];
			const bool bPrinted = (Book.Prints >> I & 1) != 0;
			if (Book.Visits >> I & 1)
				Out.Row(Sight.Name, bPrinted ? TEXT("Postcard & your print") : TEXT("Postcard · photo missing"), TEXT("✓"), [this, I] { OpenCard(I, false); });
			else
				Out.Add(Guide(Sight.Id == TEXT("village") ? FName(TEXT("ignat")) : FName(*(TEXT("see-") + Sight.Id.ToString())), Sight.Name,
					bPrinted ? TEXT("Printed · mark on your map") : TEXT("Mark on your map")));
		}
		Out.Add(To(TEXT("bag"), TEXT("Sacoșa mea"), TEXT("Return to your bag")));
	}
	else if (For == TEXT("postcard") && Data.Sights.IsValidIndex(Edition))
	{
		const FLifeSight& Sight = Data.Sights[Edition];
		Out = { TEXT("Carte poștală · ") + Sight.Mark, Sight.Name, FString(), Sight.Caption };
		Out.Slips.Emplace(Sight.Note, FString());
		if (Sight.Id == TEXT("concert")) Out.Add(Guide(TEXT("concert"), TEXT("Hora tramvaielor"), TEXT("Play țambal with the I.T.B. orchestra")));
		if (Sight.Id == TEXT("unirea"))
		{
			Out.Add(Guide(TEXT("clothes"), TEXT("Confecții"), TEXT("Through the central doors and to your right")));
			Out.Add(Guide(TEXT("electro"), TEXT("Electrice"), TEXT("Portable radios · first counter on the left")));
			Out.Add(Guide(TEXT("pots"), TEXT("Menaj"), TEXT("Enamel cookware · behind the radios")));
		}
		Out.Add(To(TEXT("guide"), TEXT("Open the album"), TEXT("Eight stops around the city")));
		Out.Add(Leave(TEXT("Înapoi"), TEXT("Back to the street")));
	}
	else if (For == TEXT("article") || For == TEXT("paper"))
	{
		const TArray<TSharedPtr<FJsonObject>> Editions = Children(*Data.Root, TEXT("editions"));
		const int32 Which = For == TEXT("paper") ? NextPaper() : Edition;
		if (!Editions.IsValidIndex(Which))
		{
			Out = { TEXT("Difuzarea presei"), TEXT("Dosar complet"), FString(), TEXT("All four editions have dates. The clippings are in your bag.") };
			Out.Add(To(TEXT("collection"), TEXT("Arhiva familiei"), TEXT("Read the four papers again")));
			Out.Add(Guide(TEXT("see-press"), TEXT("Casa Scînteii"), TEXT("Find the printing works")));
			return Out;
		}
		const FJsonObject& Issue = *Editions[Which];
		Out.Title = String(Issue, TEXT("headline"));
		Out.Text = String(Issue, TEXT("column"));
		Out.English = String(Issue, TEXT("columnEnglish"));
		Out.EnglishTitle = String(Issue, TEXT("headlineEnglish"));
		if (For == TEXT("paper"))
		{
			Out.Issuer = TEXT("Difuzarea presei · ") + String(Issue, TEXT("day"));
			Out.Speaker = TEXT("Vasile");
			Out.Stamp = TEXT("Which year?   +6 lei");
			const TArray<TSharedPtr<FJsonValue>>* Years = nullptr;
			if (Issue.TryGetArrayField(TEXT("years"), Years))
				for (const TSharedPtr<FJsonValue>& Value : *Years)
				{
					const int32 Year = Value->AsNumber();
					Out.Row(FString::FromInt(Year), TEXT("File this edition"), [this, Which, Year] { DatePaper(Which, Year); });
				}
		}
		else
		{
			Out.Issuer = FString::Printf(TEXT("%s %d · Arhiva familiei"), *String(Issue, TEXT("day")), int32(Number(Issue, TEXT("year"))));
			Out.Slips.Emplace(String(Issue, TEXT("note")), FString());
			if (bAtKiosk) Out.Add(To(TEXT("paper"), TEXT("Next clipping"), TEXT("Vasile’s bundle")));
			else Out.Add(To(TEXT("collection"), TEXT("More editions"), TEXT("Open the file")));
			Out.Add(Leave(TEXT("Închide ziarul"), TEXT("Fold the paper")));
		}
	}
	else if (For == TEXT("ration") || For == TEXT("fruit"))
	{
		const bool bFruit = For == TEXT("fruit");
		Out = { TEXT("Cartelă de familie · B ") + Card, bFruit ? TEXT("Fructe și legume") : TEXT("Alimentara"), bFruit ? TEXT("Rodica") : TEXT("Doina"),
			bFruit ? TEXT("Am scos ultima lădiță. Aveți și bani mărunți?") : TEXT("Arătați cartela, vă rog. Următoarea aprovizionare, după schimbul doi."),
			TEXT("One parcel per shift") };
		static const TCHAR* const Notes[] = { TEXT("The neighbours need these"), TEXT("Extra bread & cooking oil"), TEXT("The full allocation") };
		const TArray<FLifeBasket>& Orders = bFruit ? Data.Fruit : Data.Ration;
		for (int32 I = 0; I < Orders.Num(); I++)
			Out.Row(Data.Names(Orders[I]), bFruit ? TEXT("Fresh oranges") : Notes[FMath::Min(I, 2)], Lei(Data.Cost(Orders[I])), [this, bFruit, I] { PurchaseOrder(bFruit, I); });
	}
	else if (For == TEXT("basket"))
	{
		Out = { TEXT("Scara B · etajul 4"), TEXT("Un drum pentru doi"), TEXT("Tanti Mioara"),
			TEXT("Eu stau la rând și pentru vecina de la patru. Îmi aduci o pâine, o sticlă cu lapte și o portocală?") };
		Out.Row(TEXT("Deliver the groceries"), TEXT("Bread ×1 · milk ×1 · orange ×1"), TEXT("+42 lei"), [this] { DeliverBasket(); });
		Out.Add(Leave(TEXT("Mai târziu"), TEXT("Both queues are on this street")));
		Out.Add(Guide(TEXT("landing"), TEXT("Scara B"), TEXT("Find your flat beside the fruit stall")));
	}
	else if (For == TEXT("shelf"))
	{
		Out = { TEXT("Alimentara · Raionul conserve"), TEXT("Conserve"), TEXT("Irina"),
			TEXT("Muștar de Bârlad pe trei rafturi. În spate am și mazăre. Cu aia pot să te servesc fără cartelă.") };
		Out.Add(Sell(ELifeItem::Tinned));
		Out.Add(Guide(TEXT("landing"), TEXT("Acasă la bloc"), TEXT("Cook on the stove behind the fruit stand")));
	}
	else if (For == TEXT("inspection") || For == TEXT("press"))
	{
		const bool bPress = For == TEXT("press");
		Out = { TEXT("Întreprinderea 23 August · fișă de pontaj"), LineNames[bPress], bPress ? TEXT("Paula") : TEXT("Nelu"),
			bPress ? TEXT("Stamp eight blanks. Strike while the needle is inside the brass band. The first cycle waits for you.")
				: TEXT("Eight parts. Accept only 62–66 mm hubs with four holes. They want six approved, even on a bad batch."),
			FString::Printf(TEXT("Handle at least %d parts · 24 lei base · 7 per correct part%s"), FLifeShift::PartsForPay,
				Pocket.HasSpanner() ? TEXT(" + bonuses") : TEXT(" · 8/8 wins a spanner")) };
		Out.Row(TEXT("Start shift"), bPress ? TEXT("Space to stamp") : TEXT("A pass · D return"), TEXT("8 pcs"), [this, For] { ClockIn(For); });
		Out.Add(Leave(TEXT("Mai târziu"), TEXT("A paid shift refreshes food coupons")));
	}
	else if (For == TEXT("foreman"))
	{
		Out = { TEXT("Întreprinderea 23 August"), TEXT("Biroul maistrului"), TEXT("Maistrul Sandu"),
			TEXT("Vrei la control sau la presă? La șase piese bune ai și primă. Eu nu știu ce ne-au trimis ăia azi.") };
		Out.Add(Guide(TEXT("inspection"), TEXT("Control tehnic"), TEXT("Inspect the hubs on the left"), FString()));
		Out.Add(Guide(TEXT("press"), TEXT("Presa mecanică"), TEXT("Time each stroke on the right"), FString()));
	}
	else if (For == TEXT("slip") && Slip)
	{
		const int32 Net = Slip->Pay.Net();
		Out.Issuer = TEXT("Stat de plată · 23 August");
		Out.Title = Net ? TEXT("Salariu net") : TEXT("Schimb incomplet");
		Out.Text = Slip->bPerfect && !Book.Spanner && Book.Checks == 1 ? TEXT("Bonus · Cheie franceză. Press 5 to equip your spanner. Repairs are now faster. Both queues have new stock.")
			: Net ? TEXT("Both food counters have a new delivery. Bring your ration card.")
			: TEXT("You need to handle at least four of the eight parts to get paid.");
		Out.Stamp = Net ? TEXT("Achitat") : TEXT("Anulat");
		if (Net)
		{
			Out.Slips.Emplace(TEXT("Retribuție tarifară"), Lei(Slip->Pay.Base));
			Out.Slips.Emplace(TEXT("Acord pe piese"), Lei(Slip->Pay.Piecework));
			Out.Slips.Emplace(TEXT("Primă"), Lei(Slip->Pay.Bonus));
			Out.Slips.Emplace(TEXT("Total de plată"), Lei(Net));
		}
		const FName Again = Slip->bPress ? TEXT("press") : TEXT("inspection");
		Out.Add(Leave(TEXT("Ieșire din tură"), TEXT("Return to the factory floor")));
		Out.Row(TEXT("Another shift"), LineNames[Slip->bPress], [this, Again] { ClockIn(Again); });
		Out.Add(Guide(TEXT("ration"), TEXT("Alimentara"), TEXT("Mark both queues on your map")));
	}
	else if (For == TEXT("cafe"))
	{
		Out = { TEXT("Cofetăria · Universitate"), TEXT("Casa Dulce"), TEXT("Geta"), TEXT("Amandinele le-am făcut azi. Dacă vreți cafea, am numai amestec.") };
		for (const ELifeItem Item : { ELifeItem::Cake, ELifeItem::Fizz, ELifeItem::Coffee }) Out.Add(Sell(Item));
	}
	else if (For == TEXT("parts"))
	{
		Out = { TEXT("Cooperativa · Piese și accesorii"), TEXT("Tehnometal"), TEXT("Emil"),
			TEXT("Trusa o ții în portbagaj. Dacă n-ai timp de pierdut, te scoate din încurcătură.") };
		Out.Add(Sell(ELifeItem::Kit));
		Out.Add(Guide(TEXT("hire"), TEXT("Închirieri auto"), TEXT("Hire a car from the next counter")));
		Out.Row(TEXT("Cheie franceză"), TEXT("Spanner · heavy sweep & faster repairs"), Pocket.HasSpanner() ? FString(TEXT("Equip · 5")) : Lei(Data.Price(TEXT("spanner"))), [this] { EquipSpanner(); });
		Out.Row(Book.Signal ? TEXT("Rachete de semnalizare") : TEXT("Pistol de semnalizare"),
			Book.Signal ? FString::Printf(TEXT("Three flares · %d on hand"), Book.Flares) : FString(TEXT("Signal pistol · four flares to dazzle patrols")),
			Lei(Data.Price(Book.Signal ? TEXT("flares") : TEXT("signalKit"))), [this] { EquipSignal(); });
	}
	else if (For == TEXT("bank"))
	{
		Out = { TEXT("Casa de Economii și Consemnațiuni"), TEXT("Agenția CEC"), TEXT("Sanda"),
			TEXT("Keep 200 lei in savings for complimentary car hire. You have ") + Lei(Book.Savings) + TEXT(" on deposit.") };
		TArray<int32> Sums;
		for (const int32 N : { 50, 200, -50, -Book.Savings })
			if (N && N >= -Book.Savings) Sums.AddUnique(N);
		for (const int32 N : Sums)
			Out.Row(N > 0 ? TEXT("Depunere") : TEXT("Restituire"), N > 0 ? TEXT("Deposit cash") : TEXT("Withdraw savings"), Lei(FMath::Abs(N)), [this, N] { Bank(N); });
		Out.Add(To(TEXT("cec"), TEXT("Libretul tatei"), Book.Passbook >= 3 ? TEXT("Collect the red 1300") : TEXT("Enter Dad’s book in the Dacia draw"), TEXT("CEC")));
	}
	else if (For == TEXT("hire"))
	{
		Out = { TEXT("Oficiul național de turism"), TEXT("Închirieri auto"), TEXT("Ileana"),
			TEXT("T calls your rental until you change cars. Save 200 lei at CEC for free hire.") };
		for (const TSharedPtr<FJsonObject>& Rental : Children(*Data.Root, TEXT("rentals")))
		{
			const int32 Style = Number(*Rental, TEXT("style")), Fee = Book.Savings >= 200 ? 0 : int32(Number(*Rental, TEXT("price")));
			Out.Row(String(*Rental, TEXT("name")), String(*Rental, TEXT("detail")), Fee ? Lei(Fee) : FString(TEXT("CEC")), [this, Style, Fee] { Rent(Style, Fee); });
		}
	}
	else if (For == TEXT("host"))
	{
		Out = { TEXT("Satul Nou · 20 decembrie"), TEXT("Acasă la Veta"), TEXT("Tanti Veta"),
			Book.Ignat ? TEXT("Nu-i lăsa pe oameni să aștepte. Mai sunt porții la masă.")
				: TEXT("Pe toți i-am chemat de Ignat. Petre s-a dus după lemne. Tu te-ai hotărât ce facem cu porcul?") };
		Out.Add(Guide(Book.Ignat ? TEXT("table") : TEXT("pen"), Book.Ignat ? TEXT("Masa de Ignat") : TEXT("Go to the pen"),
			Book.Ignat ? TEXT("Find the family meal") : TEXT("Visit the pig and choose what to do"), FString()));
		Out.Add(Leave(TEXT("Mai stau puțin"), TEXT("Explore the courtyard")));
	}
	else if (For == TEXT("pen"))
	{
		Out = { TEXT("Satul Nou · 20 decembrie"), TEXT("Ignatul"), TEXT("Nea Petre"),
			TEXT("The family is ready for the traditional meal. You may feed the pig or take part in the sacrifice off screen.") };
		Out.Row(TEXT("Feed the pig"), TEXT("Leave a piece of bread"), TEXT("1 loaf"), [this] { Feed(); });
		Out.Add(To(TEXT("confirm"), TEXT("Sacrifice the pig"), TEXT("Continue to the family’s decision")));
		Out.Add(Leave(TEXT("Leave the pen"), TEXT("Come back another time")));
	}
	else if (For == TEXT("confirm"))
	{
		Out = { TEXT("Satul Nou · ziua de Ignat"), TEXT("La masa familiei"), FString(),
			TEXT("This will sacrifice the pig and skip ahead to pomana porcului. The pig will be gone from the pen on future visits.") };
		Out.Add(Leave(TEXT("Keep the pig"), TEXT("Return to the yard")));
		Out.Row(TEXT("Sacrifice the pig"), TEXT("Fade to the shared winter meal"), [this] { Celebrate(); });
	}
	else if (For == TEXT("table"))
	{
		Out = { TEXT("Satul Nou · bucătăria de vară"), Book.Ignat ? TEXT("Pomana porcului") : TEXT("Masa din curte"), TEXT("Tanti Veta"),
			Book.Ignat ? TEXT("Ia și du-le oamenilor porțiile. Uite, două sunt pentru tine.") : TEXT("La schimb pentru o sticlă de ulei îți dau două pâini, din cuptorul nostru.") };
		if (Book.Ignat)
		{
			const TArray<TSharedPtr<FJsonObject>> Guests = Children(*Data.Root, TEXT("neighbours"));
			int32 Next = 0;
			while (Next < Guests.Num() && (Book.Portions >> Next & 1)) Next++;
			if (Next < Guests.Num())
				Out.Row(TEXT("Serve ") + String(*Guests[Next], TEXT("name")), TEXT("Find the guest ") + String(*Guests[Next], TEXT("hint")), FString::Printf(TEXT("%d / 3"), Next + 1), [this, Next] { TakePlate(Next); });
			else Out.Add(Leave(TEXT("Sit with the family"), TEXT("Enjoy the rest of the afternoon")));
		}
		else if (bFed && !bSeated) Out.Row(TEXT("Stai la masă"), TEXT("Sit down with the family. The pig stays in the pen."), [this] { SitDown(); });
		Out.Row(TEXT("Trade for bread"), TEXT("One bottle of oil for two fresh loaves"), [this] { Trade(); });
		if (!Book.Ignat) Out.Add(Guide(TEXT("pen"), TEXT("La coteț"), TEXT("Visit the pig pen"), FString()));
	}
	return Out;
}

// ---- Dad's savings book ----

FLifeForm UAusterityLife::WriteBook(FName For)
{
	const FLifeBook& Book = Pocket.Book();
	const int32 Step = Book.Passbook;
	const FString Missing = FString::FromInt(FMath::Max(0, 200 - Book.Savings));
	const FLifeChoice Bank = Guide(TEXT("bank"), TEXT("Agenția 24"), TEXT("Sanda · Universitate · B for the bus"));
	const FLifeChoice Kiosk = Guide(TEXT("paper"), TEXT("Difuzarea presei"), TEXT("Find the CEC results at the kiosk"));
	const FLifeChoice Flat = Guide(TEXT("phone"), TEXT("Acasă la bloc"), TEXT("Alimentara · Scara B · B for the bus"));
	const FLifeChoice Back = To(TEXT("bank"), TEXT("Operațiuni de cont"), TEXT("Deposits and withdrawals"), FString::Printf(TEXT("%d lei"), Book.Savings));
	const FLifeChoice Father = Guide(TEXT("father"), TEXT("La tata"), TEXT("Satul Nou · drive the red Dacia to the gate"));
	const FLifeChoice Red = { Step == 4 ? TEXT("Adu mașina") : TEXT("Ridică mașina"), Step == 4 ? TEXT("Bring the Dacia to a nearby road") : TEXT("Take the keys to your red 1300"), TEXT("1-B-2436"),
		[this, Step, Missing] {
			if (Step == 3 && Pocket.Book().Savings < 200) return Error(TEXT("Deposit the missing ") + Missing + TEXT(" lei before collecting the car."));
			if (!CollectDacia()) return Error(TEXT("Find a quiet spot outdoors, on foot, near a clear road."));
			Close();
			Cue(Step == 4 ? TEXT("key") : TEXT("applause"));
			if (Step == 3) Say(TEXT("Sanda|S-o stăpâniți sănătoși! Să-i spui lui taică-tău că e roșie, cum și-a dorit."));
		} };
	FLifeForm Out;
	static const TCHAR* const Marks[] = { TEXT(""), TEXT("5 000 LEI"), TEXT("ÎNSCRIS"), TEXT("VERIFICAT"), TEXT("PREDAT") };
	if (Step)
		Out.Print = StoryJson::Make({ { TEXT("savings"), StoryJson::Make({ { TEXT("branch"), TEXT("24") }, { TEXT("number"), TEXT("184 297") }, { TEXT("mark"), Marks[Step] } }) } });

	if (For == TEXT("draw") && Step == 2)
	{
		Out.Issuer = TEXT("Scînteia   /   București  ·  Însemnări din Capitală");
		Out.Title = TEXT("Lista libretelor cîștigătoare");
		Out.Text = TEXT("Vasile a pus deoparte pagina cu rezultatele. Match both the agency number and the six digits on Dad’s book.");
		for (const FBookResult& Result : Results)
			Out.Row(Result.Serial, FString(TEXT("Agenția nr. ")) + Result.Branch, [this, &Result] {
				if (FCString::Strcmp(Result.Branch, TEXT("24"))) return Error(TEXT("The number matches, but check the issuing branch."));
				if (FCString::Strcmp(Result.Serial, TEXT("184 297"))) return Error(TEXT("Right agency. Check both groups of three digits."));
				if (!Pocket.StampPassbook(3)) return Error(TEXT("Keep 200 lei on deposit. Take the paper back to the bank."));
				Cue(TEXT("stamp"));
				Show(TEXT("passbook"));
			});
		Out.Add(To(TEXT("paper"), TEXT("La chioșc"), TEXT("Read the other papers")));
		return Out;
	}
	if (For == TEXT("cec"))
	{
		Out.Issuer = TEXT("CEC   /   Agenția 24");
		Out.Title = Step == 3 ? TEXT("Cheile sunt aici") : TEXT("Cîștiguri în autoturisme");
		Out.Speaker = TEXT("Sanda");
		Out.Text = Step == 1 ? TEXT("„Îl știu pe tatăl tău. În ziua de leafă era primul la ghișeu.” You need 200 lei on deposit.")
			: Step == 3 ? TEXT("„Verificat. Îi scriu eu numărul pe hârtie, să nu uite unde a lăsat-o.” Your savings are still yours.")
			: BookSteps[Step];
		const bool bShort = Step == 1 && Book.Savings < 200;
		if (Step == 0) Out.Add(Flat);
		else if (bShort) Out.Add(Back);
		else if (Step == 1)
			Out.Row(TEXT("Înscrie libretul"), TEXT("Register the family entry · keep your deposit"), TEXT("CEC"), [this, Missing] {
				if (!Pocket.StampPassbook(2)) return Error(TEXT("Deposit another ") + Missing + TEXT(" lei first."));
				Cue(TEXT("stamp"));
				Show(TEXT("cec"));
			});
		else Out.Add(Step == 2 ? Kiosk : Red);
		if (bShort) Out.Add(Guide(TEXT("inspection"), TEXT("Schimb la uzină"), TEXT("Earn the missing ") + Missing + TEXT(" lei at 23 August")));
		else Out.Add(Back);
		return Out;
	}
	Out.Issuer = TEXT("Familia Bolojănescu   /   Blocul 32");
	Out.Title = Step == 3 ? TEXT("Am câștigat!") : Step == 4 ? TEXT("Dacia tatei") : TEXT("Libretul tatei");
	Out.Text = Step == 1 ? FString(TEXT("„Ilie, cînd aduce Vasile ziarele, vezi și de noi. Eu nu mai văd cifrele alea mărunte.”  ")) + BookSteps[1] : FString(BookSteps[Step]);
	const bool bDriving = StoryWorld::IsDriving(this);
	Out.Add(Step == 0 ? Flat : Step == 2 ? Kiosk : Step == 4 ? (bDriving ? Father : Red) : Bank);
	if (Step == 4 && !bDriving) Out.Add(Father);
	Out.Add(To(TEXT("bag"), TEXT("Sacoșa mea"), TEXT("Back to your bag")));
	return Out;
}

// ---- Bottles, bus and metro ----

FLifeForm UAusterityLife::WritePeco(FName For)
{
	const FLifeBook& Book = Pocket.Book();
	FLifeForm Out;
	if (For == TEXT("waybill") && Sunday.Bill())
	{
		const FLifeSunday::FBill& Bill = *Sunday.Bill();
		Out = { TEXT("Foaie de parcurs  /  ") + Bill.Plate, Bill.Route ? TEXT("Bun de tipar") : TEXT("Pachetul bunicii"), FLifeSunday::Run(Bill.Route).Recipient,
			Bill.Route ? TEXT("Tocmai la timp, tovarășe. În zece minute intrăm la tipar.") : TEXT("Să nu uitați plasa în portbagaj! V-am pus și niște mere în ea.") };
		Out.Stamp = FString::Printf(TEXT("%d%s%s − %d lei fuel = %d lei   ·   %.1f km, %.1f L left"), Bill.Base, Bill.Clean ? TEXT(" + 25 clean") : TEXT(""), Bill.Family ? TEXT(" + 24 family") : TEXT(""),
			Bill.Fuel, Bill.Net, Bill.Kilometres, Bill.Left);
		Out.Add(Leave(TEXT("Drum bun!"), TEXT("Back to free roam")));
		Out.Add(Guide(TEXT("peco"), TEXT("Altă duminică"), TEXT("Return to PECO by the factory")));
		return Out;
	}
	if (For == TEXT("coupon"))
	{
		Out = { TEXT("PECO   /   Auto particular  ·  ") + Sunday.Plate(), TEXT("Duminică pe șosea"), FString(),
			TEXT("Only cars with the right last digit can travel each Sunday. Match your plate to a day. Wait for fuel and pay for what you take out of the fee.") };
		for (int32 I = 0; I < 2; I++)
		{
			const FLifeSunday::FRun& Run = FLifeSunday::Run(I);
			Out.Row(FString(TEXT("Numere ")) + Run.Word + (Book.Sundays >> I & 1 ? TEXT("   ✓") : TEXT("")), FString(Run.English) + TEXT(" plates · ") + Run.Title, Lei(Run.Pay),
				[this, I] { if (const FString Why = Sunday.Start(I); !Why.IsEmpty()) Error(Why); });
		}
		Out.Add(Leave(TEXT("Altă dată"), TEXT("Drive away")));
		return Out;
	}
	Out = { TEXT("PECO   /   23 August"), TEXT("La benzinărie"), TEXT("Cora"), TEXT("Un drum duminică? Pick a car for the parcel run. Take the wheel and press E at the tail of the petrol queue.") };
	const auto Bring = [&](const TCHAR* Title, int32 Style, const TCHAR* Trim, int32 Fee) {
		const FString Number = FLifeSunday::Plate(Style, Trim, Running == EMode::Outing);
		const FLifeSunday::FRun& Run = FLifeSunday::Run(FLifeSunday::Parity(Number));
		Out.Row(Title, Number + TEXT("  /  ") + Run.English + TEXT(" · ") + Run.Title, Fee ? Lei(Fee) : FString(TEXT("Chei")), [this, Style, Trim = FString(Trim), Fee, Number] {
			if (Pocket.Lei() < Fee) return Error(FString::Printf(TEXT("You need %d more lei."), Fee - Pocket.Lei()));
			if (!BringToPeco(Style, Trim, Fee)) return Error(TEXT("The pick-up bay is busy. Move your parked car first."));
			Toast(TEXT("Find ") + Number + TEXT("   /   F to drive · E to join the line"), 6);
		});
	};
	int32 Old = 0;
	for (const TSharedPtr<FJsonObject>& Rental : Children(*FLifeData::Get().Root, TEXT("rentals")))
		if (int32(Number(*Rental, TEXT("style"))) == 22 && Book.Savings < 200) Old = Number(*Rental, TEXT("price"));
	if (Book.Passbook == 4) Bring(TEXT("Dacia tatei"), 8, TEXT("prize"), 0);
	Bring(TEXT("Dacia mea"), 0, TEXT(""), 0);
	Bring(TEXT("Dacia Papuc"), 6, TEXT(""), 26);
	Bring(TEXT("Dacia 1100"), 22, TEXT(""), Old);
	Out.Add(Leave(TEXT("Pe cont propriu"), TEXT("Bring your own car to the queue")));
	return Out;
}

FLifeForm UAusterityLife::WriteBottles(bool bCounter)
{
	const FLifeData& Data = FLifeData::Get();
	const FLifeBook& Book = Pocket.Book();
	const int32 Pairs = Book.Empties / 2;
	FLifeForm Out;
	Out.Issuer = bCounter ? TEXT("Alimentara   /   Ambalaje") : TEXT("Sacoșa mea   /   Ambalaje");
	Out.Title = TEXT("Sticle și borcane");
	Out.Speaker = bCounter ? TEXT("Nina") : TEXT("");
	Out.Text = bCounter ? TEXT("Sticlele aici, vă rog. Să nu fie ciobite. Vă dau banii sau luați o pîine?")
		: TEXT("Take the blue carriers to Nina. She pays 1 leu for each pair, or a loaf for six. Milk, cooking oil and Brifcor leave a bottle too.");
	Out.Stamp = FString::Printf(TEXT("%d in bag   ·   %d / %d carriers collected"), Book.Empties, Bits(Book.Collected), Data.BottlePlaces.Num());
	if (bCounter)
	{
		Out.Row(TEXT("În numerar"), TEXT("Return each pair for 1 leu"), TEXT("+") + Lei(Pairs), [this] { Redeem(false); });
		Out.Row(TEXT("La schimb"), TEXT("Trade six for one loaf · no ration stamp"), TEXT("6 → 1"), [this] { Redeem(true); });
	}
	else Out.Add(Guide(TEXT("returns"), TEXT("Alimentara · Ambalaje"), TEXT("Nina · left of the exit")));
	TArray<int32> Near;
	for (int32 I = 0; I < Data.BottlePlaces.Num(); I++)
		if (!(Book.Collected >> I & 1)) Near.Add(I);
	Near.Sort([&](int32 A, int32 B) { return Metres(Data.BottlePlaces[A].At) < Metres(Data.BottlePlaces[B].At); });
	Near.SetNum(FMath::Min(Near.Num(), bCounter ? 1 : 3));
	for (const int32 Site : Near)
		Out.Row(Data.BottleNames[Site].Key, FString::Printf(TEXT("Collect %d empties · %d m"), Data.BottleNames[Site].Value, FMath::CeilToInt32(Metres(Data.BottlePlaces[Site].At))), TEXT("GPS"), [this, Site] {
			Close();
			TrackPlace(FName(TEXT("bottles"), Site + 1), FLifeData::Get().BottlePlaces[Site].At);
		});
	if (Near.IsEmpty()) Out.Add(Guide(TEXT("foreman"), TEXT("Uzina 23 August"), TEXT("Finish a paid shift for a new delivery")));
	return Out;
}

FLifeForm UAusterityLife::WriteBus()
{
	FLifeForm Out;
	Out.Issuer = TEXT("I.T.B.   /   Bilet de călătorie");
	Out.Title = TEXT("Autobuzul");
	Out.Text = TEXT("Where to? The fare is one leu. Without a coin the driver looks the other way.");
	if (Story()->City() && Story()->City()->IsDark())
		Out.Text = TEXT("The trams have stopped, so everybody is on this one. You can ride on the step. Watch your pockets.");
	if (const FLifeQueue* Held = Holding())
		Out.Stamp = Milk.IsActive() && Fruit.IsActive() ? FString(TEXT("Leaving will cost you both places in line.")) : FString::Printf(TEXT("Leaving will cost you your place at %s."), Held->Name());
	for (const FLifeStop& Stop : FLifeData::Get().Stops)
	{
		const double Far = Metres(Stop.Landing.At);
		Out.Row(Stop.Name, Stop.Label, Far < 60 ? FString(TEXT("Here")) : FString::Printf(TEXT("%.1f km"), Far / 1000), [this, Key = Stop.Key] {
			const FString Why = CannotTravel();
			if (!Why.IsEmpty()) Error(Why);
			else Travel(Key);
		});
	}
	return Out;
}

FLifeForm UAusterityLife::WriteMetro()
{
	const TArray<TSharedPtr<FJsonObject>> Stations = Children(*FLifeData::Get().Root, TEXT("metro"));
	FLifeForm Out;
	Out.Issuer = TEXT("Metrou   /   Magistrala II");
	Out.Title = Stations.IsValidIndex(Edition) ? String(*Stations[Edition], TEXT("name")) : FString(TEXT("Metrou"));
	Out.Text = TEXT("One leu opens the gate. The ticket covers the whole line.");
	for (int32 I = 0; I < Stations.Num(); I++)
		if (I != Edition)
			Out.Row(String(*Stations[I], TEXT("name")), Pocket.Book().Metro >> I & 1 ? TEXT("Direcția cunoscută") : TEXT("Take the next train"), TEXT("1 leu"),
				[this, From = Edition, I] { TakeMetro(From, I); });
	return Out;
}
