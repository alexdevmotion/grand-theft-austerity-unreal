#include "PeopleStage.h"

#include "AusterityBody.h"
#include "AusterityCrowd.h"
#include "AusterityEvents.h"
#include "AusterityLog.h"
#include "AusterityPerson.h"
#include "AusterityPlayer.h"
#include "AusterityState.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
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
#include "DynamicRHI.h"
#include "RenderTimer.h"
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
	if (World.GetMapName().Contains(TEXT("Romania")))
	{
		Lens = World.SpawnActor<ACameraActor>();
		Town();
		return;
	}
	ADirectionalLight* Sun = World.SpawnActor<ADirectionalLight>(FVector(0, 0, 900), FRotator(-34, 148, 0));
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->GetLightComponent()->SetIntensity(6);
	Sun->GetLightComponent()->SetLightColor(FLinearColor(1, 0.93f, 0.84f));
	AActor* Air = World.SpawnActor<AActor>();
	USkyAtmosphereComponent* Atmosphere = NewObject<USkyAtmosphereComponent>(Air);
	Air->SetRootComponent(Atmosphere);
	Atmosphere->RegisterComponent();
	ASkyLight* Sky = World.SpawnActor<ASkyLight>();
	Sky->GetLightComponent()->SetMobility(EComponentMobility::Movable);
	Sky->GetLightComponent()->SetRealTimeCapture(true);
	Sky->GetLightComponent()->SetIntensity(1.3f);
	Lens = World.SpawnActor<ACameraActor>();
	if (IConsoleVariable* Crowd = IConsoleManager::Get().FindConsoleVariable(TEXT("austerity.Crowd"))) Crowd->Set(0);
	Box(FVector(0, 0, -20), FVector(9000, 9000, 20), 0.22f);
	const FString Name = Scene();
	const bool bAll = Name == TEXT("all");
	if (bAll || Name.Contains(TEXT("lineup"))) Lineup();
	if (bAll || Name.Contains(TEXT("faces"))) Faces();
	if (bAll || Name.Contains(TEXT("moves"))) Moves();
	if (bAll || Name.Contains(TEXT("player"))) OnFoot();
	if (bAll || Name.Contains(TEXT("fight"))) Brawl();
	if (bAll || Name.Contains(TEXT("clothes"))) Clothes();
	if (bAll || Name.Contains(TEXT("talk"))) Talk();
	if (bAll || Name.Contains(TEXT("nerves"))) Nerves();
	if (bAll || Name.Contains(TEXT("stairwell"))) Stairwell();
	if (bAll || Name.Contains(TEXT("car"))) Wheels();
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
	static TSet<FName> Feats;
	Then([this] {
		if (UAusterityEvents* Events = UAusterityEvents::Get(this)) Events->On(TEXT("feat")).AddWeakLambda(this, [](const FAusterityEvent& Event) { Feats.Add(Event.Id); });
	});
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
	Then([this] { if (Them.IsValid()) Look(Them->GetActorLocation() + FVector(-160, -420, 60), Them->GetActorLocation() - FVector(0, 0, 50), 60); }, 1.4f, TEXT("fight-down"));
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
		Then([this, Us] { if (Us()) Look(Us()->GetActorLocation() + FVector(150, 330, 40), Us()->GetActorLocation() + FVector(40, 0, 30), 50); }, 0.12f, FString(Each.Value) + TEXT("-side"));
		Then([this] { Play(); }, 0.1f);
		// The crosshair goes on his chest, or over his head with the flare.
		for (int32 I = 0; I < 5; ++I)
			Then([this, Us, Each] {
				const APlayerController* First = GetWorld()->GetFirstPlayerController();
				if (Us() && Us()->GetController() && Them.IsValid() && Each.Key != EAusterityWeapon::Signal)
					Us()->GetController()->SetControlRotation((Them->GetActorLocation() + FVector(0, 0, 25) - First->PlayerCameraManager->GetCameraLocation()).Rotation());
			});
		Then([this, Us] { if (Us()) Us()->Trigger(true); }, 0.09f, Each.Value);
		Then([Us] { if (Us()) { Us()->Trigger(false); Us()->Aim(false); } }, 0.5f);
	}
	Then([this, Us] { if (Us()) { Us()->Draw(EAusterityWeapon::Spanner); Look(FVector(120, 1130, 150), FVector(120, 1500, 105), 62); if (Them.IsValid()) Them->Destroy(); Them = Person(TEXT("militia"), FVector(180, 1500, 0), 180); } }, 0.6f);
	Then([Us] { if (Us()) Us()->Strike(true); }, 0.36f, TEXT("fight-spanner"));
	Then([this, Us] { if (Us()) { Us()->Hurt(200, FVector(-1, 0, 0), nullptr); Check(Us()->IsDown(), TEXT("goes down at nothing left")); } }, 1.2f, TEXT("fight-fallen"));
	Then([] {}, 1.6f);
	Then([this, Us] { if (Us()) Check(!Us()->IsDown() && Us()->Health() > 99, TEXT("gets up again")); Clear(); });
	Then([this] {
		for (const TCHAR* Each : {TEXT("combo"), TEXT("parry"), TEXT("pulse"), TEXT("scatter"), TEXT("arc")})
			Check(Feats.Contains(Each), *FString::Printf(TEXT("the medals hear of %s"), Each));
	});
}

