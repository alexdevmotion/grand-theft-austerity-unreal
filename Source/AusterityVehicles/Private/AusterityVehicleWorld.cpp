#include "AusterityVehicleWorld.h"

#include "AusterityCar.h"
#include "AusterityCarMeshes.h"
#include "AusterityCarSim.h"
#include "AusterityCourse.h"
#include "AusterityData.h"
#include "AusterityLog.h"
#include "AusterityStandIn.h"
#include "AusterityState.h"
#include "Chaos/ChaosScene.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "PBDRigidsSolver.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Physics/Experimental/PhysScene_Chaos.h"
#include "UObject/UObjectIterator.h"

struct UAusterityVehicleWorld::FPending
{
	TArray<Chaos::TSimCallbackOutputHandle<FAusterityCarsOutput>> Next;
	Chaos::TSimCallbackOutputHandle<FAusterityCarsOutput> Last;
};

namespace
{
	struct FSurfaceWord { const TCHAR* Word; uint8 Surface; };
	// Physical materials are recognised by name, so the map needs no extra setup. The first match wins.
	const FSurfaceWord Words[] = {
		{TEXT("Pothole"), AUS_SURFACE_POTHOLE}, {TEXT("Cobble"), AUS_SURFACE_COBBLE}, {TEXT("Rail"), AUS_SURFACE_RAIL},
		{TEXT("Gravel"), AUS_SURFACE_GRAVEL}, {TEXT("Ballast"), AUS_SURFACE_GRAVEL}, {TEXT("Snow"), AUS_SURFACE_SNOW},
		{TEXT("Ice"), AUS_SURFACE_ICE}, {TEXT("Mud"), AUS_SURFACE_MUD}, {TEXT("Sand"), AUS_SURFACE_SAND},
		{TEXT("Grass"), AUS_SURFACE_GRASS}, {TEXT("Dirt"), AUS_SURFACE_DIRT}, {TEXT("Earth"), AUS_SURFACE_DIRT},
		{TEXT("Soil"), AUS_SURFACE_DIRT}, {TEXT("Concrete"), AUS_SURFACE_CONCRETE}, {TEXT("Pavement"), AUS_SURFACE_CONCRETE},
		{TEXT("Tile"), AUS_SURFACE_CONCRETE}, {TEXT("Metal"), AUS_SURFACE_RAIL}, {TEXT("Asphalt"), AUS_SURFACE_ASPHALT}};

