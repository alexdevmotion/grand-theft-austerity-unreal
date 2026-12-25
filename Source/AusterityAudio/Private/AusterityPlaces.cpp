#include "AusterityPlaces.h"

#include "AusterityAxes.h"
#include "AusterityData.h"
#include "AusterityEvents.h"
#include "AusterityLog.h"
#include "AusterityRig.h"
#include "AusteritySpeech.h"
#include "Engine/World.h"

void FAusterityPlaces::Load()
{
	const TSharedPtr<FJsonObject> File = AusterityData::Load(TEXT("audio/places.json"));
	if (!File) return;
	auto Read = [](const TSharedPtr<FJsonObject>& Row) {
		return AusterityAxes::FromRef(Row->GetNumberField(TEXT("x")), Row->GetNumberField(TEXT("y")), Row->GetNumberField(TEXT("z")));
	};
	for (const TSharedPtr<FJsonValue>& Each : File->GetArrayField(TEXT("beds")))
	{
		const TSharedPtr<FJsonObject>& Row = Each->AsObject();
		Add(FName(Row->GetStringField(TEXT("bed"))), Read(Row));
	}
	for (const TSharedPtr<FJsonValue>& Each : File->GetArrayField(TEXT("talk")))
	{
		const TSharedPtr<FJsonObject>& Row = Each->AsObject();
		FTalk& Talk = Talks.AddDefaulted_GetRef();
		Talk.Who = Row->GetStringField(TEXT("who"));
		Talk.At = Read(Row) + FVector(0, 0, 150);
		for (const TSharedPtr<FJsonValue>& Line : Row->GetArrayField(TEXT("lines"))) Talk.Lines.Add(FName(Line->AsString()));
		Talk.Next = Talk.Lines.Num() ? FMath::RandHelper(Talk.Lines.Num()) : 0;
	}
}

void FAusterityPlaces::Add(FName Name, const FVector& At, AActor* Actor)
{
	const FAusterityBed* Bed = Rig.Triggers.Beds.Find(Name);
	if (!Bed)
	{
		UE_LOG(LogAusterity, Warning, TEXT("Audio: no bed called %s"), *Name.ToString());
		return;
	}
	FPlace& Place = Beds.AddDefaulted_GetRef();
	Place.Bed = Bed;
	Place.Name = Name;
	Place.At = At;
	Place.Actor = Actor;
	Place.bActor = Actor != nullptr;
	for (const FAusterityShot& Shot : Bed->Shots) Place.Next.Add(Rig.Now() + FMath::FRandRange(0.2f, Shot.Most));
}

void FAusterityPlaces::Watch(AActor* Actor)
{
	static const TSet<FString> Movers = { TEXT("tram"), TEXT("bus"), TEXT("metro"), TEXT("helicopter"), TEXT("cablecar") };
	for (FName Tag : Actor->Tags)
	{
		FString Name = Tag.ToString();
		if (!Name.RemoveFromStart(TEXT("Audio:")) || Movers.Contains(Name)) continue;
		if (Beds.ContainsByPredicate([&](const FPlace& P) { return P.Actor == Actor && P.Name == FName(Name); })) continue;
		Add(FName(Name), Actor->GetActorLocation(), Actor);
	}
}

void FAusterityPlaces::Close()
{
	Beds.Reset();
	Talks.Reset();
	ClimbFloor = -1;
}

int32 FAusterityPlaces::Humming() const
{
	int32 Count = 0;
	for (const FPlace& Place : Beds) Count += Place.Voice != 0;
	return Count;
}

