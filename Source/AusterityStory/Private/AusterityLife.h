#pragma once

#include "CoreMinimal.h"
#include "AusterityState.h"
#include "LifeFamily.h"
#include "LifeForm.h"
#include "LifeGames.h"
#include "LifePocket.h"
#include "LifeQueue.h"
#include "LifeShift.h"
#include "LifeSunday.h"
#include "StoryPlaces.h"
#include "StoryWorld.h"
#include "Subsystems/WorldSubsystem.h"
#include "AusterityLife.generated.h"

class AAusterityStoryPoint;
class AAusterityStoryProp;
class UAusterityStory;
struct FAusterityEvent;

/**
 * București ’89: the household, its counters, queues, shifts, trips and table games.
 * It runs next to the campaign with the same purse, or on its own as an outing with a save of its own.
 */
UCLASS()
class UAusterityLife : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	enum class EMode : uint8 { Off, Campaign, Outing };
	static constexpr int32 OutingLei = 75;

	static UAusterityLife* Get(const UObject* Context);
	virtual void OnWorldBeginPlay(UWorld& World) override;
	virtual void Deinitialize() override;
	virtual void Tick(float Seconds) override;
	virtual TStatId GetStatId() const override;

	// ---- Sessions ----

	/** Next to the campaign. */
	void Join(const TSharedPtr<FJsonObject>& Saved);
	/** One of the six starts with 75 lei, a fresh card and its own car. */
	bool BeginOuting(FName Route);
	bool ResumeOuting();
	/** A quick job or a night event: the pay advance, a lent car and nothing that is saved. */
	void Visit(const FStoryPose& Hero, const FStoryPose& Kerb, int32 Style, bool bDriving, TFunction<void(AActor*)> Then);
	void Stop();
	EMode Mode() const { return Running; }
	bool IsArriving() const { return Arrival.IsActive(); }
	/** In 1989, not beside the campaign. */
	bool IsThen() const { return Running == EMode::Outing; }
	/** Whose name is behind the riser cover: ilie, anica or block. */
	FString RiserHand() const;
	FName Outing() const { return Quick; }

	TSharedRef<FJsonObject> Capture() const;
	void SaveOuting();

	// ---- Papers ----

	void Show(FName NextPage);
	void Close();
	void Choose(int32 Row);
	/** Pick a row by its title, for tests and the automated playthrough. */
	bool ChooseTitled(const FString& Title);
	void Error(const FString& Text);
	FName Page() const { return CurrentPage; }
	const FLifeForm& Paper() const { return Form; }
	const FString& Reply() const { return Message; }

	// ---- The day ----

	/** Why nobody can be talked to now, or nothing. */
	bool IsQuiet() const;
	/** Empty when the bus or the metro can take Ilie. */
	FString CannotTravel() const;
	bool Travel(FName Stop);
	/** Put a counter or a stop on the GPS. */
	void Track(FName Station);
	void TrackPlace(FName Id, const FVector& At);
	void Untrack();
	FName Tracked() const { return PinId; }
	TOptional<FVector> Pin() const { return PinAt; }
	/** What the HUD should say instead of the campaign's objective. A mission under way only makes room for what the player has started. */
	TOptional<FAusterityObjective> Status(bool bMission = false) const;
	/** The same with the night events and Planul cincinal in front. */
	TOptional<FAusterityObjective> Errand(bool bMission = false) const;
	void OpenBag();
	void OpenBus();
	void Cancel();

	double Hour() const { return Clock; }
	void SetHour(double Hours);
	FString ClockText() const;

	bool Use(FName Contact);
	FName Outfit() const;
	/** Where people stand at a counter. */
	static FStoryPose Station(FName Id);

	FLifePocket Pocket;
	FLifeQueue Milk{ false };
	FLifeQueue Fruit{ true };
	TUniquePtr<FLifeShift> Shift;
	FLifeSunday Sunday{ *this };
	FLifeFamily Family{ *this };
	TUniquePtr<FLifeGame> Game;
	/** Who asked for the table game. */
	FName GameFor;
	/** Where a finished game goes when it is not the țambal. */
	TArray<TFunction<void(FName For, const FLifeGame& Done)>> OnGame;
	/** A table game for somebody else. False when there is no table free. */
	bool Play(FName For, TUniquePtr<FLifeGame> Next);

