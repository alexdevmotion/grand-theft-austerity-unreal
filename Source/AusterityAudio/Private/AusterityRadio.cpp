#include "AusterityRadio.h"

#include "AusterityEvents.h"
#include "AusterityRig.h"
#include "AusteritySpeech.h"
#include "Engine/World.h"

namespace
{
	const TCHAR* Stations[] = { TEXT("Radio Plan"), TEXT("Ce Ne Enervează"), TEXT("Nocturna 94.7"), TEXT("Radio oprit"), TEXT("Radio 89,9") };

	const TMap<FName, FName>& Reactions()
	{
		static const TMap<FName, FName> Map = {
			{ TEXT("escaped"), TEXT("cneRoad") }, { TEXT("spotted"), TEXT("cneApology") }, { TEXT("partMiss"), TEXT("cneDisaster") },
			{ TEXT("fail"), TEXT("cneRefusal") }, { TEXT("win"), TEXT("cneSuccess") }, { TEXT("waterOn"), TEXT("cneSuccess") },
			{ TEXT("delivered"), TEXT("cneBlessing") }, { TEXT("stamp"), TEXT("cneExact") }, { TEXT("till"), TEXT("cneMoney") },
			{ TEXT("horn"), TEXT("cneOrder") }
		};
		return Map;
	}

	/** The evening act has its own music on foot. */
	bool AfterHours(FName Stage)
	{
		return Stage == TEXT("tower") || Stage == TEXT("hold") || Stage == TEXT("gate") || Stage == TEXT("lift") || Stage == TEXT("desk");
	}
	/** On the air or at the dispatcher's desk the player hears the story and nothing else. */
	bool OnAir(FName Stage) { return Stage == TEXT("hold") || Stage == TEXT("lift") || Stage == TEXT("desk"); }
}

double FAusterityRadio::Now() const { return Rig.Now(); }
FString FAusterityRadio::Label() const { return Stations[static_cast<int32>(Channel)]; }

void FAusterityRadio::Start()
{
	Defer();
	RecorderAt = Now() + 2;
	Extracts.Reset();
	for (const auto& [Id, Cue] : Rig.Book->All())
		if (Cue.Bank == TEXT("recorder")) Extracts.Add(Id);
}

void FAusterityRadio::Announce()
{
	FAusterityEvent Event;
	Event.Name = TEXT("radio.station");
	Event.Id = Channel == EAusterityStation::Plan ? TEXT("plan") : Channel == EAusterityStation::Recorder ? TEXT("recorder")
		: Channel == EAusterityStation::Nocturna ? TEXT("nocturna") : Channel == EAusterityStation::Off ? TEXT("off") : TEXT("pirate");
	Event.Text = Label();
	if (Channel == EAusterityStation::Plan && Rig.Triggers.Songs.IsValidIndex(Song)) Event.Text += TEXT(" · ") + Rig.Triggers.Songs[Song].Title;
	Event.Value = Song;
	UAusterityEvents::Send(Rig.World, Event);
}

void FAusterityRadio::Turn(FName What)
{
	const bool bDriving = Scene.bDriving;
	if (What == TEXT("pirate"))
	{
		if (!bUnlocked && Channel != EAusterityStation::Pirate) Previous = Channel;
		bUnlocked = true;
		Channel = EAusterityStation::Pirate;
		Programme = 0;
		PirateAt = Now() + 0.94;
	}
	else if (What == TEXT("off")) { Channel = EAusterityStation::Off; bPortable = false; }
	else if (What == TEXT("portable") || What == TEXT("pocket"))
	{
		// The pocket set only knows the state programme.
		bPortable = What == TEXT("portable");
	}
	else if (What == TEXT("tuner"))
	{
		// The last tape opens 89,9, on foot too.
		if (!bUnlocked) return;
		if (Channel == EAusterityStation::Pirate) Channel = Previous;
		else { Previous = Channel; Channel = EAusterityStation::Pirate; PirateAt = Now() + 0.63; }
	}
	else if (What == TEXT("skip"))
	{
		Channel = EAusterityStation::Plan;
		if (SongVoice) Rig.Voices.Stop(SongVoice, 0.06f);
		SongVoice = 0;
		SongHead = 0;
		bIntroduced = false;
		Verse = -1;
		if (Rig.Triggers.Songs.Num()) Song = (Song + 1) % Rig.Triggers.Songs.Num();
	}
	else
	{
		if (!bDriving && !bPortable && !bUnlocked) return;
		if (Channel != EAusterityStation::Pirate) Previous = Channel;
		Channel = static_cast<EAusterityStation>((static_cast<int32>(Channel) + 1) % (bUnlocked ? 5 : 4));
		if (Channel == EAusterityStation::Pirate) PirateAt = Now() + 0.63;
	}
	if (Channel == EAusterityStation::Recorder && bDriving)
	{
		Pending = NAME_None;
		TunedAt = Now() + 0.2;
	}
	else TunedAt = -1;
	// Whatever was on the air went with the old station.
	const EAusterityVoice Kind = Rig.Speech->Kind();
	if (Rig.Speech->Playing() && Rig.Speech->Priority() < 60 && (Kind == EAusterityVoice::Pirate || Kind == EAusterityVoice::Recorder || Kind == EAusterityVoice::RadioPlan || Kind == EAusterityVoice::Address))
		Rig.Speech->Silence();
	// Whoever sells the pocket set also turns its knob.
	if (What != TEXT("portable") && What != TEXT("pocket")) Rig.Fire(TEXT("cue"), TEXT("tune"), 1, FVector::ZeroVector, nullptr, false);
	Announce();
}