void FAusterityPlaces::Tick(float Dt)
{
	Music = bDance ? 1 : 0;
	const float Hour = Rig.State ? Rig.State->Clock : 12;
	for (int32 I = Beds.Num() - 1; I >= 0; I--)
	{
		FPlace& Place = Beds[I];
		const FAusterityBed& Bed = *Place.Bed;
		if (Place.bActor)
		{
			const AActor* Actor = Place.Actor.Get();
			if (!Actor || !Actor->ActorHasTag(FName(TEXT("Audio:") + Place.Name.ToString())))
			{
				if (Place.Voice) Rig.Voices.Stop(Place.Voice, 0.3f);
				Beds.RemoveAtSwap(I);
				continue;
			}
			Place.At = Actor->GetActorLocation();
		}
		const double Metres = Rig.Ears.Metres(Place.At);
		static const FName Set(TEXT("television")), Fridge(TEXT("kitchen")), Disco(TEXT("disco"));
		const bool bPower = Place.Name == Set ? bTelevision && !bBlackout : Place.Name == Fridge ? !bBlackout : (Place.Name != Disco || !bDance) && Bed.IsOpen(Hour);
		if (!Bed.Cue.IsNone())
		{
			const bool bNear = bPower && Metres < Bed.Radius * (Place.Voice ? 1.08 : 1);
			if (bNear && !Rig.Voices.IsPlaying(Place.Voice))
			{
				const FAusterityCue* Cue = Rig.Book->Find(Bed.Cue);
				FAusterityPlay Play;
				Play.Cue = Bed.Cue;
				Play.Level = Bed.Level;
				Play.Pitch = Bed.Pitch;
				Play.FadeIn = 0.5f;
				Play.From = Cue && Place.Voice == 0 ? FMath::FRand() * FMath::Max(0.f, Cue->Duration - 1) : 0;
				Play.Fall = EAusterityFall::Bed;
				Play.Range = Bed.Radius;
				Play.At = Place.At;
				Play.With = Place.Actor;
				Play.Priority = 50;
				Play.Send = 0.8f;
				Place.Voice = Rig.Voices.Play(Play);
				Place.Verse = -1;
			}
			else if (!bNear && Place.Voice)
			{
				Rig.Voices.Stop(Place.Voice, bDance ? 0.02f : 0.4f);
				Place.Voice = 0;
			}
			const FAusterityCue* Cue = Place.Voice ? Rig.Book->Find(Bed.Cue) : nullptr;
			if (Cue && (Cue->Bus == EAusterityBus::Music || Cue->Bus == EAusterityBus::Radio))
			{
				Music = FMath::Max(Music, FAusterityVoices::Gain(EAusterityFall::Bed, Bed.Radius, Metres));
				if (Cue->Captions.Num() && Metres < Bed.Radius * 0.6 && !Rig.Speech->Busy()) Rig.Sing(Bed.Cue, Rig.Voices.Elapsed(Place.Voice), Place.Verse, TEXT("Radio Vacanța"));
			}
		}
		for (int32 S = 0; S < Bed.Shots.Num(); S++)
		{
			const FAusterityShot& Shot = Bed.Shots[S];
			if (Rig.Now() < Place.Next[S]) continue;
			Place.Next[S] = Rig.Now() + FMath::FRandRange(Shot.Least, Shot.Most);
			if (Metres > Shot.Sound.Range) continue;
			FAusterityPlay Play;
			Play.Cue = Shot.bInOrder ? Shot.Sound.Cues[Place.Turn++ % Shot.Sound.Cues.Num()] : Shot.Sound.Pick();
			Play.Level = Shot.Sound.Level;
			Play.Pitch = Shot.Sound.Vary();
			Play.For = Shot.Sound.Duration;
			Play.Fall = EAusterityFall::Bed;
			Play.Range = Shot.Sound.Range;
			Play.At = Place.At;
			Play.With = Place.Actor;
			Play.Priority = 25;
			Rig.Voices.Play(Play);
		}
	}
	Talk();
	Water(Dt);
	Home();
	Ride(Dt);
	if (bCircus && Rig.Now() > NextRoar + 5) Applause(FMath::RandBool());
}

void FAusterityPlaces::Television(bool bOn)
{
	bTelevision = bOn;
	Item = 0;
	NextItem = Rig.Now() + 0.91;
}

