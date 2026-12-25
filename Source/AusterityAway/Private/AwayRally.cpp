// Four stages of the A.C.R. against the clock, with somebody reading the road.
#include "AwayBoard.h"
#include "AwayKit.h"
#include "AwayMountain.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

namespace
{
	/** The club's own 1310. */
	constexpr int32 ClubCar = 30;
	constexpr double Lane = 3.18;
	struct FStage { const TCHAR *Name, *About; double Gold, Silver; };
	const FStage Stages[AUS_COURSE_COUNT] = { { TEXT("Pe baraj"), TEXT("Pines & the dam"), 64, 84 }, { TEXT("Tunelul Capra"), TEXT("The climb to Bâlea"), 143, 195 },
		{ TEXT("Patru ace"), TEXT("All four hairpins"), 155, 204 }, { TEXT("Transfăgărășan"), TEXT("Full rally to Cârțișoara"), 408, 548 } };
	struct FCall { const TCHAR *Cue, *Text, *English; };
	const FCall Calls[] = { { TEXT("passLeftShort"), TEXT("Stânga scurtă."), TEXT("Short left.") }, { TEXT("passRightShort"), TEXT("Dreapta scurtă."), TEXT("Short right.") },
		{ TEXT("passLeftLong"), TEXT("Stânga lungă."), TEXT("Long left.") }, { TEXT("passRising"), TEXT("Urcăm, stânga lungă."), TEXT("Uphill, long left.") },
		{ TEXT("passRightCloses"), TEXT("Dreapta se închide."), TEXT("Right, tightens.") }, { TEXT("passDam"), TEXT("Pe baraj, stânga largă."), TEXT("Over the dam, wide left.") },
		{ TEXT("passRightOpen"), TEXT("Dreapta largă."), TEXT("Wide right.") }, { TEXT("passLeftTight"), TEXT("Stânga strânsă."), TEXT("Tight left.") },
		{ TEXT("passRightLong"), TEXT("Dreapta lungă."), TEXT("Long right.") }, { TEXT("passRightTight"), TEXT("Dreapta strânsă."), TEXT("Tight right.") },
		{ TEXT("passLeftCloses"), TEXT("Stânga se închide."), TEXT("Left, tightens.") }, { TEXT("passLongOpen"), TEXT("Dreapta lungă, se deschide."), TEXT("Long right, opens.") },
		{ TEXT("passLeftOpen"), TEXT("Stânga largă."), TEXT("Wide left.") }, { TEXT("passTunnel"), TEXT("Urmează tunelul."), TEXT("Tunnel ahead.") },
		{ TEXT("passPortal"), TEXT("La ieșire, la dreapta."), TEXT("Right at the portal.") }, { TEXT("passSummit"), TEXT("Bâlea Lac. Drept înainte."), TEXT("Bâlea Lake. Straight on.") },
		{ TEXT("passDownhill"), TEXT("Coborâre, dreapta ușor."), TEXT("Downhill, easy right.") }, { TEXT("passBrakeLeft"), TEXT("Frână, ac de păr la stânga."), TEXT("Brake, hairpin left.") },
		{ TEXT("passBrakeRight"), TEXT("Frână, ac de păr la dreapta."), TEXT("Brake, hairpin right.") }, { TEXT("passKeepLeft"), TEXT("Ac de păr la stânga."), TEXT("Hairpin left.") },
		{ TEXT("passKeepRight"), TEXT("Ac de păr la dreapta."), TEXT("Hairpin right.") }, { TEXT("passLeftEasy"), TEXT("Stânga ușor."), TEXT("Easy left.") },
		{ TEXT("passRightEasy"), TEXT("Dreapta ușor."), TEXT("Easy right.") }, { TEXT("passLower"), TEXT("Bâlea Cascadă."), TEXT("Bâlea Falls.") },
		{ TEXT("passVillage"), TEXT("Prin sat, drept înainte."), TEXT("Through the village, straight on.") }, { TEXT("passFinish"), TEXT("Linia de sosire!"), TEXT("The finish line!") } };

