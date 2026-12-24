#pragma once

#include "CoreMinimal.h"
#include "AusterityState.h"
#include "StoryPanels.h"
#include "StoryPlaces.h"
#include "StoryRules.h"
#include "Subsystems/WorldSubsystem.h"
#include "AusterityStory.generated.h"

class AAusterityCampaignSet;
class AAusterityStoryPoint;
struct FAusterityEvent;

/**
 * Runs the campaign. The rules decide, this puts it on the street: actors, lines, objectives, panels and checkpoints.
 * It starts on the event session.start or session.request with the id "story", "new" or "continue".
 */
UCLASS()
class UAusterityStory : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UAusterityStory* Get(const UObject* Context);

	virtual void OnWorldBeginPlay(UWorld& World) override;
	virtual void Deinitialize() override;
	virtual void Tick(float Seconds) override;
	virtual TStatId GetStatId() const override;

	/** From the bill. The old save stays until the first new checkpoint. */
	void Begin();
	/** From the last checkpoint. False when there is none. */
	bool Continue();
	bool HasCheckpoint() const;
	void Checkpoint();

	/** Put away the campaign, for an outing or the title. */
	void Stop();
	bool IsRunning() const { return bRunning; }
	/** Still waiting for the level around the starting point. */
	bool IsArriving() const { return Arrival.IsSet(); }
	const FStoryRules& Campaign() const { return Rules; }
	FName Stage() const;

	/** E at the marker of this stage. */
	void Use();
	void Detained();
	/** A car hit the Ministry gate. */
	void Ram(double MetresPerSecond, const FVector& Velocity);
	void TakeRelay(int32 Relay);
	void RideLift();
	/** Hot water at home, or at a river fountain numbered from 1. */
	void WarmUp(int32 Fountain = 0);
	void Share();
	void ShowDispatch();

	/** Where the campaign wants the player now. */
	TOptional<FVector> Target() const;
	AActor* Dacia() const { return Yellow.Get(); }
	/** Straight behind the wheel. */
	void Seat(AActor* Vehicle) { PutInCar(Vehicle); }

	TSharedRef<FJsonObject> Capture() const;
	void Restore(const FJsonObject& Saved);

private:
	FStoryRules Rules;
	bool bRunning = false;
	/** Rules events are being applied: hold back what they would trigger twice. */
	bool bApplying = false;
	bool bSaveDue = false;
	bool bFlowing = false;
	/** Panels. */
	FStoryPanelReply Reply;
	FString Answer;
	int32 Revision = 0;
	struct FNotice { int32 Minutes = 0; int32 Fines = 0; };
	TOptional<FNotice> Notice;
	/** Seconds until a line of the story may be talked over. */
	float LineLeft = 0;
	/** Highest recent speed: the car has already stopped when the gate is asked. */
	double RamSpeed = 0;
	float DownFor = 0;
	float SipWait = 0;

	struct FArrival
	{
		FVector At;
		float Waited = 0;
		TFunction<void()> Then;
	};
	TOptional<FArrival> Arrival;

	UPROPERTY() TObjectPtr<AAusterityCampaignSet> Set;
	UPROPERTY() TObjectPtr<AAusterityStoryPoint> Marker;
	UPROPERTY() TArray<TObjectPtr<AActor>> Points;
	TWeakObjectPtr<AActor> Yellow;
	/** The car the player drove last. */
	TWeakObjectPtr<AActor> Car;

	void OnSession(const FAusterityEvent& Event);
	void OnDetained(const FAusterityEvent& Event);
	void OnPanelAction(FName Panel, const FString& ActionJson);
	void OnStars(int32 Stars, bool bSearching);

	void Apply(const TArray<AusEvent>& Events);
	void EnterStage(uint32 Old, uint32 Next);
	void Present(bool bLoaded);
	void OpenPanel(int32 Panel);
	void RefreshPanel();
	void AnswerNotice(const FString& Choice);
	void SayLine(const FAusterityLine& Line);
	void UpdateObjective();
	void PlaceMarker();
	void LookAround();
	void ArriveAt(const FVector& At, TFunction<void()> Then);
	void BuildSet();
	void ClearSet();
	void Toast(const FString& Text, float Seconds = 2.7f) const;
	void Receipt(const TSharedPtr<FJsonObject>& Slip, float Seconds) const;
	void Cue(FName Id) const;

	UAusterityState* State() const { return UAusterityState::Get(this); }
	APawn* Player() const;
	/** Soles or tyres. */
	FVector Where() const;
	bool IsDriving() const;
	void PutOnFoot(const FVector& Ground, float Yaw);
	void PutInCar(AActor* Vehicle);
	FVector Footing(const FVector& Ground) const;
	AActor* SpawnCar(int32 Style, const FTransform& At, bool bSettle = true);
	double Metres(const TCHAR* Site) const;
};
