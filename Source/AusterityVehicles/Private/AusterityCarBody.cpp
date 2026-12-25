#include "AusterityCarBody.h"

#include "AusterityCarMeshes.h"
#include "AusterityEvents.h"
#include "AusterityLog.h"
#include "AusterityState.h"
#include "AusterityVehicleWorld.h"
#include "Components/BoxComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "austerity_sim.h"

namespace
{
	/** Candela, for the exposure of our nights. Other cars' lamps throw no shadows, so they shine through a car in front onto its windscreen. */
	constexpr float MyBeam = 2400, TheirBeam = 700;
	constexpr float MyReach = 6500, TheirReach = 4000;
	UStaticMesh* Shape(const TCHAR* Name)
	{
		return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Name, Name));
	}
	const FName WheelNames[] = {TEXT("WheelFL"), TEXT("WheelFR"), TEXT("WheelRL"), TEXT("WheelRR"), TEXT("WheelRL2"), TEXT("WheelRR2")};
}

UAusterityCarBody::UAusterityCarBody() { PrimaryComponentTick.bCanEverTick = false; }

void UAusterityCarBody::Clear()
{
	for (const TPair<FName, TObjectPtr<UStaticMeshComponent>>& Pair : Parts)
		if (Pair.Value) Pair.Value->DestroyComponent();
	for (USpotLightComponent* Beam : Beams)
		if (Beam) Beam->DestroyComponent();
	Parts.Reset();
	Paints.Reset();
	Beams.Reset();
	Hanging = Bumpers[0] = Bumpers[1] = NAME_None;
	Fragile.Reset();
	HeadBits[0] = HeadBits[1] = 0;
	Shown.Reset();
}

UStaticMeshComponent* UAusterityCarBody::AddPart(AAusterityCar& Car, FName Name, UStaticMesh* Mesh, USceneComponent* Parent, const FVector& At)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(&Car, MakeUniqueObjectName(&Car, UStaticMeshComponent::StaticClass(), Name), RF_Transient);
	Part->SetMobility(EComponentMobility::Movable);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetGenerateOverlapEvents(false);
	Part->SetCanEverAffectNavigation(false);
	Part->bReceivesDecals = false;
	// Only dents move vertices. While that is on, the car's shadow is drawn again in every frame, so an unhurt car goes without.
	Part->SetEvaluateWorldPositionOffset(false);
	Part->SetStaticMesh(Mesh);
	Part->SetupAttachment(Parent);
	Part->SetRelativeLocation(At);
	Part->RegisterComponent();
	for (int32 Slot = 0; Slot < Part->GetNumMaterials(); ++Slot)
	{
		UMaterialInterface* Source = Part->GetMaterial(Slot);
		if (!Source) continue;
		TObjectPtr<UMaterialInstanceDynamic>& Paint = Paints.FindOrAdd(Source);
		if (!Paint) Paint = UMaterialInstanceDynamic::Create(Source, &Car);
		Part->SetMaterial(Slot, Paint);
	}
	Parts.Add(Name, Part);
	return Part;
}

