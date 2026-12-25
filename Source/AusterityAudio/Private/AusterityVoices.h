#pragma once

#include "AusterityMix.h"
#include "CoreMinimal.h"

class UAudioComponent;
class UAusteritySoundBook;
class USoundAttenuation;
struct FAusterityEars;

/** How a sound thins out with distance. The curves are the original game's. */
enum class EAusterityFall : uint8
{
	/** Heard as is: speech on the phone, stings, the player's own radio. */
	None,
	/** 1 / (1 + (d/12)²) and nothing past the range. */
	Foley,
	/** Full to four metres, then a voice across a yard. */
	Speech,
	/** (1 - d/range)², which keeps a pursuit legible. */
	Siren,
	/** 1 / (1 + (d/49)²). */
	Rotor,
	/** (1 - d/range)^1.6 for a place that hums. */
	Bed,
	/** An engine at 7 m, gone at the range. */
	Engine
};

struct FAusterityPlay
{
	FName Cue;
	/** On top of the desk. Cues have their own level in cues.json, which the caller applies when it wants it. */
	float Level = 1;
	float Pitch = 1;
	/** Seconds to wait, seconds to skip, seconds to play. 0 plays to the end. */
	float Delay = 0, From = 0, For = 0;
	float FadeIn = 0;
	/** Play a loop through once. */
	bool bOnce = false;
	EAusterityFall Fall = EAusterityFall::Foley;
	/** Metres. */
	float Range = 60;
	FVector At = FVector::ZeroVector;
	/** Moves with this actor. */
	TWeakObjectPtr<AActor> With;
	FVector Offset = FVector::ZeroVector;
	/** With EAusterityFall::None: -1 hard left to +1 hard right. */
	float Pan = 0;
	/** Share of the room's reverb. */
	float Send = 1;
	/** Walls, car windows and doors dull it. */
	bool bOutside = true;
	/** Never duller than this, Hz. Speech stays intelligible through a wall. */
	float Clear = 180;
	/** The speaker it comes out of, Hz. */
	float Cone = 20000;
	/** Goes on in menus. */
	bool bUi = false;
	/** Lower gives way when the street is full. */
	int32 Priority = 40;
};

/**
 * Every recording that is playing. Works without an audio device too: a voice then only keeps time, so the logic
 * above it can be tested in silence.
 */
class FAusterityVoices : public FGCObject
{
public:
	/** One-shots beyond this are dropped, quietest first. */
	static constexpr int32 Most = 72;

	void Open(UWorld& InWorld, UAusterityMix& InMix, UAusteritySoundBook& InBook, FAusterityEars& InEars);
	void Close();
	/** In a paused menu only its own sounds move on. */
	void Tick(float Dt, bool bPaused = false);

	/** 0 when there is nothing to hear: no recording, out of range, or the street is full. */
	int32 Play(const FAusterityPlay& What);
	bool IsPlaying(int32 Id) const { return Voices.Contains(Id); }
	/** Seconds into the recording, or -1. */
	float Elapsed(int32 Id) const;
	void Stop(int32 Id, float Fade = 0.06f);
	void Set(int32 Id, float Level, float Pitch = 1, float Settle = 0.08f);
	void Move(int32 Id, const FVector& At);
	void Scale(int32 Id, float By);
	void Cone(int32 Id, float Hz);
	void StopAll(float Fade);
	int32 Num() const { return Voices.Num(); }
	/** What is sounding now, for tests and the log. */
	TArray<FName> Playing() const;
	int32 Started(FName Cue) const { return Counts.FindRef(Cue); }
	double Now() const { return Clock; }

	USoundAttenuation* Attenuation(EAusterityFall Fall, float Range);
	static float Gain(EAusterityFall Fall, float Range, double Metres);

	virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
	virtual FString GetReferencerName() const override { return TEXT("FAusterityVoices"); }

private:
	struct FVoice
	{
		FAusterityPlay What;
		TWeakObjectPtr<UAudioComponent> Sound;
		float Duration = 0;
		bool bLoop = false;
		bool bStarted = false;
		float Wait = 0;
		double Head = 0;
		float Level = 0, Goal = 1, Settle = 0;
		float Pitch = 1;
		float Sent = -1;
		float Hz = 20000, SentHz = 20000, SentSend = -1;
		float Wall = 0, WallGoal = 0, LookAt = 0;
		float Ending = -1;
	};
	UWorld* World = nullptr;
	UAusterityMix* Mix = nullptr;
	UAusteritySoundBook* Book = nullptr;
	FAusterityEars* Ears = nullptr;
	TObjectPtr<AActor> Stage;
	TMap<uint32, TObjectPtr<USoundAttenuation>> Curves;
	TMap<int32, FVoice> Voices;
	TMap<FName, int32> Counts;
	int32 Next = 1;
	double Clock = 0;

	FVector Where(const FVoice& V) const;
	void Begin(FVoice& V);
	float Filter(const FVoice& V) const;
};
