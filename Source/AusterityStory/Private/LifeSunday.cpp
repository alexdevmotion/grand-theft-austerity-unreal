#include "LifeSunday.h"

#include "AusterityAxes.h"
#include "AusterityEvents.h"
#include "AusterityInterfaces.h"
#include "AusterityLife.h"
#include "AusterityNight.h"
#include "AusterityPlan.h"
#include "AusterityStory.h"
#include "Engine/World.h"
#include "LifeData.h"
#include "StoryActors.h"
#include "StoryWorld.h"

using StoryJson::Child;
using StoryJson::Number;

namespace
{
	const FLifeSunday::FRun Runs[] = {
		{ TEXT("Satul Nou"), TEXT("Medicamente pentru bunica"), TEXT("Take Grandma her parcel at the village gate."), TEXT("village"), TEXT("pare"), TEXT("even"), TEXT("Bunica Ana"), 153, 7 },
		{ TEXT("Casa Scînteii"), TEXT("Șpalturile de duminică"), TEXT("Bring the proofs to the printer’s entrance."), TEXT("press"), TEXT("impare"), TEXT("odd"), TEXT("Tipograful Marin"), 177, 8 },
	};
	/** ARO 10, Dacia 1100 and the Dacia of a family on holiday wait at the pump. */
	const int32 Customers[] = { 24, 22, 26 };

	double Ease(double T)
	{
		T = FMath::Clamp(T, 0.0, 1.0);
		return T * T * (3 - 2 * T);
	}
	const IAusterityVehicle* Wheel(const AActor* Vehicle) { return Cast<IAusterityVehicle>(Vehicle); }
	double Pace(const AActor* Vehicle) { return Wheel(Vehicle) ? FMath::Abs(Wheel(Vehicle)->VehicleStatus().SpeedKmh) / 3.6 : 0; }
}

const FLifeSunday::FRun& FLifeSunday::Run(int32 Route) { return Runs[FMath::Clamp(Route, 0, 1)]; }

/** Every driver waits for the car ahead to pull away first. */
double FLifeSunday::CarAt(int32 Index, double Age)
{
	const double Away = Age - Index * Interval - 2;
	if (Away > 0 && Index < 3) return Away < 2 ? 2 * Away * Away : 8 * (Away - 1);
	double M = -6 * Index;
	for (int32 I = 0; I < Index; I++) M += 6 * Ease((Age - Interval * I - 2.66 - I * 0.04) / 2.26);
	return M;
}

FStoryPose FLifeSunday::Lane(double Metres)
{
	constexpr double Northbound = -704 + 2.36, Turn = -696 - Northbound, Arc = UE_DOUBLE_HALF_PI * Turn;
	double X = -674 - Metres, Z = 360, Yaw = UE_DOUBLE_HALF_PI;
	if (const double D = Metres - 22; D >= Arc)
	{
		X = Northbound;
		Z = 360 - Turn - (D - Arc);
		Yaw = 0;
	}
	else if (D > 0)
	{
		const double Theta = D / Turn;
		X = -696 - Turn * FMath::Sin(Theta);
		Z = 360 - Turn * (1 - FMath::Cos(Theta));
		Yaw = UE_DOUBLE_HALF_PI - Theta;
	}
	FStoryPose Out;
	Out.At = AusterityAxes::FromRefGround(X, Z);
	Out.Yaw = AusterityAxes::YawFromRef(Yaw);
	return Out;
}

int32 FLifeSunday::Parity(const FString& Plate)
{
	for (int32 I = Plate.Len() - 1; I >= 0; I--)
		if (FChar::IsDigit(Plate[I])) return (Plate[I] - TEXT('0')) % 2;
	return 0;
}

FString FLifeSunday::Plate(int32 Style, const FString& Edition, bool bOuting)
{
	const TSharedPtr<FJsonObject> Plates = Child(*FLifeData::Get().Root, TEXT("plates"));
	const TSharedPtr<FJsonObject> Special = Plates ? Child(*Plates, TEXT("editions")) : nullptr;
	const TSharedPtr<FJsonObject> Outing = Plates ? Child(*Plates, TEXT("outing")) : nullptr;
	FString Out;
	if (Special && !Edition.IsEmpty() && Special->TryGetStringField(Edition, Out)) return Out;
	const FString Key = FString::FromInt(Style);
	if (Outing && bOuting && Outing->TryGetStringField(Key, Out)) return Out;
	if (const TSharedPtr<FJsonObject> Standard = Plates ? Child(*Plates, TEXT("standard")) : nullptr) Standard->TryGetStringField(Key, Out);
	return Out;
}

