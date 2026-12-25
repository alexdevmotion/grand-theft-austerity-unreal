#include "AusterityAxes.h"
#include "AusterityControls.h"
#include "AusterityData.h"
#include "AusterityEvents.h"
#include "AusterityLog.h"
#include "AusteritySettings.h"
#include "AusterityState.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"
#include "UiAtlas.h"
#include "UiPages.h"
#include "UiPrint.h"
#include "UiRoute.h"
#include "UiStage.h"
#include "UnrealClient.h"

using namespace UiPrint;

namespace
{
	/** Frames on a roll: eight assignments and four of your own. */
	constexpr int32 RollSize = 12;
	constexpr int32 Slots = 20;

	struct FSubject
	{
		FName Id;
		FString Name, Where;
		int32 Slot = 0;
		FVector2f Pin;
		FVector Centre;
		/** Centimetres. */
		float Span = 0, Depth = 0, Range = 0;
	};

	const TArray<FSubject>& Subjects()
	{
		static const TArray<FSubject> Loaded = []
		{
			TArray<FSubject> Out;
			for (const auto& Each : UiJson::List(AusterityData::Load(TEXT("ui/photo.json")), TEXT("subjects")))
			{
				const TArray<double> Pin = UiJson::Numbers(Each, TEXT("pin")), At = UiJson::Numbers(Each, TEXT("at"));
				if (Pin.Num() < 2 || At.Num() < 3) continue;
				FSubject& Next = Out.AddDefaulted_GetRef();
				Next.Id = FName(UiJson::Str(Each, TEXT("id")));
				Next.Name = UiJson::Str(Each, TEXT("name"));
				Next.Where = UiJson::Str(Each, TEXT("where"));
				Next.Slot = UiJson::Num(Each, TEXT("slot"));
				Next.Pin = FVector2f(Pin[0], Pin[1]);
				Next.Centre = AusterityAxes::FromRef(FVector(At[0], At[1], At[2]));
				Next.Span = UiJson::Num(Each, TEXT("span")) * 100;
				Next.Depth = UiJson::Num(Each, TEXT("depth")) * 100;
				Next.Range = UiJson::Num(Each, TEXT("range")) * 100;
			}
			return Out;
		}();
		return Loaded;
	}
	const FSubject* SubjectAt(int32 Slot) { return Subjects().FindByPredicate([Slot](const FSubject& Each) { return Each.Slot == Slot; }); }
	/** The four personal frames are on both rolls. */
	int32 OnRoll(int32 Place, bool bTravel) { return bTravel && Place < 8 ? Place + RollSize : Place; }

	/** The prints, one small JPG per frame, beside the saves. */
	namespace Album
	{
		FString Folder() { return FPaths::ProjectSavedDir() / TEXT("Fotoclub"); }
		FString File(int32 Slot) { return Folder() / FString::Printf(TEXT("%02d.jpg"), Slot + 1); }
		bool Has(int32 Slot) { return IFileManager::Get().FileExists(*File(Slot)); }
		int32 Count(bool bTravel)
		{
			int32 Out = 0;
			for (int32 Place = 0; Place < 8; ++Place) Out += Has(OnRoll(Place, bTravel));
			return Out;
		}
		/** The first empty personal frame, then the oldest. */
		int32 Spare()
		{
			int32 Best = 8;
			FDateTime Oldest = FDateTime::MaxValue();
			for (int32 Slot = 8; Slot < RollSize; ++Slot)
			{
				if (!Has(Slot)) return Slot;
				const FDateTime Made = IFileManager::Get().GetTimeStamp(*File(Slot));
				if (Made < Oldest) { Oldest = Made; Best = Slot; }
			}
			return Best;
		}
		FName Picture(UUiArt& Art, int32 Slot, bool bAgain = false)
		{
			const FName Name(FString::Printf(TEXT("print_%02d"), Slot));
			static TMap<FName, FDateTime> Known;
			if (!Has(Slot)) return NAME_None;
			const FDateTime Made = IFileManager::Get().GetTimeStamp(*File(Slot));
			if (const FDateTime* Before = Known.Find(Name); Before && *Before == Made && !bAgain) return Name;
			if (UTexture2D* Texture = FImageUtils::ImportFileAsTexture2D(File(Slot)))
			{
				Art.Put(Name, Texture);
				Known.Add(Name, Made);
				return Name;
			}
			return NAME_None;
		}
		FString Label(int32 Slot)
		{
			const FSubject* Subject = SubjectAt(Slot);
			return Subject ? Subject->Name : FString::Printf(TEXT("Clișee libere · %02d"), Slot - 7);
		}
	}