void UAusterityCarBody::Dress(AAusterityCar& Car, const FAusterityCarModel& Model)
{
	Clear();
	if (Car.GetNetMode() == NM_DedicatedServer) return;
	Meshes = FAusterityCarMeshes::Find(Model.Style, Car.Edition);
	const AusVehicleDerived& Rest = *Model.Derived;
	const AusVehicleParams& P = *Model.Params;
	for (int32 Wheel = 0; Wheel < int32(P.wheel_count); ++Wheel)
	{
		const int32 Axle = Wheel / 2;
		RestCompression[Wheel] = Rest.static_compression[Axle];
		WheelRest[Wheel] = FVector(P.axle_x[Axle], (Wheel % 2 ? 0.5 : -0.5) * P.track[Axle], P.wheel_radius[Axle]) * 100;
	}
	int32 Found = 0;
	if (Meshes)
	{
		Eye = Meshes->Eye;
		// Parents come before children, so sort them that way.
		TArray<const FAusterityCarMeshes::FPart*> Order;
		for (const FAusterityCarMeshes::FPart& Part : Meshes->Parts) if (Part.Parent.IsNone()) Order.Add(&Part);
		for (const FAusterityCarMeshes::FPart& Part : Meshes->Parts) if (!Part.Parent.IsNone()) Order.Add(&Part);
		for (const FAusterityCarMeshes::FPart* Part : Order)
		{
			const FString Path = Meshes->Folder / Part->Mesh + TEXT(".") + Part->Mesh;
			UStaticMesh* Mesh = FPackageName::DoesPackageExist(Meshes->Folder / Part->Mesh) ? LoadObject<UStaticMesh>(nullptr, *Path) : nullptr;
			if (!Mesh) continue;
			++Found;
			USceneComponent* Parent = Car.GetRootComponent();
			FVector At = Part->Pivot;
			if (UStaticMeshComponent* On = Parts.FindRef(Part->Parent))
			{
				Parent = On;
				for (const FAusterityCarMeshes::FPart& Other : Meshes->Parts)
					if (Other.Name == Part->Parent) At -= Other.Pivot;
			}
			AddPart(Car, Part->Name, Mesh, Parent, At);
			if (Part->bSwing || Part->Name == TEXT("Pendant")) Hanging = Part->Name;
			if (Part->bDetach || Part->Group == TEXT("bumper"))
			{
				const int32 End = Part->Pivot.X + Part->Bounds.GetCenter().X > 0 ? 0 : 1;
				Bumpers[End] = Part->Name;
				BumperBox[End] = Part->Bounds.ShiftBy(Part->Pivot);
			}
		}
		int32 Lamp = 0, Pane = 0;
		for (const FAusterityCarMeshes::FPart& Piece : Meshes->Parts)
		{
			const bool bLamp = Piece.Group == TEXT("lamp"), bGlass = Piece.Group == TEXT("glass");
			if (!bLamp && !bGlass) continue;
			const int32 Bit = 1 << FMath::Min(bLamp ? Lamp++ : Pane++, 28);
			if (!Piece.bBreakable) continue;
			const FVector Centre = Piece.Pivot + (Piece.Bounds.IsValid ? Piece.Bounds.GetCenter() : FVector::ZeroVector);
			Fragile.Add({Piece.Name, Centre, Bit, bLamp});
			if (bLamp && Piece.Name.ToString().Contains(TEXT("Head"))) HeadBits[Centre.Y < 0 ? 0 : 1] |= Bit;
		}
		for (int32 Wheel = 0; Wheel < Meshes->Wheels.Num() && Wheel < FAusterityCarFrame::MaxWheels; ++Wheel)
			WheelRest[Wheel] = Meshes->Wheels[Wheel].Centre;
	}
	bStandIn = Found == 0;
	if (bStandIn) AddStandIn(Car, Model);
	const FVector Size = Model.Size * 100;
	Bonnet = FVector(Eye.X + Size.X * 0.2, 0, FMath::Min(Eye.Z + 4, Size.Z * 0.84));
	BonnetFall = 0;
	if (Meshes)
		for (const FAusterityCarMeshes::FPart& Part : Meshes->Parts)
			if (Part.Name == TEXT("Bonnet") && Part.Bounds.IsValid)
			{
				// At the hinge, a hand above the metal. A short, steep bonnet needs the lens tipped down to stay in the picture.
				Bonnet = FVector(Part.Pivot.X, 0, Part.Pivot.Z + 13);
				BonnetFall = FMath::RadiansToDegrees(FMath::Atan2(13 - Part.Bounds.Min.Z, FMath::Max(30.0, Part.Bounds.Max.X)));
			}

	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		USpotLightComponent* Beam = NewObject<USpotLightComponent>(&Car, Side < 0 ? TEXT("BeamL") : TEXT("BeamR"), RF_Transient);
		Beam->SetMobility(EComponentMobility::Movable);
		Beam->SetupAttachment(Car.GetRootComponent());
		// In front of the bumper, or the shadowed one would only light the inside of its own headlamp.
		Beam->SetRelativeLocationAndRotation(FVector(Size.X / 2 + 3, Side * Size.Y * 0.34, 62), FRotator(-1.6, Side * 1.5, 0));
		Beam->SetIntensityUnits(ELightUnits::Candelas);
		Beam->SetIntensity(MyBeam);
		Beam->SetLightColor(FLinearColor(1.0f, 0.83f, 0.6f));
		Beam->SetInnerConeAngle(6);
		Beam->SetOuterConeAngle(27);
		Beam->SetAttenuationRadius(TheirReach);
		Beam->SetSourceRadius(6);
		Beam->SetCastShadows(false);
		Beam->SetVisibility(false);
		Beam->RegisterComponent();
		Beams.Add(Beam);
	}
	ShowDamage(Car);
	SetView(Car.View());
}