void UPeopleStage::Clothes()
{
	const auto Us = [this] { return Player(); };
	Then([this, Us] {
		if (!Us()) return;
		Us()->Draw(EAusterityWeapon::Fists);
		Us()->PlaceOnFoot(FVector::ZeroVector, 180);
		Look(FVector(-330, -70, 128), FVector(0, 0, 92), 60);
	}, 0.8f);
	for (const TCHAR* Each : {TEXT("cojoc"), TEXT("salopeta"), TEXT("trening"), TEXT("tribuna"), TEXT("palton"), TEXT("vacanta"), TEXT("munte")})
	{
		const FName Id = Each;
		Then([this, Us, Id] {
			UAusterityEvents::Send(this, TEXT("player.outfit"), Id, 1);
			const USkeletalMesh* Mesh = Us() ? Us()->Body()->GetSkeletalMeshAsset() : nullptr;
			Check(Mesh && Mesh->GetName() == TEXT("SK_ilie_") + Id.ToString(), *FString::Printf(TEXT("puts on %s"), *Id.ToString()));
		}, 1.1f, FString::Printf(TEXT("clothes-%s"), Each));
	}
	Then([this, Us] {
		UAusterityEvents::Send(this, TEXT("player.outfit"), TEXT("courier"), 1);
		Check(Us() && Us()->Body()->GetSkeletalMeshAsset()->GetName() == TEXT("SK_ilie"), TEXT("and is a courier again"));
	}, 1.1f, TEXT("clothes-courier"));
}

void UPeopleStage::Talk()
{
	static TWeakObjectPtr<AAusterityPerson> Mara;
	Then([this] {
		Mara = Person(TEXT("mara"), FVector::ZeroVector, 180);
		Mara->LookAt(Lens);
		const float Eye = 168 * Mara->Body()->Scale();
		Look(FVector(-92, -16, Eye - 1), FVector(-8, 0, Eye - 3), 27);
	}, 1.2f);
	Then([this] {
		if (UAusterityState* State = UAusterityState::Get(this)) State->Say(this, TEXT("stage"), TEXT("Mara|Hai, Ilie, că se răcește ciorba și vine iar controlul la contoare."));
	}, 0.35f);
	for (int32 I = 0; I < 4; ++I) Then([] {}, 0.31f, FString::Printf(TEXT("talk-%d"), I));
	Then([this] { Check(Mara.IsValid() && Mara->Body()->IsSpeaking(), TEXT("lips move with a line of the story")); }, 7);
	Then([this] { Check(Mara.IsValid() && !Mara->Body()->IsSpeaking(), TEXT("and stop when it is over")); Clear(); });
}

