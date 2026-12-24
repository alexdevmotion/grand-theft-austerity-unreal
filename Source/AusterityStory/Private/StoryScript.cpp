#include "StoryScript.h"

#include "AusterityData.h"
#include "StoryJson.h"
#include <austerity_sim.h>

namespace
{
	const TCHAR* const Names[AUS_STAGE_COUNT] = { TEXT("brief"), TEXT("meter"), TEXT("load"), TEXT("escape"), TEXT("alex"),
		TEXT("nicu"), TEXT("evade"), TEXT("petition"), TEXT("tower"), TEXT("hold"), TEXT("gate"), TEXT("lift"), TEXT("desk"),
		TEXT("free") };

	FAusterityLine ReadLine(const TSharedPtr<FJsonObject>& Json)
	{
		FAusterityLine Line;
		if (!Json) return Line;
		const FString Cue = StoryJson::String(*Json, TEXT("cue"));
		if (!Cue.IsEmpty()) Line.CueId = FName(Cue);
		Line.Speaker = StoryJson::String(*Json, TEXT("speaker"));
		Line.Text = StoryJson::String(*Json, TEXT("text"));
		Line.English = StoryJson::String(*Json, TEXT("english"));
		Line.Priority = 100;
		return Line;
	}

	FStoryBeat ReadBeat(const TSharedPtr<FJsonObject>& Json)
	{
		FStoryBeat Beat;
		if (!Json) return Beat;
		Beat.Id = FName(StoryJson::String(*Json, TEXT("id"), TEXT("free")));
		Beat.Act = FMath::RoundToInt32(StoryJson::Number(*Json, TEXT("act"), 4));
		Beat.Title = StoryJson::String(*Json, TEXT("title"));
		Beat.Hint = StoryJson::String(*Json, TEXT("hint"));
		Beat.Verb = StoryJson::String(*Json, TEXT("verb"));
		Beat.Line = ReadLine(StoryJson::Child(*Json, TEXT("line")));
		if (const TSharedPtr<FJsonObject> Pay = StoryJson::Child(*Json, TEXT("pay")))
			Beat.Payer = StoryJson::String(*Pay, TEXT("label"));
		return Beat;
	}
}

const FStoryScript& FStoryScript::Get()
{
	static const FStoryScript Script;
	return Script;
}

FStoryScript::FStoryScript()
{
	Root = AusterityData::Load(TEXT("story/campaign.json"));
	if (!Root) Root = MakeShared<FJsonObject>();
	Root->TryGetStringArrayField(TEXT("acts"), Acts);
	for (const TSharedPtr<FJsonObject>& Stage : StoryJson::Children(*Root, TEXT("stages"))) Beats.Add(ReadBeat(Stage));
	// A missing file must not crash a stage lookup.
	for (int32 I = Beats.Num(); I < int32(AUS_STAGE_COUNT); I++) Beats.AddDefaulted_GetRef().Id = Names[I];
	Block = ReadBeat(StoryJson::Child(*Root, TEXT("blockEnding")));
	for (const TSharedPtr<FJsonObject>& Cut : StoryJson::Children(*Root, TEXT("onAir")))
		OnAir.Add(ReadLine(StoryJson::Child(*Cut, TEXT("line"))));
	for (const TSharedPtr<FJsonObject>& Report : StoryJson::Children(*Root, TEXT("heat")))
	{
		Heat.Add(ReadLine(Report));
		Heat.Last().Priority = 60;
	}
	Retry = ReadLine(StoryJson::Child(*Root, TEXT("retry")));
	Shared = ReadLine(StoryJson::Child(*Root, TEXT("shared")));
	if (const TSharedPtr<FJsonObject> Coda = StoryJson::Child(*Root, TEXT("coda")))
	{
		Water = ReadLine(StoryJson::Child(*Coda, TEXT("water")));
		Shut = ReadLine(StoryJson::Child(*Coda, TEXT("shut")));
	}
	if (const TSharedPtr<FJsonObject> Numbers = StoryJson::Child(*Root, TEXT("numbers")))
		StartingLei = FMath::RoundToInt32(StoryJson::Number(*Numbers, TEXT("startingLei"), StartingLei));
}

const FStoryBeat& FStoryScript::Beat(uint32 Stage, uint32 Supply) const
{
	return Stage == AUS_STAGE_FREE && Supply == AUS_SUPPLY_BLOCK ? Block : Beats[FMath::Min(Stage, AUS_STAGE_FREE)];
}

int32 FStoryScript::StageOf(FName Id)
{
	// The original renamed this stage once and kept old saves working.
	if (Id == TEXT("server")) return AUS_STAGE_METER;
	for (uint32 I = 0; I < AUS_STAGE_COUNT; I++)
		if (Id == Names[I]) return I;
	return INDEX_NONE;
}

FName FStoryScript::StageName(uint32 Stage) { return Names[FMath::Min(Stage, AUS_STAGE_FREE)]; }
