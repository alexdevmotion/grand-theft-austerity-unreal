#include "AwayBoard.h"

#include "AusterityData.h"
#include "AusterityEvents.h"
#include "Dom/JsonObject.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Fonts/CompositeFont.h"
#include "Rendering/DrawElements.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonSerializer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SLeafWidget.h"

namespace
{
	/** The interface's own typefaces, read from the same files. */
	FSlateFontInfo Face(bool bHeavy, float Size)
	{
		static TSharedPtr<FStandaloneCompositeFont> Faces;
		if (!Faces)
		{
			Faces = MakeShared<FStandaloneCompositeFont>();
			for (const auto& [Name, File] : { TPair<FName, FString>(TEXT("Heavy"), TEXT("BarlowCondensed-700")), TPair<FName, FString>(TEXT("Plain"), TEXT("Barlow-600")) })
				{
				FTypefaceEntry& Entry = Faces->DefaultTypeface.Fonts.AddDefaulted_GetRef();
				Entry.Name = Name;
				Entry.Font = FFontData(AusterityData::Path(FString::Printf(TEXT("ui/fonts/%s.ttf"), *File)), EFontHinting::Auto, EFontLoadingPolicy::LazyLoad);
			}
		}
		return FSlateFontInfo(Faces, Size, bHeavy ? TEXT("Heavy") : TEXT("Plain"));
	}

