#include "SatisfactoryLogicKinds.h"

#include "SatisfactoryLogicInternal.h"
#include "Buildables/FGBuildable.h"
#include "Buildables/FGBuildableCircuitSwitch.h"
#include "Buildables/FGBuildableDockingStation.h"
#include "Buildables/FGBuildableDroneStation.h"
#include "Buildables/FGBuildableElevator.h"
#include "Buildables/FGBuildableFactory.h"
#include "Buildables/FGBuildableGenerator.h"
#include "Buildables/FGBuildableGeneratorFuel.h"
#include "Buildables/FGBuildableGeneratorNuclear.h"
#include "Buildables/FGBuildableLightSource.h"
#include "Buildables/FGBuildableLightsControlPanel.h"
#include "Buildables/FGBuildableManufacturer.h"
#include "Buildables/FGBuildablePipeReservoir.h"
#include "Buildables/FGBuildablePipelinePump.h"
#include "Buildables/FGBuildablePowerPole.h"
#include "Buildables/FGBuildablePowerStorage.h"
#include "Buildables/FGBuildableRailroadSignal.h"
#include "Buildables/FGBuildableRailroadSwitchControl.h"
#include "Buildables/FGBuildableResourceExtractorBase.h"
#include "Buildables/FGBuildableSplitterSmart.h"
#include "Buildables/FGBuildableStorage.h"
#include "Buildables/FGBuildableTrainPlatform.h"
#include "Buildables/FGBuildableTrainPlatformCargo.h"
#include "Buildables/FGBuildableWidgetSign.h"
#include "FGBuildableDoor.h"
#include "FGFactoryConnectionComponent.h"
#include "FGSignTypes.h"

namespace SlgKindsLocal
{
	void AddSensor(TArray<FSlgKindRow>& Rows, ESlgSensorSource Source, ESlgUnit Unit = ESlgUnit::None)
	{
		FSlgKindRow Row;
		Row.Source = Source;
		Row.Unit = Unit;
		Rows.Add(Row);
	}

	void AddOutput(TArray<FSlgKindRow>& Rows, ESlgActuatorKind Output)
	{
		FSlgKindRow Row;
		Row.Output = Output;
		Rows.Add(Row);
	}

	/** By class: a machine that can hang on a power circuit, connected or not. */
	bool MayHavePower(const AFGBuildable* Building)
	{
		return Building->IsA<AFGBuildablePowerPole>() || Building->IsA<AFGBuildablePowerStorage>()
			|| SlgInternal::HasStandby(Building) || SlgInternal::IsDockSite(Building);
	}

	void ListWorld(TArray<FSlgKindRow>& Rows)
	{
		AddSensor(Rows, ESlgSensorSource::Day);
		AddSensor(Rows, ESlgSensorSource::Hour, ESlgUnit::Hour);
		AddSensor(Rows, ESlgSensorSource::Sink, ESlgUnit::Percent);
		AddSensor(Rows, ESlgSensorSource::Coupons, ESlgUnit::Count);
		AddSensor(Rows, ESlgSensorSource::Phase);
		AddSensor(Rows, ESlgSensorSource::Players, ESlgUnit::Count);
	}

