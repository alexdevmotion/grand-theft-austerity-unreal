#include "LifeFamily.h"

#include "AusterityAxes.h"
#include "AusterityEvents.h"
#include "AusterityInterfaces.h"
#include "AusterityLife.h"
#include "AusterityLog.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Paths.h"
#include "StoryActors.h"
#include "StoryWorld.h"
#include "UnrealClient.h"

namespace
{
	/** Metres around the gate, as in the original. */
	constexpr double Yard = 21.5, Beside = 3.15;
	const TCHAR* const Poses[] = { TEXT("La poartă"), TEXT("Tata și cu mine"), TEXT("Mașina noastră") };
	const TCHAR* const Films[] = { TEXT("Color"), TEXT("Alb-negru"), TEXT("Diapozitiv") };

	struct FCaption
	{
		double Start, End;
		const TCHAR* Text;
		const TCHAR* English;
	};
	constexpr FCaption Captions[] = {
		{ 1.65, 5.85, TEXT("E roșie, măi Ilie. Cum am trecut pe cerere."), TEXT("It’s red, Ilie, my boy. Just like I put on the form.") },
		{ 8.15, 10.86, TEXT("Am păstrat și ziarul, să știi."), TEXT("I kept the newspaper too, you know.") },
		{ 14.28, 17.72, TEXT("Stai puțin. Hai și tu în poză!"), TEXT("Wait a second. Come and get in the picture!") },
	};

	struct FMark
	{
		FVector Eye, At;
		double Field = 38;
	};
	double Ease(double Value, double From, double To)
	{
		const double U = FMath::Clamp((Value - From) / (To - From), 0.0, 1.0);
		return U * U * (3 - 2 * U);
	}
	FMark Portrait(int32 Pose)
	{
		switch (Pose)
		{
		case 1: return { { 303.66, 1.54, 1006.46 }, { 303.135, 1.389, 1009.43 }, 28.5 };
		case 2: return { { 308.23, 1.171, 1005.09 }, { 305.47, 1.06, 1010.245 }, 43.5 };
		default: return { { 304.86, 1.497, 1003.23 }, { 305.032, 1.144, 1010.165 }, 38.5 };
		}
	}
	/** The original's camera in the original's metres. */
	FMark Track(double Time, int32 Pose)
	{
		if (Time < 2.87)
		{
			const double U = Ease(Time, 0, 3.8);
			return { { 306.324 - 0.963 * U, 0.782 + 0.264 * U, 1007.281 }, { 305.438, 0.786 + 0.351 * U, 1009.608 }, 35 };
		}
		if (Time < 7.13)
		{
			const double U = Ease(Time, 2, 7.23);
			return { { 302.6 + 0.536 * U, 1.49 + 0.089 * U, 1007.71 }, { 303.64, 1.488, 1009.37 }, 24.5 };
		}
		if (Time < 13.37)
		{
			const double U = Ease(Time, 6.85, 13.43);
			return { { 305.39 + 0.627 * U, 1.31 + 0.138 * U, 1006.47 }, { 303.379 + 0.082 * U, 1.294, 1009.38 }, 27.8 };
		}
		if (Time < 17.45)
		{
			const double U = Ease(Time, 12.76, 18.3);
			return { { 302.53 + 0.592 * U, 1.593, 1007.934 }, { 303.485, 1.487, 1009.27 }, 29 };
		}
		FMark Mark = Portrait(Pose);
		const double U = 1 - Ease(Time, 17.42, FLifeFamily::Duration);
		Mark.Eye += FVector(0.259, 0.167, 0.658) * U;
		Mark.Field += 1.25 * U;
		return Mark;
	}

