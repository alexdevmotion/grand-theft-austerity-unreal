#include "AusterityCourse.h"

#include "AusterityCar.h"
#include "AusterityData.h"
#include "AusterityEvents.h"
#include "AusterityLog.h"
#include "AusterityState.h"
#include "AusterityVehicleWorld.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "TimerManager.h"
#include "ProceduralMeshComponent.h"
#include "austerity_sim.h"

namespace
{
	using FObject = TSharedPtr<FJsonObject>;
	double Number(const FObject& From, const TCHAR* Field, double Default = 0)
	{
		double Value = Default;
		From->TryGetNumberField(Field, Value);
		return Value;
	}
	FVector Metres(const FObject& From, const TCHAR* Field)
	{
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (!From->TryGetArrayField(Field, List) || List->Num() != 3) return FVector::ZeroVector;
		return FVector((*List)[0]->AsNumber(), (*List)[1]->AsNumber(), (*List)[2]->AsNumber());
	}
	template <typename F>
	void Each(const FObject& From, const TCHAR* Field, F&& Use)
	{
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (!From || !From->TryGetArrayField(Field, List)) return;
		for (const TSharedPtr<FJsonValue>& Value : *List)
			if (const FObject* Item = nullptr; Value->TryGetObject(Item)) Use(*Item);
	}
	FLinearColor Tint(const FString& Surface)
	{
		if (Surface == TEXT("Asphalt")) return FLinearColor(0.045f, 0.046f, 0.05f);
		if (Surface == TEXT("Cobble")) return FLinearColor(0.12f, 0.11f, 0.1f);
		if (Surface == TEXT("Pavement")) return FLinearColor(0.3f, 0.29f, 0.27f);
		if (Surface == TEXT("Gravel")) return FLinearColor(0.23f, 0.2f, 0.16f);
		if (Surface == TEXT("Rail")) return FLinearColor(0.35f, 0.33f, 0.31f);
		return FLinearColor(0.07f, 0.11f, 0.035f);
	}
	const TCHAR* TintedMaterial = TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial");
}

FString AAusterityCourse::FRun::Id() const
{
	return FString::Printf(TEXT("%02d_%s_%s"), Style, *Weather, *Section->GetStringField(TEXT("id")));
}

AAusterityCourse::AAusterityCourse()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AAusterityCourse::BeginPlay()
{
	Super::BeginPlay();
	Plan = AusterityData::Load(TEXT("vehicles/course.json"));
	if (Plan) Build();
	if (bLights) Light();
}

UPhysicalMaterial* AAusterityCourse::Ground(const FString& Name)
{
	TObjectPtr<UPhysicalMaterial>& Material = Grounds.FindOrAdd(Name);
	if (!Material) Material = NewObject<UPhysicalMaterial>(this, *(TEXT("PM_") + Name), RF_Transient);
	return Material;
}

void AAusterityCourse::Light()
{
	UDirectionalLightComponent* Sun = NewObject<UDirectionalLightComponent>(this, TEXT("Sun"));
	Sun->SetupAttachment(RootComponent);
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->SetRelativeRotation(FRotator(-24, 35, 0));
	Sun->SetIntensity(7);
	Sun->bAtmosphereSunLight = true;
	Sun->RegisterComponent();
	USkyAtmosphereComponent* Air = NewObject<USkyAtmosphereComponent>(this, TEXT("Air"));
	Air->SetupAttachment(RootComponent);
	Air->RegisterComponent();
	USkyLightComponent* Sky = NewObject<USkyLightComponent>(this, TEXT("Sky"));
	Sky->SetupAttachment(RootComponent);
	Sky->SetMobility(EComponentMobility::Movable);
	Sky->bRealTimeCapture = true;
	Sky->RegisterComponent();
	UExponentialHeightFogComponent* Haze = NewObject<UExponentialHeightFogComponent>(this, TEXT("Haze"));
	Haze->SetupAttachment(RootComponent);
	Haze->SetFogDensity(0.006f);
	Haze->RegisterComponent();
}

void AAusterityCourse::AddBlock(const FObject& Item)
{
	const FString Surface = Item->GetStringField(TEXT("surface"));
	UStaticMeshComponent* Block = NewObject<UStaticMeshComponent>(this);
	Block->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Block->SetupAttachment(RootComponent);
	Block->SetMobility(EComponentMobility::Movable);
	Block->SetRelativeLocationAndRotation(Metres(Item, TEXT("centre")) * 100, FRotator(0, Number(Item, TEXT("yaw")), 0));
	Block->SetRelativeScale3D(Metres(Item, TEXT("size")));
	Block->SetCollisionProfileName(TEXT("BlockAll"));
	Block->SetPhysMaterialOverride(Ground(Surface));
	Block->RegisterComponent();
	if (UMaterialInstanceDynamic* Paint = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TintedMaterial), this))
	{
		Paint->SetVectorParameterValue(TEXT("Color"), Tint(Surface));
		Block->SetMaterial(0, Paint);
	}
}