	void ListSensors(const AFGBuildable* Building, TArray<FSlgKindRow>& Rows)
	{
		const bool bManufacturer = Building->IsA<AFGBuildableManufacturer>();
		if (bManufacturer)
		{
			AddSensor(Rows, ESlgSensorSource::Running);
		}
		// The same classes PickInventory knows.
		if (Building->IsA<AFGBuildableGeneratorFuel>() || bManufacturer || Building->IsA<AFGBuildableStorage>()
			|| SlgInternal::HasTransfer(Building))
		{
			AddSensor(Rows, ESlgSensorSource::FillInput, ESlgUnit::Items);
		}
		if (Building->IsA<AFGBuildableGeneratorNuclear>() || bManufacturer
			|| Building->IsA<AFGBuildableResourceExtractorBase>() || Building->IsA<AFGBuildableDroneStation>())
		{
			AddSensor(Rows, ESlgSensorSource::FillOutput, ESlgUnit::Items);
		}
		if (Building->IsA<AFGBuildablePipeReservoir>())
		{
			AddSensor(Rows, ESlgSensorSource::Fluid, ESlgUnit::Percent);
		}
		if (Building->IsA<AFGBuildableCircuitSwitch>())
		{
			AddSensor(Rows, ESlgSensorSource::Lever);
			AddSensor(Rows, ESlgSensorSource::PowerSide0);
			AddSensor(Rows, ESlgSensorSource::PowerSide1);
		}
		if (SlgInternal::IsDockSite(Building))
		{
			AddSensor(Rows, ESlgSensorSource::Docked);
		}
		if (SlgInternal::HasTransfer(Building))
		{
			AddSensor(Rows, ESlgSensorSource::Transfer);
		}
		if (Building->IsA<AFGBuildableRailroadSignal>())
		{
			AddSensor(Rows, ESlgSensorSource::RailSignal);
		}
		if (Building->IsA<AFGBuildableRailroadSwitchControl>())
		{
			AddSensor(Rows, ESlgSensorSource::RailSwitch);
		}
		if (Building->IsA<AFGBuildableDoor>())
		{
			AddSensor(Rows, ESlgSensorSource::Door);
		}
		if (Building->IsA<AFGBuildableElevator>())
		{
			AddSensor(Rows, ESlgSensorSource::Elevator);
		}
		if (Building->IsA<AFGBuildablePipelinePump>())
		{
			AddSensor(Rows, ESlgSensorSource::Flow, ESlgUnit::Percent);
		}
		if (!bManufacturer && Building->IsA<AFGBuildableFactory>() && !Building->IsA<AFGBuildableStorage>()
			&& !Building->IsA<AFGBuildablePipeReservoir>())
		{
			AddSensor(Rows, ESlgSensorSource::Running);
		}
		if (MayHavePower(Building))
		{
			AddSensor(Rows, ESlgSensorSource::Battery, ESlgUnit::Percent);
			AddSensor(Rows, ESlgSensorSource::Load, ESlgUnit::Percent);
			AddSensor(Rows, ESlgSensorSource::Fuse);
		}
		if (Building->IsA<AFGBuildableGeneratorNuclear>())
		{
			AddSensor(Rows, ESlgSensorSource::Nuclear);
		}
	}

	void ListOutputs(const AFGBuildable* Building, TArray<FSlgKindRow>& Rows)
	{
		if (Building->IsA<AFGBuildableSplitterSmart>())
		{
			AddOutput(Rows, ESlgActuatorKind::Splitter);
		}
		if (Building->IsA<AFGBuildableCircuitSwitch>())
		{
			AddOutput(Rows, ESlgActuatorKind::PowerSwitch);
		}
		if (Building->IsA<AFGBuildableLightSource>() || Building->IsA<AFGBuildableLightsControlPanel>())
		{
			AddOutput(Rows, ESlgActuatorKind::Light);
		}
		if (SlgInternal::HasStandby(Building))
		{
			AddOutput(Rows, ESlgActuatorKind::Standby);
		}
		if (Building->IsA<AFGBuildablePipelinePump>())
		{
			AddOutput(Rows, ESlgActuatorKind::Valve);
		}
		if (Building->IsA<AFGBuildableDoor>())
		{
			AddOutput(Rows, ESlgActuatorKind::Door);
		}
		if (Building->IsA<AFGBuildableElevator>())
		{
			AddOutput(Rows, ESlgActuatorKind::ElevatorCall);
		}
		if (Building->IsA<AFGBuildableWidgetSign>())
		{
			AddOutput(Rows, ESlgActuatorKind::Sign);
		}
		if (SlgInternal::HasLoadMode(Building))
		{
			AddOutput(Rows, ESlgActuatorKind::LoadMode);
		}
		if (Building->IsA<AFGBuildableRailroadSwitchControl>())
		{
			AddOutput(Rows, ESlgActuatorKind::RailSwitch);
		}
		if (MayHavePower(Building))
		{
			AddOutput(Rows, ESlgActuatorKind::FuseReset);
		}
	}
}

TArray<FSlgKindRow> SlgListKinds(const AFGBuildable* Building, ESlgBindingRole InRole)
{
	TArray<FSlgKindRow> Rows;
	if (!IsValid(Building))
	{
		if (InRole == ESlgBindingRole::Sensor)
		{
			SlgKindsLocal::ListWorld(Rows);
		}
		else
		{
			SlgKindsLocal::AddOutput(Rows, ESlgActuatorKind::Message);
		}
		return Rows;
	}
	if (InRole == ESlgBindingRole::Sensor)
	{
		SlgKindsLocal::ListSensors(Building, Rows);
	}
	else
	{
		SlgKindsLocal::ListOutputs(Building, Rows);
	}
	return Rows;
}

bool SlgKinds::IsWorldSource(ESlgSensorSource Source)
{
	switch (Source)
	{
	case ESlgSensorSource::Day:
	case ESlgSensorSource::Hour:
	case ESlgSensorSource::Depot:
	case ESlgSensorSource::Sink:
	case ESlgSensorSource::Coupons:
	case ESlgSensorSource::Phase:
	case ESlgSensorSource::Players:
	case ESlgSensorSource::ChannelRx:
		return true;
	default:
		return false;
	}
}

