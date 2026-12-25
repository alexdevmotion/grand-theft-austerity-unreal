#include "StorySet.h"

#include "AusterityAxes.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "StoryPlaces.h"

namespace
{
	using EShape = AAusterityStoryProp::EShape;
	const FLinearColor Steel(0.16f, 0.2f, 0.2f), Red(0.45f, 0.02f, 0.03f), Brass(0.45f, 0.28f, 0.08f), Dark(0.03f, 0.03f, 0.05f), Cream(0.8f, 0.7f, 0.5f);

	/** Size of the original's {w, h, d}. */
	FVector Size(double W, double H, double D) { return AusterityAxes::SizeFromRef(W, H, D); }
	FVector At(double X, double Y, double Z) { return AusterityAxes::FromRef(X, Y, Z); }
}

AAusterityStoryProp* AAusterityCampaignSet::Prop(const FVector& Where, float Yaw)
{
	FActorSpawnParameters Parameters;
	Parameters.Owner = this;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	return GetWorld()->SpawnActor<AAusterityStoryProp>(Where, FRotator(0, Yaw, 0), Parameters);
}

void AAusterityCampaignSet::Build()
{
	const FStoryPlaces& Places = FStoryPlaces::Get();
	for (const TPair<FName, FStoryPose>& Contact : Places.Contacts)
		if (AActor* Person = StoryActors::SpawnPerson(GetWorld(), Contact.Key, Contact.Value.Transform())) People.Add(Contact.Key, Person);

	// The rack under the metal stairs, then the meter that leaves with Ilie.
	const FVector Under = At(-285.72, 0, 217);
	Stand = Prop(Under);
	Stand->Part(EShape::Box, At(0, 0.32, 0), Size(0.66, 0.64, 1.28), Steel, FRotator::ZeroRotator, true);
	Stand->Part(EShape::Box, At(0, 0.63, 0), Size(0.71, 0.07, 1.34), Brass);
	Stand->Sign(TEXT("SERIA  2436"), At(-0.36, 0.34, 0), -90, 13, FColor(244, 223, 170));

	Meter = Prop(Under + At(-0.1, 0.92, 0), -90);
	Meter->Part(EShape::Cylinder, FVector::ZeroVector, FVector(30, 30, 24), Red);
	Meter->Part(EShape::Cylinder, FVector(0, 0, 13), FVector(26, 26, 4), Brass);
	Meter->Part(EShape::Cylinder, FVector(0, 0, 15), FVector(22, 22, 2), FLinearColor(0.85f, 0.85f, 0.8f));
	Meter->Part(EShape::Cylinder, FVector::ZeroVector, FVector(12, 12, 62), Brass, FRotator(0, 0, 90));
	for (const double Side : { -26.0, 26.0 }) Meter->Part(EShape::Cylinder, FVector(0, Side, 0), FVector(19, 19, 5), Brass, FRotator(0, 0, 90));
	Meter->Sign(TEXT("2436"), FVector(15.5, 0, 0), 0, 9, FColor(250, 240, 210));

	// Shutter, striped bar and the SIGILAT sign across the Ministry door.
	Barrier = Prop(At(-284.58, 0, 226));
	Barrier->Part(EShape::Box, At(0.58, 1.93, 0), Size(0.16, 3.86, 4), FLinearColor(0.03f, 0.03f, 0.06f), FRotator::ZeroRotator, true);
	for (int32 I = 0; I < 21; I++) Barrier->Part(EShape::Box, At(0.45, 0.11 + I * 0.18, 0), Size(0.18, 0.12, 4), FLinearColor(0.1f, 0.08f, 0.12f));
	for (const double Z : { -1.5, 1.5 }) Barrier->Part(EShape::Box, At(-0.42, 0.66, Z), Size(0.22, 1.32, 0.16), Dark, FRotator::ZeroRotator, true);
	for (int32 I = 0; I < 16; I++)
		Barrier->Part(EShape::Box, At(-0.42, 1, -1.875 + I * 0.25), Size(0.23, 0.46, 0.25), I % 2 ? FLinearColor(0.6f, 0.05f, 0.04f) : Cream, FRotator::ZeroRotator, true);
	Barrier->Part(EShape::Box, At(0.3, 2.26, 0), Size(0.04, 1.17, 3.57), Red);
	Barrier->Sign(TEXT("★  SIGILAT  ★"), At(0.27, 2.26, 0), -90, 52, FColor(255, 243, 193));

	// The red console upstairs, between the two wheels.
	const FStoryPose Desk = Places.Site(TEXT("desk"));
	const FVector Floor = Desk.At + FVector(0, 0, 510);
	Console = Prop(Floor + At(0.75, 0, 0));
	Console->Part(EShape::Box, At(0, 0.5, 0), Size(0.7, 1, 2.6), Red, FRotator::ZeroRotator, true);
	Console->Part(EShape::Box, At(0.05, 1.05, 0), Size(0.75, 0.12, 2.7), Dark);
	Console->Sign(TEXT("CINE PRINDE APĂ?"), At(-0.37, 0.7, 0), -90, 16, FColor(255, 215, 150));
	for (int32 I = 0; I < 2; I++)
	{
		Wheels[I] = Prop(Floor + At(0.32, 1.35, I ? 0.75 : -0.75), 0);
		for (int32 K = 0; K < 12; K++)
		{
			const double Angle = K * UE_DOUBLE_TWO_PI / 12;
			Wheels[I]->Part(EShape::Box, FVector(0, FMath::Cos(Angle) * 30, FMath::Sin(Angle) * 30), FVector(5, 17, 5), I ? Red : FLinearColor(0.05f, 0.18f, 0.35f),
				FRotator(0, 0, -FMath::RadiansToDegrees(Angle) + 90));
		}
		for (int32 K = 0; K < 3; K++) Wheels[I]->Part(EShape::Box, FVector::ZeroVector, FVector(4, 60, 5), Steel, FRotator(0, 0, K * 60));
		Wheels[I]->Part(EShape::Sphere, FVector::ZeroVector, FVector(12, 12, 12), Brass);
	}

	for (const FStoryPose& Kiosk : Places.List(TEXT("kiosks")))
	{
		AAusterityStoryProp* Lamp = Prop(Kiosk.At + FVector(0, 0, 278));
		Lamp->Part(EShape::Sphere, FVector::ZeroVector, FVector(26, 26, 26), Red);
		Lamps.Add(Lamp);
	}
}

