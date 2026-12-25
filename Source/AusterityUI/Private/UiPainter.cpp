#include "UiPainter.h"

#include "AusterityControls.h"
#include "Fonts/FontCache.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"

namespace
{
	/** Shaped runs, so a label costs its layout once and not every frame. */
	struct FRun
	{
		TSharedPtr<const FShapedGlyphSequence> Glyphs;
		uint64 Used = 0;
	};
	TMap<FString, FRun> Runs;
	uint64 RunClock = 0;

	const FRun& Shape(const FString& String, const FSlateFontInfo& Font, float RasterScale)
	{
		const FString Name = FString::Printf(TEXT("%s|%.2f|%d|%d|%.3f|%s"), *Font.TypefaceFontName.ToString(), Font.Size,
			Font.LetterSpacing, Font.OutlineSettings.OutlineSize, RasterScale, *String);
		FRun& Run = Runs.FindOrAdd(Name);
		Run.Used = ++RunClock;
		if (!Run.Glyphs || Run.Glyphs->IsDirty())
		{
			Run.Glyphs = FSlateApplication::Get().GetRenderer()->GetFontCache()->ShapeUnidirectionalText(
				String, Font, RasterScale, TextBiDi::ETextDirection::LeftToRight, ETextShapingMethod::FullShaping);
			if (Runs.Num() > 1600)
				for (auto It = Runs.CreateIterator(); It; ++It)
					if (It->Value.Used + 1200 < RunClock) It.RemoveCurrent();
		}
		return Runs.FindChecked(Name);
	}

	FVector2f Towards(const FVector2f& From, const FVector2f& To)
	{
		return (To - From).GetSafeNormal();
	}

	const FBox2f Whole(FVector2f(0, 0), FVector2f(1, 1));

	/** How a pad button is drawn: its letter and its colour. */
	struct FPadFace
	{
		const TCHAR* Label;
		uint32 Color;
	};
	const FPadFace PadFaces[] = {{TEXT("A"), 0x7fc06a}, {TEXT("B"), 0xe0604a}, {TEXT("X"), 0x5fa0de}, {TEXT("Y"), 0xf0c04c}};
}

FUi::FUi(const FGeometry& Geometry, FSlateWindowElementList& InOut, int32 InLayer, UUiArt& InArt, const UAusterityControls* InControls)
	: Art(InArt), Controls(InControls), Out(InOut), Layer(InLayer)
{
	const FVector2f Size(Geometry.GetLocalSize());
	const float Unit = FMath::Max(0.01f, FMath::Min(Size.Y / 1080.f, Size.X / 1620.f));
	W = Size.X / Unit;
	H = Size.Y / Unit;
	Base = Concatenate(FTransform2f(Unit), Geometry.GetAccumulatedRenderTransform());
	PixelScale = Unit * Geometry.Scale;
	Moves.Add(FTransform2f(FVector2f::ZeroVector));
	Fades.Add(1);
	Scales.Add(1);
}

// Moves

void FUi::Push(float X, float Y, float Turn, float InScale)
{
	const FTransform2f Local = Concatenate(FScale2f(InScale), Concatenate(FQuat2f(FMath::DegreesToRadians(Turn)), FVector2f(X, Y)));
	Moves.Add(Concatenate(Local, Moves.Last()));
	Scales.Add(Scales.Last() * InScale);
}

void FUi::Pop()
{
	Moves.Pop();
	Scales.Pop();
}

void FUi::PushFade(float Alpha) { Fades.Add(Fades.Last() * FMath::Clamp(Alpha, 0.f, 1.f)); }
void FUi::PopFade() { Fades.Pop(); }

void FUi::PushClip(float X, float Y, float Width, float Height)
{
	Flush();
	const FSlateRenderTransform To = ToWindow();
	Out.PushClip(FSlateClippingZone(To.TransformPoint(FVector2f(X, Y)), To.TransformPoint(FVector2f(X + Width, Y)),
		To.TransformPoint(FVector2f(X, Y + Height)), To.TransformPoint(FVector2f(X + Width, Y + Height))));
	++Clips;
}

