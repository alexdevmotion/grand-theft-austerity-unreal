#if WITH_DEV_AUTOMATION_TESTS

#include "AusterityBody.h"
#include "AusterityEvents.h"
#include "AusterityPerson.h"
#include "AusterityPlayer.h"
#include "AssetCompilingManager.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "ImageUtils.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RenderingThread.h"
#include "TextureResource.h"

namespace
{
	constexpr EAutomationTestFlags YardFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;
	constexpr float YardFrame = 1.f / 60;

	/** A bare yard with Ilie in it. */
	struct FYard
	{
		UGameInstance* Instance = nullptr;
		UWorld* World = nullptr;
		AAusterityPlayer* Ilie = nullptr;
		APlayerController* Hands = nullptr;
		TSet<FName> Feats;

		FYard()
		{
			Instance = NewObject<UGameInstance>(GEngine);
			Instance->AddToRoot();
			Instance->InitializeStandalone(TEXT("PeopleTestWorld"));
			World = Instance->GetWorld();
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			World->GetWorldSettings()->NotifyBeginPlay();
			Box(FVector(0, 0, -100), FVector(20000, 20000, 100));
			UAusterityEvents::Get(World)->On(TEXT("feat")).AddLambda([this](const FAusterityEvent& Event) { Feats.Add(Event.Id); });
			FActorSpawnParameters Always;
			Always.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Ilie = World->SpawnActor<AAusterityPlayer>(FVector(0, 0, 95), FRotator::ZeroRotator, Always);
			Hands = World->SpawnActor<APlayerController>();
			// Nobody sits at this controller. Without this his feet wait for a player on another machine.
			Hands->SetAsLocalPlayerController();
			Hands->Possess(Ilie);
			Hands->SetViewTarget(Ilie);
			// There is no screen here, and shots start from the camera.
			if (Hands->PlayerCameraManager) Hands->PlayerCameraManager->bUseClientSideCameraUpdates = false;
			Put(FVector::ZeroVector);
		}
		~FYard()
		{
			World->EndPlay(EEndPlayReason::Quit);
			Instance->Shutdown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
			Instance->RemoveFromRoot();
		}
		/** Foot is the middle of its underside. */
		void Box(const FVector& Foot, const FVector& Size)
		{
			AStaticMeshActor* Made = World->SpawnActor<AStaticMeshActor>(Foot + FVector(0, 0, Size.Z / 2), FRotator::ZeroRotator);
			UStaticMeshComponent* Mesh = Made->GetStaticMeshComponent();
			Mesh->SetMobility(EComponentMobility::Movable);
			Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Made->SetActorScale3D(Size / 100);
			Mesh->SetCollisionProfileName(TEXT("BlockAll"));
		}
		AAusterityPerson* Officer(const FVector& Feet) { return Somebody(TEXT("militia"), Feet); }
		AAusterityPerson* Somebody(FName Id, const FVector& Feet)
		{
			const FTransform Place(FRotator(0, 180, 0), Feet);
			AAusterityPerson* Made = World->SpawnActorDeferred<AAusterityPerson>(AAusterityPerson::StaticClass(), Place, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			Made->Person = Id;
			Made->FinishSpawning(Place);
			return Made;
		}
		void Tick(float Seconds)
		{
			for (float Gone = 0; Gone < Seconds; Gone += YardFrame)
			{
				World->Tick(LEVELTICK_All, YardFrame);
				// Tick functions run once per engine frame.
				++GFrameCounter;
			}
		}
		void Put(const FVector& Feet)
		{
			Ilie->Move(FVector2D::ZeroVector, false);
			Ilie->PlaceOnFoot(Feet, 0);
			Hands->SetControlRotation(FRotator(-2, 0, 0));
			Tick(0.4f);
		}
		void Go(float Seconds, bool bRun = false)
		{
			Ilie->Move(FVector2D(0, 1), bRun);
			Tick(Seconds);
		}
		FString Wears() const
		{
			const USkeletalMesh* Mesh = Ilie->Body()->GetSkeletalMeshAsset();
			return Mesh ? Mesh->GetName() : FString();
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPeopleWalkTest, "Austerity.People.Walk", YardFlags)
bool FPeopleWalkTest::RunTest(const FString&)
{
	FYard Yard;
	AAusterityPlayer& Ilie = *Yard.Ilie;
	Yard.Go(1.2f);
	TestTrue(FString::Printf(TEXT("Runs at 4.1 m/s, not %.2f"), Ilie.GetVelocity().Size2D() / 100), FMath::IsNearlyEqual(Ilie.GetVelocity().Size2D(), 410, 25));
	Yard.Put(FVector(-3000, 0, 0));
	Yard.Go(1.4f, true);
	TestTrue(FString::Printf(TEXT("Sprints at 7.4 m/s, not %.2f"), Ilie.GetVelocity().Size2D() / 100), FMath::IsNearlyEqual(Ilie.GetVelocity().Size2D(), 740, 40));
	// Six steps of 17 cm.
	for (int32 I = 0; I < 6; ++I) Yard.Box(FVector(1300 + I * 30, 500, 0), FVector(30, 300, 17 * (I + 1)));
	Yard.Box(FVector(1700, 500, 0), FVector(440, 300, 102));
	Yard.Put(FVector(1150, 500, 0));
	Yard.Go(1);
	Yard.Ilie->Move(FVector2D::ZeroVector, false);
	Yard.Tick(0.6f);
	TestTrue(FString::Printf(TEXT("Climbs the steps, up to %.0f cm"), Ilie.GetActorLocation().Z), Ilie.GetActorLocation().Z > 180);
	// A low wall to get over and a high one to get onto.
	Yard.Box(FVector(600, -600, 0), FVector(30, 500, 92));
	Yard.Put(FVector(530, -600, 0));
	Yard.Ilie->Move(FVector2D(0, 1), false);
	TestTrue(TEXT("Leaps at the low wall"), Ilie.Leap());
	Yard.Tick(1.1f);
	Ilie.Move(FVector2D::ZeroVector, false);
	Yard.Tick(0.4f);
	TestTrue(FString::Printf(TEXT("Lands behind it, at %s"), *Ilie.GetActorLocation().ToCompactString()), Ilie.GetActorLocation().X > 640 && Ilie.GetActorLocation().Z < 110);
	Yard.Box(FVector(1100, -1600, 0), FVector(160, 500, 142));
	Yard.Put(FVector(975, -1600, 0));
	Ilie.Move(FVector2D(0, 1), false);
	Ilie.Leap();
	Yard.Tick(0.7f);
	Ilie.Move(FVector2D::ZeroVector, false);
	Yard.Tick(1.2f);
	TestTrue(FString::Printf(TEXT("Stands on the high wall, at %s"), *Ilie.GetActorLocation().ToCompactString()), Ilie.GetActorLocation().Z > 220);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPeopleBlowsTest, "Austerity.People.Blows", YardFlags)
bool FPeopleBlowsTest::RunTest(const FString&)
{
	FYard Yard;
	AAusterityPlayer& Ilie = *Yard.Ilie;
	AAusterityPerson* Them = Yard.Officer(FVector(150, 0, 0));
	Yard.Tick(0.5f);
	for (int32 I = 0; I < 3; ++I)
	{
		Ilie.Strike(false);
		Yard.Tick(0.42f);
	}
	Yard.Tick(0.4f);
	TestTrue(FString::Printf(TEXT("Three blows land, %d of them, and leave %.0f"), Ilie.Blows, Them->Health()), Ilie.Blows >= 3 && Them->Health() < 40);
	TestTrue(TEXT("The medals hear of the combination"), Yard.Feats.Contains(TEXT("combo")));
	Them->Destroy();

	Yard.Put(FVector::ZeroVector);
	Them = Yard.Officer(FVector(140, 0, 0));
	Yard.Tick(0.4f);
	const float Was = Ilie.Health();
	Ilie.Guard(true);
	Yard.Tick(0.1f);
	Ilie.Hurt(16, FVector(-1, 0, 0), Them);
	TestTrue(TEXT("A timely guard parries"), Ilie.Health() == Was);
	TestTrue(TEXT("The medals hear of the parry"), Yard.Feats.Contains(TEXT("parry")));
	Ilie.Guard(false);
	Them->Destroy();

	for (const TPair<EAusterityWeapon, FName>& Each : {TPair<EAusterityWeapon, FName>(EAusterityWeapon::Pulse, TEXT("pulse")), {EAusterityWeapon::Scatter, TEXT("scatter")}, {EAusterityWeapon::Arc, TEXT("arc")}})
	{
		Yard.Put(FVector::ZeroVector);
		Them = Yard.Officer(FVector(560, 0, 0));
		Ilie.Draw(Each.Key);
		Ilie.Aim(true);
		Yard.Tick(0.8f);
		// Puts the crosshair on his chest. The camera looks over the shoulder and moves with every turn.
		for (int32 I = 0; I < 30; ++I)
		{
			Yard.Hands->SetControlRotation((Them->GetActorLocation() + FVector(0, 0, 25) - Yard.Hands->PlayerCameraManager->GetCameraLocation()).Rotation());
			Yard.Tick(YardFrame);
		}
		const float Before = Them->Health();
		Ilie.Trigger(true);
		Yard.Tick(0.1f);
		Ilie.Trigger(false);
		Ilie.Aim(false);
		Yard.Tick(0.3f);
		TestTrue(FString::Printf(TEXT("%s reaches the officer from %s towards %s"), *Each.Value.ToString(), *Yard.Hands->PlayerCameraManager->GetCameraLocation().ToCompactString(), *Yard.Hands->GetControlRotation().ToCompactString()), Them->Health() < Before || Them->IsDown());
		TestTrue(FString::Printf(TEXT("The medals hear of %s"), *Each.Value.ToString()), Yard.Feats.Contains(Each.Value));
		Them->Destroy();
	}

	Ilie.Hurt(500, FVector(-1, 0, 0), nullptr);
	TestTrue(TEXT("Goes down at nothing left"), Ilie.IsDown());
	Yard.Tick(4);
	TestTrue(TEXT("and gets up again"), !Ilie.IsDown() && Ilie.Health() > 99);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPeopleCoverTest, "Austerity.People.Cover", YardFlags)
bool FPeopleCoverTest::RunTest(const FString&)
{
	FYard Yard;
	AAusterityPlayer& Ilie = *Yard.Ilie;
	AAusterityPerson* Them = Yard.Officer(FVector(900, 0, 0));
	const auto Shoot = [&] {
		UAusterityEvents::Send(Yard.World, TEXT("action"), TEXT("patrolAim"), 1, Them->GetActorLocation(), Them, &Ilie);
		Yard.Tick(1);
		const float Was = Ilie.Health();
		Ilie.Hurt(10, FVector(-1, 0, 0), Them);
		return Was - Ilie.Health();
	};
	TestTrue(TEXT("A shot in the open hurts"), Shoot() > 0);
	TestFalse(TEXT("and he stays on his feet"), Ilie.IsDucked());
	Yard.Box(FVector(80, 0, 0), FVector(30, 300, 95));
	Yard.Tick(1);
	TestEqual(TEXT("A low wall stops it"), Shoot(), 0.f);
	TestTrue(TEXT("because he ducks"), Ilie.IsDucked());
	const float Head = Ilie.Body()->Joint(TEXT("Head")).Z;
	TestTrue(FString::Printf(TEXT("His head is below its edge or close, at %.0f cm"), Head), Head < 125);
	Yard.Go(0.3f);
	TestFalse(TEXT("He rises to walk"), Ilie.IsDucked());
	Ilie.Move(FVector2D::ZeroVector, false);
	Yard.Tick(5);
	TestFalse(TEXT("and stays up when nobody aims"), Ilie.IsDucked());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPeopleOutfitTest, "Austerity.People.Outfits", YardFlags)
bool FPeopleOutfitTest::RunTest(const FString&)
{
	FYard Yard;
	const auto Put = [&](const TCHAR* Id) { UAusterityEvents::Send(Yard.World, TEXT("player.outfit"), Id, 1); return Yard.Wears(); };
	for (const TCHAR* Id : {TEXT("cojoc"), TEXT("munte"), TEXT("palton"), TEXT("salopeta"), TEXT("trening"), TEXT("tribuna"), TEXT("vacanta")})
	{
		const FString Mesh = FString(TEXT("SK_ilie_")) + Id;
		if (FPackageName::DoesPackageExist(TEXT("/Game/People/Meshes/") + Mesh)) TestEqual(*FString::Printf(TEXT("Puts on %s"), Id), Put(Id), Mesh);
		else AddInfo(FString::Printf(TEXT("%s is not imported here"), *Mesh));
	}
	TestEqual(TEXT("The courier's own clothes"), Put(TEXT("courier")), FString(TEXT("SK_ilie")));
	Yard.Ilie->SetFirstPerson(true);
	Yard.Tick(0.6f);
	UAusterityBody* Body = Yard.Ilie->Body();
	const auto Seen = [Body]
	{
		int32 Shown = 0;
		for (int32 M = 0; M < Body->GetNumMaterials(); ++M)
			if (Body->GetMaterial(M) && Body->GetMaterial(M)->GetName().EndsWith(TEXT("_Hair")))
				for (int32 Detail = 0; Detail < Body->GetNumLODs(); ++Detail) Shown += Body->IsMaterialSectionShown(M, Detail);
		return Shown;
	};
	TestEqual(TEXT("His own hair is out of his sight on every detail level"), Seen(), 0);
	Yard.Ilie->SetFirstPerson(false);
	Yard.Tick(0.2f);
	const int32 Whole = Seen();
	TestTrue(TEXT("Seen from behind he has his hair"), Whole > 0);
	// A car's cockpit borrows his eyes and gives them back.
	UAusterityEvents::Send(Yard.World, TEXT("player.view"), TEXT("seat"), 1);
	TestEqual(TEXT("No head in front of the cockpit camera"), Seen(), 0);
	TestFalse(TEXT("The cockpit does not change his own choice of view"), Yard.Ilie->IsFirstPerson());
	UAusterityEvents::Send(Yard.World, TEXT("player.view"), TEXT("seat"), 0);
	TestEqual(TEXT("The head is back when the camera is outside"), Seen(), Whole);
	TestEqual(TEXT("An unknown outfit changes nothing for the worse"), Put(TEXT("frac")), FString(TEXT("SK_ilie")));
	return true;
}

/** Takes pictures for people to look at. `Tools/ue test Austerity.People.Portraits -Portraits=all`, or some ids of people and `clothes`. Without the argument it does nothing. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPeoplePortraitsTest, "Austerity.People.Portraits", YardFlags)
bool FPeoplePortraitsTest::RunTest(const FString&)
{
	FString Who;
	if (!FParse::Value(FCommandLine::Get(), TEXT("Portraits="), Who, false)) return true;
	FYard Yard;
	UWorld* World = Yard.World;
	Yard.Ilie->PlaceOnFoot(FVector(-3000, 0, 0), 0);
	const auto Lit = [World](AActor* Holder, USceneComponent* Light, const FRotator& Turn) {
		Light->SetMobility(EComponentMobility::Movable);
		Holder->SetRootComponent(Light);
		Light->RegisterComponentWithWorld(World);
		Light->SetWorldRotation(Turn);
	};
	AActor* Day = World->SpawnActor<AActor>();
	UDirectionalLightComponent* Sun = NewObject<UDirectionalLightComponent>(Day);
	Lit(Day, Sun, FRotator(-34, 148, 0));
	Sun->SetIntensity(6);
	Sun->SetLightColor(FLinearColor(1, 0.93f, 0.84f));
	AActor* Air = World->SpawnActor<AActor>();
	Lit(Air, NewObject<USkyAtmosphereComponent>(Air), FRotator::ZeroRotator);
	AActor* Above = World->SpawnActor<AActor>();
	USkyLightComponent* Sky = NewObject<USkyLightComponent>(Above);
	Sky->SetRealTimeCaptureEnabled(true);
	Lit(Above, Sky, FRotator::ZeroRotator);
	Sky->SetIntensity(1.3f);

	UTextureRenderTarget2D* Plate = NewObject<UTextureRenderTarget2D>();
	Plate->AddToRoot();
	Plate->InitCustomFormat(1000, 1000, PF_B8G8R8A8, false);
	AActor* Stand = World->SpawnActor<AActor>();
	USceneCaptureComponent2D* Lens = NewObject<USceneCaptureComponent2D>(Stand);
	Lit(Stand, Lens, FRotator::ZeroRotator);
	Lens->TextureTarget = Plate;
	Lens->CaptureSource = SCS_FinalColorLDR;
	Lens->bCaptureEveryFrame = Lens->bCaptureOnMovement = false;
	Lens->bAlwaysPersistRenderingState = true;
	Lens->ShowFlags.SetTemporalAA(true);
	FPostProcessSettings& Look = Lens->PostProcessSettings;
	Look.bOverride_DynamicGlobalIlluminationMethod = Look.bOverride_ReflectionMethod = true;
	Look.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::Lumen;
	Look.ReflectionMethod = EReflectionMethod::Lumen;

	int32 Taken = 0, Asked = 0;
	const auto Save = [&](const FString& Name) {
		TArray<FColor> Pixels;
		Plate->GameThread_GetRenderTargetResource()->ReadPixels(Pixels);
		for (FColor& Pixel : Pixels) Pixel.A = 255;
		Taken += FImageUtils::SaveImageByExtension(*(FPaths::ProjectSavedDir() / TEXT("People/portrait-") + Name + TEXT(".png")), FImageView(Pixels.GetData(), Plate->SizeX, Plate->SizeY));
	};
	const auto Picture = [&](const FString& Name, const FVector& From, const FVector& To, float Field, float Before) {
		Yard.Tick(Before);
		Lens->SetWorldLocationAndRotation(From, (To - From).Rotation());
		Lens->FOVAngle = Field;
		FAssetCompilingManager::Get().FinishAllCompilation();
		for (int32 I = 0; I < 40; ++I)
		{
			Yard.Tick(YardFrame);
			World->SendAllEndOfFrameUpdates();
			Lens->CaptureScene();
			FlushRenderingCommands();
			if (I == 4) FAssetCompilingManager::Get().FinishAllCompilation();
		}
		Save(Name);
	};
	if (Who == TEXT("all") || Who.Contains(TEXT("eyes")))
	{
		// What he sees of himself: hands perhaps, never his own face.
		Yard.Ilie->PlaceOnFoot(FVector(-3000, 0, 0), 0);
		Yard.Ilie->SetFirstPerson(true);
		for (const bool bRun : {false, true})
		{
			Yard.Hands->SetControlRotation(FRotator(bRun ? -14 : -50, 0, 0));
			Yard.Go(0.8f, bRun);
			if (!bRun) Yard.Ilie->Move(FVector2D::ZeroVector, false);
			for (int32 I = 0; I < 12; ++I)
			{
				Yard.Tick(YardFrame);
				FMinimalViewInfo View;
				Yard.Ilie->CalcCamera(YardFrame, View);
				Lens->SetWorldLocationAndRotation(View.Location, View.Rotation);
				Lens->FOVAngle = View.FOV;
				World->SendAllEndOfFrameUpdates();
				Lens->CaptureScene();
				FlushRenderingCommands();
			}
			Save(bRun ? TEXT("eyes-run") : TEXT("eyes-down"));
			++Asked;
		}
		Yard.Ilie->SetFirstPerson(false);
	}
	const auto Sharp = [](UAusterityBody* Body) { Body->SetForcedLOD(1); Body->SetTextureForceResidentFlag(true); };
	for (const FAusterityCastMember& M : FAusterityCastMember::All())
	{
		if (Who != TEXT("all") && !Who.Contains(M.Id.ToString())) continue;
		AAusterityPerson* Sitter = Yard.Somebody(M.Id, FVector::ZeroVector);
		Sitter->LookAt(Stand);
		Sharp(Sitter->Body());
		const float Eye = 168 * Sitter->Body()->Scale();
		Lens->SetWorldLocation(FVector(-92, -16, Eye - 1));
		Picture(M.Id.ToString(), FVector(-92, -16, Eye - 1), FVector(-8, 0, Eye - 3), 27, 1.2f);
		Picture(M.Id.ToString() + TEXT("-whole"), FVector(-330, -90, 128), FVector(0, 0, 90), 36, 0);
		Asked += 2;
		Sitter->Destroy();
	}
	if (Who == TEXT("all") || Who.Contains(TEXT("clothes")))
		for (const TCHAR* Id : {TEXT("cojoc"), TEXT("munte"), TEXT("palton"), TEXT("salopeta"), TEXT("trening"), TEXT("tribuna"), TEXT("vacanta")})
		{
			if (!FPackageName::DoesPackageExist(FString(TEXT("/Game/People/Meshes/SK_ilie_")) + Id)) continue;
			Yard.Ilie->PlaceOnFoot(FVector::ZeroVector, 180);
			UAusterityEvents::Send(World, TEXT("player.outfit"), Id, 1);
			Sharp(Yard.Ilie->Body());
			Picture(FString(TEXT("outfit-")) + Id, FVector(-330, -90, 128), FVector(0, 0, 90), 36, 0.6f);
			++Asked;
		}
	Plate->RemoveFromRoot();
	TestEqual(TEXT("Pictures written"), Taken, Asked);
	return true;
}

#endif
