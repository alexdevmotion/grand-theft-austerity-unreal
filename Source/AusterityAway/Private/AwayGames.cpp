// Volleyball on the sand, three diagrams on the giant board and half a minute at Disco Ring.
#include "AwayBoard.h"
#include "AwayCoast.h"
#include "AwayKit.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundBase.h"

namespace
{
	/** From a townsperson's middle to the feet, cm. */
	constexpr double Tall = 90;
}

/** His body does what the game says until GiveBack. */
void AAusterityCoast::Lend(ACharacter& Body, const TCHAR* What)
{
	Body.GetCharacterMovement()->StopMovementImmediately();
	Body.GetCharacterMovement()->DisableMovement();
	Body.GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	UAusterityEvents::Send(this, TEXT("player.hands"), What, 1, FVector::ZeroVector, this);
}

void AAusterityCoast::GiveBack(ACharacter& Body, const FVector& Ground, float Yaw)
{
	UAusterityEvents::Send(this, TEXT("player.hands"), NAME_None, 0);
	Body.GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Body.GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	Body.GetCharacterMovement()->Velocity = FVector::ZeroVector;
	FVector At = Ground;
	At.Z = AwayKit::Ground(*GetWorld(), Ground, Ground.Z, 200, 400);
	AwayKit::Place(this, At, Yaw);
}

// ---- Volleyball ----

void AAusterityCoast::Serve()
{
	ACharacter* Body = AwayKit::Walker(this);
	if (!Body) return;
	Desk->Close();
	Shore = AwayKit::Feet(*Body);
	ShoreYaw = Body->GetActorRotation().Yaw;
	Match.Emplace();
	FMemory::Memzero(Stroke);
	Lend(*Body, TEXT("volley"));
	for (int32 I = 1; I < 4; I++)
	{
		if (!Team[I]) Team[I] = AwayKit::Person(GetWorld(), Mates[I], TEXT("Stand"), OnCourt(Match->State.player_x[I], Match->State.player_y[I]), I < 2 ? 0 : 180);
	}
	if (APlayerController* Player = GetWorld()->GetFirstPlayerController()) Player->SetControlRotation(FRotator(-11, 0, 0));
	AwayKit::Cue(this, TEXT("whistle"));
	AwayKit::Toast(this, TEXT("J   Serve and dig   ·   V   Spike Dana’s set   ·   X   Leave"), 4);
}

void AAusterityCoast::Hear(const FAusteritySimEvents& Events)
{
	for (const AusEvent& Event : Events)
	{
		if (Event.kind != AUS_EV_VOLLEY || !Match) continue;
		const FVector At = OnCourt(Match->State.ball[0], Match->State.ball[1], Match->State.ball[2]);
		switch (uint32(Event.a))
		{
		case AUS_VOLLEY_SERVE: AwayKit::Action(this, TEXT("serveBall"), 0.8f, At); break;
		case AUS_VOLLEY_SET: AwayKit::Action(this, TEXT("setBall"), 0.7f, At); break;
		case AUS_VOLLEY_SPIKE: AwayKit::Action(this, TEXT("spikeBall"), 1, At); break;
		case AUS_VOLLEY_POINT:
			AwayKit::Action(this, TEXT("sandBall"), 0.8f, At);
			AwayKit::Action(this, TEXT("beachPoint"), Event.b ? 1 : 0.5f, At);
			Beat = Event.b ? TEXT("Point for Ilie & Dana!") : TEXT("Point for Mircea & Ana");
			BeatUntil = Clock + 1.5;
			break;
		case AUS_VOLLEY_READY:
			Beat = Event.value > 0.85 ? TEXT("Perfect!") : uint32(Event.b) == AUS_STROKE_SPIKE ? TEXT("Spike!") : TEXT("Up!");
			BeatUntil = Clock + 0.6;
			break;
		case AUS_VOLLEY_WAIT:
			Beat = TEXT("Wait for green");
			BeatUntil = Clock + 0.45;
			break;
		default: break;
		}
	}
}

