#include "AusterityAudioProof.h"

#include "AudioDevice.h"
#include "AusterityAudio.h"
#include "AusterityAudioParts.h"
#include "AusterityEvents.h"
#include "AusterityLog.h"
#include "AusterityState.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "ISubmixBufferListener.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Sound/SoundSubmix.h"

/** Keeps what one bus sends out. The engine's own recorder writes one file at a time. */
class FAusterityBusRecorder : public ISubmixBufferListener
{
public:
	FAusterityBusRecorder(const TCHAR* InName, USoundSubmix* InBus, float InGain) : Name(InName), Bus(InBus), Gain(InGain) {}
	virtual void OnNewSubmixBuffer(const USoundSubmix*, float* Audio, int32 Samples, int32 InChannels, const int32 InRate, double) override
	{
		FScopeLock Lock(&Guard);
		Channels = InChannels;
		Rate = InRate;
		for (int32 I = 0; I + Channels <= Samples; I += Channels)
			for (int32 C = 0; C < FMath::Min(Channels, 2); C++) Pcm.Add(Audio[I + C] * Gain);
	}
	virtual const FString& GetListenerName() const override { return Name; }

	bool Save(const FString& Path)
	{
		FScopeLock Lock(&Guard);
		const int32 Kept = FMath::Clamp(Channels, 1, 2), Bytes = Pcm.Num() * sizeof(float);
		TArray<uint8> Out;
		auto Text = [&](const char* Four) { Out.Append(reinterpret_cast<const uint8*>(Four), 4); };
		auto U32 = [&](uint32 V) { Out.Append(reinterpret_cast<const uint8*>(&V), 4); };
		auto U16 = [&](uint16 V) { Out.Append(reinterpret_cast<const uint8*>(&V), 2); };
		Text("RIFF"); U32(36 + Bytes); Text("WAVE"); Text("fmt "); U32(16);
		U16(3); U16(Kept); U32(Rate); U32(Rate * Kept * 4); U16(Kept * 4); U16(32);
		Text("data"); U32(Bytes);
		Out.Append(reinterpret_cast<const uint8*>(Pcm.GetData()), Bytes);
		return FFileHelper::SaveArrayToFile(Out, *Path);
	}

	FString Name;
	TWeakObjectPtr<USoundSubmix> Bus;
	/** Buses are written as loud as the desk's own gain makes them, so they compare with the output. */
	float Gain = 1;

private:
	FCriticalSection Guard;
	TArray<float> Pcm;
	int32 Channels = 2, Rate = 48000;
};

AAusterityAudioProofCar::AAusterityAudioProofCar()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Movable);
}

void AAusterityAudioProofCar::Go(float Kmh, float Rpm, int32 Gear, float Throttle, float Load, float Slip)
{
	Status.SpeedKmh = Kmh;
	Status.Rpm = Rpm;
	Status.Gear = Gear;
	Status.Throttle = Throttle;
	Status.EngineLoad = Load;
	Status.Slip = Slip;
}

AAusterityAudioProof::AAusterityAudioProof()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
}

UAusterityAudio* AAusterityAudioProof::Audio() const { return UAusterityAudio::Get(this); }

void AAusterityAudioProof::Begin(UWorld& World)
{
#if !UE_BUILD_SHIPPING
	FString Names;
	if (!FParse::Value(FCommandLine::Get(), TEXT("AudioProof="), Names)) return;
	FActorSpawnParameters How;
	How.ObjectFlags |= RF_Transient;
	AAusterityAudioProof* Proof = World.SpawnActor<AAusterityAudioProof>(How);
	Names.ParseIntoArray(Proof->Takes, TEXT("+"));
#endif
}

void AAusterityAudioProof::At(float Seconds, const TCHAR* Name, TFunction<void()> Do) { Steps.Add({ Seconds, Name, MoveTemp(Do) }); }