	/** The contact sheet of both rolls, with the picked print beside it. */
	class FAlbum : public FUiScreen
	{
	public:
		FAlbum(bool bInTravel, int32 Slot) : bTravel(bInTravel) { Focus = FName(*FString::Printf(TEXT("frame%d"), Slot >= RollSize ? Slot - RollSize : FMath::Max(0, Slot))); }
		virtual FName Name() const override { return TEXT("album"); }
		virtual bool IsOpaque() const override { return true; }
		virtual bool Pauses() const override { return true; }
		virtual void Open() override { Stage->Cue(TEXT("paper")); }
		virtual void Back() override { Stage->Close(this); }
		virtual void Page(int32 Step) override
		{
			bTravel = !bTravel;
			Turned = Age;
			Stage->Cue(TEXT("paper"));
		}
		virtual void Activate(FName Id) override { Guide(); }
		virtual bool Key(const FKey& Key, bool bRepeat) override
		{
			if (bRepeat) return false;
			if (Key == EKeys::G || Key == EKeys::Gamepad_FaceButton_Left) { Guide(); return true; }
			if (Key == EKeys::I) { Back(); return true; }
			if (Key == EKeys::Gamepad_FaceButton_Top) { Page(1); return true; }
			return false;
		}

		virtual void Paint(FUi& Ui) override
		{
			const float In = Ui.bReducedMotion ? 1 : UiMath::EaseOut(Entered(0.35f));
			Ui.Cover(TEXT("wood"), 0, 0, Ui.W, Ui.H, Ink(0x6d5644));
			Ui.Glow(Ui.W * 0.36f, Ui.H * 0.3f, Ui.H * 0.95f, Ink(0xff9a4d, 0.16f));
			Ui.Image(TEXT("vignette"), 0, 0, Ui.W, Ui.H, Ink(0x000000, 0.9f));
			Ui.PushFade(In);
			const int32 Place = FMath::Clamp(FCString::Atoi(*Focus.ToString().Replace(TEXT("frame"), TEXT(""))), 0, RollSize - 1);
			const int32 Slot = OnRoll(Place, bTravel);
			const float SheetWidth = 800, Left = 90, Gap = 70;
			const float X = Ui.W - SheetWidth - 84;
			PaintPrint(Ui, Left, X - Left - Gap, Slot);
			PaintSheet(Ui, X, 58, SheetWidth, Ui.H - 160, Place);
			Ui.PopFade();
			Hints(Ui, Left, Ui.H - 46, {Arrows(TEXT("Browse")), {TEXT("=Tab|Y"), bTravel ? TEXT("București roll") : TEXT("Mountains and sea roll")}, {TEXT("=G|X"), TEXT("Take me there")}, BackOut(TEXT("Back"))}, Copy(19, UiInk::Cream));
		}

	private:
		bool bTravel = false;
		float Turned = -10;

		void Guide()
		{
			const int32 Slot = OnRoll(FCString::Atoi(*Focus.ToString().Replace(TEXT("frame"), TEXT(""))), bTravel);
			const FSubject* Subject = SubjectAt(Slot);
			if (!Subject) { Stage->Cue(TEXT("denied"), 0.6f); return; }
			UiRoute::SetPin(Subject->Pin);
			Stage->Cue(TEXT("pin"));
			FAusterityEvent Event;
			Event.Name = TEXT("toast");
			Event.Text = FString::Printf(TEXT("%s is on your map"), *Subject->Name);
			UAusterityEvents::Send(Stage, Event);
			Stage->CloseAll();
		}

		void PaintPrint(FUi& Ui, float X, float Width, int32 Slot)
		{
			const FSubject* Subject = SubjectAt(Slot);
			const FName Picture = Album::Picture(Stage->Art(), Slot);
			const float High = FMath::Min(Width / 1.5f, 560.f), Wide = High * 1.5f;
			Ui.Push(X + Width / 2, Ui.H / 2 - 40, Ui.bReducedMotion ? 0 : -1.8f);
			Ui.Shadow(-Wide / 2 - 26, -High / 2 - 26, Wide + 52, High + 140, 40, 0.8f);
			// Glossy paper with a white border, and room to write on.
			Ui.Box(-Wide / 2 - 26, -High / 2 - 26, Wide + 52, High + 140, Ink(0xf6efdf));
			if (!Picture.IsNone()) Ui.Cover(Picture, -Wide / 2, -High / 2, Wide, High);
			else
			{
				Ui.WashDown(-Wide / 2, -High / 2, Wide, High, Ink(0x3a3531), Ink(0x1f1b19));
				Ui.Text(0, -10, Subject ? TEXT("NEEXPUS") : TEXT("CLIȘEU LIBER"), Head(58, Ink(0xf6efdf, 0.5f)).Centre());
				Ui.Text(0, 28, Subject ? TEXT("Not taken yet") : TEXT("Yours to fill"), Copy(21, Ink(0xf6efdf, 0.6f)).Centre());
			}
			Ui.Text(-Wide / 2, High / 2 + 48, Album::Label(Slot), Hand(44));
			const FString Note = Subject ? (Picture.IsNone() ? Subject->Where : FString(bTravel ? TEXT("Munte și mare") : TEXT("Vederi din București"))) : FString(TEXT("Press the shutter anywhere to make a print."));
			Ui.Fit(-Wide / 2, High / 2 + 88, Wide - 90, Note, Typed(18));
			Ui.Text(Wide / 2, High / 2 + 88, FString::Printf(TEXT("Nr. %02d"), Slot + 1), Typed(18, UiInk::PrintRed).Right());
			Ui.Sprite(TEXT("tape"), 0, -High / 2 - 26, 170, 52, 2);
			Ui.Pop();
		}

