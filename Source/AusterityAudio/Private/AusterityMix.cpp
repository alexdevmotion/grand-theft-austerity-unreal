#include "AusterityMix.h"

#include "AudioDevice.h"
#include "AusterityLog.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Sound/SoundSubmix.h"
#include "SubmixEffects/AudioMixerSubmixEffectDynamicsProcessor.h"
#include "SubmixEffects/AudioMixerSubmixEffectReverb.h"

FAusterityRoom FAusterityRoom::Preset(FName Kind)
{
	FAusterityRoom R;
	R.Kind = Kind;
	auto Set = [&R](float Decay, float Bright, float WallDelay, float Wall, float LateDelay, float Late, float Send) {
		R.Decay = Decay; R.Bright = Bright; R.WallDelay = WallDelay; R.Wall = Wall; R.LateDelay = LateDelay; R.Late = Late; R.Send = Send;
	};
	//                                            decay bright  wall         late        send
	if (Kind == TEXT("street")) Set(1.5f, 0.55f, 0.048f, 0.34f, 0.055f, 0.5f, 0.15f);
	else if (Kind == TEXT("stairwell")) Set(2.1f, 0.74f, 0.011f, 0.5f, 0.016f, 1.0f, 0.42f);
	// Scara B. Down here the riser is a boiler-room boom, on the second landing a tiled slap, by the third a tin roof ringing.
	else if (Kind == TEXT("floor1")) Set(2.7f, 0.31f, 0.021f, 0.44f, 0.034f, 1.15f, 0.47f);
	else if (Kind == TEXT("floor2")) Set(1.25f, 0.93f, 0.007f, 0.8f, 0.009f, 0.72f, 0.38f);
	else if (Kind == TEXT("floor3")) Set(3.5f, 0.86f, 0.014f, 0.3f, 0.026f, 1.05f, 0.44f);
	else if (Kind == TEXT("room")) Set(0.46f, 0.5f, 0.006f, 0.4f, 0.008f, 0.5f, 0.24f);
	else if (Kind == TEXT("hall")) Set(2.3f, 0.6f, 0.027f, 0.32f, 0.036f, 0.95f, 0.33f);
	else if (Kind == TEXT("metro")) Set(3.0f, 0.55f, 0.031f, 0.42f, 0.042f, 1.0f, 0.36f);
	else if (Kind == TEXT("tunnel")) Set(3.6f, 0.62f, 0.016f, 0.62f, 0.024f, 1.2f, 0.46f);
	else if (Kind == TEXT("car")) Set(0.16f, 0.4f, 0.003f, 0.3f, 0.004f, 0.3f, 0.08f);
	else { R.Kind = TEXT("outdoor"); Set(1.0f, 0.4f, 0.09f, 0.16f, 0.1f, 0.3f, 0.07f); }
	return R;
}

FAusterityRoom FAusterityRoom::Blend(const FAusterityRoom& A, const FAusterityRoom& B, float T)
{
	FAusterityRoom R;
	R.Kind = B.Kind;
	R.Decay = FMath::Lerp(A.Decay, B.Decay, T);
	R.Bright = FMath::Lerp(A.Bright, B.Bright, T);
	R.WallDelay = FMath::Lerp(A.WallDelay, B.WallDelay, T);
	R.Wall = FMath::Lerp(A.Wall, B.Wall, T);
	R.LateDelay = FMath::Lerp(A.LateDelay, B.LateDelay, T);
	R.Late = FMath::Lerp(A.Late, B.Late, T);
	R.Send = FMath::Lerp(A.Send, B.Send, T);
	return R;
}

bool FAusterityRoom::Near(const FAusterityRoom& O) const
{
	return FMath::Abs(Decay - O.Decay) < 0.02f && FMath::Abs(Bright - O.Bright) < 0.01f && FMath::Abs(Wall - O.Wall) < 0.01f && FMath::Abs(Late - O.Late) < 0.01f;
}

UAusterityMix* UAusterityMix::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UAusterityMix>() : nullptr;
}

