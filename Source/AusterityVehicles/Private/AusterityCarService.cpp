// Services around the player's car: finding water, a free kerb, having the car brought and repairing it.
#include "AusterityAxes.h"
#include "AusterityCar.h"
#include "AusterityControls.h"
#include "AusterityData.h"
#include "AusterityEvents.h"
#include "AusterityLog.h"
#include "AusteritySettings.h"
#include "AusterityState.h"
#include "AusterityVehicleWorld.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EnhancedInputSubsystems.h"
#include "EnhancedPlayerInput.h"
#include "GameFramework/PlayerController.h"
#include "UObject/UObjectIterator.h"

// ---- Water ----

void UAusterityVehicleWorld::SurveyWater()
{
	const int32 Actors = GetWorld()->GetActorCount();
	// Regions may stream in. Traffic coming and going does not need another look.
	if (FMath::Abs(Actors - KnownWater) < 40 && KnownWater > 0) return;
	KnownWater = FMath::Max(1, Actors);
	for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
	{
		if (It->GetWorld() != GetWorld() || !It->GetStaticMesh() || !It->GetStaticMesh()->GetName().StartsWith(TEXT("water_"))) continue;
		const FBox Box = It->Bounds.GetBox();
		if (Water.ContainsByPredicate([&Box](const FBox& Known) { return Known.Min.Equals(Box.Min, 1) && Known.Max.Equals(Box.Max, 1); })) continue;
		Water.Add(Box);
		UE_LOG(LogAusterity, Verbose, TEXT("Water %s: %s"), *It->GetStaticMesh()->GetName(), *Box.ToString());
	}
}

float UAusterityVehicleWorld::WaterDepth(const FVector& Point) const
{
	float Depth = 0;
	for (const FBox& Box : Water)
	{
		if (Point.X < Box.Min.X || Point.X > Box.Max.X || Point.Y < Box.Min.Y || Point.Y > Box.Max.Y) continue;
		// A road or a tunnel below a lake is dry. Nobody sinks four metres before the tow lorry comes.
		const float Under = Box.Max.Z - Point.Z;
		if (Under > 0 && Under < 400) Depth = FMath::Max(Depth, Under);
	}
	return Depth;
}

// ---- Parking ----

bool UAusterityVehicleWorld::FindParking(const FVector& Near, const AAusterityCar& Car, FTransform& Out) const
{
	if (!bKerbs)
	{
		bKerbs = true;
		// Lanes nearest the kerb, every few metres. Cars stand with their right wheels by the pavement.
		const TSharedPtr<FJsonObject> Roads = AusterityData::Load(TEXT("world/roads.json"));
		const TSharedPtr<FJsonObject>* Classes = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* Lanes = nullptr;
		if (Roads && Roads->TryGetObjectField(TEXT("classes"), Classes) && Roads->TryGetArrayField(TEXT("lanes"), Lanes))
			for (const TSharedPtr<FJsonValue>& Value : *Lanes)
			{
				const TSharedPtr<FJsonObject> Lane = Value->AsObject();
				if (Lane->GetIntegerField(TEXT("index")) != Lane->GetIntegerField(TEXT("count")) - 1) continue;
				const TSharedPtr<FJsonObject>* Class = nullptr;
				double Half = 0;
				if (!(*Classes)->TryGetObjectField(Lane->GetStringField(TEXT("class")), Class) || !(*Class)->TryGetNumberField(TEXT("half"), Half)) continue;
				const double Aside = (Half - FMath::Abs(Lane->GetNumberField(TEXT("offset"))) - 1.0) * 100;
				const TArray<TSharedPtr<FJsonValue>>& Points = Lane->GetArrayField(TEXT("pts"));
				FVector Last = FVector::ZeroVector;
				double Since = 0;
				for (int32 Index = 0; Index < Points.Num(); ++Index)
				{
					const TArray<TSharedPtr<FJsonValue>>& P = Points[Index]->AsArray();
					const FVector Here = AusterityAxes::FromRef(P[0]->AsNumber(), P[1]->AsNumber(), P[2]->AsNumber());
					if (Index > 0)
					{
						const FVector Way = (Here - Last).GetSafeNormal2D();
						const double Run = FVector::Dist(Here, Last);
						for (double At = 700 - Since; At < Run; At += 700)
							if (At >= 0) Kerbs.Add({Last + (Here - Last) * (At / Run) + FVector(-Way.Y, Way.X, 0) * Aside, float(Way.Rotation().Yaw)});
						Since = FMath::Fmod(Since + Run, 700.0);
					}
					Last = Here;
				}
			}
	}
	TArray<FTransform> Choices;
	for (const FKerb& Kerb : Kerbs)
	{
		const double Far = FVector::Dist2D(Kerb.Place, Near);
		if (Far > 330 && Far < 6500 && FMath::Abs(Kerb.Place.Z - Near.Z) < 600) Choices.Add(FTransform(FRotator(0, Kerb.Yaw, 0), Kerb.Place));
	}
	if (Choices.IsEmpty())
		for (int32 Ring = 0; Ring < 5; ++Ring)
			for (int32 Step = 0; Step < 12; ++Step)
			{
				const double Angle = Step * PI / 6, Reach = 500 + Ring * 300;
				Choices.Add(FTransform(FRotator(0, FMath::RadiansToDegrees(Angle) + 90, 0), Near + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0) * Reach));
			}
	Choices.Sort([&Near](const FTransform& A, const FTransform& B) { return FVector::DistSquared(A.GetLocation(), Near) < FVector::DistSquared(B.GetLocation(), Near); });

	const FVector Size = Car.Model().Size * 100;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(AusterityParking), false, &Car);
	FCollisionResponseParams Ground(ECR_Block);
	Ground.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
	Ground.CollisionResponse.SetResponse(ECC_Vehicle, ECR_Ignore);
	const FCollisionObjectQueryParams Things(FCollisionObjectQueryParams::AllObjects);
	int32 Tried = 0;
	for (const FTransform& Choice : Choices)
	{
		if (++Tried > 90) break;
		FHitResult Hit;
		const FVector At = Choice.GetLocation();
		if (!GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 220), At - FVector(0, 0, 350), ECC_GameTraceChannel1, Query, Ground)) continue;
		if (Hit.bStartPenetrating || Hit.ImpactNormal.Z < 0.9 || WaterDepth(Hit.ImpactPoint) > 0) continue;
		const FQuat Turn = Choice.GetRotation();
		// Leave the driver's door room to open.
		const FVector Box(Size.X / 2 + 25, Size.Y / 2 + 12, Size.Z / 2 - 18);
		const FVector Middle = Hit.ImpactPoint + FVector(0, 0, Size.Z / 2 + 18);
		if (GetWorld()->OverlapAnyTestByObjectType(Middle, Turn, Things, FCollisionShape::MakeBox(Box), Query)) continue;
		const FVector Door = Hit.ImpactPoint + Turn.RotateVector(FVector(Car.Model().DoorX * 100, -Car.Model().Stand * 100, 95));
		if (GetWorld()->OverlapAnyTestByObjectType(Door, Turn, Things, FCollisionShape::MakeCapsule(28, 70), Query)) continue;
		Out = FTransform(Turn, Hit.ImpactPoint);
		return true;
	}
	return false;
}