void AAusterityCampaignSet::Show(const FStoryRules& Rules)
{
	const uint32 Stage = Rules.State.stage;
	const bool bShut = Stage < AUS_STAGE_LIFT;
	if (AActor* Mara = Contact(TEXT("mara")))
	{
		const bool bThere = Stage <= AUS_STAGE_METER;
		Mara->SetActorHiddenInGame(!bThere);
		Mara->SetActorEnableCollision(bThere);
	}
	if (Barrier) Barrier->Show(bShut);
	TurnWheel(Rules.State.supply == AUS_SUPPLY_BLOCK, Stage == AUS_STAGE_FREE ? Rules.View().valve : 0);
	for (int32 I = 0; I < Lamps.Num(); I++)
	{
		TInlineComponentArray<UStaticMeshComponent*> Meshes(Lamps[I]);
		for (UStaticMeshComponent* Mesh : Meshes)
			if (UMaterialInstanceDynamic* Paint = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0)))
				Paint->SetVectorParameterValue(TEXT("Color"), Rules.Took(I) ? FLinearColor(0.02f, 0.8f, 0.25f) : Red);
	}
}

void AAusterityCampaignSet::BreakGate(const FVector& Velocity)
{
	if (!Barrier) return;
	Barrier->Show(true);
	TInlineComponentArray<UStaticMeshComponent*> Meshes(Barrier.Get());
	for (UStaticMeshComponent* Mesh : Meshes)
	{
		Mesh->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		Mesh->SetCollisionProfileName(TEXT("Debris"));
		Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Mesh->SetSimulatePhysics(true);
		Mesh->SetPhysicsLinearVelocity(Velocity * 0.7 + FMath::VRand() * 180 + FVector(0, 0, 220));
		Mesh->SetPhysicsAngularVelocityInDegrees(FMath::VRand() * 260);
	}
	Barrier->SetLifeSpan(12);
	Barrier = nullptr;
}

FBox AAusterityCampaignSet::Gate() const
{
	const FVector Centre = At(-284.58, 1.925, 226), Half = Size(1.18, 3.85, 4.12) / 2;
	return FBox(Centre - Half, Centre + Half);
}

