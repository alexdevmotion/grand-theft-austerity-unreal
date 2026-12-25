#include "UiGraphics.h"

#include "AusterityData.h"
#include "AusterityLog.h"
#include "AusteritySettings.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "UiPrint.h"

namespace
{
	const TArray<UiJson::FObject>& Presets()
	{
		static const TArray<UiJson::FObject> Loaded = UiJson::List(AusterityData::Load(TEXT("ui/graphics.json")), TEXT("presets"));
		return Loaded;
	}
	const UiJson::FObject Chosen(const FAusterityPreferences& Prefs)
	{
		return Presets().IsValidIndex(Prefs.Quality) ? Presets()[Prefs.Quality] : UiJson::FObject();
	}
	float Scale(const FAusterityPreferences& Prefs)
	{
		return Prefs.RenderScale > 0 ? Prefs.RenderScale : UiJson::Num(Chosen(Prefs), TEXT("scale"), 60);
	}
	void Put(const FString& Name, const FString& Value)
	{
		if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(*Name))
		{
			if (Variable->GetString() != Value) Variable->Set(*Value, ECVF_SetByGameSetting);
		}
		else UE_LOG(LogAusterity, Warning, TEXT("graphics.json names %s, which does not exist"), *Name);
	}
}

TArray<FString> UiGraphics::Names()
{
	TArray<FString> Out;
	for (const UiJson::FObject& Each : Presets()) Out.Add(UiJson::Str(Each, TEXT("label")));
	return Out.Num() ? Out : TArray<FString>{TEXT("Performance"), TEXT("Mac 60"), TEXT("Cinema")};
}

FString UiGraphics::Describe(const FAusterityPreferences& Prefs)
{
	FVector2D Size(3024, 1964);
	if (GEngine && GEngine->GameViewport) GEngine->GameViewport->GetViewportSize(Size);
	const float Part = Scale(Prefs) / 100;
	return FString::Printf(TEXT("%s\n\nDisplay  %d x %d\nDrawn    %d x %d"), *UiJson::Str(Chosen(Prefs), TEXT("note")),
		int32(Size.X), int32(Size.Y), FMath::RoundToInt32(Size.X * Part), FMath::RoundToInt32(Size.Y * Part));
}

void UiGraphics::Apply(const FAusterityPreferences& Prefs, bool bWindow)
{
	if (const UiJson::FObject Vars = UiJson::Obj(Chosen(Prefs), TEXT("vars")))
		for (const auto& Each : Vars->Values)
		{
			FString Value;
			if (Each.Value->TryGetString(Value)) Put(FString(Each.Key), Value);
		}
	Put(TEXT("r.ScreenPercentage"), FString::SanitizeFloat(Scale(Prefs)));
	Put(TEXT("r.MotionBlurQuality"), Prefs.bMotionBlur ? TEXT("3") : TEXT("0"));
	if (GEngine) GEngine->DisplayGamma = 2.2f * Prefs.Brightness;
	UGameUserSettings* User = bWindow && GEngine ? GEngine->GetGameUserSettings() : nullptr;
	if (!User) return;
	const EWindowMode::Type Mode = Prefs.bFullscreen ? EWindowMode::WindowedFullscreen : EWindowMode::Windowed;
	if (User->GetFullscreenMode() != Mode)
	{
		User->SetFullscreenMode(Mode);
		User->SetScreenResolution(Prefs.bFullscreen ? User->GetDesktopResolution() : User->GetDesktopResolution() * 3 / 4);
		User->ApplyResolutionSettings(false);
	}
	Put(TEXT("r.VSync"), Prefs.bVSync ? TEXT("1") : TEXT("0"));
}
