#include "AusterityStreet.h"

#include "AusterityEngineVoice.h"
#include "AusterityInterfaces.h"
#include "AusterityRig.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Sound/SoundSubmix.h"

using VehicleSynth::Ground;

namespace
{
	/** The vehicle module is not a dependency. Lamps, horn and siren are read by property name, as the street rules do. */
	bool Flag(const AActor* Actor, FName Name)
	{
		static TMap<TPair<const UClass*, FName>, const FBoolProperty*> Known;
		const FBoolProperty*& Property = Known.FindOrAdd({ Actor->GetClass(), Name });
		if (!Property) Property = FindFProperty<FBoolProperty>(Actor->GetClass(), Name);
		return Property && Property->GetPropertyValue_InContainer(Actor);
	}

	FName Material(UWorld& World, const FVector& At, const AActor* Ignore)
	{
		FCollisionQueryParams Query(SCENE_QUERY_STAT(AusterityGround), false, Ignore);
		Query.bReturnPhysicalMaterial = true;
		FHitResult Hit;
		if (!World.LineTraceSingleByChannel(Hit, At + FVector(0, 0, 60), At - FVector(0, 0, 220), ECC_Visibility, Query)) return NAME_None;
		const UPhysicalMaterial* Surface = Hit.PhysMaterial.Get();
		return Surface ? Surface->GetFName() : NAME_None;
	}
}

Ground FAusterityStreet::Surface(const AActor* Vehicle, const FVector& At) const
{
	const FString Name = Material(*Rig.World, At, Vehicle).ToString();
	if (Name.Contains(TEXT("cobble")) || Name.Contains(TEXT("sett"))) return Ground::Cobbles;
	if (Name.Contains(TEXT("gravel")) || Name.Contains(TEXT("dirt"))) return Ground::Gravel;
	if (Name.Contains(TEXT("grass")) || Name.Contains(TEXT("mud"))) return Ground::Grass;
	if (Name.Contains(TEXT("snow")) || Name.Contains(TEXT("ice"))) return Ground::Snow;
	if (Name.Contains(TEXT("sand"))) return Ground::Sand;
	if (Name.Contains(TEXT("rail"))) return Ground::Rail;
	return Ground::Asphalt;
}

FName FAusterityStreet::Floor(const FVector& At, const AActor* Ignore) const
{
	const FString Name = Material(*Rig.World, At, Ignore).ToString();
	static const TCHAR* Same[] = { TEXT("gravel"), TEXT("grass"), TEXT("mud"), TEXT("sand"), TEXT("snow"), TEXT("wood"), TEXT("metal"), TEXT("carpet"), TEXT("water"), TEXT("terrazzo") };
	for (const TCHAR* Each : Same)
		if (Name.Contains(Each)) return Each;
	if (Name.Contains(TEXT("dirt"))) return TEXT("gravel");
	if (Name.Contains(TEXT("tile"))) return TEXT("terrazzo");
	if (Rig.Ears.bRoof) return Rig.Ears.bIndoors ? TEXT("terrazzo") : TEXT("paving");
	return Wetness > 0.35f ? TEXT("wet") : TEXT("paving");
}

void FAusterityStreet::Watch(AActor* Actor)
{
	if (!Actor || Actor->HasAnyFlags(RF_ClassDefaultObject)) return;
	if (Actor->Implements<UAusterityVehicle>())
	{
		if (Cars.ContainsByPredicate([Actor](const FCar& C) { return C.Actor == Actor; })) return;
		FCar Car;
		Car.Actor = Actor;
		Car.TraceAt = FMath::FRand() * 0.2f;
		Cars.Add(Car);
	}
	for (FName Kind : { FName(TEXT("tram")), FName(TEXT("bus")), FName(TEXT("metro")), FName(TEXT("helicopter")), FName(TEXT("cablecar")) })
		if (Actor->ActorHasTag(FName(TEXT("Audio:") + Kind.ToString()))) Move(Actor->GetFName(), Kind, Actor->GetActorLocation(), 0, Actor);
}

