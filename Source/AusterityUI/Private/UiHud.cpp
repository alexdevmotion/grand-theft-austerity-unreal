#include "UiHud.h"

#include "AusterityControls.h"
#include "AusterityData.h"
#include "AusterityEvents.h"
#include "AusteritySettings.h"
#include "Camera/PlayerCameraManager.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "UiAtlas.h"
#include "UiMenu.h"
#include "UiPages.h"
#include "UiRoute.h"

using namespace UiPrint;

namespace
{
	constexpr float Edge = 42;

	/** Sounds that matter to someone who cannot hear them. */
	const TMap<FName, FString>& Captions()
	{
		static const TMap<FName, FString> Words = {
			{TEXT("vehicle.siren"), TEXT("[siren]")},
			{TEXT("water.rise"), TEXT("[water climbing the pipes]")},
			{TEXT("pursuit.radio"), TEXT("[Miliția radio]")},
			{TEXT("vehicle.horn"), TEXT("[horn]")},
			{TEXT("roadblock"), TEXT("[loudhailer ahead]")},
		};
		return Words;
	}

	// The vehicles are not a dependency, so what their status leaves out is asked by property name.
	FString Edition(const AActor* Car)
	{
		const FStrProperty* Dress = FindFProperty<FStrProperty>(Car->GetClass(), TEXT("Edition"));
		return Dress ? Dress->GetPropertyValue_InContainer(Car) : FString();
	}

	/** Miliția cars and the Ministry's van carry one. */
	bool HasSiren(const AActor* Car, int32 Style) { return Style == 31 || Edition(Car) == TEXT("cruiser") || Edition(Car) == TEXT("patrol"); }

	float Dent(const AActor* Car, const TCHAR* Side)
	{
		const FStructProperty* Damage = FindFProperty<FStructProperty>(Car->GetClass(), TEXT("Damage"));
		const FFloatProperty* Zone = Damage ? FindFProperty<FFloatProperty>(Damage->Struct, Side) : nullptr;
		return Zone ? Zone->GetPropertyValue_InContainer(Damage->ContainerPtrToValuePtr<void>(Car)) : 0;
	}

	FString CarName(const AActor* Car, int32 Style)
	{
		const FString Dress = Edition(Car);
		if (Dress == TEXT("cruiser")) return TEXT("Miliția cruiser");
		if (Dress == TEXT("patrol")) return TEXT("Miliția patrol");
		if (Dress == TEXT("prize")) return TEXT("Dacia 1300 · 1-B-2436");
		const UiJson::FObject Fleet = AusterityData::Load(TEXT("vehicles/fleet.json"));
		for (const UiJson::FObject& Each : UiJson::List(Fleet, TEXT("vehicles")))
			if (int32(UiJson::Num(Each, TEXT("style"), -1)) == Style) return UiJson::Str(Each, TEXT("name"));
		return FString();
	}

	FString Metres(float Distance)
	{
		return Distance < 1000 ? FString::Printf(TEXT("%d m"), FMath::RoundToInt(Distance)) : FString::Printf(TEXT("%.1f km"), Distance / 1000);
	}
}

TSharedRef<FUiScreen> UiPages::Hud() { return MakeShared<FUiHud>(); }

void FUiHud::Open()
{
	UAusterityState* State = Stage->State();
	if (!State || bPosed) return;
	const TSharedRef<FUiHud> Self = StaticCastSharedRef<FUiHud>(AsShared());
	Stars = State->Stars();
	bSearching = State->IsSearching();
	Lei = State->Money();
	OnObjective(State->Objective());
	Handles[0] = State->OnObjective.AddSP(Self, &FUiHud::OnObjective);
	Handles[1] = State->OnLine.AddSP(Self, &FUiHud::OnLine);
	Handles[2] = State->OnStars.AddSPLambda(&Self.Get(), [this](int32 Next, bool bNext)
	{
		if (Next != Stars) StarsAge = 0;
		if (!Next && Stars && Chase > 6 && !Verdict) Verdict = FVerdict{true, TEXT("Escaped   /   Miliția"), TEXT("Dosar clasat"), FString::Printf(TEXT("%.2f s"), Chase)};
		if (!Next || !Stars) Chase = 0;
		Stars = Next;
		bSearching = bNext;
	});
	Handles[3] = State->OnMoney.AddSPLambda(&Self.Get(), [this](int32 Next, int32 Delta, const FString& Reason)
	{
		Lei = Next;
		// Two payments in a row read as one.
		LeiDelta = LeiAge < 1.2f && Reason == LeiReason ? LeiDelta + Delta : Delta;
		LeiReason = Reason;
		LeiAge = Delta ? 0 : LeiAge;
	});
	Clash.Attach(Self, Stage);
	Strip.Attach(Self, Stage);
	if (UAusterityEvents* Events = UAusterityEvents::Get(Stage))
	{
		for (const TCHAR* Each : {TEXT("toast"), TEXT("receipt"), TEXT("story.news"), TEXT("map.pin"), TEXT("medal"), TEXT("player.detained"), TEXT("verdict"), TEXT("radio.station"), TEXT("roadblock"), TEXT("job"), TEXT("tape"), TEXT("vehicle.repair")})
			Events->On(Each).AddSP(Self, &FUiHud::OnEvent, FName(Each));
		for (const TPair<FName, FString>& Each : Captions()) Events->On(Each.Key).AddSP(Self, &FUiHud::OnEvent, Each.Key);
	}
}

FUiHud::~FUiHud()
{
	// Weak bindings clear themselves.
}

void FUiHud::OnObjective(const FAusterityObjective& Next)
{
	// A clock or a pump in the title counts on without a new slip.
	const auto Words = [](const FString& Title)
	{
		FString Out;
		for (const TCHAR Each : Title)
			if (!FChar::IsDigit(Each)) Out += Each;
		return Out;
	};
	const bool bMoved = Next.Id != Objective.Id || Words(Next.Title) != Words(Objective.Title);
	if (bMoved)
	{
		// Only the campaign crosses things out. An errand is simply put away.
		static const TSet<FName> Errands = {TEXT("night"), TEXT("plan"), TEXT("sunday"), TEXT("life"), NAME_None};
		if (Next.Id != Objective.Id && !Errands.Contains(Next.Id) && !Errands.Contains(Objective.Id) && !Objective.Title.IsEmpty() && ObjectiveAge > 1.5f)
		{
			Solved = Objective.Title;
			SolvedAge = 0;
		}
		ObjectiveAge = SolvedAge < 1 ? -1.1f : 0;
	}
	Objective = Next;
	// The hints were written for a keyboard.
	Objective.Hint = Keyed(Objective.Hint, false);
}

void FUiHud::OnLine(const FAusterityLine& Next)
{
	if (LineAge < LineFor && Next.Priority < Line.Priority) return;
	Line = Next;
	if (Line.English.IsEmpty())
	{
		// A shout from a window comes as Romanian only. The table knows what it means.
		static const UiJson::FObject Known = UiJson::Obj(AusterityData::Load(TEXT("story/english.json")), TEXT("lines"));
		if (Known) Known->TryGetStringField(Line.Text, Line.English);
	}
	LineAge = 0;
	LineFor = Next.Duration > 0 ? Next.Duration + 0.35f : FMath::Clamp(1.4f + Next.Text.Len() * 0.062f, 2.4f, 9.f);
}

void FUiHud::OnEvent(const FAusterityEvent& Event, FName Name)
{
	// The medal has a plate of its own, with the same number on it.
	if (Name == TEXT("toast") && Event.Text.Contains(TEXT("   /   Achievement  "))) return;
	if (Name == TEXT("toast") && JobAge < 0.5f)
	{
		// The job's own notice says what it was, how it went and whether that is a record.
		FString Title, Detail;
		if (!Event.Text.Split(TEXT("   /   "), &Title, &Detail)) Title = Event.Text;
		Verdict = FVerdict{true, TEXT("Planul cincinal   /   Plan depășit"), Title, Detail, 0, Event.Value > 0 ? float(Event.Value) : 5.f};
		JobAge = 100;
	}
	else if (Name == TEXT("job")) JobAge = 0;
	else if (Name == TEXT("tape"))
	{
		if (Event.Id == TEXT("hit")) Stage->Tape.Hit();
	}
	else if (Name == TEXT("toast"))
	{
		Toast = Keyed(Event.Text, bDriving);
		ToastAge = 0;
		ToastFor = Event.Value > 0 ? Event.Value : 4;
	}
	else if (Name == TEXT("receipt"))
	{
		Receipt = UiJson::Parse(Event.Text);
		ReceiptAge = 0;
		ReceiptFor = Event.Value > 0 ? Event.Value : 7;
		Stage->Cue(TEXT("paper"));
	}
	else if (Name == TEXT("medal"))
	{
		if (!Medals.Num()) MedalAge = 0;
		if (!Medals.ContainsByPredicate([&Event](const FMedal& Each) { return Each.Id == Event.Id; })) Medals.Add({Event.Id, int32(Event.Value)});
	}
	else if (Name == TEXT("story.news")) Stage->Show(UiMenu::News(Event.Id, Event.Value > 0 ? Event.Value : 3.4f));
	else if (Name == TEXT("player.detained")) Verdict = FVerdict{false, TEXT("Detained   /   Miliția"), TEXT("Reținut"), Chase > 0 ? FString::Printf(TEXT("%.2f s"), Chase) : FString()};
	// An empty one takes the last card down when the next attempt begins.
	else if (Name == TEXT("verdict") && Event.Text.IsEmpty()) Verdict.Reset();
	else if (Name == TEXT("verdict"))
	{
		const UiJson::FObject Slip = UiJson::Parse(Event.Text);
		Verdict = FVerdict{Event.Id == TEXT("won"), UiJson::Str(Slip, TEXT("case")), UiJson::Str(Slip, TEXT("title")), UiJson::Str(Slip, TEXT("detail")), 0, Event.Value > 0 ? float(Event.Value) : 5.f};
	}
	else if (Name == TEXT("radio.station"))
	{
		Station = Event.Text;
		StationAge = 0;
	}
	else if (Name == TEXT("roadblock"))
	{
		Filter.Emplace();
		Filter->At = Event.Location;
		Filter->bRight = Event.Id == TEXT("right");
	}
	else if (Name == TEXT("vehicle.repair"))
	{
		const IAusterityVehicle* Car = Cast<IAusterityVehicle>(Event.Source.Get());
		Patient = Car && Event.Id == TEXT("start") ? Event.Source.Get() : nullptr;
		Repair = 0;
		if (Patient.IsValid()) PatientName = CarName(Patient.Get(), Car->VehicleStatus().Style);
	}
	else if (Name == TEXT("map.pin")) UiRoute::SetPin(Event.Value > 0 ? UiAtlas::FromWorld(Event.Location) : TOptional<FVector2f>());
	else if (const FString* Words = Captions().Find(Name); Words && Event.Value > 0)
	{
		// Your own horn needs no caption.
		if (Event.Source && Stage->State()->PlayerVehicle == Event.Source) return;
		Sound = *Words;
		SoundAge = 0;
	}
}

