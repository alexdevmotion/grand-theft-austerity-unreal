#pragma once

#include "CoreMinimal.h"
#include "Core/Metro.h"
#include "GameFramework/Actor.h"
#include "AwayMetro.generated.h"

class AAusterityAwaySpot;
class ACharacter;
class UBoxComponent;
class UInstancedStaticMeshComponent;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * Magistrala II. The halls stand 40 m under their street entrances and this actor runs both trains past the one the player
 * is at. He walks on the floor of the coach and it carries him. Half way through the tunnel, where every ring of the lining
 * looks the same, he and his train are moved to the next station's tunnel. Rules are in Core/Metro.
 */
UCLASS(NotBlueprintable, NotPlaceable)
class AAusterityMetro : public AActor
{
	GENERATED_BODY()

public:
	AAusterityMetro();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float Dt) override;

	/** Down the stairs of station 0 to 3, or straight to a platform for tests. */
	void Enter(int32 Station);
	bool IsUnderground() const { return Ride.IsValid(); }

private:
	struct FTrain
	{
		USceneComponent* Root = nullptr;
		UStaticMeshComponent *Gate = nullptr, *Leaf[2] = {}, *Pane[2] = {};
		TArray<UStaticMeshComponent*> Riders;
		float MoverIn = 0;
	};
	struct FStop
	{
		FString Name;
		/** On the street, looking into the entrance, and the middle of the platform in the original's metres. */
		FVector Landing, Hall;
		float Yaw = 0;
	};

	Away::Line Line;
	Away::RailBook Book;
	TUniquePtr<Away::Journey> Ride;
	TArray<FStop> Stops;
	FTrain Trains[2];
	UPROPERTY() TObjectPtr<USceneComponent> Hall;
	UPROPERTY() TArray<TObjectPtr<UBoxComponent>> Fences;
	/** By side, then by door in the order of the layout. */
	TArray<UBoxComponent*> Gates[2];
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Lost;
	UPROPERTY() TArray<TObjectPtr<AActor>> People;
	UPROPERTY() TObjectPtr<AAusterityAwaySpot> Spot;
	UPROPERTY() TObjectPtr<AActor> InHand;
	TArray<FVector> Way;
	float Stuck = 0, Entering = -1, Leaving = -1, Speaking = 0;
	int32 Target = 0, Dressed = -1;
	bool bBuilt = false, bSeated = false, bWasMoving = false;
	FString Reply[3];

	void Build();
	void Dress(int32 Station);
	void Underground(float Dt);
	void Hear(ACharacter& Body);
	void Move(ACharacter& Body, int32 Aboard, const Away::Point& Local, bool bCarry);
	void Follow(ACharacter& Body, float Dt);
	void Sit(ACharacter& Body, const Away::Point& At);
	void Rise(ACharacter& Body);
	void Out();
	void End();
	/** Nobody stays under the world: after a second without a floor he stands where he last stood. */
	void Catch(float Dt);
	FVector Safe = FVector::ZeroVector;
	float Under = 0;
	void ShowBoard();
	void ShowLost(ACharacter* Body);
	void Speak(FName Cue, int32 Priority);
	void Load();
	void Save();
	FVector World(const Away::Point& At, double Height = 0) const;
	Away::Point Frame(const FVector& At) const;
	int32 Here() const;
};
