#include "UiConsoles.h"
#include "UiPages.h"
#include "UiPanel.h"

using namespace UiPrint;

namespace
{
	struct FFigure
	{
		FString Label, Value, Unit;
	};

	TArray<FFigure> Figures(const UiJson::FObject& Print, const TCHAR* Field)
	{
		TArray<FFigure> Out;
		for (const UiJson::FObject& Each : UiJson::List(Print, Field))
			Out.Add({UiJson::Str(Each, TEXT("label")), UiJson::Str(Each, TEXT("value")), UiJson::Str(Each, TEXT("unit"))});
		return Out;
	}

	/** Ruled boxes with a label and a figure in each. */
	float Cells(FUi& Ui, float X, float Y, float Width, const TArray<FFigure>& Row, float Size, bool bDraw = true)
	{
		const float Tall = Size * 1.02f + 50;
		if (!bDraw || !Row.Num()) return Row.Num() ? Tall : 0;
		Rule(Ui, X, Y, Width, UiInk::Print, 2.4f);
		Rule(Ui, X, Y + Tall, Width, UiInk::Print, 2.4f);
		const float Each = Width / Row.Num();
		for (int32 At = 0; At < Row.Num(); ++At)
		{
			const float Middle = X + Each * (At + 0.5f);
			if (At) Ui.Box(X + Each * At - 0.8f, Y, 1.6f, Tall, Ink(0x182f36, 0.6f));
			Ui.Text(Middle, Y + 25, Upper(Row[At].Label), Caps(13.5f, UiInk::Print).Centre());
			const FUiText Figure = Head(Size), Unit = Head(Size * 0.46f);
			const float Gap = Row[At].Unit.IsEmpty() ? 0 : 7;
			const float Wide = Ui.Measure(Row[At].Value, Figure) + Gap + Ui.Measure(Row[At].Unit, Unit);
			const float Fit = FMath::Min(1.f, (Each - 20) / Wide);
			const float Start = Middle - Wide * Fit / 2, Base = Y + 34 + Size * 0.86f;
			const float Used = Ui.Text(Start, Base, Row[At].Value, Head(Size * Fit));
			if (Gap) Ui.Text(Start + Used + Gap * Fit, Base, Row[At].Unit, Head(Size * 0.46f * Fit));
		}
		return Tall;
	}

	/** Fan-fold paper from the block's only printer. */
	void FanFold(FUi& Ui, float X, float Y, float Width, float Height, float Seed)
	{
		Sheet(Ui, X, Y, Width, Height, Seed, 1, Ink(0xf1efdf));
		for (float At = 12; At < Height - 6; At += 24)
		{
			Ui.Disc(X + 13, Y + At, 4.6f, Ink(0x2a2f2c, 0.75f));
			Ui.Disc(X + Width - 13, Y + At, 4.6f, Ink(0x2a2f2c, 0.75f));
		}
		for (float At = 4; At < Height; At += 9)
		{
			Ui.Box(X + 27, Y + At, 1.2f, 4.5f, Ink(0x7d7455, 0.5f));
			Ui.Box(X + Width - 28, Y + At, 1.2f, 4.5f, Ink(0x7d7455, 0.5f));
		}
	}

	/** Mara's bill. */
	class FBill : public FUiPanel
	{
	public:
		using FUiPanel::FUiPanel;

	private:
		virtual float Dim() const override { return 0.72f; }

		virtual void Draw(FUi& Ui) override
		{
			constexpr float Width = 700, Pad = 46;
			const float Inner = Width - 2 * Pad;
			const TArray<FFigure> Row = Figures(Print, TEXT("consumption")), Notes = Figures(Print, TEXT("notes"));
			const FString Pencil = UiJson::Str(Print, TEXT("pencil")), PencilEnglish = UiJson::Str(Print, TEXT("pencilEnglish"));
			const FString NotesEnglish = UiJson::Str(Print, TEXT("notesEnglish"));
			const FUiText Lead = FUiText(EUiFace::Hand, 27, UiInk::Pencil).Spaced(1.12f);
			const FUiText Small = Copy(15.5f, Fade(UiInk::Print, 0.66f)).Spaced(1.28f);

			const float LeftSide = Inner * 0.55f, RightSide = Inner * 0.4f;
			float NotesTall = Notes.Num() * 49.f;
			if (bEnglish && !NotesEnglish.IsEmpty()) NotesTall += Ui.Block(0, 0, LeftSide, NotesEnglish, Small, false) + 6;
			float PencilTall = Ui.Block(0, 0, RightSide, Pencil, Lead, false) + 34;
			if (bEnglish) PencilTall += Ui.Block(0, 0, RightSide, PencilEnglish, Small, false);
			const float Middle = FMath::Max(NotesTall, PencilTall) + 8;

			const float HeadTall = PaintHead(Ui, 0, 0, Inner, 74, false), SpeechTall = PaintSpeech(Ui, 0, 0, Inner, 22, false);
			const float CellsTall = Cells(Ui, 0, 0, Inner, Row, 62, false), MessageTall = PaintMessage(Ui, 0, 0, Inner, false);
			const float ChoiceTall = PaintChoices(Ui, 0, 0, Inner, false);
			const float Height = 36 + HeadTall + 12 + SpeechTall + 14 + CellsTall + 18 + Middle + 66 + (MessageTall ? MessageTall + 12 : 0) + ChoiceTall + 34;

			const float X = Ui.W - Width - 84;
			const float Y = FMath::Max(24.f, (Ui.H - 46 - Height) / 2);

			PaintTable(Ui, X - 586, Y + 10);

			const float In = Drop(0.1f);
			Ui.Push(X + Width / 2 + Shake(), Y + Height / 2 + (1 - In) * 700, (1 - In) * 9 + 0.45f);
			Ui.Push(-Width / 2, -Height / 2);
			Pile(Ui, 0, 0, Width, Height, 2, 5);
			Sheet(Ui, 0, 0, Width, Height, 1);
			Ui.Image(TEXT("stain"), Width - 250, Height - 470, 300, 300, Ink(0x8a5a2c, 0.2f));

			float Pen = 36;
			Pen += PaintHead(Ui, Pad, Pen, Inner, 74) + 12;
			Pen += PaintSpeech(Ui, Pad, Pen, Inner, 22) + 14;
			const float CellTop = Pen;
			Pen += Cells(Ui, Pad, Pen, Inner, Row, 62) + 18;

			// The complaint and what the app said.
			float Down = Pen;
			for (const FFigure& Note : Notes)
			{
				Ui.Text(Pad, Down + 13, Upper(Note.Label), Caps(12.5f));
				Ui.Fit(Pad, Down + 35, LeftSide, Note.Value, Typed(20));
				Down += 49;
			}
			if (bEnglish && !NotesEnglish.IsEmpty()) Ui.Block(Pad, Down, LeftSide, NotesEnglish, Small);

			// Mara's pencil. The number they need is ringed.
			const float Wrote = Stage->IsReduced() ? 1 : UiMath::Ramp(Age, 0.55f, 0.95f);
			if (Wrote > 0 && Row.Num())
			{
				Ui.PushFade(Wrote);
				const float Each = Inner / Row.Num();
				Ui.Sprite(TEXT("pencil_ring"), Pad + Inner - Each / 2, CellTop + CellsTall * 0.63f, Each * 0.98f, 92, -3, UiInk::Pencil);
				Ui.Push(Pad + Inner - RightSide, Pen + 4, -2.2f);
				const float Used = Ui.Block(0, 0, RightSide, Pencil, Lead);
				Ui.Text(RightSide - 6, Used + 22, UiJson::Str(Print, TEXT("pencilSigned")), Lead.At(30).Right());
				if (bEnglish) Ui.Block(0, Used + 32, RightSide, PencilEnglish, Small.In(Fade(UiInk::Pencil, 0.85f)));
				Ui.Pop();
				Ui.PopFade();
			}
			Pen += Middle;

			Rule(Ui, Pad, Pen + 2, Inner, UiInk::Print, 2.4f);
			Ui.Text(Pad + Inner, Pen + 47, Balance, Head(46, UiInk::PrintRed).Right());
			Stamp(Ui, Pad + 138, Pen + 32, Struck, 33, -5, Age - 0.75f);
			Pen += 66;
			if (MessageTall) Pen += PaintMessage(Ui, Pad, Pen, Inner) + 12;
			PaintChoices(Ui, Pad, Pen, Inner);
			Ui.Pop();
			Ui.Pop();
			PaintKeys(Ui, X + Width, Y + Height + 34, EUiAlign::Right);
		}