void UAusterityMix::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	// Measured with Tools/audio/proof.sh: speech near -18 LUFS and a Dacia at full throttle about the same until somebody speaks.
	const float Levels[Count] = { 1, 0.38f, 0.46f, 0.76f, 0.34f, 0.5f };
	for (int32 I = 0; I < Count; I++)
	{
		Trim[I] = Levels[I];
		Slider[I] = Dip[I] = 1;
		Sent[I] = -1;
	}
	const TCHAR* Names[Count] = { TEXT("Voices"), TEXT("Music"), TEXT("Radio"), TEXT("Effects"), TEXT("Engines"), TEXT("Ambience") };
	auto Make = [this](const FString& Name) {
		return NewObject<USoundSubmix>(this, FName(TEXT("Austerity") + Name), RF_Transient);
	};
	Out = Make(TEXT("Output"));
	for (const TCHAR* Name : Names) Buses.Add(Make(Name));
	ReverbReturn = Make(TEXT("Reverb"));

	// A submix cannot amplify, and the engine keeps 6 dB of headroom on a Mac. Both come back here.
	// Then a gentle compressor for the wall of sound at five stars, then a ceiling nothing passes.
	auto Dynamics = [this](ESubmixEffectDynamicsProcessorType Type, float Threshold, float Ratio, float Knee, float Attack, float Release, float Before, float After) {
		USubmixEffectDynamicsProcessorPreset* Preset = NewObject<USubmixEffectDynamicsProcessorPreset>(this, NAME_None, RF_Transient);
		FSubmixEffectDynamicsProcessorSettings S;
		S.DynamicsProcessorType = Type;
		S.PeakMode = Type == ESubmixEffectDynamicsProcessorType::Limiter ? ESubmixEffectDynamicsPeakMode::Peak : ESubmixEffectDynamicsPeakMode::RootMeanSquared;
		S.LinkMode = ESubmixEffectDynamicsChannelLinkMode::Peak;
		S.ThresholdDb = Threshold;
		S.Ratio = Ratio;
		S.KneeBandwidthDb = Knee;
		S.LookAheadMsec = 3;
		S.AttackTimeMsec = Attack;
		S.ReleaseTimeMsec = Release;
		S.InputGainDb = Before;
		S.OutputGainDb = After;
		// The effect starts from the property, and a later SetSettings changes it.
		Preset->Settings = S;
		Preset->SetSettings(S);
		Presets.Add(Preset);
		return Preset;
	};
	Out->SubmixEffectChain.Add(Dynamics(ESubmixEffectDynamicsProcessorType::Compressor, -15, 2.6f, 9, 6, 180, GainDb, 1));
	Out->SubmixEffectChain.Add(Dynamics(ESubmixEffectDynamicsProcessorType::Limiter, -1.5f, 20, 0, 1, 90, 0, 0));
	ReverbPreset = NewObject<USubmixEffectReverbPreset>(this, NAME_None, RF_Transient);
	Presets.Add(ReverbPreset);
	ReverbReturn->SubmixEffectChain.Add(ReverbPreset);
	SetRoom(FAusterityRoom::Preset(TEXT("outdoor")));
}

void UAusterityMix::Open(UWorld& World)
{
	FAudioDevice* Audio = World.GetAudioDeviceRaw();
	if (!Audio || Audio->DeviceID == Device) return;
	Device = Audio->DeviceID;
	for (TObjectPtr<USoundSubmix>& Bus : Buses) Bus->SetParentSubmix(Out, false);
	ReverbReturn->SetParentSubmix(Out, false);
	Audio->RegisterSoundSubmix(Out, true);
	for (TObjectPtr<USoundSubmix>& Bus : Buses) Audio->RegisterSoundSubmix(Bus, true);
	Audio->RegisterSoundSubmix(ReverbReturn, true);
	for (float& S : Sent) S = -1;
	SentMaster = -1;
	UE_LOG(LogAusterity, Display, TEXT("Audio: mixing desk open on device %u"), Device);
}