void AAusterityCoast::Play(float Dt)
{
	ACharacter* Body = AwayKit::Walker(this);
	const IAusterityPerson* Person = Cast<IAusterityPerson>(Body);
	if (!Body || (Person && Person->IsDown())) return Whistle();
	// Pushed towards the net he walks to it, whichever way he looks.
	Hear(Match->Step(FMath::Abs(Stick.X) > 0.2 ? Stick.X : 0, FMath::Abs(Stick.Y) > 0.2 ? Stick.Y : 0, Dt));
	const AusVolleyState& Now = Match->State;
	for (int32 I = 0; I < 4; I++)
	{
		AActor* Mate = I ? Team[I].Get() : Body;
		if (!Mate) continue;
		const FVector Feet = OnCourt(Now.player_x[I], Now.player_y[I]);
		const double Jump = Now.player_jump[I] * 100;
		// Everybody faces the net, and the ball when it is theirs.
		const FVector Eye = OnCourt(Now.ball[0], Now.ball[1]) - Feet;
		const float Net = I < 2 ? 0 : 180, Turn = FMath::Clamp(FMath::FindDeltaAngleDegrees(Net, float(Eye.Rotation().Yaw)), -50.f, 50.f);
		const FRotator Facing(0, Net + (Eye.Size2D() > 60 ? Turn : 0), 0);
		const FVector Was = Mate->GetActorLocation();
		if (I == 0)
		{
			const FVector Next = Feet + FVector(0, 0, Jump + Body->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2);
			Body->SetActorLocationAndRotation(Next, Facing, false, nullptr, ETeleportType::TeleportPhysics);
			Body->GetCharacterMovement()->Velocity = ((Next - Was) * FVector(1, 1, 0) / FMath::Max(Dt, 0.004f)).GetClampedToMaxSize(800);
		}
		else
		{
			// A townsperson moves the legs for an errand. The place is the rules' own.
			const FVector Next(Feet.X, Feet.Y, Was.Z), Way = (Next - Was) * FVector(1, 1, 0);
			if (Now.player_speed[I] > 0.4 && !Way.IsNearlyZero(0.1))
				if (IAusterityPerson* Walks = Cast<IAusterityPerson>(Mate)) Walks->WalkTo(Next + Way.GetSafeNormal() * Now.player_speed[I] * 60, Now.player_speed[I] > 1.8);
			Mate->SetActorLocationAndRotation(Next, Facing, false, nullptr, ETeleportType::TeleportPhysics);
			if (USkeletalMeshComponent* Look = AwayKit::Seen(*Mate)) Look->SetRelativeLocation(FVector(0, 0, Jump - Tall));
		}
		if (Stroke[I] == Now.player_stroke[I]) continue;
		Stroke[I] = Now.player_stroke[I];
		if (IAusterityPerson* Actor = Cast<IAusterityPerson>(Mate))
			switch (Stroke[I])
			{
			case AUS_STROKE_SERVE:
			case AUS_STROKE_SPIKE: Actor->PlayGesture(TEXT("overhand"), 0.8f); break;
			case AUS_STROKE_SWING: Actor->PlayGesture(TEXT("cheer"), 0.55f); break;
			case AUS_STROKE_DIG: Actor->PlayGesture(TEXT("push"), 0.6f); break;
			default: break;
			}
	}
	Ball->SetVisibility(true);
	Ball->SetWorldLocationAndRotation(OnCourt(Now.ball[0], Now.ball[1], Now.ball[2]), FRotator(Clock * 350, Clock * 181, 74));
	const bool bMine = Now.flying && Now.to == 0 && !Now.waiting;
	const FVector Spot = OnCourt(Now.mark_x, Now.mark_y, 0.06);
	Mark->SetVisibility(bMine);
	Ring->SetVisibility(bMine);
	if (bMine)
	{
		Mark->SetWorldLocationAndRotation(Spot, FRotator::ZeroRotator);
		Mark->SetWorldScale3D(FVector(0.8));
		Ring->SetWorldLocationAndRotation(Spot + FVector(0, 0, 1), FRotator::ZeroRotator);
		Ring->SetWorldScale3D(FVector(0.86 + 0.54 * FMath::Clamp(Now.left / FMath::Max(0.1, Now.window), 0.0, 1.8)));
		if (Glow) Glow->SetVectorParameterValue(TEXT("Colour"), Now.green ? FLinearColor(0.45f, 1, 0.03f) : FLinearColor(1, 0.2f, 0.02f));
	}
	FAwayBoard Strip;
	Strip.Badge = TEXT("V");
	Strip.Colour = FLinearColor(0.02f, 0.2f, 0.32f);
	Strip.Over = TEXT("Cupa B.T.T.   /   2 × 2");
	Strip.Title = FString::Printf(TEXT("Ilie & Dana  %u – %u  Ana & Mircea"), Now.ours, Now.theirs);
	const bool bSaid = Clock < BeatUntil;
	Strip.Hint = bSaid ? Beat : Now.waiting ? Now.server ? TEXT("Mircea serves") : Now.serving ? TEXT("Serving…") : TEXT("J   Serve")
		: bMine ? Now.green ? Now.stroke == AUS_STROKE_SPIKE ? TEXT("V   Spike!") : TEXT("J   Dig!") : Now.stroke == AUS_STROKE_SPIKE ? TEXT("Dana sets for you") : TEXT("Your ball") : Now.to == 1 ? TEXT("Dana’s ball") : TEXT("Get ready");
	AwayBoard::Show(this, Strip);
	if (!Now.done) return;
	const bool bWon = Now.ours > Now.theirs, bFirst = bWon && !Book->Trip().volley_wins;
	const FString Score = FString::Printf(TEXT("%u – %u"), Now.ours, Now.theirs), Count = FString::Printf(TEXT("%u rallies · %u spikes · %u digs. "), Now.rallies, Now.spikes, Now.digs);
	Whistle();
	if (bWon)
	{
		Book->Act(this, AUS_TRIP_VOLLEY, 0, 0, TEXT("Volei pe plajă"));
		Report(TEXT("doubles"));
	}
	Done(TEXT("beach"), bWon ? TEXT("Cupa e a noastră!") : TEXT("Mai încercăm?"), Count + (bFirst ? TEXT("First victory   +45 lei") : bWon ? TEXT("The beach is yours.") : TEXT("Try V when Dana sets the ball.")), Score, bWon);
}

