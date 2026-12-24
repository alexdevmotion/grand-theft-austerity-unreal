#include "AusterityCar.h"

#include "AusterityCarBody.h"
#include "AusterityCarCamera.h"
#include "AusterityCarSim.h"
#include "AusterityChassis.h"
#include "AusterityEvents.h"
#include "AusterityState.h"
#include "AusterityVehicleWorld.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "austerity_sim.h"

namespace
{
	int32 NextId = 1;

	float Shape(float Value, float Dead, float Curve)
	{
		const float Size = FMath::Clamp((FMath::Abs(Value) - Dead) / FMath::Max(0.01f, 1 - Dead), 0.f, 1.f);
		return FMath::Sign(Value) * FMath::Pow(Size, Curve);
	}
}

AAusterityCar::AAusterityCar()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	Chassis = CreateDefaultSubobject<UAusterityChassis>(TEXT("Chassis"));
	RootComponent = Chassis;
	Dress = CreateDefaultSubobject<UAusterityCarBody>(TEXT("Body"));
	Camera = CreateDefaultSubobject<UAusterityCarCamera>(TEXT("CarCamera"));
	AutoPossessAI = EAutoPossessAI::Disabled;
	Damage.Alignment.Init(0, FAusterityCarFrame::MaxWheels);
	Damage.Tyres.Init(0, FAusterityCarFrame::MaxWheels);
	Id = NextId++;
}

const FAusterityCarModel& AAusterityCar::Model() const { return UAusterityVehicleWorld::Model(Style); }

void AAusterityCar::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	if (GetWorld() && GetWorld()->IsGameWorld()) SetStyle(Style);
}

void AAusterityCar::SetStyle(int32 NewStyle)
{
	Style = FMath::Clamp(NewStyle, 0, UAusterityVehicleWorld::FleetCount - 1);
	const FAusterityCarModel& Spec = Model();
	Chassis->Shape(Spec);
	Sim = MakeShared<FAusterityCarSim, ESPMode::ThreadSafe>(*Spec.Params, *Spec.Derived);
	Sim->Query = FCollisionQueryParams(SCENE_QUERY_STAT(AusterityWheel), false, this);
	Sim->Query.bReturnPhysicalMaterial = true;
	Sim->Responses.CollisionResponse.SetAllChannels(ECR_Block);
	Sim->Responses.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
	Sim->Responses.CollisionResponse.SetResponse(ECC_Vehicle, ECR_Ignore);
	Sim->Responses.CollisionResponse.SetResponse(ECC_PhysicsBody, ECR_Ignore);
	Shown = FAusterityCarFrame();
	Shown.WheelCount = Spec.Params->wheel_count;
	for (int32 Wheel = 0; Wheel < Shown.WheelCount; ++Wheel)
		Shown.Wheels[Wheel].Compression = Spec.Derived->static_compression[Wheel / 2];
	Dress->Dress(*this, Spec);
	++Epoch;
}

void AAusterityCar::BeginPlay()
{
	Super::BeginPlay();
	Chassis->OnComponentHit.AddDynamic(this, &AAusterityCar::OnBodyHit);
	if (UAusterityVehicleWorld* World = UAusterityVehicleWorld::Get(this)) World->Add(this);
}

void AAusterityCar::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UAusterityVehicleWorld* World = UAusterityVehicleWorld::Get(this)) World->Remove(this);
	Super::EndPlay(Reason);
}

// ---- Driving ----

void AAusterityCar::SetDriveInput(const FAusterityDriveInput& Input)
{
	Drive = Input;
	if (Input.Shift > 0) ++ShiftsUp;
	else if (Input.Shift < 0) ++ShiftsDown;
	Drive.Shift = 0;
}

void AAusterityCar::SetDriver(EAusterityDriver NewDriver, AActor* DriverActor)
{
	Driver = NewDriver;
	DriverRef = DriverActor;
	Drive = FAusterityDriveInput();
	Keys = FAusterityDriveInput();
	ParkedFor = 0;
	if (UAusterityState* State = UAusterityState::Get(this))
	{
		if (Driver == EAusterityDriver::Player) State->PlayerVehicle = this;
		else if (State->PlayerVehicle.Get() == this) State->PlayerVehicle.Reset();
	}
	if (Driver == EAusterityDriver::Nobody) bHorn = false;
	else SetEngine(true);
}

