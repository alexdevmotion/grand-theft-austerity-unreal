#include "AusterityControls.h"
#include "AusterityData.h"
#include "AusterityEvents.h"
#include "AusterityState.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "UiAtlas.h"
#include "UiMenu.h"
#include "UiPages.h"
#include "UiPrint.h"
#include "UiRoute.h"
#include "UiStage.h"

using namespace UiPrint;

namespace
{
	constexpr float Whole = 3856;
	constexpr float Closest = 230;
	const FVector2f Origin(-2560, -2560);
	constexpr float Square = 500;

	struct FLineOnMap
	{
		FString Number;
		FString Between;
		FLinearColor Color;
		TArray<FName> Stops;
		TArray<FVector2f> At;
		TArray<FVector2f> Way;
	};

	/** The four bus lines along the streets, and the metro straight under them. */
	const TArray<FLineOnMap>& Transit()
	{
		static const TArray<FLineOnMap> Loaded = []
		{
			TArray<FLineOnMap> Out = {
				{TEXT("105"), TEXT("Alimentara – Sala Palatului"), Ink(0xf0603f), {TEXT("line"), TEXT("afi"), TEXT("works"), TEXT("see-committee"), TEXT("see-concert")}},
				{TEXT("131"), TEXT("Casa Scînteii – Unirea"), Ink(0x5fa8ea), {TEXT("see-press"), TEXT("see-arch"), TEXT("promenade"), TEXT("see-unirea")}},
				{TEXT("331"), TEXT("Intercontinental – Satul Nou"), Ink(0x7fc98a), {TEXT("see-hotel"), TEXT("see-theatre"), TEXT("sea"), TEXT("ignat")}},
				{TEXT("204"), TEXT("Arcul de Triumf – Poarta A.C.R."), Ink(0xf3c15e), {TEXT("see-arch"), TEXT("pass")}},
				{TEXT("M2"), TEXT("Victoriei – Unirii"), Ink(0xe9e4d4), {TEXT("victoriei"), TEXT("romana"), TEXT("universitate"), TEXT("unirii")}},
			};
			const TSharedPtr<FJsonObject> World = AusterityData::Load(TEXT("world/transit.json"));
			TMap<FName, FVector2f> Places;
			for (const auto& Each : UiJson::List(World, TEXT("buses")))
				Places.Add(FName(UiJson::Str(Each, TEXT("key"))), FVector2f(UiJson::Num(Each, TEXT("x")), UiJson::Num(Each, TEXT("z"))));
			for (const auto& Each : UiJson::List(World, TEXT("metro")))
			{
				const auto Landing = UiJson::Obj(Each, TEXT("landing"));
				Places.Add(FName(UiJson::Str(Each, TEXT("key"))), FVector2f(UiJson::Num(Landing, TEXT("x")), UiJson::Num(Landing, TEXT("z"))));
			}
			for (FLineOnMap& Line : Out)
			{
				for (const FName Stop : Line.Stops)
					if (const FVector2f* At = Places.Find(Stop)) Line.At.Add(*At);
				for (int32 Index = 0; Index + 1 < Line.At.Num(); ++Index)
				{
					if (Line.Number == TEXT("M2"))
					{
						// Octilinear, the way every metro map lies.
						const FVector2f A = Line.At[Index], B = Line.At[Index + 1], By = B - A;
						const float Slant = FMath::Min(FMath::Abs(By.X), FMath::Abs(By.Y));
						Line.Way.Add(A);
						Line.Way.Add(B - FVector2f(FMath::Sign(By.X), FMath::Sign(By.Y)) * Slant);
						Line.Way.Add(B);
					}
					else Line.Way.Append(UiRoute::Find(Line.At[Index], Line.At[Index + 1]));
				}
			}
			return Out;
		}();
		return Loaded;
	}

	const TArray<TArray<FVector2f>>& Tracks()
	{
		static const TArray<TArray<FVector2f>> Loaded = []
		{
			TArray<TArray<FVector2f>> Out;
			for (const auto& Each : UiJson::List(AusterityData::Load(TEXT("world/roads.json")), TEXT("tracks")))
			{
				const TArray<TSharedPtr<FJsonValue>>* Points = nullptr;
				if (!Each->TryGetArrayField(TEXT("pts"), Points)) continue;
				TArray<FVector2f>& Track = Out.AddDefaulted_GetRef();
				for (const TSharedPtr<FJsonValue>& Point : *Points)
					if (const TArray<TSharedPtr<FJsonValue>>& Axes = Point->AsArray(); Axes.Num() > 2) Track.Emplace(Axes[0]->AsNumber(), Axes[2]->AsNumber());
			}
			return Out;
		}();
		return Loaded;
	}

	struct FCaption
	{
		FVector2f At;
		const TCHAR* Text;
		float Size;
		/** Shown while the window holds between this many metres, top to bottom. */
		float From, To;
		bool bWater = false;
	};
	const FCaption Captions[] = {
		{{-1550, -2060}, TEXT("CARPAȚII MERIDIONALI"), 30, 1700, 9999},
		{{0, 0}, TEXT("BUCUREȘTI"), 44, 2100, 9999},
		{{0, -1010}, TEXT("PIAȚA SCÎNTEII"), 24, 900, 2100},
		{{-1010, -60}, TEXT("PIAȚA PALATULUI"), 24, 900, 2100},
		{{1010, -60}, TEXT("PIAȚA UNIVERSITĂȚII"), 24, 900, 2100},
		{{0, 1010}, TEXT("PIAȚA UNIRII"), 24, 900, 2100},
		{{1015, 880}, TEXT("COSTINEȘTI"), 24, 900, 9999},
		{{640, 1190}, TEXT("MAREA NEAGRĂ"), 30, 900, 9999, true},
		{{-1595, -1209}, TEXT("LACUL VIDRARU"), 21, 500, 9999, true},
		{{-2228, -1626}, TEXT("TUNELUL CAPRA"), 19, 400, 2100},
		{{-776, -1400}, TEXT("CÂRȚIȘOARA"), 21, 400, 9999},
		{{-1840, -1712}, TEXT("L. BÂLEA"), 17, 300, 1600, true},
		{{-180, -343}, TEXT("GARA DE NORD"), 22, 260, 1700},
		{{178, -343}, TEXT("DOROBANȚI"), 22, 260, 1700},
		{{-260, -117}, TEXT("PIAȚA VICTORIEI"), 22, 260, 1700},
		{{-39, -147}, TEXT("UNIVERSITATE"), 22, 260, 1700},
		{{267, -43}, TEXT("OBOR"), 22, 260, 1700},
		{{-69, -40}, TEXT("LIPSCANI"), 22, 260, 1700},
		{{87, 147}, TEXT("PIAȚA UNIRII"), 22, 260, 1700},
		{{-185, 260}, TEXT("COTROCENI"), 22, 260, 1700},
		{{174, 260}, TEXT("TINERETULUI"), 22, 260, 1700},
		{{0, -455}, TEXT("PALATUL PARLAMENTULUI"), 19, 260, 1700},
		{{312, -480}, TEXT("ȘANTIERUL DE NORD"), 19, 260, 1700},
		{{-39, 488}, TEXT("LUNCA DE SUD"), 19, 260, 1700},
	};