void FUiHud::Survey()
{
	APlayerController* Player = Stage->Player();
	UAusterityState* State = Stage->State();
	if (!Player || !State) return;
	APawn* Pawn = Player->GetPawn();
	const FVector Eye = Player->PlayerCameraManager ? Player->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
	AActor* Ride = State->PlayerVehicle.Get();
	const AActor* Body = Ride ? Ride : State->PlayerOnFoot.IsValid() ? Cast<AActor>(State->PlayerOnFoot.Get()) : Pawn;
	if (!Body) return;

	FString Next, Door;
	if (!Ride && !State->bPlayerLocked && !State->HasPanel() && Pawn)
	{
		AActor* Use = State->Hands.Use.Get();
		AActor* Car = State->Hands.Car.Get();
		if (!State->Hands.bKnown)
		{
			// Nobody says what is in reach, so choose as the player pawn does: the story, then what is close.
			float Best = -MAX_flt, Nearest = 430;
			for (TActorIterator<AActor> It(Player->GetWorld()); It; ++It)
			{
				if (const IAusterityInteractable* Thing = Cast<IAusterityInteractable>(*It))
				{
					const FVector To = Thing->InteractionPoint() - Body->GetActorLocation();
					const float Reach = Thing->InteractionRadius(), Score = Thing->InteractionPriority() * 10 - To.Size() / Reach * 4;
					if (To.Size() > Reach || Score <= Best || Thing->InteractionPrompt(Pawn).IsEmpty()) continue;
					Best = Score;
					Use = *It;
				}
				if (const IAusterityVehicle* Wheels = Cast<IAusterityVehicle>(*It))
				{
					const float Range = FMath::Min(FVector::Dist(Wheels->DoorStand(-1).GetLocation(), Body->GetActorLocation()), FVector::Dist(Wheels->DoorStand(1).GetLocation(), Body->GetActorLocation()));
					if (Range >= Nearest || FMath::Abs(Wheels->VehicleStatus().SpeedKmh) > 24) continue;
					Nearest = Range;
					Car = *It;
				}
			}
		}
		if (const IAusterityInteractable* Thing = Cast<IAusterityInteractable>(Use)) Next = Thing->InteractionPrompt(Pawn).ToString();
		if (const IAusterityVehicle* Wheels = Cast<IAusterityVehicle>(Car))
		{
			const EAusterityDriver Driver = Wheels->VehicleStatus().Driver;
			Door = Driver == EAusterityDriver::Militia ? TEXT("Take the patrol car") : Driver == EAusterityDriver::Civilian ? TEXT("Take the car from its driver") : TEXT("Get in");
		}
	}
	if (Next != Prompt) PromptAge = 0;
	Prompt = Next;
	if (Door != Boarding) BoardingAge = 0;
	Boarding = Door;

	Militia.Reset();
	bCornered = false;
	if (Stars > 0)
		for (TActorIterator<APawn> It(Player->GetWorld()); It; ++It)
		{
			const IAusterityVehicle* Car = Cast<IAusterityVehicle>(*It);
			const IAusterityPerson* Person = Car ? nullptr : Cast<IAusterityPerson>(*It);
			const bool bOfficer = Car ? Car->VehicleStatus().Driver == EAusterityDriver::Militia : Person && Person->PersonId().ToString().StartsWith(TEXT("milit"));
			const double Away = FVector::Dist2D(It->GetActorLocation(), Body->GetActorLocation());
			if (!bOfficer || Away >= 16000) continue;
			Militia.Add(UiAtlas::FromWorld(It->GetActorLocation()));
			bCornered |= !Car && Away < 700;
		}

	District = UiAtlas::District(Here);
	// The lobby is on the pavement, the dispatch floor 5.1 m above it.
	bUpstairs = FMath::Abs(Here.X + 275) < 9.5f && FMath::Abs(Here.Y - 227) < 13.5f && Body->GetActorLocation().Z > 400;
	if (Pin && FVector2f::Distance(*Pin, Here) < 12) UiRoute::SetPin({});
	Pin = UiRoute::Pin();
	const bool bGoal = Pin.IsSet() || Objective.bHasMarker;
	Route = bGoal ? UiRoute::Find(Here, Pin ? *Pin : UiAtlas::FromWorld(Objective.Marker)) : TArray<FVector2f>();

	const TArray<UiPrint::FHint> Now = Useful();
	if (Now != Keys)
	{
		Keys = Now;
		KeysAge = 0;
	}
	Wear = Ride && bDriving ? FWear{Dent(Ride, TEXT("Front")), Dent(Ride, TEXT("Rear")), Dent(Ride, TEXT("Left")), Dent(Ride, TEXT("Right"))} : FWear();
	if (Ride) bInCockpit = FVector::Dist(Eye, Ride->GetActorLocation()) < 190 && Ride->GetComponentsBoundingBox(true).ExpandBy(-10).IsInside(Eye);
}

void FUiHud::Tick(float Seconds)
{
	for (float* Each : {&ObjectiveAge, &SolvedAge, &StarsAge, &LeiAge, &PromptAge, &ToastAge, &LineAge, &SoundAge, &ReceiptAge, &HealthAge, &MedalAge, &DrawnAge, &BoardingAge, &StationAge, &KeysAge, &JobAge, &RideAge}) *Each += Seconds;
	// The keys wait their turn while somebody speaks.
	const bool bSpoken = LineAge < LineFor || SoundAge < 2.6f;
	if (bSpoken) KeysAge -= Seconds;
	if (Stars) Chase += Seconds;
	Clash.Tick(Seconds);
	Strip.Tick(Seconds);
	if (Verdict && (Verdict->Age += Seconds) > Verdict->For) Verdict.Reset();
	if (Medals.Num() && MedalAge > 5.2f)
	{
		Medals.RemoveAt(0);
		MedalAge = 0;
	}
	if (bPosed) return;
	Fps = FMath::Lerp(Fps, 1.f / FMath::Max(0.001f, float(FApp::GetDeltaTime())), 0.06f);
	APlayerController* Player = Stage->Player();
	UAusterityState* State = Stage->State();
	if (!Player || !State) return;
	AActor* Ride = State->PlayerVehicle.Get();
	const IAusterityVehicle* Car = Cast<IAusterityVehicle>(Ride);
	bDriving = Car != nullptr;
	if (Car) Vehicle = Car->VehicleStatus();
	if (Ride != LastRide.Get())
	{
		LastRide = Ride;
		RideName = Car ? CarName(Ride, Vehicle.Style) : FString();
		RideAge = 0;
	}
	const AActor* Body = Ride ? Ride : State->PlayerOnFoot.IsValid() ? Cast<AActor>(State->PlayerOnFoot.Get()) : Player->GetPawn();
	if (Body)
	{
		Here = UiAtlas::FromWorld(Body->GetActorLocation());
		// Compass degrees: 0 is north, which is +X here.
		Facing = Body->GetActorRotation().Yaw;
		// Past the first bridges, as on the original's mountain sheet.
		bOnPass = Here.X < -480 && Here.Y < -480 && (Here.X < -785 || Here.Y < -785 || (Here.X < -607 && Here.Y < -607 && Here.X + Here.Y < -1368));
		if (bOnPass && bDriving)
		{
			const FVector Nose = Ride->GetActorForwardVector();
			Slope = FMath::FInterpTo(Slope, float(Nose.Z / FMath::Max(0.1, Nose.Size2D()) * 100), FApp::GetDeltaTime(), 3);
			Climbed = Body->GetActorLocation().Z / 100;
		}
		if (const IAusterityPerson* Person = Cast<IAusterityPerson>(State->PlayerOnFoot.IsValid() ? Cast<AActor>(State->PlayerOnFoot.Get()) : Body))
		{
			const float Next = FMath::Clamp(Person->Health() > 1.001f ? Person->Health() / 100 : Person->Health(), 0.f, 1.f);
			if (Next < Health - 0.001f) HealthAge = 0;
			Health = Next;
		}
	}
	if (Filter && Body)
	{
		Filter->Age += Seconds;
		Filter->Metres = FVector::Dist2D(Filter->At, Body->GetActorLocation()) / 100;
		Filter->Nearest = FMath::Min(Filter->Nearest, Filter->Metres);
		if (!Stars || Filter->Age > 40 || Filter->Metres > Filter->Nearest + 30) Filter.Reset();
	}
	const IAusterityVehicle* OnJacks = Cast<IAusterityVehicle>(Patient.Get());
	Repair = OnJacks ? OnJacks->VehicleStatus().Repair : 0;
	if (State->Hands.Held != Hands.Held) DrawnAge = 0;
	Hands = State->Hands;
	SightFade = FMath::FInterpConstantTo(SightFade, !bDriving && Hands.bAiming && Objective.Id != TEXT("night") ? 1.f : 0.f, Seconds, 6);
	bRecording = Stage->Tape.IsOn();
	if (!State->bPlayerLocked && !State->HasPanel() && !bSpoken) (bDriving ? Driven : Walked) += Seconds;
	if (Player->PlayerCameraManager) Heading = Player->PlayerCameraManager->GetCameraRotation().Yaw;
	if ((NextLook -= Seconds) <= 0)
	{
		NextLook = 0.12f;
		Survey();
	}
}