void UAusterityMix::Deinitialize()
{
	if (FAudioDevice* Audio = Device != MAX_uint32 && FAudioDevice::GetAudioDeviceManager() ? FAudioDevice::GetAudioDeviceManager()->GetAudioDeviceRaw(Device) : nullptr)
	{
		Audio->UnregisterSoundSubmix(ReverbReturn, false);
		for (TObjectPtr<USoundSubmix>& Bus : Buses) Audio->UnregisterSoundSubmix(Bus, false);
		Audio->UnregisterSoundSubmix(Out, false);
	}
	Super::Deinitialize();
}

void UAusterityMix::SetSlider(FName Name, float Value)
{
	const float Gain = FMath::Square(FMath::Clamp(Value, 0.f, 1.f));
	auto Bus = [this, Gain](EAusterityBus Which) { Slider[static_cast<int32>(Which)] = Gain; };
	if (Name == TEXT("master")) Master = Gain;
	else if (Name == TEXT("voices")) Bus(EAusterityBus::Voices);
	else if (Name == TEXT("music")) Bus(EAusterityBus::Music);
	else if (Name == TEXT("radio")) Bus(EAusterityBus::Radio);
	else if (Name == TEXT("effects")) Bus(EAusterityBus::Effects);
	else if (Name == TEXT("engines")) Bus(EAusterityBus::Engines);
	else if (Name == TEXT("ambience")) Bus(EAusterityBus::Ambience);
	else UE_LOG(LogAusterity, Warning, TEXT("Audio: no fader called %s"), *Name.ToString());
}

void UAusterityMix::Duck(float Street, float Music, float Attack, float Seconds)
{
	DuckStreet = Street;
	DuckMusic = Music;
	DuckAttack = Attack;
	DuckFor = Seconds;
}

void UAusterityMix::SetRoom(const FAusterityRoom& Room)
{
	if (!ReverbPreset || (bTold && Told.Near(Room))) return;
	Told = Room;
	bTold = true;
	FSubmixEffectReverbSettings S;
	S.bBypassEarlyReflections = false;
	S.bBypassLateReflections = false;
	S.ReflectionsDelay = Room.WallDelay;
	S.ReflectionsGain = Room.Wall;
	S.GainHF = Room.Bright;
	S.LateDelay = FMath::Min(Room.LateDelay, 0.1f);
	S.DecayTime = Room.Decay;
	S.DecayHFRatio = 0.35f + 0.55f * Room.Bright;
	S.Density = 0.9f;
	S.Diffusion = 0.88f;
	S.AirAbsorptionGainHF = 0.994f;
	S.LateGain = Room.Late;
	S.Gain = 0.6f;
	// The send decides how much, so the return is fully wet.
	S.WetLevel = 1;
	S.DryLevel = 0;
	ReverbPreset->Settings = S;
	ReverbPreset->SetSettings(S);
}

void UAusterityMix::Tick(UWorld& World, float Dt)
{
	if (Buses.IsEmpty()) return;
	const bool bDucked = DuckFor > 0;
	DuckFor = FMath::Max(0.f, DuckFor - Dt);
	HushNow += (Hush - HushNow) * (1 - FMath::Exp(-Dt / 0.06f));
	for (int32 I = 0; I < Count; I++)
	{
		const EAusterityBus Which = static_cast<EAusterityBus>(I);
		const bool bSpeech = Which == EAusterityBus::Voices;
		const bool bMusic = Which == EAusterityBus::Music || Which == EAusterityBus::Radio;
		const float Goal = bSpeech || !bDucked ? 1 : bMusic ? DuckMusic : DuckStreet;
		Dip[I] += (Goal - Dip[I]) * (1 - FMath::Exp(-Dt / (Goal < Dip[I] ? DuckAttack : 0.31f)));
		const float Level = Trim[I] * Slider[I] * Dip[I] * (bSpeech ? 1 : HushNow);
		if (FMath::Abs(Level - Sent[I]) < 0.004f * FMath::Max(0.1f, Sent[I]) && !(Level == 0 && Sent[I] != 0)) continue;
		Sent[I] = Level;
		Buses[I]->SetSubmixOutputVolume(&World, Level);
	}
	if (Master != SentMaster)
	{
		SentMaster = Master;
		Out->SetSubmixOutputVolume(&World, Master);
	}
}