void AAusterityCar::SetEngine(bool bOn)
{
	if (bEngine == bOn) return;
	bEngine = bOn;
	UAusterityEvents::Send(this, bOn ? TEXT("vehicle.starter") : TEXT("vehicle.engine_off"), NAME_None, Style, GetActorLocation(), this);
}

bool AAusterityCar::PrepareControl(FAusterityCarControl& Out)
{
	const FBodyInstance* Instance = Chassis->GetBodyInstance();
	if (!Sim || !Instance || !Instance->IsValidBodyInstance()) return false;
	Out.Car = Id;
	Out.Sim = Sim;
	Out.Proxy = Instance->GetPhysicsActor();
	const bool bManned = Driver != EAusterityDriver::Nobody;
	const bool bMoving = DoorGoal[0] > 0 || DoorGoal[1] > 0;
	Out.Steer = FMath::Clamp(Drive.Steer, -1.f, 1.f);
	Out.Throttle = FMath::Clamp(Drive.Throttle, 0.f, 1.f);
	Out.Brake = FMath::Clamp(Drive.Brake, 0.f, 1.f);
	Out.Clutch = FMath::Clamp(Drive.Clutch, 0.f, 1.f);
	Out.AidSteer = Assists.Steering;
	Out.AidTraction = Assists.Traction;
	Out.AidBrake = Assists.Brakes;
	Out.Flags = 0;
	if (Drive.bDigital) Out.Flags |= AUS_IN_DIGITAL;
	if (Drive.bHandbrake || !bManned || bMoving) Out.Flags |= AUS_IN_HANDBRAKE;
	if (bEngine && !bFlooded) Out.Flags |= AUS_IN_IGNITION;
	if (Driver == EAusterityDriver::Player && Assists.bManualGearbox)
	{
		Out.Flags |= AUS_IN_MANUAL;
		if (Assists.bManualClutch) Out.Flags |= AUS_IN_CLUTCH;
	}
	else Out.Flags |= AUS_IN_BRAKE_REVERSES;
	Out.ShiftsUp = ShiftsUp;
	Out.ShiftsDown = ShiftsDown;
	Out.Front = Damage.Front;
	Out.Rear = Damage.Rear;
	Out.Left = Damage.Left;
	Out.Right = Damage.Right;
	Out.Fuel = Fuel;
	Out.Health = Damage.Temperature > 0.85f ? FMath::Clamp((1.f - Damage.Temperature) / 0.15f, 0.12f, 1.f) : 1.f;
	Out.Toe = Damage.Toe;
	for (int32 Wheel = 0; Wheel < FAusterityCarFrame::MaxWheels; ++Wheel)
	{
		Out.Alignment[Wheel] = Damage.Alignment.IsValidIndex(Wheel) ? Damage.Alignment[Wheel] : 0;
		Out.Tyres[Wheel] = Damage.Tyres.IsValidIndex(Wheel) ? Damage.Tyres[Wheel] : 0;
	}
	Out.LostWheels = Damage.LostWheels;
	Out.Epoch = Epoch;
	Out.RaysPerWheel = Driver == EAusterityDriver::Player || !bManned ? 7 : 3;
	Out.bMayRest = !bManned && !bEngine;
	return true;
}

