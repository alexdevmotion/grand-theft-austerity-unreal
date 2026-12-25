#include "AusterityGarage.h"

#include "AusterityAxes.h"
#include "AusterityCar.h"
#include "AusterityCarBody.h"
#include "AusterityCarMeshes.h"
#include "AusterityChassis.h"
#include "AusterityCourse.h"
#include "AusterityEvents.h"
#include "AusterityInterfaces.h"
#include "AusterityLog.h"
#include "AusteritySave.h"
#include "AusterityState.h"
#include "AusterityVehicleWorld.h"
#include "Components/RectLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"

namespace
{
	const TCHAR* const TurntableEvents[] = {TEXT("garage.show"), TEXT("garage.turn"), TEXT("garage.zoom"), TEXT("garage.doors"), TEXT("garage.damage"), TEXT("garage.close")};
	/** Deep under the city, where nobody drives. */
	const FVector Atelier(0, 0, -90000);

	void Toast(const UObject* From, const FString& Text, float Seconds)
	{
		FAusterityEvent Event;
		Event.Name = TEXT("toast");
		Event.Text = Text;
		Event.Value = Seconds;
		UAusterityEvents::Send(From, Event);
	}
}

// ---- The turntable ----

AAusterityTurntable::AAusterityTurntable()
{
	PrimaryActorTick.bCanEverTick = true;
	// The page pauses the city behind it.
	PrimaryActorTick.bTickEvenWhenPaused = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AAusterityTurntable::Build()
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Round = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UMaterialInterface* Matte = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	const auto Put = [&](UStaticMesh* Mesh, const FVector& At, const FVector& Size, uint32 Colour)
	{
		UStaticMeshComponent* Block = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		Block->SetStaticMesh(Mesh);
		Block->SetupAttachment(RootComponent);
		Block->SetRelativeLocation(At * 100);
		Block->SetRelativeScale3D(Size);
		Block->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (UMaterialInstanceDynamic* Paint = UMaterialInstanceDynamic::Create(Matte, this))
		{
			Paint->SetVectorParameterValue(TEXT("Color"), FLinearColor(FColor((Colour >> 16) & 255, (Colour >> 8) & 255, Colour & 255)));
			Block->SetMaterial(0, Paint);
		}
		Block->RegisterComponent();
		return Block;
	};
	// Depth is along +X here: the back wall is far behind the car as the visitor sees it. The hall goes round with the eye.
	Put(Cube, FVector(0, 0, -0.06), FVector(60, 60, 0.1), 0x34393a);
	Put(Round, FVector(0, 0, -0.02), FVector(9.4, 9.4, 0.06), 0x4a4f4e);
	Put(Round, FVector(0, 0, -0.015), FVector(9.0, 9.0, 0.06), 0x2b3031);
	for (int32 Side = 0; Side < 4; ++Side)
	{
		const FRotator Way(0, Side * 90, 0);
		const auto Along = [&](double Out, double Across, double Up) { return Way.RotateVector(FVector(Out, Across, Up)); };
		const auto Block = [&](double Out, double Across, double Up, const FVector& Size, uint32 Colour)
		{
			Put(Cube, Along(Out, Across, Up), Size, Colour)->SetRelativeRotation(Way);
		};
		Block(14, 0, 4.3, FVector(0.4, 30, 8.7), 0x6a7472);
		Block(13.7, 0, 0.26, FVector(0.33, 30, 0.52), 0x262b2c);
		Block(13.7, 0, 1.3, FVector(0.26, 30, 0.13), 0xda7627);
		for (int32 Bay = -1; Bay <= 1; ++Bay)
		{
			Block(13.6, Bay * 8.6, 2.4, FVector(0.26, 5.7, 4.8), 0x262b2c);
			Block(13.45, Bay * 8.6, 2.36, FVector(0.12, 5.5, 4.7), 0x4c6168);
			for (int32 Slat = 0; Slat < 16; ++Slat) Block(13.37, Bay * 8.6, 0.15 + Slat * 0.29, FVector(0.03, 5.5, 0.03), 0x262b2c);
			Block(13.2, Bay * 8.6 + 4.3, 4.0, FVector(0.5, 0.34, 8.1), 0x593428);
			for (int32 Stripe = 0; Stripe < 4; ++Stripe) Block(12.93, Bay * 8.6 + 4.3, 0.25 + Stripe * 0.36, FVector(0.04, 0.36, 0.15), 0xda7627);
		}
	}
	Put(Cube, FVector(0, 0, 8.6), FVector(60, 60, 0.2), 0x202627);
	for (int32 Beam = -1; Beam <= 1; ++Beam) Put(Cube, FVector(Beam * 5, 0, 6.3), FVector(0.2, 28, 0.32), 0x262b2c);

	// Two long tubes over the car, one cold work lamp and one warm.
	const auto Tube = [&](const FVector& At, const FRotator& Turn, float Wide, float Tall, const FLinearColor& Colour, float Candela)
	{
		URectLightComponent* Light = NewObject<URectLightComponent>(this, NAME_None, RF_Transient);
		Light->SetupAttachment(RootComponent);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetRelativeLocationAndRotation(At * 100, Turn);
		Light->SetSourceWidth(Wide * 100);
		Light->SetSourceHeight(Tall * 100);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(Candela);
		Light->SetLightColor(Colour);
		Light->SetAttenuationRadius(2600);
		Light->SetBarnDoorAngle(88);
		Light->RegisterComponent();
		return Light;
	};
	Tube(FVector(0, -2.2, 5.5), FRotator(-90, 0, 0), 5.5, 0.5, FLinearColor(1, 0.86f, 0.68f), 1500);
	Tube(FVector(0, 2.2, 5.5), FRotator(-90, 0, 0), 5.5, 0.5, FLinearColor(1, 0.86f, 0.68f), 1100);
	Tube(FVector(-7, 6, 2.6), FRotator(-8, -40, 0), 1.4, 2.2, FLinearColor(0.55f, 0.82f, 1), 520);
	Tube(FVector(7, -7, 2.2), FRotator(-6, 135, 0), 1.4, 1.8, FLinearColor(1, 0.5f, 0.26f), 520);
	// A lamp over each wall, or the car stands in a black void.
	for (int32 Side = 0; Side < 4; ++Side)
		Tube(FRotator(0, Side * 90, 0).RotateVector(FVector(9.5, 0, 6.8)), FRotator(-38, Side * 90, 0), 12, 0.3, FLinearColor(1, 0.86f, 0.68f), 420)->SetCastShadows(false);

	Image = NewObject<UTextureRenderTarget2D>(this, NAME_None, RF_Transient);
	Image->ClearColor = FLinearColor::Black;
	Image->RenderTargetFormat = RTF_RGBA8_SRGB;
	Image->InitAutoFormat(1600, 900);
	Image->UpdateResourceImmediate(true);
	Eye = NewObject<USceneCaptureComponent2D>(this, NAME_None, RF_Transient);
	Eye->SetupAttachment(RootComponent);
	Eye->TextureTarget = Image;
	Eye->CaptureSource = SCS_FinalColorLDR;
	Eye->bCaptureEveryFrame = false;
	Eye->bCaptureOnMovement = false;
	Eye->bAlwaysPersistRenderingState = true;
	Eye->FOVAngle = 34;
	// A soft light beside the visitor, so the flank that faces them never goes black.
	URectLightComponent* Fill = Tube(FVector(0, -1.6, 1.4), FRotator(-8, 10, 0), 3, 2, FLinearColor(0.86f, 0.93f, 1), 800);
	Fill->SetCastShadows(false);
	Fill->AttachToComponent(Eye, FAttachmentTransformRules::KeepRelativeTransform);
	FEngineShowFlags& Flags = Eye->ShowFlags;
	// No weather down here.
	Flags.SetDirectionalLights(false);
	Flags.SetSkyLighting(false);
	Flags.SetAtmosphere(false);
	Flags.SetFog(false);
	Flags.SetVolumetricFog(false);
	Flags.SetCloud(false);
	Flags.SetMotionBlur(false);
	FPostProcessSettings& Look = Eye->PostProcessSettings;
	Look.bOverride_AutoExposureMethod = true;
	Look.AutoExposureMethod = AEM_Manual;
	Look.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	Look.AutoExposureApplyPhysicalCameraExposure = false;
	Look.bOverride_AutoExposureBias = true;
	Look.AutoExposureBias = -4.5f;
	Look.bOverride_VignetteIntensity = true;
	Look.VignetteIntensity = 0.45f;
	Eye->PostProcessBlendWeight = 1;
	Eye->RegisterComponent();
}