	struct FRegion
	{
		const TCHAR* Name;
		FVector2f At;
		float Span;
	};
	const FRegion Regions[] = {{TEXT("Romania"), {-632, -632}, Whole}, {TEXT("Centre"), {0, 0}, 980}, {TEXT("Carpathians"), {-1560, -1560}, 1950}, {TEXT("The sea"), {930, 920}, 760}};

	FString Kilometres(float Metres)
	{
		return Metres < 1000 ? FString::Printf(TEXT("%d m"), FMath::RoundToInt32(Metres / 10) * 10) : FString::Printf(TEXT("%.1f km"), Metres / 1000);
	}

	class FMap : public FUiScreen
	{
	public:
		explicit FMap(bool bInTransit) : bTransit(bInTransit) {}

		virtual FName Name() const override { return TEXT("map"); }
		virtual bool IsOpaque() const override { return true; }
		virtual bool Pauses() const override { return true; }
		virtual bool AutoFocus() const override { return false; }

		virtual void Open() override
		{
			Stage->Cue(TEXT("map.open"));
			Here = FVector2f(-290, 234);
			if (const UAusterityState* State = Stage->State())
			{
				Goal = State->Objective();
				const AActor* Body = State->PlayerVehicle.Get();
				if (!Body) Body = Cast<AActor>(State->PlayerOnFoot.Get());
				if (!Body && Stage->Player()) Body = Stage->Player()->GetPawn();
				if (Body)
				{
					Here = UiAtlas::FromWorld(Body->GetActorLocation());
					Facing = Body->GetActorRotation().Yaw;
				}
			}
			Reroute();
			// Close enough to read, with the destination in the same frame.
			const FVector2f There = UiRoute::Pin() ? *UiRoute::Pin() : Goal.bHasMarker ? UiAtlas::FromWorld(Goal.Marker) : Here;
			const FVector2f By = (There - Here).GetAbs();
			View = {(Here + There) / 2, FMath::Clamp(520 + 1.35f * FMath::Max(By.X * 0.72f, By.Y), Closest, Whole)};
			if (bTransit) View = {FVector2f(0, 0), 2700};
			Settle();
		}
		virtual void Closed() override { Stage->Cue(TEXT("map.close")); }
		virtual void Back() override { Stage->Close(this); }

		virtual void Page(int32 Step) override { Turn(!bTransit); }
		virtual void Activate(FName Id) override
		{
			const FString Key = Id.ToString();
			if (Key == TEXT("streets")) Turn(false);
			else if (Key == TEXT("transit")) Turn(true);
			else if (Key.StartsWith(TEXT("region"))) Fly(FCString::Atoi(*Key.Right(1)));
			else if (Key.StartsWith(TEXT("place-")))
			{
				const FName Place(*Key.RightChop(6));
				if (const UiAtlas::FStop* Stop = UiAtlas::Stops().FindByPredicate([&](const UiAtlas::FStop& Each) { return Each.Id == Place; }))
				{
					FlyTo(Stop->At, FMath::Min(View.Span, 900.f));
					Drop(Stop->At, Stop->Id);
				}
			}
		}