FAusterityLine3 AAusterityCourse::Trace(const FVector& Start, double Yaw, const TArray<TSharedPtr<FJsonValue>>& Path)
{
	FAusterityLine3 Out;
	constexpr double Step = 0.5;
	FVector At = Start;
	double Heading = FMath::DegreesToRadians(Yaw), Grade = 0;
	Out.Points.Add(At * 100);
	for (const TSharedPtr<FJsonValue>& Value : Path)
	{
		const FObject Leg = Value->AsObject();
		const double Turn = FMath::DegreesToRadians(Number(Leg, TEXT("turn")));
		const double Length = Turn != 0 ? FMath::Abs(Turn) * Number(Leg, TEXT("radius"), 20) : Number(Leg, TEXT("straight"));
		const double Goal = Number(Leg, TEXT("grade"), Grade), From = Grade;
		const bool bEase = Leg->HasField(TEXT("ease"));
		const int32 Count = FMath::Max(1, FMath::RoundToInt32(Length / Step));
		for (int32 I = 0; I < Count; ++I)
		{
			const double Run = Length / Count;
			Grade = bEase ? FMath::Lerp(From, Goal, FMath::SmoothStep(0.0, 1.0, (I + 0.5) / Count)) : Goal;
			Heading += Turn / Count / 2;
			At += FVector(FMath::Cos(Heading) * Run, FMath::Sin(Heading) * Run, Grade * Run);
			Heading += Turn / Count / 2;
			Out.Points.Add(At * 100);
		}
		Grade = Goal;
	}
	Out.Finish();
	return Out;
}

void AAusterityCourse::AddRoad(const FObject& Item)
{
	const FString Name = Item->GetStringField(TEXT("name")), Surface = Item->GetStringField(TEXT("surface"));
	const FAusterityLine3 Road = Trace(Metres(Item, TEXT("start")), Number(Item, TEXT("yaw")), Item->GetArrayField(TEXT("path")));
	const double Half = Number(Item, TEXT("width"), 7) * 50;
	TArray<FVector> Points, Normals;
	TArray<FVector2D> Uv;
	TArray<int32> Faces;
	for (int32 I = 0; I < Road.Points.Num(); ++I)
	{
		const FVector Way = (Road.Points[FMath::Min(I + 1, Road.Points.Num() - 1)] - Road.Points[FMath::Max(0, I - 1)]).GetSafeNormal();
		const FVector Side = FVector(-Way.Y, Way.X, 0).GetSafeNormal();
		const FVector Up = FVector::CrossProduct(Way, Side);
		for (int32 Edge = 0; Edge < 2; ++Edge)
		{
			Points.Add(Road.Points[I] + Side * (Edge ? Half : -Half));
			Normals.Add(Up);
			Uv.Add(FVector2D(Edge, Road.Along[I] / 4));
		}
		if (I == 0) continue;
		const int32 B = I * 2;
		Faces.Append({B - 2, B, B - 1, B - 1, B, B + 1});
	}
	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(this, *(TEXT("Road_") + Name));
	Mesh->SetupAttachment(RootComponent);
	Mesh->bUseAsyncCooking = false;
	Mesh->SetCollisionProfileName(TEXT("BlockAll"));
	Mesh->SetPhysMaterialOverride(Ground(Surface));
	Mesh->RegisterComponent();
	Mesh->CreateMeshSection(0, Points, Faces, Normals, Uv, TArray<FColor>(), TArray<FProcMeshTangent>(), true);
	if (UMaterialInstanceDynamic* Paint = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TintedMaterial), this))
	{
		Paint->SetVectorParameterValue(TEXT("Color"), Tint(Surface));
		Mesh->SetMaterial(0, Paint);
	}
	Roads.Add(Name, Road);
}

