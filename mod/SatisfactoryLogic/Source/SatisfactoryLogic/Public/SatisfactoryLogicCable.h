// 1.1: a placed cable from the output of one logic piece to one input of another. The core wire is the truth; this
// actor shows it, saves which pieces it joins and removes the wire when it is dismantled.

#pragma once

#include "CoreMinimal.h"
#include "TimerManager.h"
#include "Buildables/FGBuildable.h"
#include "FGRecipe.h"
#include "Resources/FGBuildingDescriptor.h"
#include "SatisfactoryLogicTypes.h"
#include "SatisfactoryLogicCable.generated.h"

class AFGPlayerController;
class ASatisfactoryLogicGate;
class UCapsuleComponent;
class UStaticMeshComponent;

UCLASS()
class SATISFACTORYLOGIC_API ASatisfactoryLogicCable : public AFGBuildable
{
	GENERATED_BODY()
public:
	ASatisfactoryLogicCable();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type endPlayReason) override;
	virtual void Dismantle_Implementation() override;
	virtual void GetDismantleRefund_Implementation(TArray<FInventoryStack>& out_refund, bool noBuildCostEnabled) const override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual bool IsUseable_Implementation() const override;

	/** 100 m. */
	static constexpr double MaxLength = 10000.0;

	/**
	 * What both sides can judge without the core: one output, one input, two different pieces, not too far, nothing
	 * inside a blueprint designer. The ends may come in any order.
	 */
	static ESlgResult PrecheckCable(const ASatisfactoryLogicGate* A, uint8 PinA, const ASatisfactoryLogicGate* B, uint8 PinB);

	ASatisfactoryLogicGate* GetFrom() const { return From; }
	ASatisfactoryLogicGate* GetTo() const { return To; }
	uint8 GetToPin() const { return ToPin; }
	bool IsLinked() const { return bLinked; }

	/** Server, before BeginPlay: the output side and the input side of a cable that is being built. */
	void SetEnds(ASatisfactoryLogicGate* InFrom, ASatisfactoryLogicGate* InTo, uint8 InToPin);
	/** Server: the core has (or no longer has) the wire of this cable. */
	void SetLinked(bool bInLinked);

	/** Server: who built it, to give the ore back if the core refuses it. */
	TWeakObjectPtr<AFGPlayerController> Builder;
	/** Server: built in this session and not linked yet. A cable from a save is never thrown away for being refused. */
	bool bJustBuilt = false;
	/** Server: its ore has been given back and the actor is about to go, so dismantling it by hand pays nothing. */
	bool bOreReturned = false;
	/** Server: when an end was first seen missing, or -1. */
	double MissingEndSince = -1.0;

private:
	UFUNCTION()
	void OnRep_Ends();

	/** Tells the two pieces about this cable and listens to the source; safe to call again when an end arrives late. */
	void AttachToEnds();
	void DetachFromEnds();
	void RegisterWithSubsystem();
	void RebuildVisual();

	// These three names are saved: they must never change.
	/** The piece whose output feeds the cable. */
	UPROPERTY(SaveGame, ReplicatedUsing = OnRep_Ends)
	TObjectPtr<ASatisfactoryLogicGate> From = nullptr;

	UPROPERTY(SaveGame, ReplicatedUsing = OnRep_Ends)
	TObjectPtr<ASatisfactoryLogicGate> To = nullptr;

	/** The input number on To. */
	UPROPERTY(SaveGame, ReplicatedUsing = OnRep_Ends)
	uint8 ToPin = 0;

	UPROPERTY(ReplicatedUsing = OnRep_Ends)
	bool bLinked = false;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Tube;

	/** Easier to aim at than the thin tube. */
	UPROPERTY()
	TObjectPtr<UCapsuleComponent> AimShape;

	TWeakObjectPtr<ASatisfactoryLogicGate> AttachedFrom;
	TWeakObjectPtr<ASatisfactoryLogicGate> AttachedTo;
	FDelegateHandle SourceHandle;
	FTimerHandle RetryTimer;
};

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicDescCable : public UFGBuildingDescriptor
{
	GENERATED_BODY()
public:
	USatisfactoryLogicDescCable();
};

/** One piece of Iron Ore, whatever the length. */
UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicRecipeCable : public UFGRecipe
{
	GENERATED_BODY()
public:
	USatisfactoryLogicRecipeCable();
};