void UAusterityCarBody::AddStandIn(AAusterityCar& Car, const FAusterityCarModel& Model)
{
	const FVector Size = Model.Size * 100;
	UStaticMesh* Cube = Shape(TEXT("Cube"));
	UStaticMesh* Round = Shape(TEXT("Cylinder"));
	USceneComponent* Root = Car.GetRootComponent();
	auto Block = [&](FName Name, const FVector& Full, const FVector& At)
	{
		UStaticMeshComponent* Part = AddPart(Car, Name, Cube, Root, At);
		Part->SetRelativeScale3D(Full / 100);
		return Part;
	};
	Block(TEXT("Body"), FVector(Size.X, Size.Y * 0.94, Size.Z * 0.34), FVector(0, 0, Size.Z * 0.42));
	Block(TEXT("Cabin"), FVector(Size.X * 0.42, Size.Y * 0.8, Size.Z * 0.38), FVector(-Size.X * 0.05, 0, Size.Z * 0.78));
	const AusVehicleParams& P = *Model.Params;
	for (int32 Wheel = 0; Wheel < int32(P.wheel_count); ++Wheel)
	{
		UStaticMeshComponent* Part = AddPart(Car, WheelNames[Wheel], Round, Root, WheelRest[Wheel]);
		const float Across = P.wheel_radius[Wheel / 2] * 2;
		Part->SetRelativeScale3D(FVector(Across, Across, 0.17));
	}
	Eye = FVector(Model.Seat.X, Model.Seat.Y, Model.Seat.Z + 0.68) * 100;
}

void UAusterityCarBody::SetView(EAusterityView View)
{
	// The stand-in is solid, so its cabin would fill the view.
	if (UStaticMeshComponent* Cabin = Part(TEXT("Cabin"))) Cabin->SetOwnerNoSee(View != EAusterityView::Chase);
}

void UAusterityCarBody::Tell(FName Parameter, float Value)
{
	float& Last = Shown.FindOrAdd(Parameter, -1000);
	if (FMath::Abs(Last - Value) < 0.004f) return;
	Last = Value;
	for (const TPair<TObjectPtr<UMaterialInterface>, TObjectPtr<UMaterialInstanceDynamic>>& Paint : Paints)
		if (Paint.Value) Paint.Value->SetScalarParameterValue(Parameter, Value);
}

FName UAusterityCarBody::WheelName(int32 Index) const
{
	return Meshes && !bStandIn && Meshes->Wheels.IsValidIndex(Index) ? Meshes->Wheels[Index].Part : WheelNames[Index];
}

