// 0.9: the first logic building, written in plain C++ (no Blueprint or editor asset) on a vanilla mesh.
//
// The Logic Terminal is a placeable block. Looking at it and pressing the use key opens the logic panel (0.8) on that
// player's own screen. Every piece of the chain is native: the buildable, its descriptor, its recipe and its build
// menu category. The game's own mesh is found by path at run time, so no game asset is copied into the mod.
// docs/research/buildables-cpp-vs-editor.md has the research behind this layout.

#pragma once

#include "CoreMinimal.h"
#include "Buildables/FGBuildable.h"
#include "FGBuildCategory.h"
#include "FGBuildSubCategory.h"
#include "FGRecipe.h"
#include "Resources/FGBuildingDescriptor.h"
#include "SatisfactoryLogicBuildables.generated.h"

class UStaticMeshComponent;

/** The "Logic" tab of the build menu. */
UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicBuildCategory : public UFGBuildCategory
{
	GENERATED_BODY()
public:
	USatisfactoryLogicBuildCategory();
};

/** The one section of that tab. */
UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicBuildSubCategory : public UFGBuildSubCategory
{
	GENERATED_BODY()
public:
	USatisfactoryLogicBuildSubCategory();
};

/** The Logic Terminal as a placed building. */
UCLASS(Blueprintable)
class SATISFACTORYLOGIC_API ASatisfactoryLogicTerminal : public AFGBuildable
{
	GENERATED_BODY()
public:
	ASatisfactoryLogicTerminal();

	//~ Begin IFGUseableInterface
	virtual void UpdateUseState_Implementation(class AFGCharacterPlayer* byCharacter, const FVector& atLocation,
		class UPrimitiveComponent* componentHit, FUseState& out_useState) override;
	virtual void OnUse_Implementation(class AFGCharacterPlayer* byCharacter, const FUseState& state) override;
	virtual bool IsUseable_Implementation() const override;
	virtual FText GetLookAtDecription_Implementation(class AFGCharacterPlayer* byCharacter, const FUseState& state) const override;
	//~ End IFGUseableInterface

private:
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Mesh;
};

/** What the build gun builds: the terminal. */
UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicDescTerminal : public UFGBuildingDescriptor
{
	GENERATED_BODY()
public:
	USatisfactoryLogicDescTerminal();
};

/** The recipe the build gun uses: a few pieces of Iron Ore, as everything this mod adds. */
UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicRecipeTerminal : public UFGRecipe
{
	GENERATED_BODY()
public:
	USatisfactoryLogicRecipeTerminal();
};
