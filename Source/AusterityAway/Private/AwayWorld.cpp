#include "AwayWorld.h"

#include "AwayBoard.h"
#include "AwayCoast.h"
#include "AwayMetro.h"
#include "AwayMountain.h"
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
	Mountain = World.SpawnActor<AAusterityMountain>();
	Coast = World.SpawnActor<AAusterityCoast>();
}

void UAusterityAwayWorld::Deinitialize()
{
	AwayBoard::Close(GetWorld());
	Super::Deinitialize();
}
