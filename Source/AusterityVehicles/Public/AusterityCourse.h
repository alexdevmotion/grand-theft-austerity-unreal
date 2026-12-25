#pragma once

#include "CoreMinimal.h"
#include "AusterityCarTypes.h"
#include "AusterityInterfaces.h"
#include "GameFramework/Actor.h"
#include "AusterityCourse.generated.h"

class AAusterityCar;
class FJsonObject;
class UPhysicalMaterial;
class UProceduralMeshComponent;
class UStaticMeshComponent;

/** A line to drive along, sampled every half metre. World centimetres. */
struct AUSTERITYVEHICLES_API FAusterityLine3
{
	TArray<FVector> Points;
	/** Signed curvature, 1/m, positive to the right, and distance from the start, m. */
	TArray<double> Bend, Along;

	double Length() const { return Along.Num() ? Along.Last() : 0; }
	FVector At(double Metres) const;
	double BendAt(double Metres) const;
	/** Distance along the line of the point nearest to P, searching near Hint. */
	double Nearest(const FVector& P, double Hint) const;
	void Finish();
};

/**
 * Follows a line the way a careful driver does: looks ahead, brakes for the bend and feeds the wheel in.
 * It only writes FAusterityDriveInput. Traffic can use it too.
 */
class AUSTERITYVEHICLES_API FAusterityDriverModel
{
public:
	/** Cornering the driver is willing to use, m/s2, and braking. */
	double Cornering = 5.0;
	double Braking = 5.0;
	double Pace = 14;
	bool bStopAtEnd = false;
	/** Presses keys in place of moving a stick. */
	bool bKeys = false;

	FAusterityDriveInput Follow(const AAusterityCar& Car, const FAusterityLine3& Line, float Dt);
	double Progress = 0;
	/** Metres from the line, positive to the right of it. */
	double Error = 0;

private:
	double Sum = 0;
};

/** The handling course: a yard with every awkward thing a road can do, built from Data/vehicles/course.json. */
UCLASS()
class AUSTERITYVEHICLES_API AAusterityCourse : public AActor
{
	GENERATED_BODY()

public:
	AAusterityCourse();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;

	/** Everything is built relative to the actor. */
	UPROPERTY(EditAnywhere, Category = "Austerity") bool bLights = true;

	/**
	 * Drive the sections and write one CSV per run to Folder.
	 * Tapes recorded in the first run are replayed when bReplay is set.
	 */
	void Run(const TArray<int32>& Styles, const TArray<FString>& Weather, const TArray<FString>& Only, const FString& Folder, bool bReplay, bool bKeys);
	bool IsRunning() const { return Job.IsSet(); }
	/**
	 * Starts a course from the command line of a game with nothing else in it:
	 * -Course=<folder> [-CourseCars=0,7] [-CourseWeather=dry,wet] [-CourseOnly=slalom,kerb] [-CourseReplay] [-CourseKeys]
	 * [-CourseView=chase|cockpit|bonnet] [-CourseShots=<seconds between pictures>] [-CourseExit]
	 */
	static void StartFromCommandLine(UWorld& World);
	FTransform StartOf(const FString& Section) const;
	/** The yard lies where the city has pavements. A measured run must not meet a passer-by. */
	static void KeepPeopleOut();

private:
	struct FTapeKey { double Time; FAusterityDriveInput Input; };
	struct FRun
	{
		int32 Style = 0;
		FString Weather;
		TSharedPtr<FJsonObject> Section;
		FString Id() const;
	};
	struct FJob
	{
		TArray<FRun> Runs;
		int32 Next = 0;
		FString Folder;
		bool bReplay = false;
		bool bKeys = false;
	};
	TSharedPtr<FJsonObject> Plan;
	TOptional<FJob> Job;
	UPROPERTY(Transient) TObjectPtr<AAusterityCar> Car;
	UPROPERTY(Transient) TMap<FString, TObjectPtr<UPhysicalMaterial>> Grounds;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Cones;
	TMap<FString, FAusterityLine3> Roads;
	FAusterityLine3 Line;
	FAusterityDriverModel Hand;
	TArray<FTapeKey> Tape;
	/** What was driven this time, saved as the next tape. */
	TArray<FTapeKey> Recorded;
	int32 TapeAt = 0;
	TArray<FAusterityCarFrame> Log;
	FDelegateHandle Listen;
	double Clock = 0;
	double Settle = 0;
	/** Seconds between pictures, 0 for none. */
	double ShotEvery = 0;
	bool bTurnView = false;
	double NextShot = 0;
	int32 Shots = 0;
	/** Set when a section reaches the moment that matters: the brake goes on, the throttle lifts. */
	double Mark = -1;
	FVector MarkPlace = FVector::ZeroVector;
	int32 Phase = 0;
	bool bDriving = false;

	void Build();
	void Light();
	UPhysicalMaterial* Ground(const FString& Name);
	void AddBlock(const TSharedPtr<FJsonObject>& Item);
	void AddRoad(const TSharedPtr<FJsonObject>& Item);
	void AddHole(const TSharedPtr<FJsonObject>& Item);
	static FAusterityLine3 Trace(const FVector& Start, double Yaw, const TArray<TSharedPtr<FJsonValue>>& Path);
	void Begin(const FRun& Run);
	void Finish();
	FAusterityDriveInput Drive(const FRun& Run, float Dt);
	void OnStep(const FAusterityCarFrame& Frame);
	void WriteSummary() const;
	FString Summary;
};
