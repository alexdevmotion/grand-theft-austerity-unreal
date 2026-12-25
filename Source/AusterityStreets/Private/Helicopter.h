#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Helicopter.generated.h"

class UPointLightComponent;
class USpotLightComponent;
class UStaticMeshComponent;

namespace Streets { struct Helicopter; }

/** The air inspectorate's machine: two engines, two rotors and a searchlight on the suspect. */
UCLASS(NotPlaceable, Transient)
class AAusterityHelicopter : public AActor
{
	GENERATED_BODY()

public:
	AAusterityHelicopter();
	virtual void BeginPlay() override;
	void Show(const Streets::Helicopter& Air, double Dt);

private:
	UPROPERTY() TObjectPtr<USceneComponent> Hull;
	UPROPERTY() TObjectPtr<USceneComponent> Rotor;
	UPROPERTY() TObjectPtr<USceneComponent> Tail;
	UPROPERTY() TObjectPtr<USpotLightComponent> Search;
	UPROPERTY() TObjectPtr<UPointLightComponent> Beacon;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Beam;
	/** The haze of the main rotor. */
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Disc;
	double Spin = 0, Clock = 0;

	/** Adds one of our own meshes, if the content has been built. */
	bool Built(USceneComponent* Parent, const TCHAR* Name);
	UStaticMeshComponent* Part(USceneComponent* Parent, const TCHAR* Shape, const FVector& At, const FRotator& Turn, const FVector& Size, const FLinearColor& Colour, float Rough = 0.5f);
};
