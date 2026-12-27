#include "SatisfactoryLogicText.h"

#include "SatisfactoryLogicKinds.h"
#include "SatisfactoryLogicPieceParts.h"
#include "Buildables/FGBuildable.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include "slg/types.hpp"

namespace SlgTextLocal
{
	struct FEntry
	{
		const TCHAR* English;
		const TCHAR* Spanish;
	};

	const FEntry Table[] = {
#define SLG_TEXT(Id, English, Spanish) { TEXT(English), TEXT(Spanish) },
#include "SatisfactoryLogicTextTable.inl"
#undef SLG_TEXT
	};
	static_assert(UE_ARRAY_COUNT(Table) == static_cast<int32>(ESlgText::Count), "One row per text id");

	enum class EChoice : uint8 { Unknown, None, English, Spanish };
	EChoice Choice = EChoice::Unknown;

	FString ChoiceFile()
	{
		return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("SatisfactoryLogic"), TEXT("language.txt"));
	}

	EChoice LoadChoice()
	{
		if (Choice == EChoice::Unknown)
		{
			FString Saved;
			Choice = EChoice::None;
			if (!IsRunningDedicatedServer() && FFileHelper::LoadFileToString(Saved, *ChoiceFile()))
			{
				Saved.TrimStartAndEndInline();
				Choice = Saved == TEXT("es") ? EChoice::Spanish : (Saved == TEXT("en") ? EChoice::English : EChoice::None);
			}
		}
		return Choice;
	}

	/** "ON" for any signal above 0: the pieces of 1.1 speak of two states only. */
	FString StateName(uint8 Value)
	{
		return SlgText::Str(Value > 0 ? ESlgText::On : ESlgText::Off);
	}
}

bool SlgText::IsLanguageChosen()
{
	return SlgTextLocal::LoadChoice() != SlgTextLocal::EChoice::None;
}

bool SlgText::IsSpanish()
{
	const SlgTextLocal::EChoice Chosen = SlgTextLocal::LoadChoice();
	if (Chosen != SlgTextLocal::EChoice::None)
	{
		return Chosen == SlgTextLocal::EChoice::Spanish;
	}
	return FInternationalization::Get().GetCurrentLanguage()->GetTwoLetterISOLanguageName() == TEXT("es");
}

void SlgText::ChooseLanguage(bool bSpanish)
{
	SlgTextLocal::Choice = bSpanish ? SlgTextLocal::EChoice::Spanish : SlgTextLocal::EChoice::English;
	// Not being able to write it only means being asked again next time.
	FFileHelper::SaveStringToFile(FString(bSpanish ? TEXT("es") : TEXT("en")), *SlgTextLocal::ChoiceFile());
}

FString SlgText::Str(ESlgText Id)
{
	const int32 Index = static_cast<int32>(Id);
	if (Index < 0 || Index >= static_cast<int32>(ESlgText::Count))
	{
		return FString();
	}
	const SlgTextLocal::FEntry& Entry = SlgTextLocal::Table[Index];
	return FString(IsSpanish() ? Entry.Spanish : Entry.English);
}

FText SlgText::Get(ESlgText Id)
{
	return FText::FromString(Str(Id));
}

FString SlgText::Fill(ESlgText Id, const FString& First, const FString& Second)
{
	return Str(Id).Replace(TEXT("{0}"), *First).Replace(TEXT("{1}"), *Second);
}

FText SlgText::KindName(ESlgPieceKind Kind)
{
	switch (Kind)
	{
	case ESlgPieceKind::And: return Get(ESlgText::PieceAnd);
	case ESlgPieceKind::Or: return Get(ESlgText::PieceOr);
	case ESlgPieceKind::Not: return Get(ESlgText::PieceNot);
	case ESlgPieceKind::Xor: return Get(ESlgText::PieceXor);
	case ESlgPieceKind::Nand: return Get(ESlgText::PieceNand);
	case ESlgPieceKind::Nor: return Get(ESlgText::PieceNor);
	case ESlgPieceKind::Latch: return Get(ESlgText::PieceLatch);
	case ESlgPieceKind::Toggle: return Get(ESlgText::PieceToggle);
	case ESlgPieceKind::Sensor: return Get(ESlgText::PieceSensor);
	case ESlgPieceKind::Output: return Get(ESlgText::PieceOutput);
	case ESlgPieceKind::Lever: return Get(ESlgText::PieceLever);
	case ESlgPieceKind::Delay: return Get(ESlgText::PieceDelay);
	case ESlgPieceKind::Clock: return Get(ESlgText::PieceClock);
	case ESlgPieceKind::Pulse: return Get(ESlgText::PiecePulse);
	case ESlgPieceKind::None: break;
	}
	return FText::GetEmpty();
}