/** What the hands or the wheel can do here, and nothing a player already knows. */
TArray<UiPrint::FHint> FUiHud::Useful() const
{
	const UAusterityState* State = Stage->State();
	if (!State || State->bPlayerLocked || State->HasPanel()) return {};
	// A run, a night event or an errand on the GPS can be given up.
	const bool bErrand = Objective.Id == TEXT("night") || Objective.Id == TEXT("plan");
	if (bDriving)
	{
		const bool bPad = UAusterityControls::Get(Stage)->IsPad();
		const float Speed = FMath::Abs(Vehicle.SpeedKmh);
		if (Vehicle.Condition < 94 && Speed < 4.5f) return {{TEXT("call"), TEXT("Hold to repair")}, {TEXT("vehicle"), TEXT("Get out")}};
		if (Driven < 12) return {{bPad ? TEXT("throttle") : TEXT("drive_forward"), TEXT("Drive")}, {bPad ? TEXT("brake") : TEXT("drive_back"), TEXT("Brake")}, {TEXT("steer"), TEXT("Steer")}, {TEXT("handbrake"), TEXT("Handbrake")}};
		if (Driven < 24)
		{
			TArray<UiPrint::FHint> Next = {{TEXT("view"), TEXT("View")}, {TEXT("radio"), TEXT("Radio")}, {TEXT("horn"), TEXT("Horn")}};
			if (HasSiren(State->PlayerVehicle.Get(), Vehicle.Style)) Next.Add({TEXT("siren"), TEXT("Siren")});
			return Next;
		}
		if (Speed < 4.5f) return {{TEXT("vehicle"), TEXT("Get out")}};
		return bErrand ? TArray<UiPrint::FHint>{{TEXT("cancel"), TEXT("Give up")}} : TArray<UiPrint::FHint>{};
	}
	const FName Held = Hands.Held;
	const UiPrint::FHint Stow = {TEXT("draw"), TEXT("Stow")};
	if (Held == TEXT("signal")) return Hands.Cells > 0 || !Hands.Size ? TArray<UiPrint::FHint>{{TEXT("strike"), TEXT("Flare")}, {TEXT("aim"), TEXT("Aim")}, Stow} : TArray<UiPrint::FHint>{Stow};
	if (Held == TEXT("bow")) return {{TEXT("strike"), TEXT("Loose")}, {TEXT("aim"), TEXT("Full draw")}, Stow};
	if (Held == TEXT("spray")) return {{TEXT("strike"), TEXT("Spray")}, {TEXT("recharge"), TEXT("Shake")}, Stow};
	if (Held == TEXT("spanner")) return {{TEXT("strike"), TEXT("Swing")}, {TEXT("heavy"), TEXT("Sweep")}, {TEXT("guard"), TEXT("Guard")}, Stow};
	if (Held != TEXT("fists")) return {{TEXT("strike"), TEXT("Shoot")}, {TEXT("aim"), TEXT("Aim")}, {TEXT("recharge"), TEXT("Recharge")}, Stow};
	if (bCornered) return {{TEXT("strike"), TEXT("Strike")}, {TEXT("heavy"), TEXT("Heavy")}, {TEXT("guard"), TEXT("Guard")}, {TEXT("dodge"), TEXT("Dodge")}};
	const IAusterityVehicle* Car = Cast<IAusterityVehicle>(Hands.Car.Get());
	if (Car && Car->VehicleStatus().Driver == EAusterityDriver::Nobody && Car->VehicleStatus().Condition < 94) return {{TEXT("call"), TEXT("Hold to repair")}};
	if (Walked < 12) return {{TEXT("move"), TEXT("Walk")}, {TEXT("sprint"), TEXT("Sprint")}, {TEXT("jump"), TEXT("Jump")}, {TEXT("map"), TEXT("Map")}};
	if (bErrand) return {{TEXT("cancel"), TEXT("Give up")}, {TEXT("map"), TEXT("Map")}};
	if (Walked < 24 && Objective.Id == TEXT("life")) return {{TEXT("bag"), TEXT("Bag")}, {TEXT("bus"), TEXT("Bus")}, {TEXT("view"), TEXT("View")}, {TEXT("map"), TEXT("Map")}};
	if (Walked < 24) return {{TEXT("call"), TEXT("Call your car")}, {TEXT("draw"), TEXT("Draw")}, {TEXT("photo"), TEXT("Photo")}};
	return {};
}

/** Where the marker belongs on the glass this frame. */
void FUiHud::Aim(FUi& Ui)
{
	Mark.Reset();
	APlayerController* Player = Stage->Player();
	if (!Player || !Player->PlayerCameraManager || (!Objective.bHasMarker && !Pin)) return;
	const FVector Goal = Pin ? UiAtlas::ToWorld(*Pin) + FVector(0, 0, 150) : Objective.Marker + FVector(0, 0, 190);
	const AActor* Body = Stage->State()->PlayerVehicle.IsValid() ? Stage->State()->PlayerVehicle.Get() : Player->GetPawn();
	FMark Next;
	Next.Metres = FVector::Dist(Goal, Body ? Body->GetActorLocation() : Player->PlayerCameraManager->GetCameraLocation()) / 100;
	int32 Wide = 1, High = 1;
	Player->GetViewportSize(Wide, High);
	FVector2D Pixel;
	const bool bAhead = Player->ProjectWorldLocationToScreen(Goal, Pixel, true);
	const FVector2f At = FVector2f(Pixel) * FVector2f(Ui.W / Wide, Ui.H / High);
	const FBox2f Safe(FVector2f(70, 150), FVector2f(Ui.W - 70, Ui.H - 190));
	if (bAhead && Safe.IsInside(At)) Next.At = At;
	else
	{
		const FVector Local = Player->PlayerCameraManager->GetCameraRotation().UnrotateVector(Goal - Player->PlayerCameraManager->GetCameraLocation());
		FVector2f Way(Local.Y, -Local.Z);
		if (Local.X < 0) Way.Y = FMath::Abs(Way.Y) + FMath::Abs(Way.X) * 0.35f;
		Way = Way.GetSafeNormal();
		if (Way.IsNearlyZero()) Way = FVector2f(0, 1);
		const FVector2f Half = Safe.GetExtent();
		const float Reach = FMath::Min(Half.X / FMath::Max(0.001f, FMath::Abs(Way.X)), Half.Y / FMath::Max(0.001f, FMath::Abs(Way.Y)));
		Next.At = Safe.GetCenter() + Way * Reach;
		Next.bEdge = true;
		Next.Turn = FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X));
	}
	// Never under the slip or the round map: out by the shorter way.
	const FBox2f Taken[] = {SlipBox, FBox2f(FVector2f(0, Ui.H - 330), FVector2f(Edge + 224, Ui.H))};
	for (const FBox2f& Each : Taken)
	{
		const FBox2f Clear = Each.ExpandBy(FVector2f(48, 48));
		if (!Clear.IsInside(Next.At)) continue;
		const float Across = Clear.Max.X - Next.At.X, Along = Each.Min.Y > 0 ? Clear.Min.Y - Next.At.Y : Clear.Max.Y - Next.At.Y;
		if (Across < FMath::Abs(Along)) Next.At.X += Across;
		else Next.At.Y += Along;
	}
	Mark = Next;
}

void FUiHud::Paint(FUi& Ui)
{
	if (!bPosed) Aim(Ui);
	if (!Stage->bHudHidden)
	{
		PaintWound(Ui);
		PaintMark(Ui);
		// Nothing to read while the sight is up.
		if (SightFade < 1)
		{
			Ui.PushFade(1 - SightFade);
			PaintObjective(Ui);
			Ui.PopFade();
		}
		Strip.Paint(Ui, Edge, SlipBox);
		PaintStars(Ui);
		PaintMoney(Ui);
		PaintMap(Ui);
		if (bDriving && !bInCockpit) PaintDials(Ui);
		if (bDriving) PaintStation(Ui);
		if (bDriving) PaintRide(Ui);
		if (!bDriving) PaintHands(Ui);
		Clash.Paint(Ui, Edge, Toast.Len() && ToastAge < ToastFor);
		if (Repair > 0) PaintRepair(Ui);
		else
		{
			PaintPrompt(Ui);
			PaintKeys(Ui);
		}
		if (Filter && !Clash.InRing()) PaintFilter(Ui);
		if (Verdict) PaintVerdict(Ui);
		else PaintToast(Ui);
		PaintMedal(Ui);
		PaintReceipt(Ui);
	}
	if (bRecording)
	{
		// Printed into the picture by the camcorder, so it stays when the HUD is hidden.
		const FUiText Style = FUiText(EUiFace::Typed, 30, Ink(0xfff9dd)).Haloed(0.5f);
		const float X = Ui.W - Edge - Ui.Measure(TEXT("REC  SP  21.12.89"), Style), Y = Ui.H * 0.29f;
		if (Ui.bReducedMotion || FMath::Fmod(Ui.Time, 1.5) < 0.9) Ui.Disc(X - 22, Y - 9, 8, Ink(0xff5346));
		Ui.Text(X - 1.5f, Y, TEXT("REC  SP  21.12.89"), Style.In(Ink(0x007dad, 0.8f)));
		Ui.Text(X, Y, TEXT("REC  SP  21.12.89"), Style);
	}
	PaintSubtitle(Ui);
}

