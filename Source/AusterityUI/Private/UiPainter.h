#pragma once

#include "CoreMinimal.h"
#include "Rendering/DrawElements.h"
#include "UiArt.h"

class UAusterityControls;

/** sRGB hex, as in the original's style sheets. */
inline FLinearColor Ink(uint32 Hex, float Alpha = 1)
{
	FLinearColor Out = FLinearColor::FromSRGBColor(FColor((Hex >> 16) & 255, (Hex >> 8) & 255, Hex & 255));
	Out.A = Alpha;
	return Out;
}

inline FLinearColor Fade(FLinearColor Color, float Alpha)
{
	Color.A *= Alpha;
	return Color;
}

/** The palette: what a state printing office had in stock. */
namespace UiInk
{
	inline const FLinearColor Night = Ink(0x0c171a);
	inline const FLinearColor Cream = Ink(0xf7f1e2);
	inline const FLinearColor Gold = Ink(0xffcb68);
	inline const FLinearColor Red = Ink(0xff603d);
	inline const FLinearColor Signal = Ink(0xd6311d);
	inline const FLinearColor Cyan = Ink(0x92ebd5);
	inline const FLinearColor Blue = Ink(0x6db7ff);
	/** Print on paper. */
	inline const FLinearColor Print = Ink(0x182f36);
	inline const FLinearColor PrintRed = Ink(0xa4352a);
	inline const FLinearColor Pencil = Ink(0x3a4a86);
	inline const FLinearColor Paper = Ink(0xe9dfc3);
	inline const FLinearColor White = Ink(0xffffff);
	inline const FLinearColor Black = Ink(0x000000);
}

enum class EUiAlign : uint8 { Left, Centre, Right };

/** How a run of text looks. Sizes are in design units, 1080 to the height of the window. */
struct FUiText
{
	EUiFace Face = EUiFace::Body;
	float Size = 21;
	FLinearColor Color = UiInk::Cream;
	/** In ems. */
	float Tracking = 0;
	EUiAlign Align = EUiAlign::Left;
	/** Line height in ems. */
	float Line = 1.3f;
	/** Strength of the dark halo that keeps text readable over the city. */
	float Halo = 0;

	FUiText() = default;
	FUiText(EUiFace InFace, float InSize, const FLinearColor& InColor = UiInk::Cream, float InTracking = 0)
		: Face(InFace), Size(InSize), Color(InColor), Tracking(InTracking) {}
	FUiText Centre() const { FUiText Next = *this; Next.Align = EUiAlign::Centre; return Next; }
	FUiText Right() const { FUiText Next = *this; Next.Align = EUiAlign::Right; return Next; }
	FUiText Spaced(float InLine) const { FUiText Next = *this; Next.Line = InLine; return Next; }
	FUiText Haloed(float InHalo = 0.55f) const { FUiText Next = *this; Next.Halo = InHalo; return Next; }
	FUiText In(const FLinearColor& InColor) const { FUiText Next = *this; Next.Color = InColor; return Next; }
	FUiText At(float InSize) const { FUiText Next = *this; Next.Size = InSize; return Next; }
};

/** Something the player can point at, click or walk to with the arrows. */
struct FUiItem
{
	FName Id;
	/** In design units, after every push. */
	FBox2f Box;
	bool bEnabled = true;
	/** Left and right change it instead of moving on. */
	bool bAdjust = false;
};

/**
 * Immediate-mode drawing in design units: 1080 high (more in a window narrower than 16:10), as wide as the window needs.
 * Everything goes through one stack of moves, turns, fades and clips.
 */
class FUi
{
public:
	FUi(const FGeometry& Geometry, FSlateWindowElementList& InOut, int32 InLayer, UUiArt& InArt, const UAusterityControls* InControls);
	~FUi() { Flush(); }

	/** Size of the window in design units. */
	float W = 1920;
	float H = 1080;
	/** Seconds since the interface started. */
	double Time = 0;
	bool bReducedMotion = false;
	/** Where the mouse is, or far away when it is not in use. */
	FVector2f Pointer = FVector2f(-1e6f, -1e6f);