FText SlgText::KindHelp(ESlgPieceKind Kind)
{
	switch (Kind)
	{
	case ESlgPieceKind::And: return Get(ESlgText::HelpAnd);
	case ESlgPieceKind::Or: return Get(ESlgText::HelpOr);
	case ESlgPieceKind::Not: return Get(ESlgText::HelpNot);
	case ESlgPieceKind::Xor: return Get(ESlgText::HelpXor);
	case ESlgPieceKind::Nand: return Get(ESlgText::HelpNand);
	case ESlgPieceKind::Nor: return Get(ESlgText::HelpNor);
	case ESlgPieceKind::Latch: return Get(ESlgText::HelpLatch);
	case ESlgPieceKind::Toggle: return Get(ESlgText::HelpToggle);
	case ESlgPieceKind::Sensor: return Get(ESlgText::HelpSensor);
	case ESlgPieceKind::Output: return Get(ESlgText::HelpOutput);
	case ESlgPieceKind::Lever: return Get(ESlgText::HelpLever);
	case ESlgPieceKind::Delay: return Get(ESlgText::HelpDelay);
	case ESlgPieceKind::Clock: return Get(ESlgText::HelpClock);
	case ESlgPieceKind::Pulse: return Get(ESlgText::HelpPulse);
	case ESlgPieceKind::None: break;
	}
	return FText::GetEmpty();
}

ESlgPieceKind SlgText::KindOfPart(const FSlgPartInfo& Part)
{
	switch (static_cast<slg::Kind>(Part.CoreKind))
	{
	case slg::Kind::Const: return ESlgPieceKind::Lever;
	case slg::Kind::Sensor: return ESlgPieceKind::Sensor;
	case slg::Kind::Actuator: return ESlgPieceKind::Output;
	case slg::Kind::Latch: return ESlgPieceKind::Latch;
	case slg::Kind::Toggle: return ESlgPieceKind::Toggle;
	case slg::Kind::Delay: return ESlgPieceKind::Delay;
	case slg::Kind::Clock: return ESlgPieceKind::Clock;
	case slg::Kind::Pulse: return ESlgPieceKind::Pulse;
	case slg::Kind::Gate:
		if (Part.P0 == 0)
		{
			return Part.P1 == 0 ? ESlgPieceKind::And : ESlgPieceKind::Nand;
		}
		if (Part.P0 == 1)
		{
			if (Part.P1 == 0)
			{
				return ESlgPieceKind::Or;
			}
			return Part.P2 == 1 ? ESlgPieceKind::Not : ESlgPieceKind::Nor;
		}
		return Part.P1 == 0 ? ESlgPieceKind::Xor : ESlgPieceKind::None; // XNOR has no building
	default:
		return ESlgPieceKind::None;
	}
}

FString SlgText::PartName(const FSlgPartInfo& Part)
{
	const ESlgPieceKind Kind = KindOfPart(Part);
	if (Kind != ESlgPieceKind::None)
	{
		return KindName(Kind).ToString();
	}
	switch (static_cast<slg::Kind>(Part.CoreKind))
	{
	case slg::Kind::Gate: return TEXT("XNOR");
	case slg::Kind::Compare: return Str(ESlgText::PartCompare);
	case slg::Kind::Edge: return Str(ESlgText::PartEdge);
	case slg::Kind::Counter: return Str(ESlgText::PartCounter);
	case slg::Kind::Random: return Str(ESlgText::PartRandom);
	case slg::Kind::DLatch: return Str(ESlgText::PartDLatch);
	case slg::Kind::Bit: return Str(ESlgText::PartBit);
	default: return Str(ESlgText::PartGate);
	}
}

