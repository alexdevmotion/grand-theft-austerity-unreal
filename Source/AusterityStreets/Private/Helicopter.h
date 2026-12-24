#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Helicopter.generated.h"

class UPointLightComponent;
class USpotLightComponent;
class UStaticMeshComponent;

namespace Streets { struct Helicopter; }

/** The Alouette of the Miliția: a glass nose, an open tail, two rotors and a searchlight on the suspect. */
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
	double Spin = 0, Clock = 0;

	UStaticMeshComponent* Part(USceneComponent* Parent, const TCHAR* Shape, const FVector& At, const FRotator& Turn, const FVector& Size, const FLinearColor& Colour, float Rough = 0.5f);
};