		virtual bool Key(const FKey& Key, bool bRepeat) override
		{
			const bool bPad = Key.IsGamepadKey();
			for (const FKey& Each : {EKeys::W, EKeys::A, EKeys::S, EKeys::D, EKeys::Up, EKeys::Left, EKeys::Down, EKeys::Right, EKeys::Equals, EKeys::Add, EKeys::Hyphen, EKeys::Subtract,
				EKeys::Gamepad_RightTrigger, EKeys::Gamepad_LeftTrigger, EKeys::PageUp, EKeys::PageDown})
				if (Key == Each) { Held.Add(Key); return true; }
			// The stage turns the stick into arrows for menus. Here it moves the pencil itself.
			if (Key == EKeys::Gamepad_LeftStick_Up || Key == EKeys::Gamepad_LeftStick_Down || Key == EKeys::Gamepad_LeftStick_Left || Key == EKeys::Gamepad_LeftStick_Right) return true;
			if (bRepeat) return false;
			if (Key == EKeys::LeftMouseButton)
			{
				// A click pins when the mouse comes up in the same place. Otherwise it was a drag.
				bPressed = Window.IsInside(LastPointer);
				Dragged = 0;
				return false;
			}
			if (Key == EKeys::Enter || Key == EKeys::SpaceBar || Key == EKeys::E || Key == EKeys::Gamepad_FaceButton_Bottom) { Mark(Cursor); return true; }
			if (Key == EKeys::BackSpace || Key == EKeys::Delete || Key == EKeys::R || Key == EKeys::Gamepad_FaceButton_Left) { Drop({}); return true; }
			if (Key == EKeys::RightMouseButton && UiRoute::Pin()) { Drop({}); return true; }
			const FKey Numbers[] = {EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four};
			for (int32 At = 0; At < UE_ARRAY_COUNT(Regions); ++At)
				if (Key == Numbers[At]) { Fly(At); return true; }
			if (Key == EKeys::Gamepad_DPad_Right || Key == EKeys::Gamepad_DPad_Left)
			{
				Fly((Region + (Key == EKeys::Gamepad_DPad_Right ? 1 : UE_ARRAY_COUNT(Regions) - 1)) % UE_ARRAY_COUNT(Regions));
				return true;
			}
			if (Key == EKeys::B || Key == EKeys::Gamepad_RightThumbstick) { Stage->AskStory(TEXT("plan.open"), TEXT("plan")); return true; }
			if (Key == EKeys::Gamepad_FaceButton_Top || Key == EKeys::H) { FlyTo(Here, 620); return true; }
			// The key that opened it closes it.
			if (const UAusterityControls* Keys = Stage->Controls(); Keys && !bPad)
				if (const FAusterityBinding* Binding = Keys->Find(TEXT("map")); Binding && (Binding->Key == Key || Binding->Spare == Key)) { Back(); return true; }
			return false;
		}
		virtual void Released(const FKey& Key) override
		{
			Held.Remove(Key);
			if (Key == EKeys::LeftMouseButton && bPressed && Dragged < 7 && Window.IsInside(Cursor)) Mark(Cursor);
			if (Key == EKeys::LeftMouseButton) bPressed = false;
		}
		virtual void Drag(FVector2f By) override
		{
			if (!bPressed) return;
			Dragged += By.Size();
			if (Dragged > 7) { Glide = 1; View.At -= By * Scale(); Settle(); }
		}
		virtual void Wheel(float Notches) override { Zoom(FMath::Pow(0.82f, Notches)); }
		virtual void Sticks(FVector2f Left, FVector2f Right, float Seconds) override
		{
			FVector2f Push(Left.X, -Left.Y);
			float In = Right.Y;
			for (const FKey& Each : Held)
			{
				if (Each == EKeys::W || Each == EKeys::Up) Push.Y -= 1;
				else if (Each == EKeys::S || Each == EKeys::Down) Push.Y += 1;
				else if (Each == EKeys::A || Each == EKeys::Left) Push.X -= 1;
				else if (Each == EKeys::D || Each == EKeys::Right) Push.X += 1;
				else if (Each == EKeys::Hyphen || Each == EKeys::Subtract || Each == EKeys::PageDown || Each == EKeys::Gamepad_LeftTrigger) In -= 1;
				else In += 1;
			}
			if (FMath::Abs(In) > 0.05f) Zoom(FMath::Pow(0.24f, FMath::Clamp(In, -1.f, 1.f) * Seconds));
			if (Push.IsNearlyZero(0.05f) || !Window.bIsValid) return;
			Glide = 1;
			bMouse = false;
			const FVector2f Next = Cursor + Push.GetClampedToMaxSize(1) * 640 * Seconds;
			const FBox2f Inside = Window.ExpandBy(-90);
			Cursor = Inside.GetClosestPointTo(Next);
			// At the margin the pencil pushes the paper.
			View.At += (Next - Cursor) * Scale();
			Settle();
		}
		virtual void Tick(float Seconds) override
		{
			PinAge += Seconds;
			if (Glide >= 1) return;
			Glide = Stage->IsReduced() ? 1 : FMath::Min(1.f, Glide + Seconds / 0.55f);
			const float T = UiMath::EaseInOut(Glide);
			View.Span = FMath::Exp(FMath::Lerp(FMath::Loge(From.Span), FMath::Loge(To.Span), T));
			// Move with the zoom, so the target does not swing past.
			const float Part = FMath::Abs(From.Span - To.Span) > 1 ? (From.Span - View.Span) / (From.Span - To.Span) : T;
			View.At = FMath::Lerp(From.At, To.At, Part);
			Settle();
		}

		virtual void Paint(FUi& Ui) override
		{
			const float In = Ui.bReducedMotion ? 1 : UiMath::EaseOut(Entered(0.45f));
			Board(Ui);
			Ui.Cover(TEXT("wood"), 0, 0, Ui.W, Ui.H, Ink(0x8f8578));
			Ui.Image(TEXT("vignette"), 0, 0, Ui.W, Ui.H, Ink(0x000000, 0.75f));

			const float CardWidth = 430;
			const float X = 54, Y = 44, Width = Ui.W - X * 2 - CardWidth - 34, Height = Ui.H - Y - 92;
			Ui.PushFade(In);
			Ui.Push(0, (1 - In) * 60);
			Sheet(Ui, X, Y, Width, Height, 4);
			const float Margin = 34;
			Window = FBox2f(FVector2f(X + Margin, Y + Margin), FVector2f(X + Width - Margin, Y + Height - Margin));
			if (Ui.Pointer.X > -1e5f && !Ui.Pointer.Equals(LastPointer, 0.5f))
			{
				LastPointer = Ui.Pointer;
				bMouse = true;
			}
			if (bMouse) Cursor = LastPointer;
			else if (Cursor.IsZero()) Cursor = Window.GetCenter();
			PaintGround(Ui);
			PaintMargin(Ui);
			PaintCard(Ui, Ui.W - X - CardWidth, Y + 6, CardWidth, Height - 12);
			Ui.Pop();
			const bool bPad = Ui.Controls && Ui.Controls->IsPad();
			Hints(Ui, X + 6, Ui.H - 44, {
				{bMouse && !bPad ? TEXT("=Click|A") : TEXT("=E|A"), bTransit && HasLife() ? TEXT("Take the bus") : TEXT("Put a pin")},
				{TEXT("=R|X"), TEXT("Take it out")},
				{bMouse && !bPad ? TEXT("=Wheel|RT") : TEXT("=+|RT"), TEXT("Zoom")},
				{TEXT("=H|Y"), TEXT("Where am I?")},
				{TEXT("=1–4|D-pad"), TEXT("Regions")},
				{TEXT("=Tab|RB"), bTransit ? TEXT("Streets") : TEXT("Buses and metro")},
				{TEXT("=B|R3"), TEXT("Jobs")},
				BackOut()}, Copy(19, UiInk::Cream));
			Ui.PopFade();
		}

	private:
		struct FView
		{
			FVector2f At = FVector2f::ZeroVector;
			/** Metres from top to bottom. */
			float Span = 1000;
		};
		FView View, From, To;
		float Glide = 1;
		int32 Region = 0;
		bool bTransit = false;
		FBox2f Window = FBox2f(ForceInit);
		FVector2f Cursor = FVector2f::ZeroVector, LastPointer = FVector2f(-1e6f, -1e6f);
		bool bMouse = false, bPressed = false;
		float Dragged = 0;
		TSet<FKey> Held;
		FVector2f Here = FVector2f::ZeroVector;
		float Facing = 0;
		float PinAge = 10;
		FAusterityObjective Goal;
		TArray<FVector2f> Way;
		TArray<FBox2f> Taken;