		void PaintSheet(FUi& Ui, float X, float Y, float Width, float Height, int32 Picked)
		{
			const float Flip = Ui.bReducedMotion ? 1 : UiMath::EaseOut((Age - Turned) / 0.3f);
			Ui.Push(X + Width / 2, Y + Height / 2, (bTravel ? -0.6f : 0.7f) + (1 - Flip) * 3);
			const float Bx = -Width / 2, By = -Height / 2;
			Ui.Shadow(Bx, By, Width, Height, 44, 0.85f);
			Ui.Box(Bx, By, Width, Height, Ink(0xefe7d4));
			Ui.Box(Bx + 12, By + 12, Width - 24, Height - 24, Ink(0x100d0c));
			const int32 Done = Album::Count(bTravel);
			Ui.Text(Bx + 38, By + 72, bTravel ? TEXT("MUNTE ȘI MARE") : TEXT("VEDERI DIN BUCUREȘTI"), Head(50, Ink(0xf3ead8)));
			Ui.Text(Bx + 38, By + 102, Done == 8 ? FString(TEXT("Series complete. The last four frames are yours.")) : FString::Printf(TEXT("%d of 8 views. The last four frames are yours."), Done), Copy(19, Ink(0xf3ead8, 0.75f)));
			Ui.Text(Bx + Width - 38, By + 72, TEXT("FOTOCLUB"), FUiText(EUiFace::Heavy, 18, Ink(0xff9a62), 0.2f).Right());

			// Three strips of four, cut from the roll and laid on the paper.
			const float StripTop = By + 128, StripHeight = (Height - 128 - 40) / 3, Across = Width - 24;
			for (int32 Strip = 0; Strip < 3; ++Strip)
			{
				const float Sy = StripTop + Strip * StripHeight, Film = StripHeight - 14;
				const float Skew = (UiMath::Hash(Strip * 7 + bTravel * 31) - 0.5f) * 7;
				Ui.Push(Bx + 12 + Across / 2 + Skew, Sy + Film / 2, (UiMath::Hash(Strip + 3 + bTravel * 5) - 0.5f) * 0.9f);
				Ui.Box(-Across / 2 + 6, -Film / 2, Across - 12, Film, Ink(0x2a211d));
				for (float Hole = -Across / 2 + 18; Hole < Across / 2 - 24; Hole += 25)
					for (const float Side : {-Film / 2 + 7, Film / 2 - 19}) Ui.Round(Hole, Side, 13, 12, 3, Ink(0xf3ead8, 0.9f));
				const float Cell = (Across - 28) / 4, FrameHigh = Film - 66, FrameWide = FMath::Min(Cell - 12, FrameHigh * 1.5f);
				for (int32 Column = 0; Column < 4; ++Column)
				{
					const int32 Place = Strip * 4 + Column, Slot = OnRoll(Place, bTravel);
					const float Cx = -Across / 2 + 14 + Cell * (Column + 0.5f);
					const bool bHot = Ui.Item(FName(*FString::Printf(TEXT("frame%d"), Place)), Cx - Cell / 2, -Film / 2, Cell, Film);
					const FName Picture = Album::Picture(Stage->Art(), Slot);
					if (!Picture.IsNone()) Ui.Cover(Picture, Cx - FrameWide / 2, -FrameHigh / 2, FrameWide, FrameHigh);
					else
					{
						Ui.Box(Cx - FrameWide / 2, -FrameHigh / 2, FrameWide, FrameHigh, Ink(0x0c0a09));
						Ui.Fit(Cx - FrameWide / 2 + 10, FrameHigh / 2 - 12, FrameWide - 20, Album::Label(Slot), Copy(15, Ink(0xf3ead8, 0.42f)));
					}
					Ui.Text(Cx - FrameWide / 2, -Film / 2 + 31, FString::Printf(TEXT("%d"), Slot + 1), FUiText(EUiFace::Heavy, 13, Ink(0xffa04f)));
					Ui.Text(Cx + FrameWide / 2, -Film / 2 + 31, Column % 2 ? TEXT("20 DIN") : TEXT("AZO"), FUiText(EUiFace::Heavy, 11, Ink(0xffa04f, 0.75f), 0.1f).Right());
					if (bHot || Place == Picked)
					{
						// The editor's red wax pencil.
						Ui.Sprite(TEXT("pencil_ring"), Cx, 0, FrameWide + 56, FrameHigh + 54, Place % 2 ? 2.f : -2.f, Ink(0xff4a2c));
					}
				}
				Ui.Pop();
			}
			Ui.Pop();
		}
	};

	/** The viewfinder. The world stands still and a camera of its own takes over. */
	class FPhoto : public FUiScreen
	{
	public:
		virtual FName Name() const override { return TEXT("photo"); }
		virtual bool Pauses() const override { return true; }
		virtual bool TakesMouse() const override { return true; }
		virtual bool AutoFocus() const override { return false; }

