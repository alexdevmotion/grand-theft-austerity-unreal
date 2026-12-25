#include "AusterityCar.h"

#include "AusterityCarBody.h"
#include "AusterityCarCamera.h"
#include "AusterityCarMeshes.h"
#include "AusterityCarMirrors.h"
#include "AusterityCarSim.h"
#include "AusterityChassis.h"
#include "AusterityControls.h"
#include "AusterityEvents.h"
#include "AusteritySettings.h"
#include "AusterityState.h"
#include "AusterityTransfer.h"
#include "AusterityVehicleWorld.h"
#include "EnhancedInputComponent.h"
#include "GameFramework/PlayerController.h"
#include "austerity_sim.h"

namespace
{
	int32 NextId = 1;

	float Curve(float Value, float Power) { return FMath::Sign(Value) * FMath::Pow(FMath::Min(1.f, FMath::Abs(Value)), Power); }
}

AAusterityCar::AAusterityCar()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	Chassis = CreateDefaultSubobject<UAusterityChassis>(TEXT("Chassis"));
	RootComponent = Chassis;
	Dress = CreateDefaultSubobject<UAusterityCarBody>(TEXT("Dress"));
	Camera = CreateDefaultSubobject<UAusterityCarCamera>(TEXT("CarCamera"));
	Mirrors = CreateDefaultSubobject<UAusterityCarMirrors>(TEXT("Mirrors"));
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
	const FAusterityCarMeshes* Sheet = FAusterityCarMeshes::Find(Style, Edition);
	Chassis->Shape(Spec, Sheet ? MakeArrayView(Sheet->Hulls) : TConstArrayView<TArray<FVector>>());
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
	Mirrors->Forget();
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
	LendEyes(false);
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
	// The crowd can seat a body while somebody is already at the door. That body is the one to pull out.
	if (Transfer && DriverActor && Transfer->bOccupied && !Transfer->Driver.IsValid()) Transfer->Driver = DriverActor;
	Drive = FAusterityDriveInput();
	Keys = FAusterityDriveInput();
	ParkedFor = 0;
	if (UAusterityState* State = UAusterityState::Get(this))
	{
		if (Driver == EAusterityDriver::Player)
		{
			State->PlayerVehicle = this;
			if (UAusterityVehicleWorld* World = UAusterityVehicleWorld::Get(this)) World->NoteDriven(this);
		}
		else if (State->PlayerVehicle.Get() == this) State->PlayerVehicle.Reset();
	}
	if (Driver == EAusterityDriver::Nobody) bHorn = false;
	else SetEngine(true);
}

void AAusterityCar::SetEngine(bool bOn)
{
	if (bEngine == bOn) return;
	bEngine = bOn;
}

bool AAusterityCar::PrepareControl(FAusterityCarControl& Out)
{
	const FBodyInstance* Instance = Chassis->GetBodyInstance();
	if (!Sim || !Instance || !Instance->IsValidBodyInstance()) return false;
	Out.Car = Id;
	Out.Sim = Sim;
	Out.Proxy = Instance->GetPhysicsActor();
	const bool bManned = Driver != EAusterityDriver::Nobody;
	const bool bDoors = DoorGoal[0] > 0 || DoorGoal[1] > 0;
	Out.Steer = FMath::Clamp(Drive.Steer, -1.f, 1.f);
	Out.Throttle = FMath::Clamp(Drive.Throttle, 0.f, 1.f);
	Out.Brake = FMath::Clamp(Drive.Brake, 0.f, 1.f);
	Out.Clutch = FMath::Clamp(Drive.Clutch, 0.f, 1.f);
	if (Transfer)
	{
		// Nobody drives off with a foot in the door. A hailed driver pulls up.
		Out.Throttle = 0;
		Out.Brake = FMath::Max(0.75, Out.Brake);
	}
	Out.AidSteer = Assists.Steering;
	Out.AidTraction = Assists.Traction;
	Out.AidBrake = Assists.Brakes;
	Out.Flags = 0;
	if (Drive.bDigital) Out.Flags |= AUS_IN_DIGITAL;
	bHandbrake = Drive.bHandbrake || !bManned || bDoors;
	if (bHandbrake) Out.Flags |= AUS_IN_HANDBRAKE;
	if (bEngine && !bFlooded) Out.Flags |= AUS_IN_IGNITION;
	if (Driver == EAusterityDriver::Player && Assists.bManualGearbox)
	{
		Out.Flags |= AUS_IN_MANUAL;
		if (Assists.bManualClutch) Out.Flags |= AUS_IN_CLUTCH;
	}
	else if (Driver == EAusterityDriver::Player && !Transfer) Out.Flags |= AUS_IN_BRAKE_REVERSES;
	else if (bManned && !Transfer)
	{
		// Others hold the brake at a red light for as long as they like. They reverse on a throttle below 0.
		const bool bBack = Drive.Throttle < -0.01f;
		if (bBack) Out.Throttle = FMath::Min(1.f, -Drive.Throttle);
		const float Now = GetWorld()->GetTimeSeconds();
		if ((bBack ? Shown.Gear >= 0 : Shown.Gear < 0 && Drive.Throttle > 0) && !Shown.bShifting && Now > NextShift)
		{
			++(bBack ? ShiftsDown : ShiftsUp);
			NextShift = Now + 0.5f;
		}
	}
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
	Out.Immersion = Immersion;
	Out.Epoch = Epoch;
	Out.RaysPerWheel = Driver == EAusterityDriver::Player || !bManned ? 7 : 3;
	Out.bMayRest = !bManned && !bEngine;
	return true;
}