	// Moves. The turn is clockwise degrees around (X, Y), which becomes the new origin.
	void Push(float X, float Y, float Turn = 0, float Scale = 1);
	void Pop();
	void PushFade(float Alpha);
	void PopFade();
	void PushClip(float X, float Y, float Width, float Height);
	void PopClip();

	// Flat print.
	void Box(float X, float Y, float Width, float Height, const FLinearColor& Color);
	/** Colours at the top left, top right, bottom right and bottom left. */
	void Wash(float X, float Y, float Width, float Height, const FLinearColor& A, const FLinearColor& B, const FLinearColor& C, const FLinearColor& D);
	void WashDown(float X, float Y, float Width, float Height, const FLinearColor& Top, const FLinearColor& Bottom) { Wash(X, Y, Width, Height, Top, Top, Bottom, Bottom); }
	void WashAcross(float X, float Y, float Width, float Height, const FLinearColor& Left, const FLinearColor& Right) { Wash(X, Y, Width, Height, Left, Right, Right, Left); }
	void Frame(float X, float Y, float Width, float Height, float Thick, const FLinearColor& Color);
	void Round(float X, float Y, float Width, float Height, float Radius, const FLinearColor& Color);
	void RoundFrame(float X, float Y, float Width, float Height, float Radius, float Thick, const FLinearColor& Color);
	/** Convex, either direction. */
	void Poly(TConstArrayView<FVector2f> Points, const FLinearColor& Color);
	void Stroke(TConstArrayView<FVector2f> Points, float Thick, const FLinearColor& Color, bool bClosed = false);
	void Dashes(TConstArrayView<FVector2f> Points, float Thick, float On, float Off, const FLinearColor& Color, float Phase = 0);
	void Line(float X0, float Y0, float X1, float Y1, float Thick, const FLinearColor& Color);
	void Disc(float X, float Y, float Radius, const FLinearColor& Color);
	/** Degrees clockwise from the top. */
	void Arc(float X, float Y, float Radius, float From, float To, float Thick, const FLinearColor& Color);
	void Ring(float X, float Y, float Radius, float Thick, const FLinearColor& Color);

	// Pictures.
	void Image(FName Name, float X, float Y, float Width, float Height, const FLinearColor& Tint = UiInk::White);
	void Image(FName Name, float X, float Y, float Width, float Height, const FLinearColor& Tint, const FBox2f& Uv);
	/** Fills the box and crops what does not fit. `Focus` is the part of the picture to keep, 0 to 1. */
	void Cover(FName Name, float X, float Y, float Width, float Height, const FLinearColor& Tint = UiInk::White, FVector2f Focus = FVector2f(0.5f, 0.5f), float Zoom = 1);
	/** Repeats a picture at its natural size times `Scale`. */
	void Tile(FName Name, float X, float Y, float Width, float Height, float Scale, const FLinearColor& Tint = UiInk::White);
	/** Centred on the point, turned around it. */
	void Sprite(FName Name, float X, float Y, float Width, float Height, float Turn = 0, const FLinearColor& Tint = UiInk::White);
	/** Any four corners, clockwise from the top left. */
	void Quad(FName Name, const FVector2f (&Corners)[4], const FLinearColor& Tint, const FBox2f& Uv = FBox2f(FVector2f(0, 0), FVector2f(1, 1)));
	/** A round window onto a square picture: which part, how much of it, and how far it is turned. */
	void Dial(FName Name, float X, float Y, float Radius, FVector2f UvCentre, float UvRadius, float Turn, const FLinearColor& Tint = UiInk::White);
	/** Soft shadow under a sheet of this size. */
	void Shadow(float X, float Y, float Width, float Height, float Blur, float Alpha);
	/** Radial glow. */
	void Glow(float X, float Y, float Radius, const FLinearColor& Color);

