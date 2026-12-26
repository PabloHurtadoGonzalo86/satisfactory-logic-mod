// 1.1: the cable tool. The first click takes a port of one piece, the second a port of the opposite direction on
// another. The right mouse button drops the first port again.

#pragma once

#include "CoreMinimal.h"
#include "FGConstructDisqualifier.h"
#include "Hologram/FGBuildableHologram.h"
#include "SatisfactoryLogicTypes.h"
#include "SatisfactoryLogicCableHologram.generated.h"

class ASatisfactoryLogicGate;
class UStaticMeshComponent;

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicCDPortPair : public UFGConstructDisqualifier
{
	GENERATED_BODY()
public:
	USatisfactoryLogicCDPortPair();
};

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicCDBlueprintCable : public UFGConstructDisqualifier
{
	GENERATED_BODY()
public:
	USatisfactoryLogicCDBlueprintCable();
};

UCLASS()
class SATISFACTORYLOGIC_API ASatisfactoryLogicCableHologram : public AFGBuildableHologram
{
	GENERATED_BODY()
public:
	ASatisfactoryLogicCableHologram();

	virtual void BeginPlay() override;
	virtual bool TrySnapToActor(const FHitResult& hitResult) override;
	virtual void SetHologramLocationAndRotation(const FHitResult& hitResult) override;
	virtual void OnInvalidHitResult() override;
	virtual bool DoMultiStepPlacement(bool isInputFromARelease) override;
	virtual bool HandleReset() override;
	virtual bool ShouldSetupPendingConstructionHologram() const override { return false; }
	virtual void ConfigureActor(class AFGBuildable* inBuildable) const override;

	/** The cable tool in this player's hands, or null. */
	static ASatisfactoryLogicCableHologram* GetLocal();
	/** What the label beside the crosshair says. */
	FText GetHintText() const;

protected:
	virtual void CheckValidPlacement() override;
	virtual void CheckClearance() override;

private:
	static constexpr uint8 NoPin = 0xFE;

	void ClearHover();
	void UpdatePreview(const FVector& FreeEnd);

	// Never put a pointer to another hologram here: the game treats that as fatal when it writes the message.
	UPROPERTY(CustomSerialization)
	TObjectPtr<ASatisfactoryLogicGate> PieceA = nullptr;

	UPROPERTY(CustomSerialization)
	TObjectPtr<ASatisfactoryLogicGate> PieceB = nullptr;

	UPROPERTY(CustomSerialization)
	uint8 PinA = NoPin;

	UPROPERTY(CustomSerialization)
	uint8 PinB = NoPin;

	/** Local only: 0 choosing the first port, 1 the second. */
	int32 Step = 0;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> PreviewTube;
};