	/** Sizes from the original's src/fleet.ts: width, length, height, mass, wheelbase, seat x y z, door z and width. */
	struct FSpec { const TCHAR* Name; double W, D, H, Mass, Base, SeatX, SeatY, SeatZ, DoorZ, Door; };
	const FSpec Specs[] = {
		{TEXT("Dacia 1300"), 1.76, 4.42, 1.71, 995, 2.52, 0.37, -0.02, -0.1, 0.29, 0.95},
		{TEXT("Dacia Break"), 1.71, 4.42, 1.56, 1060, 2.52, 0.37, -0.02, -0.13, 0.26, 0.95},
		{TEXT("Oltcit Club"), 1.61, 3.76, 1.43, 860, 2.37, 0.35, -0.035, -0.03, 0.47, 1.1},
		{TEXT("Dacia Nova"), 1.68, 4.09, 1.42, 980, 2.47, 0.37, -0.035, -0.1, 0.29, 0.95},
		{TEXT("Daewoo Cielo"), 1.71, 4.48, 1.56, 1085, 2.52, 0.37, -0.035, -0.12, 0.27, 0.95},
		{TEXT("Dacia Liberta"), 1.71, 4.13, 1.45, 970, 2.52, 0.37, -0.02, -0.06, 0.33, 0.95},
		{TEXT("Dacia Papuc"), 1.73, 4.73, 1.58, 1220, 2.8, 0.37, 0.045, -0.38, 0.01, 0.95},
		{TEXT("Daewoo Tico"), 1.49, 3.39, 1.43, 680, 2.33, 0.32, -0.035, -0.15, 0.2, 0.87},
		{TEXT("Dacia 1300"), 1.71, 4.34, 1.45, 955, 2.52, 0.37, -0.02, -0.1, 0.29, 0.95},
		{TEXT("DAC 26.280"), 2.5, 7.46, 3.29, 14600, 4.08, 0.66, 1.16, -2.57, -2.65, 1.14},
		{TEXT("ROMAN 8.135 F"), 2.45, 7.76, 3.17, 7650, 4.5, 0.625, 0.98, -2.81, -2.87, 1.09},
		{TEXT("Dacia 500 Lăstun"), 1.45, 3.04, 1.39, 550, 1.92, 0.309, -0.052, 0.02, 0.405, 1.02},
		{TEXT("Trabant 601"), 1.55, 3.6, 1.45, 675, 2.045, 0.335, -0.022, 0.03, 0.43, 1.055},
		{TEXT("Dacia Logan"), 1.77, 4.29, 1.54, 1075, 2.63, 0.379, 0.024, -0.128, 0.29, 0.981},
		{TEXT("GAZ-24 Volga"), 1.855, 4.86, 1.53, 1530, 2.82, 0.398, 0.018, -0.115, 0.31, 1.015},
		{TEXT("ARO 244"), 1.81, 4.27, 1.98, 1785, 2.35, 0.404, 0.276, -0.065, 0.325, 0.95},
		{TEXT("Dacia 1410 Sport"), 1.695, 4.16, 1.367, 930, 2.52, 0.366, -0.083, -0.085, 0.385, 1.172},
		{TEXT("Lada 2105 VFTS"), 1.765, 4.155, 1.427, 975, 2.424, 0.356, -0.04, -0.082, 0.318, 0.955},
		{TEXT("Renault 5 Turbo"), 1.808, 3.674, 1.379, 990, 2.43, 0.343, -0.064, -0.061, 0.37, 1.157},
		{TEXT("Mercedes-Benz 500 E"), 1.798, 4.75, 1.426, 1730, 2.8, 0.399, -0.042, -0.075, 0.301, 1.021},
		{TEXT("BMW M3 E30"), 1.743, 4.345, 1.356, 1230, 2.562, 0.379, -0.097, -0.083, 0.396, 1.209},
		{TEXT("Porsche 911 Turbo (930)"), 1.8, 4.291, 1.32, 1320, 2.274, 0.361, -0.124, -0.144, 0.315, 1.181},
		{TEXT("Dacia 1100"), 1.49, 3.99, 1.41, 755, 2.27, 0.327, -0.035, -0.012, 0.311, 0.887},
		{TEXT("Dacia D6 Estafette"), 1.78, 4.09, 1.945, 1235, 2.27, 0.409, 0.409, -0.865, -0.538, 1.012},
		{TEXT("ARO 10.4"), 1.6, 3.594, 1.725, 1120, 2.1, 0.357, 0.153, 0.071, 0.415, 0.992},
		{TEXT("Polski Fiat 126p"), 1.377, 3.054, 1.335, 615, 1.84, 0.304, -0.094, 0.042, 0.398, 0.937},
		{TEXT("Wartburg 353 Tourist"), 1.64, 4.38, 1.781, 1065, 2.45, 0.359, -0.009, -0.101, 0.263, 0.937},
		{TEXT("Moskvich 412"), 1.55, 4.09, 1.44, 1045, 2.4, 0.341, -0.012, -0.068, 0.281, 0.898},
		{TEXT("Škoda 120 L"), 1.61, 4.2, 1.4, 895, 2.4, 0.348, -0.048, -0.029, 0.307, 0.913},
		{TEXT("Dacia 1310 TX"), 1.71, 4.38, 1.89, 1015, 2.52, 0.37, -0.02, -0.1, 0.29, 0.95},
		{TEXT("Dacia 1310 A.C.R."), 1.73, 4.52, 1.45, 942, 2.52, 0.37, -0.037, -0.1, 0.29, 0.95},
		{TEXT("Ministry van"), 2.12, 5.04, 2.43, 2100, 3.184, 0.48, 0.645, -1.14, -0.75, 1.415}};
	static_assert(UE_ARRAY_COUNT(Specs) == UAusterityVehicleWorld::FleetCount);

