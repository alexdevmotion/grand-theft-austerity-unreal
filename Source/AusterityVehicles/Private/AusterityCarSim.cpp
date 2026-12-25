#include "AusterityCarSim.h"

#include "AusterityLog.h"
#include "Chaos/Framework/Parallel.h"
#include "Engine/World.h"
#include "PBDRigidsSolver.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "PhysicsProxy/SingleParticlePhysicsProxy.h"

namespace
{
	constexpr double Metre = 100;
	/** N to kg cm/s2, and N m to kg cm2/s2. */
	constexpr double Newton = 100;
	constexpr double NewtonMetre = 10000;
	constexpr double Gravity = 9.81;
	/** The hub cannot follow a kerb faster than this. The tyre squashes instead. */
	constexpr double HubUp = 3.2;
	constexpr double HubDown = 3.0;
	/** Vertical tyre stiffness, N/m, and the deepest squash that still pushes harder. */
	constexpr double TyreSpring = 165000;
	constexpr double TyreSquash = 0.05;

	double Random(int64 X, int64 Y)
	{
		uint64 H = uint64(X) * 0x9E3779B97F4A7C15ull ^ uint64(Y) * 0xC2B2AE3D27D4EB4Full;
		H ^= H >> 29;
		H *= 0xBF58476D1CE4E5B9ull;
		H ^= H >> 32;
		return double(H & 0xFFFFFF) / 0x7FFFFF - 1;
	}
	/** Smooth bumps between -1 and 1, one every Size metres. */
	double Bumps(double X, double Y, double Size)
	{
		X /= Size;
		Y /= Size;
		const int64 I = FMath::FloorToInt64(X), J = FMath::FloorToInt64(Y);
		const double U = FMath::SmoothStep(0.0, 1.0, X - I), V = FMath::SmoothStep(0.0, 1.0, Y - J);
		return FMath::Lerp(FMath::Lerp(Random(I, J), Random(I + 1, J), U), FMath::Lerp(Random(I, J + 1), Random(I + 1, J + 1), U), V);
	}
	/**
	 * The unevenness that is too fine to model, metres. The tyre swallows most of a small stone,
	 * so the short waves are lower than the ones on the ground.
	 */
	double Uneven(uint8 Surface, double X, double Y)
	{
		switch (Surface)
		{
		case AUS_SURFACE_ASPHALT: return 0.0055 * Bumps(X, Y, 5.3) + 0.002 * Bumps(X, Y, 1.1);
		case AUS_SURFACE_CONCRETE: return 0.004 * Bumps(X, Y, 3.7) + 0.0018 * Bumps(X, Y, 0.8);
		case AUS_SURFACE_COBBLE: return 0.009 * Bumps(X, Y, 1.9) + 0.0042 * Bumps(X, Y, 0.42) + 0.0024 * Bumps(X, Y, 0.17);
		case AUS_SURFACE_GRAVEL: return 0.012 * Bumps(X, Y, 2.4) + 0.006 * Bumps(X, Y, 0.55);
		case AUS_SURFACE_DIRT:
		case AUS_SURFACE_MUD: return 0.02 * Bumps(X, Y, 2.9) + 0.008 * Bumps(X, Y, 0.7);
		case AUS_SURFACE_GRASS:
		case AUS_SURFACE_SNOW: return 0.024 * Bumps(X, Y, 3.4) + 0.008 * Bumps(X, Y, 0.9);
		case AUS_SURFACE_SAND: return 0.028 * Bumps(X, Y, 2.7);
		case AUS_SURFACE_POTHOLE: return 0.006 * Bumps(X, Y, 0.3);
		default: return 0;
		}
	}

	/** Where around the tread the road is felt, as a share of the wheel radius. The middle comes first. */
	constexpr double Offsets[] = {0, 0.34, -0.34, 0.64, -0.64, 0.88, -0.88};
}

float FAusterityRoad::WaterAt(const FVector& Point, float Film) const
{
	float Depth = Film;
	const FIntPoint Key(FMath::FloorToInt32(Point.X / Cell), FMath::FloorToInt32(Point.Y / Cell));
	if (const TArray<int32>* Near = Cells.Find(Key))
	{
		for (const int32 Index : *Near)
		{
			const FAusterityPuddle& Puddle = Puddles[Index];
			if (FMath::Abs(Point.Z - Puddle.Centre.Z) > 60) continue;
			const float Away = FVector::Dist2D(Point, Puddle.Centre) / FMath::Max(1.f, Puddle.Radius);
			if (Away < 1) Depth = FMath::Max(Depth, Puddle.Depth * (1 - Away * Away));
		}
	}
	return Depth;
}

