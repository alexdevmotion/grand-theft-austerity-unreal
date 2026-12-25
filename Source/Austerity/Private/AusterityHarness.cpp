#include "AusterityHarness.h"

#include "AusterityAxes.h"
#include "AusterityData.h"
#include "AusterityInterfaces.h"
#include "AusterityLog.h"
#include "AusteritySave.h"
#include "AusteritySettings.h"
#include "AusterityState.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "DynamicRHI.h"
#include "DynamicResolutionState.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/DefaultPawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMemory.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RHIStats.h"
#include "RenderTimer.h"
#include "SceneInterface.h"
#include "SceneView.h"
#include "SceneViewExtension.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UnrealClient.h"
#include "austerity_sim.h"

#if PLATFORM_MAC
#include <mach/mach.h>
#include <sys/sysctl.h>
#endif

namespace
{
	/** The whole Mac, not only this game. A frame time measured while macOS swaps says nothing about the game. */
	struct FMacMemory
	{
		uint32 FreeMb = 0, SwapMb = 0;
		/** Moved to and from the swap file since the Mac started. */
		uint64 SwapIoMb = 0;

		static FMacMemory Read()
		{
			FMacMemory Now;
#if PLATFORM_MAC
			vm_statistics64_data_t Pages;
			mach_msg_type_number_t Count = HOST_VM_INFO64_COUNT;
			const mach_port_t Host = mach_host_self();
			if (host_statistics64(Host, HOST_VM_INFO64, reinterpret_cast<host_info64_t>(&Pages), &Count) == KERN_SUCCESS)
			{
				// Files in memory can be dropped at once, so they count as free.
				Now.FreeMb = uint32((uint64(Pages.free_count) + Pages.external_page_count) * vm_kernel_page_size >> 20);
				Now.SwapIoMb = (Pages.swapins + Pages.swapouts) * vm_kernel_page_size >> 20;
			}
			mach_port_deallocate(mach_task_self(), Host);
			xsw_usage Swap;
			size_t Size = sizeof(Swap);
			if (sysctlbyname("vm.swapusage", &Swap, &Size, nullptr, 0) == 0) Now.SwapMb = uint32(Swap.xsu_used >> 20);
#endif
			return Now;
		}
	};

	/** The internal resolution of the last rendered frame, as a fraction of the output. */
	TAtomic<float> LastScreenFraction{1.f};
	/** The world in the last rendered frame. Only compared, never used. */
	TAtomic<const UWorld*> LastDrawnWorld{nullptr};

	/** The fraction is protected. A derived class may name the member and hand out the pointer. */
	struct FFractionAccess : ISceneViewFamilyScreenPercentage
	{
		static constexpr auto Get = &FFractionAccess::GetResolutionFractions_RenderThread;
	};

	class FResolutionProbe final : public FSceneViewExtensionBase
	{
	public:
		FResolutionProbe(const FAutoRegister& Register) : FSceneViewExtensionBase(Register) {}
		virtual void SetupViewFamily(FSceneViewFamily&) override {}
		virtual void SetupView(FSceneViewFamily&, FSceneView&) override {}
		virtual void BeginRenderViewFamily(FSceneViewFamily&) override {}
		virtual void PreRenderViewFamily_RenderThread(FRDGBuilder&, FSceneViewFamily& Family) override
		{
			// Scene captures (mirrors) have their own fraction.
			if (Family.Views.Num() > 0 && Family.Views[0]->bIsSceneCapture) return;
			LastDrawnWorld = Family.Scene ? Family.Scene->GetWorld() : nullptr;
			if (!Family.EngineShowFlags.ScreenPercentage) return;
			if (const ISceneViewFamilyScreenPercentage* Interface = Family.GetScreenPercentageInterface())
				LastScreenFraction = (Interface->*FFractionAccess::Get)()[GDynamicPrimaryResolutionFraction];
		}
	};
	TSharedPtr<FResolutionProbe, ESPMode::ThreadSafe> Probe;

	TSharedPtr<FJsonObject> ReadJson(const FString& File)
	{
		FString Text;
		TSharedPtr<FJsonObject> Object;
		if (FFileHelper::LoadFileToString(Text, *File))
			FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Object);
		return Object;
	}

	FVector Triple(const TArray<TSharedPtr<FJsonValue>>& Values)
	{
		if (Values.Num() == 2) return AusterityAxes::FromRefGround(Values[0]->AsNumber(), Values[1]->AsNumber());
		return Values.Num() < 3 ? FVector::ZeroVector
			: AusterityAxes::FromRef(Values[0]->AsNumber(), Values[1]->AsNumber(), Values[2]->AsNumber());
	}

	double Number(const FJsonObject& From, const TCHAR* Field, double Default)
	{
		double Value = Default;
		From.TryGetNumberField(Field, Value);
		return Value;
	}

	FString Text(const FJsonObject& From, const TCHAR* Field)
	{
		FString Value;
		From.TryGetStringField(Field, Value);
		return Value;
	}

	/** "sites.brief", "story.dacia", "contacts.mara" or "stations.control" in Data/world/anchors.json. */
	TSharedPtr<FJsonObject> Anchor(const FString& Dotted)
	{
		// Without this, no name finds the whole file, which has no x, and everything moves to the middle of the map.
		if (Dotted.IsEmpty()) return nullptr;
		static TSharedPtr<FJsonObject> Anchors = AusterityData::Load(TEXT("world/anchors.json"));
		TArray<FString> Parts;
		Dotted.ParseIntoArray(Parts, TEXT("."));
		TSharedPtr<FJsonValue> At = Anchors ? MakeShared<FJsonValueObject>(Anchors) : TSharedPtr<FJsonValue>();
		for (const FString& Part : Parts)
		{
			const TSharedPtr<FJsonObject>* Object = nullptr;
			const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
			TSharedPtr<FJsonValue> Next;
			if (At && At->TryGetObject(Object)) Next = (*Object)->TryGetField(Part);
			else if (At && At->TryGetArray(Items))
			{
				if (Part.IsNumeric()) Next = Items->IsValidIndex(FCString::Atoi(*Part)) ? (*Items)[FCString::Atoi(*Part)] : nullptr;
				else
				{
					for (const TSharedPtr<FJsonValue>& Item : *Items)
						if (Item->TryGetObject(Object) && Text(**Object, TEXT("id")) == Part) { Next = Item; break; }
				}
			}
			At = Next;
		}
		const TSharedPtr<FJsonObject>* Found = nullptr;
		return At && At->TryGetObject(Found) ? *Found : nullptr;
	}

	/** Shortest way over the lanes in Data/world/roads.json. */
	struct FRoads
	{
		struct FLane { FString From, To; TArray<FVector> Points; double Length = 0; };
		TArray<FLane> Lanes;
		TMap<FString, TArray<int32>> Out;
		TMap<uint64, TArray<FVector>> Turns;

		static const FRoads& Get()
		{
			static const FRoads Roads;
			return Roads;
		}

		FRoads()
		{
			const TSharedPtr<FJsonObject> Root = AusterityData::Load(TEXT("world/roads.json"));
			if (!Root) return;
			TMap<FString, int32> Ids;
			for (const TSharedPtr<FJsonValue>& Value : Root->GetArrayField(TEXT("lanes")))
			{
				const TSharedPtr<FJsonObject> Item = Value->AsObject();
				FLane Lane;
				Lane.From = Text(*Item, TEXT("from"));
				Lane.To = Text(*Item, TEXT("to"));
				for (const TSharedPtr<FJsonValue>& Point : Item->GetArrayField(TEXT("pts"))) Lane.Points.Add(Triple(Point->AsArray()));
				for (int32 At = 1; At < Lane.Points.Num(); At++) Lane.Length += FVector::Dist(Lane.Points[At - 1], Lane.Points[At]);
				Ids.Add(Text(*Item, TEXT("id")), Lanes.Add(MoveTemp(Lane)));
			}
			for (const TSharedPtr<FJsonValue>& Value : Root->GetArrayField(TEXT("turns")))
			{
				const TSharedPtr<FJsonObject> Item = Value->AsObject();
				const int32* From = Ids.Find(Text(*Item, TEXT("from")));
				const int32* To = Ids.Find(Text(*Item, TEXT("to")));
				if (!From || !To || Text(*Item, TEXT("turn")) == TEXT("uturn")) continue;
				TArray<FVector> Points;
				for (const TSharedPtr<FJsonValue>& Point : Item->GetArrayField(TEXT("pts"))) Points.Add(Triple(Point->AsArray()));
				Turns.Add(uint64(*From) << 32 | uint32(*To), MoveTemp(Points));
				Out.FindOrAdd(Lanes[*From].To).AddUnique(*To);
			}
		}

		int32 Nearest(const FVector& Where, const FVector* Heading = nullptr) const
		{
			int32 Best = INDEX_NONE;
			double Closest = TNumericLimits<double>::Max();
			for (int32 Id = 0; Id < Lanes.Num(); Id++)
			{
				const TArray<FVector>& Points = Lanes[Id].Points;
				for (int32 At = 0; At + 1 < Points.Num(); At++)
				{
					double Gap = FVector::DistSquared(Points[At], Where);
					if (Heading && ((Points[At + 1] - Points[At]).GetSafeNormal() | *Heading) < 0.3) Gap += FMath::Square(3000.0);
					if (Gap < Closest) { Closest = Gap; Best = Id; }
				}
			}
			return Best;
		}

		/** Lanes from A to B, or empty. */
		TArray<int32> Route(int32 A, int32 B) const
		{
			TMap<int32, double> Cost;
			TMap<int32, int32> Before;
			TSet<int32> Closed;
			Cost.Add(A, 0);
			while (true)
			{
				int32 Here = INDEX_NONE;
				double Least = TNumericLimits<double>::Max();
				for (const TPair<int32, double>& Entry : Cost)
					if (!Closed.Contains(Entry.Key) && Entry.Value < Least) { Least = Entry.Value; Here = Entry.Key; }
				if (Here == INDEX_NONE) return {};
				if (Here == B) break;
				Closed.Add(Here);
				for (const TPair<uint64, TArray<FVector>>& Turn : TurnsFrom(Here))
				{
					const int32 Next = int32(Turn.Key & 0xffffffff);
					const double Total = Least + Lanes[Next].Length + 1500;
					const double* Known = Cost.Find(Next);
					if (!Known || Total < *Known) { Cost.Add(Next, Total); Before.Add(Next, Here); }
				}
			}
			TArray<int32> Way{B};
			while (Way[0] != A) Way.Insert(Before[Way[0]], 0);
			return Way;
		}

		TArray<TPair<uint64, TArray<FVector>>> TurnsFrom(int32 Lane) const
		{
			TArray<TPair<uint64, TArray<FVector>>> Found;
			if (const TArray<int32>* Next = Out.Find(Lanes[Lane].To))
				for (int32 To : *Next)
				{
					const uint64 Key = uint64(Lane) << 32 | uint32(To);
					if (const TArray<FVector>* Points = Turns.Find(Key)) Found.Emplace(Key, *Points);
				}
			return Found;
		}

		TArray<FVector> Polyline(const TArray<int32>& Way) const
		{
			TArray<FVector> Points;
			for (int32 At = 0; At < Way.Num(); At++)
			{
				if (At > 0)
					if (const TArray<FVector>* Turn = Turns.Find(uint64(Way[At - 1]) << 32 | uint32(Way[At]))) Points.Append(*Turn);
				Points.Append(Lanes[Way[At]].Points);
			}
			return Points;
		}
	};
}

