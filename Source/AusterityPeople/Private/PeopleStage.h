#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PeopleStage.generated.h"

class AAusterityPerson;
class AAusterityPlayer;

/**
 * A lit floor with boxes, stairs and people, for looking at them without the city. Runs only with
 * -PeopleStage=<lineup|faces|moves|player|fight|car|all> and writes pictures to Saved/People, then quits:
 *
 *     Tools/ue game /Engine/Maps/Entry -PeopleStage=lineup -ResX=1600 -ResY=900 -windowed -RenderOffscreen
 *
 * On /Game/Maps/Romania the scene is town: the crowd in the real streets, with frame times.
 */
UCLASS()
class UPeopleStage : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& World) override;
	virtual void Tick(float Dt) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPeopleStage, STATGROUP_Tickables); }

private:
	struct FStep
	{
		TFunction<void()> Do;
		float Wait = 0;
		FString Picture;
	};
	TArray<FStep> Steps;
	int32 Step = -1;
	float Left = 2.5f;
	int32 Fails = 0;
	UPROPERTY() TArray<TObjectPtr<AActor>> Set;
	UPROPERTY() TObjectPtr<AActor> Lens;
	bool bLens = true;

	AAusterityPlayer* Player() const;
	void Then(TFunction<void()> Do, float Wait = 0.1f, const FString& Picture = FString());
	AAusterityPerson* Person(FName Id, const FVector& At, float Yaw);
	void Box(const FVector& At, const FVector& Size, float Shade = 0.35f, float Yaw = 0);
	void Look(const FVector& From, const FVector& To, float Field);
	void Play();
	void Clear();
	void Check(bool bGood, const TCHAR* What);
	void Lineup();
	void Faces();
	void Moves();
	void OnFoot();
	void Brawl();
	void Wheels();
	void Town();
	void Nerves();
	void Clothes();
	void Talk();
	void Stairwell();
	AActor* Car(int32 Style, const FVector& At, float Yaw);
	/** Frame times while Measuring, in ms. */
	/** The whole frame, the game thread, the render thread and the GPU, in milliseconds. */
	TArray<float> Times[4];
	bool bMeasure = false;
};