void AAusterityCar::Receive(const FAusterityCarFrame& From, const FAusterityCarFrame* To, float Alpha)
{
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
	Status.Repair = Mending;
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
	MoveDoors(Dt);
	if (Driver != EAusterityDriver::Nobody)
	{
		// Drivers put the lamps and wipers on when they need them.
		const UAusterityState* State = UAusterityState::Get(this);
		const float Hour = State ? State->Clock : 12, Rain = State ? State->Rain : 0;
		bHeadlamps = Hour < 7.4f || Hour > 16.9f || Rain > 0.45f;
		bWipers = Rain > 0.08f && Shown.bEngineOn;
	}
	else if (!bExhibit) bHeadlamps = bWipers = false;
	if (!bExhibit)
	{
		Wear(Dt);
		Swim(Dt);
	}
	if (Mending > 0 && GetWorld()->GetTimeSeconds() - LastMend > 0.12f)
	{
		Mending = 0;
		UAusterityEvents::Send(this, TEXT("vehicle.repair"), TEXT("stop"), 0, GetActorLocation(), this);
	}
	LendEyes(CurrentView == EAusterityView::Cockpit && Cast<APlayerController>(Controller) && DriverRef.IsValid());
	Signal();
	Rumble(Dt);
	Dress->Animate(*this, Dt);
	Mirrors->Animate(*this, Dt);
}

/** The cockpit camera sits where the driver's eyes are, so the driver's own head has to go. The hands stay. */
void AAusterityCar::LendEyes(bool bOn)
{
	if (bEyes == bOn) return;
	bEyes = bOn;
	UAusterityEvents::Send(this, TEXT("player.view"), TEXT("seat"), bOn, GetActorLocation(), this);
}

/** Sounds other areas play: the horn, the siren, the relay and wheels crossing an edge. */
void AAusterityCar::Signal()
{
	const auto Switch = [this](bool& Was, bool bNow, const TCHAR* Name, FName Which)
	{
		if (Was == bNow) return;
		Was = bNow;
		UAusterityEvents::Send(this, Name, Which, bNow, GetActorLocation(), this);
	};
	Switch(bHornWas, bHorn, TEXT("vehicle.horn"), NAME_None);
	Switch(bSirenWas, bSiren, TEXT("vehicle.siren"), Style == UAusterityVehicleWorld::MinistryVan ? TEXT("van") : TEXT("cruiser"));
	if (IndicatorWas != Indicator)
	{
		IndicatorWas = Indicator;
		static const FName Names[] = {TEXT("off"), TEXT("left"), TEXT("right"), TEXT("hazard")};
		UAusterityEvents::Send(this, TEXT("vehicle.indicator"), Names[uint8(Indicator)], 0, GetActorLocation(), this);
	}
	const float Now = GetWorld()->GetTimeSeconds(), Speed = FMath::Abs(Shown.Velocity.X);
	uint32 Over = 0;
	for (int32 Index = 0; Index < Shown.WheelCount; ++Index)
	{
		const FAusterityWheelFrame& Wheel = Shown.Wheels[Index];
		const bool bNotable = Wheel.bEdge || Wheel.Surface == AUS_SURFACE_RAIL || Wheel.Surface == AUS_SURFACE_POTHOLE;
		if (!Wheel.bGrounded || !bNotable) continue;
		Over |= 1u << Index;
		if ((Crossing & (1u << Index)) || Speed < 1 || Now - LastJoint < 0.05f) continue;
		LastJoint = Now;
		UAusterityEvents::Send(this, TEXT("vehicle.joint"), Wheel.Surface == AUS_SURFACE_RAIL ? TEXT("rail") : Wheel.Surface == AUS_SURFACE_POTHOLE ? TEXT("pothole") : TEXT("kerb"),
			Speed, GetActorTransform().TransformPosition(FVector(Wheel.Contact) * 100), this);
	}
	Crossing = Over;
}