FString SlgText::InputName(ESlgPieceKind Kind, uint8 Pin)
{
	for (const FSlgPortDef& Port : SlgPieceParts::PortsOf(Kind))
	{
		if (!Port.bOutput && Port.Pin == Pin)
		{
			return Str(static_cast<ESlgText>(Port.LabelId));
		}
	}
	return Fill(ESlgText::PortInputN, FString::FromInt(static_cast<int32>(Pin) + 1));
}

FString SlgText::SourceName(ESlgSensorSource Source)
{
	switch (Source)
	{
	case ESlgSensorSource::Lever: return Str(ESlgText::SourceLever);
	case ESlgSensorSource::PowerSide0: return Str(ESlgText::SourcePower0);
	case ESlgSensorSource::PowerSide1: return Str(ESlgText::SourcePower1);
	case ESlgSensorSource::FillInput: return Str(ESlgText::SourceFillInput);
	case ESlgSensorSource::FillOutput: return Str(ESlgText::SourceFillOutput);
	case ESlgSensorSource::Fluid: return Str(ESlgText::SourceFluid);
	case ESlgSensorSource::Running: return Str(ESlgText::SourceRunning);
	case ESlgSensorSource::Battery: return Str(ESlgText::SourceBattery);
	case ESlgSensorSource::Fuse: return Str(ESlgText::SourceFuse);
	case ESlgSensorSource::Load: return Str(ESlgText::SourceLoad);
	case ESlgSensorSource::Flow: return Str(ESlgText::SourceFlow);
	case ESlgSensorSource::Day: return Str(ESlgText::SourceDay);
	case ESlgSensorSource::Hour: return Str(ESlgText::SourceHour);
	case ESlgSensorSource::Docked: return Str(ESlgText::SourceDocked);
	case ESlgSensorSource::Transfer: return Str(ESlgText::SourceTransfer);
	case ESlgSensorSource::RailSignal: return Str(ESlgText::SourceRailSignal);
	case ESlgSensorSource::RailSwitch: return Str(ESlgText::SourceRailSwitch);
	case ESlgSensorSource::Depot: return Str(ESlgText::SourceDepot);
	case ESlgSensorSource::Sink: return Str(ESlgText::SourceSink);
	case ESlgSensorSource::Coupons: return Str(ESlgText::SourceCoupons);
	case ESlgSensorSource::Phase: return Str(ESlgText::SourcePhase);
	case ESlgSensorSource::Players: return Str(ESlgText::SourcePlayers);
	case ESlgSensorSource::Elevator: return Str(ESlgText::SourceElevator);
	case ESlgSensorSource::Door: return Str(ESlgText::SourceDoor);
	case ESlgSensorSource::Nuclear: return Str(ESlgText::SourceNuclear);
	case ESlgSensorSource::Recipe: return Str(ESlgText::SourceRecipe);
	case ESlgSensorSource::ChannelRx: return Str(ESlgText::SourceChannel);
	}
	return FString();
}

FString SlgText::OutputName(ESlgActuatorKind Output)
{
	switch (Output)
	{
	case ESlgActuatorKind::PowerSwitch: return Str(ESlgText::OutputPowerSwitch);
	case ESlgActuatorKind::Standby: return Str(ESlgText::OutputStandby);
	case ESlgActuatorKind::Splitter: return Str(ESlgText::OutputSplitter);
	case ESlgActuatorKind::Light: return Str(ESlgText::OutputLight);
	case ESlgActuatorKind::FuseReset: return Str(ESlgText::OutputFuse);
	case ESlgActuatorKind::Valve: return Str(ESlgText::OutputValve);
	case ESlgActuatorKind::Sign: return Str(ESlgText::OutputSign);
	case ESlgActuatorKind::LoadMode: return Str(ESlgText::OutputLoadMode);
	case ESlgActuatorKind::RailSwitch: return Str(ESlgText::OutputRailSwitch);
	case ESlgActuatorKind::ElevatorCall: return Str(ESlgText::OutputElevator);
	case ESlgActuatorKind::Door: return Str(ESlgText::OutputDoor);
	case ESlgActuatorKind::Recipe: return Str(ESlgText::OutputRecipe);
	case ESlgActuatorKind::ChannelTx: return Str(ESlgText::OutputChannel);
	case ESlgActuatorKind::Message: return Str(ESlgText::OutputMessage);
	}
	return FString();
}