	/** Height of the driver's hip point above the original's seat datum, metres. */
	constexpr double Hip = 0.5;

	TArray<FAusterityCarModel> LoadFleet()
	{
		TArray<uint8> Json;
		FFileHelper::LoadFileToArray(Json, *AusterityData::Path(TEXT("vehicles/fleet.json")), FILEREAD_Silent);
		TArray<FAusterityCarModel> Fleet;
		for (int32 Style = 0; Style < UAusterityVehicleWorld::FleetCount; ++Style)
		{
			const FSpec& Spec = Specs[Style];
			FAusterityCarModel& Model = Fleet.AddDefaulted_GetRef();
			Model.Style = Style;
			Model.Name = Spec.Name;
			Model.Size = FVector(Spec.D, Spec.W, Spec.H);
			Model.bHeavy = Spec.Mass > 3500;
			Model.Seat = FVector(-Spec.SeatZ, -Spec.SeatX, Spec.SeatY + Hip);
			Model.DoorX = -Spec.DoorZ;
			Model.DoorWidth = Spec.Door;
			// src/fleet.ts doorSpace.
			const double Hinge = Style == UAusterityVehicleWorld::MinistryVan ? -2.055
				: Model.bHeavy ? Spec.SeatZ - (Style == 9 ? 0.65 : 0.605)
				: Spec.SeatZ - (Style == 7 || Style == 11 || Style == 25 ? 0.676 : 0.756);
			Model.DoorHinge = -Hinge;
			Model.Stand = Spec.W / 2 + 0.51 + (Model.bHeavy ? 0.18 : 0);

			TSharedPtr<AusVehicleParams, ESPMode::ThreadSafe> Params = MakeShared<AusVehicleParams, ESPMode::ThreadSafe>();
			TSharedPtr<AusVehicleDerived, ESPMode::ThreadSafe> Derived = MakeShared<AusVehicleDerived, ESPMode::ThreadSafe>();
			FMemory::Memzero(*Params);
			FMemory::Memzero(*Derived);
			Params->size = sizeof(AusVehicleParams);
			Derived->size = sizeof(AusVehicleDerived);
			Params->version = Derived->version = AUS_ABI_VERSION;
			aus_vehicle_params_init(Params.Get());
			Model.bFromFleet = Json.Num() > 0 && aus_fleet_load(Json.GetData(), Json.Num(), Style, Params.Get()) == AUS_OK
				&& aus_vehicle_derive(Params.Get(), Derived.Get()) == AUS_OK;
			if (!Model.bFromFleet)
			{
				AusterityStandIn::Params(Style, *Params);
				AusterityStandIn::Derive(*Params, *Derived);
			}
			// The wheels must sit in the arches the player sees, so the mesh decides where they are.
			if (const FAusterityCarMeshes* Mesh = FAusterityCarMeshes::Find(Style); Mesh && Mesh->Wheels.Num() == int32(Params->wheel_count))
			{
				for (uint32 Axle = 0; Axle < Params->wheel_count / 2; ++Axle)
				{
					const FAusterityCarMeshes::FWheel& Left = Mesh->Wheels[Axle * 2];
					Params->axle_x[Axle] = Left.Centre.X / 100;
					Params->track[Axle] = FMath::Abs(Left.Centre.Y) / 50;
					Params->wheel_radius[Axle] = Left.Radius / 100;
				}
				Model.Seat = Mesh->Hip / 100;
				if (Model.bFromFleet) aus_vehicle_derive(Params.Get(), Derived.Get());
				else AusterityStandIn::Derive(*Params, *Derived);
			}
			Model.Params = Params;
			Model.Derived = Derived;
		}
		if (!Fleet[0].bFromFleet) UE_LOG(LogAusterity, Warning, TEXT("Cars use the built-in stand-in numbers: Data/vehicles/fleet.json did not load"));
		return Fleet;
	}
}

UAusterityVehicleWorld* UAusterityVehicleWorld::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UAusterityVehicleWorld>() : nullptr;
}

