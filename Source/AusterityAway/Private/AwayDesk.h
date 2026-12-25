#pragma once

#include "CoreMinimal.h"
#include "AusteritySimulation.h"
#include "Dom/JsonObject.h"

/** One of the UI's panels, driven from here: a paper form, the chess board, the dance. See docs/panels.md. */
class FAwayPanel
{
public:
	explicit FAwayPanel(UObject* InOwner) : Owner(InOwner) {}
	~FAwayPanel();
	void Open(FName Name, const TSharedRef<FJsonObject>& Model, TFunction<void(const FJsonObject&)> OnAct, TFunction<void()> OnClosed = {});
	void Update(const TSharedRef<FJsonObject>& Model);
	void Close();
	bool IsOpen() const;
	void Dial(float Value) const;

private:
	TWeakObjectPtr<UObject> Owner;
	FName Panel;
	int32 Rev = 0;
	/** Panels replace each other, and the answer to an old one must not close the next. */
	TSharedPtr<int32> Ticket;
	TFunction<void(const FJsonObject&)> Act;
	TFunction<void()> Closed;
	FDelegateHandle Heard;
	void Forget();
};

struct FAwayChoice
{
	FString Title, Detail, Badge;
	TFunction<void()> Do;
	bool bEnabled = true;
};

/** A paper on a counter, as the original's desks had them. */
struct FAwayForm
{
	FString Page, Issuer, Title, Speaker, Text, English, Stamp;
	TArray<FAwayChoice> Choices;
	TArray<TPair<FString, FString>> Slips;
	FAwayForm& Row(const FString& Head, const FString& Detail, const FString& Badge, TFunction<void()> Do, bool bEnabled = true)
	{
		Choices.Add({ Head, Detail, Badge, MoveTemp(Do), bEnabled });
		return *this;
	}
};

class FAwayDesk
{
public:
	explicit FAwayDesk(UObject* InOwner) : Paper(InOwner) {}
	void Show(FAwayForm Next);
	/** The same paper with other words on it. */
	void Refresh(FAwayForm Next);
	/** The clerk's reply on the open form. */
	void Reply(const FString& Message, bool bGood = false);
	void Close() { Paper.Close(); }
	bool IsOpen() const { return Paper.IsOpen(); }

private:
	FAwayPanel Paper;
	FAwayForm Form;
	FString Message;
	bool bGood = false;
	TSharedRef<FJsonObject> Model() const;
};

/** The summer and mountain book on the sim's rules. The lei are the player's own. */
class FAwayBook
{
public:
	/** The metro, the mountain and the coast write in the same one. */
	static TSharedRef<FAwayBook> Of(const UObject* Context);
	const AusTripState& Trip() const { return Book.State; }
	/** Entered and paid, or neither. */
	bool Act(const UObject* Context, uint32 Action, int32 Arg = 0, double Value = 0, const TCHAR* Label = TEXT(""));
	int32 LastPay = 0;
	/** Paid shifts at the works, from the household's book. */
	static int32 Shifts(const UObject* Context);
	/** Best split tape of each rally course, hundredths. */
	uint32 Tapes[AUS_COURSE_COUNT][AUS_MAX_SECTORS] = {};
	void Keep(const UObject* Context) const;

private:
	FAusteritySimTrip Book;
	void Load(const UObject* Context);
};

namespace AwayDesk
{
	FString Clock(uint32 Hundredths);
	/** A car from the vehicles area, or null without it. */
	AActor* Car(UWorld* World, int32 Style, const FVector& Ground, float Yaw);
}
