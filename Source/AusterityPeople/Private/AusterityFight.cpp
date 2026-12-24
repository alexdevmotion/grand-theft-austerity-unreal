#include "AusterityFight.h"

float FAusterityFight::Damage() const
{
	if (bIron) return bCounter ? 102 : bHeavy ? 93 : Combo == 3 ? 78 : Combo == 2 ? 54 : 57;
	return bCounter ? 99 : bHeavy ? 73 : Combo == 3 ? 64 : Combo == 2 ? 32 : 45;
}

void FAusterityFight::Press(bool bHeavyBlow, bool bWithIron, float Now)
{
	if (Dodge > 0) return;
	if (Punch > 0 || Now < NextSwing)
	{
		bBuffered = true;
		bBufferedHeavy = bHeavyBlow;
		bBufferedIron = bWithIron;
		BufferUntil = Now + 0.34f;
		return;
	}
	Begin(bHeavyBlow, bWithIron, Now);
}

void FAusterityFight::Begin(bool bHeavyBlow, bool bWithIron, float Now)
{
	bCounter = CounterUntil > Now;
	CounterUntil = 0;
	Combo = bConnected && Now < SequenceUntil && Combo != 3 ? Combo + 1 : 1;
	bHeavy = bHeavyBlow || bCounter;
	bConnected = bBuffered = false;
	bIron = bWithIron;
	Punch = 0.001f;
	static constexpr float Fist[4] = {0, 0.35f, 0.33f, 0.47f}, Iron[4] = {0, 0.46f, 0.44f, 0.56f};
	SwingTime = bIron ? (bCounter ? 0.41f : bHeavy ? 0.67f : Iron[Combo]) : (bCounter ? 0.38f : bHeavy ? 0.54f : Fist[Combo]);
	NextSwing = Now + SwingTime + (IsPowerful() ? 0.11f : 0);
	StanceUntil = Now + 1.65f;
	bBegan = true;
}

void FAusterityFight::Hold(bool bDown, bool bAble, float Now)
{
	if (!bDown)
	{
		GuardPressed = -1;
		bGuarding = false;
		ParryUntil = 0;
		return;
	}
	if (bGuarding) return;
	// The parry window belongs to the press, even if the hands cannot rise yet.
	if (GuardPressed < 0) GuardPressed = Now;
	if (!bAble || Dodge > 0) return;
	const float Pressed = GuardPressed;
	GuardPressed = -1;
	bGuarding = true;
	bBuffered = false;
	StanceUntil = Now + 1.25f;
	if (Pressed >= NextParry && Pressed + ParryWindow > Now && (Punch <= 0 || Punch > 0.66f))
	{
		ParryUntil = Pressed + ParryWindow;
		NextParry = Pressed + 0.41f;
		Punch = 0;
	}
}

bool FAusterityFight::TryDodge(float Now)
{
	if (Now < NextDodge || (Punch > 0 && Punch < 0.46f)) return false;
	NextDodge = Now + 0.63f;
	StanceUntil = Now + 1.3f;
	bBuffered = false;
	Punch = 0;
	Dodge = 0.001f;
	return true;
}

void FAusterityFight::Landed(float Now)
{
	bConnected = true;
	SequenceUntil = Now + (IsPowerful() ? 0 : 0.87f);
}

FAusterityFight::EDefence FAusterityFight::Defend(bool bFacing, bool bStunned, float Now)
{
	if (IsEvading())
	{
		CounterUntil = Now + 0.54f;
		return EDefence::Dodge;
	}
	if (bGuarding && Punch <= 0 && Dodge <= 0 && !bStunned && bFacing)
	{
		if (ParryUntil > Now)
		{
			ParryUntil = NextSwing = 0;
			CounterUntil = Now + 0.9f;
			return EDefence::Parry;
		}
		return EDefence::Block;
	}
	return EDefence::Hit;
}

void FAusterityFight::Interrupt()
{
	Punch = SequenceUntil = 0;
	bBuffered = bConnected = false;
}

uint8 FAusterityFight::Step(float Dt, bool bAble, float Now)
{
	uint8 Events = None;
	if (Dodge > 0 && (Dodge += Dt / DodgeTime) >= 1) Dodge = 0;
	if (GuardPressed >= 0) Hold(true, bAble, Now);
	const bool bShield = bGuarding && bAble && Punch <= 0 && Dodge <= 0;
	Guard = FMath::Clamp(Guard + (bShield ? 10.f : -13.f) * Dt, 0.f, 1.f);
	if (Punch > 0)
	{
		const float Was = Punch;
		Punch += Dt / SwingTime;
		if (Was < ContactAt() && Punch >= ContactAt() && bAble) Events |= Contact;
		if (Punch >= 1)
		{
			Punch = 0;
			Events |= Ended;
		}
	}
	if (bBuffered && Now > BufferUntil) bBuffered = false;
	if (bBuffered && bAble && Punch <= 0 && Dodge <= 0 && Now >= NextSwing) Begin(bBufferedHeavy, bBufferedIron, Now);
	if (bBegan) Events |= Began;
	bBegan = false;
	return Events;
}

const FAusterityDevice& AusterityDevice(EAusterityWeapon Weapon)
{
	static const FAusterityDevice Devices[] = {
		{TEXT("Pulse"), FLinearColor(FColor(0x66, 0xe8, 0xff)), 12, 1.36f, 0.225f, 74, 57},
		{TEXT("Scatter"), FLinearColor(FColor(0xff, 0xb3, 0x3e)), 5, 1.65f, 0.67f, 17, 86},
		{TEXT("Arc"), FLinearColor(FColor(0xc8, 0x92, 0xff)), 7, 1.8f, 0.51f, 32, 48},
		{TEXT("Signal"), FLinearColor(FColor(0xff, 0x68, 0x53)), 6, 1.65f, 0.23f, 36, 0},
	};
	switch (Weapon)
	{
	case EAusterityWeapon::Scatter: return Devices[1];
	case EAusterityWeapon::Arc: return Devices[2];
	case EAusterityWeapon::Signal: return Devices[3];
	default: return Devices[0];
	}
}
