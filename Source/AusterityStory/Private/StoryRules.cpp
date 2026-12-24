#include "StoryRules.h"

#include "AusterityLog.h"
#include "StoryJson.h"
#include "StoryScript.h"

namespace
{
	const TCHAR* const Supplies[] = { TEXT(""), TEXT("block"), TEXT("city") };

	void Take(TArray<AusEvent>& Into, const AusEvents& From)
	{
		for (uint32 I = 0; I < From.count; I++) Into.Add(From.items[I]);
	}
}

FStoryRules::FStoryRules()
{
	Reset();
	aus_story_world_init(&World);
	World.health = 100;
}

void FStoryRules::Reset()
{
	aus_story_init(&State);
	Owed = 0;
}

TArray<AusEvent> FStoryRules::Act(uint32 Action, int32 Arg, double Value)
{
	AusEvents Events;
	aus_events_init(&Events);
	TArray<AusEvent> Out;
	const int32 Result = aus_story_act(&State, &World, Action, Arg, Value, &Events);
	if (Result == AUS_OK) Take(Out, Events);
	else UE_LOG(LogAusterity, Error, TEXT("Story action %u was refused: %d %hs"), Action, Result, aus_rt_last_trap_msg());
	return Out;
}

TArray<AusEvent> FStoryRules::Step(double Seconds)
{
	TArray<AusEvent> Out;
	constexpr double Tick = 1.0 / AUS_RULES_HZ;
	// A long hitch must not skip a scene.
	Owed = FMath::Min(Owed + FMath::Max(0.0, Seconds), 0.25);
	while (Owed >= Tick)
	{
		Owed -= Tick;
		AusEvents Events;
		aus_events_init(&Events);
		if (aus_story_step(&State, &World, &Events, Tick) != AUS_OK)
		{
			UE_LOG(LogAusterity, Error, TEXT("Story step was refused: %hs"), aus_rt_last_trap_msg());
			break;
		}
		Take(Out, Events);
		// Let the level answer before time moves on.
		if (Events.count) break;
	}
	return Out;
}

AusStoryView FStoryRules::View() const
{
	AusStoryView View;
	FMemory::Memzero(View);
	View.size = sizeof(View);
	View.version = AUS_ABI_VERSION;
	View.progress = -1;
	aus_story_view(&State, &World, &View);
	return View;
}

TSharedRef<FJsonObject> FStoryRules::Save() const
{
	return StoryJson::Make({
		{ TEXT("stage"), FStoryScript::StageName(State.stage) },
		{ TEXT("supply"), Supplies[FMath::Min(State.supply, 2u)] },
		{ TEXT("upstairs"), State.upstairs == 1 },
		{ TEXT("relays"), State.relays },
		{ TEXT("cuts"), State.cuts },
		{ TEXT("fines"), State.fines },
		{ TEXT("signal"), State.signal },
		{ TEXT("clock"), State.clock },
		{ TEXT("noticed"), State.accounts_shown == 1 },
	});
}

void FStoryRules::Load(const FJsonObject& Saved)
{
	Reset();
	const int32 Stage = FStoryScript::StageOf(FName(StoryJson::String(Saved, TEXT("stage"))));
	if (Stage == INDEX_NONE) return;
	const auto Count = [&Saved](const TCHAR* Field) {
		return uint32(FMath::Clamp(StoryJson::Number(Saved, Field), 0.0, 1e6));
	};
	State.stage = Stage;
	const FString Supply = StoryJson::String(Saved, TEXT("supply"));
	State.supply = Supply == Supplies[1] ? AUS_SUPPLY_BLOCK : Supply == Supplies[2] ? AUS_SUPPLY_CITY : AUS_SUPPLY_NONE;
	State.upstairs = StoryJson::Flag(Saved, TEXT("upstairs")) ? 1 : 0;
	State.relays = Count(TEXT("relays"));
	State.cuts = Count(TEXT("cuts"));
	State.fines = Count(TEXT("fines"));
	State.signal = StoryJson::Number(Saved, TEXT("signal"));
	State.clock = StoryJson::Number(Saved, TEXT("clock"), -1);
	aus_story_restore(&State);
	// Quitting during Mama's call must not lose the final notice.
	if (State.stage == AUS_STAGE_FREE && !StoryJson::Flag(Saved, TEXT("noticed"), true)) State.accounts_shown = 0;
}