void UAusterityCarBody::Animate(AAusterityCar& Car, float Dt)
{
	const FAusterityCarFrame& Frame = Car.Frame();
	const UAusterityState* State = UAusterityState::Get(&Car);
	const float Rain = State ? State->Rain : 0;

	for (int32 Index = 0; Index < Frame.WheelCount; ++Index)
	{
		UStaticMeshComponent* Wheel = Part(WheelName(Index));
		if (!Wheel) continue;
		const FAusterityWheelFrame& At = Frame.Wheels[Index];
		const float Rise = (At.Compression - RestCompression[Index]) * 100;
		const float Bent = Car.Damage.Alignment.IsValidIndex(Index) ? Car.Damage.Alignment[Index] * 2.2f : 0;
		const FQuat Turn = FQuat(FVector::UpVector, At.Steer + Bent) * FQuat(FVector::RightVector, At.Angle);
		// The engine's cylinder stands on end. Lay it on its side.
		const FQuat Lay = bStandIn ? FQuat(FVector::ForwardVector, HALF_PI) : FQuat::Identity;
		Wheel->SetRelativeLocationAndRotation(WheelRest[Index] + FVector(0, 0, Rise), Turn * Lay);
	}
	if (Meshes)
	{
		for (const FAusterityCarMeshes::FDoor& Door : Meshes->Doors)
		{
			UStaticMeshComponent* Panel = Part(Door.Part);
			if (!Panel) continue;
			const float Open = FMath::SmoothStep(0.f, 1.f, Car.DoorOpen(Door.Side));
			if (!Door.Slide.IsNearlyZero()) Panel->SetRelativeLocation(Door.Pivot + Door.Slide * Open);
			else Panel->SetRelativeRotation(FQuat(Door.Axis, Door.Open * Open));
		}
		const AusVehicleParams& P = *Car.Model().Params;
		if (UStaticMeshComponent* Rim = Part(Meshes->Steering.Part))
		{
			// The file's axis points at the driver and turns left when positive.
			const float Lock = Frame.Steer * P.steer_lock * FMath::Min(P.steer_ratio, 13.0);
			Rim->SetRelativeRotation(FQuat(Meshes->Steering.Axis, Lock));
		}
		const auto Press = [this](const FAusterityCarMeshes::FTurn& Pedal, float Amount)
		{
			if (UStaticMeshComponent* Seen = Part(Pedal.Part)) Seen->SetRelativeRotation(FQuat(Pedal.Axis, Pedal.Sweep * Amount));
		};
		const bool bDrives = Car.VehicleStatus().Driver != EAusterityDriver::Nobody;
		ClutchFoot = FMath::FInterpTo(ClutchFoot, bDrives && (Frame.bShifting || Frame.Clutch < 0.35f) ? 1 : 0, Dt, 16);
		Press(Meshes->Clutch, ClutchFoot);
		Press(Meshes->Brake, FMath::Pow(Frame.Brake, 0.7f));
		Press(Meshes->Throttle, Frame.Throttle);
		Press(Meshes->Handbrake, Car.IsHandbrakeOn() ? 1 : 0);
		if (UStaticMeshComponent* Lever = Part(Meshes->Lever))
		{
			// The usual gate: odd gears forward, even gears back, reverse in a plane of its own on the far left.
			FVector2D To = FVector2D::ZeroVector;
			const int32 Planes = (Meshes->LeverGears + 1) / 2;
			if (Frame.Gear > 0) To = FVector2D(Frame.Gear % 2 ? -1 : 1, Planes > 1 ? -1.0 + 2.0 * ((Frame.Gear - 1) / 2) / (Planes - 1) : 0.0);
			else if (Frame.Gear < 0) To = FVector2D(1, -1.7);
			// Out of one gear, across, into the next.
			const double Move = 9.0 * Dt;
			if (FMath::Abs(Stick.Y - To.Y) > 0.12 && FMath::Abs(Stick.X) > 0.12) Stick.X = FMath::FInterpConstantTo(Stick.X, 0, Move, 1);
			else if (FMath::Abs(Stick.Y - To.Y) > 0.01) Stick.Y = FMath::FInterpConstantTo(Stick.Y, To.Y, Move, 1);
			else Stick.X = FMath::FInterpConstantTo(Stick.X, To.X, Move, 1);
			const float Rattle = 0.012f * FMath::Sin(Frame.Time * 83) * FMath::Clamp(Frame.EngineLoad + 0.3f, 0.f, 1.f) * (Frame.bEngineOn ? 1 : 0);
			Lever->SetRelativeRotation(FQuat(FVector::ForwardVector, -Stick.Y * Meshes->LeverAcross * 0.5f)
				* FQuat(FVector::RightVector, -(Stick.X * Meshes->LeverAlong * 0.5f + Rattle)));
		}
		if (UStaticMeshComponent* Pendant = Part(Hanging))
		{
			const float Down = FMath::Max(4.f, Frame.Felt.Z);
			Dangle.Follow(FVector(FMath::Clamp(FMath::Atan2(Frame.Felt.X, Down), -0.9f, 0.9f), FMath::Clamp(FMath::Atan2(Frame.Felt.Y, Down), -0.9f, 0.9f), 0), 1.7, 0.09, Dt);
			Pendant->SetRelativeRotation(FQuat(FVector::ForwardVector, -Dangle.Value.Y) * FQuat(FVector::RightVector, Dangle.Value.X));
		}
		// What is tied to the roof leans after the car does.
		if (UStaticMeshComponent* Load = Part(TEXT("RoofLoad")))
			Load->SetRelativeRotation(FQuat(FVector::ForwardVector, FMath::Clamp(Frame.CargoY, -9.f, 9.f) * 0.0055f)
				* FQuat(FVector::RightVector, FMath::Clamp(-Frame.CargoX, -9.f, 9.f) * 0.0045f));
		// Cheap clocks: a hand on a hair spring that lags and trembles a little.
		auto Hand = [Dt](float& Value, float& Rate, float Goal)
		{
			const float W = 11, H = FMath::Min(Dt, 0.05f);
			Rate = (Rate + (Goal - Value) * W * W * H) / (1 + 2 * 0.55f * W * H + W * W * H * H);
			Value += Rate * H;
			return Value;
		};
		const float Kmh = FMath::Abs(Frame.Velocity.X) * 3.6f;
		const float Tremble = 0.0035f * FMath::Sin(Frame.Time * 71) * FMath::Clamp(Frame.Rpm / 900, 0.f, 1.f);
		if (UStaticMeshComponent* Needle = Part(Meshes->Speed.Part))
			Needle->SetRelativeRotation(FQuat(Meshes->Speed.Axis, Meshes->Speed.Sweep
				* FMath::Clamp(Hand(SpeedNeedle, SpeedRate, Kmh / Meshes->Speed.Max) + Tremble * 0.6f, 0.f, 1.04f)));
		if (UStaticMeshComponent* Needle = Part(Meshes->Tach.Part))
			Needle->SetRelativeRotation(FQuat(Meshes->Tach.Axis, Meshes->Tach.Sweep
				* FMath::Clamp(Hand(TachNeedle, TachRate, Frame.Rpm / Meshes->Tach.Max) + Tremble, 0.f, 1.04f)));
		const bool bWipe = (Car.bWipers || Rain > 0.12f) && Car.DriverActor() != nullptr;
		if (bWipe || WiperPhase > 0)
		{
			const float Was = WiperPhase;
			WiperPhase += Dt * (Rain > 0.6f ? 0.95f : 0.62f);
			if (WiperPhase >= 1) WiperPhase = bWipe ? WiperPhase - 1 : 0;
			if (Was < 0.5f && WiperPhase >= 0.5f) UAusterityEvents::Send(&Car, TEXT("vehicle.wiper"), NAME_None, 0, Car.GetActorLocation(), &Car);
			const float Sweep = 0.5f - 0.5f * FMath::Cos(2 * PI * WiperPhase);
			for (const FAusterityCarMeshes::FTurn& Wiper : Meshes->Wipers)
				if (UStaticMeshComponent* Arm = Part(Wiper.Part)) Arm->SetRelativeRotation(FQuat(Wiper.Axis, Wiper.Sweep * Sweep));
		}
	}

	// Lamps. Old bulbs take a moment to warm and to die.
	const bool bPower = Car.VehicleStatus().Fuel >= 0;
	Glow = FMath::FInterpTo(Glow, Car.bHeadlamps && bPower ? 1 : 0, Dt, 14);
	Tell(TEXT("Headlamps"), Glow);
	// The lens takes its tail light from the headlamp switch.
	Tell(TEXT("Brake"), Frame.Brake > 0.04f && Frame.Gear >= 0 ? 1 : 0);
	Tell(TEXT("Reverse"), Frame.Gear < 0 && Frame.bEngineOn ? 1 : 0);
	Tell(TEXT("Dash"), Car.bHeadlamps ? 1 : 0.12f);
	Tell(TEXT("Wetness"), Rain);
	if (Car.Indicator != EAusterityIndicator::Off)
	{
		BlinkPhase = FMath::Fmod(BlinkPhase + Dt * 1.45f, 1.f);
	}
	else BlinkPhase = 0;
	const float Blink = Car.Indicator != EAusterityIndicator::Off && BlinkPhase < 0.5f ? 1 : 0;
	Tell(TEXT("IndicatorLeft"), Car.Indicator != EAusterityIndicator::Right ? Blink : 0);
	Tell(TEXT("IndicatorRight"), Car.Indicator != EAusterityIndicator::Left ? Blink : 0);
	if (Car.bSiren) BeaconPhase = FMath::Fmod(BeaconPhase + Dt * 2.1f, 1.f);
	Tell(TEXT("Beacon"), Car.bSiren ? 0.15f + 0.85f * FMath::Pow(FMath::Max(0.f, FMath::Cos(2 * PI * BeaconPhase)), 6) : 0);
	Tell(TEXT("Mist"), Car.Mist);
	const bool bLit = Glow > 0.05f;
	for (int32 Side = 0; Side < Beams.Num(); ++Side)
	{
		USpotLightComponent* Beam = Beams[Side];
		const bool bOut = HeadBits[Side] && (Car.Damage.LampsOut & HeadBits[Side]) == HeadBits[Side];
		// The player's left beam casts shadows. Traffic lights the road with one plain cone: a shadow that moves every frame is drawn again every frame.
		const bool bMine = Car.VehicleStatus().Driver == EAusterityDriver::Player;
		const bool bShow = bLit && !bOut && (bMine || Side == 0);
		const bool bShadow = bMine && Side == 0;
		if (bool(Beam->CastShadows) != bShadow) Beam->SetCastShadows(bShadow);
		const float Reach = bMine ? MyReach : TheirReach;
		if (Beam->AttenuationRadius != Reach) Beam->SetAttenuationRadius(Reach);
		if (Beam->IsVisible() != bShow) Beam->SetVisibility(bShow);
		if (bShow) Beam->SetIntensity((bMine ? MyBeam : TheirBeam) * Glow);
	}
}