	void PlaceCar(AActor* Vehicle, const FTransform& At)
	{
		if (IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(Vehicle)) Wheel->SetEngine(false);
		if (Vehicle) Vehicle->SetActorLocationAndRotation(At.GetLocation(), At.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
	}
}

FStoryPose FLifeFamily::Gate() { return UAusterityLife::Station(TEXT("father")); }
FString FLifeFamily::Print() { return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Fotoclub/familie.png")); }
bool FLifeFamily::HasPrint() { return IFileManager::Get().FileExists(*Print()); }

AActor* FLifeFamily::Prize() const
{
	const UAusterityState* State = UAusterityState::Get(&Life);
	const auto IsRed = [](const AActor* Vehicle) { return Vehicle && StoryActors::Read(Vehicle, TEXT("Edition")) == TEXT("prize"); };
	AActor* Last = State->PlayerVehicle.IsValid() ? State->PlayerVehicle.Get() : Driven.Get();
	return IsRed(Last) ? Last : nullptr;
}

bool FLifeFamily::IsNearby() const
{
	const UAusterityState* State = UAusterityState::Get(&Life);
	if (bActive || Life.Pocket.Book().Passbook != 4 || State->Stars() || State->HasPanel() || Life.Sunday.Phase() != FLifeSunday::EPhase::None) return false;
	const AActor* Red = Prize();
	if (!Red || FVector::Dist2D(Red->GetActorLocation(), Gate().At) > Yard * 100) return false;
	return StoryWorld::IsDriving(&Life) || FVector::Dist2D(Red->GetActorLocation(), StoryWorld::Where(&Life)) < Beside * 100;
}

FString FLifeFamily::Prompt() const
{
	if (!IsNearby()) return FString();
	const IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(Prize());
	if (Wheel && FMath::Abs(Wheel->VehicleStatus().SpeedKmh) > 5.8) return TEXT("Stop for a family photo");
	return HasPrint() ? TEXT("Retake the family photo") : TEXT("Show Dad the red Dacia");
}

bool FLifeFamily::Use()
{
	if (!IsNearby()) return false;
	AActor* Red = Prize();
	const IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(Red);
	if (Wheel && FMath::Abs(Wheel->VehicleStatus().SpeedKmh) > 5.8)
	{
		StoryWorld::Toast(&Life, TEXT("Stop the Dacia to meet Dad."));
		return true;
	}
	UWorld* World = Life.GetWorld();
	const auto At = [](double X, double Z, double Yaw) { return FTransform(AusterityAxes::RotationFromRef(Yaw), AusterityAxes::FromRef(X, 0.01, Z)); };
	Car = Red;
	Parked = Red->GetActorTransform();
	Life.Untrack();
	// Everybody on their mark. The car goes back to where it was parked afterwards.
	StoryWorld::PutOnFoot(&Life, AusterityAxes::FromRef(302.6, 0, 1009.2), AusterityAxes::YawFromRef(-1.553));
	FTransform Show = At(306.42, 1011.049, 0.754);
	Show.AddToTranslation(FVector(0, 0, FMath::Max(4.0, Parked.GetLocation().Z)));
	PlaceCar(Red, Show);
	// As in the original, Dad sees the car as it left the factory. A state without damage is a car without a scratch.
	Dents = MakeShared<FJsonObject>();
	if (IAusterityPersistent* Body = Cast<IAusterityPersistent>(Red))
	{
		Body->SaveState(*Dents);
		Body->LoadState(*MakeShared<FJsonObject>());
	}
	Father = StoryActors::SpawnPerson(World, TEXT("tata"), At(303.563, 1009.383, 0.844), TEXT("tata"), 43, TEXT("chat"));
	Lens = World->SpawnActor<ACameraActor>();
	if (UCameraComponent* Camera = Lens.IsValid() ? Lens->GetCameraComponent() : nullptr) Camera->SetConstraintAspectRatio(false);
	bActive = true;
	bKept = HasPrint();
	Replay();
	if (bKept) Time = Duration;
	Look();
	if (APlayerController* Controller = World->GetFirstPlayerController(); Controller && Lens.IsValid()) Controller->SetViewTarget(Lens.Get());
	return true;
}

void FLifeFamily::Replay()
{
	if (!bActive) return;
	Time = 0;
	Said = 0;
	Shutter = -1;
	UAusterityState::Get(&Life)->bPlayerLocked = true;
	UAusterityEvents::Send(&Life, TEXT("family"), TEXT("photograph"), 1);
}

void FLifeFamily::Skip()
{
	if (!bActive || IsReady()) return;
	Time = Duration;
	UAusterityEvents::Send(&Life, TEXT("family"), TEXT("photograph"), 0);
}

void FLifeFamily::Turn(int32 Step) { if (IsReady()) Pose = (Pose + Step + 3) % 3; }
void FLifeFamily::Load() { if (IsReady()) Film = (Film + 1) % 3; }

void FLifeFamily::Expose()
{
	if (!bActive || !IsReady() || Shutter >= 0) return;
	IFileManager& Files = IFileManager::Get();
	Files.MakeDirectory(*FPaths::GetPath(Print()), true);
	Files.Delete(*Print());
	FScreenshotRequest::RequestScreenshot(Print(), false, false);
	Shutter = 0;
	StoryWorld::Cue(&Life, TEXT("shutter"));
}

void FLifeFamily::Finish()
{
	if (!bActive) return;
	bActive = false;
	UAusterityEvents::Send(&Life, TEXT("family"), TEXT("photograph"), 0);
	if (Father.IsValid()) Father->Destroy();
	PlaceCar(Car.Get(), Parked);
	if (IAusterityPersistent* Body = Cast<IAusterityPersistent>(Car.Get()); Body && Dents.IsValid()) Body->LoadState(*Dents);
	Dents.Reset();
	UWorld* World = Life.GetWorld();
	if (APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr)
		if (APawn* Pawn = StoryWorld::Player(&Life)) Controller->SetViewTarget(Pawn);
	if (Lens.IsValid()) Lens->Destroy();
	if (UAusterityState* State = UAusterityState::Get(&Life)) State->bPlayerLocked = false;
	Hang();
}

void FLifeFamily::Keys()
{
	const APlayerController* Controller = Life.GetWorld()->GetFirstPlayerController();
	if (!Controller || Time < 0.3) return;
	const auto Pressed = [Controller](std::initializer_list<FKey> Any) {
		for (const FKey& Key : Any)
			if (Controller->WasInputKeyJustPressed(Key)) return true;
		return false;
	};
	if (Pressed({ EKeys::E, EKeys::X, EKeys::Gamepad_FaceButton_Right })) return Finish();
	if (Pressed({ EKeys::R, EKeys::Gamepad_FaceButton_Top })) return Replay();
	if (Pressed({ EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom })) return IsReady() ? Expose() : Skip();
	if (Pressed({ EKeys::F, EKeys::Gamepad_FaceButton_Left })) Load();
	if (Pressed({ EKeys::Left, EKeys::A, EKeys::Gamepad_DPad_Left })) Turn(-1);
	if (Pressed({ EKeys::Right, EKeys::D, EKeys::Gamepad_DPad_Right })) Turn(1);
}

void FLifeFamily::Look()
{
	if (!Lens.IsValid()) return;
	const FMark Mark = Track(Time, Pose);
	const FVector Eye = AusterityAxes::FromRef(Mark.Eye), At = AusterityAxes::FromRef(Mark.At);
	Lens->SetActorLocationAndRotation(Eye, (At - Eye).Rotation());
	UCameraComponent* Camera = Lens->GetCameraComponent();
	// The original gives the vertical angle for a frame of 16 by 9.
	Camera->SetFieldOfView(FMath::RadiansToDegrees(2 * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(Mark.Field) / 2) * 16 / 9)));
	FPostProcessSettings& Look = Camera->PostProcessSettings;
	Look.bOverride_ColorSaturation = Look.bOverride_ColorContrast = true;
	Look.ColorSaturation = Film == 1 ? FVector4(0, 0, 0, 1) : FVector4(1, 1, 1, Film == 2 ? 1.22 : 1);
	Look.ColorContrast = FVector4(1, 1, 1, Film == 0 ? 1 : 1.12);
	Look.bOverride_DepthOfFieldFocalDistance = Look.bOverride_DepthOfFieldFstop = true;
	Look.DepthOfFieldFocalDistance = FVector::Dist(Eye, At);
	Look.DepthOfFieldFstop = 4;