UAusterityHarness* UAusterityHarness::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UAusterityHarness>() : nullptr;
}

void UAusterityHarness::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (GIsEditor) return;
	const TCHAR* Line = FCommandLine::Get();
	FString Script;
	const bool bAsked = FParse::Value(Line, TEXT("AusterityPlay="), Script) || FParse::Value(Line, TEXT("AusterityPerf="), Script);
	if (bAsked && !Play(Script)) FPlatformMisc::RequestExitWithStatus(false, 2);
	else if (!bAsked && FParse::Param(Line, TEXT("AusterityCheck")))
	{
		const TSharedRef<FJsonObject> Wait = MakeShared<FJsonObject>(), Look = MakeShared<FJsonObject>();
		Wait->SetNumberField(TEXT("wait"), 5);
		Look->SetBoolField(TEXT("check"), true);
		Look->SetStringField(TEXT("shot"), TEXT("start"));
		Steps = { MakeShared<FJsonValueObject>(Wait), MakeShared<FJsonValueObject>(Look) };
		Name = TEXT("check");
		Begin();
	}
	QuitWhenDone = Running;
}

void UAusterityHarness::Deinitialize()
{
	Stop();
	Super::Deinitialize();
}

bool UAusterityHarness::Play(const FString& Script)
{
	FString File = Script;
	for (const TCHAR* Folder : { TEXT("Tests/functional"), TEXT("Tests/perf") })
		if (!FPaths::FileExists(File)) File = FPaths::ProjectDir() / Folder / Script + (Script.EndsWith(TEXT(".json")) ? TEXT("") : TEXT(".json"));
	const TSharedPtr<FJsonObject> Root = ReadJson(File);
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!Root || !Root->TryGetArrayField(TEXT("steps"), List))
	{
		UE_LOG(LogAusterity, Error, TEXT("[harness] cannot read %s"), *Script);
		return false;
	}
	Name = FPaths::GetBaseFilename(File);
	Limit = Number(*Root, TEXT("limit"), 900);
	LoadLimit = Number(*Root, TEXT("load_limit"), 1800);
	bStrict = Root->HasField(TEXT("strict"));
	Steps = *List;
	Begin();
	return true;
}

void UAusterityHarness::Begin()
{
	if (!FParse::Value(FCommandLine::Get(), TEXT("AusterityOut="), OutDir)) OutDir = FPaths::ProjectSavedDir() / TEXT("Harness") / Name;
	OutDir = FPaths::ConvertRelativePathToFull(OutDir);
	IFileManager::Get().MakeDirectory(*OutDir, true);
	Failures.Reset(); Log.Reset(); Frames.Reset(); Segments.Reset(); Heard.Reset(); Path.Reset();
	Index = -1; Step = nullptr; StepBegun = false;
	ScriptStart = LastTime = LoadStart = FPlatformTime::Seconds();
	Loading = true;
	LoadSeconds = 0;
	LoadedWorld = Leaving = nullptr;
	Running = true;
	if (!Probe) Probe = FSceneViewExtensions::NewExtension<FResolutionProbe>();
	Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UAusterityHarness::Tick));
	if (UAusterityEvents* Events = GetGameInstance()->GetSubsystem<UAusterityEvents>())
		EventHandle = Events->On(NAME_None).AddWeakLambda(this, [this](const FAusterityEvent& Event)
		{
			Heard.Add({ Event.Name, Event.Id, Event.Value });
			if (Event.Name == TEXT("toast")) Note(TEXT("the game says: ") + Event.Text);
		});
	Note(FString::Printf(TEXT("playing %s, results in %s"), *Name, *OutDir));
}

void UAusterityHarness::Stop()
{
	if (!Running) return;
	Running = false;
	ReleaseAll();
	FTSTicker::RemoveTicker(Ticker);
	if (UAusterityEvents* Events = GetGameInstance()->GetSubsystem<UAusterityEvents>()) Events->On(NAME_None).Remove(EventHandle);
}

void UAusterityHarness::Fail(const FString& Why)
{
	Failures.Add(FString::Printf(TEXT("step %d: %s"), Index, *Why));
	Log.Add(TEXT("FAILED ") + Failures.Last());
	UE_LOG(LogAusterity, Error, TEXT("[harness] FAILED %s"), *Failures.Last());
}

void UAusterityHarness::Note(const FString& What)
{
	Log.Add(FString::Printf(TEXT("%7.2f %s"), FPlatformTime::Seconds() - ScriptStart, *What));
	UE_LOG(LogAusterity, Display, TEXT("[harness] %s"), *What);
}

AActor* UAusterityHarness::Vehicle() const
{
	const UAusterityState* State = GetGameInstance()->GetSubsystem<UAusterityState>();
	if (State && State->PlayerVehicle.IsValid()) return State->PlayerVehicle.Get();
	const APlayerController* Player = GetGameInstance()->GetFirstLocalPlayerController();
	APawn* Pawn = Player ? Player->GetPawn() : nullptr;
	return Pawn && Pawn->Implements<UAusterityVehicle>() ? Pawn : nullptr;
}

AActor* UAusterityHarness::PlayerActor() const
{
	if (AActor* Car = Vehicle()) return Car;
	const APlayerController* Player = GetGameInstance()->GetFirstLocalPlayerController();
	return Player ? Player->GetPawn() : nullptr;
}

bool UAusterityHarness::Tick(float)
{
	if (!Running) return false;
	const double Now = FPlatformTime::Seconds(), Whole = Now - LastTime;
	LastTime = Now;
	// A frame that hangs while a cache is filled is one short step for the player. Record() still writes down its full length.
	const double Dt = FMath::Min(Whole, 0.25);
	if (!Loading) { ScriptStart += Whole - Dt; StepStart += Whole - Dt; }
	const UWorld* World = GetGameInstance()->GetWorld();
	if (World != LoadedWorld.Get())
	{
		// The first map, or a script that starts another session.
		if (!Loading) { Loading = true; LoadStart = Now - Whole; Calm = 0; }
		LoadedWorld = World;
		LastDrawnWorld = nullptr;
	}
	if (Loading)
	{
		// The clocks stand still until the map has drawn a frame. Cold caches can hold that back for minutes.
		// The title covers the whole window, so there the map is never drawn.
		const UGameViewportClient* Window = GetGameInstance()->GetGameViewportClient();
		const bool bCovered = Window && Window->bDisableWorldRendering;
		const bool bUp = World && World != Leaving.Get() && World->HasBegunPlay() && GetGameInstance()->GetFirstLocalPlayerController() && (LastDrawnWorld == World || bCovered || !FApp::CanEverRender());
		const double Taken = Now - LoadStart;
		if (!bUp)
		{
			if (Taken > LoadLimit) { Fail(FString::Printf(TEXT("no map after %.0f s"), Taken)); Finish(); return false; }
			UpAt = Now;
			return true;
		}
		// Then wait for the first shaders and textures: twenty quick frames in a row, or a minute and a half.
		Calm = Whole < 0.25 ? Calm + 1 : 0;
		if (Calm < 20 && Now - UpAt < 90) return true;
		Loading = false;
		Leaving = nullptr;
		LoadSeconds = FMath::Max(LoadSeconds, Taken);
		ScriptStart += Taken;
		StepStart += Taken;
		if (Index < 0) { Index = 0; StepBegun = false; }
		Note(FString::Printf(TEXT("in %s after %.1f s"), *World->GetMapName(), Taken));
		return true;
	}
	if (Now - ScriptStart > Limit) { Fail(TEXT("the script ran out of time")); Finish(); return false; }

	if (Step) Record(Now, Whole);
	// Several instant steps may run in one frame.
	for (int32 Guard = 0; Guard < 64; Guard++)
	{
		if (!Steps.IsValidIndex(Index)) { Finish(); return false; }
		if (!StepBegun)
		{
			Step = Steps[Index]->AsObject();
			StepStart = Now;
			StepBegun = true;
			Along = 0; Reached = 0; StuckFor = 0; StillFor = 0; Backing = 0; Tries = 0; Swerve = 0; Path.Reset();
			if (const AActor* Player = PlayerActor()) StepOrigin = Player->GetActorLocation();
		}
		if (!Run(Now - StepStart, Dt)) return true;
		StepBegun = false;
		Index++;
		if (bStrict && Failures.Num()) { Finish(); return false; }
		// Anything that moves the world needs a frame before the next step looks at it.
		if (Step->HasField(TEXT("teleport")) || Step->HasField(TEXT("start")) || Step->HasField(TEXT("take"))) return true;
	}
	return true;
}

