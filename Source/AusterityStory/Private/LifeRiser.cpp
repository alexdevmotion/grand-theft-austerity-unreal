#include "AusterityLife.h"

#include "AusterityAxes.h"
#include "AusterityEvents.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/World.h"
#include "StoryActors.h"
#include "StoryAfter.h"

using StoryJson::Child;
using StoryJson::Number;
using StoryJson::String;

/**
 * One building, fifty years apart. In 1989 the riser of Scara B has been cut for the pool, and whoever has a factory elbow
 * and a spanner can send the water round the back. In 2039 the same cover hides the same elbow, with a name in pencil.
 * Without that repair in the player's own outing it was Anica who did it. Neither ending asks for it.
 */

namespace
{
	/** The order that keeps a sleeve dry: shut the feed, fit the elbow, open the return. */
	constexpr int32 ShutFeed = 0, FitElbow = 1, OpenReturn = 2;
}

FString UAusterityLife::RiserHand() const
{
	const FString By = FStoryAfter::Signature(this);
	return By.IsEmpty() ? FString(TEXT("anica")) : By;
}

FAusterityLine UAusterityLife::AskAboutRiser() const { return FStoryAfter::Get().Note(TEXT("asked"), RiserHand()); }

void UAusterityLife::OpenRiser()
{
	RiserStep = 0;
	if (!Pocket.Book().Repair && !IsThen())
	{
		Pocket.Post(FString(), 0, {}, [](FLifeBook& Next) { Next.Repair = 1; });
		Cue(TEXT("seal"));
	}
	DressRiser();
	Show(TEXT("panel1989"));
}

FLifeForm UAusterityLife::WriteRiser()
{
	const FStoryAfter& After = FStoryAfter::Get();
	const FLifeBook& Book = Pocket.Book();
	FLifeForm Out;
	Out.Issuer = IsThen() ? TEXT("Blocul 32 · Scara B   /   Coloana") : TEXT("Blocul 32 · Scara B   /   Coloana, 2039");
	const auto Tell = [&](const FAusterityLine& Line) {
		Out.Text = Line.Text;
		Out.English = Line.English;
	};
	const auto Read = [&] {
		const FAusterityLine Pencil = After.Note(TEXT("notes"), RiserHand());
		Tell(Pencil);
		Out.Speaker = TEXT("Cu creionul, pe placaj");
	};

	if (!IsThen())
	{
		Out.Title = TEXT("În spatele tablei");
		Out.EnglishTitle = TEXT("Behind the cover");
		Read();
		const FAusterityLine Card = After.Note(TEXT("card"), FString());
		Out.Text += TEXT("\n\n") + Card.Text;
		Out.English += TEXT("\n\n") + Card.English;
		Out.Print = StoryJson::Make({ { TEXT("note"), After.Note(TEXT("notes"), RiserHand()).Text }, { TEXT("card"), Card.Text }, { TEXT("by"), RiserHand() }, { TEXT("held"), Book.Repair == 3 } });
		if (Book.Repair < 3)
			Out.Row(TEXT("Un sfert de tură"), TEXT("Tighten the old elbow"), [this] {
				if (!Pocket.Post(FString(), 0, {}, [](FLifeBook& Next) { Next.Repair = 3; })) return;
				Close();
				Cue(TEXT("pipeRight"));
				Warm(30);
				DressRiser();
				Send(TEXT("story.riser"), FName(*RiserHand()), 3);
				FAusterityLine Held = FStoryAfter::Get().Note(TEXT("held"), FString());
				Held.Speaker = TEXT("Ilie");
				State()->Say(Held);
			});
		Out.Add(Guide(TEXT("neighbour"), TEXT("Întreab-o pe Anica"), TEXT("She has lived at No. 17 all along"), TEXT("Ap. 17")));
		Out.Add(Leave(TEXT("Pune vederea la loc"), TEXT("Leave the postcard where it was")));
		return Out;
	}

	Out.Title = TEXT("Coloana Scării B");
	Out.EnglishTitle = TEXT("The Scara B riser");
	Out.Speaker = TEXT("Tanti Anica");
	if (Book.Repair == 0)
	{
		Tell(After.Note(TEXT("then"), TEXT("cut")));
		Out.Row(TEXT("Vedem noi"), TEXT("Find out what it needs"), [this] {
			Pocket.Post(FString(), 0, {}, [](FLifeBook& Next) { Next.Repair = 1; });
			Cue(TEXT("key"));
			Show(TEXT("panel1989"));
		});
		Out.Add(Leave(TEXT("Pune masca la loc"), TEXT("Put the cover back")));
	}
	else if (Book.Repair == 1)
	{
		const bool bElbow = Book.Shifts > 0, bSpanner = Pocket.HasSpanner();
		Tell(After.Note(TEXT("then"), TEXT("needs")));
		Out.Add(Guide(TEXT("inspection"), TEXT("Cotul de la uzină"), bElbow ? TEXT("In your coat since the last shift") : TEXT("Work one shift and keep one elbow"), bElbow ? TEXT("✓") : TEXT("GPS")));
		Out.Add(Guide(TEXT("parts"), TEXT("Cheia franceză"), bSpanner ? TEXT("In your bag") : TEXT("Tehnometal sells one. A perfect shift earns one"), bSpanner ? TEXT("✓") : TEXT("GPS")));
		Out.Row(TEXT("Apucă-te de treabă"), TEXT("Start the repair"), [this, bElbow, bSpanner] {
			if (!bElbow) return Error(TEXT("You need an elbow from the factory. One paid shift will do."));
			if (!bSpanner) return Error(TEXT("You need a spanner. Try Tehnometal, or work a shift without a mistake."));
			Pocket.Post(FString(), 0, {}, [](FLifeBook& Next) { Next.Repair = 2; });
			RiserStep = 0;
			Cue(TEXT("key"));
			Show(TEXT("panel1989"));
		});
		Out.Add(Leave(TEXT("Mai târziu"), TEXT("Come back later")));
	}
	else if (Book.Repair == 2 && RiserStep < 3)
	{
		Tell(After.Note(TEXT("then"), TEXT("order")));
		// Never listed in the order that works.
		const TCHAR* const Done = TEXT("✓");
		Out.Row(TEXT("Dă drumul pe retur"), TEXT("Open the return"), RiserStep > OpenReturn ? Done : TEXT(""), [this] { WorkRiser(OpenReturn); });
		Out.Row(TEXT("Închide turul"), TEXT("Shut the feed"), RiserStep > ShutFeed ? Done : TEXT(""), [this] { WorkRiser(ShutFeed); });
		Out.Row(TEXT("Pune cotul"), TEXT("Fit the elbow"), RiserStep > FitElbow ? Done : TEXT(""), [this] { WorkRiser(FitElbow); });
	}
	else if (Book.Repair == 2)
	{
		Tell(After.Note(TEXT("then"), TEXT("sign")));
		Out.Row(TEXT("Ilie, ap. 16"), TEXT("Sign it yourself"), [this] { SignRiser(TEXT("ilie")); });
		Out.Row(TEXT("Anica, ap. 17"), TEXT("It was her idea"), [this] { SignRiser(TEXT("anica")); });
		Out.Row(TEXT("Scara B"), TEXT("Nobody did it"), [this] { SignRiser(TEXT("block")); });
	}
	else
	{
		Read();
		Out.Add(Leave(TEXT("Pune masca la loc"), TEXT("Put the cover back")));
	}
	return Out;
}

