#include "AusterityStockTrial.h"

#include "AusterityCar.h"
#include "AusterityChassis.h"
#include "AusterityCourse.h"
#include "AusterityLog.h"
#include "AusterityVehicleWorld.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Curves/RichCurve.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "TimerManager.h"
#include "austerity_sim.h"

namespace
{
	const TCHAR* const Tests[] = {TEXT("stop"), TEXT("bend"), TEXT("kerb"), TEXT("cobbles")};
	const TCHAR* const Places[] = {TEXT("stop50"), TEXT("liftoff"), TEXT("kerb"), TEXT("cobbles")};
}

AAusterityStockCar::AAusterityStockCar()
{
	Chassis = CreateDefaultSubobject<UAusterityChassis>(TEXT("Chassis"));
	RootComponent = Chassis;
	Movement = CreateDefaultSubobject<UChaosWheeledVehicleMovementComponent>(TEXT("Movement"));
	Movement->SetUpdatedComponent(Chassis);
	Movement->SetRequiresControllerForInputs(false);
}

void AAusterityStockCar::PreRegisterAllComponents()
{
	Super::PreRegisterAllComponents();
	const FAusterityCarModel& Model = UAusterityVehicleWorld::Model(0);
	const AusVehicleParams& P = *Model.Params;
	Chassis->Shape(Model);

	// Every number our car has and the stock one has a slot for. The tyre peak is scaled for the yard's friction of 0.7.
	UChaosVehicleWheel* Kinds[] = {GetMutableDefault<UAusterityStockFrontWheel>(), GetMutableDefault<UAusterityStockRearWheel>()};
	for (int32 Axle = 0; Axle < 2; ++Axle)
	{
		UChaosVehicleWheel& Wheel = *Kinds[Axle];
		const bool bFront = Axle == 0;
		Wheel.AxleType = bFront ? EAxleType::Front : EAxleType::Rear;
		Wheel.WheelRadius = P.wheel_radius[Axle] * 100;
		Wheel.WheelWidth = 15.5f;
		Wheel.WheelMass = 14;
		Wheel.bAffectedBySteering = Wheel.bAffectedByEngine = bFront;
		Wheel.bAffectedByBrake = true;
		Wheel.bAffectedByHandbrake = !bFront;
		Wheel.bABSEnabled = Wheel.bTractionControlEnabled = false;
		Wheel.MaxSteerAngle = FMath::RadiansToDegrees(P.steer_lock);
		Wheel.FrictionForceMultiplier = P.grip_long[Axle] / 0.7;
		// The slope of our tyre before its peak, in hundreds of N per radian, at a quarter of the weight.
		Wheel.CorneringStiffness = P.grip_side[Axle] * P.mass * 9.81 / 4 / P.angle_peak[Axle] * 1.6 / 100;
		Wheel.SpringRate = P.spring[Axle] / 100;
		Wheel.SuspensionMaxRaise = P.travel[Axle] * 45;
		Wheel.SuspensionMaxDrop = P.travel[Axle] * 55;
		Wheel.SuspensionDampingRatio = 0.3f;
		Wheel.RollbarScaling = 0.15f;
		Wheel.SweepShape = ESweepShape::Raycast;
		Wheel.MaxBrakeTorque = P.brake_torque[Axle];
		Wheel.MaxHandBrakeTorque = P.handbrake_torque[Axle];
	}

	Movement->Mass = P.mass;
	Movement->bEnableCenterOfMassOverride = true;
	Movement->CenterOfMassOverride = FVector(P.com_x, P.com_y, P.com_z) * 100;
	Movement->ChassisWidth = Model.Size.Y * 100;
	Movement->ChassisHeight = Model.Size.Z * 100;
	Movement->DragCoefficient = P.drag_area / (Model.Size.Y * Model.Size.Z);
	Movement->WheelSetups.SetNum(4);
	static const TCHAR* const Names[] = {TEXT("FL"), TEXT("FR"), TEXT("RL"), TEXT("RR")};
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const int32 Axle = Index / 2;
		FChaosWheelSetup& Wheel = Movement->WheelSetups[Index];
		Wheel.WheelClass = Kinds[Axle]->GetClass();
		Wheel.BoneName = Names[Index];
		Wheel.AdditionalOffset = FVector(P.axle_x[Axle], (Index % 2 ? 0.5 : -0.5) * P.track[Axle], P.wheel_radius[Axle]) * 100;
	}

	FVehicleEngineConfig& Engine = Movement->EngineSetup;
	Engine.MaxTorque = 0;
	for (uint32 Index = 0; Index < P.torque_points; ++Index) Engine.MaxTorque = FMath::Max<float>(Engine.MaxTorque, P.torque_nm[Index]);
	Engine.MaxRPM = P.limiter_rpm;
	Engine.EngineIdleRPM = P.idle_rpm;
	FRichCurve* Curve = Engine.TorqueCurve.GetRichCurve();
	Curve->Reset();
	for (uint32 Index = 0; Index < P.torque_points; ++Index) Curve->AddKey(P.torque_rpm[Index], P.torque_nm[Index] / Engine.MaxTorque);
	FVehicleTransmissionConfig& Box = Movement->TransmissionSetup;
	Box.ForwardGearRatios.Reset();
	for (uint32 Index = 0; Index < P.gear_count; ++Index) Box.ForwardGearRatios.Add(P.gear_ratio[Index]);
	Box.ReverseGearRatios = {static_cast<float>(FMath::Abs(P.reverse_ratio))};
	Box.FinalRatio = P.final_drive;
	Box.TransmissionEfficiency = P.driveline_efficiency;
	Box.ChangeUpRPM = P.auto_up_rpm;
	Box.ChangeDownRPM = P.auto_down_rpm;
	Box.GearChangeTime = P.shift_time;
	Movement->DifferentialSetup.DifferentialType = EVehicleDifferential::FrontWheelDrive;
}

