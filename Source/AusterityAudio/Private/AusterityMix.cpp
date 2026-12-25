#include "AusterityMix.h"

#include "AudioDevice.h"
#include "AusterityData.h"
#include "AusterityLog.h"
#include "Engine/GameInstance.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "Sound/SoundSubmix.h"
#include "SubmixEffects/AudioMixerSubmixEffectDynamicsProcessor.h"
#include "SubmixEffects/AudioMixerSubmixEffectReverb.h"

static TSharedPtr<FJsonObject> MixFile()
{
	static const TSharedPtr<FJsonObject> File = AusterityData::Load(TEXT("audio/mix.json"));
	return File;
}

static float MixNumber(const TSharedPtr<FJsonObject>& Row, const TCHAR* Name, float Fallback = 0)
{
	double Value = Fallback;
	if (Row) Row->TryGetNumberField(Name, Value);
	return float(Value);
}

FAusterityRoom FAusterityRoom::Preset(FName Kind)
{
	FAusterityRoom R;
	const TSharedPtr<FJsonObject>*Rooms = nullptr, *Row = nullptr;
	if (!MixFile() || !MixFile()->TryGetObjectField(TEXT("rooms"), Rooms)) return R;
	if (!(*Rooms)->TryGetObjectField(Kind.ToString(), Row))
	{
		Kind = TEXT("outdoor");
		if (!(*Rooms)->TryGetObjectField(Kind.ToString(), Row)) return R;
	}
	R.Kind = Kind;
	R.Decay = MixNumber(*Row, TEXT("decay"), R.Decay);
	R.Bright = MixNumber(*Row, TEXT("bright"), R.Bright);
	R.WallDelay = MixNumber(*Row, TEXT("wallDelay"), R.WallDelay);
	R.Wall = MixNumber(*Row, TEXT("wall"), R.Wall);
	R.LateDelay = MixNumber(*Row, TEXT("lateDelay"), R.LateDelay);
	R.Late = MixNumber(*Row, TEXT("late"), R.Late);
	R.Send = MixNumber(*Row, TEXT("send"), R.Send);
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
	const TCHAR* Names[Count] = { TEXT("Voices"), TEXT("Music"), TEXT("Radio"), TEXT("Effects"), TEXT("Engines"), TEXT("Ambience") };
	auto Part = [](const TCHAR* Name) {
		const TSharedPtr<FJsonObject>* Row = nullptr;
		return MixFile() && MixFile()->TryGetObjectField(Name, Row) ? *Row : TSharedPtr<FJsonObject>();
	};
	GainDb = MixNumber(MixFile(), TEXT("gainDb"), 10);
	const TSharedPtr<FJsonObject> Trims = Part(TEXT("trims")), Depths = Part(TEXT("duckDepth")), Squeeze = Part(TEXT("compressor")), Ceiling = Part(TEXT("limiter"));
	for (int32 I = 0; I < Count; I++)
	{
		Trim[I] = MixNumber(Trims, *FString(Names[I]).ToLower(), 0.5f);
		Depth[I] = MixNumber(Depths, *FString(Names[I]).ToLower(), 1);
		Slider[I] = Dip[I] = 1;
		Sent[I] = -1;
	}
	auto Make = [this](const FString& Name) {
		return NewObject<USoundSubmix>(this, FName(TEXT("Austerity") + Name), RF_Transient);
	};
	Out = Make(TEXT("Output"));
	for (const TCHAR* Name : Names) Buses.Add(Make(Name));
	ReverbReturn = Make(TEXT("Reverb"));

	// A submix cannot amplify, and the engine keeps 6 dB of headroom on a Mac. Both come back here.
	// Then a gentle compressor for the wall of sound at five stars, then a ceiling nothing passes.
	auto Dynamics = [this](ESubmixEffectDynamicsProcessorType Type, const TSharedPtr<FJsonObject>& Row, float Before) {
		USubmixEffectDynamicsProcessorPreset* Preset = NewObject<USubmixEffectDynamicsProcessorPreset>(this, NAME_None, RF_Transient);
		FSubmixEffectDynamicsProcessorSettings S;
		S.DynamicsProcessorType = Type;
		S.PeakMode = Type == ESubmixEffectDynamicsProcessorType::Limiter ? ESubmixEffectDynamicsPeakMode::Peak : ESubmixEffectDynamicsPeakMode::RootMeanSquared;
		S.LinkMode = ESubmixEffectDynamicsChannelLinkMode::Peak;
		S.ThresholdDb = MixNumber(Row, TEXT("threshold"), -3);
		S.Ratio = MixNumber(Row, TEXT("ratio"), 3);
		S.KneeBandwidthDb = MixNumber(Row, TEXT("knee"));
		S.LookAheadMsec = 3;
		S.AttackTimeMsec = MixNumber(Row, TEXT("attack"), 1);
		S.ReleaseTimeMsec = MixNumber(Row, TEXT("release"), 90);
		S.InputGainDb = Before;
		S.OutputGainDb = MixNumber(Row, TEXT("after"));
		// The effect starts from the property, and a later SetSettings changes it.
		Preset->Settings = S;
		Preset->SetSettings(S);
		Presets.Add(Preset);
		return Preset;
	};
	Out->SubmixEffectChain.Add(Dynamics(ESubmixEffectDynamicsProcessorType::Compressor, Squeeze, GainDb));
	Out->SubmixEffectChain.Add(Dynamics(ESubmixEffectDynamicsProcessorType::Limiter, Ceiling, 0));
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
		const float Goal = bSpeech || !bDucked ? 1 : FMath::Pow(bMusic ? DuckMusic : DuckStreet, Depth[I]);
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
