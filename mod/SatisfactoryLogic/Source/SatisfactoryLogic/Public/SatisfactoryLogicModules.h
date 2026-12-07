// The native root world module. SML discovers a native UGameWorldModule subclass whose CDO has bRootModule set, so
// the mod needs no Blueprint or GameFeatureData asset to register its subsystem and chat command.

#pragma once

#include "CoreMinimal.h"
#include "Module/GameWorldModule.h"
#include "SatisfactoryLogicModules.generated.h"

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicWorldModule : public UGameWorldModule
{
	GENERATED_BODY()
public:
	USatisfactoryLogicWorldModule();
};
