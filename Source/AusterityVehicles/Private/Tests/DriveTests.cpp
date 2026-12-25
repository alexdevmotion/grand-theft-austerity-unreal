#if WITH_DEV_AUTOMATION_TESTS

#include "AusterityCar.h"
#include "AusterityCarSim.h"
#include "AusterityCourse.h"
#include "AusterityEvents.h"
#include "../AusterityStockTrial.h"
#include "AusterityInterfaces.h"
#include "AusterityState.h"
#include "AusterityVehicleWorld.h"
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/DefaultPawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/IConsoleManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;
	constexpr float Frame = 1.f / 60;

	/** One flat street and nothing else. */
	struct FYard
	{
		UGameInstance* Instance = nullptr;
		UWorld* World = nullptr;
		TArray<FAusterityEvent> Heard;
		/** The fastest a car moved while somebody got in or out, m/s. */
		float Shoved = 0;

		/** Seconds in a frame of this world. */
		float Beat = Frame;

		explicit FYard(bool bStreet = true)
		{
			Instance = NewObject<UGameInstance>(GEngine);
			Instance->AddToRoot();
			Instance->InitializeStandalone(TEXT("DriveTestWorld"));
			World = Instance->GetWorld();
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			World->GetWorldSettings()->NotifyBeginPlay();
			if (bStreet) Block(FVector(0, 0, -50), FVector(200000, 200000, 100));
			UAusterityEvents::Get(World)->On(NAME_None).AddLambda([this](const FAusterityEvent& Event) { Heard.Add(Event); });
		}
		~FYard()
		{
			World->EndPlay(EEndPlayReason::Quit);
			Instance->Shutdown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
			Instance->RemoveFromRoot();
		}
		AActor* Block(const FVector& Centre, const FVector& Size)
		{
			AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(Centre, FRotator::ZeroRotator);
			UStaticMeshComponent* Mesh = Actor->GetStaticMeshComponent();
			Mesh->SetMobility(EComponentMobility::Movable);
			Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Actor->SetActorScale3D(Size / 100);
			Mesh->SetCollisionProfileName(TEXT("BlockAll"));
			return Actor;
		}
		ADefaultPawn* Walker(const FVector& Feet)
		{
			ADefaultPawn* Pawn = World->SpawnActor<ADefaultPawn>(Feet + FVector(0, 0, 40), FRotator::ZeroRotator);
			// Like the bodies in the game: cars see it and it does not shove them.
			Pawn->GetCollisionComponent()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			// The ball this pawn is drawn with is solid too.
			Pawn->GetMeshComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			return Pawn;
		}
		APlayerController* Player(APawn* Body)
		{
			APlayerController* Control = World->SpawnActor<APlayerController>();
			// Without this the engine takes it for somebody on another machine and sends the camera there and back for ever.
			Control->SetAsLocalPlayerController();
			Control->Possess(Body);
			return Control;
		}
		AAusterityCar* Car(int32 Style, const FVector& Where = FVector::ZeroVector, float Yaw = 0)
		{
			return UAusterityVehicleWorld::Get(World)->SpawnCar(Style, FTransform(FRotator(0, Yaw, 0), Where));
		}
		void Step()
		{
			World->Tick(LEVELTICK_All, Beat);
			// Tick functions run once per engine frame.
			++GFrameCounter;
		}
		void Tick(float Seconds, TFunction<bool()> Until = nullptr)
		{
			for (float Gone = 0; Gone < Seconds; Gone += Beat)
			{
				Step();
				if (Until && Until()) return;
			}
		}
		/** The last notice on the screen. */
		FString Told() const
		{
			const int32 Last = Heard.FindLastByPredicate([](const FAusterityEvent& Event) { return Event.Name == TEXT("toast"); });
			return Last == INDEX_NONE ? FString() : Heard[Last].Text;
		}
		int32 Count(FName Name) const
		{
			return Heard.FilterByPredicate([Name](const FAusterityEvent& Event) { return Event.Name == Name; }).Num();
		}
		/** Do what a body does: walk to the goal, or be where the car says. Returns the seconds it took, or -1. */
		float Follow(AAusterityCar* Car, APawn* Body, float Seconds, TArray<EAusterityBoarding>* Phases = nullptr)
		{
			for (float Gone = 0; Gone < Seconds; Gone += Frame)
			{
				FAusterityBoardingPose Pose;
				if (!Car->BoardingPose(Body, Pose)) return Gone;
				if (Phases && (Phases->IsEmpty() || Phases->Last() != Pose.Phase)) Phases->Add(Pose.Phase);
				if (Pose.Phase == EAusterityBoarding::Walking)
				{
					const FVector Way = (Pose.Goal - Body->GetActorLocation()) * FVector(1, 1, 0);
					Body->AddActorWorldOffset(Way.GetClampedToMaxSize(Pose.Pace * Frame));
				}
				else if (Pose.Phase != EAusterityBoarding::Stopping)
				{
					Body->SetActorEnableCollision(false);
					Body->SetActorLocationAndRotation(Pose.Body.GetLocation() + FVector(0, 0, 40), Pose.Body.Rotator());
				}
				Step();
				Shoved = FMath::Max(Shoved, float(Car->GetVelocity().Size() / 100));
			}
			return -1;
		}
	};

	/** No passers-by for as long as this lives. A player controller would fill the yard with them. */
	struct FNoCrowd
	{
		IConsoleVariable* Crowd = IConsoleManager::Get().FindConsoleVariable(TEXT("austerity.Crowd"));
		const int32 Before = Crowd ? Crowd->GetInt() : 0;
		FNoCrowd() { if (Crowd) Crowd->Set(0, ECVF_SetByCode); }
		~FNoCrowd() { if (Crowd) Crowd->Set(Before, ECVF_SetByCode); }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDriveFleetTest, "Austerity.Drive.Fleet", Flags)
