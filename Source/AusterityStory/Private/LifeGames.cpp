#include "LifeGames.h"

#include "LifeData.h"
#include "StoryJson.h"

using namespace StoryJson;

// ---- Song and dance ----

FLifeRhythm::FLifeRhythm(bool bInDance) : bDance(bInDance)
{
	const TSharedPtr<FJsonObject> Song = Child(*FLifeData::Get().Root, bDance ? TEXT("dance") : TEXT("concert"));
	if (!Song) return;
	Length = Number(*Song, TEXT("length"));
	Window = Number(*Song, TEXT("window"), Window);
	Sharp = Number(*Song, TEXT("perfect"), Sharp);
	for (const TSharedPtr<FJsonObject>& Note : Children(*Song, TEXT("notes")))
		Notes.Add({ Number(*Note, TEXT("at")), FMath::Clamp(FMath::RoundToInt32(Number(*Note, TEXT("lane"))), 0, 3), 0 });
}

FString FLifeRhythm::Title() const { return bDance ? FString(TEXT("Disco Ring")) : String(*FLifeData::Get().Root, TEXT("concertTitle")); }

int32 FLifeRhythm::Score() const
{
	return Notes.IsEmpty() ? 0 : FMath::Max(0, FMath::RoundToInt32(100.0 * (Good + Perfect - 0.5 * Slips) / Notes.Num()));
}

FString FLifeRhythm::Rating() const
{
	const int32 N = Score();
	return N == 100 ? TEXT("Marele premiu") : N >= 85 ? TEXT("Premiul I") : N >= 65 ? TEXT("Premiul II") : N >= 45 ? TEXT("Premiul III") : TEXT("Repetiție");
}

int32 FLifeRhythm::Prize() const
{
	const int32 N = Score();
	return bDance || !IsDone() ? 0 : N == 100 ? 135 : N >= 85 ? 100 : N >= 65 ? 60 : N >= 45 ? 30 : 0;
}

void FLifeRhythm::Stamp(int32 Lane, const TCHAR* Text, const TCHAR* Tone)
{
	LastLane = Lane;
	LastText = Text;
	LastTone = Tone;
	Sequence++;
}

bool FLifeRhythm::Tick(double Seconds)
{
	Time = FMath::Min(Length, Time + Seconds);
	bool bChanged = false;
	for (FNote& Note : Notes)
	{
		if (Time - Note.At <= Window) break;
		if (Note.Grade) continue;
		Note.Grade = -1;
		Streak = 0;
		Stamp(Note.Lane, TEXT("Miss"), TEXT("bad"));
		bChanged = true;
	}
	return bChanged;
}

FName FLifeRhythm::Act(const FString& Verb, const FJsonObject& Action)
{
	if (Verb != TEXT("hit") || IsDone() || Notes.IsEmpty()) return NAME_None;
	const int32 Lane = FMath::RoundToInt32(Number(Action, TEXT("lane"), -1));
	if (Lane < 0 || Lane > 3) return NAME_None;
	if (Time < Notes[0].At - Window)
	{
		if (bDance) Stamp(Lane, TEXT("Warm-up"), TEXT(""));
		return NAME_None;
	}
	if (Time > Notes.Last().At + Window) return NAME_None;
	// The orchestra waits for the next note in order. On the ring any arrow of this lane near the beat counts.
	const int32 Next = Notes.IndexOfByPredicate([&](const FNote& Note) {
		return Note.Grade == 0 && (!bDance || (Note.Lane == Lane && FMath::Abs(Time - Note.At) <= Window));
	});
	if (Next < 0 || Notes[Next].Lane != Lane || Notes[Next].At - Time > Window)
	{
		Slips++;
		Streak = 0;
		Stamp(Lane, bDance ? TEXT("Off beat") : TEXT("Wrong key"), TEXT("bad"));
		return TEXT("partMiss");
	}
	const double Off = Time - Notes[Next].At;
	const bool bPerfect = FMath::Abs(Off) <= Sharp;
	Notes[Next].Grade = bPerfect ? 2 : 1;
	(bPerfect ? Perfect : Good)++;
	Best = FMath::Max(Best, ++Streak);
	Stamp(Lane, bPerfect ? TEXT("Perfect!") : bDance ? TEXT("On beat") : Off < 0 ? TEXT("Early") : TEXT("Late"), TEXT("good"));
	return TEXT("tune");
}