void AAusterityCar::Receive(const FAusterityCarFrame& From, const FAusterityCarFrame* To, float Alpha)
{
	const bool bWasStalled = Shown.bStalled;
	const int32 LastGear = Shown.Gear;
	Shown = From;
	if (To)
	{
		Shown.Rpm = FMath::Lerp(From.Rpm, To->Rpm, Alpha);
		Shown.Steer = FMath::Lerp(From.Steer, To->Steer, Alpha);
		Shown.Velocity = FMath::Lerp(From.Velocity, To->Velocity, Alpha);
		Shown.Spin = FMath::Lerp(From.Spin, To->Spin, Alpha);
		for (int32 Index = 0; Index < Shown.WheelCount; ++Index)
		{
			FAusterityWheelFrame& Wheel = Shown.Wheels[Index];
			const FAusterityWheelFrame& Next = To->Wheels[Index];
			Wheel.Compression = FMath::Lerp(Wheel.Compression, Next.Compression, Alpha);
			Wheel.Steer = FMath::Lerp(Wheel.Steer, Next.Steer, Alpha);
			Wheel.Angle += FMath::FindDeltaAngleRadians(Wheel.Angle, Next.Angle) * Alpha;
		}
	}
	if (Shown.bStalled && !bWasStalled) UAusterityEvents::Send(this, TEXT("vehicle.stall"), NAME_None, Style, GetActorLocation(), this);
	if (Shown.Gear != LastGear && Driver == EAusterityDriver::Player)
		UAusterityEvents::Send(this, TEXT("vehicle.gear"), NAME_None, Shown.Gear, GetActorLocation(), this);
}

FAusterityVehicleStatus AAusterityCar::VehicleStatus() const
{
	FAusterityVehicleStatus Status;
	Status.Style = Style;
	Status.SpeedKmh = Shown.Velocity.X * 3.6f;
	Status.Rpm = Shown.Rpm;
	Status.Gear = Shown.Gear;
	Status.Throttle = Shown.Throttle;
	Status.EngineLoad = Shown.EngineLoad;
	Status.Slip = Shown.Slip;
	Status.Condition = 100 * (1 - FMath::Clamp(0.55f * Damage.Front + 0.25f * Damage.Rear + 0.2f * (Damage.Left + Damage.Right) + 0.15f * Damage.Roof, 0.f, 1.f));
	Status.Fuel = Fuel;
	Status.bEngineOn = Shown.bEngineOn;
	Status.bFlooded = bFlooded;
	Status.Driver = Driver;
	return Status;
}

FVector AAusterityCar::ForwardVelocity() const { return GetActorForwardVector() * Shown.Velocity.X * 100; }

FVector AAusterityCar::GetVelocity() const
{
	return GetActorTransform().TransformVectorNoScale(FVector(Shown.Velocity)) * 100;
}

void AAusterityCar::Place(const FTransform& Where)
{
	const FTransform Upright(FRotator(0, Where.Rotator().Yaw, 0), Where.GetLocation() + FVector(0, 0, 2));
	SetActorTransform(Upright, false, nullptr, ETeleportType::ResetPhysics);
	Chassis->SetPhysicsLinearVelocity(FVector::ZeroVector);
	Chassis->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
	Chassis->WakeRigidBody();
	++Epoch;
	Camera->Snap();
}

// ---- Doors and seats ----

FTransform AAusterityCar::DoorStand(int32 Side) const
{
	const FAusterityCarModel& Spec = Model();
	const FTransform Local(FRotator(0, Side < 0 ? 90 : -90, 0), FVector(Spec.DoorX, Side * Spec.Stand, 0) * 100);
	return Local * GetActorTransform();
}

FTransform AAusterityCar::Seat(int32 Side) const
{
	const FVector Hip = Model().Seat;
	return FTransform(FRotator::ZeroRotator, FVector(Hip.X, Side < 0 ? Hip.Y : -Hip.Y, Hip.Z) * 100) * GetActorTransform();
}

void AAusterityCar::SetDoor(int32 Side, float Open)
{
	DoorGoal[Side > 0 ? 1 : 0] = FMath::Clamp(Open, 0.f, 1.f);
}

// ---- Every frame ----

