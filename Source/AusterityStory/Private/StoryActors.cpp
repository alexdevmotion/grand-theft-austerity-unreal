#include "StoryActors.h"

#include "AusterityLog.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "StoryJson.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr ECollisionChannel Interactable = ECC_GameTraceChannel2;

	UStaticMesh* Shape(AAusterityStoryProp::EShape Kind)
	{
		const TCHAR* Path = Kind == AAusterityStoryProp::EShape::Box ? TEXT("/Engine/BasicShapes/Cube.Cube")
			: Kind == AAusterityStoryProp::EShape::Cylinder ? TEXT("/Engine/BasicShapes/Cylinder.Cylinder")
			: TEXT("/Engine/BasicShapes/Sphere.Sphere");
		return LoadObject<UStaticMesh>(nullptr, Path);
	}

	AActor* SpawnFrom(UWorld* World, const TCHAR* Path, UClass* StandIn, const FTransform& At, TFunctionRef<void(AActor*)> Prepare)
	{
		UClass* Class = FindObject<UClass>(nullptr, Path);
		if (!Class || !Class->IsChildOf<AActor>()) Class = StandIn;
		AActor* Actor = World->SpawnActorDeferred<AActor>(Class, At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!Actor) return nullptr;
		Prepare(Actor);
		Actor->FinishSpawning(At);
		return Actor;
	}
}

AAusterityStoryPoint::AAusterityStoryPoint()
{
	USphereComponent* Zone = CreateDefaultSubobject<USphereComponent>(TEXT("Zone"));
	Zone->InitSphereRadius(60);
	Zone->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Zone->SetCollisionObjectType(Interactable);
	Zone->SetCollisionResponseToAllChannels(ECR_Ignore);
	Zone->SetCollisionResponseToChannel(Interactable, ECR_Overlap);
	Zone->SetGenerateOverlapEvents(false);
	RootComponent = Zone;
}

AAusterityStoryPoint* AAusterityStoryPoint::Spawn(UWorld* World, FName Id, const FVector& At, TFunction<FString()> Prompt, TFunction<void()> Use)
{
	FActorSpawnParameters Parameters;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAusterityStoryPoint* Point = World->SpawnActor<AAusterityStoryPoint>(At, FRotator::ZeroRotator, Parameters);
	Point->Id = Id;
	Point->Prompt = MoveTemp(Prompt);
	Point->Use = MoveTemp(Use);
	return Point;
}

FText AAusterityStoryPoint::InteractionPrompt(const APawn*) const { return Prompt ? FText::FromString(Prompt()) : FText(); }

void AAusterityStoryPoint::Interact(APawn* Player)
{
	if (Use && !InteractionPrompt(Player).IsEmpty()) Use();
}

AAusterityStoryProp::AAusterityStoryProp()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	static const ConstructorHelpers::FObjectFinder<UObject> Cube(TEXT("/Engine/BasicShapes/Cube.Cube")), Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder")),
		Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere")), Plane(TEXT("/Engine/BasicShapes/Plane.Plane")),
		Paper(TEXT("/Engine/EngineMaterials/Widget3DPassThrough_Opaque.Widget3DPassThrough_Opaque"));
	if (HasAnyFlags(RF_ClassDefaultObject)) Packed = { Cube.Object, Cylinder.Object, Sphere.Object, Plane.Object, Paper.Object };
}

UStaticMeshComponent* AAusterityStoryProp::Part(EShape Kind, const FVector& Centre, const FVector& Size, const FLinearColor& Colour, const FRotator& Turn, bool bSolid)
{
	UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(this);
	Mesh->SetupAttachment(RootComponent);
	Mesh->SetStaticMesh(Shape(Kind));
	// The engine's shapes are one metre across.
	Mesh->SetRelativeTransform(FTransform(Turn, Centre, Size / 100));
	Mesh->SetCollisionProfileName(bSolid ? TEXT("BlockAllDynamic") : TEXT("NoCollision"));
	Mesh->RegisterComponent();
	AddInstanceComponent(Mesh);
	Shine(Mesh, Colour, 0);
	return Mesh;
}

UStaticMeshComponent* AAusterityStoryProp::Model(const TCHAR* Name, const FVector& At, const FRotator& Turn, bool bSolid)
{
	const FString Path = FString::Printf(TEXT("/Game/Story/SM_%s.SM_%s"), Name, Name);
	UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(this);
	Mesh->SetupAttachment(RootComponent);
	Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *Path));
	if (!Mesh->GetStaticMesh()) UE_LOG(LogAusterity, Error, TEXT("%s is missing. Run Tools/build-content.sh story."), *Path);
	Mesh->ComponentTags.Add(Name);
	Mesh->SetRelativeLocationAndRotation(At, Turn);
	Mesh->SetCollisionProfileName(bSolid ? TEXT("BlockAllDynamic") : TEXT("NoCollision"));
	Mesh->RegisterComponent();
	AddInstanceComponent(Mesh);
	return Mesh;
}