AAusterityAudioProofCar* AAusterityAudioProof::Car(int32 Style, const FVector& Where, float Yaw)
{
	AAusterityAudioProofCar* Made = GetWorld()->SpawnActor<AAusterityAudioProofCar>(Where, FRotator(0, Yaw, 0));
	Made->Status.Style = Style;
	Cars.Add(Made);
	return Made;
}

void AAusterityAudioProof::Listen(const FVector& Where, float Yaw)
{
	if (APlayerController* Player = GetWorld()->GetFirstPlayerController()) Player->SetAudioListenerOverride(nullptr, Where, FRotator(0, Yaw, 0));
}

void AAusterityAudioProof::Write()
{
	UAusterityState* State = UAusterityState::Get(this);
	auto Send = [this](const TCHAR* Name, const TCHAR* Id = TEXT(""), double Value = 1, FVector Where = FVector::ZeroVector, AActor* From = nullptr) {
		UAusterityEvents::Send(this, Name, Id, Value, Where, From);
	};
	auto Turn = [Send](const TCHAR* To) { Send(TEXT("radio"), To); };
	// High above the map, in the open, unless a take says otherwise.
	const FVector Sky(500, 500, 60000);
	Always = nullptr;
	Listen(Sky + FVector(0, 0, 160));

	auto Board = [this, State, Sky](int32 Style) {
		Mine = Car(Style, Sky);
		Mine->Status.Driver = EAusterityDriver::Player;
		Mine->Status.bEngineOn = true;
		Listen(Mine->Seat(-1).GetLocation() + FVector(0, 0, 60));
		return Mine.Get();
	};

	if (Take == TEXT("mix"))
	{
		// The question is whether a line is heard over the engine at full load, and over the radio.
		AAusterityAudioProofCar* Seat = Board(0);
		Seat->Go(92, 5100, 3, 1, 1);
		At(0.1f, TEXT("off"), [=] { Turn(TEXT("off")); });
		At(4, TEXT("line over full load"), [=, this] { State->Say(this, TEXT("storyBrief"), TEXT("Tanti Mioara|"), 100); });
		At(15, TEXT("full load"), [] {});
		At(18, TEXT("line over cruise"), [=, this] { Seat->Go(58, 2500, 4, 0.3f, 0.35f); State->Say(this, TEXT("storyAlex"), TEXT("Alex, contabilul|"), 100); });
		At(28, TEXT("radio"), [=] { Send(TEXT("radio"), TEXT("next")); Send(TEXT("radio"), TEXT("next")); });
		At(40, TEXT("line over radio"), [=, this] { State->Say(this, TEXT("storyMeter"), TEXT("Tanti Mioara|"), 100); });
		Length = 52;
	}
	else if (Take == TEXT("drive"))
	{
		AAusterityAudioProofCar* Seat = Board(0);
		Seat->Status.bEngineOn = false;
		At(0.1f, TEXT("radio off"), [=] { Turn(TEXT("off")); });
		At(0.5f, TEXT("door"), [=] { Send(TEXT("vehicle.door_shut"), TEXT(""), -1, Seat->GetActorLocation(), Seat); });
		At(1.5f, TEXT("starter"), [=] { Send(TEXT("vehicle.starter"), TEXT(""), 1, Seat->GetActorLocation(), Seat); Seat->Status.bEngineOn = true; Seat->Go(0, 820, 0, 0, 0.05f); });
		At(6, TEXT("pull"), [=, this] {
			Always = [=, T = 0.f](float Dt) mutable {
				T += Dt;
				const int32 Gear = T < 3 ? 1 : T < 7 ? 2 : 3;
				const float In = T < 3 ? T / 3 : T < 7 ? (T - 3) / 4 : FMath::Min(1.f, (T - 7) / 6);
				const float Top[] = { 0, 38, 66, 98 };
				Seat->Go(FMath::Lerp(Gear == 1 ? 2.f : Top[Gear - 1], Top[Gear], In), FMath::Lerp(Gear == 1 ? 1300.f : 3100.f, 5400.f, In), Gear, 1, 0.95f, Gear == 1 ? 1.1f : 0.5f);
			};
		});
		At(19, TEXT("cruise and joints"), [=, this] {
			Always = [=, T = 0.f](float Dt) mutable {
				const float Before = T;
				T += Dt;
				Seat->Go(60, 2650, 4, 0.28f, 0.33f, 0.4f);
				if (FMath::FloorToInt(T * 1.4f) != FMath::FloorToInt(Before * 1.4f)) Send(TEXT("vehicle.joint"), TEXT("joint"), 3, Seat->GetActorLocation(), Seat);
			};
		});
		At(26, TEXT("indicators"), [=, this] {
			Always = [=, T = 0.f](float Dt) mutable {
				const float Before = T;
				T += Dt;
				Seat->Go(30, 1500, 3, 0, 0.1f, 0.4f);
				const int32 Beat = FMath::FloorToInt(T * 3);
				if (Beat != FMath::FloorToInt(Before * 3)) Send(TEXT("vehicle.relay"), TEXT(""), Beat & 1, Seat->GetActorLocation(), Seat);
			};
		});
		At(30, TEXT("slide"), [=, this] { Always = nullptr; Seat->Go(46, 2900, 3, 0.2f, 0.2f, 1.9f); });
		At(32, TEXT("horn"), [=] { Seat->Go(0, 820, 0, 0, 0.05f); Seat->bHorn = true; });
		At(33, TEXT("horn off"), [=] { Seat->bHorn = false; });
		At(34, TEXT("impact"), [=] { Send(TEXT("vehicle.impact"), TEXT(""), 9, Seat->GetActorLocation() + FVector(200, 0, 60), Seat); });
		At(37, TEXT("engine off"), [=] { Send(TEXT("vehicle.engine_off"), TEXT(""), 1, Seat->GetActorLocation(), Seat); Seat->Status.bEngineOn = false; Seat->Go(0, 0, 0, 0, 0); });
		Length = 60;
	}
	else if (Take == TEXT("pursuit"))
	{
		AAusterityAudioProofCar* Seat = Board(0);
		Seat->Go(84, 4300, 3, 0.8f, 0.8f, 0.7f);
		AAusterityAudioProofCar* Cruiser = Car(27, Sky + FVector(-6000, 300, 0));
		AAusterityAudioProofCar* Van = Car(31, Sky + FVector(-9000, -500, 0));
		for (AAusterityAudioProofCar* Unit : { Cruiser, Van })
		{
			Unit->Status.Driver = EAusterityDriver::Militia;
			Unit->Status.bEngineOn = true;
			Unit->Go(90, 4400, 3, 1, 0.9f);
			Unit->bSiren = true;
		}
		Always = [=, T = 0.f](float Dt) mutable {
			T += Dt;
			Cruiser->SetActorLocation(Sky + FVector(-6000 + FMath::Min(T, 10.f) * 520, 300, 0));
			Van->SetActorLocation(Sky + FVector(-9000 + FMath::Min(T, 14.f) * 480, -500, 0));
		};
		At(0.5f, TEXT("three stars"), [=] { State->SetHeat(3); });
		At(12, TEXT("five stars"), [=] { State->SetHeat(5); });
		At(26, TEXT("searching"), [=] { State->SetSearching(true); });
		At(34, TEXT("escaped"), [=] { State->SetSearching(false); State->SetHeat(0); Cruiser->bSiren = Van->bSiren = false; });
		Length = 42;
	}
	else if (Take == TEXT("stairs"))
	{
		const TCHAR* Floors[] = { TEXT("1"), TEXT("2"), TEXT("3") };
		for (int32 F = 0; F < 3; F++)
		{
			const float T = 1 + F * 7;
			At(T, *FString::Printf(TEXT("floor %d"), F + 1), [=] { Send(TEXT("pipes.floor"), Floors[F], 1); });
			At(T + 1, TEXT("left"), [=] { Send(TEXT("pipes.tap"), TEXT("left"), F + 1, Sky + FVector(150, -120, 120)); });
			At(T + 2.5f, TEXT("right"), [=] { Send(TEXT("pipes.tap"), TEXT("right"), F + 1, Sky + FVector(150, 120, 120)); });
			At(T + 4, TEXT("reply"), [=] { Send(TEXT("pipes.tap"), TEXT("reply"), F + 1, Sky + FVector(150, 0, 400)); });
			At(T + 6.8f, TEXT("leaves the floor"), [=] { Send(TEXT("pipes.floor"), Floors[F], 0); });
		}
		At(23, TEXT("water"), [=] { Send(TEXT("acoustics"), TEXT("stairwell"), 1); Send(TEXT("water.rise"), TEXT(""), 9, Sky + FVector(200, 0, 0)); });
		Length = 46;
	}
	else if (Take == TEXT("payoff"))
	{
		// Parked outside after five stars. Metal ticks, then the building wakes up.
		AAusterityAudioProofCar* Seat = Board(0);
		Always = [=, T = 0.f](float Dt) mutable { if ((T += Dt) < 8) Seat->Go(80, 4500, 3, 1, 1); };
		At(0.1f, TEXT("radio off"), [=] { Turn(TEXT("off")); });
		At(8.1f, TEXT("engine off"), [=] { Seat->Go(0, 0, 0, 0, 0); Seat->Status.bEngineOn = false; Send(TEXT("vehicle.engine_off"), TEXT(""), 1, Seat->GetActorLocation(), Seat); });
		At(9, TEXT("cooling"), [=] { Send(TEXT("vehicle.cooling"), TEXT(""), 40, Seat->GetActorLocation(), Seat); });
		At(16, TEXT("water"), [=] { Send(TEXT("water.rise"), TEXT(""), 9, Sky + FVector(1800, 900, 0)); });
		AAusterityAudioProofCar* Third = Car(0, Sky + FVector(2600, 1100, 900));
		AAusterityAudioProofCar* First = Car(0, Sky + FVector(2600, 600, 350));
		auto Shout = [=, this](const TCHAR* Id, AActor* Window) {
			FAusterityLine Line;
			Line.CueId = Id;
			Line.Priority = 100;
			Line.SpeakerActor = Window;
			State->Say(Line);
		};
		At(28, TEXT("the third floor"), [=] { Shout(TEXT("codaWater"), Third); });
		At(33, TEXT("the first floor"), [=] { Shout(TEXT("codaShut"), First); });
		Length = 42;
	}
	else if (Take == TEXT("street"))
	{
		for (int32 I = 0; I < 40; I++)
		{
			AAusterityAudioProofCar* Other = Car((I * 7) % 31, Sky + FVector(-9000 + I * 460, I % 2 ? 420 : 860, 0), I % 2 ? 0 : 180);
			Other->Status.Driver = EAusterityDriver::Civilian;
			Other->Status.bEngineOn = true;
			Other->Go(38 + I % 5 * 5, 1900 + I % 7 * 180, 3, 0.3f, 0.35f);
		}
		Always = [=, this, T = 0.f](float Dt) mutable {
			T += Dt;
			for (AAusterityAudioProofCar* Each : Cars)
			{
				FVector Where = Each->GetActorLocation() + Each->GetVelocity() * Dt;
				if (Where.X - Sky.X > 9500) Where.X -= 19000;
				if (Where.X - Sky.X < -9500) Where.X += 19000;
				Each->SetActorLocation(Where);
			}
			UAusterityEvents::Send(this, TEXT("mover"), TEXT("tram"), 9, Sky + FVector(-7000 + 900 * T, 1500, 0), nullptr);
			// A bus pulls away from its stop.
			UAusterityEvents::Send(this, TEXT("mover"), TEXT("bus"), FMath::Clamp(T - 5, 0.f, 11.f), Sky + FVector(50 * FMath::Square(FMath::Max(0.f, T - 5)), -900, 0), nullptr);
		};
		At(4, TEXT("horn"), [=] { Send(TEXT("traffic"), TEXT("horn"), 0, Sky + FVector(900, 420, 0)); });
		At(7, TEXT("long horn"), [=] { Send(TEXT("traffic"), TEXT("long_horn"), 14, Sky + FVector(-1200, 860, 0)); });
		At(9, TEXT("tram bell"), [=] { Send(TEXT("traffic"), TEXT("tram_bell"), 0, Sky + FVector(1100, 1500, 0)); });
		At(11, TEXT("brakes"), [=] { Send(TEXT("traffic"), TEXT("brakes"), 0, Sky + FVector(600, 420, 0)); });
		Length = 16;
	}
	else if (Take == TEXT("weather"))
	{
		At(0.1f, TEXT("dry steps"), [=] { State->Rain = 0; });
		At(8, TEXT("rain"), [=] { State->Rain = 1; });
		At(16, TEXT("thunder"), [=] { Send(TEXT("thunder"), TEXT(""), 1, Sky + FVector(60000, 40000, 0)); });
		At(26, TEXT("rain on the roof"), [=] { AAusterityAudioProofCar* Seat = Board(0); Seat->Go(0, 820, 0, 0, 0.05f); });
		At(34, TEXT("dry"), [=] { State->Rain = 0; });
		Always = [=, T = 0.f](float Dt) mutable {
			const float Before = T;
			T += Dt;
			if (T < 26 && FMath::FloorToInt(T * 1.9f) != FMath::FloorToInt(Before * 1.9f)) Send(TEXT("foot.step"), T < 8 ? TEXT("paving") : TEXT("wet"), 1.5, Sky);
		};
		Length = 38;
	}
	else if (Take == TEXT("radio"))
	{
		AAusterityAudioProofCar* Seat = Board(0);
		Seat->Go(45, 2100, 4, 0.25f, 0.3f);
		At(14, TEXT("next 1"), [=] { Turn(TEXT("next")); });
		At(30, TEXT("next 2"), [=] { Turn(TEXT("next")); });
		At(52, TEXT("skip"), [=] { Turn(TEXT("skip")); });
		At(62, TEXT("next 3"), [=] { Turn(TEXT("next")); });
		At(66, TEXT("pirate"), [=] { Turn(TEXT("pirate")); });
		Length = 90;
	}
	else if (Take == TEXT("foley"))
	{
		// Every row of triggers.json once, so a missing recording cannot hide.
		float T = 0.4f;
		const FAusterityTriggers& Triggers = Audio()->Rig()->Triggers;
		for (const auto& Event : Triggers.Events)
			for (const auto& Row : Event.Value)
			{
				const FName Name = Event.Key, Id = Row.Key;
				At(T, *(Name.ToString() + TEXT("/") + Id.ToString()), [=, this] {
					Audio()->Rig()->Fire(Name, Id, 12, Sky + FVector(260, 90, 100), nullptr, true);
				});
				T += 0.55f;
			}
		Length = T + 2;
	}
	else UE_LOG(LogAusterity, Error, TEXT("[proof] no take called %s"), *Take);
}

