#include "UiWorkshop.h"

#include "AusterityInterfaces.h"
#include "AusterityLog.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/RectLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UiPainter.h"

namespace
{
	/** High over the outskirts, in centimetres. The room has walls all round, so nothing of the sky gets in. */
	const FVector Floor(-90000, 60000, 90000);
	/** Everything in here is this much brighter than a lamp in a picture, so that no light of the world matters. */
	constexpr float Stops = 12;
	const float Lit = FMath::Pow(2.f, Stops);

	/** The original's box: x to the right, y up and z away from the camera, in metres. */
	FTransform Box(float X, float Y, float Z, float W, float H, float D, float Roll = 0)
	{
		return FTransform(FRotator(0, 0, Roll), FVector(Z, X, Y) * 100, FVector(D, W, H));
	}
}

TUniquePtr<FUiWorkshop> FUiWorkshop::Open(APlayerController* Player)
{
	if (!Player || !Player->GetWorld()) return nullptr;
	if (!LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/UI/Workshop/M_Workshop"), nullptr, LOAD_Quiet | LOAD_NoWarn)) return nullptr;
	if (!FindObject<UClass>(nullptr, TEXT("/Script/AusterityVehicles.AusterityCar"))) return nullptr;
	TUniquePtr<FUiWorkshop> Made(new FUiWorkshop);
	Made->Player = Player;
	Made->Build();
	if (!Made->Set.IsValid() || !Made->Camera.IsValid()) return nullptr;
	return Made;
}

FUiWorkshop::~FUiWorkshop()
{
	if (APlayerController* Who = Player.Get(); Who && Camera.IsValid() && Who->GetViewTarget() == Camera.Get())
		Who->SetViewTarget(Before.IsValid() ? Before.Get() : Who->GetPawn());
	for (const TWeakObjectPtr<AActor>& Each : {Car, Set, TWeakObjectPtr<AActor>(Camera.Get())})
		if (Each.IsValid()) Each->Destroy();
}

void FUiWorkshop::Build()
{
	UWorld* World = Player->GetWorld();
	FActorSpawnParameters Params;
	Params.ObjectFlags = RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Room = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Room) return;
	Set = Room;
	USceneComponent* Root = NewObject<USceneComponent>(Room);
	Room->SetRootComponent(Root);
	Root->SetMobility(EComponentMobility::Movable);
	Root->RegisterComponent();
	Room->SetActorLocation(Floor);

	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube"));
	UMaterialInterface* Paint = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/UI/Workshop/M_Workshop"));
	const auto Mix = [&](FLinearColor Tint, float Textured, float Roughness, float Side, float Shine = 0)
	{
		UMaterialInstanceDynamic* Made = UMaterialInstanceDynamic::Create(Paint, Room);
		Made->SetVectorParameterValue(TEXT("Tint"), Tint);
		Made->SetVectorParameterValue(TEXT("Origin"), FLinearColor(Floor.X, Floor.Y, Floor.Z));
		Made->SetScalarParameterValue(TEXT("Textured"), Textured);
		Made->SetScalarParameterValue(TEXT("Roughness"), Roughness);
		Made->SetScalarParameterValue(TEXT("Side"), Side);
		Made->SetScalarParameterValue(TEXT("Shine"), Shine * Lit);
		return Made;
	};
	const auto Pictures = [](UMaterialInstanceDynamic* On, const TCHAR* Role, float Tile)
	{
		for (const TPair<const TCHAR*, const TCHAR*>& Each : {TPair<const TCHAR*, const TCHAR*>(TEXT("Diffuse"), TEXT("C")), {TEXT("Bump"), TEXT("N")}, {TEXT("Rough"), TEXT("R")}})
			if (UTexture* Picture = LoadObject<UTexture>(nullptr, *FString::Printf(TEXT("/Game/World/Textures/T_%s_%s"), Role, Each.Value), nullptr, LOAD_Quiet | LOAD_NoWarn))
				On->SetTextureParameterValue(Each.Key, Picture);
		On->SetScalarParameterValue(TEXT("Tile"), Tile);
	};
	const auto Batch = [&](UMaterialInterface* Material, TConstArrayView<FTransform> Boxes, bool bShadows = true)
	{
		UInstancedStaticMeshComponent* Part = NewObject<UInstancedStaticMeshComponent>(Room);
		Part->SetMobility(EComponentMobility::Movable);
		Part->SetStaticMesh(Cube);
		Part->SetMaterial(0, Material);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(bShadows);
		Part->SetupAttachment(Root);
		Part->RegisterComponent();
		Part->AddInstances(TArray<FTransform>(Boxes), false, false);
	};

	UMaterialInstanceDynamic* Ground = Mix(Ink(0x4f5354), 1, 0.42f, 0);
	Pictures(Ground, TEXT("concrete"), 330);
	UMaterialInstanceDynamic* Brick = Mix(Ink(0x6a7472), 1, 0.9f, 1);
	Pictures(Brick, TEXT("render"), 420);
	UMaterialInstanceDynamic* Iron = Mix(Ink(0x262b2c), 0, 0.5f, 1);
	UMaterialInstanceDynamic* Rust = Mix(Ink(0x593428), 0, 0.75f, 1);
	UMaterialInstanceDynamic* Sill = Mix(Ink(0x766650), 0, 0.8f, 1);
	UMaterialInstanceDynamic* Ochre = Mix(Ink(0xda7627), 0, 0.6f, 1);
	UMaterialInstanceDynamic* Pane = Mix(Ink(0x8e9c9b), 0, 0.25f, 1, 0.05f);
	UMaterialInstanceDynamic* Tube = Mix(Ink(0xffffff), 0, 1, 1, 6);
	UMaterialInstanceDynamic* Amber = Mix(Ink(0xffffff), 0, 1, 1, 3);
	Amber->SetVectorParameterValue(TEXT("Glow"), Ink(0xfba458));

	TArray<FTransform> Irons, Rusts, Sills, Ochres, Tubes, Ambers, Panes, Rows;
	// Floor, back wall, roof, and three walls nobody sees that keep the sun out.
	Batch(Ground, {Box(0, -0.1f, -6, 44, 0.2f, 34)});
	Batch(Brick, {Box(0, 4.35f, 7.44f, 44, 8.9f, 0.45f), Box(0, 8.75f, -6, 44, 0.35f, 34), Box(-21, 4.35f, -6, 0.4f, 9, 34), Box(21, 4.35f, -6, 0.4f, 9, 34), Box(0, 4.35f, -22, 44, 9, 0.4f)});
	Irons.Add(Box(0, 0.26f, 7.12f, 42, 0.52f, 0.33f));
	Ochres.Append({Box(0, 1.29f, 7.11f, 42, 0.128f, 0.26f), Box(0, 1.54f, 7.11f, 42, 0.07f, 0.26f)});
	for (const float X : {-10.2f, 0.f, 10.2f})
	{
		Irons.Add(Box(X, 2.4f, 6.98f, 5.75f, 4.8f, 0.26f));
		UMaterialInstanceDynamic* Gate = Mix(Ink(0x4c6168), 1, 0.55f, 1);
		Pictures(Gate, TEXT("metal"), 260);
		Gate->SetVectorParameterValue(TEXT("Origin"), FLinearColor(Floor.X, Floor.Y + (X - 2.775f) * 100, Floor.Z + 472));
		Gate->SetVectorParameterValue(TEXT("Span"), FLinearColor(555, 278, 0, 0));
		Gate->SetScalarParameterValue(TEXT("Signed"), 1);
		if (UTexture* Letters = LoadObject<UTexture>(nullptr, X == 0 ? TEXT("/Game/UI/Art/T_shutter") : TEXT("/Game/UI/Art/T_shutter_b"), nullptr, LOAD_Quiet | LOAD_NoWarn)) Gate->SetTextureParameterValue(TEXT("Sign"), Letters);
		// The slats of the shutter stand proud of each other and catch the light from above.
		TArray<FTransform> Slats;
		for (int32 At = 0; At < 32; ++At) Slats.Add(Box(X, 0.08f + At * 0.146f, 6.8f, 5.55f, 0.124f, 0.1f));
		Batch(Gate, Slats);
		Sills.Add(Box(X, 4.74f, 6.8f, 5.76f, 0.11f, 0.52f));
		for (const float Side : {-1.f, 1.f})
		{
			const float Column = X + Side * 3.13f;
			Irons.Append({Box(Column, 3.98f, 6.54f, 0.33f, 8.13f, 0.53f), Box(Column, 0.84f, 6.16f, 0.52f, 1.68f, 0.17f), Box(Column, 3.23f, 6.06f, 0.22f, 2.66f, 0.15f), Box(X + Side * 1.41f, 6.47f, 6.85f, 2.79f, 1.65f, 0.43f), Box(X + Side * 1.41f, 6.44f, 6.52f, 2.8f, 0.082f, 0.058f)});
			Rusts.Add(Box(Column, 3.98f, 6.24f, 0.47f, 8.13f, 0.074f));
			for (int32 At = 0; At < 5; ++At) Ochres.Add(Box(Column, 0.22f + 0.304f * At, 6.07f, 0.505f, 0.128f, 0.037f, Side * 18));
			(X == 0 ? Tubes : Ambers).Add(Box(Column, 3.23f, 5.955f, 0.055f, 2.48f, 0.055f));
			for (int32 At = 0; At < 6; ++At) if (At != 2) Panes.Add(Box(X + Side * (At * 0.46f + 0.245f), 6.47f, 6.58f, 0.428f, 1.56f, 0.058f));
		}
	}
	for (const float X : {-5.1f, 5.1f})
		for (int32 Shelf = 0; Shelf < 3; ++Shelf)
		{
			// Jars, tins and spare parts nobody has a receipt for.
			Irons.Add(Box(X, 1.2f + Shelf * 0.45f, 6.4f, 2.94f, 0.04f, 0.64f));
			for (int32 At = 0; At < 8; ++At)
				((Shelf + At) % 3 == 1 ? Rusts : Sills).Add(Box(X - 1.08f + At * 0.3f, 1.34f + Shelf * 0.45f, 6.41f, 0.148f, 0.225f + (At % 4) * 0.03f, 0.22f));
		}
	for (const float Z : {-3.f, 1.24f, 5.5f})
	{
		Irons.Add(Box(0, 6.3f, Z, 28, 0.32f, 0.16f));
		Rusts.Add(Box(0, 6.14f, Z, 28, 0.062f, 0.32f));
		for (const float X : {-6.83f, 0.f, 6.83f})
		{
			Irons.Add(Box(X, 5.82f, Z, 3.44f, 0.14f, 0.64f));
			for (const float Side : {-1.f, 1.f})
			{
				Irons.Add(Box(X + Side * 1.13f, 6.16f, Z, 0.04f, 0.56f, 0.05f));
				Tubes.Add(Box(X, 5.73f, Z + Side * 0.147f, 3.29f, 0.076f, 0.08f));
			}
		}
	}
	Batch(Iron, Irons);
	Batch(Rust, Rusts);
	Batch(Sill, Sills);
	Batch(Ochre, Ochres);
	Batch(Pane, Panes, false);
	Batch(Tube, Tubes, false);
	Batch(Amber, Ambers, false);

	const auto Lamp = [&](FVector At, FVector To, float Width, float Tall, FLinearColor Color, float Candela, bool bShadows, float Reach = 1800)
	{
		URectLightComponent* Made = NewObject<URectLightComponent>(Room);
		Made->SetMobility(EComponentMobility::Movable);
		Made->SetupAttachment(Root);
		Made->SetRelativeLocationAndRotation(At, (To - At).Rotation());
		Made->SetIntensityUnits(ELightUnits::Candelas);
		Made->SetIntensity(Candela * Lit);
		Made->SetLightColor(Color);
		Made->SetSourceWidth(Width);
		Made->SetSourceHeight(Tall);
		Made->SetAttenuationRadius(Reach);
		Made->SetCastShadows(bShadows);
		Made->SetBarnDoorAngle(88);
		Made->RegisterComponent();
	};
	const FVector Middle(0, 0, 60);
	// The tubes over the car, a warm door on one side, the cold of the yard on the other, and the wall behind.
	Lamp(FVector(120, 0, 565), Middle + FVector(120, 0, 0), 340, 60, Ink(0xffe6c6), 30, true);
	Lamp(FVector(-300, 0, 565), Middle + FVector(-250, 0, 0), 340, 60, Ink(0xffe6c6), 22, false);
	Lamp(FVector(-520, 460, 330), Middle, 260, 200, Ink(0xffdfb8), 26, true);
	Lamp(FVector(-420, -620, 260), Middle, 300, 180, Ink(0xbde2fa), 12, false);
	Lamp(FVector(330, -520, 260), Middle, 120, 160, Ink(0x90dfff), 14, false);
	Lamp(FVector(330, 520, 260), Middle, 120, 160, Ink(0xff8549), 14, false);
	Lamp(FVector(250, 0, 545), FVector(740, 0, 250), 900, 40, Ink(0xffd099), 24, false);

	Before = Player->GetViewTarget();
	ACameraActor* Eye = World->SpawnActor<ACameraActor>(Floor, FRotator::ZeroRotator, Params);
	if (!Eye) return;
	Camera = Eye;
	UCameraComponent* Lens = Eye->GetCameraComponent();
	Lens->bConstrainAspectRatio = false;
	FPostProcessSettings& Look = Lens->PostProcessSettings;
	Look.bOverride_AutoExposureMethod = Look.bOverride_AutoExposureBias = Look.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	Look.AutoExposureMethod = AEM_Manual;
	Look.AutoExposureApplyPhysicalCameraExposure = false;
	Look.AutoExposureBias = 0.5f - Stops;
	Look.bOverride_MotionBlurAmount = Look.bOverride_VignetteIntensity = Look.bOverride_BloomIntensity = true;
	Look.MotionBlurAmount = 0;
	Look.VignetteIntensity = 0.3f;
	Look.BloomIntensity = 0.5f;
	Look.bOverride_ColorSaturation = Look.bOverride_ColorContrast = Look.bOverride_SceneColorTint = true;
	Player->SetViewTarget(Eye);
}

