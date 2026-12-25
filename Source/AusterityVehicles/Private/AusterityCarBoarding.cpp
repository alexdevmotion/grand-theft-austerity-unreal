// Getting in and out of a car, and what a checkpoint keeps of it.
#include "AusterityCar.h"
#include "AusterityCarBody.h"
#include "AusterityEvents.h"
#include "AusterityTransfer.h"
#include "AusterityVehicleWorld.h"
#include "Dom/JsonObject.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"

namespace
{
	/** A driver sees somebody waving from this speed down, m/s. */
	constexpr float HailSpeed = 13.9f;
	constexpr float LeaveSpeed = 5.5f;
	/** The player sits in the own car this long after first asking for it. Asking again within so many seconds is the same wish. */
	constexpr double LongestWait = 2.95, AskAgain = 8;

	/** The view goes from one to the other. Between the seat and the outside it cuts: on the way it would pass through the driver's head. */
	void Hand(APlayerController& Player, AActor* From, AActor* To, float Seconds, EAusterityView View)
	{
		if (View == EAusterityView::Chase)
		{
			Player.SetViewTarget(From);
			Player.SetViewTargetWithBlend(To, Seconds, VTBlend_Cubic);
			return;
		}
		Player.SetViewTarget(To);
		if (Player.PlayerCameraManager) Player.PlayerCameraManager->SetGameCameraCutThisFrame();
	}
}

void AAusterityCar::Notice(const TCHAR* Text) const
{
	FAusterityEvent Event;
	Event.Name = TEXT("toast");
	Event.Text = Text;
	Event.Value = 2.4;
	UAusterityEvents::Send(this, Event);
}

FTransform AAusterityCar::SeatOrigin() const
{
	const FVector Hips = Model().Seat;
	return FTransform(FRotator::ZeroRotator, FVector(Hips.X, Hips.Y, Hips.Z - FAusterityCarModel::Hip) * 100) * GetActorTransform();
}

/** Bodies that do not know about cars are put in their place, so that tests and early builds work. */
void AAusterityCar::Tell(AActor* Person, EAusterityBoardingEnd End, const FTransform& Where)
{
	if (!Person) return;
	if (IAusterityPassenger* Passenger = Cast<IAusterityPassenger>(Person))
	{
		Passenger->BoardingEnded(this, End, Where);
		return;
	}
	const FVector Middle(0, 0, Person->GetSimpleCollisionHalfHeight());
	Person->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	Person->SetActorEnableCollision(End != EAusterityBoardingEnd::Seated);
	Person->SetActorHiddenInGame(End == EAusterityBoardingEnd::Seated);
	Person->SetActorLocationAndRotation(Where.GetLocation() + Middle, Where.Rotator(), false, nullptr, ETeleportType::TeleportPhysics);
	if (End == EAusterityBoardingEnd::Seated) Person->AttachToComponent(GetRootComponent(), FAttachmentTransformRules::KeepWorldTransform);
}

bool AAusterityCar::BeginBoarding(AActor* Person, int32 Side)
{
	if (!Person || DriverRef.Get() == Person) return false;
	if (Transfer)
	{
		// Asking again on the way changes nothing. CancelBoarding is there for a change of mind.
		return Transfer->Person == Person && Transfer->bEntering;
	}
	if (Driver == EAusterityDriver::Player) return false;
	const float Speed = GetVelocity().Size() / 100;
	if (Speed > HailSpeed)
	{
		Notice(TEXT("Wait until it slows down"));
		return false;
	}
	const bool bOccupied = Driver != EAusterityDriver::Nobody;
	const TSharedPtr<FAusterityTransfer> Next = MakeShared<FAusterityTransfer>(*this, Person, true, Side, DriverRef.Get(), bOccupied);
	if (Next->bOwn)
	{
		const double Now = GetWorld()->GetTimeSeconds();
		if (Now - LastAsked > AskAgain) FirstAsked = Now;
		LastAsked = Now;
		Next->Deadline = FirstAsked + LongestWait;
	}
	if (Speed < 0.38f && !Next->Plan())
	{
		Notice(bOccupied ? TEXT("Driver's side blocked. Move to a clear door") : TEXT("Doors obstructed. Hold {call} to have it towed"));
		return false;
	}
	Transfer = Next;
	if (bOccupied)
		UAusterityEvents::Send(this, TEXT("vehicle.takeover"), Driver == EAusterityDriver::Militia ? TEXT("militia") : TEXT("civilian"), Transfer->Side,
			GetActorLocation(), this, Person);
	return true;
}

bool AAusterityCar::BeginLeaving(AActor* Person, int32 Side)
{
	if (!Person || Transfer || DriverRef.Get() != Person) return false;
	const float Speed = GetVelocity().Size() / 100;
	if (Speed > LeaveSpeed)
	{
		Notice(TEXT("Slow down to use the door"));
		return false;
	}
	const TSharedPtr<FAusterityTransfer> Next = MakeShared<FAusterityTransfer>(*this, Person, false, Side, nullptr, false);
	if (Speed < 0.38f && !Next->Plan())
	{
		Notice(TEXT("Doors obstructed. Move the car a little"));
		return false;
	}
	Transfer = Next;
	return true;
}