void FUi::PopClip()
{
	Flush();
	Out.PopClip();
	--Clips;
}

// Batching

bool FUi::Bind(const FSlateBrush* Brush)
{
	if (Fades.Last() <= 0.001f) return false;
	if (Brush && Brush->DrawAs == ESlateBrushDrawType::NoDrawType) return false;
	if (Vertices.Num() && BoundBrush == Brush) return true;
	Flush();
	BoundBrush = Brush;
	// Without a picture the batcher uses plain white.
	Bound = Brush ? FSlateApplication::Get().GetRenderer()->GetResourceHandle(*Brush) : FSlateResourceHandle();
	return !Brush || Bound.IsValid();
}

int32 FUi::Flush()
{
	if (Vertices.Num())
	{
		FSlateDrawElement::MakeCustomVerts(Out, ++Layer, Bound, Vertices, Indices, nullptr, 0, 0);
		Vertices.Reset();
		Indices.Reset();
	}
	return Layer;
}

FColor FUi::Pack(const FLinearColor& Color) const
{
	return Fade(Color, Fades.Last()).ToFColorSRGB();
}

SlateIndex FUi::Add(FVector2f Point, const FColor& Color, FVector2f Uv)
{
	return Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(ToWindow(), Point, Uv, Color));
}

// Flat print

void FUi::Wash(float X, float Y, float Width, float Height, const FLinearColor& A, const FLinearColor& B, const FLinearColor& C, const FLinearColor& D)
{
	if (!Plain()) return;
	const SlateIndex I = Add(FVector2f(X, Y), Pack(A), PlainUv);
	Add(FVector2f(X + Width, Y), Pack(B), PlainUv);
	Add(FVector2f(X + Width, Y + Height), Pack(C), PlainUv);
	Add(FVector2f(X, Y + Height), Pack(D), PlainUv);
	Indices.Append({I, SlateIndex(I + 1), SlateIndex(I + 2), I, SlateIndex(I + 2), SlateIndex(I + 3)});
}

void FUi::Box(float X, float Y, float Width, float Height, const FLinearColor& Color)
{
	const FVector2f Corners[] = {{X, Y}, {X + Width, Y}, {X + Width, Y + Height}, {X, Y + Height}};
	Poly(Corners, Color);
}

void FUi::Frame(float X, float Y, float Width, float Height, float Thick, const FLinearColor& Color)
{
	Box(X, Y, Width, Thick, Color);
	Box(X, Y + Height - Thick, Width, Thick, Color);
	Box(X, Y + Thick, Thick, Height - 2 * Thick, Color);
	Box(X + Width - Thick, Y + Thick, Thick, Height - 2 * Thick, Color);
}

void FUi::Outline(TArray<FVector2f>& Points, float X, float Y, float Width, float Height, float Radius) const
{
	Radius = FMath::Min(Radius, FMath::Min(Width, Height) * 0.5f);
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(FMath::Sqrt(Radius / Pixel()) * 1.1f), 2, 24);
	const FVector2f Centres[] = {{X + Width - Radius, Y + Radius}, {X + Width - Radius, Y + Height - Radius}, {X + Radius, Y + Height - Radius}, {X + Radius, Y + Radius}};
	for (int32 Corner = 0; Corner < 4; ++Corner)
		for (int32 Step = 0; Step <= Steps; ++Step)
		{
			const float Angle = (Corner - 1 + float(Step) / Steps) * UE_HALF_PI;
			Points.Add(Centres[Corner] + FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius);
		}
}

void FUi::Round(float X, float Y, float Width, float Height, float Radius, const FLinearColor& Color)
{
	TArray<FVector2f> Points;
	Outline(Points, X, Y, Width, Height, Radius);
	Poly(Points, Color);
}