void FAusterityStreet::Close()
{
	for (FCar& Car : Cars)
	{
		Drop(Car.Mine);
		Drop(Car.Theirs);
	}
	Cars.Reset();
	Movers.Reset();
}

void FAusterityStreet::Drop(TWeakObjectPtr<UAusterityEngineVoice>& Voice)
{
	if (UAusterityEngineVoice* Old = Voice.Get())
	{
		Old->Stop();
		Old->DestroyComponent();
	}
	Voice.Reset();
}

int32 FAusterityStreet::Engines() const
{
	int32 Count = 0;
	for (const FCar& Car : Cars) Count += Car.Mine.IsValid() + Car.Theirs.IsValid();
	return Count;
}

int32 FAusterityStreet::Rolling() const
{
	int32 Count = 0;
	for (const auto& [Key, M] : Movers) Count += M.Voice != 0;
	return Count;
}

UAusterityEngineVoice* FAusterityStreet::Make(FCar& Car, bool bStereo)
{
	AActor* Actor = Car.Actor.Get();
	if (!Actor || !Actor->GetRootComponent() || !UAusterityEngineVoice::Bank()) return nullptr;
	UAusterityEngineVoice* Voice = NewObject<UAusterityEngineVoice>(Actor, NAME_None, RF_Transient);
	Voice->Prepare(bStereo, GetTypeHash(Actor->GetFName()));
	Voice->SetupAttachment(Actor->GetRootComponent());
	Voice->bAllowSpatialization = !bStereo;
	if (!bStereo) Voice->AttenuationSettings = Rig.Voices.Attenuation(EAusterityFall::Engine, EngineRange);
	Voice->SoundSubmix = Rig.Mix->Bus(EAusterityBus::Engines);
	Voice->RegisterComponent();
	return Voice;
}