void AAusterityAudioProof::Start()
{
	Take = Takes[0];
	Takes.RemoveAt(0);
	for (AAusterityAudioProofCar* Old : Cars) if (Old) Old->Destroy();
	Cars.Reset();
	Mine = nullptr;
	Steps.Reset();
	Marks.Reset();
	Next = 0;
	Clock = -1.5f;
	Length = 0;
	if (IsListening())
	{
		Clock = 0;
		Length = 60;
		FParse::Value(FCommandLine::Get(), TEXT("AudioSeconds="), Length);
		for (int32 T = 0; T < Length; T += 5) At(T, *FString::Printf(TEXT("second %d"), T), [] {});
		return;
	}
	if (UAusterityState* State = UAusterityState::Get(this))
	{
		State->Rain = 0;
		State->SetSearching(false);
		State->SetHeat(0);
	}
	if (Audio() && Audio()->Rig()) Write();
}

namespace
{
	const TPair<const TCHAR*, EAusterityBus> Desk[] = {
		{ TEXT("voices"), EAusterityBus::Voices }, { TEXT("music"), EAusterityBus::Music }, { TEXT("radio"), EAusterityBus::Radio },
		{ TEXT("effects"), EAusterityBus::Effects }, { TEXT("engines"), EAusterityBus::Engines }, { TEXT("ambience"), EAusterityBus::Ambience },
	};
}

