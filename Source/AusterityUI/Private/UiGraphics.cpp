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
	/** What we gave a variable, and how it reads back: "1.0" comes back as "1". */
	struct FGiven { FString Value, Reads; };
	TMap<FString, FGiven>& Given()
	{
		static TMap<FString, FGiven> All;
		return All;
	}

	/** Writes the variable even if it already has the value, because only then it is ours and a quality group leaves it alone. */
	void Put(const FString& Name, const FString& Value)
	{
		IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(*Name);
		if (!Variable)
		{
			UE_LOG(LogAusterity, Warning, TEXT("graphics.json names %s, which does not exist"), *Name);
			return;
		}
		const uint32 Owner = Variable->GetFlags() & ECVF_SetByMask;
		const FGiven* Last = Given().Find(Name);
		if (Owner == ECVF_SetByGameSetting && Last && Last->Value == Value && Last->Reads == Variable->GetString()) return;
		// The project, the command line and the console win.
		if (Owner > ECVF_SetByGameSetting) return;
		Variable->Set(*Value, ECVF_SetByGameSetting);
		Given().Add(Name, {Value, Variable->GetString()});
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

void UiGraphics::ApplyVars(const TSharedPtr<FJsonObject>& Vars)
{
	// What was applied last, and which of it were single variables.
	static FString Last;
	static TArray<FString> Singles;
	FString All;
	TArray<TPair<FString, FString>> Groups, Next;
	for (const auto& Each : Vars->Values)
	{
		const FString Name(Each.Key);
		FString Value;
		if (!Each.Value->TryGetString(Value)) continue;
		(Name.StartsWith(TEXT("sg.")) ? Groups : Next).Emplace(Name, Value);
		All += Name + TEXT("=") + Value + LINE_TERMINATOR;
	}
	if (All != Last)
	{
		// Let go of the last preset's own variables. They fall back to what their group or the project says.
		for (const FString& Each : Singles)
		{
			if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(*Each)) Variable->Unset(ECVF_SetByGameSetting);
			Given().Remove(Each);
		}
		Singles.Reset();
		Last = All;
	}
	// A group writes all its variables, so it goes first and the exceptions after it.
	for (const auto& Each : Groups) Put(Each.Key, Each.Value);
	for (const auto& Each : Next)
	{
		Put(Each.Key, Each.Value);
		Singles.AddUnique(Each.Key);
	}
}

void UiGraphics::Apply(const FAusterityPreferences& Prefs, bool bWindow)
{
	if (const UiJson::FObject Vars = UiJson::Obj(Chosen(Prefs), TEXT("vars"))) ApplyVars(Vars);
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