void FUi::RoundFrame(float X, float Y, float Width, float Height, float Radius, float Thick, const FLinearColor& Color)
{
	TArray<FVector2f> Points;
	Outline(Points, X + Thick / 2, Y + Thick / 2, Width - Thick, Height - Thick, FMath::Max(0.f, Radius - Thick / 2));
	Stroke(Points, Thick, Color, true);
}

void FUi::Poly(TConstArrayView<FVector2f> Points, const FLinearColor& Color)
{
	const int32 Count = Points.Num();
	if (Count < 3 || Color.A <= 0 || !Plain()) return;
	float Area = 0;
	for (int32 At = 0; At < Count; ++At) Area += FVector2f::CrossProduct(Points[At], Points[(At + 1) % Count]);
	const float Side = Area > 0 ? 1 : -1;
	const float Feather = Pixel() * 0.5f;
	const FColor Full = Pack(Color);
	FColor None = Full;
	None.A = 0;
	const SlateIndex First = Vertices.Num();
	for (int32 At = 0; At < Count; ++At)
	{
		const FVector2f Point = Points[At];
		const FVector2f In = Towards(Points[(At + Count - 1) % Count], Point);
		const FVector2f Next = Towards(Point, Points[(At + 1) % Count]);
		const FVector2f NormalIn(In.Y * Side, -In.X * Side), NormalNext(Next.Y * Side, -Next.X * Side);
		FVector2f Miter = NormalIn + NormalNext;
		const float Square = Miter.SizeSquared();
		Miter = Square > 0.2f ? Miter * (2 / Square) : NormalIn;
		Add(Point - Miter * Feather, Full, PlainUv);
		Add(Point + Miter * Feather, None, PlainUv);
	}
	for (int32 At = 1; At < Count - 1; ++At)
		Indices.Append({First, SlateIndex(First + At * 2), SlateIndex(First + (At + 1) * 2)});
	for (int32 At = 0; At < Count; ++At)
	{
		const SlateIndex A = First + At * 2, B = First + ((At + 1) % Count) * 2;
		Indices.Append({A, SlateIndex(A + 1), SlateIndex(B + 1), A, SlateIndex(B + 1), B});
	}
}

void FUi::Stroke(TConstArrayView<FVector2f> Given, float Thick, const FLinearColor& Color, bool bClosed)
{
	TArray<FVector2f, TInlineAllocator<64>> Points;
	for (const FVector2f& Point : Given)
		if (!Points.Num() || !Points.Last().Equals(Point, 0.001f)) Points.Add(Point);
	if (bClosed && Points.Num() > 2 && Points[0].Equals(Points.Last(), 0.001f)) Points.Pop();
	const int32 Count = Points.Num();
	if (Count < 2 || Color.A <= 0 || !Plain()) return;
	const float Feather = Pixel() * 0.5f;
	const float Half = FMath::Max(Thick * 0.5f, Feather);
	const FColor Full = Pack(Fade(Color, FMath::Min(1.f, Thick / (2 * Feather))));
	FColor None = Full;
	None.A = 0;
	const SlateIndex First = Vertices.Num();
	for (int32 At = 0; At < Count; ++At)
	{
		const bool bStart = !bClosed && At == 0, bEnd = !bClosed && At == Count - 1;
		const FVector2f In = Towards(Points[bStart ? 0 : (At + Count - 1) % Count], Points[bStart ? 1 : At]);
		const FVector2f Next = bEnd ? In : Towards(Points[At], Points[(At + 1) % Count]);
		const FVector2f NormalIn(-In.Y, In.X), NormalNext(-Next.Y, Next.X);
		FVector2f Miter = NormalIn + NormalNext;
		const float Square = Miter.SizeSquared();
		// A sharp turn is bevelled instead of growing a spike.
		Miter = Square > 0.5f ? Miter * (2 / Square) : NormalNext;
		Add(Points[At] - Miter * (Half + Feather), None, PlainUv);
		Add(Points[At] - Miter * (Half - Feather), Full, PlainUv);
		Add(Points[At] + Miter * (Half - Feather), Full, PlainUv);
		Add(Points[At] + Miter * (Half + Feather), None, PlainUv);
	}
	for (int32 At = 0; At < (bClosed ? Count : Count - 1); ++At)
	{
		const SlateIndex A = First + At * 4, B = First + ((At + 1) % Count) * 4;
		for (SlateIndex Rail = 0; Rail < 3; ++Rail)
			Indices.Append({SlateIndex(A + Rail), SlateIndex(A + Rail + 1), SlateIndex(B + Rail + 1), SlateIndex(A + Rail), SlateIndex(B + Rail + 1), SlateIndex(B + Rail)});
	}
}

