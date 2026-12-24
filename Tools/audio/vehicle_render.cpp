// Render the vehicle synth to a WAV without the engine, so it can be measured.
//   Tools/audio/render.sh [style] [out.wav] [inside|outside|traffic] [dry|wet]
#include "../../Source/AusterityAudio/Private/Synth/VehicleSynth.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <iterator>

using namespace VehicleSynth;

static void Wav(const char* Path, const std::vector<float>& Pcm, int Channels)
{
	std::ofstream Out(Path, std::ios::binary);
	auto U32 = [&](uint32_t V) { Out.write(reinterpret_cast<char*>(&V), 4); };
	auto U16 = [&](uint16_t V) { Out.write(reinterpret_cast<char*>(&V), 2); };
	const uint32_t Bytes = uint32_t(Pcm.size() * 4);
	Out.write("RIFF", 4); U32(36 + Bytes); Out.write("WAVEfmt ", 8); U32(16);
	U16(3); U16(uint16_t(Channels)); U32(48000); U32(uint32_t(48000 * 4 * Channels)); U16(uint16_t(4 * Channels)); U16(32);
	Out.write("data", 4); U32(Bytes); Out.write(reinterpret_cast<const char*>(Pcm.data()), Bytes);
}

int main(int Count, char** Args)
{
	const char* BankPath = std::getenv("VEHICLE_BANK");
	std::ifstream In(BankPath ? BankPath : "Data/audio/vehicle-bank.bin", std::ios::binary);
	auto Clips = std::make_shared<Bank>();
	if (!Clips->Load({ std::istreambuf_iterator<char>(In), {} })) { std::puts("no vehicle bank"); return 1; }
	const int Style = Count > 1 ? std::atoi(Args[1]) : 0;
	const char* Path = Count > 2 ? Args[2] : "/tmp/vehicle.wav";
	const std::string View = Count > 3 ? Args[3] : "inside";
	const bool bWet = Count > 4 && std::string(Args[4]) == "wet";
	const int Channels = View == "traffic" ? 1 : 2;
	Voice Car(Clips, 48000, Channels, 7);
	const Profile& P = ProfileFor(Style);
	const float Top = P.bTruck ? 2300 : P.RpmPerHz == 15 || (Style >= 16 && Style <= 21) || Style == 30 ? 6900 : 5300;
	const float Idle = P.Idle * P.RpmPerHz;

	Controls C;
	C.Style = Style;
	C.bInside = View == "inside";
	C.bPlayer = View != "traffic";
	C.Wet = bWet ? 0.7f : 0;
	C.Rain = bWet ? 0.8f : 0;
	std::vector<float> Pcm;
	double Busy = 0;
	std::printf("%-14s %-10s", P.Name, View.c_str());
	std::puts("\nsegment      s   rpm  km/h  engine    road   cabin   total    peak");
	auto Segment = [&](const char* Name, float Seconds, const std::function<void(float)>& Drive, const std::function<void()>& Begin = {})
	{
		if (Begin) Begin();
		const size_t From = Pcm.size();
		const int Frames = 800;   // 60 Hz updates
		for (int I = 0; I < int(Seconds * 60); I++)
		{
			Drive(float(I) / (Seconds * 60));
			Car.Set(C);
			Pcm.resize(Pcm.size() + size_t(Frames * Channels));
			const auto T = std::chrono::steady_clock::now();
			Car.Render(&Pcm[Pcm.size() - size_t(Frames * Channels)], Frames);
			Busy += std::chrono::duration<double>(std::chrono::steady_clock::now() - T).count();
		}
		const Levels L = Car.TakeLevels();
		double Sum = 0; float Peak = 0;
		for (size_t I = From; I < Pcm.size(); I++) { Sum += Pcm[I] * Pcm[I]; Peak = std::max(Peak, std::fabs(Pcm[I])); if (!std::isfinite(Pcm[I])) { std::puts("NOT FINITE"); std::exit(2); } }
		auto Db = [](double X) { return X > 1e-9 ? 20 * std::log10(X) : -180.0; };
		std::printf("%-9s %5.1f %5.0f %5.0f %7.1f %7.1f %7.1f %7.1f %7.1f\n", Name, double(From) / Channels / 48000, C.Rpm, C.Speed * 3.6f,
			Db(L.Engine), Db(L.Road), Db(L.Cabin), Db(std::sqrt(Sum / std::max<size_t>(1, Pcm.size() - From))), Db(Peak));
	};
	Segment("silent", 0.5f, [&](float) {});
	Segment("start", 2.5f, [&](float) { C.bRunning = true; C.Rpm = Idle; });
	Segment("idle", 4, [&](float) { C.Rpm = Idle; });
	const float GearSpeed[4] = { 9, 16, 24, 33 };
	for (int G = 1; G <= 4; G++)
	{
		const float Low = G == 1 ? Idle : Top * 0.55f;
		const float Scale = P.bTruck ? 0.6f : 1;
		char Name[16]; std::snprintf(Name, sizeof Name, "gear %d", G);
		Segment(Name, 1.2f + 0.8f * G, [&](float T) {
			C.Gear = G; C.Load = C.Throttle = 1;
			C.Rpm = Low + (Top - Low) * T;
			C.Speed = Scale * GearSpeed[G - 1] * C.Rpm / Top;
			C.Longitudinal = 3.5f / G;
		});
	}
	Segment("cruise", 5, [&](float) { C.Load = C.Throttle = 0.3f; C.Rpm = Top * 0.62f; C.Longitudinal = 0; });
	Segment("cobbles", 3, [&](float) { C.Surface = Ground::Cobbles; C.Speed = 12; C.Rpm = Top * 0.4f; });
	Segment("joints", 2, [&](float T) { C.Surface = Ground::Asphalt; C.Speed = 20; if (std::fmod(T * 120, 30.f) < 1) Car.Trigger(Event::Joint, 0.4f); });
	Segment("bend", 3, [&](float) { C.Slip = 0.28f; C.Lateral = 6; C.Load = 0.5f; });
	Segment("skid", 1.6f, [&](float T) { C.Slip = 1; C.Lateral = 0; C.Load = C.Throttle = 0; C.Speed = 20 * (1 - T); C.Rpm = std::max(Idle, Top * 0.5f * (1 - T)); C.Longitudinal = -7; });
	Segment("reverse", 2, [&](float) { C.Slip = 0; C.Gear = -1; C.Speed = -4; C.Rpm = Top * 0.5f; C.Load = C.Throttle = 0.5f; C.Longitudinal = 0; });
	Segment("indicator", 2, [&](float) { C.Gear = 0; C.Speed = 0; C.Rpm = Idle; C.Load = C.Throttle = 0; C.bIndicator = true; });
	Segment("horn", 1, [&](float) { C.bIndicator = false; }, [&] { Car.Trigger(Event::Horn); });
	Segment("off", 1.5f, [&](float) { C.bRunning = false; C.Rpm = 0; Car.SetHeat(0.8f); });
	Segment("cooling", 12, [&](float) {});
	Wav(Path, Pcm, Channels);
	const double Seconds = double(Pcm.size()) / Channels / 48000;
	std::printf("%s  %.1f s, %.2f%% of one core\n", Path, Seconds, 100 * Busy / Seconds);
}