	// Both turn to the lens for the picture.
	const double Turned = Ease(Time, 15.8, 18.56);
	const auto Face = [&](AActor* Who, double From) {
		if (!Who) return;
		const double To = (Eye - Who->GetActorLocation()).Rotation().Yaw, Start = AusterityAxes::YawFromRef(From);
		Who->SetActorRotation(FRotator(0, Start + FMath::FindDeltaAngleDegrees(Start, To) * Turned, 0));
	};
	Face(Father.Get(), 0.844);
	Face(StoryWorld::Player(&Life), -1.553);
}

void FLifeFamily::Tick(double Seconds)
{
	if (!bActive)
	{
		if (AActor* Vehicle = UAusterityState::Get(&Life)->PlayerVehicle.Get()) Driven = Vehicle;
		return;
	}
	if (!Car.IsValid()) return Finish();
	Time += Seconds;
	Look();
	if (Said < UE_ARRAY_COUNT(Captions) && Time >= Captions[Said].Start)
	{
		const FCaption& Caption = Captions[Said++];
		if (Time < Caption.End)
		{
			FAusterityLine Line;
			Line.Speaker = TEXT("Tata");
			Line.Text = Caption.Text;
			Line.English = Caption.English;
			Line.Duration = Caption.End - Caption.Start;
			Line.Priority = 100;
			// The scene's own recording speaks, so no actor does.
			UAusterityState::Get(&Life)->Say(Line);
			if (IAusterityPerson* Dad = Cast<IAusterityPerson>(Father.Get())) Dad->PlayGesture(Said == 3 ? TEXT("greet") : TEXT("talk"), Line.Duration);
		}
	}
	if (Shutter >= 0)
	{
		Shutter += Seconds;
		if (HasPrint())
		{
			Shutter = -1;
			UAusterityEvents::Send(&Life, TEXT("photo.print"), TEXT("familie"), bKept ? 0 : 1);
			bKept = true;
			StoryWorld::Toast(&Life, TEXT("Tata și cu mine   /   Framed at No. 16"), 4);
		}
		else if (Shutter > 5)
		{
			Shutter = -1;
			StoryWorld::Toast(&Life, TEXT("Could not make the print. Try the shutter again."), 4);
		}
	}
	Keys();
}

