#include "AusterityAudio.h"

#include "AudioDevice.h"
#include "AusterityAudioParts.h"
#include "AusterityAudioProof.h"
#include "AusterityAxes.h"
#include "AusterityControls.h"
#include "AusterityEvents.h"
#include "AusterityInterfaces.h"
#include "AusterityLog.h"
#include "AusteritySettings.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

UAusterityAudio* UAusterityAudio::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UAusterityAudio>() : nullptr;
}

bool UAusterityAudio::ShouldCreateSubsystem(UObject* Outer) const { return Super::ShouldCreateSubsystem(Outer) && !IsRunningDedicatedServer(); }
bool UAusterityAudio::DoesSupportWorldType(const EWorldType::Type Type) const { return Type == EWorldType::Game || Type == EWorldType::PIE; }
TStatId UAusterityAudio::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UAusterityAudio, STATGROUP_Tickables); }
FAusterityRig* UAusterityAudio::Rig() const { return Impl ? &Impl->Rig : nullptr; }

void UAusterityAudio::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	UAusterityMix* Mix = UAusterityMix::Get(&World);
	UAusteritySoundBook* Book = UAusteritySoundBook::Get(&World);
	if (!Mix || !Book) return;
	Impl = MakePimpl<FAusterityAudioParts>();
	FAusterityRig& Shared = Impl->Rig;
	Shared.World = &World;
	Shared.Mix = Mix;
	Shared.Book = Book;
	Shared.State = UAusterityState::Get(&World);
	if (!Shared.Triggers.Load())
	{
		Impl.Reset();
		return;
	}
	Mix->Open(World);
	Shared.Voices.Open(World, *Mix, *Book, Shared.Ears);
	Impl->Places.Load();
	Impl->Radio.Start();

	for (TActorIterator<AActor> It(&World); It; ++It) Watch(*It);
	Spawned = World.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateWeakLambda(this, [this](AActor* Actor) {
		// Its tags and its name may only be set after it is spawned.
		Late.Add(Actor);
	}));
	LevelAdded = FWorldDelegates::LevelAddedToWorld.AddWeakLambda(this, [this](ULevel* Level, UWorld* In) {
		if (Level && In == GetWorld())
			for (AActor* Actor : Level->Actors)
				if (Actor) Watch(Actor);
	});
	if (Shared.State)
	{
		Lines = Shared.State->OnLine.AddWeakLambda(this, [this](const FAusterityLine& Line) { if (Impl) Impl->Speech.Heard(Line); });
		Stars = Shared.State->OnStars.AddWeakLambda(this, [this, Last = 0](int32 Now, bool bSearching) mutable {
			if (!Impl) return;
			if (Now > 0 && Last == 0) Impl->Dispatch(TEXT("spotted"));
			else if (Now == 0 && Last > 0) Impl->Dispatch(TEXT("escaped"));
			Last = Now;
		});
	}
	if (UAusterityEvents* Bus = UAusterityEvents::Get(&World))
		Events = Bus->On(NAME_None).AddWeakLambda(this, [this](const FAusterityEvent& Event) { Heard(Event); });
	if (UAusteritySettings* Settings = UAusteritySettings::Get(&World))
		Sliders = Settings->OnChanged.AddWeakLambda(this, [this](const FAusterityPreferences&) { ReadSliders(); });
	ReadSliders();
	AAusterityAudioProof::Begin(World);
	UE_LOG(LogAusterity, Display, TEXT("Audio: %d places, %d songs, %s"), Impl->Places.Num(), Shared.Triggers.Songs.Num(), World.GetAudioDeviceRaw() ? TEXT("with a device") : TEXT("silent"));
}

void UAusterityAudio::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->RemoveOnActorSpawnedHandler(Spawned);
		FWorldDelegates::LevelAddedToWorld.Remove(LevelAdded);
		if (UAusterityState* State = UAusterityState::Get(World))
		{
			State->OnLine.Remove(Lines);
			State->OnStars.Remove(Stars);
		}
		if (UAusterityEvents* Bus = UAusterityEvents::Get(World)) Bus->On(NAME_None).Remove(Events);
		if (UAusteritySettings* Settings = UAusteritySettings::Get(World)) Settings->OnChanged.Remove(Sliders);
	}
	if (Impl)
	{
		Impl->Street.Close();
		Impl->Places.Close();
		Impl->Rig.Voices.Close();
		Impl.Reset();
	}
	Super::Deinitialize();
}

