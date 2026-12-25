#include "Containers/Ticker.h"
#include "CoreMinimal.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Modules/ModuleManager.h"

class FAusterityModule final : public FDefaultGameModuleImpl
{
	virtual void StartupModule() override
	{
		// The engine writes its warnings in red across a Development build. They stay in the log. -ScreenMessages brings them back.
		// Something in the engine switches them on again after start-up, so the game says no once a second.
		if (!IsRunningGame() || FParse::Param(FCommandLine::Get(), TEXT("ScreenMessages"))) return;
		GAreScreenMessagesEnabled = false;
		FTSTicker::GetCoreTicker().AddTicker(TEXT("NoScreenMessages"), 1, [](float) { GAreScreenMessagesEnabled = false; return true; });
	}
};

IMPLEMENT_PRIMARY_GAME_MODULE(FAusterityModule, Austerity, "Austerity")