bool UAusterityHarness::Run(double Elapsed, double Dt)
{
	UGameInstance* Game = GetGameInstance();
	UAusterityState* State = Game->GetSubsystem<UAusterityState>();
	APlayerController* Player = Game->GetFirstLocalPlayerController();
	const FJsonObject& S = *Step;
	const bool bFirst = Elapsed <= 0;
	const TSharedPtr<FJsonObject>* Inner = nullptr;
	FString Word;
	double Value = 0;

	// After a drive the brake stays down until the car stands. Held any longer it would put the car in reverse.
	if (bStopping)
	{
		IAusterityVehicle* Car = Cast<IAusterityVehicle>(Vehicle());
		if (!Car || S.HasField(TEXT("drive"))) bStopping = false;
		else if (FVector::DotProduct(Vehicle()->GetVelocity(), Vehicle()->GetActorForwardVector()) < 40)
		{
			bStopping = false;
			Steer(*Car, FAusterityDriveInput(), Dt);
		}
	}
	if (bFirst)
	{
		if (S.TryGetStringField(TEXT("note"), Word)) Note(Word);
		if (S.TryGetStringField(TEXT("console"), Word) && Player) { Note(TEXT("console ") + Word); Player->ConsoleCommand(Word, true); }
		// The preset on the Picture page: 0 Performance, 1 Mac 60, 2 Cinema.
		if (UAusteritySettings* Settings = UAusteritySettings::Get(State); Settings && S.TryGetNumberField(TEXT("quality"), Value))
		{
			FAusterityPreferences Next = Settings->Current();
			Next.Quality = int32(Value);
			Settings->Set(Next);
		}
		if (S.TryGetNumberField(TEXT("stars"), Value)) State->SetHeat(int32(Value));
		if (S.TryGetNumberField(TEXT("money"), Value)) State->SetMoney(int32(Value));
		if (S.TryGetObjectField(TEXT("profile"), Inner))
			for (const auto& Each : (*Inner)->Values)
				Player->GetGameInstance()->GetSubsystem<UAusteritySave>()->SetSection(EAusteritySlot::Profile, FString(Each.Key), Each.Value->AsObject().ToSharedRef());
		if (S.TryGetObjectField(TEXT("event"), Inner))
			UAusterityEvents::Send(Player, FName(Text(**Inner, TEXT("name"))), FName(Text(**Inner, TEXT("id"))), Number(**Inner, TEXT("value"), 0));
		if (S.TryGetNumberField(TEXT("impact"), Value))
		{
			// A blow to the front of the player's car.
			AActor* Car = State->PlayerVehicle.Get();
			if (IAusterityVehicle* Vehicle = Cast<IAusterityVehicle>(Car))
				Vehicle->ApplyImpact(Car->GetActorLocation() + Car->GetActorForwardVector() * 180, -Car->GetActorForwardVector() * 100, float(Value));
			else Fail(TEXT("no car to hit"));
		}
		if (S.TryGetStringField(TEXT("panel_result"), Word)) State->ClosePanel(Word);
		// What the UI would send for the player's choice. docs/panels.md lists the actions.
		if (S.TryGetObjectField(TEXT("panel_act"), Inner))
		{
			FString Json;
			FJsonSerializer::Serialize(Inner->ToSharedRef(), TJsonWriterFactory<>::Create(&Json));
			State->SendPanelAction(Json);
		}
		if (S.TryGetObjectField(TEXT("teleport"), Inner)) Teleport(**Inner);
		if (S.TryGetStringField(TEXT("start"), Word))
		{
			// The game mode reads ?Start=. This is a real level load, so it also tests loading.
			Note(TEXT("start ") + Word);
			Heard.Reset();
			UGameplayStatics::OpenLevel(Player, FName(*UGameplayStatics::GetCurrentLevelName(Player)), true, TEXT("Start=") + Word);
			// The next step belongs to the new world, not to the frame that is left of this one.
			Loading = true;
			LoadStart = LastTime;
			Leaving = Player->GetWorld();
		}
		if (S.HasField(TEXT("take")))
		{
			// Sit in the nearest vehicle, or the nearest one of a registration number, without the walk to the door.
			const double Style = Number(S, TEXT("take"), -1);
			AActor* Best = nullptr;
			double Closest = TNumericLimits<double>::Max();
			for (TActorIterator<AActor> It(Game->GetWorld()); It; ++It)
			{
				const IAusterityVehicle* Car = Cast<IAusterityVehicle>(*It);
				if (!Car || (Style >= 0 && Car->VehicleStatus().Style != int32(Style))) continue;
				const double Gap = FVector::DistSquared(It->GetActorLocation(), StepOrigin);
				if (Gap < Closest) { Closest = Gap; Best = *It; }
			}
			if (Best)
			{
				Cast<IAusterityVehicle>(Best)->TakeSeat(Player->GetPawn());
				Cast<IAusterityVehicle>(Best)->SetEngine(true);
				Note(TEXT("driving ") + Best->GetName());
			}
			else Fail(TEXT("no vehicle to take"));
		}
		if (S.HasField(TEXT("check"))) Check();
		if (S.TryGetStringField(TEXT("shot"), Word)) Shot(Word);
	}

	const double Seconds = Number(S, TEXT("seconds"), Number(S, TEXT("wait"), Number(S, TEXT("hold"), 0)));
	// The picture is taken at the end of a frame. Stay until then, or the next step's jump would be in it.
	if (S.HasField(TEXT("shot")) && Seconds <= 0 && (bFirst || FScreenshotRequest::IsScreenshotRequested())) return false;

	// Keeps the car whole for the length of a step, to measure a run through street furniture.
	if (S.HasField(TEXT("repair")))
		if (IAusterityVehicle* Car = Cast<IAusterityVehicle>(Vehicle())) Car->Repair(float(Number(S, TEXT("repair"), 100)));

	// Keys: "keys": ["W", "LeftShift"], held for "hold" seconds. "press" and "release" span steps.
	const TArray<TSharedPtr<FJsonValue>>* Keys = nullptr;
	if (bFirst && S.TryGetArrayField(TEXT("press"), Keys)) for (const auto& Key : *Keys) Press(FKey(*Key->AsString()), true);
	if (bFirst && S.TryGetArrayField(TEXT("release"), Keys)) for (const auto& Key : *Keys) Press(FKey(*Key->AsString()), false);
	if (S.TryGetArrayField(TEXT("keys"), Keys))
	{
		if (bFirst) for (const auto& Key : *Keys) Press(FKey(*Key->AsString()), true);
		// Even a tap has to be seen by one input tick.
		if (!bFirst && Elapsed >= FMath::Max(Seconds, 0.06))
		{
			for (const auto& Key : *Keys) Press(FKey(*Key->AsString()), false);
			return true;
		}
		if (!S.HasField(TEXT("axes"))) return false;
	}
	// Axes: "axes": {"MouseX": 40, "Gamepad_LeftY": 1}, applied every frame. Mouse values are per second.
	if (S.TryGetObjectField(TEXT("axes"), Inner))
	{
		const bool bOver = Elapsed >= Seconds;
		for (const auto& Entry : (*Inner)->Values) Axis(FKey(*FString(*Entry.Key)), bOver ? 0.f : float(Entry.Value->AsNumber()), Dt);
		return bOver;
	}
	if (S.TryGetObjectField(TEXT("drive"), Inner))
	{
		if (bFirst)
		{
			if (!Vehicle()) { Fail(TEXT("nothing to drive")); return true; }
			if (!BuildPath(**Inner)) { Fail(TEXT("no road there")); return true; }
		}
		double Total = 0;
		PathAt(0, Total);
		const bool bArrived = Along >= Total - 500, bOver = Seconds > 0 && Elapsed >= Seconds;
		const TSharedPtr<FJsonObject>* Until = nullptr;
		FString Why;
		const bool bDone = S.TryGetObjectField(TEXT("until"), Until) && Meets(**Until, Why);
		// Behind a queue at a red light a driver waits. "patience" says for how many seconds without any progress.
		const double Patience = Number(**Inner, TEXT("patience"), 45);
		if (bArrived || bOver || bDone || StuckFor > Patience)
		{
			if (IAusterityVehicle* Car = Cast<IAusterityVehicle>(Vehicle())) { FAusterityDriveInput Idle; Idle.Brake = 1; Steer(*Car, Idle, Dt); bStopping = true; }
			Note(FString::Printf(TEXT("drove %.0f of %.0f m in %.1f s"), Along / 100, Total / 100, Elapsed));
			if (bDone) Note(TEXT("ok: ") + Text(S, TEXT("because")));
			else if (StuckFor > Patience)
			{
				const AActor* Car = Vehicle();
				Fail(TEXT("the automatic driver is stuck") + (Car ? TEXT(" at ") + AusterityAxes::ToRef(Car->GetActorLocation()).ToString() : FString()));
			}
			else if (Until) Fail(Text(S, TEXT("because")) + TEXT(" (") + Why + TEXT(")"));
			else if (!bArrived && Seconds <= 0) Fail(TEXT("never arrived"));
			return true;
		}
		DriveAlong(Dt, Number(**Inner, TEXT("speed"), 50));
		return false;
	}
	if (S.TryGetObjectField(TEXT("walk"), Inner))
	{
		// Faces the goal as a player would with the mouse, and holds W. Walls and people still stop it.
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (bFirst)
		{
			if ((*Inner)->TryGetArrayField(TEXT("path"), List)) for (const auto& Point : *List) Path.Add(Triple(Point->AsArray()));
			// No name is not a place: an empty one would find the root of the file and send everyone to (0, 0).
			const FString To = Text(**Inner, TEXT("to"));
			// "car" is the nearer front door of the player's own car, wherever it came to rest.
			const AActor* Parked = Vehicle() ? nullptr : State->StoryVehicle.Get();
			const FVector From = Player->GetPawn() ? Player->GetPawn()->GetActorLocation() : FVector::ZeroVector;
			const bool bCar = To == TEXT("car");
			if (bCar && Parked) Path.Add(Parked->GetActorTransform().TransformPositionNoScale(
				FVector(30, Parked->GetActorTransform().InverseTransformPositionNoScale(From).Y < 0 ? -190 : 190, 0)));
			const TSharedPtr<FJsonObject> Place = To.IsEmpty() || bCar ? nullptr : Anchor(To);
			if (Place) Path.Add(AusterityAxes::FromRef(Number(*Place, TEXT("x"), 0) + Number(**Inner, TEXT("dx"), 0), Number(*Place, TEXT("y"), 0),
				Number(*Place, TEXT("z"), 0) + Number(**Inner, TEXT("dz"), 0)));
			if (Path.IsEmpty()) { Fail(TEXT("nowhere to walk to")); return true; }
			if (Parked) GoRound(*Parked, From);
			if (S.HasField(TEXT("run"))) Press(EKeys::LeftShift, true);
			Press(EKeys::W, true);
		}
		const APawn* Pawn = Player->GetPawn();
		const FVector Here = Pawn ? Pawn->GetActorLocation() : FVector::ZeroVector;
		const int32 Leg = int32(Along);
		const double Gap = FVector::Dist2D(Here, Path[Leg]) / 100, Near = Leg + 1 < Path.Num() ? 1.0 : Number(**Inner, TEXT("radius"), 1.8);
		if (Gap < Near) Along = Leg + 1;
		StuckFor = Pawn && Pawn->GetVelocity().Size2D() < 20 ? StuckFor + Dt : 0;
		const bool bThere = int32(Along) >= Path.Num(), bLate = Elapsed > (Seconds > 0 ? Seconds : 60);
		if (!bThere && !bLate && StuckFor < 4)
		{
			Player->SetControlRotation(FRotator(-8, (Path[int32(Along)] - Here).Rotation().Yaw, 0));
			return false;
		}
		Press(EKeys::W, false);
		if (S.HasField(TEXT("run"))) Press(EKeys::LeftShift, false);
		if (!bThere)
		{
			Fail(FString::Printf(TEXT("%s %.1f m short at %s"), bLate ? TEXT("walked too long,") : TEXT("blocked"), Gap, *AusterityAxes::ToRef(Here).ToCompactString()));
			Shot(FString::Printf(TEXT("failed-%d"), Index));
		}
		return true;
	}
	if (S.TryGetObjectField(TEXT("fight"), Inner))
	{
		// Keeps the nearest one still standing in the middle of the view, as a player would with the mouse, and repeats the keys.
		if (bFirst) { Move = -1; MoveLeft = 0; }
		const TSharedPtr<FJsonObject>* Until = nullptr;
		FString Why;
		const bool bDone = S.TryGetObjectField(TEXT("until"), Until) && Meets(**Until, Why);
		const TArray<TSharedPtr<FJsonValue>>* Moves = nullptr;
		if (!(*Inner)->TryGetArrayField(TEXT("moves"), Moves) || Moves->IsEmpty()) { Fail(TEXT("no moves")); return true; }
		const AActor* Foe = bDone || Elapsed >= Seconds ? nullptr : Opponent(**Inner);
		if (Foe && Player->PlayerCameraManager) Player->SetControlRotation((Foe->GetActorLocation() - Player->PlayerCameraManager->GetCameraLocation()).Rotation());
		MoveLeft -= Dt;
		if (MoveLeft <= 0 || !Foe)
		{
			if (MoveKey.IsValid()) Press(MoveKey, false);
			MoveKey = FKey();
			if (Foe)
			{
				Move = (Move + 1) % Moves->Num();
				const TArray<TSharedPtr<FJsonValue>>& Next = (*Moves)[Move]->AsArray();
				MoveLeft = Next[1]->AsNumber();
				if (!Next[0]->AsString().IsEmpty()) Press(MoveKey = FKey(*Next[0]->AsString()), true);
			}
		}
		if (!bDone && Elapsed < Seconds) return false;
		if (bDone) Note(FString::Printf(TEXT("ok: %s after %.1f s"), *Text(S, TEXT("because")), Elapsed));
		else if (Until)
		{
			Fail(Text(S, TEXT("because")) + TEXT(" (") + Why + TEXT(")"));
			Shot(FString::Printf(TEXT("failed-%d"), Index));
		}
		return true;
	}
	if (S.TryGetObjectField(TEXT("camera"), Inner))
	{
		if (bFirst && !BuildPath(**Inner)) { Fail(TEXT("no camera path")); return true; }
		FlyAlong(Dt, **Inner);
		if (Elapsed < Seconds) return false;
		if (!S.HasField(TEXT("keep")) && Camera.IsValid()) { Player->SetViewTarget(Player->GetPawn()); Camera->Destroy(); }
		return true;
	}
	if (S.TryGetObjectField(TEXT("expect"), Inner))
	{
		FString Why;
		const bool bMet = Meets(**Inner, Why);
		// A door can be blocked by somebody passing. "again" taps the keys once more every few seconds, as a player would.
		if (const TSharedPtr<FJsonObject>* Again = nullptr; S.TryGetObjectField(TEXT("again"), Again))
		{
			const double Every = FMath::Max(Number(**Again, TEXT("every"), 6), 1.0), Before = Elapsed - Dt;
			const bool bTap = FMath::FloorToInt(Elapsed / Every) > FMath::FloorToInt(FMath::Max(Before, 0.0) / Every);
			for (const TSharedPtr<FJsonValue>& Key : (*Again)->GetArrayField(TEXT("keys")))
			{
				const FKey Tapped(*Key->AsString());
				if (bTap && !bMet) Press(Tapped, true); else if (Down.Contains(Tapped)) Press(Tapped, false);
			}
		}
		if (bMet) { Note(TEXT("ok: ") + (Text(S, TEXT("because")).IsEmpty() ? FString(TEXT("expectation met")) : Text(S, TEXT("because")))); return true; }
		if (Elapsed < Number(S, TEXT("within"), 0)) return false;
		Fail(Text(S, TEXT("because")) + TEXT(" (") + Why + TEXT(")"));
		Shot(FString::Printf(TEXT("failed-%d"), Index));
		return true;
	}
	return Elapsed >= Seconds;
}