void AAusterityTurntable::Show(int32 Style, const FString& Edition)
{
	if (!Image) Build();
	if (Car && Car->Style == Style && Car->Edition == Edition) return;
	if (Car) Car->Destroy();
	const FTransform Middle(FRotator::ZeroRotator, GetActorLocation() + FVector(0, 0, 1.5));
	Car = GetWorld()->SpawnActorDeferred<AAusterityCar>(AAusterityCar::StaticClass(), Middle, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Car) return;
	Car->Style = FMath::Clamp(Style, 0, UAusterityVehicleWorld::FleetCount - 1);
	Car->Edition = Edition;
	Car->bKeep = true;
	Car->bExhibit = true;
	Car->FinishSpawning(Middle);
	Car->SetTickableWhenPaused(true);
	Cast<UPrimitiveComponent>(Car->GetRootComponent())->SetSimulatePhysics(false);
	Car->SetActorEnableCollision(false);
	// The capture is no viewer to the texture streamer, which would leave signs and roundels blurred.
	TInlineComponentArray<UMeshComponent*> Parts(Car);
	for (UMeshComponent* Part : Parts) Part->PrestreamTextures(600, false);
	Reach = 0;
	if (bDented) ShowDamage(true);
}

void AAusterityTurntable::Turn(float Yaw, float Pitch)
{
	Angle = FMath::UnwindDegrees(Angle + Yaw);
	Height = FMath::Clamp(Height + Pitch, 2.f, 62.f);
	Alone = 0;
}