void AAusterityCampaignSet::PlaceMeter(uint32 Stage, APawn* Player, AActor* Car)
{
	if (!Meter) return;
	IAusterityPlayerBody* Body = Cast<IAusterityPlayerBody>(Player);
	if (Body && Stage != AUS_STAGE_LOAD) Body->Carry(nullptr);
	Meter->Show(Stage <= AUS_STAGE_NICU);
	Meter->SetActorEnableCollision(false);
	if (Stage <= AUS_STAGE_METER)
	{
		Meter->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		Meter->SetActorLocationAndRotation(At(-285.82, 0.92, 217), FRotator(0, -90, 0));
	}
	else if (Stage == AUS_STAGE_LOAD && Body) Body->Carry(Meter);
	else if (Stage == AUS_STAGE_LOAD && Player)
	{
		Meter->AttachToActor(Player, FAttachmentTransformRules::KeepWorldTransform);
		Meter->SetActorRelativeLocation(FVector(48, 0, 8));
	}
	else if (IAusterityVehicle* Vehicle = Cast<IAusterityVehicle>(Car))
	{
		// On the passenger seat, like a guest.
		const FTransform Seat = Vehicle->Seat(1);
		Meter->SetActorLocationAndRotation(Seat.GetLocation() + FVector(0, 0, 16), Seat.GetRotation());
		Meter->AttachToActor(Car, FAttachmentTransformRules::KeepWorldTransform);
	}
	else Meter->Show(false);
}

void AAusterityCampaignSet::TurnWheel(bool bBlock, float Open)
{
	for (int32 I = 0; I < 2; I++)
		if (Wheels[I]) Wheels[I]->SetActorRotation(FRotator(0, 0, (I == 1) == bBlock ? FMath::InterpEaseInOut(0.f, 540.f, Open, 2.f) : 0));
}

AActor* AAusterityCampaignSet::OpenWindow(bool bHigh)
{
	TObjectPtr<AAusterityStoryProp>& Window = Windows[bHigh ? 0 : 1];
	if (Window) return Window;
	// The thirteenth and twelfth rows of the block's front, third and first floor. Its wall stands at x 604.26.
	Window = Prop(At(604.36, bHigh ? 12.17 : 6.41, bHigh ? -4.8 : -1.44));
	const FLinearColor Glow(1, 0.62f, 0.28f), Frame(0.12f, 0.19f, 0.2f), Shade(0.02f, 0.015f, 0.012f);
	Window->Part(EShape::Box, FVector::ZeroVector, Size(0.04, 1.48, 1.98), Glow);
	for (const double Side : { -1.0, 1.0 })
	{
		// Both leaves stand open against the wall.
		Window->Part(EShape::Box, At(0.42, 0, Side * 0.98), Size(0.84, 1.48, 0.05), Frame);
		Window->Part(EShape::Box, At(0.05, Side * 0.74, 0), Size(0.09, 0.07, 1.98), Frame);
	}
	// Somebody in the light, leaning on the sill.
	Window->Part(EShape::Cylinder, At(0.16, -0.38, 0.1), FVector(34, 46, 62), Shade, FRotator(-14, 0, 0));
	Window->Part(EShape::Sphere, At(0.3, 0.08, 0.1), FVector(22, 20, 26), Shade);
	UPointLightComponent* Lamp = NewObject<UPointLightComponent>(Window);
	Lamp->SetupAttachment(Window->GetRootComponent());
	Lamp->SetRelativeLocation(At(0.7, 0.2, 0));
	Lamp->SetIntensityUnits(ELightUnits::Lumens);
	Lamp->SetIntensity(900);
	Lamp->SetLightColor(FLinearColor(1, 0.68f, 0.36f));
	Lamp->SetAttenuationRadius(1100);
	Lamp->SetCastShadows(false);
	Lamp->RegisterComponent();
	Window->AddInstanceComponent(Lamp);
	return Window;
}

AActor* AAusterityCampaignSet::Contact(FName Id) const
{
	const TObjectPtr<AActor>* Found = People.Find(Id);
	return Found ? Found->Get() : nullptr;
}

void AAusterityCampaignSet::EndPlay(const EEndPlayReason::Type Reason)
{
	for (const TPair<FName, TObjectPtr<AActor>>& Person : People)
		if (Person.Value) Person.Value->Destroy();
	for (AAusterityStoryProp* Item : { Stand.Get(), Meter.Get(), Barrier.Get(), Console.Get(), Wheels[0].Get(), Wheels[1].Get(), Windows[0].Get(), Windows[1].Get() })
		if (Item) Item->Destroy();
	for (AAusterityStoryProp* Lamp : Lamps)
		if (Lamp) Lamp->Destroy();
	Super::EndPlay(Reason);
}