void AAusterityCoast::Whistle()
{
	if (!Match) return;
	Match.Reset();
	for (UStaticMeshComponent* Part : { Mark.Get(), Ring.Get() }) Part->SetVisibility(false);
	Ball->SetWorldLocation(OnCourt(2.6, 1.4, 0.11));
	AwayBoard::Hide(this);
	for (const TObjectPtr<AActor>& One : Team)
		if (USkeletalMeshComponent* Look = One ? AwayKit::Seen(*One) : nullptr) Look->SetRelativeLocation(FVector(0, 0, -Tall));
	if (ACharacter* Body = AwayKit::Walker(this)) GiveBack(*Body, Shore, ShoreYaw);
}

// ---- Chess ----

void AAusterityCoast::ShowBoard()
{
	if (!Study) return;
	const AusChessState& Now = Study->State;
	static const TCHAR* const Titles[] = { TEXT("Last rank"), TEXT("The knight’s reach"), TEXT("The last train") };
	static const TCHAR* const Notes[] = { TEXT("The three pawns block every escape down the board."), TEXT("Your knight protects two squares next to their king."), TEXT("Pin the king to the edge, then use your own king for cover.") };
	static const TCHAR* const Kinds[] = { TEXT(""), TEXT("p"), TEXT("n"), TEXT("b"), TEXT("r"), TEXT("q"), TEXT("k") };
	const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>(), Print = MakeShared<FJsonObject>();
	Out->SetStringField(TEXT("issuer"), TEXT("Șah în aer liber · Alb la mutare"));
	Out->SetStringField(TEXT("title"), TEXT("Șah pe malul lacului"));
	Out->SetStringField(TEXT("titleEnglish"), Titles[FMath::Min(Now.study, 2u)]);
	Out->SetStringField(TEXT("text"), FString::Printf(TEXT("Mate in %u."), Now.left));
	Out->SetStringField(TEXT("english"), Now.hint_to >= 0 ? Notes[FMath::Min(Now.study, 2u)] : TEXT(""));
	Out->SetStringField(TEXT("message"), Now.won ? TEXT("Șah mat!") : Beat);
	Out->SetStringField(TEXT("messageTone"), Now.won ? TEXT("good") : Beat.IsEmpty() ? TEXT("") : Now.retry ? TEXT("bad") : TEXT("good"));
	Out->SetBoolField(TEXT("cancel"), true);
	const auto Number = [](const TSharedRef<FJsonObject>& To, const TCHAR* Name, double Value) { To->SetNumberField(Name, Value); };
	Number(Print, TEXT("study"), Now.study);
	Number(Print, TEXT("studies"), AUS_CHESS_STUDIES);
	Number(Print, TEXT("movesLeft"), Now.left);
	Number(Print, TEXT("cursor"), Now.cursor);
	Number(Print, TEXT("selected"), Now.selected);
	TArray<TSharedPtr<FJsonValue>> Men, Targets;
	for (int32 I = 0; I < int32(AUS_CHESS_MEN); I++)
	{
		if (Now.man[I] == AUS_MAN_NONE || Now.man[I] > AUS_MAN_KING) continue;
		const TSharedRef<FJsonObject> Man = MakeShared<FJsonObject>();
		Number(Man, TEXT("id"), I);
		Man->SetStringField(TEXT("kind"), Kinds[Now.man[I]]);
		Man->SetBoolField(TEXT("white"), Now.white[I] != 0);
		Number(Man, TEXT("at"), Now.at[I]);
		Men.Add(MakeShared<FJsonValueObject>(Man));
	}
	const uint64 Moves = Study->Moves();
	for (int32 At = 0; At < 64; At++)
		if (Moves >> At & 1) Targets.Add(MakeShared<FJsonValueNumber>(At));
	Print->SetArrayField(TEXT("pieces"), Men);
	Print->SetArrayField(TEXT("targets"), Targets);
	const auto Pair = [&](const TCHAR* Name, int32 From, int32 To) {
		const TSharedRef<FJsonObject> Move = MakeShared<FJsonObject>();
		Number(Move, TEXT("from"), From);
		Number(Move, TEXT("to"), To);
		Print->SetObjectField(Name, Move);
	};
	Pair(TEXT("previous"), Now.slide_from, Now.slide_to);
	Pair(TEXT("hint"), Now.hint_from, Now.hint_to);
	Print->SetBoolField(TEXT("won"), Now.won != 0);
	Out->SetObjectField(TEXT("print"), Print);
	if (Board->IsOpen()) return Board->Update(Out);
	Beat.Reset();
	Board->Open(TEXT("chess"), Out, [this](const FJsonObject& Did) { Think(Did); }, [this] { Study.Reset(); });
}

