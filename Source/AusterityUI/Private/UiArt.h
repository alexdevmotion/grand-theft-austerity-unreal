#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Styling/SlateBrush.h"
#include "UiArt.generated.h"

class UTexture2D;
struct FStandaloneCompositeFont;

/** The typefaces in Data/ui/fonts. */
enum class EUiFace : uint8
{
	/** Barlow 600, for reading. */
	Body,
	/** Barlow 500, for long pages. */
	Light,
	/** Barlow 800, for small capitals and labels. */
	Heavy,
	/** Barlow Condensed 900, for headlines and figures. */
	Big,
	/** Barlow Condensed 700. */
	Narrow,
	/** Courier Prime Bold, for anything a typewriter filled in. */
	Typed,
	/** Courier Prime. */
	TypedLight,
	/** Mansalva, Mara's pencil. */
	Hand,
};

/** Loads the pictures and typefaces the interface is printed with, and keeps them. */
UCLASS()
class UUiArt : public UObject
{
	GENERATED_BODY()

public:
	/** Never null. A missing picture is logged once and drawn as nothing. */
	const FSlateBrush& Brush(FName Name);
	bool Has(FName Name);
	/** Pixels, or zero when the picture is missing. */
	FVector2f Size(FName Name);
	/** A picture made while playing, such as a photograph. Null removes it. */
	void Put(FName Name, UTexture2D* Texture);
	/** `Size` is the em in output pixels at scale 1. `Tracking` is in ems. */
	FSlateFontInfo Font(EUiFace Face, float Size, float Tracking = 0);

private:
	UPROPERTY() TMap<FName, TObjectPtr<UTexture2D>> Textures;
	TMap<FName, TSharedPtr<FSlateBrush>> Brushes;
	TSharedPtr<FStandaloneCompositeFont> Faces;

	UTexture2D* Load(FName Name);
};
