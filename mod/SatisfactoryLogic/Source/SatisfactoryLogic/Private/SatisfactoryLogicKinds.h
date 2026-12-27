// 1.1: what the windows offer for a machine. Only class checks, so the client and the server get the same list without
// asking each other; whether there is something to read right now is a status (ESlgPieceStatus::NoReading), not a reason
// to hide a choice. Every row must be handled by ReadSensor or WriteActuator.

#pragma once

#include "CoreMinimal.h"
#include "SatisfactoryLogicTypes.h"

class AFGBuildable;

/** What the number of a comparison counts. */
enum class ESlgUnit : uint8
{
	/** No number: the reading is on/off or a small position. */
	None,
	Items,
	Percent,
	Hour,
	Count
};

struct FSlgKindRow
{
	/** Only one of the two counts, by the role that was asked for. */
	ESlgSensorSource Source = ESlgSensorSource::Lever;
	ESlgActuatorKind Output = ESlgActuatorKind::PowerSwitch;
	ESlgUnit Unit = ESlgUnit::None;
};

/** The kinds a machine offers, the usual one first; with null, the sensors of the world itself. */
TArray<FSlgKindRow> SlgListKinds(const AFGBuildable* Building, ESlgBindingRole InRole);

namespace SlgKinds
{
	/** True for the sensors that read the world and not a machine. */
	bool IsWorldSource(ESlgSensorSource Source);

	/** The kinds only /logic can make (they need an item, a recipe or a channel name): the windows show them read-only. */
	bool IsCommandOnly(const FSlgLinkSettings& Settings);

	int32 MaxNumber(ESlgUnit Unit);

	/** 1.2: what the number of a source counts. */
	ESlgUnit UnitOf(ESlgSensorSource Source);

	/** 1.2: true for the outputs that need no machine. */
	bool IsWorldOutput(ESlgActuatorKind Output);

	/** 1.2: a sensor of this source can read several machines at once. */
	bool CanCombine(ESlgSensorSource Source);

	/** 1.2: a splitter with no belt on its input, or on none of its outputs. Server only: a client does not know. */
	bool LacksBelts(const AFGBuildable* Building);

	/** A lift splitter's outputs are stacked, so left and right mean nothing on it. */
	bool IsLiftSplitter(const AFGBuildable* Building);

	/** "left side of the belt" for the command replies, which are in English. */
	FString SplitterSideText(const AFGBuildable* Building, int32 Output);

	/** The names of a sign's text fields. */
	TArray<FString> SignFields(const AFGBuildable* Building);
}