void AAusterityCar::CancelBoarding(AActor* Person)
{
	if (!Transfer || Transfer->Person != Person || !Transfer->IsApproaching()) return;
	Transfer->Trouble = nullptr;
	EndTransfer(EAusterityBoardingEnd::Cancelled);
}

bool AAusterityCar::BoardingPose(const AActor* Person, FAusterityBoardingPose& Out) const
{
	if (!Transfer || !Person) return false;
	if (Transfer->Person == Person)
	{
		Transfer->Pose(Out);
		return true;
	}
	if (Transfer->Driver == Person && Transfer->IsPulling() && !Transfer->IsApproaching())
	{
		Transfer->DriverPose(Out);
		return true;
	}
	return false;
}

void AAusterityCar::TakeSeat(AActor* Person)
{
	if (!Person) return;
	Transfer.Reset();
	FirstAsked = LastAsked = -100;
	DoorGoal[0] = DoorGoal[1] = 0;
	APawn* Body = Cast<APawn>(Person);
	APlayerController* Player = Body ? Cast<APlayerController>(Body->GetController()) : nullptr;
	SetDriver(Player ? EAusterityDriver::Player : EAusterityDriver::Civilian, Person);
	if (Player)
	{
		Player->Possess(this);
		Hand(*Player, Person, this, 0.55f, CurrentView);
	}
	Tell(Person, EAusterityBoardingEnd::Seated, SeatOrigin());
	UAusterityEvents::Send(this, TEXT("vehicle.enter"), NAME_None, Style, GetActorLocation(), this, Person);
}

/** The driver of a taken car is on the pavement. */
void AAusterityCar::ReleaseDriver()
{
	FAusterityBoardingPose Last;
	Transfer->DriverPose(Last);
	AActor* Out = DriverRef.Get();
	const FName Kind = Driver == EAusterityDriver::Militia ? TEXT("militia") : TEXT("civilian");
	SetDriver(EAusterityDriver::Nobody, nullptr);
	Tell(Out, EAusterityBoardingEnd::Outside, Last.Body);
	// Whoever owns the crowd can stand somebody here when the car had no body of its own.
	UAusterityEvents::Send(this, TEXT("vehicle.driver_out"), Kind, Last.Body.Rotator().Yaw, Last.Body.GetLocation(), this, Out);
}

void AAusterityCar::EndTransfer(EAusterityBoardingEnd End)
{
	const TSharedPtr<FAusterityTransfer> Was = Transfer;
	AActor* Person = Was->Person.Get();
	DoorGoal[0] = DoorGoal[1] = 0;
	if (End == EAusterityBoardingEnd::Seated)
	{
		TakeSeat(Person);
		return;
	}
	if (End == EAusterityBoardingEnd::Cancelled)
	{
		if (Was->Trouble) Notice(Was->Trouble);
		if (Was->bOccupied && Was->IsDriverOut() && DriverRef.IsValid()) ReleaseDriver();
		const bool bWalking = Was->IsApproaching();
		Transfer.Reset();
		if (!Person) return;
		if (Was->bEntering) Tell(Person, End, bWalking ? FTransform(Person->GetActorRotation(), Person->GetActorLocation() - FVector(0, 0, Person->GetSimpleCollisionHalfHeight())) : Was->Stand());
		else TakeSeat(Person);
		return;
	}
	const FTransform Where = Was->Stand();
	Transfer.Reset();
	SetEngine(false);
	SetDriver(EAusterityDriver::Nobody, nullptr);
	Tell(Person, End, Where);
	UAusterityEvents::Send(this, TEXT("vehicle.exit"), NAME_None, Style, GetActorLocation(), this, Person);
}