void AAusterityCoast::Think(const FJsonObject& Did)
{
	if (!Study) return;
	const FString Act = Did.GetStringField(TEXT("act"));
	double X = 0, Y = 0;
	Beat.Reset();
	if (Act == TEXT("focus"))
	{
		Did.TryGetNumberField(TEXT("dx"), X);
		Did.TryGetNumberField(TEXT("dy"), Y);
		Study->Walk(int32(X), int32(Y));
	}
	else if (Act == TEXT("hint")) Study->Assist();
	else if (Act == TEXT("restart")) Study.Emplace(Study->State.study);
	else if (Act == TEXT("square"))
	{
		X = -1;
		Did.TryGetNumberField(TEXT("at"), X);
		for (const AusEvent& Event : Study->Select(int32(X)))
		{
			if (Event.kind != AUS_EV_CHESS) continue;
			if (uint32(Event.a) == AUS_CHESS_REFUSED) Beat = Study->State.selected < 0 ? TEXT("Select an ivory piece first.") : TEXT("That square is out of reach.");
			else if (uint32(Event.a) == AUS_CHESS_FAILED)
				Beat = Event.b == 0 ? TEXT("Stalemate. The king is not in check.") : Event.b == 1 ? TEXT("No forced mate here. Try a different line.") : Event.b == 2 ? TEXT("The king can escape.") : TEXT("Blue has an answer to that.");
			else if (uint32(Event.a) == AUS_CHESS_MOVE) Beat = Study->State.check ? TEXT("Check!") : TEXT("Blue to move.");
		}
	}
	AwayKit::Cue(this, TEXT("key"));
	ShowBoard();
}

