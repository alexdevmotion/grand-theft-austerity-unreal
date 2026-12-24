#include "AusterityCarCamera.h"

#include "AusterityCar.h"
#include "AusterityCarBody.h"
#include "AusteritySettings.h"
#include "AusterityVehicleWorld.h"
#include "Camera/CameraTypes.h"
#include "Engine/World.h"

namespace
{
	double Ease(double From, double To, double Rate, double Dt) { return From + (To - From) * (1 - FMath::Exp(-Rate * Dt)); }
	double EaseAngle(double From, double To, double Rate, double Dt)
	{
		return FMath::UnwindDegrees(From + FMath::FindDeltaAngleDegrees(From, To) * (1 - FMath::Exp(-Rate * Dt)));
	}
}

void FAusteritySpring::Follow(const FVector& Goal, double Hz, double Damping, double Dt)
{
	// Small exact-enough steps, so 30 and 120 fps settle alike.
	const double W = 2 * PI * Hz;
	const int32 Parts = FMath::Clamp(FMath::CeilToInt32(Dt * 240), 1, 24);
	const double H = Dt / Parts;
	for (int32 Part = 0; Part < Parts; ++Part)
	{
		Rate = (Rate + (Goal - Value) * (W * W * H)) / (1 + 2 * Damping * W * H + W * W * H * H);
		Value += Rate * H;
	}
}

void UAusterityCarCamera::Turn(const FVector2D& By, bool bStick)
{
	const double Dt = GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.016;
	const FAusterityPreferences& Choice = UAusteritySettings::Read(this);
	const double Scale = bStick ? 150 * Dt * Choice.StickSpeed : 0.12 * Choice.MouseSpeed;
	if (By.SizeSquared() < (bStick ? 0.02 : 1e-6)) return;
	Offset.X = FMath::UnwindDegrees(Offset.X + By.X * Scale);
	Offset.Y = FMath::Clamp(Offset.Y + By.Y * Scale * (Choice.bInvertLook ? -1 : 1), -50.0, 55.0);
	Idle = 0;
}

void UAusterityCarCamera::Jolt(const FVector& Direction, float Speed)
{
	Shake.Rate += Direction * FMath::Min(Speed, 9.f) * 9 * Movement;
	Head.Rate += Direction * FMath::Min(Speed, 6.f) * 6 * Movement;
}

void UAusterityCarCamera::Look(const AAusterityCar& Car, float Dt, FMinimalViewInfo& Out)
{
	Idle += Dt;
	const FAusterityPreferences& Choice = UAusteritySettings::Read(&Car);
	Movement = Choice.bReducedMotion ? 0 : Choice.CameraShake;
	Stabilise = Choice.bReducedMotion ? 1 : 0.65f;
	FieldOfView = Car.View() == EAusterityView::Chase ? Choice.FieldOfView : Choice.SeatFieldOfView;
	const double Speed = FMath::Abs(Car.Frame().Velocity.X);
	// The view returns ahead on its own once the car moves and the hand has left the mouse.
	if (Idle > (Car.View() == EAusterityView::Chase ? 1.5f : 0.9f) && Speed > 2.5)
	{
		Offset.X = EaseAngle(Offset.X, 0, 2.6, Dt);
		Offset.Y = Ease(Offset.Y, 0, 2.6, Dt);
	}
	Shake.Follow(FVector::ZeroVector, 3.2, 0.32, Dt);
	if (Car.View() == EAusterityView::Chase) Chase(Car, Dt, Out);
	else Inside(Car, Dt, Out, Car.View() == EAusterityView::Bonnet);
	bFresh = false;
}

