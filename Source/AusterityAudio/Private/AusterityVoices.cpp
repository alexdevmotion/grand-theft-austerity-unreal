#include "AusterityVoices.h"

#include "AusterityEars.h"
#include "AusteritySoundBook.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundSubmix.h"
#include "Sound/SoundWave.h"

float FAusterityVoices::Gain(EAusterityFall Fall, float Range, double Metres)
{
	const double D = FMath::Max(0.0, Metres);
	if (Fall == EAusterityFall::None) return 1;
	if (D >= Range) return 0;
	const double Left = 1 - D / Range;
	// The last fifth fades to nothing, so nothing clicks off at the edge.
	const double Edge = FMath::Min(1.0, Left * 5);
	switch (Fall)
	{
	case EAusterityFall::Foley: return Edge / (1 + FMath::Square(D / 12));
	case EAusterityFall::Speech: return Edge / (1 + FMath::Square(FMath::Max(0.0, D - 4) / 11));
	case EAusterityFall::Siren: return FMath::Square(Left);
	case EAusterityFall::Rotor: return Edge / (1 + FMath::Square(D / 49));
	case EAusterityFall::Bed: return FMath::Pow(Left, 1.6);
	case EAusterityFall::Engine: return Edge / (1 + FMath::Square(D / 9.5));
	default: return 1;
	}
}

USoundAttenuation* FAusterityVoices::Attenuation(EAusterityFall Fall, float Range)
{
	const uint32 Key = uint32(Fall) << 24 | uint32(FMath::RoundToInt(Range));
	if (const TObjectPtr<USoundAttenuation>* Ready = Curves.Find(Key)) return *Ready;
	USoundAttenuation* Made = NewObject<USoundAttenuation>(GetTransientPackage());
	FSoundAttenuationSettings& A = Made->Attenuation;
	A.bAttenuate = true;
	A.bSpatialize = true;
	A.DistanceAlgorithm = EAttenuationDistanceModel::Custom;
	A.AttenuationShape = EAttenuationShape::Sphere;
	A.AttenuationShapeExtents = FVector::ZeroVector;
	A.FalloffDistance = Range * 100;
	FRichCurve& Curve = *A.CustomAttenuationCurve.GetRichCurve();
	constexpr int32 Steps = 40;
	for (int32 I = 0; I <= Steps; I++)
	{
		// More points close by, where the curve bends.
		const float T = FMath::Square(float(I) / Steps);
		Curve.AddKey(T, Gain(Fall, Range, T * Range));
	}
	// Air takes the top off anything far away.
	A.bAttenuateWithLPF = true;
	A.LPFRadiusMin = 1500;
	A.LPFRadiusMax = FMath::Max(6000.f, Range * 100);
	A.LPFFrequencyAtMin = 20000;
	A.LPFFrequencyAtMax = Range > 120 ? 2600 : Range > 40 ? 5200 : 9000;
	// A source beside your ear should not jump from side to side.
	A.NonSpatializedRadiusStart = 160;
	A.NonSpatializedRadiusEnd = 40;
	A.StereoSpread = 240;
	A.bEnableReverbSend = false;
	A.bEnableOcclusion = false;
	return Curves.Add(Key, Made);
}

void FAusterityVoices::Open(UWorld& InWorld, UAusterityMix& InMix, UAusteritySoundBook& InBook, FAusterityEars& InEars)
{
	World = &InWorld;
	Mix = &InMix;
	Book = &InBook;
	Ears = &InEars;
	FActorSpawnParameters Params;
	Params.ObjectFlags = RF_Transient;
	Params.Name = MakeUniqueObjectName(InWorld.PersistentLevel, AActor::StaticClass(), TEXT("AusterityAudioStage"));
	Stage = InWorld.SpawnActor<AActor>(AActor::StaticClass(), Params);
}

void FAusterityVoices::Close()
{
	StopAll(0);
	Voices.Reset();
	World = nullptr;
	Stage = nullptr;
}

void FAusterityVoices::AddReferencedObjects(FReferenceCollector& Collector)
{
	Collector.AddReferencedObject(Stage);
	Collector.AddReferencedObjects(Curves);
}

FVector FAusterityVoices::Where(const FVoice& V) const
{
	// A panned voice is a small speaker three metres away that turns with the head.
	if (V.What.Fall == EAusterityFall::None)
		return Ears->At + (Ears->Ahead * FMath::Cos(V.What.Pan * 1.3f) + Ears->Right * FMath::Sin(V.What.Pan * 1.3f)) * 300;
	const AActor* With = V.What.With.Get();
	return With ? With->GetActorTransform().TransformPositionNoScale(V.What.Offset) : V.What.At;
}