void AAusterityCar::Tick(float Dt)
{
	Super::Tick(Dt);
	if (Driver == EAusterityDriver::Player && Controller) ReadPlayer();
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const float Was = Doors[Side];
		Doors[Side] = FMath::FInterpConstantTo(Doors[Side], DoorGoal[Side], Dt, 2.6f);
		if (Was > 0.02f && Doors[Side] <= 0.02f)
			UAusterityEvents::Send(this, TEXT("vehicle.door_shut"), NAME_None, Side ? 1 : -1, DoorStand(Side ? 1 : -1).GetLocation(), this);
		else if (Was <= 0.02f && Doors[Side] > 0.02f)
			UAusterityEvents::Send(this, TEXT("vehicle.door_open"), NAME_None, Side ? 1 : -1, DoorStand(Side ? 1 : -1).GetLocation(), this);
	}
	Wear(Dt);
	Dress->Animate(*this, Dt);
}

void AAusterityCar::CalcCamera(float Dt, FMinimalViewInfo& Out)
{
	Camera->Look(*this, Dt, Out);
}

void AAusterityCar::SetView(EAusterityView NewView)
{
	CurrentView = NewView;
	Camera->Snap();
	Dress->SetView(NewView);
}

// ---- Player ----

void AAusterityCar::BuildControls()
{
	if (Controls) return;
	Controls = NewObject<UInputMappingContext>(this, TEXT("IMC_Drive"), RF_Transient);
	auto Make = [this](const TCHAR* Name, EInputActionValueType Type)
	{
		UInputAction* Action = NewObject<UInputAction>(this, *(FString(TEXT("IA_Drive")) + Name), RF_Transient);
		Action->ValueType = Type;
		Actions.Add(Name, Action);
		return Action;
	};
	auto Bind = [this](UInputAction* Action, const FKey& Key, bool bNegate = false, bool bVertical = false)
	{
		FEnhancedActionKeyMapping& Mapping = Controls->MapKey(Action, Key);
		if (bVertical)
		{
			UInputModifierSwizzleAxis* Swizzle = NewObject<UInputModifierSwizzleAxis>(Controls);
			Swizzle->Order = EInputAxisSwizzle::YXZ;
			Mapping.Modifiers.Add(Swizzle);
		}
		if (bNegate) Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(Controls));
	};
	constexpr EInputActionValueType Axis = EInputActionValueType::Axis1D;
	constexpr EInputActionValueType Button = EInputActionValueType::Boolean;
	UInputAction* Action = Make(TEXT("SteerKeys"), Axis);
	Bind(Action, EKeys::A, true);
	Bind(Action, EKeys::D);
	Bind(Action, EKeys::Left, true);
	Bind(Action, EKeys::Right);
	Action = Make(TEXT("ThrottleKeys"), Axis);
	Bind(Action, EKeys::W);
	Bind(Action, EKeys::Up);
	Action = Make(TEXT("BrakeKeys"), Axis);
	Bind(Action, EKeys::S);
	Bind(Action, EKeys::Down);
	Bind(Make(TEXT("Steer"), Axis), EKeys::Gamepad_LeftX);
	Bind(Make(TEXT("Throttle"), Axis), EKeys::Gamepad_RightTriggerAxis);
	Bind(Make(TEXT("Brake"), Axis), EKeys::Gamepad_LeftTriggerAxis);
	Bind(Make(TEXT("Clutch"), Axis), EKeys::LeftShift);
	Action = Make(TEXT("Handbrake"), Button);
	Bind(Action, EKeys::SpaceBar);
	Bind(Action, EKeys::Gamepad_FaceButton_Left);
	Bind(Make(TEXT("ShiftUp"), Button), EKeys::E);
	Bind(Make(TEXT("ShiftDown"), Button), EKeys::Q);
	Action = Make(TEXT("Look"), EInputActionValueType::Axis2D);
	Bind(Action, EKeys::Mouse2D);
	Action = Make(TEXT("LookStick"), EInputActionValueType::Axis2D);
	Bind(Action, EKeys::Gamepad_Right2D);
	Action = Make(TEXT("LookBack"), Button);
	Bind(Action, EKeys::B);
	Bind(Action, EKeys::Gamepad_FaceButton_Right);
	Action = Make(TEXT("View"), Button);
	Bind(Action, EKeys::C);
	Bind(Action, EKeys::Gamepad_RightThumbstick);
	Action = Make(TEXT("Horn"), Button);
	Bind(Action, EKeys::H);
	Bind(Action, EKeys::Gamepad_RightShoulder);
	Bind(Make(TEXT("Lamps"), Button), EKeys::L);
	Bind(Make(TEXT("Wipers"), Button), EKeys::Semicolon);
	Bind(Make(TEXT("SignalLeft"), Button), EKeys::Comma);
	Bind(Make(TEXT("SignalRight"), Button), EKeys::Period);
	Action = Make(TEXT("Leave"), Button);
	Bind(Action, EKeys::F);
	Bind(Action, EKeys::Gamepad_FaceButton_Top);
	Action = Make(TEXT("Repair"), Button);
	Bind(Action, EKeys::T);
	Bind(Action, EKeys::Gamepad_DPad_Down);
}