void FUi::Dashes(TConstArrayView<FVector2f> Points, float Thick, float On, float Off, const FLinearColor& Color, float Phase)
{
	float Along = -FMath::Fmod(Phase, On + Off);
	for (int32 At = 0; At + 1 < Points.Num(); ++At)
	{
		const float Length = FVector2f::Distance(Points[At], Points[At + 1]);
		if (Length <= 0) continue;
		const FVector2f Step = (Points[At + 1] - Points[At]) / Length;
		float From = Along;
		for (; From < Length; From += On + Off)
		{
			const float A = FMath::Max(0.f, From), B = FMath::Min(Length, From + On);
			if (B > A)
			{
				const FVector2f Pair[] = {Points[At] + Step * A, Points[At] + Step * B};
				Stroke(Pair, Thick, Color);
			}
		}
		Along = From - Length;
		if (Along > Off) Along -= On + Off;
	}
}

void FUi::Line(float X0, float Y0, float X1, float Y1, float Thick, const FLinearColor& Color)
{
	const FVector2f Points[] = {{X0, Y0}, {X1, Y1}};
	Stroke(Points, Thick, Color);
}

void FUi::Disc(float X, float Y, float Radius, const FLinearColor& Color)
{
	Round(X - Radius, Y - Radius, 2 * Radius, 2 * Radius, Radius, Color);
}

void FUi::Arc(float X, float Y, float Radius, float From, float To, float Thick, const FLinearColor& Color)
{
	const int32 Steps = FMath::Max(2, FMath::CeilToInt(FMath::Abs(To - From) / 4));
	TArray<FVector2f> Points;
	for (int32 Step = 0; Step <= Steps; ++Step)
	{
		const float Angle = FMath::DegreesToRadians(FMath::Lerp(From, To, float(Step) / Steps));
		Points.Emplace(X + FMath::Sin(Angle) * Radius, Y - FMath::Cos(Angle) * Radius);
	}
	Stroke(Points, Thick, Color);
}

void FUi::Ring(float X, float Y, float Radius, float Thick, const FLinearColor& Color)
{
	RoundFrame(X - Radius, Y - Radius, 2 * Radius, 2 * Radius, Radius, Thick, Color);
}

// Pictures

void FUi::Quad(FName Name, const FVector2f (&Corners)[4], const FLinearColor& Tint, const FBox2f& Uv)
{
	if (Tint.A <= 0 || !Bind(&Art.Brush(Name))) return;
	const FColor Color = Pack(Tint);
	const SlateIndex I = Add(Corners[0], Color, Uv.Min);
	Add(Corners[1], Color, FVector2f(Uv.Max.X, Uv.Min.Y));
	Add(Corners[2], Color, Uv.Max);
	Add(Corners[3], Color, FVector2f(Uv.Min.X, Uv.Max.Y));
	Indices.Append({I, SlateIndex(I + 1), SlateIndex(I + 2), I, SlateIndex(I + 2), SlateIndex(I + 3)});
}

void FUi::Image(FName Name, float X, float Y, float Width, float Height, const FLinearColor& Tint)
{
	Image(Name, X, Y, Width, Height, Tint, Whole);
}

void FUi::Image(FName Name, float X, float Y, float Width, float Height, const FLinearColor& Tint, const FBox2f& Uv)
{
	Quad(Name, {{X, Y}, {X + Width, Y}, {X + Width, Y + Height}, {X, Y + Height}}, Tint, Uv);
}