	class SAwayBoard : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SAwayBoard) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&) { SetVisibility(EVisibility::HitTestInvisible); }

		TArray<TPair<TWeakObjectPtr<const UObject>, FAwayBoard>> Boards;
		TArray<FAwayThreat> Coming;

		/** Red wedges on a ring round the middle of the screen, longer and brighter as they close in. */
		int32 Warn(const FGeometry& Space, FSlateWindowElementList& Out, int32 Layer) const
		{
			const FVector2D Screen = Space.GetLocalSize(), Middle = Screen / 2;
			const float K = FMath::Clamp(Screen.Y / 1080, 0.55, 2.0);
			for (const FAwayThreat& One : Coming)
			{
				const FLinearColor Colour = One.bCharging ? FLinearColor(0.95f, 0.1f, 0.03f, 0.45f + 0.5f * One.Near) : FLinearColor(0.95f, 0.62f, 0.13f, 0.35f + 0.4f * One.Near);
				const float Half = 5 + 9 * One.Near;
				for (int32 Ring = 0; Ring < (One.bCharging ? 3 : 2); Ring++)
				{
					TArray<FVector2f> Arc;
					for (int32 I = -6; I <= 6; I++)
					{
						const double Turn = FMath::DegreesToRadians(One.Angle + Half * I / 6.0), Far = (205 + Ring * 9 + (6 - FMath::Abs(I)) * 1.6) * K;
						Arc.Add(FVector2f(Middle + FVector2D(FMath::Sin(Turn), -FMath::Cos(Turn)) * Far));
					}
					FSlateDrawElement::MakeLines(Out, Layer, Space.ToPaintGeometry(), Arc, ESlateDrawEffect::None, Colour * FLinearColor(1, 1, 1, 1 - Ring * 0.25f), true, 5 * K);
				}
			}
			return Layer + 1;
		}

		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(100, 100); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Space, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FAwayBoard* Board = nullptr;
			for (const auto& Entry : Boards)
				if (Entry.Key.IsValid() && !Entry.Value.Title.IsEmpty()) Board = &Entry.Value;
			if (Coming.Num()) Layer = Warn(Space, Out, Layer);
			if (!Board) return Layer;
			const FVector2D Screen = Space.GetLocalSize();
			const float K = FMath::Clamp(Screen.Y / 1080, 0.55, 2.0);
			const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
			const FSlateBrush* White = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
			const auto Fill = [&](FVector2D At, FVector2D Size, const FLinearColor& Colour) {
				FSlateDrawElement::MakeBox(Out, Layer, Space.ToPaintGeometry(FVector2f(Size), FSlateLayoutTransform(FVector2f(At))), White, ESlateDrawEffect::None, Colour);
			};
			// Slate sizes type in points at 96 dpi.
			const auto Wide = [&](const FString& Text, bool bHeavy, float Size) { return Measure->Measure(Text, Face(bHeavy, Size * K * 0.75f)).X; };
			const auto Write = [&](const FString& Text, FVector2D At, bool bHeavy, float Size, const FLinearColor& Colour) {
				FSlateDrawElement::MakeText(Out, Layer + 1, Space.ToPaintGeometry(FVector2f(Screen), FSlateLayoutTransform(FVector2f(At))), Text, Face(bHeavy, Size * K * 0.75f), ESlateDrawEffect::None, Colour);
			};
			const FLinearColor Ink(0.93f, 0.9f, 0.82f), Dim(0.62f, 0.6f, 0.55f), Gold(0.95f, 0.62f, 0.13f), Back(0.012f, 0.012f, 0.014f, 0.84f);
			const float Left = 118 * K, Side = FMath::Max(Wide(Board->Value, true, 40), FMath::Max(Wide(Board->Right, true, 21), Wide(Board->RightUnder, true, 21)));
			const bool bLine = Board->Stops.Num() > 1;
			const float Middle = FMath::Max(FMath::Max(Wide(Board->Title, true, 38), Wide(Board->Over, false, 16)), (bLine ? 420.f : 180.f) * K);
			const float Width = Left + Middle + (Side > 0 ? 36 * K + Side : 0) + 26 * K, High = (bLine ? 118 : 86) * K;
			const FVector2D At((Screen.X - Width) / 2, 26 * K);
			Fill(At, FVector2D(Width, High), Back);
			Fill(At, FVector2D(94 * K, High), Board->Colour);
			Write(Board->Badge, At + FVector2D((94 * K - Wide(Board->Badge, true, 46)) / 2, High / 2 - 32 * K), true, 46, Ink);
			Write(Board->Over, At + FVector2D(Left, 9 * K), false, 16, Dim);
			Write(Board->Count > 0 ? FString::FromInt(Board->Count) : Board->Title, At + FVector2D(Left, 26 * K), true, 38, Ink);
			const float Right = At.X + Width - 26 * K;
			if (!Board->Value.IsEmpty()) Write(Board->Value, FVector2D(Right - Wide(Board->Value, true, 40), At.Y + 22 * K), true, 40, Gold);
			if (!Board->Right.IsEmpty()) Write(Board->Right, FVector2D(Right - Side, At.Y + 13 * K), true, 21, Ink);
			if (!Board->RightUnder.IsEmpty()) Write(Board->RightUnder, FVector2D(Right - Side, At.Y + 43 * K), true, 21, Dim);
			if (bLine)
			{
				const float Y = At.Y + 90 * K, X = At.X + Left + 6 * K, Step = (Width - Left - 40 * K) / (Board->Stops.Num() - 1);
				Fill(FVector2D(X, Y), FVector2D(Step * (Board->Stops.Num() - 1), 3 * K), Dim * 0.6f);
				for (int32 I = 0; I < Board->Stops.Num(); I++) Fill(FVector2D(X + Step * I - 5 * K, Y - 4 * K), FVector2D(11 * K, 11 * K), Ink);
				if (Board->At >= 0) Fill(FVector2D(X + Step * Board->At - 9 * K, Y - 7 * K), FVector2D(19 * K, 17 * K), Gold);
			}
			if (Board->Progress >= 0)
			{
				Fill(At + FVector2D(0, High), FVector2D(Width, 5 * K), Back);
				Fill(At + FVector2D(0, High), FVector2D(Width * FMath::Min(1.f, Board->Progress), 5 * K), Gold);
			}
			const FString Hint = !Board->Bend.IsEmpty() && Board->Hint.IsEmpty() ? FString::Printf(TEXT("%s   %s   %d m"), Board->Bend == TEXT("straight") ? TEXT("↑") : Board->bLeft ? TEXT("←") : TEXT("→"), *Board->Said, Board->Metres) : Board->Hint;
			if (!Hint.IsEmpty())
			{
				const float Long = Wide(Hint, false, 19) + 30 * K;
				const FVector2D Where((Screen.X - Long) / 2, At.Y + High + 12 * K);
				Fill(Where, FVector2D(Long, 34 * K), Back);
				Write(Hint, Where + FVector2D(15 * K, 4 * K), false, 19, Ink);
			}
			return Layer + 2;
		}
	};

	TMap<TWeakObjectPtr<const UWorld>, TSharedPtr<SAwayBoard>> Open;

	/** The interface draws these when it is there. The widget above is for a game without one. */
	bool Listens(const UObject* Context, const TCHAR* Name)
	{
		UAusterityEvents* Events = UAusterityEvents::Get(Context);
		return Events && Events->On(Name).IsBound();
	}

	void Tell(const UObject* Context, const TCHAR* Name, FName Id, double Value, const TSharedRef<FJsonObject>& Model)
	{
		FAusterityEvent Event;
		Event.Name = Name;
		Event.Id = Id;
		Event.Value = Value;
		const auto Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Event.Text);
		FJsonSerializer::Serialize(Model, Writer);
		UAusterityEvents::Send(Context, Event);
	}

	TSharedRef<FJsonObject> Model(const FAwayBoard& Board)
	{
		const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
		const auto Word = [&](const TCHAR* Field, const FString& Text) { if (!Text.IsEmpty()) Out->SetStringField(Field, Text); };
		Word(TEXT("badge"), Board.Badge);
		Word(TEXT("over"), Board.Over);
		Word(TEXT("title"), Board.Title);
		Word(TEXT("value"), Board.Value);
		Word(TEXT("right"), Board.Right);
		Word(TEXT("rightUnder"), Board.RightUnder);
		Word(TEXT("hint"), Board.Hint);
		const FColor Tone = Board.Colour.ToFColorSRGB();
		Out->SetNumberField(TEXT("tone"), Tone.R << 16 | Tone.G << 8 | Tone.B);
		if (Board.Stops.Num())
		{
			TArray<TSharedPtr<FJsonValue>> Stops;
			for (const FString& Each : Board.Stops) Stops.Add(MakeShared<FJsonValueString>(Each));
			Out->SetArrayField(TEXT("stops"), Stops);
			Out->SetNumberField(TEXT("at"), Board.At);
		}
		Out->SetNumberField(TEXT("progress"), Board.Progress);
		Out->SetNumberField(TEXT("count"), Board.Count);
		if (!Board.Bend.IsEmpty())
		{
			Word(TEXT("bend"), Board.Bend);
			Word(TEXT("said"), Board.Said);
			Word(TEXT("english"), Board.English);
			Out->SetBoolField(TEXT("left"), Board.bLeft);
			Out->SetNumberField(TEXT("metres"), Board.Metres);
		}
		return Out;
	}
}