/** The job, on a slip torn from the block's own pad. */
void FUiHud::PaintObjective(FUi& Ui)
{
	SlipBox = FBox2f(FVector2f(-99), FVector2f(-98));
	const auto Slip = [&](const FString& Act, const FString& Title, const FString& Hint, float Progress, float Struck, float Shift, float Alpha)
	{
		if (Alpha <= 0 || Title.IsEmpty()) return;
		const FString Big = Upper(Title);
		const FUiText Name = Head(37);
		const FUiText Small = Copy(19.5f).Spaced(1.32f);
		const float Inner = FMath::Clamp(FMath::Max(Ui.Measure(Big, Name), Ui.Measure(Act.IsEmpty() ? FString() : Upper(Act), Caps(13))), 290.f, 430.f);
		const float HintHeight = Hint.IsEmpty() ? 0 : Ui.Block(0, 0, Inner, Hint, Small, false);
		const TArray<FString> Lines = Ui.Wrap(Big, Inner + 2, Name);
		const float Height = 52 + Lines.Num() * 37 + (HintHeight ? HintHeight + 8 : 0) + (Progress >= 0 ? 36 : 0) + (Struck > -9 ? 52 : 6);
		const float Width = Inner + 44;
		SlipBox = FBox2f(FVector2f::ZeroVector, FVector2f(Edge + Width, Edge + Height));
		Ui.PushFade(Alpha);
		Ui.Push(Edge + Shift, Edge - 6, Ui.bReducedMotion ? 0 : -0.5f + Shift * 0.012f);
		Sheet(Ui, 0, 0, Width, Height, 3, 0.97f, Ink(0xf5ecd8));
		// Punched holes where it was torn from the binding.
		for (float Y = 15; Y < Height - 8; Y += 21) Ui.Disc(9, Y, 3.4f, Ink(0x0c171a, 0.5f));
		const float X = 26;
		Ui.Text(X, 27, Upper(Act), Caps(13));
		Rule(Ui, X, 37, Inner, UiInk::PrintRed, 1.4f);
		float Y = 72;
		for (const FString& Each : Lines) { Ui.Text(X, Y, Each, Name); Y += 37; }
		Y -= 28;
		if (HintHeight) { Ui.Block(X, Y, Inner, Hint, Small); Y += HintHeight + 6; }
		if (Progress >= 0)
		{
			const bool bOnAir = Objective.Id == TEXT("hold");
			const float Bar = bOnAir ? 124 : 0;
			if (bOnAir)
			{
				// Canal 0 is on the air: a tape counter in red.
				const float Pulse = Ui.bReducedMotion ? 1 : 0.55f + 0.45f * FMath::Sin(Ui.Time * 5);
				Ui.Disc(X + 7, Y + 14, 6, Fade(UiInk::Signal, Pulse));
				Ui.Text(X + 22, Y + 19, TEXT("ÎN DIRECT"), Caps(13));
			}
			Ui.Frame(X + Bar, Y + 6, Inner - Bar, 16, 1.6f, UiInk::Print);
			Ui.Box(X + Bar + 3, Y + 9, (Inner - Bar - 6) * FMath::Clamp(Progress, 0.f, 1.f), 10, bOnAir ? UiInk::Signal : UiInk::Print);
		}
		if (Struck >= 0) Stamp(Ui, Width - 118, Height - 38, TEXT("Rezolvat"), 34, -6, Struck);
		Ui.Pop();
		Ui.PopFade();
	};
	if (SolvedAge < 1.45f)
	{
		const float Out = UiMath::EaseInOut(UiMath::Ramp(SolvedAge, 1.05f, 1.45f));
		Slip(FString(), Solved, FString(), -1, SolvedAge - 0.12f, Ui.bReducedMotion ? 0 : -560 * Out, 1 - Out);
		return;
	}
	const float In = Ui.bReducedMotion ? 1 : UiMath::EaseOut(UiMath::Ramp(ObjectiveAge, 0.2f, 0.75f));
	Slip(Objective.Act, Objective.Title, Objective.Hint, Clash.InRing() ? -1 : Objective.Progress, -10, -560 * (1 - In), UiMath::Ramp(ObjectiveAge, 0.15f, 0.4f));
}

void FUiHud::PaintMark(FUi& Ui)
{
	if (!Mark) return;
	const FMark& M = *Mark;
	const float Alpha = M.bEdge ? 1 : FMath::GetMappedRangeValueClamped(FVector2f(3, 9), FVector2f(0.25f, 1), M.Metres);
	const float Bob = Ui.bReducedMotion || M.bEdge ? 0 : FMath::Sin(Ui.Time * 2.4f) * 3;
	const FLinearColor Tone = Pin ? UiInk::Cyan : UiInk::Gold;
	Ui.PushFade(Alpha);
	Ui.Push(M.At.X, M.At.Y + Bob);
	const FVector2f Outer[] = {{0, -19}, {19, 0}, {0, 19}, {-19, 0}};
	const FVector2f Inner[] = {{0, -14}, {14, 0}, {0, 14}, {-14, 0}};
	const FVector2f Core[] = {{0, -5}, {5, 0}, {0, 5}, {-5, 0}};
	Ui.Poly(Outer, Ink(0x0c171a, 0.85f));
	Ui.Poly(Inner, Tone);
	Ui.Poly(Core, UiInk::Night);
	if (M.bEdge)
	{
		Ui.Push(0, 0, M.Turn);
		const FVector2f Tip[] = {{27, -9}, {38, 0}, {27, 9}};
		Ui.Stroke(Tip, 7, Ink(0x0c171a, 0.85f));
		Ui.Stroke(Tip, 4, Tone);
		Ui.Pop();
	}
	Ui.Text(0, M.bEdge && M.Turn > 45 && M.Turn < 135 ? -28 : 43, Metres(M.Metres), FUiText(EUiFace::Heavy, 19, Tone).Centre().Haloed(0.7f));
	Ui.Pop();
	Ui.PopFade();
}

void FUiHud::PaintStars(FUi& Ui)
{
	const float Gone = UiMath::Ramp(StarsAge, 1.6f, 2.4f);
	if (!Stars && (StarsAge > 2.4f || StarsAge >= 100)) return;
	Ui.PushFade(Stars ? 1 : 1 - Gone);
	const float Right = Ui.W - Edge;
	const bool bBlue = bSearching && Stars > 0;
	const float Pulse = !bBlue || Ui.bReducedMotion ? 1 : 0.62f + 0.38f * FMath::Sin(Ui.Time * 4.4f);
	const float Kick = Ui.bReducedMotion ? 1 : 1 + 0.5f * FMath::Square(1 - UiMath::Ramp(StarsAge, 0, 0.28f));
	for (int32 At = 0; At < 5; ++At)
	{
		// They fill from the right, like stamps on a form.
		const int32 Place = 4 - At;
		const float X = Right - 17 - At * 39;
		const bool bOn = At < Stars;
		const bool bNew = At == Stars - 1;
		Ui.Sprite(TEXT("icon_star"), X + 1.5f, Edge + 17, 38, 38, 0, Ink(0x05090a, bOn ? 0.75f : 0.4f));
		const FLinearColor Tone = bOn ? Fade(bBlue ? UiInk::Blue : UiInk::White, Pulse) : Ink(0xf7f1e2, 0.17f);
		Ui.Sprite(TEXT("icon_star"), X, Edge + 14, 34 * (bNew ? Kick : 1), 34 * (bNew ? Kick : 1), 0, Tone);
	}
	const FString Words = !Stars ? TEXT("PIERDUȚI DIN EVIDENȚĂ") : bBlue ? TEXT("MILIȚIA VĂ CAUTĂ") : TEXT("MILIȚIA PE URMELE DVS.");
	Ui.Text(Right, Edge + 54, Words, FUiText(EUiFace::Heavy, 14, bBlue ? UiInk::Blue : UiInk::Cream, 0.12f).Right().Haloed(0.65f));
	Ui.PopFade();
}

void FUiHud::PaintMoney(FUi& Ui)
{
	const float Alpha = FMath::Min(UiMath::Ramp(LeiAge, 0, 0.18f), 1 - UiMath::Ramp(LeiAge, 5.2f, 5.8f));
	if (Alpha <= 0) return;
	const float Top = Edge + (Stars || StarsAge < 2.4f ? 76 : 0);
	const FString Sum = UiMath::Lei(Lei) + TEXT(" lei");
	const FUiText Figure = Head(38);
	const FString Change = (LeiDelta > 0 ? TEXT("+") : TEXT("")) + UiMath::Lei(LeiDelta);
	const FUiText Note = Typed(18, LeiDelta < 0 ? UiInk::PrintRed : UiInk::Print);
	const float Inner = FMath::Max(Ui.Measure(Sum, Figure), Ui.Measure(Change + TEXT("  ") + LeiReason, Note));
	const float Width = Inner + 40;
	Ui.PushFade(Alpha);
	Ui.Push(Ui.W - Edge, Top, Ui.bReducedMotion ? 0 : 0.7f);
	Sheet(Ui, -Width, 0, Width, 82, 9, 0.97f, Ink(0xf5ecd8));
	// The till tears its slips on a saw edge.
	for (float X = -Width; X < -4; X += 12)
	{
		const FVector2f Tooth[] = {{X, 82}, {X + 6, 87}, {X + 12, 82}};
		Ui.Poly(Tooth, Ink(0xded2b2));
	}
	Ui.Text(-20, 44, Sum, Figure.Right());
	Ui.Text(-20, 68, LeiReason.IsEmpty() ? Change : Change + TEXT("  ") + LeiReason, Note.Right());
	Ui.Pop();
	Ui.PopFade();
}