FString SlgText::UnitName(ESlgSensorSource Source)
{
	switch (Source)
	{
	case ESlgSensorSource::FillInput:
	case ESlgSensorSource::FillOutput:
	case ESlgSensorSource::Depot: return Str(ESlgText::UnitItems);
	case ESlgSensorSource::Battery:
	case ESlgSensorSource::Load:
	case ESlgSensorSource::Flow:
	case ESlgSensorSource::Fluid:
	case ESlgSensorSource::Sink: return Str(ESlgText::UnitPercent);
	case ESlgSensorSource::Hour: return Str(ESlgText::UnitHour);
	default: return Str(ESlgText::UnitCount);
	}
}

/** "80 or more items": words, because signs like >= mean nothing to a beginner. */
static FString LimitWords(ESlgSensorSource Source, int32 Threshold, bool bBelow, bool bExact, int32 OffThreshold)
{
	const auto Number = [Source](int32 Amount)
	{
		return FString::Printf(TEXT("%d %s"), Amount, *SlgText::UnitName(Source)).TrimEnd();
	};
	if (bExact)
	{
		return SlgText::Fill(ESlgText::ModeExactly, Number(Threshold));
	}
	FString Words = SlgText::Fill(bBelow ? ESlgText::ModeBelow : ESlgText::ModeAtLeast, Number(Threshold));
	if (OffThreshold >= 0)
	{
		Words += TEXT(", ") + SlgText::Fill(bBelow ? ESlgText::ModeOffFrom : ESlgText::ModeOffBelow, Number(OffThreshold));
	}
	return Words;
}

FString SlgText::Seconds(int32 Tenths)
{
	return Tenths % 10 == 0 ? FString::FromInt(Tenths / 10)
		: FString::Printf(TEXT("%d%s%d"), Tenths / 10, IsSpanish() ? TEXT(",") : TEXT("."), Tenths % 10);
}

/** " 2 s", " 1 s / 3 s" for a clock, or empty for any other piece. */
static FString TimeWords(ESlgPieceKind Kind, int32 TimeA, int32 TimeB)
{
	if (TimeA <= 0 || (Kind != ESlgPieceKind::Delay && Kind != ESlgPieceKind::Pulse && Kind != ESlgPieceKind::Clock))
	{
		return FString();
	}
	const FString First = SlgText::Seconds(TimeA) + TEXT(" s");
	return Kind != ESlgPieceKind::Clock ? First
		: FString::Printf(TEXT("ON %s, OFF %s s"), *First, *SlgText::Seconds(TimeB));
}

FString SlgText::PartTitle(const FSlgPartInfo& Part)
{
	return FString::Printf(TEXT("%s #%lld"), Part.Name.IsEmpty() ? *PartName(Part) : *Part.Name, Part.Id);
}

FString SlgText::MachineTitle(const FString& Name, const UClass* BuildingClass)
{
	return Name.IsEmpty() ? BuildingName(BuildingClass) : Name;
}

FString SlgText::CombineName(ESlgCombine Combine, bool bNumbers)
{
	switch (Combine)
	{
	case ESlgCombine::Lowest: return Str(bNumbers ? ESlgText::CombineLowest : ESlgText::CombineAll);
	case ESlgCombine::Highest: return Str(bNumbers ? ESlgText::CombineHighest : ESlgText::CombineAny);
	case ESlgCombine::Total: return Str(ESlgText::CombineTotal);
	}
	return FString();
}