void AAusterityStoryProp::Block(const FVector& Centre, const FVector& Size)
{
	UBoxComponent* Box = NewObject<UBoxComponent>(this);
	Box->SetupAttachment(RootComponent);
	Box->SetRelativeLocation(Centre);
	Box->SetBoxExtent(Size / 2);
	Box->SetCollisionProfileName(TEXT("BlockAll"));
	Box->RegisterComponent();
	AddInstanceComponent(Box);
}

void AAusterityStoryProp::Shine(UStaticMeshComponent* Mesh, const FLinearColor& Colour, float Strength, FName Slot)
{
	const int32 Index = Slot.IsNone() ? 0 : Mesh->GetMaterialIndex(Slot);
	if (Index < 0 || Index >= Mesh->GetNumMaterials()) return;
	UMaterialInstanceDynamic* Paint = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(Index));
	if (!Paint)
	{
		// The engine's shapes come with a checked material that has no colour.
		UMaterialInterface* Base = Slot.IsNone() ? LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Story/M_Story.M_Story")) : Mesh->GetMaterial(Index);
		Paint = Mesh->CreateDynamicMaterialInstance(Index, Base);
	}
	if (!Paint) return;
	Paint->SetVectorParameterValue(TEXT("Color"), Colour);
	Paint->SetScalarParameterValue(TEXT("Glow"), Strength);
}

UTextRenderComponent* AAusterityStoryProp::Sign(const FString& Text, const FVector& At, float Yaw, float Height, const FColor& Colour)
{
	UTextRenderComponent* Label = NewObject<UTextRenderComponent>(this);
	Label->SetupAttachment(RootComponent);
	Label->SetText(FText::FromString(Text));
	Label->SetTextRenderColor(Colour);
	Label->SetWorldSize(Height);
	Label->SetHorizontalAlignment(EHTA_Center);
	Label->SetVerticalAlignment(EVRTA_TextCenter);
	Label->SetRelativeLocationAndRotation(At, FRotator(0, Yaw, 0));
	Label->RegisterComponent();
	AddInstanceComponent(Label);
	return Label;
}

UPointLightComponent* AAusterityStoryProp::Glow(const FVector& At, const FLinearColor& Colour, float Intensity, float Radius)
{
	UPointLightComponent* Lamp = NewObject<UPointLightComponent>(this);
	Lamp->SetupAttachment(RootComponent);
	Lamp->SetRelativeLocation(At);
	Lamp->SetLightColor(Colour);
	Lamp->SetIntensityUnits(ELightUnits::Candelas);
	Lamp->SetIntensity(Intensity);
	Lamp->SetAttenuationRadius(Radius);
	Lamp->SetCastShadows(false);
	Lamp->RegisterComponent();
	AddInstanceComponent(Lamp);
	return Lamp;
}

UStaticMeshComponent* AAusterityStoryProp::Roll(const FVector& At, float Size, const FLinearColor& Colour)
{
	UStaticMeshComponent* Ball = Part(EShape::Sphere, At, FVector(Size), Colour, FRotator::ZeroRotator, true);
	Ball->SetCollisionProfileName(TEXT("PhysicsActor"));
	Ball->SetSimulatePhysics(true);
	return Ball;
}

void AAusterityStoryProp::Show(bool bVisible)
{
	SetActorHiddenInGame(!bVisible);
	SetActorEnableCollision(bVisible);
}

void AAusterityStandInCar::BeginPlay()
{
	Super::BeginPlay();
	const FLinearColor Paint = Style == 0 ? FLinearColor(0.85f, 0.6f, 0.05f) : FLinearColor(0.35f, 0.4f, 0.45f);
	Part(EShape::Box, FVector(0, 0, 55), FVector(430, 164, 60), Paint, FRotator::ZeroRotator, true);
	Part(EShape::Box, FVector(-20, 0, 105), FVector(210, 140, 50), FLinearColor(0.08f, 0.1f, 0.12f), FRotator::ZeroRotator, true);
	for (const FVector2D At : { FVector2D(130, 70), FVector2D(130, -70), FVector2D(-130, 70), FVector2D(-130, -70) })
		Part(EShape::Cylinder, FVector(At, 29), FVector(58, 58, 16), FLinearColor(0.02f, 0.02f, 0.02f), FRotator(0, 0, 90));
}

FAusterityVehicleStatus AAusterityStandInCar::VehicleStatus() const
{
	FAusterityVehicleStatus Status;
	Status.Style = Style;
	Status.SpeedKmh = SpeedKmh;
	Status.Condition = Condition;
	Status.bEngineOn = bEngine;
	Status.Driver = Driver;
	return Status;
}

