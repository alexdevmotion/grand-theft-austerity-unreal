// What goes wrong with a car besides dents, and what puts it right: water, a wheel in the ditch, the spanner and the tow lorry.
#include "AusterityCar.h"
#include "AusterityCarBody.h"
#include "AusterityCarCamera.h"
#include "AusterityChassis.h"
#include "AusterityEvents.h"
#include "AusterityVehicleWorld.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "austerity_sim.h"

namespace
{
	/** The air filter sits here, metres above the road. */
	constexpr float Breath = 0.62f;
	/** No arches left under the water, metres. */
	constexpr float OutOfDepth = 1.15f;
	/** Seconds a stranded car waits for help. */
	constexpr float Patience = 2.1f;
}

/** Water slows a car, drowns its engine and in the end calls the tow lorry. The car, its dents and its people come back. */
void AAusterityCar::Swim(float Dt)
{
	const UAusterityVehicleWorld* World = UAusterityVehicleWorld::Get(this);
	const FVector At = GetActorLocation();
	const float Depth = World ? World->WaterDepth(At) / 100 : 0;
	const float Speed = Shown.Velocity.Size();
	if (Depth <= 0.03f)
	{
		if (Immersion > 0 && Wading > 0.4f) UAusterityEvents::Send(this, TEXT("vehicle.water"), TEXT("out"), 0, At, this);
		Immersion = FMath::Max(0.f, Immersion - Dt * 4);
		Wading = Stranded = 0;
		// Damp leads dry out in a few seconds of cranking.
		if (bFlooded && (Drying += Dt) > 4) bFlooded = false;
		int32 Down = 0;
		for (int32 Index = 0; Index < Shown.WheelCount; ++Index) Down += Shown.Wheels[Index].bGrounded;
		const bool bSteady = Down == Shown.WheelCount && GetActorUpVector().Z > 0.94 && FMath::Abs(Shown.Velocity.X) < 24;
		if (bSteady && (Ashore.IsEmpty() || FVector::DistSquared2D(Ashore.Last().GetLocation(), At) > FMath::Square(250.0)))
		{
			if (Ashore.Num() >= 12) Ashore.RemoveAt(0);
			Ashore.Add(GetActorTransform());
		}
		return;
	}
	if (Wading <= 0 && Speed > 0.95f)
	{
		UAusterityEvents::Send(this, TEXT("impact"), TEXT("water"), FMath::Max(4.f, Speed), At, this);
		UAusterityEvents::Send(this, TEXT("vehicle.water"), TEXT("in"), Speed, At, this);
		if (Driver == EAusterityDriver::Player && Depth > 0.25f)
			Notice(Shown.Velocity.X >= 0 ? TEXT("Deep water   /   Reverse to shore") : TEXT("Deep water   /   Drive forward to shore"));
	}
	Wading += Dt;
	Drying = 0;
	Immersion = FMath::Min(FMath::Clamp(Depth / 1.4f, 0.f, 1.f), Immersion + Dt * 2.35f);
	if (Depth > Breath && bEngine && !bFlooded && (Gulp += Dt) > 0.5f)
	{
		bFlooded = true;
		UAusterityEvents::Send(this, TEXT("vehicle.water"), TEXT("stall"), 0, At, this);
	}
	else if (Depth <= Breath) Gulp = 0;
	const bool bStuck = Depth > OutOfDepth || (bFlooded && Speed < 1.2f);
	Stranded = bStuck ? Stranded + Dt : 0;
	if (Stranded < Patience && Wading < 14) return;
	// Back to where it last stood dry, a few metres from the edge.
	FTransform Where = Ashore.Num() ? Ashore[0] : FTransform(GetActorRotation(), At + FVector(0, 0, 300));
	for (int32 Index = Ashore.Num() - 1; Index >= 0; --Index)
	{
		if (FVector::DistSquared2D(Ashore[Index].GetLocation(), At) < FMath::Square(700.0)) continue;
		Where = Ashore[Index];
		break;
	}
	Tow(Where, TEXT("Towed to dry ground   /   Tractări de stat"));
}