void FUiHud::PaintMap(FUi& Ui)
{
	constexpr float Radius = 112;
	const float X = Edge + Radius, Y = Ui.H - Edge - Radius - 26;
	const float Reach = bDriving ? 150 + FMath::Min(Vehicle.SpeedKmh, 120.f) * 0.9f : 78;
	const UiAtlas::FSheet& Sheet = UiAtlas::Best(Here, Reach * 1.1f);
	if (Sheet.Picture.IsNone()) return;

	Ui.Glow(X, Y + 10, Radius * 1.5f, Ink(0x000000, 0.55f));
	if (bUpstairs) PaintOffice(Ui, X, Y, Radius);
	else Ui.Dial(Sheet.Picture, X, Y, Radius, (Here - Sheet.Corner) / Sheet.Span, Reach / Sheet.Span, Heading, Ink(0xffffff, 0.94f));

	const float Turn = FMath::DegreesToRadians(-Heading);
	const auto Place = [&](FVector2f At)
	{
		const FVector2f By = (At - Here) * (Radius / Reach);
		return FVector2f(By.X * FMath::Cos(Turn) - By.Y * FMath::Sin(Turn), By.X * FMath::Sin(Turn) + By.Y * FMath::Cos(Turn));
	};
	const auto Rim = [&](FVector2f At, float Margin) { return At.GetClampedToMaxSize(Radius - Margin); };

	// The way there, cut at the rim.
	TArray<FVector2f> Way;
	for (int32 At = 0; At < Route.Num() && !bUpstairs; ++At)
	{
		const FVector2f Point = Place(Route[At]);
		if (Point.Size() > Radius - 5)
		{
			if (Way.Num())
			{
				// Where the line leaves the glass.
				const FVector2f Inside = Way.Last() - FVector2f(X, Y), Step = Point - Inside;
				const float A = Step.SizeSquared(), B = 2 * FVector2f::DotProduct(Inside, Step), C = Inside.SizeSquared() - FMath::Square(Radius - 5);
				const float Root = B * B - 4 * A * C;
				if (A > 0.01f && Root > 0) Way.Add(FVector2f(X, Y) + Inside + Step * FMath::Clamp((-B + FMath::Sqrt(Root)) / (2 * A), 0.f, 1.f));
			}
			break;
		}
		Way.Add(FVector2f(X, Y) + Point);
	}
	Ui.Stroke(Way, 8, Ink(0x0c171a, 0.7f));
	Ui.Stroke(Way, 4.5f, Pin ? UiInk::Cyan : UiInk::Gold);

	if (!bUpstairs) for (const FVector2f& Each : Militia)
	{
		const FVector2f At = Rim(Place(Each), 9);
		const float Beat = Ui.bReducedMotion ? 1 : 0.7f + 0.3f * FMath::Sin(Ui.Time * 9 + Each.X);
		Ui.Disc(X + At.X, Y + At.Y, 7, UiInk::Night);
		Ui.Disc(X + At.X, Y + At.Y, 5, Fade(FMath::Fmod(Ui.Time * 2.2, 1.0) < 0.5 ? UiInk::Red : UiInk::Blue, Beat));
	}
	if (!bUpstairs && (Objective.bHasMarker || Pin))
	{
		const FVector2f At = Rim(Place(Pin ? *Pin : UiAtlas::FromWorld(Objective.Marker)), 11);
		Ui.Push(X + At.X, Y + At.Y, 45);
		Ui.Box(-9, -9, 18, 18, UiInk::Night);
		Ui.Box(-6, -6, 12, 12, Pin ? UiInk::Cyan : UiInk::Gold);
		Ui.Pop();
	}

	// You.
	Ui.Push(X, Y, Facing - Heading);
	const FVector2f Back[] = {{0, -19}, {14, 15}, {0, 8}, {-14, 15}};
	const FVector2f LeftWing[] = {{0, -13}, {0, 5}, {-10, 10}}, RightWing[] = {{0, -13}, {10, 10}, {0, 5}};
	Ui.Stroke(Back, 5, UiInk::Night, true);
	Ui.Poly(LeftWing, UiInk::White);
	Ui.Poly(RightWing, Ink(0xd8d8cf));
	Ui.Pop();

	// The rim: health runs down the left side like the glass of a thermometer.
	Ui.Ring(X, Y, Radius + 6, 9, Ink(0x11191b));
	Ui.Ring(X, Y, Radius + 7, 1.6f, Ink(0xc9b27a, 0.8f));
	const bool bLow = Health < 0.3f;
	const float Throb = bLow && !Ui.bReducedMotion ? 0.7f + 0.3f * FMath::Sin(Ui.Time * 7) : 1;
	const FLinearColor Tone = Fade(bLow ? UiInk::Red : UiInk::Cyan, Throb);
	Ui.Arc(X, Y, Radius + 1.8f, 200, 340, 5, Ink(0xffffff, 0.12f));
	if (Health > 0.005f) Ui.Arc(X, Y, Radius + 1.8f, 200, 200 + 140 * Health, 5, HealthAge < 0.18f ? UiInk::White : Tone);

	const float North = FMath::DegreesToRadians(-Heading);
	const FVector2f Letter(X + FMath::Sin(North) * (Radius - 3), Y - FMath::Cos(North) * (Radius - 3));
	Ui.Disc(Letter.X, Letter.Y, 11, Ink(0x11191b));
	Ui.Text(Letter.X, Letter.Y + 5.5f, TEXT("N"), FUiText(EUiFace::Heavy, 15, UiInk::Gold).Centre());

	Ui.Text(X, Y + Radius + 38, bUpstairs ? FString(TEXT("ETAJUL 1")) : Upper(District), FUiText(EUiFace::Narrow, 22, UiInk::Cream, 0.07f).Centre().Haloed(0.7f));
}

/** The dispatch floor at AFI Park 1: the lift, the desks and the sofas, seen from the ceiling. */
void FUiHud::PaintOffice(FUi& Ui, float X, float Y, float Radius) const
{
	constexpr float Reach = 14;
	const float Turn = FMath::DegreesToRadians(-Heading), Scale = Radius / Reach;
	const auto Place = [&](float Px, float Pz)
	{
		const FVector2f By = (FVector2f(Px, Pz) - Here) * Scale;
		return FVector2f(By.X * FMath::Cos(Turn) - By.Y * FMath::Sin(Turn), By.X * FMath::Sin(Turn) + By.Y * FMath::Cos(Turn));
	};
	// Cut every box at the glass, one tangent after another.
	const auto Slab = [&](float Px, float Pz, float Wide, float Deep, const FLinearColor& Color)
	{
		TArray<FVector2f> Shape = {Place(Px - Wide / 2, Pz - Deep / 2), Place(Px + Wide / 2, Pz - Deep / 2), Place(Px + Wide / 2, Pz + Deep / 2), Place(Px - Wide / 2, Pz + Deep / 2)};
		constexpr int32 Cuts = 32;
		for (int32 Cut = 0; Cut < Cuts && Shape.Num() > 2; ++Cut)
		{
			const FVector2f Out(FMath::Cos(Cut * UE_TWO_PI / Cuts), FMath::Sin(Cut * UE_TWO_PI / Cuts));
			TArray<FVector2f> Kept;
			for (int32 At = 0; At < Shape.Num(); ++At)
			{
				const FVector2f A = Shape[At], B = Shape[(At + 1) % Shape.Num()];
				const float Da = Radius - (A | Out), Db = Radius - (B | Out);
				if (Da >= 0) Kept.Add(A);
				if ((Da >= 0) != (Db >= 0)) Kept.Add(A + (B - A) * (Da / (Da - Db)));
			}
			Shape = MoveTemp(Kept);
		}
		if (Shape.Num() < 3) return;
		for (FVector2f& Each : Shape) Each += FVector2f(X, Y);
		Ui.Poly(Shape, Color);
	};
	Ui.Disc(X, Y, Radius, Ink(0x11191b));
	Slab(-275, 227, 18, 26, Ink(0x455a57));
	const FLinearColor Dark = Ink(0x253536), Light = Ink(0x9ba696);
	Slab(-283.4f, 226, 1.05f, 4, Dark);
	Slab(-272, 226, 1.7f, 6.16f, Light);
	for (const FVector2f& Desk : {FVector2f(-273.5f, 218), FVector2f(-273.5f, 220), FVector2f(-278, 236)}) Slab(Desk.X, Desk.Y, 3, 1.36f, Light);
	for (const float Side : {-1.f, 1.f})
	{
		Slab(-270, 226 + Side * 4.85f, 0.9f, 0.9f, Dark);
		Slab(-268.7f, 226 + Side * 3.82f, 0.89f, 1.16f, Dark);
		Slab(-279, 226 + Side * 5.09f, 5.95f, 1.45f, Light);
	}
	const bool bDesk = Objective.Id == TEXT("desk");
	const auto Dot = [&](float Px, float Pz, const FLinearColor& Color)
	{
		const FVector2f At = Place(Px, Pz).GetClampedToMaxSize(Radius - 9);
		Ui.Disc(X + At.X, Y + At.Y, 8, UiInk::Night);
		Ui.Disc(X + At.X, Y + At.Y, 5.5f, Color);
	};
	Dot(-281, 226, UiInk::Cyan);
	Dot(-274, 226, bDesk ? UiInk::Gold : UiInk::Cream);
}

/** The chase view borrows the Dacia's instrument: one round dial with a red needle. */
void FUiHud::PaintDials(FUi& Ui)
{
	constexpr float Radius = 96;
	const float X = Ui.W - Edge - Radius, Y = Ui.H - Edge - Radius - 4;
	constexpr float From = -128, To = 128;
	Ui.Glow(X, Y + 8, Radius * 1.5f, Ink(0x000000, 0.6f));
	Ui.Disc(X, Y, Radius, Ink(0x10181a, 0.9f));
	Ui.Ring(X, Y, Radius, 5, Ink(0x23302f));
	Ui.Ring(X, Y, Radius - 1, 1.5f, Ink(0xc9b27a, 0.75f));
	for (int32 Mark10 = 0; Mark10 <= 16; ++Mark10)
	{
		const float Angle = FMath::DegreesToRadians(FMath::Lerp(From, To, Mark10 / 16.f));
		const FVector2f Way(FMath::Sin(Angle), -FMath::Cos(Angle));
		const bool bMain = Mark10 % 4 == 0;
		Ui.Line(X + Way.X * (Radius - 9), Y + Way.Y * (Radius - 9), X + Way.X * (Radius - (bMain ? 21 : 15)), Y + Way.Y * (Radius - (bMain ? 21 : 15)),
			bMain ? 2.6f : 1.4f, Fade(UiInk::Cream, bMain ? 0.95f : 0.55f));
		if (bMain) Ui.Text(X + Way.X * (Radius - 34), Y + Way.Y * (Radius - 34) + 5, FString::FromInt(Mark10 * 10), FUiText(EUiFace::Heavy, 13.5f, Fade(UiInk::Cream, 0.75f)).Centre());
	}
	const float Speed = FMath::Clamp(Vehicle.SpeedKmh, 0.f, 168.f);
	Ui.Push(X, Y, FMath::Lerp(From, To, Speed / 160));
	const FVector2f Needle[] = {{-2.6f, 12}, {2.6f, 12}, {1.2f, -(Radius - 13)}, {-1.2f, -(Radius - 13)}};
	Ui.Poly(Needle, UiInk::Red);
	Ui.Pop();
	Ui.Disc(X, Y, 8, Ink(0x2b2f2c));
	Ui.Disc(X, Y, 3, Ink(0xc9b27a));
	Ui.Text(X, Y + 50, FString::FromInt(FMath::RoundToInt(FMath::Abs(Vehicle.SpeedKmh))), Head(42, UiInk::Cream).Centre());
	Ui.Text(X, Y + 68, TEXT("km/h"), FUiText(EUiFace::Heavy, 12, Fade(UiInk::Cream, 0.6f), 0.1f).Centre());

	// Gear and what is wrong with it, beside the dial.
	const FString Gear = Vehicle.Gear < 0 ? TEXT("R") : Vehicle.Gear == 0 ? TEXT("N") : FString::FromInt(Vehicle.Gear);
	const float Side = X - Radius - 34;
	Ui.Round(Side - 24, Y + 32, 48, 60, 7, Ink(0x10181a, 0.88f));
	Ui.RoundFrame(Side - 24, Y + 32, 48, 60, 7, 1.5f, Ink(0xc9b27a, 0.6f));
	Ui.Text(Side, Y + 77, Gear, Head(42, UiInk::Cream).Centre());
	// Below that the gauge is honest enough without a drawing.
	if (Wear.Front + Wear.Rear + Wear.Left + Wear.Right > 0.05f) PaintBody(Ui, Side - 24 - 14 - 42, Y + 13);
	float Row = Y + 8;
	const auto Warn = [&](const TCHAR* Icon, const FLinearColor& Tone)
	{
		Ui.Round(Side - 21, Row - 19, 42, 38, 7, Ink(0x10181a, 0.88f));
		Ui.Image(Icon, Side - 14, Row - 14, 28, 28, Tone);
		Row -= 44;
	};
	if (Vehicle.Fuel < 0.12f) Warn(TEXT("icon_fuel"), UiInk::Gold);
	if (Vehicle.Condition < 35) Warn(TEXT("icon_wrench"), Vehicle.Condition < 15 ? UiInk::Red : UiInk::Gold);
	// Where the name of the car stood.
	if (bOnPass && RideAge > 5 && (Station.IsEmpty() || StationAge > 4))
	{
		const FString Climb = FString::Printf(TEXT("%+d%%   /   %d m"), FMath::RoundToInt32(Slope), FMath::RoundToInt32(Climbed));
		const FUiText Small(EUiFace::Heavy, 20, UiInk::Cream);
		Ui.Round(X - 82, Y - Radius - 48, 164, 36, 18, Ink(0x10181a, 0.88f));
		Ui.Text(X, Y - Radius - 23, Climb, Small.Centre());
	}
}