void FAusterityRadio::Job(FName Kind)
{
	Report = Kind;
	ReportAt = Now() + 0.72;
	Defer();
}

void FAusterityRadio::React(FName What)
{
	if (What == TEXT("enter"))
	{
		RecorderBoarded = Now();
		RecorderCondition = -1;
	}
	else if (Reactions().Contains(What))
	{
		Pending = What;
		PendingAt = Now();
	}
}

void FAusterityRadio::Roadblock(FName Side)
{
	Open = Side;
	OpenBy = Now() + 6;
}

void FAusterityRadio::StageChanged(FName Stage)
{
	if (Stage != TEXT("evade")) bWarned = false;
	HornAt = DamageAt = -100;
	if (Stage == TEXT("brief"))
	{
		// Mama has the floor. The good news about hot water follows her on the loudspeakers.
		Recent.Add(TEXT("water"), Now() + 155);
		Defer();
		Eligible = Now() + 9;
	}
	else if (Stage == TEXT("gate")) Rig.Say(TEXT("pa5"), TEXT("Canal 0"), 60);
	else if (Rig.Speech->Playing() && Rig.Speech->Priority() < 60 && Rig.Speech->Kind() != EAusterityVoice::Recorder) Rig.Speech->Silence();
}

void FAusterityRadio::Defer()
{
	Eligible = Now() + 14;
	Scheduled = Now() + 29 + FMath::FRand() * 12;
	HornAt = DamageAt = -100;
}

FName FAusterityRadio::Pirate()
{
	if (!Report.IsNone())
	{
		if (Now() < ReportAt) return NAME_None;
		const FName Job = Report;
		Report = NAME_None;
		if (Now() < ReportAt + 12)
		{
			PirateAt = FMath::Max(PirateAt, Now() + 14);
			return Job;
		}
	}
	if (Channel != EAusterityStation::Pirate || Now() < PirateAt || Rig.Triggers.Pirate.IsEmpty()) return NAME_None;
	// Twelve bars at 120 BPM.
	PirateAt = Now() + 24;
	return Rig.Triggers.Pirate[Programme++ % Rig.Triggers.Pirate.Num()];
}

