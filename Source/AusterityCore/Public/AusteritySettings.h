#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "AusteritySettings.generated.h"

/** Everything on the Settings page. Read it whenever you need it. Only the UI writes it. */
USTRUCT(BlueprintType)
struct AUSTERITYCORE_API FAusterityPreferences
{
	GENERATED_BODY()

	// Picture. The presets are lists of console variables in Data/ui/graphics.json.
	/** 0 Performance, 1 Mac 60 fps (default), 2 Cinema. */
	UPROPERTY(BlueprintReadOnly) int32 Quality = 1;
	/** Percent of the output resolution, or 0 to let the preset decide. */
	UPROPERTY(BlueprintReadOnly) float RenderScale = 0;
	UPROPERTY(BlueprintReadOnly) float Brightness = 1;
	/** Horizontal degrees at 16:9 for the chase and on-foot cameras. */
	UPROPERTY(BlueprintReadOnly) float FieldOfView = 80;
	/** Horizontal degrees at 16:9 from the driver's seat and in first person. */
	UPROPERTY(BlueprintReadOnly) float SeatFieldOfView = 74;
	UPROPERTY(BlueprintReadOnly) bool bMotionBlur = false;
	UPROPERTY(BlueprintReadOnly) bool bFullscreen = true;
	UPROPERTY(BlueprintReadOnly) bool bVSync = true;
	UPROPERTY(BlueprintReadOnly) bool bFrameRate = false;

	// Motion.
	/** Multiplies every camera shake. 0 is none. */
	UPROPERTY(BlueprintReadOnly) float CameraShake = 1;
	/** No shakes, no camera roll, no sway, no tilting or flying UI. */
	UPROPERTY(BlueprintReadOnly) bool bReducedMotion = false;

	// Looking.
	UPROPERTY(BlueprintReadOnly) float MouseSpeed = 1;
	UPROPERTY(BlueprintReadOnly) float StickSpeed = 1;
	UPROPERTY(BlueprintReadOnly) bool bInvertLook = false;
	/** Dead zones are applied for you by UAusterityControls. */
	UPROPERTY(BlueprintReadOnly) float LeftDeadZone = 0.16f;
	UPROPERTY(BlueprintReadOnly) float RightDeadZone = 0.14f;
	UPROPERTY(BlueprintReadOnly) float TriggerDeadZone = 0.06f;
	UPROPERTY(BlueprintReadOnly) bool bVibration = true;

	// Driving.
	/** 0 off, 1 light, 2 full. */
	UPROPERTY(BlueprintReadOnly) int32 StabilityHelp = 1;
	UPROPERTY(BlueprintReadOnly) int32 CountersteerHelp = 1;
	UPROPERTY(BlueprintReadOnly) bool bAntiLock = true;
	UPROPERTY(BlueprintReadOnly) bool bManualGearbox = false;

	// Sound, 0 to 1 each.
	UPROPERTY(BlueprintReadOnly) float Master = 1;
	UPROPERTY(BlueprintReadOnly) float Music = 1;
	UPROPERTY(BlueprintReadOnly) float Voices = 1;
	UPROPERTY(BlueprintReadOnly) float Effects = 1;
	UPROPERTY(BlueprintReadOnly) float Engines = 1;

	// Subtitles. Dialogue is always Romanian.
	UPROPERTY(BlueprintReadOnly) bool bSubtitles = true;
	/** The English line underneath. Starts off when the Mac's own language is Romanian. */
	UPROPERTY(BlueprintReadOnly) bool bEnglish = true;
	UPROPERTY(BlueprintReadOnly) float SubtitleSize = 1;
	/** 0 to 1. */
	UPROPERTY(BlueprintReadOnly) float SubtitleBackground = 0.84f;
	UPROPERTY(BlueprintReadOnly) bool bSpeakerNames = true;
	/** Written cues for sounds that matter, such as a knock or a siren behind you. */
	UPROPERTY(BlueprintReadOnly) bool bSoundCaptions = true;
	/** Holds become presses, such as repairing a car. */
	UPROPERTY(BlueprintReadOnly) bool bToggleHolds = false;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FAusterityPreferencesChanged, const FAusterityPreferences&);

/** Saved in the Profile slot, section "preferences". */
UCLASS()
class AUSTERITYCORE_API UAusteritySettings : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	/** Null outside a game. Use Read() when the defaults will do. */
	static UAusteritySettings* Get(const UObject* WorldContext);
	/** The player's preferences, or the defaults when there is no game instance. */
	static const FAusterityPreferences& Read(const UObject* WorldContext);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	const FAusterityPreferences& Current() const { return Preferences; }
	/** Applies and saves. */
	void Set(const FAusterityPreferences& Next);
	void Reset();
	/** Fires after every change. Read Current() once at start-up as well. */
	FAusterityPreferencesChanged OnChanged;

private:
	UPROPERTY() FAusterityPreferences Preferences;
	static FAusterityPreferences Defaults();
};
