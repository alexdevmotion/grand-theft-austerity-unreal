#include "Algo/BinarySearch.h"
#include "AusterityCar.h"
#include "AusterityCourse.h"
#include "AusterityVehicleWorld.h"
#include "austerity_sim.h"

void FAusterityLine3::Finish()
{
	const int32 Count = Points.Num();
	Along.SetNumZeroed(Count);
	Bend.SetNumZeroed(Count);
	for (int32 I = 1; I < Count; ++I) Along[I] = Along[I - 1] + FVector::Dist(Points[I], Points[I - 1]) / 100;
	for (int32 I = 1; I + 1 < Count; ++I)
	{
		const FVector2D A(Points[I] - Points[I - 1]), B(Points[I + 1] - Points[I]);
		const double Run = (A.Size() + B.Size()) / 200;
		if (Run > 1e-4) Bend[I] = FMath::Atan2(A.X * B.Y - A.Y * B.X, A.X * B.X + A.Y * B.Y) / Run;
	}
}

FVector FAusterityLine3::At(double Metres) const
{
	if (Points.IsEmpty()) return FVector::ZeroVector;
	const int32 I = FMath::Clamp(Algo::UpperBound(Along, Metres) - 1, 0, FMath::Max(0, Points.Num() - 2));
	if (Points.Num() < 2) return Points[0];
	const double Part = Along[I + 1] - Along[I];
	// Past either end the line carries on straight.
	return FMath::Lerp(Points[I], Points[I + 1], Part > 1e-6 ? (Metres - Along[I]) / Part : 0);
}

double FAusterityLine3::BendAt(double Metres) const
{
	if (Bend.IsEmpty() || Metres < 0 || Metres > Length()) return 0;
	return Bend[FMath::Clamp(Algo::UpperBound(Along, Metres) - 1, 0, Bend.Num() - 1)];
}

double FAusterityLine3::Nearest(const FVector& P, double Hint) const
{
	double Best = Hint, Closest = TNumericLimits<double>::Max();
	const int32 From = FMath::Max(0, Algo::LowerBound(Along, Hint - 6));
	for (int32 I = From; I + 1 < Points.Num() && Along[I] < Hint + 18; ++I)
	{
		const FVector Way = Points[I + 1] - Points[I];
		const double T = FMath::Clamp(FVector::DotProduct(P - Points[I], Way) / FMath::Max(1e-6, Way.SizeSquared()), 0.0, 1.0);
		const double Away = FVector::DistSquared(P, Points[I] + Way * T);
		if (Away >= Closest) continue;
		Closest = Away;
		Best = Along[I] + T * Way.Size() / 100;
	}
	return Best;
}

FAusterityDriveInput FAusterityDriverModel::Follow(const AAusterityCar& Car, const FAusterityLine3& Line, float Dt)
{
	FAusterityDriveInput Out;
	const AusVehicleParams& P = *Car.Model().Params;
	const FAusterityCarFrame& Frame = Car.Frame();
	const double Speed = FMath::Max(0.0, double(Frame.Velocity.X));
	const FTransform Pose = Car.GetActorTransform();
	Progress = Line.Nearest(Pose.GetLocation(), Progress);

	// Steer for a point further ahead the faster the car goes.
	const double Wheelbase = P.axle_x[0] - P.axle_x[P.wheel_count / 2 - 1];
	const double Ahead = FMath::Clamp(Wheelbase * 0.9 + Speed * 0.42, 2.6, 26.0);
	// The line is a plan view. Taken at the car's own height, or a car that leans on a slope would see it move sideways.
	const auto Seen = [&](double Metres)
	{
		FVector Point = Line.At(Metres);
		Point.Z = Pose.GetLocation().Z;
		return Pose.InverseTransformPositionNoScale(Point) / 100;
	};
	const FVector Goal = Seen(Progress + Ahead);
	const FVector Here = Seen(Progress);
	Error = -Here.Y;
	const double Reach = FMath::Max(1.0, FVector2D(Goal).SizeSquared());
	const double Bend = 2 * Goal.Y / Reach;
	// A car that runs wide needs more wheel than geometry says.
	const double Angle = FMath::Atan(Bend * Wheelbase) + Bend * Speed * Speed * 0.0026;
	// The steering aid takes lock away with speed. Ask for what is left of it.
	const double Turned = Frame.Wheels[0].Steer * 0.5 + Frame.Wheels[1].Steer * 0.5;
	const double Lock = FMath::Abs(Frame.Steer) > 0.08 ? FMath::Clamp(Turned / Frame.Steer, 0.2 * P.steer_lock, 1.2 * P.steer_lock) : P.steer_lock;
	Sum = FMath::Clamp(Sum + (Angle - Turned) * Dt * 3.0, -0.4, 0.4) * FMath::Exp(-Dt * 0.6);
	const double Wheel = FMath::Clamp((Angle + Sum) / Lock, -1.0, 1.0);

	// The slowest place within stopping distance sets the speed.
	double Limit = Pace;
	const double Far = Speed * Speed / (2 * Braking) + 12;
	for (double Next = 0; Next < Far; Next += 1)
	{
		const double Turn = FMath::Abs(Line.BendAt(Progress + Next));
		double Allowed = Turn > 1e-4 ? FMath::Sqrt(Cornering / Turn) : 1000;
		if (bStopAtEnd && Progress + Next > Line.Length() - 0.4) Allowed = 0;
		Limit = FMath::Min(Limit, FMath::Sqrt(Allowed * Allowed + 2 * Braking * FMath::Max(0.0, Next - 1.5)));
	}
	const double Gap = Limit - Speed;
	Out.Throttle = FMath::Clamp(0.18 + Gap * 0.45, 0.0, 1.0);
	Out.Brake = Gap < -0.5 ? FMath::Clamp(-Gap * 0.28, 0.0, 1.0) : 0;
	if (Out.Brake > 0) Out.Throttle = 0;
	if (bStopAtEnd && Progress > Line.Length() - 0.5) Out.Throttle = 0, Out.Brake = 0.7;
	Out.Steer = Wheel;
	if (bKeys)
	{
		// A key is down or up. Aim at the rack position a stick would have asked for.
		const double Off = Wheel - Frame.Steer;
		const double Slack = 0.045;
		Out.Steer = Off > Slack ? 1 : Off < -Slack ? -1 : FMath::Abs(Wheel) > 0.1 && FMath::Abs(Off) < Slack ? FMath::Sign(Wheel) * (FMath::Fmod(Frame.Time * 14, 1.0) < 0.5) : 0;
		Out.Throttle = Out.Throttle > 0.4 ? 1 : 0;
		Out.Brake = Out.Brake > 0.3 ? 1 : 0;
		Out.bDigital = true;
	}
	return Out;
}