void FAusterityPlaces::Wireless(FName Song)
{
	Rig.Voices.Stop(Gloria, 0.08f);
	Gloria = 0;
	Tuned = Rig.Book->Has(Song) ? Song : NAME_None;
}

FVector FAusterityPlaces::Where(FName Name) const
{
	const FPlace* Found = Beds.FindByPredicate([Name](const FPlace& P) { return P.Name == Name; });
	return Found ? Found->At : Rig.Ears.At;
}

void FAusterityPlaces::Home()
{
	// The set in the sitting room: a small speaker, and the evening programme read out one item at a time.
	if (bTelevision && !bBlackout && Rig.Now() > NextItem)
	{
		static const FName Programme[] = { TEXT("tvJournal"), TEXT("tvReport"), TEXT("tvSavings"), TEXT("tvNight"), TEXT("tvWeather"), TEXT("tvClose") };
		const FVector Set = Where(TEXT("television"));
		if (Item >= UE_ARRAY_COUNT(Programme)) NextItem = DBL_MAX;
		else if (Rig.Speech->Busy()) NextItem = Rig.Now() + 2;
		else
		{
			const FAusterityCue* Cue = Rig.Book->Find(Programme[Item]);
			if (Cue && Rig.Ears.Metres(Set) < 14)
			{
				Rig.Speech->Place(Set);
				Rig.Say(Programme[Item], TEXT("Televizor"), 15);
			}
			NextItem = Rig.Now() + (Cue ? Cue->Duration : 0) + 5;
			Item++;
		}
	}
	// The Gloria on the sideboard.
	const bool bPlaying = !Tuned.IsNone() && !bBlackout;
	if (bPlaying && !Rig.Voices.IsPlaying(Gloria))
	{
		FAusterityPlay Play;
		Play.Cue = Tuned;
		Play.Level = 0.5f;
		Play.FadeIn = 0.2f;
		Play.Fall = EAusterityFall::Speech;
		Play.Range = 30;
		Play.At = Where(TEXT("clock"));
		Play.Cone = 4200;
		Play.Clear = 900;
		Play.Priority = 80;
		Gloria = Rig.Voices.Play(Play);
	}
	else if (!bPlaying && Gloria)
	{
		Rig.Voices.Stop(Gloria, 0.08f);
		Gloria = 0;
	}
	if (Gloria) Music = FMath::Max(Music, FAusterityVoices::Gain(EAusterityFall::Speech, 30, Rig.Ears.Metres(Where(TEXT("clock")))));
}

void FAusterityPlaces::Metro(bool bAboard)
{
	auto Once = [this](const TCHAR* Cue, float Level, float Delay, float Pan = 0) {
		FAusterityPlay Play;
		Play.Cue = Cue;
		Play.Level = Level;
		Play.Delay = Delay;
		Play.Fall = EAusterityFall::None;
		Play.Pan = Pan;
		Play.Priority = 70;
		Play.bOnce = true;
		Rig.Voices.Play(Play);
	};
	auto Hum = [this](const TCHAR* Cue, float Level, float FadeIn) {
		FAusterityPlay Play;
		Play.Cue = Cue;
		Play.Level = Level;
		Play.FadeIn = FadeIn;
		Play.Fall = EAusterityFall::None;
		Play.Priority = 70;
		Aboard.Add(Rig.Voices.Play(Play));
	};
	for (int32 Voice : Aboard) Rig.Voices.Stop(Voice, 0.7f);
	Aboard.Reset();
	RideTime = -1;
	if (bAboard)
	{
		// Two notes of the converter, the doors, and away under the boulevard.
		Rig.Say(FMath::RandBool() ? TEXT("m2Close") : TEXT("m2CloseB"), TEXT("Metrou"), 40);
		Once(TEXT("m2Valve"), 0.5f, 0.7f);
		Once(TEXT("m2Slide"), 0.6f, 0.85f, -0.5f);
		Once(TEXT("m2Seal"), 0.6f, 1.7f, -0.5f);
		Hum(TEXT("m2Drive"), 0.5f, 2.4f);
		Hum(TEXT("m2Rail"), 0.45f, 3);
		RideTime = 0;
		return;
	}
	Once(TEXT("m2Brake"), 0.4f, 0);
	Once(TEXT("m2Slide"), 0.55f, 0.6f, 0.5f);
	// In service order, as the announcements are.
	int32 Stop = -1, Order = 0;
	double Least = 60;
	for (const FPlace& Place : Beds)
	{
		if (Place.Name != TEXT("metro")) continue;
		const double Metres = FVector::Dist2D(Place.At, Rig.Ears.At) / 100;
		if (Metres < Least)
		{
			Least = Metres;
			Stop = Order;
		}
		Order++;
	}
	if (Stop >= 0) Rig.Say(FName(*FString::Printf(TEXT("m2At%d"), Stop)), TEXT("Metrou"), 40);
}