TSharedRef<FJsonObject> FLifeRhythm::Print() const
{
	FList Rows, Lanes;
	for (const FNote& Note : Notes) Rows.Add(Make({ { TEXT("at"), Note.At }, { TEXT("lane"), Note.Lane }, { TEXT("grade"), int32(Note.Grade) } }));
	for (const TCHAR* Label : { bDance ? TEXT("←") : TEXT("A"), bDance ? TEXT("↑") : TEXT("S"), bDance ? TEXT("↓") : TEXT("D"), bDance ? TEXT("→") : TEXT("Space") })
		Lanes.Add(Make({ { TEXT("label"), Label } }));
	return Make({ { TEXT("kind"), bDance ? TEXT("dance") : TEXT("concert") }, { TEXT("length"), Length }, { TEXT("window"), Window }, { TEXT("perfect"), Sharp },
		{ TEXT("lanes"), Lanes }, { TEXT("notes"), Rows }, { TEXT("score"), Score() }, { TEXT("hits"), Good + Perfect }, { TEXT("total"), Notes.Num() },
		{ TEXT("streak"), Streak }, { TEXT("last"), Make({ { TEXT("lane"), LastLane }, { TEXT("text"), LastText }, { TEXT("tone"), LastTone }, { TEXT("seq"), Sequence } }) } });
}

// ---- The typewriter ----

namespace
{
	TArray<TSharedPtr<FJsonObject>> Headlines() { return Children(*FLifeData::Get().Root, TEXT("headlines")); }

	FString Plain(const FString& Text)
	{
		FString Out = Text.ToUpper();
		const TCHAR* const Pairs[][2] = { { TEXT("Ă"), TEXT("A") }, { TEXT("Â"), TEXT("A") }, { TEXT("Î"), TEXT("I") }, { TEXT("Ș"), TEXT("S") }, { TEXT("Ț"), TEXT("T") } };
		for (const auto& Pair : Pairs) Out.ReplaceInline(Pair[0], Pair[1]);
		return Out;
	}
}

FString FLifePress::Word() const
{
	const TArray<TSharedPtr<FJsonObject>> Rows = Headlines();
	return Rows.IsValidIndex(Row) ? Plain(String(*Rows[Row], TEXT("word"))) : FString();
}

bool FLifePress::IsDone() const { return Row >= Headlines().Num(); }
double FLifePress::Dial() const { return Deadline > 0 ? FMath::Clamp(Deadline / Limit(), 0.0, 1.0) : 1; }

bool FLifePress::Tick(double Seconds)
{
	if (Deadline <= 0) return false;
	Elapsed += Seconds;
	Deadline -= Seconds;
	if (Deadline > 0) return false;
	Deadline = 0;
	Letters = 0;
	Message = TEXT("Censored. Retype this line.");
	bLastOk = false;
	Sequence++;
	return true;
}

FName FLifePress::Act(const FString& Verb, const FJsonObject& Action)
{
	const FString Key = String(Action, TEXT("key")).ToUpper();
	if (Verb != TEXT("type") || Key.Len() != 1 || Key[0] < 'A' || Key[0] > 'Z' || IsDone()) return NAME_None;
	const FString Wanted = Word();
	LastKey = Key;
	Sequence++;
	Message.Empty();
	bLastOk = Wanted.IsValidIndex(Letters) && Wanted[Letters] == Key[0];
	if (!bLastOk)
	{
		Strikes++;
		Message = TEXT("Wrong key");
		if (Deadline > 0) Deadline = FMath::Max(0.001, Deadline - 0.65);
		return TEXT("fail");
	}
	if (Deadline <= 0) Deadline = Limit();
	if (++Letters < Wanted.Len()) return TEXT("key");
	Letters = 0;
	Deadline = 0;
	Row++;
	return IsDone() ? TEXT("stamp") : TEXT("newline");
}