void AAusterityCar::SetupPlayerInputComponent(UInputComponent* Input)
{
	Super::SetupPlayerInputComponent(Input);
	BuildControls();
	UEnhancedInputComponent* Enhanced = Cast<UEnhancedInputComponent>(Input);
	if (!Enhanced) return;
	for (const TPair<FName, TObjectPtr<UInputAction>>& Pair : Actions)
	{
		Enhanced->BindAction(Pair.Value, ETriggerEvent::Started, this, &AAusterityCar::ActStart, Pair.Key);
		Enhanced->BindAction(Pair.Value, ETriggerEvent::Triggered, this, &AAusterityCar::Act, Pair.Key);
		Enhanced->BindAction(Pair.Value, ETriggerEvent::Completed, this, &AAusterityCar::ActEnd, Pair.Key);
	}
}

void AAusterityCar::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	if (APlayerController* Player = Cast<APlayerController>(NewController))
	{
		BuildControls();
		if (const ULocalPlayer* Local = Player->GetLocalPlayer())
			if (UEnhancedInputLocalPlayerSubsystem* Input = Local->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
				Input->AddMappingContext(Controls, 10);
		if (Driver != EAusterityDriver::Player) SetDriver(EAusterityDriver::Player, DriverRef.Get());
		Camera->Snap();
	}
}