AAusterityStockTrial::AAusterityStockTrial() { PrimaryActorTick.bCanEverTick = true; }

void AAusterityStockTrial::StartFromCommandLine(UWorld& World)
{
	FString Folder;
	if (FParse::Value(FCommandLine::Get(), TEXT("StockTrial="), Folder)) Start(World, FPaths::ConvertRelativePathToFull(Folder))->bExit = true;
}

AAusterityStockTrial* AAusterityStockTrial::Start(UWorld& World, const FString& Folder)
{
	AAusterityStockTrial* Trial = World.SpawnActor<AAusterityStockTrial>();
	Trial->Folder = Folder;
	Trial->Yard = World.SpawnActor<AAusterityCourse>();
	AAusterityCourse::KeepPeopleOut();
	// The stock suspension hangs on constraints that the engine only makes for a skeletal mesh. Without them it has a spring force of its own.
	if (IConsoleVariable* Springs = IConsoleManager::Get().FindConsoleVariable(TEXT("p.Vehicle.DisableConstraintSuspension"))) Springs->Set(1, ECVF_SetByCode);
	World.GetTimerManager().SetTimerForNextTick(Trial, &AAusterityStockTrial::Begin);
	return Trial;
}

void AAusterityStockTrial::Begin()
{
	if (Ours) Ours->Destroy();
	if (Stock) Stock->Destroy();
	Ours = nullptr;
	Stock = nullptr;
	const FTransform Place = Yard->StartOf(Places[Test]);
	if (bStock)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Stock = GetWorld()->SpawnActor<AAusterityStockCar>(Place.GetLocation() + FVector(0, 0, 6), Place.Rotator(), Params);
	}
	else
	{
		Ours = UAusterityVehicleWorld::Get(this)->SpawnCar(0, Place);
		Ours->SetDriver(EAusterityDriver::Player, this);
	}
	Csv = TEXT("t,x,y,z,kmh,yaw,pitch,roll,yaw_rate,side,steer,throttle,brake,rpm,gear\n");
	Clock = 0;
	Mark = -1;
	Last = FVector::ZeroVector;
	bPlaced = true;
}

