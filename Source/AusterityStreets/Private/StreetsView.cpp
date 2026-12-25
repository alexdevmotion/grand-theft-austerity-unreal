#include "StreetsView.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "StreetCar.h"

using namespace Streets;

namespace
{
	/** Key of the patrol car's own mesh among the styles. */
	constexpr int32 Cruiser = 100;
	const FLinearColor Palette[] = {
		FLinearColor(0.62f, 0.58f, 0.47f), FLinearColor(0.42f, 0.03f, 0.03f), FLinearColor(0.10f, 0.17f, 0.30f), FLinearColor(0.72f, 0.72f, 0.70f),
		FLinearColor(0.16f, 0.24f, 0.13f), FLinearColor(0.55f, 0.30f, 0.05f), FLinearColor(0.05f, 0.05f, 0.06f), FLinearColor(0.35f, 0.42f, 0.48f)
	};
}

AAusterityStreetsView::AAusterityStreetsView()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	PrimaryActorTick.bCanEverTick = false;
}

UMaterialInterface* AAusterityStreetsView::Colour(const FLinearColor& Tint, float Glow)
{
	UMaterialInterface* Lamp = Glow > 0 ? LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Streets/M_StreetLamp.M_StreetLamp"), nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
	UMaterialInterface* Plain = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Lamp ? Lamp : Plain, this);
	Material->SetVectorParameterValue(TEXT("Color"), Tint);
	Material->SetScalarParameterValue(TEXT("Glow"), Glow);
	return Material;
}

UInstancedStaticMeshComponent* AAusterityStreetsView::AddComponent(UStaticMesh* Mesh, UMaterialInterface* Material, float CullDistance, bool bMoves)
{
	UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(this);
	Component->SetStaticMesh(Mesh);
	if (Material) Component->SetMaterial(0, Material);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetCanEverAffectNavigation(false);
	Component->SetCullDistances(0, CullDistance);
	Component->bDisableCollision = true;
	Component->SetHasPerInstancePrevTransforms(bMoves);
	// Distant cars never show dents. Leaving the car paint's vertex offset on would draw their shadows again in every frame.
	Component->SetEvaluateWorldPositionOffset(false);
	Component->SetupAttachment(RootComponent);
	Component->RegisterComponent();
	Components.Add(Component);
	return Component;
}

void AAusterityStreetsView::SetupFleet(FFleet& Fleet, bool bMoves)
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	TArray<int32> Wanted;
	for (int32 Style = -2; Style <= 31; ++Style) Wanted.Add(Style);
	Wanted.Add(Cruiser);
	for (const int32 Style : Wanted)
	{
		const FString Name = Style == Cruiser ? FString(TEXT("SM_Far_Cruiser")) : Style == -1 ? FString(TEXT("SM_Tram")) : Style == -2 ? FString(TEXT("SM_Bus")) : FString::Printf(TEXT("SM_Far_%d"), Style);
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Streets/%s.%s"), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (Mesh) Fleet.Styles.Add(Style).Component = AddComponent(Mesh, nullptr, 90000, bMoves);
	}
	for (const FLinearColor& Tint : Palette) Fleet.Paints.AddDefaulted_GetRef().Component = AddComponent(Cube, Colour(Tint), 60000, bMoves);
	Fleet.Cabins.Component = AddComponent(Cube, Colour(FLinearColor(0.02f, 0.025f, 0.03f)), 60000, bMoves);
	Fleet.Wheels.Component = AddComponent(Cylinder, Colour(FLinearColor(0.015f, 0.015f, 0.015f)), 18000, bMoves);
}