	// Type. `Y` is the baseline for a single line and the top edge for a paragraph.
	float Text(float X, float Y, const FString& String, const FUiText& Style);
	float Measure(const FString& String, const FUiText& Style);
	/** One line that shrinks to fit. */
	float Fit(float X, float Y, float Width, const FString& String, FUiText Style);
	/** Wraps, draws `{name}` as the key bound to that control, and returns the height. */
	float Block(float X, float Y, float Width, const FString& String, const FUiText& Style, bool bDraw = true);
	/** How wide a Block is on one line, with its keys. */
	float Span(const FString& String, const FUiText& Style);
	/** The same lines Block would print. */
	TArray<FString> Wrap(const FString& String, float Width, const FUiText& Style);

	// Keys. Y is the middle.
	/** A control's key on the current device. Returns the width. */
	float Key(float X, float Y, FName Control, float Size = 30, bool bDraw = true);
	/** The cap itself, for keys that are not bound to a control. */
	float Cap(float X, float Y, const FString& Label, float Size = 30, bool bDraw = true);

	/** Registers a place to point at. Returns true while it has the focus. */
	bool Item(FName Id, float X, float Y, float Width, float Height, bool bEnabled = true, bool bAdjust = false);
	TArray<FUiItem> Items;
	FName Focus;

	UUiArt& Art;
	const UAusterityControls* Controls = nullptr;
	/** Output pixels per design unit at the root. */
	float PixelScale = 1;

	/** Finish what is pending. Needed before another widget paints. */
	int32 Flush();

private:
	FSlateWindowElementList& Out;
	int32 Layer;
	FSlateRenderTransform Base;
	/** Design units after the pushes. */
	TArray<FTransform2f> Moves;
	TArray<float> Fades;
	TArray<float> Scales;
	int32 Clips = 0;

	// Shapes that share a texture go out together.
	FSlateResourceHandle Bound;
	const FSlateBrush* BoundBrush = nullptr;
	const FVector2f PlainUv = FVector2f(0.5f, 0.5f);
	TArray<FSlateVertex> Vertices;
	TArray<SlateIndex> Indices;

	FSlateRenderTransform ToWindow() const { return Concatenate(Moves.Last(), Base); }
	float Scale() const { return Scales.Last(); }
	float Pixel() const { return 1.f / FMath::Max(0.01f, PixelScale * Scale()); }
	bool Bind(const FSlateBrush* Brush);
	bool Plain() { return Bind(nullptr); }
	SlateIndex Add(FVector2f Point, const FColor& Color, FVector2f Uv);
	FColor Pack(const FLinearColor& Color) const;
	void Outline(TArray<FVector2f>& Points, float X, float Y, float Width, float Height, float Radius) const;
	FSlateFontInfo FontFor(const FUiText& Style, float& RasterScale) const;
};

namespace UiMath
{
	inline float EaseOut(float T) { T = FMath::Clamp(T, 0.f, 1.f); return 1 - FMath::Pow(1 - T, 3.f); }
	inline float EaseInOut(float T) { T = FMath::Clamp(T, 0.f, 1.f); return T * T * (3 - 2 * T); }
	/** Lands slightly past the mark and settles, like a stamp or a dropped sheet. */
	inline float Land(float T)
	{
		T = FMath::Clamp(T, 0.f, 1.f);
		const float S = 1.6f;
		return 1 + (S + 1) * FMath::Pow(T - 1, 3.f) + S * FMath::Square(T - 1);
	}
	inline float Ramp(float Value, float From, float To) { return FMath::Clamp((Value - From) / (To - From), 0.f, 1.f); }
	/** Repeatable noise, 0 to 1. */
	inline float Hash(float Seed) { const float V = FMath::Sin(Seed * 12.9898f + 78.233f) * 43758.5453f; return V - FMath::FloorToFloat(V); }
	/** 14 580, as the block's administrator types it. */
	inline FString Lei(int64 Value)
	{
		FString Digits = FString::Printf(TEXT("%lld"), FMath::Abs(Value));
		for (int32 At = Digits.Len() - 3; At > 0; At -= 3) Digits.InsertAt(At, TEXT("\u00a0"));
		return Value < 0 ? TEXT("−") + Digits : Digits;
	}
}