void FUi::Cover(FName Name, float X, float Y, float Width, float Height, const FLinearColor& Tint, FVector2f At, float Zoom)
{
	const FVector2f Size = Art.Size(Name);
	if (Size.X <= 0 || Size.Y <= 0) return;
	const float Fit = FMath::Max(Width / Size.X, Height / Size.Y) * Zoom;
	const FVector2f Part(Width / (Size.X * Fit), Height / (Size.Y * Fit));
	const FVector2f From((1 - Part.X) * At.X, (1 - Part.Y) * At.Y);
	Image(Name, X, Y, Width, Height, Tint, FBox2f(From, From + Part));
}

void FUi::Tile(FName Name, float X, float Y, float Width, float Height, float InScale, const FLinearColor& Tint)
{
	const FVector2f Size = Art.Size(Name) * InScale;
	if (Size.X <= 1 || Size.Y <= 1) return;
	for (float Top = 0; Top < Height; Top += Size.Y)
		for (float Left = 0; Left < Width; Left += Size.X)
		{
			const FVector2f Part(FMath::Min(Size.X, Width - Left), FMath::Min(Size.Y, Height - Top));
			Image(Name, X + Left, Y + Top, Part.X, Part.Y, Tint, FBox2f(FVector2f(0, 0), Part / Size));
		}
}

void FUi::Sprite(FName Name, float X, float Y, float Width, float Height, float Turn, const FLinearColor& Tint)
{
	Push(X, Y, Turn);
	Image(Name, -Width / 2, -Height / 2, Width, Height, Tint);
	Pop();
}

void FUi::Dial(FName Name, float X, float Y, float Radius, FVector2f UvCentre, float UvRadius, float Turn, const FLinearColor& Tint)
{
	if (Tint.A <= 0 || !Bind(&Art.Brush(Name))) return;
	constexpr int32 Steps = 72;
	const FColor Color = Pack(Tint);
	FColor None = Color;
	None.A = 0;
	const float Feather = Pixel();
	const float Spin = FMath::DegreesToRadians(Turn);
	const SlateIndex Hub = Add(FVector2f(X, Y), Color, UvCentre);
	for (int32 Step = 0; Step <= Steps; ++Step)
	{
		const float Angle = Step * UE_TWO_PI / Steps;
		const FVector2f Way(FMath::Cos(Angle), FMath::Sin(Angle));
		const FVector2f Uv = UvCentre + FVector2f(FMath::Cos(Angle + Spin), FMath::Sin(Angle + Spin)) * UvRadius;
		Add(FVector2f(X, Y) + Way * Radius, Color, Uv);
		Add(FVector2f(X, Y) + Way * (Radius + Feather), None, Uv);
		if (!Step) continue;
		const SlateIndex A = Hub + 1 + (Step - 1) * 2, B = Hub + 1 + Step * 2;
		Indices.Append({Hub, A, B, A, SlateIndex(A + 1), SlateIndex(B + 1), A, SlateIndex(B + 1), B});
	}
}

void FUi::Shadow(float X, float Y, float Width, float Height, float Blur, float Alpha)
{
	// The picture is a blurred square with 64 of its 192 pixels to each corner.
	const float Xs[] = {X - Blur, X + Blur, X + Width - Blur, X + Width + Blur};
	const float Ys[] = {Y - Blur, Y + Blur, Y + Height - Blur, Y + Height + Blur};
	const float Cuts[] = {0, 1 / 3.f, 2 / 3.f, 1};
	for (int32 Row = 0; Row < 3; ++Row)
		for (int32 Column = 0; Column < 3; ++Column)
			Image(TEXT("shadow"), Xs[Column], Ys[Row], Xs[Column + 1] - Xs[Column], Ys[Row + 1] - Ys[Row], Ink(0x000000, Alpha),
				FBox2f(FVector2f(Cuts[Column], Cuts[Row]), FVector2f(Cuts[Column + 1], Cuts[Row + 1])));
}

