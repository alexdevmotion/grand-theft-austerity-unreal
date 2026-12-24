#pragma once

#include "Core/Traffic.h"
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "StreetsView.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;

/** Everything on the road that is too far away to need physics, drawn as instances, plus the lit lens of each traffic light. */
UCLASS(NotPlaceable, Transient)
class AAusterityStreetsView : public AActor
{
	GENERATED_BODY()

public:
	AAusterityStreetsView();

	void Setup(const Streets::Traffic& Traffic);
	/** `Skip` marks slots that a real car stands in for. */
	void Show(const Streets::Traffic& Traffic, const TSet<int32>& Skip);

private:
	/** One mesh, many places. */
	struct FBatch
	{
		TWeakObjectPtr<UInstancedStaticMeshComponent> Component;
		TArray<FTransform> Places;
	};
	struct FLens
	{
		int32 Node;
		bool bNorthSouth;
		FTransform Place[3];
	};

	TArray<FBatch> Paints;
	FBatch Cabins, Wheels, Trams, BrakeLamps, HeadLamps;
	FBatch Lights[3];
	TArray<FLens> Lenses;
	TArray<uint8> LensShown;
	bool bLensesReady = false;

	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Components;

	UInstancedStaticMeshComponent* AddComponent(UStaticMesh* Mesh, UMaterialInterface* Material, float CullDistance);
	UMaterialInterface* Colour(const FLinearColor& Tint, float Glow = 0);
	static void Flush(FBatch& Batch);
	void ShowLights(const Streets::Traffic& Traffic);
};
