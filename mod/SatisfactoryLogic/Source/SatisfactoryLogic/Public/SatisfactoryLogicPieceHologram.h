// 1.1: the build gun preview of a logic piece. Pointing a sensor or an output at a machine snaps it onto the machine
// and remembers which one it was, so the new piece already knows what it is for.

#pragma once

#include "CoreMinimal.h"
#include "FGConstructDisqualifier.h"
#include "Hologram/FGFactoryHologram.h"
#include "SatisfactoryLogicTypes.h"
#include "SatisfactoryLogicPieceHologram.generated.h"

class AFGBuildable;
class AFGPlayerController;

/** The server allows only admins to change logic, and this player is not one. */
UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicCDNoPermission : public UFGConstructDisqualifier
{
	GENERATED_BODY()
public:
	USatisfactoryLogicCDNoPermission();
};

UCLASS()
class SATISFACTORYLOGIC_API ASatisfactoryLogicPieceHologram : public AFGFactoryHologram
{
	GENERATED_BODY()
public:
	virtual bool TrySnapToActor(const FHitResult& hitResult) override;
	virtual void ConfigureActor(class AFGBuildable* inBuildable) const override;

	/**
	 * Server: the player who holds the build gun of a hologram. Taken from the owner of the hologram, not from what the
	 * client wrote in the construct message; null when there is none.
	 */
	static AFGPlayerController* BuilderOf(const AFGHologram* Hologram);

protected:
	virtual void CheckValidPlacement() override;
	virtual void CheckValidFloor() override;
	virtual bool IsValidHitActor(AActor* hitActor) const override;

private:
	/** False for the pieces that touch no machine (gates and levers). */
	bool WantsMachine(ESlgBindingRole& OutRole) const;
	bool IsMachineForThis(const AActor* Candidate) const;

	/** The machine the piece is being put on. Travels in the construct message. */
	UPROPERTY(CustomSerialization)
	TObjectPtr<AFGBuildable> SnapTarget = nullptr;
};
