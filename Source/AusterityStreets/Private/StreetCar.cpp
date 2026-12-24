#include "StreetCar.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "UObject/UnrealType.h"

using namespace Streets;

UClass* FStreetCar::CarClass()
{
	static TWeakObjectPtr<UClass> Found;
	if (!Found.IsValid()) Found = FindObject<UClass>(nullptr, TEXT("/Script/AusterityVehicles.AusterityCar"));
	return Found.Get();
}

APawn* FStreetCar::Spawn(UWorld* World, int32 Style, const Streets::Pose& Where, double Speed)
{
	UClass* Class = CarClass();
	if (!Class) return nullptr;
	const FTransform At = StreetUnits::To(Where);
	APawn* Pawn = World->SpawnActorDeferred<APawn>(Class, At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Pawn) return nullptr;
	if (const FIntProperty* Registration = FindFProperty<FIntProperty>(Class, TEXT("Style"))) Registration->SetPropertyValue_InContainer(Pawn, Style);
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

void FStreetCar::Indicate(int32 Side) const
{
	if (const FEnumProperty* Found = FindFProperty<FEnumProperty>(Actor->GetClass(), TEXT("Indicator")))
		Found->GetUnderlyingProperty()->SetIntPropertyValue(Found->ContainerPtrToValuePtr<void>(Actor.Get()), static_cast<uint64>(Side < 0 ? 1 : Side > 0 ? 2 : 0));
}

void FStreetCar::Stop() const
{
	FAusterityDriveInput Input;
	Input.bHandbrake = true;
	if (IAusterityVehicle* Vehicle = Car()) Vehicle->SetDriveInput(Input);
}

void FStreetCar::Drive(const Streets::Vec& Aim, double Wish, double Push, double Base, double Now)
{
	IAusterityVehicle* Vehicle = Car();
	if (!Vehicle) return;
	const Streets::Pose At = Pose();
	const double V = Speed();
	FAusterityDriveInput Input;
	const Vec Rear = local(At, -Base * 0.5, 0);
	const Vec To = Aim - Rear;
	const double Range = FMath::Max(1.0, FMath::Sqrt(dot(To, To)));
	const double Off = wrap(bearing(Rear, Aim) - At.yaw);
	// Pure pursuit: the arc through the rear axle and the aim.
	const double Angle = FMath::Atan(2 * Base * FMath::Sin(clamp(Off, -1.5, 1.5)) / Range);
	constexpr double Lock = 0.6;
	const bool bBack = Now < ReverseUntil;
	double Steer = clamp(Angle / Lock, -1, 1);
	if (bBack) Steer = Off > 0 ? -1 : 1;
	LastSteer = FMath::FInterpTo(LastSteer, static_cast<float>(Steer), FApp::GetDeltaTime(), 14.f);
	Input.Steer = LastSteer;
	if (bBack)
	{
		// The automatic box takes reverse from the brake pedal at a standstill.
		Input.Brake = V > -3.5 ? 0.55f : 0.f;
	}
	else if (Wish < 0.05 && V < 0.5)
	{
		// Holding the foot brake here would select reverse.
		Input.bHandbrake = true;
		PushingFor = 0;
	}
	else
	{
		const double Error = Wish - V;
		if (Push < -0.4 || Error < -0.8) Input.Brake = static_cast<float>(clamp(FMath::Max(-Push / 8.0, (-Error - 0.5) * 0.09), 0, 1));
		else Input.Throttle = static_cast<float>(clamp(0.1 + 0.3 * Error + 0.18 * FMath::Max(0.0, Push), 0, 1));
		if (V < -0.4) Input.Brake = 0, Input.Throttle = 0.6f;
		// Nose against something and going nowhere.
		PushingFor = Input.Throttle > 0.3f && V < 0.35 ? PushingFor + FApp::GetDeltaTime() : 0;
		if (PushingFor > 2.6)
		{
			PushingFor = 0;
			ReverseUntil = Now + 1.5;
		}
	}
	Vehicle->SetDriveInput(Input);
}
