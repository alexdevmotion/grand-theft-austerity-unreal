#pragma once

// Everything a car sounds like, rendered as one voice. No Unreal types, so Tools/audio/vehicle_render.cpp can
// build it with plain clang, render to a file and measure it.

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace VehicleSynth
{
	constexpr int BlockFrames = 32;
	constexpr int MinistryVan = 31;

	struct Take
	{
		std::string Name;
		float Hz = 0;
		bool bLoop = false;
		const int16_t* Samples = nullptr;
		uint32_t Count = 0;
	};

	/** Recorded engine takes and one-shots, shared by every voice. */
	class Bank
	{
	public:
		/** Takes ownership of the file contents. Returns false if they are not a vehicle bank. */
		bool Load(std::vector<uint8_t>&& File);
		const Take* Find(const char* Name) const;

	private:
		std::vector<uint8_t> Bytes;
		std::vector<Take> Takes;
	};

	enum class Ground : uint8_t { Asphalt, Cobbles, Gravel, Grass, Snow, Sand, Rail };

	struct Controls
	{
		int Style = 0;
		bool bRunning = false;
		float Rpm = 0;
		float Throttle = 0;
		float Load = 0;
		/** Metres per second, negative in reverse. */
		float Speed = 0;
		/** 1 up, 0 neutral, -1 reverse. */
		int Gear = 0;
		/** 0 rolling, 1 locked or spinning. */
		float Slip = 0;
		/** 0 to 100. */
		float Condition = 100;
		float Fuel = 1;
		float Wet = 0;
		float Rain = 0;
		Ground Surface = Ground::Asphalt;
		/** Metres per second squared, right and forward positive. They push the bottle in the footwell. */
		float Lateral = 0, Longitudinal = 0;
		/** Uphill positive, as rise over run. */
		float Grade = 0;
		bool bIndicator = false;
		/** The listener sits in the car. */
		bool bInside = false;
		/** The listener is behind it, but it is still the player's car. */
		bool bPlayer = false;
		/** Pitch factor from relative motion. */
		float Doppler = 1;
	};

	enum class Event : uint8_t { Horn, Joint, Kerb, Shift, Backfire, Door, AirBrake, Bump, Relay, Hot };

	struct Profile
	{
		const char* Name;
		float Idle, RpmPerHz, Gain;
		const char* Layers[5];
		int LayerCount;
		const char* Passing;
		const char* Starter;
		float StarterRate, StarterDelay, Horn, Stop, Clutch, Boost;
		bool bTruck, bSmall;
	};
	const Profile& ProfileFor(int Style);

	/** Meters for tests and the mix check, in linear RMS since the last read. */
	struct Levels
	{
		double Engine = 0, Road = 0, Cabin = 0;
	};

	class Voice
	{
	public:
		Voice(std::shared_ptr<const Bank> InBank, float InRate, int InChannels, uint32_t Seed = 1);
		~Voice();
		void Set(const Controls& Next);
		/** Value is a side (-1 to 1) for joints and doors, or a strength. */
		void Trigger(Event Kind, float Value = 1);
		/** Interleaved output, added to nothing. Any frame count. */
		void Render(float* Out, int Frames);
		/** 0 cold to 1 fully warm. Set it to start a scene with a hot engine. */
		float Heat() const;
		void SetHeat(float Heat);
		/** Continue a car that another voice was playing: no starter, and as warm as it was. */
		void Join(bool bRunning, float Heat);
		Levels TakeLevels();

	private:
		struct State;
		std::unique_ptr<State> Self;
	};
}