const FAusterityCarModel& UAusterityVehicleWorld::Model(int32 Style)
{
	static const TArray<FAusterityCarModel> Fleet = LoadFleet();
	return Fleet[Fleet.IsValidIndex(Style) ? Style : 0];
}

bool UAusterityVehicleWorld::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UAusterityVehicleWorld::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (!Road) Road = MakeShared<FAusterityRoad, ESPMode::ThreadSafe>();
	Pending = MakeShared<FPending>();
	// One step of look-behind is enough to interpolate between, and keeps the steering prompt.
	if (IConsoleVariable* Behind = IConsoleManager::Get().FindConsoleVariable(TEXT("p.AsyncInterpolationMultiplier")))
		Behind->Set(1.0f, ECVF_SetByGameSetting);
	if (FPhysScene* Scene = InWorld.GetPhysicsScene())
	{
		if (!Scene->GetSolver()->IsUsingAsyncResults())
			UE_LOG(LogAusterity, Error, TEXT("Cars need bTickPhysicsAsync in Config/DefaultEngine.ini"));
		Callback = Scene->GetSolver()->CreateAndRegisterSimCallbackObject_External<FAusterityCarsCallback>();
		PreTick = Scene->OnPhysScenePreTick.AddUObject(this, &UAusterityVehicleWorld::BeforePhysics);
		PostTick = Scene->OnPhysScenePostTick.AddUObject(this, &UAusterityVehicleWorld::AfterPhysics);
	}
	AAusterityCourse::StartFromCommandLine(InWorld);
}

void UAusterityVehicleWorld::Unhook()
{
	FPhysScene* Scene = GetWorld() ? GetWorld()->GetPhysicsScene() : nullptr;
	if (Callback && Scene)
	{
		Scene->OnPhysScenePreTick.Remove(PreTick);
		Scene->OnPhysScenePostTick.Remove(PostTick);
		Pending.Reset();
		Scene->GetSolver()->UnregisterAndFreeSimCallbackObject_External(Callback);
	}
	Callback = nullptr;
}

void UAusterityVehicleWorld::Deinitialize()
{
	Unhook();
	Super::Deinitialize();
}

AAusterityCar* UAusterityVehicleWorld::SpawnCar(int32 Style, const FTransform& Place)
{
	FVector Ground = Place.GetLocation();
	FHitResult Hit;
	FCollisionResponseParams Responses(ECR_Block);
	Responses.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
	Responses.CollisionResponse.SetResponse(ECC_Vehicle, ECR_Ignore);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Ground + FVector(0, 0, 150), Ground - FVector(0, 0, 400), ECC_GameTraceChannel1,
		FCollisionQueryParams(), Responses)) Ground = Hit.ImpactPoint;
	const FTransform Where(FRotator(0, Place.Rotator().Yaw, 0), Ground + FVector(0, 0, 2));
	AAusterityCar* Car = GetWorld()->SpawnActorDeferred<AAusterityCar>(AAusterityCar::StaticClass(), Where, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Car)
	{
		Car->Style = Style;
		Car->FinishSpawning(Where);
	}
	return Car;
}

void UAusterityVehicleWorld::Add(AAusterityCar* Car) { Fleet.AddUnique(Car); }
void UAusterityVehicleWorld::Remove(AAusterityCar* Car) { Fleet.Remove(Car); }

void UAusterityVehicleWorld::AddPuddle(const FVector& Centre, float RadiusCm, float DepthM)
{
	// The physics thread may be reading the old copy, so replace it.
	TSharedPtr<FAusterityRoad, ESPMode::ThreadSafe> Next = Road ? MakeShared<FAusterityRoad, ESPMode::ThreadSafe>(*Road)
		: MakeShared<FAusterityRoad, ESPMode::ThreadSafe>();
	const int32 Index = Next->Puddles.Add({Centre, RadiusCm, DepthM});
	const double Cell = FAusterityRoad::Cell;
	for (int32 X = FMath::FloorToInt32((Centre.X - RadiusCm) / Cell); X <= FMath::FloorToInt32((Centre.X + RadiusCm) / Cell); ++X)
		for (int32 Y = FMath::FloorToInt32((Centre.Y - RadiusCm) / Cell); Y <= FMath::FloorToInt32((Centre.Y + RadiusCm) / Cell); ++Y)
			Next->Cells.FindOrAdd(FIntPoint(X, Y)).Add(Index);
	Road = Next;
}

