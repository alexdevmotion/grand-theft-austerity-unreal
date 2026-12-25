#include "AusterityWeather.h"

#include "AusterityAxes.h"
#include "AusterityEvents.h"
#include "AusterityState.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"

namespace
{
	// București on 22 December: the sun never gets above 22 degrees. At Costinești it is 8 August, in summer time.
	constexpr double Latitude = 44.43, Declination = -23.4, Noon = 12.2, AugustDeclination = 16.4, AugustNoon = 13.2;

	/** Direction from the ground to the sun or moon in Unreal space, where +X is north. */
	FVector Heavens(double Hour, double Tilt, double Midday = Noon)
	{
		const double Turn = FMath::DegreesToRadians((Hour - Midday) * 15), L = FMath::DegreesToRadians(Latitude), D = FMath::DegreesToRadians(Tilt);
		const double Up = FMath::Sin(L) * FMath::Sin(D) + FMath::Cos(L) * FMath::Cos(D) * FMath::Cos(Turn);
		const double East = -FMath::Cos(D) * FMath::Sin(Turn);
		const double North = FMath::Cos(L) * FMath::Sin(D) - FMath::Sin(L) * FMath::Cos(D) * FMath::Cos(Turn);
		return FVector(North, East, Up);
	}

	/** Where the evening sun of December stands, in degrees. AFI's street ends right under it, and the mountains behind reach 8. */
	constexpr float SunsetHeight = 10, SunsetBearing = -2;

	/** In lux. More than this drowns every lamp, sign and window in the street. */
	constexpr float SunsetSun = 900;
	const FLinearColor SunsetColour(FColor(255, 224, 182)), SunsetSky(.95f, .84f, 1.15f), SunsetShade(FColor(170, 200, 255));

	/**
	 * By 16:00 the real sun has 4.5 degrees left and is behind the blocks. The original lets it stand at the end of AFI's street
	 * for the whole first act instead. So does this, until 16:45, and then it goes down there in half an hour.
	 */
	float ShownHeight(float Height)
	{
		if (Height > -2.2f) return FMath::Max(Height, SunsetHeight);
		return Height > -7 ? FMath::Lerp(-7.f, SunsetHeight, (Height + 7) / 4.8f) : Height;
	}

	TAutoConsoleVariable<float> SunsetLens(TEXT("Austerity.SunsetLens"), -1.35f, TEXT("Exposure compensation at a winter sunset, in stops."));
	TAutoConsoleVariable<float> SunsetFill(TEXT("Austerity.SunsetFill"), 8, TEXT("Strength of the skylight at a winter sunset."));
	TAutoConsoleVariable<float> SunsetGlow(TEXT("Austerity.SunsetGlow"), .1f, TEXT("Extra light of the haze around the setting sun, as a share of the sun itself."));
	void RenewProbes(bool bOn)
	{
		if (IConsoleVariable* All = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Lumen.RadianceCache.ForceFullUpdate"))) All->Set(bOn ? 1 : 0, ECVF_SetByCode);
	}

	TAutoConsoleVariable<float> SeaSummer(TEXT("Austerity.SeaSummer"), 1, TEXT("1 is August at Costinești, 0 is December there too."));
	TAutoConsoleVariable<float> SkyFill(TEXT("Austerity.SkyFill"), 1.5f, TEXT("Strength of the skylight by day."));

	FAutoConsoleCommandWithWorldAndArgs WeatherCommand(TEXT("Austerity.Weather"), TEXT("Austerity.Weather <preset> [seconds]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (AAusterityWeather* W = AAusterityWeather::Get(World); W && Args.Num())
				W->SetPreset(FName(Args[0]), Args.Num() > 1 ? FCString::Atof(*Args[1]) : 0);
		}));
	FAutoConsoleCommandWithWorldAndArgs HourCommand(TEXT("Austerity.Hour"), TEXT("Austerity.Hour <0-24>"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (AAusterityWeather* W = AAusterityWeather::Get(World); W && Args.Num()) W->SetHour(FCString::Atof(*Args[0]));
		}));
}