void UAusterityAudio::Watch(AActor* Actor)
{
	if (!Impl || !IsValid(Actor)) return;
	Impl->Street.Watch(Actor);
	if (Actor->Tags.Num()) Impl->Places.Watch(Actor);
}

void UAusterityAudio::ReadSliders()
{
	UAusterityMix* Mix = UAusterityMix::Get(this);
	if (!Mix) return;
	const FAusterityPreferences& P = UAusteritySettings::Read(this);
	Mix->SetSlider(TEXT("master"), P.Master);
	Mix->SetSlider(TEXT("voices"), P.Voices);
	Mix->SetSlider(TEXT("music"), P.Music);
	Mix->SetSlider(TEXT("radio"), P.Music);
	Mix->SetSlider(TEXT("effects"), P.Effects);
	Mix->SetSlider(TEXT("ambience"), P.Effects);
	Mix->SetSlider(TEXT("engines"), P.Engines);
}

void UAusterityAudio::BindKeys()
{
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	UEnhancedInputComponent* Input = Player ? Cast<UEnhancedInputComponent>(Player->InputComponent) : nullptr;
	if (!Input || Keys == Input) return;
	Keys = Input;
	UAusterityControls* Controls = UAusterityControls::Get(this);
	if (!Controls) return;
	Controls->Attach(Player);
	auto Bind = [&](FName Key, FName What, bool bInCar) {
		Input->BindActionValueLambda(Controls->Action(Key), ETriggerEvent::Started, [Weak = TWeakObjectPtr<UAusterityAudio>(this), What, bInCar](const FInputActionValue&) {
			UAusterityAudio* Self = Weak.Get();
			if (!Self || !Self->Impl || Self->GetWorld()->IsPaused()) return;
			const UAusterityState* State = Self->Impl->Rig.State;
			if (State && (State->bPlayerLocked || State->HasPanel())) return;
			// R recharges a weapon on foot, and the pocket set can only change its song.
			if (bInCar != Self->Impl->Rig.Ears.bDriving && !(What == TEXT("skip") && Self->Impl->Radio.Portable())) return;
			Self->Impl->Radio.Turn(What);
		});
	};
	Bind(TEXT("radio"), TEXT("next"), true);
	Bind(TEXT("radio_next"), TEXT("skip"), true);
	Bind(TEXT("portable_radio"), TEXT("tuner"), false);
}

void UAusterityAudio::See(float Dt)
{
	FAusterityRig& Shared = Impl->Rig;
	FAusterityRadio::FScene& Scene = Impl->Radio.Scene;
	const FAusterityEars& Ears = Shared.Ears;
	Scene.bDriving = Ears.bDriving;
	Scene.bIndoors = Ears.bIndoors;
	Scene.Style = -1;
	Scene.Condition = 100;
	if (const IAusterityVehicle* Vehicle = Cast<IAusterityVehicle>(Ears.Car.Get()))
	{
		const FAusterityVehicleStatus Status = Vehicle->VehicleStatus();
		Scene.Style = Status.Style;
		Scene.Condition = Status.Condition;
		Scene.Speed = Status.SpeedKmh / 3.6f;
	}
	else Scene.Speed = Ears.Body.IsValid() ? Ears.Body->GetVelocity().Size2D() / 100 : 0;
	const FVector Ref = AusterityAxes::ToRef(Ears.At);
	Scene.bSea = Ref.X > 520 && Ref.Z > 520 && Ref.X + Ref.Z > 1338;
	Scene.bMountain = Ref.X < -480 && Ref.Z < -480 && (Ref.X < -785 || Ref.Z < -785 || (Ref.X < -607 && Ref.Z < -607 && Ref.X + Ref.Z < -1368));
	Scene.District = FAusterityPlaces::District(Ears.At);
	Impl->Radio.Neighbour = Impl->Places.Music;
	Impl->Radio.bPrivate = Shared.Now() < Impl->PartyUntil;
	Impl->Radio.bPanel = Shared.State && Shared.State->HasPanel();
}

