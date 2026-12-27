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
#include "SatisfactoryLogicTypes.h"
#include "SatisfactoryLogicBuildables.generated.h"

class AFGPlayerController;
class ASatisfactoryLogicCable;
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
 * The base of every logic piece: the gates of 0.9.1 and, since 1.1, the sensor, output and lever. Placing one makes a
 * part in the logic core, its number is saved with the building, and dismantling it removes the part and its cables.
 * PartId is saved on this very class: do not move it, and do not put a new parent between this class and AFGBuildable.
 */
UCLASS(Abstract)
class SATISFACTORYLOGIC_API ASatisfactoryLogicGate : public AFGBuildable
{
	GENERATED_BODY()
public:
	ASatisfactoryLogicGate();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type endPlayReason) override;
	virtual void Dismantle_Implementation() override;
	virtual void GetChildDismantleActors_Implementation(TArray<AActor*>& out_ChildDismantleActors) const override;
	virtual void PostSerializedFromBlueprint(bool isBlueprintWorld = false) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	//~ Begin IFGUseableInterface
	virtual void UpdateUseState_Implementation(class AFGCharacterPlayer* byCharacter, const FVector& atLocation,
		class UPrimitiveComponent* componentHit, FUseState& out_useState) override;
	virtual void OnUse_Implementation(class AFGCharacterPlayer* byCharacter, const FUseState& state) override;
	virtual bool IsUseable_Implementation() const override;
	virtual FText GetLookAtDecription_Implementation(class AFGCharacterPlayer* byCharacter, const FUseState& state) const override;
	//~ End IFGUseableInterface

	ESlgPieceKind GetPieceKind() const { return Kind; }

	/** The ports of this kind of piece, the same on every machine. */
	TConstArrayView<FSlgPortDef> GetPorts() const;
	/** The port of a core pin, or null. */
	const FSlgPortDef* FindPort(uint8 Pin) const;
	/** In world space; the piece's own location for a pin it does not have. */
	FVector GetPortLocation(uint8 Pin) const;
	/** The index in GetPorts() of the port nearest to a point, or INDEX_NONE. */
	int32 FindNearestPort(const FVector& World, TOptional<bool> bWantOutput) const;

	const FSlgPieceView& GetView() const { return View; }
	int32 GetPartId() const { return PartId; }
	/** Who built it; the game's own getter is protected. */
	FPlayerInfoHandle GetBuilderHandle() { return GetBuiltBy(); }

	/** Server. */
	void SetPartId(int32 InPartId);
	/** Server: call it only when something changed; every call replicates. */
	void SetView(const FSlgPieceView& InView);

	/** The machine the piece was placed on, until its link is chosen. Replicated, never saved: only a suggestion. */
	AFGBuildable* GetSuggestedTarget() const { return SuggestedTarget; }
	void SetSuggestedTarget(AFGBuildable* Building) { SuggestedTarget = Building; }

	/** 1.2: the names around the piece and its machines. */
	const FSlgPieceNames& GetNames() const { return Names; }
	/** Server, like SetView. */
	void SetNames(const FSlgPieceNames& InNames);

	/** Cables tell their two ends; both the server and the clients keep the list. */
	void AddCable(ASatisfactoryLogicCable* Cable);
	void RemoveCable(ASatisfactoryLogicCable* Cable);
	TArray<ASatisfactoryLogicCable*> GetCables() const;

	/** Both sides: the view, the part number or a cable changed. */
	FSimpleMulticastDelegate OnViewChanged;

	/** Server, set by the hologram before BeginPlay: who owns the part this piece is about to make. */
	TWeakObjectPtr<AFGPlayerController> Builder;

	/** Server: the core refused to make the part. */
	bool bPartFailed = false;

	/** Server: when the view was last sent, and when a lever was last flipped (world seconds). */
	double LastRawSeconds = -1.0;
	double LastFlipSeconds = -1.0;

	/**
	 * 1.2, server: the times of a delay, a clock or a pulse in tenths of a second, 0 for any other piece. The core has the
	 * times that count; these are for the day the piece needs a new part, and they travel in a blueprint.
	 */
	UPROPERTY(SaveGame)
	int32 SavedTimeA = 0;
	UPROPERTY(SaveGame)
	int32 SavedTimeB = 0;

protected:
	/** Called by each subclass constructor: names it, says what it is, picks its mesh and hangs the port markers on it. */
	void ConfigureGate(const TCHAR* Title, const TCHAR* Description, ESlgPieceKind InKind, const TCHAR* MeshPath);

private:
	void RegisterWithSubsystem();
	void RefreshLamp();

	UFUNCTION()
	void OnRep_View();

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> PortMarkers;

	/** Shown only while the piece is ON, so the cue does not depend on a material that takes colours. */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Lamp;

	ESlgPieceKind Kind = ESlgPieceKind::None;

	/** The part number in the logic core, 0 until it has been made. Saved with the building. */
	UPROPERTY(SaveGame, ReplicatedUsing = OnRep_View)
	int32 PartId = 0;

	UPROPERTY(ReplicatedUsing = OnRep_View)
	FSlgPieceView View;

	UPROPERTY(ReplicatedUsing = OnRep_View)
	FSlgPieceNames Names;

	UPROPERTY(ReplicatedUsing = OnRep_View)
	TObjectPtr<AFGBuildable> SuggestedTarget = nullptr;

	TArray<TWeakObjectPtr<ASatisfactoryLogicCable>> AttachedCables;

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

