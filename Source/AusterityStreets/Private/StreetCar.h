#pragma once

#include "AusterityInterfaces.h"
#include "CoreMinimal.h"
#include "Core/Geometry.h"
#include "Core/Wheelman.h"
#include "GameFramework/Pawn.h"

/** Metres and radians in the street rules, centimetres and degrees in the engine. The axes are the same. */
namespace StreetUnits
{
	inline FVector To(const Streets::Vec& V) { return FVector(V.x, V.y, V.z) * 100; }
	inline Streets::Vec From(const FVector& V) { return { V.X * 0.01, V.Y * 0.01, V.Z * 0.01 }; }
	inline Streets::Pose From(const FTransform& T) { return { From(T.GetLocation()), FMath::DegreesToRadians(T.Rotator().Yaw) }; }
	inline FTransform To(const Streets::Pose& P) { return FTransform(FRotator(0, FMath::RadiansToDegrees(P.yaw), 0), To(P.at)); }
}

/**
 * A real car driven by the rules. The vehicle module is not a dependency, so the few things that
 * IAusterityVehicle does not cover (style, lamps, horn, siren) are set by property name.
 */
struct FStreetCar
{
	TWeakObjectPtr<APawn> Actor;
	/** Somebody with a body at the wheel, for cars close enough to be stopped. */
	TWeakObjectPtr<AActor> Driver;
	/** Whoever is climbing in while the driver is still there. */
	TWeakObjectPtr<AActor> Taker;
	Streets::Wheelman Hands;

	static UClass* CarClass();
	/** Null if the vehicle module has no car yet. */
	static APawn* Spawn(UWorld* World, int32 Style, const Streets::Pose& Where, double Speed, const TCHAR* Edition = nullptr);

	IAusterityVehicle* Car() const { return Cast<IAusterityVehicle>(Actor.Get()); }
	bool IsValid() const { return Actor.IsValid(); }
	Streets::Pose Pose() const { return StreetUnits::From(Actor->GetActorTransform()); }
	/** Along the bonnet, m/s. */
	double Speed() const;
	Streets::Vec Velocity() const { return StreetUnits::From(Actor->GetVelocity()); }
	void Launch(double Speed) const;
	void Place(const Streets::Pose& Where, double Speed) const;
	void Flag(FName Property, bool bOn) const;
	void Indicate(int32 Side) const;
	void Hazards() const;

	/** Steer the rear axle through a point and hold a speed. `Push` is the wanted acceleration, m/s2. */
	void Drive(const Streets::Vec& Aim, double Wish, double Push, double Base, double Dt);
	void Stop() const;
	/** Put a body behind the wheel, or take it away. */
	void Crew(FName Id);
	void Uncrew();
	/** The car is stopping for somebody, or its driver is on the way out. */
	bool IsBeingTaken() const;
	void Destroy();
};