TSharedRef<FJsonObject> FLifePress::Print() const
{
	FList Lines;
	const TArray<TSharedPtr<FJsonObject>> Rows = Headlines();
	for (int32 I = 0; I < Rows.Num(); I++)
	{
		const FString Text = String(*Rows[I], TEXT("word"));
		Lines.Add(Make({ { TEXT("lie"), String(*Rows[I], TEXT("lie")) }, { TEXT("text"), String(*Rows[I], TEXT("text")) }, { TEXT("word"), Text },
			{ TEXT("typed"), I < Row ? Text.Len() : I == Row ? Letters : 0 }, { TEXT("done"), I < Row } }));
	}
	return Make({ { TEXT("row"), Row }, { TEXT("letters"), Letters }, { TEXT("strikes"), Strikes }, { TEXT("word"), Word() }, { TEXT("masthead"), TEXT("SCÂNTEIUȚA") },
		{ TEXT("motto"), TEXT("ORGAN NEAUTORIZAT AL SCĂRII B") }, { TEXT("headlines"), Lines },
		{ TEXT("last"), Make({ { TEXT("key"), LastKey }, { TEXT("ok"), bLastOk }, { TEXT("seq"), Sequence } }) } });
}

// ---- The junction box ----

namespace
{
	constexpr int32 Ends[] = { 3, 7, 11 };
	int32 Quarter(int32 Bits) { return ((Bits << 1) & 15) | (Bits >> 3); }
}

FLifeSwitchboard::FLifeSwitchboard(bool bSecond)
{
	// Two good installations spliced over one another, each wire then turned by hand.
	static constexpr int32 Tracks[2][12] = { { 6, 12, 6, 10, 13, 3, 11, 10, 3, 10, 10, 10 }, { 6, 10, 10, 10, 13, 6, 14, 10, 3, 9, 3, 10 } };
	static constexpr int32 Spins[2][12] = { { 1, 0, 3, 0, 0, 1, 2, 1, 0, 1, 0, 1 }, { 1, 3, 0, 3, 2, 2, 1, 1, 2, 1, 1, 0 } };
	for (int32 I = 0; I < 12; I++)
	{
		Masks[I] = Tracks[bSecond][I];
		for (int32 K = 0; K < Spins[bSecond][I]; K++) Masks[I] = Quarter(Masks[I]);
	}
	Flow();
}

/** Current runs through contacts that meet, from the left of the middle row. */
void FLifeSwitchboard::Flow()
{
	Live = 0;
	TArray<int32> Open;
	if (Masks[4] & 8) Open.Add(4);
	while (!Open.IsEmpty())
	{
		const int32 N = Open.Pop();
		if (Live >> N & 1) continue;
		Live |= 1 << N;
		const int32 M = Masks[N];
		if (M & 1 && N > 3 && Masks[N - 4] & 4) Open.Add(N - 4);
		if (M & 2 && N % 4 < 3 && Masks[N + 1] & 8) Open.Add(N + 1);
		if (M & 4 && N < 8 && Masks[N + 4] & 1) Open.Add(N + 4);
		if (M & 8 && N % 4 && Masks[N - 1] & 2) Open.Add(N - 1);
	}
	Bulbs = 0;
	for (int32 I = 0; I < 3; I++)
		if (Live >> Ends[I] & 1 && Masks[Ends[I]] & 2) Bulbs |= 1 << I;
}

