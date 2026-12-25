#include "StreetCar.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "Figure.h"
#include "UObject/UnrealType.h"

using namespace Streets;

UClass* FStreetCar::CarClass()
{
	static TWeakObjectPtr<UClass> Found;
	if (!Found.IsValid()) Found = FindObject<UClass>(nullptr, TEXT("/Script/AusterityVehicles.AusterityCar"));
	return Found.Get();
}

APawn* FStreetCar::Spawn(UWorld* World, int32 Style, const Streets::Pose& Where, double Speed, const TCHAR* Edition)
{
	UClass* Class = CarClass();
	if (!Class) return nullptr;
	const FTransform At = StreetUnits::To(Where);
	APawn* Pawn = World->SpawnActorDeferred<APawn>(Class, At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Pawn) return nullptr;
	if (const FIntProperty* Registration = FindFProperty<FIntProperty>(Class, TEXT("Style"))) Registration->SetPropertyValue_InContainer(Pawn, Style);
	const FStrProperty* Dress = Edition ? FindFProperty<FStrProperty>(Class, TEXT("Edition")) : nullptr;
	if (Dress) Dress->SetPropertyValue_InContainer(Pawn, Edition);
	Pawn->FinishSpawning(At);
	FStreetCar Car;
	Car.Actor = Pawn;
	Car.Place(Where, Speed);
	return Pawn;
}

double FStreetCar::Speed() const
{
	return Actor.IsValid() ? FVector::DotProduct(Actor->GetVelocity(), Actor->GetActorForwardVector()) * 0.01 : 0;
}

void FStreetCar::Launch(double Speed) const
{
	if (UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(Actor->GetRootComponent()))
		Root->SetPhysicsLinearVelocity(Actor->GetActorForwardVector() * Speed * 100);
}

void FStreetCar::Place(const Streets::Pose& Where, double Speed) const
{
	if (UFunction* Function = Actor->FindFunction(TEXT("Place")))
	{
		struct { FTransform Where; } Args{ StreetUnits::To(Where) };
		Actor->ProcessEvent(Function, &Args);
	}
	else Actor->SetActorTransform(StreetUnits::To(Where), false, nullptr, ETeleportType::ResetPhysics);
	Launch(Speed);
}

void FStreetCar::Flag(FName Property, bool bOn) const
{
	if (const FBoolProperty* Found = FindFProperty<FBoolProperty>(Actor->GetClass(), Property)) Found->SetPropertyValue_InContainer(Actor.Get(), bOn);
}

namespace
{
	/** Off, left, right, hazard. */
	void SetIndicator(AActor* Actor, uint64 Value)
	{
		if (const FEnumProperty* Found = FindFProperty<FEnumProperty>(Actor->GetClass(), TEXT("Indicator")))
			Found->GetUnderlyingProperty()->SetIntPropertyValue(Found->ContainerPtrToValuePtr<void>(Actor), Value);
	}
}

void FStreetCar::Indicate(int32 Side) const { SetIndicator(Actor.Get(), Side < 0 ? 1 : Side > 0 ? 2 : 0); }
void FStreetCar::Hazards() const { SetIndicator(Actor.Get(), 3); }

void FStreetCar::Stop() const
{
	FAusterityDriveInput Input;
	Input.bHandbrake = true;
	if (IAusterityVehicle* Vehicle = Car()) Vehicle->SetDriveInput(Input);
}

void FStreetCar::Drive(const Streets::Vec& Aim, double Wish, double Push, double Base, double Dt)
{
	IAusterityVehicle* Vehicle = Car();
	if (!Vehicle) return;
	const Pedals Feet = Hands.drive(Pose(), Speed(), Aim, Wish, Push, Base, Dt);
	FAusterityDriveInput Input;
	Input.Steer = static_cast<float>(Feet.steer);
	Input.Throttle = static_cast<float>(Feet.throttle);
	Input.Brake = static_cast<float>(Feet.brake);
	Input.bHandbrake = Feet.handbrake;
	Vehicle->SetDriveInput(Input);
}

void FStreetCar::Crew(FName Id)
{
	IAusterityVehicle* Vehicle = Car();
	if (!Vehicle || Driver.IsValid() || StreetPeople::HasCrowd()) return;
	const EAusterityDriver Who = Vehicle->VehicleStatus().Driver;
	if (Who != EAusterityDriver::Civilian && Who != EAusterityDriver::Militia) return;
	const FTransform Seat = Vehicle->Seat(-1);
	AActor* Person = StreetPeople::Spawn(Actor->GetWorld(), Id, Seat.GetLocation(), Actor->GetActorRotation().Yaw);
	IAusterityPassenger* Passenger = Cast<IAusterityPassenger>(Person);
	if (!Passenger)
	{
		if (Person) Person->Destroy();
		return;
	}
	Driver = Person;
	Vehicle->SetDriver(Who, Person);
	// The contract puts a sitting body's origin 52 cm under its hips.
	Passenger->BoardingEnded(Actor.Get(), EAusterityBoardingEnd::Seated, FTransform(Actor->GetActorQuat(), Seat.GetLocation() - Seat.GetUnitAxis(EAxis::Z) * 52));
}

void FStreetCar::Uncrew()
{
	if (Driver.IsValid())
	{
		if (IAusterityVehicle* Vehicle = Car())
		{
			const EAusterityDriver Who = Vehicle->VehicleStatus().Driver;
			if (Who == EAusterityDriver::Civilian || Who == EAusterityDriver::Militia) Vehicle->SetDriver(Who, nullptr);
		}
		Driver->Destroy();
	}
	Driver.Reset();
}

bool FStreetCar::IsBeingTaken() const
{
	const IAusterityVehicle* Vehicle = Car();
	FAusterityBoardingPose Pose;
	return Vehicle && Taker.IsValid() && Vehicle->BoardingPose(Taker.Get(), Pose);
}

void FStreetCar::Destroy()
{
	if (Driver.IsValid()) Driver->Destroy();
	if (Actor.IsValid()) Actor->Destroy();
	Driver.Reset();
	Actor.Reset();
}