void AAusterityStockTrial::Tick(float Dt)
{
	Super::Tick(Dt);
	if (!bPlaced) return;
	static_assert(UE_ARRAY_COUNT(Tests) == 4, "IsRunning counts them");
	AActor* Car = bStock ? static_cast<AActor*>(Stock) : static_cast<AActor*>(Ours);
	UPrimitiveComponent* Body = Cast<UPrimitiveComponent>(Car->GetRootComponent());
	const FTransform Pose = Car->GetActorTransform();
	const FVector Velocity = Body->GetPhysicsLinearVelocity(), Local = Pose.InverseTransformVectorNoScale(Velocity) / 100;
	const double Kmh = Local.X * 3.6;
	Clock += Dt;
	const double T = Clock - 1.5;
	double Steer = 0, Throttle = 0, Brake = 0;
	bool bDone = false;
	if (T > 0)
	{
		const double Pace = Test == 0 || Test == 3 ? 50 : Test == 1 ? 60 : 30;
		Throttle = FMath::Clamp((Pace + (Mark < 0 ? 4 : 1) - Kmh) * 0.25, 0.0, 1.0);
		if (Test == 0 || Test == 3)
		{
			const bool bThere = Test == 0 ? Kmh >= Pace : FVector::Dist2D(Pose.GetLocation(), Yard->StartOf(Places[Test]).GetLocation()) > 24000;
			if (Mark < 0 && bThere) Mark = Clock;
			if (Mark >= 0) Throttle = 0, Brake = 1;
			bDone = Mark >= 0 && Clock - Mark > 0.6 && Velocity.Size() < 8;
		}
		else if (Test == 1)
		{
			// The wheel goes slowly to full lock at a steady speed. A good tyre tells you before it lets go.
			if (Mark < 0 && Kmh > Pace) Mark = Clock;
			if (Mark >= 0) Steer = FMath::Clamp((Clock - Mark) / 9, 0.0, 1.0);
			bDone = Mark >= 0 && Clock - Mark > 11;
		}
		else bDone = (Pose.GetLocation().X - Yard->GetActorLocation().X) / 100 > 185;
		bDone |= T > 45;
	}
	if (Ours)
	{
		FAusterityDriveInput Input;
		Input.Steer = Steer;
		Input.Throttle = Throttle;
		Input.Brake = Brake;
		Input.bHandbrake = T <= 0;
		Ours->SetDriveInput(Input);
	}
	else
	{
		// It only knows how to wake a skeletal mesh.
		Stock->Chassis->WakeRigidBody();
		Stock->Movement->SetSteeringInput(Steer);
		Stock->Movement->SetThrottleInput(Throttle);
		Stock->Movement->SetBrakeInput(Brake);
		Stock->Movement->SetHandbrakeInput(T <= 0);
	}
	const FVector Change = Last.IsZero() ? FVector::ZeroVector : (Velocity - Last) / Dt / 100;
	Last = Velocity;
	const FRotator Turn = Pose.Rotator();
	const FVector Spin = Body->GetPhysicsAngularVelocityInDegrees();
	Csv += FString::Printf(TEXT("%.4f,%.3f,%.3f,%.4f,%.3f,%.2f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.0f,%d\n"), T, Pose.GetLocation().X / 100, Pose.GetLocation().Y / 100,
		Pose.GetLocation().Z / 100, Kmh, Turn.Yaw, Turn.Pitch, Turn.Roll, Spin.Z, Pose.InverseTransformVectorNoScale(Change).Y, Steer, Throttle, Brake,
		Ours ? Ours->Frame().Rpm : Stock->Movement->GetEngineRotationSpeed(), Ours ? Ours->Frame().Gear : Stock->Movement->GetCurrentGear());
	if (!bDone) return;
	const FString Name = FString::Printf(TEXT("%s_%s.csv"), Tests[Test], bStock ? TEXT("stock") : TEXT("ours"));
	FFileHelper::SaveStringToFile(Csv, *(Folder / Name));
	UE_LOG(LogAusterity, Display, TEXT("Stock trial: %s after %.1f s"), *Name, T);
	bPlaced = false;
	if (!bStock) bStock = true;
	else
	{
		bStock = false;
		if (++Test == UE_ARRAY_COUNT(Tests))
		{
			if (bExit) FPlatformMisc::RequestExit(false);
			return;
		}
	}
	GetWorld()->GetTimerManager().SetTimerForNextTick(this, &AAusterityStockTrial::Begin);
}
