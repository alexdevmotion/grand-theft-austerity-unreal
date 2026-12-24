#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "StreetsYard.generated.h"

class UInstancedStaticMeshComponent;

/** A grey-box București made of Data/world/collision.json, for street tests that must not wait for the real map. Run any map with -StreetsYard. */
UCLASS(NotPlaceable, Transient)
class AAusterityStreetsYard : public AActor
{
	GENERATED_BODY()

public:
	AAusterityStreetsYard();
	static void Build(UWorld& World);

private:
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Ground;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Pavements;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Solids;
	void Fill();
};
