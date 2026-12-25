#include "Figure.h"

#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

AAusterityStreetFigure::AAusterityStreetFigure()
{
	PrimaryActorTick.bCanEverTick = true;
	Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
	Capsule->InitCapsuleSize(28, 90);
	Capsule->SetCollisionProfileName(TEXT("Pawn"));
	RootComponent = Capsule;
	Body = CreateDefaultSubobject<USceneComponent>(TEXT("Body"));
	Body->SetupAttachment(Capsule);
	Body->SetRelativeLocation(FVector(0, 0, -90));
	Arm = CreateDefaultSubobject<USceneComponent>(TEXT("Arm"));
	Arm->SetupAttachment(Body);
	Arm->SetRelativeLocation(FVector(0, 21, 140));
	for (const TCHAR* Name : { TEXT("LegL"), TEXT("LegR") })
	{
		USceneComponent* Leg = CreateDefaultSubobject<USceneComponent>(Name);
		Leg->SetupAttachment(Body);
		Leg->SetRelativeLocation(FVector(0, Legs.Num() ? 9 : -9, 88));
		Legs.Add(Leg);
	}
}

UStaticMeshComponent* AAusterityStreetFigure::Part(USceneComponent* Parent, const TCHAR* Shape, const FVector& At, const FVector& Size, const FLinearColor& Colour)
{
	UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(this);
	Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, Shape));
	Mesh->SetupAttachment(Parent);
	Mesh->SetRelativeLocation(At);
	Mesh->SetRelativeScale3D(Size / 100);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	UMaterialInstanceDynamic* Paint = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")), this);
	Paint->SetVectorParameterValue(TEXT("Color"), Colour);
	Mesh->SetMaterial(0, Paint);
	Mesh->RegisterComponent();
	return Mesh;
}

void AAusterityStreetFigure::BeginPlay()
{
	Super::BeginPlay();
	static const TCHAR* const Cube = TEXT("/Engine/BasicShapes/Cube.Cube");
	static const TCHAR* const Ball = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	static const TCHAR* const Tube = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	const bool bUniform = Person == TEXT("militian");
	const FLinearColor Cloth = bUniform ? FLinearColor(0.035f, 0.055f, 0.12f) : FLinearColor(0.16f, 0.12f, 0.08f);
	const FLinearColor Skin(0.6f, 0.38f, 0.27f), White(0.8f, 0.8f, 0.78f), Black(0.01f, 0.01f, 0.012f);
	Part(Body, Tube, FVector(0, 0, 118), FVector(27, 40, 60), Cloth);
	Part(Body, Tube, FVector(0, -23, 113), FVector(10, 10, 58), Cloth);
	Part(Body, Ball, FVector(1, 0, 163), FVector(21, 19, 25), Skin);
	for (USceneComponent* Leg : Legs)
	{
		Part(Leg, Tube, FVector(0, 0, -42), FVector(15, 14, 86), Cloth);
		Part(Leg, Cube, FVector(4, 0, -84), FVector(27, 10, 9), Black);
	}
	Part(Arm, Tube, FVector(0, 2, -27), FVector(10, 10, 58), Cloth);
	Part(Arm, Ball, FVector(0, 2, -58), FVector(9, 9, 11), Skin);
	if (bUniform)
	{
		Part(Body, Tube, FVector(0, 0, 93), FVector(29, 42, 5), White);
		Part(Body, Tube, FVector(1, 0, 172), FVector(24, 22, 4), FLinearColor(0.35f, 0.02f, 0.02f));
		Part(Body, Tube, FVector(1, 0, 177), FVector(29, 27, 5), Cloth);
		Part(Arm, Cube, FVector(6, 2, -64), FVector(4, 3, 16), Black);
	}
}

void AAusterityStreetFigure::Stand(const FVector& Feet, float Yaw, const FVector& NewVelocity)
{
	Velocity = NewVelocity;
	SetActorLocationAndRotation(Feet + FVector(0, 0, 90), FRotator(0, Yaw, 0), false, nullptr, ETeleportType::TeleportPhysics);
}