void FAusterityStreet::Drive(FCar& Car, float Dt, bool bPlayer)
{
	AActor* Actor = Car.Actor.Get();
	const IAusterityVehicle* Vehicle = Cast<IAusterityVehicle>(Actor);
	const FAusterityVehicleStatus Status = Vehicle->VehicleStatus();
	const FTransform& Pose = Actor->GetActorTransform();
	const FVector At = Pose.GetLocation();

	const FVector Velocity = Actor->GetVelocity();
	if (Dt > 0)
	{
		const FVector Push = (Velocity - Car.LastVelocity) / Dt / 100;
		const float K = 1 - FMath::Exp(-Dt / 0.06f);
		Car.Side += (FMath::Clamp(float(Push | Pose.GetUnitAxis(EAxis::Y)), -14.f, 14.f) - Car.Side) * K;
		Car.Push += (FMath::Clamp(float(Push | Pose.GetUnitAxis(EAxis::X)), -14.f, 14.f) - Car.Push) * K;
	}
	Car.LastVelocity = Velocity;
	Car.TraceAt -= Dt;
	if (Car.TraceAt <= 0)
	{
		Car.TraceAt = 0.2f;
		Car.Ground = Surface(Actor, At);
	}
	const FVector Way = (At - Rig.Ears.At).GetSafeNormal();
	const double Leaving = FMath::Clamp(((Velocity - Rig.Ears.Velocity) | Way) / 100, -60.0, 60.0);
	Car.Doppler += (float(343 / (343 + Leaving)) - Car.Doppler) * (1 - FMath::Exp(-Dt / 0.08f));

	VehicleSynth::Controls C;
	C.Style = Status.Style;
	C.bRunning = Status.bEngineOn;
	C.Rpm = Status.Rpm;
	C.Throttle = Status.Throttle;
	C.Load = FMath::Clamp(Status.EngineLoad, 0.f, 1.f);
	C.Speed = Status.SpeedKmh / 3.6f;
	C.Gear = Status.Gear;
	// The rules report how much of the grip is used: 1 is the limit and more is sliding.
	C.Slip = FMath::Clamp((Status.Slip - 0.55f) / 1.65f, 0.f, 1.f);
	C.Condition = Status.Condition;
	C.Fuel = Status.Fuel;
	C.Wet = Wetness;
	C.Rain = Rig.State && !(bPlayer && Rig.Ears.bRoof) ? Rig.State->Rain : 0;
	C.Surface = Car.Ground;
	C.Lateral = Car.Side;
	C.Longitudinal = Car.Push;
	C.Grade = Pose.GetUnitAxis(EAxis::X).Z;
	C.bInside = bPlayer && Rig.Ears.bCockpit;
	C.bPlayer = bPlayer;
	C.Doppler = bPlayer ? 1 : Car.Doppler;
	if (bPlayer)
	{
		Speed = C.Speed;
		Under = Car.Ground;
	}

	TWeakObjectPtr<UAusterityEngineVoice>& Now = bPlayer ? Car.Mine : Car.Theirs;
	TWeakObjectPtr<UAusterityEngineVoice>& Old = bPlayer ? Car.Theirs : Car.Mine;
	if (!Now.IsValid())
	{
		if (UAusterityEngineVoice* Voice = Make(Car, bPlayer))
		{
			// Stepping out of a car changes where it is heard from, not what it is doing.
			if (Old.IsValid()) Voice->Join(C.bRunning, Old->Heat());
			else if (Rig.Now() < Car.HotUntil) Voice->Join(C.bRunning, 1);
			Voice->Drive(C);
			Voice->Start();
			Now = Voice;
			Car.Fade = Old.IsValid() ? 0 : 1;
		}
	}
	if (Old.IsValid())
	{
		Car.Fade = FMath::Min(1.f, Car.Fade + Dt / 0.18f);
		Old->SetVolumeMultiplier(1 - Car.Fade);
		if (Car.Fade >= 1) Drop(Old);
	}
	UAusterityEngineVoice* Voice = Now.Get();
	if (!Voice) return;
	Voice->Drive(C);

	float Level = Car.Fade, Hz = 20000;
	if (!bPlayer)
	{
		if (Rig.Now() > Car.OccludeAt)
		{
			Car.OccludeAt = Rig.Now() + 0.15;
			Car.Wall += (Rig.Ears.Blocked(*Rig.World, At + FVector(0, 0, 70), Actor) - Car.Wall) * 0.6f;
		}
		Hz = FMath::Min(Rig.Ears.Outside, 20000 * FMath::Pow(0.05f, Car.Wall));
		Level *= 0.85f * (1 - 0.45f * Car.Wall);
	}
	Voice->SetVolumeMultiplier(Level);
	if (FMath::Abs(Hz / Car.Muffle - 1) > 0.03f)
	{
		Car.Muffle = Hz;
		Voice->SetLowPassFilterEnabled(Hz < 19000);
		Voice->SetLowPassFilterFrequency(Hz);
	}
	Voice->SetSubmixSend(Rig.Mix->Reverb(), Rig.Ears.Room.Send * (bPlayer ? 0.7f : 1.f) * Rig.Mix->Through(EAusterityBus::Engines));

	const bool bHorn = Flag(Actor, TEXT("bHorn"));
	if (bHorn && Rig.Now() >= Car.HornUntil)
	{
		Voice->Trigger(VehicleSynth::Event::Horn);
		Car.HornUntil = Rig.Now() + 0.55;
	}
	if (!bHorn && Car.bHorn) Car.HornUntil = 0;
	Car.bHorn = bHorn;
}

bool FAusterityStreet::Tell(AActor* Vehicle, VehicleSynth::Event Kind, float Value)
{
	for (FCar& Car : Cars)
	{
		if (Car.Actor != Vehicle || !Vehicle) continue;
		UAusterityEngineVoice* Voice = Car.Mine.IsValid() ? Car.Mine.Get() : Car.Theirs.Get();
		if (!Voice) return false;
		Voice->Trigger(Kind, Value);
		return true;
	}
	return false;
}

