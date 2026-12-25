#pragma once

#include "UiPainter.h"

class FJsonObject;

/** The stationery cupboard: sheets, stamps, rules and hint rows that every page shares. */
namespace UiPrint
{
	/** Small spaced capitals, for letterheads and labels. */
	inline FUiText Caps(float Size = 14, const FLinearColor& Color = UiInk::PrintRed) { return FUiText(EUiFace::Heavy, Size, Color, 0.13f); }
	inline FUiText Head(float Size, const FLinearColor& Color = UiInk::Print) { return FUiText(EUiFace::Big, Size, Color, -0.005f); }
	inline FUiText Copy(float Size = 21, const FLinearColor& Color = UiInk::Print) { return FUiText(EUiFace::Body, Size, Color); }
	inline FUiText Typed(float Size = 20, const FLinearColor& Color = UiInk::Print) { return FUiText(EUiFace::Typed, Size, Color); }
	inline FUiText Hand(float Size = 26, const FLinearColor& Color = UiInk::Pencil) { return FUiText(EUiFace::Hand, Size, Color); }

	/** Uppercase that knows Romanian. */
	FString Upper(const FString& String);

	/** A sheet of paper with its shadow. `Seed` picks another part of the stock. */
	void Sheet(FUi& Ui, float X, float Y, float Width, float Height, float Seed = 0, float Alpha = 1, const FLinearColor& Tint = UiInk::White);
	/** Sheets showing under the edge of the top one. */
	void Pile(FUi& Ui, float X, float Y, float Width, float Height, int32 Count, float Seed = 0);
	/** A boxed rubber stamp, centred. `Since` is seconds since it struck. */
	float Stamp(FUi& Ui, float X, float Y, const FString& Text, float Size, float Turn, float Since, const FLinearColor& Color = UiInk::PrintRed, bool bWorn = true);
	void Rule(FUi& Ui, float X, float Y, float Width, const FLinearColor& Color = UiInk::Print, float Thick = 2);
	/** A dotted leader, as on a price list. */
	void Leader(FUi& Ui, float X, float Y, float Width, const FLinearColor& Color);

	struct FHint
	{
		/** A control name, or a literal key when it starts with '='. "=enter|A" gives the keyboard and the pad label. */
		FString Key;
		FString Label;
		bool operator==(const FHint&) const = default;
	};
	/** A row of keys and what they do. Returns its width. Y is the middle. */
	float Hints(FUi& Ui, float X, float Y, TConstArrayView<FHint> Row, const FUiText& Style, EUiAlign Align = EUiAlign::Left);
	/**
	 * Other areas write keys as letters in front of two spaces: "T  Back on the road   ·   X  Retire". These find the control that has
	 * the letter by default, so the player reads their own key or the pad button. `Keyed` keeps the sentence and puts `{call}` in it,
	 * also for "Get out with F and press E".
	 */
	TArray<FHint> Spoken(const FString& Words, bool bDriving);
	FString Keyed(const FString& Words, bool bDriving);
	/** The accept, back and arrow keys on this device. */
	FHint Accept(const FString& Label = TEXT("Choose"));
	FHint BackOut(const FString& Label = TEXT("Close"));
	FHint Arrows(const FString& Label = TEXT("Select"));

	/** A dark page background for menus that cover the world. */
	void Board(FUi& Ui);
}

/** Reading models without a page of checks. Missing fields are empty. */
namespace UiJson
{
	using FObject = TSharedPtr<FJsonObject>;
	FObject Parse(const FString& Text);
	FString Str(const FObject& Object, const TCHAR* Field, const FString& Or = FString());
	double Num(const FObject& Object, const TCHAR* Field, double Or = 0);
	bool Flag(const FObject& Object, const TCHAR* Field, bool bOr = false);
	FObject Obj(const FObject& Object, const TCHAR* Field);
	TArray<FObject> List(const FObject& Object, const TCHAR* Field);
	TArray<double> Numbers(const FObject& Object, const TCHAR* Field);
	TArray<FString> Strings(const FObject& Object, const TCHAR* Field);
	FString Write(const TSharedRef<FJsonObject>& Object);
}