FString SlgText::SettingText(const FSlgPartInfo& Part)
{
	if (!Part.bHasLink)
	{
		const ESlgPieceKind Kind = KindOfPart(Part);
		return Kind == ESlgPieceKind::Clock ? TimeWords(Kind, Part.P1, Part.P0 - Part.P1) : TimeWords(Kind, Part.P0, 0);
	}
	if (Part.Link.Role == ESlgBindingRole::Actuator)
	{
		return Part.Link.Output == ESlgActuatorKind::Message
			? Str(ESlgText::MessageText) + TEXT(": ") + Part.Link.MessageText : OutputName(Part.Link.Output);
	}
	FString Setting = SourceName(Part.Link.Source);
	if (Part.Link.Threshold >= 0)
	{
		Setting += TEXT(", ") + LimitWords(Part.Link.Source, Part.Link.Threshold, Part.Link.bBelow, Part.Link.bExact,
			Part.Link.OffThreshold);
	}
	if (Part.MoreMachines.Num() > 0)
	{
		Setting += TEXT(", ") + Fill(ESlgText::MachineCount, FString::FromInt(Part.MoreMachines.Num() + 1)) + TEXT(": ")
			+ CombineName(Part.Link.Combine, SlgKinds::UnitOf(Part.Link.Source) != ESlgUnit::None);
	}
	return Setting.TrimEnd();
}

FString SlgText::StatusSentence(ESlgPieceStatus Status, ESlgPieceKind Kind, uint8 InputMask)
{
	switch (Status)
	{
	case ESlgPieceStatus::Starting: return Str(ESlgText::StatusStarting);
	case ESlgPieceStatus::Ok: return Str(ESlgText::StatusOk);
	case ESlgPieceStatus::NoTarget: return Str(ESlgText::StatusNoTarget);
	case ESlgPieceStatus::TargetGone: return Str(ESlgText::StatusTargetGone);
	case ESlgPieceStatus::NoReading: return Str(ESlgText::StatusNoReading);
	case ESlgPieceStatus::InputMissing:
	{
		TArray<FString> Missing;
		for (const FSlgPortDef& Port : SlgPieceParts::PortsOf(Kind))
		{
			if (!Port.bOutput && (InputMask & (1u << Port.Pin)) == 0)
			{
				Missing.Add(Str(static_cast<ESlgText>(Port.LabelId)));
			}
		}
		return Fill(ESlgText::StatusInputMissing, Missing.Num() > 0 ? FString::Join(Missing, TEXT(", ")) : Str(ESlgText::PortInput));
	}
	case ESlgPieceStatus::NoNormalRule: return Str(ESlgText::StatusNoNormalRule);
	case ESlgPieceStatus::PartFailed: return Str(ESlgText::StatusPartFailed);
	case ESlgPieceStatus::Frozen: return Str(ESlgText::StatusFrozen);
	case ESlgPieceStatus::NoBelt: return Str(ESlgText::StatusNoBelt);
	case ESlgPieceStatus::SomeGone: return Str(ESlgText::StatusSomeGone);
	}
	return FString();
}

FString SlgText::RunStateSentence(ESlgResult RunState)
{
	return RunState == ESlgResult::Frozen ? Str(ESlgText::StatusFrozen) : ResultSentence(RunState, 0);
}

FString SlgText::ResultSentence(ESlgResult Result, int64 Detail)
{
	const FString Number = FString::Printf(TEXT("%lld"), Detail);
	switch (Result)
	{
	case ESlgResult::Ok: return Detail > 0 ? Fill(ESlgText::ResultOkShared, Number) : Str(ESlgText::ResultOk);
	case ESlgResult::NotRunning: return Str(ESlgText::ResultNotRunning);
	case ESlgResult::Frozen: return Str(ESlgText::ResultFrozen);
	case ESlgResult::NoPermission: return Str(ESlgText::ResultNoPermission);
	case ESlgResult::NotYours: return Str(ESlgText::ResultNotYours);
	case ESlgResult::UnknownPart: return Str(ESlgText::ResultUnknownPart);
	case ESlgResult::BadPin: return Str(ESlgText::ResultBadPin);
	case ESlgResult::NotOutputToInput: return Str(ESlgText::ResultNotOutputToInput);
	case ESlgResult::InputTaken: return Str(ESlgText::ResultInputTaken);
	case ESlgResult::SamePart: return Str(ESlgText::ResultSamePart);
	case ESlgResult::TooFar: return Str(ESlgText::ResultTooFar);
	case ESlgResult::InBlueprintDesigner: return Str(ESlgText::ResultInBlueprintDesigner);
	case ESlgResult::CannotAfford: return Str(ESlgText::ResultCannotAfford);
	case ESlgResult::BadTarget: return Str(ESlgText::ResultBadTarget);
	case ESlgResult::WrongKind: return Str(ESlgText::ResultWrongKind);
	case ESlgResult::BadNumber: return Str(ESlgText::ResultBadNumber);
	case ESlgResult::TargetBusy: return Fill(ESlgText::ResultTargetBusy, Number);
	case ESlgResult::NoNormalRule: return Str(ESlgText::ResultNoNormalRule);
	case ESlgResult::RateLimited: return Str(ESlgText::ResultRateLimited);
	case ESlgResult::StaleView: return Str(ESlgText::ResultStaleView);
	case ESlgResult::NameTaken: return Str(ESlgText::ResultNameTaken);
	case ESlgResult::BadName: return Str(ESlgText::ResultBadName);
	case ESlgResult::TooMany: return Str(ESlgText::ResultTooMany);
	case ESlgResult::NameTooLong: return Str(ESlgText::ResultNameTooLong);
	case ESlgResult::NotWired: return Str(ESlgText::ResultNotWired);
	case ESlgResult::Refused: break;
	}
	// Also what a newer server answers and this client has no words for.
	return Fill(ESlgText::ResultRefused, FString::FromInt(static_cast<int32>(Result)));
}

