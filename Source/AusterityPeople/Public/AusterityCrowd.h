#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AusterityCrowd.generated.h"

class AAusterityPerson;
struct FAusterityEvent;

/**
 * Passers-by round the camera: a fixed pool that walks the pavements of Data/world/roads.json, waits at stops, queues,
 * sits and shelters. It also keeps everybody from walking through each other and tells people when a car is coming.
 * austerity.Crowd sets how many there are.
 */
UCLASS()
class AUSTERITYPEOPLE_API UAusterityCrowd : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
	virtual void OnWorldBeginPlay(UWorld& World) override;
	virtual void Deinitialize() override;
	virtual void Tick(float Dt) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UAusterityCrowd, STATGROUP_Tickables); }

	/** Everybody but the player calls this once. */
	void Join(AAusterityPerson* Person);
	/** Blocked: try the other way. */
	void Turn(AAusterityPerson* Person);
	int32 Num() const { return Pool.Num(); }
	const TArray<TWeakObjectPtr<AAusterityPerson>>& Everybody() const { return People; }

private:
	struct FLink { int32 Strip; bool bAtEnd; bool bCrossing; };
	/** One pavement between two junctions. */
	struct FStrip
	{
		TArray<FVector> Points;
		TArray<FLink> Links[2];
	};
	struct FSpot { FVector At; int32 Strip; int32 Index; };
	enum class EPlace : uint8 { Stop, Queue, Bench, Chat, Sweep, Balcony };
	struct FPlace
	{
		EPlace Kind;
		FVector At;
		float Yaw;
		int32 Slots;
		int32 Taken = 0;
	};
	struct FWalker
	{
		TWeakObjectPtr<AAusterityPerson> Who;
		int32 Strip = INDEX_NONE, Index = 0, Place = INDEX_NONE;
		bool bForward = true, bCrossing = false, bWaiting = false, bSheltering = false;
		float Aside = 0, Wait = 0;
		FVector CrossTo = FVector::ZeroVector;
		FLink Next = {INDEX_NONE, false, false};
	};
	struct FCar
	{
		TWeakObjectPtr<AActor> Actor;
		FVector Last = FVector::ZeroVector, Velocity = FVector::ZeroVector;
		FVector2D Half = FVector2D(2.2, 0.9);
		/** Somebody we put at the wheel. */
		TWeakObjectPtr<AAusterityPerson> Driver;
	};
	static TArray<FStrip> Strips;
	static TArray<FSpot> Spots;
	static TArray<FBox> Overhangs;
	static bool bLoaded;
	TArray<FPlace> Places;
	TArray<FWalker> Pool;
	TArray<TWeakObjectPtr<AAusterityPerson>> People;
	TArray<FCar> Cars;
	FVector LastEye = FVector::ZeroVector;
	float NextCars = 0, NextDrivers = 0, NextSpread = 0, Clock = 0, SirenLeft = 0;
	FVector Siren = FVector::ZeroVector;
	bool bFirst = true;
	/** Leaning out over the street right now. */
	int32 Watching = 0;

	void Load();
	void Heard(const FAusterityEvent& Event);
	void Spread(const FVector& Eye, const FVector& View, bool bAnywhere);
	bool Put(FWalker& W, const FVector& Eye, const FVector& View, bool bAnywhere);
	void Guide(FWalker& W, float Dt);
	void Arrive(FWalker& W);
	void Leave(FWalker& W);
	void Watch(float Dt);
	/** Bodies at the wheel of the nearest cars. */
	void Drivers(const FVector& Eye);
	void Part();
	bool IsRoadClear(const FVector& From, const FVector& To) const;
	FVector Along(const FWalker& W) const;
};
