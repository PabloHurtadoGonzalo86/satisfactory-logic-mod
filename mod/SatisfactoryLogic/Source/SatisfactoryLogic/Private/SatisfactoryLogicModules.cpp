#include "SatisfactoryLogicModules.h"

#include "SatisfactoryLogicChatCommand.h"
#include "SatisfactoryLogicSubsystem.h"

USatisfactoryLogicWorldModule::USatisfactoryLogicWorldModule()
{
	bRootModule = true;
	ModSubsystems.Add(ASatisfactoryLogicSubsystem::StaticClass());
	mChatCommands.Add(ASatisfactoryLogicChatCommand::StaticClass());
}