void UAusterityCarCamera::Chase(const AAusterityCar& Car, float Dt, FMinimalViewInfo& Out)
{
	const FAusterityCarFrame& Frame = Car.Frame();
	const FVector Size = Car.Model().Size * 100;
	const FTransform Pose = Car.GetActorTransform();
	const double Speed = Frame.Velocity.X;
	const FRotator Rot = Pose.Rotator();
	const FVector Flow = Pose.TransformVectorNoScale(FVector(Frame.Velocity));

	// Stay behind the way the car travels, so a slide shows its angle.
	double Goal = Rot.Yaw;
	if (Speed > 3)
	{
		const double Drift = FMath::FindDeltaAngleDegrees(Rot.Yaw, Flow.Rotation().Yaw);
		Goal += FMath::Clamp(Drift, -40.0, 40.0) * 0.55 * FMath::Clamp((Speed - 3) / 6, 0.0, 1.0);
	}
	// Look into the bend. More with speed, so the next apex is in view.
	const double Into = FMath::Clamp(FMath::RadiansToDegrees(double(Frame.Spin.Z)) * 0.3 + Frame.Steer * 7, -17.0, 17.0)
		* FMath::Clamp(Speed / 8, 0.0, 1.0);
	const double Slope = FMath::Clamp(Rot.Pitch, -18.0, 18.0) * 0.8;
	const double Long = (Size.X * 0.5 + 215 + Size.Z * 0.75) * Distance;
	const double Pace = FMath::Clamp(Speed / 38, 0.0, 1.0);
	// The camera has its own weight. It is left behind when the car pulls away and catches up under braking.
	const double Pull = FMath::Clamp(double(Frame.Felt.X) * 7.0, -55.0, 42.0) * Movement;
	const FVector Centre = Pose.TransformPositionNoScale(FVector(0, 0, Size.Z * 0.72));

	if (bFresh)
	{
		Orbit = Goal;
		Pitch = Slope;
		Lead = Into;
		Fast = Pace;
		Behind = 0;
		Height = Centre.Z;
		HeightRate = 0;
		Reach = Long;
		Shake = FAusteritySpring();
	}
	Orbit = EaseAngle(Orbit, Goal, 4.2 + 2.6 * Pace, Dt);
	Pitch = Ease(Pitch, Slope, 3.2, Dt);
	Lead = Ease(Lead, Into, 3.4, Dt);
	Fast = Ease(Fast, Pace, 1.6, Dt);
	Behind = Ease(Behind, Pull, 3.0, Dt);
	// Bumps move the car in the frame. The road's own rise and fall moves the camera.
	{
		const double W = 2 * PI * 2.1;
		const int32 Parts = FMath::Clamp(FMath::CeilToInt32(Dt * 240), 1, 24);
		const double H = Dt / Parts;
		const double Climb = Flow.Z * 100;
		for (int32 Part = 0; Part < Parts; ++Part)
		{
			HeightRate = (HeightRate + (Centre.Z - Height) * W * W * H + Climb * 2 * W * H) / (1 + 2 * W * H + W * W * H * H);
			Height += HeightRate * H;
		}
		if (FMath::Abs(Height - Centre.Z) > 160) Height = Centre.Z;
	}

	const double Turned = Offset.X + (bLookBack ? 180 : 0);
	const FRotator Arm(-9.5 + Pitch * 0.85 + Offset.Y * 0.8, Orbit + Turned, 0);
	const FVector Pivot(Centre.X, Centre.Y, Height + 34);
	const double Want = Long * (1 + 0.1 * Fast) + (bLookBack ? 0 : Behind);
	const FVector Back = -Arm.Vector();

	// Walls push the camera in at once and let it out slowly.
	double Free = Want;
	FHitResult Hit;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(AusterityCamera), false, &Car);
	FCollisionResponseParams Solid;
	Solid.CollisionResponse.SetAllChannels(ECR_Ignore);
	Solid.CollisionResponse.SetResponse(ECC_WorldStatic, ECR_Block);
	if (Car.GetWorld()->SweepSingleByChannel(Hit, Pivot, Pivot + Back * Want, FQuat::Identity, ECC_Camera,
		FCollisionShape::MakeSphere(22), Query, Solid) && !Hit.bStartPenetrating) Free = FMath::Max(95.0, double(Hit.Distance));
	Reach = Free < Reach ? Free : Ease(Reach, Free, 3.0, Dt);

	Out.Location = Pivot + Back * Reach + Shake.Value;
	const double Side = FMath::Abs(FMath::UnwindDegrees(Turned)) < 60 ? 1 : 0;
	Out.Rotation = FRotator(Arm.Pitch + 3.5 - (Want - Reach) * 0.02, Arm.Yaw + Lead * Side, FMath::Clamp(-Lead * 0.05, -1.0, 1.0) * Movement);
	Out.FOV = FieldOfView + 9 * Fast;
}