FName FAusterityRadio::Address()
{
	const double T = Now();
	const int32 Stars = Rig.Stars();
	const int32 Style = Scene.bDriving ? Scene.Style : -1;
	if (Style != LastStyle) Boarded = T;
	else if (Scene.bDriving && LastCondition - Scene.Condition > 8) DamageAt = T;
	LastCondition = Scene.Condition;
	LastStyle = Style;
	if (T < Eligible) return NAME_None;
	auto Ready = [this, T](FName Id) { return T >= Recent.FindRef(Id); };
	const FName Car = Style == 16 ? TEXT("sport") : Style == 17 ? TEXT("russian") : Style == 18 ? TEXT("french") : Style == 19 ? TEXT("delegation")
		: Style == 20 ? TEXT("indicator") : Style == 21 ? TEXT("tractor") : TEXT("");
	FName Id;
	if (Stars < 3)
	{
		if (Scene.bDriving && T - DamageAt > 1.4 && T - DamageAt < 5 && Ready(TEXT("collision"))) Id = TEXT("collision");
		else if (Scene.bDriving && T - HornAt > 0.95 && T - HornAt < 4 && Ready(TEXT("petition"))) Id = TEXT("petition");
		else if (!Car.IsNone() && Ready(Car) && (Scheduled <= T || T - Boarded > 4)) Id = Car;
		else if (Scene.bDriving && Scene.Speed > 22 && Ready(TEXT("speeding"))) Id = TEXT("speeding");
	}
	if (Id.IsNone() && T < Scheduled) return NAME_None;
	Eligible = T + 18 + FMath::FRand() * 6;
	Scheduled = T + 36 + FMath::FRand() * 14;
	if (Scene.bDriving && Stars >= 3) return TEXT("pa4");
	if (Id.IsNone())
	{
		const FName Local = Scene.District == TEXT("Cotroceni") ? TEXT("water") : Scene.District == TEXT("Gara de Nord") ? TEXT("train")
			: Scene.District == TEXT("Obor") ? TEXT("market") : Scene.District == TEXT("Piața Victoriei") ? TEXT("protest") : TEXT("");
		if (Style == 13 && Ready(TEXT("municipal"))) Id = TEXT("municipal");
		else if (Style == 11 && Ready(TEXT("lost"))) Id = TEXT("lost");
		else if (!Scene.bDriving && Scene.Speed > 5.2f && Ready(TEXT("runner"))) Id = TEXT("runner");
		else if (Scene.bDriving && FMath::Abs(Scene.Speed) < 1.2f && Ready(TEXT("parking"))) Id = TEXT("parking");
		else if (!Local.IsNone() && Ready(Local)) Id = Local;
	}
	if (Id.IsNone())
	{
		static const FName Plain[] = { TEXT("queue"), TEXT("pa1"), TEXT("pa2"), TEXT("pa3"), TEXT("pa0") };
		return Plain[Rotation++ % 5];
	}
	Recent.Add(Id, T + 155);
	return Id;
}

bool FAusterityRadio::Fresh(FName Id, bool bTuned) const
{
	return Now() >= Recent.FindRef(Id) && (!bTuned || !Played.Contains(Id)) && Rig.Book->Has(Id);
}

FName FAusterityRadio::Comment()
{
	const double T = Now();
	const bool bTuned = Scene.bDriving && Channel == EAusterityStation::Recorder;
	if (!bTuned) TunedAt = -1;
	const float Condition = Scene.bDriving ? Scene.Condition : 100;
	const bool bCrash = RecorderCondition >= 0 && RecorderCondition - Condition >= 12;
	RecorderCondition = Scene.bDriving ? Condition : -1;
	if (T < (TunedAt >= 0 ? TunedAt : RecorderAt)) return NAME_None;
	if (Scene.bDriving && !bTuned && Channel != EAusterityStation::Plan) return NAME_None;
	if (Played.Num() >= Extracts.Num()) Played.Reset();
	const int32 Stars = Rig.Stars();
	const bool bSearching = Rig.Searching();
	const double Age = T - PendingAt;
	const bool bTimely = !Pending.IsNone() && Age >= (Pending == TEXT("escaped") ? 0.55 : 0.3) && Age < (Pending == TEXT("partMiss") ? 3 : 4);
	if (Age >= 4) Pending = NAME_None;
	auto Try = [this, bTuned](const TCHAR* Id) { return Fresh(Id, bTuned); };
	const bool bDacia = Scene.Style == 0 || Scene.Style == 1 || Scene.Style == 3 || Scene.Style == 5 || Scene.Style == 6 || Scene.Style == 8 || Scene.Style == 11 || Scene.Style == 13 || Scene.Style == 16 || Scene.Style == 22 || Scene.Style == 23 || Scene.Style == 29 || Scene.Style == 30;

	FName Id;
	if (TunedAt >= 0 && Try(TEXT("cneIdent"))) Id = TEXT("cneIdent");
	else if (bTimely && Pending == TEXT("escaped") && !Stars && Try(TEXT("cneRoad"))) Id = TEXT("cneRoad");
	else if (!Scene.bIndoors)
	{
		if (Stars >= 5 && !bSearching && Try(TEXT("cneArmy"))) Id = TEXT("cneArmy");
		else if (Stars >= 3 && !bSearching && Try(TEXT("cneOrder"))) Id = TEXT("cneOrder");
		else if (Scene.bSea && Try(TEXT("cneBeach"))) Id = TEXT("cneBeach");
		else if (bCrash && Condition < 90 && Condition >= 40 && Try(TEXT("cneWires"))) Id = TEXT("cneWires");
		else if (Condition < 40 && Try(TEXT("cneDisaster"))) Id = TEXT("cneDisaster");
		else if (Scene.bDriving && Scene.Speed > 30 && Try(TEXT("cneWhistle"))) Id = TEXT("cneWhistle");
		else if (Scene.bDriving && bDacia && (Scene.Speed > 3 || (T - RecorderBoarded > 0.8 && T - RecorderBoarded < 10)) && Try(TEXT("cneDacia"))) Id = TEXT("cneDacia");
		else if (Scene.bSnow && Try(TEXT("cneNorth"))) Id = TEXT("cneNorth");
		else if (!Scene.bDriving && Rig.Stage == TEXT("brief") && Try(TEXT("cneMorning"))) Id = TEXT("cneMorning");
	}
	if (Id.IsNone() && bTimely && Pending != TEXT("escaped"))
	{
		const bool bRelevant = Pending == TEXT("spotted") ? Stars && !bSearching : Pending != TEXT("horn") || Scene.bDriving;
		if (bRelevant && Fresh(Reactions()[Pending], bTuned)) Id = Reactions()[Pending];
	}
	if (Id.IsNone() && bTuned)
		for (int32 I = 0; I < Extracts.Num() && Id.IsNone(); I++)
		{
			const FName Next = Extracts[RecorderCursor++ % Extracts.Num()];
			if (Fresh(Next, true)) Id = Next;
		}
	if (Id.IsNone()) return Id;
	TunedAt = -1;
	Pending = NAME_None;
	RecorderAt = T + (bTuned ? Rig.Book->Find(Id)->Duration + 6.5 : 13);
	Recent.Add(Id, T + 190);
	if (bTuned) Played.Add(Id);
	return Id;
}