/** A raised lip with a hollow in it: the road around a pothole is never quite flat either. */
void AAusterityCourse::AddHole(const FObject& Item)
{
	const FVector Centre = Metres(Item, TEXT("centre")) * 100;
	const double Radius = Number(Item, TEXT("radius"), 0.4) * 100, Depth = Number(Item, TEXT("depth"), 0.07) * 100;
	constexpr int32 Rings = 7, Spokes = 20;
	TArray<FVector> Points, Normals;
	TArray<int32> Faces;
	// The slab underneath is solid, so the hole is a bowl in a low patch.
	const double Patch = Radius * 3.2;
	for (int32 Ring = 0; Ring <= Rings; ++Ring)
	{
		const double Out = double(Ring) / Rings * Patch;
		const double Bowl = Out < Radius ? FMath::Sqrt(FMath::Clamp(Out / Radius, 0.0, 1.0)) : FMath::Clamp((Patch - Out) / (Patch - Radius), 0.0, 1.0);
		for (int32 Spoke = 0; Spoke < Spokes; ++Spoke)
		{
			const double Angle = Spoke * 2 * PI / Spokes;
			Points.Add(Centre + FVector(FMath::Cos(Angle) * Out, FMath::Sin(Angle) * Out, Bowl * Depth));
			Normals.Add(FVector::UpVector);
			if (Ring == 0) continue;
			const int32 A = (Ring - 1) * Spokes + Spoke, B = (Ring - 1) * Spokes + (Spoke + 1) % Spokes;
			Faces.Append({A, A + Spokes, B, B, A + Spokes, B + Spokes});
		}
	}
	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(this);
	Mesh->SetupAttachment(RootComponent);
	Mesh->bUseAsyncCooking = false;
	Mesh->SetCollisionProfileName(TEXT("BlockAll"));
	Mesh->SetPhysMaterialOverride(Ground(TEXT("Pothole")));
	Mesh->RegisterComponent();
	Mesh->CreateMeshSection(0, Points, Faces, Normals, TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), true);
}

void AAusterityCourse::Build()
{
	Each(Plan, TEXT("blocks"), [this](const FObject& Item) { AddBlock(Item); });
	Each(Plan, TEXT("roads"), [this](const FObject& Item) { AddRoad(Item); });
	Each(Plan, TEXT("holes"), [this](const FObject& Item) { AddHole(Item); });
	if (UAusterityVehicleWorld* World = UAusterityVehicleWorld::Get(this))
		Each(Plan, TEXT("puddles"), [this, World](const FObject& Item)
		{
			World->AddPuddle(GetActorTransform().TransformPosition(Metres(Item, TEXT("centre")) * 100), Number(Item, TEXT("radius")) * 100, Number(Item, TEXT("depth")));
		});
	Each(Plan, TEXT("sections"), [this](const FObject& Item)
	{
		if (Item->GetStringField(TEXT("drive")) != TEXT("slalom")) return;
		const FVector Start = Metres(Item, TEXT("start"));
		for (int32 Cone = 0; Cone < int32(Number(Item, TEXT("cones"))); ++Cone)
		{
			UStaticMeshComponent* Mark3 = NewObject<UStaticMeshComponent>(this);
			Mark3->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone")));
			Mark3->SetupAttachment(RootComponent);
			Mark3->SetRelativeLocation((Start + FVector(Number(Item, TEXT("first")) + Cone * Number(Item, TEXT("gap")), 0, 0.35)) * 100);
			Mark3->SetRelativeScale3D(FVector(0.32, 0.32, 0.7));
			Mark3->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mark3->RegisterComponent();
			if (UMaterialInstanceDynamic* Paint = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TintedMaterial), this))
			{
				Paint->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.85f, 0.16f, 0.02f));
				Mark3->SetMaterial(0, Paint);
			}
			Cones.Add(Mark3);
		}
	});
}

FTransform AAusterityCourse::StartOf(const FString& Section) const
{
	FTransform Out = GetActorTransform();
	Each(Plan, TEXT("sections"), [&](const FObject& Item)
	{
		if (Item->GetStringField(TEXT("id")) == Section)
			Out = FTransform(FRotator(0, Number(Item, TEXT("yaw")), 0), Metres(Item, TEXT("start")) * 100) * GetActorTransform();
	});
	return Out;
}