FTransform AAusterityStandInCar::DoorStand(int32 Side) const { return FTransform(FVector(20, Side * 130, 0)) * GetActorTransform(); }
FTransform AAusterityStandInCar::Seat(int32 Side) const { return FTransform(FVector(0, Side * 38, 60)) * GetActorTransform(); }
void AAusterityStandInCar::SaveState(FJsonObject& Out) const { Out.SetNumberField(TEXT("condition"), Condition); }
void AAusterityStandInCar::LoadState(const FJsonObject& In) { Condition = FMath::Clamp(StoryJson::Number(In, TEXT("condition"), 100), 0.0, 100.0); }

void AAusterityStandInPerson::BeginPlay()
{
	Super::BeginPlay();
	const uint32 Seed = GetTypeHash(Person.ToString());
	const FLinearColor Coat = FLinearColor::MakeFromHSV8(Seed % 255, 110, 120);
	Part(EShape::Cylinder, FVector(0, 0, 45), FVector(30, 34, 90), FLinearColor(0.05f, 0.06f, 0.09f));
	Part(EShape::Cylinder, FVector(0, 0, 115), FVector(34, 44, 62), Coat);
	Part(EShape::Sphere, FVector(0, 0, 163), FVector(22, 20, 26), FLinearColor(0.7f, 0.45f, 0.32f));
	Sign(Person.ToString(), FVector(0, 0, 195), 0, 14, FColor::White);
}

void StoryActors::Fill(AActor* Actor, const TCHAR* Name, const FString& Value)
{
	const FProperty* Field = Actor ? Actor->GetClass()->FindPropertyByName(Name) : nullptr;
	if (Field && !Value.IsEmpty()) Field->ImportText_InContainer(*Value, Actor, Actor, PPF_None);
}

FString StoryActors::Read(const AActor* Actor, const TCHAR* Name)
{
	FString Out;
	if (const FProperty* Field = Actor ? Actor->GetClass()->FindPropertyByName(Name) : nullptr) Field->ExportText_InContainer(0, Out, Actor, nullptr, nullptr, PPF_None);
	return Out;
}

bool StoryActors::HasRoom(const UWorld* World, const FVector& Ground)
{
	const FCollisionObjectQueryParams Moving(ECC_TO_BITFIELD(ECC_Vehicle) | ECC_TO_BITFIELD(ECC_PhysicsBody) | ECC_TO_BITFIELD(ECC_WorldDynamic));
	FCollisionQueryParams Parameters(SCENE_QUERY_STAT(StoryRoom), false);
	return !World->OverlapAnyTestByObjectType(Ground + FVector(0, 0, 100), FQuat::Identity, Moving, FCollisionShape::MakeCapsule(45, 80), Parameters);
}

AActor* StoryActors::SpawnCar(UWorld* World, int32 Style, const FTransform& At, const FString& Edition)
{
	return SpawnFrom(World, TEXT("/Script/AusterityVehicles.AusterityCar"), AAusterityStandInCar::StaticClass(), At, [&](AActor* Car) {
		Fill(Car, TEXT("Style"), FString::FromInt(Style));
		Fill(Car, TEXT("Edition"), Edition);
		// Traffic must not tidy it away.
		Fill(Car, TEXT("bKeep"), TEXT("True"));
	});
}

/**
 * Whose face and clothes somebody has who is not in the cast himself. Without a word from here the crowd deals them out by name,
 * and the mechanic turns up as a nurse.
 */