bool FUiWorkshop::Show(int32 NewStyle, float NewLength, float NewHeight, bool bNewHeavy)
{
	if (!Player.IsValid()) return false;
	if (NewStyle == Style && Car.IsValid()) return true;
	if (Car.IsValid()) Car->Destroy();
	Style = NewStyle;
	Length = NewLength;
	Height = NewHeight;
	bHeavy = bNewHeavy;
	bDoor = bDamage = false;
	Distance = 1;
	Slide = 11;
	UClass* Kind = FindObject<UClass>(nullptr, TEXT("/Script/AusterityVehicles.AusterityCar"));
	const FTransform At(FRotator(0, 180 + Yaw, 0), Floor);
	APawn* Made = Player->GetWorld()->SpawnActorDeferred<APawn>(Kind, At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Made) return false;
	Made->SetFlags(RF_Transient);
	// The registration number is all the interface has to say to the vehicles.
	if (const FIntProperty* Number = FindFProperty<FIntProperty>(Kind, TEXT("Style"))) Number->SetPropertyValue_InContainer(Made, Style);
	Made->FinishSpawning(At);
	// The city stands still behind the menu, but doors here must open.
	Made->SetTickableWhenPaused(true);
	Car = Made;
	return true;
}

void FUiWorkshop::Tick(float Seconds, bool bReduced)
{
	Slide = bReduced ? 0 : Slide * FMath::Exp(-Seconds * 7);
	if (Car.IsValid()) Car->SetActorLocationAndRotation(Floor, FRotator(0, 180 + Yaw + Slide, 0), false, nullptr, ETeleportType::TeleportPhysics);
	if (!Camera.IsValid()) return;
	constexpr float Half = 14.5f;
	const float Tall = FMath::Tan(FMath::DegreesToRadians(Half));
	// Seen from the front corner a car covers 0.89 of its length. It has to fit between the list and the sheet, and under the roof. The wall behind is 21.8 m away.
	const float Fits = Length * 0.89f / (2 * Tall * Aspect * Space);
	const float Depth = FMath::Min(21.f, FMath::Max(Fits, Length * (bHeavy ? 1.765f : 1.6f)) * Distance);
	const float Middle = Height * 0.362f, Up = FMath::DegreesToRadians(Pitch);
	// A step to the side, not a turn of the head, so the car moves on the glass and the wall stays square.
	const float Aside = Across * Tall * Aspect * Depth;
	const FVector Eye(-Depth * FMath::Cos(Up), -Aside, Middle + Depth * FMath::Sin(Up));
	UCameraComponent* Lens = Camera->GetCameraComponent();
	Lens->SetAspectRatio(Aspect);
	Lens->SetFieldOfView(FMath::RadiansToDegrees(2 * FMath::Atan(Tall * Aspect)));
	Camera->SetActorLocationAndRotation(Floor + Eye * 100, FRotator(-Pitch, 0, 0));
	// A paused game leaves its cameras alone, so this one is moved by hand.
	if (Player.IsValid()) Player->UpdateCameraManager(0);
}