void AAusterityCourse::StartFromCommandLine(UWorld& World)
{
	const TCHAR* Line = FCommandLine::Get();
	FString Folder;
	if (!FParse::Value(Line, TEXT("Course="), Folder)) return;
	auto List = [Line](const TCHAR* Name, const TCHAR* Default)
	{
		FString Text = Default;
		FParse::Value(Line, Name, Text, false);
		TArray<FString> Out;
		Text.ParseIntoArray(Out, TEXT(","));
		return Out;
	};
	TArray<int32> Styles;
	for (const FString& Style : List(TEXT("CourseCars="), TEXT("0"))) Styles.Add(FCString::Atoi(*Style));
	const TArray<FString> Weather = List(TEXT("CourseWeather="), TEXT("dry")), Only = List(TEXT("CourseOnly="), TEXT(""));
	AAusterityCourse* Course = World.SpawnActor<AAusterityCourse>();
	KeepPeopleOut();
	FParse::Value(Line, TEXT("CourseShots="), Course->ShotEvery);
	// Subsystems wake before actors. Wait for the yard to be built.
	World.GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(Course, [=]
	{
		Course->Run(Styles, Weather, Only, FPaths::ConvertRelativePathToFull(Folder), FParse::Param(FCommandLine::Get(), TEXT("CourseReplay")),
			FParse::Param(FCommandLine::Get(), TEXT("CourseKeys")));
	}));
}

// ---- The automated driver ----

void AAusterityCourse::Run(const TArray<int32>& Styles, const TArray<FString>& Weather, const TArray<FString>& Only, const FString& Folder, bool bReplay, bool bKeys)
{
	FJob Next;
	Next.Folder = Folder;
	Next.bReplay = bReplay;
	Next.bKeys = bKeys;
	for (const int32 Style : Styles)
		for (const FString& Sky : Weather)
			Each(Plan, TEXT("sections"), [&](const FObject& Item)
			{
				if (Only.Num() && !Only.Contains(Item->GetStringField(TEXT("id")))) return;
				Next.Runs.Add({Style, Sky, Item});
			});
	IFileManager::Get().MakeDirectory(*Folder, true);
	Summary = TEXT("run,style,weather,section,seconds,metric,value\n");
	Job = MoveTemp(Next);
	Listen = UAusterityVehicleWorld::Get(this)->OnCarStep.AddUObject(this, &AAusterityCourse::OnStep);
	if (Job->Runs.Num()) Begin(Job->Runs[0]);
	else
	{
		UE_LOG(LogAusterity, Error, TEXT("The course has nothing to drive"));
		Job.Reset();
	}
}

void AAusterityCourse::KeepPeopleOut()
{
	if (IConsoleVariable* Crowd = IConsoleManager::Get().FindConsoleVariable(TEXT("austerity.Crowd"))) Crowd->Set(0, ECVF_SetByCode);
}

