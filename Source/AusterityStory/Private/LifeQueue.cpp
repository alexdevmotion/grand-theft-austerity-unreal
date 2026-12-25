#include "LifeQueue.h"

#include "StoryJson.h"

FLifeQueue::FLifeQueue(bool bInFruit) : bFruit(bInFruit) { Ahead = Seats(); }

void FLifeQueue::Reset(int32 Shifts, bool bStocked)
{
	Cycle = Shifts;
	Ahead = Seats();
	Status = bStocked ? EStatus::Idle : EStatus::Closed;
	Clock = 0;
	Left = Grace;
}

bool FLifeQueue::Join()
{
	if (Status == EStatus::Closed || Status == EStatus::Waiting) return false;
	if (Status == EStatus::Idle) Exchange++;
	Status = EStatus::Waiting;
	return true;
}

void FLifeQueue::Leave()
{
	if (Status == EStatus::Waiting) Status = EStatus::Held;
}

void FLifeQueue::Cancel()
{
	if (IsActive()) Reset(Cycle, true);
}

void FLifeQueue::Close() { Status = EStatus::Closed; }

FLifeQueue::EEvent FLifeQueue::Tick(double Seconds)
{
	if (!IsActive()) return EEvent::None;
	if (Ahead > 0)
	{
		Clock += Seconds;
		if (Clock < Layout().Serve) return EEvent::None;
		Clock = 0;
		return --Ahead ? EEvent::Forward : EEvent::YourTurn;
	}
	if (Status == EStatus::Held && (Left -= Seconds) <= 0)
	{
		Reset(Cycle, true);
		return EEvent::Lost;
	}
	return EEvent::None;
}

TSharedPtr<FJsonObject> FLifeQueue::Save() const
{
	if (!IsActive()) return nullptr;
	return StoryJson::Make({ { TEXT("held"), Status == EStatus::Held }, { TEXT("ahead"), Ahead }, { TEXT("clock"), Clock }, { TEXT("left"), Left }, { TEXT("cycle"), Cycle } });
}

/** A ticket from before the last delivery is worth nothing. */
void FLifeQueue::Load(const FJsonObject& Saved, int32 Shifts)
{
	using namespace StoryJson;
	const double At = Number(Saved, TEXT("ahead"), -1), Time = Number(Saved, TEXT("clock"), -1), Rest = Number(Saved, TEXT("left"), -1);
	if (Status == EStatus::Closed || Number(Saved, TEXT("cycle"), -1) != Shifts || At < 0 || At > Seats() || Time < 0 || Time >= Layout().Serve || Rest <= 0 || Rest > Grace) return;
	Ahead = At;
	Clock = Time;
	Left = Rest;
	Status = Flag(Saved, TEXT("held")) ? EStatus::Held : EStatus::Waiting;
}