FAusterityCarSim::FAusterityCarSim(const AusVehicleParams& InParams, const AusVehicleDerived& InDerived)
	: Params(InParams), Derived(InDerived)
{
	Start();
}

void FAusterityCarSim::Start()
{
	aus_vehicle_state_init(&Params, &State);
	aus_vehicle_output_init(&Output);
	aus_vehicle_contact_init(&Contact);
	aus_driver_input_init(&Input);
	for (FWheel& Wheel : Wheels) Wheel = FWheel();
	Still = 0;
	bStarted = false;
}

FVector FAusterityCarSim::Hub(int32 Wheel, double Compression) const
{
	const int32 Axle = Wheel / 2;
	const double Side = Wheel % 2 ? 0.5 : -0.5;
	return FVector(Params.axle_x[Axle], Side * Params.track[Axle], Derived.hub_droop_z[Axle] + Compression);
}

FAusterityCarSim::FTouch FAusterityCarSim::Feel(const UWorld* World, const FAusterityRoad& Road, const FTransform& Pose,
	int32 Wheel, double Steer, int32 Rays) const
{
	const int32 Axle = Wheel / 2;
	const double Radius = Params.wheel_radius[Axle];
	const double Travel = Params.travel[Axle];
	// Start above the highest place the hub can reach, but inside the wheel arch.
	const double Above = Travel + 0.12;
	const double Below = Radius + 0.04;
	const FVector Droop = Hub(Wheel, 0);
	const FVector Up = Pose.GetUnitAxis(EAxis::Z);
	const FVector Along = Pose.TransformVectorNoScale(FVector(FMath::Cos(Steer), FMath::Sin(Steer), 0));
	const FVector Centre = Pose.TransformPositionNoScale(Droop * Metre);

	FTouch Best;
	Best.Needed = -1;
	int32 Chosen = 0;
	for (int32 Ray = 0; Ray < FMath::Min<int32>(Rays, UE_ARRAY_COUNT(Offsets)); ++Ray)
	{
		const double Offset = Offsets[Ray] * Radius;
		const FVector From = Centre + Along * (Offset * Metre) + Up * (Above * Metre);
		const FVector To = Centre + Along * (Offset * Metre) - Up * (Below * Metre);
		FHitResult Hit;
		if (!World->LineTraceSingleByChannel(Hit, From, To, ECC_GameTraceChannel1, Query, Responses) || Hit.bStartPenetrating)
			continue;
		// Height of the road below the hub at full droop, then how far the round tyre must rise to clear it.
		const double Height = Above - Hit.Distance / Metre;
		const double Rise = FMath::Sqrt(FMath::Max(0.0, Radius * Radius - Offset * Offset));
		const double Needed = Height + Rise;
		if (Needed <= Best.Needed) continue;
		Best.bHit = Needed > 0;
		Best.Needed = Needed;
		Best.Point = Hit.ImpactPoint;
		Best.Normal = Hit.ImpactNormal;
		Best.Push = (Up * Rise - Along * Offset).GetSafeNormal();
		Chosen = Ray;
		const UPhysicalMaterial* Material = Hit.PhysMaterial.Get();
		const uint8* Known = Material ? Road.Surfaces.Find(Material) : nullptr;
		Best.Surface = Known ? *Known : AUS_SURFACE_ASPHALT;
	}
	if (Best.bHit) Best.Needed += Uneven(Best.Surface, Best.Point.X / Metre, Best.Point.Y / Metre);
	// On an even road the surface decides. On an edge the tyre is pushed towards its own hub.
	if (Chosen == 0 || FVector::DotProduct(Best.Push, Best.Normal) > 0.97) Best.Push = Best.Normal;
	// Never let a wall lift the car.
	if (FVector::DotProduct(Best.Push, Up) < 0.35) Best.Push = (Best.Push + Up * 0.6).GetSafeNormal();
	return Best;
}