// ---- Dance ----

void AAusterityCoast::ShowDance()
{
	if (!Dance)
	{
		Desk->Close();
		Dance.Emplace();
		Song = 0;
		Taps = 0;
		LastTap.Reset();
		LastTone.Reset();
		UAusterityEvents::Send(this, TEXT("life.dance"), TEXT("ring"), 1);
		// The steps are judged against the song, so it starts here and not in a bed that may be halfway through.
		if (USoundBase* Tune = LoadObject<USoundBase>(nullptr, TEXT("/Game/Audio/Cues/summer/summerRing.summerRing")))
			if (UAudioComponent* Played = UGameplayStatics::SpawnSound2D(this, Tune, 0.8f)) Played->ComponentTags.Add(TEXT("Dance"));
	}
	const AusDanceState& Now = Dance->State;
	const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>(), Print = MakeShared<FJsonObject>();
	Out->SetStringField(TEXT("issuer"), TEXT("Disco Ring · 128 BPM"));
	Out->SetStringField(TEXT("title"), TEXT("Ora de bronz"));
	Out->SetStringField(TEXT("titleEnglish"), TEXT("Bronze hour"));
	Out->SetBoolField(TEXT("cancel"), true);
	Print->SetStringField(TEXT("kind"), TEXT("dance"));
	Print->SetNumberField(TEXT("length"), AUS_DANCE_SECONDS);
	Print->SetNumberField(TEXT("window"), 0.213);
	Print->SetNumberField(TEXT("perfect"), 0.096);
	TArray<TSharedPtr<FJsonValue>> Lanes, Notes;
	for (const TCHAR* Arrow : { TEXT("←"), TEXT("↑"), TEXT("↓"), TEXT("→") })
	{
		const TSharedRef<FJsonObject> Lane = MakeShared<FJsonObject>();
		Lane->SetStringField(TEXT("label"), Arrow);
		Lanes.Add(MakeShared<FJsonValueObject>(Lane));
	}
	for (uint32 I = 0; I < AUS_DANCE_STEPS; I++)
	{
		AusNote Note = {};
		if (aus_dance_note(I, &Note) != AUS_OK) continue;
		const TSharedRef<FJsonObject> One = MakeShared<FJsonObject>();
		One->SetNumberField(TEXT("at"), Note.time);
		One->SetNumberField(TEXT("lane"), Note.lane);
		const uint32 Grade = Now.grades[I];
		One->SetNumberField(TEXT("grade"), !Grade ? 0 : Grade == 1 + AUS_NOTE_PERFECT ? 2 : Grade == 1 + AUS_NOTE_GOOD ? 1 : -1);
		Notes.Add(MakeShared<FJsonValueObject>(One));
	}
	Print->SetArrayField(TEXT("lanes"), Lanes);
	Print->SetArrayField(TEXT("notes"), Notes);
	Print->SetNumberField(TEXT("score"), Now.percent);
	Print->SetNumberField(TEXT("hits"), Now.good + Now.perfect);
	Print->SetNumberField(TEXT("total"), AUS_DANCE_STEPS);
	Print->SetNumberField(TEXT("streak"), Now.streak);
	const TSharedRef<FJsonObject> Last = MakeShared<FJsonObject>();
	Last->SetNumberField(TEXT("lane"), LastLane);
	Last->SetStringField(TEXT("text"), LastTap);
	Last->SetStringField(TEXT("tone"), LastTone);
	Last->SetNumberField(TEXT("seq"), Taps);
	Print->SetObjectField(TEXT("last"), Last);
	Out->SetObjectField(TEXT("print"), Print);
	if (Board->IsOpen()) return Board->Update(Out);
	Board->Open(TEXT("rhythm"), Out, [this](const FJsonObject& Did) {
		double Lane = 0;
		if (!Dance || Did.GetStringField(TEXT("act")) != TEXT("hit") || !Did.TryGetNumberField(TEXT("lane"), Lane)) return;
		LastLane = FMath::Clamp(int32(Lane), 0, 3);
		Dance->Step(Song);
		const uint32 Hits = Dance->State.good, Best = Dance->State.perfect, Errors = Dance->State.errors;
		Dance->Tap(uint32(LastLane));
		const AusDanceState& After = Dance->State;
		LastTap = After.perfect > Best ? TEXT("Perfect!") : After.good > Hits ? TEXT("On beat") : After.errors > Errors ? TEXT("Off beat") : TEXT("Warm-up");
		LastTone = After.perfect > Best || After.good > Hits ? TEXT("good") : After.errors > Errors ? TEXT("bad") : TEXT("");
		Taps++;
		ShowDance();
	}, [this] {
		Dance.Reset();
		UAusterityEvents::Send(this, TEXT("life.dance"), TEXT("ring"), 0);
		for (TObjectIterator<UAudioComponent> It; It; ++It)
			if (It->GetWorld() == GetWorld() && It->ComponentHasTag(TEXT("Dance"))) It->FadeOut(0.4f, 0);
	});
	// He dances where he stands, for as long as the music lasts.
	if (IAusterityPerson* Person = Cast<IAusterityPerson>(AwayKit::Walker(this))) Person->PlayGesture(TEXT("cheer"), AUS_DANCE_SECONDS);
}