void AAusterityStreetFigure::Tick(float Dt)
{
	Super::Tick(Dt);
	const IAusterityVehicle* Car = Cast<IAusterityVehicle>(Ride.Get());
	FAusterityBoardingPose Pose;
	if (Car && Car->BoardingPose(this, Pose))
	{
		if (Pose.Phase == EAusterityBoarding::Stopping || Pose.Phase == EAusterityBoarding::Walking)
		{
			const FVector To = Pose.Goal - GetActorLocation();
			Velocity = Pose.Phase == EAusterityBoarding::Walking ? To.GetSafeNormal2D() * FMath::Min(Pose.Pace, To.Size2D() / FMath::Max(Dt, 0.001f)) : FVector::ZeroVector;
			SetActorLocation(GetActorLocation() + Velocity * Dt);
			return;
		}
		if (GetAttachParentActor()) DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		SetActorLocationAndRotation(Pose.Body.GetLocation() + FVector(0, 0, 90), Pose.Body.Rotator(), false, nullptr, ETeleportType::TeleportPhysics);
		Sit = Pose.Seat;
		Velocity = FVector::ZeroVector;
	}
	const float Speed = Velocity.Size2D();
	Stride += Speed * Dt * 0.024f;
	const float Swing = FMath::Min(38.f, Speed * 0.11f);
	for (int32 I = 0; I < Legs.Num(); ++I) Legs[I]->SetRelativeRotation(FRotator(FMath::Lerp(FMath::Sin(Stride + I * PI) * Swing, 62.f, Sit), 0, 0));
	RaiseLeft -= Dt;
	Raise = FMath::FInterpTo(Raise, RaiseLeft > 0 ? 1.f : 0.f, Dt, 9);
	Arm->SetRelativeRotation(FRotator(FMath::Lerp(FMath::Sin(Stride) * Swing * 0.6f, 88.f, Raise), 0, 0));
	Fall = FMath::FInterpTo(Fall, IsDown() ? 1.f : 0.f, Dt, 5);
	Body->SetRelativeRotation(FRotator(Fall * 84, 0, 0));
	Body->SetRelativeLocation(FVector(0, 0, -90 + Fall * 12 - Sit * 36));
}

void AAusterityStreetFigure::BoardingEnded(AActor* Vehicle, EAusterityBoardingEnd End, const FTransform& Where)
{
	const bool bSeated = End == EAusterityBoardingEnd::Seated;
	Ride = bSeated ? Vehicle : nullptr;
	Sit = bSeated ? 1 : 0;
	Velocity = FVector::ZeroVector;
	if (GetAttachParentActor()) DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	SetActorEnableCollision(!bSeated);
	const FVector Up = bSeated ? Where.GetUnitAxis(EAxis::Z) : FVector::UpVector;
	SetActorLocationAndRotation(Where.GetLocation() + Up * 90, bSeated ? Where.Rotator() : FRotator(0, Where.Rotator().Yaw, 0), false, nullptr, ETeleportType::TeleportPhysics);
	if (bSeated && Vehicle) AttachToActor(Vehicle, FAttachmentTransformRules::KeepWorldTransform);
}

void AAusterityStreetFigure::Hurt(float Damage, const FVector&, AActor*)
{
	Life = FMath::Max(0.f, Life - Damage);
	if (IsDown()) Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AAusterityStreetFigure::PlayGesture(FName Gesture, float Duration)
{
	if (Gesture == TEXT("aim") || Gesture == TEXT("punch")) RaiseLeft = Duration;
}

bool StreetPeople::HasCrowd()
{
	static const bool bCrowd = FindObject<UClass>(nullptr, TEXT("/Script/AusterityPeople.AusterityCrowd")) != nullptr;
	return bCrowd;
}

bool StreetPeople::IsRiding(const AActor* Actor)
{
	const AActor* Parent = Actor ? Actor->GetAttachParentActor() : nullptr;
	return Parent && Parent->Implements<UAusterityVehicle>();
}

AActor* StreetPeople::Spawn(UWorld* World, FName Id, const FVector& Feet, float Yaw)
{
	UClass* Class = FindObject<UClass>(nullptr, TEXT("/Script/AusterityPeople.AusterityPerson"));
	const bool bReal = Class && Class->ImplementsInterface(UAusterityPerson::StaticClass()) && !Class->HasAnyClassFlags(CLASS_Abstract);
	if (!bReal) Class = AAusterityStreetFigure::StaticClass();
	const FTransform At(FRotator(0, Yaw, 0), Feet + FVector(0, 0, 90));
	AActor* Actor = World->SpawnActorDeferred<AActor>(Class, At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Actor) return nullptr;
	if (const FNameProperty* Name = FindFProperty<FNameProperty>(Class, TEXT("Person"))) Name->SetPropertyValue_InContainer(Actor, Id);
	Actor->FinishSpawning(At);
	return Actor;
}

void StreetPeople::Stand(AActor* Actor, const FVector& Feet, float Yaw, const FVector& Velocity)
{
	if (AAusterityStreetFigure* Figure = Cast<AAusterityStreetFigure>(Actor)) Figure->Stand(Feet, Yaw, Velocity);
	else if (IAusterityPerson* Person = Cast<IAusterityPerson>(Actor)) Person->WalkTo(Feet + Velocity * 0.6, Velocity.Size2D() > 230);
}

double StreetPeople::Ground(const UWorld* World, const FVector& At, const AActor* Ignore)
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(StreetsGround), false, Ignore);
	FHitResult Hit;
	return World->LineTraceSingleByObjectType(Hit, At + FVector(0, 0, 130), At - FVector(0, 0, 500), FCollisionObjectQueryParams(ECC_WorldStatic), Params) ? Hit.ImpactPoint.Z : At.Z;
}
