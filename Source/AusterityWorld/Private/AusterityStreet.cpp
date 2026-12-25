#include "AusterityStreet.h"

#include "AusterityAxes.h"
#include "AusterityData.h"
#include "AusterityEvents.h"
#include "AusterityInterfaces.h"
#include "AusterityLog.h"
#include "AusterityWeather.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"

namespace
{
	constexpr int32 SpotCount = 56, PointCount = 20;
	constexpr float LampReach = 15000;

	TAutoConsoleVariable<int32> LampShadows(TEXT("Austerity.LampShadows"), 5, TEXT("How many of the nearest street lamps cast shadows."));

	UStaticMesh* Mesh(const FString& Path)
	{
		const FString Name = FPaths::GetBaseFilename(Path);
		return LoadObject<UStaticMesh>(nullptr, *(Path + TEXT(".") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	FLinearColor Hex(double Value) { const uint32 V = uint32(Value); return FLinearColor(FColor((V >> 16) & 255, (V >> 8) & 255, V & 255)); }
}

AAusterityStreet::AAusterityStreet()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Movable);
}

AAusterityStreet* AAusterityStreet::Get(const UObject* WorldContext)
{
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	if (World)
		if (TActorIterator<AAusterityStreet> It(World); It) return *It;
	return nullptr;
}

/** Energy in kJ that tears a prop out, and what it weighs in kg afterwards. */
const AAusterityStreet::FKind& AAusterityStreet::KindOf(FName Kind)
{
	static const TMap<FName, FKind> Table = {
		{TEXT("bin"), {.25f, 22}}, {TEXT("crate"), {.2f, 18}}, {TEXT("barrel"), {.8f, 60}}, {TEXT("sign"), {1.6f, 24}}, {TEXT("fence"), {2.2f, 45}},
		{TEXT("barrier"), {1.4f, 40}}, {TEXT("bench"), {3.5f, 85}}, {TEXT("rail"), {9, 130}}, {TEXT("bollard"), {14, 70}}, {TEXT("cabinet"), {7, 110}},
		{TEXT("stall"), {5, 120}}, {TEXT("planter"), {16, 320}}, {TEXT("rubble"), {12, 260}}, {TEXT("signal"), {22, 160}}, {TEXT("pole"), {30, 190}},
		{TEXT("lamp"), {26, 165}}, {TEXT("shelter"), {38, 420}}, {TEXT("wreck"), {30, 700}}, {TEXT("tree"), {160, 700}}, {TEXT("monument"), {420, 2600}}};
	static const FKind Other{4, 60};
	const FKind* Found = Table.Find(Kind);
	return Found ? *Found : Other;
}

void AAusterityStreet::BeginPlay()
{
	Super::BeginPlay();
	const double Start = FPlatformTime::Seconds();
	LoadProps();
	LoadLamps();
	LoadScatter();
	LoadClutter();
	Flush();
	LoadFires();
	LoadRides();
	const auto Make = [this](auto* Light)
	{
		Light->SetupAttachment(RootComponent);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetIntensityUnits(ELightUnits::Lumens);
		Light->SetVisibility(false);
		Light->SetCastShadows(false);
		Light->VolumetricScatteringIntensity = 1.4f;
		Light->RegisterComponent();
		return Light;
	};
	for (int32 I = 0; I < SpotCount; I++)
	{
		USpotLightComponent* L = Make(NewObject<USpotLightComponent>(this));
		L->SetUsingAbsoluteRotation(true);
		L->SetWorldRotation(FRotator(-90, 0, 0));
		Spots.Add(L);
		SpotLamp.Add(INDEX_NONE);
	}
	for (int32 I = 0; I < PointCount; I++)
	{
		Points.Add(Make(NewObject<UPointLightComponent>(this)));
		PointLamp.Add(INDEX_NONE);
	}
	UE_LOG(LogAusterity, Display, TEXT("Street: %d batches, %d props, %d lamps in %.0f ms"), Batches.Num(), Places.Num(), Lamps.Num(), (FPlatformTime::Seconds() - Start) * 1000);
}

int32 AAusterityStreet::Batch(UStaticMesh* Mesh, FName Kind, bool bCollide)
{
	for (int32 I = 0; I < Batches.Num(); I++) if (Batches[I].Loose == Mesh) return I;
	UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
	// Fixed bodies, so not attached to the movable root. Registered in Flush once the instances are in.
	C->SetMobility(EComponentMobility::Static);
	C->SetStaticMesh(Mesh);
	C->SetCollisionProfileName(bCollide ? TEXT("BlockAllDynamic") : TEXT("NoCollision"));
	C->SetCollisionObjectType(ECC_WorldStatic);
	C->bSupportRemoveAtSwap = false;
	Held.Add(C);
	BatchOf.Add(C, Batches.Num());
	return Batches.Add({C, Mesh, Kind, {}, {}});
}

void AAusterityStreet::Put(int32 BatchIndex, FName Id, const FTransform& Where)
{
	FBatch& B = Batches[BatchIndex];
	const int32 Item = B.Ids.Add(Id);
	B.Waiting.Add(Where);
	if (!Id.IsNone()) Places.FindOrAdd(Id).Add({Id, BatchIndex, Item});
}

void AAusterityStreet::Flush()
{
	for (FBatch& B : Batches)
	{
		if (B.Waiting.Num()) B.Mesh->AddInstances(B.Waiting, false, true, false);
		B.Waiting.Empty();
		if (!B.Mesh->IsRegistered()) B.Mesh->RegisterComponent();
	}
}

void AAusterityStreet::LoadProps()
{
	const TSharedPtr<FJsonObject> Data = AusterityData::Load(TEXT("world/placements.json"));
	if (!Data) return;
	for (const auto& [Name, Value] : Data->GetObjectField(TEXT("props"))->Values)
	{
		UStaticMesh* M = Mesh(TEXT("/Game/World/Props/") + FString(*Name));
		if (!M) continue;
		TArray<FString> Parts;
		FString(*Name).ParseIntoArray(Parts, TEXT("_"));
		const int32 B = Batch(M, FName(Parts.IsValidIndex(1) ? Parts[1] : TEXT("prop")), true);
		for (const TSharedPtr<FJsonValue>& Row : Value->AsArray())
		{
			const TArray<TSharedPtr<FJsonValue>>& R = Row->AsArray();
			Put(B, FName(R[0]->AsString()), FTransform(FRotator(0, AusterityAxes::YawFromRef(R[4]->AsNumber()), 0),
				AusterityAxes::FromRef(FVector(R[1]->AsNumber(), R[2]->AsNumber(), R[3]->AsNumber()))));
		}
	}
	// Trees come in a few grown shapes. Height picks the nearest one and scales it.
	TArray<UStaticMesh*> Grown;
	for (int32 I = 1; I <= 12; I++) if (UStaticMesh* M = Mesh(FString::Printf(TEXT("/Game/World/Trees/tree_%d"), I))) Grown.Add(M);
	const TArray<TSharedPtr<FJsonValue>>* Trees;
	if (Grown.Num() && Data->TryGetArrayField(TEXT("trees"), Trees))
		for (const TSharedPtr<FJsonValue>& Row : *Trees)
		{
			const TArray<TSharedPtr<FJsonValue>>& R = Row->AsArray();
			const FName Id(R[0]->AsString());
			const uint32 Seed = GetTypeHash(R[0]->AsString());
			UStaticMesh* M = Grown[Seed % Grown.Num()];
			const double Tall = R[4]->AsNumber() * 100, Own = M->GetBounds().GetBox().Max.Z;
			const double Scale = FMath::Clamp(Tall / FMath::Max(Own, 1.), .35, 1.8);
			Put(Batch(M, TEXT("tree"), true), Id, FTransform(FRotator(0, (Seed >> 8) % 360, 0),
				AusterityAxes::FromRef(FVector(R[1]->AsNumber(), R[2]->AsNumber(), R[3]->AsNumber())), FVector(Scale)));
		}
}

/** The forest, rocks and grass of the mountains. */
void AAusterityStreet::LoadScatter()
{
	const TSharedPtr<FJsonObject> Data = AusterityData::Load(TEXT("world/scatter.json"));
	if (!Data) return;
	struct FGrown { const TCHAR* Kind; const TCHAR* Mesh; int32 Shapes; bool bSolid; float Far; };
	for (const FGrown& G : {FGrown{TEXT("spruce"), TEXT("spruce"), 6, true, 0}, FGrown{TEXT("dwarf"), TEXT("spruce"), 3, false, 0},
		FGrown{TEXT("rock"), TEXT("rock"), 4, false, 60000}, FGrown{TEXT("tuft"), TEXT("tuft"), 4, false, 14000}})
	{
		const TArray<TSharedPtr<FJsonValue>>* Rows;
		if (!Data->TryGetArrayField(G.Kind, Rows)) continue;
		TArray<UStaticMesh*> Shapes;
		for (int32 I = 1; I <= G.Shapes; I++) if (UStaticMesh* M = Mesh(FString::Printf(TEXT("/Game/World/Trees/%s_%d"), G.Mesh, I))) Shapes.Add(M);
		if (Shapes.IsEmpty()) continue;
		TArray<TArray<FTransform>> Where;
		Where.SetNum(Shapes.Num());
		for (int32 I = 0; I < Rows->Num(); I++)
		{
			const TArray<TSharedPtr<FJsonValue>>& R = (*Rows)[I]->AsArray();
			const auto N = [&R](int32 K) { return R[K]->AsNumber(); };
			const uint32 Seed = GetTypeHash(I * 7919);
			const FVector At = AusterityAxes::FromRef(FVector(N(0), N(1), N(2)));
			// Snow-laden trees stand high up only.
			const int32 Shape = G.bSolid ? (At.Z > 21000 ? 4 + Seed % 2 : Seed % 4) % Shapes.Num() : Seed % Shapes.Num();
			const FVector Own = Shapes[Shape]->GetBounds().GetBox().GetSize();
			// Unreal's X is depth, Y is width.
			FVector Scale(N(6) * 100 / Own.X, N(4) * 100 / Own.Y, N(5) * 100 / Own.Z);
			if (G.bSolid) { const double Tall = FMath::Clamp(Scale.Z, .3, 2.2); Scale = FVector(Tall * .95, Tall * .95, Tall); }
			Where[Shape].Add(FTransform(FRotator(0, AusterityAxes::YawFromRef(N(3)), 0), At, Scale));
		}
		for (int32 I = 0; I < Shapes.Num(); I++)
		{
			if (Where[I].IsEmpty()) continue;
			const int32 B = G.bSolid ? Batch(Shapes[I], TEXT("tree"), true) : Batches.Num();
			if (!G.bSolid)
			{
				// A batch of its own, so that dwarf pines do not share the collision of the tall ones.
				UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
				C->SetMobility(EComponentMobility::Static);
				C->SetStaticMesh(Shapes[I]);
				C->SetCollisionProfileName(TEXT("NoCollision"));
				if (G.Far > 0) C->SetCullDistances(G.Far * .8f, G.Far);
				C->SetCastShadow(FCString::Strcmp(G.Kind, TEXT("tuft")) != 0);
				C->AddInstances(Where[I], false, true, false);
				C->RegisterComponent();
				Held.Add(C);
				continue;
			}
			for (int32 K = 0; K < Where[I].Num(); K++) Put(B, FName(TEXT("spruce"), B * 10000 + K + 1), Where[I][K]);
		}
	}
}

/** Scanned things along walls and kerbs. The heavy ones stop or cost a car, the small ones are only there to be seen. */
void AAusterityStreet::LoadClutter()
{
	const TSharedPtr<FJsonObject> Data = AusterityData::Load(TEXT("world/clutter.json"));
	if (!Data) return;
	struct FLook { const TCHAR* Kind; float Far; };
	static const TMap<FString, FLook> Looks = {
		{TEXT("manhole"), {nullptr, 9000}}, {TEXT("tin"), {nullptr, 3500}}, {TEXT("bottles"), {nullptr, 4500}}, {TEXT("broom"), {nullptr, 7000}}, {TEXT("branches"), {nullptr, 16000}},
		{TEXT("stone"), {nullptr, 14000}}, {TEXT("jerrycan"), {TEXT("crate"), 9000}}, {TEXT("milk"), {TEXT("crate"), 11000}}, {TEXT("carton"), {TEXT("crate"), 12000}},
		{TEXT("crate"), {TEXT("crate"), 0}}, {TEXT("box"), {TEXT("crate"), 0}}, {TEXT("trolley"), {TEXT("crate"), 0}}, {TEXT("ladder"), {TEXT("crate"), 0}}, {TEXT("tyre"), {TEXT("barrel"), 0}},
		{TEXT("barrel"), {TEXT("barrel"), 0}}, {TEXT("drum"), {TEXT("barrel"), 0}}, {TEXT("utility"), {TEXT("cabinet"), 0}}, {TEXT("covered"), {TEXT("wreck"), 0}},
		{TEXT("stump"), {TEXT("monument"), 0}}, {TEXT("boulder"), {TEXT("monument"), 0}}};
	for (const auto& [Name, Value] : Data->GetObjectField(TEXT("items"))->Values)
	{
		const FString Key(*Name);
		static const FLook Leaves{nullptr, 5500};
		const bool bLeaves = Key.StartsWith(TEXT("litter"));
		const FLook* Look = bLeaves ? &Leaves : Looks.Find(Key);
		UStaticMesh* M = Look ? Mesh((bLeaves ? TEXT("/Game/World/Trees/") : TEXT("/Game/World/Clutter/")) + Key) : nullptr;
		if (!M) continue;
		const int32 B = Batch(M, FName(Look->Kind ? Look->Kind : TEXT("litter")), Look->Kind != nullptr);
		if (Look->Far > 0) Batches[B].Mesh->SetCullDistances(Look->Far * .8f, Look->Far);
		if (!Look->Kind) Batches[B].Mesh->SetCastShadow(!bLeaves && Key != TEXT("manhole"));
		int32 Count = 0;
		for (const TSharedPtr<FJsonValue>& Row : Value->AsArray())
		{
			const TArray<TSharedPtr<FJsonValue>>& R = Row->AsArray();
			const auto N = [&R](int32 K) { return R[K]->AsNumber(); };
			const FName Id = Look->Kind ? FName(*FString::Printf(TEXT("%s:%d"), *Key, Count++)) : NAME_None;
			Put(B, Id, FTransform(FRotator(N(5), AusterityAxes::YawFromRef(N(3)), 0), AusterityAxes::FromRef(FVector(N(0), N(1), N(2))), FVector(N(4))));
		}
	}
}

/** Burning wrecks and drums. */
void AAusterityStreet::LoadFires()
{
	const TSharedPtr<FJsonObject> Data = AusterityData::Load(TEXT("world/scene.json"));
	if (!Data) return;
	const auto Make = [this](const TCHAR* Path, float Far)
	{
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
		C->SetupAttachment(RootComponent);
		C->SetStaticMesh(Mesh(Path));
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->SetCullDistances(Far * .85f, Far);
		C->RegisterComponent();
		return C;
	};
	Flames = Make(TEXT("/Game/World/Weather/fire"), 30000);
	Smoke = Make(TEXT("/Game/World/Weather/smoke"), 45000);
	for (const TSharedPtr<FJsonValue>& Row : Data->GetArrayField(TEXT("fires")))
	{
		const TSharedPtr<FJsonObject> R = Row->AsObject();
		const double Size = R->GetNumberField(TEXT("size"));
		const FName Prop(R->GetStringField(TEXT("prop")));
		// The small ones burn in oil drums, the big ones in cars.
		const FTransform At(FRotator::ZeroRotator, AusterityAxes::FromRef(FVector(R->GetNumberField(TEXT("x")), Size < 1 ? .82 : .55, R->GetNumberField(TEXT("z")))), FVector(Size));
		Fires.Add(Prop, Flames->AddInstance(At, true));
		Smoke->AddInstance(At, true);
		FAusterityLamp L;
		L.At = At.GetLocation() + FVector(0, 0, 70 * Size);
		L.Colour = FLinearColor(1, .42f, .11f);
		L.Lumens = 2600 * Size;
		L.Radius = 1500;
		L.Shimmer = .55f;
		L.bMains = false;
		L.Prop = Prop;
		Lamps.Add(L);
	}
}

/** The big wheel, the carousel and the swings of the Luna Park. */
void AAusterityStreet::LoadRides()
{
	const TSharedPtr<FJsonObject> Data = AusterityData::Load(TEXT("world/rides.json"));
	if (!Data) return;
	for (const TSharedPtr<FJsonValue>& Row : Data->GetArrayField(TEXT("rides")))
	{
		const TSharedPtr<FJsonObject> R = Row->AsObject();
		UStaticMesh* M = Mesh(TEXT("/Game/World/Rides/") + R->GetStringField(TEXT("mesh")));
		if (!M) continue;
		FRide& Ride = Rides.AddDefaulted_GetRef();
		Ride.At = AusterityAxes::FromRef(FVector(R->GetNumberField(TEXT("x")), R->GetNumberField(TEXT("y")), R->GetNumberField(TEXT("z"))));
		Ride.Yaw = R->GetNumberField(TEXT("yaw"));
		Ride.Spin = R->GetNumberField(TEXT("spin"));
		Ride.bUpright = R->GetStringField(TEXT("axis")) == TEXT("z");
		R->TryGetNumberField(TEXT("ring"), Ride.Ring);
		R->TryGetNumberField(TEXT("radius"), Ride.Radius);
		const TArray<TSharedPtr<FJsonValue>>* Bob;
		if (R->TryGetArrayField(TEXT("bob"), Bob)) Ride.Bob = FVector2f((*Bob)[0]->AsNumber(), (*Bob)[1]->AsNumber());
		for (int32 I = 0; I < FMath::Max(1, Ride.Ring); I++)
		{
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
			C->SetupAttachment(RootComponent);
			C->SetStaticMesh(M);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCullDistance(90000);
			C->RegisterComponent();
			Ride.First = I ? Ride.First : Turning.Num();
			Turning.Add(C);
		}
	}
}

void AAusterityStreet::TurnRides()
{
	const APlayerCameraManager* Eye = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const float T = GetWorld()->GetTimeSeconds();
	for (const FRide& R : Rides)
	{
		// They stop with the mains, and nobody sees them from across the city.
		if (!Eye || FVector::DistSquared(Eye->GetCameraLocation(), R.At) > FMath::Square(90000.0)) continue;
		// Turns in the original run the other way round in Unreal's left-handed space.
		const FQuat Stand(FVector::UpVector, -R.Yaw);
		const float A = FMath::Fmod(RideClock * R.Spin, 2 * UE_PI);
		if (!R.Ring)
		{
			const FQuat Turn = R.bUpright ? Stand * FQuat(FVector::ForwardVector, A) : FQuat(FVector::UpVector, -A - R.Yaw);
			Turning[R.First]->SetWorldLocationAndRotation(R.At + FVector(0, 0, 100 * R.Bob.X * FMath::Cos(RideClock * R.Bob.Y)), Turn);
			continue;
		}
		for (int32 I = 0; I < R.Ring; I++)
		{
			const float B = A + 2 * UE_PI * I / R.Ring;
			const FVector Rim = AusterityAxes::FromRef(FVector(FMath::Cos(B), FMath::Sin(B), 0) * R.Radius);
			Turning[R.First + I]->SetWorldLocationAndRotation(R.At + Stand.RotateVector(Rim), Stand * FQuat(FVector::ForwardVector, .057f * FMath::Sin(1.7f * T + I * .69f)));
		}
	}
}

void AAusterityStreet::Quench(FName Prop)
{
	int32 Item;
	if (!Fires.RemoveAndCopyValue(Prop, Item)) return;
	for (UInstancedStaticMeshComponent* C : {Flames.Get(), Smoke.Get()}) C->UpdateInstanceTransform(Item, FTransform(FQuat::Identity, FVector(0, 0, -100000), FVector(.01)), true, true, true);
}

void AAusterityStreet::LoadLamps()
{
	const TSharedPtr<FJsonObject> Data = AusterityData::Load(TEXT("world/lamps.json"));
	if (Data)
	{
		UStaticMesh* Mast = Mesh(TEXT("/Game/World/Lamps/lamp_mast"));
		const int32 B = Mast ? Batch(Mast, TEXT("lamp"), true) : INDEX_NONE;
		for (const TSharedPtr<FJsonValue>& Row : Data->GetArrayField(TEXT("lamps")))
		{
			const TSharedPtr<FJsonObject> R = Row->AsObject();
			const double X = R->GetNumberField(TEXT("x")), Z = R->GetNumberField(TEXT("z")), Dx = R->GetNumberField(TEXT("dx")), Dz = R->GetNumberField(TEXT("dz"));
			const int32 Index = int32(R->GetNumberField(TEXT("i")));
			const FName Id(*FString::Printf(TEXT("lamp:%d"), Index));
			if (B != INDEX_NONE) Put(B, Id, FTransform(FRotator(0, AusterityAxes::YawFromRef(FMath::Atan2(-Dz, Dx)), 0), AusterityAxes::FromRef(FVector(X, 0, Z))));
			FAusterityLamp L;
			L.At = AusterityAxes::FromRef(FVector(X + Dx * 2.22, 6.26, Z + Dz * 2.22));
			// Tired sodium lamps: no two quite the same.
			const float Age = FMath::Frac(FMath::Sin(Index * 12.9898f) * 43758.5453f);
			L.Colour = FMath::Lerp(FLinearColor(1, .43f, .12f), FLinearColor(1, .62f, .3f), Age * Age);
			L.Lumens = FMath::Lerp(13000.f, 23000.f, Age);
			L.Shimmer = Age > .96f ? .5f : 0;
			L.Radius = 2300;
			L.Cone = 74;
			L.bNightOnly = true;
			L.Prop = Id;
			Lamps.Add(L);
		}
	}
	if (const TSharedPtr<FJsonObject> Indoor = AusterityData::Load(TEXT("world/lights.json")))
		for (const TSharedPtr<FJsonValue>& Row : Indoor->GetArrayField(TEXT("lights")))
		{
			const TSharedPtr<FJsonObject> R = Row->AsObject();
			FAusterityLamp L;
			L.At = AusterityAxes::FromRef(FVector(R->GetNumberField(TEXT("x")), R->GetNumberField(TEXT("y")), R->GetNumberField(TEXT("z"))));
			L.Colour = Hex(R->GetNumberField(TEXT("colour")));
			L.Lumens = R->GetNumberField(TEXT("lumens"));
			L.Radius = R->GetNumberField(TEXT("radius")) * 100;
			L.Shimmer = R->GetNumberField(TEXT("shimmer"));
			L.bMains = R->GetBoolField(TEXT("mains"));
			L.bNightOnly = R->GetBoolField(TEXT("night"));
			L.bBlackout = R->GetStringField(TEXT("group")) == TEXT("candles");
			Lamps.Add(L);
		}
}

void AAusterityStreet::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (const AAusterityWeather* Weather = AAusterityWeather::Get(this)) RideSpeed = FMath::FInterpTo(RideSpeed, Weather->MainsPower() > .5f ? 1.f : 0.f, DeltaSeconds, .4f);
	RideClock += DeltaSeconds * RideSpeed;
	TurnRides();
	VehicleClock -= DeltaSeconds;
	if (VehicleClock <= 0)
	{
		VehicleClock = .5f;
		Vehicles.Reset();
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
			if (It->Implements<UAusterityVehicle>()) Vehicles.Add(*It);
	}
	HitProps();
	ShareLights(DeltaSeconds);
}

