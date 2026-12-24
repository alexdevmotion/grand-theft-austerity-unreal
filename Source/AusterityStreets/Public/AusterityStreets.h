#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Templates/PimplPtr.h"
#include "AusterityStreets.generated.h"

struct FAusterityEvent;
struct FStreets;
class FStreetsCheck;

/** Traffic, trams, lights and the Miliția. One per world. Starts by itself when the world has Data/world/roads.json. */
UCLASS()
class AUSTERITYSTREETS_API UAusterityStreets : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UAusterityStreets* Get(const UObject* WorldContext);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& World) override;
	virtual void Deinitialize() override;
	virtual void Tick(float Dt) override;
	virtual TStatId GetStatId() const override;

	/** 2039 or 1989: decides which cars are about. Clears the streets when it changes. */
	UFUNCTION(BlueprintCallable, Category = "Austerity") void SetYear(int32 Year);
	/** The power goes: lights and trams stop, junctions become give way. */
	UFUNCTION(BlueprintCallable, Category = "Austerity") void SetBlackout(bool bOut);
	UFUNCTION(BlueprintPure, Category = "Austerity") bool IsBlackout() const;
	/** Empty the road around a place, for a cutscene or a mission car. */
	UFUNCTION(BlueprintCallable, Category = "Austerity") void ClearRoad(const FVector& Where, float RadiusCm);
	/** Turn ambient traffic on or off, for a rally or a test. */
	UFUNCTION(BlueprintCallable, Category = "Austerity") void SetTraffic(bool bOn);
	/** 0 none, 1 green, 2 amber, 3 red for someone at this place heading this way. */
	UFUNCTION(BlueprintPure, Category = "Austerity") int32 LightAhead(const FVector& Where, float YawDegrees) const;

	FStreets* Streets() const { return Impl.Get(); }

private:
	TPimplPtr<FStreets> Impl;
	TPimplPtr<FStreetsCheck> Check;
	bool bRunning = false;

	void Start();
};
