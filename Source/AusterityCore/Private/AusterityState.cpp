#include "AusterityState.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"

UAusterityState* UAusterityState::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UAusterityState>() : nullptr;
}

void UAusterityState::SetObjective(const FAusterityObjective& Next)
{
	CurrentObjective = Next;
	OnObjective.Broadcast(CurrentObjective);
}

void UAusterityState::Say(const FAusterityLine& Line)
{
	OnLine.Broadcast(Line);
}

void UAusterityState::Say(const UObject* Context, FName CueId, const FString& SpeakerAndText, int32 Priority)
{
	FAusterityLine Line;
	Line.CueId = CueId;
	Line.Priority = Priority;
	if (!SpeakerAndText.Split(TEXT("|"), &Line.Speaker, &Line.Text)) Line.Text = SpeakerAndText;
	Say(Line);
}

void UAusterityState::SetHeat(int32 Stars)
{
	const int32 Next = FMath::Clamp(Stars, 0, 5);
	if (Next == Heat) return;
	Heat = Next;
	if (Heat == 0) bSearching = false;
	OnStars.Broadcast(Heat, bSearching);
}

void UAusterityState::AddHeat(int32 Stars)
{
	SetHeat(Heat + Stars);
}

void UAusterityState::SetSearching(bool bNext)
{
	bNext = bNext && Heat > 0;
	if (bNext == bSearching) return;
	bSearching = bNext;
	OnStars.Broadcast(Heat, bSearching);
}

void UAusterityState::AddMoney(int32 Delta, const FString& Reason)
{
	Lei = FMath::Max(0, Lei + Delta);
	OnMoney.Broadcast(Lei, Delta, Reason);
}

void UAusterityState::SetMoney(int32 Next)
{
	Lei = FMath::Max(0, Next);
	OnMoney.Broadcast(Lei, 0, FString());
}

void UAusterityState::OpenPanel(FName Panel, const FString& ModelJson, FAusterityPanelResult Done)
{
	ActivePanel = Panel;
	PanelDone = MoveTemp(Done);
	OnPanel.Broadcast(Panel, ModelJson);
}

void UAusterityState::SendPanelAction(const FString& ActionJson)
{
	if (HasPanel()) OnPanelAction.Broadcast(ActivePanel, ActionJson);
}

void UAusterityState::UpdatePanel(const FString& ModelJson)
{
	if (HasPanel()) OnPanelUpdated.Broadcast(ActivePanel, ModelJson);
}

void UAusterityState::ClosePanel(const FString& ResultJson)
{
	if (ActivePanel.IsNone()) return;
	const FName Closed = ActivePanel;
	ActivePanel = NAME_None;
	OnPanelClosed.Broadcast(Closed, ResultJson);
	// The callback may open the next panel.
	const FAusterityPanelResult Done = MoveTemp(PanelDone);
	PanelDone.Unbind();
	Done.ExecuteIfBound(ResultJson);
}