bool UAusterityHarness::Meets(const FJsonObject& Want, FString& Why) const
{
	const UGameInstance* Game = GetGameInstance();
	const UAusterityState* State = Game->GetSubsystem<UAusterityState>();
	const UAusteritySave* Save = Game->GetSubsystem<UAusteritySave>();
	const AActor* Player = PlayerActor();
	const IAusterityVehicle* Car = Cast<IAusterityVehicle>(Vehicle());
	const FAusterityVehicleStatus Status = Car ? Car->VehicleStatus() : FAusterityVehicleStatus();
	const FVector Here = Player ? Player->GetActorLocation() : FVector::ZeroVector;

	for (const auto& Entry : Want.Values)
	{
		const FString Key(*Entry.Key);
		const TSharedPtr<FJsonValue>& Value = Entry.Value;
		const TSharedPtr<FJsonObject>* Inner = nullptr;
		Value->TryGetObject(Inner);
		bool bOk = true;
		FString Got;
		if (Key == TEXT("objective")) { Got = State->Objective().Id.ToString(); bOk = Got == Value->AsString(); }
		else if (Key == TEXT("stars")) { Got = FString::FromInt(State->Stars()); bOk = State->Stars() == int32(Value->AsNumber()); }
		else if (Key == TEXT("stars_min")) { Got = FString::FromInt(State->Stars()); bOk = State->Stars() >= int32(Value->AsNumber()); }
		else if (Key == TEXT("stars_max")) { Got = FString::FromInt(State->Stars()); bOk = State->Stars() <= int32(Value->AsNumber()); }
		else if (Key == TEXT("money_min")) { Got = FString::FromInt(State->Money()); bOk = State->Money() >= int32(Value->AsNumber()); }
		else if (Key == TEXT("money_max")) { Got = FString::FromInt(State->Money()); bOk = State->Money() <= int32(Value->AsNumber()); }
		else if (Key == TEXT("panel")) { Got = State->Panel().ToString(); bOk = Value->AsString().IsEmpty() ? !State->HasPanel() : Got == Value->AsString(); }
		else if (Key == TEXT("vehicle")) { Got = Car ? TEXT("in a vehicle") : TEXT("on foot"); bOk = (Car != nullptr) == Value->AsBool(); }
		else if (Key == TEXT("style")) { Got = FString::FromInt(Status.Style); bOk = Car && Status.Style == int32(Value->AsNumber()); }
		else if (Key == TEXT("engine")) { Got = Status.bEngineOn ? TEXT("on") : TEXT("off"); bOk = Status.bEngineOn == Value->AsBool(); }
		else if (Key == TEXT("speed_min")) { Got = FString::SanitizeFloat(Status.SpeedKmh); bOk = Status.SpeedKmh >= Value->AsNumber(); }
		else if (Key == TEXT("speed_max")) { Got = FString::SanitizeFloat(Status.SpeedKmh); bOk = Status.SpeedKmh <= Value->AsNumber(); }
		else if (Key == TEXT("condition_max")) { Got = FString::SanitizeFloat(Status.Condition); bOk = Status.Condition <= Value->AsNumber(); }
		else if (Key == TEXT("condition_min")) { Got = FString::SanitizeFloat(Status.Condition); bOk = Status.Condition >= Value->AsNumber(); }
		else if (Key == TEXT("rain_min")) { Got = FString::SanitizeFloat(State->Rain); bOk = State->Rain >= Value->AsNumber(); }
		else if (Key == TEXT("height_min")) { const double Up = AusterityAxes::ToRef(Here).Y; Got = FString::SanitizeFloat(Up); bOk = Up >= Value->AsNumber(); }
		else if (Key == TEXT("near") && Inner)
		{
			const TSharedPtr<FJsonObject> Place = Anchor(Text(**Inner, TEXT("anchor")));
			const FJsonObject& At = Place ? *Place : **Inner;
			const FVector Goal = AusterityAxes::FromRef(Number(At, TEXT("x"), 0), Number(At, TEXT("y"), 0), Number(At, TEXT("z"), 0));
			const double Gap = FVector::Dist2D(Here, Goal) / 100;
			Got = FString::Printf(TEXT("%.1f m away"), Gap);
			bOk = Gap <= Number(**Inner, TEXT("radius"), 5);
		}
		else if (Key == TEXT("heard") && Inner)
		{
			const FName What(Text(**Inner, TEXT("name"))), Id(Text(**Inner, TEXT("id")));
			const int32 Times = Heard.FilterByPredicate([&](const FHeard& Event)
			{
				return Event.Name == What && (Id.IsNone() || Event.Id == Id);
			}).Num();
			Got = FString::Printf(TEXT("%s %s heard %d times"), *What.ToString(), *Id.ToString(), Times);
			bOk = Times >= int32(Number(**Inner, TEXT("times"), 1));
		}
		else if (Key == TEXT("saved") && Inner)
		{
			const FString Slot = Text(**Inner, TEXT("slot"));
			const EAusteritySlot Which = Slot == TEXT("campaign") ? EAusteritySlot::Campaign : Slot == TEXT("outing") ? EAusteritySlot::Outing : EAusteritySlot::Profile;
			TSharedPtr<FJsonObject> Section = Save->Section(Which, Text(**Inner, TEXT("section")));
			// "rules.stage" looks inside.
			FString Deep = Text(**Inner, TEXT("field")), Outer;
			while (Section && Deep.Split(TEXT("."), &Outer, &Deep))
			{
				const TSharedPtr<FJsonObject>* Next = nullptr;
				Section = Section->TryGetObjectField(Outer, Next) ? *Next : nullptr;
			}
			const TSharedPtr<FJsonValue> Field = Section ? Section->TryGetField(Deep) : nullptr;
			const TSharedPtr<FJsonValue> Expected = (*Inner)->TryGetField(TEXT("equals"));
			Got = Field ? (Field->Type == EJson::String ? Field->AsString() : FString::SanitizeFloat(Field->AsNumber())) : TEXT("nothing saved");
			bOk = Field && (!Expected || FJsonValue::CompareEqual(*Field, *Expected));
		}
		else if (Key == TEXT("actors") && Inner)
		{
			int32 Count = 0;
			const FString Class = Text(**Inner, TEXT("class"));
			const double Radius = Number(**Inner, TEXT("radius"), 0) * 100;
			for (TActorIterator<AActor> It(Game->GetWorld()); It; ++It)
			{
				bool bIs = false;
				for (const UClass* At = It->GetClass(); At && !bIs; At = At->GetSuperClass()) bIs = At->GetName() == Class;
				if (bIs && (Radius <= 0 || FVector::Dist(It->GetActorLocation(), Here) < Radius)) Count++;
			}
			Got = FString::Printf(TEXT("%d of %s"), Count, *Class);
			bOk = Count >= int32(Number(**Inner, TEXT("min"), 1)) && Count <= int32(Number(**Inner, TEXT("max"), 1e6));
		}
		else if (Key == TEXT("moved_min")) { const double Gap = FVector::Dist(Here, StepOrigin) / 100; Got = FString::SanitizeFloat(Gap); bOk = Gap >= Value->AsNumber(); }
		else { Got = TEXT("unknown expectation"); bOk = false; }
		if (!bOk) { Why = Key + TEXT(": ") + Got; return false; }
	}
	return true;
}

