#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "AusterityGarage.generated.h"

class AAusterityCar;
class UInstancedStaticMeshComponent;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;
struct FAusterityEvent;

UENUM(BlueprintType)
enum class EAusterityGarageDrive : uint8
{
	Sunset,
	Night,
	/** Five stars from the first metre. The time to lose them is the record. */
	Pursuit
};

/**
 * Atelier 06: one car on a turntable, drawn into a texture for the garage page. Doors, bonnet and boot open,
 * and a dented copy of the car can be shown without hurting anybody's car.
 */
UCLASS()
class AUSTERITYVEHICLES_API AAusterityTurntable : public AActor
{
	GENERATED_BODY()

public:
	AAusterityTurntable();
	virtual void Tick(float Dt) override;

	void Show(int32 Style, const FString& Edition = FString());
	/** Degrees, from the mouse or stick. The table turns slowly by itself until somebody does. */
	void Turn(float Yaw, float Pitch);
	void Zoom(float By) { Closer = FMath::Clamp(Closer * FMath::Pow(1.12f, By), 0.6f, 2.4f); }
	void OpenDoors(bool bOpen) { bDoors = bOpen; }
	void ShowDamage(bool bShow);
	UTextureRenderTarget2D* Picture() const { return Image; }
	AAusterityCar* Exhibit() const { return Car; }
	/** -Atelier=<folder> -AtelierCars=0,7 saves each car closed, open and dented, then quits. */
	void Film(const FString& Folder, const TArray<int32>& Styles);

private:
	UPROPERTY() TObjectPtr<AAusterityCar> Car;
	UPROPERTY() TObjectPtr<USceneCaptureComponent2D> Eye;
	UPROPERTY() TObjectPtr<UTextureRenderTarget2D> Image;
	float Angle = 146, Height = 9, Closer = 1, Reach = 0;
	float Open = 0;
	float Alone = 0;
	bool bDoors = false;
	bool bDented = false;
	FString FilmFolder;
	TArray<int32> FilmStyles;
	int32 FilmStep = 0, FilmFrames = 0;

	void Build();
	void FilmNext();
};

/** Garage drives: any car, right now, without touching the campaign. Also starts the handling course. */
UCLASS()
class AUSTERITYVEHICLES_API UAusterityGarage : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UAusterityGarage* Get(const UObject* WorldContext);
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }

	/** Put the player in this car at Scara B. Works in the running level too. */
	UFUNCTION(BlueprintCallable, Category = "Austerity") AAusterityCar* StartDrive(int32 Style, EAusterityGarageDrive Mode);
	/** Seconds of the best escape from five stars in this car. 0 when it has none. */
	UFUNCTION(BlueprintCallable, Category = "Austerity") float BestEscape(int32 Style) const;
	bool IsDriving() const { return Ride.IsValid(); }

	/** The inspection bay, made on first use. */
	AAusterityTurntable* Turntable();

private:
	TWeakObjectPtr<AAusterityCar> Ride;
	UPROPERTY(Transient) TObjectPtr<AAusterityTurntable> Table;
	FTransform StartPlace;
	EAusterityGarageDrive Mode = EAusterityGarageDrive::Sunset;
	double Began = 0;
	bool bChased = false;
	FDelegateHandle Stars;

	void OnSession(const FAusterityEvent& Event);
	void OnShow(const FAusterityEvent& Event);
	void OnDetained(const FAusterityEvent& Event);
	void OnStars(int32 Count, bool bSearching);
	void Sky(float Hour, FName Preset) const;
	void Seat(AAusterityCar& Car) const;
	void StartCourse();
};
