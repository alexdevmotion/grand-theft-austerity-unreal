#include "UiPrint.h"

#include "AusterityControls.h"
#include "AusterityData.h"
#include "Dom/JsonObject.h"
#include "Internationalization/Regex.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

FString UiPrint::Upper(const FString& String)
{
	FString Out = String;
	for (TCHAR& Char : Out)
	{
		if (Char == TEXT('ă')) Char = TEXT('Ă');
		else if (Char == TEXT('â')) Char = TEXT('Â');
		else if (Char == TEXT('î')) Char = TEXT('Î');
		else if (Char == TEXT('ș') || Char == TEXT('ş')) Char = TEXT('Ș');
		else if (Char == TEXT('ț') || Char == TEXT('ţ')) Char = TEXT('Ț');
		else Char = FChar::ToUpper(Char);
	}
	return Out;
}

void UiPrint::Sheet(FUi& Ui, float X, float Y, float Width, float Height, float Seed, float Alpha, const FLinearColor& Tint)
{
	Ui.Shadow(X + 4, Y + 10, Width - 4, Height, FMath::Min(38.f, FMath::Min(Width, Height) * 0.3f), 0.55f * Alpha);
	// The sheet is 1024 units of stock per texture, so the grain keeps its size.
	const float Part = 1.f / 1100;
	const FVector2f Size(FMath::Min(1.f, Width * Part), FMath::Min(1.f, Height * Part));
	const FVector2f From((1 - Size.X) * UiMath::Hash(Seed + 0.3f), (1 - Size.Y) * UiMath::Hash(Seed + 1.7f));
	Ui.Image(TEXT("paper"), X, Y, Width, Height, Fade(Tint, Alpha), FBox2f(From, From + Size));
	Ui.Box(X, Y, Width, 1.2f, Ink(0xffffff, 0.45f * Alpha));
	Ui.Box(X, Y + Height - 1.6f, Width, 1.6f, Ink(0x6b5a33, 0.4f * Alpha));
	Ui.Box(X + Width - 1.2f, Y, 1.2f, Height, Ink(0x6b5a33, 0.25f * Alpha));
}

void UiPrint::Pile(FUi& Ui, float X, float Y, float Width, float Height, int32 Count, float Seed)
{
	for (int32 At = Count; At > 0; --At)
	{
		const float Turn = (UiMath::Hash(Seed + At * 3.1f) - 0.5f) * 1.6f;
		Ui.Push(X + Width / 2 + At * 3, Y + Height / 2 + At * 4, Turn);
		Sheet(Ui, -Width / 2, -Height / 2, Width, Height, Seed + At * 7, 1, Ink(0xe6dcc4));
		Ui.Pop();
	}
}

float UiPrint::Stamp(FUi& Ui, float X, float Y, const FString& Text, float Size, float Turn, float Since, const FLinearColor& Color, bool bWorn)
{
	if (Text.IsEmpty() || Since < 0) return 0;
	const FString Shout = Upper(Text);
	FUiText Style(EUiFace::Big, Size, Fade(Color, 0.86f), 0.06f);
	const float Width = Ui.Measure(Shout, Style) + Size * 0.9f;
	const float Height = Size * 1.42f;
	const float Strike = Ui.bReducedMotion ? 1 : FMath::Clamp(Since / 0.16f, 0.f, 1.f);
	Ui.Push(X, Y, Turn, FMath::Lerp(1.9f, 1.f, Strike * Strike));
	Ui.PushFade(FMath::Clamp(Strike * 1.4f, 0.f, 1.f));
	Ui.RoundFrame(-Width / 2, -Height / 2, Width, Height, Size * 0.14f, Size * 0.075f, Style.Color);
	Ui.RoundFrame(-Width / 2 + Size * 0.13f, -Height / 2 + Size * 0.13f, Width - Size * 0.26f, Height - Size * 0.26f, Size * 0.08f, Size * 0.025f, Style.Color);
	Ui.Text(0, Size * 0.355f, Shout, Style.Centre());
	if (bWorn) Ui.Cover(TEXT("flecks"), -Width / 2, -Height / 2, Width, Height, UiInk::Paper, FVector2f(UiMath::Hash(Size + X), 0.4f), 1.4f);
	Ui.PopFade();
	Ui.Pop();
	return Width;
}

void UiPrint::Rule(FUi& Ui, float X, float Y, float Width, const FLinearColor& Color, float Thick)
{
	Ui.Box(X, Y - Thick / 2, Width, Thick, Color);
}

