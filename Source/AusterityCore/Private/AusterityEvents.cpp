#include "AusterityEvents.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"

UAusterityEvents* UAusterityEvents::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UAusterityEvents>() : nullptr;
}

void UAusterityEvents::Send(const UObject* WorldContext, const FAusterityEvent& Event)
{
	if (UAusterityEvents* Events = Get(WorldContext)) Events->Broadcast(Event);
}

void UAusterityEvents::Send(const UObject* WorldContext, FName Name, FName Id, double Value, const FVector& Location,
	AActor* Source, AActor* Target)
{
	FAusterityEvent Event;
	Event.Name = Name;
	Event.Id = Id;
	Event.Value = Value;
	Event.Location = Location;
	Event.Source = Source;
	Event.Target = Target;
	Send(WorldContext, Event);
}

void UAusterityEvents::Broadcast(const FAusterityEvent& Event)
{
	// Listeners may subscribe while we broadcast, so call a copy.
	if (const FAusterityEventNative* Found = Named.Find(Event.Name))
	{
		const FAusterityEventNative Listeners = *Found;
		Listeners.Broadcast(Event);
	}
	if (const FAusterityEventNative* Found = Named.Find(NAME_None))
	{
		const FAusterityEventNative Listeners = *Found;
		Listeners.Broadcast(Event);
	}
	OnAnyEvent.Broadcast(Event);
}