void AAusterityCourse::Begin(const FRun& Run)
{
	const FObject& Section = Run.Section;
	UAusterityVehicleWorld* World = UAusterityVehicleWorld::Get(this);
	const bool bWet = Run.Weather == TEXT("wet");
	World->FilmOverride = FMath::Max(Number(Section, TEXT("film")), bWet ? 0.0011 : 0.0);
	if (UAusterityState* State = UAusterityState::Get(this))
	{
		// Noon under this yard's own sun. In the wet the wipers run.
		State->Clock = 12;
		State->Rain = bWet ? 0.4f : 0;
	}
	if (Car) Car->Destroy();
	const FTransform Start = StartOf(Section->GetStringField(TEXT("id")));
	Car = World->SpawnCar(Run.Style, Start);
	Car->SetDriver(EAusterityDriver::Player, this);
	Car->Assists.bManualGearbox = Section->GetStringField(TEXT("drive")) == TEXT("hill") || Section->GetStringField(TEXT("drive")) == TEXT("climb");
	FString View;
	FParse::Value(FCommandLine::Get(), TEXT("CourseView="), View);
	Car->SetView(View == TEXT("cockpit") ? EAusterityView::Cockpit : View == TEXT("bonnet") ? EAusterityView::Bonnet : EAusterityView::Chase);
	NextShot = Shots = 0;

	Hand = FAusterityDriverModel();
	Hand.bKeys = Job->bKeys;
	Hand.Pace = Number(Section, TEXT("pace"), 40) / 3.6;
	Hand.bStopAtEnd = Section->HasField(TEXT("stop"));
	Hand.Cornering = bWet ? 3.6 : 5.4;
	Hand.Braking = bWet ? 3.2 : 4.6;
	Line = FAusterityLine3();
	Tape.Reset();
	const FString Kind = Section->GetStringField(TEXT("drive"));
	const FVector At = Metres(Section, TEXT("start"));
	const double Yaw = Number(Section, TEXT("yaw"));
	if (Kind == TEXT("path")) Line = Trace(At, Yaw, Section->GetArrayField(TEXT("path")));
	else if (Kind == TEXT("road")) Line = Roads.FindRef(Section->GetStringField(TEXT("road")));
	else if (Kind == TEXT("slalom"))
	{
		const double First = Number(Section, TEXT("first")), Gap = Number(Section, TEXT("gap")), Swing = Number(Section, TEXT("swing"));
		const double Last = First + Gap * (Number(Section, TEXT("cones")) - 1);
		for (double X = 0; X < Last + 60; X += 0.5)
		{
			const double In = FMath::SmoothStep(First - Gap * 1.5, First - Gap * 0.5, X) * (1 - FMath::SmoothStep(Last + Gap * 0.5, Last + Gap * 1.5, X));
			// Past each cone on alternate sides, furthest out beside it.
			Line.Points.Add((At + FVector(X, In * Swing * FMath::Cos(PI * (X - First) / Gap), 0)) * 100);
		}
		Line.Finish();
	}
	else if (Kind == TEXT("liftoff"))
	{
		TArray<TSharedPtr<FJsonValue>> Path;
		TSharedPtr<FJsonObject> Straight = MakeShared<FJsonObject>(), Turn = MakeShared<FJsonObject>();
		Straight->SetNumberField(TEXT("straight"), 160);
		Turn->SetNumberField(TEXT("turn"), 330);
		Turn->SetNumberField(TEXT("radius"), Number(Section, TEXT("radius"), 55));
		Path.Add(MakeShared<FJsonValueObject>(Straight));
		Path.Add(MakeShared<FJsonValueObject>(Turn));
		Line = Trace(At, Yaw, Path);
		Hand.Cornering = bWet ? 5.0 : 7.0;
	}
	else if (Kind != TEXT("tape")) 
	{
		for (double X = 0; X < 1200; X += 2) Line.Points.Add((At + FVector(X, 0, 0)) * 100);
		Line.Finish();
	}
	if (const TArray<TSharedPtr<FJsonValue>>* Keys = nullptr; Section->TryGetArrayField(TEXT("tape"), Keys))
		for (const TSharedPtr<FJsonValue>& Value : *Keys)
		{
			const TArray<TSharedPtr<FJsonValue>>& Key = Value->AsArray();
			FTapeKey Next{Key[0]->AsNumber(), FAusterityDriveInput()};
			Next.Input.Steer = Key[1]->AsNumber();
			Next.Input.Throttle = Key[2]->AsNumber();
			Next.Input.Brake = Key[3]->AsNumber();
			Next.Input.bHandbrake = Key.Num() > 4 && Key[4]->AsNumber() > 0;
			Tape.Add(Next);
		}
	if (Job->bReplay)
	{
		TArray<FString> Lines;
		const FString File = FPaths::GetPath(Job->Folder) / TEXT("tapes") / Run.Id() + TEXT(".csv");
		if (FFileHelper::LoadFileToStringArray(Lines, *File))
		{
			Tape.Reset();
			for (int32 I = 1; I < Lines.Num(); ++I)
			{
				TArray<FString> Cells;
				if (Lines[I].ParseIntoArray(Cells, TEXT(",")) < 7) continue;
				FTapeKey Next{FCString::Atod(*Cells[0]), FAusterityDriveInput()};
				Next.Input.Steer = FCString::Atof(*Cells[1]);
				Next.Input.Throttle = FCString::Atof(*Cells[2]);
				Next.Input.Brake = FCString::Atof(*Cells[3]);
				Next.Input.bHandbrake = FCString::Atoi(*Cells[4]) != 0;
				Next.Input.Shift = FCString::Atoi(*Cells[5]);
				Next.Input.bDigital = FCString::Atoi(*Cells[6]) != 0;
				Tape.Add(Next);
			}
		}
		else UE_LOG(LogAusterity, Warning, TEXT("No tape at %s"), *File);
	}
	TapeAt = 0;
	Log.Reset();
	Clock = 0;
	Settle = 1.5;
	Mark = -1;
	Phase = 0;
	bDriving = false;
}

void AAusterityCourse::OnStep(const FAusterityCarFrame& Frame)
{
	if (Car && Frame.Car == Car->SimId() && bDriving) Log.Add(Frame);
}