static FName Double(FName Person)
{
	static const TMap<FName, FName> Doubles = [] {
		static const TPair<const TCHAR*, const TCHAR*> List[] = {
			{ TEXT("fanica"), TEXT("worker") }, { TEXT("costel"), TEXT("commuter") },
			// After the ending: the laundry, the queue at the tap, the door of the neighbour with hot water, the stairs.
			{ TEXT("after412"), TEXT("ana") }, { TEXT("after418"), TEXT("anton") }, { TEXT("after421"), TEXT("ema") }, { TEXT("after433"), TEXT("commuter") },
			{ TEXT("after441"), TEXT("vera") }, { TEXT("after447"), TEXT("doru") }, { TEXT("after452"), TEXT("worker") }, { TEXT("after455"), TEXT("ana") },
			{ TEXT("after463"), TEXT("mioara") }, { TEXT("after471"), TEXT("anton") }, { TEXT("after476"), TEXT("mioara") }, { TEXT("after484"), TEXT("veta") },
			{ TEXT("after489"), TEXT("commuter") },
			// 1989.
			{ TEXT("Tanti Mioara"), TEXT("mioara") }, { TEXT("Tanti Veta"), TEXT("veta") }, { TEXT("Tanti Floarea"), TEXT("veta") }, { TEXT("Tanti Leana"), TEXT("mioara") },
			{ TEXT("Bunica Ana"), TEXT("mioara") }, { TEXT("Viorica"), TEXT("mioara") }, { TEXT("Nae"), TEXT("anton") }, { TEXT("Nea Petre"), TEXT("anton") },
			{ TEXT("Gavrilă"), TEXT("anton") }, { TEXT("Aurel"), TEXT("anton") }, { TEXT("Maistrul Sandu"), TEXT("worker") }, { TEXT("Nelu"), TEXT("worker") },
			{ TEXT("Dan"), TEXT("worker") }, { TEXT("Radu"), TEXT("worker") }, { TEXT("Mircea"), TEXT("doru") }, { TEXT("Liviu"), TEXT("doru") }, { TEXT("Emil"), TEXT("worker") },
			{ TEXT("Toma"), TEXT("worker") }, { TEXT("Mitu"), TEXT("worker") }, { TEXT("Dumitru"), TEXT("worker") }, { TEXT("Petre din Arefu"), TEXT("worker") },
			{ TEXT("Cezar"), TEXT("doru") }, { TEXT("Vasile"), TEXT("doru") }, { TEXT("Tipograful Marin"), TEXT("anton") }, { TEXT("Gelu"), TEXT("commuter") },
			{ TEXT("Cătălin"), TEXT("commuter") }, { TEXT("Romică"), TEXT("commuter") }, { TEXT("Sergiu"), TEXT("commuter") }, { TEXT("Tudor de la Brașov"), TEXT("commuter") },
			{ TEXT("Doina"), TEXT("ana") }, { TEXT("Rodica"), TEXT("vera") }, { TEXT("Irina"), TEXT("ana") }, { TEXT("Livia"), TEXT("ema") }, { TEXT("Cristina"), TEXT("vera") },
			{ TEXT("Paula"), TEXT("vera") }, { TEXT("Geta"), TEXT("ana") }, { TEXT("Carmen"), TEXT("ana") }, { TEXT("Sanda"), TEXT("ana") }, { TEXT("Ileana"), TEXT("ana") },
			{ TEXT("Lenuța"), TEXT("ema") }, { TEXT("Vali"), TEXT("ema") }, { TEXT("Cora"), TEXT("ana") }, { TEXT("Nina"), TEXT("vera") }, { TEXT("Larisa"), TEXT("ana") },
			{ TEXT("Nadia"), TEXT("ana") }, { TEXT("Silvia"), TEXT("ana") }, { TEXT("Corina"), TEXT("ana") }, { TEXT("Lidia"), TEXT("vera") }, { TEXT("Emilia de la Râmnic"), TEXT("ema") },
			{ TEXT("Ina"), TEXT("ema") },
		};
		TMap<FName, FName> Out;
		for (const auto& [Who, Looks] : List) Out.Add(Who, Looks);
		return Out;
	}();
	return Doubles.FindRef(Person, Person);
}

AActor* StoryActors::SpawnPerson(UWorld* World, FName Person, const FTransform& At, const FString& Outfit, int32 Seed, const FString& Task)
{
	return SpawnFrom(World, TEXT("/Script/AusterityPeople.AusterityPerson"), AAusterityStandInPerson::StaticClass(), At, [&](AActor* Body) {
		if (FNameProperty* Field = FindFProperty<FNameProperty>(Body->GetClass(), TEXT("Person"))) Field->SetPropertyValue_InContainer(Body, Double(Person));
		else UE_LOG(LogAusterity, Error, TEXT("%s has no Person"), *Body->GetClass()->GetName());
		// One of the many wears the light mesh and any coat.
		if (Person.ToString().StartsWith(TEXT("crowd-"))) Fill(Body, TEXT("bPasserBy"), TEXT("True"));
		Fill(Body, TEXT("Outfit"), Outfit);
		Fill(Body, TEXT("Seed"), FString::FromInt(Seed));
		Fill(Body, TEXT("Task"), Task);
	});
}

TOptional<double> StoryActors::Ground(const UWorld* World, const FVector& At, const TArray<const AActor*>& Ignore)
{
	FCollisionQueryParams Parameters(SCENE_QUERY_STAT(StoryGround), false);
	for (const AActor* Actor : Ignore) Parameters.AddIgnoredActor(Actor);
	FHitResult Hit;
	// From just above the knee, so a floor above does not count.
	if (!World->LineTraceSingleByObjectType(Hit, At + FVector(0, 0, 80), At - FVector(0, 0, 400),
			FCollisionObjectQueryParams(ECC_TO_BITFIELD(ECC_WorldStatic)), Parameters))
		return {};
	return Hit.ImpactPoint.Z;
}
