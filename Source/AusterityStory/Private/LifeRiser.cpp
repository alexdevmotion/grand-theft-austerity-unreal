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
	using EShape = AAusterityStoryProp::EShape;
	if (Riser) Riser->Destroy();
	Riser = nullptr;
	const FStoryAfter& After = FStoryAfter::Get();
	const TSharedPtr<FJsonObject> Wall = Child(*After.Riser, TEXT("wall"));
	if (!Wall) return;
	Riser = GetWorld()->SpawnActor<AAusterityStoryProp>(AusterityAxes::FromRef(Number(*Wall, TEXT("x")), Number(*Wall, TEXT("y")), Number(*Wall, TEXT("z"))), FRotator::ZeroRotator);
	if (!Riser) return;
	const auto At = [](double X, double Y, double Z) { return AusterityAxes::FromRef(X, Y, Z); };
	const auto Size = [](double W, double H, double D) { return AusterityAxes::SizeFromRef(W, H, D); };
	const int32 Repair = Pocket.Book().Repair;
	const bool bThen = IsThen(), bOpen = Repair > 0, bElbow = !bThen || Repair == 3;
	const FLinearColor Frame(0.16f, 0.15f, 0.12f), Ply(0.33f, 0.2f, 0.1f), Iron(0.08f, 0.07f, 0.065f), Rust(0.2f, 0.07f, 0.03f), Brass(0.45f, 0.28f, 0.08f);
	const FLinearColor Cover = bThen ? FLinearColor(0.36f, 0.4f, 0.3f) : FLinearColor(0.3f, 0.33f, 0.36f);
	// Out from the wall, 0.2 m deep.
	for (const double Side : { -0.41, 0.41 }) Riser->Part(EShape::Box, At(Side, 0, 0.1), Size(0.04, 1.5, 0.2), Frame, FRotator::ZeroRotator, true);
	for (const double Side : { -0.76, 0.76 }) Riser->Part(EShape::Box, At(0, Side, 0.1), Size(0.86, 0.04, 0.2), Frame, FRotator::ZeroRotator, true);
	Riser->Part(EShape::Box, At(0, 0, 0.012), Size(0.8, 1.5, 0.02), Ply);
	const FVector Lid = bOpen ? At(0.95, -0.36, 0.17) : At(0, 0, 0.21);
	Riser->Part(EShape::Box, Lid, Size(0.86, 1.52, 0.018), Cover, bOpen ? FRotator(-11, 0, 0) : FRotator::ZeroRotator, true);
	if (!bOpen)
	{
		// Text faces the hall, which is +z in the original.
		Riser->Sign(String(*After.Riser, bThen ? TEXT("coverThen") : TEXT("cover")), At(0, 0.42, 0.224), 180, bThen ? 5.5f : 4.6f, bThen ? FColor(40, 34, 26) : FColor(150, 24, 20));
		for (const double X : { -0.36, 0.36 })
			for (const double Y : { -0.68, 0.68 }) Riser->Part(EShape::Sphere, At(X, Y, 0.222), FVector(2.6, 2.6, 2.6), Brass);
		return;
	}
	Riser->Part(EShape::Cylinder, At(-0.26, 0, 0.09), FVector(8, 8, 150), Iron);
	if (bElbow)
	{
		// The feed was cut in the middle. The elbow goes round the gap, with a rubber sleeve and too many clamps.
		for (const double Side : { -1.0, 1.0 })
		{
			Riser->Part(EShape::Cylinder, At(0.24, Side * 0.53, 0.09), FVector(8, 8, 44), Rust);
			Riser->Part(EShape::Cylinder, At(0.12, Side * 0.33, 0.1), FVector(6, 6, 26), Brass, FRotator(0, 0, 90));
			Riser->Part(EShape::Sphere, At(0.24, Side * 0.33, 0.1), FVector(11, 11, 11), Brass);
			Riser->Part(EShape::Sphere, At(0, Side * 0.33, 0.1), FVector(8, 8, 8), Brass);
			Riser->Part(EShape::Cylinder, At(0, Side * 0.17, 0.1), FVector(8.6, 8.6, 3), Iron);
		}
		Riser->Part(EShape::Cylinder, At(0, 0, 0.1), FVector(7, 7, 62), FLinearColor(0.02f, 0.02f, 0.02f));
	}
	else
		for (const double Side : { -1.0, 1.0 })
		{
			Riser->Part(EShape::Cylinder, At(0.24, Side * 0.5, 0.09), FVector(8, 8, 50), Rust);
			Riser->Part(EShape::Cylinder, At(0.24, Side * 0.25, 0.09), FVector(9.5, 9.5, 3), Iron);
		}
	if (bElbow)
	{
		const FString By = RiserHand();
		Riser->Sign(FString::Printf(TEXT("13 dec. 1989\n%s"), By == TEXT("ilie") ? TEXT("I., ap. 16") : By == TEXT("block") ? TEXT("Scara B") : TEXT("A., ap. 17")), At(-0.1, 0.56, 0.026), 180, 4.4f, FColor(52, 50, 50));
		// A postcard with a white edge: sea, sand and a ship that is not going anywhere.
		if (!bThen)
		{
			Riser->Part(EShape::Box, At(-0.1, -0.5, 0.05), Size(0.15, 0.105, 0.003), FLinearColor(0.8f, 0.76f, 0.66f), FRotator(0, 0, 7));
			Riser->Part(EShape::Box, At(-0.1, -0.488, 0.053), Size(0.136, 0.055, 0.002), FLinearColor(0.1f, 0.3f, 0.45f), FRotator(0, 0, 7));
			Riser->Part(EShape::Box, At(-0.103, -0.528, 0.053), Size(0.136, 0.026, 0.002), FLinearColor(0.6f, 0.45f, 0.24f), FRotator(0, 0, 7));
		}
	}
	Riser->Glow(At(0, 0.3, 0.75), FLinearColor(1, 0.8f, 0.55f), 1.1f, 190);
}