void AAusterityTurntable::ShowDamage(bool bShow)
{
	bDented = bShow;
	if (!Car) return;
	FAusterityCarDamage& Damage = Car->Damage;
	Damage.Front = bShow ? 0.91f : 0;
	Damage.Right = bShow ? 0.17f : 0;
	Damage.Left = bShow ? 0.76f : 0;
	Damage.Rear = bShow ? 0.28f : 0;
	Damage.LampsOut = Damage.GlassOut = 0;
	Car->Body()->Exhibit(*Car, bShow);
}

void AAusterityTurntable::Tick(float Dt)
{
	Super::Tick(Dt);
	if (!Car || !Eye) return;
	Alone += Dt;
	if (Alone > 4) Angle = FMath::UnwindDegrees(Angle + Dt * 7 * FMath::Min(1.f, Alone - 4));
	Open = FMath::FInterpTo(Open, bDoors ? 1 : 0, Dt, 4.5);
	Car->SetDoor(-1, bDoors ? 1 : 0);
	Car->SetDoor(1, bDoors ? 1 : 0);
	if (const FAusterityCarMeshes* Sheet = Car->Body()->Sheet())
	{
		for (const FAusterityCarMeshes::FDoor& Door : Sheet->RearDoors) Car->Body()->OpenPanel(Door.Part, Open);
		// The bonnet and the boot lid stay shut: their meshes have no underside, so an open one is a hole.
	}
	const FVector Size = Car->Model().Size * 100;
	// Every car fills about the same share of the picture, and a lorry still looks like one.
	const float Want = (260 + Size.X * 1.05f + Size.Z * 0.6f) / Closer;
	Reach = Reach > 0 ? FMath::FInterpTo(Reach, Want, Dt, 7) : Want;
	const FVector Middle(0, 0, Size.Z * 0.44f);
	const FRotator From(-Height, Angle, 0);
	const FVector At = Middle - From.Vector() * FMath::Min(Reach, 1230.f);
	Eye->SetRelativeLocationAndRotation(At, From);
	Eye->CaptureScene();
	if (FilmStyles.Num()) FilmNext();
}

void AAusterityTurntable::Film(const FString& Folder, const TArray<int32>& Styles)
{
	FilmFolder = Folder;
	FilmStyles = Styles;
	FilmStep = FilmFrames = 0;
	if (Styles.Num()) Show(Styles[0]);
}