void AAusterityCar::Tow(const FTransform& Where, const TCHAR* Why)
{
	Place(Where);
	Ashore.Reset();
	Wading = Stranded = Gulp = Immersion = 0;
	bFlooded = false;
	if (Driver == EAusterityDriver::Player && Why) Notice(Why);
	UAusterityEvents::Send(this, TEXT("vehicle.towed"), NAME_None, 0, Where.GetLocation(), this);
}

bool AAusterityCar::NeedsRepair() const
{
	if (Damage.Worst() > 0.005f || Damage.LostWheels || Damage.LampsOut || Damage.GlassOut || Damage.Coolant < 0.9f || FMath::Abs(Damage.Toe) > 0.001f) return true;
	for (const float Tyre : Damage.Tyres) if (Tyre > 0.02f) return true;
	return false;
}

bool AAusterityCar::HasFreeDoor(const AActor* Who) const
{
	FCollisionQueryParams Query(SCENE_QUERY_STAT(AusterityDoor), false, this);
	if (Who) Query.AddIgnoredActor(Who);
	for (const int32 Side : {-1, 1})
		if (!GetWorld()->OverlapAnyTestByObjectType(DoorStand(Side).GetLocation() + FVector(0, 0, 100), FQuat::Identity,
			FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects), FCollisionShape::MakeCapsule(26, 70), Query)) return true;
	return false;
}

/** The whole job in one go: a hold of the button, then everything is straight again. Dents that are left alone stay. */
void AAusterityCar::Mend(float Dt, float Seconds)
{
	if (Mending <= 0) UAusterityEvents::Send(this, TEXT("vehicle.repair"), TEXT("start"), 0, GetActorLocation(), this);
	Mending += Dt / FMath::Max(0.1f, Seconds);
	LastMend = GetWorld()->GetTimeSeconds();
	if (Mending < 1) return;
	Mending = 0;
	Damage = FAusterityCarDamage();
	Damage.Alignment.Init(0, FAusterityCarFrame::MaxWheels);
	Damage.Tyres.Init(0, FAusterityCarFrame::MaxWheels);
	Damage.Temperature = 0.4f;
	bFlooded = false;
	Dress->ShowDamage(*this);
	Notice(Style == 0 ? TEXT("Dacia repaired") : TEXT("Car repaired"));
	UAusterityEvents::Send(this, TEXT("vehicle.repair"), TEXT("done"), 1, GetActorLocation(), this);
	UAusterityEvents::Send(this, TEXT("action"), TEXT("repair"), 1, GetActorLocation(), this);
}

/** Tyres let go and, in a hit that would write the car off, a wheel goes its own way. */
void AAusterityCar::HurtWheel(int32 Wheel, float Amount, const FVector& Push)
{
	if (!Damage.Tyres.IsValidIndex(Wheel) || Wheel >= Shown.WheelCount || (Damage.LostWheels & (1 << Wheel))) return;
	const float Was = Damage.Tyres[Wheel];
	Damage.Tyres[Wheel] = FMath::Min(1.f, Was + Amount * 0.35f);
	const FVector Hub = GetActorTransform().TransformPosition(FVector(Shown.Wheels[Wheel].Contact) * 100);
	if (Was < 0.75f && Damage.Tyres[Wheel] >= 0.75f)
	{
		Damage.Tyres[Wheel] = 1;
		UAusterityEvents::Send(this, TEXT("vehicle.tyre"), NAME_None, 1, Hub, this);
		if (Driver == EAusterityDriver::Player) Notice(TEXT("Tyre burst   /   Hold {call} to repair"));
	}
	// Three wheels still get a careful driver home. Two would not, so only one can go.
	if (Amount < 0.86f || Damage.LostWheels) return;
	Damage.LostWheels |= 1 << Wheel;
	Dress->ShedWheel(*this, Wheel, Push);
	UAusterityEvents::Send(this, TEXT("vehicle.wheel_off"), NAME_None, Wheel, Hub, this);
	if (Driver == EAusterityDriver::Player) Notice(TEXT("Wheel lost   /   Hold {call} to repair"));
}
