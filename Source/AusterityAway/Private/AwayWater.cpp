// Swimming out from the sand, rowing on the sea and the lake, and the three courses round the buoys.
#include "AusterityAxes.h"
#include "AwayBoard.h"
#include "AwayCoast.h"
#include "AwayKit.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"

namespace
{
	/** Where the lines of buoys hang, reference metres. */
	bool AtSea(const FVector& Ref) { return Ref.X > 1045 && Ref.X < 1270 && Ref.Z >= 662 && Ref.Z <= 1124; }
	bool OnLake(const FVector& Ref) { return Ref.X > 849 && Ref.X < 957 && Ref.Z > 861 && Ref.Z < 955; }
	const TCHAR* const Names[] = { TEXT(""), TEXT("Școala de înot"), TEXT("Slalom pe lac"), TEXT("Regata Costinești") };
	const TCHAR* const Medals[] = { TEXT(""), TEXT("swimTime"), TEXT("lakeTime"), TEXT("seaTime") };
	const uint32 Marks[] = { 0, 6, 12, 14 };
	const double Gold[] = { 0, 35, 48, 104 }, Gate[] = { 0, 3.85, 4.83, 7.45 };
	double Ease(double T)
	{
		T = FMath::Clamp(T, 0.0, 1.0);
		return T * T * (3 - 2 * T);
	}
}

double AAusterityCoast::Sound(double X, double Y, int32 What) const
{
	if (Water.At.IsEmpty()) return 0;
	// Simulation metres to the grid's own: x is towards the sea, z along the beach.
	const double U = FMath::Clamp((Y - Water.X) / Water.Step, 0.0, Water.W - 1.001), V = FMath::Clamp((-X - Water.Z) / Water.Step, 0.0, Water.D - 1.001);
	const int32 I = int32(U), J = int32(V);
	const auto At = [&](int32 A, int32 B) { return Water.At[(B * Water.W + A) * 4 + What] / 100.0; };
	return FMath::BiLerp(At(I, J), At(I + 1, J), At(I, J + 1), At(I + 1, J + 1), U - I, V - J);
}

double AAusterityCoast::Room(double X, double Y, bool bBoat) const
{
	double Margin = bSea ? FMath::Min3(1273 - Y, -X - 636, 1145 + X) : 1e6;
	if (bBoat) Margin = FMath::Min(Margin, Sound(X, Y, bSea ? 0 : 1) - 2.27);
	return FMath::Min(Margin, Sound(X, Y, bSea ? 2 : 3) - (bBoat ? 2.45 : 0.61));
}

/** Out of his depth he swims, without a desk or a key. */
void AAusterityCoast::Wade()
{
	ACharacter* Body = AwayKit::Walker(this);
	const UAusterityState* State = UAusterityState::Get(this);
	const IAusterityPerson* Person = Cast<IAusterityPerson>(Body);
	if (!Body || !State || State->HasPanel() || State->bPlayerLocked || (Person && Person->IsDown()) || Body->GetAttachParentActor() || Body->GetCharacterMovement()->IsFalling()) return;
	const FVector At = Body->GetActorLocation(), Ref = AusterityAxes::ToRef(At);
	if (!AtSea(Ref) && !OnLake(Ref)) return;
	const double Deep = Sound(At.X / 100, At.Y / 100, AtSea(Ref) ? 0 : 1);
	// The original counts depth in metres out from the edge of the water. A pier or a rock is above it.
	if (Deep < AUS_SWIM_DEPTH || AwayKit::Feet(*Body).Z > 60) return;
	bSea = AtSea(Ref);
	Swim.Emplace(AUS_SWIM_FREE, false, Body->GetVelocity().Size2D() / 100);
	// He comes back out where he went in.
	Shore = At - Body->GetVelocity().GetSafeNormal2D() * 350;
	ShoreYaw = Body->GetActorRotation().Yaw + 180;
	bGuided = false;
	bAsked = false;
	Lend(*Body, TEXT("swim"));
	if (const USkeletalMeshComponent* Look = AwayKit::Seen(*Body)) Figure = Look->GetRelativeTransform();
	AwayKit::Action(this, TEXT("buoy"), 0.6f, At);
	AwayKit::Toast(this, TEXT("WASD   /   Swim   ·   Shift   /   Crawl   ·   X   /   Shore"), 3.2f);
}