/** The car from above, 42 by 79, nose up. Each side reddens with what it has taken. */
void FUiHud::PaintBody(FUi& Ui, float X, float Y) const
{
	const auto Tone = [](float Taken)
	{
		const FLinearColor Sound = Ink(0xd8d0bb), Bent = UiInk::Gold, Gone = UiInk::Red;
		return Taken < 0.4f ? FMath::Lerp(Sound, Bent, Taken / 0.4f) : FMath::Lerp(Bent, Gone, FMath::Min(1.f, (Taken - 0.4f) / 0.4f));
	};
	Ui.Push(X, Y);
	Ui.Round(-6, -5, 54, 89, 9, Ink(0x10181a, 0.88f));
	const FVector2f Nose[] = {{5, 20}, {5, 8}, {9, 3}, {33, 3}, {37, 8}, {37, 20}};
	const FVector2f LeftWing[] = {{5, 20}, {11, 20}, {5, 25}}, RightWing[] = {{37, 20}, {37, 25}, {31, 20}};
	const FVector2f LeftDoor[] = {{5, 28}, {11, 23}, {11, 55}, {5, 61}}, RightDoor[] = {{37, 28}, {31, 23}, {31, 55}, {37, 61}};
	const FVector2f Tail[] = {{5, 64}, {11, 58}, {31, 58}, {37, 64}, {37, 72}, {33, 76}, {9, 76}, {5, 72}};
	for (const TConstArrayView<FVector2f>& Each : {TConstArrayView<FVector2f>(Nose), TConstArrayView<FVector2f>(LeftWing), TConstArrayView<FVector2f>(RightWing)}) Ui.Poly(Each, Tone(Wear.Front));
	Ui.Poly(LeftDoor, Tone(Wear.Left));
	Ui.Poly(RightDoor, Tone(Wear.Right));
	Ui.Poly(Tail, Tone(Wear.Rear));
	Ui.Round(14, 32, 14, 19, 2, Ink(0x8da19b, 0.7f));
	Ui.Pop();
}

/** What he has just got into. */
void FUiHud::PaintRide(FUi& Ui)
{
	constexpr float For = 5;
	if (RideName.IsEmpty() || RideAge > For) return;
	const bool bStation = !Station.IsEmpty() && StationAge < 4;
	Ui.PushFade(FMath::Min(UiMath::Ramp(RideAge, 0.2f, 0.6f), 1 - UiMath::Ramp(RideAge, For - 0.8f, For)));
	Ui.Text(Ui.W - Edge, Ui.H - Edge - (bInCockpit ? 14 : 216) - (bStation ? 62 : 0), RideName, FUiText(EUiFace::Heavy, 24, UiInk::Cream).Right().Haloed(0.8f));
	Ui.PopFade();
}

void FUiHud::PaintPrompt(FUi& Ui)
{
	const FUiText Style(EUiFace::Body, 24, UiInk::Cream);
	float Y = Ui.H * 0.735f;
	const auto Row = [&](FName Control, const FString& Words, float Since)
	{
		if (Words.IsEmpty()) return;
		const float In = Ui.bReducedMotion ? 1 : UiMath::EaseOut(Since / 0.16f);
		const float Key = Ui.Key(0, 0, Control, 34, false);
		const float Width = Key + 16 + Ui.Measure(Words, Style) + 44;
		Ui.PushFade(In);
		Ui.Push(Ui.W / 2, Y + (1 - In) * 8);
		Ui.Shadow(-Width / 2, -26, Width, 52, 22, 0.5f);
		Ui.Round(-Width / 2, -26, Width, 52, 6, Ink(0x0f1a1d, 0.9f));
		Ui.Box(-Width / 2, -26, 4, 52, UiInk::Gold);
		Ui.Key(-Width / 2 + 20, 0, Control, 34);
		Ui.Text(-Width / 2 + 20 + Key + 14, 8, Words, Style);
		Ui.Pop();
		Ui.PopFade();
		Y += 62;
	};
	Row(TEXT("interact"), Prompt, PromptAge);
	Row(TEXT("vehicle"), Boarding, BoardingAge);
}

/** The work sheet of a repair, filled in as it goes. */
void FUiHud::PaintRepair(FUi& Ui)
{
	const FString Work = PatientName.IsEmpty() ? FString(TEXT("Repairing")) : TEXT("Repairing ") + PatientName;
	const FString Share = FString::Printf(TEXT("%d%%"), FMath::FloorToInt32(Repair * 100));
	const FUiText Style = Copy(21);
	const float Inner = FMath::Max(300.f, Ui.Measure(Work, Style) + 24 + Ui.Measure(TEXT("100%"), Style));
	const float X = -Inner / 2;
	Ui.Push(Ui.W / 2, Ui.H * 0.735f - 34);
	Sheet(Ui, X - 24, 0, Inner + 48, 70, 9, 0.97f, Ink(0xf5ecd8));
	Ui.Text(X, 30, Work, Style);
	Ui.Text(X + Inner, 30, Share, FUiText(Style).Right());
	Ui.Box(X, 44, Inner, 9, Ink(0x0c171a, 0.16f));
	Ui.Box(X, 44, Inner * FMath::Clamp(Repair, 0.f, 1.f), 9, UiInk::PrintRed);
	Ui.Pop();
}

/** A quiet line of keys along the bottom. Anyone who speaks comes first. */
void FUiHud::PaintKeys(FUi& Ui)
{
	constexpr float For = 9;
	if (Keys.IsEmpty() || KeysAge > For || KeysAge < 0 || LineAge < LineFor || SoundAge < 2.6f) return;
	const FUiText Style = FUiText(EUiFace::Body, 19, UiInk::Cream);
	// A key without a button on this pad is not worth a gap.
	TArray<UiPrint::FHint> Shown = Keys;
	if (Ui.Controls) Shown.RemoveAll([&](const UiPrint::FHint& Each) { return !Each.Key.StartsWith(TEXT("=")) && Ui.Controls->Glyph(FName(Each.Key)).IsEmpty(); });
	if (Shown.IsEmpty()) return;
	Ui.PushFade(FMath::Min(UiMath::Ramp(KeysAge, 0.1f, 0.4f), 1 - UiMath::Ramp(KeysAge, For - 0.8f, For)));
	// Snow and wet paving are as pale as the letters.
	Ui.PushFade(0);
	const float Wide = UiPrint::Hints(Ui, Ui.W / 2, 0, Shown, Style, EUiAlign::Centre) + 44;
	Ui.PopFade();
	Ui.Round((Ui.W - Wide) / 2, Ui.H - Edge - 38, Wide, 44, 22, Ink(0x0f1a1d, 0.62f));
	UiPrint::Hints(Ui, Ui.W / 2, Ui.H - Edge - 16, Shown, Style, EUiAlign::Centre);
	Ui.PopFade();
}