void AAusterityCar::UnPossessed()
{
	if (const APlayerController* Player = Cast<APlayerController>(Controller))
		if (const ULocalPlayer* Local = Player->GetLocalPlayer())
			if (UEnhancedInputLocalPlayerSubsystem* Input = Local->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
				Input->RemoveMappingContext(Controls);
	Keys = FAusterityDriveInput();
	Super::UnPossessed();
}

void AAusterityCar::Act(const FInputActionValue& Value, FName Action)
{
	const float Amount = Value.Get<float>();
	if (Action == TEXT("SteerKeys")) { Keys.Steer = Amount; bAnalogue = false; }
	else if (Action == TEXT("ThrottleKeys")) { Keys.Throttle = Amount; bAnalogue = false; }
	else if (Action == TEXT("BrakeKeys")) { Keys.Brake = Amount; bAnalogue = false; }
	else if (Action == TEXT("Steer")) { if (FMath::Abs(Amount) > Assists.SteerDeadZone) bAnalogue = true; if (bAnalogue) Keys.Steer = Shape(Amount, Assists.SteerDeadZone, Assists.SteerCurve); }
	else if (Action == TEXT("Throttle")) { bAnalogue = true; Keys.Throttle = Shape(Amount, 0.04f, 1.2f); }
	else if (Action == TEXT("Brake")) { bAnalogue = true; Keys.Brake = Shape(Amount, 0.04f, 1.35f); }
	else if (Action == TEXT("Clutch")) Keys.Clutch = Amount;
	else if (Action == TEXT("Handbrake")) Keys.bHandbrake = true;
	else if (Action == TEXT("Look")) Camera->Turn(Value.Get<FVector2D>(), false);
	else if (Action == TEXT("LookStick")) Camera->Turn(Value.Get<FVector2D>(), true);
	else if (Action == TEXT("LookBack")) Camera->bLookBack = true;
	else if (Action == TEXT("Horn")) bHorn = true;
	else if (Action == TEXT("Repair")) { if (Shown.Velocity.Size() < 0.5f) Repair(GetWorld()->GetDeltaSeconds() / 2.5f); }
}

void AAusterityCar::ActStart(const FInputActionValue& Value, FName Action)
{
	if (Action == TEXT("ShiftUp")) ++ShiftsUp;
	else if (Action == TEXT("ShiftDown")) ++ShiftsDown;
	else if (Action == TEXT("View")) SetView(EAusterityView((uint8(CurrentView) + 1) % 3));
	else if (Action == TEXT("Lamps")) bHeadlamps = !bHeadlamps;
	else if (Action == TEXT("Wipers")) bWipers = !bWipers;
	else if (Action == TEXT("SignalLeft")) Indicator = Indicator == EAusterityIndicator::Left ? EAusterityIndicator::Off : EAusterityIndicator::Left;
	else if (Action == TEXT("SignalRight")) Indicator = Indicator == EAusterityIndicator::Right ? EAusterityIndicator::Off : EAusterityIndicator::Right;
	else if (Action == TEXT("Leave")) UAusterityEvents::Send(this, TEXT("vehicle.leave"), NAME_None, Keys.Steer, GetActorLocation(), this, DriverRef.Get());
}

void AAusterityCar::ActEnd(const FInputActionValue& Value, FName Action)
{
	if (Action == TEXT("SteerKeys") || (Action == TEXT("Steer") && bAnalogue)) Keys.Steer = 0;
	else if (Action == TEXT("ThrottleKeys") || Action == TEXT("Throttle")) Keys.Throttle = 0;
	else if (Action == TEXT("BrakeKeys") || Action == TEXT("Brake")) Keys.Brake = 0;
	else if (Action == TEXT("Clutch")) Keys.Clutch = 0;
	else if (Action == TEXT("Handbrake")) Keys.bHandbrake = false;
	else if (Action == TEXT("LookBack")) Camera->bLookBack = false;
	else if (Action == TEXT("Horn")) bHorn = false;
}

void AAusterityCar::ReadPlayer()
{
	const UAusterityState* State = UAusterityState::Get(this);
	if (State && State->bPlayerLocked)
	{
		Drive = FAusterityDriveInput();
		Drive.Brake = 0.4f;
		return;
	}
	Drive = Keys;
	Drive.bDigital = !bAnalogue;
}

// ---- Damage ----

void AAusterityCar::OnBodyHit(UPrimitiveComponent* Mine, AActor* Other, UPrimitiveComponent* Theirs, FVector Impulse, const FHitResult& Hit)
{
	const FAusterityCarModel& Spec = Model();
	// kg cm/s to a change of speed in m/s: what the people inside feel.
	const float Jolt = Impulse.Size() / 100 / FMath::Max(1.0, Chassis->GetMass());
	if (Jolt < 0.35f) return;
	const float Severity = FMath::Clamp((Jolt - 1.1f) / 13.f, 0.f, 1.f);
	if (Severity > 0) ApplyImpact(Hit.ImpactPoint, Impulse, Severity);
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now - LastHit > 0.12f)
	{
		LastHit = Now;
		OnHit.Broadcast(Hit.ImpactPoint, Impulse / 100, Severity, Other);
		UAusterityEvents::Send(this, TEXT("vehicle.impact"), NAME_None, Jolt, Hit.ImpactPoint, this, Other);
		Camera->Jolt(Impulse.GetSafeNormal(), Jolt);
	}
}