void AAusterityStreet::HitProps()
{
	const float Step = FMath::Clamp(GetWorld()->GetDeltaSeconds(), .008f, .05f);
	for (const TWeakObjectPtr<AActor>& Weak : Vehicles)
	{
		AActor* Car = Weak.Get();
		UPrimitiveComponent* Body = Car ? Cast<UPrimitiveComponent>(Car->GetRootComponent()) : nullptr;
		if (!Body) continue;
		const FVector Velocity = Car->GetVelocity();
		const float Speed = Velocity.Size();
		if (Speed < 160) continue;
		// Look one and a half frames ahead, so that the solver never sees a prop that is about to give way.
		const FBox Local = Body->CalcLocalBounds().GetBox();
		const FVector Centre = Body->GetComponentTransform().TransformPosition(Local.GetCenter()) + Velocity * Step * 1.5f;
		TArray<FOverlapResult> Found;
		FCollisionQueryParams Query(SCENE_QUERY_STAT(AusterityProps), false, Car);
		GetWorld()->OverlapMultiByObjectType(Found, Centre, Body->GetComponentQuat(), FCollisionObjectQueryParams(ECC_WorldStatic),
			FCollisionShape::MakeBox(Local.GetExtent() + FVector(6, 2, -4)), Query);
		const float Mass = Body->IsSimulatingPhysics() ? Body->GetMass() : 1100;
		for (const FOverlapResult& Hit : Found)
		{
			const int32* Known = BatchOf.Find(Hit.GetComponent());
			const FBatch* B = Known ? &Batches[*Known] : nullptr;
			if (!B || !B->Ids.IsValidIndex(Hit.ItemIndex)) continue;
			const FName Id = B->Ids[Hit.ItemIndex];
			if (Id.IsNone() || Broken.Contains(Id)) continue;
			FTransform At;
			B->Mesh->GetInstanceTransform(Hit.ItemIndex, At, true);
			const FVector Way = Velocity.GetSafeNormal();
			const float Kj = .5f * Mass * FMath::Square(Speed / 100) / 1000;
			const FKind& K = KindOf(B->Kind);
			if (Kj < K.Energy) continue;
			// What is left of the car's energy sets its new speed.
			const float After = Speed * FMath::Sqrt(FMath::Max(0, 1 - K.Energy / Kj));
			const FVector Impulse = Way * (After - Speed) * Mass;
			const FVector Contact = At.GetLocation() + FVector(0, 0, 60);
			// The original counts damage in points of 100. The car wants a share of 1: a lamp post costs 0.13, not the whole nose and a wheel.
			Cast<IAusterityVehicle>(Car)->ApplyImpact(Contact, Impulse, FMath::Clamp(K.Energy * .5f, 0, 24) / 100.f);
			Break(Id, Velocity * FMath::Clamp(Mass / (Mass + K.Mass) * 1.05f, .3f, 1.f));
		}
	}
}

