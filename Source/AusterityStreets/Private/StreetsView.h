#pragma once

#include "Core/Parking.h"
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
	void Show(const Streets::Traffic& Traffic, const TSet<int32>& Skip, bool bLamps);
	/** The cars at the kerb. Only called when they change. */
	void ShowParked(const std::vector<Streets::Parked>& Cars, const std::vector<int>& Which);

private:
	/** One mesh, many places. What moves also says where it was a frame ago, or it would leave a smear behind it. */
	struct FBatch
	{
		TWeakObjectPtr<UInstancedStaticMeshComponent> Component;
		TArray<FTransform> Places, Before;
		void Add(const FTransform& Place, const FTransform& Was) { Places.Add(Place), Before.Add(Was); }
	};
	/** A car now and in the last frame. */
	struct FStep
	{
		FTransform Now, Before;
	};
	struct FLens
	{
		int32 Node;
		bool bNorthSouth;
		FTransform Place[3];
	};

	/** Everything one set of vehicles is drawn with. Styles without a mesh are made of boxes. */
	struct FFleet
	{
		TMap<int32, FBatch> Styles;
		TArray<FBatch> Paints;
		FBatch Cabins, Wheels;
	};
	FFleet Moving, Still;
	FBatch BrakeLamps, HeadLamps;
	FBatch Lights[3];
	TArray<FLens> Lenses;
	TArray<uint8> LensShown;
	/** Where every slot of the traffic was drawn last. */
	TArray<FTransform> Last;

	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Components;

	UInstancedStaticMeshComponent* AddComponent(UStaticMesh* Mesh, UMaterialInterface* Material, float CullDistance, bool bMoves = true);
	UMaterialInterface* Colour(const FLinearColor& Tint, float Glow = 0);
	void SetupFleet(FFleet& Fleet, bool bMoves);
	static void Flush(FBatch& Batch);
	static void Flush(FFleet& Fleet);
	static void Add(FFleet& Fleet, const Streets::Shape& Shape, uint32 Paint, double Wheel, const FStep& Car);
	void ShowLights(const Streets::Traffic& Traffic);
};
