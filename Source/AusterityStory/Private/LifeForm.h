#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

struct FLifeChoice
{
	FString Title;
	FString Detail;
	FString Badge;
	TFunction<void()> Do;
};

/** One paper on a counter, a table or a noticeboard. */
struct FLifeForm
{
	FString Issuer;
	FString Title;
	FString Speaker;
	FString Text;
	FString Stamp;
	TArray<FLifeChoice> Choices;
	/** Label and value rows under the text. */
	TArray<TPair<FString, FString>> Slips;
	/** Anything a page draws besides the slips, see docs/panels.md. */
	TSharedPtr<FJsonObject> Print;
	/** A subtitle for texts that english.json does not know. */
	FString English;
	FString EnglishTitle;

	FLifeForm& Row(const FString& Head, const FString& Detail, const FString& Badge, TFunction<void()> Do)
	{
		Choices.Add({ Head, Detail, Badge, MoveTemp(Do) });
		return *this;
	}
	FLifeForm& Row(const FString& Head, const FString& Detail, TFunction<void()> Do) { return Row(Head, Detail, FString(), MoveTemp(Do)); }
	FLifeForm& Add(FLifeChoice Choice)
	{
		Choices.Add(MoveTemp(Choice));
		return *this;
	}
};