		/** The whole entrance, one line each. */
		void PaintTable(FUi& Ui, float X, float Y)
		{
			const TArray<UiJson::FObject> Rows = UiJson::List(Print, TEXT("rows"));
			if (!Rows.Num()) return;
			constexpr float Width = 640;
			const float Row = FMath::Clamp(620.f / Rows.Num(), 26.f, 38.f);
			const float Height = 172 + Rows.Num() * Row + 130;
			const float In = Drop();
			Ui.Push(X + Width / 2, Y + Height / 2 + (1 - In) * 760, -1.9f - (1 - In) * 6);
			Ui.Push(-Width / 2, -Height / 2);
			FanFold(Ui, 0, 0, Width, Height, 31);
			const FUiText Type = Typed(18.5f);
			const float Columns[] = {46, 104, 336, 432, 560};
			Ui.Text(46, 48, TEXT("ASOCIAȚIA DE LOCATARI BLOC 32"), Typed(20));
			Ui.Text(46, 74, TEXT("SCARA B     PAG. 1 DIN 1     TOTAL OBLIGATORIU"), Typed(15, Fade(UiInk::Print, 0.75f)));
			Rule(Ui, 46, 96, Width - 126, UiInk::Print, 2);
			const TCHAR* Heads[] = {TEXT("AP."), TEXT("TITULAR"), TEXT("PERS."), TEXT("APĂ M³"), TEXT("DE PLATĂ")};
			for (int32 At = 0; At < 5; ++At)
				Ui.Text(Columns[At], 119, Heads[At], At < 2 ? Typed(15.5f) : Typed(15.5f).Right());
			Rule(Ui, 46, 132, Width - 126, UiInk::Print, 2);
			float Pen = 140;
			float Ringed = -1;
			for (int32 At = 0; At < Rows.Num(); ++At)
			{
				if (At % 2) Ui.Box(38, Pen, Width - 110, Row, Ink(0x5f9a7c, 0.13f));
				const bool bOurs = UiJson::Flag(Rows[At], TEXT("marked"));
				const float Base = Pen + Row * 0.5f + 6;
				const FUiText Tone = bOurs ? Type.In(UiInk::PrintRed) : Type;
				Ui.Text(Columns[0], Base, UiJson::Str(Rows[At], TEXT("ap")), Tone);
				Ui.Fit(Columns[1], Base, 178, UiJson::Str(Rows[At], TEXT("name")), Tone);
				FString Persons = UiJson::Str(Rows[At], TEXT("persons"));
				Ui.Text(Columns[2], Base, Persons, Tone.Right());
				Ui.Text(Columns[3], Base, UiJson::Str(Rows[At], TEXT("water")), Tone.Right());
				Ui.Text(Columns[4], Base, UiJson::Str(Rows[At], TEXT("due")), Tone.Right());
				if (bOurs) Ringed = Pen + Row / 2;
				Pen += Row;
			}
			Rule(Ui, 46, Pen + 8, Width - 126, UiInk::Print, 2);
			const float Wrote = Stage->IsReduced() ? 1 : UiMath::Ramp(Age, 0.35f, 0.6f);
			if (Ringed > 0) Ui.Sprite(TEXT("pencil_ring"), 302, Ringed, 566, Row * 1.9f, -0.6f, Fade(UiInk::Pencil, Wrote));
			Ui.Text(46, Pen + 42, TEXT("Administrator,"), Typed(16));
			Ui.Image(TEXT("signature"), 60, Pen + 44, 190, 70, Fade(UiInk::Pencil, 0.9f));
			Ui.Sprite(TEXT("stamp_block"), 440, Pen + 70, 140, 140, -11, Ink(0x3a4a86, 0.72f));
			Ui.Pop();
			Ui.Pop();
		}
	};