		virtual void Open() override
		{
			APlayerController* Player = Stage->Player();
			if (!Player || !Player->PlayerCameraManager) return;
			const UAusterityState* State = Stage->State();
			AActor* Body = State && State->PlayerVehicle.IsValid() ? State->PlayerVehicle.Get() : State ? Cast<AActor>(State->PlayerOnFoot.Get()) : nullptr;
			if (!Body) Body = Player->GetPawn();
			Hero = Body;
			bDriving = State && State->PlayerVehicle.IsValid();
			Home = Body ? Body->GetActorLocation() : Player->PlayerCameraManager->GetCameraLocation();
			At = Player->PlayerCameraManager->GetCameraLocation();
			Turn = Player->PlayerCameraManager->GetCameraRotation();
			Turn.Roll = 0;
			Lens = FMath::Clamp(Player->PlayerCameraManager->GetFOVAngle(), 13.f, 100.f);
			Before = Player->GetViewTarget();
			FActorSpawnParameters Params;
			Params.ObjectFlags = RF_Transient;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			ACameraActor* Made = Player->GetWorld()->SpawnActor<ACameraActor>(At, Turn, Params);
			if (!Made) return;
			Camera = Made;
			Made->GetCameraComponent()->bConstrainAspectRatio = false;
			Player->SetViewTarget(Made);
			Scene = Nearby();
			bTravel = Scene ? Scene->Slot >= RollSize : UiAtlas::FromWorld(Home).X < -900 && UiAtlas::FromWorld(Home).Y < -700;
			Recent = Scene ? Scene->Slot : OnRoll(0, bTravel);
			Stage->Cue(TEXT("map.open"), 0.6f);
			Apply();
		}
		virtual void Closed() override
		{
			if (Waiting.IsValid()) UGameViewportClient::OnScreenshotCaptured().Remove(Waiting);
			if (Hero.IsValid() && bHidden) Hero->SetActorHiddenInGame(false);
			if (APlayerController* Player = Stage->Player())
			{
				if (Camera.IsValid() && Player->GetViewTarget() == Camera.Get()) Player->SetViewTarget(Before.IsValid() ? Before.Get() : Player->GetPawn());
			}
			if (Camera.IsValid()) Camera->Destroy();
		}
		virtual void Back() override { Stage->Close(this); }

		virtual bool Key(const FKey& Key, bool bRepeat) override
		{
			for (const FKey& Each : {EKeys::W, EKeys::A, EKeys::S, EKeys::D, EKeys::Q, EKeys::E, EKeys::Up, EKeys::Down, EKeys::Left, EKeys::Right, EKeys::LeftBracket, EKeys::RightBracket,
				EKeys::LeftShift, EKeys::Gamepad_LeftTrigger, EKeys::Gamepad_RightTrigger})
				if (Key == Each) { Held.Add(Key); return true; }
			if (Key == EKeys::Gamepad_LeftStick_Up || Key == EKeys::Gamepad_LeftStick_Down || Key == EKeys::Gamepad_LeftStick_Left || Key == EKeys::Gamepad_LeftStick_Right) return true;
			if (bRepeat) return true;
			if (Key == EKeys::SpaceBar || Key == EKeys::LeftMouseButton || Key == EKeys::Gamepad_FaceButton_Bottom) Shoot(false);
			else if (Key == EKeys::Enter || Key == EKeys::Gamepad_RightShoulder) Shoot(true);
			else if (Key == EKeys::F || Key == EKeys::Gamepad_FaceButton_Top) { Film = (Film + 1) % 3; Click(); }
			else if (Key == EKeys::V || Key == EKeys::Gamepad_LeftShoulder) { Focusing = (Focusing + 1) % 3; Click(); }
			else if (Key == EKeys::R || Key == EKeys::Gamepad_FaceButton_Left) FrameScene();
			else if (Key == EKeys::C || Key == EKeys::Gamepad_RightThumbstick) EyeLevel();
			else if (Key == EKeys::Equals || Key == EKeys::Add || Key == EKeys::Gamepad_DPad_Right) { Stops = FMath::Min(9, Stops + 1); Click(); }
			else if (Key == EKeys::Hyphen || Key == EKeys::Subtract || Key == EKeys::Gamepad_DPad_Left) { Stops = FMath::Max(-9, Stops - 1); Click(); }
			else if (Key == EKeys::H || Key == EKeys::Gamepad_DPad_Down) bClean = !bClean;
			else if (Key == EKeys::I || Key == EKeys::Gamepad_DPad_Up) Stage->Show(MakeShared<FAlbum>(bTravel, Recent));
			else if (Key == EKeys::Escape || Key == EKeys::RightMouseButton || Key == EKeys::Gamepad_FaceButton_Right || Key == EKeys::Gamepad_Special_Right) Back();
			else if (const FAusterityBinding* Binding = Stage->Controls() ? Stage->Controls()->Find(TEXT("photo")) : nullptr; Binding && (Binding->Key == Key || Binding->Spare == Key)) Back();
			return true;
		}
		virtual void Released(const FKey& Key) override { Held.Remove(Key); }
		virtual void Wheel(float Notches) override { Zoom(Notches * 0.11f); }
		virtual void Look(FVector2f Delta) override
		{
			const FAusterityPreferences& Prefs = Stage->Settings()->Current();
			const float Speed = 0.07f * Prefs.MouseSpeed * Lens / 80;
			Swing(Delta.X * Speed, -Delta.Y * Speed * (Prefs.bInvertLook ? -1 : 1));
		}
		virtual void Sticks(FVector2f Left, FVector2f Right, float Seconds) override
		{
			if (!Camera.IsValid()) return;
			const FAusterityPreferences& Prefs = Stage->Settings()->Current();
			FVector Way(Left.Y, Left.X, 0);
			FVector2f Round = Right * FVector2f(1, Prefs.bInvertLook ? -1 : 1) * Prefs.StickSpeed;
			float In = 0, Pace = 260;
			for (const FKey& Each : Held)
			{
				if (Each == EKeys::W) Way.X += 1;
				else if (Each == EKeys::S) Way.X -= 1;
				else if (Each == EKeys::D) Way.Y += 1;
				else if (Each == EKeys::A) Way.Y -= 1;
				else if (Each == EKeys::E) Way.Z += 1;
				else if (Each == EKeys::Q) Way.Z -= 1;
				else if (Each == EKeys::Up) Round.Y += 0.6f;
				else if (Each == EKeys::Down) Round.Y -= 0.6f;
				else if (Each == EKeys::Left) Round.X -= 0.6f;
				else if (Each == EKeys::Right) Round.X += 0.6f;
				else if (Each == EKeys::LeftShift) Pace = 700;
				else if (Each == EKeys::RightBracket || Each == EKeys::Gamepad_RightTrigger) In += 1;
				else if (Each == EKeys::LeftBracket || Each == EKeys::Gamepad_LeftTrigger) In -= 1;
			}
			if (In) Zoom(In * Seconds * 1.1f);
			if (!Round.IsNearlyZero()) Swing(Round.X * Seconds * 80 * Lens / 80, Round.Y * Seconds * 60 * Lens / 80);
			if (Way.IsNearlyZero()) return;
			Move(FRotator(0, Turn.Yaw, 0).RotateVector(Way.GetClampedToMaxSize(1)) * Pace * Seconds);
		}