FAusterityDriveInput AAusterityCourse::Drive(const FRun& Run, float Dt)
{
	const FString Kind = Run.Section->GetStringField(TEXT("drive"));
	const FAusterityCarFrame& Frame = Car->Frame();
	const double Kmh = Frame.Velocity.X * 3.6;
	const double Pace = Number(Run.Section, TEXT("pace"), 40);
	FAusterityDriveInput Out;
	const bool bTape = Kind == TEXT("tape") || (Job->bReplay && Tape.Num());
	if (bTape)
	{
		// The first key counts too: a hill start pushes the lever on the first frame.
		if (Clock <= 0) Out.Shift = Tape[0].Input.Shift;
		// Several shifts between two frames must all reach the gearbox.
		while (TapeAt + 1 < Tape.Num() && Tape[TapeAt + 1].Time <= Clock)
		{
			++TapeAt;
			if (Tape[TapeAt].Input.Shift) Out.Shift = Tape[TapeAt].Input.Shift;
		}
		const int32 Shift = Out.Shift;
		Out = Tape[TapeAt].Input;
		Out.Shift = Shift;
		if (Mark < 0 && Out.Brake > 0.9f) { Mark = Clock; MarkPlace = Car->GetActorLocation(); }
		return Out;
	}
	if (Kind == TEXT("stop"))
	{
		const double At = Number(Run.Section, TEXT("at"));
		const double Gone = (Car->GetActorLocation() - StartOf(Run.Section->GetStringField(TEXT("id"))).GetLocation()).Size2D() / 100;
		// Aim past the speed, or the driver would close in on it for ever without reaching the mark.
		Hand.Pace = (Pace + (Phase == 0 && At <= 0 ? 8 : 1.5)) / 3.6;
		if (Phase == 0 && ((At <= 0 && Kmh >= Pace) || (At > 0 && Gone >= At))) Phase = 1, Mark = Clock, MarkPlace = Car->GetActorLocation();
		Out = Hand.Follow(*Car, Line, Dt);
		if (Phase == 1) Out.Throttle = 0, Out.Brake = 1;
	}
	else if (Kind == TEXT("liftoff"))
	{
		Hand.Pace = Pace / 3.6;
		if (Phase == 0 && Hand.Progress > 160 + 70) Phase = 1, Mark = Clock, MarkPlace = Car->GetActorLocation();
		if (Phase == 0)
		{
			Out = Hand.Follow(*Car, Line, Dt);
			Tape.Reset();
			Tape.Add({Clock, Out});
		}
		else
		{
			// Hands still, foot off.
			Out = Tape.Last().Input;
			Out.Throttle = Out.Brake = 0;
		}
	}
	else if (Kind == TEXT("lock"))
	{
		Out.Steer = 1;
		Out.Throttle = FMath::Clamp(0.25 + (Pace - Kmh) * 0.08, 0.0, 0.7);
		if (Mark < 0 && Clock > 6) Mark = Clock, MarkPlace = Car->GetActorLocation();
	}
	else if (Kind == TEXT("handbrake"))
	{
		if (Phase == 0 && Kmh >= Pace) Phase = 1, Mark = Clock, MarkPlace = Car->GetActorLocation();
		const double Since = Mark >= 0 ? Clock - Mark : 0;
		if (Phase == 0) Out = Hand.Follow(*Car, Line, Dt), Out.Throttle = 1;
		else
		{
			Out.Steer = Since < 1.5 ? 1 : -0.3;
			Out.bHandbrake = Since > 0.18 && Since < 1.35;
			Out.Throttle = Since > 2 ? 0.7 : 0;
			Out.bDigital = Job->bKeys;
		}
	}
	else if (Kind == TEXT("hill"))
	{
		const int32 Gear = int32(Number(Run.Section, TEXT("gear"), 1));
		// One gear at a time. The lever ignores a second push while it is still moving.
		if (Frame.Gear < Gear && Clock >= Settle) Out.Shift = 1, Settle = Clock + 0.7;
		if (Clock < 3) Out.Brake = 1;
		else
		{
			if (Mark < 0) Mark = Clock, MarkPlace = Car->GetActorLocation();
			Out.bHandbrake = Clock < 3.35;
			Out.Throttle = 1;
		}
	}
	else if (Kind == TEXT("climb"))
	{
		Out = Hand.Follow(*Car, Line, Dt);
		Out.Throttle = 1;
		Out.Brake = 0;
		if (Frame.Gear < 4 && Frame.Rpm > 4300 && Clock - Settle > 0.6) Out.Shift = 1, Settle = Clock;
		if (Frame.Gear == 0 && Clock - Settle > 0.4) Out.Shift = 1, Settle = Clock;
	}
	else Out = Hand.Follow(*Car, Line, Dt);
	return Out;
}

