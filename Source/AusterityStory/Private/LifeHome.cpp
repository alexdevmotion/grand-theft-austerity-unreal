#include "AusterityLife.h"

#include "AusterityStory.h"
#include "LifeData.h"

using StoryJson::Children;
using StoryJson::Number;
using StoryJson::String;

/** Apartment 16 and its neighbour, from src/life/home.ts and wireless.ts. */

namespace
{
	/** Minutes from 19:00 at which something changes on the only channel. */
	constexpr int32 Breaks[] = { 0, 39, 92, 99, 111, 115, 158, 173, 180 };
	constexpr int32 Clear = 7;
}

int32 UAusterityLife::Minute() const { return FMath::FloorToInt32((Clock - 19) * 60 + 0.00001); }
double UAusterityLife::Signal() const { return IsBlackout() || !Tv.bOn || !IsOnAir() ? 0 : 1 - FMath::Min(1.0, FMath::Abs(Tv.Dial - Clear) * 0.189); }

FLifeForm UAusterityLife::WriteHome(FName For)
{
	const FLifeData& Data = FLifeData::Get();
	const FLifeBook& Book = Pocket.Book();
	const UAusterityStory* Campaign = Story();
	const bool bCampaign = Running == EMode::Campaign && Campaign && Campaign->IsRunning();
	const uint32 Supply = bCampaign && Campaign->Stage() == TEXT("free") ? Campaign->Campaign().State.supply : 0;
	const bool bBlock = Supply == AUS_SUPPLY_BLOCK;
	const FString Issuer = TEXT("Blocul 32 · Scara B   /   ") + ClockText();
	const FLifeChoice ToTv = Guide(TEXT("television"), TEXT("Televizorul"), TEXT("Settle in for the evening programme"));
	const FLifeChoice ToStove = Guide(TEXT("stove"), TEXT("La bucătărie"), TEXT("Make supper at No. 16"));
	const FLifeChoice Supper = Guide(TEXT("neighbour"), TEXT("Apartamentul 17"), TEXT("Bring Anica the extra portion"));
	FLifeForm Out;
	Out.Issuer = Issuer;

	if (For == TEXT("landing"))
	{
		Out.Title = TEXT("Avizierul scării");
		Out.Speaker = TEXT("Bilet pentru Ilie");
		Out.Text = Supply ? TEXT("A venit apa caldă! Cine a lăsat ligheanul albastru la etajul trei să vină să și-l ia.")
			: TEXT("Dacă pui de mâncare, vezi și de Anica de la 17. A venit de la schimbul trei. Iar ne-au oprit căldura.");
		Out.Stamp = TEXT("Ap. 16   ·   First door on the left");
		if (Supply)
			Out.Row(TEXT("Dă drumul la apă"), TEXT("Warm up for a sprint boost"), bBlock ? TEXT("120 s") : TEXT("60 s"), [this] {
				Close();
				Cue(TEXT("well"));
				if (UAusterityStory* Owner = Story()) Owner->WarmUp();
				Say(TEXT("Mama|Lasă și ușa deschisă, mamă, să se încălzească și pe hol."));
			});
		if (bBlock)
		{
			const int32 Relays = Campaign->Campaign().RelayCount();
			Out.Row(TEXT("Dă și la vecini"), TEXT("Pirate 3 relays, then open the city circuit for good."), FString::Printf(TEXT("%d / 3"), FMath::Min(3, Relays)), [this, Relays] {
				if (Relays < 3) return Error(TEXT("Choose Radio relays on the City map to track the nearest one."));
				Close();
				if (UAusterityStory* Owner = Story()) Owner->Share();
			});
		}
		Out.Add(Book.Packed ? Supper : ToStove);
		Out.Add(ToTv);
		Out.Add(Guide(TEXT("phone"), TEXT("Telefonul"), Book.Passbook ? TEXT("Check for deliveries at the food shop") : TEXT("Find Dad’s savings book beside the phone")));
		Out.Add(Guide(TEXT("wireless"), TEXT("Radioul Gloria"), TEXT("Music and shortwave news beside the TV")));
	}
	else if (For == TEXT("wireless"))
	{
		Out.Issuer = TEXT("Scara B   /   Ap. 16");
		Out.Title = TEXT("Gloria 3");
		Out.Text = TEXT("Aparat cu baterii");
		Out.English = TEXT("The batteries work even during a power cut.");
		const TArray<TSharedPtr<FJsonObject>> Stations = Children(*Data.Root, TEXT("dial"));
		StoryJson::FList Dial;
		for (int32 I = 0; I < Stations.Num(); I++)
		{
			const FString Title = String(*Stations[I], TEXT("title"));
			Out.Row(Title, String(*Stations[I], TEXT("detail")), String(*Stations[I], TEXT("band")), [this, I] { Listen(I + 1); });
			Dial.Add(StoryJson::Make({ { TEXT("title"), Title }, { TEXT("band"), String(*Stations[I], TEXT("band")) }, { TEXT("mark"), Number(*Stations[I], TEXT("mark")) } }));
		}
		Out.Print = StoryJson::Make({ { TEXT("stations"), Dial }, { TEXT("channel"), Channel } });
		Out.Row(TEXT("Oprit"), TEXT("Switch off"), [this] { Listen(0); });
	}
	else if (For == TEXT("neighbour"))
	{
		Out.Title = TEXT("Apartamentul 17");
		Out.Speaker = TEXT("Tanti Anica");
		Out.Text = Book.Packed ? TEXT("Tu ești, Ilie? Ai grijă cum pășești. N-a mai venit nimeni să schimbe becul pe scară.")
			: Supply ? TEXT("Am scos dopul de la cadă să văd dacă se duce. Se duce. Mai vine, nu?")
			: TEXT("Mi-am pus încă un pulover. Caloriferul e tot rece. Dacă-ți rămâne o porție, bate la mine.");
		if (bCampaign && Book.Repair == 3 && !Book.Packed)
		{
			const FAusterityLine Told = AskAboutRiser();
			Out.Text = Told.Text;
			Out.English = Told.English;
		}
		if (Book.Packed) Out.Row(TEXT("Poftă bună!"), TEXT("Share the hot meal"), TEXT("+2 oranges"), [this] { Share(); });
		else Out.Add(ToStove);
		Out.Add(ToTv);
	}
	else if (For == TEXT("stove"))
	{
		Out.Title = TEXT("În bucătărie");
		Out.Text = Book.Packed ? TEXT("Your second portion is ready. Carry it down the hall before starting another batch.")
			: TEXT("Cook for two. A hot supper restores all health and gives you a minute of faster running. Save the second portion for Anica.");
		if (Book.Packed)
		{
			Out.Add(Supper);
			Out.Add(ToTv);
		}
		else
		{
			Out.Row(TEXT("Mazăre scăzută"), Book.Pot ? TEXT("One tin · your enamel pot saves the oil") : TEXT("One tin of peas and one bottle of oil"), [this] { Cook(true); });
			Out.Row(TEXT("Lapte cu pâine"), TEXT("One loaf and one bottle of milk"), [this] { Cook(false); });
			Out.Add(Guide(TEXT("shelf"), TEXT("Raionul conserve"), TEXT("Buy peas at Alimentara without queuing")));
		}
	}
	else if (For == TEXT("phone"))
	{
		Out.Issuer = TEXT("Telefon · Alimentara");
		Out.Title = TEXT("Alo, ați primit ceva?");
		Out.Speaker = TEXT("Doina");
		Out.Text = FString(Book.Ration ? TEXT("La lapte s-a terminat.") : TEXT("Am și lapte și pâine, dacă veniți acum."))
			+ (Book.Fruit ? TEXT(" S-au dat și portocalele.") : TEXT(" Au mai rămas portocale la tarabă.")) + TEXT(" Mazăre avem destulă.");
		Out.English = FString(Book.Ration ? TEXT("The milk is all gone.") : TEXT("I have both milk and bread, if you come now."))
			+ (Book.Fruit ? TEXT(" The oranges went too.") : TEXT(" There are still oranges at the stall.")) + TEXT(" We have plenty of peas.");
		if (Book.Ration) Out.Add(Guide(TEXT("inspection"), TEXT("Schimbul doi"), TEXT("A paid shift brings the next delivery")));
		else Out.Add(Guide(TEXT("ration"), TEXT("Alimentara"), TEXT("Join the milk queue outside")));
		Out.Add(Guide(TEXT("shelf"), TEXT("Conserve"), TEXT("Peas are always in stock")));
		Out.Add(Book.Packed ? Supper : ToStove);
		Out.Row(Book.Passbook == 4 ? TEXT("Dacia tatei") : TEXT("Libretul tatei"),
			Book.Passbook == 4 ? TEXT("Visit Dad in Satul Nou") : Book.Passbook ? TEXT("Check the CEC draw") : TEXT("Pick up the green book beside the phone"), TEXT("CEC"), [this] {
				if (!Pocket.Book().Passbook) Pocket.StampPassbook(1);
				Show(TEXT("passbook"));
			});
	}
	else if (For == TEXT("television"))
	{
		Out.Title = TEXT("Programul de seară");
		Out.Text = IsBlackout() ? TEXT("The power is out until 20:51. The set on the left runs on batteries.")
			: TEXT("Three hours on a single channel. Tune the aerial with ← and →. The whole block goes dark at 20:39.");
		Out.Stamp = TEXT("19:00   ·   Telejurnal     /     21:38   ·   Meteo");
		if (IsOnAir())
			Out.Row(TEXT("Urmărește programul"), TEXT("Watch the television"), [this] {
				SetTelevision(true);
				Show(TEXT("broadcast"));
			});
		else
			Out.Row(TEXT("Așteaptă ora 19"), TEXT("Wait until the evening broadcast"), [this] {
				SetHour(19);
				SetTelevision(true);
				Show(TEXT("broadcast"));
			});
		Out.Row(Tv.bOn ? TEXT("Oprește televizorul") : TEXT("Pornește televizorul"), Tv.bOn ? TEXT("Switch off") : TEXT("Switch on and keep walking"), [this] {
			SetTelevision(!Tv.bOn);
			Close();
		});
		Out.Add(Book.Packed ? Supper : ToStove);
		Out.Add(Guide(TEXT("wireless"), TEXT("Radioul Gloria"), TEXT("Music and news during the blackout")));
	}
	else // broadcast
	{
		const TArray<TSharedPtr<FJsonObject>> Programme = Children(*Data.Root, TEXT("programme"));
		int32 Segment = INDEX_NONE;
		for (int32 I = 0; I < Programme.Num(); I++)
			if (IsOnAir() && Minute() >= Number(*Programme[I], TEXT("at"))) Segment = I;
		const int32 Percent = FMath::RoundToInt32(Signal() * 100);
		const FString Now = Programme.IsValidIndex(Segment) ? String(*Programme[Segment], TEXT("title")) : FString();
		Out.Title = TEXT("Programul 1");
		Out.Text = IsBlackout() ? FString(TEXT("Pană de curent   ·   Power returns at 20:51")) : !IsOnAir() ? FString(TEXT("Program TV   ·   19:00 – 22:00"))
			: Tv.Dial != Clear ? FString::Printf(TEXT("%s     %d%%"), Tv.Dial < Clear ? TEXT("Turn right   →") : TEXT("←   Turn left"), Percent)
			: Now + TEXT("   ·   100%");
		Out.Print = StoryJson::Make({ { TEXT("programme"), Now }, { TEXT("segment"), Segment }, { TEXT("minute"), Minute() }, { TEXT("clock"), ClockText() },
			{ TEXT("signal"), Signal() }, { TEXT("dial"), Tv.Dial }, { TEXT("blackout"), IsBlackout() } });
		Out.Row(TEXT("←"), TEXT("Turn the aerial left"), [this] { TuneTelevision(-1); });
		Out.Row(TEXT("→"), TEXT("Turn the aerial right"), [this] { TuneTelevision(1); });
		Out.Row(TEXT("Mai târziu"), TEXT("Skip to what comes next"), [this] {
			int32 Next = 0;
			if (IsOnAir())
				for (const int32 At : Breaks)
					if (At > Minute())
					{
						Next = At;
						break;
					}
			SetHour(19 + Next / 60.0);
			if (!IsBlackout()) Cue(TEXT("tune"));
			Show(TEXT("broadcast"));
		});
		Out.Row(TEXT("Oprește televizorul"), TEXT("Switch off"), [this] {
			SetTelevision(false);
			Close();
		});
	}
	return Out;
}