void UAusterityAudio::Tick(float Dt)
{
	Super::Tick(Dt);
	if (!Impl) return;
	UWorld& World = *GetWorld();
	FAusterityRig& Shared = Impl->Rig;
	const bool bPaused = World.IsPaused();
	Shared.Mix->Open(World);
	if (bPaused)
	{
		Shared.Voices.Tick(Dt, true);
		Shared.Mix->Tick(World, Dt);
		return;
	}
	ScanAt -= Dt;
	if (ScanAt <= 0)
	{
		ScanAt = 0.5;
		TArray<TWeakObjectPtr<AActor>> Now;
		Swap(Now, Late);
		for (const TWeakObjectPtr<AActor>& Actor : Now) Watch(Actor.Get());
		BindKeys();
	}
	Shared.Ears.Tick(World, Dt);
	Shared.Mix->SetRoom(Shared.Ears.Room);
	See(Dt);
	for (int32 I = Impl->LongHorns.Num() - 1; I >= 0; I--)
	{
		const FAusterityAudioParts::FHorn Horn = Impl->LongHorns[I];
		if (Shared.Now() < Horn.When) continue;
		Impl->LongHorns.RemoveAtSwap(I);
		Impl->Street.Horn(Horn.Car.Get(), Horn.Style, Horn.At, 0);
	}
	Impl->Speech.Tick(Dt);
	Impl->Radio.Tick(Dt);
	Impl->Places.Tick(Dt);
	Impl->Street.Tick(Dt);
	Shared.Voices.Tick(Dt);
	Shared.Mix->Tick(World, Dt);
}

void FAusterityAudioParts::Dispatch(FName What)
{
	// The story, the streets and the stars may all report the same moment.
	if (Rig.Now() - LastDispatch < 1.5) return;
	LastDispatch = Rig.Now();
	Rig.Fire(TEXT("cue"), What, 1, FVector::ZeroVector, nullptr, false);
	Radio.React(What);
}

void FAusterityAudioParts::Impact(FName Event, FName Id, double Speed, const FVector& At, AActor* With)
{
	if (Speed < 0.7 || Rig.Ears.Metres(At) > 140) return;
	const bool bWater = Id == TEXT("water");
	const double Now = Rig.Now();
	const float Force = (0.11f + 0.66f * FMath::Sqrt(FMath::Min(1.0, Speed / 20))) * FAusterityVoices::Gain(EAusterityFall::Foley, 140, Rig.Ears.Metres(At));
	if (bWater)
	{
		if (Now - LastSplash < 0.26) return;
		LastSplash = Now;
	}
	else
	{
		// A chain of contacts is one crash, unless the next is clearly worse.
		if (Now - LastHit < 0.14 && Force < LastForce * 1.36f) return;
		LastHit = Now;
		LastForce = Force;
	}
	// Our own bodywork is all around us.
	Rig.Fire(Event, Id, Speed, At, With, true, false, With && With == Rig.Ears.Car ? 1.9f : 1.2f);
	if (With) Street.Tell(With, VehicleSynth::Event::Bump, FMath::Min(1.f, float(Speed) / 9));
}

