#include "AusteritySpeech.h"

#include "AusterityLog.h"
#include "AusterityRig.h"
#include "GameFramework/Pawn.h"

EAusterityVoice FAusteritySpeech::Classify(const FAusterityCue& Cue, const FString& Speaker)
{
	const FString Id = Cue.Id.ToString();
	if (Speaker == TEXT("Miliția") || Cue.Speaker == TEXT("Miliția")) return EAusterityVoice::Militia;
	if (Cue.Bank == TEXT("recorder")) return EAusterityVoice::Recorder;
	if (Cue.Speaker == TEXT("Radio 89,9")) return EAusterityVoice::Pirate;
	if (Cue.Speaker == TEXT("Radio Plan")) return EAusterityVoice::RadioPlan;
	if (Cue.Speaker == TEXT("Canal 0") && Cue.Bank == TEXT("field")) return EAusterityVoice::Address;
	if (Cue.Speaker == TEXT("Copilot")) return EAusterityVoice::Codriver;
	if (Id.StartsWith(TEXT("vhs"))) return EAusterityVoice::Tape;
	if (Cue.Bank == TEXT("metro") || Cue.Bank == TEXT("peco") || Cue.Bank == TEXT("summer")) return EAusterityVoice::Service;
	return EAusterityVoice::Person;
}

double FAusteritySpeech::Quiet() const { return Until; }
bool FAusteritySpeech::Busy() const { return Rig.Now() < Until; }

void FAusteritySpeech::Heard(const FAusterityLine& Line)
{
	const double Now = Rig.Now();
	const FVector Spot = From;
	From = FVector::ZeroVector;
	const FAusterityCue* Cue = Rig.Book->Find(Line.CueId);
	if (Busy() && Voice && Weight > Line.Priority) return;
	if (!Cue || !Rig.Book->Has(Line.CueId))
	{
		// Written lines hold the floor for as long as they take to read. Radio and loudspeakers wait.
		if (Line.Text.IsEmpty()) return;
		if (Weight <= Line.Priority || !Busy())
		{
			if (Voice && Line.Priority > 20) Silence();
			Until = Now + (Line.Duration > 0 ? Line.Duration : 1 + 0.055f * Line.Text.Len());
			Weight = Line.Priority;
			Saying = NAME_None;
			Speaker = Line.Speaker;
		}
		if (!Line.Speaker.IsEmpty()) Entrance(Line.Speaker);
		return;
	}
	if (const double* Next = Again.Find(Line.CueId); Next && Now < *Next) return;
	Silence(0.05f);

	Who = Classify(*Cue, Line.Speaker);
	Saying = Line.CueId;
	Speaker = Line.Speaker;
	Weight = Line.Priority;
	const bool bCar = Rig.Ears.bDriving;
	const bool bPriority = Line.Priority >= 60;
	const bool bCampaign = Cue->Bank == TEXT("story");

	FAusterityPlay Play;
	Play.Cue = Line.CueId;
	Play.Fall = EAusterityFall::None;
	Play.Send = 0;
	Play.Priority = 100;
	Play.Clear = 2200;
	float Level = Cue->Level, Delay = 0.03f;
	float Street = 0.8f, Music = 0.69f, Attack = 0.076f;
	switch (Who)
	{
	case EAusterityVoice::Militia:
	{
		// The roadblock calls say which side is open, and come from that side.
		const FString Id = Line.CueId.ToString();
		Play.Pan = Id == TEXT("left") ? -0.48f : Id == TEXT("right") ? 0.48f : -0.13f;
		Level = Id == TEXT("chase") ? 0.68f : 0.91f;
		FAusterityPlay Open;
		Open.Cue = TEXT("militiaOpen");
		Open.Level = Level;
		Open.Fall = EAusterityFall::None;
		Open.Pan = Play.Pan;
		Open.Send = 0;
		Open.Priority = 100;
		Rig.Voices.Play(Open);
		Delay = 0.17f;
		Street = 0.26f;
		Music = 0.54f;
		break;
	}
	case EAusterityVoice::Pirate:
	{
		FAusterityPlay Open;
		Open.Cue = TEXT("pirateOpen");
		Open.Fall = EAusterityFall::None;
		Open.Send = 0;
		Open.Priority = 100;
		Rig.Voices.Play(Open);
		Delay = 0.22f;
		Level = 0.62f;
		Street = 0.66f;
		break;
	}
	case EAusterityVoice::RadioPlan:
		Level = bCar ? 0.68f : 0.45f;
		Play.Pan = bCar ? 0 : -0.16f;
		Delay = 0.26f;
		Street = 0.53f;
		Music = 0.46f;
		break;
	case EAusterityVoice::Recorder:
		Level = bCar ? 0.7f : 0.56f;
		Play.Pan = bCar ? 0 : -0.17f;
		Street = 0.53f;
		Music = 0.46f;
		break;
	case EAusterityVoice::Address:
		// A column of loudspeakers down the street: from one side, with the street in it.
		Level = bPriority ? 0.77f : FMath::Max(0.36f, Cue->Level);
		Play.Pan = bPriority ? -0.14f : 0.59f * FMath::Sin(Now * 0.23);
		Play.Send = 1.4f;
		Delay = 0.09f;
		Street = bPriority ? 0.53f : 0.7f;
		Music = bPriority ? 0.54f : 0.6f;
		break;
	case EAusterityVoice::Codriver:
		Street = 0.26f;
		Music = 0.54f;
		Attack = 0.029f;
		break;
	case EAusterityVoice::Tape:
		Delay = 0.12f;
		Street = Music = 1;   // the desk hushes instead
		Rig.Mix->SetHush(0.18f);
		break;
	case EAusterityVoice::Service:
		Street = 0.53f;
		Music = 0.54f;
		break;
	case EAusterityVoice::Person:
	{
		const AActor* Actor = Line.SpeakerActor;
		const double Metres = Actor ? Rig.Ears.Metres(Actor->GetActorLocation()) : 0;
		// Shouted from a window, over the whole street.
		const bool bShout = Cue->Bank == TEXT("coda");
		// Across the city they are on the telephone.
		if (Actor && Metres < (bShout ? 140 : 45))
		{
			Play.Fall = EAusterityFall::Speech;
			Play.Range = bShout ? 150 : 60;
			Play.With = const_cast<AActor*>(Actor);
			FVector Middle, Extent;
			Actor->GetActorBounds(true, Middle, Extent);
			Play.Offset = Extent.Z > 1 && Extent.Z < 200 ? Actor->GetActorTransform().InverseTransformPositionNoScale(Middle + FVector(0, 0, Extent.Z * 0.8)) : FVector(0, 0, 65);
			Play.Send = bShout ? 1.3f : 0.8f;
			Level *= bShout ? 1.5f : 1.15f;
		}
		else if (!Spot.IsZero())
		{
			Play.Fall = EAusterityFall::Speech;
			Play.Range = 60;
			Play.At = Spot;
			Play.Send = 0.8f;
		}
		const bool bQueue = Cue->Bank == TEXT("shoppers") || Line.CueId.ToString().StartsWith(TEXT("line"));
		Street = bQueue ? 0.29f : bCampaign ? 0.33f : 0.42f;
		Music = bCampaign ? 0.5f : 0.6f;
		Attack = 0.046f;
		// A story line answers a sting. Let it ring first.
		if (bCampaign)
		{
			const FString Id = Line.CueId.ToString();
			const bool bAtOnce = Id.StartsWith(TEXT("storyBrief")) || Id.StartsWith(TEXT("storyAir")) || Id.StartsWith(TEXT("storyHeat")) || Id.StartsWith(TEXT("storyFree")) || Id.StartsWith(TEXT("storyBlock"));
			Delay = Id == TEXT("storyRetry") ? 0.9f : bAtOnce ? 0.05f : 0.35f;
		}
		break;
	}
	}
	Play.Level = Level;
	Play.Delay = Delay;
	Voice = Rig.Voices.Play(Play);
	if (!Voice)
	{
		Until = Now + Cue->Duration;
		return;
	}
	bSquelch = Who == EAusterityVoice::Militia;
	Until = Now + Delay + Cue->Duration + 0.05f;
	Again.Add(Line.CueId, Until + 5.2);
	if (Street < 1) Rig.Mix->Duck(Street, Music, Attack, Until - Now);
	UE_LOG(LogAusterity, Verbose, TEXT("Audio: %s says %s"), *Line.Speaker, *Line.CueId.ToString());
}