void FUi::Glow(float X, float Y, float Radius, const FLinearColor& Color)
{
	Image(TEXT("glow"), X - Radius, Y - Radius, 2 * Radius, 2 * Radius, Color);
}

// Type

FSlateFontInfo FUi::FontFor(const FUiText& Style, float& RasterScale) const
{
	// Steps keep an opening animation from filling the glyph atlas with every size on the way.
	RasterScale = PixelScale * FMath::Pow(1.15f, FMath::RoundToFloat(FMath::Loge(FMath::Max(0.05f, Scale())) / FMath::Loge(1.15f)));
	return Art.Font(Style.Face, Style.Size, Style.Tracking);
}

float FUi::Measure(const FString& String, const FUiText& Style)
{
	if (String.IsEmpty()) return 0;
	float Raster;
	const FSlateFontInfo Font = FontFor(Style, Raster);
	return Shape(String, Font, Raster).Glyphs->GetMeasuredWidth() / Raster - Style.Tracking * Style.Size;
}

float FUi::Text(float X, float Y, const FString& String, const FUiText& Style)
{
	if (String.IsEmpty()) return 0;
	float Raster;
	FSlateFontInfo Font = FontFor(Style, Raster);
	const TSharedRef<const FShapedGlyphSequence> Glyphs = Shape(String, Font, Raster).Glyphs.ToSharedRef();
	const float Width = Glyphs->GetMeasuredWidth() / Raster - Style.Tracking * Style.Size;
	if (Style.Align == EUiAlign::Centre) X -= Width / 2;
	else if (Style.Align == EUiAlign::Right) X -= Width;
	if (Fades.Last() <= 0.001f || Style.Color.A <= 0.001f) return Width;
	Flush();
	float Xx, Xy, Yx, Yy;
	Moves.Last().GetMatrix().GetMatrix(Xx, Xy, Yx, Yy);
	const bool bStill = FMath::Abs(Xy) < 1e-4f && FMath::Abs(Yx) < 1e-4f;
	const ESlateDrawEffect Effect = bStill ? ESlateDrawEffect::None : ESlateDrawEffect::NoPixelSnapping;
	const auto Draw = [&](const TSharedRef<const FShapedGlyphSequence>& Run, float Dx, float Dy, const FLinearColor& Color, const FLinearColor& Edge)
	{
		const float Ascent = (Run->GetMaxTextHeight() + Run->GetTextBaseline()) / Raster;
		const FSlateRenderTransform Place = Concatenate(FVector2f(X + Dx, Y + Dy - Ascent), ToWindow());
		const FPaintGeometry Paint(FSlateLayoutTransform(Raster), Place, FVector2f(Width, Style.Size), true);
		FSlateDrawElement::MakeShapedText(Out, ++Layer, Paint, Run, Effect, Color, Edge);
	};
	if (Style.Halo > 0)
	{
		FSlateFontInfo Edged = Font;
		Edged.OutlineSettings = FFontOutlineSettings(FMath::Clamp(FMath::RoundToInt(Style.Size * 0.075f), 1, 4));
		const FLinearColor Dark = Ink(0x05090a, Style.Halo * Style.Color.A * Fades.Last());
		Draw(Shape(String, Edged, Raster).Glyphs.ToSharedRef(), 0, Style.Size * 0.035f, Dark, Dark);
	}
	const FLinearColor Color = Fade(Style.Color, Fades.Last());
	Draw(Glyphs, 0, 0, Color, Color);
	return Width;
}

float FUi::Fit(float X, float Y, float Width, const FString& String, FUiText Style)
{
	const float Natural = Measure(String, Style);
	if (Natural > Width) Style.Size *= Width / Natural;
	return Text(X, Y, String, Style);
}

namespace
{
	/** A word, or a control in braces, and what follows it. */
	struct FPiece
	{
		FString Word;
		FName Control;
		bool bSpace = false;
		bool bBreak = false;
		float Width = 0;
	};