void UPeopleStage::Nerves()
{
	const auto Us = [this] { return Player(); };
	static TWeakObjectPtr<AAusterityPerson> Them, Far;
	static FVector Was;
	Then([this, Us] {
		if (!Us()) return;
		Us()->Draw(EAusterityWeapon::Fists);
		Us()->PlaceOnFoot(FVector(0, 2600, 0), 0);
		Them = Person(TEXT("vera"), FVector(130, 2600, 0), 0);
		Far = Person(TEXT("anton"), FVector(700, 2900, 0), 0);
		Look(FVector(250, 1950, 210), FVector(300, 2650, 90), 66);
	}, 0.8f);
	Then([Us] { if (Us()) Us()->Strike(false); }, 0.5f, TEXT("nerves-hit"));
	Then([] {}, 1.8f, TEXT("nerves-run"));
	Then([this, Us] {
		if (!Us() || !Them.IsValid() || !Far.IsValid()) return;
		Check(Them->Health() < 100 && Them->IsAfraid(), TEXT("somebody who is hit is afraid"));
		Check(FVector::Dist2D(Them->GetActorLocation(), Us()->GetActorLocation()) > 450, TEXT("and runs"));
		Check(Far->IsAfraid() || FVector::Dist2D(Far->GetActorLocation(), FVector(700, 2900, 0)) > 60, TEXT("a witness is scared too"));
	}, 7);
	// Much later they have calmed down, and still keep away.
	Then([this, Us] {
		if (!Us() || !Them.IsValid()) return;
		Was = Them->GetActorLocation();
		Us()->PlaceOnFoot(FVector(Was.X - 300, Was.Y, 0), 0);
		Them->Hold(TEXT("Bag"));
	}, 1.6f);
	Then([this, Us] {
		if (!Us() || !Them.IsValid()) return;
		Check(FVector::Dist2D(Them->GetActorLocation(), Us()->GetActorLocation()) > 420, TEXT("remembers who did it"));
		Them->Destroy();
		Them = Person(TEXT("doru"), FVector(0, 2600, 0), 90);
		Look(FVector(-650, 2300, 190), FVector(0, 2600, 70), 60);
	}, 0.6f);
	Then([] { if (Them.IsValid()) Them->Bowled(FVector(8, 0, 0), nullptr); }, 0.35f, TEXT("nerves-bowled"));
	Then([this] { Check(Them.IsValid() && Them->IsDown(), TEXT("a car knocks people over")); }, 1.2f, TEXT("nerves-lying"));
	Then([] {}, 9.5f);
	Then([this] { Check(Them.IsValid() && !Them->IsDown(), TEXT("and they get up again")); Clear(); });
}