		/** Metres in a design unit. */
		float Scale() const { return View.Span / FMath::Max(1.f, Window.bIsValid ? Window.GetSize().Y : 880); }
		FVector2f Spot(FVector2f At) const { return Window.GetCenter() + (At - View.At) / Scale(); }
		FVector2f Ground(FVector2f At) const { return View.At + (At - Window.GetCenter()) * Scale(); }
		void Settle()
		{
			View.Span = FMath::Clamp(View.Span, Closest, Whole);
			const float Half = FMath::Min(View.Span / 2, Whole / 2 - 1);
			for (float* Each : {&View.At.X, &View.At.Y}) *Each = FMath::Clamp(*Each, -2560 + Half * 0.9f, 1296 - Half * 0.9f);
		}
		void Zoom(float Factor)
		{
			Glide = 1;
			const FVector2f Point = Window.bIsValid && Window.IsInside(Cursor) ? Cursor : Window.GetCenter();
			const FVector2f Keep = Ground(Point);
			View.Span = FMath::Clamp(View.Span * Factor, Closest, Whole);
			View.At = Keep - (Point - Window.GetCenter()) * Scale();
			Settle();
		}
		void FlyTo(FVector2f At, float Span)
		{
			From = View;
			To = {At, Span};
			Glide = 0;
			if (!bMouse && Window.bIsValid) Cursor = Window.GetCenter();
		}
		void Fly(int32 Index)
		{
			Region = Index;
			FlyTo(Regions[Index].At, Regions[Index].Span);
			Stage->Cue(TEXT("paper"), 0.5f);
		}
		void Turn(bool bNext)
		{
			if (bTransit == bNext) return;
			bTransit = bNext;
			Stage->Cue(TEXT("paper"), 0.7f);
			if (bTransit) FlyTo(FVector2f(0, 0), 2700);
		}
		void Reroute()
		{
			const TOptional<FVector2f> Pin = UiRoute::Pin();
			Way = Pin || Goal.bHasMarker ? UiRoute::Find(Here, Pin ? *Pin : UiAtlas::FromWorld(Goal.Marker)) : TArray<FVector2f>();
		}
		/** The household in 1989 keeps an errand of its own, which its hints follow. */
		bool HasLife() const { const FString Now = Stage->Session.ToString(); return Now == TEXT("story") || Now == TEXT("continue") || Now.StartsWith(TEXT("outing")); }
		void Tell(const TCHAR* Name, FName Id)
		{
			FAusterityEvent Event;
			Event.Name = Name;
			Event.Id = Id;
			UAusterityEvents::Send(Stage, Event);
		}
		void Drop(TOptional<FVector2f> At, FName Errand = NAME_None)
		{
			if (!At && !UiRoute::Pin()) return;
			if (HasLife())
			{
				FString Id = Errand.ToString();
				Id.RemoveFromStart(TEXT("desk-"));
				Tell(TEXT("life.track"), Errand.IsNone() || Id.StartsWith(TEXT("metro-")) ? NAME_None : FName(Id));
			}
			// Afterwards, because the errand may have cleared it.
			UiRoute::SetPin(At);
			PinAge = 0;
			Stage->Cue(At ? TEXT("pin") : TEXT("tick"));
			Reroute();
		}
		void Mark(FVector2f At)
		{
			// Taking hold of the pin itself pulls it out.
			if (UiRoute::Pin() && FVector2f::Distance(Spot(*UiRoute::Pin()), At) < 20) { Drop({}); return; }
			if (bTransit && HasLife())
				for (const FLineOnMap& Line : Transit())
					for (int32 Stop = 0; Stop < Line.At.Num(); ++Stop)
						if (Line.Number != TEXT("M2") && FVector2f::Distance(Spot(Line.At[Stop]), At) < 22) { Ride(Line.Number, Line.Stops[Stop]); return; }
			FVector2f Point = Ground(At);
			FName Errand;
			float Least = 24;
			for (const UiAtlas::FStop& Stop : UiAtlas::Stops())
				if (const float Away = FVector2f::Distance(Spot(Stop.At), At); Shown(Stop) && Away < Least)
				{
					Least = Away;
					Point = Stop.At;
					Errand = Stop.Id;
				}
			Drop(Point, Errand);
		}
		void Ride(const FString& Line, FName Stop)
		{
			const TSharedRef<FMap> Self = StaticCastSharedRef<FMap>(AsShared());
			Stage->Show(UiMenu::Ask(FString::Printf(TEXT("Take the %s to %s?"), *Line, *StopName(Stop)), TEXT("The fare is one leu. Without a coin the driver looks the other way."), TEXT("Get on"), [Self, Stop]
			{
				Self->Tell(TEXT("life.travel"), Stop);
				Self->Back();
			}));
		}
		bool Shown(const UiAtlas::FStop& Stop) const
		{
			const bool bMetro = Stop.Id.ToString().StartsWith(TEXT("metro-"));
			if (bTransit) return false;
			return Stop.From <= 0 ? (!bMetro || View.Span < 2400) : Whole / View.Span >= Stop.From;
		}

		void Lay(FUi& Ui, const UiAtlas::FSheet& Sheet, float Alpha)
		{
			const FVector2f A = Spot(Sheet.Corner);
			const float Side = Sheet.Span / Scale();
			// Only the part in the window, so nothing enormous reaches the rasteriser.
			const FBox2f All(A, A + FVector2f(Side, Side));
			const FBox2f Part = All.Overlap(Window);
			if (!Part.bIsValid || Part.GetArea() <= 0) return;
			Ui.Image(Sheet.Picture, Part.Min.X, Part.Min.Y, Part.GetSize().X, Part.GetSize().Y, Ink(0xffffff, Alpha), FBox2f((Part.Min - A) / Side, (Part.Max - A) / Side));
		}
		/** Straight pieces that cross the window, in design units. */
		void Trace(FUi& Ui, TConstArrayView<FVector2f> Points, TFunctionRef<void(TConstArrayView<FVector2f>)> Draw)
		{
			const FBox2f Near = Window.ExpandBy(60);
			TArray<FVector2f> Piece;
			const auto Finish = [&] { if (Piece.Num() > 1) Draw(Piece); Piece.Reset(); };
			for (int32 At = 0; At + 1 < Points.Num(); ++At)
			{
				const FVector2f A = Spot(Points[At]), B = Spot(Points[At + 1]);
				const FBox2f Span(FVector2f::Min(A, B), FVector2f::Max(A, B));
				if (!Span.Intersect(Near)) { Finish(); continue; }
				if (!Piece.Num()) Piece.Add(A);
				if (!Piece.Last().Equals(B, 0.6f)) Piece.Add(B);
			}
			Finish();
		}