// ---- The call key ----

void UAusterityVehicleWorld::NoteDriven(AAusterityCar* Car) { LastDriven = Car; }

AAusterityCar* UAusterityVehicleWorld::PlayerCar() const
{
	if (AAusterityCar* Last = LastDriven.Get()) return Last;
	const UAusterityState* State = UAusterityState::Get(this);
	return State ? Cast<AAusterityCar>(State->StoryVehicle.Get()) : nullptr;
}

bool UAusterityVehicleWorld::CallCar(APawn* Player)
{
	const auto Notice = [this](const FString& Text)
	{
		FAusterityEvent Event;
		Event.Name = TEXT("toast");
		Event.Text = Text;
		Event.Value = 3;
		UAusterityEvents::Send(this, Event);
	};
	AAusterityCar* Car = PlayerCar();
	if (!Player || !Car) return false;
	if (!CallRefusal.IsEmpty())
	{
		Notice(CallRefusal);
		return false;
	}
	// A borrowed car out of reach stays where it is and the crew's own comes. Hired and won cars keep their keys.
	const UAusterityState* State = UAusterityState::Get(this);
	if (AAusterityCar* Own = State ? Cast<AAusterityCar>(State->StoryVehicle.Get()) : nullptr;
		Own && !Car->bKeep && FVector::Dist2D(Car->GetActorLocation(), Player->GetActorLocation()) > 435) Car = Own;
	const bool bInside = Player == Car;
	if (Car->VehicleStatus().Driver != EAusterityDriver::Nobody && !bInside) return false;
	FTransform Place;
	if (!FindParking(Player->GetActorLocation(), *Car, Place))
	{
		Notice(TEXT("No room for the car here. Try the next street"));
		return false;
	}
	Car->Tow(Place);
	const FString Name = Car->Model().Name;
	const FString Mend = Car->NeedsRepair() ? TEXT("   /   Hold {call} beside it to repair") : TEXT("");
	if (bInside) Notice(Name + TEXT(" recovered") + Mend);
	else
	{
		const int32 Metres = FMath::RoundToInt32(FVector::Dist2D(Place.GetLocation(), Player->GetActorLocation()) / 100);
		Notice(FString::Printf(TEXT("%s   /   %d m   ·   {vehicle} by the door%s"), *Name, Metres, *Mend));
		UAusterityEvents::Send(this, TEXT("vehicle.horn"), NAME_None, 1, Place.GetLocation(), Car);
		FTimerHandle Quiet;
		GetWorld()->GetTimerManager().SetTimer(Quiet, FTimerDelegate::CreateWeakLambda(Car, [Car] { UAusterityEvents::Send(Car, TEXT("vehicle.horn"), NAME_None, 0, Car->GetActorLocation(), Car); }), 0.35f, false);
	}
	return true;
}