	/** The Ministry's register, with Ilie's slip lying on it. */
	class FRegister : public FUiPanel
	{
	public:
		using FUiPanel::FUiPanel;

	private:
		virtual float Dim() const override { return 0.8f; }

		virtual void Draw(FUi& Ui) override
		{
			constexpr float Width = 1060, Pad = 58;
			const float Inner = Width - 2 * Pad;
			const TArray<UiJson::FObject> Entries = UiJson::List(Print, TEXT("entries"));
			const float HeadTall = PaintHead(Ui, 0, 0, Inner * 0.62f, 62, false), SpeechTall = PaintSpeech(Ui, 0, 0, Inner, 21, false);
			const float MessageTall = PaintMessage(Ui, 0, 0, Inner, false);
			const float Height = 40 + HeadTall + 10 + SpeechTall + 24 + 40 + Entries.Num() * 82 + (MessageTall ? MessageTall + 20 : 16) + 34;
			const float X = FMath::Max(430.f, FMath::Min((Ui.W - Width) / 2 + 220, Ui.W - Width - 90));
			const float Y = FMath::Max(24.f, (Ui.H - 40 - Height) / 2);
			const float In = Drop();
			Ui.Push(X + Width / 2 + Shake(), Y + Height / 2 + (1 - In) * 760, (1 - In) * 5 - 0.3f);
			Ui.Push(-Width / 2, -Height / 2);

			// Boards, the block of pages and the open one.
			Ui.Shadow(-26, -16, Width + 52, Height + 40, 46, 0.7f);
			Ui.Round(-22, -16, Width + 44, Height + 36, 9, Ink(0x4d1f1c));
			Ui.Round(-18, -12, Width + 36, Height + 28, 7, Ink(0x6a2a25));
			for (int32 At = 5; At > 0; --At) Ui.Box(At * 1.6f, At * 2.2f, Width, Height, At % 2 ? Ink(0xcfc3a2) : Ink(0xe4d9ba));
			Sheet(Ui, 0, 0, Width, Height, 12);
			Ui.WashAcross(0, 0, 70, Height, Ink(0x5b4824, 0.38f), Ink(0x5b4824, 0));
			Ui.Box(Pad - 14, 0, 1.6f, Height, Ink(0xa4352a, 0.5f));

			float Pen = 40;
			Pen += PaintHead(Ui, Pad, Pen, Inner * 0.62f, 62) + 10;
			Pen += PaintSpeech(Ui, Pad, Pen, Inner, 21) + 24;

			const float Serial = Pad + Inner - 24;
			Ui.Text(Pad + 60, Pen + 22, TEXT("CONSUMATOR"), Caps(13.5f, UiInk::Print));
			Ui.Text(Pad + Inner * 0.66f, Pen + 22, TEXT("CONSUM"), Caps(13.5f, UiInk::Print).Right());
			Ui.Text(Serial, Pen + 22, TEXT("SERIE APOMETRU"), Caps(13.5f, UiInk::Print).Right());
			Pen += 34;
			Rule(Ui, Pad, Pen, Inner, UiInk::Print, 2.4f);
			for (int32 At = 0; At < Entries.Num(); ++At)
			{
				const UiJson::FObject& Entry = Entries[At];
				const FString Id = UiJson::Str(Entry, TEXT("id"));
				const FChoice* Choice = Choices.FindByPredicate([&](const FChoice& Each) { return Each.Id == Id; });
				const bool bStruck = UiJson::Flag(Entry, TEXT("struck"));
				const bool bOn = Choice && Ui.Item(Choice->Item, Pad, Pen, Inner, 82, Choice->bEnabled && !bStruck);
				if (bOn)
				{
					// The clerk's ruler, laid under the line.
					Ui.Box(Pad, Pen + 1, Inner, 80, Ink(0xffd564, 0.42f));
					Ui.Box(Pad, Pen + 76, Inner, 5, Ink(0xa4352a, 0.9f));
				}
				Rule(Ui, Pad, Pen + 82, Inner, Ink(0x5a7fa0, 0.6f), 1.4f);
				Ui.PushFade(bStruck ? 0.5f : 1);
				Ui.RoundFrame(Pad + 10, Pen + 25, 32, 32, 3, 1.8f, UiInk::Print);
				Ui.Text(Pad + 26, Pen + 48.5f, FString::FromInt(At + 1), FUiText(EUiFace::Heavy, 20, UiInk::Print).Centre());
				Ui.Fit(Pad + 60, Pen + 52, Inner * 0.4f, UiJson::Str(Entry, TEXT("consumer")), FUiText(EUiFace::Big, 31, UiInk::Print));
				Ui.Text(Pad + Inner * 0.66f, Pen + 51, UiJson::Str(Entry, TEXT("volume")), Typed(26).Right());
				Digits(Ui, Serial, Pen + 41, UiJson::Str(Entry, TEXT("serial")), 40);
				Ui.PopFade();
				if (bStruck)
				{
					Ui.Image(TEXT("pencil_line"), Pad + 52, Pen + 32, Inner * 0.32f, 20, UiInk::PrintRed);
					Stamp(Ui, Pad + Inner * 0.47f, Pen + 41, TEXT("Alt consumator"), 23, -4, FMath::Min(Age, ModelAge + 0.2f));
				}
				Pen += 82;
			}
			Pen += 18;
			if (MessageTall) PaintMessage(Ui, Pad, Pen, Inner);
			Ui.Sprite(TEXT("stamp_state"), Width - 130, 96, 150, 150, 12, Ink(0xa4352a, 0.55f));
			Ui.Pop();
			Ui.Pop();

			// The slip.
			const UiJson::FObject Slip = UiJson::Obj(Print, TEXT("counterfoil"));
			const float Late = Drop(0.18f);
			Ui.Push(X - 182 - (1 - Late) * 500, Y + Height * 0.5f, -7 - (1 - Late) * 20);
			Sheet(Ui, -200, -150, 400, 290, 44, 1, Ink(0xe9e3c9));
			Ui.Image(TEXT("tape"), -58, -172, 116, 40, Ink(0xffffff, 0.8f));
			Ui.Text(-168, -104, Upper(UiJson::Str(Slip, TEXT("label"))), Caps(14));
			Rule(Ui, -168, -90, 336, UiInk::PrintRed, 1.6f);
			Ui.Text(-168, -56, TEXT("SERIA"), Caps(13, UiInk::Print));
			Digits(Ui, 168, 6, UiJson::Str(Slip, TEXT("serial")), 74);
			Ui.Image(TEXT("barcode"), -168, 64, 190, 46, Ink(0x182f36, 0.8f));
			Ui.Text(168, 102, TEXT("ap. 16"), Hand(32).Right());
			Ui.Pop();

			PaintKeys(Ui, X + Width, Y + Height + 40, EUiAlign::Right, TEXT("Match"));
		}