void AAusterityStreetsView::Setup(const Traffic& Traffic)
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	SetupFleet(Moving, true);
	SetupFleet(Still, false);
	BrakeLamps.Component = AddComponent(Cube, Colour(FLinearColor(1, 0.02f, 0.01f), 3), 60000);
	HeadLamps.Component = AddComponent(Cube, Colour(FLinearColor(1, 0.86f, 0.62f), 5), 90000);
	Lights[0].Component = AddComponent(Cylinder, Colour(FLinearColor(1, 0.03f, 0.01f), 5), 60000, false);
	Lights[1].Component = AddComponent(Cylinder, Colour(FLinearColor(1, 0.42f, 0.02f), 5), 60000, false);
	Lights[2].Component = AddComponent(Cylinder, Colour(FLinearColor(0.05f, 1, 0.32f), 5), 60000, false);

	// The original hangs three 30 cm lenses on the arm at each corner. Red is on top.
	for (int32 N = 0; N < static_cast<int32>(Traffic.map.nodes.size()); ++N)
	{
		const Node& At = Traffic.map.nodes[N];
		if (!At.lights) continue;
		for (int32 Side = 0; Side < 4; ++Side)
		{
			// Corner frames in the original's axes: x right, z back, turned about y.
			const double Yaw = Side * Pi / 2, C = FMath::Cos(Yaw), S = FMath::Sin(Yaw);
			FLens Lens;
			Lens.Node = N;
			Lens.bNorthSouth = Side % 2 == 0;
			for (int32 Row = 0; Row < 3; ++Row)
			{
				const double X = 5.5, Z = 8.81;
				const Vec Offset = StreetMap::fromRef(X * C + Z * S, 5.21 - Row * 0.42, -X * S + Z * C);
				const FVector Place = StreetUnits::To(Vec{ At.at.x + Offset.x, At.at.y + Offset.y, Offset.z });
				// The cylinder's axis points along the street, towards the driver.
				const FVector Facing = StreetUnits::To(StreetMap::fromRef(S, 0, C)).GetSafeNormal();
				Lens.Place[Row] = FTransform(FRotationMatrix::MakeFromZ(Facing).ToQuat(), Place, FVector(0.27, 0.27, 0.02));
			}
			Lenses.Add(Lens);
		}
	}
	LensShown.Init(255, Lenses.Num());
	for (FBatch& Batch : Lights)
	{
		TArray<FTransform> Hidden;
		Hidden.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector), Lenses.Num());
		Batch.Component->AddInstances(Hidden, false, true);
	}
}

void AAusterityStreetsView::Flush(FBatch& Batch)
{
	UInstancedStaticMeshComponent* Component = Batch.Component.Get();
	if (!Component) return;
	const int32 Now = Component->GetInstanceCount();
	if (Now < Batch.Places.Num())
	{
		TArray<FTransform> Extra;
		Extra.Append(Batch.Places.GetData() + Now, Batch.Places.Num() - Now);
		Component->AddInstances(Extra, false, true);
	}
	// Spare instances wait out of sight. Removing and adding them would rebuild the buffers.
	while (Batch.Places.Num() < Now)
	{
		const FTransform Nowhere(FQuat::Identity, FVector(0, 0, -100000), FVector::ZeroVector);
		Batch.Add(Nowhere, Nowhere);
	}
	if (Batch.Places.Num())
	{
		// The renderer takes the new places as they are. Marking the component dirty would throw its history away.
		if (Component->PerInstancePrevTransform.Num()) Component->BatchUpdateInstancesTransforms(0, Batch.Places, Batch.Before, true, false, false);
		else Component->BatchUpdateInstancesTransforms(0, Batch.Places, true, false, false);
	}
	Batch.Places.Reset();
	Batch.Before.Reset();
}

void AAusterityStreetsView::ShowLights(const Traffic& Traffic)
{
	bool bChanged[3] = {};
	for (int32 N = 0; N < Lenses.Num(); ++N)
	{
		const Light Now = Traffic.map.light(Lenses[N].Node, Lenses[N].bNorthSouth, Traffic.time);
		uint8 Lit = Now == Light::Red ? 0 : Now == Light::Amber ? 1 : Now == Light::Green ? 2 : 3;
		// In a power cut the lamps are dead, not flashing.
		if (Lit == LensShown[N]) continue;
		for (int32 Row = 0; Row < 3; ++Row)
		{
			if (Row != Lit && Row != LensShown[N] && LensShown[N] != 255) continue;
			FTransform Place = Lenses[N].Place[Row];
			if (Row != Lit) Place.SetScale3D(FVector::ZeroVector);
			Lights[Row].Component->UpdateInstanceTransform(N, Place, true, false, true);
			bChanged[Row] = true;
		}
		LensShown[N] = Lit;
	}
	for (int32 Row = 0; Row < 3; ++Row)
		if (bChanged[Row]) Lights[Row].Component->MarkRenderStateDirty();
}

void AAusterityStreetsView::Flush(FFleet& Fleet)
{
	for (auto& Style : Fleet.Styles) Flush(Style.Value);
	for (FBatch& Paint : Fleet.Paints) Flush(Paint);
	Flush(Fleet.Cabins);
	Flush(Fleet.Wheels);
}