FName FLifeSwitchboard::Act(const FString& Verb, const FJsonObject& Action)
{
	if (IsDone()) return NAME_None;
	if (Verb == TEXT("focus"))
	{
		const int32 X = FMath::RoundToInt32(Number(Action, TEXT("dx"))), Y = FMath::RoundToInt32(Number(Action, TEXT("dy")));
		Selected = 4 * ((Selected / 4 + 3 + FMath::Clamp(Y, -1, 1)) % 3) + (Selected % 4 + 4 + FMath::Clamp(X, -1, 1)) % 4;
		return TEXT("key");
	}
	const int32 Cell = FMath::RoundToInt32(Number(Action, TEXT("cell"), Selected));
	if (Verb != TEXT("turn") || Cell < 0 || Cell > 11) return NAME_None;
	Selected = Cell;
	Masks[Cell] = Quarter(Masks[Cell]);
	Moves++;
	const int32 Before = Lit();
	Flow();
	return Lit() > Before ? TEXT("ping") : TEXT("tune");
}

TSharedRef<FJsonObject> FLifeSwitchboard::Print() const
{
	FList Cells, Lamps;
	for (int32 I = 0; I < 12; I++) Cells.Add(Make({ { TEXT("mask"), Masks[I] }, { TEXT("live"), (Live >> I & 1) != 0 } }));
	const TCHAR* const Names[] = { TEXT("Lift"), TEXT("Bucătărie"), TEXT("TV") };
	for (int32 I = 0; I < 3; I++) Lamps.Add(Make({ { TEXT("label"), Names[I] }, { TEXT("lit"), (Bulbs >> I & 1) != 0 } }));
	return Make({ { TEXT("columns"), 4 }, { TEXT("rows"), 3 }, { TEXT("selected"), Selected }, { TEXT("moves"), Moves }, { TEXT("cells"), Cells }, { TEXT("bulbs"), Lamps } });
}

// ---- Chess ----

namespace
{
	FString Notation(int32 At) { return FString::Printf(TEXT("%c%d"), TCHAR('a' + At % 8), 1 + At / 8); }

	bool Threatens(const FLifeChess::FBoard& Board, const FLifeChess::FMan& Man, int32 At)
	{
		const int32 DX = At % 8 - Man.At % 8, DY = At / 8 - Man.At / 8, X = FMath::Abs(DX), Y = FMath::Abs(DY);
		if (!X && !Y) return false;
		if (Man.Kind == 'p') return X == 1 && DY == (Man.bWhite ? 1 : -1);
		if (Man.Kind == 'n') return X * Y == 2;
		if (Man.Kind == 'k') return FMath::Max(X, Y) == 1;
		if (X != Y && X && Y) return false;
		if ((Man.Kind == 'b' && X != Y) || (Man.Kind == 'r' && X == Y)) return false;
		const int32 Stride = FMath::Sign(DX) + 8 * FMath::Sign(DY);
		for (int32 I = Man.At + Stride; I != At; I += Stride)
			if (Board.ContainsByPredicate([I](const FLifeChess::FMan& Other) { return Other.At == I; })) return false;
		return true;
	}
}

int32 FLifeChess::Square(const FString& Name) { return Name.Len() < 2 ? 0 : Name[0] - 'a' + 8 * (Name[1] - '1'); }

FLifeChess::FBoard FLifeChess::Position(const FString& Layout)
{
	FBoard Out;
	TArray<FString> Pieces;
	Layout.ParseIntoArray(Pieces, TEXT(" "));
	for (const FString& Piece : Pieces)
		Out.Add({ Out.Num(), FChar::ToLower(Piece[0]), FChar::IsUpper(Piece[0]), Square(Piece.Mid(1)) });
	return Out;
}

bool FLifeChess::InCheck(const FBoard& Board, bool bWhite)
{
	const FMan* King = Board.FindByPredicate([bWhite](const FMan& Man) { return Man.Kind == 'k' && Man.bWhite == bWhite; });
	return King && Board.ContainsByPredicate([&](const FMan& Man) { return Man.bWhite != bWhite && Threatens(Board, Man, King->At); });
}

FLifeChess::FBoard FLifeChess::Moved(const FBoard& Board, FMove Move)
{
	FBoard Out;
	for (FMan Man : Board)
	{
		if (Man.At == Move.To) continue;
		if (Man.At == Move.From) Man.At = Move.To;
		Out.Add(Man);
	}
	return Out;
}

