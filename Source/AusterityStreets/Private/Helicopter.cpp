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
	Rotor->SetRelativeLocation(FVector(-5, 0, 214));
	Tail = CreateDefaultSubobject<USceneComponent>(TEXT("Tail"));
	Tail->SetupAttachment(Hull);
	Tail->SetRelativeLocation(FVector(-834, -34, 158));
	Search = CreateDefaultSubobject<USpotLightComponent>(TEXT("Search"));
	Search->SetupAttachment(Hull);
	Search->SetRelativeLocation(FVector(262, 0, -145));
	Search->SetIntensityUnits(ELightUnits::Candelas);
	// About 12 lux on the road: a pool of light at dusk, all there is to see by at night and nothing at noon.
	Search->SetIntensity(42000);
	Search->SetOuterConeAngle(8.5f);
	Search->SetInnerConeAngle(5.5f);
	Search->SetAttenuationRadius(9000);
	Search->SetLightColor(FLinearColor(0.86f, 0.93f, 1));
	Search->SetVolumetricScatteringIntensity(2.2f);
	Beacon = CreateDefaultSubobject<UPointLightComponent>(TEXT("Beacon"));
	Beacon->SetupAttachment(Hull);
	Beacon->SetRelativeLocation(FVector(-874, 0, 304));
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

bool AAusterityHelicopter::Built(USceneComponent* Parent, const TCHAR* Name)
{
	UStaticMesh* Found = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Streets/%s.%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Found) return false;
	UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(this);
	Mesh->SetStaticMesh(Found);
	Mesh->SetupAttachment(Parent);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->RegisterComponent();
	return true;
}

void AAusterityHelicopter::BeginPlay()
{
	Super::BeginPlay();
	const FLinearColor Olive(0.061f, 0.087f, 0.073f), Dark(0.02f, 0.02f, 0.02f);
	if (Built(Hull, TEXT("SM_Helicopter")) && Built(Rotor, TEXT("SM_Rotor")) && Built(Tail, TEXT("SM_TailRotor"))) Disc = Part(Rotor, TEXT("Cylinder"), FVector(0, 0, 2), FRotator::ZeroRotator, FVector(1310, 1310, 0.4), Dark);
	else
	{
		// Without Tools/unreal/build_streets.py there is a sign that something is up there.
		Part(Hull, TEXT("Sphere"), FVector(80, 0, 2), FRotator::ZeroRotator, FVector(560, 236, 224), Olive);
		Part(Hull, TEXT("Cylinder"), FVector(-540, 0, 75), FRotator(84, 0, 0), FVector(50, 50, 640), Olive);
		Part(Hull, TEXT("Cube"), FVector(-840, 0, 170), FRotator(16, 0, 0), FVector(80, 13, 230), Olive);
		for (int32 I = 0; I < 2; ++I) Part(Rotor, TEXT("Cube"), FVector::ZeroVector, FRotator(0, I * 90, 0), FVector(1320, 30, 3), Dark);
	}
	if (Disc)
	{
		// Fast blades are a grey haze.
		if (UMaterialInterface* Blur = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Streets/M_StreetBlur.M_StreetBlur"), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			Disc->SetMaterial(0, Blur);
			Disc->SetCastShadow(false);
		}
		else Disc->SetVisibility(false);
	}
	// Where the volumetric fog is off, a faint cone still shows the beam.
	UMaterialInterface* Haze = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Streets/M_StreetBeam"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (Haze)
	{
		Beam = Part(Hull, TEXT("Cone"), FVector::ZeroVector, FRotator::ZeroRotator, FVector(100), FLinearColor::White);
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