void FAusterityStreet::Horn(AActor* Vehicle, int32 Style, const FVector& At, float Seconds)
{
	if (Tell(Vehicle, VehicleSynth::Event::Horn)) return;
	// Too far for an engine of its own, but a horn carries.
	const VehicleSynth::Profile& P = VehicleSynth::ProfileFor(Style);
	FAusterityPlay Play;
	Play.Cue = P.bTruck ? TEXT("airHorn") : TEXT("horn");
	Play.Level = 0.6f;
	Play.Pitch = P.Horn;
	Play.Range = 170;
	Play.At = At;
	Play.With = Vehicle;
	Play.For = Seconds;
	Rig.Voices.Play(Play);
}

void FAusterityStreet::Cool(AActor* Vehicle, float Seconds)
{
	for (FCar& Car : Cars)
		if (Car.Actor == Vehicle)
		{
			Car.HotUntil = Rig.Now() + FMath::Max(5.f, Seconds);
			for (UAusterityEngineVoice* Voice : { Car.Mine.Get(), Car.Theirs.Get() })
				if (Voice) Voice->Trigger(VehicleSynth::Event::Hot);
		}
}

void FAusterityStreet::Siren(AActor* Vehicle, bool bOn)
{
	for (FCar& Car : Cars)
		if (Car.Actor == Vehicle)
		{
			Car.bCustomSiren = true;
			Car.bSiren = bOn;
		}
}

void FAusterityStreet::Siren(FSiren& Channel, AActor* Unit, bool bVan, float Level, float Dt)
{
	if (!Unit)
	{
		if (Channel.Voice) Rig.Voices.Stop(Channel.Voice, 0.2f);
		Channel = FSiren();
		return;
	}
	const FVector At = Unit->GetActorLocation() + FVector(0, 0, bVan ? 230 : 150);
	const double Metres = Rig.Ears.Metres(At);
	const double Radial = Channel.On == Unit && Dt > 0 ? (Metres - Channel.Last) / Dt : 0;
	const float Pitch = FMath::Clamp(343 / (343 + FMath::Max(-55.0, Radial)), 0.885, 1.13);
	if (!Rig.Voices.IsPlaying(Channel.Voice))
	{
		FAusterityPlay Play;
		Play.Cue = bVan ? TEXT("sirenVan") : TEXT("sirenCar");
		Play.Level = Level;
		Play.FadeIn = 0.25f;
		Play.Fall = EAusterityFall::Siren;
		Play.Range = SirenRange;
		Play.At = At;
		Play.Priority = 85;
		Play.Send = 1.3f;
		// A siren is built to get into cars.
		Play.Clear = 2600;
		Channel.Voice = Rig.Voices.Play(Play);
	}
	Rig.Voices.Move(Channel.Voice, At);
	Rig.Voices.Set(Channel.Voice, Level, Pitch, 0.085f);
	Channel.On = Unit;
	Channel.Last = Metres;
}

void FAusterityStreet::Pursuit(float Dt)
{
	AActor* Car = nullptr;
	AActor* Lorry = nullptr;
	double Near = SirenRange, NearVan = SirenRange;
	bool bOwn = false;
	int32 OwnStyle = 0;
	for (const FCar& Each : Cars)
	{
		AActor* Actor = Each.Actor.Get();
		const IAusterityVehicle* Vehicle = Cast<IAusterityVehicle>(Actor);
		if (!Vehicle) continue;
		const FAusterityVehicleStatus Status = Vehicle->VehicleStatus();
		const bool bLit = Each.bCustomSiren ? Each.bSiren : Flag(Actor, TEXT("bSiren"));
		if (Actor == Rig.Ears.Car)
		{
			bOwn = bLit;
			OwnStyle = Status.Style;
			continue;
		}
		if (Status.Condition <= 0 || !(bLit || (Status.Driver == EAusterityDriver::Militia && Rig.Stars() > 0))) continue;
		const double Metres = Rig.Ears.Metres(Actor->GetActorLocation());
		if (Status.Style == VehicleSynth::MinistryVan) { if (Metres < NearVan) { Lorry = Actor; NearVan = Metres; } }
		else if (Metres < Near) { Car = Actor; Near = Metres; }
	}
	const float Damp = Rig.Ears.bIndoors ? 0.4f : Rig.Ears.bDriving ? 0.8f : 1;
	const float Level = Damp * (Rig.Searching() ? 0.28f : 1) * (Car && Lorry ? 0.81f : 1) * (bOwn ? 0.7f : 1) * 1.6f;
	Siren(Cruiser, Car, false, 0.197f * Level, Dt);
	Siren(Van, Lorry, true, 0.216f * Level, Dt);
	// The speaker on our own roof stays centred, whoever is behind.
	if (bOwn && !Rig.Voices.IsPlaying(Own))
	{
		FAusterityPlay Play;
		Play.Cue = OwnStyle == VehicleSynth::MinistryVan ? TEXT("sirenVan") : TEXT("sirenCar");
		Play.Level = OwnStyle == VehicleSynth::MinistryVan ? 0.23f : 0.195f;
		Play.Pitch = 0.96f;
		Play.FadeIn = 0.1f;
		Play.Fall = EAusterityFall::None;
		Play.Priority = 85;
		Play.Send = 0.6f;
		Own = Rig.Voices.Play(Play);
	}
	else if (!bOwn && Own)
	{
		Rig.Voices.Stop(Own, 0.15f);
		Own = 0;
	}
	if (Own) Rig.Voices.Cone(Own, FMath::Max(2400.f, Rig.Ears.Outside));
}