int32 FAusterityVoices::Play(const FAusterityPlay& What)
{
	if (!World) return 0;
	const FAusterityCue* Cue = Book->Find(What.Cue);
	if (!Cue || !Book->Has(What.Cue)) return 0;
	FVoice V;
	V.What = What;
	V.bLoop = Cue->bLoop && !What.bOnce;
	if (Cue->bLoop && What.bOnce && What.For <= 0) V.What.For = FMath::Max(0.1f, Cue->Duration - What.From - 0.05f);
	V.Duration = Cue->Duration;
	V.Wait = What.Delay;
	V.Goal = What.Level;
	V.Level = What.FadeIn > 0 ? 0 : What.Level;
	V.Settle = What.FadeIn / 3;
	V.Pitch = FMath::Clamp(What.Pitch, 0.2f, 3.5f);
	V.Head = What.From;
	if (What.Fall != EAusterityFall::None && !V.bLoop)
	{
		const double Metres = Ears->Metres(Where(V));
		if (Metres > What.Range + 3) return 0;
	}
	if (!V.bLoop && Voices.Num() >= Most)
	{
		int32 Weakest = 0;
		float Least = What.Priority + What.Level;
		for (const auto& [Id, Other] : Voices)
		{
			const float Worth = Other.Ending >= 0 ? -1 : Other.What.Priority + Other.Level;
			if (Other.bLoop || Worth >= Least) continue;
			Least = Worth;
			Weakest = Id;
		}
		if (!Weakest) return 0;
		// Out of the list at once, or a hundred blows in one frame would all find it full of voices on their way out.
		if (UAudioComponent* Old = Voices[Weakest].Sound.Get()) Old->FadeOut(0.02f, 0);
		Voices.Remove(Weakest);
	}
	Counts.FindOrAdd(What.Cue)++;
	const int32 Id = Next++;
	FVoice& Placed = Voices.Add(Id, MoveTemp(V));
	if (Placed.Wait <= 0) Begin(Placed);
	return Id;
}

float FAusterityVoices::Filter(const FVoice& V) const
{
	float Hz = V.What.Cone;
	if (V.What.Fall != EAusterityFall::None && V.What.bOutside)
	{
		// Something inside the same car or room as we are is not behind its walls.
		const double Metres = Ears->Metres(Where(V));
		const bool bWithUs = V.What.With.IsValid() && (V.What.With == Ears->Car || V.What.With == Ears->Body);
		if (!bWithUs && !(Ears->bIndoors && !Ears->bCockpit && V.Wall < 0.2f && Metres < 25)) Hz = FMath::Min(Hz, Ears->Outside);
		// A wall takes the treble first.
		Hz = FMath::Min(Hz, 20000 * FMath::Pow(0.05f, V.Wall));
	}
	return FMath::Clamp(FMath::Max(Hz, FMath::Min(V.What.Clear, V.What.Cone)), 80.f, 20000.f);
}

void FAusterityVoices::Begin(FVoice& V)
{
	V.bStarted = true;
	USoundWave* Wave = Book->Wave(V.What.Cue);
	const bool bFlat = V.What.Fall == EAusterityFall::None;
	if (!bFlat && V.What.bOutside) V.Wall = V.WallGoal = Ears->Blocked(*World, Where(V), V.What.With.Get());
	V.LookAt = FMath::FRandRange(0.05f, 0.15f);
	V.Hz = V.SentHz = Filter(V);
	if (!Wave || !Stage || !World->GetAudioDeviceRaw()) return;
	UAudioComponent* Sound = NewObject<UAudioComponent>(Stage.Get(), NAME_None, RF_Transient);
	Sound->bAutoActivate = false;
	Sound->bAutoDestroy = true;
	Sound->bStopWhenOwnerDestroyed = true;
	Sound->bAllowSpatialization = !bFlat || V.What.Pan != 0;
	Sound->bIsUISound = V.What.bUi;
	Sound->bSuppressSubtitles = true;
	Sound->Priority = V.What.Priority / 50.f;
	if (!bFlat) Sound->AttenuationSettings = Attenuation(V.What.Fall, V.What.Range);
	else if (V.What.Pan != 0) Sound->AttenuationSettings = Attenuation(EAusterityFall::Speech, 40);
	Sound->SetSound(Wave);
	Sound->SetWorldLocation(Where(V));
	Sound->RegisterComponentWithWorld(World);
	Sound->SetVolumeMultiplier(V.Level * (1 - 0.45f * V.Wall));
	Sound->SetPitchMultiplier(V.Pitch);
	Sound->SetLowPassFilterEnabled(V.Hz < 19000);
	Sound->SetLowPassFilterFrequency(V.Hz);
	if (!V.What.bUi && V.What.Send > 0) Sound->SetSubmixSend(Mix->Reverb(), V.What.Send * Ears->Room.Send * Mix->Through(Book->Find(V.What.Cue)->Bus));
	V.Sent = V.Level * (1 - 0.45f * V.Wall);
	Sound->Play(V.What.From);
	V.Sound = Sound;
}

