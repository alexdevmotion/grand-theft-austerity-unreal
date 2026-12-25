#include "AusterityRig.h"

int32 FAusterityRig::Fire(FName Event, FName Id, double Value, const FVector& At, AActor* With, bool bPlaced, bool bUi, float Boost)
{
	const TArray<FAusterityLayer>* Layers = Triggers.Find(Event, Id);
	if (!Layers) return 0;
	int32 First = 0;
	for (const FAusterityLayer& Layer : *Layers)
	{
		if (Value < Layer.Min || Value >= Layer.Max) continue;
		FAusterityPlay Play;
		Play.Cue = Layer.Pick();
		Play.Level = Boost * Layer.Level * (Layer.bForce ? 0.11f + 0.66f * FMath::Sqrt(FMath::Clamp(float(Value) / 20, 0.f, 1.f)) : 1);
		Play.Pitch = Layer.Vary();
		Play.Delay = Layer.Delay;
		Play.For = Layer.Duration;
		Play.Range = Layer.Range;
		Play.bUi = bUi;
		Play.bOnce = true;
		if (Layer.bFlat || !bPlaced || bUi)
		{
			Play.Fall = EAusterityFall::None;
			Play.Send = 0;
			Play.Priority = 60;
		}
		else
		{
			Play.At = At;
			if (With)
			{
				// Keep the point of contact, and follow the body from there.
				Play.With = With;
				Play.Offset = With->GetActorTransform().InverseTransformPositionNoScale(At);
			}
		}
		const int32 Voice = Voices.Play(Play);
		if (!First) First = Voice;
	}
	return First;
}

void FAusterityRig::Say(FName Id, const TCHAR* Speaker, int32 Priority, AActor* From)
{
	const FAusterityCue* Cue = Book->Find(Id);
	if (!Cue || !State) return;
	FAusterityLine Line;
	Line.CueId = Id;
	Line.Speaker = Speaker && *Speaker ? FString(Speaker) : Cue->Speaker;
	Line.Text = Cue->Text;
	Line.English = Cue->English;
	Line.Duration = Cue->Duration + 0.25f;
	Line.Priority = Priority;
	Line.SpeakerActor = From;
	State->Say(Line);
}

bool FAusterityRig::Sing(FName Id, float Head, int32& Last, const TCHAR* Speaker)
{
	const FAusterityCue* Cue = Book->Find(Id);
	if (!Cue || !State) return false;
	for (int32 I = 0; I < Cue->Captions.Num(); I++)
	{
		const FAusterityCaption& Words = Cue->Captions[I];
		if (Head < Words.Start || Head > Words.End - 0.3f) continue;
		if (I == Last) return false;
		Last = I;
		FAusterityLine Line;
		Line.Speaker = Speaker;
		Line.Text = Words.Text;
		Line.English = Words.English;
		Line.Duration = Words.End - Head;
		Line.Priority = 20;
		State->Say(Line);
		return true;
	}
	return false;
}