private:
	EMode Running = EMode::Off;
	FName Quick;
	FStoryArrival Arrival;

	// Papers
	FName CurrentPage;
	FLifeForm Form;
	FString Message;
	bool bGoodNews = false;
	int32 PaperRevision = 0;
	int32 FormRevision = -1;
	/** The coat being tried on. */
	int32 Fitting = -1;
	int32 Edition = 0;
	bool bAtKiosk = false;

	// The day
	double Clock = 16.28;
	TOptional<FVector> PinAt;
	FName PinId;
	int32 SavedRevision = -1;
	/** What the vehicles were last told about the call key. */
	double RepairTime = 2.5;
	FString CallRule;
	void TellGarage();
	float SaveWait = 0;
	/** The errand of a save, until its car is there. */
	TSharedPtr<FJsonObject> KeptSunday;
	float DrinkWait = 0;
	int32 ClockedIn = 0;
	int32 Plate = -1;
	bool bFed = false;
	bool bSeated = false;
	/** Walking to a work place. */
	struct FApproach
	{
		FName Line;
		float Left = 0;
	};
	TOptional<FApproach> Approach;
	/** Seconds into the circus act. */
	TOptional<float> Audience;
	struct FWage
	{
		FLifeShift::FWage Pay;
		bool bPerfect = false;
		bool bPress = false;
	};
	TOptional<FWage> Slip;
	struct FReview
	{
		FString Rating;
		int32 Hits = 0, Total = 0, Perfect = 0, Best = 0, Slips = 0, Score = 0, Prize = 0;
	};
	TOptional<FReview> Review;

	// Home
	struct FTelevision
	{
		bool bOn = false;
		int32 Dial = 2;
	};
	FTelevision Tv;
	int32 Channel = 0;
	bool bPortable = false;

	UPROPERTY() TArray<TObjectPtr<AAusterityStoryPoint>> Points;
	UPROPERTY() TArray<TObjectPtr<AActor>> Carriers;
	UPROPERTY() TObjectPtr<AAusterityStoryProp> Riser;
	/** Steps done of the three that fit the elbow. */
	int32 RiserStep = 0;
	UPROPERTY() TObjectPtr<AAusterityStoryPoint> Places[2];
	struct FResident
	{
		FName Ref;
		FString Outfit;
		FString Task;
		int32 Seed = 0;
		FStoryPose At;
		/** Only before or only after the Ignat meal. */
		TOptional<bool> After;
		/** Waits for this Sunday delivery. */
		int32 Recipient = -1;
		bool bLooking = false;
		TWeakObjectPtr<AActor> Body;
	};
	TArray<FResident> Residents;
	struct FCustomer
	{
		TWeakObjectPtr<AActor> Body;
		int32 Exit = -1;
		FVector Goal = FVector::ZeroVector;
	};
	TArray<FCustomer> Crowd[2];
	float CrowdWait = 0;
	/** The Sunday delivery somebody is waiting for. */
	int32 Expecting = -1;
	TWeakObjectPtr<AActor> Car;
	TWeakObjectPtr<AActor> Hired;

	UAusterityState* State() const { return UAusterityState::Get(this); }
	UAusterityStory* Story() const;

	void OnRequest(const FAusterityEvent& Event);
	void OnDetained(const FAusterityEvent& Event);
	void OnPrint(const FAusterityEvent& Event);
	void OnRails(const FAusterityEvent& Event);
	void OnPanelAction(FName Panel, const FString& ActionJson);
	void OnBagKey();
	void OnBusKey();
	void OnCancelKey();
	void OnRadioKey();
	void OnUseKey();
	void ShowCard();
	void BindKeys();
	bool bKeysBound = false;

	void Open();
	void BuildPoints();
	void ClearPoints();
	void MovePeople(float Seconds);
	void Arrive(const FStoryPose& At, TFunction<void()> Then);
	void LoadLife(const TSharedPtr<FJsonObject>& Saved);

	// Panels
	void Present();
	StoryJson::FObject Model() const;
	void Lock(bool bHold);
	void PlayGame(FName For, TUniquePtr<FLifeGame> Next);
	void FinishGame();
	void Receipt(const FString& Text);
	void Say(const TCHAR* SpeakerAndText);
	void Cue(const TCHAR* Id);
	void Toast(const FString& Text, float Seconds = 2.7f);
	void Send(const TCHAR* Name, FName Id = NAME_None, double Value = 0);
	void Heal(double Health);
	void Warm(float Seconds);

	// Counters, see LifeForms.cpp
	FLifeForm Write(FName For);
	FLifeForm WriteHome(FName For);
	FLifeForm WriteBook(FName For);
	FLifeForm WriteBus();
	FLifeForm WritePeco(FName For);
	FLifeForm WriteMetro();
	FLifeForm WriteRiser();
	FLifeForm WriteBottles(bool bCounter);
	FLifeChoice To(FName Next, const TCHAR* Title, const FString& Detail, const FString& Badge = FString());
	FLifeChoice Leave(const TCHAR* Title, const TCHAR* Detail);
	FLifeChoice Guide(FName Counter, const FString& Title, const FString& Detail, const FString& Badge = TEXT("GPS"));
	FLifeChoice Sell(ELifeItem Item);
	FString Effect(ELifeItem Item) const;

	// What the choices do
	bool Paid(int32 Lei);
	void Purchase(ELifeItem Item);
	void PurchaseOrder(bool bFruit, int32 Order);
	void Consume(ELifeItem Item);
	void Wear(int32 Outfit);
	void BuyHousehold(bool bRadio);
	void EquipSpanner();
	void EquipSignal();
	void Bank(int32 Amount);
	void Rent(int32 Style, int32 Fee);
	void DatePaper(int32 Index, int32 Year);
	void OpenPaper(int32 Index, bool bKiosk);
	void OpenCard(int32 Sight, bool bVisit);
	void DeliverBasket();
	void ClockIn(FName Line);
	void StartWork(FName Line);
	void ClockOut();
	void Feed();
	void SitDown();
	void Trade();
	void Celebrate();
	void TakePlate(int32 Guest);
	void Serve();
	void Draw();
	void Cook(bool bPeas);
	void Share();
	void SetTelevision(bool bOn);
	void TuneTelevision(int32 Step);
	void Listen(int32 Station);
	void ToggleRadio();
	// The repair behind the riser cover, see LifeRiser.cpp
	FAusterityLine AskAboutRiser() const;
	void OpenRiser();
	void DressRiser();
	void WorkRiser(int32 Step);
	void SignRiser(const FString& By);
	void Redeem(bool bBread);
	void CollectBottles(int32 Site);
	void TakeMetro(int32 From, int32 To);
	bool CollectDacia();
	bool BringToPeco(int32 Style, const FString& Trim, int32 Fee);
	AActor* Deliver(int32 Style, const FString& Edition);
	int32 NextPaper() const;
	int32 Minute() const;
	bool IsBlackout() const { const int32 Now = Minute(); return Now >= 99 && Now < 111; }
	bool IsOnAir() const { const int32 Now = Minute(); return Now >= 0 && Now < 180; }
	double Signal() const;

	// The queues
	FLifeQueue& Line(bool bFruit) { return bFruit ? Fruit : Milk; }
	const FLifeQueue& Line(bool bFruit) const { return bFruit ? Fruit : Milk; }
	const FLifeQueue* Waiting() const;
	const FLifeQueue* Holding() const;
	FString LinePrompt(bool bFruit) const;
	void UseLine(bool bFruit);
	void TickLines(float Seconds);
	FString Prompt(FName Contact) const;
	double Metres(const FVector& To) const;
	bool Sees(const FVector& At) const;
	FName Lot() const;

	friend class FLifeProbe;
};
