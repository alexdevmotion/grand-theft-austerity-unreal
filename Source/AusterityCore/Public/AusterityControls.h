#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "AusterityControls.generated.h"

class APlayerController;
class UInputAction;
class UInputMappingContext;

/** One line on the Controls page. The defaults are in Data/ui/controls.json. */
struct AUSTERITYCORE_API FAusterityBinding
{
	FName Id;
	FString Label;
	/** "On foot", "Driving", "Fighting", "Anywhere". */
	FString Group;
	FKey Key;
	/** A second key that always works too, such as an arrow or a mouse button. It cannot be changed. */
	FKey Spare;
	FKey Pad;
	/** The pad button counts only while View is held. */
	bool bPadShift = false;
	/** Feeds one direction of an axis action instead of an action of its own. */
	FName Axis;
	FVector2D Direction = FVector2D::ZeroVector;
};

DECLARE_MULTICAST_DELEGATE(FAusterityControlsChanged);

/**
 * Named, remappable controls. Bind to the action and never to a key:
 *
 *     UAusterityControls* Controls = UAusterityControls::Get(this);
 *     Controls->Attach(PlayerController);
 *     Input->BindAction(Controls->Action("interact"), ETriggerEvent::Started, this, &AMyPawn::Interact);
 *
 * Every action is live all the time and none of them consumes its key, so a pawn listens only to the ones it needs.
 * docs/controls.md lists the names.
 */
UCLASS()
class AUSTERITYCORE_API UAusterityControls : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UAusterityControls* Get(const UObject* WorldContext);
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** Safe to call again after every possession. */
	void Attach(APlayerController* Player);
	/** Unknown names are logged and return an action that never fires, so a typo cannot crash. */
	UInputAction* Action(FName Id);

	/** The last device used was a pad. Analogue driving input should set bDigital to !IsPad(). */
	bool IsPad() const { return bPad; }
	/** Called by the UI for every key and stick event. */
	void NoteDevice(bool bNextPad);

	const TArray<FAusterityBinding>& Bindings() const { return All; }
	const FAusterityBinding* Find(FName Id) const;
	/** What to print on the prompt for the current device: "E", "Space", "A", "RT", "View + RB". */
	FString Glyph(FName Id) const;
	static FString KeyName(const FKey& Key);

	/** Whatever had the key in the same group swaps with it. */
	void Rebind(FName Id, const FKey& Key, bool bForPad);
	void ResetBindings();
	/** The device changed, or a key did. */
	FAusterityControlsChanged OnChanged;

private:
	UPROPERTY() TMap<FName, TObjectPtr<UInputAction>> Actions;
	UPROPERTY() TObjectPtr<UInputMappingContext> Context;
	TWeakObjectPtr<APlayerController> Attached;
	TArray<FAusterityBinding> All;
	bool bPad = false;

	void Load();
	void Rebuild();
	void SaveChoices() const;
	UInputAction* Make(FName Id, bool bAxis2D, bool bAxis1D);
};