		virtual void Tick(float Seconds) override
		{
			for (float* Each : {&NoteAge, &FlashAge}) *Each += Seconds;
			if ((NextLook -= Seconds) > 0) return;
			NextLook = 0.15f;
			Now = InFrame();
			if (Focusing) Sharp = Distance();
			Apply();
		}

		virtual void Paint(FUi& Ui) override
		{
			// Only the shutter shows on a clean frame.
			const float Shut = Ui.bReducedMotion ? 0 : 1 - UiMath::Ramp(FlashAge, 0, 0.24f);
			if (Shut > 0)
			{
				Ui.Box(0, 0, Ui.W, Ui.H * 0.5f * Shut, UiInk::Black);
				Ui.Box(0, Ui.H - Ui.H * 0.5f * Shut, Ui.W, Ui.H * 0.5f * Shut, UiInk::Black);
			}
			if (NoteAge < 2.6f)
			{
				Ui.PushFade(FMath::Min(UiMath::Ramp(NoteAge, 0.1f, 0.3f), 1 - UiMath::Ramp(NoteAge, 2.2f, 2.6f)));
				const FUiText Style(EUiFace::Heavy, 21);
				const float Wide = Ui.Measure(Note, Style) + 44;
				Ui.Box(Ui.W / 2 - Wide / 2, 112, Wide, 44, Ink(0x8b3427, 0.95f));
				Ui.Text(Ui.W / 2, 141, Note, Style.Centre());
				Ui.PopFade();
			}
			if (bClean) return;
			const float Edge = 44;
			Ui.WashDown(0, 0, Ui.W, 130, Ink(0x0b1417, 0.7f), Ink(0x0b1417, 0));
			Ui.WashDown(0, Ui.H - 150, Ui.W, 150, Ink(0x0b1417, 0), Ink(0x0b1417, 0.85f));
			const FUiText Top(EUiFace::Heavy, 19, UiInk::Cream, 0.12f);
			Ui.Text(Edge, 52, bTravel ? TEXT("FOTOCLUB  /  MUNTE ȘI MARE") : TEXT("FOTOCLUB  /  BUCUREȘTI"), Top);
			static const TCHAR* const Stocks[] = {TEXT("Color"), TEXT("Alb-negru"), TEXT("Diapozitiv")};
			static const TCHAR* const Depths[] = {TEXT("Deep focus"), TEXT("Centre focus"), TEXT("Portrait")};
			const FString Dial = FString::Printf(TEXT("%s   ·   %d mm   ·   %+.1f EV   ·   %s"), Stocks[Film], FMath::RoundToInt32(18 / FMath::Tan(FMath::DegreesToRadians(Lens / 2))), Stops / 3.f, Depths[Focusing]);
			Ui.Text(Ui.W / 2, 52, Dial, FUiText(EUiFace::Heavy, 19).Centre());
			Ui.Text(Ui.W - Edge, 52, FString::Printf(TEXT("%02d / 08"), Album::Count(bTravel)), Top.In(UiInk::Gold).Right());

			// The matte of an old viewfinder.
			const float X = Edge, Y = 84, Wide = Ui.W - Edge * 2, High = Ui.H - 84 - 128;
			const FLinearColor Hair = Ink(0xfff5cf, 0.26f), Mark = Ink(0xfff8e4, 0.85f);
			for (int32 Third = 1; Third < 3; ++Third)
			{
				Ui.Box(X + Wide * Third / 3, Y, 1, High, Hair);
				Ui.Box(X, Y + High * Third / 3, Wide, 1, Hair);
			}
			for (const float Cx : {X, X + Wide})
				for (const float Cy : {Y, Y + High})
				{
					const float Sx = Cx == X ? 1 : -1, Sy = Cy == Y ? 1 : -1;
					const FVector2f Corner[] = {{Cx + Sx * 30, Cy}, {Cx, Cy}, {Cx, Cy + Sy * 30}};
					Ui.Stroke(Corner, 2.4f, Mark);
				}
			const FLinearColor Aim = Now ? Ink(0xa5edd0) : Ink(0xfffbea, 0.62f);
			const float Mx = Ui.W / 2, My = Y + High / 2;
			for (const float Side : {-1.f, 1.f})
			{
				const FVector2f Bracket[] = {{Mx + Side * 34, My - 30}, {Mx + Side * 46, My - 30}, {Mx + Side * 46, My + 30}, {Mx + Side * 34, My + 30}};
				Ui.Stroke(Bracket, 1.6f, Aim);
			}
			Ui.Box(Mx - 6, My - 0.7f, 12, 1.4f, Aim);
			Ui.Box(Mx - 0.7f, My - 6, 1.4f, 12, Aim);

			const FString Caption = Now ? FString::Printf(TEXT("%s   ·   %s"), *Now->Name, Album::Has(Now->Slot) ? TEXT("New print") : TEXT("First print"))
				: Scene ? FString::Printf(TEXT("%s is close. {r} frames it."), *Scene->Name) : FString();
			if (!Caption.IsEmpty())
			{
				const FUiText Style(EUiFace::Heavy, 21, Now ? Ink(0xa5edd0) : UiInk::Cream);
				const bool bPad = Ui.Controls && Ui.Controls->IsPad();
				const FString Line = Caption.Replace(TEXT("{r}"), bPad ? TEXT("X") : TEXT("R"));
				const float Long = Ui.Measure(Line, Style) + (Now ? 74 : 44);
				Ui.Box(Mx - Long / 2, Y + High - 66, Long, 44, Ink(0x0b1417, 0.82f));
				if (Now) Ui.Disc(Mx - Long / 2 + 26, Y + High - 44, 6, Ink(0xa5edd0));
				Ui.Text(Mx - Long / 2 + (Now ? 48 : 22), Y + High - 37, Line, Style);
			}
			Hints(Ui, Edge, Ui.H - 84, {{TEXT("=Space|A"), TEXT("Shutter")}, {TEXT("=Enter|RB"), TEXT("Save PNG")}, {TEXT("=F|Y"), TEXT("Film")}, {TEXT("=V|LB"), TEXT("Focus")}, {TEXT("=− +|◄ ►"), TEXT("Light")}, {TEXT("=Wheel|LT RT"), TEXT("Lens")}}, Copy(18, UiInk::Cream).Haloed(0.5f));
			Hints(Ui, Edge, Ui.H - 42, {{TEXT("=W A S D|LS"), TEXT("Walk")}, {TEXT("=Q E"), TEXT("Down, up")}, {TEXT("=C|RS"), TEXT("Eye level")}, {TEXT("=H|▼"), TEXT("Hide the frame")}, {TEXT("=I|▲"), TEXT("Album")}, BackOut(TEXT("Put it away"))}, Copy(18, UiInk::Cream).Haloed(0.5f));
		}

