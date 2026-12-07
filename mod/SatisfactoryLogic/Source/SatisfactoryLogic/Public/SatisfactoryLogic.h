// Satisfactory Logic: plugin module. The gameplay lives in ASatisfactoryLogicSubsystem (server) and the /logic chat
// command; see mod/SatisfactoryLogic/README.md.

#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

DECLARE_LOG_CATEGORY_EXTERN(LogSatisfactoryLogic, Log, All);

class FSatisfactoryLogicModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;
};
