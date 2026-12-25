#if WITH_DEV_AUTOMATION_TESTS

#include "AusterityAudio.h"
#include "AusterityAudioParts.h"
#include "AusterityAudioProof.h"
#include "AusterityEngineVoice.h"
#include "AusterityEvents.h"
#include "AusterityState.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"

namespace
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	/** An empty world. Voices keep time without a device, so everything above them can be checked in silence. */
	struct FQuietTown
	{
		UGameInstance* Instance = nullptr;
		UWorld* World = nullptr;

		FQuietTown()
		{
			Instance = NewObject<UGameInstance>(GEngine);
			Instance->AddToRoot();
			Instance->InitializeStandalone(TEXT("AudioTestWorld"));
			World = Instance->GetWorld();
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			World->GetWorldSettings()->NotifyBeginPlay();
		}
		~FQuietTown()
		{
			World->EndPlay(EEndPlayReason::Quit);
			Instance->Shutdown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
			Instance->RemoveFromRoot();
		}
		UAusterityAudio* Audio() const { return UAusterityAudio::Get(World); }
		UAusterityState* State() const { return UAusterityState::Get(World); }
		FAusterityRig& Rig() const { return *Audio()->Rig(); }
		FAusterityAudioParts& Parts() const { return *Audio()->Parts(); }
		void Send(const TCHAR* Name, const TCHAR* Id = TEXT(""), double Value = 1, const FVector& At = FVector::ZeroVector, AActor* From = nullptr) const
		{
			UAusterityEvents::Send(World, Name, Id, Value, At, From);
		}
		void Run(float Seconds) const
		{
			for (float T = 0; T < Seconds; T += 1.f / 60) Audio()->Tick(1.f / 60);
		}
		void Say(const TCHAR* Cue, int32 Priority) const { Rig().Say(Cue, nullptr, Priority); }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAusterityAudioData, "Austerity.Audio.Data", Flags)
bool FAusterityAudioData::RunTest(const FString&)
{
	FQuietTown Town;
	if (!TestNotNull(TEXT("The director is there"), Town.Audio()) || !TestNotNull(TEXT("It has read its data"), Town.Audio()->Rig())) return false;
	const FAusterityRig& Rig = Town.Rig();
	int32 Rows = 0;
	for (const auto& [Event, Ids] : Rig.Triggers.Events)
		for (const auto& [Id, Layers] : Ids)
			for (const FAusterityLayer& Layer : Layers)
			{
				Rows++;
				for (FName Cue : Layer.Cues) TestTrue(FString::Printf(TEXT("%s/%s plays %s, which exists"), *Event.ToString(), *Id.ToString(), *Cue.ToString()), Rig.Book->Has(Cue));
			}
	TestTrue(TEXT("There are rows"), Rows > 200);
	for (const auto& [Name, Bed] : Rig.Triggers.Beds)
	{
		if (!Bed.Cue.IsNone()) TestTrue(FString::Printf(TEXT("Bed %s"), *Name.ToString()), Rig.Book->Has(Bed.Cue));
		for (const FAusterityShot& Shot : Bed.Shots)
			for (FName Cue : Shot.Sound.Cues) TestTrue(FString::Printf(TEXT("Bed %s plays %s"), *Name.ToString(), *Cue.ToString()), Rig.Book->Has(Cue));
	}
	TestTrue(TEXT("The places are on the map"), Town.Parts().Places.Num() > 100);
	const FAusterityBed& Disco = Rig.Triggers.Beds.FindChecked(TEXT("disco"));
	TestTrue(TEXT("Ring dances at two and at eight"), Disco.IsOpen(14) && Disco.IsOpen(20));
	TestFalse(TEXT("Ring is shut at half past five"), Disco.IsOpen(17.5f));
	TestTrue(TEXT("The sea has no hours"), Rig.Triggers.Beds.FindChecked(TEXT("sea")).IsOpen(4));
	Town.Run(0.1f);
	const float Before = Town.Parts().Places.Music;
	Town.Send(TEXT("life.dance"), TEXT("ring"), 1);
	Town.Run(0.1f);
	TestEqual(TEXT("The radio gives way to the dance"), Town.Parts().Places.Music, 1.f);
	Town.Send(TEXT("life.dance"), TEXT("ring"), 0);
	Town.Run(0.1f);
	TestEqual(TEXT("And comes back after it"), Town.Parts().Places.Music, Before);
	TestTrue(TEXT("Engine clips are there"), UAusterityEngineVoice::Bank() != nullptr);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAusterityAudioSpeech, "Austerity.Audio.Speech", Flags)
