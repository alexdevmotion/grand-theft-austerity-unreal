#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AusterityShots.generated.h"

class UMaterialInstanceDynamic;
class UPointLightComponent;
class UStaticMeshComponent;

/** A line of light that fades: a pulse, one pellet of a scatter, a hop of the arc. */
UCLASS(Transient, NotBlueprintable)
class AAusterityBeam : public AActor
{
	GENERATED_BODY()

public:
	AAusterityBeam();
	static void Draw(UWorld* World, const FVector& From, const FVector& To, const FLinearColor& Colour, float Width, float Seconds, bool bJagged = false);
	virtual void Tick(float Dt) override;

private:
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Pieces;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Glows;
	UPROPERTY() TObjectPtr<UPointLightComponent> Light;
	float Age = 0, Life = 0.2f;
};

/** A signal cartridge: climbs, burns out in the sky and dazzles whoever is underneath. */
UCLASS(Transient, NotBlueprintable)
class AAusterityFlare : public AActor
{
	GENERATED_BODY()

public:
	AAusterityFlare();
	static AAusterityFlare* Fire(UWorld* World, const FVector& From, const FVector& Way, AActor* By);
	virtual void Tick(float Dt) override;

private:
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Star;
	UPROPERTY() TObjectPtr<UPointLightComponent> Light;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Glow;
	TWeakObjectPtr<AActor> Shooter;
	FVector Speed = FVector::ZeroVector;
	float Age = 0;
	bool bBurst = false;
	void Burst();
};