		/** Number wheels, as on the meter itself. Right-aligned, centred on Y. */
		static void Digits(FUi& Ui, float Right, float Y, const FString& Serial, float Size)
		{
			const float Cell = Size * 0.86f;
			const float Left = Right - Cell * Serial.Len();
			Ui.Round(Left - 5, Y - Size * 0.62f - 4, Cell * Serial.Len() + 10, Size * 1.24f + 8, 4, Ink(0x2a2f2c));
			for (int32 At = 0; At < Serial.Len(); ++At)
			{
				const float X = Left + Cell * At;
				const bool bLast = At == Serial.Len() - 1;
				Ui.WashDown(X + 2, Y - Size * 0.62f, Cell - 4, Size * 0.62f, Ink(bLast ? 0x7d1d15 : 0x0c1012), Ink(bLast ? 0xb3301f : 0x2b3235));
				Ui.WashDown(X + 2, Y, Cell - 4, Size * 0.62f, Ink(bLast ? 0xb3301f : 0x2b3235), Ink(bLast ? 0x7d1d15 : 0x0c1012));
				Ui.Text(X + Cell / 2, Y + Size * 0.36f, Serial.Mid(At, 1), FUiText(EUiFace::Big, Size, UiInk::Cream).Centre());
			}
		}
	};

	/** The notice on the board when it is all over. */
	class FAccounting : public FUiPanel
	{
	public:
		using FUiPanel::FUiPanel;

	private:
		virtual float Dim() const override { return 0.78f; }

		virtual void Draw(FUi& Ui) override
		{
			constexpr float Width = 760, Pad = 54;
			const float Inner = Width - 2 * Pad;
			const TArray<FFigure> Row = Figures(Print, TEXT("figures"));
			const float HeadTall = PaintHead(Ui, 0, 0, Inner, 72, false), SpeechTall = PaintSpeech(Ui, 0, 0, Inner, 22, false);
			const float CellsTall = Cells(Ui, 0, 0, Inner, Row, 66, false), MessageTall = PaintMessage(Ui, 0, 0, Inner, false);
			const float ChoiceTall = PaintChoices(Ui, 0, 0, Inner, false);
			const float Height = 58 + HeadTall + 10 + SpeechTall + 14 + CellsTall + 92 + (MessageTall ? MessageTall + 12 : 0) + ChoiceTall + 40;
			const float X = Ui.W * 0.56f - Width * 0.3f, Y = FMath::Max(20.f, (Ui.H - 40 - Height) / 2);
			const float In = Drop();

			// The board behind it: wood, felt and what the neighbours left.
			Ui.PushFade(Entered(0.3f));
			const float Left = X - 330, Wide = Width + 470;
			Ui.Shadow(Left, Y - 50, Wide, Height + 80, 40, 0.7f);
			Ui.Cover(TEXT("wood"), Left, Y - 50, Wide, Height + 80, Ink(0xb59a86));
			Ui.Box(Left + 24, Y - 26, Wide - 48, Height + 32, Ink(0x2b4a40));
			Ui.Cover(TEXT("plaster"), Left + 24, Y - 26, Wide - 48, Height + 32, Ink(0x274a3e, 0.75f));
			Ui.PopFade();
			Note(Ui, X - 172, Y + 130, -5, 0xe8d9a8, TEXT("VÂND"), TEXT("reșou, puțin folosit. Iarna."), TEXT("ap. 7"));
			Note(Ui, X - 158, Y + 400, 3.5f, 0xdfe4da, TEXT("ANUNȚ"), TEXT("Vineri se fac probe la apa caldă. Se participă."), TEXT("Comitetul"));

			Ui.Push(X + Width / 2 + Shake(), Y + Height / 2 - (1 - In) * 900, (1 - In) * -6 - 0.5f);
			Ui.Push(-Width / 2, -Height / 2);
			Sheet(Ui, 0, 0, Width, Height, 17);
			Ui.Image(TEXT("pushpin"), Width / 2 - 28, -14, 56, 56);
			float Pen = 58;
			Pen += PaintHead(Ui, Pad, Pen, Inner, 72) + 10;
			Pen += PaintSpeech(Ui, Pad, Pen, Inner, 22) + 14;
			Pen += Cells(Ui, Pad, Pen, Inner, Row, 66) + 14;
			Ui.Text(Pad, Pen + 24, UiJson::Str(Print, TEXT("approved")), Typed(20));
			Ui.Text(Pad, Pen + 52, TEXT("Semnătura:"), Copy(17, Fade(UiInk::Print, 0.7f)));
			Ui.Text(Pad + 96, Pen + 56, UiJson::Str(Print, TEXT("signature")), Hand(36));
			if (bEnglish) Ui.Text(Pad + 200, Pen + 52, UiJson::Str(Print, TEXT("signatureEnglish")), Copy(16, Fade(UiInk::Print, 0.6f)));
			Stamp(Ui, Width - Pad - 110, Pen + 36, Struck.IsEmpty() ? TEXT("S-a dat apă") : Struck, 34, -7, Age - 0.7f);
			Pen += 78;
			if (MessageTall) Pen += PaintMessage(Ui, Pad, Pen, Inner) + 12;
			PaintChoices(Ui, Pad, Pen, Inner);
			Ui.Pop();
			Ui.Pop();
			PaintKeys(Ui, X + Width, Y + Height + 58, EUiAlign::Right);
		}

