#include "Helicopter.h"

#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/Militia.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "StreetCar.h"

AAusterityHelicopter::AAusterityHelicopter()
{
	PrimaryActorTick.bCanEverTick = false;
	Hull = CreateDefaultSubobject<USceneComponent>(TEXT("Hull"));
	RootComponent = Hull;
	Rotor = CreateDefaultSubobject<USceneComponent>(TEXT("Rotor"));
	Rotor->SetupAttachment(Hull);
	Rotor->SetRelativeLocation(FVector(0, 0, 178));
	Tail = CreateDefaultSubobject<USceneComponent>(TEXT("Tail"));
	Tail->SetupAttachment(Hull);
	Tail->SetRelativeLocation(FVector(-640, -24, 60));
	Search = CreateDefaultSubobject<USpotLightComponent>(TEXT("Search"));
	Search->SetupAttachment(Hull);
	Search->SetRelativeLocation(FVector(120, 0, -75));
	Search->SetIntensityUnits(ELightUnits::Candelas);
	Search->SetIntensity(260000);
	Search->SetOuterConeAngle(8.5f);
	Search->SetInnerConeAngle(5.5f);
	Search->SetAttenuationRadius(9000);
	Search->SetLightColor(FLinearColor(0.86f, 0.93f, 1));
	Search->SetVolumetricScatteringIntensity(4);
	Beacon = CreateDefaultSubobject<UPointLightComponent>(TEXT("Beacon"));
	Beacon->SetupAttachment(Hull);
	Beacon->SetRelativeLocation(FVector(-40, 0, -85));
	Beacon->SetLightColor(FLinearColor(1, 0.05f, 0.03f));
	Beacon->SetAttenuationRadius(1500);
	Beacon->SetCastShadows(false);
	Tags.Add(TEXT("Audio:helicopter"));
}

UStaticMeshComponent* AAusterityHelicopter::Part(USceneComponent* Parent, const TCHAR* Shape, const FVector& At, const FRotator& Turn, const FVector& Size, const FLinearColor& Colour, float Rough)
{
	UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(this);
	Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Shape, Shape)));
	Mesh->SetupAttachment(Parent);
	Mesh->SetRelativeLocationAndRotation(At, Turn);
	Mesh->SetRelativeScale3D(Size / 100);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	UMaterialInstanceDynamic* Paint = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")), this);
	Paint->SetVectorParameterValue(TEXT("Color"), Colour);
	Paint->SetScalarParameterValue(TEXT("Roughness"), Rough);
	Mesh->SetMaterial(0, Paint);
	Mesh->RegisterComponent();
	return Mesh;
}

void AAusterityHelicopter::BeginPlay()
{
	Super::BeginPlay();
	const FLinearColor Blue(0.02f, 0.05f, 0.14f), White(0.75f, 0.76f, 0.75f), Glass(0.02f, 0.03f, 0.035f), Steel(0.12f, 0.12f, 0.12f);
	Part(Hull, TEXT("Sphere"), FVector(55, 0, 25), FRotator::ZeroRotator, FVector(260, 180, 190), Glass, 0.08f);
	Part(Hull, TEXT("Sphere"), FVector(-45, 0, 20), FRotator::ZeroRotator, FVector(290, 186, 200), Blue);
	Part(Hull, TEXT("Cube"), FVector(-40, 0, 8), FRotator::ZeroRotator, FVector(190, 187, 24), White);
	Part(Hull, TEXT("Cylinder"), FVector(-90, 0, 130), FRotator(90, 0, 0), FVector(70, 70, 150), Steel);
	Part(Hull, TEXT("Cylinder"), FVector(0, 0, 150), FRotator::ZeroRotator, FVector(24, 24, 70), Steel);
	// The open lattice of the tail boom.
	for (const double Side : { -1.0, 0.0, 1.0 })
		Part(Hull, TEXT("Cylinder"), FVector(-390, Side * 16, Side == 0 ? 78 : 34), FRotator(88, 0, 0), FVector(7, 7, 540), Side == 0 ? Blue : White);
	for (int32 I = 0; I < 6; ++I)
		for (const double Side : { -1.0, 1.0 })
			Part(Hull, TEXT("Cylinder"), FVector(-190 - I * 80, Side * 8, 55), FRotator(I % 2 ? 32 : -32, 0, Side * 20), FVector(4, 4, 58), White);
	Part(Hull, TEXT("Cube"), FVector(-650, 0, 55), FRotator(18, 0, 0), FVector(50, 5, 110), Blue);
	for (const double Side : { -1.0, 1.0 })
	{
		Part(Hull, TEXT("Cylinder"), FVector(10, Side * 105, -108), FRotator(90, 0, 0), FVector(7, 7, 330), Steel);
		for (const double Along : { -70.0, 90.0 }) Part(Hull, TEXT("Cylinder"), FVector(Along, Side * 88, -76), FRotator(0, 0, Side * 28), FVector(6, 6, 76), Steel);
	}
	for (int32 I = 0; I < 3; ++I)
	{
		USceneComponent* Hub = NewObject<USceneComponent>(this);
		Hub->SetupAttachment(Rotor);
		Hub->SetRelativeRotation(FRotator(0, I * 120, 0));
		Hub->RegisterComponent();
		Part(Hub, TEXT("Cube"), FVector(275, 0, 0), FRotator::ZeroRotator, FVector(530, 30, 3), Steel);
	}
	for (int32 I = 0; I < 2; ++I) Part(Tail, TEXT("Cube"), FVector::ZeroVector, FRotator(I * 90, 0, 0), FVector(180, 3, 12), Steel);
	// Where the volumetric fog is off, a faint cone still shows the beam.
	UMaterialInterface* Haze = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Streets/M_StreetBeam"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (Haze)
	{
		Beam = Part(Hull, TEXT("Cone"), FVector::ZeroVector, FRotator::ZeroRotator, FVector(100), White);
		Beam->SetMaterial(0, Haze);
		Beam->SetCastShadow(false);
		Beam->SetAbsolute(true, true, true);
	}
}

void AAusterityHelicopter::Show(const Streets::Helicopter& Air, double Dt)
{
	Clock += Dt;
	Spin = FMath::Fmod(Spin + Dt * 1950, 360.0);
	SetActorLocationAndRotation(StreetUnits::To(Air.pose.at), FRotator(FMath::RadiansToDegrees(Air.pitch), FMath::RadiansToDegrees(Air.pose.yaw), FMath::RadiansToDegrees(Air.bank)));
	Rotor->SetRelativeRotation(FRotator(0, Spin, 0));
	Tail->SetRelativeRotation(FRotator(FMath::Fmod(Spin * 5.3, 360.0), 0, 0));
	const FVector From = Search->GetComponentLocation(), To = StreetUnits::To(Air.light);
	Search->SetWorldRotation((To - From).Rotation());
	Beacon->SetIntensity(FMath::Fmod(Clock, 1.1) < 0.09 ? 60000 : 0);
	if (Beam)
	{
		const double Length = FVector::Dist(From, To);
		Beam->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ((From - To).GetSafeNormal()).ToQuat(), (From + To) * 0.5, FVector(Length * 0.0025, Length * 0.0025, Length / 100)));
	}
}
