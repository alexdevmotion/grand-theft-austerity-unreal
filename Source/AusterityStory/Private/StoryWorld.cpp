#include "StoryWorld.h"

#include "AusterityEvents.h"
#include "AusterityInterfaces.h"
#include "AusterityLog.h"
#include "AusterityState.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "StoryActors.h"

namespace
{
	/** Give up on ground that never loads. */
	constexpr float Patience = 12;
	const TCHAR* const PoseFields[] = { TEXT("x"), TEXT("y"), TEXT("z"), TEXT("pitch"), TEXT("yaw"), TEXT("roll") };
}

APawn* StoryWorld::Player(const UObject* Context)
{
	if (const UAusterityState* State = UAusterityState::Get(Context); State && State->PlayerOnFoot.IsValid()) return State->PlayerOnFoot.Get();
	return UGameplayStatics::GetPlayerPawn(Context, 0);
}

bool StoryWorld::IsDriving(const UObject* Context)
{
	const UAusterityState* State = UAusterityState::Get(Context);
	return State && State->PlayerVehicle.IsValid();
}

FVector StoryWorld::Where(const UObject* Context)
{
	if (IsDriving(Context)) return UAusterityState::Get(Context)->PlayerVehicle->GetActorLocation();
	const APawn* Pawn = Player(Context);
	return Pawn ? Pawn->GetActorLocation() - FVector(0, 0, Pawn->GetSimpleCollisionHalfHeight()) : FVector::ZeroVector;
}

void StoryWorld::PutOnFoot(const UObject* Context, const FVector& Ground, float Yaw)
{
	APawn* Pawn = Player(Context);
	UAusterityState* State = UAusterityState::Get(Context);
	if (!Pawn || !State) return;
	if (IAusterityPlayerBody* Body = Cast<IAusterityPlayerBody>(Pawn))
	{
		Body->PlaceOnFoot(Ground, Yaw);
		return;
	}
	if (AActor* Vehicle = State->PlayerVehicle.Get())
		if (IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(Vehicle)) Wheel->SetDriver(EAusterityDriver::Nobody, nullptr);
	State->PlayerVehicle = nullptr;
	Pawn->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	Pawn->SetActorEnableCollision(true);
	Pawn->SetActorLocationAndRotation(Ground + FVector(0, 0, Pawn->GetSimpleCollisionHalfHeight()), FRotator(0, Yaw, 0), false, nullptr, ETeleportType::TeleportPhysics);
	if (AController* Controller = Pawn->GetController()) Controller->SetControlRotation(FRotator(0, Yaw, 0));
}

void StoryWorld::PutInCar(const UObject* Context, AActor* Vehicle)
{
	APawn* Pawn = Player(Context);
	IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(Vehicle);
	if (!Wheel || !Pawn) return;
	if (IAusterityPlayerBody* Body = Cast<IAusterityPlayerBody>(Pawn))
	{
		Body->PlaceInVehicle(Vehicle);
		return;
	}
	Wheel->SetDriver(EAusterityDriver::Player, Pawn);
	UAusterityState::Get(Context)->PlayerVehicle = Vehicle;
	// A solid body inside a solid car throws the car across the street.
	Pawn->SetActorEnableCollision(false);
	Pawn->AttachToActor(Vehicle, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
}

FVector StoryWorld::Footing(const UObject* Context, const FVector& Ground)
{
	const UWorld* World = Context->GetWorld();
	const APawn* Pawn = Player(Context);
	const FCollisionShape Body = FCollisionShape::MakeCapsule(34, 88);
	const FCollisionQueryParams Parameters(SCENE_QUERY_STAT(StoryFooting), false, Pawn);
	const FCollisionObjectQueryParams Solid(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic) | ECC_TO_BITFIELD(ECC_Vehicle) | ECC_TO_BITFIELD(ECC_PhysicsBody) | ECC_TO_BITFIELD(ECC_Pawn));
	for (int32 Ring = 0; Ring < 30; Ring++)
		for (int32 I = 0, Count = 1 + Ring * 3; I < Count; I++)
		{
			const double Angle = UE_DOUBLE_TWO_PI * I / Count;
			FVector Try = Ground + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0) * Ring * 36;
			const TOptional<double> Floor = StoryActors::Ground(World, Try, { Pawn });
			if (!Floor) continue;
			Try.Z = *Floor;
			if (!World->OverlapAnyTestByObjectType(Try + FVector(0, 0, 96), FQuat::Identity, Solid, Body, Parameters)) return Try;
		}
	return Ground;
}

AActor* StoryWorld::SpawnCar(const UObject* Context, int32 Style, const FTransform& At, bool bSettle, const FString& Edition)
{
	FTransform Stand = At;
	if (bSettle)
		if (const TOptional<double> Floor = StoryActors::Ground(Context->GetWorld(), At.GetLocation()))
			Stand.SetTranslation(FVector(At.GetLocation().X, At.GetLocation().Y, *Floor + 2));
	return StoryActors::SpawnCar(Context->GetWorld(), Style, Stand, Edition);
}

