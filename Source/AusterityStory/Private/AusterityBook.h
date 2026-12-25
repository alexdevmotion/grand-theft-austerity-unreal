#pragma once

#include "CoreMinimal.h"
#include "AusterityState.h"
#include "StoryJson.h"
#include "Subsystems/WorldSubsystem.h"
#include "AusterityBook.generated.h"

class UAusterityLife;
class UAusterityNight;
class UAusterityPlan;
struct FAusterityEvent;

/**
 * Arhiva subterană, the book behind the city map: the five jobs, the night events, the tapes, the street rumours and, once
 * all five annexes are home, the Party's garage. Opened by `plan.open` with the page as its Id. It only reads records and
 * sets pins, so it can be opened in the middle of a run. Drawn by the UI as an ordinary `form`.
 */
UCLASS()
class UAusterityBook : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UAusterityBook* Get(const UObject* Context);
	virtual void OnWorldBeginPlay(UWorld& World) override;
	virtual void Deinitialize() override;

	/** "plan", "night", "tapes", "city" or "protocol". */
	void Open(FName Page);
	void Close();
	FName Page() const { return Current; }

	/** Why no car can be ordered now, or nothing. */
	FString CannotOrder() const;
	/** The Party's car at the nearest free kerb. Null when the street is full. */
	AActor* Order(int32 Style);

private:
	struct FRow
	{
		FString Title, Detail, Badge;
		TFunction<void()> Do;
		bool bEnabled = true;
		bool bSelected = false;
	};
	struct FCar
	{
		int32 Style = 0;
		FString Name;
	};
	FName Current;
	TArray<FRow> Rows;
	TArray<TPair<FString, FString>> Slips;
	FString Title, Text, English, Message;
	bool bGoodNews = false;
	int32 Revision = 0;
	/** The tape or job whose notes are shown. */
	FName Subject;
	int32 Sheet = 0;
	/** The garage's order, from the fleet sheet. */
	TArray<FCar> Fleet;
	TArray<TWeakObjectPtr<AActor>> Ordered;

	UAusterityState* State() const { return UAusterityState::Get(this); }
	UAusterityPlan* Plan() const;
	UAusterityNight* Night() const;
	UAusterityLife* Life() const;

	void OnOpen(const FAusterityEvent& Event);
	void OnPanelAction(FName Panel, const FString& ActionJson);
	void Write();
	void WritePlan();
	void WriteNight();
	void WriteTapes();
	void WriteCity();
	void WriteProtocol();
	void Turn(FName Next);
	void Present();
	void Reply(const FString& Words, bool bGood);
	StoryJson::FObject Model() const;
	bool IsBusy() const;
	FString Away(const FVector& To) const;
	void Pin(FName Id, bool bNight);
	bool FindKerb(FTransform& Out) const;
};