FString FLifeSunday::Plate() const
{
	const AActor* Vehicle = UAusterityState::Get(&Life)->PlayerVehicle.Get();
	return Wheel(Vehicle) ? Plate(Wheel(Vehicle)->VehicleStatus().Style, StoryActors::Read(Vehicle, TEXT("Edition")), Life.Mode() == UAusterityLife::EMode::Outing) : FString();
}

bool FLifeSunday::IsFamily() const { return StoryActors::Read(UAusterityState::Get(&Life)->PlayerVehicle.Get(), TEXT("Edition")) == TEXT("prize"); }
int32 FLifeSunday::Ahead() const { return Now == EPhase::Queue ? FMath::Max(1, 3 - FMath::FloorToInt32(Age / Interval)) : 0; }
bool FLifeSunday::IsClean() const { return Car.IsValid() && !bDamaged && FMath::RoundToInt32(Wheel(Car.Get())->VehicleStatus().Condition) >= Whole; }

FStoryPose FLifeSunday::Target() const
{
	if (const TSharedPtr<FJsonObject> Stops = Child(*FLifeData::Get().Root, TEXT("sunday")))
		if (const TSharedPtr<FJsonObject> At = Child(*Stops, Run(Way).Stop)) return FStoryPlaces::Pose(*At);
	return {};
}

bool FLifeSunday::HasArrived() const { return Now == EPhase::Drive && FVector::Dist2D(StoryWorld::Where(&Life), Target().At) < 1300; }

bool FLifeSunday::CanJoin() const
{
	const UAusterityState* State = UAusterityState::Get(&Life);
	const UAusterityStory* Story = UAusterityStory::Get(&Life);
	if (Now != EPhase::None || !State->PlayerVehicle.IsValid() || State->Stars() || UAusterityNight::Get(&Life)->IsActive() || UAusterityPlan::Get(&Life)->IsBusy()) return false;
	if (Story->IsRunning() && Story->IsRestricted()) return false;
	const FVector Here = AusterityAxes::ToRef(StoryWorld::Where(&Life)), Tail = AusterityAxes::ToRef(Lane(-18).At);
	return FMath::Abs(Here.X - Tail.X) < 10.5 && FMath::Abs(Here.Z - Tail.Z) < 6.8;
}

/** Cashier and queue agree that this car can reach the pump. */
bool FLifeSunday::IsLaneClear(const AActor* Ignore) const
{
	const UWorld* World = Life.GetWorld();
	FCollisionQueryParams Except(SCENE_QUERY_STAT(StoryPecoLane), false, Ignore);
	for (const TWeakObjectPtr<AActor>& Other : Others) Except.AddIgnoredActor(Other.Get());
	Except.AddIgnoredActor(StoryWorld::Player(&Life));
	const FCollisionObjectQueryParams Moving(ECC_TO_BITFIELD(ECC_Vehicle) | ECC_TO_BITFIELD(ECC_PhysicsBody));
	for (int32 M = -18; M <= 4; M += 2)
	{
		const FStoryPose At = Lane(M);
		if (World->OverlapAnyTestByObjectType(At.At + FVector(0, 0, 110), FRotator(0, At.Yaw, 0).Quaternion(), Moving, FCollisionShape::MakeBox(FVector(200, 80, 55)), Except)) return false;
	}
	return true;
}

bool FLifeSunday::Use()
{
	const AActor* Vehicle = UAusterityState::Get(&Life)->PlayerVehicle.Get();
	if (Now == EPhase::Queue)
	{
		Advance();
		return true;
	}
	if (Now == EPhase::Pump)
	{
		if (!bFlow)
		{
			bFlow = true;
			StoryWorld::Cue(&Life, TEXT("key"));
		}
		else if (Taken < Minimum) StoryWorld::Toast(&Life, FString::Printf(TEXT("Minimum 5 L   /   %d L recommended"), Run(Way).Budget));
		else Drive();
		return true;
	}
	if (Now == EPhase::Drive)
	{
		if (!HasArrived()) return false;
		if (Pace(Vehicle) < 2) Deliver();
		else StoryWorld::Toast(&Life, TEXT("Stop to deliver"));
		return true;
	}
	if (!CanJoin()) return false;
	const FAusterityVehicleStatus Status = Wheel(Vehicle)->VehicleStatus();
	const FString Edition = StoryActors::Read(Vehicle, TEXT("Edition"));
	const FVector Size = Vehicle->GetComponentsBoundingBox().GetSize();
	if (Pace(Vehicle) > 4.5) StoryWorld::Toast(&Life, TEXT("Slow down at the end of the line"));
	else if (FMath::Max(Size.X, Size.Y) > 640 || Edition == TEXT("cruiser") || Edition == TEXT("patrol") || Status.Style == 31)
		StoryWorld::Toast(&Life, TEXT("Private cars only   /   Borrow a Dacia at the PECO window"));
	else if (Status.Condition <= 0) StoryWorld::Toast(&Life, TEXT("Repair first   /   Hold T"));
	else Life.Show(TEXT("coupon"));
	return true;
}