	TArray<FPiece> Cut(const FString& String)
	{
		TArray<FPiece> Out;
		FString Word;
		const auto Finish = [&](bool bSpace, bool bBreak)
		{
			if (Word.IsEmpty())
			{
				if (!Out.Num()) return;
				Out.Last().bSpace |= bSpace;
				Out.Last().bBreak |= bBreak;
				return;
			}
			Out.Add({Word, NAME_None, bSpace, bBreak});
			Word.Reset();
		};
		for (int32 At = 0; At < String.Len(); ++At)
		{
			const TCHAR Char = String[At];
			if (Char == ' ') Finish(true, false);
			else if (Char == '\n') Finish(false, true);
			else if (Char == '{')
			{
				const int32 End = String.Find(TEXT("}"), ESearchCase::CaseSensitive, ESearchDir::FromStart, At);
				if (End == INDEX_NONE) { Word.AppendChar(Char); continue; }
				Finish(false, false);
				Out.Add({FString(), FName(String.Mid(At + 1, End - At - 1))});
				At = End;
			}
			else Word.AppendChar(Char);
		}
		Finish(false, false);
		return Out;
	}
}

TArray<FString> FUi::Wrap(const FString& String, float Width, const FUiText& Style)
{
	TArray<FString> Lines;
	FString Current;
	const float Space = Measure(TEXT("n n"), Style) - Measure(TEXT("nn"), Style);
	float Used = 0;
	for (const FPiece& Piece : Cut(String))
	{
		const float Wide = Measure(Piece.Word, Style);
		if (!Current.IsEmpty() && Used + Space + Wide > Width)
		{
			Lines.Add(Current);
			Current.Reset();
			Used = 0;
		}
		if (!Current.IsEmpty())
		{
			Current += TEXT(" ");
			Used += Space;
		}
		Current += Piece.Word;
		Used += Wide;
		if (Piece.bBreak)
		{
			Lines.Add(Current);
			Current.Reset();
			Used = 0;
		}
	}
	if (!Current.IsEmpty()) Lines.Add(Current);
	return Lines;
}

float FUi::Span(const FString& String, const FUiText& Style)
{
	const float Space = Measure(TEXT("n n"), Style) - Measure(TEXT("nn"), Style);
	float Longest = 0, Used = 0;
	for (const FPiece& Piece : Cut(String))
	{
		Used += Piece.Control.IsNone() ? Measure(Piece.Word, Style) : Key(0, 0, Piece.Control, Style.Size * 1.28f, false);
		Longest = FMath::Max(Longest, Used);
		Used = Piece.bBreak ? 0 : Used + (Piece.bSpace ? Space : 0);
	}
	return Longest;
}

float FUi::Block(float X, float Y, float Width, const FString& String, const FUiText& Style, bool bDraw)
{
	TArray<FPiece> Pieces = Cut(String);
	const float Space = Measure(TEXT("n n"), Style) - Measure(TEXT("nn"), Style);
	const float KeySize = Style.Size * 1.28f;
	const float Lead = Style.Size * Style.Line;
	float Baseline = Y + Lead * 0.5f + Style.Size * 0.35f;
	FUiText Plain = Style;
	Plain.Align = EUiAlign::Left;
	int32 From = 0;
	int32 Lines = 0;
	while (From < Pieces.Num())
	{
		float Used = 0;
		int32 To = From;
		for (; To < Pieces.Num(); ++To)
		{
			FPiece& Piece = Pieces[To];
			Piece.Width = Piece.Control.IsNone() ? Measure(Piece.Word, Plain) : Key(0, 0, Piece.Control, KeySize, false);
			const float Gap = To > From && Pieces[To - 1].bSpace ? Space : 0;
			// A comma stays with the key before it.
			const bool bGlued = To > From && !Pieces[To - 1].bSpace;
			if (To > From && !bGlued && Used + Gap + Piece.Width > Width) break;
			Used += Gap + Piece.Width;
			if (Piece.bBreak) { ++To; break; }
		}
		if (bDraw)
		{
			float Pen = Style.Align == EUiAlign::Left ? X : Style.Align == EUiAlign::Centre ? X + (Width - Used) / 2 : X + Width - Used;
			FString Run;
			const auto Print = [&] { if (!Run.IsEmpty()) { Pen += Text(Pen, Baseline, Run, Plain); Run.Reset(); } };
			for (int32 At = From; At < To; ++At)
			{
				if (Pieces[At].Control.IsNone()) Run += Pieces[At].Word;
				else
				{
					Print();
					Pen += Key(Pen, Baseline - Style.Size * 0.34f, Pieces[At].Control, KeySize);
				}
				if (Pieces[At].bSpace && At + 1 < To)
				{
					if (Run.IsEmpty()) Pen += Space;
					else if (!Pieces[At + 1].Control.IsNone()) { Print(); Pen += Space; }
					else Run += TEXT(" ");
				}
			}
			Print();
		}
		Baseline += Lead;
		++Lines;
		From = To;
	}
	return Lines * Lead;
}