void FAusterityRadio::Songs(bool bOn)
{
	if (SongVoice && !Rig.Voices.IsPlaying(SongVoice))
	{
		SongVoice = 0;
		SongHead = 0;
		bIntroduced = false;
		Verse = -1;
		Song = (Song + 1) % Rig.Triggers.Songs.Num();
		if (bOn) Announce();
	}
	const bool bDash = Scene.bDriving;
	if (!bOn)
	{
		if (SongVoice)
		{
			SongHead = Rig.Voices.Elapsed(SongVoice);
			Rig.Voices.Stop(SongVoice, 0.05f);
			SongVoice = 0;
		}
		return;
	}
	// The dashboard has the whole band. The pocket set is a paper cone.
	const float Level = bDash ? 0.49f : 0.44f;
	if (!SongVoice)
	{
		if (!Rig.Triggers.Songs.IsValidIndex(Song)) return;
		FAusterityPlay Play;
		Play.Cue = Rig.Triggers.Songs[Song].Music;
		Play.Level = Level;
		Play.From = SongHead;
		Play.FadeIn = 0.06f;
		Play.Fall = EAusterityFall::None;
		Play.Pan = bDash ? 0 : -0.16f;
		Play.Cone = bDash ? 20000 : 3120;
		Play.Send = 0;
		Play.Priority = 95;
		SongVoice = Rig.Voices.Play(Play);
		return;
	}
	Rig.Voices.Set(SongVoice, Level, 1, 0.09f);
	Rig.Voices.Cone(SongVoice, bDash ? 20000 : 3120);
	const float Head = Rig.Voices.Elapsed(SongVoice);
	const FAusteritySong& On = Rig.Triggers.Songs[Song];
	if (!bIntroduced && !Rig.Speech->Busy())
	{
		// Leave room for the choir to come in after its four-bar overture.
		if (Head <= (On.Music == TEXT("anthem") ? 1.5f : 3.6f) && !On.Link.IsNone())
		{
			Defer();
			Rig.Say(On.Link, TEXT("Radio Plan"), 20);
		}
		bIntroduced = true;
	}
	// Sung words are part of the recording, so their subtitles follow its playhead.
	if (!Rig.Speech->Busy() && Rig.Sing(On.Music, Head, Verse, TEXT("Radio Plan"))) Defer();
}

void FAusterityRadio::Music(FName Next, float Level)
{
	if (ScoreVoice && Next == Track)
	{
		if (Level != ScoreLevel) Rig.Voices.Set(ScoreVoice, Level, 1, 0.25f);
		ScoreLevel = Level;
		return;
	}
	const bool bUrgent = Next == TEXT("pursuit");
	if (ScoreVoice) Rig.Voices.Stop(ScoreVoice, bUrgent ? 0.35f : 1.1f);
	ScoreVoice = 0;
	Track = Next;
	ScoreLevel = Level;
	if (Next.IsNone()) return;
	const FAusterityCue* Cue = Rig.Book->Find(Next);
	if (!Cue) return;
	FAusterityPlay Play;
	Play.Cue = Next;
	Play.Level = Level;
	Play.FadeIn = bUrgent ? 0.3f : 1.2f;
	Play.Fall = EAusterityFall::None;
	Play.Send = 0;
	Play.Priority = 95;
	// Each theme goes on somewhere while nobody listens, except the chase, which starts at the top.
	if (bUrgent) Zero.Add(Next, Now());
	Play.From = FMath::Fmod(Now() - Zero.FindOrAdd(Next, Now()), FMath::Max(1.f, Cue->Duration));
	ScoreVoice = Rig.Voices.Play(Play);
}

