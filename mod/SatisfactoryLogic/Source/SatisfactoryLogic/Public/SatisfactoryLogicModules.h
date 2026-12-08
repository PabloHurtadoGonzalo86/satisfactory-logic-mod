// The native root world module. SML discovers a native UGameWorldModule subclass whose CDO has bRootModule set, so
// the mod needs no Blueprint or GameFeatureData asset to register its subsystem and chat command.

#pragma once

#include "CoreMinimal.h"
#include "Module/GameInstanceModule.h"
#include "Module/GameWorldModule.h"
#include "SatisfactoryLogicModules.generated.h"

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicWorldModule : public UGameWorldModule
{
	GENERATED_BODY()
public:
	USatisfactoryLogicWorldModule();
};

/** 0.8: the native root game instance module. It registers the remote call object that carries the logic panel. */
UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicGameInstanceModule : public UGameInstanceModule
{
	GENERATED_BODY()
public:
	USatisfactoryLogicGameInstanceModule();
};
