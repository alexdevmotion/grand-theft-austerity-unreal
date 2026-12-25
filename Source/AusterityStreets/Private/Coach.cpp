#include "Coach.h"

#include "Components/BoxComponent.h"
#include "StreetCar.h"

AAusterityCoach::AAusterityCoach()
{
	PrimaryActorTick.bCanEverTick = false;
	Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	RootComponent = Box;
	Box->SetMobility(EComponentMobility::Movable);
	Box->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Box->SetCanEverAffectNavigation(false);
	Box->bHiddenInGame = true;
}

void AAusterityCoach::Follow(const Streets::Agent& Vehicle)
{
	const Streets::Shape& S = Vehicle.shape;
	const FVector Half(S.length * 50, S.width * 50, (S.height - 0.35) * 50);
	const bool bNew = Serial != Vehicle.serial;
	if (bNew)
	{
		Serial = Vehicle.serial;
		Box->SetBoxExtent(Half);
	}
	const FTransform Place(FRotator(0, FMath::RadiansToDegrees(Vehicle.pose.yaw), 0), StreetUnits::To(Vehicle.pose.at) + FVector(0, 0, 35 + Half.Z));
	Velocity = StreetUnits::To(Streets::heading(Vehicle.pose.yaw)) * Vehicle.v;
	SetActorTransform(Place, false, nullptr, bNew ? ETeleportType::ResetPhysics : ETeleportType::None);
}