TOptional<FAusterityObjective> FLifeFamily::Status() const
{
	FAusterityObjective Card;
	Card.Act = TEXT("Familia Bolojănescu   /   Satul Nou");
	Card.Id = TEXT("father");
	if (bActive)
	{
		Card.Title = TEXT("Tata și cu mine");
		Card.Hint = !IsReady() ? FString(TEXT("Space   Skip to photograph   ·   X   Leave"))
			: FString::Printf(TEXT("←  %s  →   ·   F   %s   ·   Space   Take photo   ·   R   Replay   ·   E   Leave"), Poses[Pose], Films[Film]);
		return Card;
	}
	if (!IsNearby()) return {};
	const bool bDone = HasPrint();
	Card.Title = bDone ? TEXT("Tata și cu mine") : TEXT("S-o vadă și tata");
	Card.Hint = bDone ? TEXT("One print above the radio, one at home beside the telephone.") : TEXT("Stop and press E to meet Dad at the gate.");
	return Card;
}

void FLifeFamily::TakeDown()
{
	for (const TWeakObjectPtr<AActor>& Frame : Frames)
		if (Frame.IsValid()) Frame->Destroy();
	Frames.Reset();
}

void FLifeFamily::Hang()
{
	TakeDown();
	if (!HasPrint()) return;
	UTexture2D* Picture = FImageUtils::ImportFileAsTexture2D(Print());
	UMaterialInterface* Paper = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineMaterials/Widget3DPassThrough_Opaque.Widget3DPassThrough_Opaque"));
	if (!Picture || !Paper) return;
	using EShape = AAusterityStoryProp::EShape;
	const auto Put = [&](const FVector& Ref, float Yaw, double Width) {
		AAusterityStoryProp* Frame = Life.GetWorld()->SpawnActor<AAusterityStoryProp>(AusterityAxes::FromRef(Ref), FRotator(0, Yaw, 0));
		if (!Frame) return;
		const double Height = Width * Picture->GetSizeY() / FMath::Max(1, Picture->GetSizeX());
		// The room is in front, +X.
		Frame->Part(EShape::Box, FVector(0.6, 0, 0), FVector(1.2, Width + 5, Height + 5), FLinearColor(0.12f, 0.05f, 0.02f));
		Frame->Part(EShape::Box, FVector(1.25, 0, 0), FVector(0.2, Width + 1.6, Height + 1.6), FLinearColor(0.75f, 0.71f, 0.6f));
		UStaticMeshComponent* Page = Frame->Part(EShape::Box, FVector::ZeroVector, FVector(100), FLinearColor::White);
		// The engine's plane lies flat with its top towards -X. Stand it up against the wall.
		Page->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")));
		Page->SetRelativeTransform(FTransform(FRotationMatrix::MakeFromXY(FVector(0, 0, -1), FVector(0, 1, 0)).Rotator(), FVector(1.45, 0, 0), FVector(Height / 100, Width / 100, 1)));
		UMaterialInstanceDynamic* Ink = UMaterialInstanceDynamic::Create(Paper, Page);
		Ink->SetTextureParameterValue(TEXT("SlateUI"), Picture);
		Ink->SetVectorParameterValue(TEXT("TintColorAndOpacity"), FLinearColor(0.34f, 0.32f, 0.29f, 1));
		Ink->SetScalarParameterValue(TEXT("OpacityFromTexture"), 0);
		Page->SetMaterial(0, Ink);
		Frames.Add(Frame);
	};
	Put(FVector(593.3, 1.5, -0.288), 180, 26);
	Put(FVector(591.05, 1.98, 6.6), 90, 34);
}