void AAusterityAudioProof::Finish()
{
	const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Audio") / Take);
	FAudioDevice* Device = GetWorld()->GetAudioDeviceRaw();
	for (const TSharedPtr<FAusterityBusRecorder>& Each : Recorders)
	{
		if (Device && Each->Bus.IsValid()) Device->UnregisterSubmixBufferListener(Each.ToSharedRef(), *Each->Bus);
		Each->Save(Folder / Each->Name + TEXT(".wav"));
	}
	Recorders.Reset();
	FString Text;
	for (const auto& Mark : Marks) Text += FString::Printf(TEXT("%.3f\t%s\n"), Mark.Key, *Mark.Value);
	FFileHelper::SaveStringToFile(Text, *(Folder / TEXT("marks.tsv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	UE_LOG(LogAusterity, Display, TEXT("[proof] %s: %.1f s in Saved/Audio/%s"), *Take, Clock, *Take);
	bRecording = false;
	Take.Reset();
}

void AAusterityAudioProof::Tick(float Dt)
{
	Super::Tick(Dt);
	if (Take.IsEmpty())
	{
		// Leave two seconds between takes for the last file and the last echo.
		Clock += Dt;
		if (Clock < Length + 2) return;
		if (Takes.IsEmpty())
		{
			UE_LOG(LogAusterity, Display, TEXT("[proof] done"));
			FPlatformMisc::RequestExit(false);
			Length = 1e9f;
			return;
		}
		Start();
	}
	Clock += Dt;
	if (Clock < 0) return;
	if (!bRecording)
	{
		bRecording = true;
		UAusterityMix* Mix = UAusterityMix::Get(this);
		auto Listen = [this](const TCHAR* Name, USoundSubmix* Bus) {
			TSharedPtr<FAusterityBusRecorder> Made = MakeShared<FAusterityBusRecorder>(Name, Bus, Bus == UAusterityMix::Get(this)->Output() ? 1 : FMath::Pow(10.f, UAusterityMix::Get(this)->GainDb / 20));
			if (FAudioDevice* Device = GetWorld()->GetAudioDeviceRaw()) Device->RegisterSubmixBufferListener(Made.ToSharedRef(), *Bus);
			Recorders.Add(Made);
		};
		Listen(TEXT("output"), Mix->Output());
		Listen(TEXT("reverb"), Mix->Reverb());
		for (const auto& Row : Desk) Listen(Row.Key, Mix->Bus(Row.Value));
	}
	if (Always) Always(Dt);
	// The game may still be putting its own player down.
	if (UAusterityState* State = UAusterityState::Get(this); State && !IsListening()) State->PlayerVehicle = Mine.Get();
	while (Next < Steps.Num() && Clock >= Steps[Next].At)
	{
		FStep& Step = Steps[Next++];
		Marks.Add({ Clock, Step.Name });
		Step.Do();
	}
	// The viewport moves the listener as it draws, and nothing is drawn here.
	FVector Head, Ahead, Side;
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (FAudioDevice* Device = GetWorld()->GetAudioDeviceRaw(); Device && Player)
	{
		Player->GetAudioListenerPosition(Head, Ahead, Side);
		Device->SetListener(GetWorld(), 0, FTransform(FRotationMatrix::MakeFromXY(Ahead, Side).ToQuat(), Head), Dt);
	}
	Every -= Dt;
	if (Every <= 0)
	{
		Every = 1;
		if (const UAusterityAudio* Sound = Audio()) UE_LOG(LogAusterity, Display, TEXT("[proof] %s %5.1f %s"), *Take, Clock, *Sound->Describe());
	}
	if (Clock >= Length) Finish();
}
