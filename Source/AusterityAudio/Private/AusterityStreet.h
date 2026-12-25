#pragma once

#include "CoreMinimal.h"
#include "Synth/VehicleSynth.h"

class UAusterityEngineVoice;
class IAusterityVehicle;
struct FAusterityRig;
struct FAusterityVehicleStatus;

/** Everything on wheels, on rails and in the air, and the weather over it. */
struct FAusterityStreet
{
	/** Cars with a live engine at once, besides the player's. The rest are too far away to tell apart. */
	static constexpr int32 MostEngines = 8;
	/** Metres. */
	static constexpr float EngineRange = 95, SirenRange = 96;

	explicit FAusterityStreet(FAusterityRig& InRig) : Rig(InRig) {}

	void Watch(AActor* Actor);
	void Tick(float Dt);
	void Close();

	/** Events that belong to one car. True when that car had a voice to answer with. */
	bool Tell(AActor* Vehicle, VehicleSynth::Event Kind, float Value = 1);
	void Horn(AActor* Vehicle, int32 Style, const FVector& At, float Seconds);
	void Siren(AActor* Vehicle, bool bOn);
	/** It has been driven hard and turned off: let the metal tick, though nobody heard it arrive. */
	void Cool(AActor* Vehicle, float Seconds);
	void Thunder(const FVector& At);
	/** Where a tram, a metro train or the helicopter is now. */
	void Move(FName Key, FName Kind, const FVector& At, float MetresPerSecond, AActor* Actor = nullptr);
	void Step(FName Surface, const FVector& At, float MetresPerSecond, AActor* Who);
	/** The game sends heel contacts, so stop making them up. */
	double StepHeard = -100;
	/** What is under a point: `paving`, `wet`, `gravel` and so on. */
	FName Floor(const FVector& At, const AActor* Ignore) const;

	int32 Engines() const;
	int32 Sirens() const { return (Cruiser.Voice != 0) + (Van.Voice != 0); }
	bool HasRotor() const { return Rotor != 0; }
	/** Trams, trains and buses to be heard now. */
	int32 Rolling() const;
	float Speed = 0;
	/** What the player's car stands on. */
	VehicleSynth::Ground Under = VehicleSynth::Ground::Asphalt;
	float Wetness = 0;

private:
	struct FCar
	{
		TWeakObjectPtr<AActor> Actor;
		/** The one inside and behind the wheel, and the one in the street. */
		TWeakObjectPtr<UAusterityEngineVoice> Mine, Theirs;
		FVector LastVelocity = FVector::ZeroVector;
		float Side = 0, Push = 0;
		float LastRadial = 0, Doppler = 1;
		double Metres = 0, LastMetres = -1;
		VehicleSynth::Ground Ground = VehicleSynth::Ground::Asphalt;
		float TraceAt = 0;
		float Fade = 0;
		bool bCustomSiren = false, bSiren = false, bHorn = false;
		double HornUntil = 0;
		double HotUntil = 0;
		float Muffle = 20000, Wall = 0;
		double OccludeAt = 0;
	};
	struct FSiren
	{
		int32 Voice = 0;
		TWeakObjectPtr<AActor> On;
		double Last = 0;
	};
	FAusterityRig& Rig;
	TArray<FCar> Cars;
	FSiren Cruiser, Van;
	int32 Own = 0;
	int32 Rotor = 0;
	double RotorLast = 0, RotorSince = 0;
	int32 Wind = 0, Gust = 0, Rain = 0;
	double Storm = -100, DripAt = 0, LastThunder = -100;
	double Time = 0;
	double SortAt = 0;

	/** Trams, trains and helicopters, from an actor tagged `Audio:tram` or from `mover` events. */
	struct FMover
	{
		FName Kind;
		TWeakObjectPtr<AActor> Actor;
		FVector At = FVector::ZeroVector, Before = FVector::ZeroVector;
		float Speed = 0;
		double Seen = 0;
		double Rolled = 0, Bell = 0;
		int32 Voice = 0;
	};
	TMap<FName, FMover> Movers;

	FVector LastFoot = FVector::ZeroVector;
	double Stride = 0;

	void Drive(FCar& Car, float Dt, bool bPlayer);
	UAusterityEngineVoice* Make(FCar& Car, bool bStereo);
	void Drop(TWeakObjectPtr<UAusterityEngineVoice>& Voice);
	void Pursuit(float Dt);
	void Siren(FSiren& Channel, AActor* Unit, bool bVan, float Level, float Dt);
	void Weather(float Dt);
	void Rails(float Dt);
	void Blades(float Dt);
	void Feet(float Dt);
	VehicleSynth::Ground Surface(const AActor* Vehicle, const FVector& At) const;
};