void AAusterityCourse::Tick(float Dt)
{
	Super::Tick(Dt);
	if (!Job || !Car) return;
	const FRun& Run = Job->Runs[Job->Next];
	if (!bDriving)
	{
		FAusterityDriveInput Wait;
		Wait.bHandbrake = true;
		Car->SetDriveInput(Wait);
		Settle -= Dt;
		if (Settle > 0) return;
		Settle = 0;
		bDriving = true;
		Clock = 0;
		Recorded.Reset();
	}
	if (APlayerController* Player = GetWorld()->GetFirstPlayerController(); Player && Player->GetViewTarget() != Car) Player->SetViewTarget(Car);
	const FAusterityDriveInput Input = Drive(Run, Dt);
	Car->SetDriveInput(Input);
	if (ShotEvery > 0 && Clock >= NextShot)
	{
		static const TCHAR* const Names[] = {TEXT("chase"), TEXT("cockpit"), TEXT("bonnet")};
		FScreenshotRequest::RequestScreenshot(Job->Folder / FString::Printf(TEXT("%s_%02d_%s.png"), *Run.Id(), Shots++, Names[uint8(Car->View()) % 3]), false, false);
		NextShot += ShotEvery;
		bTurnView = FString(FCommandLine::Get()).Contains(TEXT("-CourseView=all"));
	}
	// The picture is taken at the end of the frame, so the next camera waits for the one after.
	else if (bTurnView)
	{
		bTurnView = false;
		Car->SetView(EAusterityView((uint8(Car->View()) + 1) % 3));
	}
	Recorded.Add({Clock, Input});
	Clock += Dt;

	const FAusterityCarFrame& Frame = Car->Frame();
	const double Kmh = Frame.Velocity.X * 3.6;
	bool bDone = Clock > Number(Run.Section, TEXT("time"), 30);
	FString Until;
	if (Run.Section->TryGetStringField(TEXT("until"), Until) && Until.StartsWith(TEXT("kmh>"))) bDone |= Kmh > FCString::Atod(*Until.Mid(4));
	// "to" ends a section at that many metres along its line, such as the top of the hill.
	if (const double To = Number(Run.Section, TEXT("to"), 0); To > 0) bDone |= Hand.Progress > To;
	const FString Kind = Run.Section->GetStringField(TEXT("drive"));
	if (Kind == TEXT("stop")) bDone |= Mark >= 0 && Clock - Mark > 0.6 && Frame.Velocity.Size() < 0.08f;
	else if (Kind == TEXT("liftoff")) bDone |= Mark >= 0 && Clock - Mark > 4;
	else if (Kind == TEXT("handbrake")) bDone |= Mark >= 0 && Clock - Mark > 4.5;
	else if (Kind == TEXT("path") || Kind == TEXT("road") || Kind == TEXT("slalom"))
		bDone |= Hand.bStopAtEnd ? Hand.Progress > Line.Length() - 2 && Frame.Velocity.Size() < 0.1f : Hand.Progress > Line.Length() - 4;
	if (bDone) Finish();
}