void AAusterityStreetsView::Add(FFleet& Fleet, const Shape& S, uint32 PaintIndex, double Wheel, const FStep& Car)
{
	if (FBatch* Style = Fleet.Styles.Find(S.style))
	{
		Style->Add(Car.Now, Car.Before);
		return;
	}
	const auto Box = [&Car](FBatch& Batch, double X, double Y, double Z, double L, double W, double H) {
		const FTransform Part(FQuat::Identity, FVector(X, Y, Z) * 100, FVector(L, W, H));
		Batch.Add(Part * Car.Now, Part * Car.Before);
	};
	FBatch& Paint = Fleet.Paints[S.kind == Kind::Tram || S.kind == Kind::Bus ? 1 : PaintIndex % UE_ARRAY_COUNT(Palette)];
	if (S.kind == Kind::Tram || S.kind == Kind::Bus)
	{
		Box(Paint, 0, 0, 0.35 + (S.height - 0.35) * 0.5, S.length, S.width, S.height - 0.35);
		Box(Fleet.Cabins, 0, 0, S.height * 0.66, S.length * 0.96, S.width + 0.02, S.height * 0.3);
	}
	else if (S.kind == Kind::Car)
	{
		Box(Paint, 0, 0, 0.22 + S.height * 0.2, S.length, S.width, S.height * 0.4);
		Box(Fleet.Cabins, -S.length * 0.04, 0, S.height * 0.78, S.length * 0.48, S.width * 0.84, S.height * 0.38);
		Box(Paint, -S.length * 0.05, 0, S.height * 0.985, S.length * 0.4, S.width * 0.82, 0.04);
	}
	else
	{
		Box(Paint, S.length * 0.36, 0, S.height * 0.55, S.length * 0.26, S.width, S.height * 0.75);
		Box(Fleet.Cabins, S.length * 0.365, 0, S.height * 0.72, S.length * 0.26, S.width + 0.02, S.height * 0.22);
		Box(Paint, -S.length * 0.14, 0, S.height * 0.52, S.length * 0.7, S.width * 0.98, S.height * 0.55);
	}
	if (S.kind == Kind::Tram) return;
	const double R = S.kind == Kind::Car ? 0.3 : 0.5;
	for (int32 W = 0; W < 4; ++W)
	{
		const double X = (W < 2 ? 0.5 : -0.5) * S.base, Y = (W % 2 ? 0.5 : -0.5) * (S.width - 0.18);
		const FRotator Turn(0, W < 2 ? FMath::RadiansToDegrees(Wheel) : 0, 0);
		const FTransform Part = FTransform(FRotator(0, 0, 90).Quaternion(), FVector::ZeroVector, FVector(R * 2, R * 2, 0.17)) * FTransform(Turn, FVector(X, Y, R) * 100);
		Fleet.Wheels.Add(Part * Car.Now, Part * Car.Before);
	}
}

void AAusterityStreetsView::ShowParked(const std::vector<Parked>& Cars, const std::vector<int>& Which)
{
	for (const int Index : Which)
	{
		const Parked& P = Cars[Index];
		const FQuat Lean = FRotator(0, FMath::RadiansToDegrees(P.pose.yaw), 0).Quaternion() * FQuat(FVector::ForwardVector, P.lean);
		const FTransform Place(Lean, StreetUnits::To(P.pose.at));
		Add(Still, P.shape, P.paint, 0, { Place, Place });
	}
	Flush(Still);
}

void AAusterityStreetsView::Show(const Traffic& Traffic, const TSet<int32>& Skip, bool bLamps)
{
	const int32 Count = static_cast<int32>(Traffic.agents.size());
	if (Last.Num() != Count) Last.Init(FTransform(FVector(0, 0, -1e6)), Count);
	for (int32 I = 0; I < Count; ++I)
	{
		const Agent& A = Traffic.agents[I];
		if (!A.active) continue;
		const Shape& S = A.shape;
		const double Pitch = FMath::RadiansToDegrees(FMath::Atan2(A.front.z - A.rear.z, S.base));
		const FTransform Car(FRotator(Pitch, FMath::RadiansToDegrees(A.pose.yaw), 0), StreetUnits::To(A.pose.at));
		// A slot that jumped holds another car now.
		const bool bNew = FVector::DistSquared(Last[I].GetLocation(), Car.GetLocation()) > FMath::Square(800.0);
		const FStep Step{ Car, bNew ? Car : Last[I] };
		Last[I] = Car;
		if (Skip.Contains(I)) continue;
		Shape Drawn = S;
		if (A.patrol && Moving.Styles.Contains(Cruiser)) Drawn.style = Cruiser;
		Add(Moving, Drawn, A.paint, A.wheel, Step);
		const double Height = S.kind == Kind::Tram ? 0.98 : S.kind == Kind::Bus ? 0.9 : 0.62;
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			const auto Lamp = [&](FBatch& Batch, double X, double Y, double W, double H) {
				const FTransform Part(FQuat::Identity, FVector(X, Side * Y, Height) * 100, FVector(0.03, W, H));
				Batch.Add(Part * Step.Now, Part * Step.Before);
			};
			if (bLamps) Lamp(HeadLamps, S.length * 0.5 + 0.01, S.width * 0.34, 0.15, 0.1);
			if (A.braking) Lamp(BrakeLamps, -S.length * 0.5 - 0.01, S.width * 0.38, 0.2, 0.1);
		}
	}
	Flush(Moving);
	Flush(BrakeLamps);
	Flush(HeadLamps);
	ShowLights(Traffic);
}
