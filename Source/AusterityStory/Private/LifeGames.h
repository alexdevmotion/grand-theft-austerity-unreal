#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

/** The table games of 1989, as rules only. Each one knows its panel's print and what an action means. */
class FLifeGame
{
public:
	virtual ~FLifeGame() = default;
	virtual FName Panel() const = 0;
	virtual FString Title() const = 0;
	/** The panel's print, see docs/panels.md. */
	virtual TSharedRef<FJsonObject> Print() const = 0;
	/** The one live number of the panel. */
	virtual double Dial() const { return 0; }
	/** Returns whether the picture changed. */
	virtual bool Tick(double Seconds) { return false; }
	/** Returns the cue to play, or None when the action means nothing here. */
	virtual FName Act(const FString& Verb, const FJsonObject& Action) = 0;
	virtual bool IsDone() const = 0;
	/** Reply under the paper. */
	FString Message;
};

/** Țambal at Sala Palatului and the summer dance: four lanes and a song that never waits. */
class FLifeRhythm : public FLifeGame
{
public:
	explicit FLifeRhythm(bool bInDance);
	virtual FName Panel() const override { return TEXT("rhythm"); }
	virtual FString Title() const override;
	virtual TSharedRef<FJsonObject> Print() const override;
	virtual double Dial() const override { return Time; }
	virtual bool Tick(double Seconds) override;
	virtual FName Act(const FString& Verb, const FJsonObject& Action) override;
	virtual bool IsDone() const override { return Time >= Length; }

	/** Percent, wrong keys count half a note. */
	int32 Score() const;
	/** Țambal only. */
	FString Rating() const;
	int32 Prize() const;

	struct FNote
	{
		double At = 0;
		int32 Lane = 0;
		/** 0 to come, 1 good, 2 perfect, -1 missed. */
		int8 Grade = 0;
	};
	const bool bDance;
	TArray<FNote> Notes;
	double Time = 0;
	double Length = 0;
	int32 Good = 0;
	int32 Perfect = 0;
	int32 Slips = 0;
	int32 Streak = 0;
	int32 Best = 0;

private:
	double Window = 0.22;
	double Sharp = 0.098;
	int32 LastLane = -1;
	FString LastText;
	FString LastTone;
	int32 Sequence = 0;
	void Stamp(int32 Lane, const TCHAR* Text, const TCHAR* Tone);
};

/** Ediție specială: three censored words on a registered typewriter. */
class FLifePress : public FLifeGame
{
public:
	virtual FName Panel() const override { return TEXT("typewriter"); }
	virtual FString Title() const override { return TEXT("Ediție specială"); }
	virtual TSharedRef<FJsonObject> Print() const override;
	virtual double Dial() const override;
	virtual bool Tick(double Seconds) override;
	virtual FName Act(const FString& Verb, const FJsonObject& Action) override;
	virtual bool IsDone() const override;
	double Score() const { return Elapsed + Strikes * 0.65; }
	/** The word without accents, in capitals. */
	FString Word() const;

	int32 Row = 0;
	int32 Letters = 0;
	int32 Strikes = 0;
	double Elapsed = 0;

private:
	double Deadline = 0;
	FString LastKey;
	bool bLastOk = true;
	int32 Sequence = 0;
	double Limit() const { return 2.8 + Word().Len() * 0.63; }
};

/** Lumină la bloc: turn the contacts until all three bulbs hang on the feed. */
class FLifeSwitchboard : public FLifeGame
{
public:
	explicit FLifeSwitchboard(bool bSecond);
	virtual FName Panel() const override { return TEXT("switchboard"); }
	virtual FString Title() const override { return TEXT("Lumină la bloc"); }
	virtual TSharedRef<FJsonObject> Print() const override;
	virtual FName Act(const FString& Verb, const FJsonObject& Action) override;
	virtual bool IsDone() const override { return Lit() == 3; }
	int32 Lit() const { return FMath::CountBits64(uint64(Bulbs)); }

	int32 Masks[12];
	int32 Selected = 4;
	int32 Moves = 0;

private:
	int32 Live = 0;
	int32 Bulbs = 0;
	void Flow();
};

/** Three studies in the chess garden. No castling, promotion or en passant. */
class FLifeChess : public FLifeGame
{
public:
	explicit FLifeChess(int32 InStudy);
	virtual FName Panel() const override { return TEXT("chess"); }
	virtual FString Title() const override;
	virtual TSharedRef<FJsonObject> Print() const override;
	virtual bool Tick(double Seconds) override;
	virtual FName Act(const FString& Verb, const FJsonObject& Action) override;
	virtual bool IsDone() const override { return bWon; }

	struct FMan { int32 Id; TCHAR Kind; bool bWhite; int32 At; };
	struct FMove { int32 From = -1; int32 To = -1; };
	using FBoard = TArray<FMan>;
	static FBoard Position(const FString& Layout);
	static bool InCheck(const FBoard& Board, bool bWhite);
	static FBoard Moved(const FBoard& Board, FMove Move);
	static TArray<FMove> Legal(const FBoard& Board, bool bWhite);
	/** Whether this move mates within the limit against every reply. */
	static bool Forces(const FBoard& Board, FMove Move, int32 Limit);
	static int32 Square(const FString& Name);

	const int32 Study;
	FBoard Board;
	bool bWon = false;

private:
	int32 Moves = 1;
	int32 Cursor = 0;
	int32 Selected = -1;
	int32 Played = 0;
	FMove Previous;
	FMove Hint;
	/** Blue's answer, and the time until it is played. */
	TOptional<FMove> Answer;
	double Wait = 0;
	bool bRetry = false;
	void Restart();
	FName Touch(int32 To);
};