bool SlgKinds::IsCommandOnly(const FSlgLinkSettings& Settings)
{
	if (Settings.Role == ESlgBindingRole::Sensor)
	{
		return Settings.Source == ESlgSensorSource::Depot || Settings.Source == ESlgSensorSource::Recipe
			|| Settings.Source == ESlgSensorSource::ChannelRx;
	}
	return Settings.Output == ESlgActuatorKind::Recipe || Settings.Output == ESlgActuatorKind::ChannelTx;
}

int32 SlgKinds::MaxNumber(ESlgUnit Unit)
{
	switch (Unit)
	{
	case ESlgUnit::Items: return 1000000;
	case ESlgUnit::Percent: return 100;
	case ESlgUnit::Hour: return 23;
	case ESlgUnit::Count: return 100000;
	case ESlgUnit::None: break;
	}
	return -1;
}

bool SlgKinds::IsLiftSplitter(const AFGBuildable* Building)
{
	if (!IsValid(Building))
	{
		return false;
	}
	for (const UActorComponent* Component : Building->GetComponents())
	{
		if (Component != nullptr && Component->GetName().Contains(TEXT("TopConnection")))
		{
			return true;
		}
	}
	return false;
}

FString SlgKinds::SplitterSideText(const AFGBuildable* Building, int32 Output)
{
	if (IsLiftSplitter(Building))
	{
		return FString::Printf(TEXT("output %d"), Output);
	}
	switch (Output)
	{
	case 0: return TEXT("output 0 (straight ahead on the belt)");
	case 1: return TEXT("output 1 (right side of the belt)");
	case 2: return TEXT("output 2 (left side of the belt)");
	default: return TEXT("an unknown output");
	}
}

TArray<FString> SlgKinds::SignFields(const AFGBuildable* Building)
{
	TArray<FString> Fields;
	const AFGBuildableWidgetSign* Sign = Cast<AFGBuildableWidgetSign>(Building);
	if (!IsValid(Sign))
	{
		return Fields;
	}
	FPrefabSignData Data;
	Sign->GetSignPrefabData(Data);
	Data.TextElementData.GetKeys(Fields);
	if (Fields.Num() == 0 && Data.SignTypeDesc != nullptr)
	{
		// A sign nobody has written on yet: its type still knows the fields.
		if (const UFGSignTypeDescriptor* Type = Data.SignTypeDesc.GetDefaultObject())
		{
			Type->GetTextElementNameMap().GetKeys(Fields);
		}
	}
	Fields.Sort();
	return Fields;
}

ESlgUnit SlgKinds::UnitOf(ESlgSensorSource Source)
{
	switch (Source)
	{
	case ESlgSensorSource::FillInput:
	case ESlgSensorSource::FillOutput:
	case ESlgSensorSource::Depot:
		return ESlgUnit::Items;
	case ESlgSensorSource::Fluid:
	case ESlgSensorSource::Battery:
	case ESlgSensorSource::Load:
	case ESlgSensorSource::Flow:
	case ESlgSensorSource::Sink:
		return ESlgUnit::Percent;
	case ESlgSensorSource::Hour:
		return ESlgUnit::Hour;
	case ESlgSensorSource::Coupons:
	case ESlgSensorSource::Players:
		return ESlgUnit::Count;
	default:
		return ESlgUnit::None;
	}
}

bool SlgKinds::IsWorldOutput(ESlgActuatorKind Output)
{
	return Output == ESlgActuatorKind::ChannelTx || Output == ESlgActuatorKind::Message;
}

bool SlgKinds::CanCombine(ESlgSensorSource Source)
{
	// A switch is read through a pointer of its own, and a recipe or a warning code of two machines adds up to nothing.
	return !IsWorldSource(Source) && Source != ESlgSensorSource::Lever && Source != ESlgSensorSource::PowerSide0
		&& Source != ESlgSensorSource::PowerSide1 && Source != ESlgSensorSource::Recipe && Source != ESlgSensorSource::Nuclear;
}

bool SlgKinds::LacksBelts(const AFGBuildable* Building)
{
	if (!IsValid(Building))
	{
		return false;
	}
	int32 Ports = 0;
	bool bInput = false;
	bool bOutput = false;
	for (const UActorComponent* Component : Building->GetComponents())
	{
		if (const UFGFactoryConnectionComponent* Port = Cast<UFGFactoryConnectionComponent>(Component))
		{
			++Ports;
			bInput = bInput || (Port->GetDirection() == EFactoryConnectionDirection::FCD_INPUT && Port->IsConnected());
			bOutput = bOutput || (Port->GetDirection() == EFactoryConnectionDirection::FCD_OUTPUT && Port->IsConnected());
		}
	}
	return Ports > 0 && (!bInput || !bOutput);
}