void UAusterityAudio::Heard(const FAusterityEvent& Event)
{
	if (!Impl) return;
	FAusterityAudioParts& P = *Impl;
	FAusterityRig& Shared = P.Rig;
	const FName Name = Event.Name, Id = Event.Id;
	AActor* const Source = Event.Source.Get();
	const bool bPlaced = !Event.Location.IsZero() || Source;
	const FVector At = !Event.Location.IsZero() ? Event.Location : Source ? Source->GetActorLocation() : Shared.Ears.At;
	const double Value = Event.Value;
	const FString Kind = Name.ToString();

	if (Name == TEXT("foot.step"))
	{
		if (Source && Source == Shared.Ears.Body) P.Street.StepHeard = Shared.Now();
		P.Street.Step(Id, At, Value, Source);
	}
	else if (Name == TEXT("ui.sound")) Shared.Fire(Name, Id, 1, At, nullptr, false, true);
	else if (Name == TEXT("action"))
	{
		const int32 Voice = Shared.Fire(Name, Id, Value, At, Source, bPlaced);
		if (Voice && Value > 0 && Value < 1) Shared.Voices.Scale(Voice, Value);
		if (Id == TEXT("bell")) P.Places.Applause(true);
	}
	else if (Name == TEXT("cue"))
	{
		if (Id == TEXT("spotted") || Id == TEXT("escaped"))
		{
			P.Dispatch(Id);
			return;
		}
		// Taps on the riser carry through the wall, so they have a place. Paper and stings do not need one.
		// Pages send these too, with the game paused and a volume in Value.
		Shared.Fire(Name, Id, 1, At, Source, bPlaced, GetWorld()->IsPaused(), Value > 0 && Value < 1 ? Value : 1);
		P.Radio.React(Id);
		if (Id == TEXT("ignat")) P.PartyUntil = Shared.Now() + 5.2;
		if (Id == TEXT("start")) P.Speech.Silence();
	}
	else if (Name == TEXT("job"))
	{
		Shared.Fire(Name, Id, 1, At, Source, false);
		P.Radio.Job(Id);
	}
	else if (Name == TEXT("tape"))
	{
		if (Value <= 0)
		{
			if (P.Speech.Kind() == EAusterityVoice::Tape && P.Speech.Playing()) P.Speech.Silence();
			return;
		}
		Shared.Fire(TEXT("cue"), TEXT("cassette"), 1, At, nullptr, false);
		if (Id == TEXT("hit")) return; // a bump only rattles the cassette
		Shared.Say(Id, nullptr, 95);
		if (Id == TEXT("vhs9")) Shared.Fire(TEXT("cue"), TEXT("claps"), 1, At, nullptr, false);
	}
	else if (Name == TEXT("story.stage"))
	{
		if (Shared.Stage == Id) return;
		Shared.Stage = Id;
		P.Radio.StageChanged(Id);
	}
	else if (Name == TEXT("roadblock")) P.Radio.Roadblock(Id);
	else if (Name == TEXT("pipes.floor")) Shared.Ears.Force(FName(TEXT("floor") + Id.ToString()), Value > 0);
	else if (Name == TEXT("pipes.tap")) Shared.Fire(Name, FName(Id.ToString() + FString::FromInt(FMath::Clamp(FMath::RoundToInt(Value), 1, 3))), 1, At, nullptr, bPlaced);
	else if (Name == TEXT("water.rise")) P.Places.Climb(Event.Location, Value);
	else if (Name == TEXT("radio")) P.Radio.Turn(Id == TEXT("portable") && Value <= 0 ? FName(TEXT("pocket")) : Id);
	else if (Name == TEXT("acoustics"))
	{
		Shared.Ears.Force(Id, Value > 0);
		if (Id == TEXT("metro")) P.Places.Metro(Value > 0);
	}
	else if (Name == TEXT("life.television")) P.Places.Television(Value > 0);
	else if (Name == TEXT("life.radio")) P.Places.Wireless(Id);
	else if (Name == TEXT("life.blackout")) P.Places.Blackout(Value > 0);
	else if (Name == TEXT("life.circus")) P.Places.Circus(Value > 0);
	else if (Name == TEXT("life.dance")) P.Places.Dance(Value > 0);
	else if (Name == TEXT("thunder") || Name == TEXT("weather.lightning")) P.Street.Thunder(Event.Location);
	else if (Name == TEXT("mix")) Shared.Mix->SetSlider(Id, Value);
	else if (Name == TEXT("mover")) P.Street.Move(Id, Event.Text.IsEmpty() ? Id : FName(Event.Text), At, Value, Source);
	else if (Name == TEXT("traffic"))
	{
		if (Id == TEXT("horn")) P.Street.Horn(Source, FMath::RoundToInt(Value), At, 0);
		else if (Id == TEXT("long_horn"))
		{
			P.Street.Horn(Source, FMath::RoundToInt(Value), At, 0);
			P.LongHorns.Add({ Source, FMath::RoundToInt(Value), At, Shared.Now() + 0.42 });
		}
		else Shared.Fire(Name, Id, Value, At, Source, true);
	}
	else if (Name == TEXT("impact")) P.Impact(Name, Id, Value, At, Source);
	else if (Name == TEXT("break")) P.Impact(Name, Id, Value, At, nullptr);
	else if (Kind.StartsWith(TEXT("vehicle.")))
	{
		const FString What = Kind.RightChop(8);
		if (What == TEXT("impact"))
		{
			const AActor* Other = Event.Target;
			const FName Against = !Other ? FName(TEXT("wall")) : Other->Implements<UAusterityPerson>() ? FName(TEXT("person")) : Other->Implements<UAusterityVehicle>() ? FName(TEXT("car")) : FName(TEXT("wall"));
			P.Impact(TEXT("impact"), Against, Value, At, Source);
		}
		else if (What == TEXT("door") || What == TEXT("door_open") || What == TEXT("door_shut"))
		{
			const bool bOpen = What == TEXT("door_open") || (What == TEXT("door") && Value > 0);
			Shared.Fire(TEXT("vehicle.door"), bOpen ? TEXT("open") : TEXT("shut"), 1, At, Source, true);
			P.DoorAt = Shared.Now();
			P.Street.Tell(Source, VehicleSynth::Event::Door);
		}
		else if (What == TEXT("enter") || What == TEXT("exit") || What == TEXT("leave"))
		{
			// Only if nobody has already opened and shut the door for it.
			if (Shared.Now() - P.DoorAt > 1.5) Shared.Fire(What == TEXT("enter") ? TEXT("vehicle.enter") : TEXT("vehicle.exit"), NAME_None, 1, At, Source, true);
			if (What == TEXT("enter")) P.Radio.React(TEXT("enter"));
		}
		else if (What == TEXT("horn"))
		{
			if (Value <= 0) return;
			int32 Style = 0;
			if (const IAusterityVehicle* Vehicle = Cast<IAusterityVehicle>(Source)) Style = Vehicle->VehicleStatus().Style;
			P.Street.Horn(Source, Style, At, 0);
			if (Source == Shared.Ears.Car) P.Radio.Horn();
		}
		else if (What == TEXT("cooling"))
		{
			P.Street.Cool(Source, Value);
			Shared.HushUntil = Shared.Now() + Value;
		}
		else if (What == TEXT("siren")) P.Street.Siren(Source, Value > 0);
		else if (What == TEXT("relay")) P.Street.Tell(Source, VehicleSynth::Event::Relay, Value);
		else if (What == TEXT("joint"))
		{
			const bool bKerb = Id == TEXT("kerb") || Id == TEXT("pothole");
			P.Street.Tell(Source, bKerb ? VehicleSynth::Event::Kerb : VehicleSynth::Event::Joint, bKerb ? FMath::Clamp(float(Value) / 14, 0.15f, 1.f) : FMath::FRandRange(-0.6f, 0.6f));
		}
		else Shared.Fire(Name, Id, Value, At, Source, bPlaced);
	}
	else if (Name == TEXT("session.start"))
	{
		Shared.Stage = NAME_None;
		P.Radio.Start();
	}
	// Anything else with a row in triggers.json.
	else if (Shared.Triggers.Events.Contains(Name)) Shared.Fire(Name, Id, Value, At, Source, bPlaced);
}

FString UAusterityAudio::Describe() const
{
	if (!Impl) return TEXT("Audio: off");
	const FAusterityRig& Shared = Impl->Rig;
	FString Out = FString::Printf(TEXT("Audio: %d voices, %d engines, %d sirens, %d of %d places, room %s, filter %.0f Hz, station %s, score %s, speech %s\n"),
		Shared.Voices.Num(), Impl->Street.Engines(), Impl->Street.Sirens(), Impl->Places.Humming(), Impl->Places.Num(), *Shared.Ears.Room.Kind.ToString(),
		Shared.Ears.Outside, *Impl->Radio.Label(), *Impl->Radio.Score().ToString(), *Impl->Speech.Cue().ToString());
	for (FName Cue : Shared.Voices.Playing()) Out += Cue.ToString() + TEXT(" ");
	return Out;
}

static FAutoConsoleCommandWithWorld DescribeCommand(TEXT("Austerity.Audio"), TEXT("What is playing now."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World) {
		if (const UAusterityAudio* Audio = UAusterityAudio::Get(World)) UE_LOG(LogAusterity, Display, TEXT("%s"), *Audio->Describe());
	}));
