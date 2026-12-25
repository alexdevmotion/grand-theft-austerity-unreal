#include "StorySet.h"

#include "AusterityAxes.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "StoryPlaces.h"

namespace
{
	using EShape = AAusterityStoryProp::EShape;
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
	Stand->Model(TEXT("MeterRack"), FVector::ZeroVector, FRotator::ZeroRotator, true);
	Meter = Prop(Under + At(-0.1, 0.92, 0), -90);
	Meter->Model(TEXT("WaterMeter"));

	// Shutter, striped bar and the SIGILAT sign across the Ministry door. Every piece can fly off on its own.
	Barrier = Prop(At(-284.58, 0, 226));
	Barrier->Model(TEXT("ShutterFrame"), At(0.58, 0, 0), FRotator::ZeroRotator, true);
	for (int32 I = 0; I < 23; I++) Barrier->Model(TEXT("ShutterSlat"), At(0.5, 0.11 + I * 0.162, 0));
	Barrier->Model(TEXT("Trestle"), At(-0.42, 0, 0), FRotator::ZeroRotator, true);
	Barrier->Model(TEXT("BarrierPlank"), At(-0.56, 1.04, 0), FRotator::ZeroRotator, true);
	Barrier->Model(TEXT("SealPlate"), At(0.34, 2.26, 0));

	// The dispatch room has its own console. Only the two valves turn. The city's is on the left.
	const FVector Floor = Places.Site(TEXT("desk")).At + FVector(0, 0, 510);
	for (int32 I = 0; I < 2; I++)
	{
		Wheels[I] = Prop(At(-272.61, 6.69, I ? 227.32 : 224.68));
		Wheels[I]->Model(I ? TEXT("WheelBlock") : TEXT("WheelCity"));
	}
	Room = Prop(Floor);
	Room->Block(At(2, 0.65, 0), Size(1.7, 1.3, 6.16));
	// Its walls and floor, in case the building's own are still loading.
	Room->Block(At(-1, -0.15, 1), Size(18, 0.3, 26));
	for (const double Side : { -12.3, 14.3 }) Room->Block(At(-1, 2.4, Side), Size(18, 4.8, 0.6));
	for (const double Side : { -9.4, 7.2 }) Room->Block(At(Side, 2.4, 1), Size(0.6, 4.8, 26));

	for (const FStoryPose& Kiosk : Places.List(TEXT("kiosks")))
	{
		AAusterityStoryProp* Lamp = Prop(Kiosk.At + FVector(0, 0, 278));
		Lamp->Model(TEXT("RadioRelay"));
		Lamp->Model(TEXT("RelayLamp"))->ComponentTags.Add(TEXT("lamp"));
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
			if (Mesh->ComponentHasTag(TEXT("lamp"))) AAusterityStoryProp::Shine(Mesh, Rules.Took(I) ? FLinearColor(0.02f, 0.8f, 0.25f) : FLinearColor(0.9f, 0.06f, 0.03f), 6, TEXT("Lamp"));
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
		if (Wheels[I]) Wheels[I]->SetActorRotation(FQuat(FVector::RightVector, (I == 1) == bBlock ? FMath::InterpEaseOut(0.f, 2.45f * UE_PI, Open, 3.f) : 0));
}

AActor* AAusterityCampaignSet::OpenWindow(bool bHigh)
{
	TObjectPtr<AAusterityStoryProp>& Window = Windows[bHigh ? 0 : 1];
	if (Window) return Window;
	// The thirteenth and twelfth rows of the block's front, third and first floor. Its wall stands at x 604.26.
	Window = Prop(At(604.36, bHigh ? 12.17 : 6.41, bHigh ? -4.8 : -1.44));
	const FLinearColor Glow(1, 0.62f, 0.28f), Frame(0.12f, 0.19f, 0.2f), Shade(0.02f, 0.015f, 0.012f);
	AAusterityStoryProp::Shine(Window->Part(EShape::Box, FVector::ZeroVector, Size(0.04, 1.48, 1.98), Glow), Glow, 5);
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
	for (AAusterityStoryProp* Item : { Stand.Get(), Meter.Get(), Barrier.Get(), Room.Get(), Wheels[0].Get(), Wheels[1].Get(), Windows[0].Get(), Windows[1].Get() })
		if (Item) Item->Destroy();
	for (AAusterityStoryProp* Lamp : Lamps)
		if (Lamp) Lamp->Destroy();
	Super::EndPlay(Reason);
}
