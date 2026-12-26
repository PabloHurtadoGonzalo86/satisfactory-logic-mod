#include "SatisfactoryLogic.h"

#include "SatisfactoryLogicHint.h"
#include "CoreGlobals.h"

DEFINE_LOG_CATEGORY(LogSatisfactoryLogic);

void FSatisfactoryLogicModule::StartupModule()
{
	UE_LOG(LogSatisfactoryLogic, Display, TEXT("[SATLOGIC] event=StartupModule version=1.1.0 dedicated_server=%d"),
		IsRunningDedicatedServer() ? 1 : 0);
	SatisfactoryLogicHint::Startup();
}

void FSatisfactoryLogicModule::ShutdownModule()
{
	SatisfactoryLogicHint::Shutdown();
	UE_LOG(LogSatisfactoryLogic, Display, TEXT("[SATLOGIC] event=ShutdownModule"));
}

IMPLEMENT_MODULE(FSatisfactoryLogicModule, SatisfactoryLogic)