void FAusterityPlaces::Ride(float Dt)
{
	if (RideTime < 0) return;
	const float Before = RideTime;
	RideTime += Dt;
	if (RideTime < 2.2f || FMath::FloorToInt(RideTime / 0.62f) == FMath::FloorToInt(Before / 0.62f)) return;
	for (float Late : { 0.f, 0.13f })
	{
		FAusterityPlay Joint;
		Joint.Cue = TEXT("m2Joint");
		Joint.Level = 0.42f;
		Joint.Delay = Late;
		Joint.Fall = EAusterityFall::None;
		Joint.Priority = 60;
		Rig.Voices.Play(Joint);
	}
}

void FAusterityPlaces::Talk()
{
	int32 Best = -1;
	double Least = 9.5;
	if (!Rig.Ears.bDriving && Rig.Stars() < 2)
		for (int32 I = 0; I < Talks.Num(); I++)
		{
			const double Metres = Rig.Ears.Metres(Talks[I].At);
			if (Metres < Least)
			{
				Least = Metres;
				Best = I;
			}
		}
	if (Best != Near)
	{
		Near = Best;
		NextWord = Rig.Now() + 2.41 + 0.82 * FMath::FRand();
	}
	// Let the player finish with the clerk before the queue starts again.
	if (Rig.Speech->Busy()) NextWord = FMath::Max(NextWord, Rig.Now() + 3.25);
	if (Near < 0 || Rig.Hushed() || Rig.Now() < NextWord || Talks[Near].Lines.IsEmpty()) return;
	NextWord = Rig.Now() + 11 + 6 * FMath::FRand();
	FTalk& Here = Talks[Near];
	Rig.Speech->Place(Here.At);
	Rig.Say(Here.Lines[Here.Next++ % Here.Lines.Num()], *Here.Who, 15);
}

void FAusterityPlaces::Circus(bool bOn)
{
	bCircus = bOn;
	Applause(true);
	NextRoar = Rig.Now() + 6;
}

void FAusterityPlaces::Applause(bool bBell)
{
	const double Now = Rig.Now();
	if (!bBell && Now < NextRoar) return;
	NextRoar = Now + (bBell ? 3.8 : 2.5) + FMath::FRand();
	for (float Side : { -0.6f, 0.7f })
	{
		FAusterityPlay Crowd;
		Crowd.Cue = TEXT("crowd");
		Crowd.Level = bBell ? 0.3f : 0.18f;
		Crowd.Pitch = FMath::FRandRange(0.89f, 1.08f);
		Crowd.Delay = 0.12f + 0.07f * FMath::FRand();
		Crowd.For = bBell ? 3.f : 1.4f;
		Crowd.Fall = EAusterityFall::None;
		Crowd.Pan = Side;
		Rig.Voices.Play(Crowd);
	}
}