void UiPrint::Leader(FUi& Ui, float X, float Y, float Width, const FLinearColor& Color)
{
	for (float At = 0; At < Width; At += 7) Ui.Box(X + At, Y - 1, 2, 2, Color);
}

namespace
{
	bool IsPad(const FUi& Ui) { return Ui.Controls && Ui.Controls->IsPad(); }
}

float UiPrint::Hints(FUi& Ui, float X, float Y, TConstArrayView<FHint> Row, const FUiText& Style, EUiAlign Align)
{
	const float Size = Style.Size * 1.5f;
	const auto Run = [&](float Pen, bool bDraw)
	{
		const float Start = Pen;
		for (int32 At = 0; At < Row.Num(); ++At)
		{
			if (At) Pen += Style.Size * 1.3f;
			const FString& Name = Row[At].Key;
			if (Name.StartsWith(TEXT("=")))
			{
				FString Keyboard = Name.Mid(1), Pad;
				if (!Keyboard.Split(TEXT("|"), &Keyboard, &Pad)) Pad = Keyboard;
				TArray<FString> Caps;
				(IsPad(Ui) ? Pad : Keyboard).ParseIntoArray(Caps, TEXT(" "));
				for (const FString& Cap : Caps) Pen += Ui.Cap(Pen, Y, Cap, Size, bDraw) + 4;
			}
			else Pen += Ui.Key(Pen, Y, FName(Name), Size, bDraw) + 4;
			Pen += Style.Size * 0.3f;
			if (bDraw) Ui.Text(Pen, Y + Style.Size * 0.35f, Row[At].Label, Style);
			Pen += Ui.Measure(Row[At].Label, Style);
		}
		return Pen - Start;
	};
	const float Width = Run(0, false);
	Run(Align == EUiAlign::Left ? X : Align == EUiAlign::Centre ? X - Width / 2 : X - Width, true);
	return Width;
}

namespace
{
	/** The control that has this letter by default. The steering keys stay letters, a pad has a stick for them. */
	FName Whose(const FString& Letter, bool bDriving)
	{
		struct FLetter { FString Key; FName Id; FString Group; };
		static const TArray<FLetter> Letters = []
		{
			TArray<FLetter> Out;
			for (const UiJson::FObject& Each : UiJson::List(AusterityData::Load(TEXT("ui/controls.json")), TEXT("bindings")))
				for (const TCHAR* Field : {TEXT("key"), TEXT("spare")})
					if (const FString Name = UiJson::Str(Each, Field); !Name.IsEmpty() && UiJson::Str(Each, TEXT("axis")).IsEmpty())
						Out.Add({UAusterityControls::KeyName(FKey(*Name)), FName(UiJson::Str(Each, TEXT("id"))), UiJson::Str(Each, TEXT("group"))});
			return Out;
		}();
		const FLetter* Best = nullptr;
		int32 Rank = 9;
		for (const FLetter& Each : Letters)
		{
			if (Each.Key != Letter) continue;
			const bool bWheel = Each.Group == TEXT("Driving");
			const int32 Next = bWheel == bDriving && Each.Group != TEXT("Anywhere") ? 0 : Each.Group == TEXT("Anywhere") ? 1 : 2;
			if (Next < Rank) { Rank = Next; Best = &Each; }
		}
		return Best ? Best->Id : NAME_None;
	}

	/** Takes the letter off the front and says whose it is. */
	FName Owner(FString& Words, bool bDriving)
	{
		FString Letter, Rest;
		if (!Words.Split(TEXT("  "), &Letter, &Rest) || Letter.Len() > 5) return NAME_None;
		const FName Id = Whose(Letter, bDriving);
		if (!Id.IsNone()) Words = Rest.TrimStart();
		return Id;
	}

	/** "Get out with F and press E." The map has keys of its own, and so has the țambal. */
	FString Inside(const FString& Words)
	{
		static const FRegexPattern Letters(TEXT("(?:(?<=[Pp]ress |[Hh]old |[Tt]ime |with |[Tt]ap | or )([A-Z]|[1-8]|Space)(?=[ ,.]|$)(?! to [0-9])|(?:(?<=^)|(?<=\\. )|(?<=   ))([A-Z])(?= (?:to|for|opens|leaves|calls|clears|toggles)\\b))"));
		if (Words.Contains(TEXT("map and press")) || Words.Contains(TEXT("S, D"))) return Words;
		FString Out;
		int32 From = 0;
		FRegexMatcher Each(Letters, Words);
		while (Each.FindNext())
		{
			const int32 At = Each.GetMatchBeginning(), End = Each.GetMatchEnding();
			const FName Id = Whose(Words.Mid(At, End - At), false);
			if (Id.IsNone()) continue;
			Out += Words.Mid(From, At - From) + TEXT("{") + Id.ToString() + TEXT("}");
			From = End;
		}
		return Out + Words.Mid(From);
	}
}