/** What the pad's motors say: the large one is the road and the body, the small one is the tyres letting go. */
void AAusterityCar::Rumble(float Dt)
{
	Thump = FMath::Max(0.f, Thump - Dt * 5);
	Rattle = FMath::FInterpTo(Rattle, FMath::Abs(Shown.Felt.Z - 9.81f), Dt, 14);
	APlayerController* Hands = Driver == EAusterityDriver::Player ? Cast<APlayerController>(GetController()) : nullptr;
	const UAusterityControls* Controls = Hands ? UAusterityControls::Get(this) : nullptr;
	if (!Controls || !Controls->IsPad() || !UAusteritySettings::Read(this).bVibration) return;
	const float Moving = FMath::Clamp(FMath::Abs(Shown.Velocity.X) / 4, 0.f, 1.f);
	const float Road = FMath::Clamp((Rattle - 1.2f) / 14, 0.f, 0.6f) * Moving;
	const float Slide = FMath::Clamp((Shown.Slip - 0.55f) * 0.7f, 0.f, 0.5f) * Moving;
	const auto Play = [Hands](uint64& Handle, float Strength, bool bLarge)
	{
		if (Strength < 0.02f) return;
		using namespace EDynamicForceFeedbackAction;
		if (Handle) Handle = Hands->PlayDynamicForceFeedback(Strength, 0.1f, bLarge, false, false, !bLarge, Update, Handle);
		if (!Handle) Handle = Hands->PlayDynamicForceFeedback(Strength, 0.1f, bLarge, false, false, !bLarge, Start);
	};
	Play(LargeMotor, FMath::Max(Thump, Road), true);
	Play(SmallMotor, FMath::Max(Slide, Thump * 0.4f), false);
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

void AAusterityCar::SetupPlayerInputComponent(UInputComponent* Component)
{
	Super::SetupPlayerInputComponent(Component);
	UAusterityControls* Controls = UAusterityControls::Get(this);
	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(Component);
	if (!Controls || !Input) return;
	Controls->Attach(Cast<APlayerController>(GetController()));
	auto Analogue = [&](const TCHAR* Name, float FAusterityDriveInput::* Field)
	{
		Input->BindActionValueLambda(Controls->Action(Name), ETriggerEvent::Triggered, [this, Field](const FInputActionValue& Value) { Keys.*Field = Value.Get<float>(); });
		Input->BindActionValueLambda(Controls->Action(Name), ETriggerEvent::Completed, [this, Field](const FInputActionValue&) { Keys.*Field = 0; });
	};
	auto Held = [&](const TCHAR* Name, TFunction<void(bool)> Set)
	{
		Input->BindActionValueLambda(Controls->Action(Name), ETriggerEvent::Started, [Set](const FInputActionValue&) { Set(true); });
		Input->BindActionValueLambda(Controls->Action(Name), ETriggerEvent::Completed, [Set](const FInputActionValue&) { Set(false); });
	};
	auto Pressed = [&](const TCHAR* Name, TFunction<void()> Do)
	{
		Input->BindActionValueLambda(Controls->Action(Name), ETriggerEvent::Started, [Do](const FInputActionValue&) { Do(); });
	};
	Analogue(TEXT("steer"), &FAusterityDriveInput::Steer);
	Analogue(TEXT("throttle"), &FAusterityDriveInput::Throttle);
	Analogue(TEXT("brake"), &FAusterityDriveInput::Brake);
	Held(TEXT("handbrake"), [this](bool bOn) { Keys.bHandbrake = bOn; });
	Held(TEXT("look_back"), [this](bool bOn) { Camera->bLookBack = bOn; });
	Held(TEXT("horn"), [this](bool bOn) { bHorn = bOn; });
	Pressed(TEXT("shift_up"), [this] { ++ShiftsUp; });
	Pressed(TEXT("shift_down"), [this] { ++ShiftsDown; });
	Pressed(TEXT("siren"), [this] { bSiren = !bSiren; });
	Pressed(TEXT("engine"), [this] { SetEngine(!bEngine); });
	Pressed(TEXT("view"), [this] { SetView(EAusterityView((uint8(CurrentView) + 1) % 3)); });
	Pressed(TEXT("vehicle"), [this]
	{
		if (Transfer) CancelBoarding(DriverRef.Get());
		else BeginLeaving(DriverRef.Get(), Keys.Steer > 0.3f ? 1 : 0);
	});
	Input->BindActionValueLambda(Controls->Action(TEXT("look")), ETriggerEvent::Triggered, [this](const FInputActionValue& Value) { Camera->Turn(Value.Get<FVector2D>(), false); });
	Input->BindActionValueLambda(Controls->Action(TEXT("look_stick")), ETriggerEvent::Triggered, [this](const FInputActionValue& Value) { Camera->Turn(Value.Get<FVector2D>(), true); });
}

void AAusterityCar::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	if (!Cast<APlayerController>(NewController)) return;
	if (Driver != EAusterityDriver::Player) SetDriver(EAusterityDriver::Player, DriverRef.Get());
	Camera->Snap();
}

