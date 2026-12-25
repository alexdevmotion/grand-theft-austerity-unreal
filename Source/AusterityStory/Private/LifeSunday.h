#pragma once

#include "CoreMinimal.h"
#include "AusterityState.h"
#include "Dom/JsonObject.h"
#include "StoryPlaces.h"

class UAusterityLife;

/**
 * Duminică pe șosea: the petrol queue by the 23 August works, a coupon for at most ten litres and one parcel. The last digit
 * on the plate decides which Sunday the car may drive. Fuel is paid out of the fee, so an empty coupon only ends the errand.
 */
class FLifeSunday
{
public:
	enum class EPhase : uint8 { None, Queue, Pump, Drive };
	struct FRun
	{
		const TCHAR* Title;
		const TCHAR* Cargo;
		const TCHAR* Detail;
		const TCHAR* Stop;
		/** „pare” and its English word. */
		const TCHAR* Word;
		const TCHAR* English;
		const TCHAR* Recipient;
		int32 Pay;
		int32 Budget;
	};
	struct FBill
	{
		int32 Base = 0, Fuel = 0, Clean = 0, Family = 0, Net = 0, Route = 0;
		double Kilometres = 0, Left = 0;
		FString Plate;
	};
	static constexpr double Interval = 5, Allowance = 10, Minimum = 5;

	explicit FLifeSunday(UAusterityLife& InLife) : Life(InLife) {}

	static const FRun& Run(int32 Route);
	/** Metres past the pump for a car in line, 0 at the front. */
	static double CarAt(int32 Index, double Age);
	/** The service road by metres, 0 at the pump. */
	static FStoryPose Lane(double Metres);
	/** 1 for an odd last digit. */
	static int32 Parity(const FString& Plate);
	static FString Plate(int32 Style, const FString& Edition, bool bOuting);
	/** The number on the car the player drives. */
	FString Plate() const;
	bool IsFamily() const;

	EPhase Phase() const { return Now; }
	int32 Route() const { return Way; }
	double Litres() const { return Taken; }
	double Remaining() const { return Left; }
	int32 Ahead() const;
	int32 Cost() const { return FMath::RoundToInt32(Taken * 9); }
	bool IsClean() const;
	bool HasArrived() const;
	FStoryPose Target() const;
	/** At the tail of the line, free to join. */
	bool CanJoin() const;
	bool IsLaneClear(const AActor* Ignore = nullptr) const;
	const TOptional<FBill>& Bill() const { return Receipt; }

	/** E at the wheel. True when it meant something here. */
	bool Use();
	/** Space in the queue. */
	void Advance();
	/** From the coupon: why not, or nothing. */
	FString Start(int32 Route);
	void Stop(const TCHAR* Why = TEXT("Delivery cancelled"));
	void Tick(double Seconds);
	void Clear();
	TOptional<FAusterityObjective> Status() const;

	TSharedPtr<FJsonObject> Save() const;
	void Load(const FJsonObject& Saved);

private:
	UAusterityLife& Life;
	EPhase Now = EPhase::None;
	int32 Way = 0;
	double Age = 0;
	bool bFlow = false;
	double Taken = 0, Left = 0, Metres = 0;
	/** Condition at the start and whether it has ever dropped. */
	int32 Whole = 0;
	bool bDamaged = false;
	TWeakObjectPtr<AActor> Car;
	FVector Before = FVector::ZeroVector;
	TOptional<FBill> Receipt;
	TWeakObjectPtr<AActor> Others[3];
	double RefillAt = 0, Clock = 0;

	void Join(int32 Route);
	void Park();
	void Forecourt();
	void Drive();
	void Deliver();
	void Reset();
	static void Move(AActor* Vehicle, double At);
};
