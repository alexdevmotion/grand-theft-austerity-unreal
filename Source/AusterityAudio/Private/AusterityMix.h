#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "AusterityMix.generated.h"

class USoundEffectSubmixPreset;
class USoundSubmix;
class USubmixEffectDynamicsProcessorPreset;
class USubmixEffectReverbPreset;

/** The faders. Music and Radio share the player's Music slider, Effects and Ambience the Effects slider. */
UENUM()
enum class EAusterityBus : uint8
{
	Voices,
	Music,
	Radio,
	Effects,
	Engines,
	Ambience,
	Count
};

/** How a room answers. Interpolated as the listener walks from one to the next. */
struct FAusterityRoom
{
	FName Kind = TEXT("outdoor");
	/** Seconds to fall 60 dB. */
	float Decay = 1.1f;
	/** Treble kept by the walls, 0 to 1. */
	float Bright = 0.6f;
	/** The first wall, in seconds and as a gain. */
	float WallDelay = 0.03f, Wall = 0.1f;
	float LateDelay = 0.02f, Late = 0.6f;
	/** Share of every sound that reaches the walls. */
	float Send = 0.1f;

	static FAusterityRoom Preset(FName Kind);
	static FAusterityRoom Blend(const FAusterityRoom& From, const FAusterityRoom& To, float Alpha);
	bool Near(const FAusterityRoom& Other) const;
};

/**
 * The mixing desk: one submix per fader, a reverb return and a limiter on the way out. Built in code from
 * Data/audio/mix.json, so it needs no assets and cooks with nothing to forget. It outlives the level.
 */
UCLASS()
class UAusterityMix : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UAusterityMix* Get(const UObject* WorldContext);
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Connects the desk to the world's audio device. Safe to call for every level. */
	void Open(UWorld& World);

	USoundSubmix* Bus(EAusterityBus Which) const { return Buses[static_cast<int32>(Which)]; }
	USoundSubmix* Reverb() const { return ReverbReturn; }
	USoundSubmix* Output() const { return Out; }

	/** Added to everything on the way out, dB. */
	float GainDb = 0;

	/** `master`, `voices`, `music`, `radio`, `effects`, `engines` or `ambience`, 0 to 1. The fader is the square. */
	void SetSlider(FName Name, float Value);
	/** What a bus lets through now, for sends that leave before the bus. */
	float Through(EAusterityBus Which) const { return Trim[static_cast<int32>(Which)] * Slider[static_cast<int32>(Which)] * Dip[static_cast<int32>(Which)]; }

	/** Lower the street and the music under speech for a while. A new call replaces the last one. */
	void Duck(float Street, float Music, float Attack, float Seconds);
	void Release() { DuckFor = 0; }
	/** Everything but voices drops away, for a dubbed tape. */
	void SetHush(float Level) { Hush = Level; }

	void SetRoom(const FAusterityRoom& Room);
	void Tick(UWorld& World, float Dt);

private:
	static constexpr int32 Count = static_cast<int32>(EAusterityBus::Count);

	UPROPERTY(Transient) TObjectPtr<USoundSubmix> Out;
	UPROPERTY(Transient) TObjectPtr<USoundSubmix> ReverbReturn;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundSubmix>> Buses;
	UPROPERTY(Transient) TObjectPtr<USubmixEffectReverbPreset> ReverbPreset;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundEffectSubmixPreset>> Presets;
	uint32 Device = MAX_uint32;

	float Trim[Count] = {};
	/** How far each bus follows a duck: 1 as the original, 2 twice as many decibels. */
	float Depth[Count] = {};
	float Slider[Count] = {};
	float Dip[Count] = {};
	float Sent[Count] = {};
	float Master = 1, SentMaster = -1;
	float DuckStreet = 1, DuckMusic = 1, DuckAttack = 0.08f, DuckFor = 0;
	float Hush = 1, HushNow = 1;
	FAusterityRoom Told;
	bool bTold = false;
};