	private:
		TWeakObjectPtr<ACameraActor> Camera;
		TWeakObjectPtr<AActor> Before, Hero;
		bool bDriving = false, bHidden = false;
		FVector Home = FVector::ZeroVector, At = FVector::ZeroVector;
		FRotator Turn = FRotator::ZeroRotator;
		float Lens = 80;
		int32 Film = 0, Focusing = 0, Stops = 0;
		float Sharp = 500;
		bool bClean = false, bTravel = false;
		int32 Recent = 0;
		const FSubject* Scene = nullptr;
		const FSubject* Now = nullptr;
		float NextLook = 0;
		TSet<FKey> Held;
		FString Note;
		float NoteAge = 100, FlashAge = 100;
		FDelegateHandle Waiting;

		void Click() { Stage->Cue(TEXT("tick"), 0.6f); Apply(); }
		void Say(const FString& Text) { Note = Text; NoteAge = 0; }
		FVector Eyes() const { return Home + FVector(0, 0, bDriving ? 130 : 72); }

		void Swing(float Yaw, float Pitch)
		{
			Turn.Yaw = FRotator::NormalizeAxis(Turn.Yaw + Yaw);
			Turn.Pitch = FMath::Clamp(Turn.Pitch + Pitch, -80.f, 80.f);
			Apply();
		}
		void Zoom(float By)
		{
			Lens = FMath::Clamp(Lens * FMath::Exp(-By), 13.f, 100.f);
			Apply();
		}
		/** On foot inside a small circle, never through a wall. */
		void Move(const FVector& By)
		{
			UWorld* World = Stage->Player() ? Stage->Player()->GetWorld() : nullptr;
			if (!World) return;
			FCollisionQueryParams Query(TEXT("Photo"), false, Hero.Get());
			FVector Next = Home + (At + By - Home).GetClampedToMaxSize(1500);
			FHitResult Hit;
			for (int32 Try = 0; Try < 2 && World->SweepSingleByChannel(Hit, At, Next, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(20), Query); ++Try)
				Next = Hit.bStartPenetrating ? At + By : Hit.Location + Hit.ImpactNormal * 0.5f + FVector::VectorPlaneProject(Next - Hit.Location, Hit.ImpactNormal);
			At = Next;
			Apply();
		}
		void EyeLevel()
		{
			At = Eyes();
			Click();
		}
		void FrameScene()
		{
			if (!Scene) { Stage->Cue(TEXT("denied"), 0.5f); return; }
			At = Eyes();
			const FVector To = Scene->Centre - At;
			Turn = To.Rotation();
			Lens = FMath::Clamp(2 * FMath::RadiansToDegrees(FMath::Atan(0.74f * Scene->Span * 0.9f / FMath::Max(100.f, float(To.Size2D())))), 40.f, 96.f);
			Focusing = 0;
			Click();
		}