		static void Note(FUi& Ui, float X, float Y, float Turn, uint32 Color, const TCHAR* Top, const TCHAR* Body, const TCHAR* From)
		{
			Ui.Push(X, Y, Turn);
			Sheet(Ui, -112, -88, 224, 214, X, 1, Ink(Color));
			Ui.Image(TEXT("pushpin"), -20, -104, 40, 40);
			Ui.Text(0, -34, Top, FUiText(EUiFace::Big, 32, UiInk::PrintRed).Centre());
			Ui.Block(-94, -20, 188, Body, Typed(18).Centre());
			Ui.Text(94, 110, From, Hand(24).Right());
			Ui.Pop();
		}
	};

	/** Every counter, desk and kitchen table. */
	class FForm : public UiConsoles::FConsole
	{
	public:
		using FConsole::FConsole;

		/** The aerial turns with the arrows as well as with the rows. */
		virtual bool Key(const FKey& Key, bool bRepeat) override
		{
			const bool bLeft = Key == EKeys::Left || Key == EKeys::Gamepad_DPad_Left, bRight = Key == EKeys::Right || Key == EKeys::Gamepad_DPad_Right;
			if (Page != TEXT("broadcast") || (!bLeft && !bRight) || Choices.Num() < 2) return FConsole::Key(Key, bRepeat);
			Focus = Choices[bLeft ? 0 : 1].Item;
			Activate(Focus);
			return true;
		}

	private:
		FName Page;
		/** The radio's needle on its way to the station. */
		float Mark = -1;

		virtual void Read() override
		{
			Page = FName(UiJson::Str(Print, TEXT("page"), UiJson::Str(Model, TEXT("page"))));
			// What was written in pencil is read on the plywood itself.
			if (!UiJson::Str(Print, TEXT("note")).IsEmpty()) Text.Reset();
		}
		virtual float Dim() const override { return Page == TEXT("broadcast") ? 0.35f : 0.6f; }

		virtual void Tick(float Seconds) override
		{
			FConsole::Tick(Seconds);
			const TArray<UiJson::FObject> Stations = UiJson::List(Print, TEXT("stations"));
			const int32 Channel = UiJson::Num(Print, TEXT("channel"));
			if (!Stations.Num()) return;
			const float To = Stations.IsValidIndex(Channel - 1) ? UiJson::Num(Stations[Channel - 1], TEXT("mark")) : 0.02f;
			Mark = Mark < 0 || Stage->IsReduced() ? To : FMath::FInterpTo(Mark, To, Seconds, 6);
		}

		/** The six stations of a Gloria 3, lit when it is on. */
		float PaintRadio(FUi& Ui, float X, float Y, float Width, bool bDraw)
		{
			const TArray<UiJson::FObject> Stations = UiJson::List(Print, TEXT("stations"));
			constexpr float Tall = 190;
			if (!Stations.Num()) return 0;
			if (!bDraw) return Tall + 18;
			const int32 Channel = UiJson::Num(Print, TEXT("channel"));
			const bool bOn = Channel > 0;
			Ui.Shadow(X, Y + 6, Width, Tall, 20, 0.5f);
			Ui.Round(X, Y, Width, Tall, 16, Ink(0x2a1610));
			Ui.PushClip(X + 3, Y + 3, Width - 6, Tall - 6);
			Ui.Tile(TEXT("bakelite"), X + 3, Y + 3, Width - 6, Tall - 6, 1);
			Ui.PopClip();
			// The loudspeaker's cloth.
			for (int32 Slot = 0; Slot < 17; ++Slot) Ui.Round(X + 20 + Slot * 8.5f, Y + 22, 4, Tall - 44, 2, Ink(0x0c0706, 0.85f));
			const float Lx = X + 182, Ly = Y + 22, Lw = Width - 182 - 92, Lh = Tall - 44;
			Ui.Round(Lx - 6, Ly - 6, Lw + 12, Lh + 12, 8, Ink(0x0c0706));
			Ui.WashDown(Lx, Ly, Lw, Lh, bOn ? Ink(0xf6e3a8) : Ink(0x8f866a), bOn ? Ink(0xe0bd6d) : Ink(0x6d6550));
			const FLinearColor Mark1 = Ink(0x3a2412);
			for (int32 Row = 0; Row < 4; ++Row)
			{
				static const TCHAR* const Bands[] = {TEXT("UL"), TEXT("UM"), TEXT("US"), TEXT("UUS")};
				const float By = Ly + 26 + Row * (Lh - 34) / 3;
				Ui.Text(Lx + 8, By + 5, Bands[Row], Caps(11, Mark1));
				Ui.Box(Lx + 44, By, Lw - 56, 1.4f, Fade(Mark1, 0.7f));
				for (int32 Tick = 0; Tick <= 24; ++Tick) Ui.Box(Lx + 44 + (Lw - 56) * Tick / 24, By - (Tick % 4 ? 5 : 9), 1.2f, Tick % 4 ? 5 : 9, Fade(Mark1, 0.7f));
				for (int32 At = 0; At < Stations.Num(); ++At)
				{
					if (UiJson::Str(Stations[At], TEXT("band")) != Bands[Row]) continue;
					Ui.Disc(Lx + 44 + (Lw - 56) * UiJson::Num(Stations[At], TEXT("mark")), By, 5, At == Channel - 1 ? UiInk::PrintRed : Mark1);
				}
			}
			Ui.Box(Lx + 44 + (Lw - 56) * FMath::Max(0.f, Mark) - 1.5f, Ly + 4, 3, Lh - 8, Ink(0xd6311d));
			Ui.WashDown(Lx, Ly, Lw, 24, Ink(0xffffff, 0.3f), Ink(0xffffff, 0.02f));
			Ui.Sprite(TEXT("knob"), X + Width - 46, Y + 62, 66, 66, -140 + FMath::Max(0.f, Mark) * 280);
			Lamp(Ui, X + Width - 46, Y + 128, 24, Ink(0xffb53d), bOn ? 1 : 0);
			Ui.Text(X + Width - 46, Y + 166, TEXT("GLORIA"), Caps(11, Ink(0xe8cf9a)).Centre());
			return Tall + 18;
		}