	uint32 Total(const uint32* Tape, uint32 Sectors) { return Sectors ? Tape[Sectors - 1] : 0; }
	uint32 Sectors(uint32 Course)
	{
		AusPassState Pass;
		return aus_pass_begin(Course, &Pass) == AUS_OK ? Pass.sectors : 0;
	}
}

void AAusterityMountain::Raids(FAwayForm& To, uint32 Course)
{
	const FStage& Stage = Stages[Course];
	AusPassState Pass;
	aus_pass_begin(Course, &Pass);
	const uint32 Best = Total(Book->Tapes[Course], Sectors(Course));
	To.Row(Stage.Name, FString::Printf(TEXT("%.2f km · %s"), (Pass.end - Pass.start) / 1000, Stage.About), Best ? AwayDesk::Clock(Best) : TEXT("Aur ") + AwayDesk::Clock(uint32(Stage.Gold * 100)), [this, Course] { StartRace(Course); });
}

void AAusterityMountain::StartRace(uint32 Course)
{
	UAusterityState* State = UAusterityState::Get(this);
	if (State->Stars()) return Desk->Reply(TEXT("Lose the Miliția first."));
	FAusteritySimPass Next(Course);
	const FTransform Bay = Road(Next.State.start, Lane);
	AActor* Car = Club.Get();
	const bool bInIt = Car && State->PlayerVehicle.Get() == Car;
	if (Car && !bInIt)
	{
		Car->Destroy();
		Car = nullptr;
	}
	if (bInIt)
	{
		Car->SetActorLocationAndRotation(Bay.GetLocation() + FVector(0, 0, 12), Bay.GetRotation(), false, nullptr, ETeleportType::ResetPhysics);
		if (IAusterityVehicle* Wheels = Cast<IAusterityVehicle>(Car)) Wheels->Repair(100);
	}
	else
	{
		Car = AwayDesk::Car(GetWorld(), ClubCar, Bay.GetLocation() + FVector(0, 0, 4), Bay.Rotator().Yaw);
		if (!Car) return Desk->Reply(TEXT("The club car is not ready."));
		Club = Car;
	}
	Desk->Close();
	Take(ETool::None);
	if (!bInIt)
		if (IAusterityPlayerBody* Body = Cast<IAusterityPlayerBody>(State->PlayerOnFoot.Get())) Body->PlaceInVehicle(Car);
	if (IAusterityVehicle* Wheels = Cast<IAusterityVehicle>(Car)) Wheels->SetEngine(true);
	if (APlayerController* Player = GetWorld()->GetFirstPlayerController()) Player->SetControlRotation(FRotator(-9, Bay.Rotator().Yaw, 0));
	FMemory::Memcpy(Next.State.best, Book->Tapes[Course], sizeof(Next.State.best));
	Race = Next;
	LastNote = MAX_uint32;
	Said = 4;
	LastSplit = 0;
	State->bPlayerLocked = true;
	AwayKit::Fade(this, 1, 0, 0.7f);
	SetGates();
}

void AAusterityMountain::SetGates()
{
	static const TCHAR* const Shapes[] = { TEXT("/Game/Away/Mountain/rally_start.rally_start"), TEXT("/Game/Away/Mountain/rally_finish.rally_finish"), TEXT("/Game/Away/Mountain/rally_post.rally_post"), TEXT("/Game/Away/Mountain/rally_post.rally_post") };
	if (Gates.IsEmpty())
		for (const TCHAR* Shape : Shapes) Gates.Add(AwayKit::Mesh(*this, RootComponent, Shape));
	for (UStaticMeshComponent* Gate : Gates) Gate->SetVisibility(false);
	if (!Race) return;
	const AusPassState& Run = Race->State;
	const double Long = (Run.end - Run.start) / Run.sectors;
	const double At[] = { Run.start + 6, Run.end, Run.next, Run.next + Long };
	for (int32 I = 0; I < 4; I++)
	{
		if (I >= 2 && At[I] > Run.end - 1) continue;
		Gates[I]->SetWorldTransform(Road(At[I], 0));
		Gates[I]->SetVisibility(true);
	}
}