void AAusterityTurntable::FilmNext()
{
	Alone = 0;
	if (++FilmFrames < 70) return;
	FilmFrames = 0;
	static const TCHAR* const Looks[] = {TEXT("shut"), TEXT("open"), TEXT("dented")};
	UKismetRenderingLibrary::ExportRenderTarget(this, Image, FilmFolder, FString::Printf(TEXT("bay_%02d_%s.png"), FilmStyles[0], Looks[FilmStep]));
	if (++FilmStep == 3)
	{
		FilmStep = 0;
		FilmStyles.RemoveAt(0);
		if (FilmStyles.IsEmpty())
		{
			FPlatformMisc::RequestExit(false);
			return;
		}
		Show(FilmStyles[0]);
	}
	OpenDoors(FilmStep == 1);
	ShowDamage(FilmStep == 2);
}

// ---- Garage drives ----

UAusterityGarage* UAusterityGarage::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UAusterityGarage>() : nullptr;
}

void UAusterityGarage::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (UAusterityEvents* Events = UAusterityEvents::Get(this))
	{
		Events->On(TEXT("session.start")).AddUObject(this, &UAusterityGarage::OnSession);
		Events->On(TEXT("player.detained")).AddUObject(this, &UAusterityGarage::OnDetained);
		// The clock of an escape starts with the first press of the throttle.
		Events->On(TEXT("pursuit.launch")).AddWeakLambda(this, [this](const FAusterityEvent&) { Began = GetWorld()->GetTimeSeconds(); });
		for (const TCHAR* Name : TurntableEvents) Events->On(Name).AddUObject(this, &UAusterityGarage::OnShow);
	}
	if (FString Folder; FParse::Value(FCommandLine::Get(), TEXT("Atelier="), Folder))
	{
		FString List = TEXT("0,7");
		FParse::Value(FCommandLine::Get(), TEXT("AtelierCars="), List, false);
		TArray<FString> Words;
		List.ParseIntoArray(Words, TEXT(","));
		TArray<int32> Styles;
		for (const FString& Word : Words) Styles.Add(FCString::Atoi(*Word));
		if (AAusterityTurntable* Bay = Turntable()) Bay->Film(Folder, Styles);
	}
	if (UAusterityState* State = UAusterityState::Get(this)) Stars = State->OnStars.AddUObject(this, &UAusterityGarage::OnStars);
}

void UAusterityGarage::Deinitialize()
{
	if (UAusterityEvents* Events = UAusterityEvents::Get(this))
	{
		Events->On(TEXT("session.start")).RemoveAll(this);
		for (const TCHAR* Name : { TEXT("player.detained"), TEXT("pursuit.launch") }) Events->On(Name).RemoveAll(this);
		for (const TCHAR* Name : TurntableEvents) Events->On(Name).RemoveAll(this);
	}
	if (UAusterityState* State = UAusterityState::Get(this)) State->OnStars.Remove(Stars);
	Super::Deinitialize();
}

void UAusterityGarage::OnSession(const FAusterityEvent& Event)
{
	Ride.Reset();
	if (Event.Id == TEXT("course"))
	{
		StartCourse();
		return;
	}
	if (Event.Id != TEXT("garage")) return;
	const FURL& Url = GetWorld()->URL;
	const FString Which = Url.GetOption(TEXT("Mode="), TEXT("Sunset"));
	const EAusterityGarageDrive Next = Which.Equals(TEXT("Night"), ESearchCase::IgnoreCase) ? EAusterityGarageDrive::Night
		: Which.Equals(TEXT("Pursuit"), ESearchCase::IgnoreCase) ? EAusterityGarageDrive::Pursuit : EAusterityGarageDrive::Sunset;
	StartDrive(FCString::Atoi(Url.GetOption(TEXT("Style="), TEXT("0"))), Next);
}

/** The sky belongs to another module, so it is asked by name. */
void UAusterityGarage::Sky(float Hour, FName Preset) const
{
	static UClass* Kind = FindObject<UClass>(nullptr, TEXT("/Script/AusterityWorld.AusterityWeather"));
	AActor* Weather = Kind ? UGameplayStatics::GetActorOfClass(GetWorld(), Kind) : nullptr;
	if (!Weather) return;
	if (UFunction* Function = Weather->FindFunction(TEXT("SetPreset")))
	{
		struct { FName Name; float Seconds; bool bDone; } Args{Preset, 0, false};
		Weather->ProcessEvent(Function, &Args);
	}
	if (UFunction* Function = Weather->FindFunction(TEXT("SetHour")); Function && Hour >= 0)
	{
		struct { float Hour; } Args{Hour};
		Weather->ProcessEvent(Function, &Args);
	}
}