		/** One channel, three hours, and the aerial. */
		float PaintTelevision(FUi& Ui, float X, float Y, float Width, bool bDraw)
		{
			if (Page != TEXT("broadcast")) return 0;
			constexpr float Tall = 360;
			if (!bDraw) return Tall + 18;
			static const TCHAR* const Pictures[] = {TEXT("feed_meeting_0"), TEXT("life_works"), TEXT("key_blackout"), TEXT("job_power"), TEXT("key_decembrie"), TEXT("life_capital")};
			const int32 Segment = UiJson::Num(Print, TEXT("segment"), -1);
			const float Signal = UiJson::Num(Print, TEXT("signal"));
			const bool bDark = UiJson::Flag(Print, TEXT("blackout"));
			Ui.Shadow(X, Y + 6, Width, Tall, 22, 0.55f);
			Ui.Round(X, Y, Width, Tall, 16, Ink(0x20120d));
			Ui.PushClip(X + 3, Y + 3, Width - 6, Tall - 6);
			Ui.Tile(TEXT("wood"), X + 3, Y + 3, Width - 6, Tall - 6, 1);
			Ui.PopClip();
			const float Sx = X + 24, Sy = Y + 24, Sw = Width - 150, Sh = Tall - 48;
			Ui.Round(Sx - 9, Sy - 9, Sw + 18, Sh + 18, 18, Ink(0x0c0706));
			if (bDark) Ui.Box(Sx, Sy, Sw, Sh, Ink(0x070a0a));
			else Tube(Ui, Sx, Sy, Sw, Sh, FName(Segment >= 0 && Segment < 6 ? Pictures[Segment] : TEXT("logo")), Segment < 0 ? 0 : Signal, UiJson::Num(Print, TEXT("dial")) - 5);
			if (bDark) Ui.Image(TEXT("crt"), Sx - 2, Sy - 2, Sw + 4, Sh + 4);
			else
			{
				const FUiText Screen = FUiText(EUiFace::Heavy, 20, Ink(0xe9fff4), 0.06f).Haloed(0.7f);
				Ui.Text(Sx + Sw - 20, Sy + 34, UiJson::Str(Print, TEXT("clock")), FUiText(Screen).Right());
				Ui.Fit(Sx + 20, Sy + Sh - 20, Sw - 40, Upper(UiJson::Str(Print, TEXT("programme"))), FUiText(EUiFace::Big, 30, UiInk::Cream).Haloed(0.7f));
			}
			const float Kx = X + Width - 58;
			Ui.Sprite(TEXT("knob"), Kx, Y + 82, 84, 84, -120 + UiJson::Num(Print, TEXT("dial")) * 24);
			Ui.Text(Kx, Y + 146, TEXT("ANTENĂ"), Caps(12, Ink(0xe8cf9a)).Centre());
			for (int32 At = 0; At < 10; ++At) Ui.Box(Kx - 18, Y + 312 - At * 15, 36, 10, !bDark && Signal * 10 > At + 0.4f ? (At < 4 ? Ink(0xd9482f) : At < 8 ? Ink(0xffb53d) : Ink(0x6dff7e)) : Ink(0x0c0706, 0.7f));
			Ui.Text(Kx, Y + 340, TEXT("SEMNAL"), Caps(12, Ink(0xe8cf9a)).Centre());
			return Tall + 18;
		}

		/** Dad's green book from the savings bank. */
		float PaintSavings(FUi& Ui, float X, float Y, float Width, bool bDraw)
		{
			const UiJson::FObject Book = UiJson::Obj(Print, TEXT("savings"));
			constexpr float Tall = 168, Wide = 300;
			// An absent object reads as an empty one, and only the C.E.C. counter hands you a book.
			if (!Book || UiJson::Str(Book, TEXT("number")).IsEmpty()) return 0;
			if (!bDraw) return Tall + 22;
			Ui.Push(X + Width / 2, Y + Tall / 2, -1.6f);
			for (const float Side : {-Wide, 0.f})
			{
				Ui.Shadow(Side, -Tall / 2 + 4, Wide, Tall, 12, 0.45f);
				Ui.Round(Side, -Tall / 2, Wide - 2, Tall, 5, Side < 0 ? Ink(0x2f5a45) : Ink(0xe9ead2));
			}
			Ui.Frame(-Wide + 10, -Tall / 2 + 10, Wide - 22, Tall - 20, 1.6f, Ink(0xc9b26a, 0.8f));
			const FLinearColor Gilt = Ink(0xd8c27c);
			Ui.Text(-Wide / 2, -42, TEXT("CASA DE ECONOMII"), Caps(14, Gilt).Centre());
			Ui.Text(-Wide / 2, -22, TEXT("ȘI CONSEMNAȚIUNI"), Caps(14, Gilt).Centre());
			Ui.Text(-Wide / 2, 34, TEXT("C.E.C."), Head(48, Gilt).Centre());
			Ui.Text(-Wide / 2, 62, TEXT("LIBRET CU CÂȘTIGURI ÎN AUTOTURISME"), Caps(9.5f, Gilt).Centre());
			for (int32 Row = 0; Row < 6; ++Row) Ui.Box(16, -48 + Row * 22, Wide - 34, 1, Ink(0x2f5a45, 0.35f));
			Ui.Text(18, -56, TEXT("AGENȚIA"), Caps(11));
			Ui.Text(Wide - 20, -52, UiJson::Str(Book, TEXT("branch")), Typed(22).Right());
			Ui.Text(18, -12, TEXT("SERIA"), Caps(11));
			Ui.Text(Wide - 20, -8, UiJson::Str(Book, TEXT("number")), Typed(26).Right());
			const FString Struck2 = UiJson::Str(Book, TEXT("mark"));
			if (!Struck2.IsEmpty()) Stamp(Ui, Wide / 2, 42, Struck2, 24, -7, Age - 0.5f, Ink(0x3a4f9a), false);
			Ui.Pop();
			return Tall + 22;
		}