void FUiWorkshop::Aim(float NewAcross, float NewAspect, float NewSpace)
{
	Space = NewSpace;
	Across = NewAcross;
	Aspect = NewAspect;
}

void FUiWorkshop::Turn(float ByYaw, float ByPitch)
{
	Yaw = FMath::UnwindDegrees(Yaw + ByYaw);
	Pitch = FMath::Clamp(Pitch + ByPitch, 0.7f, 33.8f);
}

void FUiWorkshop::Zoom(float By) { Distance = FMath::Clamp(Distance + By, 0.57f, 1.31f); }

void FUiWorkshop::ToggleDoor()
{
	IAusterityVehicle* Wheels = Cast<IAusterityVehicle>(Car.Get());
	if (!Wheels) return;
	bDoor = !bDoor;
	Wheels->SetDoor(-1, bDoor ? 1 : 0);
}

void FUiWorkshop::ToggleDamage()
{
	IAusterityVehicle* Wheels = Cast<IAusterityVehicle>(Car.Get());
	if (!Wheels) return;
	bDamage = !bDamage;
	if (!bDamage) { Wheels->Repair(1); return; }
	const FTransform At = Car->GetActorTransform();
	const auto Knock = [&](FVector Where, FVector Push, float Amount) { Wheels->ApplyImpact(At.TransformPosition(Where * 100), At.TransformVectorNoScale(Push), Amount); };
	Knock(FVector(Length * 0.48f, -0.25f, 0.55f), FVector(-1, 0, 0), 0.75f);
	Knock(FVector(Length * 0.2f, -0.8f, 0.6f), FVector(0, 1, 0), 0.55f);
}