void UAusterityGarage::Seat(AAusterityCar& Car) const
{
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	const UAusterityState* State = UAusterityState::Get(this);
	APawn* Body = State ? State->PlayerOnFoot.Get() : nullptr;
	if (!Body && Player) Body = Player->GetPawn();
	if (!Player || !Body || Body == &Car) return;
	if (IAusterityPlayerBody* Hero = Cast<IAusterityPlayerBody>(Body)) Hero->PlaceInVehicle(&Car);
	if (Car.VehicleStatus().Driver == EAusterityDriver::Nobody) Car.TakeSeat(Body);
	Player->SetViewTarget(&Car);
	Player->SetControlRotation(Car.GetActorRotation());
}

AAusterityCar* UAusterityGarage::StartDrive(int32 Style, EAusterityGarageDrive NextMode)
{
	UAusterityVehicleWorld* Cars = UAusterityVehicleWorld::Get(this);
	UAusterityState* State = UAusterityState::Get(this);
	if (!Cars || !State) return nullptr;
	Mode = NextMode;
	// The state outlives the level, so the card of the campaign would hang over a drive that has no task.
	State->SetObjective(FAusterityObjective());
	// Where the original's test drives begin, on the street in front of Scara B.
	StartPlace = FTransform(AusterityAxes::RotationFromRef(0), AusterityAxes::FromRef(-298, 0, 239));
	Sky(Mode == EAusterityGarageDrive::Night ? 21.4f : 16.35f, Mode == EAusterityGarageDrive::Night ? TEXT("night_rain") : TEXT("dry_day"));
	AAusterityCar* Car = Ride.Get();
	if (Car) Car->Destroy();
	Car = Cars->SpawnCar(Style, StartPlace);
	if (!Car) return nullptr;
	Car->bKeep = true;
	Ride = Car;
	Seat(*Car);
	bChased = false;
	Began = GetWorld()->GetTimeSeconds();
	if (Mode == EAusterityGarageDrive::Pursuit)
	{
		State->SetHeat(5);
		bChased = true;
		const float Best = BestEscape(Style);
		Toast(this, Best > 0 ? FString::Printf(TEXT("5-star chase   /   Best escape %.1f s"), Best) : TEXT("5-star chase   /   Lose them"), 4);
	}
	else
	{
		State->SetHeat(0);
		Toast(this, FString::Printf(TEXT("%s   /   Story progress stays untouched"), *Car->Model().Name), 4);
	}
	UE_LOG(LogAusterity, Display, TEXT("Garage drive: %s, %s"), *Car->Model().Name, *StaticEnum<EAusterityGarageDrive>()->GetNameStringByValue(int64(Mode)));
	return Car;
}

float UAusterityGarage::BestEscape(int32 Style) const
{
	const UAusteritySave* Save = UAusteritySave::Get(this);
	const TSharedPtr<FJsonObject> Records = Save ? Save->Section(EAusteritySlot::Profile, TEXT("garage")) : nullptr;
	double Seconds = 0;
	if (Records) Records->TryGetNumberField(FString::Printf(TEXT("escape%d"), Style), Seconds);
	return Seconds;
}

void UAusterityGarage::OnStars(int32 Count, bool bSearching)
{
	if (!bChased || Count > 0 || !Ride.IsValid()) return;
	bChased = false;
	const float Seconds = GetWorld()->GetTimeSeconds() - Began;
	const int32 Style = Ride->Style;
	const float Best = BestEscape(Style);
	const bool bRecord = Best <= 0 || Seconds < Best;
	if (bRecord)
		if (UAusteritySave* Save = UAusteritySave::Get(this))
		{
			const TSharedPtr<FJsonObject> Old = Save->Section(EAusteritySlot::Profile, TEXT("garage"));
			const TSharedRef<FJsonObject> Next = Old ? MakeShared<FJsonObject>(*Old) : MakeShared<FJsonObject>();
			Next->SetNumberField(FString::Printf(TEXT("escape%d"), Style), FMath::RoundToDouble(Seconds * 10) / 10);
			Save->SetSection(EAusteritySlot::Profile, TEXT("garage"), Next);
			Save->Flush(EAusteritySlot::Profile);
		}
	Toast(this, FString::Printf(TEXT("Escaped in %.1f s%s"), Seconds, bRecord ? TEXT("   /   Personal best") : TEXT("")), 5);
	UAusterityEvents::Send(this, TEXT("garage.escaped"), NAME_None, Seconds, Ride->GetActorLocation(), Ride.Get());
}