void AAusterityCoast::Step(float Dt)
{
	if (Study)
	{
		if (!Board->IsOpen()) return Study.Reset();
		const AusChessState Was = Study->State;
		Study->Step(Dt);
		const AusChessState& Now = Study->State;
		if (Now.won && Now.slide_from < 0)
		{
			const uint32 Which = Now.study;
			const bool bFirst = !(Book->Trip().mates >> Which & 1);
			Board->Close();
			Study.Reset();
			if (Book->Act(this, AUS_TRIP_CHESS, Which, 0, TEXT("Șah pe plajă"))) Report(TEXT("checkmate"), FMath::CountBits64(uint64(Book->Trip().mates)));
			Done(TEXT("board"), TEXT("Șah mat!"), FString(TEXT("The diagram is solved.")) + (bFirst ? TEXT(" First solution   +12 lei") : TEXT("")), TEXT("Mat"), true);
			return;
		}
		if (Was.retry && !Now.retry) Beat.Reset();
		if (Was.slide_from != Now.slide_from || Was.retry != Now.retry || Was.reply_from != Now.reply_from)
		{
			if (Now.slide_from >= 0) AwayKit::Cue(this, TEXT("key"));
			ShowBoard();
		}
		return;
	}
	if (!Board->IsOpen()) return Dance.Reset();
	// The song does not wait for a slow frame.
	Song += GetWorld()->GetDeltaSeconds();
	uint32 Graded = 0, Before = 0;
	for (const uint32 Grade : Dance->State.grades) Before += Grade != 0;
	Dance->Step(Song);
	for (const uint32 Grade : Dance->State.grades) Graded += Grade != 0;
	Board->Dial(float(Song));
	if (!Dance->State.finished)
	{
		// A step that went by unanswered.
		if (Graded != Before)
		{
			LastTap = TEXT("Miss");
			LastTone = TEXT("bad");
			Taps++;
			ShowDance();
		}
		return;
	}
	const AusDanceState Now = Dance->State;
	const bool bWon = Now.percent >= 65, bPrize = bWon && Book->Trip().dance < 65;
	Board->Close();
	Dance.Reset();
	UAusterityEvents::Send(this, TEXT("life.dance"), TEXT("ring"), 0);
	Book->Act(this, AUS_TRIP_DANCE, int32(Now.percent), 0, TEXT("Disco Ring · concurs"));
	if (bWon) Report(TEXT("ringDance"));
	Done(TEXT("discoteca"), bWon ? TEXT("Regii ringului") : TEXT("Ora de bronz"), FString::Printf(TEXT("%u perfect · %u on beat · %u in a row. %s"), Now.perfect, Now.good, Now.best_streak,
		bPrize ? TEXT("First dance prize   +32 lei") : bWon ? TEXT("Keep dancing!") : TEXT("Reach 65% for the prize.")), FString::Printf(TEXT("%u%%"), Now.percent), bWon);
}