void AAusterityCoast::Launch(uint32 Trial, bool bBoat, bool bInSea)
{
	ACharacter* Body = AwayKit::Walker(this);
	const UAusterityState* State = UAusterityState::Get(this);
	if (!Body || !State) return;
	if (State->Stars() > 0) return Desk->Reply(TEXT("Not while the Miliția is looking for you."));
	const bool bAgain = Swim.IsSet();
	Desk->Close();
	if (!bAgain)
	{
		Shore = AwayKit::Feet(*Body);
		ShoreYaw = Body->GetActorRotation().Yaw;
		if (const USkeletalMeshComponent* Look = AwayKit::Seen(*Body)) Figure = Look->GetRelativeTransform();
		Lend(*Body, bBoat ? TEXT("oars") : TEXT("swim"));
	}
	bSea = bInSea;
	bGuided = false;
	Swim.Emplace(Trial, bBoat, 0);
	// Free rowing starts from the same jetty as the course there.
	const uint32 From = Trial == AUS_SWIM_FREE ? bInSea ? AUS_SWIM_REGATTA : AUS_SWIM_LAGOON : Trial;
	const FTransform Start = FAusteritySimSwim::Buoy(From, Marks[From]);
	const float Yaw = Start.Rotator().Yaw;
	Body->SetActorLocationAndRotation(FVector(Start.GetLocation().X, Start.GetLocation().Y, 60), FRotator(0, Yaw, 0), false, nullptr, ETeleportType::TeleportPhysics);
	Swim->State.yaw = FMath::DegreesToRadians(double(Yaw));
	if (APlayerController* Player = GetWorld()->GetFirstPlayerController()) Player->SetControlRotation(FRotator(-10, Yaw, 0));
	AwayKit::Fade(this, 1, 0, 0.5f);
	AwayKit::Action(this, bBoat ? TEXT("pushboat") : TEXT("buoy"), 1, Body->GetActorLocation());
	Beat.Reset();
	SetBuoys();
	if (IAusterityPerson* Person = Cast<IAusterityPerson>(Body); Person && bBoat) Person->PlayGesture(TEXT("drive"), 3600);
	if (Trial != AUS_SWIM_FREE) AwayKit::Toast(this, TEXT("Follow the buoys   /   E for steering help"), 2.4f);
}

/** The next gate and, smaller, the one after it. */
void AAusterityCoast::SetBuoys()
{
	const uint32 Trial = Swim ? Swim->State.trial : AUS_SWIM_FREE;
	const bool bCourse = Trial != AUS_SWIM_FREE;
	Lamp->SetVisibility(bCourse);
	for (int32 Pair = 0; Pair < 2; Pair++)
	{
		const uint32 At = bCourse ? Swim->State.index + Pair : 0;
		const bool bSeen = bCourse && At < Marks[Trial];
		for (int32 S = 0; S < 2; S++) Buoys[Pair * 2 + S]->SetVisibility(bSeen);
		if (!bSeen) continue;
		const FVector Here = FAusteritySimSwim::Buoy(Trial, At).GetLocation(), Last = FAusteritySimSwim::Buoy(Trial, At ? At - 1 : Marks[Trial]).GetLocation();
		const FVector Way = (Here - Last).GetSafeNormal2D(), Right(-Way.Y, Way.X, 0);
		for (int32 S = 0; S < 2; S++)
		{
			UStaticMeshComponent* Float = Buoys[Pair * 2 + S];
			Float->SetWorldLocationAndRotation(Here + Right * ((S ? 1 : -1) * Gate[Trial] * 87), Way.Rotation());
			Float->SetWorldScale3D(FVector((Pair ? 0.82 : 1) * (Swim->State.boat ? 1.49 : 0.89)));
		}
		if (!Pair) Lamp->SetWorldLocation(FVector(Here.X, Here.Y, 252));
	}
}