bool FDriveFleetTest::RunTest(const FString&)
{
	for (int32 Style = 0; Style < UAusterityVehicleWorld::FleetCount; ++Style)
	{
		const FAusterityCarModel& Model = UAusterityVehicleWorld::Model(Style);
		TestTrue(FString::Printf(TEXT("%s (%d) reads its numbers from fleet.json"), *Model.Name, Style), Model.bFromFleet);
		TestTrue(FString::Printf(TEXT("%s has a driver's seat on the left"), *Model.Name), Model.Seat.Y < 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDriveRestTest, "Austerity.Drive.Rest", Flags)
bool FDriveRestTest::RunTest(const FString&)
{
	FYard Yard;
	for (const int32 Style : {0, 7, 9, 11, 31})
	{
		AAusterityCar* Car = Yard.Car(Style, FVector(0, 0, 0));
		Yard.Tick(3);
		const FVector At = Car->GetActorLocation();
		TestTrue(FString::Printf(TEXT("%s stands at its drawn height, off by %.1f cm"), *Car->Model().Name, At.Z), FMath::Abs(At.Z) < 3);
		TestTrue(FString::Printf(TEXT("%s stays level"), *Car->Model().Name), Car->GetActorUpVector().Z > 0.999);
		Yard.Tick(1);
		TestTrue(FString::Printf(TEXT("%s does not creep"), *Car->Model().Name), FVector::Dist(At, Car->GetActorLocation()) < 0.5);
		Car->Destroy();
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDriveBoardTest, "Austerity.Drive.Boarding", Flags)
bool FDriveBoardTest::RunTest(const FString&)
{
	FYard Yard;
	AAusterityCar* Car = Yard.Car(0);
	Yard.Tick(1);

	// From the far side one walks round the bumper to the free door.
	AActor* Wall = Yard.Block(FVector(0, 190, 80), FVector(500, 20, 160));
	ADefaultPawn* Ilie = Yard.Walker(FVector(420, 60, 0));
	TestTrue(TEXT("Boarding begins"), Car->BeginBoarding(Ilie));
	TArray<EAusterityBoarding> Phases;
	const float Took = Yard.Follow(Car, Ilie, 8, &Phases);
	TestTrue(FString::Printf(TEXT("At the wheel after %.1f s"), Took), Took > 1 && Took < 6);
	TestEqual(TEXT("Walked, then entered"), Phases, TArray<EAusterityBoarding>{EAusterityBoarding::Walking, EAusterityBoarding::Entering});
	TestTrue(FString::Printf(TEXT("Ilie is the driver. Told: \"%s\", the car moved at up to %.2f m/s"), *Yard.Told(), Yard.Shoved), Car->DriverActor() == Ilie);
	TestEqual(TEXT("The door opened once"), Yard.Heard.FilterByPredicate([](const FAusterityEvent& Event) { return Event.Name == TEXT("vehicle.door") && Event.Value > 0; }).Num(), 1);
	Yard.Tick(1);
	TestTrue(TEXT("and shut"), Car->DoorOpen(-1) == 0 && Car->DoorOpen(1) == 0);
	TestEqual(TEXT("Entering is announced"), Yard.Count(TEXT("vehicle.enter")), 1);

	// With the left door against a wall one leaves by the right.
	Wall->SetActorLocation(FVector(0, -190, 80));
	Yard.Tick(0.1f);
	TestTrue(TEXT("Leaving begins"), Car->BeginLeaving(Ilie));
	TestTrue(TEXT("Out of the car"), Yard.Follow(Car, Ilie, 5) > 0.5f);
	TestTrue(TEXT("on the right"), Ilie->GetActorLocation().Y > 90);
	TestTrue(TEXT("Nobody drives"), Car->DriverActor() == nullptr && Car->VehicleStatus().Driver == EAusterityDriver::Nobody);

	// Both doors blocked.
	Yard.Block(FVector(0, 190, 80), FVector(500, 20, 160));
	Ilie->SetActorLocation(FVector(420, 0, 40));
	Yard.Tick(0.1f);
	TestFalse(TEXT("No way in between two walls"), Car->BeginBoarding(Ilie));
	TestTrue(TEXT("and the player is told"), Yard.Count(TEXT("toast")) > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDriveHandsTest, "Austerity.Drive.Hands", Flags)
bool FDriveHandsTest::RunTest(const FString&)
{
	const FNoCrowd Empty;
	FYard Yard;
	AAusterityCar* Car = Yard.Car(0);
	Yard.Tick(1);
	ADefaultPawn* Ilie = Yard.Walker(FVector(50, -300, 0));
	APlayerController* Player = Yard.Player(Ilie);
	TestTrue(TEXT("Boarding begins"), Car->BeginBoarding(Ilie));
	Yard.Follow(Car, Ilie, 8);
	TestTrue(FString::Printf(TEXT("The player has the car. Told: \"%s\""), *Yard.Told()), Player->GetPawn() == Car);
	TestEqual(TEXT("and it knows"), Car->VehicleStatus().Driver, EAusterityDriver::Player);
	Yard.Tick(1);
	TestTrue(TEXT("Leaving a car that stands still begins"), Car->BeginLeaving(Ilie));
	Yard.Follow(Car, Ilie, 5);
	TestTrue(TEXT("The player has legs again"), Player->GetPawn() == Ilie);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDrivePasserTest, "Austerity.Drive.Passer", Flags)
bool FDrivePasserTest::RunTest(const FString&)
{
	// The people live in another module, so ask for one by name.
	UClass* Somebody = FindObject<UClass>(nullptr, TEXT("/Script/AusterityPeople.AusterityPerson"));
	if (!TestNotNull(TEXT("There are people"), Somebody)) return false;
	const FNoCrowd Empty;
	FYard Yard;
	// The crowd only works round a player.
	Yard.Player(Yard.Walker(FVector(0, -2000, 0)));
	AAusterityCar* Car = Yard.Car(0);
	Yard.Tick(1);
	Car->SetDriver(EAusterityDriver::Civilian, nullptr);
	FAusterityDriveInput Go;
	Go.Throttle = 0.7f;
	// Traffic tells its cars what to do in every frame. The crowd seats a driver on the way, and a new driver starts with the pedals up.
	Yard.Tick(20, [&] { Car->SetDriveInput(Go); return Car->VehicleStatus().SpeedKmh > 45; });
	const float Before = Car->VehicleStatus().SpeedKmh;
	TestTrue(TEXT("The Dacia is moving"), Before > 45);
	// Too close to jump clear.
	AActor* Passer = Yard.World->SpawnActor(Somebody, nullptr, nullptr);
	if (!TestNotNull(TEXT("One of them stands in the road"), Passer)) return false;
	Passer->SetActorLocation(Car->GetActorLocation() + Car->GetActorForwardVector() * 290 + FVector(0, 0, 90));
	float Slowest = Before;
	for (float Gone = 0; Gone < 1; Gone += Frame)
	{
		Car->SetDriveInput(Go);
		Yard.Step();
		Slowest = FMath::Min(Slowest, Car->VehicleStatus().SpeedKmh);
	}
	const IAusterityPerson* Person = Cast<IAusterityPerson>(Passer);
	TestTrue(TEXT("The car bowls them over"), Person && Person->IsDown());
	TestTrue(FString::Printf(TEXT("and rolls on, from %.1f to %.1f km/h at the slowest"), Before, Slowest), Slowest > Before * 0.9f);
	TestEqual(TEXT("without a dent"), Car->Damage.Worst(), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDriveTakeoverTest, "Austerity.Drive.Takeover", Flags)
bool FDriveTakeoverTest::RunTest(const FString&)
{
	FYard Yard;
	AAusterityCar* Car = Yard.Car(7);
	ADefaultPawn* Owner = Yard.Walker(FVector(-2000, 0, 0));
	Car->TakeSeat(Owner);
	TestEqual(TEXT("A civilian drives"), Car->VehicleStatus().Driver, EAusterityDriver::Civilian);
	Yard.Tick(1);
	FAusterityDriveInput Cruise;
	Cruise.Throttle = 0.45f;
	Car->SetDriveInput(Cruise);
	Yard.Tick(12, [&] { return Car->VehicleStatus().SpeedKmh > 28; });
	TestTrue(TEXT("The Tico is moving"), Car->VehicleStatus().SpeedKmh > 20);

	// Waved down: it stops first and only then the walk to the door begins.
	ADefaultPawn* Ilie = Yard.Walker(Car->GetActorLocation() * FVector(1, 1, 0) + FVector(700, -300, 0));
	TestTrue(TEXT("The driver is hailed"), Car->BeginBoarding(Ilie));
	TArray<EAusterityBoarding> Phases;
	bool bPulled = false;
	for (float Gone = 0; Gone < 14; Gone += Frame)
	{
		FAusterityBoardingPose Pose, Them;
		if (!Car->BoardingPose(Ilie, Pose)) break;
		if (Car->BoardingPose(Owner, Them)) bPulled = Them.Phase == EAusterityBoarding::Pulled;
		if (Phases.IsEmpty() || Phases.Last() != Pose.Phase) Phases.Add(Pose.Phase);
		Yard.Follow(Car, Ilie, Frame * 0.5f);
	}
	TestEqual(TEXT("Stopped, walked, entered"), Phases, TArray<EAusterityBoarding>{EAusterityBoarding::Stopping, EAusterityBoarding::Walking, EAusterityBoarding::Entering});
	TestTrue(TEXT("The owner was pulled out"), bPulled);
	TestTrue(TEXT("Ilie has the car"), Car->DriverActor() == Ilie);
	TestTrue(TEXT("The owner stands beside it"), !Owner->GetAttachParentActor() && FVector::Dist2D(Owner->GetActorLocation(), Car->GetActorLocation()) > 100);
	TestEqual(TEXT("The crowd hears about the owner"), Yard.Count(TEXT("vehicle.driver_out")), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDriveInterruptTest, "Austerity.Drive.Interrupted", Flags)
bool FDriveInterruptTest::RunTest(const FString&)
{
	FYard Yard;
	AAusterityCar* Car = Yard.Car(0);
	Yard.Tick(1);
	ADefaultPawn* Ilie = Yard.Walker(FVector(100, -330, 0));
	TestTrue(TEXT("Boarding begins"), Car->BeginBoarding(Ilie));
	Yard.Follow(Car, Ilie, 0.1f);
	Car->CancelBoarding(Ilie);
	FAusterityBoardingPose Pose;
	TestFalse(TEXT("A second press lets go"), Car->BoardingPose(Ilie, Pose));

	// Somebody parks in the swing of the open door.
	TestTrue(TEXT("Boarding begins again"), Car->BeginBoarding(Ilie));
	for (int32 Step = 0; Step < 400 && Car->DoorOpen(-1) < 0.5f; ++Step) Yard.Follow(Car, Ilie, Frame * 0.5f);
	TestTrue(TEXT("The door is open"), Car->DoorOpen(-1) >= 0.5f);
	Yard.Block(FVector(30, -170, 60), FVector(60, 60, 120));
	Yard.Follow(Car, Ilie, 3);
	TestFalse(TEXT("The move ends"), Car->BoardingPose(Ilie, Pose));
	TestTrue(TEXT("without a driver"), Car->DriverActor() == nullptr);
	TestTrue(TEXT("and Ilie stands outside"), Ilie->GetActorLocation().Y < -90 && Ilie->GetActorEnableCollision());
	Yard.Tick(1);
	TestEqual(TEXT("with the door shut"), Car->DoorOpen(-1), 0.f);

	// The Miliția waits at the driver's door, or gets there while it opens. One leaves by the other.
	for (const bool bLate : {false, true})
	{
		const FVector Spot(3000, bLate ? 3000 : 0, 0);
		AAusterityCar* Held = Yard.Car(0, Spot);
		ADefaultPawn* Vera = Yard.Walker(Spot + FVector(0, -900, 0));
		Held->TakeSeat(Vera);
		ADefaultPawn* Officer = Yard.Walker(Spot + FVector(30, bLate ? -700 : -150, 0));
		Yard.Tick(1);
		TestTrue(TEXT("Leaving begins"), Held->BeginLeaving(Vera));
		if (bLate)
		{
			Yard.Follow(Held, Vera, 0.2f);
			TestEqual(TEXT("by the driver's door"), Held->BoardingPose(Vera, Pose) ? Pose.Side : 0, -1);
			Officer->SetActorLocation(Spot + FVector(30, -150, 40));
		}
		TestTrue(TEXT("Out of the car"), Yard.Follow(Held, Vera, 5) > 0.5f);
		TestTrue(FString::Printf(TEXT("on the side without the officer, late %d, told \"%s\", at %s"), bLate, *Yard.Told(), *(Vera->GetActorLocation() - Spot).ToCompactString()),
			Held->DriverActor() == nullptr && Vera->GetActorLocation().Y > Spot.Y + 90);
	}
	return true;
}

/** The start of the story: a concrete barrier at the nose of the yellow car, and Ilie on the pavement at its front right wing. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDriveBarrierTest, "Austerity.Drive.Barrier", Flags)
bool FDriveBarrierTest::RunTest(const FString&)
{
	FYard Yard;
	// Unlike Follow, this body stops at whatever is in its way, and one with no legs never moves.
	const auto Board = [&Yard](AAusterityCar* Car, APawn* Body, bool bLegs, TArray<FVector>& Goals)
	{
		for (float Gone = 0; Gone < 12; Gone += Frame)
		{
			FAusterityBoardingPose Pose;
			if (!Car->BoardingPose(Body, Pose)) return Gone;
			if (Pose.Phase == EAusterityBoarding::Walking)
			{
				if (Goals.IsEmpty() || FVector::Dist2D(Goals.Last(), Pose.Goal) > 20) Goals.Add(Pose.Goal);
				const FVector Way = ((Pose.Goal - Body->GetActorLocation()) * FVector(1, 1, 0)).GetClampedToMaxSize(Pose.Pace * Frame);
				FHitResult Hit;
				if (bLegs) Body->AddActorWorldOffset(Way, true, &Hit);
				if (Hit.bBlockingHit) Body->AddActorWorldOffset(FVector::VectorPlaneProject(Way, Hit.Normal) * FVector(1, 1, 0), true);
			}
			else if (Pose.Phase == EAusterityBoarding::Entering)
			{
				Body->SetActorEnableCollision(false);
				Body->SetActorLocationAndRotation(Pose.Body.GetLocation() + FVector(0, 0, 40), Pose.Body.Rotator());
			}
			Yard.Step();
		}
		return -1.f;
	};
	const auto Barrier = [&Yard](const FVector& Spot)
	{
		AActor* Wall = Yard.Block(Spot + FVector(412, 268, 46), FVector(270, 66, 92));
		Wall->SetActorRotation(FRotator(0, 3.4, 0));
	};
	TArray<FVector> Goals;

	// Where the story left him, leaning on the barrier, and a step further along the wing.
	for (const FVector& Feet : {FVector(331, 330, 0), FVector(170, 280, 0)})
	{
		const FVector Spot(0, Feet.X > 200 ? 0 : 3000, 0);
		AAusterityCar* Car = Yard.Car(0, Spot);
		Barrier(Spot);
		ADefaultPawn* Ilie = Yard.Walker(Spot + Feet);
		Ilie->GetCollisionComponent()->SetSphereRadius(32);
		Yard.Tick(1);
		TestTrue(FString::Printf(TEXT("Boarding begins at %s, told \"%s\""), *Feet.ToCompactString(), *Yard.Told()), Car->BeginBoarding(Ilie));
		const float Took = Board(Car, Ilie, true, Goals);
		// One lost way costs a second and a half.
		TestTrue(FString::Printf(TEXT("He sits after %.1f s, told \"%s\""), Took, *Yard.Told()), Car->DriverActor() == Ilie && Took < 4);
	}

	// The passenger's door is blocked as well, and nobody gets past the nose. The way to the wheel is round the tail.
	{
		const FVector Spot(3000, 0, 0);
		AAusterityCar* Car = Yard.Car(0, Spot);
		Yard.Block(Spot + FVector(290, 0, 50), FVector(100, 460, 100));
		Yard.Block(Spot + FVector(20, 165, 60), FVector(60, 60, 120));
		ADefaultPawn* Ilie = Yard.Walker(Spot + FVector(100, 330, 0));
		Yard.Tick(1);
		TestTrue(TEXT("Boarding begins with the nose blocked"), Car->BeginBoarding(Ilie));
		FAusterityBoardingPose Pose;
		TestEqual(TEXT("at the driver's door"), Car->BoardingPose(Ilie, Pose) ? Pose.Side : 0, -1);
		const FVector First = Car->GetActorTransform().InverseTransformPosition(Pose.Goal);
		TestTrue(FString::Printf(TEXT("round the tail, first to %s"), *First.ToCompactString()), First.X < -200);
		const float Took = Board(Car, Ilie, true, Goals);
		TestTrue(FString::Printf(TEXT("He gets there after %.1f s, told \"%s\", at %s"), Took, *Yard.Told(), *(Ilie->GetActorLocation() - Spot).ToCompactString()),
			Car->DriverActor() == Ilie && Took < 6);
	}

	// Something no plan knows of holds him where he stands. He tries more than one way, and his own car takes him in the end.
	for (const bool bOwn : {false, true})
	{
		const FVector Spot(3000, bOwn ? 6000 : 3000, 0);
		AAusterityCar* Car = Yard.Car(0, Spot);
		ADefaultPawn* Ilie = Yard.Walker(Spot + FVector(200, 330, 0));
		APlayerController* Player = Yard.Player(Ilie);
		if (bOwn) UAusterityState::Get(Yard.World)->StoryVehicle = Car;
		Yard.Tick(1);
		Goals.Reset();
		TestTrue(TEXT("Boarding begins with no legs"), Car->BeginBoarding(Ilie));
		const float Took = Board(Car, Ilie, false, Goals);
		TestTrue(FString::Printf(TEXT("It ends after %.1f s and %d ways"), Took, Goals.Num()), bOwn ? Took <= 3 && Goals.Num() > 1 : Took > 3 && Took < 6.5f && Goals.Num() > 2);
		TestEqual(TEXT("Only his own car takes him"), Car->DriverActor() == Ilie, bOwn);
		TestEqual(TEXT("with the wheel in the player's hands"), Player->GetPawn() == Car, bOwn);
	}

	// Walled in on every side, his own car still does.
	{
		const FVector Spot(6000, 0, 0);
		AAusterityCar* Car = Yard.Car(0, Spot);
		Yard.Block(Spot + FVector(0, 190, 60), FVector(700, 60, 120));
		Yard.Block(Spot + FVector(0, -190, 60), FVector(700, 60, 120));
		ADefaultPawn* Ilie = Yard.Walker(Spot + FVector(0, 300, 0));
		Yard.Player(Ilie);
		UAusterityState::Get(Yard.World)->StoryVehicle = Car;
		Yard.Tick(1);
		TestTrue(TEXT("Boarding begins between two walls"), Car->BeginBoarding(Ilie));
		const float Took = Board(Car, Ilie, true, Goals);
		TestTrue(FString::Printf(TEXT("He sits after %.1f s, told \"%s\""), Took, *Yard.Told()), Car->DriverActor() == Ilie && Took <= 3);
	}

	// Asking again and again does not start the wait again, neither on the way nor after letting go.
	for (const bool bLetGo : {false, true})
	{
		const FVector Spot(6000, bLetGo ? 6000 : 3000, 0);
		AAusterityCar* Car = Yard.Car(0, Spot);
		ADefaultPawn* Ilie = Yard.Walker(Spot + FVector(200, 330, 0));
		Yard.Player(Ilie);
		UAusterityState::Get(Yard.World)->StoryVehicle = Car;
		Yard.Tick(1);
		float Took = 0;
		for (int32 Press = 0; Press < 20 && Car->DriverActor() != Ilie; ++Press)
		{
			TestTrue(TEXT("Every press is heard"), Car->BeginBoarding(Ilie));
			for (float Gone = 0; Gone < 0.4f && Car->DriverActor() != Ilie; Gone += Frame, Took += Frame) Yard.Step();
			if (bLetGo) Car->CancelBoarding(Ilie);
		}
		TestTrue(FString::Printf(TEXT("He sits %.1f s after the first press, let go %d"), Took, bLetGo), Car->DriverActor() == Ilie && Took <= 3);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDriveSaveTest, "Austerity.Drive.Checkpoint", Flags)
bool FDriveSaveTest::RunTest(const FString&)
{
	FYard Yard;
	AAusterityCar* Car = Yard.Car(0);
	Car->ApplyImpact(FVector(215, -60, 60), FVector(-90000, 20000, 0), 0.5f);
	Car->Fuel = 0.4f;
	FJsonObject Kept;
	Car->SaveState(Kept);
	AAusterityCar* Next = Yard.Car(0, FVector(2000, 0, 0));
	Next->LoadState(Kept);
	TestEqual(TEXT("Front damage"), Next->Damage.Front, Car->Damage.Front);
	TestEqual(TEXT("Bent wheels"), Next->Damage.Alignment, Car->Damage.Alignment);
	TestEqual(TEXT("Broken lamps"), Next->Damage.LampsOut, Car->Damage.LampsOut);
	TestEqual(TEXT("Fuel"), Next->Fuel, 0.4f);
	TestTrue(TEXT("Something was damaged"), Car->Damage.Front > 0.4f);
	Next->LoadState(FJsonObject());
	TestEqual(TEXT("An empty record is a sound car"), Next->Damage.Worst(), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDriveWaterTest, "Austerity.Drive.Water", Flags)
bool FDriveWaterTest::RunTest(const FString&)
{
	FYard Yard;
	UAusterityVehicleWorld* Cars = UAusterityVehicleWorld::Get(Yard.World);
	// A reservoir two metres deep that starts 40 m ahead. Its floor is the street.
	Cars->AddWater(FBox(FVector(4000, -20000, 0), FVector(40000, 20000, 200)));
	AAusterityCar* Car = Yard.Car(0);
	Car->SetDriver(EAusterityDriver::Player, Car);
	Car->ApplyImpact(FVector(210, 0, 60), FVector(-1, 0, 0), 0.4f);
	const float Dent = Car->Damage.Front;
	FAusterityDriveInput Go;
	Go.Throttle = 1;
	Car->SetDriveInput(Go);
	Yard.Tick(20, [&] { return Yard.Count(TEXT("vehicle.towed")) > 0; });
	TestTrue(TEXT("the water says so"), Yard.Count(TEXT("vehicle.water")) >= 1);
	TestTrue(TEXT("the engine drowns"), Yard.Heard.ContainsByPredicate([](const FAusterityEvent& Event) { return Event.Name == TEXT("vehicle.water") && Event.Id == TEXT("stall"); }));
	TestEqual(TEXT("the tow lorry comes once"), Yard.Count(TEXT("vehicle.towed")), 1);
	Car->SetDriveInput(FAusterityDriveInput());
	Yard.Tick(1);
	TestTrue(FString::Printf(TEXT("it stands on dry ground, x = %.0f cm"), Car->GetActorLocation().X), Car->GetActorLocation().X < 4000);
	TestTrue(TEXT("the dents come back with it"), FMath::IsNearlyEqual(Car->Damage.Front, Dent, 0.05f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDriveDamageTest, "Austerity.Drive.Damage", Flags)
bool FDriveDamageTest::RunTest(const FString&)
{
	FYard Yard;
	// How far a car drifts from a straight line with the wheel let go, metres over about 100.
	auto Drift = [&](AAusterityCar* Car)
	{
		const FVector From = Car->GetActorLocation();
		Car->SetDriver(EAusterityDriver::Player, Car);
		FAusterityDriveInput Go;
		Go.Throttle = 0.6f;
		Car->SetDriveInput(Go);
		Yard.Tick(30, [&] { return Car->GetActorLocation().X - From.X > 10000; });
		TestTrue(TEXT("it still drives"), Car->GetActorLocation().X - From.X > 10000);
		return (Car->GetActorLocation().Y - From.Y) / 100;
	};
	AAusterityCar* Sound = Yard.Car(0);
	Yard.Tick(1);
	const double Straight = Drift(Sound);
	TestTrue(FString::Printf(TEXT("a sound car runs straight, %.2f m"), Straight), FMath::Abs(Straight) < 0.6);
	Sound->Destroy();

	AAusterityCar* Car = Yard.Car(0);
	Yard.Tick(1);
	TestFalse(TEXT("a new car needs no repair"), Car->NeedsRepair());
	const FVector Corner = Car->GetActorTransform().TransformPosition(FVector(150, 80, 40));
	Car->ApplyImpact(Corner, FVector(0, -1, 0), 0.5f);
	TestTrue(TEXT("a hit on the right only marks the right"), Car->Damage.Right > 0.4f && Car->Damage.Left == 0 && Car->Damage.Rear == 0);
	TestTrue(TEXT("it bends the right front arm"), FMath::Abs(Car->Damage.Alignment[1]) > 0.01f && Car->Damage.Alignment[0] == 0);
	TestEqual(TEXT("no wheel comes off in a common crash"), Car->Damage.LostWheels, 0);
	const double Pulls = Drift(Car);
	TestTrue(FString::Printf(TEXT("a bent car pulls to one side, %.2f m against %.2f m"), Pulls, Straight), FMath::Abs(Pulls - Straight) > 0.8);

	Car->ApplyImpact(Car->GetActorTransform().TransformPosition(FVector(150, 80, 40)), -Car->GetActorRightVector(), 0.95f);
	TestEqual(TEXT("an extreme hit takes the wheel"), Car->Damage.LostWheels, 2);
	Car->ApplyImpact(Car->GetActorTransform().TransformPosition(FVector(150, -80, 40)), Car->GetActorRightVector(), 0.95f);
	TestEqual(TEXT("only one wheel ever goes"), Car->Damage.LostWheels, 2);
	TestTrue(TEXT("it wants the spanner"), Car->NeedsRepair());
	for (float Gone = 0; Gone < 3 && Car->NeedsRepair(); Gone += Frame)
	{
		Car->Mend(Frame, 2.5f);
		Yard.Step();
	}
	TestFalse(TEXT("2.5 seconds with the spanner put it right"), Car->NeedsRepair());
	TestEqual(TEXT("with its wheel"), Car->Damage.LostWheels, 0);
	return true;
}

/** With a free road behind it, a car must always get away from a kerb: hung across it, after a crash and on three wheels. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDriveBackOutTest, "Austerity.Drive.BackOut", Flags)
bool FDriveBackOutTest::RunTest(const FString&)
{
	FYard Yard;
	// A pavement 15 cm high. Its near edge crosses the road at X, square to it or at an angle.
	const auto Pavement = [&](double X, double Yaw)
	{
		AActor* Slab = Yard.Block(FVector::ZeroVector, FVector(4000, 4000, 30));
		const FVector Way = FRotator(0, Yaw, 0).Vector();
		Slab->SetActorLocationAndRotation(FVector(X, 0, 0) + Way * 2000, FRotator(0, Yaw, 0));
		return Slab;
	};
	// Three seconds on the brake pedal, which is reverse for a car that stands. Metres it moved.
	const auto Back = [&](AAusterityCar* Car)
	{
		FAusterityDriveInput Pedal;
		Pedal.Brake = 1;
		Pedal.bDigital = true;
		Car->SetDriveInput(Pedal);
		const FVector From = Car->GetActorLocation(), Behind = -Car->GetActorForwardVector();
		Yard.Tick(3);
		return FVector::DotProduct(Car->GetActorLocation() - From, Behind) / 100;
	};
	const auto Say = [](const AAusterityCar* Car)
	{
		const FAusterityCarFrame& Now = Car->Frame();
		FString Out = FString::Printf(TEXT("gear %d, %.0f rpm, pitch %.0f, roll %.0f, loads"), Now.Gear, Now.Rpm, Car->GetActorRotation().Pitch, Car->GetActorRotation().Roll);
		for (int32 Wheel = 0; Wheel < 4; ++Wheel) Out += FString::Printf(TEXT(" %.0f"), Now.Wheels[Wheel].Load);
		return Out;
	};
	for (const int32 Style : {0, 7, 20})
	{
		// Standing with the edge under the nose, behind the front wheels, under the seats and in front of the rear wheels.
		for (const double Edge : {165.0, 100.0, 20.0, -80.0})
			for (const double Yaw : {0.0, 45.0})
				for (const int32 Lost : {-1, 0, 1})
				{
					AActor* Slab = Pavement(Edge, Yaw);
					AAusterityCar* Car = Yard.Car(Style, FVector(0, 0, 22));
					Car->SetDriver(EAusterityDriver::Player, Car);
					if (Lost >= 0) Car->Damage.LostWheels = 1 << Lost;
					Yard.Tick(1.2f);
					const double Moved = Back(Car);
					TestTrue(FString::Printf(TEXT("%s backs off a kerb %.0f cm ahead of its middle at %.0f degrees, lost wheel %d: %.2f m, %s"),
						*Car->Model().Name, Edge, Yaw, Lost, Moved, *Say(Car)), Moved > 1.5);
					Car->Destroy();
					Slab->Destroy();
				}
		// Into the kerb at 45 degrees and close to 50 km/h, on the brakes from four distances, then straight back out.
		for (const double Room : {250.0, 500.0, 800.0, 1000.0})
		{
			AAusterityCar* Car = Yard.Car(Style, FVector(-6000, 0, 0));
			Car->SetDriver(EAusterityDriver::Player, Car);
			FAusterityDriveInput Go;
			Go.Throttle = 1;
			Car->SetDriveInput(Go);
			Yard.Tick(12, [&] { return Car->Frame().Velocity.X * 3.6 > 47; });
			AActor* Slab = Pavement(Car->GetActorLocation().X + Room, 45);
			Go.Throttle = 0;
			Go.Brake = 1;
			Car->SetDriveInput(Go);
			Yard.Tick(6, [&] { return Car->Frame().Velocity.X < 0.3f; });
			TestEqual(TEXT("a kerb takes no wheel"), Car->Damage.LostWheels, 0);
			const double Moved = Back(Car);
			TestTrue(FString::Printf(TEXT("%s backs out after a kerb %.0f m ahead at 47 km/h: %.2f m, front damage %.2f, %s"),
				*Car->Model().Name, Room / 100, Moved, Car->Damage.Front, *Say(Car)), Moved > 1.5);
			Car->Destroy();
			Slab->Destroy();
		}
		// On three wheels it still goes forward too. That is how one gets home.
		for (const int32 Lost : {0, 1, 2, 3})
		{
			AAusterityCar* Car = Yard.Car(Style);
			Car->SetDriver(EAusterityDriver::Player, Car);
			Car->Damage.LostWheels = 1 << Lost;
			Yard.Tick(1);
			FAusterityDriveInput Go;
			Go.Throttle = 1;
			Go.bDigital = true;
			Car->SetDriveInput(Go);
			const FVector From = Car->GetActorLocation();
			Yard.Tick(6);
			const double Moved = FVector::Dist2D(Car->GetActorLocation(), From) / 100;
			TestTrue(FString::Printf(TEXT("%s drives without wheel %d: %.1f m in 6 s, %s"), *Car->Model().Name, Lost, Moved, *Say(Car)), Moved > 12);
			Car->Destroy();
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDriveCallTest, "Austerity.Drive.Call", Flags)
bool FDriveCallTest::RunTest(const FString&)
{
	FYard Yard;
	UAusterityVehicleWorld* Cars = UAusterityVehicleWorld::Get(Yard.World);
	AAusterityCar* Car = Yard.Car(0, FVector(30000, 0, 0));
	Yard.Tick(0.5f);
	Car->SetDriver(EAusterityDriver::Player, Car);
	Yard.Tick(0.2f);
	Car->SetDriver(EAusterityDriver::Nobody, nullptr);
	Yard.Tick(0.2f);
	TestTrue(TEXT("the last car the player drove is theirs"), Cars->PlayerCar() == Car);
	ADefaultPawn* Walker = Yard.Walker(FVector::ZeroVector);
	Yard.Tick(0.2f);
	Cars->CallCar(Walker);
	Yard.Tick(1.5f);
	const double Away = FVector::Dist2D(Car->GetActorLocation(), Walker->GetActorLocation()) / 100;
	TestTrue(FString::Printf(TEXT("it stands within a short walk, %.1f m"), Away), Away < 40 && Away > 2);
	TestTrue(TEXT("on its wheels"), Car->GetActorUpVector().Z > 0.99);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDriveHandlingTest, "Austerity.Drive.Handling", Flags)
bool FDriveHandlingTest::RunTest(const FString&)
{
	FYard Yard;
	AAusterityCourse* Course = Yard.World->SpawnActor<AAusterityCourse>(FVector(0, 0, 20000), FRotator::ZeroRotator);
	Yard.Tick(0.1f);
	const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Automation/Handling"));
	Course->Run({0, 7}, {TEXT("dry")}, {TEXT("stop50"), TEXT("slalom"), TEXT("kerb"), TEXT("liftoff"), TEXT("hill1"), TEXT("hill3")}, Folder, false, false);
	Yard.Tick(600, [&] { return !Course->IsRunning(); });
	TestFalse(TEXT("the driver finishes the course"), Course->IsRunning());

	TMap<FString, double> Got;
	TArray<FString> Lines;
	FFileHelper::LoadFileToStringArray(Lines, *(Folder / TEXT("summary.csv")));
	for (const FString& Line : Lines)
	{
		TArray<FString> Cells;
		if (Line.ParseIntoArray(Cells, TEXT(",")) == 7) Got.Add(Cells[1] + TEXT(" ") + Cells[3] + TEXT(" ") + Cells[5], FCString::Atod(*Cells[6]));
	}
	const auto Between = [&](const TCHAR* What, double Low, double High)
	{
		const double* Value = Got.Find(What);
		TestTrue(FString::Printf(TEXT("%s is %.2f, wanted %.2f to %.2f"), What, Value ? *Value : NAN, Low, High), Value && *Value >= Low && *Value <= High);
	};
	for (const TCHAR* Car : {TEXT("0"), TEXT("7")})
	{
		Between(*FString::Printf(TEXT("%s stop50 after_mark_m"), Car), 9, 16);
		Between(*FString::Printf(TEXT("%s slalom peak_drift_deg"), Car), 0, 25);
		Between(*FString::Printf(TEXT("%s kerb damage"), Car), 0, 0.05);
		Between(*FString::Printf(TEXT("%s liftoff peak_drift_deg"), Car), 0, 40);
		// First gear pulls away on 18 %. Third does not.
		Between(*FString::Printf(TEXT("%s hill1 end_kmh"), Car), 12, 60);
		Between(*FString::Printf(TEXT("%s hill3 end_kmh"), Car), -20, 8);
	}
	return true;
}

/** Every number in docs/handling.md in one go: Tools/ue test Austerity.Measure -Measure=<folder>. Without the folder there is nothing to do. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDriveMeasureTest, "Austerity.Measure.Course", Flags)
bool FDriveMeasureTest::RunTest(const FString&)
{
	FString Folder;
	if (!FParse::Value(FCommandLine::Get(), TEXT("Measure="), Folder)) return true;
	Folder = FPaths::ConvertRelativePathToFull(Folder);
	struct FJob { const TCHAR* Name; float Fps; bool bReplay, bKeys; TArray<FString> Only; };
	// The tapes of the first run steer the next two.
	const FJob Jobs[] = {{TEXT("60"), 60, false, false, {}}, {TEXT("30"), 30, true, false, {}}, {TEXT("120"), 120, true, false, {}},
		{TEXT("keys/60"), 60, false, true, {TEXT("slalom"), TEXT("kerb"), TEXT("hairpin"), TEXT("highspeed")}}};
	for (const FJob& Job : Jobs)
	{
		FYard Yard(false);
		Yard.Beat = 1 / Job.Fps;
		AAusterityCourse* Course = Yard.World->SpawnActor<AAusterityCourse>();
		Yard.Tick(0.1f);
		Course->Run({0, 7}, {TEXT("dry"), TEXT("wet")}, Job.Only, Folder / Job.Name, Job.bReplay, Job.bKeys);
		Yard.Tick(7200, [&] { return !Course->IsRunning(); });
		TestFalse(FString::Printf(TEXT("%s is finished"), Job.Name), Course->IsRunning());
	}
	FYard Yard(false);
	const AAusterityStockTrial* Trial = AAusterityStockTrial::Start(*Yard.World, Folder / TEXT("stock"));
	Yard.Tick(600, [&] { return !Trial->IsRunning(); });
	TestFalse(TEXT("The stock vehicle is finished"), Trial->IsRunning());
	return true;
}

#endif