bool FAusterityAudioSpeech::RunTest(const FString&)
{
	FQuietTown Town;
	const FAusteritySpeech& Speech = Town.Parts().Speech;
	Town.Run(0.1f);
	Town.Say(TEXT("storyBrief"), 100);
	Town.Run(0.5f);
	TestEqual(TEXT("The story speaks"), Speech.Cue(), FName(TEXT("storyBrief")));
	const float Quiet = Town.Rig().Mix->Through(EAusterityBus::Engines);
	Town.Say(TEXT("coffee"), 15);
	Town.Run(0.2f);
	TestEqual(TEXT("A passer-by does not talk over it"), Speech.Cue(), FName(TEXT("storyBrief")));
	Town.Say(TEXT("storyRetry"), 100);
	Town.Run(0.2f);
	TestEqual(TEXT("A line as important interrupts"), Speech.Cue(), FName(TEXT("storyRetry")));
	Town.Run(12);
	TestFalse(TEXT("Everybody has finished"), Speech.Playing() && Speech.Cue() == TEXT("storyRetry"));
	TestTrue(TEXT("Engines were lowered under speech"), Quiet < 0.6f * Town.Rig().Mix->Through(EAusterityBus::Engines) || Speech.Busy());
	Town.Say(TEXT("chase"), 60);
	Town.Run(0.3f);
	TestTrue(TEXT("The Miliția open the channel with a squelch"), Town.Rig().Voices.Started(TEXT("militiaOpen")) > 0);
	Town.Run(8);
	TestTrue(TEXT("and close it"), Town.Rig().Voices.Started(TEXT("militiaClose")) > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAusterityAudioRadio, "Austerity.Audio.Radio", Flags)
bool FAusterityAudioRadio::RunTest(const FString&)
{
	FQuietTown Town;
	AAusterityAudioProofCar* Car = Town.World->SpawnActor<AAusterityAudioProofCar>();
	Car->Status.bEngineOn = true;
	Car->Status.Driver = EAusterityDriver::Player;
	Car->Go(40, 2000, 3, 0.3f, 0.3f);
	Town.State()->PlayerVehicle = Car;
	Town.Send(TEXT("vehicle.enter"), TEXT(""), 1, FVector::ZeroVector, Car);
	Town.Run(1.5f);
	const FAusterityRadio& Radio = Town.Parts().Radio;
	TestTrue(TEXT("Getting in, the state programme is on"), Radio.Station() == EAusterityStation::Plan && Radio.Tuned());
	const EAusterityStation Order[] = { EAusterityStation::Recorder, EAusterityStation::Nocturna, EAusterityStation::Off, EAusterityStation::Plan };
	for (EAusterityStation Next : Order)
	{
		Town.Send(TEXT("radio"), TEXT("next"));
		Town.Run(0.5f);
		TestTrue(FString::Printf(TEXT("Station %d"), int32(Next)), Radio.Station() == Next);
		TestEqual(TEXT("Songs only on Radio Plan"), Radio.Tuned(), Next == EAusterityStation::Plan);
	}
	Town.Send(TEXT("radio"), TEXT("pirate"));
	Town.Run(14);
	TestTrue(TEXT("The last tape opens 89,9"), Radio.Station() == EAusterityStation::Pirate);
	TestTrue(TEXT("and somebody is on the air"), Town.Rig().Voices.Started(TEXT("pirateOpen")) > 0);
	Town.State()->PlayerVehicle = nullptr;
	Town.Run(1);
	TestFalse(TEXT("The dashboard stays in the car"), Radio.Tuned());
	Town.Send(TEXT("radio"), TEXT("tuner"));
	Town.Send(TEXT("radio"), TEXT("portable"), 1);
	Town.Run(0.5f);
	TestTrue(TEXT("The pocket set plays the state programme"), Radio.Tuned());
	Town.Send(TEXT("radio"), TEXT("portable"), 0);
	Town.Run(0.5f);
	TestFalse(TEXT("until it is switched off"), Radio.Tuned());
	Town.Send(TEXT("radio"), TEXT("tuner"));
	TestTrue(TEXT("89,9 can be found on foot"), Radio.Station() == EAusterityStation::Pirate);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAusterityAudioWater, "Austerity.Audio.Water", Flags)
bool FAusterityAudioWater::RunTest(const FString&)
{
	FQuietTown Town;
	TArray<TPair<FName, double>> Floors;
	const FDelegateHandle Handle = UAusterityEvents::Get(Town.World)->On(TEXT("water.floor")).AddLambda([&](const FAusterityEvent& Event) { Floors.Add({ Event.Id, Event.Location.Z }); });
	Town.Run(0.1f);
	Town.Send(TEXT("water.rise"), TEXT(""), 9, FVector(300, 0, 0));
	Town.Run(11);
	UAusterityEvents::Get(Town.World)->On(TEXT("water.floor")).Remove(Handle);
	TestEqual(TEXT("Five landings answer"), Floors.Num(), 5);
	for (int32 I = 0; I < Floors.Num(); I++)
	{
		TestEqual(TEXT("from the bottom up"), Floors[I].Key, FName(*FString::FromInt(I)));
		if (I) TestTrue(TEXT("each a storey higher"), Floors[I].Value > Floors[I - 1].Value + 200);
		TestEqual(FString::Printf(TEXT("Landing %d has its own knock"), I), Town.Rig().Voices.Started(FName(*FString::Printf(TEXT("rise%d"), I))), 1);
	}
	// The same knock on three floors is three different sounds.
	for (int32 Floor = 1; Floor <= 3; Floor++)
	{
		const FString Name = FString::FromInt(Floor);
		Town.Send(TEXT("pipes.floor"), *Name, 1);
		Town.Run(1);
		TestEqual(TEXT("The landing has its own room"), Town.Rig().Ears.Room.Kind, FName(*(TEXT("floor") + Name)));
		Town.Send(TEXT("pipes.floor"), *Name, 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAusterityAudioTraffic, "Austerity.Audio.Traffic", Flags)
bool FAusterityAudioTraffic::RunTest(const FString&)
{
	FQuietTown Town;
	for (int32 I = 0; I < 60; I++)
	{
		AAusterityAudioProofCar* Car = Town.World->SpawnActor<AAusterityAudioProofCar>(FVector(I * 220, 400, 0), FRotator::ZeroRotator);
		Car->Status.Style = I % 32;
		Car->Status.bEngineOn = true;
		Car->Status.Driver = EAusterityDriver::Civilian;
		Car->Go(40, 2000, 3, 0.3f, 0.3f);
	}
	Town.Run(2);
	TestTrue(TEXT("Only the nearest cars have an engine of their own"), Town.Parts().Street.Engines() <= FAusterityStreet::MostEngines);
	TestTrue(TEXT("but they do have one"), Town.Parts().Street.Engines() > 0);
	for (const auto& [Key, Kind] : { MakeTuple(TEXT("line1"), TEXT("tram")), MakeTuple(TEXT("line2"), TEXT("tram")), MakeTuple(TEXT("line3"), TEXT("bus")) })
	{
		FAusterityEvent Event;
		Event.Name = TEXT("mover");
		Event.Id = Key;
		Event.Text = Kind;
		Event.Value = 8;
		Event.Location = FVector(900, 900, 0);
		UAusterityEvents::Send(Town.World, Event);
	}
	Town.Run(0.5f);
	TestEqual(TEXT("Two trams and a bus have three voices"), Town.Parts().Street.Rolling(), 3);
	Town.Run(3);
	TestEqual(TEXT("and fall silent when nobody moves them"), Town.Parts().Street.Rolling(), 0);
	for (int32 I = 0; I < 400; I++) Town.Send(TEXT("impact"), TEXT("metal"), 3 + I * 0.1, FVector(100, 0, 0));
	Town.Run(0.02f);
	for (int32 I = 0; I < 400; I++) Town.Send(TEXT("action"), TEXT("punch"), 1, FVector(100, 0, 0));
	TestTrue(TEXT("A riot cannot take every voice"), Town.Rig().Voices.Num() <= FAusterityVoices::Most + 12);
	return true;
}

#endif
