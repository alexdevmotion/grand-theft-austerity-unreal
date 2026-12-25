#pragma once

#include "CoreMinimal.h"
#include "AusterityState.h"
#include "StoryCoda.h"
#include "StoryPanels.h"
#include "StoryPlaces.h"
#include "StoryRules.h"
#include "StoryWorld.h"
#include "Subsystems/WorldSubsystem.h"
#include "AusterityStory.generated.h"

class AAusterityAftermath;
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
	/** Write a checkpoint as soon as the frame is done. */
	void SaveSoon() { bSaveDue = bRunning; }

	/** Put away the campaign, for an outing or the title. */
	void Stop();
	bool IsRunning() const { return bRunning; }
	/** Still waiting for the level around the starting point. */
	bool IsArriving() const { return Arrival.IsActive(); }
	const FStoryRules& Campaign() const { return Rules; }
	const FStoryCoda& Ending() const { return Coda; }
	FName Stage() const;
	/** The mission needs both hands: no shopping, no bus. */
	bool IsRestricted() const;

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
	AAusterityAftermath* Aftermath() const { return After; }
	class AAusterityNetwork* Network() const { return Pipes; }
	/** The neighbour, the staircase and the power cut. */
	class AAusterityCity* City() const { return Favours; }
	/** Nea Fănică and the brakes of the yellow Dacia. */
	class AAusterityGarage* Garage() const { return Yard; }
	/** No line of the story is being said. */
	bool MayTalk() const { return LineLeft <= 0; }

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

	FStoryArrival Arrival;
	FStoryCoda Coda;
	/** Seconds the ending keeps its card after the last shout. */
	float Epilogue = 0;

	UPROPERTY() TObjectPtr<AAusterityCampaignSet> Set;
	UPROPERTY() TObjectPtr<AAusterityStoryPoint> Marker;
	/** What the ending left on the street. */
	UPROPERTY() TObjectPtr<AAusterityAftermath> After;
	/** The pipes under the city. */
	UPROPERTY() TObjectPtr<class AAusterityNetwork> Pipes;
	UPROPERTY() TObjectPtr<class AAusterityCity> Favours;
	UPROPERTY() TObjectPtr<class AAusterityGarage> Yard;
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
	/** Twice a second where Ilie is, into the log of a run with -AusterityPlay=, to see how a scripted drive went wrong. */
	void Trace(float Seconds);
	float TraceWait = 0;
	void PlayCoda(float Seconds);
	void ShowAftermath();
	void BuildSet();
	void ClearSet();

	UAusterityState* State() const { return UAusterityState::Get(this); }
	class UAusterityLife* Life() const;
	double Metres(const TCHAR* Site) const;
};
