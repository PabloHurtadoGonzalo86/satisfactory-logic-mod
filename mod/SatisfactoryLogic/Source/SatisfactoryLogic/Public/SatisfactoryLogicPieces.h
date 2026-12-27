// 1.1: the pieces that touch the world. A Sensor reads a machine, an Output drives one and a Lever is flipped by hand.
// They are gates to the rest of the mod: same base class, same saved part number, same ports and cables.

#pragma once

#include "CoreMinimal.h"
#include "SatisfactoryLogicBuildables.h"
#include "SatisfactoryLogicPieces.generated.h"

/** Reads one machine or the world itself; one output. */
UCLASS()
class SATISFACTORYLOGIC_API ASatisfactoryLogicSensor : public ASatisfactoryLogicGate
{
	GENERATED_BODY()
public:
	ASatisfactoryLogicSensor();
};

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicDescSensor : public UFGBuildingDescriptor
{
	GENERATED_BODY()
public:
	USatisfactoryLogicDescSensor();
};

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicRecipeSensor : public UFGRecipe
{
	GENERATED_BODY()
public:
	USatisfactoryLogicRecipeSensor();
};

/** Drives one machine; one input. */
UCLASS()
class SATISFACTORYLOGIC_API ASatisfactoryLogicOutput : public ASatisfactoryLogicGate
{
	GENERATED_BODY()
public:
	ASatisfactoryLogicOutput();
};

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicDescOutput : public UFGBuildingDescriptor
{
	GENERATED_BODY()
public:
	USatisfactoryLogicDescOutput();
};

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicRecipeOutput : public UFGRecipe
{
	GENERATED_BODY()
public:
	USatisfactoryLogicRecipeOutput();
};

/** ON or OFF by hand, with the use key; one output. */
UCLASS()
class SATISFACTORYLOGIC_API ASatisfactoryLogicLever : public ASatisfactoryLogicGate
{
	GENERATED_BODY()
public:
	ASatisfactoryLogicLever();

	virtual void OnUse_Implementation(class AFGCharacterPlayer* byCharacter, const FUseState& state) override;
};

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicDescLever : public UFGBuildingDescriptor
{
	GENERATED_BODY()
public:
	USatisfactoryLogicDescLever();
};

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicRecipeLever : public UFGRecipe
{
	GENERATED_BODY()
public:
	USatisfactoryLogicRecipeLever();
};

/** 1.2: its output follows its input, some seconds later. */
UCLASS()
class SATISFACTORYLOGIC_API ASatisfactoryLogicDelay : public ASatisfactoryLogicGate
{
	GENERATED_BODY()
public:
	ASatisfactoryLogicDelay();
};

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicDescDelay : public UFGBuildingDescriptor
{
	GENERATED_BODY()
public:
	USatisfactoryLogicDescDelay();
};

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicRecipeDelay : public UFGRecipe
{
	GENERATED_BODY()
public:
	USatisfactoryLogicRecipeDelay();
};

/** 1.2: ON and OFF by itself, over and over; no input. */
UCLASS()
class SATISFACTORYLOGIC_API ASatisfactoryLogicClock : public ASatisfactoryLogicGate
{
	GENERATED_BODY()
public:
	ASatisfactoryLogicClock();
};

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicDescClock : public UFGBuildingDescriptor
{
	GENERATED_BODY()
public:
	USatisfactoryLogicDescClock();
};

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicRecipeClock : public UFGRecipe
{
	GENERATED_BODY()
public:
	USatisfactoryLogicRecipeClock();
};

/** 1.2: ON for some seconds each time its input turns ON. */
UCLASS()
class SATISFACTORYLOGIC_API ASatisfactoryLogicPulse : public ASatisfactoryLogicGate
{
	GENERATED_BODY()
public:
	ASatisfactoryLogicPulse();
};

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicDescPulse : public UFGBuildingDescriptor
{
	GENERATED_BODY()
public:
	USatisfactoryLogicDescPulse();
};

UCLASS()
class SATISFACTORYLOGIC_API USatisfactoryLogicRecipePulse : public UFGRecipe
{
	GENERATED_BODY()
public:
	USatisfactoryLogicRecipePulse();
};
