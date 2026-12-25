#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AusterityWeather.generated.h"

class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialParameterCollection;
class UPostProcessComponent;
class USkyAtmosphereComponent;
class USkyLightComponent;
class UStaticMeshComponent;
class UVolumetricCloudComponent;

/** Everything that makes up a sky. Presets blend by mixing two of these. */
USTRUCT(BlueprintType)
struct AUSTERITYWORLD_API FAusteritySky
{
	GENERATED_BODY()

	/** Hours. Sunrise is about 7:50 and sunset 16:40 on 22 December in București. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Hour = 13;
	/** 0 dry, 1 heavy rain. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Rain = 0;
	/** How much of the precipitation is snow. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Snowing = 0;
	/** Water on the ground, 0 to 1. Rises in rain and dries slowly. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Wetness = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Clouds = 0.35f;
	/** Fog extinction near the ground. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Haze = 0.012f;
	/** City power: street lamps, signs and most windows. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Power = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Wind = 0.3f;
	/** Exposure compensation in stops. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Exposure = 0;
};

/**
 * Sun, sky, fog, rain and power for the whole map. Owns UAusterityState::Rain and Clock.
 * Presets: dry_day, wet_dusk, night_rain, blackout, mountain_after_rain, snow.
 */
UCLASS()
class AUSTERITYWORLD_API AAusterityWeather : public AActor
{
	GENERATED_BODY()

public:
	AAusterityWeather();
	static AAusterityWeather* Get(const UObject* WorldContext);

	/** Blend to a preset over a few seconds. Returns false for an unknown name. */
	UFUNCTION(BlueprintCallable, Category = "Austerity") bool SetPreset(FName Name, float Seconds = 4);
	UFUNCTION(BlueprintCallable, Category = "Austerity") void SetHour(float Hour);
	UFUNCTION(BlueprintCallable, Category = "Austerity") void SetPower(bool bOn, float Seconds = 0.4f);
	/** Game minutes per real second. 0 stops the clock. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Austerity") float MinutesPerSecond = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Austerity") FName StartPreset = TEXT("wet_dusk");

	const FAusteritySky& Sky() const { return Now; }
	/** 0 by day, 1 when it is fully dark. */
	float Night() const { return NightNow; }
	/** 1 with the mains on, 0 in a blackout. */
	float MainsPower() const { return Now.Power * PowerScale; }

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void OnConstruction(const FTransform& Transform) override;

private:
	static const TMap<FName, FAusteritySky>& Presets();
	void Apply();
	/** Has the engine drop the light it remembers after the clock has leapt. */
	void Forget(float DeltaSeconds);
	float SeenHour = 0, OldLight = 0;
	/** sky.hour, life.blackout and city.lights. */
	void Hear(const struct FAusterityEvent& Event);
	/** Where the windows are coming back on: x, y, how many of them from 0 to 1, and the radius. Centimetres. */
	FLinearColor Relit = FLinearColor(0, 0, 0, 0);
	float RelitRate = 0;

	UPROPERTY(VisibleAnywhere) TObjectPtr<UDirectionalLightComponent> Sun;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UDirectionalLightComponent> Moon;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USkyAtmosphereComponent> Air;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USkyLightComponent> Ambient;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UExponentialHeightFogComponent> Fog;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UVolumetricCloudComponent> Cloud;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPostProcessComponent> Lens;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Drops;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> DropLook;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> CloudLook;
	UPROPERTY() TObjectPtr<UMaterialParameterCollection> Shared;

	UPROPERTY(EditAnywhere, Category = "Austerity") FAusteritySky Now;
	FAusteritySky From, To;
	float Blend = 1, BlendSeconds = 1;
	float NightNow = 0;
	/** Whose turn it is to follow the sky. */
	bool bMoonFirst = true;
	float PowerScale = 1, PowerTarget = 1, PowerRate = 2;
};
