#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AusterityCarMirrors.generated.h"

class AAusterityCar;
class UProceduralMeshComponent;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;

/**
 * Mirrors that show the road behind. One small camera serves them in turn, a picture a frame,
 * and only while the player sits in the car.
 */
UCLASS()
class UAusterityCarMirrors : public UActorComponent
{
	GENERATED_BODY()

public:
	UAusterityCarMirrors();
	void Animate(AAusterityCar& Car, float Dt);
	/** The car changed its body. */
	void Forget();

private:
	struct FGlass
	{
		FName Broken;
		FTransform Lens;
		float FieldOfView = 40;
		bool bInterior = false;
	};
	TArray<FGlass> Glasses;
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> Panes;
	UPROPERTY(Transient) TArray<TObjectPtr<UTextureRenderTarget2D>> Images;
	UPROPERTY(Transient) TObjectPtr<USceneCaptureComponent2D> Eye;
	int32 Turn = 0;
	bool bMade = false;
	bool bShown = false;

	void Make(AAusterityCar& Car);
};