// Keys

float FUi::Cap(float X, float Y, const FString& Label, float Size, bool bDraw)
{
	const FUiText Letter(EUiFace::Heavy, Size * 0.56f, Ink(0x1b2a2e));
	const float Height = Size * 0.94f;
	const float Width = FMath::Max(Height, Measure(Label, Letter) + Size * 0.52f);
	if (!bDraw) return Width;
	const float Top = Y - Height / 2;
	Round(X, Top + Size * 0.07f, Width, Height, Size * 0.17f, Ink(0x3c3323, 0.95f));
	Round(X, Top, Width, Height - Size * 0.05f, Size * 0.17f, Ink(0xc9bb95));
	Round(X + Size * 0.05f, Top + Size * 0.03f, Width - Size * 0.1f, Height - Size * 0.16f, Size * 0.13f, Ink(0xf4ecd6));
	Text(X + Width / 2, Y + Size * 0.155f, Label, Letter.Centre());
	return Width;
}

float FUi::Key(float X, float Y, FName Control, float Size, bool bDraw)
{
	const FString Label = Controls ? Controls->Glyph(Control) : Control.ToString().Left(1).ToUpper();
	if (!Controls || !Controls->IsPad()) return Cap(X, Y, Label, Size, bDraw);
	TArray<FString> Parts;
	Label.ParseIntoArray(Parts, TEXT(" + "));
	float Pen = X;
	for (int32 At = 0; At < Parts.Num(); ++At)
	{
		if (At)
		{
			const FUiText Plus(EUiFace::Heavy, Size * 0.5f, UiInk::Cream);
			if (bDraw) Text(Pen + Size * 0.22f, Y + Size * 0.16f, TEXT("+"), Plus.Centre());
			Pen += Size * 0.44f;
		}
		const FPadFace* Face = nullptr;
		for (const FPadFace& Each : PadFaces)
			if (Parts[At] == Each.Label) Face = &Each;
		if (!Face)
		{
			Pen += Cap(Pen, Y, Parts[At], Size, bDraw);
			continue;
		}
		if (bDraw)
		{
			const float Radius = Size * 0.47f;
			Disc(Pen + Radius, Y, Radius, Ink(0x11191b));
			Ring(Pen + Radius, Y, Radius, Size * 0.055f, Ink(Face->Color, 0.9f));
			Text(Pen + Radius, Y + Size * 0.215f, Face->Label, FUiText(EUiFace::Heavy, Size * 0.6f, Ink(Face->Color)).Centre());
		}
		Pen += Size * 0.94f;
	}
	return Pen - X;
}

bool FUi::Item(FName Id, float X, float Y, float Width, float Height, bool bEnabled, bool bAdjust)
{
	FBox2f Bounds(ForceInit);
	for (const FVector2f& Corner : {FVector2f(X, Y), FVector2f(X + Width, Y), FVector2f(X + Width, Y + Height), FVector2f(X, Y + Height)})
		Bounds += Moves.Last().TransformPoint(Corner);
	Items.Add({Id, Bounds, bEnabled, bAdjust});
	return Focus == Id;
}