void UAusterityHarness::Press(const FKey& Key, bool bDown)
{
	if (!Key.IsValid()) { Fail(TEXT("unknown key ") + Key.ToString()); return; }
	if (bDown) Down.Add(Key); else Down.Remove(Key);
	if (FSlateApplication::IsInitialized())
	{
		// The same route as the keyboard: the focused widget first, then the viewport and the player's controls.
		FSlateApplication& Slate = FSlateApplication::Get();
		if (!Slate.GetUserFocusedWidget(0)) Slate.SetAllUserFocusToGameViewport();
		const uint32 *KeyCode = nullptr, *CharCode = nullptr;
		FInputKeyManager::Get().GetCodesFromKey(Key, KeyCode, CharCode);
		const FKeyEvent Event(Key, FModifierKeysState(), 0, false, CharCode ? *CharCode : 0, KeyCode ? *KeyCode : 0);
		if (bDown)
		{
			Slate.ProcessKeyDownEvent(Event);
			if (CharCode && *CharCode >= 32 && *CharCode < 127) Slate.ProcessKeyCharEvent(FCharacterEvent(TCHAR(*CharCode), FModifierKeysState(), 0, false));
		}
		else Slate.ProcessKeyUpEvent(Event);
	}
	else if (APlayerController* Player = GetGameInstance()->GetFirstLocalPlayerController())
		Player->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0), Key, bDown ? IE_Pressed : IE_Released, FPlatformTime::Cycles64()));
}

void UAusterityHarness::Axis(const FKey& Key, float Value, double Dt)
{
	if (Key.IsGamepadKey() && FSlateApplication::IsInitialized())
		FSlateApplication::Get().ProcessAnalogInputEvent(FAnalogInputEvent(Key, FModifierKeysState(), 0, false, 0, 0, Value));
	else if (APlayerController* Player = GetGameInstance()->GetFirstLocalPlayerController())
		Player->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0), Key, float(Value * Dt), float(Dt), 1, FPlatformTime::Cycles64()));
}

void UAusterityHarness::Steer(IAusterityVehicle& Car, const FAusterityDriveInput& Input, double Dt)
{
	Car.SetDriveInput(Input);
	// The player's car reads the player's controls every frame, so drive it the way a pad would.
	Axis(EKeys::Gamepad_LeftX, Input.Steer, Dt);
	Axis(EKeys::Gamepad_RightTriggerAxis, Input.Throttle, Dt);
	Axis(EKeys::Gamepad_LeftTriggerAxis, Input.Brake, Dt);
}

