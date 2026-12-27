// 1.1: what the player reads, in Spanish and English (SatisfactoryLogicTextTable.inl). The choice belongs to the
// player's own machine and is kept in a small file there; the server never needs it.

#pragma once

#include "CoreMinimal.h"
#include "SatisfactoryLogicTypes.h"

class AFGBuildable;

enum class ESlgText : uint16
{
#define SLG_TEXT(Id, English, Spanish) Id,
#include "SatisfactoryLogicTextTable.inl"
#undef SLG_TEXT
	Count
};

namespace SlgText
{
	bool IsSpanish();
	/** False until the player has answered the first question. */
	bool IsLanguageChosen();
	void ChooseLanguage(bool bSpanish);

	FText Get(ESlgText Id);
	FString Str(ESlgText Id);
	/** Fills {0} and {1}. */
	FString Fill(ESlgText Id, const FString& First, const FString& Second = FString());

	FText KindName(ESlgPieceKind Kind);
	/** One sentence about what the piece does. */
	FText KindHelp(ESlgPieceKind Kind);
	/** The kind a core part would have as a building, or None. */
	ESlgPieceKind KindOfPart(const FSlgPartInfo& Part);
	FString PartName(const FSlgPartInfo& Part);
	/** The name of an input of a part. */
	FString InputName(ESlgPieceKind Kind, uint8 Pin);

	FString SourceName(ESlgSensorSource Source);
	FString OutputName(ESlgActuatorKind Output);
	/** "items", "%"... of the number behind a sensor. */
	FString UnitName(ESlgSensorSource Source);
	/** "Items inside >= 80", or what an output drives. */
	FString SettingText(const FSlgPartInfo& Part);

	FString StatusSentence(ESlgPieceStatus Status, ESlgPieceKind Kind, uint8 InputMask);
	FString ResultSentence(ESlgResult Result, int64 Detail);
	/** Why a snapshot has no parts, when the logic does not run. */
	FString RunStateSentence(ESlgResult RunState);

	/** The line under the crosshair when a player looks at a piece. */
	FText DescribePiece(ESlgPieceKind Kind, const FSlgPieceView& View, const FSlgPieceNames& Names);
	/** Two or three words over a piece: what it is, its setting, ON or OFF. */
	FString ShortLabel(ESlgPieceKind Kind, const FSlgPieceView& View, const FSlgPieceNames& Names);

	/** 1.2: tenths of a second as "2.5", or "2,5" in Spanish. */
	FString Seconds(int32 Tenths);
	/** 1.2: the name of a part when it has one, and always its number: "Horno 1 #12" or "Sensor #12". */
	FString PartTitle(const FSlgPartInfo& Part);
	/** 1.2: the name of a machine, or the game's name of its kind. */
	FString MachineTitle(const FString& Name, const UClass* BuildingClass);
	FString CombineName(ESlgCombine Combine, bool bNumbers);

	/** The game's own name of a building, in the language of the game. */
	FString BuildingName(const UClass* BuildingClass);
}