bool AAusterityStreet::Break(FName Id, FVector Velocity)
{
	const TArray<FPlace>* Found = Places.Find(Id);
	if (!Found || Broken.Contains(Id)) return false;
	Broken.Add(Id);
	Quench(Id);
	for (const FPlace& P : *Found)
	{
		FBatch& B = Batches[P.Batch];
		FTransform At;
		B.Mesh->GetInstanceTransform(P.Item, At, true);
		// Zero scale keeps every other instance's index and body where it was.
		FTransform Gone = At;
		Gone.SetLocation(At.GetLocation() - FVector(0, 0, 100000));
		B.Mesh->UpdateInstanceTransform(P.Item, Gone, true, true, true);
		AStaticMeshActor* A = GetWorld()->SpawnActorDeferred<AStaticMeshActor>(AStaticMeshActor::StaticClass(), At, this);
		UStaticMeshComponent* C = A->GetStaticMeshComponent();
		A->SetMobility(EComponentMobility::Movable);
		C->SetStaticMesh(B.Loose);
		C->SetCollisionProfileName(TEXT("PhysicsActor"));
		C->SetSimulatePhysics(true);
		A->FinishSpawning(At);
		const FKind& K = KindOf(B.Kind);
		if (const int32 Lens = C->GetMaterialIndex(TEXT("lens")); Lens != INDEX_NONE)
			C->SetMaterial(Lens, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/World/Materials/MI_groove.MI_groove")));
		C->SetMassOverrideInKg(NAME_None, K.Mass, true);
		C->SetLinearDamping(.15f);
		C->SetAngularDamping(.35f);
		const bool bTall = B.Loose->GetBounds().GetBox().GetSize().Z > 280;
		// A pole is struck near its foot, so it leans back over the bonnet. Small things just fly.
		const FVector Side = FVector::CrossProduct(FVector::UpVector, Velocity.GetSafeNormal());
		C->SetPhysicsLinearVelocity(Velocity * (bTall ? .45f : .95f) + FVector(0, 0, FMath::Min(Velocity.Size() * .16f, 260)));
		C->SetPhysicsAngularVelocityInRadians(Side * FMath::Clamp(Velocity.Size() / 100 * (bTall ? -.12f : .35f), -2.2f, 7.f));
		Loose.Add(A);
		UAusterityEvents::Send(this, TEXT("prop_broken"), Id, K.Energy, At.GetLocation(), A);
		if (&P == &(*Found)[0]) UAusterityEvents::Send(this, TEXT("break"), B.Kind, Velocity.Size() / 100, At.GetLocation(), A);
	}
	while (Loose.Num() > 70)
	{
		if (Loose[0]) Loose[0]->Destroy();
		Loose.RemoveAt(0);
	}
	return true;
}

void AAusterityStreet::RestoreBroken(const TArray<FName>& Ids)
{
	for (const FName Id : Ids)
	{
		if (Broken.Contains(Id)) continue;
		Broken.Add(Id);
		Quench(Id);
		if (const TArray<FPlace>* Found = Places.Find(Id))
			for (const FPlace& P : *Found)
			{
				FTransform At;
				Batches[P.Batch].Mesh->GetInstanceTransform(P.Item, At, true);
				At.SetLocation(At.GetLocation() - FVector(0, 0, 100000));
				Batches[P.Batch].Mesh->UpdateInstanceTransform(P.Item, At, true, true, true);
			}
	}
}

void AAusterityStreet::ShareLights(float DeltaSeconds)
{
	const APlayerCameraManager* Eye = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const AAusterityWeather* Weather = AAusterityWeather::Get(this);
	if (!Eye || !Weather) return;
	const float Night = Weather->Night(), Power = Weather->MainsPower();
	const FVector At = Eye->GetCameraLocation(), Look = Eye->GetCameraRotation().Vector();
	LightClock -= DeltaSeconds;
	if (LightClock <= 0)
	{
		LightClock = .2f;
		struct FNear { float Score; int32 Lamp; };
		TArray<FNear> Near[2];
		for (int32 I = 0; I < Lamps.Num(); I++)
		{
			const FAusterityLamp& L = Lamps[I];
			if (Broken.Contains(L.Prop) || (L.bNightOnly && Night < .05f)) continue;
			const FVector D = L.At - At;
			const float Far = D.Size();
			if (Far > LampReach) continue;
			// Lamps behind the camera matter less, but still light the walls in view.
			Near[L.Cone > 0 ? 0 : 1].Add({Far * (FVector::DotProduct(D, Look) < -1200 ? 2.2f : 1.f), I});
		}
		const auto Share = [&](TArray<FNear>& List, auto& Pool, TArray<int32>& Owner)
		{
			List.Sort([](const FNear& A, const FNear& B) { return A.Score < B.Score; });
			List.SetNum(FMath::Min(List.Num(), Pool.Num()));
			TSet<int32> Want;
			for (const FNear& N : List) Want.Add(N.Lamp);
			for (int32& O : Owner) if (O != INDEX_NONE && !Want.Remove(O)) O = INDEX_NONE;
			int32 Next = 0;
			for (const int32 L : Want)
			{
				while (Next < Owner.Num() && Owner[Next] != INDEX_NONE) Next++;
				if (Next >= Owner.Num()) break;
				Owner[Next] = L;
				Pool[Next]->SetWorldLocation(Lamps[L].At);
				Pool[Next]->SetLightColor(Lamps[L].Colour);
				Pool[Next]->SetAttenuationRadius(Lamps[L].Radius);
				if (USpotLightComponent* S = Cast<USpotLightComponent>(Pool[Next]))
				{
					S->SetOuterConeAngle(Lamps[L].Cone);
					S->SetInnerConeAngle(Lamps[L].Cone * .45f);
				}
			}
		};
		Share(Near[0], Spots, SpotLamp);
		Share(Near[1], Points, PointLamp);
		// Near is sorted by now. A lamp keeps its shadow a little longer than it would earn one, so that it does not flicker between two.
		const int32 Most = LampShadows.GetValueOnGameThread();
		for (int32 I = 0; I < Spots.Num(); I++)
		{
			const int32 Rank = SpotLamp[I] == INDEX_NONE ? MAX_int32 : Near[0].IndexOfByPredicate([&](const FNear& N) { return N.Lamp == SpotLamp[I]; });
			const bool bShadow = Rank < (Spots[I]->CastShadows ? Most + (Most > 0 ? 2 : 0) : Most);
			if (bShadow != bool(Spots[I]->CastShadows)) Spots[I]->SetCastShadows(bShadow);
		}
	}
	const float T = GetWorld()->GetTimeSeconds();
	const auto Drive = [&](auto& Pool, const TArray<int32>& Owner)
	{
		for (int32 I = 0; I < Pool.Num(); I++)
		{
			const bool bOn = Owner[I] != INDEX_NONE;
			float Level = 0;
			if (bOn)
			{
				const FAusterityLamp& L = Lamps[Owner[I]];
				Level = L.Lumens * (L.bBlackout ? 1 - Power : L.bMains ? Power : 1) * (L.bNightOnly ? Night : 1);
				if (L.Shimmer > 0) Level *= 1 - L.Shimmer * (.5f + .5f * FMath::PerlinNoise1D(T * 7 + L.At.X));
				Level *= 1 - FMath::SmoothStep(LampReach * .75f, LampReach, float(FVector::Dist(L.At, At)));
			}
			if (Pool[I]->IsVisible() != (Level > 1)) Pool[I]->SetVisibility(Level > 1);
			if (Level > 1) Pool[I]->SetIntensity(Level);
		}
	};
	Drive(Spots, SpotLamp);
	Drive(Points, PointLamp);
}