		/** A name beside its mark, wherever there is room. False when there is none. */
		bool Label(FUi& Ui, FVector2f At, float Gap, const FString& Text, const FUiText& Style)
		{
			const float Wide = Ui.Measure(Text, Style), High = Style.Size;
			const FVector2f Tries[] = {{Gap, High * 0.36f}, {-Gap - Wide, High * 0.36f}, {-Wide / 2, Gap + High * 0.8f}, {-Wide / 2, -Gap - High * 0.1f}};
			for (const FVector2f& Try : Tries)
			{
				const FVector2f P = At + Try;
				const FBox2f Box(FVector2f(P.X - 3, P.Y - High * 0.85f), FVector2f(P.X + Wide + 3, P.Y + High * 0.25f));
				if (Box.Min.X < Window.Min.X || Box.Max.X > Window.Max.X || Taken.ContainsByPredicate([&](const FBox2f& Each) { return Each.Intersect(Box); })) continue;
				Taken.Add(Box);
				Ui.Text(P.X, P.Y, Text, Style.Haloed(0.8f));
				return true;
			}
			return false;
		}

		void PaintGround(FUi& Ui)
		{
			const FVector2f Size = Window.GetSize();
			Ui.PushClip(Window.Min.X, Window.Min.Y, Size.X, Size.Y);
			Ui.Box(Window.Min.X, Window.Min.Y, Size.X, Size.Y, Ink(0x173641));
			const TArray<UiAtlas::FSheet>& Sheets = UiAtlas::Sheets();
			for (const TCHAR* Name : {TEXT("map_land"), TEXT("map_ring"), TEXT("map_city")})
				if (const UiAtlas::FSheet* Sheet = Sheets.FindByPredicate([&](const UiAtlas::FSheet& Each) { return Each.Picture == Name; }))
				{
					// A finer sheet comes in once the coarse one would blur.
					const float Texels = 4096 / Sheet->Span * Scale();
					if (Name == FString(TEXT("map_land")) || Texels < 3.2f) Lay(Ui, *Sheet, 1);
				}
			if (bTransit) Ui.Box(Window.Min.X, Window.Min.Y, Size.X, Size.Y, Ink(0x0c171a, 0.5f));

			// Five hundred metres to a square, as on every military sheet.
			for (int32 Cell = 0; Cell <= 8; ++Cell)
			{
				const FVector2f At = Spot(Origin + FVector2f(Cell, Cell) * Square);
				Ui.Box(At.X, Window.Min.Y, 1.2f, Size.Y, Ink(0xf7f1e2, 0.1f));
				Ui.Box(Window.Min.X, At.Y, Size.X, 1.2f, Ink(0xf7f1e2, 0.1f));
			}

			Taken.Reset();
			const float Thick = FMath::Clamp(7 / Scale(), 1.4f, 7.f);
			if (!bTransit && View.Span < 2200)
				for (const TArray<FVector2f>& Track : Tracks())
					Trace(Ui, Track, [&](TConstArrayView<FVector2f> Piece) { Ui.Dashes(Piece, Thick * 0.7f, 9, 6, Ink(0xe2c48a, 0.8f)); });

			for (const FCaption& Each : Captions)
				if (View.Span >= Each.From && View.Span < Each.To && (!bTransit || Each.Size > 26))
				{
					const FVector2f At = Spot(Each.At);
					if (!Window.ExpandBy(160).IsInside(At)) continue;
					const FUiText Style(Each.bWater ? EUiFace::Body : EUiFace::Heavy, Each.Size, Each.bWater ? Ink(0x9fd0dc, 0.85f) : Ink(0xf0ead6, 0.6f), 0.16f);
					Ui.Text(At.X, At.Y, Each.Text, Style.Centre().Haloed(0.45f));
				}

			if (bTransit) PaintLines(Ui);
			PaintWay(Ui);
			if (!bTransit) PaintPlaces(Ui);
			PaintMarks(Ui);

			// The sheet was folded in a glove box for fifty years.
			for (int32 Fold = 1; Fold < 4; ++Fold)
			{
				const float Fx = Window.Min.X + Size.X * Fold / 4;
				Ui.WashAcross(Fx - 26, Window.Min.Y, 26, Size.Y, Ink(0x000000, 0), Ink(0x000000, 0.2f));
				Ui.WashAcross(Fx, Window.Min.Y, 22, Size.Y, Ink(0xfff6e0, 0.1f), Ink(0xfff6e0, 0));
			}
			const float Fy = Window.Min.Y + Size.Y / 2;
			Ui.WashDown(Window.Min.X, Fy - 24, Size.X, 24, Ink(0x000000, 0), Ink(0x000000, 0.18f));
			Ui.WashDown(Window.Min.X, Fy, Size.X, 20, Ink(0xfff6e0, 0.08f), Ink(0xfff6e0, 0));
			Ui.PopClip();
			Ui.Frame(Window.Min.X - 1, Window.Min.Y - 1, Size.X + 2, Size.Y + 2, 2, UiInk::Print);
			Ui.Frame(Window.Min.X - 7, Window.Min.Y - 7, Size.X + 14, Size.Y + 14, 1, UiInk::Print);

			if (!bMouse || (Ui.Controls && Ui.Controls->IsPad()))
			{
				Ui.Sprite(TEXT("pencil_ring"), Cursor.X, Cursor.Y, 62, 62, 0, UiInk::Signal);
				Ui.Disc(Cursor.X, Cursor.Y, 3, UiInk::Signal);
			}
		}