void AAusterityCoast::Row(float Dt)
{
	ACharacter* Body = AwayKit::Walker(this);
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	const UAusterityState* State = UAusterityState::Get(this);
	const IAusterityPerson* Person = Cast<IAusterityPerson>(Body);
	if (!Body || !Player || !State || (Person && Person->IsDown())) return Ashore();
	const bool bBoat = Swim->State.boat != 0;
	FVector At = Body->GetActorLocation();
	const double X = At.X / 100, Y = At.Y / 100;
	AusSwimInput In;
	aus_swim_input_init(&In);
	const bool bPanel = State->HasPanel() || State->bPlayerLocked;
	In.right = bPanel ? 0 : Stick.X;
	In.forward = bPanel ? 0 : Stick.Y;
	In.fast = bFast;
	In.brake = bHold;
	In.guided = bGuided;
	In.view_yaw = FMath::DegreesToRadians(Player->GetControlRotation().Yaw);
	In.yaw = Swim->State.started || Swim->State.yaw != 0 ? Swim->State.yaw : FMath::DegreesToRadians(double(Body->GetActorRotation().Yaw));
	In.speed = FMath::Sqrt(FMath::Square(Swim->State.velocity_x) + FMath::Square(Swim->State.velocity_y));
	In.depth = Sound(X, Y, bSea ? 0 : 1);
	In.room = Room(X, Y, bBoat);
	// The way from the edge is where there is more room.
	const FVector2D Away = FVector2D(Room(X + 0.6, Y, bBoat) - Room(X - 0.6, Y, bBoat), Room(X, Y + 0.6, bBoat) - Room(X, Y - 0.6, bBoat)).GetSafeNormal();
	In.away_x = Away.X;
	In.away_y = Away.Y;
	In.x = X;
	In.y = Y;
	const FAusteritySimEvents Out = Swim->Step(In, Dt);
	bool bShore = false;
	double Finished = -1;
	for (const AusEvent& Event : Out)
	{
		if (Event.kind != AUS_EV_SWIM) continue;
		if (uint32(Event.a) == AUS_SWIM_MARK)
		{
			AwayKit::Action(this, TEXT("buoy"), 1, At);
			SetBuoys();
		}
		else if (uint32(Event.a) == AUS_SWIM_FINISH) Finished = Event.value;
		else if (uint32(Event.a) == AUS_SWIM_SHORE) bShore = true;
		else if (uint32(Event.a) == AUS_SWIM_EDGE)
		{
			const FVector Ref = AusterityAxes::ToRef(At);
			const bool bLine = bSea && (Ref.X > 1266 || Ref.Z < 643 || Ref.Z > 1138);
			AwayKit::Action(this, bLine ? TEXT("lifeguard") : TEXT("buoy"), 1, At);
			if (bLine) AwayKit::Toast(this, TEXT("Salvamar   /   Turn back at the red floats"), 2.45f);
		}
	}
	if (Finished >= 0) return Finish(Finished);
	if (bShore)
	{
		// His feet find the sand: he walks on from here.
		const float Yaw = Body->GetActorRotation().Yaw, View = Player->GetControlRotation().Yaw;
		if (USkeletalMeshComponent* Look = AwayKit::Seen(*Body)) Look->SetRelativeTransform(Figure);
		Swim.Reset();
		AwayBoard::Hide(this);
		GiveBack(*Body, FVector(At.X, At.Y, -20), Yaw);
		Player->SetControlRotation(FRotator(-8, View, 0));
		return;
	}
	const AusSwimState& Now = Swim->State;
	At.X += Now.velocity_x * Dt * 100;
	At.Y += Now.velocity_y * Dt * 100;
	const double Time = GetWorld()->GetTimeSeconds(), Deep = Sound(At.X / 100, At.Y / 100, bSea ? 0 : 1);
	const auto Level = [&](double Ahead, double Side) {
		const FVector Off = FRotator(0, FMath::RadiansToDegrees(Now.yaw), 0).RotateVector(FVector(Ahead, Side, 0));
		return bSea ? aus_sea_swell(At.X / 100 + Off.X, At.Y / 100 + Off.Y, Deep, Time) * 100 : 0.6;
	};
	const double Heading = FMath::RadiansToDegrees(Now.yaw), Wave = Level(0, 0);
	const double Pulse = FMath::Sin(Now.phase * 2 * PI) * Now.effort;
	// The camera looks from his middle, so that stays a little over the water.
	At.Z = FMath::FInterpTo(At.Z, Wave + 62, double(Dt), 7.0);
	Body->SetActorLocationAndRotation(At, FRotator(0, bBoat ? Heading + 180 : Heading, 0), false, nullptr, ETeleportType::TeleportPhysics);
	Body->GetCharacterMovement()->Velocity = FVector::ZeroVector;
	USkeletalMeshComponent* Look = AwayKit::Seen(*Body);
	Boat->SetVisibility(bBoat);
	for (const auto& Oar : Oars) Oar->SetVisibility(bBoat);
	for (const auto& Grip : Grips) Grip->SetVisibility(bBoat);
	if (bBoat)
	{
		const double Bow = Level(1.7, 0), Stern = Level(-1.7, 0), Left = Level(0, -0.69), Right = Level(0, 0.69);
		// Its stern is the model's front, because that is where the rower looks.
		const FTransform Hull(FRotator((Stern - Bow) * 0.17 + 0.7 * Pulse, Heading + 180, (Left - Right) * 0.41 + 3 * Now.steer), FVector(At.X, At.Y, 30 + (Bow + Stern + Left + Right) * 0.25 + 0.9 * Pulse));
		Boat->SetWorldTransform(Hull);
		const double Phase = Now.reverse ? FMath::Fmod(1.46 - Now.phase + 1, 1.0) : Now.phase;
		const double Pull = Phase < 0.46 ? Ease(Phase / 0.46) : 1 - Ease((Phase - 0.46) / 0.54), Lift = Ease(Phase / 0.08) * (1 - Ease((Phase - 0.358) / 0.121));
		for (int32 I = 0; I < 2; I++)
		{
			const double S = I ? 1 : -1;
			// The original's arc of the grips: they draw to the ribs, drop, and go forward again.
			const double Up = 0.112 + Now.effort * (-0.028 + 0.136 * Lift + 0.055 * Pull * (1 - 0.5 * Lift)), Back = -0.02 + Now.effort * (0.397 * Pull - 0.232);
			const FVector Lock(35.5, S * 72, 15.5), Handle(-Back * 100, -S * FMath::Sqrt(FMath::Max(0.0, 0.602 * 0.602 - Up * Up - Back * Back)) * 100, Up * 100);
			Oars[I]->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZX(Handle, FVector::ForwardVector).ToQuat(), Lock) * Hull);
			// The wrist is behind the fist.
			Grips[I]->SetWorldLocation(Hull.TransformPosition(Lock + Handle * 0.93 + FVector(-9, 0, 2)));
		}
		if (Look)
		{
			Look->SetWorldLocationAndRotation(Hull.TransformPosition(FVector(-6, 0, -47)), Hull.Rotator() + FRotator(-14 * Now.effort * FMath::Cos(Phase * 2 * PI), 0, 0));
			if (Person) Cast<IAusterityPerson>(Body)->PlayGesture(TEXT("drive"), 2);
		}
	}
	else if (Look)
	{
		// Flat on the water once his feet leave the sand, and rolling from arm to arm.
		const double Flat = Ease((Now.afloat - 0.1) / 0.5);
		Look->SetRelativeLocationAndRotation(FMath::Lerp(FVector(0, 0, -72 - 95 * FMath::Clamp(Now.afloat * 2, 0.0, 1.0)), FVector(-88, 0, -74 + 2.5 * Pulse), Flat), FRotator(-80 * Flat, 0, 9 * Flat * Pulse));
		// The arms start over with every cycle, because J is judged by the same clock.
		const bool bStrokes = Now.effort > 0.12;
		if (Person && bStrokes && (!bAsked || Now.phase < LastPhase)) Cast<IAusterityPerson>(Body)->PlayGesture(bFast ? TEXT("swim_crawl") : TEXT("swim_breast"), 2.6f);
		bAsked = bStrokes;
		LastPhase = Now.phase;
	}
	// Without a hand on the mouse the view swings round behind the bow.
	if (bBoat || (bGuided && Now.effort > 0.1))
	{
		FRotator View = Player->GetControlRotation();
		View.Yaw += FMath::FindDeltaAngleDegrees(View.Yaw, Heading) * (1 - FMath::Exp(-1.9 * Dt)) * FMath::Max(Now.effort, 0.2);
		Player->SetControlRotation(View);
	}
	FAwayBoard Strip;
	Strip.Badge = TEXT("B.T.T.");
	Strip.Colour = FLinearColor(0.01f, 0.13f, 0.27f);
	if (Now.trial != AUS_SWIM_FREE)
	{
		Strip.Over = FString::Printf(TEXT("%s   /   %u of %u"), Names[Now.trial], FMath::Min(Now.index + 1, Marks[Now.trial]), Marks[Now.trial]);
		Strip.Title = Now.started ? AwayDesk::Clock(uint32(FMath::RoundToInt(Now.time * 100))) : FString(TEXT("Ready to go"));
		Strip.Hint = Clock < BeatUntil ? Beat : Now.started ? FString::Printf(TEXT("Gold  %s   ·   J on the pull   ·   %s"), *AwayDesk::Clock(uint32(Gold[Now.trial] * 100)), bGuided ? TEXT("E  Steer by hand") : TEXT("E  Follow the buoys")) : FString(TEXT("W to start   ·   Hold Shift for speed"));
		Strip.Progress = float(Now.index) / Marks[Now.trial];
	}
	else
	{
		Strip.Over = bSea ? TEXT("Costinești   /   Marea Neagră") : TEXT("Agrement   /   Lacul Costinești");
		Strip.Title = bBoat ? TEXT("Cu barca") : TEXT("La înot");
		Strip.Hint = Clock < BeatUntil ? Beat : FString(bBoat ? TEXT("W row   ·   A D steer   ·   Shift power   ·   X return") : TEXT("WASD swim   ·   Shift crawl   ·   X return"));
	}
	AwayBoard::Show(this, Strip);
	Lamp->SetWorldRotation(FRotator(0, Clock * 57, 0));
}