const TMap<FName, FAusteritySky>& AAusterityWeather::Presets()
{
	static const TMap<FName, FAusteritySky> Table = []
	{
		TMap<FName, FAusteritySky> T;
		const auto Add = [&T](const TCHAR* Name, float Hour, float Rain, float Wet, float Clouds, float Haze, float Power, float Wind, float Snowing, float Exposure)
		{
			FAusteritySky S;
			S.Hour = Hour; S.Rain = Rain; S.Wetness = Wet; S.Clouds = Clouds; S.Haze = Haze; S.Power = Power; S.Wind = Wind; S.Snowing = Snowing; S.Exposure = Exposure;
			T.Add(Name, S);
		};
		Add(TEXT("dry_day"), 13.4f, 0, 0, .28f, .009f, 1, .25f, 0, 0);
		Add(TEXT("wet_dusk"), 16.75f, .25f, .85f, .55f, .014f, 1, .35f, 0, 0);
		Add(TEXT("night_rain"), 20.5f, .9f, 1, .95f, .020f, 1, .6f, 0, 0);
		Add(TEXT("blackout"), 19.2f, 0, .45f, .35f, .014f, 0, .2f, 0, 0);
		Add(TEXT("mountain_after_rain"), 14.6f, 0, .9f, .5f, .016f, 1, .3f, 0, 0);
		Add(TEXT("snow"), 10.5f, .6f, .35f, .9f, .025f, 1, .3f, 1, 0);
		return T;
	}();
	return Table;
}

AAusterityWeather::AAusterityWeather()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	const auto Light = [this](const TCHAR* Name)
	{
		UDirectionalLightComponent* L = CreateDefaultSubobject<UDirectionalLightComponent>(Name);
		L->SetupAttachment(RootComponent);
		L->SetMobility(EComponentMobility::Movable);
		L->SetAtmosphereSunLight(true);
		return L;
	};
	Sun = Light(TEXT("Sun"));
	Sun->SetAtmosphereSunLightIndex(0);
	Sun->LightSourceAngle = 0.54f;
	Sun->bCastCloudShadows = true;
	Sun->CloudShadowMapResolutionScale = .5f;
	Sun->CloudShadowRaySampleCountScale = .5f;
	Moon = Light(TEXT("Moon"));
	Moon->SetAtmosphereSunLightIndex(1);
	Moon->SetLightColor(FLinearColor(.62f, .74f, 1));
	Moon->LightSourceAngle = 0.6f;
	Moon->ForwardShadingPriority = 0;
	Sun->ForwardShadingPriority = 1;
	Air = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Air"));
	Air->SetupAttachment(RootComponent);
	Ambient = CreateDefaultSubobject<USkyLightComponent>(TEXT("Ambient"));
	Ambient->SetupAttachment(RootComponent);
	Ambient->SetMobility(EComponentMobility::Movable);
	Ambient->bRealTimeCapture = true;
	Fog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("Fog"));
	Fog->SetupAttachment(RootComponent);
	Fog->bEnableVolumetricFog = true;
	Cloud = CreateDefaultSubobject<UVolumetricCloudComponent>(TEXT("Cloud"));
	Cloud->SetupAttachment(RootComponent);
	Lens = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Lens"));
	Lens->SetupAttachment(RootComponent);
	Lens->bUnbound = true;
	Drops = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Drops"));
	Drops->SetupAttachment(RootComponent);
	Drops->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Drops->SetCastShadow(false);
	Drops->SetUsingAbsoluteLocation(true);
	Drops->SetUsingAbsoluteRotation(true);
	Drops->SetVisibility(false);
	Drops->bUseAsOccluder = false;
	Now = Presets()[TEXT("dry_day")];
	To = Now;
}

AAusterityWeather* AAusterityWeather::Get(const UObject* WorldContext)
{
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	if (World)
		if (TActorIterator<AAusterityWeather> It(World); It) return *It;
	return nullptr;
}

bool AAusterityWeather::SetPreset(FName Name, float Seconds)
{
	const FAusteritySky* Next = Presets().Find(Name);
	if (!Next) return false;
	From = Now;
	To = *Next;
	Blend = Seconds > 0 ? 0 : 1;
	BlendSeconds = FMath::Max(Seconds, .01f);
	if (Seconds <= 0) Now = To;
	Apply();
	return true;
}

void AAusterityWeather::SetHour(float Hour)
{
	Now.Hour = To.Hour = From.Hour = FMath::Fmod(Hour + 24, 24.f);
	Apply();
}

void AAusterityWeather::SetPower(bool bOn, float Seconds)
{
	PowerTarget = bOn ? 1 : 0;
	PowerRate = 1 / FMath::Max(Seconds, .02f);
}

void AAusterityWeather::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Shared = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/World/Materials/MPC_World.MPC_World"));
	if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/World/Weather/rain_box.rain_box"))) Drops->SetStaticMesh(Mesh);
	if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst")))
	{
		CloudLook = UMaterialInstanceDynamic::Create(M, this);
		Cloud->SetMaterial(CloudLook);
	}
	Apply();
}

