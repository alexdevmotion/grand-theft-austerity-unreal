#include "CoreMinimal.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Modules/ModuleManager.h"

class FAusterityModule final : public FDefaultGameModuleImpl
{
	virtual void StartupModule() override
	{
		// The engine writes its warnings in red across a Development build. They stay in the log. -ScreenMessages brings them back.
		if (IsRunningGame() && !FParse::Param(FCommandLine::Get(), TEXT("ScreenMessages"))) GAreScreenMessagesEnabled = false;
	}
};

IMPLEMENT_PRIMARY_GAME_MODULE(FAusterityModule, Austerity, "Austerity")