void UAusterityCarBody::Crumple(AAusterityCar& Car, const FVector& Where, const FVector& Push, float Amount)
{
	const float Reach = 45 + Amount * 110;
	for (const FFragile& Piece : Fragile)
	{
		int32& Gone = Piece.bLamp ? Car.Damage.LampsOut : Car.Damage.GlassOut;
		// Lamps go in a knock. Glass needs a harder one.
		if ((Gone & Piece.Bit) || Amount < (Piece.bLamp ? 0.1f : 0.34f)) continue;
		if (FVector::Dist(Piece.Centre, Where) > (Piece.bLamp ? Reach : Reach * 0.8f)) continue;
		Gone |= Piece.Bit;
		UAusterityEvents::Send(&Car, TEXT("break"), TEXT("glass"), 2 + Amount * 10, Car.GetActorTransform().TransformPosition(Piece.Centre), &Car);
	}
	for (int32 End = 0; End < 2; ++End)
	{
		// The far end of a hard blow takes the bumper with it.
		const int32 Bit = 1 << (30 - End);
		if (Bumpers[End].IsNone() || (Car.Damage.LampsOut & Bit) || Amount < 0.42f || (End == 0) != (Where.X > 0)) continue;
		if (FMath::Abs(Where.X) < BumperBox[End].GetCenter().GetAbs().X - 70) continue;
		Car.Damage.LampsOut |= Bit;
		Drop(Car, Bumpers[End], Push, 9);
	}
	ShowDamage(Car);
}

