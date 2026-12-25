#pragma once

#include "AusterityInterfaces.h"
#include "AusterityState.h"
#include "UiClash.h"
#include "UiStrip.h"
#include "UiPrint.h"
#include "UiStage.h"

struct FAusterityEvent;
class FJsonObject;

/** What is on the glass while playing. Everything it shows is a copy, so a proof can fill it in by hand. */
class FUiHud : public FUiScreen
{
public:
	virtual FName Name() const override { return TEXT("hud"); }
	virtual void Open() override;
	virtual void Tick(float Seconds) override;
	virtual void Paint(FUi& Ui) override;
	virtual void PaintSubtitle(FUi& Ui, float Lift = 0) override;
	virtual bool Locks() const override { return false; }
	virtual ~FUiHud() override;

	struct FMark
	{
		/** Design units. */
		FVector2f At = FVector2f::ZeroVector;
		float Metres = 0;
		bool bEdge = false;
		float Turn = 0;
	};

	// The slip at the top left.
	FAusterityObjective Objective;
	float ObjectiveAge = 100;
	FString Solved;
	float SolvedAge = 100;
	TOptional<FMark> Mark;

	// Miliția.
	int32 Stars = 0;
	bool bSearching = false;
	float StarsAge = 100;

	int32 Lei = 0;
	int32 LeiDelta = 0;
	FString LeiReason;
	float LeiAge = 100;

	FString Prompt;
	float PromptAge = 0;
	/** What the vehicle key does here. */
	FString Boarding;
	float BoardingAge = 0;

	UAusterityState::FHands Hands;
	/** Since something else was drawn. */
	float DrawnAge = 100;
	FString Toast;
	float ToastAge = 0, ToastFor = 0;

	FAusterityLine Line;
	float LineAge = 0, LineFor = 0;
	/** "[ciocănitură în țeavă]" and the like, for playing without sound. */
	FString Sound;
	float SoundAge = 100;

	TSharedPtr<FJsonObject> Receipt;
	float ReceiptAge = 0, ReceiptFor = 0;

	/** Achievements waiting for their moment, and how long the first has been shown. */
	struct FMedal
	{
		FName Id;
		int32 Nth = 0;
	};
	TArray<FMedal> Medals;
	float MedalAge = 0;

	/** How a chase or a night event ended, stamped on the case file. */
	struct FVerdict
	{
		bool bWon = false;
		FString Case, Outcome, Detail;
		float Age = 0, For = 4.1f;
	};
	TOptional<FVerdict> Verdict;
	/** Seconds the Miliția have been after us. */
	float Chase = 0;

	FUiClash Clash;
	FUiStrip Strip;
	/** The camcorder is on. */
	bool bRecording = false;

	/** A Miliția filter across the road, and which side of it is open. */
	struct FFilter
	{
		FVector At = FVector::ZeroVector;
		bool bRight = false;
		float Age = 0, Metres = 0, Nearest = 1e6f;
	};
	TOptional<FFilter> Filter;

	/** The car somebody is holding T at, what it is called and how far the job is. */
	TWeakObjectPtr<AActor> Patient;
	FString PatientName;
	float Repair = 0;

	/** What the car radio was turned to. */
	FString Station;
	float StationAge = 100;

	/** The keys that matter right now, as they are bound. Shown for a while after they change. */
	TArray<UiPrint::FHint> Keys;
	float KeysAge = 100;

	bool bDriving = false;
	/** The cockpit has its own dials. */
	bool bInCockpit = false;
	FAusterityVehicleStatus Vehicle;
	/** What each side of the body has taken, 0 to 1. */
	struct FWear { float Front = 0, Rear = 0, Left = 0, Right = 0; } Wear;
	/** The car he has just got into. */
	FString RideName;
	float RideAge = 100;
	/** On the pass: how steep in per cent, and how high in metres. */
	bool bOnPass = false;
	float Slope = 0, Climbed = 0;
	float Health = 1;
	float HealthAge = 100;

	// The map in the corner, original metres and radians.
	FVector2f Here = FVector2f(-289.7f, 234);
	float Heading = 0;
	float Facing = 0;
	/** On the dispatch floor of the Ministry, where the street map is no use. */
	bool bUpstairs = false;
	FString District;
	TArray<FVector2f> Militia;
	TArray<FVector2f> Route;
	TOptional<FVector2f> Pin;
	float Fps = 0;
	/** Filled in by hand and not by the game. */
	bool bPosed = false;

private:
	float NextLook = 0;
	/** Since a job of Planul cincinal was finished. Its notice becomes the stamp. */
	float JobAge = 100;
	/** Seconds spent on foot and at a wheel. The first few come with the basics. */
	float Walked = 0, Driven = 0;
	/** Where the slip lay last frame, so the marker can keep clear of it. */
	FBox2f SlipBox = FBox2f(FVector2f(-99), FVector2f(-98));
	/** The slip steps aside while something is aimed. */
	float SightFade = 0;
	TWeakObjectPtr<AActor> LastRide;
	/** An officer on foot is close enough to hit. */
	bool bCornered = false;
	FDelegateHandle Handles[8];

	void Survey();
	void Aim(FUi& Ui);
	void OnObjective(const FAusterityObjective& Next);
	void OnLine(const FAusterityLine& Next);
	void OnEvent(const FAusterityEvent& Event, FName Name);

	void PaintObjective(FUi& Ui);
	void PaintMark(FUi& Ui);
	void PaintStars(FUi& Ui);
	void PaintMoney(FUi& Ui);
	void PaintMap(FUi& Ui);
	void PaintOffice(FUi& Ui, float X, float Y, float Radius) const;
	void PaintDials(FUi& Ui);
	void PaintBody(FUi& Ui, float X, float Y) const;
	void PaintRide(FUi& Ui);
	void PaintPrompt(FUi& Ui);
	void PaintHands(FUi& Ui);
	void PaintToast(FUi& Ui);
	void PaintMedal(FUi& Ui);
	void PaintReceipt(FUi& Ui);
	void PaintWound(FUi& Ui);
	void PaintVerdict(FUi& Ui);
	void PaintStation(FUi& Ui);
	void PaintKeys(FUi& Ui);
	void PaintFilter(FUi& Ui);
	void PaintRepair(FUi& Ui);

	TArray<UiPrint::FHint> Useful() const;
};
