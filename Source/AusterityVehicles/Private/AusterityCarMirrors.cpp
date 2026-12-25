#include "AusterityCarMirrors.h"

#include "AusterityCar.h"
#include "AusterityCarBody.h"
#include "AusterityCarMeshes.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

UAusterityCarMirrors::UAusterityCarMirrors() { PrimaryComponentTick.bCanEverTick = false; }

void UAusterityCarMirrors::Forget()
{
	for (UProceduralMeshComponent* Pane : Panes) if (Pane) Pane->DestroyComponent();
	if (Eye) Eye->DestroyComponent();
	Panes.Reset();
	Images.Reset();
	Glasses.Reset();
	Eye = nullptr;
	bMade = bShown = false;
}

void UAusterityCarMirrors::Make(AAusterityCar& Car)
{
	bMade = true;
	const FAusterityCarMeshes* Sheet = Car.Body()->Sheet();
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Drive/M_Mirror.M_Mirror"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Sheet || !Base) return;
	for (const FAusterityCarMeshes::FMirror& Mirror : Sheet->Mirrors)
	{
		if (Mirror.Width < 4 || Mirror.Height < 3) continue;
		FGlass Glass;
		Glass.Broken = Mirror.Part;
		Glass.bInterior = Mirror.Name == TEXT("interior");
		FVector Out = Mirror.Normal.GetSafeNormal();
		if (Out.IsNearlyZero() || Out.X > -0.2) Out = -FVector::ForwardVector;

		// The pane faces the driver. U runs from its left edge as the driver sees it.
		const FVector Right = FVector::CrossProduct(FVector::UpVector, -Out).GetSafeNormal();
		const FVector Up = FVector::CrossProduct(-Out, Right).GetSafeNormal();
		const FVector W = Right * Mirror.Width * 0.5 * 0.96, H = Up * Mirror.Height * 0.5 * 0.94;
		UProceduralMeshComponent* Pane = NewObject<UProceduralMeshComponent>(&Car, NAME_None, RF_Transient);
		Pane->SetupAttachment(Car.GetRootComponent());
		Pane->SetRelativeLocation(Mirror.Centre + Out * 0.35);
		Pane->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Pane->SetCastShadow(false);
		Pane->RegisterComponent();
		// Left and right swap: that is what makes it a mirror and not a window.
		Pane->CreateMeshSection(0, {-W + H, W + H, W - H, -W - H}, {0, 2, 1, 0, 3, 2}, {Out, Out, Out, Out},
			{FVector2D(1, 0), FVector2D(0, 0), FVector2D(0, 1), FVector2D(1, 1)}, TArray<FColor>(), TArray<FProcMeshTangent>(), false);

		const float Shape = Mirror.Width / Mirror.Height;
		const int32 Wide = Glass.bInterior ? 384 : 224;
		UTextureRenderTarget2D* Image = NewObject<UTextureRenderTarget2D>(&Car, NAME_None, RF_Transient);
		Image->ClearColor = FLinearColor::Black;
		Image->InitCustomFormat(Wide, FMath::Clamp(FMath::RoundToInt32(Wide / Shape / 8) * 8, 64, 384), PF_FloatRGBA, true);
		Image->UpdateResourceImmediate(true);
		UMaterialInstanceDynamic* Look = UMaterialInstanceDynamic::Create(Base, &Car);
		Look->SetTextureParameterValue(TEXT("Image"), Image);
		Pane->SetMaterial(0, Look);

		// Set by a driver who can see past their own ear: a little outward, a little down at the sides.
		const double Side = Mirror.Centre.Y < 0 ? -1 : 1;
		const FRotator Behind = Glass.bInterior ? FRotator(-1.5, 180, 0) : FRotator(-4, 180 - Side * 9, 0);
		Glass.Lens = FTransform(Behind, Mirror.Centre + FVector(-7, Glass.bInterior ? 0 : Side * 3, 0));
		// Side glasses are slightly convex.
		Glass.FieldOfView = Glass.bInterior ? 46 : 38;
		Glasses.Add(Glass);
		Panes.Add(Pane);
		Images.Add(Image);
	}
	if (Glasses.IsEmpty()) return;
	Eye = NewObject<USceneCaptureComponent2D>(&Car, NAME_None, RF_Transient);
	Eye->SetupAttachment(Car.GetRootComponent());
	Eye->bCaptureEveryFrame = Eye->bCaptureOnMovement = false;
	Eye->bAlwaysPersistRenderingState = false;
	Eye->CaptureSource = SCS_SceneColorHDRNoAlpha;
	Eye->MaxViewDistanceOverride = 32000;
	Eye->LODDistanceFactor = 2.5f;
	FEngineShowFlags& Show = Eye->ShowFlags;
	Show.SetLumenGlobalIllumination(false);
	Show.SetLumenReflections(false);
	Show.SetScreenSpaceReflections(false);
	Show.SetAmbientOcclusion(false);
	Show.SetDistanceFieldAO(false);
	Show.SetVolumetricFog(false);
	Show.SetCloud(false);
	Show.SetMotionBlur(false);
	Show.SetBloom(false);
	Show.SetTemporalAA(false);
	Show.SetAntiAliasing(false);
	Show.SetContactShadows(false);
	Show.SetDecals(false);
	Eye->RegisterComponent();
	// Its own glass would put a second windscreen, and the mirror's own face, into the picture.
	for (const FAusterityCarMeshes::FPart& Part : Sheet->Parts)
		if (Part.Group == TEXT("glass") || Part.Group == TEXT("mirror") || Part.bSwing)
			if (UStaticMeshComponent* Seen = Car.Body()->Part(Part.Name)) Eye->HideComponent(Seen);
	for (UProceduralMeshComponent* Pane : Panes) Eye->HideComponent(Pane);
}

void UAusterityCarMirrors::Animate(AAusterityCar& Car, float Dt)
{
	const APlayerController* Player = Cast<APlayerController>(Car.GetController());
	const bool bWanted = Car.View() == EAusterityView::Cockpit && Car.VehicleStatus().Driver == EAusterityDriver::Player
		&& (Player || (GetWorld()->GetFirstPlayerController() && GetWorld()->GetFirstPlayerController()->GetViewTarget() == &Car));
	if (bWanted && !bMade) Make(Car);
	if (bWanted != bShown)
	{
		bShown = bWanted;
		for (UProceduralMeshComponent* Pane : Panes) Pane->SetVisibility(bShown);
	}
	if (!bShown || !Eye || Glasses.IsEmpty()) return;
	// The inside mirror gets every other picture. The two outside share the rest.
	const int32 Inside = Glasses.IndexOfByPredicate([](const FGlass& Glass) { return Glass.bInterior; });
	++Turn;
	int32 Which = Turn % Glasses.Num();
	if (Inside != INDEX_NONE && Glasses.Num() > 1)
	{
		Which = Inside;
		if (Turn % 2) Which = (Turn / 2) % Glasses.Num();
	}
	const FGlass& Glass = Glasses[Which];
	const UStaticMeshComponent* Housing = Car.Body()->Part(Glass.Broken);
	const bool bGone = Housing && !Housing->IsVisible();
	if (Panes[Which]->IsVisible() == bGone) Panes[Which]->SetVisibility(!bGone);
	if (bGone) return;
	Eye->SetRelativeTransform(Glass.Lens);
	Eye->FOVAngle = Glass.FieldOfView;
	Eye->TextureTarget = Images[Which];
	Eye->CaptureSceneDeferred();
}