void FAusterityVoices::Tick(float Dt, bool bPaused)
{
	if (!World) return;
	if (!bPaused) Clock += Dt;
	for (auto It = Voices.CreateIterator(); It; ++It)
	{
		FVoice& V = It.Value();
		if (bPaused && !V.What.bUi) continue;
		if (!V.bStarted)
		{
			V.Wait -= Dt;
			if (V.Wait > Dt * 0.5f) continue;
			Begin(V);
			continue;
		}
		V.Head += Dt * V.Pitch;
		if (V.Ending >= 0)
		{
			V.Ending -= Dt;
			if (V.Ending <= 0)
			{
				if (UAudioComponent* Sound = V.Sound.Get()) Sound->Stop();
				It.RemoveCurrent();
				continue;
			}
		}
		else if (!V.bLoop && V.What.For > 0 && V.Head - V.What.From >= V.What.For) Stop(It.Key(), 0.05f);
		if (!V.bLoop && V.Head >= V.Duration + 0.05f)
		{
			It.RemoveCurrent();
			continue;
		}
		V.Level = V.Settle > 0 ? V.Level + (V.Goal - V.Level) * (1 - FMath::Exp(-Dt / V.Settle)) : V.Goal;
		const bool bPlaced = V.What.Fall != EAusterityFall::None;
		// It stays where the actor was if the actor goes.
		if (bPlaced && V.What.With.IsValid()) V.What.At = Where(V);
		if (bPlaced && V.What.bOutside)
		{
			V.LookAt -= Dt;
			if (V.LookAt <= 0)
			{
				V.LookAt = 0.1f;
				const FVector At = Where(V);
				if (Ears->Metres(At) < V.What.Range) V.WallGoal = Ears->Blocked(*World, At, V.What.With.Get());
			}
			V.Wall += (V.WallGoal - V.Wall) * (1 - FMath::Exp(-Dt / 0.12f));
		}
		UAudioComponent* Sound = V.Sound.Get();
		if (!Sound) continue;
		if ((bPlaced && V.What.With.IsValid()) || V.What.Pan != 0) Sound->SetWorldLocation(Where(V));
		const float Level = V.Level * (1 - 0.45f * V.Wall);
		if (FMath::Abs(Level - V.Sent) > 0.004f * FMath::Max(0.05f, V.Sent) || (Level == 0) != (V.Sent == 0))
		{
			V.Sent = Level;
			Sound->SetVolumeMultiplier(Level);
		}
		V.Hz *= FMath::Pow(Filter(V) / V.Hz, 1 - FMath::Exp(-Dt / 0.07f));
		if (FMath::Abs(V.Hz / V.SentHz - 1) > 0.02f)
		{
			V.SentHz = V.Hz;
			Sound->SetLowPassFilterEnabled(V.Hz < 19000);
			Sound->SetLowPassFilterFrequency(V.Hz);
		}
		if (!V.What.bUi && V.What.Send > 0 && (V.bLoop || V.Duration > 1.5f))
		{
			const float Send = V.What.Send * Ears->Room.Send * Mix->Through(Book->Find(V.What.Cue)->Bus);
			if (FMath::Abs(Send - V.SentSend) > 0.006f)
			{
				V.SentSend = Send;
				Sound->SetSubmixSend(Mix->Reverb(), Send);
			}
		}
	}
}

float FAusterityVoices::Elapsed(int32 Id) const
{
	const FVoice* V = Voices.Find(Id);
	return V ? V->Head : -1;
}

void FAusterityVoices::Stop(int32 Id, float Fade)
{
	FVoice* V = Voices.Find(Id);
	if (!V || V->Ending >= 0) return;
	V->Goal = 0;
	V->Settle = FMath::Max(0.004f, Fade / 3);
	V->Ending = V->bStarted ? FMath::Max(0.001f, Fade) : 0.001f;
	V->bStarted = true;
}

void FAusterityVoices::StopAll(float Fade)
{
	if (Fade > 0)
	{
		TArray<int32> Ids;
		Voices.GetKeys(Ids);
		for (int32 Id : Ids) Stop(Id, Fade);
		return;
	}
	for (auto& [Id, V] : Voices)
		if (UAudioComponent* Sound = V.Sound.Get()) Sound->Stop();
	Voices.Reset();
}

void FAusterityVoices::Set(int32 Id, float Level, float Pitch, float Settle)
{
	FVoice* V = Voices.Find(Id);
	if (!V || V->Ending >= 0) return;
	V->Goal = Level;
	V->Settle = Settle;
	Pitch = FMath::Clamp(Pitch, 0.2f, 3.5f);
	if (FMath::Abs(Pitch / V->Pitch - 1) > 0.002f)
	{
		V->Pitch = Pitch;
		if (UAudioComponent* Sound = V->Sound.Get()) Sound->SetPitchMultiplier(Pitch);
	}
}

void FAusterityVoices::Scale(int32 Id, float By)
{
	if (FVoice* V = Voices.Find(Id)) V->Goal *= By;
}

void FAusterityVoices::Move(int32 Id, const FVector& At)
{
	if (FVoice* V = Voices.Find(Id))
	{
		V->What.At = At;
		if (UAudioComponent* Sound = V->Sound.Get()) Sound->SetWorldLocation(At);
	}
}

void FAusterityVoices::Cone(int32 Id, float Hz)
{
	if (FVoice* V = Voices.Find(Id)) V->What.Cone = Hz;
}

TArray<FName> FAusterityVoices::Playing() const
{
	TArray<FName> Names;
	for (const auto& [Id, V] : Voices)
		if (V.bStarted && V.Ending < 0) Names.Add(V.What.Cue);
	return Names;
}
