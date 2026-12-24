#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "AusterityEvents.generated.h"

/** Something that happened, for any module that cares. Names are listed in docs/events.md. */
USTRUCT(BlueprintType)
struct AUSTERITYCORE_API FAusterityEvent
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Name;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Id;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString Text;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) double Value = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector Location = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<AActor> Source;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<AActor> Target;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FAusterityEventBlueprint, const FAusterityEvent&, Event);
DECLARE_MULTICAST_DELEGATE_OneParam(FAusterityEventNative, const FAusterityEvent&);

UCLASS()
class AUSTERITYCORE_API UAusterityEvents : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UAusterityEvents* Get(const UObject* WorldContext);
	/** Send without having to check for a game instance first. */
	static void Send(const UObject* WorldContext, const FAusterityEvent& Event);
	static void Send(const UObject* WorldContext, FName Name, FName Id = NAME_None, double Value = 0,
		const FVector& Location = FVector::ZeroVector, AActor* Source = nullptr, AActor* Target = nullptr);

	UFUNCTION(BlueprintCallable, Category = "Austerity") void Broadcast(const FAusterityEvent& Event);
	/** Listen to one event name. NAME_None hears everything. */
	FAusterityEventNative& On(FName Name) { return Named.FindOrAdd(Name); }

	UPROPERTY(BlueprintAssignable, Category = "Austerity") FAusterityEventBlueprint OnAnyEvent;

private:
	TMap<FName, FAusterityEventNative> Named;
};
