#include "SatisfactoryLogicTickHandler.h"

#include "SatisfactoryLogicSubsystem.h"

void USatisfactoryLogicTickHandler::SetOwnerSubsystem(ASatisfactoryLogicSubsystem* InOwner)
{
	OwnerSubsystem = InOwner;
}

void USatisfactoryLogicTickHandler::PreFactoryTick(AFGBuildableSubsystem* subsystem, float deltaTime)
{
	if (ASatisfactoryLogicSubsystem* Owner = OwnerSubsystem.Get())
	{
		Owner->OnPreFactoryTick(subsystem, deltaTime);
	}
}

void USatisfactoryLogicTickHandler::PostFactoryTick(AFGBuildableSubsystem* /*subsystem*/, float /*deltaTime*/)
{
}
