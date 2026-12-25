#include "PeopleStage.h"

#include "AusterityBody.h"
#include "AusterityLog.h"
#include "AusterityPerson.h"
#include "AusterityPlayer.h"
#include "AusterityState.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMeshActor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(PeopleStage)

namespace
{
	FString Scene()
	{
		FString Name;
		FParse::Value(FCommandLine::Get(), TEXT("PeopleStage="), Name);
		return Name;
	}
}

bool UPeopleStage::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return !Scene().IsEmpty() && World && World->IsGameWorld();
}

AAusterityPlayer* UPeopleStage::Player() const { return Cast<AAusterityPlayer>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0)); }

void UPeopleStage::Then(TFunction<void()> Do, float Wait, const FString& Picture) { Steps.Add({MoveTemp(Do), Wait, Picture}); }

void UPeopleStage::Check(bool bGood, const TCHAR* What)
{
	UE_LOG(LogAusterity, Display, TEXT("[stage] %s %s"), bGood ? TEXT("ok  ") : TEXT("FAIL"), What);
	Fails += !bGood;
}

void UPeopleStage::Box(const FVector& Where, const FVector& Size, float Shade, float Yaw)
{
	AStaticMeshActor* Made = GetWorld()->SpawnActor<AStaticMeshActor>(Where + FVector(0, 0, Size.Z / 2), FRotator(0, Yaw, 0));
	Made->SetMobility(EComponentMobility::Movable);
	UStaticMeshComponent* Mesh = Made->GetStaticMeshComponent();
	Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Made->SetActorScale3D(Size / 100);
	Mesh->SetCollisionProfileName(TEXT("BlockAll"));
	if (UMaterialInstanceDynamic* Paint = Mesh->CreateDynamicMaterialInstance(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"))))
		Paint->SetVectorParameterValue(TEXT("Color"), FLinearColor(Shade, Shade * 0.98f, Shade * 0.95f));
	Set.Add(Made);
}

AAusterityPerson* UPeopleStage::Person(FName Id, const FVector& Where, float Yaw)
{
	const FTransform Place(FRotator(0, Yaw, 0), Where);
	AAusterityPerson* Made = GetWorld()->SpawnActorDeferred<AAusterityPerson>(AAusterityPerson::StaticClass(), Place, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	Made->Person = Id;
	Made->FinishSpawning(Place);
	Set.Add(Made);
	return Made;
}

void UPeopleStage::Look(const FVector& From, const FVector& To, float Field)
{
	ACameraActor* Camera = Cast<ACameraActor>(Lens);
	Camera->SetActorLocationAndRotation(From, (To - From).Rotation());
	Camera->GetCameraComponent()->SetFieldOfView(Field);
	Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
	GetWorld()->GetFirstPlayerController()->SetViewTarget(Camera);
}

void UPeopleStage::Play() { GetWorld()->GetFirstPlayerController()->SetViewTarget(Player()); }

void UPeopleStage::Clear()
{
	for (AActor* Thing : Set)
		if (AAusterityPerson* Gone = Cast<AAusterityPerson>(Thing)) Gone->Destroy();
	Set.RemoveAll([](const AActor* Thing) { return !IsValid(Thing); });
}

void UPeopleStage::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	ADirectionalLight* Sun = World.SpawnActor<ADirectionalLight>(FVector(0, 0, 900), FRotator(-34, 148, 0));
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->GetComponent()->SetIntensity(6);
	Sun->GetComponent()->SetLightColor(FLinearColor(1, 0.93f, 0.84f));
	AActor* Air = World.SpawnActor<AActor>();
	USkyAtmosphereComponent* Atmosphere = NewObject<USkyAtmosphereComponent>(Air);
	Air->SetRootComponent(Atmosphere);
	Atmosphere->RegisterComponent();
	ASkyLight* Sky = World.SpawnActor<ASkyLight>();
	Sky->GetLightComponent()->SetMobility(EComponentMobility::Movable);
	Sky->GetLightComponent()->SetRealTimeCapture(true);
	Sky->GetLightComponent()->SetIntensity(1.3f);
	Lens = World.SpawnActor<ACameraActor>();
	Box(FVector(0, 0, -20), FVector(9000, 9000, 20), 0.22f);
	const FString Name = Scene();
	const bool bAll = Name == TEXT("all");
	if (bAll || Name.Contains(TEXT("lineup"))) Lineup();
	if (bAll || Name.Contains(TEXT("faces"))) Faces();
	if (bAll || Name.Contains(TEXT("moves"))) Moves();
	if (bAll || Name.Contains(TEXT("player"))) OnFoot();
	if (bAll || Name.Contains(TEXT("fight"))) Brawl();
}

void UPeopleStage::Lineup()
{
	Then([this] {
		int32 I = 0;
		for (const FAusterityCastMember& M : FAusterityCastMember::All())
		{
			Person(M.Id, FVector(I % 2 ? 90 : 0, (I - 8.5f) * 62, 0), 180);
			++I;
		}
		Look(FVector(-900, 0, 150), FVector(0, 0, 95), 62);
	}, 2.5f, TEXT("lineup"));
	Then([this] { Look(FVector(-420, -330, 150), FVector(30, -330, 105), 50); }, 0.6f, TEXT("lineup-left"));
	Then([this] { Look(FVector(-420, 60, 150), FVector(30, 60, 105), 50); }, 0.6f, TEXT("lineup-middle"));
	Then([this] { Look(FVector(-420, 400, 150), FVector(30, 400, 105), 50); }, 0.6f, TEXT("lineup-right"));
	Then([this] { Clear(); });
}

void UPeopleStage::Faces()
{
	FString Only;
	FParse::Value(FCommandLine::Get(), TEXT("Who="), Only);
	for (const FAusterityCastMember& M : FAusterityCastMember::All())
	{
		if (!Only.IsEmpty() && !Only.Contains(M.Id.ToString())) continue;
		const FName Id = M.Id;
		Then([this, Id] {
			AAusterityPerson* Who = Person(Id, FVector::ZeroVector, 180);
			Who->LookAt(Lens);
			const float Eye = 168 * Who->Body()->Scale();
			Look(FVector(-92, -16, Eye - 1), FVector(-8, 0, Eye - 3), 27);
		}, 1.8f, FString::Printf(TEXT("face-%s"), *Id.ToString()));
		Then([this] { Clear(); });
	}
}

void UPeopleStage::Moves()
{
	static const TCHAR* const Shown[] = {TEXT("walk"), TEXT("run"), TEXT("sprint"), TEXT("crouch_walk"), TEXT("jab"), TEXT("cross"), TEXT("kick"), TEXT("overhand"), TEXT("guard"), TEXT("aim"), TEXT("knock_pipe"), TEXT("hand_over"),
		TEXT("turn_valve"), TEXT("console"), TEXT("sit"), TEXT("drive"), TEXT("talk"), TEXT("salute"), TEXT("whistle"), TEXT("rail"), TEXT("phone"), TEXT("cold_wait"), TEXT("stairs_up"), TEXT("carry_idle")};
	Then([this] {
		int32 I = 0;
		for (const TCHAR* Name : Shown)
		{
			AAusterityPerson* Who = Person(I % 2 ? TEXT("mara") : TEXT("ilie"), FVector(I / 8 * 260, (I % 8 - 3.5f) * 135, 0), 215);
			const FAusterityMove* Move = FAusterityMoves::Get().Find(Name, false);
			FAusterityPlay How;
			How.In = 0;
			How.bHold = true;
			How.Rate = 0;
			How.Start = Move ? Move->Duration * 0.45f : 0;
			Who->Body()->Play(Name, How);
			++I;
		}
		Look(FVector(-880, 0, 330), FVector(180, 0, 60), 62);
	}, 2, TEXT("moves"));
	Then([this] { Clear(); });
}

void UPeopleStage::OnFoot()
{
	const auto Us = [this] { return Player(); };
	Then([this, Us] {
		// A kerb, six steps, a low wall, a high wall and a low room.
		Box(FVector(900, 0, 0), FVector(300, 600, 14), 0.4f);
		for (int32 I = 0; I < 6; ++I) Box(FVector(1300 + I * 30, 500, 0), FVector(30, 300, 17 * (I + 1)), 0.45f);
		Box(FVector(1700, 500, 0), FVector(440, 300, 102), 0.45f);
		Box(FVector(600, -600, 0), FVector(30, 500, 92), 0.5f);
		Box(FVector(1100, -600, 0), FVector(160, 500, 142), 0.5f);
		Check(Us() != nullptr, TEXT("the game mode spawned the player"));
		if (!Us()) return;
		Us()->PlaceOnFoot(FVector(0, 0, 0), 0);
		Play();
	}, 1.6f, TEXT("player-idle"));
	Then([Us] { if (Us()) Us()->Move(FVector2D(0, 1), false); }, 1.1f, TEXT("player-run"));
	Then([this, Us] { if (Us()) Check(Us()->GetVelocity().Size2D() > 380 && Us()->GetVelocity().Size2D() < 430, TEXT("runs at 4.1 m/s")); });
	Then([Us] { if (Us()) { Us()->PlaceOnFoot(FVector(-1500, 0, 0), 0); Us()->Move(FVector2D(0, 1), true); } }, 1.3f, TEXT("player-sprint"));
	Then([this, Us] { if (Us()) Check(Us()->GetVelocity().Size2D() > 700, TEXT("sprints at 7.4 m/s")); });
	Then([this, Us] { if (Us()) { Us()->Move(FVector2D::ZeroVector, false); Us()->PlaceOnFoot(FVector(1150, 500, 0), 0); Us()->Move(FVector2D(0, 1), false);
		Look(FVector(1400, 20, 190), FVector(1370, 500, 110), 60); } }, 0.62f, TEXT("player-stairs"));
	Then([this, Us] { if (Us()) { Us()->Move(FVector2D::ZeroVector, false); } }, 1.0f);
	Then([this, Us] { if (Us()) Check(Us()->GetActorLocation().Z > 180, TEXT("climbed the steps")); });
	Then([this, Us] { if (Us()) { Us()->PlaceOnFoot(FVector(530, -600, 0), 0); Us()->Move(FVector2D(0, 1), false); Look(FVector(560, -1020, 150), FVector(620, -600, 90), 62); Us()->Leap(); } }, 0.34f, TEXT("player-vault"));
	Then([Us] { if (Us()) Us()->Move(FVector2D::ZeroVector, false); }, 0.9f);
	Then([this, Us] { if (Us()) Check(Us()->GetActorLocation().X > 640 && Us()->GetActorLocation().Z < 110, TEXT("vaulted the low wall")); });
	Then([this, Us] { if (Us()) { Us()->PlaceOnFoot(FVector(975, -600, 0), 0); Us()->Move(FVector2D(0, 1), false); Look(FVector(980, -1080, 170), FVector(1060, -600, 130), 62); Us()->Leap(); } }, 0.7f, TEXT("player-climb"));
	Then([Us] { if (Us()) Us()->Move(FVector2D::ZeroVector, false); }, 1.2f);
	Then([this, Us] { if (Us()) Check(Us()->GetActorLocation().Z > 220, TEXT("climbed the high wall")); });
	Then([this, Us] { if (Us()) { Us()->PlaceOnFoot(FVector(0, 0, 0), 0); Us()->SetFirstPerson(true); Play(); if (AController* Hands = Us()->GetController()) Hands->SetControlRotation(FRotator(-42, 0, 0)); } }, 0.8f, TEXT("player-first"));
	Then([Us] { if (Us()) { Us()->Move(FVector2D(0, 1), false); if (AController* Hands = Us()->GetController()) Hands->SetControlRotation(FRotator(-8, 0, 0)); } }, 0.8f, TEXT("player-first-run"));
	Then([Us] { if (Us()) { Us()->Move(FVector2D::ZeroVector, false); Us()->SetFirstPerson(false); } });
}

void UPeopleStage::Brawl()
{
	const auto Us = [this] { return Player(); };
	static TWeakObjectPtr<AAusterityPerson> Them;
	Then([this, Us] {
		if (!Us()) return;
		Us()->PlaceOnFoot(FVector(0, 1500, 0), 0);
		Them = Person(TEXT("militia"), FVector(230, 1500, 0), 180);
		Look(FVector(120, 1130, 150), FVector(120, 1500, 105), 62);
	}, 0.8f);
	Then([Us] { if (Us()) Us()->Strike(false); }, 0.17f, TEXT("fight-jab"));
	Then([] {}, 0.24f);
	Then([Us] { if (Us()) Us()->Strike(false); }, 0.17f, TEXT("fight-cross"));
	Then([] {}, 0.24f);
	Then([Us] { if (Us()) Us()->Strike(false); }, 0.24f, TEXT("fight-kick"));
	Then([this, Us] { if (Us()) Check(Us()->Blows >= 2 && Them.IsValid() && Them->Health() < 30, TEXT("three blows land and hurt")); }, 0.6f);
	Then([Us] { if (Us()) Us()->Strike(true); }, 0.31f, TEXT("fight-heavy"));
	Then([] {}, 1.4f, TEXT("fight-down"));
	Then([this] { Check(Them.IsValid() && Them->IsDown(), TEXT("the officer stays down")); if (Them.IsValid()) Them->Destroy(); });
	// A guard raised just before the blow turns it aside.
	Then([this, Us] { if (Us()) { Them = Person(TEXT("militia"), Us()->GetActorLocation() + FVector(120, 0, -90), 180); Us()->PlaceOnFoot(Us()->GetActorLocation() - FVector(0, 0, 90), 0); } }, 0.5f);
	Then([this, Us] { if (Us() && Them.IsValid()) { Them->PlayGesture(TEXT("punch"), 0.7f); } }, 0.25f);
	Then([Us] { if (Us()) Us()->Guard(true); }, 0.1f);
	Then([this, Us] {
		if (!Us() || !Them.IsValid()) return;
		const float Was = Us()->Health();
		Us()->Hurt(16, FVector(-1, 0, 0), Them.Get());
		Check(Us()->Health() == Was && Us()->Fighting().IsGuarding(), TEXT("a timely guard parries"));
	}, 0.12f, TEXT("fight-parry"));
	Then([this, Us] {
		if (!Us() || !Them.IsValid()) return;
		const float Was = Us()->Health();
		Us()->Hurt(16, FVector(-1, 0, 0), Them.Get());
		Check(FMath::IsNearlyEqual(Us()->Health(), Was - 3, 0.6f), TEXT("a held guard blocks most of it"));
		Us()->Guard(false);
	}, 0.8f);
	for (const TPair<EAusterityWeapon, const TCHAR*> Each : {TPair<EAusterityWeapon, const TCHAR*>(EAusterityWeapon::Pulse, TEXT("fight-pulse")), {EAusterityWeapon::Scatter, TEXT("fight-scatter")}, {EAusterityWeapon::Arc, TEXT("fight-arc")}, {EAusterityWeapon::Signal, TEXT("fight-signal")}})
	{
		Then([this, Us, Each] {
			if (!Us()) return;
			if (Them.IsValid()) Them->Destroy();
			Us()->PlaceOnFoot(FVector(0, 1500, 0), 0);
			Us()->Draw(Each.Key);
			Us()->Aim(true);
			Them = Person(TEXT("militia"), FVector(560, 1500, 0), 180);
			if (AController* Hands = Us()->GetController()) Hands->SetControlRotation(FRotator(Each.Key == EAusterityWeapon::Signal ? 38 : -2, 3, 0));
			Play();
		}, 0.9f);
		Then([Us] { if (Us()) Us()->Trigger(true); }, 0.04f, Each.Value);
		Then([Us] { if (Us()) { Us()->Trigger(false); Us()->Aim(false); } }, 0.5f);
	}
	Then([this, Us] { if (Us()) { Us()->Draw(EAusterityWeapon::Spanner); Look(FVector(120, 1130, 150), FVector(120, 1500, 105), 62); if (Them.IsValid()) Them->Destroy(); Them = Person(TEXT("militia"), FVector(180, 1500, 0), 180); } }, 0.6f);
	Then([Us] { if (Us()) Us()->Strike(true); }, 0.36f, TEXT("fight-spanner"));
	Then([this, Us] { if (Us()) { Us()->Hurt(200, FVector(-1, 0, 0), nullptr); Check(Us()->IsDown(), TEXT("goes down at nothing left")); } }, 1.2f, TEXT("fight-fallen"));
	Then([] {}, 1.6f);
	Then([this, Us] { if (Us()) Check(!Us()->IsDown() && Us()->Health() > 99, TEXT("gets up again")); Clear(); });
}

void UPeopleStage::Tick(float Dt)
{
	Super::Tick(Dt);
	if (Steps.IsEmpty()) return;
	if (At < 0)
	{
		// The first frames compile shaders.
		if ((Left -= Dt) > 0) return;
		At = 0;
		Steps[0].Do();
		Left = Steps[0].Wait;
		return;
	}
	if (At >= Steps.Num())
	{
		if ((Left -= Dt) < 0)
		{
			UE_LOG(LogAusterity, Display, TEXT("[stage] finished with %d failures"), Fails);
			FPlatformMisc::RequestExit(false);
			Left = 99;
		}
		return;
	}
	if ((Left -= Dt) > 0) return;
	if (!Steps[At].Picture.IsEmpty())
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("People") / Steps[At].Picture + TEXT(".png"), false, false);
	if (++At < Steps.Num())
	{
		// The picture is taken at the end of this frame, so the next scene waits for the next one.
		const int32 Now = At;
		GetWorld()->GetTimerManager().SetTimerForNextTick([this, Now] { Steps[Now].Do(); });
		Left = Steps[At].Wait + 0.02f;
	}
	else Left = 1;
}
