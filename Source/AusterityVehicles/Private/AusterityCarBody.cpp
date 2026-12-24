#include "AusterityCarBody.h"

#include "AusterityCarMeshes.h"
#include "AusterityEvents.h"
#include "AusterityLog.h"
#include "AusterityState.h"
#include "AusterityVehicleWorld.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "austerity_sim.h"

namespace
{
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
	BlinkL.Reset();
	BlinkR.Reset();
	Fragile.Reset();
	HeadBits[0] = HeadBits[1] = 0;
	Shown.Reset();
}

UStaticMeshComponent* UAusterityCarBody::AddPart(AAusterityCar& Car, FName Name, UStaticMesh* Mesh, USceneComponent* Parent, const FVector& At, int32 Blinks)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(&Car, MakeUniqueObjectName(&Car, UStaticMeshComponent::StaticClass(), Name), RF_Transient);
	Part->SetMobility(EComponentMobility::Movable);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetGenerateOverlapEvents(false);
	Part->SetCanEverAffectNavigation(false);
	Part->bReceivesDecals = false;
	Part->SetStaticMesh(Mesh);
	Part->SetupAttachment(Parent);
	Part->SetRelativeLocation(At);
	Part->RegisterComponent();
	for (int32 Slot = 0; Slot < Part->GetNumMaterials(); ++Slot)
	{
		UMaterialInterface* Source = Part->GetMaterial(Slot);
		if (!Source) continue;
		if (Blinks)
		{
			UMaterialInstanceDynamic* Lens = UMaterialInstanceDynamic::Create(Source, &Car);
			Part->SetMaterial(Slot, Lens);
			(Blinks < 0 ? BlinkL : BlinkR).Add(Lens);
			continue;
		}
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
			AddPart(Car, Part->Name, Mesh, Parent, At, Part->Name.ToString().Contains(TEXT("Indicator")) ? (Part->Pivot.Y < 0 ? -1 : 1) : 0);
		}
		int32 Lamp = 0, Pane = 0;
		for (const FAusterityCarMeshes::FPart& Piece : Meshes->Parts)
		{
			const bool bLamp = Piece.Group == TEXT("lamp"), bGlass = Piece.Group == TEXT("glass");
			if (!bLamp && !bGlass) continue;
			const int32 Bit = 1 << FMath::Min(bLamp ? Lamp++ : Pane++, 30);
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

	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		USpotLightComponent* Beam = NewObject<USpotLightComponent>(&Car, Side < 0 ? TEXT("BeamL") : TEXT("BeamR"), RF_Transient);
		Beam->SetMobility(EComponentMobility::Movable);
		Beam->SetupAttachment(Car.GetRootComponent());
		Beam->SetRelativeLocationAndRotation(FVector(Size.X / 2 - 4, Side * Size.Y * 0.34, 62), FRotator(-3.2, Side * 1.5, 0));
		Beam->SetIntensityUnits(ELightUnits::Candelas);
		Beam->SetIntensity(9000);
		Beam->SetLightColor(FLinearColor(1.0f, 0.83f, 0.6f));
		Beam->SetInnerConeAngle(9);
		Beam->SetOuterConeAngle(33);
		Beam->SetAttenuationRadius(6500);
		Beam->SetSourceRadius(6);
		Beam->SetCastShadows(Side < 0);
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

void UAusterityCarBody::Animate(AAusterityCar& Car, float Dt)
{
	const FAusterityCarFrame& Frame = Car.Frame();
	const UAusterityState* State = UAusterityState::Get(&Car);
	const float Rain = State ? State->Rain : 0;

	for (int32 Index = 0; Index < Frame.WheelCount; ++Index)
	{
		const FName Name = Meshes && !bStandIn && Meshes->Wheels.IsValidIndex(Index) ? Meshes->Wheels[Index].Part : WheelNames[Index];
		UStaticMeshComponent* Wheel = Part(Name);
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
	const float Tail = Car.bHeadlamps ? 0.22f : 0;
	Tell(TEXT("Brake"), Frame.Brake > 0.04f && Frame.Gear >= 0 ? 1 : Tail);
	Tell(TEXT("Reverse"), Frame.Gear < 0 && Frame.bEngineOn ? 1 : 0);
	Tell(TEXT("Dash"), Car.bHeadlamps ? 1 : 0.12f);
	Tell(TEXT("Wetness"), Rain);
	if (Car.Indicator != EAusterityIndicator::Off)
	{
		BlinkPhase = FMath::Fmod(BlinkPhase + Dt * 1.45f, 1.f);
	}
	else BlinkPhase = 0;
	const float Blink = Car.Indicator != EAusterityIndicator::Off && BlinkPhase < 0.5f ? 1 : 0;
	const auto Signal = [this](const TArray<TObjectPtr<UMaterialInstanceDynamic>>& Lenses, const TCHAR* Key, float Value)
	{
		float& Last = Shown.FindOrAdd(Key, -1000);
		if (Last == Value) return;
		Last = Value;
		for (UMaterialInstanceDynamic* Lens : Lenses) Lens->SetScalarParameterValue(TEXT("Indicator"), Value);
	};
	Signal(BlinkL, TEXT("BlinkL"), Car.Indicator != EAusterityIndicator::Right ? Blink : 0);
	Signal(BlinkR, TEXT("BlinkR"), Car.Indicator != EAusterityIndicator::Left ? Blink : 0);
	Tell(TEXT("Mist"), Car.Mist);
	const bool bLit = Glow > 0.05f;
	for (int32 Side = 0; Side < Beams.Num(); ++Side)
	{
		USpotLightComponent* Beam = Beams[Side];
		const bool bOut = HeadBits[Side] && (Car.Damage.LampsOut & HeadBits[Side]) == HeadBits[Side];
		// One shadowed beam pair for the player. Traffic lights the road with one plain cone.
		const bool bMine = Car.VehicleStatus().Driver == EAusterityDriver::Player;
		const bool bShow = bLit && !bOut && (bMine || Side == 0);
		if (Beam->IsVisible() != bShow) Beam->SetVisibility(bShow);
		if (bShow) Beam->SetIntensity(9000 * Glow);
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
	ShowDamage(Car);
}

void UAusterityCarBody::ShowDamage(AAusterityCar& Car)
{
	const FAusterityCarDamage& D = Car.Damage;
	Tell(TEXT("DamageFront"), D.Front);
	Tell(TEXT("DamageRear"), D.Rear);
	Tell(TEXT("DamageLeft"), D.Left);
	Tell(TEXT("DamageRight"), D.Right);
	Tell(TEXT("DamageRoof"), D.Roof);
	Tell(TEXT("Damage"), D.Worst());
	for (const FFragile& Piece : Fragile)
		if (UStaticMeshComponent* Seen = Part(Piece.Part)) Seen->SetVisibility(!((Piece.bLamp ? D.LampsOut : D.GlassOut) & Piece.Bit));
}