void AAusterityCar::UnPossessed()
{
	Keys = FAusterityDriveInput();
	Camera->bLookBack = bHorn = false;
	Super::UnPossessed();
}

void AAusterityCar::ReadPlayer()
{
	const FAusterityPreferences& Choice = UAusteritySettings::Read(this);
	Assists.Steering = Choice.CountersteerHelp * 0.5f;
	Assists.Traction = Choice.StabilityHelp * 0.45f;
	Assists.Brakes = Choice.bAntiLock ? 0.9f : 0;
	Assists.bManualGearbox = Choice.bManualGearbox;
	const UAusterityState* State = UAusterityState::Get(this);
	if (State && State->bPlayerLocked)
	{
		Drive = FAusterityDriveInput();
		Drive.Brake = 0.4f;
		return;
	}
	Drive = Keys;
	const UAusterityControls* Controls = UAusterityControls::Get(this);
	Drive.bDigital = !Controls || !Controls->IsPad();
	if (Drive.bDigital) return;
	// The dead zone is already gone. The curve gives a small stick finer control around the centre.
	Drive.Steer = Curve(Keys.Steer, Assists.SteerCurve);
	// The first few percent of an engine's pedal only carry its own drag, so the trigger starts past them.
	Drive.Throttle = Keys.Throttle > 0 ? 0.13f + 0.87f * Curve(Keys.Throttle, 1.25f) : 0;
	Drive.Brake = Curve(Keys.Brake, 1.35f);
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
		UAusterityEvents::Send(this, TEXT("impact"), Spec.bHeavy || Style == UAusterityVehicleWorld::MinistryVan ? TEXT("van") : Style == 0 ? TEXT("dacia") : TEXT("car"),
			Jolt, Hit.ImpactPoint, this, Other);
		Camera->Jolt(Impulse.GetSafeNormal(), Jolt);
		Thump = FMath::Max(Thump, FMath::Clamp(0.2f + Jolt * 0.09f, 0.f, 0.9f));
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
		HurtWheel(Corner, Amount, Push);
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
		Damage.LostWheels = Damage.LampsOut = Damage.GlassOut = 0;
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
	const float Fog = Driver != EAusterityDriver::Nobody ? FMath::Clamp(0.14f + 0.36f * Wet - Damage.Temperature * 0.9f - Speed * 0.006f, 0.f, 0.36f) : Mist;
	Mist = FMath::FInterpConstantTo(Mist, Fog, Dt, 0.03f);
}