void FAusterityPlaces::Climb(const FVector& Bottom, float Seconds)
{
	ClimbFrom = Bottom.IsZero() ? Rig.Ears.At : Bottom;
	ClimbStep = FMath::Max(1.2f, (Seconds > 0 ? Seconds : 9) / TopFloor);
	ClimbTime = 0;
	ClimbFloor = 0;
	if (Column) Rig.Voices.Stop(Column, 0.1f);
	if (Sink) Rig.Voices.Stop(Sink, 0.1f);
	Column = Sink = 0;
	// Nothing may talk over it. The street holds its breath too.
	Rig.Mix->Duck(0.55f, 0.12f, 0.6f, ClimbStep * (TopFloor + 1) + 6);
}

void FAusterityPlaces::Water(float Dt)
{
	if (ClimbFloor < 0) return;
	constexpr double Storey = 280;
	const float Before = ClimbTime;
	ClimbTime += Dt;
	auto Reached = [&](float At) { return ClimbTime >= At && (Before < At || Before == 0); };
	for (int32 Floor = 0; Floor <= TopFloor; Floor++)
	{
		if (!Reached(Floor * ClimbStep)) continue;
		// The riser knocks against its clamps as each storey fills, a little higher every time.
		ClimbFloor = Floor;
		FAusterityPlay Knock;
		Knock.Cue = FName(*FString::Printf(TEXT("rise%d"), Floor));
		Knock.Level = 2.6f;
		Knock.At = ClimbFrom + FVector(0, 0, Storey * Floor + 60);
		Knock.Range = 110;
		Knock.Clear = 3800;
		Knock.Priority = 98;
		Knock.Send = 1.6f;
		Rig.Voices.Play(Knock);
		FAusterityEvent Event;
		Event.Name = TEXT("water.floor");
		Event.Id = FName(*FString::FromInt(Floor));
		Event.Location = Knock.At;
		UAusterityEvents::Send(Rig.World, Event);
	}
	const double Height = FMath::Min(ClimbTime / ClimbStep, float(TopFloor)) * Storey;
	if (!Column)
	{
		FAusterityPlay Flow;
		Flow.Cue = TEXT("riserFlow");
		Flow.Level = 0.5f;
		Flow.FadeIn = 1.2f;
		Flow.At = ClimbFrom + FVector(0, 0, 60);
		Flow.Range = 60;
		Flow.Clear = 1800;
		Flow.Priority = 97;
		Column = Rig.Voices.Play(Flow);
	}
	Rig.Voices.Move(Column, ClimbFrom + FVector(0, 0, Height + 60));
	Rig.Voices.Set(Column, 0.5f + 0.7f * FMath::Min(1.f, ClimbTime / (ClimbStep * TopFloor)), 0.9f + 0.05f * Height / Storey, 0.3f);
	const float Top = TopFloor * ClimbStep;
	if (Reached(Top + 1.4f))
	{
		// Somebody left the tap open in September.
		FAusterityPlay Tap;
		Tap.Cue = TEXT("sinkRun");
		Tap.Level = 0.55f;
		Tap.FadeIn = 0.25f;
		Tap.At = ClimbFrom + FVector(240, 160, Storey * 2 + 90);
		Tap.Range = 45;
		Tap.Clear = 3000;
		Tap.Priority = 96;
		Sink = Rig.Voices.Play(Tap);
	}
	if (ClimbTime > Top + 40)
	{
		Rig.Voices.Stop(Column, 6);
		Rig.Voices.Stop(Sink, 4);
		Column = Sink = 0;
		ClimbFloor = -1;
	}
}

FString FAusterityPlaces::District(const FVector& At)
{
	const FVector R = AusterityAxes::ToRef(At);
	const double X = R.X, Z = R.Z;
	if (FMath::Max(FMath::Abs(X), FMath::Abs(Z)) > 412) return FString();
	if (X < -180 && Z > 90) return TEXT("Cotroceni");
	if (Z < -225) return X < 0 ? TEXT("Gara de Nord") : TEXT("Dorobanți");
	if (Z > 225) return X < 0 ? TEXT("Cotroceni") : TEXT("Tineretului");
	if (X < -150) return TEXT("Piața Victoriei");
	if (X > 150) return TEXT("Obor");
	return FString();
}