AActor* UAusterityHarness::Opponent(const FJsonObject& Who) const
{
	const AActor* Player = PlayerActor();
	if (!Player) return nullptr;
	TArray<FString> People;
	Who.TryGetStringArrayField(TEXT("people"), People);
	const double Reach = Number(Who, TEXT("radius"), 12) * 100;
	AActor* Best = nullptr;
	double Closest = Reach * Reach;
	for (TActorIterator<AActor> It(Player->GetWorld()); It; ++It)
	{
		const IAusterityPerson* Person = Cast<IAusterityPerson>(*It);
		if (!Person || *It == Player || Person->IsDown() || It->IsHidden() || !People.Contains(Person->PersonId().ToString())) continue;
		const double Gap = FVector::DistSquared(It->GetActorLocation(), Player->GetActorLocation());
		if (Gap < Closest) { Closest = Gap; Best = *It; }
	}
	return Best;
}

void UAusterityHarness::ReleaseAll()
{
	for (const FKey& Key : TArray<FKey>(Down.Array())) Press(Key, false);
}

void UAusterityHarness::Teleport(const FJsonObject& Where)
{
	if (const FString Driver = Text(Where, TEXT("beside")); !Driver.IsEmpty()) { MoveBeside(Driver, int32(Number(Where, TEXT("side"), -1))); return; }
	const TSharedPtr<FJsonObject> Place = Anchor(Text(Where, TEXT("anchor")));
	const FJsonObject& At = Place ? *Place : Where;
	if (!Place && !Where.HasField(TEXT("x"))) { Fail(TEXT("no such place ") + Text(Where, TEXT("anchor"))); return; }
	FVector To = AusterityAxes::FromRef(Number(At, TEXT("x"), 0) + Number(Where, TEXT("dx"), 0), Number(At, TEXT("y"), 0),
		Number(At, TEXT("z"), 0) + Number(Where, TEXT("dz"), 0));
	const FRotator Facing = AusterityAxes::RotationFromRef(Number(Where, TEXT("yaw"), Number(At, TEXT("yaw"), 0)));
	AActor* Player = PlayerActor();
	if (!Player) { Fail(TEXT("no player to move")); return; }
	FVector Origin, Extent;
	Player->GetActorBounds(true, Origin, Extent);
	FHitResult Ground;
	FCollisionQueryParams Skip(NAME_None, false, Player);
	const FVector Above = To + FVector(0, 0, 250);
	if (Player->GetWorld()->LineTraceSingleByChannel(Ground, Above, Above - FVector(0, 0, 3000), ECC_Visibility, Skip)) To = Ground.Location;
	To.Z += Cast<IAusterityVehicle>(Player) ? 30 : Player->GetActorLocation().Z - (Origin.Z - Extent.Z) + 5;
	Player->SetActorLocationAndRotation(To, Facing, false, nullptr, ETeleportType::ResetPhysics);
	if (APlayerController* Controller = GetGameInstance()->GetFirstLocalPlayerController()) Controller->SetControlRotation(Facing);
	Note(FString::Printf(TEXT("moved to %s"), *AusterityAxes::ToRef(To).ToCompactString()));
}

/** Stand at the door of the nearest vehicle that has this kind of driver. */
void UAusterityHarness::MoveBeside(const FString& Driver, int32 Side)
{
	AActor* Player = PlayerActor();
	if (!Player) { Fail(TEXT("no player to move")); return; }
	const int64 Wanted = StaticEnum<EAusterityDriver>()->GetValueByNameString(Driver, EGetByNameFlags::None);
	const IAusterityVehicle* Best = nullptr;
	double Closest = TNumericLimits<double>::Max();
	for (TActorIterator<AActor> It(Player->GetWorld()); It; ++It)
	{
		const IAusterityVehicle* Car = Cast<IAusterityVehicle>(*It);
		if (!Car || int64(Car->VehicleStatus().Driver) != Wanted) continue;
		if (const double Gap = FVector::DistSquared(It->GetActorLocation(), Player->GetActorLocation()); Gap < Closest) { Closest = Gap; Best = Car; }
	}
	if (!Best) { Fail(TEXT("no vehicle with that driver: ") + Driver); return; }
	const FTransform Door = Best->DoorStand(Side);
	Player->SetActorLocationAndRotation(Door.GetLocation() + FVector(0, 0, 100), Door.Rotator(), false, nullptr, ETeleportType::ResetPhysics);
	Note(FString::Printf(TEXT("beside a car with driver %s, %.0f m away"), *Driver, FMath::Sqrt(Closest) / 100));
}

void UAusterityHarness::Shot(const FString& Label)
{
	const FString File = OutDir / Label + TEXT(".png");
	IFileManager::Get().Delete(*File, false, true, true);
	FScreenshotRequest::RequestScreenshot(File, true, false);
	Note(TEXT("picture ") + File);
}

bool UAusterityHarness::BuildPath(const FJsonObject& From)
{
	Path.Reset();
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	const FVector Start = PlayerActor() ? PlayerActor()->GetActorLocation() : FVector::ZeroVector;
	if (From.TryGetArrayField(TEXT("path"), List))
		for (const TSharedPtr<FJsonValue>& Point : *List) Path.Add(Triple(Point->AsArray()));
	else if (From.TryGetArrayField(TEXT("via"), List))
	{
		// Each stop is [x, z] or an anchor name. The first leg starts where the player is, unless "from" is given.
		const FRoads& Roads = FRoads::Get();
		if (Roads.Lanes.IsEmpty()) return false;
		const FVector Heading = PlayerActor() ? PlayerActor()->GetActorForwardVector() : FVector::ForwardVector;
		const TArray<TSharedPtr<FJsonValue>>* Origin = nullptr;
		int32 Here = From.TryGetArrayField(TEXT("from"), Origin) ? Roads.Nearest(Triple(*Origin)) : Roads.Nearest(Start, &Heading);
		TArray<int32> Way{Here};
		for (const TSharedPtr<FJsonValue>& Stop : *List)
		{
			FVector Goal;
			if (Stop->Type == EJson::String)
			{
				const TSharedPtr<FJsonObject> Place = Anchor(Stop->AsString());
				if (!Place) return false;
				Goal = AusterityAxes::FromRefGround(Number(*Place, TEXT("x"), 0), Number(*Place, TEXT("z"), 0));
			}
			else Goal = Triple(Stop->AsArray());
			TArray<int32> Leg = Roads.Route(Way.Last(), Roads.Nearest(Goal));
			if (Leg.IsEmpty()) return false;
			Leg.RemoveAt(0);
			Way.Append(Leg);
		}
		Path = Roads.Polyline(Way);
	}
	else if (From.TryGetArrayField(TEXT("pass"), List) && List->Num() == 2)
	{
		// Metres along the mountain road, driven in the right-hand lane.
		const TSharedPtr<FJsonObject> Roads = AusterityData::Load(TEXT("world/roads.json"));
		const TSharedPtr<FJsonObject> Pass = Roads ? Roads->GetObjectField(TEXT("pass")) : nullptr;
		if (!Pass) return false;
		const double A = (*List)[0]->AsNumber(), B = (*List)[1]->AsNumber(), Lane = Number(*Pass, TEXT("lane"), 2.4) * 100;
		TArray<FVector> Knots;
		double Reach = 0;
		FVector Last = FVector::ZeroVector;
		for (const TSharedPtr<FJsonValue>& Value : Pass->GetArrayField(TEXT("knots")))
		{
			const TSharedPtr<FJsonObject>* Knot = nullptr;
			const FVector Point = Value->TryGetObject(Knot)
				? AusterityAxes::FromRef(Number(**Knot, TEXT("x"), 0), Number(**Knot, TEXT("y"), 0), Number(**Knot, TEXT("z"), 0)) : Triple(Value->AsArray());
			if (!Last.IsZero()) Reach += FVector::Dist(Last, Point) / 100;
			Last = Point;
			if (Reach >= FMath::Min(A, B) && Reach <= FMath::Max(A, B)) Knots.Add(Point);
		}
		if (A > B) Algo::Reverse(Knots);
		for (int32 At = 0; At < Knots.Num(); At++)
		{
			const FVector Ahead = (Knots[FMath::Min(At + 1, Knots.Num() - 1)] - Knots[FMath::Max(At - 1, 0)]).GetSafeNormal2D();
			Path.Add(Knots[At] + FVector(-Ahead.Y, Ahead.X, 0) * (Number(From, TEXT("offset"), Lane / 100) * 100));
		}
	}
	// Repeated points have no direction.
	for (int32 At = Path.Num() - 1; At > 0; At--)
		if (Path[At].Equals(Path[At - 1], 5)) Path.RemoveAt(At);
	return Path.Num() > 1;
}

FTransform UAusterityHarness::PathAt(double Distance, double& Total) const
{
	Total = 0;
	FTransform Found(Path.IsEmpty() ? FVector::ZeroVector : Path[0]);
	bool bFound = false;
	for (int32 At = 1; At < Path.Num(); At++)
	{
		const FVector Leg = Path[At] - Path[At - 1];
		const double Length = Leg.Size();
		if (!bFound && (Distance <= Total + Length || At == Path.Num() - 1))
		{
			const double Share = FMath::Clamp((Distance - Total) / Length, 0.0, 1.0);
			Found = FTransform(Leg.Rotation(), Path[At - 1] + Leg * Share);
			bFound = true;
		}
		Total += Length;
	}
	return Found;
}

