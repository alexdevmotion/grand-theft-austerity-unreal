#include "AusterityControls.h"
#include "AusterityData.h"
#include "AusteritySave.h"
#include "AusteritySettings.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "UiAtlas.h"
#include "UiGraphics.h"
#include "UiPrint.h"
#include "UiRoute.h"

#if WITH_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags Quick = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	/** A game with a Profile of its own, so nobody's settings are touched. */
	struct FScratch
	{
		UGameInstance* Game = NewObject<UGameInstance>(GEngine);
		FScratch()
		{
			Game->AddToRoot();
			Game->InitializeStandalone();
			const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("TestProgress/Interface"));
			IFileManager::Get().DeleteDirectory(*Folder, false, true);
			Get<UAusteritySave>()->SetDirectory(Folder);
		}
		~FScratch()
		{
			UWorld* World = Game->GetWorld();
			Game->Shutdown();
			if (World) { GEngine->DestroyWorldContext(World); World->DestroyWorld(false); }
			Game->RemoveFromRoot();
		}
		template <typename T> T* Get() const { return Game->GetSubsystem<T>(); }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAusterityUiGraphicsTest, "Austerity.UI.Graphics", Quick)
bool FAusterityUiGraphicsTest::RunTest(const FString&)
{
	const TArray<UiJson::FObject> Presets = UiJson::List(AusterityData::Load(TEXT("ui/graphics.json")), TEXT("presets"));
	TestEqual(TEXT("three presets"), Presets.Num(), 3);
	float Before = 0;
	for (const UiJson::FObject& Each : Presets)
	{
		const float Scale = UiJson::Num(Each, TEXT("scale"));
		TestTrue(TEXT("each preset draws more than the last"), Scale > Before && Scale <= 100);
		Before = Scale;
		for (const auto& Pair : UiJson::Obj(Each, TEXT("vars"))->Values)
			TestNotNull(*FString::Printf(TEXT("%s exists"), *FString(Pair.Key)), IConsoleManager::Get().FindConsoleVariable(*FString(Pair.Key)));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAusterityUiSettingsTest, "Austerity.UI.Settings", Quick)
bool FAusterityUiSettingsTest::RunTest(const FString&)
{
	const FScratch Scratch;
	UAusteritySettings* Settings = Scratch.Get<UAusteritySettings>();
	int32 Heard = 0;
	Settings->OnChanged.AddLambda([&Heard](const FAusterityPreferences&) { ++Heard; });
	FAusterityPreferences Next = Settings->Current();
	Next.Quality = 2;
	Next.Music = 0.25f;
	Next.SubtitleSize = 1.4f;
	Next.bReducedMotion = true;
	Settings->Set(Next);
	TestEqual(TEXT("everybody hears about it once"), Heard, 1);
	const UiJson::FObject Saved = Scratch.Get<UAusteritySave>()->Section(EAusteritySlot::Profile, TEXT("preferences"));
	if (!TestTrue(TEXT("written to the Profile"), Saved.IsValid())) return false;
	TestEqual(TEXT("quality"), int32(UiJson::Num(Saved, TEXT("quality"))), 2);
	TestEqual(TEXT("music"), float(UiJson::Num(Saved, TEXT("music"))), 0.25f);
	TestTrue(TEXT("reduced motion"), UiJson::Flag(Saved, TEXT("bReducedMotion")));

	UAusterityControls* Controls = Scratch.Get<UAusterityControls>();
	const FKey Interact = Controls->Find(TEXT("interact"))->Key;
	FName Other;
	for (const FAusterityBinding& Each : Controls->Bindings())
		if (Each.Id != TEXT("interact") && Each.Group == Controls->Find(TEXT("interact"))->Group && Each.Key.IsValid()) { Other = Each.Id; break; }
	if (!TestFalse(TEXT("a second control in the group"), Other.IsNone())) return false;
	const FKey Theirs = Controls->Find(Other)->Key;
	Controls->Rebind(TEXT("interact"), Theirs, false);
	TestEqual(TEXT("the new key"), Controls->Find(TEXT("interact"))->Key, Theirs);
	TestEqual(TEXT("the other one swaps"), Controls->Find(Other)->Key, Interact);
	Controls->ResetBindings();
	TestEqual(TEXT("back to E"), Controls->Find(TEXT("interact"))->Key, Interact);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAusterityUiMapTest, "Austerity.UI.Map", Quick)
bool FAusterityUiMapTest::RunTest(const FString&)
{
	const FVector2f Ministry(-289.7f, 290), University(602, -4);
	const TArray<FVector2f> Route = UiRoute::Find(Ministry, University);
	if (!TestTrue(TEXT("streets lead there"), Route.Num() > 4)) return false;
	TestEqual(TEXT("from here"), Route[0], Ministry);
	TestEqual(TEXT("to the pin"), Route.Last(), University);
	const float Straight = FVector2f::Distance(Ministry, University), Driven = UiRoute::Length(Route);
	TestTrue(*FString::Printf(TEXT("%.0f m by road for %.0f m as the crow flies"), Driven, Straight), Driven >= Straight && Driven < Straight * 2.2f);
	TestTrue(TEXT("places to go"), UiAtlas::Stops().Num() > 20);
	for (const UiAtlas::FStop& Each : UiAtlas::Stops())
	{
		const UiAtlas::FSheet& Sheet = UiAtlas::Best(Each.At, 0);
		const FVector2f In = (Each.At - Sheet.Corner) / Sheet.Span;
		TestTrue(*FString::Printf(TEXT("%s is on the paper"), *Each.Label), In.X >= 0 && In.Y >= 0 && In.X <= 1 && In.Y <= 1);
	}
	return true;
}

#endif