void FAusterityCarSim::Step(const UWorld* World, const FAusterityRoad& Road, float Film,
	const Chaos::FRigidBodyHandle_Internal& Body, const FAusterityCarControl& Control, double Dt, FAusterityCarFrame& Out,
	FAusterityCarPush& Push)
{
	if (Control.Epoch != Epoch)
	{
		Epoch = Control.Epoch;
		Start();
	}
	++Steps;

	const FTransform Pose(Body.R(), Body.X());
	const FVector Ahead = Pose.GetUnitAxis(EAxis::X), Side = Pose.GetUnitAxis(EAxis::Y), Up = Pose.GetUnitAxis(EAxis::Z);
	const FVector Mass = Pose.TransformPositionNoScale(FVector(Body.CenterOfMass()));
	const FVector V = Body.V(), W = Body.W();
	const FVector Local = Pose.InverseTransformVectorNoScale(V) / Metre;
	const FVector Turn = Pose.InverseTransformVectorNoScale(W);

	Out.Car = Control.Car;
	Out.Step = Steps;
	Out.WheelCount = Params.wheel_count;
	Out.Position = Body.X();
	Out.Rotation = Body.R();
	Out.Velocity = FVector3f(Local);
	Out.Spin = FVector3f(-Turn.X, -Turn.Y, Turn.Z);
	Out.bAsleep = Body.ObjectState() == Chaos::EObjectStateType::Sleeping;

	const bool bCalm = Local.SizeSquared() < 0.0016 && Turn.SizeSquared() < 0.0009;
	Still = Control.bMayRest && bCalm ? Still + Dt : 0;
	const bool bRest = Out.bAsleep && Control.bMayRest;

	if (!bRest)
	{
		Input.steer = Control.Steer;
		Input.throttle = Control.Throttle;
		Input.brake = Control.Brake;
		Input.clutch = Control.Clutch;
		Input.aid_steer = Control.AidSteer;
		Input.aid_traction = Control.AidTraction;
		Input.aid_brake = Control.AidBrake;
		Input.flags = Control.Flags;
		if (!bStarted)
		{
			ShiftsUp = Control.ShiftsUp;
			ShiftsDown = Control.ShiftsDown;
		}
		Input.shift = FMath::Clamp((Control.ShiftsUp - ShiftsUp) - (Control.ShiftsDown - ShiftsDown), -1, 1);
		ShiftsUp = Control.ShiftsUp;
		ShiftsDown = Control.ShiftsDown;

		State.damage_front = Control.Front;
		State.damage_rear = Control.Rear;
		State.damage_left = Control.Left;
		State.damage_right = Control.Right;
		State.fuel = Control.Health > 0 ? Control.Fuel : 0;
		if (Control.Health < 1) Input.throttle *= FMath::Lerp(0.35, 1.0, double(Control.Health));

		FVector Road3 = FVector::ZeroVector;
		FTouch Touches[AUS_MAX_WHEELS];
		Contact.velocity_x = Local.X;
		Contact.velocity_y = Local.Y;
		Contact.velocity_z = Local.Z;
		Contact.yaw_rate = Turn.Z;
		for (uint32 Index = 0; Index < Params.wheel_count; ++Index)
		{
			FWheel& Wheel = Wheels[Index];
			FTouch& Touch = Touches[Index];
			AusWheelContact& At = Contact.wheels[Index];
			State.tyre_damage[Index] = Control.Tyres[Index];
			if (!(Control.LostWheels & (1u << Index)))
				Touch = Feel(World, Road, Pose, Index, Output.wheels[Index].steer_angle, Control.RaysPerWheel);

			const double Limit = Params.travel[Index / 2] + 0.03;
			const double Needed = Touch.bHit ? FMath::Min(Touch.Needed, Limit + TyreSquash) : 0;
			const double Last = Wheel.Compression;
			Wheel.Ground = Needed;
			if (!Wheel.bSeen)
			{
				Wheel.Compression = FMath::Min(Needed, Limit);
				Wheel.bSeen = true;
			}
			else Wheel.Compression = FMath::Clamp(FMath::Min(Needed, Limit), Last - HubDown * Dt, Last + HubUp * Dt);
			const double Rate = bStarted ? (Wheel.Compression - Last) / Dt : 0;
			// The damper sees the rubber's version of the road, not each stone.
			Wheel.Rate += (Rate - Wheel.Rate) * (1 - FMath::Exp(-Dt / 0.006));

			At.grounded = Touch.bHit && Needed > Wheel.Compression - 0.012;
			Wheel.bEdge = Needed - Last > 0.018;
			At.surface = Touch.Surface;
			At.compression = Wheel.Compression;
			At.compression_speed = Wheel.Rate;
			At.water = 0;
			At.loose = Touch.Surface >= AUS_SURFACE_GRAVEL && Touch.Surface <= AUS_SURFACE_MUD ? 0.5 : 0;
			At.load_override = 0;
			At.velocity_x = At.velocity_y = 0;
			if (At.grounded)
			{
				const FVector Point = Pose.InverseTransformVectorNoScale(V + FVector::CrossProduct(W, Touch.Point - Mass)) / Metre;
				At.velocity_x = Point.X;
				At.velocity_y = Point.Y;
				At.water = Road.WaterAt(Touch.Point, Film);
				Road3 += Touch.Normal;
			}
		}
		const FVector Slope = Road3.IsNearlyZero() ? FVector::UpVector : Road3.GetSafeNormal();
		const FVector FlatAhead = FVector(Ahead.X, Ahead.Y, 0).GetSafeNormal();
		const FVector FlatSide(-FlatAhead.Y, FlatAhead.X, 0);
		const double Rise = FMath::Max(0.2, Slope.Z);
		Contact.grade = -FVector::DotProduct(Slope, FlatAhead) / Rise;
		Contact.camber = -FVector::DotProduct(Slope, FlatSide) / Rise;

		// An open differential gives all it has to the wheel that turns most easily. With one front wheel torn off, or
		// hanging over a kerb, a front-wheel-drive car would stand there with its engine howling. A lost wheel's hub is
		// held for good, and one in the air is held at walking pace, as a driver does with a touch of the brake.
		AusVehicleParams Held = Params;
		for (uint32 Left = 0; Left + 1 < Params.wheel_count; Left += 2)
		{
			const bool bLost = (Control.LostWheels >> Left) & 3u;
			const double A = Contact.wheels[Left].grounded ? Output.wheels[Left].load : 0;
			const double B = Contact.wheels[Left + 1].grounded ? Output.wheels[Left + 1].load : 0;
			const bool bLight = FMath::Min(A, B) < 0.25 * FMath::Max(A, B);
			const double Hold = bLost ? 1 : bLight ? FMath::Clamp(2 - FMath::Abs(Local.X) / 2, 0.0, 1.0) : 0;
			Held.diff_lock[Left / 2] = FMath::Max(Held.diff_lock[Left / 2], Hold);
		}

		const int32 Result = aus_vehicle_step(&Held, &Input, &Contact, &State, &Output, Dt);
		if (Result != AUS_OK && !bWarned)
		{
			bWarned = true;
			UE_LOG(LogAusterity, Error, TEXT("Vehicle step failed with %d for style %d: %hs"), Result, Params.style,
				Result == AUS_TRAPPED ? aus_rt_last_trap_msg() : "bad argument");
		}
		bStarted = true;

		if (Result == AUS_OK)
		{
			FVector Force = Ahead * Output.drag_x;
			FVector Torque = Ahead * -Output.cargo_roll + Side * -Output.cargo_pitch;
			for (uint32 Index = 0; Index < Params.wheel_count; ++Index)
			{
				if (!Contact.wheels[Index].grounded) continue;
				const FTouch& Touch = Touches[Index];
				const AusWheelOutput& Tyre = Output.wheels[Index];
				// Bent arms steer the wheel a little on their own. Its force turns with it.
				const double Bent = Control.Alignment[Index] + (Index < 2 ? Control.Toe : 0);
				const double Squash = FMath::Clamp(Wheels[Index].Ground - Wheels[Index].Compression, 0.0, TyreSquash);
				const double Support = FMath::Max(0.0, Tyre.force_z) + TyreSpring * Squash;
				const FVector Right = FVector::CrossProduct(Touch.Normal, Ahead).GetSafeNormal();
				const FVector Nose = FVector::CrossProduct(Right, Touch.Normal);
				const double Pull = Bent * Tyre.load * 5.0 * FMath::Min(1.0, FMath::Abs(Local.X) / 3);
				const FVector Tread = Nose * Tyre.force_x + Right * (Tyre.force_y + Pull)
					+ Touch.Push * (Support / FMath::Max(0.45, FVector::DotProduct(Touch.Push, Up)));
				Force += Tread;
				Torque += FVector::CrossProduct((Touch.Point - Mass) / Metre, Tread);
			}
			if (Control.Immersion > 0)
			{
				// Water holds the car back and lifts it a little before it fills.
				const double Deep = Control.Immersion, Weight = Params.mass;
				const double Hold = Weight * (0.4 + 5.5 * Deep) * Deep;
				Force -= V / Metre * Hold * (1 + 0.25 * V.Size() / Metre);
				Force += FVector::UpVector * Weight * Gravity * 0.55 * Deep;
				Torque -= W * Hold * 1.3;
			}
			Push.Force = Force * Newton;
			Push.Torque = Torque * NewtonMetre;
			Push.bPush = true;
		}
		Push.bSleep = Out.bAsleep = Still > 1.2;
	}

	const FVector Change = bStarted && !LastVelocity.IsZero() ? (V - LastVelocity) / (Dt * Metre) : FVector::ZeroVector;
	LastVelocity = V;
	Out.Felt = FVector3f(Pose.InverseTransformVectorNoScale(Change + FVector(0, 0, Gravity)));
	Out.Rpm = Output.rpm;
	Out.Clutch = Output.clutch;
	Out.Throttle = Output.throttle;
	Out.Brake = Output.brake;
	Out.Steer = Output.steer;
	Out.EngineTorque = Output.engine_torque;
	Out.EngineLoad = Output.engine_load;
	Out.Boost = Output.boost;
	Out.Slip = Output.slip;
	Out.SteerFeedback = Output.steer_feedback;
	Out.CargoX = State.cargo_x;
	Out.CargoY = State.cargo_y;
	Out.Gear = Output.gear;
	Out.bShifting = Output.shifting != 0;
	Out.bEngineOn = Output.engine_on != 0;
	Out.bStalled = Output.stalled != 0;
	for (uint32 Index = 0; Index < Params.wheel_count; ++Index)
	{
		const AusWheelOutput& Tyre = Output.wheels[Index];
		FAusterityWheelFrame& Wheel = Out.Wheels[Index];
		Wheel.Compression = Wheels[Index].Compression;
		Wheel.Steer = Tyre.steer_angle;
		Wheel.Angle = State.wheel_angle[Index];
		Wheel.Speed = Tyre.angular_speed;
		Wheel.Load = Tyre.load;
		Wheel.SlipRatio = Tyre.slip_ratio;
		Wheel.SlipAngle = Tyre.slip_angle;
		Wheel.Saturation = Tyre.saturation;
		Wheel.Aquaplane = Tyre.aquaplane;
		Wheel.Surface = Contact.wheels[Index].surface;
		Wheel.bGrounded = Contact.wheels[Index].grounded != 0;
		Wheel.bEdge = Wheels[Index].bEdge;
		Wheel.Contact = FVector3f(Hub(Index, Wheels[Index].Compression) - FVector(0, 0, Params.wheel_radius[Index / 2]));
	}
}

