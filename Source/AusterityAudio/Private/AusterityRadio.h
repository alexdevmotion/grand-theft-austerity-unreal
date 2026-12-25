#pragma once

#include "CoreMinimal.h"

struct FAusterityRig;

/** The car's dial, in the order the knob turns. */
enum class EAusterityStation : uint8
{
	Plan,
	Recorder,
	Nocturna,
	Off,
	Pirate
};

/**
 * Everything that comes out of a loudspeaker: the car radio and its songs, the pocket set, Radio 89,9, the addresses in
 * the street, Ce Ne Enervează, and the score that takes their place.
 */
struct FAusterityRadio
{
	explicit FAusterityRadio(FAusterityRig& InRig) : Rig(InRig) {}

	void Start();
	void Tick(float Dt);

	/** `next`, `skip`, `off` or `pirate`, as in docs/events.md. `portable` and `pocket` switch the pocket set on and off, `tuner` finds 89,9 on foot. */
	void Turn(FName What);
	/** A job was finished, a tape found, a horn blown: something to comment on. */
	void Job(FName Kind);
	void React(FName What);
	void Horn() { HornAt = Now(); }
	/** The open side of a roadblock. Waits for a gap in the conversation, but not for long. */
	void Roadblock(FName Side);
	void StageChanged(FName Stage);

	FString Label() const;
	EAusterityStation Station() const { return Channel; }
	bool Tuned() const { return SongVoice != 0; }
	/** The pocket set is on. */
	bool Portable() const { return bPortable; }
	FName Score() const { return Track; }
	/** Somebody else is playing music here. */
	float Neighbour = 0;
	/** Mixed over the pavement while something at the top of its lungs is on: the band, a feast. */
	bool bPrivate = false;
	/** A minigame is open and has sounds of its own. */
	bool bPanel = false;

	struct FScene
	{
		bool bDriving = false, bIndoors = false;
		int32 Style = -1;
		/** Metres per second. */
		float Speed = 0;
		float Condition = 100;
		bool bSnow = false, bSea = false, bMountain = false;
		FString District;
	};
	FScene Scene;

private:
	FAusterityRig& Rig;
	EAusterityStation Channel = EAusterityStation::Plan, Previous = EAusterityStation::Plan;
	bool bUnlocked = false;
	bool bPortable = false;
	double Now() const;
	void Announce();

	// Songs
	int32 Song = 0, SongVoice = 0;
	float SongHead = 0;
	bool bIntroduced = false;
	int32 Verse = -1;
	void Songs(bool bOn);

	// Score
	FName Track;
	int32 ScoreVoice = 0;
	float ScoreLevel = 0;
	TMap<FName, double> Zero;
	void Music(FName Next, float Level);

	// Radio 89,9
	int32 Programme = 0;
	double PirateAt = 0;
	FName Report;
	double ReportAt = 0;
	FName Pirate();

	// Street addresses
	double Eligible = 0, Scheduled = 0;
	int32 Rotation = 0;
	double HornAt = -100, DamageAt = -100, Boarded = 0;
	int32 LastStyle = -2;
	float LastCondition = 100;
	TMap<FName, double> Recent;
	bool bWarned = false;
	void Defer();
	FName Address();

	// Ce Ne Enervează
	double RecorderAt = 0, TunedAt = -1, PendingAt = -100, RecorderBoarded = -100;
	FName Pending;
	float RecorderCondition = -1;
	int32 RecorderCursor = 0;
	TSet<FName> Played;
	TArray<FName> Extracts;
	FName Comment();
	bool Fresh(FName Id, bool bTuned) const;

	FName Open;
	double OpenBy = 0;
	double Free = 0;
};
