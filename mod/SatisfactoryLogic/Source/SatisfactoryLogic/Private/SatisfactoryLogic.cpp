#include "SatisfactoryLogic.h"

#include "CoreGlobals.h"

DEFINE_LOG_CATEGORY(LogSatisfactoryLogic);

void FSatisfactoryLogicModule::StartupModule()
{
	UE_LOG(LogSatisfactoryLogic, Display, TEXT("[SATLOGIC] event=StartupModule version=0.4.0 dedicated_server=%d"),
		IsRunningDedicatedServer() ? 1 : 0);
}

void FSatisfactoryLogicModule::ShutdownModule()
{
	UE_LOG(LogSatisfactoryLogic, Display, TEXT("[SATLOGIC] event=ShutdownModule"));
}

IMPLEMENT_MODULE(FSatisfactoryLogicModule, SatisfactoryLogic)