void FAusterityRadio::Tick(float Dt)
{
	if (Rig.Triggers.Songs.IsEmpty()) return;
	const FName Stage = Rig.Stage;
	const int32 Heat = Rig.Heat();
	const bool bDriving = Scene.bDriving;
	const bool bListening = Channel == EAusterityStation::Pirate && bUnlocked;
	const bool bPlan = !bPrivate && !OnAir(Stage) && Heat < 4 && !bListening && (bDriving ? Channel == EAusterityStation::Plan : bPortable);
	Songs(bPlan);

	// Radio, or else a score.
	FName Next;
	float Level = 0;
	if (bPrivate || SongVoice) {}
	else if (!bDriving && !bListening)
	{
		// The pavement theme steps back for a carousel or a kiosk's own radio.
		if (Heat >= 3) { Next = TEXT("pursuit"); Level = 0.39f; }
		else if (AfterHours(Stage)) { Next = TEXT("nocturne"); Level = 0.41f; }
		else if (!Scene.bMountain && !Scene.bSea) { Next = TEXT("streets"); Level = 0.19f * FMath::Max(0.f, 1 - 4.5f * Neighbour) * (Rig.Ears.bIndoors ? 0.5f : 1); }
	}
	else if (bListening) { Next = TEXT("pirate"); Level = 0.4f; }
	else if (Heat >= 4 && Channel != EAusterityStation::Off) { Next = TEXT("pursuit"); Level = 0.39f; }
	else if (Channel == EAusterityStation::Recorder) { Next = TEXT("bulevard"); Level = 0.41f; }
	else if (Channel == EAusterityStation::Nocturna) { Next = TEXT("nocturne"); Level = 0.41f; }
	if (OnAir(Stage) && !bDriving && Heat < 3) Level *= 0.4f;
	if (bPanel) Level *= 0.3f;
	if (Rig.Hushed() && !bDriving && !bListening) Level = 0;
	Music(Next, Level);

	// Then the voices, one at a time and never over somebody with something to say.
	const double T = Now();
	const FName Side = Open;
	if (!Open.IsNone())
	{
		const bool bPerson = Rig.Speech->Playing() && Rig.Speech->Kind() == EAusterityVoice::Person;
		if (!bPerson || T > OpenBy - 2)
		{
			Open = NAME_None;
			Defer();
			if (T < OpenBy) Rig.Say(Side, TEXT("Miliția"), 90);
		}
		return;
	}
	if (Rig.Speech->Busy())
	{
		Free = T + (Rig.Speech->Kind() == EAusterityVoice::Person ? 1.5 : 0.72);
		if (Rig.Speech->Kind() == EAusterityVoice::RadioPlan && !SongVoice && Rig.Speech->Playing()) Rig.Speech->Silence();
		return;
	}
	if (T < Free || bPrivate || OnAir(Stage)) return;
	if (!bWarned && Stage == TEXT("evade") && bDriving && Rig.Stars() >= 3)
	{
		bWarned = true;
		Defer();
		if (Scene.Style == 0) Rig.Say(TEXT("pa4"), TEXT("Canal 0"), 60);
		else Rig.Say(TEXT("chase"), TEXT("Miliția"), 60);
		return;
	}
	if (const FName Bulletin = Pirate(); !Bulletin.IsNone())
	{
		Defer();
		Rig.Say(Bulletin, TEXT("Radio 89,9"), 30);
		return;
	}
	if (bListening || Rig.Hushed()) return;
	if (const FName Extract = Comment(); !Extract.IsNone())
	{
		Defer();
		Rig.Say(Extract, Stations[1], 28);
		return;
	}
	if (Scene.bIndoors || Scene.bSea || Scene.bMountain || Stage == TEXT("free") || (bDriving && Channel == EAusterityStation::Recorder && Extracts.Num() && Rig.Book->Has(Extracts[0]))) return;
	const FName Notice = Address();
	if (Notice.IsNone()) return;
	if (Notice == TEXT("pa4") && (Stage != TEXT("evade") || Scene.Style != 0)) Rig.Say(TEXT("chase"), TEXT("Miliția"), 40);
	else Rig.Say(Notice, TEXT("Canal 0"), 20);
}
