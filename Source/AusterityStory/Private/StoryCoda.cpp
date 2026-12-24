#include "StoryCoda.h"

FStoryCoda::EBeat FStoryCoda::Tick(double Seconds, const FSeen& Seen)
{
	Clock += Seconds;
	// Stepping out turns the key too: the caller switches the engine off.
	const bool bParked = Seen.bWater && Seen.CarToDoor <= Kerb && Seen.SpeedKmh < 1 && (!Seen.bEngineOn || Seen.bOnFoot);
	switch (Step)
	{
	case EStep::Waiting:
		if (!bParked) return EBeat::None;
		Step = EStep::Quiet;
		Clock = 0;
		return EBeat::Parked;
	case EStep::Quiet:
		if (!bParked)
		{
			Step = EStep::Waiting;
			return EBeat::None;
		}
		if (Clock < Silence && !(Seen.bOnFoot && Seen.PlayerToDoor < Doorstep)) return EBeat::None;
		Step = EStep::Called;
		Clock = 0;
		return EBeat::Water;
	case EStep::Called:
		if (Clock < Patience && !(Seen.bOnFoot && (Seen.PlayerToDoor < Threshold || (Clock >= Breath && Seen.PlayerToDoor < Answer)))) return EBeat::None;
		Step = EStep::Answered;
		return EBeat::Shut;
	default: return EBeat::None;
	}
}