void UAusterityLife::WorkRiser(int32 Step)
{
	if (Step < RiserStep) return;
	if (Step != RiserStep)
	{
		RiserStep = 0;
		Show(TEXT("panel1989"));
		return Error(FStoryAfter::Get().Note(TEXT("then"), TEXT("wet")).Text);
	}
	RiserStep++;
	Cue(Step == ShutFeed ? TEXT("pipeLeft") : Step == FitElbow ? TEXT("key") : TEXT("pipeRight"));
	Show(TEXT("panel1989"));
}

void UAusterityLife::SignRiser(const FString& By)
{
	if (!Pocket.Post(TEXT("Scara B · reparație"), 0, {}, [](FLifeBook& Next) { Next.Repair = 3; })) return;
	// The profile outlives both saves, so the campaign finds the name that was written here.
	FStoryAfter::Sign(this, By);
	Close();
	Cue(TEXT("pipeReply"));
	Warm(60);
	DressRiser();
	Send(TEXT("story.riser"), FName(*By), 3);
	FAusterityLine Thanks = FStoryAfter::Get().Note(TEXT("then"), TEXT("thanks"));
	Thanks.Speaker = TEXT("Tanti Anica");
	State()->Say(Thanks);
	if (IsThen()) SaveOuting();
}

/** A boxed-in riser on the wall across from No. 16. The cover leans beside it once it is off. */
void UAusterityLife::DressRiser()
{
	if (Riser) Riser->Destroy();
	Riser = nullptr;
	const FStoryAfter& After = FStoryAfter::Get();
	const TSharedPtr<FJsonObject> Wall = Child(*After.Riser, TEXT("wall"));
	if (!Wall) return;
	Riser = GetWorld()->SpawnActor<AAusterityStoryProp>(AusterityAxes::FromRef(Number(*Wall, TEXT("x")), Number(*Wall, TEXT("y")), Number(*Wall, TEXT("z"))), FRotator::ZeroRotator);
	if (!Riser) return;
	const auto At = [](double X, double Y, double Z) { return AusterityAxes::FromRef(X, Y, Z); };
	const int32 Repair = Pocket.Book().Repair;
	const bool bThen = IsThen(), bOpen = Repair > 0, bElbow = !bThen || Repair == 3;
	Riser->Model(TEXT("RiserFrame"), FVector::ZeroVector, FRotator::ZeroRotator, true);
	// The cover hangs on its left edge and swings out into the hall, which is +z in the original.
	Riser->Model(bThen ? TEXT("RiserCoverThen") : TEXT("RiserCover"), At(-0.43, 0, 0.212), FRotator(0, bOpen ? 112 : 0, 0), !bOpen);
	if (!bOpen) return;
	Riser->Model(bElbow ? TEXT("RiserMended") : TEXT("RiserCut"));
	if (bElbow)
	{
		const FString By = RiserHand();
		Riser->Model(By == TEXT("ilie") ? TEXT("RiserNote_ilie") : By == TEXT("block") ? TEXT("RiserNote_block") : TEXT("RiserNote_anica"), At(-0.02, 0.57, 0.0235));
		if (!bThen) Riser->Model(TEXT("Postcard"), At(-0.13, -0.52, 0.06), FRotator(0, 0, 7));
	}
	Riser->Glow(At(0, 0.3, 0.75), FLinearColor(1, 0.8f, 0.55f), 1.1f, 190);
}