void UPeopleStage::Stairwell()
{
	// Two flights of eight steps round a wall, 2.5 m wide in all, with 2.6 m above every step.
	const auto Us = [this] { return Player(); };
	const FVector At(-2500, -2500, 0);
	const auto Cramped = [this, Us](const TCHAR* What) {
		const APlayerController* Control = GetWorld()->GetFirstPlayerController();
		if (!Us() || !Control || !Control->PlayerCameraManager) return;
		const FVector Eye = Control->PlayerCameraManager->GetCameraLocation();
		FHitResult Hit;
		FCollisionQueryParams Query(SCENE_QUERY_STAT(StageEye), false, Us());
		const bool bBuried = GetWorld()->OverlapAnyTestByChannel(Eye, FQuat::Identity, ECC_WorldStatic, FCollisionShape::MakeSphere(6), Query);
		const bool bHidden = GetWorld()->LineTraceSingleByChannel(Hit, Eye, Us()->GetActorLocation() + FVector(0, 0, 60), ECC_WorldStatic, Query);
		UE_LOG(LogAusterity, Display, TEXT("[stage] %s: camera %.0f cm away"), What, FVector::Dist(Eye, Us()->GetActorLocation()));
		Check(!bBuried && !bHidden, What);
	};
	Then([this, Us, At] {
		if (!Us()) return;
		const float Wide = 122, Rise = 17, Tread = 29;
		for (int32 I = 0; I < 8; ++I)
		{
			Box(At + FVector(I * Tread, 0, 0), FVector(Tread, Wide, Rise * (I + 1)), 0.4f);
			Box(At + FVector((7 - I) * Tread, Wide + 10, Rise * 9), FVector(Tread, Wide, Rise * (I + 1)), 0.4f);
		}
		Box(At + FVector(8 * Tread + 60, Wide / 2 + 5, 0), FVector(148, Wide * 2 + 10, Rise * 9), 0.4f);
		Box(At + FVector(-90, Wide + 10, Rise * 9), FVector(150, Wide, Rise * 9), 0.4f);
		// Walls all round, the spine between the flights and a roof.
		Box(At + FVector(60, -Wide / 2 - 8, 0), FVector(660, 14, 620), 0.55f);
		Box(At + FVector(60, Wide * 1.5f + 18, 0), FVector(660, 14, 620), 0.55f);
		Box(At + FVector(8 * Tread + 141, Wide / 2 + 5, 0), FVector(14, 270, 620), 0.55f);
		Box(At + FVector(-250, Wide / 2 + 5, 0), FVector(14, 270, 620), 0.55f);
		Box(At + FVector(100, Wide / 2 + 5, 0), FVector(230, 8, 620), 0.5f);
		Box(At + FVector(60, Wide / 2 + 5, 575), FVector(660, 270, 12), 0.5f);
		Us()->SetFirstPerson(false);
		Us()->PlaceOnFoot(At + FVector(-120, 0, 0), 0);
		Play();
	}, 1.2f, TEXT("stairwell-0"));
	Then([Cramped] { Cramped(TEXT("sees Ilie at the foot of the stairs")); });
	Then([Us] { if (Us()) Us()->Move(FVector2D(0, 1), false); }, 0.55f, TEXT("stairwell-1"));
	Then([Cramped] { Cramped(TEXT("sees Ilie on the first flight")); }, 0.6f);
	Then([Us, At] { if (Us()) { Us()->Move(FVector2D::ZeroVector, false); Us()->PlaceOnFoot(At + FVector(290, 125, 153), 180); } }, 0.8f, TEXT("stairwell-2"));
	Then([Cramped] { Cramped(TEXT("sees Ilie on the landing")); });
	Then([Us] { if (Us()) Us()->Move(FVector2D(0, 1), false); }, 0.6f, TEXT("stairwell-3"));
	Then([Cramped, Us] { Cramped(TEXT("sees Ilie on the second flight")); if (Us()) Us()->Move(FVector2D::ZeroVector, false); }, 0.3f);
}