void UAusterityCarCamera::Inside(const AAusterityCar& Car, float Dt, FMinimalViewInfo& Out, bool bBonnet)
{
	const FAusterityCarFrame& Frame = Car.Frame();
	const FTransform Pose = Car.GetActorTransform();
	const FRotator Rot = Pose.Rotator();
	const FVector Eye = bBonnet ? Car.Body()->BonnetEye() : Car.Body()->DriverEye();
	if (bFresh)
	{
		Head = Nod = Shake = FAusteritySpring();
		Pitch = Rot.Pitch;
		Reach = Rot.Roll;
		Lead = 0;
	}
	// The neck gives a few centimetres to braking, bends and bumps.
	const FVector Felt(Frame.Felt.X, Frame.Felt.Y, Frame.Felt.Z - 9.81);
	const double Loose = bBonnet ? 0 : Movement;
	const FVector Give(FMath::Clamp(-Felt.X * 0.55, -5.5, 4.0), FMath::Clamp(-Felt.Y * 0.5, -4.5, 4.5), FMath::Clamp(-Felt.Z * 0.22, -2.4, 2.4));
	Head.Follow(Give * Loose, 2.4, 0.72, Dt);
	Nod.Follow(FVector(FMath::Clamp(Felt.X * 0.16, -1.6, 1.3), 0, FMath::Clamp(Felt.Y * 0.14, -1.3, 1.3)) * Loose, 2.0, 0.8, Dt);

	// Eyes hold the horizon while the body rocks around them. A steady slope is still a slope.
	Pitch = Ease(Pitch, Rot.Pitch, 1.6, Dt);
	Reach = Ease(Reach, Rot.Roll, 1.6, Dt);
	const double Keep = FMath::Clamp(Stabilise, 0.f, 1.f);
	const double SeenPitch = FMath::Lerp(Rot.Pitch, Pitch, Keep);
	const double SeenRoll = FMath::Lerp(Rot.Roll, Reach * 0.6, Keep);

	const double Into = FMath::Clamp(Frame.Steer * 11.0 + FMath::RadiansToDegrees(double(Frame.Spin.Z)) * 0.16, -16.0, 16.0)
		* FMath::Clamp(double(FMath::Abs(Frame.Velocity.X)) / 6, 0.0, 1.0);
	Lead = Ease(Lead, bBonnet ? Into * 0.4 : Into, 4.0, Dt);

	const double Turned = FMath::Clamp(Offset.X, -150.0, 150.0) + (bLookBack ? 172 : 0);
	// Looking round the seat takes the head towards the middle of the car.
	const double Lean = FMath::Sin(FMath::DegreesToRadians(FMath::Clamp(FMath::Abs(Turned) - 70, 0.0, 90.0))) * 13;
	const FVector Local = Eye + Head.Value + FVector(0, Lean, 0);
	Out.Location = Pose.TransformPositionNoScale(Local) + Shake.Value * (bBonnet ? 0.3 : 0.12);
	const double Base = bBonnet ? -2.5 : -4.0;
	Out.Rotation = FRotator(SeenPitch * FMath::Cos(FMath::DegreesToRadians(Turned)) + Base + Offset.Y + Nod.Value.X,
		Rot.Yaw + Lead * (FMath::Abs(Turned) < 40 ? 1 : 0) + Turned, SeenRoll * FMath::Cos(FMath::DegreesToRadians(Turned)) + Nod.Value.Z);
	Out.FOV = FieldOfView;
	Out.PerspectiveNearClipPlane = 2.5f;
}