/** Nobody runs a campaign here, so the fine is paid on the spot and the drive starts over. */
void UAusterityGarage::OnDetained(const FAusterityEvent& Event)
{
	AAusterityCar* Car = Ride.Get();
	UAusterityState* State = UAusterityState::Get(this);
	if (!Car || !State) return;
	Car->Tow(StartPlace);
	Seat(*Car);
	Toast(this, TEXT("Detained   /   The neighbours paid your fine"), 4);
	// The stars go out with the arrest. That is no escape.
	bChased = false;
	UAusterityEvents::Send(this, TEXT("pursuit.calm"), TEXT("detained"), 9);
	State->SetHeat(Mode == EAusterityGarageDrive::Pursuit ? 5 : 0);
	bChased = Mode == EAusterityGarageDrive::Pursuit;
	Began = GetWorld()->GetTimeSeconds();
}

void UAusterityGarage::StartCourse()
{
	AAusterityCourse* Yard = nullptr;
	for (TActorIterator<AAusterityCourse> It(GetWorld()); It; ++It) Yard = *It;
	if (!Yard)
	{
		if (FPackageName::DoesPackageExist(TEXT("/Game/Maps/Course")))
		{
			UGameplayStatics::OpenLevel(this, TEXT("/Game/Maps/Course"), true, FString::Printf(TEXT("Start=course?Style=%s"), GetWorld()->URL.GetOption(TEXT("Style="), TEXT("0"))));
			return;
		}
		// Without its own map the yard stands far out to sea.
		Yard = GetWorld()->SpawnActor<AAusterityCourse>(FVector(800000, 0, 0), FRotator::ZeroRotator);
	}
	UAusterityVehicleWorld* Cars = UAusterityVehicleWorld::Get(this);
	if (!Yard || !Cars) return;
	StartPlace = Yard->StartOf(TEXT("parking"));
	AAusterityCar* Car = Cars->SpawnCar(FCString::Atoi(GetWorld()->URL.GetOption(TEXT("Style="), TEXT("0"))), StartPlace);
	if (!Car) return;
	Car->bKeep = true;
	Ride = Car;
	Mode = EAusterityGarageDrive::Sunset;
	Seat(*Car);
}

AAusterityTurntable* UAusterityGarage::Turntable()
{
	if (!Table) Table = GetWorld()->SpawnActor<AAusterityTurntable>(Atelier, FRotator::ZeroRotator);
	return Table;
}

void UAusterityGarage::OnShow(const FAusterityEvent& Event)
{
	UAusterityState* State = UAusterityState::Get(this);
	if (Event.Name == TEXT("garage.close"))
	{
		if (State) State->GaragePicture.Reset();
		if (Table)
		{
			if (Table->Exhibit()) Table->Exhibit()->Destroy();
			Table->Destroy();
		}
		Table = nullptr;
		return;
	}
	AAusterityTurntable* Bay = Turntable();
	if (!Bay) return;
	if (Event.Name == TEXT("garage.show")) Bay->Show(FMath::RoundToInt32(Event.Value), Event.Text);
	else if (Event.Name == TEXT("garage.turn")) Bay->Turn(Event.Value, Event.Location.Y);
	else if (Event.Name == TEXT("garage.zoom")) Bay->Zoom(Event.Value);
	else if (Event.Name == TEXT("garage.doors")) Bay->OpenDoors(Event.Value > 0);
	else if (Event.Name == TEXT("garage.damage")) Bay->ShowDamage(Event.Value > 0);
	if (State) State->GaragePicture = Bay->Picture();
}