void AAusterityWeather::BeginPlay()
{
	Super::BeginPlay();
	SetPreset(StartPreset, 0);
	if (UAusterityEvents* Events = UAusterityEvents::Get(this))
	{
		Events->On(TEXT("sky.hour")).AddUObject(this, &AAusterityWeather::Hear);
		Events->On(TEXT("life.blackout")).AddUObject(this, &AAusterityWeather::Hear);
		Events->On(TEXT("city.lights")).AddUObject(this, &AAusterityWeather::Hear);
	}
}

void AAusterityWeather::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UAusterityEvents* Events = UAusterityEvents::Get(this))
		for (const TCHAR* Name : {TEXT("sky.hour"), TEXT("life.blackout"), TEXT("city.lights")}) Events->On(Name).RemoveAll(this);
	if (OldLight > 0) RenewProbes(false);
	Super::EndPlay(Reason);
}

void AAusterityWeather::Hear(const FAusterityEvent& Event)
{
	if (Event.Name == TEXT("life.blackout")) SetPower(Event.Value <= 0, .25f);
	else if (Event.Name == TEXT("city.lights"))
	{
		Relit = FLinearColor(Event.Location.X, Event.Location.Y, 0, 16000);
		RelitRate = 1 / FMath::Max(float(Event.Value), .1f);
	}
	else
	{
		const float Hour = FMath::Fmod(float(Event.Value) + 24, 24.f), Turn = FMath::Fmod(Hour - Now.Hour + 36, 24.f) - 12;
		if (Blend < 1) To.Hour = Hour;
		else if (FMath::Abs(Turn) < .1f) Now.Hour = To.Hour = Hour;
		else
		{
			// A leap of the clock takes three seconds of sky.
			From = To = Now;
			To.Hour = Hour;
			Blend = 0;
			BlendSeconds = 3;
		}
	}
}

void AAusterityWeather::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Blend < 1)
	{
		Blend = FMath::Min(1, Blend + DeltaSeconds / BlendSeconds);
		const float T = FMath::SmoothStep(0.f, 1.f, Blend);
		const auto Mix = [T](float A, float B) { return FMath::Lerp(A, B, T); };
		// Go the short way round the clock.
		float Turn = To.Hour - From.Hour;
		if (Turn > 12) Turn -= 24;
		if (Turn < -12) Turn += 24;
		Now.Hour = FMath::Fmod(From.Hour + Turn * T + 24, 24.f);
		Now.Rain = Mix(From.Rain, To.Rain);
		Now.Snowing = Mix(From.Snowing, To.Snowing);
		Now.Wetness = Mix(From.Wetness, To.Wetness);
		Now.Clouds = Mix(From.Clouds, To.Clouds);
		Now.Haze = Mix(From.Haze, To.Haze);
		Now.Power = Mix(From.Power, To.Power);
		Now.Wind = Mix(From.Wind, To.Wind);
		Now.Exposure = Mix(From.Exposure, To.Exposure);
	}
	else
	{
		Now.Hour = FMath::Fmod(Now.Hour + MinutesPerSecond / 60 * DeltaSeconds + 24, 24.f);
		// Rain fills the streets in two minutes. They take a quarter of an hour to dry.
		if (Now.Rain > .05f && Now.Snowing < .5f) Now.Wetness = FMath::Min(1, Now.Wetness + DeltaSeconds * Now.Rain / 120);
	}
	PowerScale = FMath::FInterpConstantTo(PowerScale, PowerTarget, DeltaSeconds, PowerRate);
	Relit.B = FMath::Min(1, Relit.B + DeltaSeconds * RelitRate);
	Apply();
	Forget(DeltaSeconds);
}

/**
 * When sun or moon leap, Lumen renews all of its probes at once, but the picture of the sky it lights them with takes some
 * frames more. So they keep the old sky, and on Medium the fog of a night after noon stayed grey for a minute. Once the new
 * sky is there, have them all made again, and let lens and fog forget what they saw.
 */
