#include "AusterityEngineVoice.h"

#include "AusterityData.h"
#include "AusterityLog.h"
#include "Containers/TripleBuffer.h"
#include "Misc/FileHelper.h"
#include "Sound/SoundGenerator.h"

class FAusterityEngineGenerator : public ISoundGenerator
{
public:
	FAusterityEngineGenerator(std::shared_ptr<const VehicleSynth::Bank> Bank, float Rate, int32 InChannels, uint32 Seed)
		: Channels(InChannels), Voice(MoveTemp(Bank), Rate, InChannels, Seed) {}

	virtual int32 OnGenerateAudio(float* Out, int32 Samples) override
	{
		if (Controls.IsDirty())
		{
			Controls.SwapReadBuffers();
			Voice.Set(Controls.Read());
		}
		Voice.Render(Out, Samples / Channels);
		Heat.store(Voice.Heat(), std::memory_order_relaxed);
		return Samples;
	}
	virtual int32 GetDesiredNumSamplesToRenderPerCallback() const override { return 256 * Channels; }
	virtual int32 GetNumChannels() const override { return Channels; }

	void Drive(const VehicleSynth::Controls& Next)
	{
		Controls.GetWriteBuffer() = Next;
		Controls.SwapWriteBuffers();
	}
	void Trigger(VehicleSynth::Event Kind, float Value)
	{
		SynthCommand([this, Kind, Value] { Voice.Trigger(Kind, Value); });
	}
	/** Before the first render only. */
	void Join(bool bRunning, float Warm) { Voice.Join(bRunning, Warm); }

	std::atomic<float> Heat{ 0 };

private:
	int32 Channels;
	VehicleSynth::Voice Voice;
	TTripleBuffer<VehicleSynth::Controls> Controls;
};

UAusterityEngineVoice::UAusterityEngineVoice(const FObjectInitializer& Initializer) : Super(Initializer)
{
	PrimaryComponentTick.bCanEverTick = false;
	NumChannels = 1;
	PreferredBufferLength = 512;
	bAutoDestroy = false;
}

std::shared_ptr<const VehicleSynth::Bank> UAusterityEngineVoice::Bank()
{
	static std::shared_ptr<const VehicleSynth::Bank> Shared = [] {
		auto Made = std::make_shared<VehicleSynth::Bank>();
		TArray64<uint8> File;
		std::vector<uint8_t> Bytes;
		if (FFileHelper::LoadFileToArray(File, *AusterityData::Path(TEXT("audio/vehicle-bank.bin")))) Bytes.assign(File.GetData(), File.GetData() + File.Num());
		if (!Made->Load(std::move(Bytes)))
		{
			UE_LOG(LogAusterity, Error, TEXT("Audio: Data/audio/vehicle-bank.bin is missing or is a Git LFS pointer. Cars will be silent."));
			Made.reset();
		}
		return std::shared_ptr<const VehicleSynth::Bank>(Made);
	}();
	return Shared;
}

void UAusterityEngineVoice::Prepare(bool bStereo, uint32 InSeed)
{
	NumChannels = bStereo ? 2 : 1;
	Seed = InSeed;
}

void UAusterityEngineVoice::Join(bool bRunning, float Heat)
{
	bJoin = true;
	bJoinRunning = bRunning;
	JoinHeat = Heat;
}

bool UAusterityEngineVoice::Init(int32& SampleRate)
{
	// Made here on the game thread. The mixer asks for it later from its own.
	const std::shared_ptr<const VehicleSynth::Bank> Shared = Bank();
	if (!Shared) return false;
	Generator = MakeShared<FAusterityEngineGenerator, ESPMode::ThreadSafe>(Shared, SampleRate, NumChannels, Seed);
	Generator->Drive(Latest);
	if (bJoin) Generator->Join(bJoinRunning, JoinHeat);
	return true;
}

ISoundGeneratorPtr UAusterityEngineVoice::CreateSoundGenerator(const FSoundGeneratorInitParams& Params) { return Generator; }

void UAusterityEngineVoice::Drive(const VehicleSynth::Controls& Next)
{
	Latest = Next;
	if (Generator) Generator->Drive(Next);
}

void UAusterityEngineVoice::Trigger(VehicleSynth::Event Kind, float Value)
{
	if (Generator) Generator->Trigger(Kind, Value);
}

float UAusterityEngineVoice::Heat() const { return Generator ? Generator->Heat.load(std::memory_order_relaxed) : JoinHeat; }