		/** The view from the kiosk is yours once you have printed it. */
		float PaintPostcard(FUi& Ui, float X, float Y, float Width, bool bDraw)
		{
			if (Page != TEXT("postcard")) return 0;
			const float Tall = Width * 0.62f;
			if (!bDraw) return Tall + 24;
			const FName Picture = UiPages::PrintOf(*Stage, Title);
			Ui.Push(X + Width / 2, Y + Tall / 2, -1.2f);
			Ui.Shadow(-Width / 2, -Tall / 2 + 5, Width, Tall, 14, 0.45f);
			Ui.Box(-Width / 2, -Tall / 2, Width, Tall, Ink(0xf6f1e2));
			const float Iw = Width - 28, Ih = Tall - 28;
			if (!Picture.IsNone()) Ui.Cover(Picture, -Iw / 2, -Ih / 2, Iw, Ih);
			else
			{
				Ui.Box(-Iw / 2, -Ih / 2, Iw, Ih, Ink(0xd9d2bb));
				Ui.Frame(-Iw / 2 + 12, -Ih / 2 + 12, Iw - 24, Ih - 24, 1.6f, Ink(0x182f36, 0.35f));
				Ui.Sprite(TEXT("icon_camera"), 0, -26, 92, 92, 0, Ink(0x182f36, 0.45f));
				Ui.Text(0, 60, TEXT("LOC PENTRU FOTOGRAFIE"), Caps(14, Ink(0x182f36, 0.7f)).Centre());
				if (bEnglish) Ui.Text(0, 84, TEXT("Your own print goes here"), Copy(17, Ink(0x182f36, 0.6f)).Centre());
			}
			Ui.Pop();
			return Tall + 24;
		}

		/** Behind the cover of the riser, fifty years later: a name in pencil, the elbow, and a postcard tucked behind it. */
		float PaintRiser(FUi& Ui, float X, float Y, float Width, bool bDraw)
		{
			const FString Note = UiJson::Str(Print, TEXT("note"));
			if (Note.IsEmpty()) return 0;
			const FUiText Pencil = Hand(30, Ink(0x1d1712, 0.86f)).Spaced(1.02f);
			const float Written = Ui.Block(0, 0, Width - 68, Note, Pencil, false);
			const float Tall = Written + 268;
			if (!bDraw) return Tall + 24;
			Ui.Shadow(X, Y + 4, Width, Tall, 14, 0.4f);
			Ui.PushClip(X, Y, Width, Tall);
			Ui.Tile(TEXT("wood"), X, Y, Width, Tall, 1.3f, Ink(0xfff0d2));
			Ui.Box(X, Y, Width, Tall, Ink(0xe9cfa0, 0.42f));
			Ui.WashDown(X, Y, Width, 40, Ink(0x1a0f08, 0.4f), Ink(0x1a0f08, 0));
			for (const FVector2f& Corner : {FVector2f(18, 18), FVector2f(Width - 18, 18), FVector2f(18, Tall - 18), FVector2f(Width - 18, Tall - 18)}) Ui.Sprite(TEXT("screw"), X + Corner.X, Y + Corner.Y, 20, 20, Corner.X * 3 + Corner.Y);
			Ui.Push(X + 34, Y + 34, -0.6f);
			Ui.Block(0, 0, Width - 68, Note, Pencil);
			Ui.Pop();

			// The card's own words are the ones in quotation marks.
			FString Card = UiJson::Str(Print, TEXT("card")), Rest;
			if (Card.Split(TEXT("„"), &Rest, &Card)) Card.Split(TEXT("”"), &Card, &Rest);
			const float Cx = X + Width * 0.61f, Cy = Y + Written + 142, Cw = 318, Ch = 188;
			Ui.Push(Cx, Cy, 3.2f);
			Ui.Shadow(-Cw / 2, -Ch / 2 + 4, Cw, Ch, 10, 0.5f);
			Ui.Box(-Cw / 2, -Ch / 2, Cw, Ch, Ink(0xf1e8cf));
			Ui.Text(-Cw / 2 + 16, -Ch / 2 + 22, TEXT("COSTINEȘTI · LITORAL"), Caps(9.5f, Ink(0x2f5f86)));
			Ui.Box(Cw / 2 - 98, -Ch / 2 + 36, 1.2f, Ch - 54, Ink(0x2f5f86, 0.55f));
			Ui.Frame(Cw / 2 - 54, -Ch / 2 + 12, 40, 48, 1.4f, Ink(0x2f5f86, 0.7f));
			Ui.Text(Cw / 2 - 34, -Ch / 2 + 34, TEXT("1 LEU"), Caps(8, Ink(0x2f5f86)).Centre());
			for (int32 Line = 0; Line < 3; ++Line) Ui.Box(Cw / 2 - 88, 4 + Line * 24, 76, 1, Ink(0x2f5f86, 0.5f));
			Ui.Block(-Cw / 2 + 16, -Ch / 2 + 34, Cw - 126, Card, Hand(25, Ink(0x24406e)).Spaced(0.98f));
			Ui.Pop();
			// The pipe goes over the corner of the card, and the elbow turns once it has been tightened.
			const float Py = Y + Tall - 34;
			Ui.Image(TEXT("pipe_iron"), X, Py - 17, Width, 34);
			const bool bHeld = UiJson::Flag(Print, TEXT("held"));
			Ui.Sprite(TEXT("flange"), X + 96, Py, 78, 78, bHeld ? 22.5f : 0);
			Ui.PopClip();
			return Tall + 24;
		}

		/** Something somebody wrote in the margin. */
		static bool IsNote(const FFigure& Slip) { return Slip.Value.IsEmpty() && Slip.Label.Len() > 24; }