void AAusterityCourse::Finish()
{
	const FRun Run = Job->Runs[Job->Next];
	const FString Id = Run.Id();
	const FTransform Frame0 = GetActorTransform();
	FString Csv = TEXT("t,x,y,z,yaw,pitch,roll,kmh,vy,yaw_rate,ax,ay,az,rpm,gear,clutch,throttle,brake,steer,load,slip");
	const int32 Wheels = Log.Num() ? Log[0].WheelCount : 4;
	for (int32 W = 0; W < Wheels; ++W)
		Csv += FString::Printf(TEXT(",travel%d,load%d,ratio%d,angle%d,grip%d,surface%d,ground%d"), W, W, W, W, W, W, W);
	Csv += TEXT("\n");
	double Peak = 0, PeakSide = 0, PeakYaw = 0, PeakUp = 0, PeakLoose = 0;
	const double Zero = Log.Num() ? Log[0].Time : 0;
	int32 AtMark = INDEX_NONE;
	for (int32 I = 0; I < Log.Num(); ++I)
	{
		const FAusterityCarFrame& F = Log[I];
		const FVector P = Frame0.InverseTransformPosition(F.Position) / 100;
		const FRotator R = F.Rotation.Rotator();
		Csv += FString::Printf(TEXT("%.4f,%.3f,%.3f,%.3f,%.2f,%.3f,%.3f,%.3f,%.3f,%.4f,%.3f,%.3f,%.3f,%.0f,%d,%.2f,%.3f,%.3f,%.4f,%.3f,%.3f"),
			F.Time - Zero, P.X, P.Y, P.Z, R.Yaw, R.Pitch, R.Roll, F.Velocity.X * 3.6, F.Velocity.Y, F.Spin.Z, F.Felt.X, F.Felt.Y, F.Felt.Z,
			F.Rpm, F.Gear, F.Clutch, F.Throttle, F.Brake, F.Steer, F.EngineLoad, F.Slip);
		for (int32 W = 0; W < Wheels; ++W)
		{
			const FAusterityWheelFrame& T = F.Wheels[W];
			Csv += FString::Printf(TEXT(",%.4f,%.0f,%.4f,%.4f,%.3f,%d,%d"), T.Compression, T.Load, T.SlipRatio, T.SlipAngle, T.Saturation, T.Surface, T.bGrounded ? 1 : 0);
		}
		Csv += TEXT("\n");
		Peak = FMath::Max(Peak, F.Velocity.X * 3.6);
		PeakSide = FMath::Max(PeakSide, FMath::Abs(double(F.Felt.Y)));
		PeakYaw = FMath::Max(PeakYaw, FMath::Abs(double(F.Spin.Z)));
		PeakUp = FMath::Max(PeakUp, double(F.Felt.Z));
		PeakLoose = FMath::Max(PeakLoose, FMath::Abs(FMath::Atan2(double(F.Velocity.Y), FMath::Max(3.0, double(F.Velocity.X)))));
		if (Mark >= 0 && AtMark == INDEX_NONE && F.Time - Zero >= Mark) AtMark = I;
	}
	FFileHelper::SaveStringToFile(Csv, *(Job->Folder / Id + TEXT(".csv")));
	if (!Job->bReplay)
	{
		FString Keys = TEXT("t,steer,throttle,brake,handbrake,shift,digital\n");
		for (const FTapeKey& Key : Recorded)
			Keys += FString::Printf(TEXT("%.5f,%.4f,%.4f,%.4f,%d,%d,%d\n"), Key.Time, Key.Input.Steer, Key.Input.Throttle, Key.Input.Brake,
				Key.Input.bHandbrake ? 1 : 0, Key.Input.Shift, Key.Input.bDigital ? 1 : 0);
		FFileHelper::SaveStringToFile(Keys, *(FPaths::GetPath(Job->Folder) / TEXT("tapes") / Id + TEXT(".csv")));
	}
	auto Note = [&](const TCHAR* Metric, double Value)
	{
		Summary += FString::Printf(TEXT("%s,%d,%s,%s,%.3f,%s,%.4f\n"), *Id, Run.Style, *Run.Weather, *Run.Section->GetStringField(TEXT("id")), Clock, Metric, Value);
		UE_LOG(LogAusterity, Display, TEXT("Course %s: %s = %.3f"), *Id, Metric, Value);
	};
	if (Log.Num())
	{
		const FAusterityCarFrame& Last = Log.Last();
		Note(TEXT("time_s"), Last.Time - Zero);
		Note(TEXT("top_kmh"), Peak);
		Note(TEXT("peak_side_ms2"), PeakSide);
		Note(TEXT("peak_yaw_rads"), PeakYaw);
		Note(TEXT("peak_up_ms2"), PeakUp);
		Note(TEXT("peak_drift_deg"), FMath::RadiansToDegrees(PeakLoose));
		Note(TEXT("end_x_m"), Frame0.InverseTransformPosition(Last.Position).X / 100);
		Note(TEXT("end_y_m"), Frame0.InverseTransformPosition(Last.Position).Y / 100);
		Note(TEXT("end_kmh"), Last.Velocity.X * 3.6);
		Note(TEXT("damage"), Car->Damage.Worst());
		if (AtMark != INDEX_NONE)
		{
			Note(TEXT("mark_s"), Mark);
			Note(TEXT("mark_kmh"), Log[AtMark].Velocity.X * 3.6);
			double Metres2 = 0;
			for (int32 I = AtMark + 1; I < Log.Num(); ++I) Metres2 += FVector::Dist(Log[I].Position, Log[I - 1].Position) / 100;
			Note(TEXT("after_mark_m"), Metres2);
			Note(TEXT("after_mark_turn_deg"), FMath::FindDeltaAngleDegrees(Log[AtMark].Rotation.Rotator().Yaw, Last.Rotation.Rotator().Yaw));
		}
	}
	Recorded.Reset();
	WriteSummary();
	if (++Job->Next < Job->Runs.Num())
	{
		Begin(Job->Runs[Job->Next]);
		return;
	}
	UAusterityVehicleWorld* World = UAusterityVehicleWorld::Get(this);
	World->OnCarStep.Remove(Listen);
	World->FilmOverride = -1;
	Job.Reset();
	UAusterityEvents::Send(this, TEXT("course.finished"));
	if (FParse::Param(FCommandLine::Get(), TEXT("CourseExit"))) FPlatformMisc::RequestExit(false);
}

void AAusterityCourse::WriteSummary() const
{
	FFileHelper::SaveStringToFile(Summary, *(Job->Folder / TEXT("summary.csv")));
}
