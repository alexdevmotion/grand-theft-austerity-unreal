#pragma once

#include "CoreMinimal.h"
#include "AusteritySimulation.h"
#include "AwayDesk.h"
#include "AwayFolk.h"
#include "GameFramework/Actor.h"
#include "AwayCoast.generated.h"

class AAusterityAwaySpot;
class ACharacter;
class USphereComponent;
class UStaticMeshComponent;

/** Costinești in August: the holiday pass, the key of room 208, volleyball, chess, Disco Ring, the sea and the lake. */
UCLASS(NotBlueprintable, NotPlaceable)
class AAusterityCoast : public AActor
{
	GENERATED_BODY()

public:
	AAusterityCoast();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float Dt) override;

private:
	TOptional<FAwayDesk> Desk;
	TOptional<FAwayPanel> Board;
	TSharedPtr<FAwayBook> Book;
	double Clock = 0;
	bool bBound = false, bInside = false;
	TMap<FName, FVector> Stops;
	FVector Court = FVector::ZeroVector;
	TArray<FVector> Speakers;
	UPROPERTY() TArray<TObjectPtr<AActor>> Spots;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Key;

	/** What the player pushes, right and forward, whatever is moving the body. */
	FVector2D Stick = FVector2D::ZeroVector;
	bool bFast = false, bHold = false;

	// ---- Papers ----
	void Read();
	void Open(FName Which);
	FAwayForm Form(FName Which);
	void Guide(FAwayForm& To, FName Which, const TCHAR* Title, const FString& Detail, const FString& Badge = TEXT("GPS"));
	void Done(const TCHAR* Again, const FString& Title, const FString& Text, const FString& Stamp, bool bWon);
	void Report(const TCHAR* Medal, int32 SoFar = 0) const;
	void Farewell();
	void Sleep(float Hour);
	void Fetch();

	// ---- Radio Vacanța ----
	double NextNotice = 0;
	int32 Notice = 0, Requests = 0;
	void Announce();

	// ---- People and beach balls ----
	TOptional<FAwayFolk> Folk;
	struct FGuest { int32 Folk = 0; FString Name; };
	TArray<FGuest> Guests;
	TArray<FVector> Pitches;
	UPROPERTY() TArray<TObjectPtr<USphereComponent>> Balls;
	UPROPERTY() TObjectPtr<AAusterityAwaySpot> Chat;
	/** The guest or the ball in reach, by number. */
	int32 Beside = INDEX_NONE, AtBall = INDEX_NONE;
	void Populate();
	void Mingle(float Dt);
	void Kick(int32 Which);
	FAwayForm Talk(int32 Which);
	bool RingOpen() const;

	// ---- Volleyball ----
	TOptional<FAusteritySimVolley> Match;
	/** Dana, Mircea and Ana, by who plays them. */
	static constexpr const TCHAR* Mates[] = { TEXT(""), TEXT("ema"), TEXT("nicu"), TEXT("ana") };
	/** Ilie is the first. The others come from the people area and stay for the season. */
	UPROPERTY() TArray<TObjectPtr<AActor>> Team;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Ball;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Mark;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Ring;
	UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> Glow;
	uint32 Stroke[4] = {};
	void Serve();
	void Play(float Dt);
	void Whistle();
	FVector OnCourt(double Across, double Along, double Up = 0) const { return Court + FVector(-Along, Across, Up) * 100; }
	void Hear(const FAusteritySimEvents& Events);

	// ---- Chess and dance ----
	TOptional<FAusteritySimChess> Study;
	/** Men keep their number while the board changes. */
	void ShowBoard();
	void Think(const FJsonObject& Done);
	TOptional<FAusteritySimDance> Dance;
	double Song = 0;
	int32 Taps = 0;
	FString LastTap, LastTone;
	int32 LastLane = 0;
	void ShowDance();
	void Step(float Dt);

	// ---- Water ----
	struct FWater { double X = 0, Z = 0, Step = 2; int32 W = 0, D = 0; TArray<int16> At; } Water;
	/** Metres at a place: 0 depth of the sea, 1 of the lake, 2 and 3 the room to the nearest hull there. */
	double Sound(double X, double Y, int32 What) const;
	double Room(double X, double Y, bool bBoat) const;
	TOptional<FAusteritySimSwim> Swim;
	bool bSea = true, bGuided = false, bAsked = false;
	double LastPhase = 0;
	FVector Shore = FVector::ZeroVector;
	float ShoreYaw = 0;
	FString Beat;
	double BeatUntil = 0;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Boat;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Oars[2];
	/** Where his hands hold them. The people area finds these by name. */
	UPROPERTY() TObjectPtr<USceneComponent> Grips[2];
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Buoys[4];
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Lamp;
	FTransform Figure;
	void Wade();
	void Launch(uint32 Trial, bool bBoat, bool bInSea);
	void Row(float Dt);
	void Ashore();
	void Finish(double Seconds);
	void SetBuoys();
	void Lend(ACharacter& Body, const TCHAR* What);
	void GiveBack(ACharacter& Body, const FVector& Ground, float Yaw);
	bool IsBusy() const { return Match || Study || Dance || Swim; }
};
