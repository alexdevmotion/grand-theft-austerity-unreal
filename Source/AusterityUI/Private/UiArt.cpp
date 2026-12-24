#include "UiArt.h"

#include "AusterityData.h"
#include "AusterityLog.h"
#include "Engine/Texture2D.h"
#include "Fonts/CompositeFont.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"

namespace
{
	struct FFace
	{
		const TCHAR* Name;
		const TCHAR* File;
	};
	const FFace FaceFiles[] = {
		{TEXT("Body"), TEXT("Barlow-600")},
		{TEXT("Light"), TEXT("Barlow-500")},
		{TEXT("Heavy"), TEXT("Barlow-800")},
		{TEXT("Big"), TEXT("BarlowCondensed-900")},
		{TEXT("Narrow"), TEXT("BarlowCondensed-700")},
		{TEXT("Typed"), TEXT("CourierPrime-Bold")},
		{TEXT("TypedLight"), TEXT("CourierPrime-Regular")},
		{TEXT("Hand"), TEXT("Mansalva-Regular")},
	};
}

UTexture2D* UUiArt::Load(FName Name)
{
	const FString Asset = FString::Printf(TEXT("/Game/UI/Art/T_%s"), *Name.ToString());
	if (FPackageName::DoesPackageExist(Asset))
		if (UTexture2D* Found = LoadObject<UTexture2D>(nullptr, *(Asset + TEXT(".T_") + Name.ToString()))) return Found;
#if !UE_BUILD_SHIPPING
	// Before build_ui.py has run, or while a picture is being drawn.
	for (const TCHAR* Extension : {TEXT("png"), TEXT("jpg")})
	{
		const FString File = FPaths::ProjectDir() / TEXT("SourceArt/UI/art") / Name.ToString() + TEXT(".") + Extension;
		if (!IFileManager::Get().FileExists(*File)) continue;
		if (UTexture2D* Found = FImageUtils::ImportFileAsTexture2D(File)) return Found;
	}
#endif
	UE_LOG(LogAusterity, Warning, TEXT("No picture called %s"), *Name.ToString());
	return nullptr;
}

const FSlateBrush& UUiArt::Brush(FName Name)
{
	if (const TSharedPtr<FSlateBrush>* Found = Brushes.Find(Name)) return **Found;
	UTexture2D* Texture = Load(Name);
	Put(Name, Texture);
	return *Brushes.FindChecked(Name);
}

void UUiArt::Put(FName Name, UTexture2D* Texture)
{
	TSharedPtr<FSlateBrush> Next = MakeShared<FSlateBrush>();
	Next->DrawAs = Texture ? ESlateBrushDrawType::Image : ESlateBrushDrawType::NoDrawType;
	if (Texture)
	{
		Next->SetResourceObject(Texture);
		Next->ImageSize = FVector2f(Texture->GetSizeX(), Texture->GetSizeY());
	}
	else Next->ImageSize = FVector2f::ZeroVector;
	Textures.Add(Name, Texture);
	Brushes.Add(Name, Next);
}

bool UUiArt::Has(FName Name)
{
	Brush(Name);
	return Textures.FindRef(Name) != nullptr;
}

FVector2f UUiArt::Size(FName Name)
{
	return FVector2f(Brush(Name).ImageSize);
}

FSlateFontInfo UUiArt::Font(EUiFace Face, float Size, float Tracking)
{
	if (!Faces)
	{
		Faces = MakeShared<FStandaloneCompositeFont>();
		for (const FFace& Entry : FaceFiles)
		{
			const FString File = AusterityData::Path(FString::Printf(TEXT("ui/fonts/%s.ttf"), Entry.File));
			FTypefaceEntry& Added = Faces->DefaultTypeface.Fonts.AddDefaulted_GetRef();
			Added.Name = Entry.Name;
			Added.Font = FFontData(File, EFontHinting::None, EFontLoadingPolicy::LazyLoad);
		}
	}
	// Slate sizes are points at 96 dpi.
	FSlateFontInfo Info(Faces, Size * 0.75f, FaceFiles[int32(Face)].Name);
	Info.LetterSpacing = FMath::RoundToInt(Tracking * 1000);
	return Info;
}