TArray<UiPrint::FHint> UiPrint::Spoken(const FString& Words, bool bDriving)
{
	TArray<FString> Parts;
	Words.ParseIntoArray(Parts, TEXT("   ·   "));
	TArray<FHint> Out;
	for (FString& Each : Parts)
	{
		const FName Id = Owner(Each, bDriving);
		Out.Add({Id.IsNone() ? TEXT("=") : Id.ToString(), Each});
	}
	return Out;
}

FString UiPrint::Keyed(const FString& Words, bool bDriving)
{
	FString Out, Left = Words;
	while (!Left.IsEmpty())
	{
		// Up to the next slash or dot between two thoughts.
		int32 End = Left.Len();
		for (const TCHAR* Mark : {TEXT("   /   "), TEXT("   ·   ")})
			if (const int32 At = Left.Find(Mark, ESearchCase::CaseSensitive); At != INDEX_NONE) End = FMath::Min(End, At);
		FString Part = Left.Left(End);
		const FName Id = Owner(Part, bDriving);
		if (!Id.IsNone()) Out += TEXT("{") + Id.ToString() + TEXT("} ");
		Out += Inside(Part) + Left.Mid(End, 7);
		Left.RightChopInline(FMath::Min(Left.Len(), End + 7));
	}
	return Out;
}

UiPrint::FHint UiPrint::Accept(const FString& Label) { return {TEXT("=E|A"), Label}; }
UiPrint::FHint UiPrint::BackOut(const FString& Label) { return {TEXT("=Esc|B"), Label}; }
UiPrint::FHint UiPrint::Arrows(const FString& Label) { return {TEXT("=↑ ↓|↑ ↓"), Label}; }

void UiPrint::Board(FUi& Ui)
{
	Ui.Box(0, 0, Ui.W, Ui.H, Ink(0x0d1518));
	Ui.Cover(TEXT("plaster"), 0, 0, Ui.W, Ui.H, Ink(0x5d7a80, 0.34f));
	Ui.Image(TEXT("vignette"), 0, 0, Ui.W, Ui.H, Ink(0x000000, 0.75f));
}

// Models

UiJson::FObject UiJson::Parse(const FString& Text)
{
	FObject Out;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Out) || !Out) return MakeShared<FJsonObject>();
	return Out;
}

FString UiJson::Str(const FObject& Object, const TCHAR* Field, const FString& Or)
{
	FString Out;
	return Object && Object->TryGetStringField(Field, Out) ? Out : Or;
}

double UiJson::Num(const FObject& Object, const TCHAR* Field, double Or)
{
	double Out = 0;
	return Object && Object->TryGetNumberField(Field, Out) ? Out : Or;
}

bool UiJson::Flag(const FObject& Object, const TCHAR* Field, bool bOr)
{
	bool bOut = false;
	return Object && Object->TryGetBoolField(Field, bOut) ? bOut : bOr;
}

UiJson::FObject UiJson::Obj(const FObject& Object, const TCHAR* Field)
{
	const TSharedPtr<FJsonObject>* Out = nullptr;
	return Object && Object->TryGetObjectField(Field, Out) ? *Out : MakeShared<FJsonObject>();
}

TArray<UiJson::FObject> UiJson::List(const FObject& Object, const TCHAR* Field)
{
	TArray<FObject> Out;
	const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
	if (Object && Object->TryGetArrayField(Field, Values))
		for (const TSharedPtr<FJsonValue>& Value : *Values)
		{
			const TSharedPtr<FJsonObject>* Each = nullptr;
			if (Value && Value->TryGetObject(Each)) Out.Add(*Each);
		}
	return Out;
}

TArray<double> UiJson::Numbers(const FObject& Object, const TCHAR* Field)
{
	TArray<double> Out;
	const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
	if (Object && Object->TryGetArrayField(Field, Values))
		for (const TSharedPtr<FJsonValue>& Value : *Values) Out.Add(Value ? Value->AsNumber() : 0);
	return Out;
}

TArray<FString> UiJson::Strings(const FObject& Object, const TCHAR* Field)
{
	TArray<FString> Out;
	if (Object) Object->TryGetStringArrayField(Field, Out);
	return Out;
}

FString UiJson::Write(const TSharedRef<FJsonObject>& Object)
{
	FString Out;
	const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out);
	FJsonSerializer::Serialize(Object, Writer);
	return Out;
}
