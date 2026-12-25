#pragma once

#include "Components/SynthComponent.h"
#include "CoreMinimal.h"
#include "Synth/VehicleSynth.h"
#include "AusterityEngineVoice.generated.h"

class FAusterityEngineGenerator;

/**
 * One car, rendered live by VehicleSynth: engine, gearbox, tyres, wind, rain, trim, horn and the ticking of hot metal.
 * The audio director makes them. Nothing has to be added to a vehicle.
 */
UCLASS(ClassGroup = Austerity)
class UAusterityEngineVoice : public USynthComponent
{
	GENERATED_BODY()

public:
	UAusterityEngineVoice(const FObjectInitializer& Initializer);

	/** Null and logged once if Data/audio/vehicle-bank.bin is missing. */
	static std::shared_ptr<const VehicleSynth::Bank> Bank();

	/** Two channels in the car, one in the street. Call before Start. */
	void Prepare(bool bStereo, uint32 Seed);
	/** Take over from another voice of the same car, so nothing starts twice or goes cold. */
	void Join(bool bRunning, float Heat);
	void Drive(const VehicleSynth::Controls& Next);
	void Trigger(VehicleSynth::Event Kind, float Value = 1);
	float Heat() const;

protected:
	virtual bool Init(int32& SampleRate) override;
	virtual ISoundGeneratorPtr CreateSoundGenerator(const FSoundGeneratorInitParams& Params) override;

private:
	TSharedPtr<FAusterityEngineGenerator, ESPMode::ThreadSafe> Generator;
	VehicleSynth::Controls Latest;
	uint32 Seed = 1;
	bool bJoin = false, bJoinRunning = false;
	float JoinHeat = 0;
};