void UAusterityHarness::GoRound(const AActor& Parked, const FVector& From)
{
	// The first leg of a walk goes round the shorter end of the player's parked car instead of into it.
	const FTransform At = Parked.GetActorTransform();
	const FVector Start = At.InverseTransformPositionNoScale(From), Goal = At.InverseTransformPositionNoScale(Path[0]);
	// A walk to the car itself ends beside it.
	if (FMath::Abs(Goal.X) < 270 && FMath::Abs(Goal.Y) < 130) return;
	bool bThrough = false;
	for (double Part = 0.05; Part < 1; Part += 0.05)
	{
		const FVector Spot = FMath::Lerp(Start, Goal, Part);
		bThrough |= FMath::Abs(Spot.X) < 270 && FMath::Abs(Spot.Y) < 130;
	}
	// On the same side a straight line may only graze the car.
	if (!bThrough || Start.Y * Goal.Y > 0) return;
	const double End = Start.X + Goal.X >= 0 ? 340 : -340;
	Path.Insert(At.TransformPositionNoScale(FVector(End, FMath::Sign(Goal.Y) * 170, 0)), 0);
	Path.Insert(At.TransformPositionNoScale(FVector(End, FMath::Sign(Start.Y) * 170, 0)), 0);
}

void UAusterityHarness::DriveAlong(double Dt, double Kmh)
{
	AActor* Actor = Vehicle();
	IAusterityVehicle* Car = Cast<IAusterityVehicle>(Actor);
	if (!Car) return;
	const FVector Here = Actor->GetActorLocation();
	const double Speed = FVector::DotProduct(Actor->GetVelocity(), Actor->GetActorForwardVector()) / 100;
	// Move the marker to the nearest point ahead.
	double Total = 0, Nearest = TNumericLimits<double>::Max(), Mark = Along;
	for (double Try = Along; Try < Along + 3000; Try += 100)
	{
		const double Gap = FVector::DistSquared2D(PathAt(Try, Total).GetLocation(), Here);
		if (Gap < Nearest) { Nearest = Gap; Mark = Try; }
	}
	Along = Mark;
	// Any progress along the path starts the clock again. Backing out and waiting for a light do not count against the driver by themselves.
	if (Along > Reached + 300) { Reached = Along; StuckFor = 0; Tries = 0; }
	else StuckFor += Dt;
	// Go round whatever is in the way, as far as the road allows, and stop behind it if there is no room.
	const UWorld* World = Actor->GetWorld();
	FCollisionQueryParams Except(SCENE_QUERY_STAT(HarnessRoad), false, Actor);
	if (const AActor* Player = PlayerActor()) Except.AddIgnoredActor(Player);
	const double Reach = 900 + FMath::Max(Speed, 0.0) * 170;
	const auto Ground = [&](const FVector& Spot)
	{
		FHitResult Hit;
		return World->LineTraceSingleByObjectType(Hit, Spot + FVector(0, 0, 150), Spot - FVector(0, 0, 400), FCollisionObjectQueryParams(ECC_WorldStatic), Except) ? Hit.ImpactPoint.Z : Spot.Z;
	};
	// How far it is clear with this much to the side of the lane.
	const auto Clear = [&](double Aside)
	{
		// Trams move as WorldDynamic, people as Pawn. Loose things on the road are PhysicsBody, and a car drives through those.
		const FCollisionObjectQueryParams Cars(ECC_TO_BITFIELD(ECC_Vehicle) | ECC_TO_BITFIELD(ECC_WorldDynamic) | ECC_TO_BITFIELD(ECC_Pawn));
		for (double Ahead = 450; Ahead < Reach; Ahead += 250)
		{
			const FTransform At = PathAt(Along + Ahead, Total);
			const FVector Place = At.TransformPositionNoScale(FVector(0, Aside, 0)), Spot(Place.X, Place.Y, Here.Z + 60);
			const FCollisionShape Box = FCollisionShape::MakeBox(FVector(130, 115, 45));
			if (World->OverlapAnyTestByObjectType(Spot, At.GetRotation(), Cars, Box, Except)) return Ahead;
			if (Aside == 0) continue;
			// Beside the lane there may be a tree or a barrier. In the lane the path is known to be clear.
			if (World->OverlapAnyTestByObjectType(Spot, At.GetRotation(), FCollisionObjectQueryParams(ECC_WorldStatic), Box, Except)) return Ahead;
			// The pavement is a step up from the road.
			const FVector Lane = At.GetLocation(), Edge = At.TransformPositionNoScale(FVector(0, Aside + FMath::Sign(Aside) * 90, 0));
			if (Ground(FVector(Edge.X, Edge.Y, Here.Z)) > Ground(FVector(Lane.X, Lane.Y, Here.Z)) + 9 + FMath::Abs(Aside) * 0.04) return Ahead;
		}
		return Reach;
	};
	// In a bend the far side is a kerb or oncoming traffic, so only a small swerve is safe there. On the right is the kerb.
	const double Bends = FMath::Abs(FMath::FindDeltaAngleRadians(PathAt(Along, Total).Rotator().Yaw * PI / 180, PathAt(Along + 2500, Total).Rotator().Yaw * PI / 180));
	const double Widest = Bends > 0.35 ? 150 : 480;
	if (FMath::Abs(Swerve) > Widest) Swerve = 0;
	bool bRoom = false;
	for (const double Aside : { Swerve, 0.0, -150.0, -270.0, -480.0, 150.0 })
		if (FMath::Abs(Aside) <= Widest && Clear(Aside) >= Reach) { Swerve = Aside; bRoom = true; break; }
	if (bRoom && Swerve != 0 && Clear(0) >= Reach) Swerve = 0;
	const double Gap = bRoom ? Reach : Clear(Swerve);
	const double Look = 500 + FMath::Max(Speed, 0.0) * 55;
	const FVector Goal = PathAt(Along + Look, Total).TransformPositionNoScale(FVector(0, Swerve, 0));
	const FVector Local = Actor->GetActorTransform().InverseTransformPositionNoScale(Goal);
	const double Bearing = FMath::Atan2(Local.Y, Local.X);
	// Pure pursuit with a 2.5 m wheelbase and 0.6 rad of lock.
	const double Turn = FMath::Atan2(2 * 250 * FMath::Sin(Bearing), Local.Size2D());
	// Slow for the tightest bend within braking distance.
	double Target = Kmh / 3.6;
	for (double Ahead = 300; Ahead < 600 + Speed * Speed * 14; Ahead += 400)
	{
		const double Bend = FMath::Abs(FMath::FindDeltaAngleRadians(PathAt(Along + Ahead, Total).Rotator().Yaw * PI / 180,
			PathAt(Along + Ahead + 800, Total).Rotator().Yaw * PI / 180));
		const double Corner = FMath::Sqrt(3.5 * 8 / FMath::Max(Bend, 0.02));
		Target = FMath::Min(Target, FMath::Sqrt(Corner * Corner + 2 * 3.5 * FMath::Max(0.0, Ahead / 100 - 4)));
	}
	// After half a minute it pushes, like any player would.
	if (!bRoom) Target = FMath::Min(Target, StuckFor > 25 ? 3.0 : FMath::Sqrt(7 * FMath::Max(0.0, Gap - 450) / 100));
	// "halt" comes to rest at the end of the path instead of passing it.
	const TSharedPtr<FJsonObject>* How = nullptr;
	if (Step->TryGetObjectField(TEXT("drive"), How) && (*How)->HasField(TEXT("halt")))
		Target = FMath::Min(Target, 1.2 + FMath::Sqrt(5 * FMath::Max(0.0, (Total - 500 - Along) / 100)));
	FAusterityDriveInput Input;
	Input.Steer = FMath::Clamp(Turn / 0.6, -1.0, 1.0);
	Input.Throttle = FMath::Clamp((Target - Speed) * 0.45, 0.0, 1.0);
	Input.Brake = FMath::Clamp((Speed - Target - 0.8) * 0.3, 0.0, 1.0);
	// Against a wall or another car: back out with the wheel the other way, a little further each time, then try again from the lane.
	StillFor = Backing > 0 || FMath::Abs(Speed) > 0.6 ? 0 : StillFor + Dt;
	if (StillFor > (Target > 2 ? 2 : 20)) { Backing = FMath::Min(1.8 + 0.6 * Tries++, 4.2); Swerve = 0; StillFor = 0; }
	if ((Backing -= Dt) > 0)
	{
		Input.Steer = -FMath::Sign(Input.Steer) * 0.8;
		Input.Throttle = 0;
		Input.Brake = 1;
	}
	Steer(*Car, Input, Dt);
}