void UAusterityVehicleWorld::ClearPuddles()
{
	TSharedPtr<FAusterityRoad, ESPMode::ThreadSafe> Next = MakeShared<FAusterityRoad, ESPMode::ThreadSafe>();
	if (Road) Next->Surfaces = Road->Surfaces;
	Road = Next;
}

void UAusterityVehicleWorld::SurveyMaterials()
{
	TMap<const UPhysicalMaterial*, uint8> Surfaces;
	int32 Count = 0;
	for (TObjectIterator<UPhysicalMaterial> It; It; ++It)
	{
		++Count;
		const FString Name = It->GetName();
		for (const FSurfaceWord& Word : Words)
		{
			if (!Name.Contains(Word.Word)) continue;
			Surfaces.Add(*It, Word.Surface);
			break;
		}
	}
	if (Count == KnownMaterials && Road && Road->Surfaces.Num() == Surfaces.Num()) return;
	KnownMaterials = Count;
	TSharedPtr<FAusterityRoad, ESPMode::ThreadSafe> Next = Road ? MakeShared<FAusterityRoad, ESPMode::ThreadSafe>(*Road)
		: MakeShared<FAusterityRoad, ESPMode::ThreadSafe>();
	Next->Surfaces = MoveTemp(Surfaces);
	Road = Next;
}

void UAusterityVehicleWorld::BeforePhysics(FPhysScene_Chaos* Scene, float Dt)
{
	if (!Callback) return;
	const double Now = GetWorld()->GetRealTimeSeconds();
	if (Now >= NextSurvey)
	{
		NextSurvey = Now + 2;
		SurveyMaterials();
	}
	FAusterityCarsInput* In = Callback->GetProducerInputData_External();
	In->Reset();
	In->World = GetWorld();
	In->Road = Road;
	const UAusterityState* State = UAusterityState::Get(this);
	In->Film = FilmOverride >= 0 ? FilmOverride : State ? State->Rain * 0.0016f : 0;
	for (AAusterityCar* Car : Fleet)
	{
		if (!IsValid(Car)) continue;
		FAusterityCarControl Control;
		if (Car->PrepareControl(Control)) In->Cars.Add(MoveTemp(Control));
	}
}

void UAusterityVehicleWorld::AfterPhysics(FChaosScene* Scene)
{
	if (!Callback || !Pending) return;
	while (Chaos::TSimCallbackOutputHandle<FAusterityCarsOutput> Output = Callback->PopFutureOutputData_External())
	{
		if (OnCarStep.IsBound())
			for (const FAusterityCarFrame& Frame : Output->Cars)
				if (Frame.Car != INDEX_NONE) OnCarStep.Broadcast(Frame);
		Pending->Next.Emplace(MoveTemp(Output));
	}
	// The bodies on screen are interpolated to this moment. Show the wheels at the same one.
	const double Shown = Callback->GetSolver()->GetPhysicsResultsTime_External();
	int32 Past = 0;
	while (Past < Pending->Next.Num() && Pending->Next[Past]->InternalTime <= Shown) ++Past;
	if (Past > 0)
	{
		Pending->Last = MoveTemp(Pending->Next[Past - 1]);
		Pending->Next.RemoveAt(0, Past);
	}
	const FAusterityCarsOutput* From = Pending->Last.Get();
	const FAusterityCarsOutput* To = Pending->Next.Num() ? Pending->Next[0].Get() : nullptr;
	if (!From) return;
	const double Span = To ? To->InternalTime - From->InternalTime : 0;
	const float Alpha = Span > 1e-6 ? FMath::Clamp((Shown - From->InternalTime) / Span, 0.0, 1.0) : 0;
	for (AAusterityCar* Car : Fleet)
	{
		if (!IsValid(Car)) continue;
		const FAusterityCarFrame* A = From->Find(Car->SimId());
		if (A) Car->Receive(*A, To ? To->Find(Car->SimId()) : nullptr, Alpha);
	}
}