TArray<FLifeChess::FMove> FLifeChess::Legal(const FBoard& Board, bool bWhite)
{
	const auto On = [&Board](int32 At) { return Board.FindByPredicate([At](const FMan& Man) { return Man.At == At; }); };
	TArray<FMove> Out;
	for (const FMan& Man : Board)
	{
		if (Man.bWhite != bWhite) continue;
		for (int32 To = 0; To < 64; To++)
		{
			const FMan* Victim = On(To);
			if (Victim && (Victim->bWhite == bWhite || Victim->Kind == 'k')) continue;
			if (Man.Kind == 'p' && !Victim)
			{
				const int32 Step = bWhite ? 8 : -8;
				const bool bDouble = To == Man.At + Step * 2 && Man.At / 8 == (bWhite ? 1 : 6) && !On(Man.At + Step);
				if (To != Man.At + Step && !bDouble) continue;
			}
			else if (!Threatens(Board, Man, To)) continue;
			const FMove Move{ Man.At, To };
			if (!InCheck(Moved(Board, Move), bWhite)) Out.Add(Move);
		}
	}
	return Out;
}

bool FLifeChess::Forces(const FBoard& Board, FMove Move, int32 Limit)
{
	const FBoard After = Moved(Board, Move);
	const TArray<FMove> Replies = Legal(After, false);
	if (Replies.IsEmpty()) return InCheck(After, false);
	if (Limit <= 1) return false;
	for (const FMove& Reply : Replies)
	{
		const FBoard Next = Moved(After, Reply);
		if (!Legal(Next, true).ContainsByPredicate([&](FMove Again) { return Forces(Next, Again, Limit - 1); })) return false;
	}
	return true;
}

FLifeChess::FLifeChess(int32 InStudy) : Study(FMath::Clamp(InStudy, 0, 2)) { Restart(); }

FString FLifeChess::Title() const
{
	const TArray<TSharedPtr<FJsonObject>> Studies = Children(*FLifeData::Get().Root, TEXT("studies"));
	return Studies.IsValidIndex(Study) ? String(*Studies[Study], TEXT("title")) : FString();
}

void FLifeChess::Restart()
{
	const TArray<TSharedPtr<FJsonObject>> Studies = Children(*FLifeData::Get().Root, TEXT("studies"));
	if (!Studies.IsValidIndex(Study)) return;
	Board = Position(String(*Studies[Study], TEXT("layout")));
	Moves = FMath::RoundToInt32(Number(*Studies[Study], TEXT("moves"), 1));
	Cursor = Square(String(*Studies[Study], TEXT("focus")));
	Selected = -1;
	Played = 0;
	Previous = Hint = {};
	Answer.Reset();
	Wait = 0;
	bRetry = false;
}

bool FLifeChess::Tick(double Seconds)
{
	if (Wait <= 0) return false;
	if ((Wait -= Seconds) > 0) return false;
	if (bRetry)
	{
		const FString Said = Message;
		Restart();
		Message = Said;
		return true;
	}
	if (Answer)
	{
		Previous = *Answer;
		Board = Moved(Board, *Answer);
		Answer.Reset();
		Message = InCheck(Board, true) ? TEXT("Check. Protect your king.") : TEXT("Now finish the combination.");
		Wait = 0.41;
	}
	return true;
}

FName FLifeChess::Act(const FString& Verb, const FJsonObject& Action)
{
	if (Verb == TEXT("restart"))
	{
		if (bWon) return NAME_None;
		Message.Empty();
		Restart();
		return TEXT("key");
	}
	if (Wait > 0 || bWon) return NAME_None;
	if (Verb == TEXT("focus"))
	{
		const int32 X = FMath::RoundToInt32(Number(Action, TEXT("dx"))), Y = FMath::RoundToInt32(Number(Action, TEXT("dy")));
		Cursor = ((Cursor + FMath::Clamp(X, -1, 1) + 8) & 7) + 8 * ((Cursor / 8 + FMath::Clamp(Y, -1, 1) + 8) & 7);
		return TEXT("key");
	}
	if (Verb == TEXT("hint"))
	{
		for (const FMove& Move : Legal(Board, true))
			if (Forces(Board, Move, Moves - Played))
			{
				Hint = Move;
				Selected = Move.From;
				Cursor = Move.To;
				const TArray<TSharedPtr<FJsonObject>> Studies = Children(*FLifeData::Get().Root, TEXT("studies"));
				Message = Notation(Move.From) + TEXT(" → ") + Notation(Move.To) + TEXT("   ·   ") + String(*Studies[Study], TEXT("note"));
				return TEXT("paper");
			}
		return NAME_None;
	}
	return Verb == TEXT("square") ? Touch(FMath::RoundToInt32(Number(Action, TEXT("at"), Cursor))) : NAME_None;
}