void AAusterityCar::ApplyImpact(const FVector& Location, const FVector& Impulse, float DamageAmount)
{
	const FVector Size = Model().Size * 100;
	const FVector Local = GetActorTransform().InverseTransformPositionNoScale(Location);
	const FVector Push = GetActorTransform().InverseTransformVectorNoScale(Impulse.GetSafeNormal());
	const float X = Local.X / (Size.X / 2), Y = Local.Y / (Size.Y / 2);
	const float Amount = FMath::Clamp(DamageAmount, 0.f, 1.f);
	if (Local.Z > Size.Z * 0.8f && Push.Z < -0.5f) Damage.Roof = FMath::Min(1.f, Damage.Roof + Amount);
	else if (FMath::Abs(X) >= FMath::Abs(Y) * 0.96f)
	{
		float& Zone = X > 0 ? Damage.Front : Damage.Rear;
		Zone = FMath::Min(1.f, Zone + Amount);
	}
	else
	{
		float& Zone = Y > 0 ? Damage.Right : Damage.Left;
		Zone = FMath::Min(1.f, Zone + Amount);
	}
	const int32 Corner = (X > 0 ? 0 : 2) + (Y > 0 ? 1 : 0);
	// A hard knock near a wheel bends its arm. At the front that also moves the straight-ahead.
	if (Amount > 0.12f && FMath::Abs(X) > 0.45f && FMath::Abs(X) < 0.95f + 0.1f && FMath::Abs(Y) > 0.6f)
	{
		const float Bend = FMath::Sign(Push.Y) * Amount * 0.045f;
		Damage.Alignment[Corner] = FMath::Clamp(Damage.Alignment[Corner] + Bend, -0.06f, 0.06f);
		if (Corner < 2) Damage.Toe = FMath::Clamp(Damage.Toe + Bend * 0.5f, -0.035f, 0.035f);
		Damage.Tyres[Corner] = FMath::Min(1.f, Damage.Tyres[Corner] + Amount * 0.35f);
	}
	Dress->Crumple(*this, Local, Push, Amount);
}

void AAusterityCar::Repair(float Amount)
{
	auto Mend = [Amount](float& Value) { Value = FMath::Max(0.f, Value - Amount); };
	Mend(Damage.Front);
	Mend(Damage.Rear);
	Mend(Damage.Left);
	Mend(Damage.Right);
	Mend(Damage.Roof);
	for (float& Bend : Damage.Alignment) Bend = FMath::FInterpConstantTo(Bend, 0, Amount, 0.06f);
	for (float& Tyre : Damage.Tyres) Mend(Tyre);
	Damage.Toe = FMath::FInterpConstantTo(Damage.Toe, 0, Amount, 0.035f);
	Damage.Coolant = FMath::Min(1.f, Damage.Coolant + Amount);
	if (Damage.Worst() <= 0)
	{
		const bool bWhole = Damage.LostWheels || Damage.LampsOut || Damage.GlassOut;
		Damage.LostWheels = Damage.LampsOut = Damage.GlassOut = 0;
		if (bWhole) Dress->Mend(*this);
	}
	Dress->ShowDamage(*this);
}

/** Heat, leaks and water. Slow changes that make a wounded car a worry and not a wreck. */
void AAusterityCar::Wear(float Dt)
{
	const float Speed = Shown.Velocity.Size();
	if (Damage.Front > 0.45f) Damage.Coolant = FMath::Max(0.f, Damage.Coolant - Dt * 0.006f * (Damage.Front - 0.35f));
	const float Cooling = Damage.Coolant * (0.35f + FMath::Min(1.f, Speed / 14)) ;
	const float Goal = Shown.bEngineOn ? FMath::Clamp(0.5f + 0.75f * (0.35f + Shown.EngineLoad) * (1 - Cooling), 0.f, 1.f) : 0;
	const float Pace = Shown.bEngineOn ? (Damage.Temperature < 0.45f ? 0.012f : 0.02f) : 0.004f;
	Damage.Temperature = FMath::FInterpConstantTo(Damage.Temperature, Goal, Dt, Pace);
	if (Shown.bEngineOn) Fuel = FMath::Max(0.f, Fuel - Dt * (0.00004f + 0.00022f * Shown.EngineLoad * Shown.Rpm / 5000));
	// Two people breathing in a cold car. The heater and an open window clear it.
	const UAusterityState* State = UAusterityState::Get(this);
	const float Wet = State ? State->Rain : 0;
	const float Fog = Driver != EAusterityDriver::Nobody ? FMath::Clamp(0.25f + 0.6f * Wet - Damage.Temperature * 1.1f - Speed * 0.006f, 0.f, 0.75f) : Mist;
	Mist = FMath::FInterpConstantTo(Mist, Fog, Dt, 0.03f);
}