		void Apply()
		{
			ACameraActor* Live = Camera.Get();
			if (!Live) return;
			Live->SetActorLocationAndRotation(At, Turn);
			// A paused game leaves its cameras alone, so this one is moved by hand.
			if (APlayerController* Player = Stage->Player()) Player->UpdateCameraManager(0);
			if (Hero.IsValid() && !bDriving)
			{
				const bool bInside = FVector::Dist(At, Eyes()) < 45;
				if (bInside != bHidden) { bHidden = bInside; Hero->SetActorHiddenInGame(bHidden); }
			}
			UCameraComponent* Eye = Live->GetCameraComponent();
			Eye->SetFieldOfView(Lens);
			FPostProcessSettings& Look = Eye->PostProcessSettings;
			Look.bOverride_AutoExposureBias = Stops != 0;
			Look.AutoExposureBias = Stops / 3.f;
			// Colour print, black and white, and slide film with its deep blues.
			Look.bOverride_ColorSaturation = Look.bOverride_ColorContrast = Look.bOverride_ColorGain = Film != 0;
			Look.ColorSaturation = Film == 1 ? FVector4(0, 0, 0, 1) : FVector4(1.22, 1.2, 1.28, 1);
			Look.ColorContrast = Film == 1 ? FVector4(1.12, 1.12, 1.12, 1) : FVector4(1.14, 1.12, 1.1, 1);
			Look.ColorGain = Film == 1 ? FVector4(1, 1, 1, 1) : FVector4(1.04, 1, 0.96, 1);
			Look.bOverride_FilmGrainIntensity = Film != 0;
			Look.FilmGrainIntensity = Film == 1 ? 0.35f : 0.1f;
			Look.bOverride_DepthOfFieldFstop = Look.bOverride_DepthOfFieldFocalDistance = Look.bOverride_DepthOfFieldSensorWidth = Focusing != 0;
			Look.DepthOfFieldFstop = Focusing == 2 ? 1.4f : 2.8f;
			Look.DepthOfFieldSensorWidth = 36;
			Look.DepthOfFieldFocalDistance = Sharp;
			Look.bOverride_VignetteIntensity = true;
			Look.VignetteIntensity = 0.3f;
			Look.bOverride_MotionBlurAmount = true;
			Look.MotionBlurAmount = 0;
		}
		float Distance() const
		{
			if (Focusing == 2 && Hero.IsValid()) return FMath::Max(50.f, float(FVector::Dist(At, Eyes())));
			UWorld* World = Stage->Player() ? Stage->Player()->GetWorld() : nullptr;
			FHitResult Hit;
			const FCollisionQueryParams Query(TEXT("Photo"), true);
			return World && World->LineTraceSingleByChannel(Hit, At, At + Turn.Vector() * 60000, ECC_Visibility, Query) ? FMath::Max(50.f, Hit.Distance) : 60000;
		}

		const FSubject* Nearby() const
		{
			const FVector2f Here = UiAtlas::FromWorld(Home);
			const FSubject* Best = nullptr;
			float Least = MAX_flt;
			for (const FSubject& Each : Subjects())
			{
				if (FVector2f::Distance(Here, Each.Pin) < (Each.Slot >= RollSize ? 8 : 20)) return &Each;
				const float Far = FVector::Dist2D(Home, Each.Centre);
				if (Far < Each.Range && Far < Least) { Least = Far; Best = &Each; }
			}
			return Best;
		}
		/** A street address alone earns nothing. The building has to be in the frame, large enough, with nothing before it. */
		bool Framed(const FSubject& Subject) const
		{
			const FVector To = Subject.Centre - At;
			const FVector In = Turn.UnrotateVector(To);
			if (In.X < 100) return false;
			const float Wide = FMath::Tan(FMath::DegreesToRadians(Lens / 2));
			int32 Vw = 16, Vh = 9;
			if (Stage->Player()) Stage->Player()->GetViewportSize(Vw, Vh);
			const float High = Wide * Vh / FMath::Max(1, Vw);
			if (FMath::Abs(In.Y / In.X) > Wide * 0.694f || FMath::Abs(In.Z / In.X) > High * 0.752f) return false;
			const float Part = Subject.Span / (2 * To.Size() * High);
			if (Part < 0.117f || Part > 2.65f) return false;
			FHitResult Hit;
			FCollisionQueryParams Query(TEXT("Photo"), false, Hero.Get());
			UWorld* World = Stage->Player() ? Stage->Player()->GetWorld() : nullptr;
			return !World || !World->LineTraceSingleByObjectType(Hit, At, Subject.Centre, FCollisionObjectQueryParams(ECC_WorldStatic), Query) || To.Size() - Hit.Distance < Subject.Depth;
		}
		const FSubject* InFrame() const
		{
			if (!Camera.IsValid()) return nullptr;
			if (Scene && Framed(*Scene)) return Scene;
			for (const FSubject& Each : Subjects())
				if (&Each != Scene && FVector::Dist2D(Home, Each.Centre) <= Each.Range && Framed(Each)) return &Each;
			return nullptr;
		}