/** Back on the sand he left from. */
void AAusterityCoast::Ashore()
{
	if (!Swim) return;
	const bool bBoat = Swim->State.boat != 0;
	Swim.Reset();
	SetBuoys();
	Boat->SetVisibility(false);
	for (const auto& Oar : Oars) Oar->SetVisibility(false);
	for (const auto& Grip : Grips) Grip->SetVisibility(false);
	AwayBoard::Hide(this);
	ACharacter* Body = AwayKit::Walker(this);
	if (!Body) return;
	if (USkeletalMeshComponent* Look = AwayKit::Seen(*Body)) Look->SetRelativeTransform(Figure);
	if (IAusterityPerson* Person = Cast<IAusterityPerson>(Body)) Person->PlayGesture(TEXT("stand_up"), 0.2f);
	GiveBack(*Body, Shore, ShoreYaw);
	AwayKit::Fade(this, 1, 0, 0.5f);
	if (bBoat) AwayKit::Action(this, TEXT("landboat"), 1, Shore);
}

void AAusterityCoast::Finish(double Seconds)
{
	const uint32 Trial = Swim->State.trial;
	const uint32 Time = uint32(FMath::Max(1, FMath::RoundToInt(Seconds * 100))), Old = Book->Trip().trials[Trial];
	Ashore();
	const bool bPaid = Book->Act(this, AUS_TRIP_TRIAL, int32(Trial), Seconds, Names[Trial]);
	const int32 Prize = bPaid ? Book->LastPay : 0;
	const bool bGold = Time <= uint32(Gold[Trial] * 100);
	Report(Medals[Trial]);
	if (bGold)
	{
		int32 All = 0;
		for (uint32 I = AUS_SWIM_SCHOOL; I <= AUS_SWIM_REGATTA; I++) All += Book->Trip().trials[I] && Book->Trip().trials[I] <= uint32(Gold[I] * 100);
		Report(TEXT("tripleGold"), All);
	}
	Done(Trial == AUS_SWIM_LAGOON ? TEXT("lakeClub") : TEXT("seaClub"), Names[Trial], FString::Printf(TEXT("%s   /   %u buoys. %s%s"), *AwayDesk::Clock(Time), Marks[Trial],
		*(Prize ? FString::Printf(TEXT("Prize   +%d lei. "), Prize) : !Old || Time < Old ? FString(TEXT("New personal best. ")) : FString::Printf(TEXT("Best   %s. "), *AwayDesk::Clock(Old))),
		bGold ? TEXT("Gold standard.") : *FString::Printf(TEXT("Gold at %s for an extra 15 lei."), *AwayDesk::Clock(uint32(Gold[Trial] * 100)))), bGold ? TEXT("Aur") : TEXT("Bravo!"), true);
}