void FAusterityStreet::Move(FName Key, FName Kind, const FVector& At, float MetresPerSecond, AActor* Actor)
{
	FMover& M = Movers.FindOrAdd(Key);
	if (M.Kind.IsNone()) M.Before = At;
	M.Kind = Kind;
	M.Actor = Actor;
	M.At = At;
	M.Speed = MetresPerSecond;
	M.Seen = Rig.Now();
}

void FAusterityStreet::Rails(float Dt)
{
	for (auto It = Movers.CreateIterator(); It; ++It)
	{
		FMover& M = It.Value();
		if (AActor* Actor = M.Actor.Get())
		{
			M.At = Actor->GetActorLocation();
			if (Dt > 0) M.Speed += (float(FMath::Min(60.0, FVector::Dist(M.At, M.Before) / 100 / Dt)) - M.Speed) * FMath::Min(1.f, Dt * 8);
			M.Seen = Rig.Now();
		}
		else if (Rig.Now() - M.Seen > 1.5)
		{
			if (M.Voice) Rig.Voices.Stop(M.Voice, 0.4f);
			It.RemoveCurrent();
			continue;
		}
		M.Before = M.At;
		if (M.Kind == TEXT("helicopter")) continue;
		const bool bMetro = M.Kind == TEXT("metro"), bCable = M.Kind == TEXT("cablecar"), bBus = M.Kind == TEXT("bus");
		const float Range = bMetro ? 80 : 55;
		const double Metres = Rig.Ears.Metres(M.At);
		if (Metres > Range || (M.Speed < 0.3f && !bBus))
		{
			if (M.Voice) Rig.Voices.Stop(M.Voice, 0.5f);
			M.Voice = 0;
			continue;
		}
		if (!Rig.Voices.IsPlaying(M.Voice))
		{
			FAusterityPlay Play;
			Play.Cue = bBus ? TEXT("dieselIdle") : bCable ? TEXT("passCable") : bMetro ? TEXT("m2Drive") : TEXT("rail");
			Play.FadeIn = 0.4f;
			Play.Fall = EAusterityFall::Siren;
			Play.Range = Range;
			Play.At = M.At;
			Play.Priority = 70;
			M.Voice = Rig.Voices.Play(Play);
		}
		Rig.Voices.Move(M.Voice, M.At);
		if (bBus)
		{
			// Four gears: the note climbs in each and falls back at the change.
			const float Gear = M.Speed / 4.2f, Climb = Gear < 4 ? FMath::Frac(Gear) : 0.6f;
			Rig.Voices.Set(M.Voice, 0.2f + 0.16f * FMath::Min(1.f, M.Speed / 6), 0.82f + (Gear < 1 ? 0.6f * Climb : 0.24f + 0.36f * Climb), 0.25f);
			continue;
		}
		Rig.Voices.Set(M.Voice, bCable ? 0.26f : bMetro ? 0.4f : 0.16f, bCable ? 1 : bMetro ? 0.7f + M.Speed * 0.022f : 0.31f + M.Speed * 0.03f, 0.15f);
		if (bCable) continue;
		// Welds every 7.5 m on the street, every 12.5 m underground.
		M.Rolled += M.Speed * Dt;
		if (M.Rolled >= (bMetro ? 12.5 : 7.5))
		{
			M.Rolled = 0;
			FAusterityPlay Joint;
			Joint.Cue = bMetro ? TEXT("m2Joint") : TEXT("clang");
			Joint.Level = bMetro ? 0.4f : 0.34f;
			Joint.Pitch = bMetro ? 1 : 0.55f;
			Joint.Fall = EAusterityFall::Siren;
			Joint.Range = Range;
			Joint.At = M.At;
			Rig.Voices.Play(Joint);
			if (!bMetro)
			{
				Joint.Cue = TEXT("bump");
				Joint.Level = 0.22f;
				Joint.Pitch = 0.68f;
				Joint.Delay = 0.13f;
				Rig.Voices.Play(Joint);
			}
		}
		if (!bMetro && Metres < 26 && Rig.Now() > M.Bell)
		{
			M.Bell = Rig.Now() + 13;
			FAusterityPlay Bell;
			Bell.Cue = TEXT("bell");
			Bell.Level = 0.24f;
			Bell.Pitch = 0.87f;
			Bell.At = M.At;
			Rig.Voices.Play(Bell);
		}
	}
}