void AAusterityWeather::Forget(float DeltaSeconds)
{
	APlayerCameraManager* Eye = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!Eye) return;
	if (OldLight > 0)
	{
		const float Before = OldLight;
		OldLight = FMath::Max(0, OldLight - FMath::Min(DeltaSeconds, .05f));
		if (Before > .2f && OldLight <= .2f)
		{
			RenewProbes(true);
			Eye->SetGameCameraCutThisFrame();
		}
		else if (OldLight <= 0) RenewProbes(false);
	}
	// A slow change they can follow.
	if (Blend < 1 && BlendSeconds < 20) return;
	const float Leap = FMath::Abs(FMath::Fmod(Now.Hour - SeenHour + 36, 24.f) - 12);
	SeenHour = Now.Hour;
	if (Leap < 1) return;
	RenewProbes(false);
	OldLight = 1.2f;
	Eye->SetGameCameraCutThisFrame();
}

void AAusterityWeather::Apply()
{
	UWorld* World = GetWorld();
	const APlayerCameraManager* Eye = World && World->IsGameWorld() ? UGameplayStatics::GetPlayerCameraManager(World, 0) : nullptr;
	// As in the original it is always summer by the sea. The season turns over 104 metres of the two roads that lead there.
	float Summer = 0;
	if (Eye)
	{
		const FVector At = AusterityAxes::ToRef(Eye->GetCameraLocation());
		Summer = FMath::Clamp(float(FMath::Min(FMath::Min(At.X, At.Z) - 456, At.X + At.Z - 1321) / 104), 0.f, 1.f) * SeaSummer.GetValueOnGameThread();
	}
	// The preset, and what the sea leaves of it.
	FAusteritySky Here = Now;
	Here.Rain *= 1 - Summer;
	Here.Wetness *= 1 - Summer;
	Here.Snowing *= 1 - Summer;
	Here.Clouds = FMath::Lerp(Now.Clouds, FMath::Min(Now.Clouds, .3f), Summer);
	Here.Haze = FMath::Lerp(Now.Haze, FMath::Min(Now.Haze, .01f), Summer);

	FVector ToSun = Heavens(Now.Hour, FMath::Lerp(Declination, AugustDeclination, Summer), FMath::Lerp(Noon, AugustNoon, Summer));
	const FVector ToMoon = Heavens(Now.Hour - 9.5, 12);
	float Height = FMath::RadiansToDegrees(FMath::Asin(ToSun.Z));
	NightNow = 1 - FMath::SmoothStep(-7.f, 3.f, Height);
	// The long sunset of the first act. Lamps, signs and windows are on in it.
	const float Winter = Now.Hour > Noon ? 1 - Summer : 0;
	const float Sunset = Winter * FMath::SmoothStep(-7.f, -3.f, Height) * (1 - FMath::SmoothStep(4.f, 11.f, Height));
	float Weak = 0;
	if (Winter > 0)
	{
		Weak = Winter * FMath::SmoothStep(-7.f, -1.f, ShownHeight(Height)) * (1 - FMath::SmoothStep(4.f, 11.f, Height));
		const float Real = FMath::RadiansToDegrees(FMath::Atan2(ToSun.Y, ToSun.X));
		// Both are west of north, and so below zero.
		const float Bearing = FMath::Lerp(Real, SunsetBearing, Winter * (1 - FMath::SmoothStep(4.5f, 13.f, Height)));
		Height = FMath::Lerp(Height, ShownHeight(Height), Winter);
		ToSun = FRotator(Height, Bearing, 0).Vector();
	}
	NightNow = FMath::Max(NightNow, .95f * Sunset);
	const float Overcast = FMath::SmoothStep(.3f, 1.f, Here.Clouds);
	// A light that turns throws its whole shadow map away and the city is drawn into it again. So each waits for a step
	// that can be seen, less than the sun's own width, and never do both turn in one frame.
	const auto Turn = [](UDirectionalLightComponent* Light, const FVector& To)
	{
		if ((Light->GetForwardVector() | -To) > FMath::Cos(FMath::DegreesToRadians(.4))) return false;
		Light->SetWorldRotation((-To).Rotation());
		return true;
	};
	const FVector MoonStands = FVector(ToMoon.X, ToMoon.Y, FMath::Max(.35, ToMoon.Z)).GetSafeNormal();
	bMoonFirst = !bMoonFirst;
	if (bMoonFirst ? !Turn(Moon, MoonStands) : !Turn(Sun, ToSun)) bMoonFirst ? Turn(Sun, ToSun) : Turn(Moon, MoonStands);
	// The sky keeps its light for half an hour after the sun has gone. The atmosphere itself takes the sun away from the ground.
	// The weak sun of the long sunset gets its strength back when it is under the horizon, for the twilight after it.
	const float Strength = FMath::Lerp(95000.f, 9000.f, Overcast);
	Sun->SetIntensity(Strength * FMath::Pow(SunsetSun / Strength, Weak) * FMath::SmoothStep(-12.f, -7.f, Height));
	Sun->SetLightColor(FMath::Lerp(FLinearColor::White, SunsetColour, Sunset));
	Sun->SetVisibility(Height > -12);
	const float Dark = 1 - FMath::SmoothStep(-11.f, -4.f, Height);
	Moon->SetIntensity(.5f * (1 - .85f * Overcast) * Dark);
	Moon->SetVisibility(Dark > .05f);
	// At 1.5 degrees under the horizon the atmosphere still lets 30 lux of the sun through, at 1.7 nothing: from there on its
	// shadows only cost time. Then the moon may have them, unless the cloud hides it.
	const bool bSunShadows = Height > (Sun->CastShadows ? -1.7f : -1.5f);
	Sun->SetCastShadows(bSunShadows);
	// Nor may a cloud stand before the long sunset.
	const bool bCloudShadows = bSunShadows && Sunset < .5f;
	if (bool(Sun->bCastCloudShadows) != bCloudShadows)
	{
		Sun->bCastCloudShadows = bCloudShadows;
		Sun->MarkRenderStateDirty();
	}
	Moon->SetCastShadows(!bSunShadows && Dark > .05f && Here.Clouds < (Moon->CastShadows ? .87f : .83f));
	// The engine's 96 steps with 10 towards the light each, and 80 with 10 for the sky's own reflection, took 10 ms on an M4 Max.
	Cloud->SetViewSampleCountScale(.4f);
	Cloud->SetShadowViewSampleCountScale(.3f);
	Cloud->SetReflectionViewSampleCountScale(.15f);
	Cloud->SetShadowReflectionViewSampleCountScale(.2f);
	Cloud->SetShadowTracingDistance(10);
	const float Dusk = FMath::SmoothStep(-11.f, -5.f, Height) * (1 - FMath::SmoothStep(3.f, 14.f, Height)), Calm = Dusk * (1 - Sunset) * .6f;
	// Air and fog are built anew for every new number, so they hear only of a change that shows.
	const float Ozone = .001881f * FMath::Lerp(FMath::Lerp(1.f, .3f, Dusk), .75f, Sunset), Dust = .003f + Here.Haze * .2f;
	if (FMath::Abs(Ozone - Air->OtherAbsorptionScale) > .00001f) Air->SetOtherAbsorptionScale(Ozone);
	if (FMath::Abs(Dust - Air->MieScatteringScale) > .00003f) Air->SetMieScatteringScale(Dust);
	const FLinearColor Tint = FMath::Lerp(FMath::Lerp(FLinearColor::White, FLinearColor(.8f, 1, .74f), Calm), SunsetSky, Sunset);
	if (!Tint.Equals(Air->SkyLuminanceFactor, .004f)) Air->SetSkyLuminanceFactor(Tint);
	Ambient->SetIntensity(FMath::Lerp(FMath::Lerp(SkyFill.GetValueOnGameThread(), .8f, NightNow), SunsetFill.GetValueOnGameThread(), Sunset));
	// Blue skylight on grey concrete reads violet next to all the red. Take the edge off it.
	Ambient->SetLightColor(FMath::Lerp(FMath::Lerp(FLinearColor(1, .97f, .88f), FLinearColor(.84f, 1, .74f), Calm), SunsetShade, Sunset));
	// Cities glow under low cloud. Keep a trace of it when the power is off, or the player sees nothing.
	const float Power = Now.Power * PowerScale;
	const FLinearColor Glow = FLinearColor(1, .56f, .26f) * (.018f * Power * (.4f + .6f * Here.Clouds)) + FLinearColor(.3f, .45f, .8f) * .004f;
	if (FMath::Abs(Here.Haze - Fog->FogDensity) > .0001f) Fog->SetFogDensity(Here.Haze);
	Fog->SetFogHeightFalloff(.11f);
	Fog->SetStartDistance(300);
	// The haze glows around the low sun.
	const float Forward = FMath::Lerp(.3f, .5f, Sunset);
	if (FMath::Abs(Forward - Fog->VolumetricFogScatteringDistribution) > .01f) Fog->SetVolumetricFogScatteringDistribution(Forward);
	const FLinearColor Halo = FLinearColor(1, .6f, .35f) * (SunsetGlow.GetValueOnGameThread() * Sunset);
	if (!Halo.Equals(Fog->DirectionalInscatteringLuminance, .001f)) Fog->SetDirectionalInscatteringColor(Halo);
	Fog->SetDirectionalInscatteringExponent(8);
	Fog->SetDirectionalInscatteringStartDistance(2000);
	Fog->SetVolumetricFogExtinctionScale(1);
	Fog->SetVolumetricFogDistance(14000);
	if (!(Glow * NightNow).Equals(Fog->FogInscatteringLuminance, .0001f))
	{
		Fog->SetVolumetricFogEmissive(Glow * NightNow * .2f);
		Fog->SetFogInscatteringColor(Glow * NightNow);
	}
	Fog->SetSkyAtmosphereAmbientContributionColorScale(FLinearColor(.8f, .76f, .7f));

	FPostProcessSettings& P = Lens->Settings;
	P.bOverride_AutoExposureMethod = true;
	P.AutoExposureMethod = AEM_Histogram;
	P.bOverride_AutoExposureMinBrightness = P.bOverride_AutoExposureMaxBrightness = true;
	P.AutoExposureMinBrightness = FMath::Lerp(FMath::Lerp(5.f, -2.2f, NightNow), 1.f, Sunset);
	// Sand under an August sun asks for 16 EV. Holding the lens at 14 left it no brighter than a pavement.
	P.AutoExposureMaxBrightness = FMath::Lerp(FMath::Lerp(14.f - .25f * Summer, 6.f, NightNow), 14.f, Sunset);
	P.bOverride_AutoExposureBias = true;
	P.AutoExposureBias = Now.Exposure + FMath::Lerp(FMath::Lerp(-.3f + .65f * Summer, -1.1f, NightNow), SunsetLens.GetValueOnGameThread(), Sunset);
	P.bOverride_AutoExposureSpeedUp = P.bOverride_AutoExposureSpeedDown = true;
	P.AutoExposureSpeedUp = 3;
	P.AutoExposureSpeedDown = 1.5f;
	P.bOverride_LocalExposureHighlightContrastScale = P.bOverride_LocalExposureShadowContrastScale = true;
	P.LocalExposureHighlightContrastScale = .78f;
	P.LocalExposureShadowContrastScale = .74f;
	P.bOverride_BloomIntensity = P.bOverride_BloomThreshold = true;
	P.BloomIntensity = .55f;
	P.BloomThreshold = -1;
	P.bOverride_VignetteIntensity = true;
	P.VignetteIntensity = .28f;
	P.bOverride_FilmGrainIntensity = true;
	P.FilmGrainIntensity = .12f;
	P.bOverride_FilmToe = P.bOverride_FilmSlope = true;
	P.FilmSlope = .86f;
	P.FilmToe = .53f;
	P.bOverride_ColorSaturation = true;
	P.ColorSaturation = FVector4(.93, .93, .93, 1);
	P.bOverride_WhiteTemp = true;
	P.WhiteTemp = 6500;
	P.bOverride_LumenFinalGatherQuality = false;

	if (UAusterityState* State = UAusterityState::Get(this))
	{
		State->Rain = Here.Rain;
		State->Clock = Now.Hour;
	}
	if (World && Shared)
		if (UMaterialParameterCollectionInstance* I = World->GetParameterCollectionInstance(Shared))
		{
			I->SetVectorParameterValue(TEXT("Relit"), Relit);
			I->SetScalarParameterValue(TEXT("Rain"), Here.Rain * (1 - Here.Snowing));
			I->SetScalarParameterValue(TEXT("Wetness"), Here.Wetness);
			I->SetScalarParameterValue(TEXT("Night"), NightNow);
			I->SetScalarParameterValue(TEXT("Power"), Power);
			I->SetScalarParameterValue(TEXT("Wind"), Now.Wind);
			I->SetScalarParameterValue(TEXT("Snow"), Here.Snowing);
			I->SetScalarParameterValue(TEXT("Salt"), 1 - Here.Wetness);
			I->SetScalarParameterValue(TEXT("Damp"), 1);
		}
	const bool bFalling = Here.Rain > .03f && Drops->GetStaticMesh();
	Drops->SetVisibility(bFalling);
	if (bFalling && World)
	{
		if (!DropLook) DropLook = Drops->CreateDynamicMaterialInstance(0);
		if (DropLook)
		{
			DropLook->SetScalarParameterValue(TEXT("Amount"), Here.Rain);
			DropLook->SetScalarParameterValue(TEXT("Snow"), Here.Snowing);
		}
		if (Eye) Drops->SetWorldLocation(Eye->GetCameraLocation());
	}
}