/** What is in your hands. The whole belt shows for a moment after a change. */
void FUiHud::PaintHands(FUi& Ui)
{
	struct FTool { FName Id, Icon; const TCHAR* Label; FLinearColor Tone; };
	static const FTool Belt[] = {
		{TEXT("fists"), TEXT("icon_fists"), TEXT("Fists"), Ink(0xfaeacc)},
		{TEXT("pulse"), TEXT("icon_pulse"), TEXT("Pulse"), Ink(0x66e8ff)},
		{TEXT("scatter"), TEXT("icon_scatter"), TEXT("Scatter"), Ink(0xffb33e)},
		{TEXT("arc"), TEXT("icon_arc"), TEXT("Arc"), Ink(0xc892ff)},
		{TEXT("spanner"), TEXT("icon_spanner"), TEXT("Spanner"), Ink(0xff9067)},
		{TEXT("signal"), TEXT("icon_pistol"), TEXT("Signal"), Ink(0xff6853)},
		{TEXT("bow"), TEXT("icon_bow"), TEXT("Bow"), Ink(0xd9b26a)},
		{TEXT("spray"), TEXT("icon_spray"), TEXT("Spray"), Ink(0xff7d4a)},
	};
	const FTool* Held = Algo::FindBy(Belt, Hands.Held, &FTool::Id);
	if (!Held) return;
	if (Hands.bAiming)
	{
		const float X = Ui.W / 2, Y = Ui.H / 2;
		Ui.Ring(X, Y, 15, 5, Ink(0x0c171a, 0.5f));
		Ui.Ring(X, Y, 15, 2, Held->Tone);
		Ui.Disc(X, Y, 3.4f, Ink(0x0c171a, 0.6f));
		Ui.Disc(X, Y, 2, UiInk::Cream);
		if (Hands.Recharge >= 0) Ui.Arc(X, Y, 23, -90, -90 + 360 * FMath::Clamp(Hands.Recharge, 0.f, 1.f), 4, Held->Tone);
	}
	const float Whole = 1 - UiMath::Ramp(DrawnAge, 2.6f, 3.1f);
	const bool bEmpty = Hands.Held == TEXT("fists");
	if (bEmpty && Whole <= 0) return;
	constexpr float Cell = 84, Tall = 92;
	const float Right = Ui.W - Edge, Y = Ui.H - Edge - Tall;
	const auto Slot = [&](const FTool& Each, float X, bool bArmed, int32 Number)
	{
		Ui.Shadow(X, Y + 3, Cell - 6, Tall, 14, 0.45f);
		Ui.Round(X, Y, Cell - 6, Tall, 6, bArmed ? Ink(0xf5ecd8, 0.96f) : Ink(0x0f1a1d, 0.86f));
		if (bArmed) Ui.Box(X, Y + Tall - 5, Cell - 6, 5, Each.Tone);
		const FLinearColor Front = bArmed ? UiInk::Print : Each.Tone;
		Ui.Text(X + 8, Y + 19, FString::FromInt(Number), FUiText(EUiFace::Heavy, 14, Fade(Front, 0.7f)));
		Ui.Image(Each.Icon, X + (Cell - 6) / 2 - 20, Y + 16, 40, 40, Front);
		Ui.Text(X + (Cell - 6) / 2, Y + 76, Each.Label, FUiText(EUiFace::Heavy, 13.5f, Front).Centre());
	};
	if (Whole > 0)
	{
		// Bow and spray are for the mountains and only show in the hand.
		constexpr int32 Known = 6;
		Ui.PushFade(Whole);
		for (int32 At = 0; At < Known; ++At)
			if (&Belt[At] != Held) Slot(Belt[At], Right - Cell * (Known - At) + 6, false, At + 1);
		Ui.PopFade();
	}
	const int32 Place = Held - Belt;
	const float Home = Right - Cell + 6, From = Place < 6 ? Right - Cell * (6 - Place) + 6 : Home;
	const float X = bEmpty || Ui.bReducedMotion ? (Whole > 0 ? From : Home) : FMath::Lerp(Home, From, UiMath::EaseInOut(Whole));
	Ui.PushFade(bEmpty ? Whole : 1);
	Slot(*Held, X, true, Place + 1);
	Ui.PopFade();
	for (int32 At = 0; At < Hands.Size; ++At)
	{
		const float Px = X + Cell - 6 - 13 * (Hands.Size - At);
		Ui.Round(Px, Y - 24, 9, 17, 2, Ink(0x0c171a, 0.75f));
		if (At < Hands.Cells) Ui.Round(Px + 1.5f, Y - 22.5f, 6, 14, 1.5f, Held->Tone);
	}
	if (Hands.Size && !Hands.Cells && Hands.Recharge < 0) Ui.Key(X - 46, Y + Tall / 2, TEXT("recharge"), 34);
}

/** One at a time, out of the glass cabinet at home. */
void FUiHud::PaintMedal(FUi& Ui)
{
	if (!Medals.Num()) return;
	FString Title;
	int32 All = 0;
	for (const UiJson::FObject& Group : UiMenu::List(TEXT("medals")))
		for (const UiJson::FObject& Medal : UiJson::List(Group, TEXT("medals")))
		{
			++All;
			if (UiJson::Str(Medal, TEXT("id")) == Medals[0].Id.ToString()) Title = UiJson::Str(Medal, TEXT("title"));
		}
	const float In = UiMath::EaseOut(FMath::Min(1.f, MedalAge / 0.45f)), Out = 1 - UiMath::Ramp(MedalAge, 4.6f, 5.1f);
	const FUiText Style = Head(34, UiInk::Cream);
	const FString Count = Medals[0].Nth > 0 ? FString::Printf(TEXT("ACHIEVEMENT %d OF %d"), Medals[0].Nth, All) : FString();
	const FUiText New = Caps(14, Ink(0xffe0a0)), Small = Caps(12, Ink(0xffe0a0, 0.7f));
	const float Said = Ui.Measure(TEXT("MEDALIE NOUĂ"), New) + 14;
	const float Width = FMath::Clamp(FMath::Max(Ui.Measure(Title, Style) + 172, 128 + Said + Ui.Measure(Count, Small) + 32), 380.f, 760.f);
	constexpr float Tall = 108;
	const float Under = FMath::Max(26.f, Strip.Bottom() + 14) + (!Toast.IsEmpty() && ToastAge < ToastFor ? 70 : 0);
	const float Down = Verdict ? Ui.H * 0.13f + 226 : Clash.InRing() ? FMath::Max(Under, 136.f) : Under;
	Ui.PushFade(In * Out);
	Ui.Push(Ui.W / 2 - Width / 2, Down + (Ui.bReducedMotion ? 0 : (1 - In) * -40));
	Ui.Shadow(0, 6, Width, Tall, 20, 0.6f);
	Ui.PushClip(0, 0, Width, Tall);
	Ui.Cover(TEXT("wood"), 0, 0, Width, Tall, Ink(0x8f7a6a));
	Ui.PopClip();
	Ui.Box(8, 8, Width - 16, Tall - 16, Ink(0x3d1512));
	Ui.WashDown(8, 8, Width - 16, 34, Ink(0x000000, 0.5f), Ink(0x000000, 0));
	Ui.Glow(66, Tall / 2, 74, Ink(0xffcb68, 0.55f));
	Ui.Sprite(FName(TEXT("medal_") + Medals[0].Id.ToString()), 66, Tall / 2, 88, 88);
	Ui.Text(128, 42, TEXT("MEDALIE NOUĂ"), New);
	Ui.Text(128 + Said, 42, Count, Small);
	Ui.Fit(128, 78, Width - 152, Title, Style);
	Ui.Pop();
	Ui.PopFade();
}

void FUiHud::PaintToast(FUi& Ui)
{
	if (Toast.IsEmpty() || ToastAge > ToastFor) return;
	const float Alpha = FMath::Min(UiMath::Ramp(ToastAge, 0, 0.2f), 1 - UiMath::Ramp(ToastAge, ToastFor - 0.4f, ToastFor));
	const FUiText Style = Copy(22);
	const float Natural = Ui.Span(Toast, Style);
	const float Inner = FMath::Min(Natural + 4, 620.f);
	const float Height = Ui.Block(0, 0, Inner, Toast, Style, false) + 26;
	Ui.PushFade(Alpha);
	Ui.Push(Ui.W / 2, FMath::Max(Edge, Strip.Bottom() + 14) + (Ui.bReducedMotion ? 0 : (1 - UiMath::EaseOut(ToastAge / 0.35f)) * -24));
	Sheet(Ui, -Inner / 2 - 26, 0, Inner + 52, Height, 14, 0.97f, Ink(0xf5ecd8));
	Ui.Box(-Inner / 2 - 26, 0, 5, Height, UiInk::PrintRed);
	Ui.Block(-Inner / 2, 12, Inner, Toast, Style.Centre());
	Ui.Pop();
	Ui.PopFade();
}

void FUiHud::PaintSubtitle(FUi& Ui, float Lift)
{
	const FAusterityPreferences& Choices = UAusteritySettings::Read(Stage);
	const float Size = FMath::Clamp(Choices.SubtitleSize, 0.6f, 2.f);
	float Bottom = Ui.H - FMath::Max(Edge, Ui.H * Lift);
	const bool bLine = Choices.bSubtitles && LineAge < LineFor && !Line.Text.IsEmpty();
	if (bLine)
	{
		const FUiText Romanian = FUiText(EUiFace::Body, 29 * Size, UiInk::White).Spaced(1.24f).Centre();
		const FUiText English = FUiText(EUiFace::Body, 22 * Size, Ink(0xc9d3d0)).Spaced(1.26f).Centre();
		const FUiText Speaker(EUiFace::Heavy, 15 * Size, UiInk::Gold, 0.13f);
		const bool bEnglish = Choices.bEnglish && !Line.English.IsEmpty();
		// Between the map and the dial, whatever the size of the letters.
		const float Most = FMath::Min(Ui.W - 2 * (Edge + 290), 1080.f);
		const float Inner = FMath::Min(Most, FMath::Max(Ui.Measure(Line.Text, Romanian), bEnglish ? Ui.Measure(Line.English, English) : 0) + 6);
		const float Name = Choices.bSpeakerNames && !Line.Speaker.IsEmpty() ? 25 * Size : 0;
		const float Main = Ui.Block(0, 0, Inner, Line.Text, Romanian, false);
		const float Under = bEnglish ? Ui.Block(0, 0, Inner, Line.English, English, false) + 3 * Size : 0;
		const float Height = Name + Main + Under + 24 * Size;
		const float Width = FMath::Max(Inner, Name ? Ui.Measure(Upper(Line.Speaker), Speaker) : 0) + 52 * Size;
		const float Top = Bottom - Height;
		Ui.PushFade(FMath::Min(UiMath::Ramp(LineAge, 0, 0.12f), 1 - UiMath::Ramp(LineAge, LineFor - 0.2f, LineFor)));
		Ui.Round((Ui.W - Width) / 2, Top, Width, Height, 5, Ink(0x0a1214, Choices.SubtitleBackground));
		float Y = Top + 12 * Size;
		if (Name)
		{
			Ui.Text(Ui.W / 2, Y + 16 * Size, Upper(Line.Speaker), Speaker.Centre());
			Y += Name;
		}
		const float Halo = Choices.SubtitleBackground < 0.5f ? 0.85f : 0;
		Ui.Block((Ui.W - Inner) / 2, Y, Inner, Line.Text, Romanian.Haloed(Halo));
		if (bEnglish) Ui.Block((Ui.W - Inner) / 2, Y + Main + 3 * Size, Inner, Line.English, English.Haloed(Halo));
		Ui.PopFade();
		Bottom = Top - 10;
	}
	if (Choices.bSoundCaptions && SoundAge < 2.6f)
	{
		const FUiText Style(EUiFace::Body, 21 * Size, Ink(0xc9d3d0));
		const float Width = Ui.Measure(Sound, Style) + 32;
		Ui.PushFade(1 - UiMath::Ramp(SoundAge, 2.2f, 2.6f));
		Ui.Round((Ui.W - Width) / 2, Bottom - 36 * Size, Width, 36 * Size, 5, Ink(0x0a1214, Choices.SubtitleBackground));
		Ui.Text(Ui.W / 2, Bottom - 12 * Size, Sound, Style.Centre());
		Ui.PopFade();
	}
}

