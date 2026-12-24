#pragma once

#include "CoreMinimal.h"

/**
 * Close combat rules, with the original's timings (src/action.ts). Plain numbers and no engine calls, so the sim library
 * can take them over when it exposes them. Distances are metres and times seconds.
 */
struct AUSTERITYPEOPLE_API FAusterityFight
{
	enum class EDefence : uint8 { Hit, Dodge, Parry, Block };
	enum EEvent : uint8 { None = 0, Began = 1, Contact = 2, Ended = 4 };

	/** Share of the swing at which the blow lands. */
	static constexpr float LightContact = 0.43f, HeavyContact = 0.52f;
	static constexpr float DodgeTime = 0.36f, DodgeSpeed = 9.8f;
	static constexpr float ParryWindow = 0.23f, ParryStun = 1.06f, BlockShare = 0.16f;

	int32 Combo = 1;
	bool bHeavy = false, bCounter = false, bIron = false;
	/** 0 at rest, then 0 to 1 through a swing. */
	float Punch = 0;
	float SwingTime = 0.35f;
	/** 0 to 1. */
	float Guard = 0;
	float Dodge = 0;
	float StanceUntil = 0;

	float ContactAt() const { return bHeavy ? HeavyContact : LightContact; }
	bool IsEvading() const { return Dodge >= 0.035f && Dodge <= 0.84f; }
	bool IsPowerful() const { return bHeavy || Combo == 3; }
	bool IsGuarding() const { return bGuarding; }
	bool HasCounter(float Now) const { return CounterUntil > Now; }
	bool InStance(float Now) const { return StanceUntil > Now; }
	float Reach() const { return (IsPowerful() ? 2.17f : 1.94f) + (bIron ? 0.31f : 0); }
	/** How far away to look for somebody when a swing starts. */
	float Seek() const { return bHeavy ? 3.2f : 2.76f; }
	float Damage() const;
	/** Shove in m/s. */
	float Force() const { return (IsPowerful() ? 6.28f : Combo == 2 ? 1.77f : 2.35f) * (bIron ? 1.2f : 1); }

	/** A press. It is remembered for a third of a second when a swing is still going. */
	void Press(bool bHeavyBlow, bool bWithIron, float Now);
	void Hold(bool bDown, bool bAble, float Now);
	bool TryDodge(float Now);
	/** The last blow landed on somebody, which keeps the combination going. */
	void Landed(float Now);
	/** Somebody's melee blow arrives. */
	EDefence Defend(bool bFacing, bool bStunned, float Now);
	void Interrupt();
	uint8 Step(float Dt, bool bAble, float Now);

private:
	bool bGuarding = false, bConnected = false, bBuffered = false, bBufferedHeavy = false, bBufferedIron = false;
	float BufferUntil = 0, NextSwing = 0, SequenceUntil = 0, CounterUntil = 0, ParryUntil = 0, NextParry = 0, NextDodge = 0;
	float GuardPressed = -1;
	void Begin(bool bHeavyBlow, bool bWithIron, float Now);
	bool bBegan = false;
};

/** The three emitters and the signal pistol (src/combat/arsenal.ts, src/combat/signal.ts). */
struct FAusterityDevice
{
	const TCHAR* Name;
	FLinearColor Colour;
	int32 Cells;
	float Recharge, Delay, Range, Strength;
};

enum class EAusterityWeapon : uint8 { Fists, Pulse, Scatter, Arc, Spanner, Signal };

AUSTERITYPEOPLE_API const FAusterityDevice& AusterityDevice(EAusterityWeapon Weapon);
