#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AwayWorld.generated.h"

/** Puts the metro, the mountain and the seaside into the country when it opens. */
UCLASS()
class UAusterityAwayWorld : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& World) override;
	virtual void Deinitialize() override;

	UPROPERTY() TObjectPtr<class AAusterityMetro> Metro;
	UPROPERTY() TObjectPtr<class AAusterityMountain> Mountain;
	UPROPERTY() TObjectPtr<class AAusterityCoast> Coast;
};