void FAusteritySpeech::Silence(float Fade)
{
	if (Voice) Rig.Voices.Stop(Voice, Fade);
	if (Who == EAusterityVoice::Tape) Rig.Mix->SetHush(1);
	if (Voice || Busy()) Rig.Mix->Release();
	Voice = 0;
	bSquelch = false;
	Until = FMath::Min(Until, Rig.Now());
	Weight = 0;
}

void FAusteritySpeech::Entrance(const FString& Name)
{
	if (Name == LastSpeaker) return;
	LastSpeaker = Name;
	const FAusterityMotif* Motif = Rig.Triggers.Motifs.Find(Name);
	const double Now = Rig.Now();
	if (!Motif || Now < NextMotif || Now < Entrances.FindRef(Name)) return;
	NextMotif = Now + 5.6;
	Entrances.Add(Name, Now + 26);
	const bool bRings = Motif->Instrument == TEXT("piano") || Motif->Instrument == TEXT("harp");
	for (int32 I = 0; I < Motif->Notes.Num(); I++)
	{
		const bool bLast = I == Motif->Notes.Num() - 1;
		FAusterityPlay Note;
		Note.Cue = Motif->Instrument;
		Note.Level = (bRings ? 0.085f : 0.064f) * (bLast ? 1 : 0.79f) * 1.25f;
		Note.Pitch = FMath::Pow(2.f, (Motif->Notes[I] - Motif->Root) / 12);
		Note.Delay = 0.077f + Motif->Step * I;
		Note.For = bLast ? 0.89f : Motif->Step * 2.75f;
		Note.Fall = EAusterityFall::None;
		Note.Pan = I % 2 ? -0.21f : 0.21f;
		Note.Send = 0;
		Note.Priority = 55;
		Rig.Voices.Play(Note);
	}
}

void FAusteritySpeech::Tick(float Dt)
{
	if (!Voice || Rig.Voices.IsPlaying(Voice)) return;
	Voice = 0;
	if (Who == EAusterityVoice::Tape)
	{
		Rig.Mix->SetHush(1);
		FAusterityPlay Eject;
		Eject.Cue = TEXT("door");
		Eject.Level = 0.14f;
		Eject.Pitch = 1.85f;
		Eject.For = 0.14f;
		Eject.Fall = EAusterityFall::None;
		Eject.Send = 0;
		Rig.Voices.Play(Eject);
	}
	if (bSquelch)
	{
		FAusterityPlay Close;
		Close.Cue = TEXT("militiaClose");
		Close.Fall = EAusterityFall::None;
		Close.Pan = -0.1f;
		Close.Send = 0;
		Rig.Voices.Play(Close);
		bSquelch = false;
	}
}