void FAusterityStreet::Blades(float Dt)
{
	const FMover* Aircraft = nullptr;
	for (const auto& [Key, M] : Movers)
		if (M.Kind == TEXT("helicopter")) Aircraft = &M;
	const bool bWanted = Rig.Stars() >= 4;
	if (!Aircraft && !bWanted) RotorSince = Rig.Now();
	// Four stars always bring it, even if nobody has drawn it: it circles over the player.
	const bool bPhantom = !Aircraft && bWanted && Rig.Now() - RotorSince > 2.5;
	if (!Aircraft && !bPhantom)
	{
		if (Rotor) Rig.Voices.Stop(Rotor, 0.9f);
		Rotor = 0;
		RotorLast = 0;
		return;
	}
	const FVector At = Aircraft ? Aircraft->At : Rig.Ears.At + FVector(FMath::Cos(Rig.Now() * 0.31) * 6200, FMath::Sin(Rig.Now() * 0.31) * 6200, 5200);
	const double Metres = Rig.Ears.Metres(At);
	const double Radial = RotorLast > 0 && Dt > 0 ? (Metres - RotorLast) / Dt : 0;
	RotorLast = Metres;
	if (!Rig.Voices.IsPlaying(Rotor))
	{
		FAusterityPlay Play;
		Play.Cue = TEXT("rotor");
		Play.FadeIn = 0.8f;
		Play.Fall = EAusterityFall::Rotor;
		Play.Range = 420;
		Play.At = At;
		Play.Priority = 90;
		Rotor = Rig.Voices.Play(Play);
	}
	Rig.Voices.Move(Rotor, At);
	Rig.Voices.Set(Rotor, 0.45f * (Rig.Ears.bIndoors ? 0.55f : 1), 343 / (343 + FMath::Clamp(Radial, -48.0, 48.0)), 0.19f);
	Rig.Voices.Cone(Rotor, 4000 / (1 + Metres / 57) + 700);
}