/** Red at the edges after a blow, and for as long as there is little left. */
void FUiHud::PaintWound(FUi& Ui)
{
	const float Blow = HealthAge < 4 ? FMath::Exp(-HealthAge * 1.7f) * 0.62f : 0;
	const float Low = FMath::Clamp((0.34f - Health) / 0.34f, 0.f, 1.f) * 0.55f;
	const float Beat = Ui.bReducedMotion ? 1 : 0.86f + 0.14f * FMath::Sin(Ui.Time * 5.2f);
	const float Alpha = FMath::Min(0.8f, Blow + Low * Beat);
	if (Alpha < 0.01f) return;
	const FLinearColor Blood = Ink(0x9c1a12, Alpha), None = Ink(0x9c1a12, 0);
	const float Side = Ui.H * 0.34f, Lip = Ui.H * 0.24f;
	Ui.WashAcross(0, 0, Side, Ui.H, Blood, None);
	Ui.WashAcross(Ui.W - Side, 0, Side, Ui.H, None, Blood);
	Ui.WashDown(0, 0, Ui.W, Lip, Fade(Blood, 0.7f), None);
	Ui.WashDown(0, Ui.H - Lip, Ui.W, Lip, None, Fade(Blood, 0.7f));
}

/** The case file, closed one way or the other. */
void FUiHud::PaintVerdict(FUi& Ui)
{
	const FVerdict& Now = *Verdict;
	const FLinearColor Tone = Now.bWon ? UiInk::Cyan : UiInk::Red;
	const FString Outcome = Upper(Now.Outcome);
	const FUiText Style = Head(84, Tone);
	const FUiText Under = FUiText(EUiFace::Heavy, 21, Fade(UiInk::Cream, 0.85f)).Centre();
	const float Width = FMath::Clamp(FMath::Max(Ui.Measure(Outcome, Style) + 110, Ui.Measure(Now.Detail, Under) + 70), 420.f, 980.f);
	const float Tall = Now.Detail.IsEmpty() ? 146 : 182;
	const float In = Ui.bReducedMotion ? 1 : UiMath::EaseOut(FMath::Min(1.f, Now.Age / 0.28f));
	Ui.PushFade(FMath::Min(UiMath::Ramp(Now.Age, 0, 0.12f), 1 - UiMath::Ramp(Now.Age, Now.For - 0.4f, Now.For)));
	Ui.Push(Ui.W / 2, Ui.H * 0.13f + Tall / 2, FMath::Lerp(-11.f, -3.2f, In), FMath::Lerp(1.62f, 1.f, In));
	Ui.Shadow(-Width / 2, -Tall / 2 + 8, Width, Tall, 26, 0.6f);
	Ui.Box(-Width / 2, -Tall / 2, Width, Tall, Ink(0x101a20, 0.94f));
	Ui.Box(-Width / 2, -Tall / 2, Width, 6, Tone);
	Ui.Text(0, -Tall / 2 + 42, Upper(Now.Case), Caps(17, UiInk::Cream).Centre());
	Ui.Fit(0, -Tall / 2 + 118, Width - 60, Outcome, Style.Centre());
	if (!Now.Detail.IsEmpty()) Ui.Block(-Width / 2 + 20, Tall / 2 - 48, Width - 40, Now.Detail, Under);
	Ui.Pop();
	Ui.PopFade();
}

/** The Miliția closed the road, but only as wide as they had cars for. */
void FUiHud::PaintFilter(FUi& Ui)
{
	const FFilter& Now = *Filter;
	constexpr float Width = 400, Tall = 104;
	const bool bCrowded = Verdict || (Toast.Len() && ToastAge < ToastFor);
	Ui.PushFade(UiMath::Ramp(Now.Age, 0, 0.2f));
	Ui.Push(Ui.W / 2 - Width / 2, Edge + (bCrowded ? 190 : 0));
	Ui.Shadow(0, 6, Width, Tall, 22, 0.5f);
	Ui.Round(0, 0, Width, Tall, 5, Ink(0x101a20, 0.95f));
	Ui.PushClip(0, 0, Width, 16);
	Ui.Box(0, 0, Width, 16, UiInk::Cream);
	for (float X = -20; X < Width; X += 44) Ui.Poly({FVector2f(X + 12, 0), FVector2f(X + 34, 0), FVector2f(X + 22, 16), FVector2f(X, 16)}, UiInk::Signal);
	Ui.PopClip();
	Ui.Text(Width / 2, 45, FString::Printf(TEXT("FILTRU  /  %d M"), FMath::RoundToInt32(Now.Metres)), Caps(16, UiInk::Cream).Centre());
	const FString Side = Now.bRight ? TEXT("RIGHT LANE OPEN") : TEXT("LEFT LANE OPEN");
	const FUiText Style = Head(34, UiInk::Cyan);
	const float Half = Ui.Measure(Side, Style) / 2, Way = Now.bRight ? 1 : -1;
	Ui.Text(-Way * 16 + Width / 2, 84, Side, Style.Centre());
	const float Ax = Width / 2 - Way * 16 + Way * (Half + 16);
	Ui.Poly({FVector2f(Ax + Way * 22, 73), FVector2f(Ax, 60), FVector2f(Ax, 86)}, UiInk::Cyan);
	Ui.Pop();
	Ui.PopFade();
}

/** The dial of the radio, for as long as it takes to read. */
void FUiHud::PaintStation(FUi& Ui)
{
	if (Station.IsEmpty() || StationAge > 4) return;
	const FUiText Style(EUiFace::Heavy, 20, UiInk::Cream);
	const float Width = FMath::Max(200.f, Ui.Measure(Station, Style) + 74);
	const float X = Ui.W - Edge - Width, Y = Ui.H - Edge - (bInCockpit ? 60 : 262);
	Ui.PushFade(FMath::Min(UiMath::Ramp(StationAge, 0, 0.15f), 1 - UiMath::Ramp(StationAge, 3.5f, 4)));
	Ui.Round(X, Y, Width, 46, 6, Ink(0x10181a, 0.9f));
	Ui.RoundFrame(X, Y, Width, 46, 6, 1.5f, Ink(0xc9b27a, 0.6f));
	Ui.Image(TEXT("icon_mark_music"), X + 13, Y + 11, 24, 24, UiInk::Gold);
	Ui.Text(X + 50, Y + 30, Station, Style);
	Ui.PopFade();
}

/** A slip in Ilie's hand: the fine, or the back of the register. */
void FUiHud::PaintReceipt(FUi& Ui)
{
	if (!Receipt || ReceiptAge > ReceiptFor) return;
	const float In = Ui.bReducedMotion ? 1 : UiMath::Land(ReceiptAge / 0.45f);
	const float Out = UiMath::EaseInOut(UiMath::Ramp(ReceiptAge, ReceiptFor - 0.45f, ReceiptFor));
	constexpr float Width = 410;
	FString Number = UiJson::Str(Receipt, TEXT("id"));
	// Some offices print the "NR." themselves.
	if (Number.Len() && FChar::IsDigit(Number[0])) Number = TEXT("Nr. ") + Number;
	const FString Copy1 = UiJson::Str(Receipt, TEXT("copy")), English = UiJson::Str(Receipt, TEXT("english"));
	const FUiText Body = Typed(19).Spaced(1.32f), Small = Copy(17, Fade(UiInk::Print, 0.75f)).Spaced(1.3f);
	const float Main = Ui.Block(0, 0, Width - 64, Copy1, Body, false);
	const bool bEnglish = UAusteritySettings::Read(Stage).bEnglish && !English.IsEmpty();
	const float Under = bEnglish ? Ui.Block(0, 0, Width - 64, English, Small, false) + 10 : 0;
	const float Height = 178 + Main + Under + 92;
	Ui.PushFade(1 - Out);
	Ui.Push(Ui.W - Edge - Width / 2 - 20, Ui.H * 0.5f + (Ui.bReducedMotion ? 0 : (1 - In) * 420 + Out * 160), Ui.bReducedMotion ? 0 : 2.2f - (1 - In) * 8);
	Ui.Push(-Width / 2, -Height / 2);
	Sheet(Ui, 0, 0, Width, Height, 21);
	Ui.Image(TEXT("barcode"), Width - 122, 22, 90, 30, Ink(0x182f36, 0.7f));
	Ui.Text(32, 43, Upper(UiJson::Str(Receipt, TEXT("office"))), Caps(13));
	Rule(Ui, 32, 62, Width - 64, UiInk::PrintRed, 1.6f);
	Ui.Text(32, 88, Number, Typed(17, Fade(UiInk::Print, 0.7f)));
	Ui.Fit(32, 138, Width - 64, Upper(UiJson::Str(Receipt, TEXT("name"))), Head(44));
	Ui.Block(32, 160, Width - 64, Copy1, Body);
	if (bEnglish) Ui.Block(32, 170 + Main, Width - 64, English, Small);
	Stamp(Ui, Width - 130, Height - 52, UiJson::Str(Receipt, TEXT("stamp")), 30, -7, ReceiptAge - 0.75f);
	Ui.Pop();
	Ui.Pop();
	Ui.PopFade();
}