namespace AwayBoard
{
	void Show(const UObject* Owner, const FAwayBoard& Board)
	{
		const UWorld* World = Owner->GetWorld();
		if (!World || !World->GetGameViewport() || !FSlateApplication::IsInitialized()) return;
		TSharedPtr<SAwayBoard>& Widget = Open.FindOrAdd(World);
		if (!Widget)
		{
			Widget = SNew(SAwayBoard);
			if (!Listens(Owner, TEXT("strip"))) World->GetGameViewport()->AddViewportWidgetContent(Widget.ToSharedRef(), 12);
		}
		auto* Mine = Widget->Boards.FindByPredicate([Owner](const auto& E) { return E.Key == Owner; });
		if (!Mine) Mine = &Widget->Boards.Emplace_GetRef(Owner, FAwayBoard());
		if (Mine->Value == Board) return;
		Mine->Value = Board;
		Tell(Owner, TEXT("strip"), Owner->GetFName(), !Board.Title.IsEmpty(), Model(Board));
		Widget->Invalidate(EInvalidateWidgetReason::Paint);
	}

	void Threats(const UObject* Context, const TArray<FAwayThreat>& Next)
	{
		if (!Open.Contains(Context->GetWorld()))
		{
			if (Next.IsEmpty()) return;
			Show(Context, FAwayBoard());
		}
		const TSharedPtr<SAwayBoard> Widget = Open.FindRef(Context->GetWorld());
		if (!Widget || (Next.IsEmpty() && Widget->Coming.IsEmpty())) return;
		Widget->Coming = Next;
		const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
		TArray<TSharedPtr<FJsonValue>> From;
		for (const FAwayThreat& Each : Next)
		{
			const TSharedRef<FJsonObject> One = MakeShared<FJsonObject>();
			One->SetNumberField(TEXT("angle"), Each.Angle);
			One->SetNumberField(TEXT("near"), Each.Near);
			One->SetBoolField(TEXT("runs"), Each.bCharging);
			From.Add(MakeShared<FJsonValueObject>(One));
		}
		Out->SetArrayField(TEXT("from"), From);
		Tell(Context, TEXT("threat"), NAME_None, Next.Num(), Out);
		Widget->Invalidate(EInvalidateWidgetReason::Paint);
	}

	void Hide(const UObject* Owner)
	{
		if (Open.Contains(Owner->GetWorld())) Show(Owner, FAwayBoard());
	}

	void Close(const UWorld* World)
	{
		TSharedPtr<SAwayBoard> Widget;
		if (!Open.RemoveAndCopyValue(World, Widget) || !World->GetGameViewport()) return;
		World->GetGameViewport()->RemoveViewportWidgetContent(Widget.ToSharedRef());
	}
}