void AAusterityMountain::Drive(float Dt)
{
	if (!Race) return;
	UAusterityState* State = UAusterityState::Get(this);
	AActor* Car = Club.Get();
	AusPassState& Run = Race->State;
	const bool bHeld = Run.countdown > 0;
	if (!Car || State->PlayerVehicle.Get() != Car || State->Stars()) return Retire(TEXT("A.C.R.   /   Stage abandoned"));
	const FVector Here = Car->GetActorLocation();
	const Away::Spot Spot = Land.Nearest(Ref(Here));
	const double Speed = Car->GetVelocity().Size() / 100;
	for (int32 Left = FMath::Max(1, FMath::RoundToInt32(Dt * AUS_RULES_HZ)), Of = Left; Left > 0; Left--)
	{
		for (const AusEvent& Event : Race->Step(Spot.s, Spot.distance, Dt / Of))
		{
			if (Event.kind != AUS_EV_PASS) continue;
			switch (uint32(Event.a))
			{
			case AUS_PASS_GO:
				State->bPlayerLocked = false;
				AwayKit::Cue(this, TEXT("whistle"));
				break;
			case AUS_PASS_SPLIT:
				AwayKit::Cue(this, TEXT("ping"));
				if (Event.value) AwayKit::Toast(this, FString::Printf(TEXT("Sector %d   /   %s%.2f s"), Event.b + 1, Event.value > 0 ? TEXT("+") : TEXT("−"), FMath::Abs(Event.value) / 100), 2.6f);
				SetGates();
				break;
			case AUS_PASS_WRONG: AwayKit::Toast(this, TEXT("Wrong way   /   Turn round, or T for the road"), 2.4f); break;
			case AUS_PASS_FINISH: return Finish(Event.b, int32(Event.value));
			default: break;
			}
		}
	}
	if (bHeld)
	{
		const int32 Count = FMath::CeilToInt32(Run.countdown);
		static const TCHAR* const Cues[] = { TEXT("passOne"), TEXT("passTwo"), TEXT("passThree") };
		static const TCHAR* const Words[] = { TEXT("Unu!"), TEXT("Doi!"), TEXT("Trei!") };
		static const TCHAR* const English[] = { TEXT("One!"), TEXT("Two!"), TEXT("Three!") };
		if (Count < Said && Count >= 1 && Count <= 3) AwayKit::Say(this, Cues[Count - 1], TEXT("Copilot"), Words[Count - 1], English[Count - 1], 70);
		Said = Count;
	}
	const AusPaceNote Note = Race->Note(Speed);
	FAwayBoard Board;
	if (Note.present && Note.voice < UE_ARRAY_COUNT(Calls))
	{
		const FCall& Call = Calls[Note.voice];
		if (Note.number != LastNote)
		{
			LastNote = Note.number;
			AwayKit::Say(this, Call.Cue, TEXT("Copilot"), Call.Text, Call.English, 65);
		}
		Board.Bend = Note.turn == AUS_TURN_STRAIGHT ? TEXT("straight") : Note.bend == AUS_BEND_HAIRPIN ? TEXT("hairpin") : Note.bend == AUS_BEND_TIGHT ? TEXT("tight") : TEXT("right");
		Board.bLeft = Note.turn == AUS_TURN_LEFT;
		Board.Said = Call.Text;
		Board.English = Call.English;
		Board.Metres = FMath::RoundToInt32(Note.distance);
	}
	const FStage& Stage = Stages[Run.course];
	const uint32 Best = Total(Book->Tapes[Run.course], Run.sectors);
	Board.Badge = TEXT("ACR");
	Board.Colour = FLinearColor(0.5f, 0.03f, 0.02f);
	Board.Over = FString::Printf(TEXT("%s   /   %u of %u"), Stage.Name, FMath::Min(Run.done + 1, Run.sectors), Run.sectors);
	Board.Count = bHeld ? FMath::CeilToInt32(Run.countdown) : Run.seconds < 0.88 ? 0 : -1;
	Board.Title = AwayDesk::Clock(uint32((Run.seconds + Run.penalty) * 100));
	Board.Right = TEXT("Aur ") + AwayDesk::Clock(uint32(Stage.Gold * 100));
	Board.RightUnder = Best ? TEXT("Best ") + AwayDesk::Clock(Best) : FString::Printf(TEXT("%d km/h"), FMath::RoundToInt32(Speed * 3.6));
	Board.Progress = float(FMath::Clamp((Run.s - Run.start) / (Run.end - Run.start), 0.0, 1.0));
	Board.Hint = Run.wrong ? TEXT("Turn round   ·   T  Back on the road, +5 s") : Run.seconds < 9 && Board.Bend.IsEmpty() ? TEXT("T  Back on the road, +5 s   ·   X  Retire") : TEXT("");
	AwayBoard::Show(this, Board);
}