		void PaintMargin(FUi& Ui)
		{
			const FUiText Small = FUiText(EUiFace::Heavy, 13, UiInk::Print).Centre();
			for (int32 Cell = 0; Cell < 8; ++Cell)
			{
				const FVector2f A = Spot(Origin + FVector2f(Cell, Cell) * Square), B = Spot(Origin + FVector2f(Cell + 1, Cell + 1) * Square);
				// The letter stays in the middle of the part you can see.
				const float L = FMath::Max(A.X, Window.Min.X), R = FMath::Min(B.X, Window.Max.X), T = FMath::Max(A.Y, Window.Min.Y), D = FMath::Min(B.Y, Window.Max.Y);
				if (R - L > 24) Ui.Text((L + R) / 2, Window.Min.Y - 13, FString::Chr(TCHAR('A' + Cell)), Small);
				if (D - T > 24) Ui.Text(Window.Min.X - 19, (T + D) / 2 + 5, FString::FromInt(Cell + 1), Small);
			}
			// The scale bar rounds to something a clerk would print.
			float Bar = 1000;
			for (const float Try : {1000.f, 500.f, 200.f, 100.f, 50.f}) { Bar = Try; if (Try / Scale() < 260) break; }
			const float Long = Bar / Scale(), Bx = Window.Max.X - Long - 60, By = Window.Max.Y + 11;
			for (int32 Part = 0; Part < 4; ++Part) Ui.Box(Bx + Long * Part / 4, By, Long / 4, 7, Part % 2 ? UiInk::Paper : UiInk::Print);
			Ui.Frame(Bx, By, Long, 7, 1, UiInk::Print);
			Ui.Text(Bx + Long + 8, By + 9, Bar >= 1000 ? TEXT("1 km") : FString::Printf(TEXT("%d m"), FMath::RoundToInt32(Bar)), Typed(14));
			Ui.Text(Window.Min.X, By + 10, TEXT("Ediție oficială. Străzile care lipsesc sunt în reparații.  Missing streets are under repair."), Typed(14));
			// North.
			const float Nx = Window.Max.X - 44, Ny = Window.Min.Y + 58;
			Ui.Disc(Nx, Ny, 27, Ink(0x0c171a, 0.6f));
			const FVector2f West[] = {{Nx, Ny - 21}, {Nx, Ny + 9}, {Nx - 10, Ny + 16}}, East[] = {{Nx, Ny - 21}, {Nx + 10, Ny + 16}, {Nx, Ny + 9}};
			Ui.Poly(West, UiInk::Signal);
			Ui.Poly(East, UiInk::Cream);
			Ui.Text(Nx, Ny - 32, TEXT("N"), FUiText(EUiFace::Heavy, 18).Centre().Haloed(0.7f));
		}

		void PaintWay(FUi& Ui)
		{
			if (Way.Num() < 2) return;
			const FLinearColor Tone = UiRoute::Pin() ? UiInk::Cyan : UiInk::Gold;
			Trace(Ui, Way, [&](TConstArrayView<FVector2f> Piece)
			{
				Ui.Stroke(Piece, 10, Ink(0x0c171a, 0.75f));
				Ui.Stroke(Piece, 5.5f, Tone);
				Ui.Dashes(Piece, 2, 12, 10, Ink(0x0c171a, 0.55f), Ui.bReducedMotion ? 0 : -Ui.Time * 18);
			});
		}

		void PaintPlaces(FUi& Ui)
		{
			const FBox2f Near = Window.ExpandBy(30);
			struct FHit { const UiAtlas::FStop* Stop; FVector2f At; int32 Number; };
			TArray<FHit> Hits;
			int32 Number = 0;
			for (const UiAtlas::FStop& Stop : UiAtlas::Stops())
			{
				const bool bPlace = Stop.From <= 0 && !Stop.Id.ToString().StartsWith(TEXT("metro-"));
				if (bPlace) ++Number;
				const FVector2f At = Spot(Stop.At);
				if (!Shown(Stop) || !Near.IsInside(At)) continue;
				Hits.Add({&Stop, At, bPlace ? Number : 0});
				Taken.Add(FBox2f(At - FVector2f(15, 15), At + FVector2f(15, 15)));
			}
			// The big places first, so their names win the room.
			Hits.StableSort([](const FHit& A, const FHit& B) { return A.Stop->From < B.Stop->From; });
			for (const FHit& Hit : Hits)
			{
				const bool bHot = Window.IsInside(Cursor) && FVector2f::Distance(Cursor, Hit.At) < 24;
				const float Size = bHot ? 1.2f : 1;
				Ui.Disc(Hit.At.X + 1, Hit.At.Y + 2, 16 * Size, Ink(0x05090a, 0.6f));
				if (Hit.Number)
				{
					Ui.Disc(Hit.At.X, Hit.At.Y, 15 * Size, UiInk::Cream);
					Ui.Disc(Hit.At.X, Hit.At.Y, 12.6f * Size, UiInk::PrintRed);
					Ui.Text(Hit.At.X, Hit.At.Y + 6, FString::FromInt(Hit.Number), FUiText(EUiFace::Heavy, 17).Centre());
				}
				else if (Hit.Stop->From <= 0)
				{
					Ui.Round(Hit.At.X - 13, Hit.At.Y - 13, 26, 26, 4, Ink(0x2f62b5));
					Ui.Text(Hit.At.X, Hit.At.Y + 7, TEXT("M"), FUiText(EUiFace::Heavy, 20).Centre());
				}
				else
				{
					Ui.Disc(Hit.At.X, Hit.At.Y, 15 * Size, Ink(0x1f3a3f));
					Ui.Ring(Hit.At.X, Hit.At.Y, 14 * Size, 1.6f, UiInk::Cream);
					Ui.Sprite(FName(FString(TEXT("icon_mark_")) + Hit.Stop->Mark.ToString()), Hit.At.X, Hit.At.Y, 19 * Size, 19 * Size, 0, UiInk::Cream);
				}
				const FUiText Style(Hit.Number ? EUiFace::Heavy : EUiFace::Body, Hit.Number ? 19 : 17, bHot ? UiInk::Gold : UiInk::Cream);
				const FString& Text = bHot ? Hit.Stop->Name : Hit.Stop->Label;
				if (!Label(Ui, Hit.At, 21, Text, Style) && bHot) Ui.Text(Hit.At.X, Hit.At.Y - 24, Text, Style.Centre().Haloed(0.9f));
			}
		}

