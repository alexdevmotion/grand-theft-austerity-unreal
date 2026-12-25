#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "AusterityState.generated.h"

/** What the HUD shows as the current objective. */
USTRUCT(BlueprintType)
struct AUSTERITYCORE_API FAusterityObjective
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite) FName Id;
	UPROPERTY(BlueprintReadWrite) FString Act;
	UPROPERTY(BlueprintReadWrite) FString Title;
	UPROPERTY(BlueprintReadWrite) FString Hint;
	UPROPERTY(BlueprintReadWrite) bool bHasMarker = false;
	UPROPERTY(BlueprintReadWrite) FVector Marker = FVector::ZeroVector;
	/** 0 to 1, or negative for no bar. */
	UPROPERTY(BlueprintReadWrite) float Progress = -1;
};

/** One spoken or captioned line. Audio plays CueId if it has it. The UI shows Text. */
USTRUCT(BlueprintType)
struct AUSTERITYCORE_API FAusterityLine
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite) FName CueId;
	UPROPERTY(BlueprintReadWrite) FString Speaker;
	UPROPERTY(BlueprintReadWrite) FString Text;
	UPROPERTY(BlueprintReadWrite) FString English;
	/** 0 lets audio decide, or derives it from the text length without audio. */
	UPROPERTY(BlueprintReadWrite) float Duration = 0;
	/** Higher interrupts lower. Story 100, pursuit 60, ambience 20. */
	UPROPERTY(BlueprintReadWrite) int32 Priority = 50;
	UPROPERTY(BlueprintReadWrite) TObjectPtr<AActor> SpeakerActor;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FAusterityObjectiveChanged, const FAusterityObjective&);
DECLARE_MULTICAST_DELEGATE_OneParam(FAusterityLineSpoken, const FAusterityLine&);
DECLARE_MULTICAST_DELEGATE_TwoParams(FAusterityStarsChanged, int32 /*Stars*/, bool /*bSearching*/);
DECLARE_MULTICAST_DELEGATE_ThreeParams(FAusterityMoneyChanged, int32 /*Lei*/, int32 /*Delta*/, const FString& /*Reason*/);
DECLARE_DELEGATE_OneParam(FAusterityPanelResult, const FString& /*ResultJson*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FAusterityPanelRequested, FName /*Panel*/, const FString& /*ModelJson*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FAusterityPanelAction, FName /*Panel*/, const FString& /*ActionJson*/);

/** Live state shared between modules. Each value has one writer and any number of readers. */
UCLASS()
class AUSTERITYCORE_API UAusterityState : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UAusterityState* Get(const UObject* WorldContext);

	// Written by Story.
	void SetObjective(const FAusterityObjective& Next);
	const FAusterityObjective& Objective() const { return CurrentObjective; }
	FAusterityObjectiveChanged OnObjective;

	// Any module may ask for a line.
	void Say(const FAusterityLine& Line);
	/** Original "Speaker|Text" shorthand. */
	void Say(const UObject* Context, FName CueId, const FString& SpeakerAndText, int32 Priority = 50);
	FAusterityLineSpoken OnLine;

	// Written by Streets. Others call AddHeat or SetHeat and Streets reacts.
	void SetHeat(int32 Stars);
	void AddHeat(int32 Stars);
	void SetSearching(bool bNext);
	int32 Stars() const { return Heat; }
	bool IsSearching() const { return bSearching; }
	FAusterityStarsChanged OnStars;

	void AddMoney(int32 Delta, const FString& Reason);
	void SetMoney(int32 Lei);
	int32 Money() const { return Lei; }
	FAusterityMoneyChanged OnMoney;

	/** Open a UI panel such as "meter_register", "pipes", "tuner", "valves", "bill". Models and actions are in docs/panels.md. */
	void OpenPanel(FName Panel, const FString& ModelJson, FAusterityPanelResult Done);
	void ClosePanel(const FString& ResultJson);
	bool HasPanel() const { return !ActivePanel.IsNone(); }
	FName Panel() const { return ActivePanel; }
	FAusterityPanelRequested OnPanel;

	/** The UI reports what the player did. The panel's owner answers with UpdatePanel or ClosePanel. */
	void SendPanelAction(const FString& ActionJson);
	FAusterityPanelAction OnPanelAction;
	/** Replace the model of the open panel. */
	void UpdatePanel(const FString& ModelJson);
	FAusterityPanelRequested OnPanelUpdated;
	/** Second value is the result. */
	FAusterityPanelRequested OnPanelClosed;
	/** Live 0 to 1 value for a panel that moves by itself, such as the tuner needle. Written by the panel's owner. */
	float PanelDial = 0;

	/** Set by the player pawn and the vehicle it drives. */
	TWeakObjectPtr<APawn> PlayerOnFoot;
	TWeakObjectPtr<AActor> PlayerVehicle;
	TWeakObjectPtr<AActor> StoryVehicle;
	/** The car on the garage's turntable, drawn for the menu. Written by Vehicles after a `garage.show` event. */
	TWeakObjectPtr<class UTexture> GaragePicture;

	/** 0 clear winter day to 1 heavy rain. Written by World. */
	float Rain = 0;
	/** Hours, 0 to 24. Written by World. */
	float Clock = 17.5f;
	/** Paused menus, cinematics and minigames that take the stick. */
	bool bPlayerLocked = false;

	/** What the player on foot holds and could use now, for the HUD. Written by the player pawn. */
	struct FHands
	{
		/** False until a pawn writes it. */
		bool bKnown = false;
		/** `fists` `pulse` `scatter` `arc` `spanner` `signal` `bow` `spray`. */
		FName Held = TEXT("fists");
		/** Charges left and the size of the magazine. 0 and 0 for things without charges. */
		int32 Cells = 0, Size = 0;
		/** 0 to 1 while it recharges, or negative. */
		float Recharge = -1;
		bool bAiming = false;
		/** The interact key works on this, and the vehicle key gets into that. */
		TWeakObjectPtr<AActor> Use, Car;
	} Hands;

private:
	FAusterityObjective CurrentObjective;
	FAusterityPanelResult PanelDone;
	FName ActivePanel;
	int32 Heat = 0;
	bool bSearching = false;
	int32 Lei = 0;
};
