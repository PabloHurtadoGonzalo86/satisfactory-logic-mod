// Forwards the factory tick to the subsystem. The AFGBuildableSubsystem header documents PreFactoryTick as the safe
// place to read and write any buildable, so all vanilla reads and writes of the logic happen from there.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "FGBuildableSubsystem.h"
#include "SatisfactoryLogicTickHandler.generated.h"

class ASatisfactoryLogicSubsystem;

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicTickHandler : public UObject, public IFGFactoryTickHandlerInterface
{
	GENERATED_BODY()
public:
	void SetOwnerSubsystem(ASatisfactoryLogicSubsystem* InOwner);

	//~ Begin IFGFactoryTickHandlerInterface
	virtual void PreFactoryTick(AFGBuildableSubsystem* subsystem, float deltaTime) override;
	virtual void PostFactoryTick(AFGBuildableSubsystem* subsystem, float deltaTime) override;
	//~ End IFGFactoryTickHandlerInterface

private:
	TWeakObjectPtr<ASatisfactoryLogicSubsystem> OwnerSubsystem;
};
