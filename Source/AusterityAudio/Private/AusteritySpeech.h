#pragma once

#include "CoreMinimal.h"

struct FAusterityCue;
struct FAusterityLine;
struct FAusterityRig;

/** Who a line belongs to, which decides how it reaches the player. */
enum class EAusterityVoice : uint8
{
	/** Somebody standing there, or on the phone. */
	Person,
	/** Street loudspeakers and Channel 0. */
	Address,
	Militia,
	RadioPlan,
	Recorder,
	Pirate,
	/** Pace notes. */
	Codriver,
	/** Metro, petrol station and beach loudspeakers. */
	Service,
	Tape
};

/** One voice speaks at a time. A line at least as important interrupts, a lesser one is dropped. */
struct FAusteritySpeech
{
	explicit FAusteritySpeech(FAusterityRig& InRig) : Rig(InRig) {}

	void Heard(const FAusterityLine& Line);
	void Tick(float Dt);
	void Silence(float Fade = 0.07f);
	/** The next line comes from here, though nobody in particular says it. */
	void Place(const FVector& At) { From = At; }

	/** Something is being said, recorded or not. */
	bool Busy() const;
	bool Playing() const { return Voice != 0; }
	EAusterityVoice Kind() const { return Who; }
	int32 Priority() const { return Weight; }
	/** The last moment anybody spoke. */
	double Quiet() const;
	FName Cue() const { return Saying; }

	static EAusterityVoice Classify(const FAusterityCue& Cue, const FString& Speaker);

private:
	FAusterityRig& Rig;
	int32 Voice = 0;
	FName Saying;
	FString Speaker;
	EAusterityVoice Who = EAusterityVoice::Person;
	int32 Weight = 0;
	double Until = -100;
	TMap<FName, double> Again;
	TMap<FString, double> Entrances;
	FString LastSpeaker;
	double NextMotif = 0;
	bool bSquelch = false;
	FVector From = FVector::ZeroVector;

	void Entrance(const FString& Name);
};