void FAusterityStreet::Thunder(const FVector& At)
{
	if (Rig.Now() - LastThunder < 3.2) return;
	LastThunder = Storm = Rig.Now();
	const double Metres = At.IsZero() ? 450 : Rig.Ears.Metres(At);
	const float Side = At.IsZero() ? FMath::FRandRange(-0.6f, 0.6f) : float((At - Rig.Ears.At).GetSafeNormal() | Rig.Ears.Right);
	FAusterityPlay Play;
	Play.Cue = TEXT("thunder");
	Play.Level = 0.87f / (1 + Metres / 860) * (Rig.Ears.bIndoors ? 0.5f : 1);
	Play.Pitch = FMath::FRandRange(0.93f, 1.07f);
	// Light is at once. Sound takes three seconds a kilometre.
	Play.Delay = Metres / 343;
	Play.Fall = EAusterityFall::None;
	Play.Pan = Side;
	Play.Cone = FMath::Max(700.f, FMath::Min(Rig.Ears.Outside, 9000.f));
	Play.Priority = 80;
	Rig.Voices.Play(Play);
	Play.Delay += 0.44f;
	Play.Level *= 0.39f;
	Play.Pitch *= 0.72f;
	Play.Pan = -Side;
	Rig.Voices.Play(Play);
}

void FAusterityStreet::Weather(float Dt)
{
	Time += Dt;
	const float Pour = Rig.State ? FMath::Clamp(Rig.State->Rain, 0.f, 1.f) : 0;
	// Streets take a minute to get wet and longer to dry.
	Wetness += (FMath::Clamp(Pour * 1.6f, 0.f, 1.f) - Wetness) * (1 - FMath::Exp(-Dt / (Pour > Wetness ? 25.f : 90.f)));
	auto Loop = [this](int32& Id, FName Cue, float Pan) {
		if (Rig.Voices.IsPlaying(Id)) return;
		FAusterityPlay Play;
		Play.Cue = Cue;
		Play.Level = 0;
		Play.From = FMath::FRand() * 4;
		Play.Fall = EAusterityFall::None;
		Play.Pan = Pan;
		Play.Send = 0;
		Play.Priority = 95;
		Id = Rig.Voices.Play(Play);
	};
	Loop(Wind, TEXT("wind"), -0.4f);
	Loop(Gust, TEXT("wind"), 0.6f);
	Loop(Rain, TEXT("rain"), 0);
	const float Damp = Rig.Ears.bIndoors ? 0.24f : Rig.Ears.bCockpit ? 0.3f : Rig.Ears.bDriving ? 0.72f : Rig.Ears.bRoof ? 0.7f : 1;
	const double Since = Rig.Now() - Storm;
	const float Squall = FMath::Clamp(Since / 1.25, 0.0, 1.0) * FMath::Exp(-Since / 5);
	const float Blow = 0.5f + 0.27f * FMath::Sin(Time * 0.31) + 0.23f * FMath::Cos(Time * 0.095);
	const float High = FMath::Clamp(Rig.Ears.At.Z / 100 / 60, 0.0, 1.0);
	Rig.Voices.Set(Wind, (0.032f + 0.039f * Blow + 0.068f * Squall + 0.05f * High) * Damp, 0.76f + 0.08f * Blow, 0.45f);
	Rig.Voices.Set(Gust, (0.016f + 0.025f * Blow + 0.09f * Squall + 0.04f * High) * Damp, 1.04f + 0.13f * Squall, 0.3f);
	Rig.Voices.Set(Rain, (0.1f + 0.066f * Blow + 0.102f * Squall) * Pour * Damp * 1.5f, 0.94f + 0.1f * Squall, 0.45f);
	for (int32 Id : { Wind, Gust, Rain }) Rig.Voices.Cone(Id, Rig.Ears.Outside);
	// Gutters and awnings around anyone on foot.
	if (!Rig.Ears.bDriving && !Rig.Ears.bIndoors && Wetness > 0.2f && Rig.Now() > DripAt)
	{
		DripAt = Rig.Now() + (0.25 + 0.6 * FMath::FRand()) / Wetness;
		FAusterityPlay Drip;
		Drip.Cue = TEXT("drip");
		Drip.Level = 0.35f * Wetness;
		Drip.Pitch = FMath::FRandRange(0.9f, 1.7f);
		Drip.At = Rig.Ears.At + FVector(FMath::FRandRange(-600.f, 600.f), FMath::FRandRange(-600.f, 600.f), 60);
		Drip.Range = 14;
		Drip.Priority = 10;
		Rig.Voices.Play(Drip);
	}
}