void AAusterityMountain::Recover()
{
	AActor* Car = Club.Get();
	if (!Race || !Car || Race->State.countdown > 0) return;
	Race->BackToRoad();
	const FTransform Back = Road(Race->State.s, Lane);
	Car->SetActorLocationAndRotation(Back.GetLocation() + FVector(0, 0, 12), Back.GetRotation(), false, nullptr, ETeleportType::ResetPhysics);
	if (APlayerController* Player = GetWorld()->GetFirstPlayerController()) Player->SetControlRotation(FRotator(-9, Back.Rotator().Yaw, 0));
	AwayKit::Toast(this, TEXT("Back on the road   /   +5 s"), 2.4f);
	AwayKit::Cue(this, TEXT("door"));
}

void AAusterityMountain::Retire(const TCHAR* Why)
{
	if (!Race) return;
	Race.Reset();
	UAusterityState::Get(this)->bPlayerLocked = false;
	Excused = Clock + 6;
	AwayBoard::Hide(this);
	SetGates();
	if (Why) AwayKit::Toast(this, Why, 3);
}

void AAusterityMountain::Finish(uint32 Medal, int32 Lei)
{
	const AusPassState Run = Race->State;
	const uint32 Was = Total(Book->Tapes[Run.course], Run.sectors), Time = Total(Run.tape, Run.sectors);
	const bool bBetter = Race->IsBetter();
	Retire(nullptr);
	if (bBetter) FMemory::Memcpy(Book->Tapes[Run.course], Run.tape, sizeof(Run.tape));
	const FStage& Stage = Stages[Run.course];
	const int32 Paid = Book->Act(this, AUS_TRIP_RALLY, Lei, 0, *FString::Printf(TEXT("A.C.R. · %s"), Stage.Name)) ? Book->LastPay : 0;
	Book->Keep(this);
	AwayKit::Cue(this, TEXT("win"));
	Report(TEXT("stageDriver"));
	if (Run.course == AUS_COURSE_FULL) Report(TEXT("passDriver"));
	int32 Golds = 0;
	for (uint32 I = 0; I < AUS_COURSE_COUNT; I++)
		if (const uint32 Best = Total(Book->Tapes[I], Sectors(I)); Best && Best <= Stages[I].Gold * 100) Golds++;
	if (Golds) Report(TEXT("raceGold"), Golds);
	static const TCHAR* const Medals[] = { TEXT(""), TEXT("Bronz"), TEXT("Argint"), TEXT("Aur") };
	FAwayForm Card;
	Card.Page = TEXT("rallyResults");
	Card.Issuer = TEXT("Automobil Clubul Român · Clasament");
	Card.Title = Stage.Name;
	Card.Stamp = Medals[FMath::Min(Medal, 3u)];
	Card.Text = FString::Printf(TEXT("%s · %s · +%d lei%s Gold at %s."), *AwayDesk::Clock(Time), bBetter ? TEXT("Personal best") : *(TEXT("Best ") + AwayDesk::Clock(Was)), Paid,
		Run.penalty > 0 ? *FString::Printf(TEXT(" · %.0f s recovery included."), Run.penalty) : TEXT("."), *AwayDesk::Clock(uint32(Stage.Gold * 100)));
	Card.Row(TEXT("Drum bun!"), TEXT("Stay here with the car"), FString(), [this] { Desk->Close(); });
	if (Run.course + 1 < AUS_COURSE_COUNT) Raids(Card, Run.course + 1);
	Raids(Card, Run.course);
	Desk->Show(MoveTemp(Card));
}
