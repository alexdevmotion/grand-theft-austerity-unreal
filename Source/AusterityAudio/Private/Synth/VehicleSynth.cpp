#include "VehicleSynth.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace VehicleSynth
{
namespace
{
	constexpr float Tau = 6.28318530718f;

	inline float Clamp01(float X) { return X < 0 ? 0 : X > 1 ? 1 : X; }

	struct Dice
	{
		uint32_t X;
		explicit Dice(uint32_t Seed) : X(Seed * 2654435761u | 1u) {}
		uint32_t Next() { X ^= X << 13; X ^= X >> 17; X ^= X << 5; return X; }
		/** 0 to 1 */
		float Unit() { return float(Next() >> 8) * (1.f / 16777216.f); }
		/** -1 to 1 */
		float Noise() { return float(int32_t(Next())) * (1.f / 2147483648.f); }
		/** Around 1, as `variation` in the original. */
		float Around(float Amount) { return 1 + Noise() * Amount * 0.5f; }
	};

	/** RBJ biquad, transposed direct form 2. */
	struct Biquad
	{
		float B0 = 1, B1 = 0, B2 = 0, A1 = 0, A2 = 0, Z1 = 0, Z2 = 0;
		float operator()(float X)
		{
			const float Y = B0 * X + Z1;
			Z1 = B1 * X - A1 * Y + Z2;
			Z2 = B2 * X - A2 * Y;
			return Y;
		}
		void Put(float b0, float b1, float b2, float a0, float a1, float a2)
		{
			const float N = 1 / a0;
			B0 = b0 * N; B1 = b1 * N; B2 = b2 * N; A1 = a1 * N; A2 = a2 * N;
		}
		static float Omega(float Hz, float Rate) { return Tau * std::min(Hz, Rate * 0.45f) / Rate; }
		void Low(float Hz, float Q, float Rate)
		{
			const float W = Omega(Hz, Rate), C = std::cos(W), A = std::sin(W) / (2 * Q);
			Put((1 - C) / 2, 1 - C, (1 - C) / 2, 1 + A, -2 * C, 1 - A);
		}
		void High(float Hz, float Q, float Rate)
		{
			const float W = Omega(Hz, Rate), C = std::cos(W), A = std::sin(W) / (2 * Q);
			Put((1 + C) / 2, -1 - C, (1 + C) / 2, 1 + A, -2 * C, 1 - A);
		}
		void Band(float Hz, float Q, float Rate)
		{
			const float W = Omega(Hz, Rate), C = std::cos(W), A = std::sin(W) / (2 * Q);
			Put(A, 0, -A, 1 + A, -2 * C, 1 - A);
		}
		void Peak(float Hz, float Q, float Db, float Rate)
		{
			const float W = Omega(Hz, Rate), C = std::cos(W), A = std::sin(W) / (2 * Q), G = std::pow(10.f, Db / 40);
			Put(1 + A * G, -2 * C, 1 - A * G, 1 + A / G, -2 * C, 1 - A / G);
		}
		void Shelf(float Hz, float Db, float Rate)
		{
			const float W = Omega(Hz, Rate), C = std::cos(W), G = std::pow(10.f, Db / 40), R = 2 * std::sqrt(G) * std::sin(W) * 0.70710678f;
			Put(G * (G + 1 + (G - 1) * C + R), -2 * G * (G - 1 + (G + 1) * C), G * (G + 1 + (G - 1) * C - R),
				G + 1 - (G - 1) * C + R, 2 * (G - 1 - (G + 1) * C), G + 1 - (G - 1) * C - R);
		}
	};

	/** A struck part: a decaying sine that can be hit again at any time. */
	struct Mode
	{
		float C = 0, R = 0, Y1 = 0, Y2 = 0, Gain = 0;
		void Tune(float Hz, float Decay, float Rate)
		{
			R = std::exp(-1 / (Decay * Rate));
			const float W = Tau * std::min(Hz, Rate * 0.45f) / Rate;
			C = 2 * R * std::cos(W);
			Gain = std::sin(W);
		}
		float operator()(float X)
		{
			const float Y = X * Gain + C * Y1 - R * R * Y2;
			Y2 = Y1; Y1 = Y;
			return Y;
		}
		/** Ring at about this amplitude. */
		void Hit(float Amplitude) { Y1 += Amplitude * Gain; }
	};

	struct Glide
	{
		float Now = 0, Target = 0;
		void Step(float K) { Now += (Target - Now) * K; }
	};

	/** What the recordings lack: how the exhaust, intake and gears of each kind of engine behave under load. */
	struct Character
	{
		/** Firing strengths over one cycle. Uneven banks and tired cylinders give the engine its walk. */
		std::array<float, 8> Order;
		int Cylinders;
		float Pipe;      // metres from valve to tailpipe
		float Ring;      // how long the pipe keeps ringing
		float Exhaust;
		float Muffler;   // Hz the silencer lets through at full load
		float Intake;
		float IntakeHz;
		float Clatter;   // diesel combustion knock
		float Tappets;
		float Whine;     // straight or worn gears
		float Lope;      // how unevenly it idles
		float Edge;      // how hard it distorts at full load
		float Rattle;
	};

	const Character Four{ { 1, .86f, .95f, .79f }, 4, 3.1f, .56f, .30f, 1150, .15f, 330, 0, .10f, .055f, .10f, .5f, .6f };
	const Character FourTidy{ { 1, .96f, .98f, .94f }, 4, 3.4f, .42f, .17f, 760, .09f, 260, 0, .025f, .03f, .03f, .25f, .22f };
	const Character Triple{ { 1, .81f, .92f }, 3, 2.2f, .52f, .27f, 1350, .14f, 420, 0, .07f, .06f, .12f, .45f, .55f };
	const Character AirTwin{ { 1, .74f }, 2, 1.15f, .5f, .34f, 1700, .12f, 480, 0, .19f, .08f, .22f, .55f, .8f };
	const Character AirFlatFour{ { 1, .84f, .9f, .82f }, 4, 1.9f, .5f, .28f, 1600, .14f, 520, 0, .15f, .07f, .1f, .45f, .5f };
	const Character TwoStroke{ { 1, .88f }, 2, 1.62f, .71f, .37f, 2300, .16f, 610, 0, .03f, .07f, .42f, .75f, .85f };
	const Character TwoStrokeTriple{ { 1, .85f, .93f }, 3, 1.8f, .69f, .33f, 2100, .16f, 560, 0, .03f, .07f, .34f, .7f, .7f };
	const Character DieselFour{ { 1, .88f, .93f, .8f }, 4, 2.9f, .5f, .33f, 780, .11f, 240, .23f, .06f, .10f, .07f, .5f, .8f };
	const Character DieselSix{ { 1, .9f, .96f, .84f, .93f, .88f }, 6, 3.9f, .58f, .45f, 640, .17f, 190, .30f, .05f, .16f, .05f, .6f, 1 };
	const Character Sport{ { 1, .92f, .97f, .9f }, 4, 2.5f, .6f, .37f, 2700, .27f, 510, 0, .06f, .10f, .16f, .85f, .35f };
	const Character Group{ { 1, .9f, .97f, .87f }, 4, 2.1f, .62f, .43f, 3300, .32f, 560, 0, .06f, .18f, .2f, 1, .5f };
	const Character TurboFour{ { 1, .93f, .96f, .9f }, 4, 1.9f, .5f, .34f, 1900, .21f, 640, 0, .05f, .09f, .14f, .8f, .35f };
	const Character FlatSixTurbo{ { 1, .87f, .95f, .83f, .97f, .9f }, 6, 1.7f, .48f, .36f, 1500, .19f, 470, 0, .09f, .07f, .06f, .7f, .15f };
	const Character CrossV8{ { 1, .7f, .93f, .62f, .97f, .74f, .88f, .66f }, 8, 3.6f, .5f, .40f, 1250, .17f, 300, 0, .02f, .03f, .04f, .6f, .1f };

	const Character& CharacterFor(int Style)
	{
		switch (Style)
		{
		case 2: return AirFlatFour;                          // Oltcit
		case 3: case 4: case 5: case 13: return FourTidy;    // Nova, Cielo, Liberta, Logan
		case 6: case 15: case MinistryVan: return DieselFour; // Papuc, ARO 244, van
		case 7: return Triple;                               // Tico
		case 9: case 10: return DieselSix;                   // DAC, ROMAN
		case 11: case 25: return AirTwin;                    // Lăstun, 126p
		case 12: return TwoStroke;                           // Trabant
		case 26: return TwoStrokeTriple;                     // Tourist
		case 16: case 20: return Sport;                      // 1410 Sport, M3
		case 17: case 30: return Group;                      // VFTS, A.C.R. 1310
		case 18: return TurboFour;                           // R5 Turbo
		case 19: return CrossV8;                             // 500 E
		case 21: return FlatSixTurbo;                        // 911 Turbo
		default: return Four;
		}
	}

	const Profile Profiles[] = {
#include "VehicleProfiles.inl"
	};
	static_assert(sizeof(Profiles) / sizeof(Profiles[0]) == MinistryVan + 1, "One profile per registration and the van");

	float Read(const Take& Clip, double At)
	{
		const uint32_t I = uint32_t(At);
		const float T = float(At - I);
		const uint32_t N = Clip.Count;
		auto Sample = [&](uint32_t K) { return Clip.bLoop ? float(Clip.Samples[K % N]) : K < N ? float(Clip.Samples[K]) : 0.f; };
		const float A = I ? Sample(I - 1) : Clip.bLoop ? Sample(N - 1) : 0, B = Sample(I), C = Sample(I + 1), D = Sample(I + 2);
		// Four-point Hermite
		const float M = 0.5f * (C - A), E = 0.5f * (D - B), Dy = B - C;
		return ((((2 * Dy + M + E) * T - 3 * Dy - 2 * M - E) * T + M) * T + B) * (1.f / 32768.f);
	}

	struct Loop
	{
		const Take* Clip = nullptr;
		double At = 0;
		Glide Gain, Rate{ 1, 1 };
		float Pan = 0;

		void Aim(const Take* Next, float Level, float Speed, float InPan, Dice& D)
		{
			if (Next && Next != Clip && (Gain.Now < 0.0005f || !Clip))
			{
				Clip = Next;
				At = D.Unit() * Clip->Count;
				Rate.Now = Speed;
			}
			// A loop that must change clip fades first, then starts the new one.
			Gain.Target = Next == Clip ? Level : 0;
			Rate.Target = Speed;
			Pan = InPan;
		}
	};

	struct Shot
	{
		const Take* Clip = nullptr;
		double At = 0;
		float Rate = 1, Level = 0, Pan = 0;
		int Delay = 0, Left = 0, Fade = 1;
		int Bus = 0;
	};

	enum { EngineBus, RoadBus, CabinBus, BusCount };
	struct Wet2 { float L = 0, R = 0; };
}

const Profile& ProfileFor(int Style)
{
	return Profiles[Style >= 0 && Style <= MinistryVan ? Style : 0];
}

bool Bank::Load(std::vector<uint8_t>&& File)
{
	Bytes = std::move(File);
	Takes.clear();
	if (Bytes.size() < 12 || std::memcmp(Bytes.data(), "AVB1", 4) != 0) return false;
	auto Word = [&](size_t At) { uint32_t V; std::memcpy(&V, Bytes.data() + At, 4); return V; };
	const uint32_t Count = Word(4);
	const size_t Head = 12 + size_t(Count) * 40;
	if (Bytes.size() < Head) return false;
	const int16_t* Pcm = reinterpret_cast<const int16_t*>(Bytes.data() + Head);
	const size_t Total = (Bytes.size() - Head) / 2;
	for (uint32_t I = 0; I < Count; I++)
	{
		const size_t At = 12 + size_t(I) * 40;
		Take T;
		T.Name = std::string(reinterpret_cast<const char*>(Bytes.data() + At), strnlen(reinterpret_cast<const char*>(Bytes.data() + At), 24));
		std::memcpy(&T.Hz, Bytes.data() + At + 24, 4);
		T.bLoop = Word(At + 28) != 0;
		const uint32_t First = Word(At + 32);
		T.Count = Word(At + 36);
		if (!T.Count || size_t(First) + T.Count > Total) return false;
		T.Samples = Pcm + First;
		Takes.push_back(T);
	}
	return true;
}

const Take* Bank::Find(const char* Name) const
{
	for (const Take& T : Takes)
		if (T.Name == Name) return &T;
	return nullptr;
}

struct Voice::State
{
	std::shared_ptr<const Bank> Clips;
	float Rate, Dt;
	int Channels;
	Dice D;
	Controls C;
	const Profile* P = nullptr;
	const Character* K = nullptr;
	int Style = -1;

	// Engine
	std::array<Loop, 6> Layers;
	Glide Hz{ 28, 28 }, Pull, Throttle, Alive, ClutchDip{ 1, 1 };
	double Fire = 0;
	int Cylinder = 0;
	float Strength = 1, Bang = 0, Env = 0, KnockEnv = 0, TapEnv = 0, Skipped = 1;
	std::vector<float> Pipe;
	int PipeAt = 0;
	float PipeLow = 0;
	Biquad Muffler, Rumble, IntakeBand, Knock1, Knock2, Tap, PulseHigh;
	double Mesh = 0, Diff = 0, Cam = 0;
	float Clock = 0, IgnitionAt = -10, MissPhase = 0;
	bool bWasRunning = false, bEver = false;
	int LastGear = 0;
	Loop Spool;
	float Pressure = 0, FlutterAt = 0, KnockAt = 0, SputterAt = 0, LastLoad = 0;
	bool bBrakeCharged = false;

	// Road
	Loop Tyres, Skid, Scrape, Wind, Roof, Wiper;
	Biquad Scrub1, Scrub2, Rolling, CobbleBand, GustBand, SnowBand, Whistle;
	double Stone = 0;
	float StoneEnv = 0, GritAt = 0;
	float RoughNoise = 0;

	// Cabin
	std::array<Mode, 5> Panels;   // roof and scuttle under rain
	std::array<Mode, 6> Trim;     // glovebox lid, dash, seat frame, window glass
	std::array<Mode, 3> Glass;    // the bottle
	std::array<Mode, 4> Cooling;  // exhaust shields and manifold
	float BottleX = 0, BottleV = 0;
	Biquad BottleRoll;
	Glide Indoors, Rain, DropLevel;
	float RattleAt = 0;
	Biquad ShelfL, ShelfR, BodyL, BodyR, WiperBand, OutsideL, OutsideR, SubL, SubR;
	float IndicatorPhase = 0;
	bool bRelay = false;
	Mode Relay;
	float WiperTime = 0;
	double Joint2 = -1;

	// Heat
	float Warm = 0, TickAt = 0;

	std::array<Shot, 14> Shots;
	double SumEngine = 0, SumRoad = 0, SumCabin = 0;
	int64_t Measured = 0;

	State(std::shared_ptr<const Bank> InBank, float InRate, int InChannels, uint32_t Seed)
		: Clips(std::move(InBank)), Rate(InRate), Dt(1 / InRate), Channels(InChannels), D(Seed)
	{
		Pipe.assign(size_t(Rate * 0.06f), 0.f);
		PulseHigh.High(38, 0.7f, Rate);
		Scrub1.Band(740, 5, Rate);
		Scrub2.Band(1160, 7, Rate);
		CobbleBand.Band(118, 1.1f, Rate);
		SnowBand.Band(520, 0.8f, Rate);
		GustBand.Low(500, 0.6f, Rate);
		Whistle.Band(2300, 5, Rate);
		SubL.High(34, 0.7f, Rate);
		SubR.High(34, 0.7f, Rate);
		Rolling.Low(160, 0.8f, Rate);
		BottleRoll.Band(1850, 3, Rate);
		Relay.Tune(2650, 0.0035f, Rate);
		OutsideL.Low(16000, 0.7f, Rate);
		OutsideR.Low(16000, 0.7f, Rate);
	}

	void Become(int Next)
	{
		Style = Next;
		P = &ProfileFor(Style);
		K = &CharacterFor(Style);
		Hz.Now = Hz.Target = P->Idle;
		LastGear = 0;
		Pressure = 0;
		bBrakeCharged = false;
		LayerCount = 0;
		for (int I = 0; I < P->LayerCount; I++)
			if (const Take* Clip = Clips->Find(P->Layers[I])) Recorded[LayerCount++] = Clip;
		// The original never revved these past 1.7 times their highest take. The simulated gearbox lets the player.
		if (const char* Above = P->bTruck ? "aroPull" : K->Clatter > 0 || P->bSmall ? nullptr : "sportRun")
			if (const Take* Clip = Clips->Find(Above))
				if (LayerCount && Recorded[LayerCount - 1]->Hz < Clip->Hz * 0.85f) Recorded[LayerCount++] = Clip;
		Tap.Band(P->bTruck ? 2600 : 3900, 2.5f, Rate);
		Knock1.Band(P->bTruck ? 1350 : 1950, 2.2f, Rate);
		Knock2.Band(P->bTruck ? 640 : 880, 3, Rate);
		Rumble.Band(P->bTruck ? 58 : 84, 1.2f, Rate);
		// Sheet metal: a big flat truck roof drums lower than a Tico's.
		const float Size = P->bTruck ? 0.62f : P->bSmall ? 1.24f : 1;
		const float Roofs[5] = { 171, 296, 463, 838, 1490 }, RoofDecay[5] = { .05f, .038f, .026f, .013f, .007f };
		for (int I = 0; I < 5; I++) Panels[I].Tune(Roofs[I] * Size * (1 + 0.013f * ((Style * 7 + I * 5) % 9)), RoofDecay[I], Rate);
		const float Parts[6] = { 214, 387, 690, 1240, 2070, 3350 };
		for (int I = 0; I < 6; I++) Trim[I].Tune(Parts[I] * (0.88f + 0.031f * ((Style * 5 + I * 3) % 9)), 0.018f / (1 + I * 0.55f), Rate);
		Glass[0].Tune(1960, .052f, Rate);
		Glass[1].Tune(4370, .031f, Rate);
		Glass[2].Tune(6820, .014f, Rate);
		const float Metal[4] = { 2310, 3420, 4710, 6240 };
		for (int I = 0; I < 4; I++) Cooling[I].Tune(Metal[I] * (0.94f + 0.02f * ((Style * 3 + I) % 7)), 0.021f / (1 + 0.4f * I), Rate);
		SetView(C.bInside);
	}

	void SetView(bool bInside)
	{
		// The original's cabin: the bulkhead takes 6.5 dB off the top and the shell adds a little at 146 Hz.
		ShelfL.Shelf(1220, bInside ? -6.5f : 0, Rate); ShelfR = CopyOf(ShelfL, ShelfR);
		BodyL.Peak(146, 0.87f, bInside ? 2.f : 0, Rate); BodyR = CopyOf(BodyL, BodyR);
		OutsideL.Low(bInside ? 1240.f : 16000.f, 0.7f, Rate); OutsideR = CopyOf(OutsideL, OutsideR);
	}
	static Biquad CopyOf(const Biquad& From, const Biquad& Memory)
	{
		Biquad Next = From;
		Next.Z1 = Memory.Z1; Next.Z2 = Memory.Z2;
		return Next;
	}

	void Play(const char* Name, float Level, float Pan, float Speed, int Bus, float Delay = 0, float Duration = 99)
	{
		const Take* Clip = Clips->Find(Name);
		if (!Clip || Level < 0.0002f) return;
		Shot* Free = &Shots[0];
		for (Shot& S : Shots)
		{
			if (!S.Clip) { Free = &S; break; }
			if (S.Left < Free->Left) Free = &S;
		}
		const float Seconds = std::min(Duration, Clip->Count / (48000.f * Speed));
		Free->Clip = Clip;
		Free->At = 0;
		Free->Rate = Speed;
		Free->Level = Level;
		Free->Pan = Pan;
		Free->Bus = Bus;
		Free->Delay = int(Delay * Rate);
		Free->Left = int(Seconds * Rate);
		Free->Fade = std::max(1, int(std::min(Seconds * 0.36f, 0.2f) * Rate));
	}

	void Ignite(bool bAgain)
	{
		IgnitionAt = Clock + P->StarterDelay;
		const bool bPlain = std::strcmp(P->Starter, "start") == 0;
		const float Level = bPlain ? (bAgain ? 0.49f : 0.58f) : std::strcmp(P->Starter, "dieselStart") == 0 ? 0.62f : 0.81f;
		Play(P->Starter, Level, 0.14f, P->StarterRate, EngineBus);
	}

	void Shutdown(bool bStalled)
	{
		Play("stop", bStalled ? 0.52f : 0.39f, 0.08f, P->Stop * (bStalled ? 0.76f : 0.95f), EngineBus);
		if (P->bTruck || Style == 15) Play("bang", 0.16f, -0.14f, 0.6f, EngineBus, 0.42f);
		if (bStalled) for (Mode& M : Trim) M.Hit(0.07f * D.Noise());
	}

	void Strike(float Force, float Side)
	{
		// Axle over an expansion joint: a short thud, then everything loose in the car answers.
		Play("bump", 0.2f * Force, 0.35f * Side, (P->bTruck ? 0.62f : 0.86f) * D.Around(0.12f), RoadBus, 0, 0.24f);
		for (Mode& M : Trim) M.Hit(Force * K->Rattle * 0.11f * D.Noise());
		BottleV += Force * 0.5f * D.Noise();
	}

	void Control()
	{
		const float Block = BlockFrames * Dt;
		if (Style != C.Style) Become(C.Style);
		const float V = std::fabs(C.Speed);
		const bool bRunning = C.bRunning;
		if (bRunning != bWasRunning)
		{
			if (bRunning && !(V > 3 && !bEver)) Ignite(bEver && Warm > 0.05f);
			else if (bRunning) IgnitionAt = Clock - 2;   // already moving when it came into earshot
			else if (bEver) Shutdown(V > 1.5f || C.Condition <= 0 || C.Fuel <= 0);
			bWasRunning = bRunning;
			bEver = true;
		}
		// About a minute and a half of driving warms it through. It cools slower, in the open and at a standstill.
		Warm += ((bRunning ? 0.55f + 0.45f * Clamp01(C.Load) : 0) - Warm) * Block / (bRunning ? 45 : 95);

		const float Damage = Clamp01((73 - C.Condition) / 57);
		const float Lift = LastLoad - C.Load;
		const float Soil = C.Surface == Ground::Gravel ? 0.34f : C.Surface == Ground::Grass ? 0.26f : C.Surface == Ground::Sand ? 0.3f : 0;
		const float Dirt = Clamp01(Soil / 0.34f);

		// Gear changes: an audible gap in the pull, a clunk through the shell and, in some cars, a bang in the pipe.
		const int Forward = std::max(0, C.Gear);
		if (bRunning && C.Gear != LastGear && V > 1)
		{
			const float Change = P->Clutch > 0 ? P->Clutch : P->bTruck ? 0.38f : P->bSmall ? 0.16f : 0.24f;
			ClutchDip.Now = 0.3f;
			ClutchDip.Target = 1;
			DipRate = 1 / std::max(0.05f, Change * 0.6f);
			if (Forward > LastGear)
			{
				if (P->Clutch > 0) Play("fxShift", Style == 19 ? 0.072f : 0.18f, -0.27f, 0.15f / P->Clutch, EngineBus, 0, 0.14f);
				else Play("fxShift", 0.24f, -0.1f, P->bTruck ? 0.59f : P->bSmall ? 1.08f : 0.77f, EngineBus);
				if (Style == 17 || Style == 30) Play("bang", 0.16f, 0.18f, 1.64f, EngineBus, 0.051f, 0.084f);
				if (P->bTruck || K->Clatter > 0.1f || Style == 23 || Style == 24) Play("bang", P->bTruck ? 0.19f : 0.09f, 0.14f, 0.65f, RoadBus, 0.12f, 0.27f);
				if (Pressure > 0.26f && Clock > FlutterAt) Flutter(true);
			}
			else Play("fxShift", 0.145f, 0.12f, P->bTruck ? 0.62f : 0.87f, EngineBus, 0, 0.115f);
		}
		LastGear = C.Gear;
		ClutchDip.Now += (1 - ClutchDip.Now) * std::min(1.f, DipRate * Block);

		// Engine speed. The recordings are indexed by firing rate.
		const float Miss = Damage > 0 || C.Fuel < 0.02f
			? std::pow(std::fabs(std::sin(MissPhase)), 8.f) * std::max(Damage, C.Fuel < 0.02f ? 0.85f : 0.f) : 0;
		MissPhase += Block * 16;
		const float Still = Clamp01(1 - V / 5);
		Hunt += ((D.Noise() * K->Lope * 16) - Hunt) * std::min(1.f, Block * 7);
		const float FromRpm = C.Rpm > 50 ? C.Rpm / P->RpmPerHz : P->Idle;
		Hz.Target = std::max(5.f, FromRpm + std::sin(Clock * 10) * 0.22f + Hunt * Still - Miss * 4) * C.Doppler;
		Hz.Step(std::min(1.f, Block * 45));
		Pull.Target = Clamp01(C.Load);
		Pull.Step(std::min(1.f, Block * (C.Load > Pull.Now ? 14 : 10)));
		Throttle.Target = Clamp01(C.Throttle);
		Throttle.Step(std::min(1.f, Block * 16));
		Alive.Target = bRunning ? Clamp01((Clock - IgnitionAt - 0.25f) * 2.3f) : 0;
		Alive.Step(std::min(1.f, Block * (bRunning ? 30 : 14)));

		const float Hill = std::fabs(C.Grade) > 0.008f ? 1 + 0.132f * Clamp01(C.Grade * 9) * Pull.Now : 1;
		const float Spin = Clamp01((Hz.Now / P->Idle - 1) / 4);
		Power = (0.15f + Pull.Now * 0.2f + Spin * 0.07f) * (1 - 0.53f * Miss) * P->Gain * Hill * ClutchDip.Now * Alive.Now;
		for (int I = 0; I < LayerCount; I++)
		{
			const Take* Clip = Recorded[I];
			const int Other = Hz.Now < Clip->Hz ? I - 1 : I + 1;
			const Take* Neighbour = Other >= 0 && Other < LayerCount ? Recorded[Other] : nullptr;
			const float Share = Neighbour ? std::max(0.f, (Hz.Now - Neighbour->Hz) / (Clip->Hz - Neighbour->Hz)) : 1;
			const float Spread = (I % 2 ? -1.f : 1.f) * (P->Clutch > 0 ? 0.19f : 0.1f);
			Layers[I].Aim(Clip, Power * std::sqrt(Share), std::min(1.9f, std::max(0.6f, Hz.Now / Clip->Hz)), Spread, D);
		}
		for (int I = LayerCount; I < int(Layers.size()); I++) Layers[I].Gain.Target = 0;
		Muffler.Low(K->Muffler * (0.3f + 0.7f * Pull.Now) + Hz.Now * 2, 0.8f, Rate);
		IntakeBand.Band(K->IntakeHz * (0.72f + 0.6f * Spin), 1.5f, Rate);

		// Turbocharger, as in the original: it spools with the load and dumps once on a lift or a shift.
		if (P->Boost > 0)
		{
			const float Want = bRunning ? Pull.Now * Clamp01((V - 4) / 17) : 0;
			if (Want < Pressure * 0.57f && Pressure > 0.26f && Clock > FlutterAt) Flutter(false);
			Pressure += (Want - Pressure) * (1 - std::exp(-Block * (Want > 0 ? 7 : 12)));
			const float Tone = P->Boost > 0.3f ? 0.85f : 1.12f;
			Spool.Aim(Clips->Find("spool"), Pressure * (0.038f + P->Boost * 0.24f),
				Tone * (0.5f + 0.32f * Pressure + 0.48f * std::min(1.f, C.Rpm / 6500)) * C.Doppler, -0.26f, D);
		}
		else Spool.Gain.Target = 0;

		// Lifting off: the two-strokes pop, the tuned cars crackle.
		if (bRunning && Lift > 0.02f && LastLoad > 0.3f && C.Load < 0.12f && V > 8 && Clock > SputterAt)
		{
			if (Style == 12 || Style == 26)
			{
				Play("bang", 0.094f, -0.17f, 1.54f, EngineBus, 0.025f, 0.092f);
				Play("bang", 0.067f, -0.14f, 1.8f, EngineBus, 0.143f, 0.072f);
				SputterAt = Clock + 1.4f;
			}
			else if (K->Edge > 0.8f && Spin > 0.5f)
			{
				for (int I = 0; I < 3; I++) Play("bang", 0.085f * D.Around(0.8f), 0.2f, 1.5f * D.Around(0.4f), EngineBus, 0.05f + I * 0.085f * D.Around(0.6f), 0.08f);
				SputterAt = Clock + 1.1f;
			}
		}
		Drift += (D.Noise() * 0.11f - Drift) * std::min(1.f, Block * 9);
		Wander = 1 + std::min(0.02f, std::max(-0.02f, Drift));
		LastLoad += (C.Load - LastLoad) * std::min(1.f, Block * 6);
		if (bRunning && Damage > 0 && KnockAt < Clock)
		{
			Play("bang", 0.16f * Damage, -0.23f, D.Around(0.18f) * 0.39f, EngineBus);
			KnockAt = Clock + D.Around(0.48f) * (0.44f - std::min(0.2f, V * 0.004f));
		}
		if (P->bTruck)
		{
			if (bRunning && V > 5) bBrakeCharged = true;
			else if (bBrakeCharged && V < 1.4f)
			{
				bBrakeCharged = false;
				if (bRunning) Play("airBrake", 0.29f, -0.21f, Style == 9 ? 0.81f : 0.94f, RoadBus);
			}
		}

		// Tyres
		const float Wet = Clamp01(C.Wet);
		bWetRoad = Wet > (bWetRoad ? 0.39f : 0.52f);
		const float Snow = C.Surface == Ground::Snow ? 1.f : 0;
		const float Size = P->bTruck ? 0.33f : P->bSmall ? 0.2f : 0.25f;
		Tyres.Aim(Clips->Find(bWetRoad ? "wheelsWet" : "streetTires"),
			Size * Clamp01(V / 28) * (0.69f + 1.12f * Wet + 0.28f * Dirt) * (1 - 0.6f * Snow) * (C.Surface == Ground::Rail ? 0.4f : 1),
			(0.51f + V * 0.021f) * (P->bTruck ? 0.78f : P->bSmall ? 1.13f : 1) * (1 - 0.14f * Dirt - 0.35f * Soil) * C.Doppler, 0, D);
		const float Grip = (1 - 0.88f * Dirt) * (1 - 0.7f * Wet) * (1 - 0.9f * Snow);
		const float Slide = Clamp01((C.Slip - 0.32f) / 0.45f);
		Skid.Aim(Clips->Find("skid"), 0.35f * Clamp01(V / 9) * Slide * Slide * Grip, (0.9f + V * 0.009f) * C.Doppler, 0.09f, D);
		// Before the tyre lets go it moans. That is the warning.
		ScrubTarget = 0.5f * Clamp01(V / 7) * Clamp01((C.Slip - 0.08f) / 0.22f) * (1 - 0.7f * Slide) * Grip;
		const float ScrubTone = (560 + 130 * Clamp01(C.Slip * 2) + V * 4) * (P->bTruck ? 0.55f : P->bSmall ? 1.2f : 1) * C.Doppler;
		Scrub1.Band(ScrubTone, 9, Rate);
		Scrub2.Band(ScrubTone * 1.53f, 12, Rate);
		SlushTarget = Clamp01(V / 9) * (0.16f * Slide * std::max(Wet, Snow) + 0.13f * Snow * Clamp01(V / 5));
		const float Rough = C.Surface == Ground::Cobbles ? 1 : C.Surface == Ground::Rail ? 0.5f : C.Surface == Ground::Asphalt ? 0.16f : 0.6f + 0.3f * Dirt;
		RoadTarget = 0.5f * Rough * Clamp01(V / 15) * (P->bTruck ? 1.25f : 1);
		Bumpy = Rough * Clamp01(V / 13);
		CobbleBand.Band(P->bTruck ? 82.f : 118.f, 1.1f, Rate);
		Scrape.Aim(Clips->Find("scrape"), Damage * 0.058f * Clamp01(V / 16), 0.39f + 0.01f * V, -0.2f, D);
		if (Dirt > 0 && V > 1.2f && Clock >= GritAt)
		{
			const float Pace = Clamp01(V / 19), Amount = Dirt * Pace * (Slide > 0.3f ? 1.2f : 1) * D.Around(0.39f), Side = D.Noise() * 0.48f;
			Play("bump", (0.024f + 0.044f * Soil) * Amount, Side, D.Around(0.33f) * 0.87f, EngineBus, 0.002f, 0.11f);
			Play("fxGravel", 0.11f * Amount, Side, D.Around(0.16f), EngineBus, 0.016f, 0.18f);
			GritAt = Clock + (0.27f - 0.176f * Pace) * D.Around(0.47f);
		}

		// Air past the pillars grows with the square of speed.
		const float Air = Clamp01(V / 34);
		Wind.Aim(Clips->Find("wind"), (C.bInside ? 0.2f : C.bPlayer ? 0.13f : 0) * Air * Air, 0.9f + 0.5f * Air, 0.15f, D);
		WhistleTarget = C.bInside ? 0.035f * Air * Air * (P->bSmall || K->Rattle > 0.55f ? 1 : 0.4f) : 0;
		if (C.bInside != bView) { bView = C.bInside; SetView(bView); }
		Indoors.Target = C.bInside ? 1.f : 0;
		Indoors.Step(std::min(1.f, Block * 17));
		Rain.Target = Clamp01(C.Rain);
		Rain.Step(std::min(1.f, Block * 4));
		const float Moving = Clamp01(V / 22);
		Roof.Aim(Clips->Find("rain"), (0.075f + Moving * 0.05f) * Rain.Now * Indoors.Now, 0.79f + 0.1f * Moving, 0, D);
		DropRate = Rain.Now * (90 + 160 * Moving) * (Indoors.Now > 0.01f ? 1 : 0);

		// Wipers: the same half-cosine sweep as the meshes, on game time.
		const float Phase = std::fmod(C.Rain > 0.15f ? WiperTime : 1.2f, 2.4f) / 0.52f;
		const float Motion = Phase < 2 ? std::fabs(std::sin(3.14159265f * Phase)) : 0;
		Wiper.Aim(Clips->Find("fxWiper"), (Phase < 1 ? 0.14f : 0.115f) * Motion * Indoors.Now, 0.78f + 0.23f * Motion,
			0.38f * std::cos(3.14159265f * std::min(Phase, 2.f)), D);
		WiperBand.Band(580 + 920 * Motion, 1.65f, Rate);
		WiperTime += Block;

		// Loose trim
		if (Indoors.Now > 0.05f && Moving > 0.14f && Clock >= RattleAt)
		{
			Play("unlatch", Moving * ((P->bTruck ? 0.12f : 0.075f) * (0.4f + K->Rattle) + 0.09f * Clamp01(1 - C.Condition / 100)), 0.33f,
				D.Around(0.16f) * 1.21f, CabinBus, 0, 0.135f);
			RattleAt = Clock + (1.95f - Moving) * D.Around(0.61f) / (0.5f + Rough);
		}

		// The bottle in the passenger footwell. It rolls between the sill and the tunnel, 38 cm apart.
		if (C.bPlayer && HasBottle())
		{
			const float Push = -C.Lateral + D.Noise() * Bumpy * 5;
			const float Stick = std::fabs(Push) < 0.35f && std::fabs(BottleV) < 0.02f ? 1.f : 0;
			BottleV += (Push * (1 - Stick) - BottleV * 1.1f) * Block;
			BottleX += BottleV * Block;
			if (std::fabs(BottleX) > 0.19f)
			{
				const float Hit = std::min(1.5f, std::fabs(BottleV));
				if (Hit > 0.06f) for (int I = 0; I < 3; I++) Glass[I].Hit(Hit * (0.16f - 0.045f * I) * D.Around(0.5f));
				BottleX = BottleX > 0 ? 0.19f : -0.19f;
				BottleV *= -0.34f;
			}
		}

		// Flasher relay
		if (C.bIndicator)
		{
			IndicatorPhase += Block * 1.42f;
			if (IndicatorPhase >= 1) IndicatorPhase -= 1;
			const bool bNext = IndicatorPhase < 0.5f;
			if (bNext != bRelay) { Relay.Hit(bNext ? 0.13f : 0.09f); bRelay = bNext; }
		}
		else { IndicatorPhase = 0; bRelay = false; }

		// Manifold and shields shrink as they cool. Quick at first, then further and further apart.
		if (!bRunning && Warm > 0.02f && V < 1)
		{
			if (TickAt < 0) TickAt = Clock + 1.6f + D.Unit();
			if (Clock > TickAt)
			{
				const int I = int(D.Unit() * 3.99f);
				const float Force = (0.35f + 0.65f * D.Unit()) * std::sqrt(Warm);
				Cooling[I].Hit(0.26f * Force);
				Cooling[(I + 1) % 4].Hit(0.09f * Force);
				TickAt = Clock - std::log(1 - 0.98f * D.Unit()) * (0.42f / std::max(0.04f, Warm * Warm)) + 0.07f;
			}
		}
		else TickAt = -1;

		if (Joint2 >= 0 && Clock >= Joint2)
		{
			Strike(JointForce * 0.86f, JointSide);
			Joint2 = -1;
		}
	}
	std::array<const Take*, 6> Recorded{};
	int LayerCount = 0;
	/** Keeps the pipe from beating steadily against the recorded take. */
	float Drift = 0, Wander = 1;
	float DipRate = 6, Hunt = 0, Power = 0, ScrubTarget = 0, SlushTarget = 0, RoadTarget = 0, Bumpy = 0, WhistleTarget = 0, DropRate = 0;
	float ScrubGain = 0, SlushGain = 0, RoadGain = 0, WhistleGain = 0, PulseGain = 0, WhineGain = 0, JointForce = 0, JointSide = 0;
	bool bWetRoad = false, bView = false;

	bool HasBottle() const { return Style == 0 || Style == 1 || Style == 6 || Style == 10 || Style == 12 || Style == 15; }

	void Flutter(bool bShift)
	{
		Play("flutter", 0.14f + Pressure * 0.32f, 0.32f, P->Boost > 0.3f ? 0.85f : 1.12f, EngineBus, 0.012f);
		Pressure *= bShift ? 0.38f : 0.13f;
		FlutterAt = Clock + 0.26f;
	}

	void Mix(Loop& L, Wet2* Bus, int Frames, float Smooth, Biquad* Through = nullptr)
	{
		if (!L.Clip || (L.Gain.Now < 0.00005f && L.Gain.Target < 0.00005f)) return;
		const double Step = L.Clip ? 48000.0 / Rate : 1;
		const float Left = std::sqrt(0.5f * (1 - L.Pan)) * 1.41421356f, Right = std::sqrt(0.5f * (1 + L.Pan)) * 1.41421356f;
		for (int I = 0; I < Frames; I++)
		{
			L.Gain.Step(Smooth);
			L.Rate.Step(0.0009f);
			float X = Read(*L.Clip, L.At) * L.Gain.Now;
			if (Through) X = (*Through)(X);
			Bus[I].L += X * Left;
			Bus[I].R += X * Right;
			L.At += L.Rate.Now * Step;
			if (L.At >= L.Clip->Count) L.At -= L.Clip->Count * std::floor(L.At / L.Clip->Count);
		}
	}

	void Engine(Wet2* Bus, int Frames)
	{
		for (Loop& L : Layers) Mix(L, Bus, Frames, 0.0011f);
		Mix(Spool, Bus, Frames, 0.0011f);
		const float Drive = Alive.Now * ClutchDip.Now;
		if (Drive < 0.0005f && PulseGain < 0.0001f) return;
		const bool bTwoStroke = K == &TwoStroke || K == &TwoStrokeTriple;
		const float Spin = Clamp01((Hz.Now / P->Idle - 1) / 4);
		const int Delay = std::max(24, std::min(int(Pipe.size()) - 2, int(2 * K->Pipe / 440.f * Rate)));   // hot gas carries sound faster
		const float Damp = 0.35f, Return = -K->Ring;
		const float Decay = std::exp(-Hz.Now * Dt * (bTwoStroke ? 7.5f : 5.2f));
		const float KnockDecay = std::exp(-Dt / 0.0045f), TapDecay = std::exp(-Dt / 0.0016f);
		const float Teeth = C.Gear < 0 ? 17.f : C.Gear == 0 ? 0 : 13.5f + 2.9f * C.Gear;
		const float Shaft = Hz.Now * P->RpmPerHz / 60;
		const float MeshHz = Teeth * Shaft * (C.Gear < 0 ? 1 : 0.92f), DiffHz = std::fabs(C.Speed) * 5.6f * C.Doppler;
		const float WhineLevel = C.Gear == 0 ? 0 : K->Whine * (C.Gear < 0 ? 0.62f : 0.32f / (0.6f + 0.4f * std::abs(C.Gear))) * (0.35f + 0.65f * Pull.Now) * Clamp01(std::fabs(C.Speed) / 5) * Drive;
		const float DiffLevel = K->Whine * 0.13f * Clamp01((std::fabs(C.Speed) - 6) / 16) * (0.5f + 0.5f * Pull.Now);
		const float Exhaust = K->Exhaust * (0.26f + 0.74f * Pull.Now) * P->Gain * Drive;
		const float IntakeLevel = K->Intake * Pull.Now * Pull.Now * (0.5f + 0.8f * Spin) * 3.2f * Drive;
		const float Clatter = K->Clatter * (0.55f + 0.45f * Pull.Now) * (1 - 0.35f * Spin) * Drive;
		const float Tappets = K->Tappets * (0.5f + 0.5f * (1 - Spin)) * (1 + 1.6f * Clamp01((73 - C.Condition) / 57)) * Drive;
		const float EdgeGain = 1 + K->Edge * Pull.Now * 2.4f;
		for (int I = 0; I < Frames; I++)
		{
			PulseGain += (Exhaust - PulseGain) * 0.0012f;
			WhineGain += (WhineLevel - WhineGain) * 0.0012f;
			Fire += Hz.Now * Wander * Dt;
			if (Fire >= 1)
			{
				Fire -= 1;
				Cylinder = (Cylinder + 1) % K->Cylinders;
				const float Idle = 1 - Spin;
				// Two-strokes fire when they feel like it on a closed throttle.
				Skipped = bTwoStroke && Pull.Now < 0.25f && D.Unit() < 0.36f * Idle ? 0.12f : 1;
				Strength = K->Order[Cylinder] * D.Around(0.12f + K->Lope * Idle) * Skipped;
				Env = 1;
				KnockEnv = Strength * D.Around(0.5f);
				TapEnv = 1;
			}
			const float Noise = D.Noise();
			// Blow-down: a fast rise and an exponential tail, with a little of the turbulence behind it.
			const float Rise = std::min(1.f, float(Fire) * (bTwoStroke ? 11.f : 8.f));
			const float Pulse = (Env * Rise - 0.18f) * Strength + Noise * Env * 0.13f * (0.3f + Pull.Now);
			Env *= Decay;
			// The pipe is open at one end, so the wave returns inverted.
			const int Tail = PipeAt - Delay < 0 ? PipeAt - Delay + int(Pipe.size()) : PipeAt - Delay;
			PipeLow += (Pipe[size_t(Tail)] - PipeLow) * (1 - Damp);
			const float InPipe = Pulse + PipeLow * Return;
			Pipe[size_t(PipeAt)] = InPipe;
			if (++PipeAt >= int(Pipe.size())) PipeAt = 0;
			float Out = Muffler(PulseHigh(InPipe));
			Out = std::tanh(Out * EdgeGain) / std::sqrt(EdgeGain);
			float X = (Out + Rumble(Pulse) * 0.9f) * PulseGain;
			X += IntakeBand(Noise) * (0.35f + 0.65f * Env) * IntakeLevel;
			if (Clatter > 0.0005f) { X += (Knock1(Noise * KnockEnv) * 1.4f + Knock2(Noise * KnockEnv)) * Clatter * 1.9f; KnockEnv *= KnockDecay; }
			if (Tappets > 0.0005f) { X += Tap(Noise * TapEnv) * Tappets; TapEnv *= TapDecay; }
			Mesh += MeshHz * Dt; if (Mesh >= 1) Mesh -= std::floor(Mesh);
			Diff += DiffHz * Dt; if (Diff >= 1) Diff -= std::floor(Diff);
			const float A = Tau * float(Mesh), B = Tau * float(Diff);
			X += (std::sin(A) + 0.34f * std::sin(2 * A + 0.6f)) * WhineGain + std::sin(B) * DiffLevel;
			Bus[I].L += X * 0.98f;
			Bus[I].R += X * 1.02f;
		}
	}

	void Road(Wet2* Bus, int Frames)
	{
		Mix(Tyres, Bus, Frames, 0.0012f);
		Mix(Skid, Bus, Frames, 0.0012f);
		Mix(Scrape, Bus, Frames, 0.0012f);
		Mix(Wind, Bus, Frames, 0.0008f);
		const float V = std::fabs(C.Speed);
		if (V < 0.2f && ScrubGain + SlushGain + RoadGain < 0.0002f) return;
		const float StoneHz = C.Surface == Ground::Cobbles ? V / 0.11f : C.Surface == Ground::Rail ? V / 0.65f : 0;
		const float StoneDecay = std::exp(-Dt / 0.007f);
		for (int I = 0; I < Frames; I++)
		{
			ScrubGain += (ScrubTarget - ScrubGain) * 0.001f;
			SlushGain += (SlushTarget - SlushGain) * 0.0006f;
			RoadGain += (RoadTarget - RoadGain) * 0.0006f;
			const float Left = D.Noise(), Right = D.Noise();
			RoughNoise += (Left - RoughNoise) * 0.02f;
			const float Moan = (Scrub1(Left) * 1.5f + Scrub2(Left) * 0.9f) * ScrubGain * (0.6f + 2.4f * std::fabs(RoughNoise));
			float Low = Rolling(Right) * 0.8f;
			if (StoneHz > 0)
			{
				Stone += StoneHz * Dt;
				if (Stone >= 1) { Stone -= std::floor(Stone); StoneEnv = 0.35f + 0.65f * D.Unit(); }
				Low += CobbleBand(Right * StoneEnv) * 3.4f;
				StoneEnv *= StoneDecay;
			}
			const float Slush = SnowBand(Left) * SlushGain;
			Bus[I].L += Moan + Low * RoadGain + Slush;
			Bus[I].R += Moan * 0.92f + Low * RoadGain + Slush * 0.9f;
		}
	}

	void Inside(Wet2* Bus, int Frames)
	{
		Mix(Roof, Bus, Frames, 0.0008f);
		Mix(Wiper, Bus, Frames, 0.0012f, &WiperBand);
		const bool bBottle = C.bPlayer && HasBottle();
		const float Roll = bBottle ? Clamp01(std::fabs(BottleV) * 1.6f) * 0.05f : 0;
		const float Shake = Bumpy * K->Rattle * (1 + 0.8f * Clamp01(1 - C.Condition / 100)) * (C.bRunning ? 1 : 0.8f);
		const float Buzz = Alive.Now * K->Rattle * 0.0022f * (1 - Clamp01((Hz.Now / P->Idle - 1) * 1.8f));   // idling shakes the dash
		const float DropChance = DropRate * Dt;
		for (int I = 0; I < Frames; I++)
		{
			WhistleGain += (WhistleTarget - WhistleGain) * 0.0004f;
			const float Noise = D.Noise();
			// Rain: each drop is one small blow on the roof, scuttle or glass.
			float Hit = 0;
			if (DropChance > 0 && D.Unit() < DropChance) { const float S = D.Unit(); Hit = (0.12f + 0.88f * S * S * S) * 0.13f; }
			float Tin = 0;
			for (int M = 0; M < 5; M++) Tin += Panels[M](Hit * (M < 2 ? 1.f : 0.8f));
			// Trim shakes when the road does. Sparse kicks, so it rattles instead of hissing.
			if (D.Unit() < Shake * 0.0009f)
			{
				const size_t Which = size_t(D.Unit() * 5.99f);
				Trim[Which].Hit(Noise * 0.17f * Shake);
				Trim[(Which + 2) % 6].Hit(Noise * 0.07f * Shake);
			}
			float Loose = 0;
			for (int M = 0; M < 6; M++) Loose += Trim[M](Buzz * Env * (M == 3 ? 0.4f : 0.08f));
			float Bottle = 0;
			for (Mode& G : Glass) Bottle += G(0);
			if (Roll > 0) Bottle += BottleRoll(Noise) * Roll;
			const float Click = Relay(0);
			const float Side = 0.6f + 0.8f * Clamp01(BottleX * 2.6f + 0.5f);
			const float View = Indoors.Now;
			const float Air = Whistle(Noise) * WhistleGain;
			Bus[I].L += (Tin * 0.96f + Loose * 0.8f + Bottle * 0.55f + Click * 0.75f + Air) * View;
			Bus[I].R += (Tin * 1.04f + Loose * 1.1f + Bottle * Side + Click * 0.35f + Air * 0.7f) * View;
		}
	}

	void Render(float* Out, int Frames)
	{
		// Metal ticking is under the car, so everyone near it hears it.
		std::array<std::array<Wet2, BlockFrames>, BusCount> Bus{};
		Control();
		Engine(Bus[EngineBus].data(), Frames);
		Road(Bus[RoadBus].data(), Frames);
		if (Indoors.Now > 0.002f || C.bInside) Inside(Bus[CabinBus].data(), Frames);
		for (Shot& S : Shots)
		{
			if (!S.Clip) continue;
			const float Left = std::sqrt(0.5f * (1 - S.Pan)) * 1.41421356f, Right = std::sqrt(0.5f * (1 + S.Pan)) * 1.41421356f;
			for (int I = 0; I < Frames; I++)
			{
				if (S.Delay > 0) { S.Delay--; continue; }
				if (S.Left <= 0 || S.At >= S.Clip->Count) { S.Clip = nullptr; break; }
				const float X = Read(*S.Clip, S.At) * S.Level * std::min(1.f, float(S.Left) / S.Fade);
				Bus[size_t(S.Bus)][size_t(I)].L += X * Left;
				Bus[size_t(S.Bus)][size_t(I)].R += X * Right;
				S.At += S.Rate * 48000.0 / Rate;
				S.Left--;
			}
		}
		for (int I = 0; I < Frames; I++)
		{
			float Tick = 0;
			for (Mode& M : Cooling) Tick += M(0);
			Wet2 E = Bus[EngineBus][size_t(I)], R = Bus[RoadBus][size_t(I)], In = Bus[CabinBus][size_t(I)];
			E.L = SubL(BodyL(ShelfL(E.L + Tick))); E.R = SubR(BodyR(ShelfR(E.R + Tick)));
			R.L = OutsideL(R.L); R.R = OutsideR(R.R);
			SumEngine += E.L * E.L + E.R * E.R;
			SumRoad += R.L * R.L + R.R * R.R;
			SumCabin += In.L * In.L + In.R * In.R;
			const float L = E.L + R.L + In.L, Rr = E.R + R.R + In.R;
			if (Channels == 1) *Out++ = 0.5f * (L + Rr);
			else { *Out++ = L; *Out++ = Rr; for (int Ch = 2; Ch < Channels; Ch++) *Out++ = 0; }
		}
		Measured += Frames;
		Clock += Frames * Dt;
	}
};

Voice::Voice(std::shared_ptr<const Bank> InBank, float InRate, int InChannels, uint32_t Seed)
	: Self(std::make_unique<State>(std::move(InBank), InRate, InChannels, Seed)) {}
Voice::~Voice() = default;

void Voice::Set(const Controls& Next) { Self->C = Next; }

void Voice::Trigger(Event Kind, float Value)
{
	if (Self->Style < 0) Self->Become(Self->C.Style);
	const Profile& P = *Self->P;
	switch (Kind)
	{
	case Event::Horn:
		if (P.bTruck) Self->Play("airHorn", 0.64f, -0.08f, P.Horn, EngineBus);
		else if (Self->Style == 14 || Self->Style == 19 || Self->Style == 21)
		{
			Self->Play("horn", 0.42f, 0.17f, Self->Style == 14 ? 0.92f : P.Horn * 1.21f, EngineBus, 0.024f);
			Self->Play("horn", 0.55f, -0.12f, P.Horn, EngineBus);
		}
		else Self->Play("horn", 0.64f, -0.08f, P.Horn, EngineBus);
		break;
	case Event::Joint:
	{
		const float V = std::max(1.5f, std::fabs(Self->C.Speed));
		Self->JointForce = 0.35f + 0.65f * Clamp01(V / 20);
		Self->JointSide = Value;
		Self->Strike(Self->JointForce, Value);
		Self->Joint2 = Self->Clock + (P.bTruck ? 4.1f : P.bSmall ? 2.05f : 2.52f) / V;
		break;
	}
	case Event::Kerb:
		Self->Strike(1.4f * Clamp01(0.3f + std::fabs(Value)), Value);
		Self->Play("clang", 0.09f * std::fabs(Value), 0.3f * Value, 0.7f, RoadBus, 0.02f, 0.4f);
		break;
	case Event::Hot: Self->Warm = std::max(Self->Warm, 0.95f); break;
	case Event::Relay: Self->Relay.Hit(Value > 0 ? 0.13f : 0.09f); break;
	case Event::Bump: Self->Strike(std::fabs(Value), 0); break;
	case Event::Backfire: Self->Play("bang", 0.2f * Value, 0.2f, 1.2f, EngineBus); break;
	case Event::Shift: Self->Play("fxShift", 0.2f * Value, -0.1f, P.bTruck ? 0.59f : 0.8f, EngineBus); break;
	case Event::AirBrake: Self->Play("airBrake", 0.29f * Value, -0.2f, 0.94f, RoadBus); break;
	case Event::Door:
		for (Mode& M : Self->Trim) M.Hit(Self->K->Rattle * 0.09f * Self->D.Noise());
		break;
	}
}

void Voice::Render(float* Out, int Frames)
{
	while (Frames > 0)
	{
		const int Now = std::min(Frames, BlockFrames);
		Self->Render(Out, Now);
		Out += Now * Self->Channels;
		Frames -= Now;
	}
}

float Voice::Heat() const { return Self->Warm; }
void Voice::SetHeat(float Heat) { Self->Warm = Clamp01(Heat); }

void Voice::Join(bool bRunning, float Heat)
{
	Self->Warm = Clamp01(Heat);
	Self->bWasRunning = bRunning;
	Self->bEver = true;
	Self->IgnitionAt = Self->Clock - 2;
}

Levels Voice::TakeLevels()
{
	Levels L;
	const double N = std::max<int64_t>(1, Self->Measured * 2);
	L.Engine = std::sqrt(Self->SumEngine / N);
	L.Road = std::sqrt(Self->SumRoad / N);
	L.Cabin = std::sqrt(Self->SumCabin / N);
	Self->SumEngine = Self->SumRoad = Self->SumCabin = 0;
	Self->Measured = 0;
	return L;
}
}