FString FLifeSunday::Start(int32 Route)
{
	AActor* Vehicle = UAusterityState::Get(&Life)->PlayerVehicle.Get();
	if (!CanJoin() || !Vehicle || Pace(Vehicle) > 4.5) return TEXT("Drive to the tail of the queue first.");
	if (Route != Parity(Plate())) return FString::Printf(TEXT("The last digit on %s is %s. Pick the other Sunday."), *Plate(), Run(1 - Route).English);
	if (!IsLaneClear(Vehicle)) return TEXT("The lane is blocked. Clear the approach before joining the queue.");
	Life.Close();
	UAusterityPlan::Get(&Life)->Track(NAME_None);
	Join(Route);
	StoryWorld::Cue(&Life, TEXT("stamp"));
	return FString();
}

void FLifeSunday::Join(int32 Route)
{
	Car = UAusterityState::Get(&Life)->PlayerVehicle.Get();
	Whole = FMath::RoundToInt32(Wheel(Car.Get())->VehicleStatus().Condition);
	bDamaged = bFlow = false;
	Way = Route;
	Age = Taken = Left = Metres = RefillAt = 0;
	Now = EPhase::Queue;
	Receipt.Reset();
	// The line takes the wheel until the pump.
	UAusterityState::Get(&Life)->bPlayerLocked = true;
	Park();
	Forecourt();
}

void FLifeSunday::Advance()
{
	if (Now != EPhase::Queue) return;
	Age = FMath::Min(Interval * 3, Interval * (FMath::FloorToDouble(Age / Interval) + 1));
	Park();
	Forecourt();
	if (Age >= Interval * 3) Now = EPhase::Pump;
}

void FLifeSunday::Move(AActor* Vehicle, double At)
{
	if (!Vehicle) return;
	const FStoryPose Spot = Lane(At);
	FVector Ground = Spot.At;
	Ground.Z = StoryActors::Ground(Vehicle->GetWorld(), Ground, { Vehicle }).Get(Vehicle->GetActorLocation().Z);
	Vehicle->SetActorLocationAndRotation(Ground, FRotator(0, Spot.Yaw, 0), false, nullptr, ETeleportType::TeleportPhysics);
}

void FLifeSunday::Park() { Move(Car.Get(), CarAt(3, Age)); }

void FLifeSunday::Drive()
{
	bFlow = false;
	Now = EPhase::Drive;
	Taken = FMath::RoundToDouble(Taken * 100) / 100;
	Left = Taken;
	Before = Car->GetActorLocation();
	UAusterityState::Get(&Life)->bPlayerLocked = false;
	Life.TrackPlace(TEXT("sunday"), Target().At);
	StoryWorld::Cue(&Life, TEXT("stamp"));
	StoryWorld::Toast(&Life, FString::Printf(TEXT("%s   /   %.1f L   ·   %d lei"), Run(Way).Title, Taken, Cost()));
}

void FLifeSunday::Deliver()
{
	FBill Out;
	Out.Route = Way;
	Out.Base = Run(Way).Pay;
	Out.Fuel = Cost();
	Out.Clean = IsClean() ? 25 : 0;
	Out.Family = IsFamily() ? 24 : 0;
	Out.Net = Out.Base + Out.Clean + Out.Family - Out.Fuel;
	Out.Kilometres = Metres / 1000;
	Out.Left = Left;
	Out.Plate = Plate();
	if (!Life.Pocket.FinishSunday(Way, Out.Net))
	{
		StoryWorld::Toast(&Life, TEXT("Check your wallet and press E again."));
		return;
	}
	Reset();
	Receipt = Out;
	Life.Untrack();
	StoryWorld::Cue(&Life, TEXT("delivered"));
	UAusterityEvents::Send(&Life, TEXT("feat"), TEXT("sunday"));
	Life.Show(TEXT("waybill"));
}

