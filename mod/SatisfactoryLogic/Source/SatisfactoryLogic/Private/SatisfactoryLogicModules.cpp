#include "SatisfactoryLogicModules.h"

#include "SatisfactoryLogicChatCommand.h"
#include "SatisfactoryLogicRemoteCallObject.h"
#include "SatisfactoryLogicSubsystem.h"

USatisfactoryLogicWorldModule::USatisfactoryLogicWorldModule()
{
	bRootModule = true;
	ModSubsystems.Add(ASatisfactoryLogicSubsystem::StaticClass());
	mChatCommands.Add(ASatisfactoryLogicChatCommand::StaticClass());
}

USatisfactoryLogicGameInstanceModule::USatisfactoryLogicGameInstanceModule()
{
	bRootModule = true;
	RemoteCallObjects.Add(USatisfactoryLogicRemoteCallObject::StaticClass());
}
