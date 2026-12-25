#include "AwayKit.h"

#include "AusterityAxes.h"
#include "AusterityControls.h"
#include "AusterityData.h"
#include "AusterityLog.h"
#include "AusteritySave.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/FileHelper.h"

AAusterityAwaySpot::AAusterityAwaySpot()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Movable);
}

AAusterityAwaySpot* AAusterityAwaySpot::Spawn(UWorld* World, FName Id, const FVector& At, TFunction<FString()> Prompt, TFunction<void()> Use, float Reach, int32 Priority)
{
	FActorSpawnParameters How;
	How.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AAusterityAwaySpot* Spot = World->SpawnActor<AAusterityAwaySpot>(At, FRotator::ZeroRotator, How);
	Spot->Id = Id;
	Spot->Prompt = MoveTemp(Prompt);
	Spot->Use = MoveTemp(Use);
	Spot->Reach = Reach;
	Spot->Priority = Priority;
	return Spot;
}

namespace AwayKit
{
	std::string Read(const TCHAR* Relative)
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *AusterityData::Path(Relative)))
		{
			UE_LOG(LogAusterity, Error, TEXT("Away cannot read %s"), Relative);
			return {};
		}
		return std::string(reinterpret_cast<const char*>(Bytes.GetData()), size_t(Bytes.Num()));
	}

	bool IsDriving(const UObject* Context)
	{
		const UAusterityState* State = UAusterityState::Get(Context);
		return State && State->PlayerVehicle.IsValid();
	}

	ACharacter* Walker(const UObject* Context)
	{
		const UAusterityState* State = UAusterityState::Get(Context);
		if (!State || State->PlayerVehicle.IsValid()) return nullptr;
		if (ACharacter* Body = Cast<ACharacter>(State->PlayerOnFoot.Get())) return Body;
		const UWorld* World = Context->GetWorld();
		const APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
		return Player ? Cast<ACharacter>(Player->GetPawn()) : nullptr;
	}

	AActor* Traveller(const UObject* Context)
	{
		const UAusterityState* State = UAusterityState::Get(Context);
		if (State && State->PlayerVehicle.IsValid()) return State->PlayerVehicle.Get();
		const UWorld* World = Context->GetWorld();
		const APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
		return Player ? Player->GetPawn() : nullptr;
	}

	FVector Feet(const ACharacter& Body) { return Body.GetActorLocation() - FVector(0, 0, Body.GetCapsuleComponent()->GetScaledCapsuleHalfHeight()); }
	bool IsPushing(const ACharacter& Body) { return !Body.GetLastMovementInputVector().IsNearlyZero(0.05); }

	void Place(const UObject* Context, const FVector& Ground, float Yaw)
	{
		ACharacter* Body = Walker(Context);
		if (IAusterityPlayerBody* Person = Cast<IAusterityPlayerBody>(Body)) Person->PlaceOnFoot(Ground, Yaw);
		else if (AActor* Anybody = Body ? Body : Traveller(Context))
		{
			Anybody->SetActorLocationAndRotation(Ground + FVector(0, 0, 92), FRotator(0, Yaw, 0), false, nullptr, ETeleportType::ResetPhysics);
			if (APlayerController* Player = Context->GetWorld()->GetFirstPlayerController()) Player->SetControlRotation(FRotator(-6, Yaw, 0));
		}
	}

	void Walk(ACharacter& Body, const FVector& To, bool bRun)
	{
		if (IAusterityPerson* Person = Cast<IAusterityPerson>(&Body)) Person->WalkTo(To, bRun);
	}

	double Ground(const UWorld& World, const FVector& At, double Fallback, double Above, double Below)
	{
		FHitResult Hit;
		FCollisionQueryParams Query(SCENE_QUERY_STAT(AwayGround), false);
		if (const APlayerController* Player = World.GetFirstPlayerController()) Query.AddIgnoredActor(Player->GetPawn());
		return World.LineTraceSingleByChannel(Hit, At + FVector(0, 0, Above), At - FVector(0, 0, Below), ECC_WorldStatic, Query) ? Hit.ImpactPoint.Z : Fallback;
	}

	void Cue(const UObject* Context, const TCHAR* Id) { UAusterityEvents::Send(Context, TEXT("cue"), Id); }
	void Action(const UObject* Context, const TCHAR* Id, float Strength, const FVector& At, AActor* Source) { UAusterityEvents::Send(Context, TEXT("action"), Id, Strength, At, Source); }

	void Toast(const UObject* Context, const FString& Text, float Seconds)
	{
		FAusterityEvent Event;
		Event.Name = TEXT("toast");
		Event.Text = Text;
		Event.Value = Seconds;
		UAusterityEvents::Send(Context, Event);
	}

	void Say(const UObject* Context, FName Cue, const FString& Speaker, const FString& Romanian, const FString& English, int32 Priority, float Seconds, AActor* From)
	{
		UAusterityState* State = UAusterityState::Get(Context);
		if (!State) return;
		FAusterityLine Line;
		Line.CueId = Cue;
		Line.Speaker = Speaker;
		Line.Text = Romanian;
		Line.English = English;
		Line.Priority = Priority;
		Line.Duration = Seconds;
		Line.SpeakerActor = From;
		State->Say(Line);
	}

	void Fade(const UObject* Context, float From, float To, float Seconds)
	{
		const UWorld* World = Context->GetWorld();
		if (APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr; Player && Player->PlayerCameraManager)
			Player->PlayerCameraManager->StartCameraFade(From, To, Seconds, FLinearColor::Black, false, To > 0.99f);
	}

	UStaticMeshComponent* Mesh(AActor& Owner, USceneComponent* Parent, const TCHAR* Path, bool bSolid)
	{
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(&Owner);
		Part->SetupAttachment(Parent);
		Part->SetMobility(EComponentMobility::Movable);
		// In a package the finer Nanite levels never arrive for what is made at run time.
		Part->SetForceDisableNanite(true);
		UStaticMesh* Shape = LoadObject<UStaticMesh>(nullptr, Path);
		if (!Shape) UE_LOG(LogAusterity, Warning, TEXT("%s is not built. Run Tools/build-content.sh away"), Path);
		Part->SetStaticMesh(Shape);
		Part->SetCollisionProfileName(bSolid ? TEXT("BlockAllDynamic") : TEXT("NoCollision"));
		Part->SetCanEverAffectNavigation(false);
		Part->RegisterComponent();
		return Part;
	}

	AActor* Person(UWorld* World, FName Id, const TCHAR* Duty, const FVector& Ground, float Yaw, bool bPasserBy)
	{
		UClass* Class = FindObject<UClass>(nullptr, TEXT("/Script/AusterityPeople.AusterityPerson"));
		if (!Class) return nullptr;
		const FTransform At(FRotator(0, Yaw, 0), Ground + FVector(0, 0, 91));
		AActor* Somebody = World->SpawnActorDeferred<AActor>(Class, At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!Somebody) return nullptr;
		const auto Fill = [Somebody](const TCHAR* Name, const FString& Value) {
			if (FProperty* Property = Somebody->GetClass()->FindPropertyByName(Name)) Property->ImportText_InContainer(*Value, Somebody, Somebody, PPF_None);
		};
		Fill(TEXT("Person"), Id.ToString());
		Fill(TEXT("Duty"), Duty);
		if (bPasserBy) Fill(TEXT("bPasserBy"), TEXT("True"));
		Somebody->FinishSpawning(At);
		return Somebody;
	}

	USkeletalMeshComponent* Seen(const AActor& Somebody)
	{
		TInlineComponentArray<USkeletalMeshComponent*> Parts(&Somebody);
		for (USkeletalMeshComponent* Part : Parts)
			if (Part->GetClass()->GetName() == TEXT("AusterityBody")) return Part;
		return nullptr;
	}

	void Bind(UObject* Owner, const TCHAR* Action, TFunction<void()> Do)
	{
		const UWorld* World = Owner->GetWorld();
		APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
		UAusterityControls* Controls = UAusterityControls::Get(Owner);
		UEnhancedInputComponent* Input = Player ? Cast<UEnhancedInputComponent>(Player->InputComponent) : nullptr;
		if (!Controls || !Input) return;
		Controls->Attach(Player);
		Input->BindActionValueLambda(Controls->Action(Action), ETriggerEvent::Started, [Weak = TWeakObjectPtr<UObject>(Owner), Do = MoveTemp(Do)](const FInputActionValue&) {
			if (!Weak.IsValid()) return;
			const UAusterityState* State = UAusterityState::Get(Weak.Get());
			if (State && (State->bPlayerLocked || State->HasPanel())) return;
			Do();
		});
	}

	void Hold(UObject* Owner, const TCHAR* Action, TFunction<void(bool)> Do)
	{
		Bind(Owner, Action, [Do] { Do(true); });
		const UWorld* World = Owner->GetWorld();
		APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
		UAusterityControls* Controls = UAusterityControls::Get(Owner);
		UEnhancedInputComponent* Input = Player ? Cast<UEnhancedInputComponent>(Player->InputComponent) : nullptr;
		if (!Controls || !Input) return;
		for (const ETriggerEvent End : { ETriggerEvent::Completed, ETriggerEvent::Canceled })
			Input->BindActionValueLambda(Controls->Action(Action), End, [Weak = TWeakObjectPtr<UObject>(Owner), Do](const FInputActionValue&) { if (Weak.IsValid()) Do(false); });
	}

	namespace
	{
		/** A day out and the campaign keep separate books. */
		EAusteritySlot Slot(const UObject* Context)
		{
			const UWorld* World = Context->GetWorld();
			return World && World->URL.GetOption(TEXT("Start="), TEXT("")) && FString(World->URL.GetOption(TEXT("Start="), TEXT(""))).StartsWith(TEXT("outing")) ? EAusteritySlot::Outing : EAusteritySlot::Campaign;
		}
	}

	TSharedRef<FJsonObject> Book(const UObject* Context, const TCHAR* Section)
	{
		if (const UAusteritySave* Save = UAusteritySave::Get(Context))
			if (const TSharedPtr<FJsonObject> Have = Save->Section(Slot(Context), Section)) return Have.ToSharedRef();
		return MakeShared<FJsonObject>();
	}

	void Keep(const UObject* Context, const TCHAR* Section, const TSharedRef<FJsonObject>& Book)
	{
		UAusteritySave* Save = UAusteritySave::Get(Context);
		if (!Save) return;
		Save->SetSection(Slot(Context), Section, Book);
		Save->Flush(Slot(Context));
	}
}