void UAusterityVehicleWorld::Serve(float Dt)
{
	const UAusterityState* State = UAusterityState::Get(this);
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	APawn* Body = Player ? Player->GetPawn() : nullptr;
	const ULocalPlayer* Local = Player ? Player->GetLocalPlayer() : nullptr;
	const UEnhancedInputLocalPlayerSubsystem* Input = Local ? Local->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	UAusterityControls* Controls = UAusterityControls::Get(this);
	if (!State || State->bPlayerLocked || State->HasPanel() || !Body || !Input || !Input->GetPlayerInput() || !Controls)
	{
		bCallWas = false;
		return;
	}
	bool bHeld = Input->GetPlayerInput()->GetActionValue(Controls->Action(TEXT("call"))).Get<bool>();
	const bool bPressed = bHeld && !bCallWas, bReleased = bCallWas && !bHeld;
	bCallWas = bHeld;
	const auto Notice = [this](const TCHAR* Text, float Seconds)
	{
		FAusterityEvent Event;
		Event.Name = TEXT("toast");
		Event.Text = Text;
		Event.Value = Seconds;
		UAusterityEvents::Send(this, Event);
	};
	// With holds as presses, one press starts the repair and the next one stops it.
	AAusterityCar* Jacked = OnTheJack.Get();
	const bool bOn = UAusteritySettings::Read(this).bToggleHolds && Jacked && Jacked->NeedsRepair() && !bPressed;
	if (Jacked && !bOn) OnTheJack.Reset();
	if (Jacked && bPressed) return;
	bHeld |= bOn;
	AAusterityCar* Beside = bHeld || bReleased ? InReach(*Body) : nullptr;
	if (bReleased && Beside && Beside->RepairProgress() > 0 && Beside->RepairProgress() < 0.2f) Notice(TEXT("Hold {call} to repair"), 1.8f);
	if (!bHeld) return;
	const bool bAboard = Body == Beside;
	if (Beside && Beside->NeedsRepair() && Beside->GetVelocity().Size() < 125 && (bAboard || Beside->HasFreeDoor(Body)))
	{
		if (bPressed && UAusteritySettings::Read(this).bToggleHolds) OnTheJack = Beside;
		if (!bAboard || bPressed || Beside->RepairProgress() > 0) Beside->Mend(Dt, RepairSeconds);
		return;
	}
	if (!bPressed) return;
	if (bAboard && Beside->GetVelocity().Size() > 125) Notice(TEXT("Stop first to recover the car"), 2);
	else CallCar(Body);
}

/** The car the player sits in, or the empty one they can touch. A damaged one comes first. */
AAusterityCar* UAusterityVehicleWorld::InReach(const APawn& Body) const
{
	if (const AAusterityCar* Own = Cast<AAusterityCar>(&Body)) return const_cast<AAusterityCar*>(Own);
	AAusterityCar* Best = nullptr;
	float Nearest = 300;
	for (AAusterityCar* Car : Fleet)
	{
		if (!IsValid(Car) || Car->VehicleStatus().Driver != EAusterityDriver::Nobody) continue;
		// From the nearest panel, not from the middle of the car.
		const FVector At = Car->GetActorTransform().InverseTransformPosition(Body.GetActorLocation());
		const FVector Half = Car->Model().Size * 50;
		const float Away = FVector2D(FMath::Max(0.0, FMath::Abs(At.X) - Half.X), FMath::Max(0.0, FMath::Abs(At.Y) - Half.Y)).Size() + (Car->NeedsRepair() ? 0 : 60);
		if (Away >= Nearest || FMath::Abs(At.Z) > 250) continue;
		Nearest = Away;
		Best = Car;
	}
	return Best;
}

/** Other areas change the rules of the call key without knowing this module. */
void UAusterityVehicleWorld::ListenForService()
{
	UAusterityEvents* Events = UAusterityEvents::Get(this);
	if (!Events) return;
	Events->On(TEXT("vehicle.repair_time")).AddWeakLambda(this, [this](const FAusterityEvent& Event) { RepairSeconds = FMath::Clamp(Event.Value, 0.3, 30.0); });
	Events->On(TEXT("vehicle.call_rule")).AddWeakLambda(this, [this](const FAusterityEvent& Event) { CallRefusal = Event.Text; });
}
