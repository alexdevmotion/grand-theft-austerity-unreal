#include "Tracer.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

void AAusterityTracer::Draw(UWorld* World, const FVector& From, const FVector& To, const FLinearColor& Colour, float Seconds)
{
	AAusterityTracer* Shot = World->SpawnActor<AAusterityTracer>();
	if (!Shot) return;
	const FVector Way = To - From;
	UStaticMeshComponent* Streak = NewObject<UStaticMeshComponent>(Shot);
	Shot->SetRootComponent(Streak);
	Streak->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
	Streak->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Streak->SetCastShadow(false);
	UMaterialInterface* Glow = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Streets/M_StreetLamp"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Glow) Glow = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	UMaterialInstanceDynamic* Paint = UMaterialInstanceDynamic::Create(Glow, Shot);
	Paint->SetVectorParameterValue(TEXT("Color"), Colour);
	Paint->SetScalarParameterValue(TEXT("Glow"), 12);
	Streak->SetMaterial(0, Paint);
	Streak->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(Way.GetSafeNormal()).ToQuat(), From + Way * 0.5, FVector(0.018, 0.018, Way.Size() / 100)));
	Streak->RegisterComponent();
	UPointLightComponent* Flash = NewObject<UPointLightComponent>(Shot);
	Flash->SetWorldLocation(From);
	Flash->SetLightColor(Colour);
	Flash->SetIntensity(9000);
	Flash->SetAttenuationRadius(900);
	Flash->SetCastShadows(false);
	Flash->RegisterComponent();
	Shot->SetLifeSpan(Seconds);
}