void FAusterityStreet::Step(FName Surface, const FVector& At, float MetresPerSecond, AActor* Who)
{
	const bool bMine = Who && Who == Rig.Ears.Body;
	if (!bMine && Rig.Ears.Metres(At) > 14) return;
	if (Surface.IsNone()) Surface = Floor(At, Who);
	const TArray<FAusterityLayer>* Layers = Rig.Triggers.Find(TEXT("foot.step"), Surface);
	if (!Layers) return;
	for (const FAusterityLayer& Layer : *Layers)
	{
		FAusterityPlay Play;
		Play.Cue = Layer.Pick();
		Play.Level = Layer.Level * (0.8f + 0.47f * FMath::Clamp(MetresPerSecond / 5, 0.f, 1.f)) * (bMine ? 1 : 0.7f);
		Play.Pitch = Layer.Vary() * (MetresPerSecond > 2.4f ? 1.13f : 1);
		Play.Delay = Layer.Delay;
		Play.For = Layer.Duration;
		Play.At = At;
		Play.Range = bMine ? 30 : 16;
		Play.Priority = bMine ? 45 : 15;
		Rig.Voices.Play(Play);
	}
}

void FAusterityStreet::Feet(float Dt)
{
	const APawn* Body = Cast<APawn>(Rig.Ears.Body.Get());
	if (!Body || Rig.Ears.bDriving || Rig.Now() - StepHeard < 2) return;
	const FVector At = Body->GetActorLocation();
	const double Flat = FVector::Dist2D(At, LastFoot) / 100;
	LastFoot = At;
	const double Pace = Dt > 0 ? Flat / Dt : 0;
	if (Pace < 0.4 || Pace > 14 || FMath::Abs(Body->GetVelocity().Z) > 220) return;
	Stride += Flat;
	if (Stride < (Pace > 2.4 ? 1.12 : 0.74)) return;
	Stride = 0;
	FVector Middle, Extent;
	Body->GetActorBounds(true, Middle, Extent);
	Step(NAME_None, Middle - FVector(0, 0, Extent.Z), Pace, Rig.Ears.Body.Get());
}

void FAusterityStreet::Tick(float Dt)
{
	Cars.RemoveAll([this](FCar& Car) {
		if (Car.Actor.IsValid()) return false;
		Drop(Car.Mine);
		Drop(Car.Theirs);
		return true;
	});
	const AActor* Mine = Rig.Ears.Car.Get();
	if (Rig.Now() > SortAt)
	{
		SortAt = Rig.Now() + 0.2;
		for (FCar& Car : Cars) Car.Metres = Car.Actor == Mine ? 0 : Rig.Ears.Metres(Car.Actor->GetActorLocation());
		Cars.Sort([](const FCar& A, const FCar& B) { return A.Metres < B.Metres; });
	}
	int32 Others = 0;
	for (FCar& Car : Cars)
	{
		const bool bPlayer = Car.Actor == Mine;
		// A parked car with a cold engine makes no sound worth a voice.
		bool bAlive = bPlayer;
		if (!bPlayer && Car.Metres < EngineRange && Others < MostEngines)
		{
			const FAusterityVehicleStatus Status = Cast<IAusterityVehicle>(Car.Actor.Get())->VehicleStatus();
			const bool bWarm = Rig.Now() < Car.HotUntil || (Car.Theirs.IsValid() && Car.Theirs->Heat() > 0.03f) || Car.Mine.IsValid();
			bAlive = Status.bEngineOn || FMath::Abs(Status.SpeedKmh) > 2 || (bWarm && Car.Metres < 30);
		}
		if (!bAlive)
		{
			Drop(Car.Theirs);
			if (Car.Mine.IsValid()) Drop(Car.Mine);
			continue;
		}
		Others += !bPlayer;
		Drive(Car, Dt, bPlayer);
	}
	if (!Mine) Speed = 0;
	Pursuit(Dt);
	Rails(Dt);
	Blades(Dt);
	Weather(Dt);
	Feet(Dt);
}
