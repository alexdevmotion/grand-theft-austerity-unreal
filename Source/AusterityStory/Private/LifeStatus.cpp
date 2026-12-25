#include "AusterityLife.h"
#include "AusterityNight.h"
#include "AusterityPlan.h"
#include "AusterityStory.h"

#include "AusterityAxes.h"
#include "LifeContacts.h"
#include "LifeData.h"

using StoryJson::Children;
using StoryJson::String;

TOptional<FAusterityObjective> UAusterityLife::Errand(bool bMission) const
{
	const UAusterityNight* Night = UAusterityNight::Get(this);
	const UAusterityPlan* Plan = UAusterityPlan::Get(this);
	const bool bCalm = State()->Stars() == 0;
	if (Night->IsActive()) return Night->Status();
	if (Plan->IsBusy()) return Plan->Status();
	if (!bCalm) return {};
	if (TOptional<FAusterityObjective> Out = Night->Status()) return Out;
	if (TOptional<FAusterityObjective> Out = Plan->Status()) return Out;
	return Status(bMission);
}

/** The status card of src/life/life.ts: the campaign's objective makes room for it. */
TOptional<FAusterityObjective> UAusterityLife::Status(bool bMission) const
{
	const FLifeData& Data = FLifeData::Get();
	const FLifeBook& Book = Pocket.Book();
	FAusterityObjective Out;
	Out.Id = TEXT("life");
	if (PinAt)
	{
		Out.bHasMarker = true;
		Out.Marker = *PinAt;
	}
	const auto Card = [&Out](const FString& Label, const FString& Title, const FString& Hint) -> TOptional<FAusterityObjective> {
		Out.Act = Label;
		Out.Title = Title;
		Out.Hint = Hint;
		return Out;
	};
	if (Running == EMode::Off) return {};
	if (Approach)
	{
		if (Approach->Line == TEXT("circus")) return Card(TEXT("Circul de Stat"), TEXT("Rândul I"), TEXT("Taking your seat. X to cancel."));
		if (Approach->Line == TEXT("concert")) return Card(TEXT("Sala Palatului"), TEXT("Hora tramvaielor"), TEXT("Joining the orchestra. X to cancel."));
		return Card(TEXT("Uzina 23 August"), Approach->Line == TEXT("press") ? TEXT("Presa mecanică") : TEXT("Control tehnic"), TEXT("Taking your place at the line. X to cancel."));
	}
	if (Family.IsActive()) return Family.Status();
	if (const TOptional<FAusterityObjective> Errand = Sunday.Status()) return Errand;
	if (const TOptional<FAusterityObjective> Portrait = Family.Status()) return Portrait;
	const FLifeQueue* Here = Waiting();
	const FLifeQueue* Held = Holding();
	if (const FLifeQueue* Queue = Here ? Here : Held)
	{
		if (!PinAt)
		{
			Out.bHasMarker = true;
			Out.Marker = Queue->Goal().At;
		}
		const FString Tip = Queue->IsReady() && Here ? FString(TEXT("Step up to the till for your parcel."))
			: Queue == Held ? (Queue->IsReady() ? FString::Printf(TEXT("Your turn · %d s to return"), Queue->SecondsLeft())
				: Queue == &Milk && !Book.Fruit && !Fruit.IsActive() ? FString::Printf(TEXT("Oranges at Fructe. Return to your bag in %d s."), Queue->SecondsLeft())
				: FString(TEXT("Your bag is holding your place.")))
			: Held ? FString::Printf(TEXT("%s holds your place for %d s."), Held->Name(), Held->SecondsLeft())
			: FString(Queue->bFruit ? TEXT("Wait here or press E to leave a bag.") : TEXT("E leaves your milk bottles here. Look for fruit."));
		return Card(FString(Queue->Name()) + (Queue == Held ? TEXT("   /   Bag left") : TEXT("   /   La coadă")),
			Queue->Ahead ? FString::Printf(TEXT("%d ahead of you"), Queue->Ahead) : FString(TEXT("Your turn")), Tip);
	}
	const FName Place = Lot();
	if (Plate >= 0)
	{
		const TArray<TSharedPtr<FJsonObject>> Guests = Children(*Data.Root, TEXT("neighbours"));
		return Card(FString::Printf(TEXT("Pomana porcului   /   %d of 3"), Plate + 1), TEXT("Find ") + String(*Guests[Plate], TEXT("name")),
			TEXT("Bring the plate to the guest ") + String(*Guests[Plate], TEXT("hint")) + TEXT("."));
	}
	const FString Plain = PinId.GetPlainNameString();
	if (Plain == TEXT("bottles") && PinId.GetNumber() > 0)
		return Card(TEXT("Sticle și borcane   /   Colectare"), Data.BottleNames[PinId.GetNumber() - 1].Key, TEXT("Find the blue carrier. Press E to collect the empties."));
	if (PinId == TEXT("returns")) return Card(TEXT("Alimentara   /   Ambalaje"), TEXT("Sticle și borcane"), TEXT("Walk past IEȘIRE to Nina’s window at the left end of the shop."));
	if (PinId == TEXT("ration") || PinId == TEXT("fruit"))
		return Card(TEXT("Alimentara   /   Cartierul Est"), PinId == TEXT("fruit") ? TEXT("Portocale") : TEXT("Lapte și pâine"), TEXT("Go to the back of the queue outside."));
	if (PinId == TEXT("basket") && Pocket.HasBasket())
		return Card(TEXT("Alimentara   /   +42 lei"), TEXT("Un drum pentru doi"), TEXT("Take the groceries outside to Tanti Mioara by the stool."));
	if (PinId == TEXT("father")) return Card(TEXT("Familia Bolojănescu   /   Satul Nou"), TEXT("S-o vadă și tata"), TEXT("Drive the red 1300 to Satul Nou for a family portrait."));
	if (PinId == TEXT("car")) return Card(TEXT("Închirieri auto"), TEXT("Mașina e la bordură"), TEXT("Your car is parked at the marker. F to get in."));
	if (const FLifeContact* Contact = LifeContacts::Find(PinId))
	{
		const TCHAR* const Hint = PinId == TEXT("concert") ? TEXT("Join the musicians in front of Sala Palatului.")
			: PinId == TEXT("landing") ? TEXT("Take the entrance just past the fruit stand.")
			: PinId == TEXT("wireless") ? TEXT("In No. 16, on the shelf to the left of the TV.")
			: PinId == TEXT("stove") ? TEXT("Through No. 16, past the sofa and into the kitchen.")
			: PinId == TEXT("neighbour") ? TEXT("At the far end of the hall, across from your flat.")
			: PinId == TEXT("clothes") || PinId == TEXT("electro") || PinId == TEXT("pots")
				? TEXT("Go through the central doors. Try on clothes to your right or shop for radios and homewares to the left.")
			: TEXT("Press E when you reach the marker.");
		return Card(TEXT("București   /   Pe jos"), Contact->Verb, Hint);
	}
	if (const FLifeStop* Stop = Data.Stop(PinId))
	{
		if (PinId == TEXT("afi")) return Card(TEXT("Cotroceni"), TEXT("AFI Park 1"), TEXT("X to clear GPS."));
		if (!Data.Route(PinId)) return Card(TEXT("Vederi din București"), Stop->Name, TEXT("E for a postcard. P to take a photo."));
	}
	if (bMission && !PinAt) return {};
	const FVector Ref = AusterityAxes::ToRef(StoryWorld::Where(this));
	// The flat and the hall in front of it, behind the fruit stall.
	const double Along = 17 - Ref.Z, Depth = 618 - Ref.X;
	if (!PinAt && Along > 1.61 && Along < 23.33 && Depth < 28.16 && Depth > (Along > 19.5 ? 13.5 : 15.41))
	{
		const bool bInside = Ref.Z > -0.54;
		return Card(TEXT("Scara B   /   ") + ClockText(), IsBlackout() ? TEXT("Pană de curent") : bInside ? TEXT("Apartamentul 16") : TEXT("Blocul 32"),
			Book.Packed ? TEXT("Take Anica her meal at the far end of the hall.") : IsBlackout() ? TEXT("Power returns at 20:51. The clock still works.")
				: bInside ? TEXT("Find the stove, radio, rotary phone or television.") : TEXT("Take the first door on the left for home."));
	}
	const FName Id = Data.Route(PinId) ? PinId : PinAt ? FName() : Place;
	if (const FLifeRoute* Route = Data.Route(Id))
	{
		FString Hint = Route->Hint;
		if (Id == TEXT("ignat"))
		{
			if (Book.Ignat) Hint = Book.Portions == 7 ? TEXT("Everyone has eaten. B for the bus home.") : TEXT("Meet the family at the long table.");
			else if (bFed) Hint = bSeated ? TEXT("The pig is spared. B for the bus home.") : TEXT("The pig is fed. Veta kept you a place at the long table.");
			else if (Book.Visits & 128) Hint = TEXT("Choose what happens at the pen. There is no hurry.");
		}
		if (Id == TEXT("works") && Book.Shifts > ClockedIn) Hint = TEXT("Shift paid. B for the bus to the restocked shops.");
		if (Id == TEXT("promenade") && Book.Papers) Hint = TEXT("Try the cake shop, the car hire desk or the metro.");
		if (Id == TEXT("line") && Book.Ration)
			Hint = Pocket.HasBasket() ? TEXT("Take groceries to Mioara by the stool.") : !Book.Fruit ? TEXT("Fresh oranges by the striped awning.") : TEXT("Work a shift for a new delivery.");
		if (!PinAt)
		{
			Out.bHasMarker = true;
			Out.Marker = Route->Goal.At;
		}
		return Card(FString(Quick.IsNone() ? TEXT("București") : TEXT("București ’89")) + TEXT("   /   ") + Route->Label, Route->Title, Hint);
	}
	if (!Story()->IsRunning() && State()->Stars() == 0) return Card(Quick.IsNone() ? TEXT("Orașul liber   /   București") : TEXT("Orașul liber   /   București ’89"), TEXT("Around the capital"), TEXT("B for the bus map. I for your bag."));
	return {};
}