void AAusterityCar::MoveDoors(float Dt)
{
	if (Transfer)
	{
		const bool bWasPulling = Transfer->IsPulling();
		const FAusterityTransfer::EStep Step = Transfer->Tick(Dt);
		if (!Transfer) return;
		AActor* Person = Transfer->Person.Get();
		if (Step == FAusterityTransfer::EStep::Going)
		{
			const int32 Index = Transfer->Side > 0 ? 1 : 0;
			DoorGoal[Index] = Transfer->Opening();
			DoorGoal[1 - Index] = 0;
			// The body leads the way out, so the view goes with it. A car that stands still has no waiting phase to come out of.
			if (!Transfer->IsApproaching() && !Transfer->bEntering)
				if (APlayerController* Player = Cast<APlayerController>(Controller))
					if (APawn* Body = Cast<APawn>(Person))
					{
						Player->Possess(Body);
						Hand(*Player, this, Body, 0.6f, CurrentView);
					}
			if (Transfer->bOccupied && bWasPulling && !Transfer->IsPulling()) ReleaseDriver();
		}
		else EndTransfer(Step == FAusterityTransfer::EStep::Seated ? EAusterityBoardingEnd::Seated
			: Step == FAusterityTransfer::EStep::Outside ? EAusterityBoardingEnd::Outside : EAusterityBoardingEnd::Cancelled);
	}
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const float Was = Doors[Index];
		// A person's hand moves the door exactly. Otherwise it swings at its own pace.
		Doors[Index] = Transfer ? DoorGoal[Index] : FMath::FInterpConstantTo(Doors[Index], DoorGoal[Index], Dt, 2.6f);
		const bool bOpened = Was <= 0.02f && Doors[Index] > 0.02f, bShut = Was > 0.02f && Doors[Index] <= 0.02f;
		if (bOpened || bShut)
			UAusterityEvents::Send(this, TEXT("vehicle.door"), NAME_None, bOpened, DoorStand(Index ? 1 : -1).GetLocation(), this);
	}
}

// ---- Checkpoints ----

void AAusterityCar::SaveState(FJsonObject& Out) const
{
	const auto Numbers = [](const TArray<float>& From)
	{
		TArray<TSharedPtr<FJsonValue>> List;
		for (const float Value : From) List.Add(MakeShared<FJsonValueNumber>(Value));
		return List;
	};
	Out.SetStringField(TEXT("edition"), Edition);
	Out.SetNumberField(TEXT("fuel"), Fuel);
	Out.SetBoolField(TEXT("engine"), bEngine);
	Out.SetNumberField(TEXT("front"), Damage.Front);
	Out.SetNumberField(TEXT("rear"), Damage.Rear);
	Out.SetNumberField(TEXT("left"), Damage.Left);
	Out.SetNumberField(TEXT("right"), Damage.Right);
	Out.SetNumberField(TEXT("roof"), Damage.Roof);
	Out.SetNumberField(TEXT("coolant"), Damage.Coolant);
	Out.SetNumberField(TEXT("temperature"), Damage.Temperature);
	Out.SetNumberField(TEXT("toe"), Damage.Toe);
	Out.SetArrayField(TEXT("alignment"), Numbers(Damage.Alignment));
	Out.SetArrayField(TEXT("tyres"), Numbers(Damage.Tyres));
	Out.SetNumberField(TEXT("lost_wheels"), Damage.LostWheels);
	Out.SetNumberField(TEXT("lamps_out"), Damage.LampsOut);
	Out.SetNumberField(TEXT("glass_out"), Damage.GlassOut);
}

void AAusterityCar::LoadState(const FJsonObject& In)
{
	const auto Number = [&In](const TCHAR* Field, double Low, double High, double Default)
	{
		double Value = Default;
		In.TryGetNumberField(Field, Value);
		return FMath::IsFinite(Value) ? FMath::Clamp(Value, Low, High) : Default;
	};
	const auto Numbers = [&In](const TCHAR* Field, TArray<float>& Into, double Low, double High)
	{
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		In.TryGetArrayField(Field, List);
		for (int32 Index = 0; Index < Into.Num(); ++Index)
		{
			double Value = 0;
			if (List && List->IsValidIndex(Index)) (*List)[Index]->TryGetNumber(Value);
			Into[Index] = FMath::Clamp(Value, Low, High);
		}
	};
	if (FString Name; In.TryGetStringField(TEXT("edition"), Name) && Name != Edition)
	{
		Edition = Name;
		SetStyle(Style);
	}
	Fuel = Number(TEXT("fuel"), 0, 1, 1);
	Damage.Front = Number(TEXT("front"), 0, 1, 0);
	Damage.Rear = Number(TEXT("rear"), 0, 1, 0);
	Damage.Left = Number(TEXT("left"), 0, 1, 0);
	Damage.Right = Number(TEXT("right"), 0, 1, 0);
	Damage.Roof = Number(TEXT("roof"), 0, 1, 0);
	Damage.Coolant = Number(TEXT("coolant"), 0, 1, 1);
	Damage.Temperature = Number(TEXT("temperature"), 0, 1, 0);
	Damage.Toe = Number(TEXT("toe"), -0.035, 0.035, 0);
	Numbers(TEXT("alignment"), Damage.Alignment, -0.06, 0.06);
	Numbers(TEXT("tyres"), Damage.Tyres, 0, 1);
	Damage.LostWheels = Number(TEXT("lost_wheels"), 0, 63, 0);
	Damage.LampsOut = Number(TEXT("lamps_out"), 0, MAX_int32, 0);
	Damage.GlassOut = Number(TEXT("glass_out"), 0, MAX_int32, 0);
	bool bOn = false;
	if (In.TryGetBoolField(TEXT("engine"), bOn)) SetEngine(bOn);
	Dress->ShowDamage(*this);
}