/** Leave a part behind on the road. */
AActor* UAusterityCarBody::Drop(AAusterityCar& Car, FName Name, const FVector& Push, float Mass)
{
	UStaticMeshComponent* Seen = Part(Name);
	if (!Seen || !Seen->IsVisible()) return nullptr;
	AStaticMeshActor* Loose = Car.GetWorld()->SpawnActor<AStaticMeshActor>(Seen->GetComponentLocation(), Seen->GetComponentRotation());
	if (!Loose) return nullptr;
	Loose->SetLifeSpan(60);
	const auto Copy = [](UStaticMeshComponent* To, const UStaticMeshComponent* From)
	{
		To->SetMobility(EComponentMobility::Movable);
		To->SetStaticMesh(From->GetStaticMesh());
		for (int32 Slot = 0; Slot < From->GetNumMaterials(); ++Slot) To->SetMaterial(Slot, From->GetMaterial(Slot));
	};
	UStaticMeshComponent* Mesh = Loose->GetStaticMeshComponent();
	Copy(Mesh, Seen);
	// Car parts have no collision of their own, so give the loose piece a plain box of its size.
	UBoxComponent* Shell = NewObject<UBoxComponent>(Loose, NAME_None, RF_Transient);
	const FBoxSphereBounds Size = Seen->GetStaticMesh()->GetBounds();
	Shell->SetBoxExtent(Size.BoxExtent.ComponentMax(FVector(3)));
	Shell->SetWorldLocationAndRotation(Seen->GetComponentTransform().TransformPosition(Size.Origin), Seen->GetComponentQuat());
	Shell->SetCollisionProfileName(TEXT("PhysicsActor"));
	Shell->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Ignore);
	Shell->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Loose->SetRootComponent(Shell);
	Shell->RegisterComponent();
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->AttachToComponent(Shell, FAttachmentTransformRules::KeepWorldTransform);
	for (USceneComponent* Child : Seen->GetAttachChildren())
	{
		const UStaticMeshComponent* Piece = Cast<UStaticMeshComponent>(Child);
		if (!Piece || !Piece->IsVisible()) continue;
		UStaticMeshComponent* Extra = NewObject<UStaticMeshComponent>(Loose, NAME_None, RF_Transient);
		Copy(Extra, Piece);
		Extra->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Extra->SetupAttachment(Shell);
		Extra->RegisterComponent();
		Extra->SetWorldTransform(Piece->GetComponentTransform());
	}
	Shell->SetSimulatePhysics(true);
	Shell->SetMassOverrideInKg(NAME_None, Mass);
	Shell->SetPhysicsLinearVelocity(Car.GetVelocity() * 0.9 + Car.GetActorTransform().TransformVectorNoScale(-Push * 200 + FVector(0, 0, 150)));
	Shell->SetPhysicsAngularVelocityInDegrees(FVector(40, 160, 90));
	return Loose;
}