		void Shoot(bool bFile)
		{
			if (Waiting.IsValid() || !Camera.IsValid()) return;
			Now = InFrame();
			const FName Subject = Now ? Now->Id : NAME_None;
			const int32 Slot = Now ? Now->Slot : Album::Spare();
			const TWeakPtr<FUiScreen> Weak = AsShared();
			Waiting = UGameViewportClient::OnScreenshotCaptured().AddLambda([this, Weak, bFile, Slot, Subject](int32 Width, int32 Height, const TArray<FColor>& Pixels)
			{
				if (Weak.IsValid()) Develop(Width, Height, Pixels, bFile, Slot, Subject);
			});
			FScreenshotRequest::RequestScreenshot(false);
			Stage->Cue(TEXT("shutter"));
		}
		void Develop(int32 Width, int32 Height, const TArray<FColor>& Pixels, bool bFile, int32 Slot, FName Subject)
		{
			UGameViewportClient::OnScreenshotCaptured().Remove(Waiting);
			Waiting.Reset();
			FlashAge = 0;
			IFileManager::Get().MakeDirectory(*Album::Folder(), true);
			TArray<FColor> Solid = Pixels;
			for (FColor& Each : Solid) Each.A = 255;
			if (bFile)
			{
				const FString File = Album::Folder() / FString::Printf(TEXT("Bucuresti-%s-%s.png"), *(Subject.IsNone() ? FString(TEXT("oras")) : Subject.ToString()), *FDateTime::Now().ToString(TEXT("%H%M%S")));
				const bool bKept = FImageUtils::SaveImageByExtension(*File, FImageView(Solid.GetData(), Width, Height));
				UE_LOG(LogAusterity, Display, TEXT("Photograph %s"), *FPaths::ConvertRelativePathToFull(File));
				Say(bKept ? FString::Printf(TEXT("%s   /   %d × %d"), *FPaths::GetCleanFilename(File), Width, Height) : FString(TEXT("No print. The disk refused it.")));
				return;
			}
			// A print is always 3:2, from the middle of the frame.
			const int32 Cw = FMath::Min(Width, Height * 3 / 2), Ch = FMath::Min(Height, Width * 2 / 3);
			TArray<FColor> Cut;
			Cut.SetNumUninitialized(Cw * Ch);
			for (int32 Row = 0; Row < Ch; ++Row)
				FMemory::Memcpy(&Cut[Row * Cw], &Solid[(Row + (Height - Ch) / 2) * Width + (Width - Cw) / 2], Cw * sizeof(FColor));
			TArray<FColor> Small;
			const int32 Pw = FMath::Min(1080, Cw), Ph = Pw * 2 / 3;
			FImageUtils::ImageResize(Cw, Ch, Cut, Pw, Ph, Small, false);
			const bool bFirst = !Album::Has(Slot);
			const bool bKept = FImageUtils::SaveImageByExtension(*Album::File(Slot), FImageView(Small.GetData(), Pw, Ph), 86);
			if (bKept) Album::Picture(Stage->Art(), Slot, true);
			Recent = Slot;
			if (!Subject.IsNone()) bTravel = Slot >= RollSize;
			Say(bKept ? FString::Printf(TEXT("Print %02d   /   %s"), Slot + 1, *Album::Label(Slot)) : FString(TEXT("No print. The disk refused it.")));
			if (!bKept || Subject.IsNone()) return;
			FAusterityEvent Event;
			Event.Name = TEXT("photo.print");
			Event.Id = Subject;
			Event.Value = bFirst ? 1 : 0;
			UAusterityEvents::Send(Stage, Event);
		}
	};
}

TSharedRef<FUiScreen> UiPages::Photo() { return MakeShared<FPhoto>(); }
TSharedRef<FUiScreen> UiPages::Album() { return MakeShared<FAlbum>(false, 0); }
FName UiPages::PrintOf(UUiStage& Stage, const FString& Landmark)
{
	const FSubject* Subject = Subjects().FindByPredicate([&Landmark](const FSubject& Each) { return Each.Name == Landmark; });
	return Subject ? Album::Picture(Stage.Art(), Subject->Slot) : NAME_None;
}