void UAusterityHarness::FlyAlong(double Dt, const FJsonObject& How)
{
	APlayerController* Player = GetGameInstance()->GetFirstLocalPlayerController();
	if (!Camera.IsValid())
	{
		FActorSpawnParameters Spawn;
		Spawn.ObjectFlags |= RF_Transient;
		Camera = Player->GetWorld()->SpawnActor<ACameraActor>(Spawn);
		Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
		Camera->GetCameraComponent()->SetFieldOfView(Number(How, TEXT("fov"), 75));
	}
	double Total = 0;
	Along += Number(How, TEXT("speed"), 40) / 3.6 * 100 * Dt;
	const double Lift = Number(How, TEXT("height"), 1.5) * 100;
	const FVector Eye = PathAt(Along, Total).GetLocation() + FVector(0, 0, Lift);
	FRotator Facing;
	const TArray<TSharedPtr<FJsonValue>>* Target = nullptr;
	if (How.TryGetArrayField(TEXT("look"), Target)) Facing = (Triple(*Target) - Eye).Rotation();
	else
	{
		Facing = (PathAt(Along + 1200, Total).GetLocation() + FVector(0, 0, Lift) - Eye).Rotation();
		if (Along + 1200 >= Total) Facing = PathAt(Total, Total).Rotator();
	}
	Facing.Yaw += Number(How, TEXT("turn"), 0);
	Facing.Pitch += Number(How, TEXT("pitch"), 0);
	Camera->SetActorLocationAndRotation(Eye, Facing);
	if (Player->GetViewTarget() != Camera.Get()) Player->SetViewTarget(Camera.Get());
	// Streaming, traffic and crowds follow the player, so take the pawn along out of sight.
	if (APawn* Pawn = Player->GetPawn(); Pawn && !How.HasField(TEXT("leave_player")) && !Vehicle())
	{
		Pawn->SetActorHiddenInGame(true);
		Pawn->SetActorEnableCollision(false);
		Pawn->SetActorLocation(Eye, false, nullptr, ETeleportType::TeleportPhysics);
	}
}

void UAusterityHarness::Record(double Now, double Dt)
{
	// "segment": "name" records this step. "warmup" seconds are left out.
	const FString Segment = Text(*Step, TEXT("segment"));
	if (Segment.IsEmpty() || Now - StepStart <= Number(*Step, TEXT("warmup"), 0)) return;
	static uint32 Memory = 0;
	static FMacMemory Mac;
	if (Frames.Num() % 60 == 0) { Memory = uint32(FPlatformMemory::GetStats().UsedPhysical >> 20); Mac = FMacMemory::Read(); }
	FFrame Frame;
	Frame.Segment = int16(Segments.AddUnique(Segment));
	Frame.Time = float(Now - ScriptStart);
	Frame.Frame = float(Dt * 1000);
	Frame.Game = FPlatformTime::ToMilliseconds(GGameThreadTime);
	Frame.Render = FPlatformTime::ToMilliseconds(GRenderThreadTime);
	Frame.Rhi = FPlatformTime::ToMilliseconds(GRHIThreadTime);
	Frame.Gpu = FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0));
	Frame.MemoryMb = Memory;
	Frame.FreeMb = Mac.FreeMb;
	Frame.SwapMb = Mac.SwapMb;
	Frame.SwapIoMb = Mac.SwapIoMb;
	Frame.ScreenFraction = LastScreenFraction;
	Frame.Draws = GNumDrawCallsRHI[0];
	Frame.Primitives = GNumPrimitivesDrawnRHI[0];
	const AActor* Player = PlayerActor();
	const IAusterityVehicle* Car = Cast<IAusterityVehicle>(Vehicle());
	Frame.Speed = Car ? Car->VehicleStatus().SpeedKmh : 0;
	Frame.Ref = Player ? AusterityAxes::ToRef(Player->GetActorLocation()) : FVector::ZeroVector;
	Frames.Add(Frame);
}

void UAusterityHarness::Check()
{
	const TSharedPtr<FJsonObject> Startup = AusterityData::Load(TEXT("startup.json"));
	if (!Startup) Fail(TEXT("Data/startup.json is missing"));
	else
		for (const TCHAR* Field : { TEXT("pawn"), TEXT("controller"), TEXT("hud") })
		{
			const FString Class = Text(*Startup, Field);
			if (!Class.IsEmpty() && !LoadClass<UObject>(nullptr, *Class)) Note(TEXT("WARNING startup class missing: ") + Class);
		}
	for (const TCHAR* File : { TEXT("world/anchors.json"), TEXT("world/roads.json"), TEXT("audio/cues.json") })
		if (!AusterityData::Load(File)) Fail(FString(TEXT("cannot read Data/")) + File);
	const uint32 Abi = aus_abi_version();
	if (Abi != AUS_ABI_VERSION) Fail(FString::Printf(TEXT("Blood library is ABI %u, the header is %u"), Abi, uint32(AUS_ABI_VERSION)));
	else Note(FString::Printf(TEXT("Blood library ABI %u.%u"), Abi, aus_abi_minor()));
	const APlayerController* Player = GetGameInstance()->GetFirstLocalPlayerController();
	if (!Player->GetPawn()) Fail(TEXT("the player has no pawn"));
	else Note(TEXT("pawn ") + Player->GetPawn()->GetClass()->GetName());
	int32 Actors = 0;
	for (TActorIterator<AActor> It(Player->GetWorld()); It; ++It) Actors++;
	Note(FString::Printf(TEXT("%d actors in %s"), Actors, *Player->GetWorld()->GetMapName()));
}

void UAusterityHarness::Finish()
{
	WriteResults();
	Note(Failures.IsEmpty() ? FString(TEXT("PASSED")) : FString::Printf(TEXT("FAILED with %d problems"), Failures.Num()));
	FFileHelper::SaveStringArrayToFile(Log, *(OutDir / TEXT("log.txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	Stop();
	// The last screenshot is written a few frames after it is asked for. The exit code tells the caller.
	if (QuitWhenDone)
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([bPassed = Failures.IsEmpty()](float)
		{
			FPlatformMisc::RequestExitWithStatus(false, bPassed ? 0 : 1);
			return false;
		}), 1.5f);
}

void UAusterityHarness::WriteResults()
{
	const FIntPoint Size = GEngine->GameViewport && GEngine->GameViewport->Viewport ? GEngine->GameViewport->Viewport->GetSizeXY() : FIntPoint(0, 0);
	const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("name"), Name);
	Root->SetBoolField(TEXT("passed"), Failures.IsEmpty());
	Root->SetNumberField(TEXT("width"), Size.X);
	Root->SetNumberField(TEXT("height"), Size.Y);
	Root->SetBoolField(TEXT("offscreen"), FParse::Param(FCommandLine::Get(), TEXT("RenderOffscreen")));
	Root->SetBoolField(TEXT("packaged"), FPlatformProperties::RequiresCookedData());
	Root->SetStringField(TEXT("configuration"), LexToString(FApp::GetBuildConfiguration()));
	Root->SetStringField(TEXT("engine"), FEngineVersion::Current().ToString());
	Root->SetStringField(TEXT("gpu"), GRHIAdapterName);
	Root->SetNumberField(TEXT("longest_load_s"), LoadSeconds);
	const TSharedRef<FJsonObject> Settings = MakeShared<FJsonObject>();
	for (const TCHAR* Variable : { TEXT("sg.ViewDistanceQuality"), TEXT("sg.AntiAliasingQuality"), TEXT("sg.ShadowQuality"),
		TEXT("sg.GlobalIlluminationQuality"), TEXT("sg.ReflectionQuality"), TEXT("sg.PostProcessQuality"), TEXT("sg.TextureQuality"),
		TEXT("sg.EffectsQuality"), TEXT("sg.FoliageQuality"), TEXT("sg.ShadingQuality"), TEXT("sg.ResolutionQuality"), TEXT("r.ScreenPercentage"),
		TEXT("r.DynamicRes.OperationMode"), TEXT("r.DynamicRes.FrameTimeBudget"), TEXT("r.DynamicRes.MinScreenPercentage"),
		TEXT("r.VSync"), TEXT("t.MaxFPS"), TEXT("r.AntiAliasingMethod"), TEXT("r.Lumen.HardwareRayTracing"), TEXT("r.Shadow.Virtual.Enable") })
		if (const IConsoleVariable* Found = IConsoleManager::Get().FindConsoleVariable(Variable)) Settings->SetStringField(Variable, Found->GetString());
	Root->SetObjectField(TEXT("settings"), Settings);
	TArray<TSharedPtr<FJsonValue>> Bad;
	for (const FString& Failure : Failures) Bad.Add(MakeShared<FJsonValueString>(Failure));
	Root->SetArrayField(TEXT("failures"), Bad);
	FString Out;
	FJsonSerializer::Serialize(Root, TJsonWriterFactory<>::Create(&Out));
	FFileHelper::SaveStringToFile(Out, *(OutDir / TEXT("result.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);

	if (Frames.IsEmpty()) return;
	TArray<FString> Lines;
	Lines.Reserve(Frames.Num() + 1);
	Lines.Add(TEXT("time_s,segment,frame_ms,game_ms,render_ms,rhi_ms,gpu_ms,memory_mb,mac_free_mb,mac_swap_mb,mac_swap_io_mb,screen_fraction,draws,primitives,speed_kmh,x,y,z"));
	for (const FFrame& F : Frames)
		Lines.Add(FString::Printf(TEXT("%.3f,%s,%.3f,%.3f,%.3f,%.3f,%.3f,%u,%u,%u,%llu,%.3f,%d,%d,%.1f,%.1f,%.1f,%.1f"), F.Time, *Segments[F.Segment], F.Frame,
			F.Game, F.Render, F.Rhi, F.Gpu, F.MemoryMb, F.FreeMb, F.SwapMb, F.SwapIoMb, F.ScreenFraction, F.Draws, F.Primitives, F.Speed, F.Ref.X, F.Ref.Y, F.Ref.Z));
	FFileHelper::SaveStringArrayToFile(Lines, *(OutDir / TEXT("frames.csv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}