		void PaintLines(FUi& Ui)
		{
			const TArray<FLineOnMap>& Lines = Transit();
			for (int32 Index = 0; Index < Lines.Num(); ++Index)
			{
				const FLineOnMap& Line = Lines[Index];
				const bool bMetro = Line.Number == TEXT("M2");
				Trace(Ui, Line.Way, [&](TConstArrayView<FVector2f> Piece)
				{
					// Shared streets carry the lines side by side.
					TArray<FVector2f> Beside(Piece);
					if (!bMetro) for (FVector2f& Point : Beside) Point += FVector2f(1, 1) * (Index - 1.5f) * 5.f;
					Ui.Stroke(Beside, bMetro ? 13 : 9, Ink(0x0c171a, 0.8f));
					if (bMetro) { Ui.Stroke(Beside, 9, Ink(0x2f62b5)); Ui.Dashes(Beside, 3, 10, 8, Line.Color); }
					else Ui.Stroke(Beside, 5.5f, Line.Color);
				});
			}
			for (int32 Index = Lines.Num() - 1; Index >= 0; --Index)
			{
				const FLineOnMap& Line = Lines[Index];
				const bool bMetro = Line.Number == TEXT("M2");
				for (int32 At = 0; At < Line.At.Num(); ++At)
				{
					const FVector2f Point = Spot(Line.At[At]);
					if (!Window.IsInside(Point)) continue;
					Taken.Add(FBox2f(Point - FVector2f(13, 13), Point + FVector2f(13, 13)));
					if (bMetro)
					{
						Ui.Round(Point.X - 15, Point.Y - 15, 30, 30, 5, UiInk::Cream);
						Ui.Round(Point.X - 13, Point.Y - 13, 26, 26, 4, Ink(0x2f62b5));
						Ui.Text(Point.X, Point.Y + 7, TEXT("M"), FUiText(EUiFace::Heavy, 20).Centre());
					}
					else
					{
						Ui.Disc(Point.X, Point.Y, 11, Ink(0x0c171a));
						Ui.Disc(Point.X, Point.Y, 9, UiInk::Cream);
						Ui.Disc(Point.X, Point.Y, 5, Line.Color);
					}
				}
			}
			for (const FLineOnMap& Line : Lines)
				for (int32 At = 0; At < Line.At.Num(); ++At)
					if (const FVector2f Point = Spot(Line.At[At]); Window.IsInside(Point)) Label(Ui, Point, 19, StopName(Line.Stops[At]), FUiText(EUiFace::Heavy, 19));
		}
		static FString StopName(FName Key)
		{
			static const TMap<FName, FString> Names = []
			{
				TMap<FName, FString> Out;
				const TSharedPtr<FJsonObject> World = AusterityData::Load(TEXT("world/transit.json"));
				for (const TCHAR* List : {TEXT("buses"), TEXT("metro")})
					for (const auto& Each : UiJson::List(World, List)) Out.Add(FName(UiJson::Str(Each, TEXT("key"))), UiJson::Str(Each, TEXT("name")));
				return Out;
			}();
			const FString* Found = Names.Find(Key);
			return Found ? *Found : Key.ToString();
		}

		void PaintMarks(FUi& Ui)
		{
			// Where it points is off the sheet: hold it at the edge.
			const FBox2f Inner = Window.ExpandBy(-24);
			if (Goal.bHasMarker)
			{
				const FVector2f At = Inner.GetClosestPointTo(Spot(UiAtlas::FromWorld(Goal.Marker)));
				const FVector2f Outer[] = {{At.X, At.Y - 17}, {At.X + 17, At.Y}, {At.X, At.Y + 17}, {At.X - 17, At.Y}};
				const FVector2f Core[] = {{At.X, At.Y - 12}, {At.X + 12, At.Y}, {At.X, At.Y + 12}, {At.X - 12, At.Y}};
				if (!Ui.bReducedMotion)
				{
					const float Beat = FMath::Frac(float(Ui.Time) * 0.6f);
					Ui.Ring(At.X, At.Y, 16 + Beat * 26, 2, Fade(UiInk::Gold, 1 - Beat));
				}
				Ui.Poly(Outer, UiInk::Night);
				Ui.Poly(Core, UiInk::Gold);
			}
			const FVector2f Me = Inner.GetClosestPointTo(Spot(Here));
			Ui.Glow(Me.X, Me.Y, 44, Ink(0x000000, 0.7f));
			Ui.Sprite(TEXT("icon_player"), Me.X, Me.Y, 40, 40, Facing, UiInk::White);
			if (const TOptional<FVector2f> Pin = UiRoute::Pin())
			{
				const FVector2f At = Inner.GetClosestPointTo(Spot(*Pin));
				const float Fall = Ui.bReducedMotion ? 1 : UiMath::Land(UiMath::Ramp(PinAge, 0, 0.24f));
				Ui.Disc(At.X, At.Y, 4, Ink(0x05090a, 0.6f));
				Ui.Sprite(TEXT("pushpin"), At.X + 9, At.Y - 17 - (1 - Fall) * 60, 44, 44, 0, UiInk::White);
			}
		}