AActor* UPeopleStage::Car(int32 Style, const FVector& At, float Yaw)
{
	UClass* Class = FindObject<UClass>(nullptr, TEXT("/Script/AusterityVehicles.AusterityCar"));
	if (!Class) return nullptr;
	const FTransform Place(FRotator(0, Yaw, 0), At);
	AActor* Made = GetWorld()->SpawnActorDeferred<AActor>(Class, Place, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (const FIntProperty* Field = FindFProperty<FIntProperty>(Class, TEXT("Style"))) Field->SetPropertyValue_InContainer(Made, Style);
	Made->FinishSpawning(Place);
	return Made;
}

void UPeopleStage::Wheels()
{
	const auto Us = [this] { return Player(); };
	static TWeakObjectPtr<AActor> Mine, Theirs;
	static TWeakObjectPtr<AAusterityPlayer> Ilie;
	const FVector Bay(-2000, 0, 0);
	const auto Side = [this, Bay](float X, float Y) { Look(Bay + FVector(X, Y, 175), Bay + FVector(0, 0, 80), 55); };
	Then([this, Us, Bay, Side] {
		if (!Us()) return;
		Ilie = Us();
		Mine = Car(31, Bay + FVector(0, 0, 10), 0);
		Ilie->Draw(EAusterityWeapon::Fists);
		Ilie->PlaceOnFoot(Bay + FVector(-150, -420, 0), 90);
		Side(-60, -620);
	}, 1.5f);
	Then([] { if (Ilie.IsValid()) Ilie->Board(Mine.Get()); }, 0.9f, TEXT("car-walk"));
	// The whole move takes 1.16 s once Ilie is at the door.
	for (int32 I = 0; I < 6; ++I) Then([] {}, 0.24f, FString::Printf(TEXT("car-in-%d"), I));
	Then([] {}, 1.2f);
	Then([this, Side] {
		Check(Ilie.IsValid() && Ilie->IsSeated(), TEXT("gets in at the left door"));
		Look(Mine->GetActorLocation() + FVector(230, -210, 150), Mine->GetActorLocation() + FVector(0, -30, 90), 42);
	}, 0.4f, TEXT("car-seated"));
	Then([this, Side] {
		Side(-60, -620);
		if (IAusterityVehicle* Wheels = Cast<IAusterityVehicle>(Mine.Get())) Wheels->BeginLeaving(Ilie.Get());
	}, 0.35f);
	for (int32 I = 0; I < 5; ++I) Then([] {}, 0.24f, FString::Printf(TEXT("car-out-%d"), I));
	Then([] {}, 1.0f);
	Then([this, Us] {
		Check(Us() && !Us()->IsSeated() && !Us()->IsBoarding(), TEXT("gets out on foot again"));
		if (Us()) Check(Us()->GetVelocity().Size() < 60 && Us()->GetActorLocation().Z > 60 && Us()->GetActorLocation().Z < 130, TEXT("and stands on the ground"));
	});
	Then([this, Us, Bay] {
		if (!Us()) return;
		Us()->PlaceOnFoot(Bay + FVector(20, 330, 0), -90);
		Look(Bay + FVector(-60, 620, 175), Bay + FVector(0, 0, 80), 55);
	}, 0.2f);
	Then([Us] { if (Us()) Us()->Board(Mine.Get()); }, 1.1f);
	for (int32 I = 0; I < 4; ++I) Then([] {}, 0.3f, FString::Printf(TEXT("car-right-%d"), I));
	Then([] {}, 1.3f);
	// Somebody else's car.
	Then([this, Bay] {
		if (!Ilie.IsValid()) return;
		Ilie->PlaceOnFoot(Bay + FVector(0, -1900, 0), 90);
		if (Mine.IsValid()) Mine->Destroy();
		const FVector There = Bay + FVector(0, -1500, 10);
		Theirs = Car(31, There, 0);
		IAusterityVehicle* Wheels = Cast<IAusterityVehicle>(Theirs.Get());
		if (!Wheels) return;
		Wheels->SetDriver(EAusterityDriver::Civilian, nullptr);
		Look(There + FVector(-60, -620, 175), There + FVector(0, 0, 80), 55);
	}, 1.6f, TEXT("car-stranger"));
	Then([] { if (Ilie.IsValid()) Ilie->Board(Theirs.Get()); }, 0.8f);
	for (int32 I = 0; I < 9; ++I) Then([] {}, 0.27f, FString::Printf(TEXT("car-haul-%d"), I));
	Then([] {}, 1.5f);
	Then([this] { Check(Ilie.IsValid() && Ilie->IsSeated(), TEXT("takes an occupied car")); }, 0.3f, TEXT("car-taken"));
	Then([] { if (Ilie.IsValid()) Ilie->PlaceOnFoot(FVector(0, 0, 0), 0); if (Theirs.IsValid()) Theirs->Destroy(); });
}

void UPeopleStage::Town()
{
	const auto Us = [this] { return Player(); };
	static FVector Home;
	Then([this, Us] { Check(Us() != nullptr, TEXT("the player is in the world")); if (Us()) Home = Us()->GetActorLocation(); }, 6, TEXT("town-start"));
	Then([this] { const UAusterityCrowd* Crowd = GetWorld()->GetSubsystem<UAusterityCrowd>(); UE_LOG(LogAusterity, Display, TEXT("[stage] %d in the crowd, %d people"), Crowd ? Crowd->Num() : 0, Crowd ? Crowd->Everybody().Num() : 0); });
	// The same view with everybody, with nobody and with everybody again. Other work on the machine shows up as a difference between the first and the last.
	const auto Measure = [this](const TCHAR* With) {
		Then([this] { for (TArray<float>& T : Times) T.Reset(); bMeasure = true; }, 5);
		Then([this, With] {
			bMeasure = false;
			for (TArray<float>& T : Times) T.Sort();
			const auto Half = [this](int32 I) { return Times[I].Num() ? Times[I][Times[I].Num() / 2] : 0.f; };
			if (Times[0].Num()) UE_LOG(LogAusterity, Display, TEXT("[stage] %s: %d frames, median %.2f ms, 95%% %.2f ms, worst %.2f ms, game %.2f, render %.2f, GPU %.2f"), With, Times[0].Num(), Half(0), Times[0][Times[0].Num() * 95 / 100], Times[0].Last(), Half(1), Half(2), Half(3));
		});
	};
	const auto Size = [](int32 Many) { if (IConsoleVariable* Crowd = IConsoleManager::Get().FindConsoleVariable(TEXT("austerity.Crowd"))) Crowd->Set(Many); };
	Measure(TEXT("crowd"));
	Then([this, Size] {
		Size(0);
		if (const UAusterityCrowd* Crowd = GetWorld()->GetSubsystem<UAusterityCrowd>())
			for (const TWeakObjectPtr<AAusterityPerson>& P : Crowd->Everybody()) if (P.IsValid() && P->bPasserBy) P->Destroy();
	}, 2);
	Measure(TEXT("nobody"));
	Then([Size] { Size(72); }, 14);
	Measure(TEXT("crowd again"));
	// Whoever is nearest and busy with this, seen from in front.
	const auto Visit = [this](EAusterityDuty Duty, int32 Which, const TCHAR* Picture) {
		Then([this, Duty, Which] {
			const UAusterityCrowd* Crowd = GetWorld()->GetSubsystem<UAusterityCrowd>();
			if (!Crowd) return;
			TArray<const AAusterityPerson*> Some;
			for (const TWeakObjectPtr<AAusterityPerson>& P : Crowd->Everybody()) if (P.IsValid() && P->Duty == Duty && !P->IsRiding()) Some.Add(P.Get());
			UE_LOG(LogAusterity, Display, TEXT("[stage] %d people with duty %d"), Some.Num(), int32(Duty));
			if (Some.IsEmpty()) return;
			Some.Sort([](const AAusterityPerson& A, const AAusterityPerson& B) { return FVector::DistSquared(A.GetActorLocation(), Home) < FVector::DistSquared(B.GetActorLocation(), Home); });
			const AAusterityPerson* One = Some[Which % Some.Num()];
			const FVector There = One->GetActorLocation(), Ahead = One->GetActorForwardVector(), Right = One->GetActorRightVector();
			const bool bHigh = Duty == EAusterityDuty::Watch;
			// From in front if nothing is in the way, else from the first side that sees them.
			FVector From = There + Ahead * (bHigh ? 560 : 420) + Right * 190 + FVector(0, 0, bHigh ? -40 : 80);
			FCollisionQueryParams Past(SCENE_QUERY_STAT(StageView), false, One);
			for (const float Turn : {0.f, -50.f, 40.f, -90.f, 90.f, 140.f, -140.f, 180.f})
			{
				const FVector Side = There + FRotator(0, Turn, 0).RotateVector(From - There);
				FHitResult Wall;
				if (GetWorld()->SweepSingleByChannel(Wall, There + FVector(0, 0, 40), Side, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(25), Past)) continue;
				From = Side;
				break;
			}
			Look(From, There, 55);
		}, 1.6f, FString::Printf(TEXT("town-%s"), Picture));
	};
	Visit(EAusterityDuty::Stroll, 0, TEXT("stroll"));
	Visit(EAusterityDuty::Stroll, 9, TEXT("stroll-far"));
	Visit(EAusterityDuty::Wait, 0, TEXT("wait"));
	Visit(EAusterityDuty::Wait, 4, TEXT("wait-far"));
	Visit(EAusterityDuty::Shop, 0, TEXT("shop"));
	Visit(EAusterityDuty::Sit, 0, TEXT("sit"));
	Visit(EAusterityDuty::Sweep, 0, TEXT("sweep"));
	// The centre has shops below and offices above. Flats with balconies stand further out.
	for (int32 I = 0; I < 12; ++I)
		Then([this, Us] {
			Home = FVector(33600, -92500, 0);
			if (Us()) Us()->PlaceOnFoot(Home, -90);
			Play();
		}, 1);
	Then([] {}, 4, TEXT("town-flats"));
	Then([this] {
		int32 Above = 0, Built = 0;
		if (const UAusterityCrowd* Crowd = GetWorld()->GetSubsystem<UAusterityCrowd>())
			for (const TWeakObjectPtr<AAusterityPerson>& P : Crowd->Everybody())
			{
				if (!P.IsValid() || P->Duty != EAusterityDuty::Watch) continue;
				++Above;
				FHitResult Wall;
				Built += GetWorld()->LineTraceSingleByChannel(Wall, P->GetActorLocation(), P->GetActorLocation() - P->GetActorForwardVector() * 600, ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(StageWall), false, P.Get()));
			}
		Check(Above > 0, TEXT("somebody leans out of a balcony"));
		Check(Built == Above, *FString::Printf(TEXT("%d of %d balconies have a building behind them"), Built, Above));
		Look(Home + FVector(300, 600, 170), Home + FVector(0, -2900, 1500), 50);
	}, 0.6f, TEXT("town-block"));
	Visit(EAusterityDuty::Watch, 0, TEXT("balcony"));
	Visit(EAusterityDuty::Watch, 3, TEXT("balcony-far"));
	Then([Us] { if (Us()) Us()->Move(FVector2D(0, 1), false); }, 0.1f);
	Then([this] { Play(); }, 2.0f, TEXT("town-walk"));
	Then([Us] { if (Us()) Us()->Move(FVector2D::ZeroVector, false); });
}

void UPeopleStage::Tick(float Dt)
{
	Super::Tick(Dt);
	if (bMeasure)
	{
		const float Now[] = {Dt * 1000, FPlatformTime::ToMilliseconds(GGameThreadTime), FPlatformTime::ToMilliseconds(GRenderThreadTime), FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles())};
		for (int32 I = 0; I < 4; ++I) Times[I].Add(Now[I]);
	}
	if (Steps.IsEmpty()) return;
	if (Step < 0)
	{
		// The first frames compile shaders.
		if ((Left -= Dt) > 0) return;
		Step = 0;
		Steps[0].Do();
		Left = Steps[0].Wait;
		return;
	}
	if (Step >= Steps.Num())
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
	if (!Steps[Step].Picture.IsEmpty())
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("People") / Steps[Step].Picture + TEXT(".png"), false, false);
	if (++Step < Steps.Num())
	{
		// The picture is taken at the end of this frame, so the next scene waits for the next one.
		const int32 Now = Step;
		GetWorld()->GetTimerManager().SetTimerForNextTick([this, Now] { Steps[Now].Do(); });
		Left = Steps[Step].Wait + 0.02f;
	}
	else Left = 1;
}
