// 0.9: the first logic building, written in plain C++ (no Blueprint or editor asset) on a vanilla mesh.
//
// The Logic Terminal is a placeable block. Looking at it and pressing the use key opens the logic panel (0.8) on that
// player's own screen. Every piece of the chain is native: the buildable, its descriptor, its recipe and its build
// menu category. The game's own mesh is found by path at run time, so no game asset is copied into the mod.
// docs/research/buildables-cpp-vs-editor.md has the research behind this layout.

#pragma once

#include "CoreMinimal.h"
#include "Buildables/FGBuildable.h"
#include "TimerManager.h"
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

/**
 * The base of every logic gate building. Placing one makes a part in the logic core (the same as /logic add), its
 * number is saved with the building and shown when you look at it, and dismantling it removes the part and its
 * connections. Wire it with /logic connect #<from> #<to> or the panel.
 */
UCLASS(Abstract)
class SATISFACTORYLOGIC_API ASatisfactoryLogicGate : public AFGBuildable
{
	GENERATED_BODY()
public:
	ASatisfactoryLogicGate();

	virtual void BeginPlay() override;
	virtual void Dismantle_Implementation() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	//~ Begin IFGUseableInterface
	virtual void UpdateUseState_Implementation(class AFGCharacterPlayer* byCharacter, const FVector& atLocation,
		class UPrimitiveComponent* componentHit, FUseState& out_useState) override;
	virtual void OnUse_Implementation(class AFGCharacterPlayer* byCharacter, const FUseState& state) override;
	virtual bool IsUseable_Implementation() const override;
	virtual FText GetLookAtDecription_Implementation(class AFGCharacterPlayer* byCharacter, const FUseState& state) const override;
	//~ End IFGUseableInterface

protected:
	/** Called by each subclass constructor: names it, says which /logic add line makes its part, and picks its mesh. */
	void ConfigureGate(const TCHAR* Title, const TCHAR* Description, const TCHAR* AddLine, const TCHAR* MeshPath);

private:
	void CreatePart();

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Mesh;

	/** The /logic add arguments that make this gate's part, e.g. "and 2". */
	FString AddLine;

	/** The part number in the logic core, 0 until it has been made. Saved with the building. */
	UPROPERTY(SaveGame, Replicated)
	int32 PartId = 0;

	int32 CreateAttempts = 0;
	FTimerHandle RetryTimer;
};

UCLASS()
class SATISFACTORYLOGIC_API ASatisfactoryLogicGateAnd : public ASatisfactoryLogicGate
{
	GENERATED_BODY()
public:
	ASatisfactoryLogicGateAnd();
};

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicDescGateAnd : public UFGBuildingDescriptor
{
	GENERATED_BODY()
public:
	USatisfactoryLogicDescGateAnd();
};

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicRecipeGateAnd : public UFGRecipe
{
	GENERATED_BODY()
public:
	USatisfactoryLogicRecipeGateAnd();
};

UCLASS()
class SATISFACTORYLOGIC_API ASatisfactoryLogicGateOr : public ASatisfactoryLogicGate
{
	GENERATED_BODY()
public:
	ASatisfactoryLogicGateOr();
};

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicDescGateOr : public UFGBuildingDescriptor
{
	GENERATED_BODY()
public:
	USatisfactoryLogicDescGateOr();
};

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicRecipeGateOr : public UFGRecipe
{
	GENERATED_BODY()
public:
	USatisfactoryLogicRecipeGateOr();
};

UCLASS()
class SATISFACTORYLOGIC_API ASatisfactoryLogicGateNot : public ASatisfactoryLogicGate
{
	GENERATED_BODY()
public:
	ASatisfactoryLogicGateNot();
};

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicDescGateNot : public UFGBuildingDescriptor
{
	GENERATED_BODY()
public:
	USatisfactoryLogicDescGateNot();
};

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicRecipeGateNot : public UFGRecipe
{
	GENERATED_BODY()
public:
	USatisfactoryLogicRecipeGateNot();
};

UCLASS()
class SATISFACTORYLOGIC_API ASatisfactoryLogicGateXor : public ASatisfactoryLogicGate
{
	GENERATED_BODY()
public:
	ASatisfactoryLogicGateXor();
};

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicDescGateXor : public UFGBuildingDescriptor
{
	GENERATED_BODY()
public:
	USatisfactoryLogicDescGateXor();
};

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicRecipeGateXor : public UFGRecipe
{
	GENERATED_BODY()
public:
	USatisfactoryLogicRecipeGateXor();
};

UCLASS()
class SATISFACTORYLOGIC_API ASatisfactoryLogicGateNand : public ASatisfactoryLogicGate
{
	GENERATED_BODY()
public:
	ASatisfactoryLogicGateNand();
};

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicDescGateNand : public UFGBuildingDescriptor
{
	GENERATED_BODY()
public:
	USatisfactoryLogicDescGateNand();
};

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicRecipeGateNand : public UFGRecipe
{
	GENERATED_BODY()
public:
	USatisfactoryLogicRecipeGateNand();
};

UCLASS()
class SATISFACTORYLOGIC_API ASatisfactoryLogicGateNor : public ASatisfactoryLogicGate
{
	GENERATED_BODY()
public:
	ASatisfactoryLogicGateNor();
};

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicDescGateNor : public UFGBuildingDescriptor
{
	GENERATED_BODY()
public:
	USatisfactoryLogicDescGateNor();
};

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicRecipeGateNor : public UFGRecipe
{
	GENERATED_BODY()
public:
	USatisfactoryLogicRecipeGateNor();
};

UCLASS()
class SATISFACTORYLOGIC_API ASatisfactoryLogicGateLatch : public ASatisfactoryLogicGate
{
	GENERATED_BODY()
public:
	ASatisfactoryLogicGateLatch();
};

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicDescGateLatch : public UFGBuildingDescriptor
{
	GENERATED_BODY()
public:
	USatisfactoryLogicDescGateLatch();
};

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicRecipeGateLatch : public UFGRecipe
{
	GENERATED_BODY()
public:
	USatisfactoryLogicRecipeGateLatch();
};

UCLASS()
class SATISFACTORYLOGIC_API ASatisfactoryLogicGateToggle : public ASatisfactoryLogicGate
{
	GENERATED_BODY()
public:
	ASatisfactoryLogicGateToggle();
};

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicDescGateToggle : public UFGBuildingDescriptor
{
	GENERATED_BODY()
public:
	USatisfactoryLogicDescGateToggle();
};

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicRecipeGateToggle : public UFGRecipe
{
	GENERATED_BODY()
public:
	USatisfactoryLogicRecipeGateToggle();
};