FString SlgText::ShortLabel(ESlgPieceKind Kind, const FSlgPieceView& View, const FSlgPieceNames& Names)
{
	const bool bLinked = View.Status != ESlgPieceStatus::NoTarget && View.Status != ESlgPieceStatus::Starting;
	FString Label = KindName(Kind).ToString();
	if (!Names.Name.IsEmpty())
	{
		Label = Names.Name + TEXT(" - ") + Label;
	}
	if (const FString Times = TimeWords(Kind, View.TimeA, View.TimeB); !Times.IsEmpty())
	{
		Label += TEXT(" ") + Times;
	}
	if (!Names.TargetName.IsEmpty())
	{
		Label += TEXT(" [") + Names.TargetName + TEXT("]");
	}
	else if (View.Machines > 1)
	{
		Label += TEXT(" [") + Fill(ESlgText::MachineCount, FString::FromInt(View.Machines)) + TEXT("]");
	}
	if (Kind == ESlgPieceKind::Sensor && bLinked)
	{
		// The live number usually tells apart two sensors with the same setting on two machines.
		if (View.Raw >= 0)
		{
			Label += FString::Printf(TEXT(" %d %s"), View.Raw, *UnitName(View.Source)).TrimEnd();
		}
		// A count of items explains itself; a percentage could be a battery, a tank, a pipe...
		const bool bItems = View.Source == ESlgSensorSource::FillInput || View.Source == ESlgSensorSource::FillOutput;
		FString Setting = View.Threshold >= 0 && bItems ? FString() : SourceName(View.Source);
		if (View.Threshold >= 0)
		{
			Setting += (Setting.IsEmpty() ? TEXT("") : TEXT(", ")) + LimitWords(View.Source, View.Threshold, View.bBelow,
				View.bExact, View.OffThreshold);
		}
		Label += TEXT(" (") + Setting + TEXT(")");
	}
	if (View.bTesting)
	{
		Label += TEXT(" (") + Str(ESlgText::Trying) + TEXT(")");
	}
	return FString::Printf(TEXT("%s: %s"), *Label, *SlgTextLocal::StateName(View.Value));
}

FText SlgText::DescribePiece(ESlgPieceKind Kind, const FSlgPieceView& View, const FSlgPieceNames& Names)
{
	FString Line = ShortLabel(Kind, View, Names);
	if (View.Raw >= 0 && Kind != ESlgPieceKind::Sensor)
	{
		Line += FString::Printf(TEXT(" (%d %s"), View.Raw, *UnitName(View.Source)).TrimEnd() + TEXT(")");
	}
	if (View.Status != ESlgPieceStatus::Ok)
	{
		Line += TEXT("\n") + StatusSentence(View.Status, Kind, View.InputMask);
	}
	return FText::FromString(Line);
}

FString SlgText::BuildingName(const UClass* BuildingClass)
{
	const AFGBuildable* Defaults = BuildingClass != nullptr ? Cast<AFGBuildable>(BuildingClass->GetDefaultObject()) : nullptr;
	return Defaults != nullptr ? Defaults->mDisplayName.ToString() : FString();
}
