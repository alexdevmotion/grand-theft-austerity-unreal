#include "AusteritySimulation.h"
#include "HAL/CriticalSection.h"
#include "Misc/ScopeLock.h"
#include "Modules/ModuleManager.h"

DEFINE_LOG_CATEGORY(LogAusteritySim);

bool AusteritySim::Check(int32 Result, const ANSICHAR* Call)
{
	if (Result == AUS_OK) return true;
	// The trap text belongs to this thread and to the last call. Read it before anything else.
	const FString Why = Result == AUS_TRAPPED
		? FString::Printf(TEXT("trap %d, %hs"), aus_rt_last_trap_code(), aus_rt_last_trap_msg() ? aus_rt_last_trap_msg() : "")
		: FString::Printf(TEXT("result %d"), Result);
	static FCriticalSection Lock;
	static TMap<const ANSICHAR*, int32> Told;
	FScopeLock Hold(&Lock);
	// A rule that fails every step must not flood the log.
	if (Told.FindOrAdd(Call)++ < 5) UE_LOG(LogAusteritySim, Error, TEXT("%hs: %s"), Call, *Why);
	return false;
}

class FAusteritySimModule : public IModuleInterface
{
	virtual void StartupModule() override
	{
		const uint32 Version = aus_abi_version(), Minor = aus_abi_minor();
		if (Version != AUS_ABI_VERSION || Minor < AUS_ABI_MINOR)
		{
			UE_LOG(LogAusteritySim, Fatal, TEXT("The rules library speaks %u.%u, this build expects %u.%u. Run Tools/build-sim.sh."),
				Version, Minor, AUS_ABI_VERSION, AUS_ABI_MINOR);
		}
		UE_LOG(LogAusteritySim, Log, TEXT("Gameplay rules %u.%u"), Version, Minor);
	}
};
IMPLEMENT_MODULE(FAusteritySimModule, AusteritySim)
