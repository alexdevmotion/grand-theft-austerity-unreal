#pragma once

#include "ChaosVehicleWheel.h"
#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "AusterityStockTrial.generated.h"

class AAusterityCar;
class AAusterityCourse;
class UAusterityChassis;
class UChaosWheeledVehicleMovementComponent;

UCLASS()
class UAusterityStockFrontWheel : public UChaosVehicleWheel
{
	GENERATED_BODY()
};

UCLASS()
class UAusterityStockRearWheel : public UChaosVehicleWheel
{
	GENERATED_BODY()
};

/** Epic's wheeled vehicle with the Scara B Dacia's body, mass, engine and gears. It exists for the comparison in docs/handling.md. */
UCLASS()
class AAusterityStockCar : public APawn
{
	GENERATED_BODY()

public:
	AAusterityStockCar();
	virtual void PreRegisterAllComponents() override;

	UPROPERTY() TObjectPtr<UAusterityChassis> Chassis;
	UPROPERTY() TObjectPtr<UChaosWheeledVehicleMovementComponent> Movement;
};

/** -StockTrial=<folder>: the same pedals and wheel for the stock vehicle and ours, side by side in the numbers. */
UCLASS()
class AAusterityStockTrial : public AActor
{
	GENERATED_BODY()

public:
	AAusterityStockTrial();
	virtual void Tick(float Dt) override;
	static void StartFromCommandLine(UWorld& World);
	static AAusterityStockTrial* Start(UWorld& World, const FString& Folder);
	bool IsRunning() const { return Test < 4; }

private:
	UPROPERTY() TObjectPtr<AAusterityCourse> Yard;
	UPROPERTY() TObjectPtr<AAusterityCar> Ours;
	UPROPERTY() TObjectPtr<AAusterityStockCar> Stock;
	FString Folder, Csv;
	int32 Test = 0;
	bool bStock = false;
	bool bPlaced = false;
	bool bExit = false;
	double Clock = 0, Mark = -1;
	FVector Last = FVector::ZeroVector;

	void Begin();
};