void FLifeSunday::Stop(const TCHAR* Why)
{
	if (Now == EPhase::None) return;
	Reset();
	Life.Untrack();
	StoryWorld::Toast(&Life, FString(Why) + TEXT("   /   No fuel charge"), 4.4f);
}

void FLifeSunday::Reset()
{
	if (Now == EPhase::Queue || Now == EPhase::Pump) UAusterityState::Get(&Life)->bPlayerLocked = false;
	Now = EPhase::None;
	Car.Reset();
	bFlow = false;
	RefillAt = Clock + 12;
	for (TWeakObjectPtr<AActor>& Other : Others)
	{
		if (Other.IsValid()) Other->Destroy();
		Other.Reset();
	}
}

void FLifeSunday::Clear()
{
	Reset();
	Receipt.Reset();
	RefillAt = 0;
}

/** Three drivers wait at the pump while anybody is near enough to see them. */
void FLifeSunday::Forecourt()
{
	const FVector Pump = Lane(0).At, Here = StoryWorld::Where(&Life);
	const bool bAway = FVector::Dist2D(Here, Pump) > 11100 || (Now == EPhase::Drive && Age > 34) || Clock < RefillAt;
	// Nobody is put into a line that the player's own car stands in.
	const AActor* Mine = UAusterityState::Get(&Life)->PlayerVehicle.Get();
	const FVector Ref = AusterityAxes::ToRef(Mine ? Mine->GetActorLocation() : FVector::ZeroVector);
	const bool bTaken = Now == EPhase::None && Mine && Ref.X > -678 && Ref.X < -659 && FMath::Abs(Ref.Z - 360) < 2.5;
	for (int32 I = 0; I < 3; I++)
	{
		const double M = CarAt(I, Now == EPhase::None ? 0 : Age);
		AActor* Other = Others[I].Get();
		if (bAway || M > 21)
		{
			if (Other) Other->Destroy();
			Others[I].Reset();
			continue;
		}
		if (!Other)
		{
			const FStoryPose Spot = Lane(M);
			if (bTaken || !StoryActors::Ground(Life.GetWorld(), Spot.At)) continue;
			Other = StoryWorld::SpawnCar(&Life, Customers[I], Spot.Transform());
			if (!Other) continue;
			Others[I] = Other;
			if (IAusterityVehicle* Customer = Cast<IAusterityVehicle>(Other)) Customer->SetEngine(false);
		}
		if (Now != EPhase::None) Move(Other, M);
	}
}

void FLifeSunday::Tick(double Seconds)
{
	Clock += Seconds;
	UAusterityState* State = UAusterityState::Get(&Life);
	if (Now != EPhase::None && (!Car.IsValid() || State->PlayerVehicle != Car || State->Stars() || Wheel(Car.Get())->VehicleStatus().Condition <= 0))
		Stop(State->Stars() ? TEXT("Delivery interrupted") : TEXT("Delivery cancelled"));
	if (Now != EPhase::None) Age += Seconds;
	if (Now == EPhase::Queue)
	{
		Park();
		if (Age >= Interval * 3) Now = EPhase::Pump;
	}
	else if (Now == EPhase::Pump && bFlow)
	{
		Taken = FMath::Min(Allowance, Taken + Seconds * 1.52);
		if (Taken >= Allowance) Drive();
	}
	else if (Now == EPhase::Drive)
	{
		// A repair mends the car and not the lost bonus.
		const FAusterityVehicleStatus Status = Wheel(Car.Get())->VehicleStatus();
		if (FMath::RoundToInt32(Status.Condition) < Whole) bDamaged = true;
		const FVector Here = Car->GetActorLocation();
		const double Gap = FVector::Dist2D(Before, Here) / 100;
		Before = Here;
		if (Gap > 10) return Stop(TEXT("Delivery interrupted"));
		Metres += Gap;
		const double Fast = FMath::Max(0.0, Pace(Car.Get()) - 15);
		Left = FMath::Max(0.0, Left - Gap * (0.00232 + Fast * Fast * 0.0000028 + FMath::Abs(Status.Slip) * 0.0014 + Status.EngineLoad * 0.00038));
		if (Left <= 0.00001 && !HasArrived()) Stop(TEXT("Coupon spent. Back to free roam"));
	}
	Forecourt();
}