FName FLifeChess::Touch(int32 To)
{
	if (To < 0 || To > 63) return NAME_None;
	Cursor = To;
	if (Board.ContainsByPredicate([To](const FMan& Man) { return Man.bWhite && Man.At == To; }))
	{
		Hint = {};
		Selected = Selected == To ? -1 : To;
		Message = Selected < 0 ? TEXT("Select a white piece.") : TEXT("Choose a lit square.");
		return TEXT("key");
	}
	if (Selected < 0)
	{
		Message = TEXT("Select an ivory piece first.");
		return TEXT("fail");
	}
	const FMove Move{ Selected, To };
	if (!Legal(Board, true).ContainsByPredicate([&](FMove Other) { return Other.From == Move.From && Other.To == Move.To; }))
	{
		Message = TEXT("That square is out of reach.");
		return TEXT("fail");
	}
	const bool bGood = Forces(Board, Move, Moves - Played);
	Board = Moved(Board, Move);
	Previous = Move;
	Hint = {};
	Selected = -1;
	Played++;
	const TArray<FMove> Replies = Legal(Board, false);
	const bool bCheck = InCheck(Board, false);
	if (bGood && Replies.IsEmpty())
	{
		bWon = true;
		Message = TEXT("Șah mat!");
		return TEXT("win");
	}
	if (bGood)
	{
		Message = bCheck ? TEXT("Check!") : TEXT("Blue to move.");
		Answer = Replies[0];
		Wait = 0.79;
		return TEXT("key");
	}
	const FMove* Escape = Replies.FindByPredicate([this](FMove Reply) {
		return Board.ContainsByPredicate([&](const FMan& Man) { return !Man.bWhite && Man.Kind == 'k' && Man.At == Reply.From; });
	});
	Message = Replies.IsEmpty() ? FString(TEXT("Stalemate. The king is not in check."))
		: !bCheck ? FString(TEXT("No forced mate here. Try a different line."))
		: Escape ? TEXT("The king can escape to ") + Notation(Escape->To) + TEXT(".")
		: TEXT("Blue can reply ") + Notation(Replies[0].From) + TEXT(" → ") + Notation(Replies[0].To) + TEXT(".");
	bRetry = true;
	Wait = 1.6;
	return TEXT("partMiss");
}

TSharedRef<FJsonObject> FLifeChess::Print() const
{
	FList Pieces, Targets;
	for (const FMan& Man : Board) Pieces.Add(Make({ { TEXT("id"), Man.Id }, { TEXT("kind"), FString(1, &Man.Kind) }, { TEXT("white"), Man.bWhite }, { TEXT("at"), Man.At } }));
	if (Selected >= 0)
		for (const FMove& Move : Legal(Board, true))
			if (Move.From == Selected) Targets.Add(Move.To);
	const auto Pair = [](FMove Move) { return Make({ { TEXT("from"), Move.From }, { TEXT("to"), Move.To } }); };
	return Make({ { TEXT("study"), Study }, { TEXT("studies"), 3 }, { TEXT("movesLeft"), Moves - Played }, { TEXT("cursor"), Cursor }, { TEXT("selected"), Selected },
		{ TEXT("pieces"), Pieces }, { TEXT("targets"), Targets }, { TEXT("previous"), Pair(Previous) }, { TEXT("hint"), Pair(Hint) }, { TEXT("won"), bWon } });
}