		float PaintSlips(FUi& Ui, float X, float Y, float Width, bool bDraw = true)
		{
			const TArray<FFigure> Slips = Figures(Print, TEXT("slips"));
			if (!Slips.Num()) return 0;
			const bool bRuled = Slips.ContainsByPredicate([](const FFigure& Each) { return !IsNote(Each); });
			float Used = bRuled ? 0 : 4;
			if (bDraw && bRuled) Rule(Ui, X, Y, Width, UiInk::Print, 2);
			for (const FFigure& Each : Slips)
			{
				if (IsNote(Each))
				{
					Used += Ui.Block(X + 8, Y + Used + 4, Width - 16, Each.Label, Hand(27).Spaced(1.05f), bDraw) + 10;
					continue;
				}
				if (bDraw)
				{
					const FString Value = Each.Value + (Each.Unit.IsEmpty() ? FString() : TEXT(" ") + Each.Unit);
					const float Sum = Ui.Text(X + Width, Y + Used + 27, Value, Typed(20).Right());
					const float Name = Ui.Fit(X, Y + Used + 27, Width - Sum - 24, Each.Label, Typed(20));
					Leader(Ui, X + Name + 10, Y + Used + 25, Width - Name - Sum - 24, Ink(0x182f36, 0.45f));
				}
				Used += 34;
			}
			if (bDraw && bRuled) Rule(Ui, X, Y + Used + 8, Width, UiInk::Print, 2);
			return Used + (bRuled ? 22 : 10);
		}

		float PaintFeature(FUi& Ui, float X, float Y, float Width, bool bDraw = true)
		{
			return PaintRiser(Ui, X, Y, Width, bDraw) + PaintRadio(Ui, X, Y, Width, bDraw) + PaintTelevision(Ui, X, Y, Width, bDraw) + PaintPostcard(Ui, X, Y, Width, bDraw) + PaintSavings(Ui, X, Y, Width, bDraw);
		}

		virtual void Draw(FUi& Ui) override
		{
			// Long lists get a wider sheet, and a smaller one if they still do not fit.
			const float Width = Choices.Num() > 9 ? 760 : 700;
			constexpr float Pad = 44;
			const float Inner = Width - 2 * Pad;
			const float HeadTall = PaintHead(Ui, 0, 0, Inner, 62, false), SpeechTall = PaintSpeech(Ui, 0, 0, Inner, 21, false);
			const float MessageTall = PaintMessage(Ui, 0, 0, Inner, false), ChoiceTall = PaintChoices(Ui, 0, 0, Inner, false);
			const float SlipTall = PaintSlips(Ui, 0, 0, Inner, false), FeatureTall = PaintFeature(Ui, 0, 0, Inner, false);
			const float Height = 34 + HeadTall + 10 + SpeechTall + 14 + FeatureTall + SlipTall + (Balance.IsEmpty() && Struck.IsEmpty() ? 0 : 58) + (MessageTall ? MessageTall + 12 : 0) + ChoiceTall + 34;
			const float Size = FMath::Min(1.f, (Ui.H - 104) / Height);
			const float X = Ui.W - Width * Size - 96, Y = FMath::Max(24.f, (Ui.H - 46 - Height * Size) / 2);
			const float In = Drop();
			// Ration cards are pink, bank forms green, the relay's log blue.
			const uint32 Stock = Page == TEXT("ration") || Page == TEXT("shelf") || Page == TEXT("fruit") || Page == TEXT("bag") ? 0xf3dcd2
				: Page == TEXT("bank") || Page == TEXT("hire") || Page == TEXT("passbook") || Page == TEXT("cec") || Page == TEXT("statement") ? 0xdfe8d6
				: Page == TEXT("relay") || Page == TEXT("panel1989") || Page == TEXT("metro") || Page == TEXT("bus") ? 0xdbe5ea
				: Page == TEXT("draw") || Page == TEXT("article") || Page == TEXT("paper") ? 0xe9e6da : 0xffffff;
			Ui.Push(X + Width * Size / 2 + Shake(), Y + Height * Size / 2 + (1 - In) * 700, (1 - In) * 7 + 0.4f, Size);
			Ui.Push(-Width / 2, -Height / 2);
			Pile(Ui, 0, 0, Width, Height, 1, 8);
			Sheet(Ui, 0, 0, Width, Height, GetTypeHash(Page) % 50, 1, Ink(Stock));
			float Pen = 34;
			Pen += PaintHead(Ui, Pad, Pen, Inner, 62) + 10;
			Pen += PaintSpeech(Ui, Pad, Pen, Inner, 21) + 14;
			Pen += PaintFeature(Ui, Pad, Pen, Inner);
			Pen += PaintSlips(Ui, Pad, Pen, Inner);
			if (!Balance.IsEmpty() || !Struck.IsEmpty())
			{
				const float Lei = Balance.IsEmpty() ? 0 : Ui.Text(Pad + Inner, Pen + 34, Balance, Head(36, UiInk::PrintRed).Right());
				// A stamp that does not fit beside the lei is only a printed line.
				if (Struck.Len() <= 18) Stamp(Ui, Pad + 120, Pen + 24, Struck, 27, -5, Age - 0.7f);
				else Ui.Fit(Pad, Pen + 30, Inner - Lei - 20, Struck, Typed(18));
				Pen += 58;
			}
			if (MessageTall) Pen += PaintMessage(Ui, Pad, Pen, Inner) + 12;
			PaintChoices(Ui, Pad, Pen, Inner);
			Ui.Pop();
			Ui.Pop();
			PaintKeys(Ui, X + Width * Size, Y + Height * Size + 34, EUiAlign::Right);
		}
	};
}

TSharedRef<FUiScreen> UiPages::Panel(FName Name, const FString& Model)
{
	if (Name == TEXT("bill")) return MakeShared<FBill>(Name, Model);
	if (Name == TEXT("meter_register")) return MakeShared<FRegister>(Name, Model);
	if (Name == TEXT("accounting")) return MakeShared<FAccounting>(Name, Model);
	if (const TSharedPtr<FUiScreen> Console = UiConsoles::Make(Name, Model)) return Console.ToSharedRef();
	return MakeShared<FForm>(Name, Model);
}
