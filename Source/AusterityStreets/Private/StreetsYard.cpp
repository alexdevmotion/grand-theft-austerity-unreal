#include "StreetsYard.h"

#include "AusterityAxes.h"
#include "AusterityData.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

AAusterityStreetsYard::AAusterityStreetsYard()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	const auto Make = [this](const TCHAR* Name) {
		UInstancedStaticMeshComponent* Component = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
		Component->SetupAttachment(RootComponent);
		Component->SetCollisionProfileName(TEXT("BlockAll"));
		return Component;
	};
	Ground = Make(TEXT("Ground"));
	Pavements = Make(TEXT("Pavements"));
	Solids = Make(TEXT("Solids"));
}

void AAusterityStreetsYard::Build(UWorld& World)
{
	AAusterityStreetsYard* Yard = World.SpawnActor<AAusterityStreetsYard>();
	Yard->Fill();
	ADirectionalLight* Sun = World.SpawnActor<ADirectionalLight>(FVector(0, 0, 10000), FRotator(-24, 38, 0));
	Sun->GetLightComponent()->SetMobility(EComponentMobility::Movable);
	Sun->GetLightComponent()->SetIntensity(5);
	ASkyLight* Sky = World.SpawnActor<ASkyLight>();
	Sky->GetLightComponent()->SetMobility(EComponentMobility::Movable);
	Sky->GetLightComponent()->SetIntensity(1.5f);
	World.SpawnActor<AExponentialHeightFog>();
}

void AAusterityStreetsYard::Fill()
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* Plain = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	const auto Dress = [&](UInstancedStaticMeshComponent* Component, float Grey) {
		Component->SetStaticMesh(Cube);
		UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Plain, this);
		Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(Grey, Grey * 0.98f, Grey * 0.95f));
		Component->SetMaterial(0, Material);
	};
	Dress(Ground, 0.045f);
	Dress(Pavements, 0.2f);
	Dress(Solids, 0.36f);
	// Several tiles, because one 5 km box is a poor thing to stand a wheel on.
	for (int32 X = -8; X < 8; ++X)
		for (int32 Y = -8; Y < 8; ++Y)
			Ground->AddInstance(FTransform(FQuat::Identity, FVector((X + 0.5) * 30000, (Y + 0.5) * 30000, -12 - 100), FVector(300, 300, 2)), true);
	// The old city's blocks, 84 m square between 16 m streets.
	for (int32 X = -4; X < 4; ++X)
		for (int32 Y = -4; Y < 4; ++Y)
			Pavements->AddInstance(FTransform(FQuat::Identity, FVector((X + 0.5) * 10000, (Y + 0.5) * 10000, -6), FVector(84, 84, 0.12)), true);
	const TSharedPtr<FJsonObject> Data = AusterityData::Load(TEXT("world/collision.json"));
	const TArray<TSharedPtr<FJsonValue>>* Fixed = nullptr;
	if (!Data || !Data->TryGetArrayField(TEXT("fixed"), Fixed)) return;
	TArray<FTransform> Places;
	for (const TSharedPtr<FJsonValue>& Value : *Fixed)
	{
		const TArray<TSharedPtr<FJsonValue>>& S = Value->AsArray();
		if (S.Num() < 7 || (S.Num() > 8 && S[8]->AsNumber() != 0)) continue;
		const auto N = [&S](int32 I) { return S[I]->AsNumber(); };
		Places.Emplace(AusterityAxes::RotationFromRef(N(6)), AusterityAxes::FromRef(N(0), N(1) + N(4) * 0.5, N(2)), AusterityAxes::SizeFromRef(N(3), N(4), N(5)) / 100);
	}
	Solids->AddInstances(Places, false, true);
}
