#pragma once

#include "UiPrint.h"
#include "UiStage.h"

/** What the menus share. The words come from the original, baked into Data/ui/menus.json. */
namespace UiMenu
{
	const UiJson::FObject& Words();
	TArray<UiJson::FObject> List(const TCHAR* Field);

	/** The stage a saved campaign stands at, or empty. */
	FString SavedStage(const UUiStage& Stage);
	/** English title of a campaign stage. */
	FString StageTitle(const FString& Id);
	/** The Telejurnal's comment on where the story stands. */
	FString Bulletin(const UUiStage& Stage, const FString& Id);

	/** The little flag and a line of spaced capitals. */
	void Masthead(FUi& Ui, float X, float Y, const FString& Text);
	/** The strip along the bottom: red tab, headline, keys. */
	void Telejurnal(FUi& Ui, const FString& Line, float Since, TConstArrayView<UiPrint::FHint> Keys);
	/** Brush stroke behind a selected row. */
	void Brush(FUi& Ui, float X, float Y, float Width, float Height, const FLinearColor& Color, float Grow = 1);
	/** A picture across the whole window with the left side dark enough to read on. */
	void Backdrop(FUi& Ui, FName Picture, FName Before, float Since, FVector2f Focus = FVector2f(0.6f, 0.35f));

	/** A question with one yes. `Yes` runs after the answer. */
	TSharedRef<FUiScreen> Ask(const FString& Title, const FString& Body, const FString& YesLabel, TFunction<void()> Yes);
	TSharedRef<FUiScreen> Medals();
	TSharedRef<FUiScreen> Credits();
	/** Canal 0 before a new story. */
	TSharedRef<FUiScreen> Opening();
	/** Canal 0 after the valves: `Supply` is city or block. */
	TSharedRef<FUiScreen> News(FName Supply, float Seconds);
}
