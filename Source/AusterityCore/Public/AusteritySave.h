#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "AusteritySave.generated.h"

/** Separate files, so an outing or a garage drive never touches the campaign. */
UENUM(BlueprintType)
enum class EAusteritySlot : uint8
{
	Profile,
	Campaign,
	Outing
};

/**
 * Versioned JSON saves. Each system reads and writes its own section.
 * A write goes to a temporary file first and the previous good file is kept, so an interrupted write is recoverable.
 */
UCLASS()
class AUSTERITYCORE_API UAusteritySave : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static constexpr int32 Version = 1;
	static UAusteritySave* Get(const UObject* WorldContext);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	bool Has(EAusteritySlot Slot) const;
	/** Null when the section has never been saved. */
	TSharedPtr<FJsonObject> Section(EAusteritySlot Slot, const FString& Name) const;
	void SetSection(EAusteritySlot Slot, const FString& Name, const TSharedRef<FJsonObject>& Value);
	bool Flush(EAusteritySlot Slot);
	void Clear(EAusteritySlot Slot);

	/** Tests point this at a scratch folder. It also forgets what was read, so the next look reads the files. */
	void SetDirectory(const FString& Path);
	FString FileFor(EAusteritySlot Slot) const { return File(Slot); }

private:
	struct FSlot
	{
		TSharedPtr<FJsonObject> Sections;
	};
	FString Directory;
	mutable TMap<EAusteritySlot, FSlot> Slots;

	FString File(EAusteritySlot Slot) const;
	FSlot& Open(EAusteritySlot Slot) const;
};