TOptional<FAusterityObjective> FLifeSunday::Status() const
{
	FAusterityObjective Out;
	Out.Id = TEXT("sunday");
	if (Now == EPhase::None)
	{
		if (!CanJoin()) return {};
		Out.Act = TEXT("PECO   /   ") + Plate();
		Out.Title = TEXT("Duminică pe șosea");
		Out.Hint = Pace(UAusterityState::Get(&Life)->PlayerVehicle.Get()) > 4.5 ? TEXT("Slow down for PECO.") : TEXT("E for a Sunday delivery.");
		return Out;
	}
	const FRun& Trip = Run(Way);
	Out.Act = TEXT("PECO   /   ") + Plate();
	if (Now == EPhase::Queue)
	{
		Out.Title = FString::Printf(TEXT("%d ahead of you"), Ahead());
		Out.Hint = TEXT("The line moves on its own. E for the next place.");
	}
	else if (Now == EPhase::Pump)
	{
		Out.Title = bFlow ? FString::Printf(TEXT("%.2f L   ·   %d lei"), Taken, Cost()) : FString(TEXT("Bon de benzină"));
		Out.Hint = bFlow ? FString::Printf(TEXT("E to stop at about %d L. A full tank buys a detour."), Trip.Budget) : FString(TEXT("E to start. Fuel costs 9 lei/L from the delivery fee."));
		Out.Progress = Taken / Allowance;
	}
	else
	{
		Out.Act = Trip.Cargo;
		Out.Title = Trip.Title;
		Out.Hint = HasArrived() ? FString(TEXT("Stop by the kerb and press E.")) : FString::Printf(TEXT("%s %.1f L left. Ease off to save fuel."), Trip.Detail, Left);
		Out.Progress = Taken > 0 ? Left / Taken : -1;
		Out.bHasMarker = true;
		Out.Marker = Target().At;
	}
	return Out;
}

TSharedPtr<FJsonObject> FLifeSunday::Save() const
{
	if (Now == EPhase::None) return nullptr;
	const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	Out->SetNumberField(TEXT("litres"), Taken);
	if (Now == EPhase::Drive)
	{
		Out->SetNumberField(TEXT("remaining"), Left);
		Out->SetNumberField(TEXT("metres"), Metres);
		Out->SetBoolField(TEXT("clean"), IsClean());
		Out->SetNumberField(TEXT("condition"), Whole);
	}
	else
	{
		Out->SetNumberField(TEXT("age"), Age);
		Out->SetBoolField(TEXT("flow"), bFlow);
	}
	return Out;
}

/** Malformed numbers start the errand over and leave the car where it is. */
void FLifeSunday::Load(const FJsonObject& Saved)
{
	const UAusterityState* State = UAusterityState::Get(&Life);
	AActor* Vehicle = State->PlayerVehicle.Get();
	if (!Wheel(Vehicle) || State->Stars() || Wheel(Vehicle)->VehicleStatus().Condition <= 0) return;
	const double Fuel = Number(Saved, TEXT("litres"), -1);
	if (Saved.HasField(TEXT("remaining")))
	{
		const double Rest = Number(Saved, TEXT("remaining"), -1), Far = Number(Saved, TEXT("metres"), -1), Good = Number(Saved, TEXT("condition"), -1);
		if (Rest < 0 || Rest > Fuel || Fuel < Minimum || Fuel > Allowance || Good < 0 || Good > 100 || Far < 0 || Far > Fuel / 0.00232 + 10) return;
		Car = Vehicle;
		Way = Parity(Plate());
		Age = Interval * 3 + 34;
		Whole = FMath::RoundToInt32(Good);
		bDamaged = !StoryJson::Flag(Saved, TEXT("clean"));
		Taken = Fuel;
		Left = Rest;
		Metres = Far;
		Before = Vehicle->GetActorLocation();
		Now = EPhase::Drive;
		Life.TrackPlace(TEXT("sunday"), Target().At);
		return;
	}
	const double Waited = Number(Saved, TEXT("age"), -1);
	const bool bRunning = StoryJson::Flag(Saved, TEXT("flow"));
	if (Waited < 0 || Fuel < 0 || Fuel >= Allowance || (Waited < Interval * 3 && bRunning) || (!bRunning && Fuel != 0)) return;
	Join(Parity(Plate()));
	Age = FMath::Min(Waited, Interval * 3 + 34);
	Taken = Fuel;
	bFlow = bRunning;
	Now = Age < Interval * 3 ? EPhase::Queue : EPhase::Pump;
	Park();
}
