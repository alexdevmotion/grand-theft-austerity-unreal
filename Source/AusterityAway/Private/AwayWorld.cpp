#include "AwayWorld.h"

#include "AwayBoard.h"
#include "AwayMetro.h"
#include "Engine/World.h"

bool UAusterityAwayWorld::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return Super::ShouldCreateSubsystem(Outer) && World && World->IsGameWorld();
}

void UAusterityAwayWorld::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	if (!World.GetMapName().Contains(TEXT("Romania"))) return;
	Metro = World.SpawnActor<AAusterityMetro>();
}

void UAusterityAwayWorld::Deinitialize()
{
	AwayBoard::Close(GetWorld());
	Super::Deinitialize();
}