FName FAusterityCarsCallback::GetFNameForStatId() const
{
	const static FLazyName Name("FAusterityCarsCallback");
	return Name;
}

void FAusterityCarsCallback::OnPreSimulate_Internal()
{
	const FAusterityCarsInput* In = GetConsumerInput_Internal();
	if (!In || !In->World || !In->Road || In->Cars.IsEmpty()) return;

	const double Dt = GetDeltaTime_Internal();
	FAusterityCarsOutput& Result = GetProducerOutputData_Internal();
	Result.Cars.Reset();
	Result.Cars.SetNum(In->Cars.Num());
	const double Now = GetSimTime_Internal();
	TArray<FAusterityCarPush, TInlineAllocator<32>> Pushes;
	Pushes.SetNum(In->Cars.Num());
	Chaos::PhysicsParallelFor(In->Cars.Num(), [&](int32 Index)
	{
		const FAusterityCarControl& Control = In->Cars[Index];
		Chaos::FRigidBodyHandle_Internal* Body = Control.Proxy ? Control.Proxy->GetPhysicsThreadAPI() : nullptr;
		if (!Body || !Control.Sim || Body->InvM() <= 0) return;
		FAusterityCarFrame& Frame = Result.Cars[Index];
		Frame.Time = Now;
		Control.Sim->Step(In->World, *In->Road, In->Film, *Body, Control, Dt, Frame, Pushes[Index]);
	});
	for (int32 Index = 0; Index < In->Cars.Num(); ++Index)
	{
		const FAusterityCarPush& Push = Pushes[Index];
		Chaos::FRigidBodyHandle_Internal* Body = Push.bPush || Push.bSleep ? In->Cars[Index].Proxy->GetPhysicsThreadAPI() : nullptr;
		if (!Body) continue;
		if (Push.bSleep)
		{
			Body->SetV(FVector::ZeroVector);
			Body->SetW(FVector::ZeroVector);
			Body->SetObjectState(Chaos::EObjectStateType::Sleeping);
			continue;
		}
		Body->AddForce(Push.Force);
		Body->AddTorque(Push.Torque);
	}
}