void UAusterityCarBody::ShedWheel(AAusterityCar& Car, int32 Index, const FVector& Push)
{
	const float Side = Index % 2 ? 1 : -1;
	if (AActor* Loose = Drop(Car, WheelName(Index), Push * 0.4 - FVector(0, Side * 0.7, 0), 14))
		if (UPrimitiveComponent* Shell = Cast<UPrimitiveComponent>(Loose->GetRootComponent()))
			Shell->SetPhysicsAngularVelocityInDegrees(Car.GetActorRightVector() * Car.Frame().Velocity.X * 190);
	ShowDamage(Car);
}

void UAusterityCarBody::Exhibit(AAusterityCar& Car, bool bDented)
{
	Car.Damage.LampsOut = Car.Damage.GlassOut = 0;
	if (bDented)
		for (const FFragile& Piece : Fragile)
			if (Piece.bLamp && Piece.Centre.X > 0 && Piece.Centre.Y < 0) Car.Damage.LampsOut |= Piece.Bit;
	ShowDamage(Car);
}

void UAusterityCarBody::OpenPanel(FName Name, float Open)
{
	if (!Meshes) return;
	for (const FAusterityCarMeshes::FDoor& Door : Meshes->RearDoors)
		if (Door.Part == Name)
			if (UStaticMeshComponent* Panel = Part(Name)) Panel->SetRelativeRotation(FQuat(Door.Axis, Door.Open * Open));
	for (const FAusterityCarMeshes::FPart& Piece : Meshes->Parts)
		if (Piece.Name == Name && Piece.Group == TEXT("panel"))
			if (UStaticMeshComponent* Panel = Part(Name)) Panel->SetRelativeRotation(FQuat(Piece.Axis, Piece.Open * Open));
}

void UAusterityCarBody::ShowDamage(AAusterityCar& Car)
{
	const FAusterityCarDamage& D = Car.Damage;
	const bool bDented = D.Worst() > 0;
	for (const TPair<FName, TObjectPtr<UStaticMeshComponent>>& Pair : Parts)
		if (Pair.Value) Pair.Value->SetEvaluateWorldPositionOffset(bDented);
	Tell(TEXT("DamageFront"), D.Front);
	Tell(TEXT("DamageRear"), D.Rear);
	Tell(TEXT("DamageLeft"), D.Left);
	Tell(TEXT("DamageRight"), D.Right);
	Tell(TEXT("DamageRoof"), D.Roof);
	// The rest of the paint only gets a few scratches. At full strength they covered the whole car like camouflage.
	Tell(TEXT("Damage"), D.Worst() * 0.25f);
	for (const FFragile& Piece : Fragile)
		if (UStaticMeshComponent* Seen = Part(Piece.Part)) Seen->SetVisibility(!((Piece.bLamp ? D.LampsOut : D.GlassOut) & Piece.Bit));
	for (int32 End = 0; End < 2; ++End)
		if (UStaticMeshComponent* Seen = Part(Bumpers[End])) Seen->SetVisibility(!(D.LampsOut & (1 << (30 - End))), true);
	for (int32 Index = 0; Index < FAusterityCarFrame::MaxWheels; ++Index)
		if (UStaticMeshComponent* Seen = Part(WheelName(Index))) Seen->SetVisibility(!(D.LostWheels & (1 << Index)), true);
}