void UAusterityLife::SetTelevision(bool bOn)
{
	if (Tv.bOn == bOn) return;
	Tv.bOn = bOn;
	if (bOn && Channel) Channel = 0;
	if (!IsBlackout()) Cue(bOn ? TEXT("tvOn") : TEXT("tvOff"));
	Send(TEXT("life.television"), NAME_None, bOn);
}

void UAusterityLife::TuneTelevision(int32 Step)
{
	if (!IsOnAir() || IsBlackout()) return;
	Tv.Dial = FMath::Clamp(Tv.Dial + Step, 0, 10);
	const bool bFound = Tv.Dial == Clear && !Pocket.Book().Tuned;
	if (bFound) Pocket.Post(TEXT("Telejurnal · programul 1"), 0, {}, [](FLifeBook& Next) { Next.Tuned = 1; });
	Cue(bFound ? TEXT("stamp") : TEXT("tune"));
	Show(TEXT("broadcast"));
}

void UAusterityLife::Listen(int32 Station)
{
	const TArray<TSharedPtr<FJsonObject>> Stations = Children(*FLifeData::Get().Root, TEXT("dial"));
	if (Station && !Stations.IsValidIndex(Station - 1)) return;
	if (Station)
	{
		SetTelevision(false);
		bPortable = false;
	}
	Channel = Station;
	Cue(Station ? TEXT("tune") : TEXT("key"));
	Send(TEXT("life.radio"), Station ? FName(*String(*Stations[Station - 1], TEXT("music"))) : FName(TEXT("off")), Station);
	Show(TEXT("wireless"));
}

void UAusterityLife::Cook(bool bPeas)
{
	if (Pocket.Book().Packed) return;
	if (!Pocket.Prepare(bPeas))
		return Error(Pocket.Book().Bag[ELifeItem::Orange] > 97 ? TEXT("Leave room for two oranges from Anica. Take some to Mioara.")
			: bPeas ? TEXT("Check the preserves counter and the oil ration, or buy an enamel pot at Unirea.")
			: TEXT("Bring milk and bread from the morning queue."));
	Heal(100);
	Warm(60);
	Cue(TEXT("tin"));
	Track(TEXT("neighbour"));
	Toast(TEXT("Oala e gata   /   +60 s sprint   ·   Take a portion to No. 17"), 5);
	Send(TEXT("feat"), TEXT("supper"));
}

void UAusterityLife::Share()
{
	if (!Pocket.Share()) return Error(TEXT("Leave room for two oranges from Anica. Take some to Mioara."));
	Close();
	Untrack();
	Cue(TEXT("bite"));
	Say(TEXT("Tanti Anica|Săru’ mâna, Ilie. Pe farfuria ta ți-am pus două portocale. Du-te, că începe programul!"));
	Toast(TEXT("Scara B   /   Two oranges from Anica"), 5);
}