		void PaintCard(FUi& Ui, float X, float Y, float Width, float Height)
		{
			Ui.Push(X, Y, Ui.bReducedMotion ? 0 : 0.45f);
			Sheet(Ui, 0, 0, Width, Height, 11);
			const float Pad = 30, Inner = Width - Pad * 2;
			Ui.Text(Pad, 42, bTransit ? TEXT("I.T.B.  /  METROREX") : TEXT("O.N.T. CARPAȚI  /  EDIȚIA A II-A"), Caps(14));
			Rule(Ui, Pad, 54, Inner, UiInk::PrintRed, 2);
			Ui.Fit(Pad, 116, Inner, bTransit ? TEXT("Transport în comun") : TEXT("Harta turistică"), Head(58));
			Ui.Text(Pad, 143, bTransit ? TEXT("Buses and metro. One leu, one way.") : TEXT("Tourist map, corrected by hand"), Copy(19));

			// Two tabs cut into the card.
			float Tab = Pad;
			for (const bool bWhich : {false, true})
			{
				const FString Words = bWhich ? TEXT("Transport") : TEXT("Străzi");
				const float Wide = Inner / 2 - 4;
				const bool bHot = Ui.Item(bWhich ? TEXT("transit") : TEXT("streets"), Tab, 160, Wide, 34);
				const bool bOn = bWhich == bTransit;
				if (bOn) Ui.Box(Tab, 160, Wide, 34, UiInk::Print);
				else Ui.Frame(Tab, 160, Wide, 34, 1.6f, bHot ? UiInk::PrintRed : UiInk::Print);
				Ui.Text(Tab + Wide / 2, 184, Upper(Words), FUiText(EUiFace::Heavy, 18, bOn ? UiInk::Cream : bHot ? UiInk::PrintRed : UiInk::Print, 0.06f).Centre());
				Tab += Wide + 8;
			}

			float Row = 226;
			const auto Mark = [&](const FLinearColor& Tone)
			{
				const FVector2f Shape[] = {{Pad + 9, Row - 15}, {Pad + 18, Row - 6}, {Pad + 9, Row + 3}, {Pad, Row - 6}};
				Ui.Poly(Shape, Tone);
				Ui.Stroke(Shape, 1.6f, UiInk::Print, true);
			};
			const FString District = UiAtlas::District(Here);
			Ui.Sprite(TEXT("icon_player"), Pad + 9, Row - 6, 24, 24, 0, UiInk::Print);
			Ui.Fit(Pad + 30, Row, Inner - 30, District.IsEmpty() ? TEXT("You are here") : FString::Printf(TEXT("You are in %s"), *District), Copy(20));
			Row += 29;
			if (!Goal.Title.IsEmpty())
			{
				Mark(UiInk::Gold);
				const float Far = Goal.bHasMarker && !UiRoute::Pin() ? UiRoute::Length(Way) : 0;
				const FString Distance = Far > 1 ? Kilometres(Far) : FString();
				Ui.Fit(Pad + 30, Row, Inner - 40 - Ui.Measure(Distance, Typed(18)), Goal.Title, Copy(20));
				Ui.Text(Pad + Inner, Row, Distance, Typed(18).Right());
				Row += 29;
			}
			Mark(UiInk::Cyan);
			Ui.Text(Pad + 30, Row, UiRoute::Pin() ? TEXT("Your pin") : TEXT("No pin yet"), Copy(20));
			if (UiRoute::Pin()) Ui.Text(Pad + Inner, Row, Kilometres(UiRoute::Length(Way)), Typed(18).Right());
			Row += 18;
			Rule(Ui, Pad, Row, Inner, UiInk::Print, 1);
			Row += 28;
			if (bTransit) PaintTimetable(Ui, Pad, Row, Inner, Height);
			else PaintIndex(Ui, Pad, Row, Inner, Height);
			Ui.Pop();
		}

		void PaintIndex(FUi& Ui, float X, float Y, float Width, float Height)
		{
			TArray<const UiAtlas::FStop*> Places;
			for (const UiAtlas::FStop& Stop : UiAtlas::Stops())
				if (Stop.From <= 0 && !Stop.Id.ToString().StartsWith(TEXT("metro-"))) Places.Add(&Stop);
			const float Room = Height - Y - 150;
			const float Step = FMath::Clamp(Room / FMath::Max(1, Places.Num()), 26.f, 37.f);
			for (int32 At = 0; At < Places.Num(); ++At)
			{
				const bool bHot = Ui.Item(FName(TEXT("place-") + Places[At]->Id.ToString()), X - 6, Y - Step * 0.68f, Width + 12, Step);
				if (bHot) Ui.Box(X - 6, Y - Step * 0.68f, Width + 12, Step, Ink(0xa4352a, 0.12f));
				Ui.Disc(X + 11, Y - 6, 11, UiInk::PrintRed);
				Ui.Text(X + 11, Y, FString::FromInt(At + 1), FUiText(EUiFace::Heavy, 15).Centre());
				const FUiText Style = Copy(19.5f, bHot ? UiInk::PrintRed : UiInk::Print);
				const float Used = Ui.Fit(X + 32, Y, Width - 90, Places[At]->Name, Style);
				const FVector2f In = (Places[At]->At - Origin) / Square;
				Leader(Ui, X + 40 + Used, Y - 1, Width - 84 - Used, Ink(0x182f36, 0.5f));
				Ui.Text(X + Width, Y, FString::Printf(TEXT("%c%d"), TCHAR('A' + FMath::FloorToInt32(In.X)), FMath::FloorToInt32(In.Y) + 1), Typed(17).Right());
				Y += Step;
			}
			Y += 2;
			Rule(Ui, X, Y - 14, Width, UiInk::Print, 1);
			const FVector2f Sample[] = {{X, Y + 9}, {X + 44, Y + 9}};
			Ui.Dashes(Sample, 4, 9, 6, Ink(0x9a7a3e));
			Ui.Text(X + 56, Y + 15, TEXT("Track. Good for a Dacia, bad for its owner."), Copy(16.5f));
			Ui.Block(X, Y + 30, Width, TEXT("Nu e pe hartă? Întreabă la bloc."), Hand(27));
		}

		void PaintTimetable(FUi& Ui, float X, float Y, float Width, float Height)
		{
			for (const FLineOnMap& Line : Transit())
			{
				const bool bMetro = Line.Number == TEXT("M2");
				Ui.Round(X, Y - 22, 62, 34, bMetro ? 5 : 17, bMetro ? Ink(0x2f62b5) : UiInk::Print);
				if (!bMetro) Ui.RoundFrame(X, Y - 22, 62, 34, 17, 3, Line.Color);
				Ui.Text(X + 31, Y + 3, Line.Number, FUiText(EUiFace::Heavy, 21).Centre());
				Ui.Fit(X + 76, Y + 2, Width - 76, Line.Between, FUiText(EUiFace::Heavy, 20, UiInk::Print));
				FString Stops;
				for (const FName Each : Line.Stops) Stops += (Stops.IsEmpty() ? TEXT("") : TEXT("  ·  ")) + StopName(Each);
				Y += 14;
				Y += Ui.Block(X, Y, Width, Stops, Copy(17.5f)) + 34;
			}
			Rule(Ui, X, Y - 26, Width, UiInk::Print, 1);
			Ui.Block(X, Y - 14, Width, TEXT("Călătorii fără bilet vor fi văzuți cu ochi răi.\nPassengers without a ticket will be frowned upon."), Typed(16));
		}
	};
}

TSharedRef<FUiScreen> UiPages::Map() { return MakeShared<FMap>(false); }
TSharedRef<FUiScreen> UiPages::Buses() { return MakeShared<FMap>(true); }