void StoryWorld::Fade(const UObject* Context, float Seconds)
{
	if (const APlayerController* Controller = Context->GetWorld()->GetFirstPlayerController(); Controller && Controller->PlayerCameraManager)
		Controller->PlayerCameraManager->StartCameraFade(1, 0, Seconds, FLinearColor::Black);
}

void StoryWorld::Toast(const UObject* Context, const FString& Text, float Seconds)
{
	FAusterityEvent Event;
	Event.Name = TEXT("toast");
	Event.Text = Text;
	Event.Value = Seconds;
	UAusterityEvents::Send(Context, Event);
}

void StoryWorld::Receipt(const UObject* Context, const TSharedPtr<FJsonObject>& Slip, float Seconds)
{
	if (!Slip) return;
	FAusterityEvent Event;
	Event.Name = TEXT("receipt");
	Event.Text = StoryJson::Text(Slip.ToSharedRef());
	Event.Value = Seconds;
	UAusterityEvents::Send(Context, Event);
}

void StoryWorld::Cue(const UObject* Context, FName Id) { UAusterityEvents::Send(Context, TEXT("cue"), Id); }

StoryJson::FObject StoryWorld::SavePose(const FVector& At, const FRotator& Turn)
{
	const double V[] = { At.X, At.Y, At.Z, Turn.Pitch, Turn.Yaw, Turn.Roll };
	const StoryJson::FObject Out = MakeShared<FJsonObject>();
	for (int32 I = 0; I < 6; I++) Out->SetNumberField(PoseFields[I], V[I]);
	return Out;
}

TOptional<FTransform> StoryWorld::LoadPose(const TSharedPtr<FJsonObject>& Json)
{
	if (!Json) return {};
	double V[6];
	for (int32 I = 0; I < 6; I++)
		if (!Json->TryGetNumberField(PoseFields[I], V[I]) || !FMath::IsFinite(V[I]) || FMath::Abs(V[I]) > 1e6) return {};
	return FTransform(FRotator(V[3], V[4], V[5]), FVector(V[0], V[1], V[2]));
}

StoryJson::FObject StoryWorld::SaveCar(const AActor* Vehicle)
{
	const TSharedRef<FJsonObject> Kept = MakeShared<FJsonObject>();
	if (const IAusterityPersistent* Keeper = Cast<IAusterityPersistent>(Vehicle)) Keeper->SaveState(*Kept);
	const IAusterityVehicle* Wheel = Cast<IAusterityVehicle>(Vehicle);
	return StoryJson::Make({ { TEXT("style"), Wheel ? Wheel->VehicleStatus().Style : 0 },
		{ TEXT("pose"), SavePose(Vehicle->GetActorLocation(), Vehicle->GetActorRotation()) }, { TEXT("state"), Kept } });
}

AActor* StoryWorld::LoadCar(const UObject* Context, const TSharedPtr<FJsonObject>& Json, const FTransform& Otherwise)
{
	const TOptional<FTransform> Pose = LoadPose(Json ? StoryJson::Child(*Json, TEXT("pose")) : nullptr);
	const int32 Style = Json ? FMath::Clamp(FMath::RoundToInt32(StoryJson::Number(*Json, TEXT("style"))), 0, 31) : 0;
	AActor* Vehicle = SpawnCar(Context, Style, Pose.Get(Otherwise), !Pose.IsSet());
	const TSharedPtr<FJsonObject> Condition = Json ? StoryJson::Child(*Json, TEXT("state")) : nullptr;
	if (IAusterityPersistent* Keeper = Cast<IAusterityPersistent>(Vehicle); Keeper && Condition) Keeper->LoadState(*Condition);
	return Vehicle;
}

void FStoryArrival::Start(const UObject* Context, const FVector& InAt, TFunction<void()> InThen)
{
	UAusterityState::Get(Context)->bPlayerLocked = true;
	bActive = true;
	At = InAt;
	Waited = 0;
	Then = MoveTemp(InThen);
	StoryWorld::PutOnFoot(Context, At, 0);
}

bool FStoryArrival::Tick(const UObject* Context, float Seconds)
{
	if (!bActive) return false;
	Waited += Seconds;
	if (!StoryActors::Ground(Context->GetWorld(), At, { StoryWorld::Player(Context) }) && Waited < Patience)
	{
		StoryWorld::PutOnFoot(Context, At, 0);
		return true;
	}
	if (Waited >= Patience) UE_LOG(LogAusterity, Error, TEXT("No ground at %s after %.0f s"), *At.ToString(), Patience);
	bActive = false;
	const TFunction<void()> Next = MoveTemp(Then);
	Next();
	return false;
}
