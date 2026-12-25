#include "AusterityShots.h"

#include "AusterityEvents.h"
#include "AusterityInterfaces.h"
#include "AusterityPerson.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AusterityShots)

namespace
{
	const FLinearColor FlareColour(1, 0.14f, 0.085f);

	UMaterialInstanceDynamic* Shine(UStaticMeshComponent* Part, const TCHAR* Shape, const FLinearColor& Colour)
	{
		Part->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, Shape));
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
		UMaterialInterface* Glow = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/People/Materials/M_Person_Glow.M_Person_Glow"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		UMaterialInstanceDynamic* Made = Glow ? Part->CreateDynamicMaterialInstance(0, Glow) : nullptr;
		if (Made) Made->SetVectorParameterValue(TEXT("Colour"), Colour);
		return Made;
	}
}

AAusterityBeam::AAusterityBeam()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(RootComponent);
	Light->SetAttenuationRadius(520);
	Light->SetCastShadows(false);
}

void AAusterityBeam::Draw(UWorld* World, const FVector& From, const FVector& To, const FLinearColor& Colour, float Width, float Seconds, bool bJagged)
{
	AAusterityBeam* Beam = World->SpawnActor<AAusterityBeam>(To, FRotator::ZeroRotator);
	if (!Beam) return;
	Beam->Life = Seconds;
	const int32 Count = bJagged ? FMath::Clamp(int32(FVector::Dist(From, To) / 70), 3, 14) : 1;
	FVector Last = From;
	for (int32 I = 1; I <= Count; ++I)
	{
		FVector Next = FMath::Lerp(From, To, float(I) / Count);
		if (I < Count) Next += FMath::VRand() * 19;
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(Beam);
		Part->SetupAttachment(Beam->RootComponent);
		Part->RegisterComponent();
		if (UMaterialInstanceDynamic* Glow = Shine(Part, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), Colour)) Beam->Glows.Add(Glow);
		Part->SetWorldLocationAndRotation((Last + Next) / 2, FRotationMatrix::MakeFromZ(Next - Last).Rotator());
		Part->SetWorldScale3D(FVector(Width / 100, Width / 100, FVector::Dist(Last, Next) / 100));
		Beam->Pieces.Add(Part);
		Last = Next;
	}
	Beam->Light->SetLightColor(Colour);
	Beam->Light->SetIntensity(2600);
}

void AAusterityBeam::Tick(float Dt)
{
	Super::Tick(Dt);
	Age += Dt;
	const float Left = 1 - Age / Life;
	if (Left <= 0)
	{
		Destroy();
		return;
	}
	for (UMaterialInstanceDynamic* Glow : Glows) Glow->SetScalarParameterValue(TEXT("Fade"), Left * Left);
	Light->SetIntensity(2600 * Left * Left);
}

AAusterityFlare::AAusterityFlare()
{
	PrimaryActorTick.bCanEverTick = true;
	Star = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Star"));
	RootComponent = Star;
	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Star);
	Light->SetLightColor(FlareColour);
	Light->SetIntensity(9000);
	Light->SetAttenuationRadius(2600);
	Light->SetCastShadows(false);
}

AAusterityFlare* AAusterityFlare::Fire(UWorld* World, const FVector& From, const FVector& Way, AActor* By)
{
	AAusterityFlare* Flare = World->SpawnActor<AAusterityFlare>(From, Way.Rotation());
	if (!Flare) return nullptr;
	Flare->Shooter = By;
	Flare->Speed = Way.GetSafeNormal() * 2700;
	Flare->Glow = Shine(Flare->Star, TEXT("/Engine/BasicShapes/Sphere.Sphere"), FlareColour);
	Flare->Star->SetWorldScale3D(FVector(0.09f));
	return Flare;
}

void AAusterityFlare::Tick(float Dt)
{
	Super::Tick(Dt);
	Age += Dt;
	const float T = GetWorld()->GetTimeSeconds();
	if (!bBurst)
	{
		Speed.Z -= 1120 * Dt;
		FHitResult Hit;
		FCollisionQueryParams Query(SCENE_QUERY_STAT(AusterityFlare), false, this);
		if (Shooter.IsValid()) Query.AddIgnoredActor(Shooter.Get());
		const FVector Next = GetActorLocation() + Speed * Dt;
		if (GetWorld()->LineTraceSingleByChannel(Hit, GetActorLocation(), Next, ECC_GameTraceChannel3, Query))
		{
			SetActorLocation(Hit.ImpactPoint + Hit.ImpactNormal * 12);
			Burst();
			return;
		}
		SetActorLocation(Next);
		Light->SetIntensity(7000 + 2500 * FMath::Sin(T * 47));
		if (Age > 1.32f) Burst();
		return;
	}
	// It sinks slowly under its own smoke for two and a half seconds.
	const float Left = 1 - Age / 2.45f;
	if (Left <= 0)
	{
		Destroy();
		return;
	}
	AddActorWorldOffset(FVector(20, 12, -95) * Dt);
	Light->SetIntensity(60000 * Left * (0.86f + 0.14f * FMath::Sin(T * 61)));
	Star->SetWorldScale3D(FVector(0.16f + 0.22f * Left));
	if (Glow) Glow->SetScalarParameterValue(TEXT("Fade"), Left);
}

void AAusterityFlare::Burst()
{
	bBurst = true;
	Age = 0;
	Light->SetAttenuationRadius(5200);
	UAusterityEvents::Send(this, TEXT("action"), TEXT("flareBloom"), 1, GetActorLocation(), this);
	for (TActorIterator<AAusterityPerson> It(GetWorld()); It; ++It)
	{
		if (!It->IsHostile() || It->IsDown()) continue;
		const float Gap = FVector::Dist(It->GetActorLocation(), GetActorLocation()) / 100;
		if (Gap < 11.5f) It->Daze(1.3f + 2.9f * (1 - Gap / 11.5f));
	}
}
