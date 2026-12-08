#include "SatisfactoryLogicSubsystem.h"

#include "SatisfactoryLogic.h"
#include "SatisfactoryLogicTickHandler.h"
#include "SatisfactoryLogicRemoteCallObject.h"
#include "Buildables/FGBuildable.h"
#include "Buildables/FGBuildableCircuitSwitch.h"
#include "Buildables/FGBuildablePipelinePump.h"
#include "Buildables/FGBuildableWidgetSign.h"
#include "Buildables/FGBuildablePowerPole.h"
#include "Buildables/FGBuildableFactory.h"
#include "Buildables/FGBuildableGenerator.h"
#include "Buildables/FGBuildableGeneratorFuel.h"
#include "Buildables/FGBuildableGeneratorNuclear.h"
#include "Buildables/FGBuildableLightSource.h"
#include "Buildables/FGBuildableLightsControlPanel.h"
#include "Buildables/FGBuildableManufacturer.h"
#include "Buildables/FGBuildablePipeReservoir.h"
#include "Buildables/FGBuildableResourceExtractorBase.h"
#include "Buildables/FGBuildableSplitterSmart.h"
#include "Buildables/FGBuildableStorage.h"
#include "Buildables/FGBuildableTrainPlatformCargo.h"
#include "Buildables/FGBuildableDockingStation.h"
#include "Buildables/FGBuildableDroneStation.h"
#include "Buildables/FGBuildableRailroadSignal.h"
#include "Buildables/FGBuildableRailroadSwitchControl.h"
#include "Buildables/FGBuildableTrainPlatform.h"
#include "FGCentralStorageSubsystem.h"
#include "FGRailroadTrackConnectionComponent.h"
#include "Buildables/FGBuildableElevator.h"
#include "Buildables/FGBuildableElevatorFloorStop.h"
#include "FGBuildableDoor.h"
#include "FGRecipe.h"
#include "FGRecipeManager.h"
#include "Net/NetPushModelHelpers.h"
#include "FGGamePhaseManager.h"
#include "FGResourceSinkSubsystem.h"
#include "GameFramework/GameStateBase.h"
#include "FGPlayerState.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Server/FGDSAuthenticationTypes.h"
#include "FGRailroadSignalBlock.h"
#include "UObject/UObjectIterator.h"
#include "UObject/UnrealType.h"
#include "CollisionQueryParams.h"
#include "Engine/EngineTypes.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "FGBuildableSubsystem.h"
#include "FGBuildingTagInterface.h"
#include "FGCircuitSubsystem.h"
#include "FGInventoryComponent.h"
#include "FGPlayerController.h"
#include "FGPowerCircuit.h"
#include "FGPowerConnectionComponent.h"
#include "FGPowerInfoComponent.h"
#include "FGSignTypes.h"
#include "FGTimeSubsystem.h"
#include "GameFramework/Pawn.h"
#include "Resources/FGItemDescriptor.h"
#include "Resources/FGNoneDescriptor.h"
#include "Subsystem/SubsystemActorManager.h"
#include "TimerManager.h"

#include "slg/host/frame_driver.hpp"
#include "slg/host/fullness.hpp"
#include "slg/host/step_pacer.hpp"
#include "slg/simulator.hpp"
#include "slg/types.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

// The core and the driver that is bound to it for its whole life (spec 02 section 7.6). Heap-allocated and never
// moved, because the driver keeps a pointer to the simulator.
struct FSlgRuntime
{
	slg::Simulator Sim;
	std::optional<slg::host::FrameDriver> Driver;
	std::optional<slg::host::StepPacer> Pacer;

	FSlgRuntime() : Sim(slg::Limits{}, slg::host::kDefaultStepMicros) {}

	void Attach()
	{
		Driver.emplace(Sim);
		Pacer.emplace(slg::host::StepPacer::forHostStep(Sim.hostStepMicros()));
	}
};

namespace
{
	/** About 10 s at 60 frames per second before giving up on the buildable subsystem. */
	constexpr int32 MaxRegisterAttempts = 600;
	/** 1: 0.1 (power switches only). 2: 0.2 (any building, names, splitter restores); a 1 loads as it is. */
	constexpr int32 CurrentLogicSaveVersion = 2;
	constexpr int32 MaxListedLines = 60;
	/** How far a player can aim at a building, in cm. */
	constexpr double MaxAimDistance = 5000.0;
	/** Half size of the box around the aimed point used to find a building drawn as instances (cm). */
	constexpr double AimBoxHalfSize = 25.0;
	/** 0.6: limits for templates on the server (a file is read whole; every line runs a full command). */
	constexpr int32 MaxTemplates = 200;
	constexpr int64 MaxTemplateBytes = 1024 * 1024;
	constexpr int32 MaxTemplateLines = 512;
	/** Last resort around the aimed point: the closest building pivot within this distance (cm). */
	/** Fixed point of the per-slot fill average (one full slot). */
	constexpr int64 FillScale = 1 << 20;

	const TCHAR* StatusName(slg::Status Status)
	{
		switch (Status)
		{
		case slg::Status::Ok: return TEXT("Ok");
		case slg::Status::BadSpec: return TEXT("BadSpec");
		case slg::Status::BadPin: return TEXT("BadPin");
		case slg::Status::UnknownComponent: return TEXT("UnknownComponent");
		case slg::Status::DuplicateId: return TEXT("DuplicateId");
		case slg::Status::RetiredId: return TEXT("RetiredId");
		case slg::Status::UnknownWire: return TEXT("UnknownWire");
		case slg::Status::DuplicateWire: return TEXT("DuplicateWire");
		case slg::Status::StaleBatch: return TEXT("StaleBatch");
		case slg::Status::LimitExceeded: return TEXT("LimitExceeded");
		case slg::Status::BadFrame: return TEXT("BadFrame");
		case slg::Status::WrongPhase: return TEXT("WrongPhase");
		case slg::Status::FormatCorrupt: return TEXT("FormatCorrupt");
		case slg::Status::FormatTooNew: return TEXT("FormatTooNew");
		}
		return TEXT("Unknown");
	}

	std::span<const std::uint8_t> AsSpan(const TArray<uint8>& Bytes)
	{
		return std::span<const std::uint8_t>(Bytes.GetData(), static_cast<std::size_t>(Bytes.Num()));
	}

	TArray<uint8> ToArray(const std::vector<std::uint8_t>& Bytes)
	{
		TArray<uint8> Out;
		Out.Append(Bytes.data(), static_cast<int32>(Bytes.size()));
		return Out;
	}

	FString DescribeSpec(const slg::Spec& Spec)
	{
		switch (Spec.kind)
		{
		case slg::Kind::Const: return FString::Printf(TEXT("const %u"), static_cast<uint32>(Spec.p0));
		case slg::Kind::Sensor: return TEXT("sensor");
		case slg::Kind::Actuator: return TEXT("actuator");
		case slg::Kind::Gate:
		{
			const TCHAR* Op = Spec.p0 == 0 ? TEXT("and") : (Spec.p0 == 1 ? TEXT("or") : TEXT("xor"));
			if (Spec.p0 == 1 && Spec.p1 == 1 && Spec.p2 == 1)
			{
				return TEXT("not");
			}
			if (Spec.p0 == 2 && Spec.p1 != 0)
			{
				return FString::Printf(TEXT("xnor %u inputs"), static_cast<uint32>(Spec.p2));
			}
			return FString::Printf(TEXT("%s%s %u inputs"), Spec.p1 != 0 ? TEXT("n") : TEXT(""), Op,
				static_cast<uint32>(Spec.p2));
		}
		case slg::Kind::Delay: return FString::Printf(TEXT("delay %u"), static_cast<uint32>(Spec.p0));
		case slg::Kind::Compare: return Spec.p0 == 0 ? TEXT("compare (in 0 = A, in 1 = B: A if B <= A, else 0)") : TEXT("subtract (in 0 = A, in 1 = B: max(A - B, 0))");
		case slg::Kind::Latch: return TEXT("latch (in 0 = set, in 1 = reset; reset wins)");
		case slg::Kind::Toggle: return TEXT("toggle (flips on each rising edge of in 0)");
		case slg::Kind::Clock:
			return FString::Printf(TEXT("clock period %u high %u"), static_cast<uint32>(Spec.p0), static_cast<uint32>(Spec.p1));
		case slg::Kind::Edge:
		{
			const TCHAR* Mode = Spec.p0 == 0 ? TEXT("rising") : (Spec.p0 == 1 ? TEXT("falling") : TEXT("both"));
			return FString::Printf(TEXT("edge %s (15 for one step when in 0 %s)"), Mode,
				Spec.p0 == 0 ? TEXT("goes from 0 to > 0") : (Spec.p0 == 1 ? TEXT("goes from > 0 to 0") : TEXT("changes between 0 and > 0")));
		}
		case slg::Kind::Pulse:
			return FString::Printf(TEXT("pulse %u steps (15 for %u steps after in 0 rises; a new rise restarts it)"),
				static_cast<uint32>(Spec.p0), static_cast<uint32>(Spec.p0));
		case slg::Kind::Counter:
			return FString::Printf(TEXT("counter 0..%u %s (in 0 = up, in 1 = down, in 2 = reset; counts rising edges)"),
				static_cast<uint32>(Spec.p0), Spec.p1 == 0 ? TEXT("clamp") : TEXT("wrap"));
		case slg::Kind::Random: return TEXT("random (in 0 = advance: a new value 0-15 every step while in 0 > 0)");
		case slg::Kind::DLatch: return TEXT("dlatch (in 0 = D, in 1 = enable: copies D while enable > 0, else holds)");
		case slg::Kind::Bit:
			return FString::Printf(TEXT("bit %u (15 if bit %u of in 0 is set, else 0)"), static_cast<uint32>(Spec.p0),
				static_cast<uint32>(Spec.p0));
		}
		return TEXT("?");
	}

	bool ParseInt(const FString& Text, int32 Min, int32 Max, int32& Out)
	{
		if (Text.IsEmpty() || !Text.IsNumeric() || Text.Contains(TEXT(".")) || Text.Contains(TEXT("-")))
		{
			return false;
		}
		const int64 Value = FCString::Atoi64(*Text);
		if (Value < Min || Value > Max)
		{
			return false;
		}
		Out = static_cast<int32>(Value);
		return true;
	}

	/** A part id, written "#7" (as the chat shows it) or "7". */
	bool ParseId(const FString& Text, int32& Out)
	{
		return ParseInt(Text.StartsWith(TEXT("#")) ? Text.RightChop(1) : Text, 1, 2147483647, Out);
	}

	/** "#12" or "#12.out" is the output of part 12; "#12.0" .. "#12.7" are its inputs. The "#" is optional. */
	bool ParsePin(const FString& RawText, slg::Pin& Out)
	{
		const FString Text = RawText.StartsWith(TEXT("#")) ? RawText.RightChop(1) : RawText;
		FString Left = Text;
		FString Right;
		if (Text.Split(TEXT("."), &Left, &Right))
		{
			Right = Right.ToLower();
		}
		int32 Id = 0;
		if (!ParseInt(Left, 1, 2147483647, Id))
		{
			return false;
		}
		Out.component = static_cast<slg::ComponentId>(Id);
		if (Right.IsEmpty() || Right == TEXT("out") || Right == TEXT("o"))
		{
			Out.index = slg::kOut;
			return true;
		}
		int32 Index = 0;
		if (!ParseInt(Right, 0, 7, Index))
		{
			return false;
		}
		Out.index = static_cast<std::uint8_t>(Index);
		return true;
	}

	FString DescribePin(const slg::Pin& Pin)
	{
		return Pin.index == slg::kOut
			? FString::Printf(TEXT("#%u"), static_cast<uint32>(Pin.component))
			: FString::Printf(TEXT("#%u.%u"), static_cast<uint32>(Pin.component), static_cast<uint32>(Pin.index));
	}

	FString SwitchLabel(AFGBuildableCircuitSwitch* Switch)
	{
		if (!IsValid(Switch))
		{
			return TEXT("(switch missing)");
		}
		const FString Tag = IFGBuildingTagInterface::Execute_HasBuildingTag(Switch)
			? IFGBuildingTagInterface::Execute_GetBuildingTag(Switch)
			: FString();
		return Tag.IsEmpty() ? FString::Printf(TEXT("[%s]"), *Switch->GetName()) : FString::Printf(TEXT("\"%s\""), *Tag);
	}

	const TCHAR* SourceName(ESlgSensorSource Source)
	{
		switch (Source)
		{
		case ESlgSensorSource::Lever: return TEXT("lever");
		case ESlgSensorSource::PowerSide0: return TEXT("power0");
		case ESlgSensorSource::PowerSide1: return TEXT("power1");
		case ESlgSensorSource::FillInput: return TEXT("fill in");
		case ESlgSensorSource::FillOutput: return TEXT("fill out");
		case ESlgSensorSource::Fluid: return TEXT("fluid");
		case ESlgSensorSource::Running: return TEXT("running");
		case ESlgSensorSource::Battery: return TEXT("battery");
		case ESlgSensorSource::Fuse: return TEXT("fuse");
		case ESlgSensorSource::Load: return TEXT("load");
		case ESlgSensorSource::Flow: return TEXT("flow");
		case ESlgSensorSource::Day: return TEXT("day");
		case ESlgSensorSource::Hour: return TEXT("hour");
		case ESlgSensorSource::Docked: return TEXT("docked");
		case ESlgSensorSource::Transfer: return TEXT("transfer");
		case ESlgSensorSource::RailSignal: return TEXT("signal");
		case ESlgSensorSource::RailSwitch: return TEXT("railswitch");
		case ESlgSensorSource::Depot: return TEXT("depot");
		case ESlgSensorSource::Sink: return TEXT("sink");
		case ESlgSensorSource::Coupons: return TEXT("coupons");
		case ESlgSensorSource::Phase: return TEXT("phase");
		case ESlgSensorSource::Players: return TEXT("players");
		case ESlgSensorSource::Elevator: return TEXT("elevator");
		case ESlgSensorSource::Door: return TEXT("door");
		case ESlgSensorSource::Nuclear: return TEXT("nuclear warning");
		case ESlgSensorSource::Recipe: return TEXT("recipe");
		case ESlgSensorSource::ChannelRx: return TEXT("channel");
		}
		return TEXT("?");
	}

	/** True when some wire touches input 0 of the component. */
	bool HasInputWire(const slg::Simulator& Sim, slg::ComponentId Id)
	{
		for (const slg::Wire& Wire : Sim.netlist().wires())
		{
			if ((Wire.a.component == Id && Wire.a.index == 0) || (Wire.b.component == Id && Wire.b.index == 0))
			{
				return true;
			}
		}
		return false;
	}

	/** One line of /logic near or /logic buildings: the @n index and the distance to the player (cm). */
	struct FSlgListedBuilding
	{
		int32 Index = 0;
		double Distance = 0.0;
	};

	bool UsesSwitch(const FSlgBinding& Binding)
	{
		return Binding.Role == ESlgBindingRole::Sensor
			? (Binding.Source == ESlgSensorSource::Lever || Binding.Source == ESlgSensorSource::PowerSide0
				|| Binding.Source == ESlgSensorSource::PowerSide1)
			: Binding.ActuatorKind == ESlgActuatorKind::PowerSwitch;
	}

	/** "Build_GeneratorCoal_C" -> "GeneratorCoal"; "Desc_Coal_C" -> "Coal". */
	FString ShortClassName(const UClass* Class)
	{
		if (Class == nullptr)
		{
			return TEXT("none");
		}
		FString ClassName = Class->GetName();
		ClassName.RemoveFromStart(TEXT("Build_"));
		ClassName.RemoveFromStart(TEXT("Desc_"));
		ClassName.RemoveFromEnd(TEXT("_C"));
		return ClassName;
	}

	/**
	 * The buildings the sensors and actuators know how to use (0.4: power poles and wall outlets, for their circuit;
	 * 0.5: rail signals and switches; stations, platforms, truck stations and drone ports are factories already).
	 */
	bool IsUsableBuilding(const AFGBuildable* Building)
	{
		return Building->IsA<AFGBuildableFactory>() || Building->IsA<AFGBuildableSplitterSmart>()
			|| Building->IsA<AFGBuildableLightSource>() || Building->IsA<AFGBuildableLightsControlPanel>()
			|| Building->IsA<AFGBuildableCircuitSwitch>() || Building->IsA<AFGBuildablePowerPole>()
			|| Building->IsA<AFGBuildableWidgetSign>() || Building->IsA<AFGBuildableRailroadSignal>()
			|| Building->IsA<AFGBuildableRailroadSwitchControl>() || Building->IsA<AFGBuildableDoor>();
	}

	/**
	 * 0.7: doors. The game has no public getter or setter for a door's state or configuration, so they are reached
	 * by reflection on the UPROPERTYs (no access transformer, which would rebuild the whole SDK). The write repeats
	 * what the game does when a player uses a door (seen in the CL 523335 server build): set mDoorConfiguration,
	 * mark it dirty for push-model replication (UNetPushModelHelpers), call OnRep_DoorConfiguration (which opens or closes the door on the
	 * server) and FlushNetDormancy.
	 */
	FProperty* DoorProperty(const TCHAR* Name)
	{
		FProperty* Property = FindFProperty<FProperty>(AFGBuildableDoor::StaticClass(), Name);
		return Property != nullptr && Property->GetElementSize() == 1 ? Property : nullptr;
	}

	/** EDoorState: DS_Closed 0, DS_Closing 1, DS_Open 2, DS_Opening 3. False when the property is not found. */
	bool ReadDoorOpen(const AFGBuildableDoor* Door, bool& bOutOpen)
	{
		static FProperty* const State = DoorProperty(TEXT("mDoorState"));
		if (State == nullptr)
		{
			return false;
		}
		const uint8 Value = *State->ContainerPtrToValuePtr<uint8>(Door);
		bOutOpen = Value == static_cast<uint8>(EDoorState::DS_Open) || Value == static_cast<uint8>(EDoorState::DS_Opening);
		return true;
	}

	/** mCanBeLocked; true when the property is not found (the write then fails on its own if it must). */
	bool DoorCanBeLocked(const AFGBuildableDoor* Door)
	{
		const FBoolProperty* CanLock = FindFProperty<FBoolProperty>(AFGBuildableDoor::StaticClass(), TEXT("mCanBeLocked"));
		return CanLock == nullptr || CanLock->GetPropertyValue_InContainer(Door);
	}

	bool WriteDoorConfiguration(AFGBuildableDoor* Door, EDoorConfiguration Wanted)
	{
		static FProperty* const Configuration = DoorProperty(TEXT("mDoorConfiguration"));
		static UFunction* const OnRep = AFGBuildableDoor::StaticClass()->FindFunctionByName(TEXT("OnRep_DoorConfiguration"));
		if (Configuration == nullptr || OnRep == nullptr || OnRep->ParmsSize != 0)
		{
			return false;
		}
		uint8* Value = Configuration->ContainerPtrToValuePtr<uint8>(Door);
		if (*Value == static_cast<uint8>(Wanted))
		{
			return true;
		}
		*Value = static_cast<uint8>(Wanted);
		// The engine helper finds the rep index by name, so the macro's argument form does not matter here.
		UNetPushModelHelpers::MarkPropertyDirty(Door, Configuration->GetFName());
		Door->ProcessEvent(OnRep, nullptr);
		Door->FlushNetDormancy();
		return true;
	}

	/** 0.7: a nuclear plant's warning (EGeneratorNuclearWarning), by reflection: its getter is protected. */
	bool ReadNuclearWarning(const AFGBuildableGeneratorNuclear* Plant, uint8& OutValue)
	{
		static FProperty* const Warning = []() -> FProperty*
		{
			FProperty* Property = FindFProperty<FProperty>(AFGBuildableGeneratorNuclear::StaticClass(), TEXT("mCurrentGeneratorNuclearWarning"));
			return Property != nullptr && Property->GetElementSize() == 1 ? Property : nullptr;
		}();
		if (Warning == nullptr)
		{
			return false;
		}
		OutValue = FMath::Min<uint8>(*Warning->ContainerPtrToValuePtr<uint8>(Plant), 15);
		return true;
	}

	/** 0.7: the class name of a recipe without "_C" ("Recipe_IronPlate"), as export writes it. */
	FString RecipeToken(const UClass* Recipe)
	{
		if (Recipe == nullptr)
		{
			return TEXT("@unknown-recipe");
		}
		FString Name = Recipe->GetName();
		Name.RemoveFromEnd(TEXT("_C"));
		return Name;
	}

	FString RecipeLabel(const UClass* Recipe)
	{
		return Recipe != nullptr ? UFGRecipe::GetRecipeName(const_cast<UClass*>(Recipe)).ToString() : FString(TEXT("(recipe missing)"));
	}

	/** 0.5: train stations and platforms, truck stations and drone ports, where something docks. */
	bool IsDockSite(const AFGBuildable* Building)
	{
		return Building->IsA<AFGBuildableTrainPlatform>() || Building->IsA<AFGBuildableDockingStation>()
			|| Building->IsA<AFGBuildableDroneStation>();
	}

	/** 0.5: the ones that move cargo in or out of what docks: freight platforms, truck stations and drone ports. */
	bool HasTransfer(const AFGBuildable* Building)
	{
		return Building->IsA<AFGBuildableTrainPlatformCargo>() || Building->IsA<AFGBuildableDockingStation>()
			|| Building->IsA<AFGBuildableDroneStation>();
	}

	/** 0.5: the ones the player switches between loading and unloading. */
	bool HasLoadMode(const AFGBuildable* Building)
	{
		return Building->IsA<AFGBuildableTrainPlatformCargo>() || Building->IsA<AFGBuildableDockingStation>();
	}

	/**
	 * 0.5: is something docked. A freight platform and a truck station know the docked vehicle; a train station or an
	 * empty platform only its docking status (not None while a train docks, waits or transfers); a drone port the
	 * drone docked at it right now (its own or another port's).
	 */
	bool ReadDocked(const AFGBuildable* Building, bool& bOutDocked)
	{
		if (const AFGBuildableTrainPlatformCargo* Cargo = Cast<AFGBuildableTrainPlatformCargo>(Building))
		{
			bOutDocked = Cargo->GetDockedActor() != nullptr;
			return true;
		}
		if (const AFGBuildableTrainPlatform* Platform = Cast<AFGBuildableTrainPlatform>(Building))
		{
			bOutDocked = Platform->GetDockingStatus() != ETrainPlatformDockingStatus::ETPDS_None;
			return true;
		}
		if (const AFGBuildableDockingStation* Station = Cast<AFGBuildableDockingStation>(Building))
		{
			bOutDocked = Station->GetDockedActor() != nullptr;
			return true;
		}
		if (const AFGBuildableDroneStation* Port = Cast<AFGBuildableDroneStation>(Building))
		{
			bOutDocked = Port->GetDockedDrone() != nullptr;
			return true;
		}
		return false;
	}

	/** 0.5: is cargo moving right now (loading or unloading). */
	bool ReadTransfer(const AFGBuildable* Building, bool& bOutMoving)
	{
		if (const AFGBuildableTrainPlatformCargo* Cargo = Cast<AFGBuildableTrainPlatformCargo>(Building))
		{
			bOutMoving = Cargo->IsLoadUnloading();
			return true;
		}
		if (const AFGBuildableDockingStation* Station = Cast<AFGBuildableDockingStation>(Building))
		{
			bOutMoving = Station->IsLoadUnloading();
			return true;
		}
		if (const AFGBuildableDroneStation* Port = Cast<AFGBuildableDroneStation>(Building))
		{
			bOutMoving = Port->IsTransferringItems();
			return true;
		}
		return false;
	}

	/** 0.6: the floors of a personnel elevator from the lowest up (the game keeps them in build order). */
	TArray<AFGBuildableElevatorFloorStop*> FloorsByHeight(const AFGBuildableElevator* Elevator)
	{
		TArray<AFGBuildableElevatorFloorStop*> Floors;
		for (AFGBuildableElevatorFloorStop* Floor : Elevator->GetElevatorFloorStops())
		{
			if (IsValid(Floor))
			{
				Floors.Add(Floor);
			}
		}
		Floors.Sort([](const AFGBuildableElevatorFloorStop& A, const AFGBuildableElevatorFloorStop& B)
		{
			return A.GetActorLocation().Z < B.GetActorLocation().Z;
		});
		return Floors;
	}

	/** 0.6: a count as a signal: saturated at 15, or 15/0 against a threshold. */
	uint8 CountReading(int64 Count, int32 Threshold, bool bBelow)
	{
		if (Threshold >= 0)
		{
			return (bBelow ? Count < Threshold : Count >= Threshold) ? 15 : 0;
		}
		return static_cast<uint8>(FMath::Clamp<int64>(Count, 0, 15));
	}

	/** 0.5: "Iron Plate", "iron_plate" and "IronPlate" all become "ironplate". */
	FString NormalizeItemName(const FString& Text)
	{
		FString Out;
		for (const TCHAR Char : Text)
		{
			if (FChar::IsAlnum(Char))
			{
				Out.AppendChar(FChar::ToLower(Char));
			}
		}
		return Out;
	}

	/**
	 * 0.5: an item by its in-game name ("Iron Plate") or its class name ("IronPlate", "Desc_IronPlate_C"), among the
	 * item classes loaded in this world. Null with the reason in OutError when none or several match.
	 */
	TSubclassOf<UFGItemDescriptor> FindItemClass(const FString& Query, FString& OutError)
	{
		const FString Wanted = NormalizeItemName(Query);
		if (Wanted.IsEmpty())
		{
			OutError = TEXT("Name the item, e.g. /logic sensor depot Iron Plate");
			return nullptr;
		}
		TArray<UClass*> Exact;
		TArray<UClass*> Partial;
		for (TObjectIterator<UClass> It; It; ++It)
		{
			UClass* Class = *It;
			if (!Class->IsChildOf(UFGItemDescriptor::StaticClass())
				|| Class->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists))
			{
				continue;
			}
			const FString ClassName = Class->GetName();
			if (ClassName.StartsWith(TEXT("SKEL_")) || ClassName.StartsWith(TEXT("REINST_")) || ClassName.StartsWith(TEXT("TRASHCLASS_")))
			{
				continue;
			}
			const FString Short = NormalizeItemName(ShortClassName(Class));
			const FString Display = NormalizeItemName(UFGItemDescriptor::GetItemName(Class).ToString());
			if (Short == Wanted || Display == Wanted || NormalizeItemName(ClassName) == Wanted)
			{
				Exact.AddUnique(Class);
			}
			else if (!Display.IsEmpty() && Display.Contains(Wanted))
			{
				Partial.AddUnique(Class);
			}
		}
		const TArray<UClass*>& Found = Exact.Num() > 0 ? Exact : Partial;
		if (Found.Num() == 1)
		{
			return Found[0];
		}
		if (Found.Num() == 0)
		{
			OutError = FString::Printf(TEXT("No item called \"%s\". Use its name as the game shows it, e.g. Iron Plate."), *Query);
			return nullptr;
		}
		TArray<FString> Names;
		for (int32 Index = 0; Index < Found.Num() && Index < 6; ++Index)
		{
			Names.Add(UFGItemDescriptor::GetItemName(Found[Index]).ToString());
		}
		OutError = FString::Printf(TEXT("\"%s\" matches %d items: %s%s. Be more precise."), *Query, Found.Num(),
			*FString::Join(Names, TEXT(", ")), Found.Num() > 6 ? TEXT(", ...") : TEXT(""));
		return nullptr;
	}

	/**
	 * 0.7: a recipe this machine can use now (unlocked), by its in-game name with or without spaces ("Iron Plate",
	 * "CoatedIronPlate", a unique part of it) or its class name ("Recipe_IronPlate"). Null with the reason in OutError.
	 */
	TSubclassOf<UFGRecipe> FindRecipeFor(AFGBuildableManufacturer* Machine, const FString& Query, FString& OutError)
	{
		const FString Wanted = NormalizeItemName(Query);
		AFGRecipeManager* Manager = AFGRecipeManager::Get(Machine->GetWorld());
		if (Wanted.IsEmpty() || Manager == nullptr)
		{
			OutError = TEXT("Name the recipe, e.g. IronPlate or CoatedIronPlate (no spaces).");
			return nullptr;
		}
		TArray<TSubclassOf<UFGRecipe>> Available;
		Manager->GetAvailableRecipesForProducer(Machine->GetClass(), Available);
		TArray<TSubclassOf<UFGRecipe>> Exact;
		TArray<TSubclassOf<UFGRecipe>> Partial;
		for (const TSubclassOf<UFGRecipe>& Recipe : Available)
		{
			if (Recipe.Get() == nullptr)
			{
				continue;
			}
			const FString Token = RecipeToken(Recipe.Get());
			FString Bare = Token;
			Bare.RemoveFromStart(TEXT("Recipe_"));
			const FString Display = NormalizeItemName(RecipeLabel(Recipe.Get()));
			if (NormalizeItemName(Token) == Wanted || NormalizeItemName(Bare) == Wanted || Display == Wanted)
			{
				Exact.Add(Recipe);
			}
			else if (!Display.IsEmpty() && Display.Contains(Wanted))
			{
				Partial.Add(Recipe);
			}
		}
		const TArray<TSubclassOf<UFGRecipe>>& Found = Exact.Num() > 0 ? Exact : Partial;
		if (Found.Num() == 1)
		{
			return Found[0];
		}
		const TArray<TSubclassOf<UFGRecipe>>& Listed = Found.Num() == 0 ? Available : Found;
		TArray<FString> Names;
		for (int32 Index = 0; Index < Listed.Num() && Names.Num() < 8; ++Index)
		{
			if (Listed[Index].Get() != nullptr)
			{
				Names.Add(RecipeLabel(Listed[Index].Get()).Replace(TEXT(" "), TEXT("")));
			}
		}
		const FString List = FString::Join(Names, TEXT(", ")) + (Listed.Num() > 8 ? TEXT(", ...") : TEXT(""));
		OutError = Found.Num() == 0
			? FString::Printf(TEXT("This machine has no unlocked recipe \"%s\". It can make: %s"), *Query, *List)
			: FString::Printf(TEXT("\"%s\" matches %d recipes: %s. Be more precise."), *Query, Found.Num(), *List);
		return nullptr;
	}

	/** 0.4: the sign texts with {v} in them, as keys and texts. False when there is none. */
	bool SignTemplatesOf(const AFGBuildableWidgetSign* Sign, TArray<FString>& OutKeys, TArray<FString>& OutTemplates)
	{
		FPrefabSignData Data;
		Sign->GetSignPrefabData(Data);
		for (const TPair<FString, FString>& Element : Data.TextElementData)
		{
			if (Element.Value.Contains(TEXT("{v}")))
			{
				OutKeys.Add(Element.Key);
				OutTemplates.Add(Element.Value);
			}
		}
		return OutKeys.Num() > 0;
	}

	/**
	 * The inventory "fill" reads. Input: the fuel slot of a fuel generator, the input of a manufacturer, the storage of a
	 * container or of a freight platform. Output: the output of a manufacturer or a miner, the waste of a nuclear plant.
	 * OutOnlySlot is the one slot to read, or INDEX_NONE for all of them.
	 */
	bool PickInventory(AFGBuildable* Building, bool bOutput, UFGInventoryComponent*& OutInventory, int32& OutOnlySlot)
	{
		OutInventory = nullptr;
		OutOnlySlot = INDEX_NONE;
		if (AFGBuildableGeneratorFuel* Generator = Cast<AFGBuildableGeneratorFuel>(Building))
		{
			if (!bOutput)
			{
				OutInventory = Generator->GetFuelInventory();
				// Only the fuel slot: a coal generator keeps its water (counted in litres) in the same inventory.
				if (OutInventory != nullptr && OutInventory->IsValidIndex(Generator->GetFuelInventoryIndex()))
				{
					OutOnlySlot = Generator->GetFuelInventoryIndex();
				}
			}
			else if (AFGBuildableGeneratorNuclear* Nuclear = Cast<AFGBuildableGeneratorNuclear>(Building))
			{
				OutInventory = Nuclear->GetWasteInventory();
			}
		}
		else if (AFGBuildableManufacturer* Manufacturer = Cast<AFGBuildableManufacturer>(Building))
		{
			OutInventory = bOutput ? Manufacturer->GetOutputInventory() : Manufacturer->GetInputInventory();
		}
		else if (AFGBuildableResourceExtractorBase* Extractor = Cast<AFGBuildableResourceExtractorBase>(Building))
		{
			OutInventory = bOutput ? Extractor->GetOutputInventory() : nullptr;
		}
		else if (AFGBuildableStorage* Storage = Cast<AFGBuildableStorage>(Building))
		{
			OutInventory = bOutput ? nullptr : Storage->GetStorageInventory();
		}
		else if (AFGBuildableTrainPlatformCargo* Platform = Cast<AFGBuildableTrainPlatformCargo>(Building))
		{
			OutInventory = bOutput ? nullptr : Platform->GetInventory();
		}
		else if (AFGBuildableDockingStation* TruckStation = Cast<AFGBuildableDockingStation>(Building))
		{
			// 0.5: the cargo, whether the station loads or unloads (the fuel has its own inventory, not read).
			OutInventory = bOutput ? nullptr : TruckStation->GetInventory();
		}
		else if (AFGBuildableDroneStation* Port = Cast<AFGBuildableDroneStation>(Building))
		{
			// 0.5: in = what the port sends (fed by belts, docked drones load from it), out = what drones unloaded here.
			OutInventory = bOutput ? Port->GetInputInventory() : Port->GetOutputInventory();
		}
		return IsValid(OutInventory);
	}

	/**
	 * Fill rule: every slot counts the same, as items / slot size of its own item (GetSlotSize, else the item's stack
	 * size), and an empty slot as 0. OutFill is fullness() of the average: with one slot it is exactly
	 * fullness(items, slot size), e.g. coal in a coal generator is fullness(items, 100). OutItems is the item count of
	 * the read slots (fluids in litres), used by threshold sensors.
	 */
	bool ReadInventory(UFGInventoryComponent* Inventory, int32 OnlySlot, uint8& OutFill, int64& OutItems)
	{
		if (!IsValid(Inventory))
		{
			return false;
		}
		int64 Filled = 0;
		int64 Slots = 0;
		int64 LastItems = 0;
		int64 LastCapacity = 0;
		OutItems = 0;
		const int32 Size = Inventory->GetSizeLinear();
		for (int32 Index = 0; Index < Size; ++Index)
		{
			if (OnlySlot != INDEX_NONE && Index != OnlySlot)
			{
				continue;
			}
			++Slots;
			FInventoryStack Stack;
			if (!Inventory->GetStackFromIndex(Index, Stack) || !Stack.HasItems())
			{
				continue;
			}
			const TSubclassOf<UFGItemDescriptor> ItemClass = Stack.Item.GetItemClass();
			int64 Capacity = Inventory->GetSlotSize(Index, ItemClass);
			if (Capacity <= 0)
			{
				Capacity = UFGItemDescriptor::GetStackSize(ItemClass);
			}
			const int64 Items = Stack.NumItems;
			if (Capacity <= 0)
			{
				Capacity = Items; // unknown slot size: count the slot as full
			}
			OutItems += Items;
			LastItems = Items;
			LastCapacity = Capacity;
			Filled += Items >= Capacity ? FillScale : Items * FillScale / Capacity;
		}
		if (Slots == 0)
		{
			return false;
		}
		OutFill = Slots == 1
			? static_cast<uint8>(slg::host::fullness(LastItems, LastCapacity))
			: static_cast<uint8>(slg::host::fullness(Filled, Slots * FillScale));
		return true;
	}

	/** ">=80" or "<60" (items). */
	bool ParseThreshold(const FString& Text, int32& OutThreshold, bool& bOutBelow)
	{
		if (Text.StartsWith(TEXT(">=")))
		{
			bOutBelow = false;
			return ParseInt(Text.RightChop(2), 0, 1000000000, OutThreshold);
		}
		if (Text.StartsWith(TEXT("<")))
		{
			bOutBelow = true;
			return ParseInt(Text.RightChop(1), 0, 1000000000, OutThreshold);
		}
		return false;
	}

	/** 0.4: ">=80%" or "<20%" (the % is optional), 0..Max. */
	bool ParsePercent(const FString& Text, int32 Max, int32& OutPercent, bool& bOutBelow)
	{
		const FString Plain = Text.EndsWith(TEXT("%")) ? Text.LeftChop(1) : Text;
		return ParseThreshold(Plain, OutPercent, bOutBelow) && OutPercent <= Max;
	}

	/** m^3 (float, as the reservoir reports it) to whole litres; NaN or negative is 0. */
	int64 ToLitres(float CubicMeters)
	{
		const double Litres = static_cast<double>(CubicMeters) * 1000.0;
		if (!FMath::IsFinite(Litres) || Litres <= 0.0)
		{
			return 0;
		}
		return static_cast<int64>(FMath::RoundToDouble(FMath::Min(Litres, 1.0e15)));
	}

	/** Every rule of the splitter pointed at one output. "None" rules are dropped: they would block that output. */
	TArray<FSplitterSortRule> RedirectRules(const TArray<FSplitterSortRule>& Rules, int32 Output)
	{
		TArray<FSplitterSortRule> Redirected;
		for (const FSplitterSortRule& Rule : Rules)
		{
			const UClass* ItemClass = Rule.ItemClass.Get();
			if (ItemClass == nullptr || ItemClass->IsChildOf(UFGNoneDescriptor::StaticClass()))
			{
				continue;
			}
			bool bAlreadyThere = false;
			for (const FSplitterSortRule& Kept : Redirected)
			{
				bAlreadyThere = bAlreadyThere || Kept.ItemClass == Rule.ItemClass;
			}
			if (!bAlreadyThere)
			{
				Redirected.Add(FSplitterSortRule(Rule.ItemClass, Output));
			}
		}
		return Redirected;
	}

	bool SameRules(const TArray<FSplitterSortRule>& Left, const TArray<FSplitterSortRule>& Right)
	{
		if (Left.Num() != Right.Num())
		{
			return false;
		}
		for (int32 Index = 0; Index < Left.Num(); ++Index)
		{
			if (Left[Index].ItemClass != Right[Index].ItemClass || Left[Index].OutputIndex != Right[Index].OutputIndex)
			{
				return false;
			}
		}
		return true;
	}

	/** "[Coal -> 1] [WildCard -> 0]": the class names and OutputIndex values, to calibrate left/center/right in game. */
	FString DescribeRules(const TArray<FSplitterSortRule>& Rules)
	{
		if (Rules.Num() == 0)
		{
			return TEXT("(no rules)");
		}
		TArray<FString> Parts;
		for (const FSplitterSortRule& Rule : Rules)
		{
			Parts.Add(FString::Printf(TEXT("[%s -> %d]"), *ShortClassName(Rule.ItemClass.Get()), Rule.OutputIndex));
		}
		return FString::Join(Parts, TEXT(" "));
	}

	/** Splitter outputs as FSplitterSortRule::OutputIndex: 0 left, 1 center, 2 right (not verified in game). */
	bool ParseSplitterOutput(const FString& Text, int32& Out)
	{
		const FString Lower = Text.ToLower();
		if (Lower == TEXT("left")) { Out = 0; return true; }
		if (Lower == TEXT("center") || Lower == TEXT("centre") || Lower == TEXT("middle")) { Out = 1; return true; }
		if (Lower == TEXT("right")) { Out = 2; return true; }
		return ParseInt(Text, 0, 2, Out);
	}

	const TCHAR* SplitterOutputName(int32 Output)
	{
		switch (Output)
		{
		case 0: return TEXT("left");
		case 1: return TEXT("center");
		case 2: return TEXT("right");
		default: return TEXT("?");
		}
	}

	/**
	 * 0.4: the power circuit a building is on, valid for this tick only (resolve, use and drop). A factory uses its
	 * power info; anything else (poles, wall outlets) its first power connection that is on a circuit. Switches are
	 * refused by the commands: they sit between two circuits (use power0/power1).
	 */
	UFGPowerCircuit* CircuitOf(AFGBuildable* Building)
	{
		if (const AFGBuildableFactory* Factory = Cast<AFGBuildableFactory>(Building))
		{
			if (UFGPowerInfoComponent* Info = Factory->GetPowerInfo())
			{
				if (UFGPowerCircuit* Circuit = Info->GetPowerCircuit())
				{
					return Circuit;
				}
			}
		}
		TInlineComponentArray<UFGPowerConnectionComponent*> Connections(Building);
		for (UFGPowerConnectionComponent* Connection : Connections)
		{
			if (Connection != nullptr)
			{
				if (UFGPowerCircuit* Circuit = Connection->GetPowerCircuit())
				{
					return Circuit;
				}
			}
		}
		return nullptr;
	}

	/** 0.4: true for a building whose power circuit the battery, fuse and load sensors can read. */
	bool HasPowerCircuit(AFGBuildable* Building)
	{
		return !Building->IsA<AFGBuildableCircuitSwitch>() && CircuitOf(Building) != nullptr;
	}

	/** 0.4: part / whole as a percent threshold (15/0) or as fullness 0..15, in thousandths to keep the arithmetic integer. */
	uint8 PercentReading(double Part, double Whole, int32 Threshold, bool bBelow)
	{
		const double SafePart = FMath::IsFinite(Part) ? FMath::Max(Part, 0.0) : 0.0;
		const double SafeWhole = FMath::IsFinite(Whole) ? FMath::Max(Whole, 0.0) : 0.0;
		if (Threshold >= 0)
		{
			// part >= T% of whole  <=>  100 * part >= T * whole (a circuit with no capacity and no part is at 0 %).
			const bool bAtLeast = 100.0 * SafePart >= static_cast<double>(Threshold) * SafeWhole && !(SafeWhole <= 0.0 && SafePart <= 0.0 && Threshold > 0);
			return (bBelow ? !bAtLeast : bAtLeast) ? 15 : 0;
		}
		if (SafeWhole <= 0.0)
		{
			return SafePart > 0.0 ? 15 : 0;
		}
		return static_cast<uint8>(slg::host::fullness(static_cast<int64>(FMath::RoundToDouble(SafePart * 1000.0)),
			static_cast<int64>(FMath::RoundToDouble(SafeWhole * 1000.0))));
	}

	/**
	 * Standby only where pausing production means something: machines, generators and extractors. Storage, fluid
	 * buffers, train platforms and the trading post are factories too, but what a pause does there is unknown.
	 */
	bool HasStandby(const AFGBuildable* Building)
	{
		return Building->IsA<AFGBuildableManufacturer>() || Building->IsA<AFGBuildableGenerator>()
			|| Building->IsA<AFGBuildableResourceExtractorBase>();
	}

	/** What /logic can do with a building, for /logic buildings and /logic look. */
	FString Capabilities(AFGBuildable* Building)
	{
		TArray<FString> Parts;
		UFGInventoryComponent* Inventory = nullptr;
		int32 OnlySlot = INDEX_NONE;
		if (PickInventory(Building, false, Inventory, OnlySlot))
		{
			Parts.Add(TEXT("fill in"));
		}
		if (PickInventory(Building, true, Inventory, OnlySlot))
		{
			Parts.Add(TEXT("fill out"));
		}
		if (Building->IsA<AFGBuildablePipeReservoir>())
		{
			Parts.Add(TEXT("fluid"));
		}
		if (Building->IsA<AFGBuildableFactory>())
		{
			Parts.Add(TEXT("running"));
		}
		if (HasStandby(Building))
		{
			Parts.Add(TEXT("standby"));
		}
		if (HasPowerCircuit(Building))
		{
			Parts.Add(TEXT("battery fuse load"));
		}
		if (Building->IsA<AFGBuildablePipelinePump>())
		{
			Parts.Add(TEXT("flow valve"));
		}
		if (Building->IsA<AFGBuildableWidgetSign>())
		{
			Parts.Add(TEXT("sign"));
		}
		if (IsDockSite(Building))
		{
			Parts.Add(TEXT("docked"));
		}
		if (HasTransfer(Building))
		{
			Parts.Add(TEXT("transfer"));
		}
		if (HasLoadMode(Building))
		{
			Parts.Add(TEXT("loadmode"));
		}
		if (Building->IsA<AFGBuildableRailroadSignal>())
		{
			Parts.Add(TEXT("signal"));
		}
		if (Building->IsA<AFGBuildableRailroadSwitchControl>())
		{
			Parts.Add(TEXT("railswitch"));
		}
		if (Building->IsA<AFGBuildableElevator>())
		{
			Parts.Add(TEXT("elevator"));
		}
		if (Building->IsA<AFGBuildableDoor>())
		{
			Parts.Add(TEXT("door"));
		}
		if (Building->IsA<AFGBuildableManufacturer>())
		{
			Parts.Add(TEXT("recipe"));
		}
		if (Building->IsA<AFGBuildableGeneratorNuclear>())
		{
			Parts.Add(TEXT("nuclear"));
		}
		if (Building->IsA<AFGBuildableSplitterSmart>())
		{
			Parts.Add(TEXT("splitter"));
		}
		if (Building->IsA<AFGBuildableLightSource>() || Building->IsA<AFGBuildableLightsControlPanel>())
		{
			Parts.Add(TEXT("light"));
		}
		if (Building->IsA<AFGBuildableCircuitSwitch>())
		{
			Parts.Add(TEXT("lever power0 power1 switch"));
		}
		return FString::Join(Parts, TEXT(", "));
	}

	/** 0.6: the /logic add command that makes this part again (sensors and actuators are written from their link). */
	FString SpecCommand(const slg::Spec& Spec)
	{
		switch (Spec.kind)
		{
		case slg::Kind::Const: return FString::Printf(TEXT("add const %u"), static_cast<uint32>(Spec.p0));
		case slg::Kind::Gate:
		{
			if (Spec.p0 == 1 && Spec.p1 == 1 && Spec.p2 == 1)
			{
				return TEXT("add not");
			}
			const TCHAR* Op = Spec.p0 == 0 ? TEXT("and") : (Spec.p0 == 1 ? TEXT("or") : TEXT("xor"));
			const FString Name = Spec.p0 == 2 && Spec.p1 != 0 ? FString(TEXT("xnor")) : FString(Spec.p1 != 0 ? TEXT("n") : TEXT("")) + Op;
			return FString::Printf(TEXT("add %s %u"), *Name, static_cast<uint32>(Spec.p2));
		}
		case slg::Kind::Delay: return FString::Printf(TEXT("add delay %u"), static_cast<uint32>(Spec.p0));
		case slg::Kind::Compare: return Spec.p0 == 0 ? TEXT("add compare") : TEXT("add subtract");
		case slg::Kind::Latch: return TEXT("add latch");
		case slg::Kind::Toggle: return TEXT("add toggle");
		case slg::Kind::Clock: return FString::Printf(TEXT("add clock %u %u"), static_cast<uint32>(Spec.p0), static_cast<uint32>(Spec.p1));
		case slg::Kind::Edge: return Spec.p0 == 0 ? TEXT("add edge rising") : (Spec.p0 == 1 ? TEXT("add edge falling") : TEXT("add edge both"));
		case slg::Kind::Pulse: return FString::Printf(TEXT("add pulse %u"), static_cast<uint32>(Spec.p0));
		case slg::Kind::Counter:
			return FString::Printf(TEXT("add counter %u %s"), static_cast<uint32>(Spec.p0), Spec.p1 == 0 ? TEXT("clamp") : TEXT("wrap"));
		case slg::Kind::Random: return TEXT("add random");
		case slg::Kind::DLatch: return TEXT("add dlatch");
		case slg::Kind::Bit: return FString::Printf(TEXT("add bit %u"), static_cast<uint32>(Spec.p0));
		case slg::Kind::Sensor:
		case slg::Kind::Actuator:
			break;
		}
		return FString();
	}

	/** 0.6: a template name: letters, digits, - and _, at most 40, lower case. Empty when it has anything else. */
	FString TemplateName(const FString& Text)
	{
		if (Text.IsEmpty() || Text.Len() > 40)
		{
			return FString();
		}
		for (const TCHAR Char : Text)
		{
			if (!FChar::IsAlnum(Char) && Char != TEXT('-') && Char != TEXT('_'))
			{
				return FString();
			}
		}
		return Text.ToLower();
	}

	/** 0.6: where /logic export writes templates on the server (shared by every world of this server). */
	FString TemplateDir()
	{
		return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("SatisfactoryLogic"), TEXT("Templates"));
	}

	/** 0.6: a pin of a template line: %k is the output of the k-th part the template made, %k.n its input n. */
	FString TemplatePin(const slg::Pin& Pin, const TMap<uint32, int32>& Order)
	{
		const int32* K = Order.Find(static_cast<uint32>(Pin.component));
		if (K == nullptr)
		{
			return FString();
		}
		return Pin.index == slg::kOut ? FString::Printf(TEXT("%%%d"), *K) : FString::Printf(TEXT("%%%d.%u"), *K, static_cast<uint32>(Pin.index));
	}

	/** 0.6: the built-in templates: name, the arguments they take, what they do, and their lines ($n = argument n). */
	struct FSlgPreset
	{
		const TCHAR* Name;
		const TCHAR* Arguments;
		const TCHAR* What;
		TArray<const TCHAR*> Lines;
	};

	const TArray<FSlgPreset>& Presets()
	{
		static const TArray<FSlgPreset> List = {
			{ TEXT("hysteresis"), TEXT("<building> <low> <high> <switch>"),
				TEXT("turns the switch on when the building holds fewer than <low> items and off at <high> or more"),
				{ TEXT("sensor fill $1 <$2"), TEXT("sensor fill $1 >=$3"), TEXT("add latch"), TEXT("connect %1 %3.0"),
				  TEXT("connect %2 %3.1"), TEXT("actuator switch $4"), TEXT("connect %3 %4.0") } },
			{ TEXT("battery-backup"), TEXT("<pole or building> <low%> <high%> <switch>"),
				TEXT("turns the backup plant's switch on when the batteries fall below <low%> and off at <high%>"),
				{ TEXT("sensor battery $1 <$2"), TEXT("sensor battery $1 >=$3"), TEXT("add latch"), TEXT("connect %1 %3.0"),
				  TEXT("connect %2 %3.1"), TEXT("actuator switch $4"), TEXT("connect %3 %4.0") } },
			{ TEXT("blinker"), TEXT("<light>"), TEXT("blinks the light once a second"),
				{ TEXT("add clock 10 5"), TEXT("actuator light $1"), TEXT("connect %1 %2.0") } },
			{ TEXT("night-lights"), TEXT("<light or light panel>"), TEXT("turns the light on at night and off by day"),
				{ TEXT("sensor day"), TEXT("add not"), TEXT("connect %1 %2.0"), TEXT("actuator light $1"), TEXT("connect %2 %3.0") } },
			{ TEXT("unload-if-room"), TEXT("<freight platform or truck station> <container> <max items>"),
				TEXT("unloads while the container holds fewer than <max items>, else switches to loading"),
				{ TEXT("sensor fill $2 <$3"), TEXT("add not"), TEXT("connect %1 %2.0"), TEXT("actuator loadmode $1"),
				  TEXT("connect %2 %3.0") } },
		};
		return List;
	}

	/** 0.6: a stable key for a player (unique net id, else the name) and the name to show. */
	FString PlayerKey(const AFGPlayerController* Player)
	{
		const APlayerState* State = Player != nullptr ? Player->GetPlayerState<APlayerState>() : nullptr;
		if (State == nullptr)
		{
			return TEXT("(server)");
		}
		const FUniqueNetIdRepl& Id = State->GetUniqueId();
		return Id.IsValid() ? Id.ToString() : State->GetPlayerName();
	}

	FString PlayerLabel(const AFGPlayerController* Player)
	{
		const APlayerState* State = Player != nullptr ? Player->GetPlayerState<APlayerState>() : nullptr;
		return State != nullptr ? State->GetPlayerName() : FString(TEXT("(server)"));
	}

	TArray<FString> UsageLines()
	{
		return {
			TEXT("Satisfactory Logic 0.8.0 - signals are 0..15, one logic step every 0.1 s."),
			TEXT("/logic ui  -> the logic panel on screen (buttons, live values, a command box) | values  -> every part's value now"),
			TEXT("[building] = a /logic name, @n from /logic near, or nothing for the building you are looking at."),
			TEXT("/logic near [word] [metres] | buildings [word] | look | name <name> [building] | unname <name>"),
			TEXT("/logic sensor fill [in|out] [building] [>=N|<N]  -> how full (0-15), or 15/0 against N items"),
			TEXT("/logic sensor fluid [building] | running [building] | lever|power0|power1 [switch]  (switches: /logic switches)"),
			TEXT("/logic actuator standby [building] (runs while > 0) | light [building] | splitter left|center|right [building]"),
			TEXT("/logic actuator [switch] <switch name or @n>  -> turns a power switch on (>0) or off (0)"),
			TEXT("/logic sensor battery|load [building] [>=N%|<N%] | fuse [building]  -> the building's power circuit"),
			TEXT("/logic actuator fuse [building]  -> resets the blown fuse of its circuit when the signal goes from 0 to > 0"),
			TEXT("/logic sensor flow [pump or valve] [>=N%|<N%] | actuator valve [pump or valve]  -> 0 closed .. 15 fully open"),
			TEXT("/logic sensor day | hour [>=H|<H]  -> the clock | actuator sign [sign]  -> the value replaces {v} in the sign's texts"),
			TEXT("/logic sensor docked|transfer [station, platform, truck station or drone port]  -> 15 while docked / moving cargo"),
			TEXT("/logic sensor signal [rail signal] (15 = clear) | railswitch [switch] (its position) | depot <item> [>=N|<N]"),
			TEXT("/logic actuator loadmode [freight platform or truck station] (load > 0, unload 0) | railswitch [switch] (position)"),
			TEXT("/logic sensor sink [>=N%|<N%] | coupons [>=N|<N] | phase | players [>=N|<N] | elevator [elevator]  (its floor)"),
			TEXT("/logic actuator elevator [elevator]  -> sends the cabin to floor <signal> (0 the lowest) when the signal changes"),
			TEXT("/logic sensor door [door] (15 = open) | actuator door [open] [door]  -> locked with 0, automatic (or held open) when > 0"),
			TEXT("/logic sensor recipe <recipe> [machine] (15 = makes it) | nuclear [plant] (0 ok, 1 waste full, 2 fuel and waste differ)"),
			TEXT("/logic actuator recipe <r0>,<r1>,... [machine]  -> recipe number <signal>, set once the machine is empty (no spaces)"),
			TEXT("/logic actuator tx <channel> | sensor rx <channel>  -> wireless: rx reads the highest value sent on the channel"),
			TEXT("/logic sensor fill ... /N | depot <item> /N  -> one step every N items (0-15), for counts bigger than 15"),
			TEXT("/logic export <name> | import <name> [args] | preset [<name> args] | templates  -> save and reuse circuits"),
			TEXT("/logic permissions [everyone|owners|admins]  -> who may change the logic (admins change it)"),
			TEXT("/logic add const <0-15> | not | and|or|xor|nand|nor|xnor [inputs 1-8] | delay <1-255>"),
			TEXT("/logic add compare | subtract | latch | toggle | clock <period> <high>"),
			TEXT("/logic add edge [rising|falling|both] | pulse <steps 1-4096> | counter <max 1-15> [clamp|wrap] | random | dlatch | bit <0-3>"),
			TEXT("/logic connect #<from> #<to>.<input>   e.g. connect #1 #3.0 = output of part 1 to input 0 of part 3"),
			TEXT("/logic disconnect #a #b.n | remove #id | set #const <0-15>"),
			TEXT("/logic pulse #sensor | level #sensor  -> how a sensor is read (only the instant it changes, or its level); not the pulse part"),
			TEXT("/logic list | status | resync | clear confirm"),
		};
	}
}

ASatisfactoryLogicSubsystem::ASatisfactoryLogicSubsystem()
{
	ReplicationPolicy = ESubsystemReplicationPolicy::SpawnOnServer;
	PrimaryActorTick.bCanEverTick = false;
	LogicSaveVersion = CurrentLogicSaveVersion;
}

ASatisfactoryLogicSubsystem* ASatisfactoryLogicSubsystem::Get(UWorld* World)
{
	if (World == nullptr)
	{
		return nullptr;
	}
	USubsystemActorManager* Manager = World->GetSubsystem<USubsystemActorManager>();
	return Manager != nullptr ? Manager->GetSubsystemActor<ASatisfactoryLogicSubsystem>() : nullptr;
}

// -------------------------------------------------------------------------------------------------------------------
// Life cycle, save and load (spec 02 section 7.6)
// -------------------------------------------------------------------------------------------------------------------

void ASatisfactoryLogicSubsystem::BeginPlay()
{
	// AModSubsystem documents that BeginPlay and EndPlay overrides must call their Super.
	Super::BeginPlay();
	if (!HasAuthority())
	{
		return;
	}
	StartCore();
	TryRegisterHandler();
}

void ASatisfactoryLogicSubsystem::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnregisterHandler();
	DestroyCore();
	Super::EndPlay(EndPlayReason);
}

void ASatisfactoryLogicSubsystem::BeginDestroy()
{
	DestroyCore();
	Super::BeginDestroy();
}

void ASatisfactoryLogicSubsystem::StartCore()
{
	DestroyCore();
	bFrozen = false;
	FrozenReason.Reset();

	if (LogicSaveVersion > CurrentLogicSaveVersion)
	{
		// Saved by a newer Satisfactory Logic: the links may mean something this version does not know.
		bFrozen = true;
		FrozenReason = FString::Printf(TEXT("saved by a newer Satisfactory Logic (save format %d, this one reads up to %d)"),
			LogicSaveVersion, CurrentLogicSaveVersion);
		UE_LOG(LogSatisfactoryLogic, Error, TEXT("[SATLOGIC] event=Frozen reason=%s"), *FrozenReason);
		return;
	}

	FSlgRuntime* Fresh = new FSlgRuntime();
	if (SimulatorBlob.Num() > 0)
	{
		slg::Simulator Loaded;
		const slg::Status Status = slg::Simulator::decode(AsSpan(SimulatorBlob), slg::Limits{}, Loaded);
		if (Status != slg::Status::Ok)
		{
			// Spec 02 section 6.5: keep the blob untouched, run no logic, warn. Saving over it would destroy data.
			delete Fresh;
			bFrozen = true;
			FrozenReason = FString::Printf(TEXT("saved logic network unreadable (%s)"), StatusName(Status));
			UE_LOG(LogSatisfactoryLogic, Error, TEXT("[SATLOGIC] event=Frozen reason=%s bytes=%d"), *FrozenReason,
				SimulatorBlob.Num());
			return;
		}
		Fresh->Sim = std::move(Loaded);
	}
	Fresh->Attach();

	if (DriverBlob.Num() > 0)
	{
		const slg::Status Status = Fresh->Driver->decode(AsSpan(DriverBlob));
		if (Status != slg::Status::Ok)
		{
			// The pair was taken at different moments or is damaged: start the driver without it. Nothing is written
			// until the logic changes, because every actuator starts confirmed at its current command.
			UE_LOG(LogSatisfactoryLogic, Warning, TEXT("[SATLOGIC] event=DriverBlobIgnored status=%s"), StatusName(Status));
		}
	}
	Runtime = Fresh;

	UE_LOG(LogSatisfactoryLogic, Display,
		TEXT("[SATLOGIC] event=CoreStarted components=%d wires=%d sensors=%d actuators=%d tick=%llu bindings=%d"),
		static_cast<int32>(Runtime->Sim.netlist().components().size()), static_cast<int32>(Runtime->Sim.netlist().wires().size()),
		static_cast<int32>(Runtime->Sim.sensorIds().size()), static_cast<int32>(Runtime->Sim.actuatorIds().size()),
		static_cast<unsigned long long>(Runtime->Sim.tick()), Bindings.Num());
}

void ASatisfactoryLogicSubsystem::DestroyCore()
{
	delete Runtime;
	Runtime = nullptr;
}

void ASatisfactoryLogicSubsystem::PreSaveGame_Implementation(int32 saveVersion, int32 gameVersion)
{
	// Both blobs in the same instant, between factory calls (spec 02 section 7.6). A frozen world keeps its blob.
	if (Runtime != nullptr && !bFrozen)
	{
		SimulatorBlob = ToArray(Runtime->Sim.encode());
		DriverBlob = ToArray(Runtime->Driver->encode());
		LogicSaveVersion = CurrentLogicSaveVersion;
	}
}

void ASatisfactoryLogicSubsystem::PostSaveGame_Implementation(int32 saveVersion, int32 gameVersion)
{
}

void ASatisfactoryLogicSubsystem::PreLoadGame_Implementation(int32 saveVersion, int32 gameVersion)
{
}

void ASatisfactoryLogicSubsystem::PostLoadGame_Implementation(int32 saveVersion, int32 gameVersion)
{
	// The saved properties are in place now. If BeginPlay already built an empty core, rebuild it from the blobs.
	if (HasAuthority() && HasActorBegunPlay())
	{
		StartCore();
	}
}

void ASatisfactoryLogicSubsystem::GatherDependencies_Implementation(TArray<UObject*>& out_dependentObjects)
{
	// Nothing to add. SAVE_EMPTY_IMPLEMENTATION is not used because its version of this function is check(false).
}

bool ASatisfactoryLogicSubsystem::NeedTransform_Implementation()
{
	return false;
}

bool ASatisfactoryLogicSubsystem::ShouldSave_Implementation() const
{
	return true;
}

// -------------------------------------------------------------------------------------------------------------------
// Factory tick handler registration (transient: once per world, runtime-api C1)
// -------------------------------------------------------------------------------------------------------------------

void ASatisfactoryLogicSubsystem::TryRegisterHandler()
{
	if (bHandlerRegistered)
	{
		return;
	}
	UWorld* World = GetWorld();
	AFGBuildableSubsystem* BuildableSubsystem = World != nullptr ? AFGBuildableSubsystem::Get(World) : nullptr;
	if (BuildableSubsystem == nullptr)
	{
		++RegisterAttempts;
		if (World != nullptr && RegisterAttempts <= MaxRegisterAttempts)
		{
			World->GetTimerManager().SetTimerForNextTick(
				FTimerDelegate::CreateUObject(this, &ASatisfactoryLogicSubsystem::TryRegisterHandler));
		}
		else
		{
			UE_LOG(LogSatisfactoryLogic, Error, TEXT("[SATLOGIC] event=HandlerRegistration result=FAIL attempts=%d"),
				RegisterAttempts);
		}
		return;
	}

	TickHandler = NewObject<USatisfactoryLogicTickHandler>(World);
	TickHandler->SetOwnerSubsystem(this);
	IFGFactoryTickHandlerInterface* HandlerInterface = TickHandler.Get();
	BuildableSubsystem->AddFactoryTickHandler(HandlerInterface);
	RegisteredOn = BuildableSubsystem;
	bHandlerRegistered = true;
	UE_LOG(LogSatisfactoryLogic, Display, TEXT("[SATLOGIC] event=HandlerRegistered attempts=%d"), RegisterAttempts);
}

void ASatisfactoryLogicSubsystem::UnregisterHandler()
{
	AFGBuildableSubsystem* BuildableSubsystem = RegisteredOn.Get();
	if (BuildableSubsystem != nullptr && TickHandler != nullptr)
	{
		IFGFactoryTickHandlerInterface* HandlerInterface = TickHandler.Get();
		BuildableSubsystem->RemoveFactoryTickHandler(HandlerInterface);
	}
	RegisteredOn.Reset();
	bHandlerRegistered = false;
}

// -------------------------------------------------------------------------------------------------------------------
// The adapter call (spec 02 section 7.1)
// -------------------------------------------------------------------------------------------------------------------

bool ASatisfactoryLogicSubsystem::ReadSensor(const FSlgBinding& Binding, uint8& OutValue) const
{
	if (Binding.Source == ESlgSensorSource::Day || Binding.Source == ESlgSensorSource::Hour)
	{
		// 0.4: the world's clock; no building.
		const AFGTimeOfDaySubsystem* Time = AFGTimeOfDaySubsystem::Get(GetWorld());
		if (Time == nullptr)
		{
			return false;
		}
		if (Binding.Source == ESlgSensorSource::Day)
		{
			OutValue = Time->IsDay() ? 15 : 0;
			return true;
		}
		const int32 Hours = FMath::Clamp(Time->GetHours(), 0, 23);
		if (Binding.Threshold >= 0)
		{
			const bool bAtLeast = Hours >= Binding.Threshold;
			OutValue = (Binding.bBelowThreshold ? !bAtLeast : bAtLeast) ? 15 : 0;
		}
		else
		{
			OutValue = static_cast<uint8>(Hours / 2);
		}
		return true;
	}
	if (Binding.Source == ESlgSensorSource::Sink || Binding.Source == ESlgSensorSource::Coupons)
	{
		// 0.6: the AWESOME Sink's normal track (not the exploration one); no building.
		const AFGResourceSinkSubsystem* Sink = AFGResourceSinkSubsystem::Get(GetWorld());
		if (Sink == nullptr)
		{
			return false;
		}
		if (Binding.Source == ESlgSensorSource::Coupons)
		{
			OutValue = CountReading(Sink->GetNumCoupons(), Binding.Threshold, Binding.bBelowThreshold);
			return true;
		}
		OutValue = PercentReading(Sink->GetProgressionTowardsNextCoupon(EResourceSinkTrack::RST_Default), 1.0,
			Binding.Threshold, Binding.bBelowThreshold);
		return true;
	}
	if (Binding.Source == ESlgSensorSource::Phase)
	{
		const AFGGamePhaseManager* Phases = AFGGamePhaseManager::Get(GetWorld());
		if (Phases == nullptr || Phases->GetCurrentGamePhase() == nullptr)
		{
			return false;
		}
		OutValue = static_cast<uint8>(FMath::Clamp(Phases->GetGamePhaseIndexFromGamePhase(Phases->GetCurrentGamePhase()), 0, 15));
		return true;
	}
	if (Binding.Source == ESlgSensorSource::ChannelRx)
	{
		// 0.7: a wireless channel merges like a net: the highest value any tx output sends on it.
		uint8 Highest = 0;
		for (const FSlgBinding& Other : Bindings)
		{
			if (Other.Role == ESlgBindingRole::Actuator && Other.ActuatorKind == ESlgActuatorKind::ChannelTx && Other.Channel == Binding.Channel)
			{
				Highest = FMath::Max(Highest, Other.ChannelValue);
			}
		}
		OutValue = Highest;
		return true;
	}
	if (Binding.Source == ESlgSensorSource::Players)
	{
		const AGameStateBase* GameState = GetWorld() != nullptr ? GetWorld()->GetGameState() : nullptr;
		if (GameState == nullptr)
		{
			return false;
		}
		OutValue = CountReading(GameState->PlayerArray.Num(), Binding.Threshold, Binding.bBelowThreshold);
		return true;
	}
	if (Binding.Source == ESlgSensorSource::Depot)
	{
		// 0.5: one item in the dimensional depot; no building.
		const TSubclassOf<UFGItemDescriptor> Item = Binding.Item;
		AFGCentralStorageSubsystem* Depot = AFGCentralStorageSubsystem::Get(GetWorld());
		if (Depot == nullptr || Item == nullptr)
		{
			return false;
		}
		const int64 Count = FMath::Max(Depot->GetNumItemsFromCentralStorage(Item), 0);
		if (Binding.Scale > 0)
		{
			OutValue = static_cast<uint8>(FMath::Clamp<int64>(Count / Binding.Scale, 0, 15));
			return true;
		}
		if (Binding.Threshold >= 0)
		{
			const bool bTrue = Binding.bBelowThreshold ? Count < Binding.Threshold : Count >= Binding.Threshold;
			OutValue = bTrue ? 15 : 0;
			return true;
		}
		const int64 Limit = Depot->GetCentralStorageItemLimit(Item);
		OutValue = Limit > 0 ? static_cast<uint8>(slg::host::fullness(FMath::Min(Count, Limit), Limit)) : (Count > 0 ? 15 : 0);
		return true;
	}
	if (!UsesSwitch(Binding))
	{
		// 0.2 sensors read any building; a dismantled one gives no reading and the logic keeps the last value.
		AFGBuildable* Building = Binding.Target.Get();
		if (!IsValid(Building))
		{
			return false;
		}
		switch (Binding.Source)
		{
		case ESlgSensorSource::FillInput:
		case ESlgSensorSource::FillOutput:
		{
			UFGInventoryComponent* Inventory = nullptr;
			int32 OnlySlot = INDEX_NONE;
			uint8 Fill = 0;
			int64 Items = 0;
			if (!PickInventory(Building, Binding.Source == ESlgSensorSource::FillOutput, Inventory, OnlySlot)
				|| !ReadInventory(Inventory, OnlySlot, Fill, Items))
			{
				return false;
			}
			if (Binding.Scale > 0)
			{
				OutValue = static_cast<uint8>(FMath::Clamp<int64>(Items / Binding.Scale, 0, 15));
			}
			else if (Binding.Threshold < 0)
			{
				OutValue = Fill;
			}
			else
			{
				const bool bTrue = Binding.bBelowThreshold ? Items < Binding.Threshold : Items >= Binding.Threshold;
				OutValue = bTrue ? 15 : 0;
			}
			return true;
		}
		case ESlgSensorSource::Fluid:
		{
			const AFGBuildablePipeReservoir* Reservoir = Cast<AFGBuildablePipeReservoir>(Building);
			if (Reservoir == nullptr)
			{
				return false;
			}
			OutValue = static_cast<uint8>(slg::host::fullness(ToLitres(Reservoir->GetFluidContent()),
				ToLitres(Reservoir->GetFluidContentMax())));
			return true;
		}
		case ESlgSensorSource::Running:
		{
			const AFGBuildableFactory* Factory = Cast<AFGBuildableFactory>(Building);
			if (Factory == nullptr)
			{
				return false;
			}
			OutValue = Factory->IsProducing() ? 15 : 0;
			return true;
		}
		case ESlgSensorSource::Battery:
		case ESlgSensorSource::Fuse:
		case ESlgSensorSource::Load:
		{
			UFGPowerCircuit* Circuit = CircuitOf(Building);
			if (Circuit == nullptr)
			{
				return false; // not connected right now: keep the last value
			}
			if (Binding.Source == ESlgSensorSource::Fuse)
			{
				OutValue = Circuit->IsFuseTriggered() ? 15 : 0;
				return true;
			}
			if (Binding.Source == ESlgSensorSource::Battery)
			{
				const bool bBatteries = Circuit->HasBatteries();
				OutValue = PercentReading(bBatteries ? Circuit->GetBatterySumPowerStore() : 0.0,
					bBatteries ? Circuit->GetBatterySumPowerStoreCapacity() : 0.0, Binding.Threshold, Binding.bBelowThreshold);
				return true;
			}
			// The stats' current values (one snapshot for both), not the graph: its last point reads 0 until the
			// history has filled up.
			FPowerCircuitStats Stats;
			Circuit->GetStats(Stats);
			OutValue = PercentReading(Stats.PowerConsumed, Stats.PowerProductionCapacity, Binding.Threshold,
				Binding.bBelowThreshold);
			return true;
		}
		case ESlgSensorSource::Flow:
		{
			const AFGBuildablePipelinePump* Pump = Cast<AFGBuildablePipelinePump>(Building);
			if (Pump == nullptr)
			{
				return false;
			}
			OutValue = PercentReading(Pump->GetIndicatorFlowPct(), 1.0, Binding.Threshold, Binding.bBelowThreshold);
			return true;
		}
		case ESlgSensorSource::Docked:
		case ESlgSensorSource::Transfer:
		{
			bool bYes = false;
			if (!(Binding.Source == ESlgSensorSource::Docked ? ReadDocked(Building, bYes) : ReadTransfer(Building, bYes)))
			{
				return false;
			}
			OutValue = bYes ? 15 : 0;
			return true;
		}
		case ESlgSensorSource::RailSignal:
		{
			const AFGBuildableRailroadSignal* Signal = Cast<AFGBuildableRailroadSignal>(Building);
			if (Signal == nullptr)
			{
				return false;
			}
			// Clear (green) and Dock (the station entry telling the train to dock) both let the train go on.
			const ERailroadSignalAspect Aspect = Signal->GetAspect();
			OutValue = Aspect == ERailroadSignalAspect::RSA_Clear || Aspect == ERailroadSignalAspect::RSA_Dock ? 15 : 0;
			return true;
		}
		case ESlgSensorSource::Elevator:
		{
			const AFGBuildableElevator* Elevator = Cast<AFGBuildableElevator>(Building);
			if (Elevator == nullptr)
			{
				return false;
			}
			const int32 Floor = FloorsByHeight(Elevator).IndexOfByKey(Elevator->GetCurrentFloorStop());
			if (Floor == INDEX_NONE)
			{
				return false; // between floors: keep the last value
			}
			OutValue = static_cast<uint8>(FMath::Clamp(Floor, 0, 15));
			return true;
		}
		case ESlgSensorSource::Door:
		{
			const AFGBuildableDoor* Door = Cast<AFGBuildableDoor>(Building);
			bool bOpen = false;
			if (Door == nullptr || !ReadDoorOpen(Door, bOpen))
			{
				return false;
			}
			OutValue = bOpen ? 15 : 0;
			return true;
		}
		case ESlgSensorSource::Nuclear:
		{
			const AFGBuildableGeneratorNuclear* Plant = Cast<AFGBuildableGeneratorNuclear>(Building);
			return Plant != nullptr && ReadNuclearWarning(Plant, OutValue);
		}
		case ESlgSensorSource::Recipe:
		{
			const AFGBuildableManufacturer* Machine = Cast<AFGBuildableManufacturer>(Building);
			if (Machine == nullptr || Binding.Recipes.Num() == 0 || Binding.Recipes[0].Get() == nullptr)
			{
				return false;
			}
			OutValue = Machine->GetCurrentRecipe().Get() == Binding.Recipes[0].Get() ? 15 : 0;
			return true;
		}
		case ESlgSensorSource::RailSwitch:
		{
			const AFGBuildableRailroadSwitchControl* Switch = Cast<AFGBuildableRailroadSwitchControl>(Building);
			if (Switch == nullptr)
			{
				return false;
			}
			OutValue = static_cast<uint8>(FMath::Clamp(Switch->GetSwitchPosition(), 0, 15));
			return true;
		}
		default:
			return false;
		}
	}

	AFGBuildableCircuitSwitch* Switch = Binding.Switch.Get();
	if (!IsValid(Switch))
	{
		return false;
	}
	if (Binding.Source == ESlgSensorSource::Lever)
	{
		OutValue = Switch->IsSwitchOn() ? 15 : 0;
		return true;
	}
	const int32 CircuitId = Binding.Source == ESlgSensorSource::PowerSide0 ? Switch->GetCircuitID0() : Switch->GetCircuitID1();
	AFGCircuitSubsystem* CircuitSubsystem = AFGCircuitSubsystem::Get(GetWorld());
	if (CircuitSubsystem == nullptr || CircuitId < 0)
	{
		return false;
	}
	// FindCircuit documents that the pointer is valid for this tick only: resolved, used and dropped here.
	UFGPowerCircuit* Circuit = CircuitSubsystem->FindCircuit<UFGPowerCircuit>(CircuitId);
	if (Circuit == nullptr)
	{
		return false;
	}
	OutValue = Circuit->HasPower() ? 15 : 0;
	return true;
}

bool ASatisfactoryLogicSubsystem::WriteActuator(FSlgBinding& Binding, uint8 Value)
{
	const bool bOn = Value > 0;
	if (Runtime == nullptr || !HasInputWire(Runtime->Sim, static_cast<slg::ComponentId>(Binding.ComponentId)))
	{
		// Nothing connected: a resync (or a disconnect) must not switch a circuit off, put a machine in standby or turn
		// a light off with the default 0. Acknowledged without writing; connecting an input delivers the real value.
		Binding.bWasOn = false; // a fuse reset sees the next connected high signal as a rise
		Binding.ChannelValue = 0; // a tx output with nothing connected sends 0
		return true;
	}
	if (Binding.ActuatorKind == ESlgActuatorKind::PowerSwitch)
	{
		AFGBuildableCircuitSwitch* Switch = Binding.Switch.Get();
		if (!IsValid(Switch) || !Switch->HasAuthority())
		{
			return false;
		}
		if (Switch->IsSwitchOn() != bOn)
		{
			Switch->SetSwitchOn(bOn);
		}
		return true;
	}

	if (Binding.ActuatorKind == ESlgActuatorKind::ChannelTx)
	{
		// 0.7: no building; the rx inputs read the value on the next frame.
		Binding.ChannelValue = Value;
		return true;
	}

	AFGBuildable* Building = Binding.Target.Get();
	if (!IsValid(Building) || !Building->HasAuthority())
	{
		return false;
	}
	switch (Binding.ActuatorKind)
	{
	case ESlgActuatorKind::Standby:
	{
		// Signal > 0: the machine runs; 0: standby (production paused).
		AFGBuildableFactory* Factory = Cast<AFGBuildableFactory>(Building);
		if (Factory == nullptr)
		{
			return false;
		}
		if (Factory->IsProductionPaused() == bOn)
		{
			Factory->SetIsProductionPaused(!bOn);
		}
		return true;
	}
	case ESlgActuatorKind::Light:
	{
		if (AFGBuildableLightSource* Light = Cast<AFGBuildableLightSource>(Building))
		{
			if (Light->IsLightEnabled() != bOn)
			{
				Light->SetLightEnabled(bOn);
			}
			return true;
		}
		if (AFGBuildableLightsControlPanel* Panel = Cast<AFGBuildableLightsControlPanel>(Building))
		{
			if (Panel->IsLightEnabled() != bOn)
			{
				Panel->SetLightEnabled(bOn);
			}
			return true;
		}
		return false;
	}
	case ESlgActuatorKind::Splitter:
	{
		AFGBuildableSplitterSmart* Splitter = Cast<AFGBuildableSplitterSmart>(Building);
		if (Splitter == nullptr)
		{
			return false;
		}
		if (!bOn)
		{
			if (Binding.bSplitterOverride)
			{
				Splitter->SetSortRules(Binding.SavedSortRules);
				Binding.bSplitterOverride = false;
				Binding.SavedSortRules.Reset();
			}
			return true;
		}
		// Capture the player's rules only when the override starts: a resync re-delivers "> 0" while it is active.
		if (!Binding.bSplitterOverride)
		{
			Binding.SavedSortRules = Splitter->GetSortRules();
		}
		const TArray<FSplitterSortRule> Redirected = RedirectRules(Binding.SavedSortRules, Binding.SplitterOutput);
		if (Redirected.Num() == 0)
		{
			UE_LOG(LogSatisfactoryLogic, Warning, TEXT("[SATLOGIC] event=SplitterWithoutRules splitter=%s"),
				*Splitter->GetName());
			if (!Binding.bSplitterOverride)
			{
				Binding.SavedSortRules.Reset();
			}
			return true;
		}
		Binding.bSplitterOverride = true;
		if (!SameRules(Splitter->GetSortRules(), Redirected))
		{
			Splitter->SetSortRules(Redirected);
		}
		return true;
	}
	case ESlgActuatorKind::FuseReset:
	{
		// Only 0 -> >0 does something: holding the signal high (or moving it between values above 0) does not keep
		// resetting a fuse that blows again.
		const bool bRise = bOn && !Binding.bWasOn;
		if (bRise)
		{
			UFGPowerCircuit* Circuit = CircuitOf(Building);
			if (Circuit == nullptr)
			{
				return false; // not on a circuit right now: keep the rise, the driver offers it again
			}
			if (Circuit->IsFuseTriggered())
			{
				Circuit->ResetFuse(nullptr);
			}
		}
		Binding.bWasOn = bOn;
		return true;
	}
	case ESlgActuatorKind::Valve:
	{
		AFGBuildablePipelinePump* Pump = Cast<AFGBuildablePipelinePump>(Building);
		if (Pump == nullptr)
		{
			return false;
		}
		// 15 is "fully open" (-1, the pump's own maximum); below that a share of the maximum, 0 closed.
		const float Limit = Value >= 15 ? -1.0f : Pump->GetDefaultFlowLimit() * static_cast<float>(Value) / 15.0f;
		if (!FMath::IsNearlyEqual(Pump->GetUserFlowLimit(), Limit))
		{
			Pump->SetUserFlowLimit(Limit);
		}
		return true;
	}
	case ESlgActuatorKind::Sign:
	{
		AFGBuildableWidgetSign* Sign = Cast<AFGBuildableWidgetSign>(Building);
		if (Sign == nullptr || Binding.SignKeys.Num() == 0 || Binding.SignKeys.Num() != Binding.SignTemplates.Num())
		{
			return false;
		}
		// Every write makes each client redraw the sign: at most twice a second. A put-off write is not a failure;
		// the driver offers the latest value again on the next call.
		const double Now = GetWorld() != nullptr ? GetWorld()->GetTimeSeconds() : 0.0;
		if (Binding.LastWriteSeconds >= 0.0 && Now - Binding.LastWriteSeconds < 0.5)
		{
			Binding.bDeferred = true;
			return false;
		}
		Binding.LastWriteSeconds = Now;
		FPrefabSignData Data;
		Sign->GetSignPrefabData(Data);
		const FString Number = FString::Printf(TEXT("%u"), static_cast<uint32>(Value));
		for (int32 Index = 0; Index < Binding.SignKeys.Num(); ++Index)
		{
			Data.TextElementData.Add(Binding.SignKeys[Index], Binding.SignTemplates[Index].Replace(TEXT("{v}"), *Number));
		}
		Sign->SetPrefabSignData(Data);
		return true;
	}
	case ESlgActuatorKind::LoadMode:
	{
		// 0.5: > 0 loads, 0 unloads; written only when it differs, so a player can still flip it between changes.
		if (AFGBuildableTrainPlatformCargo* Platform = Cast<AFGBuildableTrainPlatformCargo>(Building))
		{
			if (Platform->GetIsInLoadMode() != bOn)
			{
				Platform->SetIsInLoadMode(bOn);
			}
			return true;
		}
		if (AFGBuildableDockingStation* Station = Cast<AFGBuildableDockingStation>(Building))
		{
			if (Station->GetIsInLoadMode() != bOn)
			{
				Station->SetIsInLoadMode(bOn);
			}
			return true;
		}
		return false;
	}
	case ESlgActuatorKind::RailSwitch:
	{
		// 0.5: position = the signal, capped at the last track. Self-driving trains still set switches on their own
		// route; the logic only writes when its signal changes, so it does not fight them.
		AFGBuildableRailroadSwitchControl* Switch = Cast<AFGBuildableRailroadSwitchControl>(Building);
		if (Switch == nullptr)
		{
			return false;
		}
		const int32 Positions = FMath::Max(Switch->GetNumSwitchPositions(), 1);
		const int32 Position = FMath::Clamp(static_cast<int32>(Value), 0, Positions - 1);
		if (Switch->GetSwitchPosition() != Position)
		{
			// Never move it under a train: put the write off (not a failure) until the junction is clear.
			for (const UFGRailroadTrackConnectionComponent* Connection : Switch->GetControlledConnections())
			{
				if (Connection != nullptr && !Connection->IsSwitchClear())
				{
					Binding.bDeferred = true;
					return false;
				}
			}
			Switch->SetSwitchPosition(Position);
		}
		return true;
	}
	case ESlgActuatorKind::ElevatorCall:
	{
		// 0.6: floor = the signal, capped at the top floor; the cabin goes there like a call from a floor button.
		AFGBuildableElevator* Elevator = Cast<AFGBuildableElevator>(Building);
		if (Elevator == nullptr)
		{
			return false;
		}
		const TArray<AFGBuildableElevatorFloorStop*> Floors = FloorsByHeight(Elevator);
		if (Floors.Num() == 0)
		{
			return false;
		}
		AFGBuildableElevatorFloorStop* Target = Floors[FMath::Clamp(static_cast<int32>(Value), 0, Floors.Num() - 1)];
		if (Elevator->GetCurrentFloorStop() != Target)
		{
			Elevator->RequestGotoFloorStop(Target);
		}
		return true;
	}
	case ESlgActuatorKind::Door:
	{
		// 0.7: 0 locks the door; > 0 lets people through (automatic) or holds it open.
		AFGBuildableDoor* Door = Cast<AFGBuildableDoor>(Building);
		if (Door == nullptr)
		{
			return false;
		}
		const EDoorConfiguration Wanted = Value == 0 ? EDoorConfiguration::DC_Closed
			: (Binding.bDoorStaysOpen ? EDoorConfiguration::DC_Open : EDoorConfiguration::DC_Auto);
		return WriteDoorConfiguration(Door, Wanted);
	}
	case ESlgActuatorKind::Recipe:
	{
		// 0.7: SetRecipe leaves the items to the caller, so the change waits (deferred, not a failure) until the
		// machine's input and output inventories are empty; it never throws items away.
		AFGBuildableManufacturer* Machine = Cast<AFGBuildableManufacturer>(Building);
		if (Machine == nullptr || Binding.Recipes.Num() == 0)
		{
			return false;
		}
		UClass* Wanted = Binding.Recipes[FMath::Clamp(static_cast<int32>(Value), 0, Binding.Recipes.Num() - 1)].Get();
		if (Wanted == nullptr)
		{
			return false;
		}
		if (Machine->GetCurrentRecipe().Get() == Wanted)
		{
			return true;
		}
		const UFGInventoryComponent* Input = Machine->GetInputInventory();
		const UFGInventoryComponent* Output = Machine->GetOutputInventory();
		if ((Input != nullptr && !Input->IsEmpty()) || (Output != nullptr && !Output->IsEmpty()))
		{
			Binding.bDeferred = true;
			return false;
		}
		Machine->SetRecipe(Wanted);
		return true;
	}
	default:
		return false;
	}
}

void ASatisfactoryLogicSubsystem::ApplyPendingRestores()
{
	for (const FSlgBinding& Released : PendingRestores)
	{
		AFGBuildableSplitterSmart* Splitter = Cast<AFGBuildableSplitterSmart>(Released.Target.Get());
		if (IsValid(Splitter) && Splitter->HasAuthority())
		{
			Splitter->SetSortRules(Released.SavedSortRules);
		}
	}
	PendingRestores.Reset();
}

void ASatisfactoryLogicSubsystem::OnPreFactoryTick(AFGBuildableSubsystem* /*BuildableSubsystem*/, float DeltaSeconds)
{
	++FactoryCalls;
	// 1. Authority, a core to run and a readable save.
	if (!HasAuthority() || Runtime == nullptr || bFrozen)
	{
		return;
	}

	// Splitters whose actuator was removed get their own rules back (writes happen only here, spec 02 section 7.1).
	if (PendingRestores.Num() > 0)
	{
		ApplyPendingRestores();
	}

	// 3. The only float in the adapter: dt in whole microseconds; NaN or negative is 0.
	const double Dt = static_cast<double>(DeltaSeconds);
	uint32 DtMicros = 0;
	if (FMath::IsFinite(Dt) && Dt > 0.0)
	{
		DtMicros = static_cast<uint32>(FMath::Min(FMath::RoundToDouble(Dt * 1000000.0), 4294967295.0));
	}
	const std::uint32_t Steps = Runtime->Pacer->advance(DtMicros, false);
	if (Steps == 0)
	{
		return;
	}

	slg::host::FrameDriver& Driver = *Runtime->Driver;

	// 4. One reading per resolved sensor; no reading, no offer (the logic keeps the last good value). A pulse sensor
	// is offered only a change: the driver makes every offered reading a one-step pulse.
	for (FSlgBinding& Binding : Bindings)
	{
		uint8 Value = 0;
		if (Binding.Role != ESlgBindingRole::Sensor || !ReadSensor(Binding, Value))
		{
			continue;
		}
		if (Binding.bPulse)
		{
			const bool bChanged = Binding.LastReading >= 0 && Binding.LastReading != static_cast<int32>(Value);
			Binding.LastReading = Value;
			if (!bChanged)
			{
				continue;
			}
		}
		Driver.offer(static_cast<slg::ComponentId>(Binding.ComponentId), Value);
	}

	// 5. Run the steps.
	const slg::Status Status = Driver.runCall(Steps, DtMicros);
	if (Status == slg::Status::Ok)
	{
		// 6. Only changes are written, and only with authority on a switch that still exists.
		for (const slg::host::ActuatorChange& Change : Driver.changes())
		{
			FSlgBinding* Binding = FindBindingMutable(static_cast<int64>(Change.id));
			if (Binding == nullptr || Binding->Role != ESlgBindingRole::Actuator)
			{
				// An actuator that drives nothing: accept the value so it is not offered again on every call.
				Driver.acknowledge(Change.id);
				continue;
			}
			if (!WriteActuator(*Binding, Change.value))
			{
				if (!Binding->bDeferred)
				{
					++FailedWrites;
				}
				Binding->bDeferred = false;
				continue;
			}
			Driver.acknowledge(Change.id);
		}
	}
	else
	{
		UE_LOG(LogSatisfactoryLogic, Warning, TEXT("[SATLOGIC] event=RunCallFailed status=%s"), StatusName(Status));
	}
	// 7.
	Driver.endCall();
}

// -------------------------------------------------------------------------------------------------------------------
// Bindings
// -------------------------------------------------------------------------------------------------------------------

const FSlgBinding* ASatisfactoryLogicSubsystem::FindBinding(int64 ComponentId) const
{
	for (const FSlgBinding& Binding : Bindings)
	{
		if (Binding.ComponentId == ComponentId)
		{
			return &Binding;
		}
	}
	return nullptr;
}

FSlgBinding* ASatisfactoryLogicSubsystem::FindBindingMutable(int64 ComponentId)
{
	for (FSlgBinding& Binding : Bindings)
	{
		if (Binding.ComponentId == ComponentId)
		{
			return &Binding;
		}
	}
	return nullptr;
}

void ASatisfactoryLogicSubsystem::ReleaseBinding(const FSlgBinding& Binding)
{
	if (Binding.Role == ESlgBindingRole::Actuator && Binding.ActuatorKind == ESlgActuatorKind::Splitter
		&& Binding.bSplitterOverride)
	{
		PendingRestores.Add(Binding);
	}
}

void ASatisfactoryLogicSubsystem::RemoveBindingsOf(int64 ComponentId)
{
	for (const FSlgBinding& Binding : Bindings)
	{
		if (Binding.ComponentId == ComponentId)
		{
			ReleaseBinding(Binding);
		}
	}
	Bindings.RemoveAll([ComponentId](const FSlgBinding& Binding) { return Binding.ComponentId == ComponentId; });
	PartOwners.RemoveAll([ComponentId](const FSlgPartOwner& Entry) { return Entry.ComponentId == ComponentId; });
}

bool ASatisfactoryLogicSubsystem::IsAdmin(AFGPlayerController* Player) const
{
	if (Player == nullptr || Player->IsLocalController())
	{
		return true; // the server console, or the host of a listen server (a dedicated server has no local player)
	}
	if (Player->GetDSPrivilegeLevel() == EPrivilegeLevel::Administrator)
	{
		return true;
	}
	const AFGPlayerState* State = Player->GetPlayerState<AFGPlayerState>();
	return State != nullptr && State->IsServerAdmin();
}

void ASatisfactoryLogicSubsystem::RecordOwner(int64 ComponentId, AFGPlayerController* Player)
{
	FSlgPartOwner Entry;
	Entry.ComponentId = ComponentId;
	Entry.OwnerId = PlayerKey(Player);
	Entry.OwnerName = PlayerLabel(Player);
	PartOwners.Add(Entry);
}

bool ASatisfactoryLogicSubsystem::CanTouch(int64 ComponentId, AFGPlayerController* Player) const
{
	if (Permission != ESlgPermission::Owners || IsAdmin(Player))
	{
		return true;
	}
	const FString Key = PlayerKey(Player);
	for (const FSlgPartOwner& Entry : PartOwners)
	{
		if (Entry.ComponentId == ComponentId)
		{
			return Entry.OwnerId == Key;
		}
	}
	return false; // made before 0.6 (no owner recorded): admins only
}

FString ASatisfactoryLogicSubsystem::LinkCommand(const FSlgBinding& Binding, bool& bOutNamed) const
{
	bOutNamed = true;
	AFGBuildable* Building = UsesSwitch(Binding) ? static_cast<AFGBuildable*>(Binding.Switch.Get()) : Binding.Target.Get();
	FString Ref;
	auto NeedRef = [&]() -> FString
	{
		Ref = IsValid(Building) ? NameOf(Building) : FString();
		if (Ref.IsEmpty())
		{
			bOutNamed = false;
			return TEXT(" @unnamed");
		}
		return TEXT(" ") + Ref;
	};
	auto Threshold = [&Binding](const TCHAR* Unit) -> FString
	{
		if (Binding.Scale > 0)
		{
			return FString::Printf(TEXT(" /%d"), Binding.Scale);
		}
		return Binding.Threshold < 0 ? FString()
			: FString::Printf(TEXT(" %s%d%s"), Binding.bBelowThreshold ? TEXT("<") : TEXT(">="), Binding.Threshold, Unit);
	};
	if (Binding.Role == ESlgBindingRole::Sensor)
	{
		switch (Binding.Source)
		{
		case ESlgSensorSource::Lever: return TEXT("sensor lever") + NeedRef();
		case ESlgSensorSource::PowerSide0: return TEXT("sensor power0") + NeedRef();
		case ESlgSensorSource::PowerSide1: return TEXT("sensor power1") + NeedRef();
		case ESlgSensorSource::FillInput: return TEXT("sensor fill in") + NeedRef() + Threshold(TEXT(""));
		case ESlgSensorSource::FillOutput: return TEXT("sensor fill out") + NeedRef() + Threshold(TEXT(""));
		case ESlgSensorSource::Fluid: return TEXT("sensor fluid") + NeedRef();
		case ESlgSensorSource::Running: return TEXT("sensor running") + NeedRef();
		case ESlgSensorSource::Battery: return TEXT("sensor battery") + NeedRef() + Threshold(TEXT("%"));
		case ESlgSensorSource::Fuse: return TEXT("sensor fuse") + NeedRef();
		case ESlgSensorSource::Load: return TEXT("sensor load") + NeedRef() + Threshold(TEXT("%"));
		case ESlgSensorSource::Flow: return TEXT("sensor flow") + NeedRef() + Threshold(TEXT("%"));
		case ESlgSensorSource::Day: return TEXT("sensor day");
		case ESlgSensorSource::Hour: return TEXT("sensor hour") + Threshold(TEXT(""));
		case ESlgSensorSource::Docked: return TEXT("sensor docked") + NeedRef();
		case ESlgSensorSource::Transfer: return TEXT("sensor transfer") + NeedRef();
		case ESlgSensorSource::RailSignal: return TEXT("sensor signal") + NeedRef();
		case ESlgSensorSource::RailSwitch: return TEXT("sensor railswitch") + NeedRef();
		case ESlgSensorSource::Depot:
			if (Binding.Item == nullptr)
			{
				bOutNamed = false;
				return TEXT("sensor depot @unknown-item");
			}
			return TEXT("sensor depot ") + Binding.Item.Get()->GetName() + Threshold(TEXT("")); // Desc_X_C: one item, always
		case ESlgSensorSource::Sink: return TEXT("sensor sink") + Threshold(TEXT("%"));
		case ESlgSensorSource::Coupons: return TEXT("sensor coupons") + Threshold(TEXT(""));
		case ESlgSensorSource::Phase: return TEXT("sensor phase");
		case ESlgSensorSource::Players: return TEXT("sensor players") + Threshold(TEXT(""));
		case ESlgSensorSource::Elevator: return TEXT("sensor elevator") + NeedRef();
		case ESlgSensorSource::Door: return TEXT("sensor door") + NeedRef();
		case ESlgSensorSource::Nuclear: return TEXT("sensor nuclear") + NeedRef();
		case ESlgSensorSource::ChannelRx: return TEXT("sensor rx ") + Binding.Channel;
		case ESlgSensorSource::Recipe:
			if (Binding.Recipes.Num() == 0 || Binding.Recipes[0].Get() == nullptr)
			{
				bOutNamed = false;
			}
			return TEXT("sensor recipe ") + RecipeToken(Binding.Recipes.Num() > 0 ? Binding.Recipes[0].Get() : nullptr) + NeedRef();
		}
		bOutNamed = false;
		return TEXT("sensor @unknown");
	}
	switch (Binding.ActuatorKind)
	{
	case ESlgActuatorKind::PowerSwitch: return TEXT("actuator switch") + NeedRef();
	case ESlgActuatorKind::Standby: return TEXT("actuator standby") + NeedRef();
	case ESlgActuatorKind::Splitter:
		return FString(TEXT("actuator splitter ")) + SplitterOutputName(Binding.SplitterOutput) + NeedRef();
	case ESlgActuatorKind::Light: return TEXT("actuator light") + NeedRef();
	case ESlgActuatorKind::FuseReset: return TEXT("actuator fuse") + NeedRef();
	case ESlgActuatorKind::Valve: return TEXT("actuator valve") + NeedRef();
	case ESlgActuatorKind::Sign: return TEXT("actuator sign") + NeedRef();
	case ESlgActuatorKind::LoadMode: return TEXT("actuator loadmode") + NeedRef();
	case ESlgActuatorKind::RailSwitch: return TEXT("actuator railswitch") + NeedRef();
	case ESlgActuatorKind::ElevatorCall: return TEXT("actuator elevator") + NeedRef();
	case ESlgActuatorKind::Door: return FString(Binding.bDoorStaysOpen ? TEXT("actuator door open") : TEXT("actuator door")) + NeedRef();
	case ESlgActuatorKind::ChannelTx: return TEXT("actuator tx ") + Binding.Channel;
	case ESlgActuatorKind::Recipe:
	{
		TArray<FString> Tokens;
		for (const TSubclassOf<UFGRecipe>& Recipe : Binding.Recipes)
		{
			if (Recipe.Get() == nullptr)
			{
				bOutNamed = false;
			}
			Tokens.Add(RecipeToken(Recipe.Get()));
		}
		return TEXT("actuator recipe ") + FString::Join(Tokens, TEXT(",")) + NeedRef();
	}
	}
	bOutNamed = false;
	return TEXT("actuator @unknown");
}

// -------------------------------------------------------------------------------------------------------------------
// Buildings
// -------------------------------------------------------------------------------------------------------------------

TArray<AFGBuildable*> ASatisfactoryLogicSubsystem::ListUsableBuildings() const
{
	TArray<AFGBuildable*> Usable;
	UWorld* World = GetWorld();
	AFGBuildableSubsystem* BuildableSubsystem = World != nullptr ? AFGBuildableSubsystem::Get(World) : nullptr;
	if (BuildableSubsystem == nullptr)
	{
		return Usable;
	}
	TArray<AFGBuildable*> All;
	BuildableSubsystem->GetTypedBuildable<AFGBuildable>(All);
	for (AFGBuildable* Building : All)
	{
		if (IsValid(Building) && IsUsableBuilding(Building))
		{
			Usable.Add(Building);
		}
	}
	return Usable;
}

AFGBuildable* ASatisfactoryLogicSubsystem::FindAimedBuilding(AFGPlayerController* Player, FString& OutError) const
{
	UWorld* World = GetWorld();
	if (!IsValid(Player) || World == nullptr)
	{
		OutError = TEXT("Only a player can aim at a building. Give a name or @n (see /logic near and /logic buildings).");
		return nullptr;
	}
	// Best effort: on a dedicated server the view point of a remote player is what the server last heard from it.
	FVector ViewLocation;
	FRotator ViewRotation;
	// The pawn's eyes first: its control rotation reaches the server with every move, and FGCharacterPlayer overrides
	// GetPawnViewLocation and GetViewRotation. The camera view point is the fallback when there is no pawn.
	if (APawn* Pawn = Player->GetPawn())
	{
		Pawn->GetActorEyesViewPoint(ViewLocation, ViewRotation);
	}
	else
	{
		Player->GetPlayerViewPoint(ViewLocation, ViewRotation);
	}
	const FVector TraceEnd = ViewLocation + ViewRotation.Vector() * MaxAimDistance;
	FCollisionQueryParams QueryParams(FName(TEXT("SatisfactoryLogicAim")), false, Player->GetPawn());
	FHitResult Hit;
	if (!World->LineTraceSingleByChannel(Hit, ViewLocation, TraceEnd, ECC_Visibility, QueryParams))
	{
		OutError = TEXT("You are not looking at anything within 50 m. Give a name or @n instead.");
		return nullptr;
	}
	AFGBuildable* Direct = Cast<AFGBuildable>(Hit.GetActor());
	if (IsValid(Direct) && IsUsableBuilding(Direct))
	{
		return Direct;
	}

	// Many buildings are drawn as instances, so the hit actor is not the building: look for one around the hit point.
	AFGBuildableSubsystem* BuildableSubsystem = AFGBuildableSubsystem::Get(World);
	if (BuildableSubsystem == nullptr)
	{
		OutError = TEXT("The building list is not available yet.");
		return nullptr;
	}
	const FVector ImpactPoint = Hit.ImpactPoint;
	auto Closest = [&ImpactPoint](const TArray<AFGBuildable*>& Candidates) -> AFGBuildable*
	{
		AFGBuildable* Found = nullptr;
		double FoundDistance = 0.0;
		for (AFGBuildable* Candidate : Candidates)
		{
			if (!IsValid(Candidate) || !IsUsableBuilding(Candidate))
			{
				continue;
			}
			const double Distance = FVector::DistSquared(Candidate->GetActorLocation(), ImpactPoint);
			if (Found == nullptr || Distance < FoundDistance)
			{
				Found = Candidate;
				FoundDistance = Distance;
			}
		}
		return Found;
	};
	TArray<AFGBuildable*> InBox;
	// The non-template overload: the template walks the octree inline and needs FBuildableOctreeSemantics, which the
	// game does not export (undefined symbol at link time).
	BuildableSubsystem->GetCollidingBuildablesInBoundingBox(InBox,
		FBox(ImpactPoint - FVector(AimBoxHalfSize), ImpactPoint + FVector(AimBoxHalfSize)));
	// No wider guess (0.2 took the nearest usable building within 8 m, which could be a neighbour of the wall or floor
	// you look at): better a refusal than an output wired to the wrong machine.
	AFGBuildable* Best = Closest(InBox);
	if (Best == nullptr)
	{
		OutError = TEXT("What you are looking at is not a building the logic can use. Try /logic near.");
	}
	return Best;
}

FString ASatisfactoryLogicSubsystem::NameOf(AFGBuildable* Building) const
{
	if (!IsValid(Building))
	{
		return FString();
	}
	for (const FSlgBuildingName& Entry : BuildingNames)
	{
		if (Entry.Building.Get() == Building)
		{
			return Entry.Name;
		}
	}
	// Execute_ on an object that does not implement the interface asserts: only switches (and drone ports) do.
	if (Building->GetClass()->ImplementsInterface(UFGBuildingTagInterface::StaticClass())
		&& IFGBuildingTagInterface::Execute_HasBuildingTag(Building))
	{
		return IFGBuildingTagInterface::Execute_GetBuildingTag(Building);
	}
	return FString();
}

FString ASatisfactoryLogicSubsystem::BuildingLabel(AFGBuildable* Building) const
{
	if (!IsValid(Building))
	{
		return TEXT("(building missing)");
	}
	const FString Named = NameOf(Building);
	return Named.IsEmpty()
		? FString::Printf(TEXT("%s [%s]"), *ShortClassName(Building->GetClass()), *Building->GetName())
		: FString::Printf(TEXT("%s \"%s\""), *ShortClassName(Building->GetClass()), *Named);
}

AFGBuildable* ASatisfactoryLogicSubsystem::FindBuilding(const FString& Query, AFGPlayerController* Player, FString& OutError) const
{
	if (Query.IsEmpty() || Query.Equals(TEXT("here"), ESearchCase::IgnoreCase))
	{
		return FindAimedBuilding(Player, OutError);
	}
	const TArray<AFGBuildable*> Usable = ListUsableBuildings();
	if (Query.StartsWith(TEXT("@")))
	{
		int32 Index = -1;
		if (ParseInt(Query.RightChop(1), 0, Usable.Num() - 1, Index))
		{
			return Usable[Index];
		}
		OutError = FString::Printf(TEXT("No building %s (there are %d; see /logic near or /logic buildings)."), *Query,
			Usable.Num());
		return nullptr;
	}
	TArray<AFGBuildable*> Exact;
	TArray<AFGBuildable*> Partial;
	for (AFGBuildable* Building : Usable)
	{
		const FString Named = NameOf(Building);
		if (Named.Equals(Query, ESearchCase::IgnoreCase) || Building->GetName() == Query)
		{
			Exact.Add(Building);
		}
		else if (!Named.IsEmpty() && Named.Contains(Query, ESearchCase::IgnoreCase))
		{
			Partial.Add(Building);
		}
	}
	const TArray<AFGBuildable*>& Pick = Exact.Num() > 0 ? Exact : Partial;
	if (Pick.Num() == 1)
	{
		return Pick[0];
	}
	OutError = Pick.Num() == 0
		? FString::Printf(TEXT("No building named \"%s\". Name one with /logic name <name> @n (see /logic near)."), *Query)
		: FString::Printf(TEXT("\"%s\" matches %d buildings; give each a different name."), *Query, Pick.Num());
	return nullptr;
}

FString ASatisfactoryLogicSubsystem::DescribeBinding(const FSlgBinding& Binding) const
{
	if (Binding.Role == ESlgBindingRole::Sensor)
	{
		if (UsesSwitch(Binding))
		{
			return FString::Printf(TEXT(" <- %s %s"), *SwitchLabel(Binding.Switch.Get()), SourceName(Binding.Source));
		}
		if (Binding.Source == ESlgSensorSource::Day)
		{
			return TEXT(" <- day (15 by day, 0 by night)");
		}
		if (Binding.Source == ESlgSensorSource::Hour)
		{
			return Binding.Threshold < 0 ? FString(TEXT(" <- hour of the day / 2 (0-11)"))
				: FString::Printf(TEXT(" <- hour of the day %s%d"), Binding.bBelowThreshold ? TEXT("<") : TEXT(">="), Binding.Threshold);
		}
		if (Binding.Source == ESlgSensorSource::Sink || Binding.Source == ESlgSensorSource::Coupons
			|| Binding.Source == ESlgSensorSource::Phase || Binding.Source == ESlgSensorSource::Players)
		{
			const bool bPercent = Binding.Source == ESlgSensorSource::Sink;
			const FString Threshold = Binding.Threshold < 0 ? FString()
				: FString::Printf(TEXT(" %s%d%s"), Binding.bBelowThreshold ? TEXT("<") : TEXT(">="), Binding.Threshold, bPercent ? TEXT("%") : TEXT(""));
			const TCHAR* What = Binding.Source == ESlgSensorSource::Sink ? TEXT("AWESOME Sink progress to the next coupon")
				: (Binding.Source == ESlgSensorSource::Coupons ? TEXT("AWESOME Sink coupons")
					: (Binding.Source == ESlgSensorSource::Phase ? TEXT("game phase (0 = first)") : TEXT("players connected")));
			return FString::Printf(TEXT(" <- %s%s"), What, *Threshold);
		}
		if (Binding.Source == ESlgSensorSource::Depot)
		{
			const FString ItemName = Binding.Item != nullptr ? UFGItemDescriptor::GetItemName(Binding.Item).ToString() : FString(TEXT("(item missing)"));
			if (Binding.Scale > 0)
			{
				return FString::Printf(TEXT(" <- dimensional depot: %s, one step every %d items"), *ItemName, Binding.Scale);
			}
			return Binding.Threshold < 0
				? FString::Printf(TEXT(" <- dimensional depot: %s, how full against its limit"), *ItemName)
				: FString::Printf(TEXT(" <- dimensional depot: %s %s%d items"), *ItemName, Binding.bBelowThreshold ? TEXT("<") : TEXT(">="),
					Binding.Threshold);
		}
		if (Binding.Source == ESlgSensorSource::ChannelRx)
		{
			return FString::Printf(TEXT(" <- channel %s (the highest value sent on it)"), *Binding.Channel);
		}
		if (Binding.Source == ESlgSensorSource::Recipe)
		{
			return FString::Printf(TEXT(" <- %s makes %s (15 yes, 0 no)"), *BuildingLabel(Binding.Target.Get()),
				*RecipeLabel(Binding.Recipes.Num() > 0 ? Binding.Recipes[0].Get() : nullptr));
		}
		if (Binding.Source == ESlgSensorSource::Nuclear)
		{
			return FString::Printf(TEXT(" <- warning of %s (0 none, 1 waste full, 2 fuel and waste differ)"), *BuildingLabel(Binding.Target.Get()));
		}
		const bool bPercent = Binding.Source == ESlgSensorSource::Battery || Binding.Source == ESlgSensorSource::Load
			|| Binding.Source == ESlgSensorSource::Flow;
		const FString Threshold = Binding.Scale > 0
			? FString::Printf(TEXT(", one step every %d items"), Binding.Scale)
			: (Binding.Threshold < 0
				? FString()
				: FString::Printf(TEXT(" %s%d%s"), Binding.bBelowThreshold ? TEXT("<") : TEXT(">="), Binding.Threshold,
					bPercent ? TEXT("%") : TEXT(" items")));
		return FString::Printf(TEXT(" <- %s of %s%s"), SourceName(Binding.Source), *BuildingLabel(Binding.Target.Get()),
			*Threshold);
	}
	switch (Binding.ActuatorKind)
	{
	case ESlgActuatorKind::PowerSwitch:
		return FString::Printf(TEXT(" -> %s"), *SwitchLabel(Binding.Switch.Get()));
	case ESlgActuatorKind::Standby:
		return FString::Printf(TEXT(" -> standby of %s (runs when > 0)"), *BuildingLabel(Binding.Target.Get()));
	case ESlgActuatorKind::Splitter:
		return FString::Printf(TEXT(" -> %s: everything to %s (OutputIndex %d) when > 0%s"),
			*BuildingLabel(Binding.Target.Get()), SplitterOutputName(Binding.SplitterOutput), Binding.SplitterOutput,
			Binding.bSplitterOverride ? TEXT(", ACTIVE") : TEXT(""));
	case ESlgActuatorKind::Light:
		return FString::Printf(TEXT(" -> light %s"), *BuildingLabel(Binding.Target.Get()));
	case ESlgActuatorKind::FuseReset:
		return FString::Printf(TEXT(" -> fuse reset of the circuit of %s (when it goes from 0 to > 0)"), *BuildingLabel(Binding.Target.Get()));
	case ESlgActuatorKind::Valve:
		return FString::Printf(TEXT(" -> flow limit of %s (0 closed, 15 fully open)"), *BuildingLabel(Binding.Target.Get()));
	case ESlgActuatorKind::Sign:
		return FString::Printf(TEXT(" -> sign %s (%d text%s with {v})"), *BuildingLabel(Binding.Target.Get()),
			Binding.SignKeys.Num(), Binding.SignKeys.Num() == 1 ? TEXT("") : TEXT("s"));
	case ESlgActuatorKind::LoadMode:
		return FString::Printf(TEXT(" -> load mode of %s (loads when > 0, unloads with 0)"), *BuildingLabel(Binding.Target.Get()));
	case ESlgActuatorKind::RailSwitch:
		return FString::Printf(TEXT(" -> rail switch %s (position = signal: 0 first track, 1 second...)"), *BuildingLabel(Binding.Target.Get()));
	case ESlgActuatorKind::ElevatorCall:
		return FString::Printf(TEXT(" -> elevator %s (goes to floor = signal, 0 the lowest)"), *BuildingLabel(Binding.Target.Get()));
	case ESlgActuatorKind::Door:
		return FString::Printf(TEXT(" -> door %s (locked with 0, %s when > 0)"), *BuildingLabel(Binding.Target.Get()),
			Binding.bDoorStaysOpen ? TEXT("held open") : TEXT("automatic"));
	case ESlgActuatorKind::ChannelTx:
		return FString::Printf(TEXT(" -> channel %s"), *Binding.Channel);
	case ESlgActuatorKind::Recipe:
	{
		TArray<FString> Names;
		for (int32 Index = 0; Index < Binding.Recipes.Num(); ++Index)
		{
			Names.Add(FString::Printf(TEXT("%d = %s"), Index, *RecipeLabel(Binding.Recipes[Index].Get())));
		}
		return FString::Printf(TEXT(" -> recipe of %s (%s; changes once the machine is empty)"), *BuildingLabel(Binding.Target.Get()),
			*FString::Join(Names, TEXT(", ")));
	}
	}
	return TEXT(" -> ?");
}

// -------------------------------------------------------------------------------------------------------------------
// /logic
// -------------------------------------------------------------------------------------------------------------------

TArray<FString> ASatisfactoryLogicSubsystem::ExecuteCommand(const TArray<FString>& Args, AFGPlayerController* Player)
{
	TArray<FString> Out;
	FString Verb = Args.Num() > 0 ? Args[0].ToLower() : FString(TEXT("help"));

	if (Verb == TEXT("help"))
	{
		return UsageLines();
	}
	if (!HasAuthority())
	{
		Out.Add(TEXT("The logic runs on the server only."));
		return Out;
	}
	if (bFrozen)
	{
		Out.Add(FString::Printf(TEXT("Logic is frozen: %s. Nothing runs and the saved data is kept as it is."), *FrozenReason));
		return Out;
	}
	if (Runtime == nullptr)
	{
		Out.Add(TEXT("The logic core is not running yet in this world."));
		return Out;
	}

	slg::Simulator& Sim = Runtime->Sim;
	slg::host::FrameDriver& Driver = *Runtime->Driver;
	UWorld* World = GetWorld();

	// 0.6: who may change what (/logic permissions). Looking is always allowed.
	const bool bLookOnly = Verb == TEXT("status") || Verb == TEXT("switches") || Verb == TEXT("buildings")
		|| Verb == TEXT("near") || Verb == TEXT("look") || Verb == TEXT("list") || Verb == TEXT("templates")
		|| Verb == TEXT("values") || Verb == TEXT("ui") || Verb == TEXT("panel")
		|| ((Verb == TEXT("permissions") || Verb == TEXT("preset")) && Args.Num() < 2);
	if (!bLookOnly && !IsAdmin(Player))
	{
		if (Permission == ESlgPermission::Admins || Verb == TEXT("permissions"))
		{
			Out.Add(TEXT("Only server admins can do that here (see /logic permissions)."));
			return Out;
		}
		if (Permission == ESlgPermission::Owners && (Verb == TEXT("clear") || Verb == TEXT("resync") || Verb == TEXT("unname")))
		{
			Out.Add(TEXT("Only server admins can do that while /logic permissions is owners."));
			return Out;
		}
	}
	// The reason a player may not touch a part (Owners mode), or empty when they may.
	auto Refusal = [this, Player](int64 Id) -> FString
	{
		if (CanTouch(Id, Player))
		{
			return FString();
		}
		for (const FSlgPartOwner& Entry : PartOwners)
		{
			if (Entry.ComponentId == Id)
			{
				return FString::Printf(TEXT("#%lld belongs to %s: only they or an admin can change it."), Id, *Entry.OwnerName);
			}
		}
		return FString::Printf(TEXT("#%lld was made before owners were recorded: only an admin can change it."), Id);
	};

	// Collects the vanilla power switches of the world (priority switches included: they are subclasses).
	auto ListSwitches = [World]()
	{
		TArray<AFGBuildableCircuitSwitch*> Switches;
		if (AFGBuildableSubsystem* Buildables = World != nullptr ? AFGBuildableSubsystem::Get(World) : nullptr)
		{
			Buildables->GetTypedBuildable<AFGBuildableCircuitSwitch>(Switches);
		}
		return Switches;
	};

	// "" or "here" (the switch the player looks at), "@n" (index of /logic switches), an exact name tag or /logic name,
	// a unique part of one, or an exact actor name.
	auto FindSwitch = [this, &ListSwitches, Player](const FString& Query, FString& Error) -> AFGBuildableCircuitSwitch*
	{
		if (Query.IsEmpty() || Query.Equals(TEXT("here"), ESearchCase::IgnoreCase))
		{
			AFGBuildable* Aimed = FindAimedBuilding(Player, Error);
			AFGBuildableCircuitSwitch* AimedSwitch = Cast<AFGBuildableCircuitSwitch>(Aimed);
			if (Aimed != nullptr && AimedSwitch == nullptr)
			{
				Error = FString::Printf(TEXT("%s is not a power switch."), *BuildingLabel(Aimed));
			}
			return AimedSwitch;
		}
		const TArray<AFGBuildableCircuitSwitch*> Switches = ListSwitches();
		if (Query.StartsWith(TEXT("@")))
		{
			int32 Index = -1;
			if (ParseInt(Query.RightChop(1), 0, Switches.Num() - 1, Index))
			{
				return Switches[Index];
			}
			Error = FString::Printf(TEXT("No switch %s (there are %d)."), *Query, Switches.Num());
			return nullptr;
		}
		TArray<AFGBuildableCircuitSwitch*> Exact;
		TArray<AFGBuildableCircuitSwitch*> Partial;
		for (AFGBuildableCircuitSwitch* Switch : Switches)
		{
			const FString Tag = IFGBuildingTagInterface::Execute_HasBuildingTag(Switch)
				? IFGBuildingTagInterface::Execute_GetBuildingTag(Switch)
				: FString();
			const FString Named = NameOf(Switch);
			if (Tag.Equals(Query, ESearchCase::IgnoreCase) || Named.Equals(Query, ESearchCase::IgnoreCase)
				|| Switch->GetName() == Query)
			{
				Exact.Add(Switch);
			}
			else if ((!Tag.IsEmpty() && Tag.Contains(Query, ESearchCase::IgnoreCase))
				|| (!Named.IsEmpty() && Named.Contains(Query, ESearchCase::IgnoreCase)))
			{
				Partial.Add(Switch);
			}
		}
		const TArray<AFGBuildableCircuitSwitch*>& Pick = Exact.Num() > 0 ? Exact : Partial;
		if (Pick.Num() == 1)
		{
			return Pick[0];
		}
		Error = Pick.Num() == 0
			? FString::Printf(TEXT("No power switch named \"%s\". Use /logic switches."), *Query)
			: FString::Printf(TEXT("\"%s\" matches %d switches; give each a different name."), *Query, Pick.Num());
		return nullptr;
	};

	auto Apply = [&Driver, &Out](const slg::EditBatch& Batch) -> bool
	{
		const slg::Status Status = Driver.apply(Batch);
		if (Status != slg::Status::Ok)
		{
			Out.Add(FString::Printf(TEXT("Refused: %s. Nothing changed."), StatusName(Status)));
			return false;
		}
		return true;
	};

	auto AddPart = [this, Player, &Sim, &Apply, &Out](const slg::Spec& Spec) -> slg::ComponentId
	{
		const std::uint16_t Seed = slg::restSeed(Spec);
		const slg::Status Valid = slg::validate(Spec, Seed, slg::Limits{});
		if (Valid != slg::Status::Ok)
		{
			Out.Add(FString::Printf(TEXT("Invalid part: %s."), StatusName(Valid)));
			return 0;
		}
		slg::EditBatch Batch = Sim.newBatch();
		const slg::ComponentId Id = Batch.add(Spec, Seed);
		if (!Apply(Batch))
		{
			return 0;
		}
		RecordOwner(static_cast<int64>(Id), Player);
		return Id;
	};

	// Args[From] .. Args[To - 1], joined with spaces (switch names may contain spaces).
	auto Between = [&Args](int32 From, int32 To)
	{
		TArray<FString> Parts;
		for (int32 Index = From; Index < To && Index < Args.Num(); ++Index)
		{
			Parts.Add(Args[Index]);
		}
		return FString::Join(Parts, TEXT(" "));
	};

	// Everything after Args[From].
	auto Rest = [&Between, &Args](int32 From)
	{
		return Between(From, Args.Num());
	};

	// Creates the sensor or actuator part of a link and stores the link; 0 when refused (the reason is in Out).
	auto AddLink = [this, &AddPart](FSlgBinding Link) -> slg::ComponentId
	{
		const slg::ComponentId Id = AddPart(Link.Role == ESlgBindingRole::Sensor ? slg::makeSensor() : slg::makeActuator());
		if (Id != 0)
		{
			Link.ComponentId = static_cast<int64>(Id);
			Bindings.Add(Link);
		}
		return Id;
	};

	if (Verb == TEXT("status"))
	{
		Out.Add(FString::Printf(TEXT("Logic tick %llu, %d parts, %d wires, %d inputs, %d outputs, %d links."),
			static_cast<unsigned long long>(Sim.tick()), static_cast<int32>(Sim.netlist().components().size()),
			static_cast<int32>(Sim.netlist().wires().size()), static_cast<int32>(Sim.sensorIds().size()),
			static_cast<int32>(Sim.actuatorIds().size()), Bindings.Num()));
		Out.Add(FString::Printf(TEXT("Factory calls %lld, dropped steps %llu, failed writes %lld, handler %s."),
			FactoryCalls, static_cast<unsigned long long>(Runtime->Pacer->droppedSteps()), FailedWrites,
			bHandlerRegistered ? TEXT("registered") : TEXT("NOT registered")));
		Out.Add(FString::Printf(TEXT("Named buildings %d, splitters waiting for their rules back %d, save format %d."),
			BuildingNames.Num(), PendingRestores.Num(), LogicSaveVersion));
		return Out;
	}

	if (Verb == TEXT("switches"))
	{
		const TArray<AFGBuildableCircuitSwitch*> Switches = ListSwitches();
		Out.Add(FString::Printf(TEXT("%d power switches:"), Switches.Num()));
		for (int32 Index = 0; Index < Switches.Num() && Index < MaxListedLines; ++Index)
		{
			Out.Add(FString::Printf(TEXT("@%d %s %s"), Index, *SwitchLabel(Switches[Index]),
				Switches[Index]->IsSwitchOn() ? TEXT("ON") : TEXT("off")));
		}
		return Out;
	}

	if (Verb == TEXT("buildings") || Verb == TEXT("near"))
	{
		const bool bNear = Verb == TEXT("near");
		const TArray<AFGBuildable*> Usable = ListUsableBuildings();
		int32 FilterTo = Args.Num();
		int32 Metres = 30;
		if (bNear && Args.Num() > 1 && ParseInt(Args[Args.Num() - 1], 1, 1000, Metres))
		{
			FilterTo = Args.Num() - 1;
		}
		const FString Filter = Between(1, FilterTo);
		FVector Origin = FVector::ZeroVector;
		if (bNear)
		{
			APawn* PlayerPawn = IsValid(Player) ? Player->GetPawn() : nullptr;
			if (!IsValid(PlayerPawn))
			{
				Out.Add(TEXT("/logic near needs a player in the world; use /logic buildings <word> instead."));
				return Out;
			}
			Origin = PlayerPawn->GetActorLocation();
		}
		const double MaxDistance = static_cast<double>(Metres) * 100.0;
		TArray<FSlgListedBuilding> Listed;
		for (int32 Index = 0; Index < Usable.Num(); ++Index)
		{
			AFGBuildable* Building = Usable[Index];
			if (!Filter.IsEmpty() && !ShortClassName(Building->GetClass()).Contains(Filter, ESearchCase::IgnoreCase)
				&& !NameOf(Building).Contains(Filter, ESearchCase::IgnoreCase))
			{
				continue;
			}
			const double Distance = bNear ? FVector::Dist(Building->GetActorLocation(), Origin) : 0.0;
			if (!bNear || Distance <= MaxDistance)
			{
				Listed.Add(FSlgListedBuilding{Index, Distance});
			}
		}
		if (bNear)
		{
			Listed.Sort([](const FSlgListedBuilding& A, const FSlgListedBuilding& B) { return A.Distance < B.Distance; });
		}
		Out.Add(bNear
			? FString::Printf(TEXT("%d buildings within %d m (the @n stays valid until something is built or dismantled):"),
				Listed.Num(), Metres)
			: FString::Printf(TEXT("%d of %d buildings:"), Listed.Num(), Usable.Num()));
		const TArray<AFGBuildableCircuitSwitch*> Switches = ListSwitches();
		for (int32 Line = 0; Line < Listed.Num() && Line < MaxListedLines; ++Line)
		{
			AFGBuildable* Building = Usable[Listed[Line].Index];
			// Switch commands number switches as /logic switches does; show that number too so a copied @n is right.
			AFGBuildableCircuitSwitch* AsSwitch = Cast<AFGBuildableCircuitSwitch>(Building);
			const FString SwitchIndex = AsSwitch != nullptr
				? FString::Printf(TEXT(" (as a switch: @%d of /logic switches)"), Switches.Find(AsSwitch))
				: FString();
			Out.Add(bNear
				? FString::Printf(TEXT("@%d %s, %d m: %s%s"), Listed[Line].Index, *BuildingLabel(Building),
					static_cast<int32>(Listed[Line].Distance / 100.0), *Capabilities(Building), *SwitchIndex)
				: FString::Printf(TEXT("@%d %s: %s%s"), Listed[Line].Index, *BuildingLabel(Building), *Capabilities(Building),
					*SwitchIndex));
		}
		if (Listed.Num() > MaxListedLines)
		{
			Out.Add(TEXT("... (list cut; add a word to filter, e.g. /logic near generator)"));
		}
		return Out;
	}

	if (Verb == TEXT("look"))
	{
		FString Error;
		AFGBuildable* Building = FindAimedBuilding(Player, Error);
		if (Building == nullptr)
		{
			Out.Add(Error);
			return Out;
		}
		AFGBuildableCircuitSwitch* AsSwitch = Cast<AFGBuildableCircuitSwitch>(Building);
		const FString SwitchIndex = AsSwitch != nullptr
			? FString::Printf(TEXT(" (as a switch: @%d of /logic switches)"), ListSwitches().Find(AsSwitch))
			: FString();
		Out.Add(FString::Printf(TEXT("@%d %s: %s%s"), ListUsableBuildings().Find(Building), *BuildingLabel(Building),
			*Capabilities(Building), *SwitchIndex));
		return Out;
	}

	if (Verb == TEXT("name"))
	{
		const FString NewName = Args.Num() > 1 ? Args[1] : FString();
		if (NewName.IsEmpty() || NewName.StartsWith(TEXT("@")) || NewName.StartsWith(TEXT("#"))
			|| NewName.Equals(TEXT("here"), ESearchCase::IgnoreCase))
		{
			Out.Add(TEXT("Usage: /logic name <name> [@n | here]  (one word; not starting with @ or #)"));
			return Out;
		}
		FString Error;
		AFGBuildable* Building = FindBuilding(Rest(2), Player, Error);
		if (Building == nullptr)
		{
			Out.Add(Error);
			return Out;
		}
		BuildingNames.RemoveAll([](const FSlgBuildingName& Entry) { return !IsValid(Entry.Building.Get()); });
		for (const FSlgBuildingName& Entry : BuildingNames)
		{
			if (Entry.Name.Equals(NewName, ESearchCase::IgnoreCase) && Entry.Building.Get() != Building)
			{
				Out.Add(FString::Printf(TEXT("\"%s\" is already the name of %s. /logic unname %s first."), *NewName,
					*BuildingLabel(Entry.Building.Get()), *NewName));
				return Out;
			}
		}
		// 0.6: renaming a named building is an unname in disguise, which owners mode keeps for admins.
		if (Permission == ESlgPermission::Owners && !IsAdmin(Player))
		{
			for (const FSlgBuildingName& Entry : BuildingNames)
			{
				if (Entry.Building.Get() == Building && !Entry.Name.Equals(NewName, ESearchCase::IgnoreCase))
				{
					Out.Add(FString::Printf(TEXT("%s is already called \"%s\"; only an admin can rename it while /logic permissions is owners."),
						*BuildingLabel(Building), *Entry.Name));
					return Out;
				}
			}
		}
		BuildingNames.RemoveAll([Building](const FSlgBuildingName& Entry) { return Entry.Building.Get() == Building; });
		FSlgBuildingName NewEntry;
		NewEntry.Name = NewName;
		NewEntry.Building = Building;
		BuildingNames.Add(NewEntry);
		Out.Add(FString::Printf(TEXT("Named %s."), *BuildingLabel(Building)));
		return Out;
	}

	if (Verb == TEXT("unname"))
	{
		const FString OldName = Rest(1);
		const int32 Removed = BuildingNames.RemoveAll([&OldName](const FSlgBuildingName& Entry)
		{
			return Entry.Name.Equals(OldName, ESearchCase::IgnoreCase);
		});
		Out.Add(Removed > 0 ? FString::Printf(TEXT("Name \"%s\" removed."), *OldName)
			: FString::Printf(TEXT("No building is named \"%s\"."), *OldName));
		return Out;
	}

	if (Verb == TEXT("sensor"))
	{
		const FString Kind = Args.Num() > 1 ? Args[1].ToLower() : FString();
		FSlgBinding Link;
		Link.Role = ESlgBindingRole::Sensor;
		FString Error;
		if (Kind == TEXT("lever") || Kind == TEXT("power0") || Kind == TEXT("power1"))
		{
			Link.Source = Kind == TEXT("lever") ? ESlgSensorSource::Lever
				: (Kind == TEXT("power0") ? ESlgSensorSource::PowerSide0 : ESlgSensorSource::PowerSide1);
			AFGBuildableCircuitSwitch* Switch = FindSwitch(Rest(2), Error);
			if (Switch == nullptr)
			{
				Out.Add(Error);
				return Out;
			}
			Link.Switch = Switch;
		}
		else if (Kind == TEXT("fill") || Kind == TEXT("fluid") || Kind == TEXT("running"))
		{
			int32 From = 2;
			int32 To = Args.Num();
			FString Side;
			if (Kind == TEXT("fill") && Args.Num() > From && (Args[From].ToLower() == TEXT("in") || Args[From].ToLower() == TEXT("out")))
			{
				Side = Args[From].ToLower();
				++From;
			}
			int32 Threshold = -1;
			bool bBelow = false;
			int32 Scale = 0;
			if (Kind == TEXT("fill") && To > From && ParseThreshold(Args[To - 1], Threshold, bBelow))
			{
				Link.Threshold = Threshold;
				Link.bBelowThreshold = bBelow;
				--To;
			}
			else if (Kind == TEXT("fill") && To > From && Args[To - 1].StartsWith(TEXT("/")))
			{
				if (!ParseInt(Args[To - 1].RightChop(1), 1, 1000000000, Scale))
				{
					Out.Add(FString::Printf(TEXT("\"%s\": use /N with N a number of items (1 or more)."), *Args[To - 1]));
					return Out;
				}
				Link.Scale = Scale;
				--To;
			}
			AFGBuildable* Building = FindBuilding(Between(From, To), Player, Error);
			if (Building == nullptr)
			{
				Out.Add(Error);
				return Out;
			}
			Link.Target = Building;
			if (Kind == TEXT("fill"))
			{
				UFGInventoryComponent* Inventory = nullptr;
				int32 OnlySlot = INDEX_NONE;
				const bool bHasInput = PickInventory(Building, false, Inventory, OnlySlot);
				const bool bHasOutput = PickInventory(Building, true, Inventory, OnlySlot);
				const bool bOutput = Side == TEXT("out") || (Side.IsEmpty() && !bHasInput);
				if (bOutput ? !bHasOutput : !bHasInput)
				{
					Out.Add(FString::Printf(TEXT("%s has no %s inventory the logic can read."), *BuildingLabel(Building),
						bOutput ? TEXT("output") : TEXT("input")));
					return Out;
				}
				Link.Source = bOutput ? ESlgSensorSource::FillOutput : ESlgSensorSource::FillInput;
			}
			else if (Kind == TEXT("fluid"))
			{
				if (!Building->IsA<AFGBuildablePipeReservoir>())
				{
					Out.Add(FString::Printf(TEXT("%s is not a fluid buffer."), *BuildingLabel(Building)));
					return Out;
				}
				Link.Source = ESlgSensorSource::Fluid;
			}
			else
			{
				if (!Building->IsA<AFGBuildableFactory>())
				{
					Out.Add(FString::Printf(TEXT("%s is not a machine."), *BuildingLabel(Building)));
					return Out;
				}
				Link.Source = ESlgSensorSource::Running;
			}
		}
		else if (Kind == TEXT("day") || Kind == TEXT("hour"))
		{
			if (Kind == TEXT("hour") && Args.Num() > 2)
			{
				int32 Hour = -1;
				bool bBelow = false;
				if (Args.Num() > 3 || !ParseThreshold(Args[2], Hour, bBelow) || Hour > 23)
				{
					Out.Add(TEXT("Usage: /logic sensor hour [>=H|<H]  (H is 0-23; without it the sensor reads the hour / 2)"));
					return Out;
				}
				Link.Threshold = Hour;
				Link.bBelowThreshold = bBelow;
			}
			Link.Source = Kind == TEXT("day") ? ESlgSensorSource::Day : ESlgSensorSource::Hour;
		}
		else if (Kind == TEXT("flow"))
		{
			int32 To = Args.Num();
			int32 Percent = -1;
			bool bBelow = false;
			if (To > 2 && ParsePercent(Args[To - 1], 100, Percent, bBelow))
			{
				Link.Threshold = Percent;
				Link.bBelowThreshold = bBelow;
				--To;
			}
			if (Percent < 0 && To > 2 && (Args[To - 1].StartsWith(TEXT(">=")) || Args[To - 1].StartsWith(TEXT("<"))))
			{
				Out.Add(FString::Printf(TEXT("\"%s\": use >=N%% or <N%% with N from 0 to %d."), *Args[To - 1],
					Kind == TEXT("load") ? 1000 : 100));
				return Out;
			}
			AFGBuildable* Building = FindBuilding(Between(2, To), Player, Error);
			if (Building == nullptr)
			{
				Out.Add(Error);
				return Out;
			}
			if (!Building->IsA<AFGBuildablePipelinePump>())
			{
				Out.Add(FString::Printf(TEXT("%s is not a pipeline pump or valve."), *BuildingLabel(Building)));
				return Out;
			}
			Link.Target = Building;
			Link.Source = ESlgSensorSource::Flow;
		}
		else if (Kind == TEXT("battery") || Kind == TEXT("fuse") || Kind == TEXT("load"))
		{
			int32 To = Args.Num();
			int32 Percent = -1;
			bool bBelow = false;
			// Load can pass 100 % (that is what blows the fuse), the battery charge cannot.
			if (Kind != TEXT("fuse") && To > 2 && ParsePercent(Args[To - 1], Kind == TEXT("load") ? 1000 : 100, Percent, bBelow))
			{
				Link.Threshold = Percent;
				Link.bBelowThreshold = bBelow;
				--To;
			}
			if (Percent < 0 && To > 2 && (Args[To - 1].StartsWith(TEXT(">=")) || Args[To - 1].StartsWith(TEXT("<"))))
			{
				Out.Add(FString::Printf(TEXT("\"%s\": use >=N%% or <N%% with N from 0 to %d."), *Args[To - 1],
					Kind == TEXT("load") ? 1000 : 100));
				return Out;
			}
			AFGBuildable* Building = FindBuilding(Between(2, To), Player, Error);
			if (Building == nullptr)
			{
				Out.Add(Error);
				return Out;
			}
			if (Building->IsA<AFGBuildableCircuitSwitch>())
			{
				Out.Add(FString::Printf(TEXT("%s is a power switch between two circuits: pick a building or pole on the side you want."),
					*BuildingLabel(Building)));
				return Out;
			}
			if (CircuitOf(Building) == nullptr)
			{
				Out.Add(FString::Printf(TEXT("%s is not on a power circuit."), *BuildingLabel(Building)));
				return Out;
			}
			Link.Target = Building;
			Link.Source = Kind == TEXT("battery") ? ESlgSensorSource::Battery
				: (Kind == TEXT("fuse") ? ESlgSensorSource::Fuse : ESlgSensorSource::Load);
		}
		else if (Kind == TEXT("docked") || Kind == TEXT("transfer") || Kind == TEXT("signal") || Kind == TEXT("railswitch"))
		{
			AFGBuildable* Building = FindBuilding(Rest(2), Player, Error);
			if (Building == nullptr)
			{
				Out.Add(Error);
				return Out;
			}
			if (Kind == TEXT("docked") && !IsDockSite(Building))
			{
				Out.Add(FString::Printf(TEXT("%s is not a train station, platform, truck station or drone port."), *BuildingLabel(Building)));
				return Out;
			}
			if (Kind == TEXT("transfer") && !HasTransfer(Building))
			{
				Out.Add(FString::Printf(TEXT("%s is not a freight platform, truck station or drone port."), *BuildingLabel(Building)));
				return Out;
			}
			if (Kind == TEXT("signal") && !Building->IsA<AFGBuildableRailroadSignal>())
			{
				Out.Add(FString::Printf(TEXT("%s is not a rail signal."), *BuildingLabel(Building)));
				return Out;
			}
			if (Kind == TEXT("railswitch") && !Building->IsA<AFGBuildableRailroadSwitchControl>())
			{
				Out.Add(FString::Printf(TEXT("%s is not a rail switch (look at the lever by the junction)."), *BuildingLabel(Building)));
				return Out;
			}
			Link.Target = Building;
			Link.Source = Kind == TEXT("docked") ? ESlgSensorSource::Docked
				: (Kind == TEXT("transfer") ? ESlgSensorSource::Transfer
					: (Kind == TEXT("signal") ? ESlgSensorSource::RailSignal : ESlgSensorSource::RailSwitch));
		}
		else if (Kind == TEXT("sink") || Kind == TEXT("coupons") || Kind == TEXT("phase") || Kind == TEXT("players"))
		{
			// 0.6: world-wide readings, no building. Sink takes a percent, coupons and players a count; phase nothing.
			if (Args.Num() > 2)
			{
				int32 Threshold = -1;
				bool bBelow = false;
				const bool bOk = Args.Num() == 3 && Kind != TEXT("phase")
					&& (Kind == TEXT("sink") ? ParsePercent(Args[2], 100, Threshold, bBelow) : ParseThreshold(Args[2], Threshold, bBelow));
				if (!bOk)
				{
					Out.Add(TEXT("Usage: /logic sensor sink [>=N%|<N%] | coupons [>=N|<N] | phase | players [>=N|<N]"));
					return Out;
				}
				Link.Threshold = Threshold;
				Link.bBelowThreshold = bBelow;
			}
			Link.Source = Kind == TEXT("sink") ? ESlgSensorSource::Sink
				: (Kind == TEXT("coupons") ? ESlgSensorSource::Coupons
					: (Kind == TEXT("phase") ? ESlgSensorSource::Phase : ESlgSensorSource::Players));
		}
		else if (Kind == TEXT("elevator"))
		{
			AFGBuildable* Building = FindBuilding(Rest(2), Player, Error);
			if (Building == nullptr)
			{
				Out.Add(Error);
				return Out;
			}
			if (!Building->IsA<AFGBuildableElevator>())
			{
				Out.Add(FString::Printf(TEXT("%s is not a personnel elevator (look at its shaft)."), *BuildingLabel(Building)));
				return Out;
			}
			Link.Target = Building;
			Link.Source = ESlgSensorSource::Elevator;
		}
		else if (Kind == TEXT("door"))
		{
			AFGBuildable* Building = FindBuilding(Rest(2), Player, Error);
			if (Building == nullptr)
			{
				Out.Add(Error);
				return Out;
			}
			if (!Building->IsA<AFGBuildableDoor>())
			{
				Out.Add(FString::Printf(TEXT("%s is not a door."), *BuildingLabel(Building)));
				return Out;
			}
			Link.Target = Building;
			Link.Source = ESlgSensorSource::Door;
		}
		else if (Kind == TEXT("rx"))
		{
			const FString Channel = Args.Num() == 3 ? TemplateName(Args[2]) : FString();
			if (Channel.IsEmpty())
			{
				Out.Add(TEXT("Usage: /logic sensor rx <channel>  (letters, digits, - and _; the channel of /logic actuator tx)"));
				return Out;
			}
			Link.Channel = Channel;
			Link.Source = ESlgSensorSource::ChannelRx;
		}
		else if (Kind == TEXT("nuclear"))
		{
			AFGBuildable* Building = FindBuilding(Rest(2), Player, Error);
			if (Building == nullptr)
			{
				Out.Add(Error);
				return Out;
			}
			if (!Building->IsA<AFGBuildableGeneratorNuclear>())
			{
				Out.Add(FString::Printf(TEXT("%s is not a nuclear power plant."), *BuildingLabel(Building)));
				return Out;
			}
			Link.Target = Building;
			Link.Source = ESlgSensorSource::Nuclear;
		}
		else if (Kind == TEXT("recipe"))
		{
			if (Args.Num() < 3)
			{
				Out.Add(TEXT("Usage: /logic sensor recipe <recipe> [machine]  e.g. /logic sensor recipe IronPlate (no spaces in the recipe)"));
				return Out;
			}
			AFGBuildable* Building = FindBuilding(Rest(3), Player, Error);
			if (Building == nullptr)
			{
				Out.Add(Error);
				return Out;
			}
			AFGBuildableManufacturer* Machine = Cast<AFGBuildableManufacturer>(Building);
			if (Machine == nullptr)
			{
				Out.Add(FString::Printf(TEXT("%s has no recipe to choose (only constructors, assemblers, refineries... do)."), *BuildingLabel(Building)));
				return Out;
			}
			const TSubclassOf<UFGRecipe> Recipe = FindRecipeFor(Machine, Args[2], Error);
			if (Recipe.Get() == nullptr)
			{
				Out.Add(Error);
				return Out;
			}
			Link.Target = Building;
			Link.Recipes = {Recipe};
			Link.Source = ESlgSensorSource::Recipe;
		}
		else if (Kind == TEXT("depot"))
		{
			int32 To = Args.Num();
			int32 Threshold = -1;
			bool bBelow = false;
			int32 Scale = 0;
			if (To > 3 && ParseThreshold(Args[To - 1], Threshold, bBelow))
			{
				Link.Threshold = Threshold;
				Link.bBelowThreshold = bBelow;
				--To;
			}
			else if (To > 3 && Args[To - 1].StartsWith(TEXT("/")) && ParseInt(Args[To - 1].RightChop(1), 1, 1000000000, Scale))
			{
				Link.Scale = Scale;
				--To;
			}
			else if (To > 3 && (Args[To - 1].StartsWith(TEXT(">=")) || Args[To - 1].StartsWith(TEXT("<")) || Args[To - 1].StartsWith(TEXT("/"))))
			{
				Out.Add(FString::Printf(TEXT("\"%s\": use >=N or <N with N a number of items."), *Args[To - 1]));
				return Out;
			}
			const TSubclassOf<UFGItemDescriptor> Item = FindItemClass(Between(2, To), Error);
			if (Item == nullptr)
			{
				Out.Add(Error);
				return Out;
			}
			Link.Item = Item;
			Link.Source = ESlgSensorSource::Depot;
		}
		else
		{
			Out.Add(TEXT("Usage: /logic sensor fill [in|out] [building] [>=N|<N] | fluid [building] | running [building] | lever|power0|power1 [switch]"));
			Out.Add(TEXT("       /logic sensor battery|load [building] [>=N%|<N%] | fuse [building] | flow [pump or valve] [>=N%|<N%] | day | hour [>=H|<H]"));
			Out.Add(TEXT("       /logic sensor docked|transfer [station or port] | signal [rail signal] | railswitch [switch] | depot <item> [>=N|<N]"));
			Out.Add(TEXT("       /logic sensor sink [>=N%|<N%] | coupons [>=N|<N] | phase | players [>=N|<N] | elevator [elevator] | door [door]"));
			Out.Add(TEXT("       /logic sensor recipe <recipe> [machine] | nuclear [plant] | rx <channel>"));
			Out.Add(TEXT("[building] is a /logic name, @n from /logic near, or nothing for the one you are looking at."));
			return Out;
		}
		const slg::ComponentId Id = AddLink(Link);
		if (Id == 0)
		{
			return Out;
		}
		uint8 Reading = 0;
		const bool bRead = ReadSensor(Link, Reading);
		Out.Add(FString::Printf(TEXT("#%u = input%s (reads %s now)."), static_cast<uint32>(Id), *DescribeBinding(Link),
			bRead ? *FString::Printf(TEXT("%u"), static_cast<uint32>(Reading)) : TEXT("nothing")));
		return Out;
	}

	if (Verb == TEXT("actuator"))
	{
		const FString Kind = Args.Num() > 1 ? Args[1].ToLower() : FString();
		FSlgBinding Link;
		Link.Role = ESlgBindingRole::Actuator;
		FString Error;
		if (Kind == TEXT("standby") || Kind == TEXT("light") || Kind == TEXT("splitter"))
		{
			int32 From = 2;
			int32 Output = 0;
			if (Kind == TEXT("splitter"))
			{
				if (Args.Num() < 3 || !ParseSplitterOutput(Args[2], Output))
				{
					Out.Add(TEXT("Usage: /logic actuator splitter left|center|right|0|1|2 [splitter]"));
					return Out;
				}
				From = 3;
			}
			AFGBuildable* Building = FindBuilding(Rest(From), Player, Error);
			if (Building == nullptr)
			{
				Out.Add(Error);
				return Out;
			}
			Link.Target = Building;
			if (Kind == TEXT("standby"))
			{
				if (!HasStandby(Building))
				{
					Out.Add(FString::Printf(TEXT("%s has no standby (only machines, generators and extractors)."), *BuildingLabel(Building)));
					return Out;
				}
				Link.ActuatorKind = ESlgActuatorKind::Standby;
			}
			else if (Kind == TEXT("light"))
			{
				if (!Building->IsA<AFGBuildableLightSource>() && !Building->IsA<AFGBuildableLightsControlPanel>())
				{
					Out.Add(FString::Printf(TEXT("%s is not a light or a light control panel."), *BuildingLabel(Building)));
					return Out;
				}
				Link.ActuatorKind = ESlgActuatorKind::Light;
			}
			else
			{
				AFGBuildableSplitterSmart* Splitter = Cast<AFGBuildableSplitterSmart>(Building);
				if (Splitter == nullptr)
				{
					Out.Add(FString::Printf(TEXT("%s is not a smart or programmable splitter."), *BuildingLabel(Building)));
					return Out;
				}
				if (RedirectRules(Splitter->GetSortRules(), Output).Num() == 0)
				{
					Out.Add(FString::Printf(TEXT("%s has no rule to redirect; give it its normal rule first (e.g. Any on the output it uses now). Rules: %s"),
						*BuildingLabel(Building), *DescribeRules(Splitter->GetSortRules())));
					return Out;
				}
				for (const FSlgBinding& Other : Bindings)
				{
					if (Other.Role == ESlgBindingRole::Actuator && Other.ActuatorKind == ESlgActuatorKind::Splitter
						&& Other.Target.Get() == Building)
					{
						// Two overrides on one splitter would save each other's rules and lose the player's for good.
						Out.Add(FString::Printf(TEXT("%s already has an output: #%lld. Use one actuator per splitter and combine the signals with gates."),
							*BuildingLabel(Building), Other.ComponentId));
						return Out;
					}
				}
				Link.ActuatorKind = ESlgActuatorKind::Splitter;
				Link.SplitterOutput = Output;
				Out.Add(FString::Printf(TEXT("Rules now: %s"), *DescribeRules(Splitter->GetSortRules())));
			}
		}
		else if (Kind == TEXT("sign"))
		{
			AFGBuildable* Building = FindBuilding(Rest(2), Player, Error);
			if (Building == nullptr)
			{
				Out.Add(Error);
				return Out;
			}
			const AFGBuildableWidgetSign* Sign = Cast<AFGBuildableWidgetSign>(Building);
			if (Sign == nullptr)
			{
				Out.Add(FString::Printf(TEXT("%s is not a sign."), *BuildingLabel(Building)));
				return Out;
			}
			if (!SignTemplatesOf(Sign, Link.SignKeys, Link.SignTemplates))
			{
				Out.Add(FString::Printf(TEXT("%s has no {v} in its texts. Write {v} where the number goes (e.g. \"Coal {v}\"), then run this again."),
					*BuildingLabel(Building)));
				return Out;
			}
			Link.Target = Building;
			Link.ActuatorKind = ESlgActuatorKind::Sign;
		}
		else if (Kind == TEXT("valve"))
		{
			AFGBuildable* Building = FindBuilding(Rest(2), Player, Error);
			if (Building == nullptr)
			{
				Out.Add(Error);
				return Out;
			}
			if (!Building->IsA<AFGBuildablePipelinePump>())
			{
				Out.Add(FString::Printf(TEXT("%s is not a pipeline pump or valve."), *BuildingLabel(Building)));
				return Out;
			}
			Link.Target = Building;
			Link.ActuatorKind = ESlgActuatorKind::Valve;
		}
		else if (Kind == TEXT("fuse"))
		{
			AFGBuildable* Building = FindBuilding(Rest(2), Player, Error);
			if (Building == nullptr)
			{
				Out.Add(Error);
				return Out;
			}
			if (Building->IsA<AFGBuildableCircuitSwitch>())
			{
				Out.Add(FString::Printf(TEXT("%s is a power switch between two circuits: pick a building or pole on the side you want."),
					*BuildingLabel(Building)));
				return Out;
			}
			if (CircuitOf(Building) == nullptr)
			{
				Out.Add(FString::Printf(TEXT("%s is not on a power circuit."), *BuildingLabel(Building)));
				return Out;
			}
			Link.Target = Building;
			Link.ActuatorKind = ESlgActuatorKind::FuseReset;
		}
		else if (Kind == TEXT("elevator"))
		{
			AFGBuildable* Building = FindBuilding(Rest(2), Player, Error);
			if (Building == nullptr)
			{
				Out.Add(Error);
				return Out;
			}
			if (!Building->IsA<AFGBuildableElevator>())
			{
				Out.Add(FString::Printf(TEXT("%s is not a personnel elevator (look at its shaft)."), *BuildingLabel(Building)));
				return Out;
			}
			for (const FSlgBinding& Other : Bindings)
			{
				if (Other.Role == ESlgBindingRole::Actuator && Other.Target.Get() == Building && Other.ActuatorKind == ESlgActuatorKind::ElevatorCall)
				{
					Out.Add(FString::Printf(TEXT("%s already has an output: #%lld. Use one per elevator and combine the signals with gates."),
						*BuildingLabel(Building), Other.ComponentId));
					return Out;
				}
			}
			Link.Target = Building;
			Link.ActuatorKind = ESlgActuatorKind::ElevatorCall;
		}
		else if (Kind == TEXT("door"))
		{
			int32 From = 2;
			if (Args.Num() > 2 && (Args[2].Equals(TEXT("open"), ESearchCase::IgnoreCase) || Args[2].Equals(TEXT("auto"), ESearchCase::IgnoreCase)))
			{
				Link.bDoorStaysOpen = Args[2].Equals(TEXT("open"), ESearchCase::IgnoreCase);
				From = 3;
			}
			AFGBuildable* Building = FindBuilding(Rest(From), Player, Error);
			if (Building == nullptr)
			{
				Out.Add(Error);
				return Out;
			}
			const AFGBuildableDoor* Door = Cast<AFGBuildableDoor>(Building);
			if (Door == nullptr)
			{
				Out.Add(FString::Printf(TEXT("%s is not a door."), *BuildingLabel(Building)));
				return Out;
			}
			if (!DoorCanBeLocked(Door))
			{
				Out.Add(FString::Printf(TEXT("%s cannot be locked, so the logic cannot drive it (a sensor door can still read it)."),
					*BuildingLabel(Building)));
				return Out;
			}
			for (const FSlgBinding& Other : Bindings)
			{
				if (Other.Role == ESlgBindingRole::Actuator && Other.Target.Get() == Building && Other.ActuatorKind == ESlgActuatorKind::Door)
				{
					Out.Add(FString::Printf(TEXT("%s already has an output: #%lld. Use one per door and combine the signals with gates."),
						*BuildingLabel(Building), Other.ComponentId));
					return Out;
				}
			}
			Link.Target = Building;
			Link.ActuatorKind = ESlgActuatorKind::Door;
		}
		else if (Kind == TEXT("tx"))
		{
			const FString Channel = Args.Num() == 3 ? TemplateName(Args[2]) : FString();
			if (Channel.IsEmpty())
			{
				Out.Add(TEXT("Usage: /logic actuator tx <channel>  (letters, digits, - and _; read it with /logic sensor rx)"));
				return Out;
			}
			Link.Channel = Channel;
			Link.ActuatorKind = ESlgActuatorKind::ChannelTx;
		}
		else if (Kind == TEXT("recipe"))
		{
			if (Args.Num() < 3)
			{
				Out.Add(TEXT("Usage: /logic actuator recipe <recipe for 0>,<recipe for 1>,... [machine]  e.g. IronPlate,CoatedIronPlate"));
				return Out;
			}
			AFGBuildable* Building = FindBuilding(Rest(3), Player, Error);
			if (Building == nullptr)
			{
				Out.Add(Error);
				return Out;
			}
			AFGBuildableManufacturer* Machine = Cast<AFGBuildableManufacturer>(Building);
			if (Machine == nullptr)
			{
				Out.Add(FString::Printf(TEXT("%s has no recipe to choose (only constructors, assemblers, refineries... do)."), *BuildingLabel(Building)));
				return Out;
			}
			TArray<FString> Names;
			Args[2].ParseIntoArray(Names, TEXT(","), true);
			if (Names.Num() == 0 || Names.Num() > 16)
			{
				Out.Add(TEXT("Give 1 to 16 recipes separated by commas, one for each signal value from 0."));
				return Out;
			}
			for (const FString& Name : Names)
			{
				const TSubclassOf<UFGRecipe> Recipe = FindRecipeFor(Machine, Name, Error);
				if (Recipe.Get() == nullptr)
				{
					Out.Add(Error);
					return Out;
				}
				Link.Recipes.Add(Recipe);
			}
			for (const FSlgBinding& Other : Bindings)
			{
				if (Other.Role == ESlgBindingRole::Actuator && Other.Target.Get() == Building && Other.ActuatorKind == ESlgActuatorKind::Recipe)
				{
					Out.Add(FString::Printf(TEXT("%s already has a recipe output: #%lld. Use one per machine."), *BuildingLabel(Building), Other.ComponentId));
					return Out;
				}
			}
			Link.Target = Building;
			Link.ActuatorKind = ESlgActuatorKind::Recipe;
		}
		else if (Kind == TEXT("loadmode") || Kind == TEXT("railswitch"))
		{
			AFGBuildable* Building = FindBuilding(Rest(2), Player, Error);
			if (Building == nullptr)
			{
				Out.Add(Error);
				return Out;
			}
			if (Kind == TEXT("loadmode") && !HasLoadMode(Building))
			{
				Out.Add(FString::Printf(TEXT("%s is not a freight platform or truck station."), *BuildingLabel(Building)));
				return Out;
			}
			if (Kind == TEXT("railswitch") && !Building->IsA<AFGBuildableRailroadSwitchControl>())
			{
				Out.Add(FString::Printf(TEXT("%s is not a rail switch (look at the lever by the junction)."), *BuildingLabel(Building)));
				return Out;
			}
			for (const FSlgBinding& Other : Bindings)
			{
				if (Other.Role == ESlgBindingRole::Actuator && Other.Target.Get() == Building
					&& (Other.ActuatorKind == ESlgActuatorKind::LoadMode || Other.ActuatorKind == ESlgActuatorKind::RailSwitch))
				{
					// Two outputs on one platform or switch would flip it back and forth.
					Out.Add(FString::Printf(TEXT("%s already has an output: #%lld. Use one per building and combine the signals with gates."),
						*BuildingLabel(Building), Other.ComponentId));
					return Out;
				}
			}
			Link.Target = Building;
			Link.ActuatorKind = Kind == TEXT("loadmode") ? ESlgActuatorKind::LoadMode : ESlgActuatorKind::RailSwitch;
		}
		else
		{
			// 0.1 syntax: /logic actuator <switch>; "switch" lets a switch be named like a keyword.
			AFGBuildableCircuitSwitch* Switch = FindSwitch(Rest(Kind == TEXT("switch") ? 2 : 1), Error);
			if (Switch == nullptr)
			{
				Out.Add(Error);
				return Out;
			}
			Link.Switch = Switch;
			Link.ActuatorKind = ESlgActuatorKind::PowerSwitch;
		}
		const slg::ComponentId Id = AddLink(Link);
		if (Id == 0)
		{
			return Out;
		}
		// A new actuator starts "confirmed" at its current command and is never written at creation (spec 02 section
		// 7.5): the switch, machine or light stays as it is until something is connected to it (see connect).
		Out.Add(FString::Printf(TEXT("#%u = output%s. Connect something to #%u.0."), static_cast<uint32>(Id),
			*DescribeBinding(Link), static_cast<uint32>(Id)));
		return Out;
	}

	if (Verb == TEXT("add"))
	{
		const FString Kind = Args.Num() > 1 ? Args[1].ToLower() : FString();
		int32 A = 0;
		int32 B = 0;
		slg::Spec Spec;
		bool bOk = true;
		if (Kind == TEXT("const")) { bOk = Args.Num() > 2 && ParseInt(Args[2], 0, 15, A); Spec = slg::makeConst(static_cast<std::uint16_t>(A)); }
		else if (Kind == TEXT("not")) { Spec = slg::makeNot(); }
		else if (Kind == TEXT("and") || Kind == TEXT("or") || Kind == TEXT("xor") || Kind == TEXT("nand") || Kind == TEXT("nor") || Kind == TEXT("xnor"))
		{
			A = 2;
			bOk = Args.Num() < 3 || ParseInt(Args[2], 1, 8, A);
			const bool bInvert = Kind.StartsWith(TEXT("n")) || Kind == TEXT("xnor");
			const FString Base = Kind == TEXT("xnor") ? FString(TEXT("xor")) : (Kind.StartsWith(TEXT("n")) ? Kind.RightChop(1) : Kind);
			const slg::GateOp Op = Base == TEXT("and") ? slg::GateOp::And : (Base == TEXT("or") ? slg::GateOp::Or : slg::GateOp::Xor);
			Spec = slg::makeGate(Op, bInvert, static_cast<std::uint16_t>(A));
		}
		else if (Kind == TEXT("delay")) { bOk = Args.Num() > 2 && ParseInt(Args[2], 1, 255, A); Spec = slg::makeDelay(static_cast<std::uint16_t>(A)); }
		else if (Kind == TEXT("compare")) { Spec = slg::makeCompare(slg::CompareMode::Compare); }
		else if (Kind == TEXT("subtract")) { Spec = slg::makeCompare(slg::CompareMode::Subtract); }
		else if (Kind == TEXT("latch")) { Spec = slg::makeLatch(); }
		else if (Kind == TEXT("toggle")) { Spec = slg::makeToggle(); }
		else if (Kind == TEXT("clock"))
		{
			bOk = Args.Num() > 3 && ParseInt(Args[2], 2, 4096, A) && ParseInt(Args[3], 1, A - 1, B);
			Spec = slg::makeClock(static_cast<std::uint16_t>(A), static_cast<std::uint16_t>(B));
		}
		else if (Kind == TEXT("edge"))
		{
			const FString Mode = Args.Num() > 2 ? Args[2].ToLower() : FString(TEXT("rising"));
			slg::EdgeMode EdgeMode = slg::EdgeMode::Rising;
			if (Mode == TEXT("falling")) { EdgeMode = slg::EdgeMode::Falling; }
			else if (Mode == TEXT("both")) { EdgeMode = slg::EdgeMode::Both; }
			else { bOk = Mode == TEXT("rising"); }
			Spec = slg::makeEdge(EdgeMode);
		}
		else if (Kind == TEXT("pulse"))
		{
			bOk = Args.Num() > 2 && ParseInt(Args[2], 1, static_cast<int32>(slg::Limits{}.maxPulse), A);
			Spec = slg::makePulse(static_cast<std::uint16_t>(A));
		}
		else if (Kind == TEXT("counter"))
		{
			bOk = Args.Num() > 2 && ParseInt(Args[2], 1, 15, A);
			const FString Mode = Args.Num() > 3 ? Args[3].ToLower() : FString(TEXT("clamp"));
			bOk = bOk && (Mode == TEXT("clamp") || Mode == TEXT("wrap"));
			Spec = slg::makeCounter(static_cast<std::uint16_t>(A),
				Mode == TEXT("wrap") ? slg::CounterMode::Wrap : slg::CounterMode::Clamp);
		}
		else if (Kind == TEXT("random")) { Spec = slg::makeRandom(); }
		else if (Kind == TEXT("dlatch")) { Spec = slg::makeDLatch(); }
		else if (Kind == TEXT("bit")) { bOk = Args.Num() > 2 && ParseInt(Args[2], 0, 3, A); Spec = slg::makeBit(static_cast<std::uint16_t>(A)); }
		else { bOk = false; }

		if (!bOk)
		{
			Out.Add(TEXT("Usage: /logic add const <0-15> | not | and|or|xor|nand|nor|xnor [1-8] | delay <1-255> | compare | subtract | latch | toggle | clock <period 2-4096> <high 1..period-1>"));
			Out.Add(TEXT("       /logic add edge [rising|falling|both] | pulse <steps 1-4096> | counter <max 1-15> [clamp|wrap] | random | dlatch | bit <0-3>"));
			return Out;
		}
		const slg::ComponentId Id = AddPart(Spec);
		if (Id != 0)
		{
			Out.Add(FString::Printf(TEXT("#%u = %s."), static_cast<uint32>(Id), *DescribeSpec(Spec)));
		}
		return Out;
	}

	if (Verb == TEXT("wire") || Verb == TEXT("unwire"))
	{
		Verb = Verb == TEXT("wire") ? TEXT("connect") : TEXT("disconnect"); // the first 0.1 names, kept as aliases
	}

	if (Verb == TEXT("connect") || Verb == TEXT("disconnect"))
	{
		slg::Pin PinA;
		slg::Pin PinB;
		if (Args.Num() < 3 || !ParsePin(Args[1], PinA) || !ParsePin(Args[2], PinB))
		{
			Out.Add(TEXT("Usage: /logic connect #<from> #<to>.<input>, e.g. /logic connect #1 #3.0 (#3 alone is the output of part 3)."));
			return Out;
		}
		for (const slg::Pin& Pin : { PinA, PinB })
		{
			const FString Why = Refusal(static_cast<int64>(Pin.component));
			if (!Why.IsEmpty())
			{
				Out.Add(Why);
				return Out;
			}
		}
		slg::EditBatch Batch = Sim.newBatch();
		if (Verb == TEXT("connect"))
		{
			Batch.connect(PinA, PinB);
		}
		else
		{
			Batch.disconnect(PinA, PinB);
		}
		if (Apply(Batch))
		{
			Out.Add(FString::Printf(TEXT("%s %s - %s."), Verb == TEXT("connect") ? TEXT("Connected") : TEXT("Disconnected"),
				*DescribePin(PinA), *DescribePin(PinB)));
			const FSlgBinding* LinkA = FindBinding(static_cast<int64>(PinA.component));
			const FSlgBinding* LinkB = FindBinding(static_cast<int64>(PinB.component));
			if ((LinkA != nullptr && LinkA->Role == ESlgBindingRole::Actuator)
				|| (LinkB != nullptr && LinkB->Role == ESlgBindingRole::Actuator))
			{
				// An actuator got a new input: deliver every output once, so it follows the logic right away.
				Driver.resync();
			}
		}
		return Out;
	}

	if (Verb == TEXT("remove"))
	{
		int32 Id = 0;
		if (Args.Num() < 2 || !ParseId(Args[1], Id))
		{
			Out.Add(TEXT("Usage: /logic remove #<id>"));
			return Out;
		}
		if (const FString Why = Refusal(Id); !Why.IsEmpty())
		{
			Out.Add(Why);
			return Out;
		}
		slg::EditBatch Batch = Sim.newBatch();
		Batch.remove(static_cast<slg::ComponentId>(Id));
		if (Apply(Batch))
		{
			RemoveBindingsOf(Id);
			Out.Add(FString::Printf(TEXT("Removed #%d and its connections."), Id));
		}
		return Out;
	}

	if (Verb == TEXT("set"))
	{
		int32 Id = 0;
		int32 Value = 0;
		if (Args.Num() < 3 || !ParseId(Args[1], Id) || !ParseInt(Args[2], 0, 15, Value))
		{
			Out.Add(TEXT("Usage: /logic set #<const id> <0-15>"));
			return Out;
		}
		if (const FString Why = Refusal(Id); !Why.IsEmpty())
		{
			Out.Add(Why);
			return Out;
		}
		bool bIsConst = false;
		for (const auto& Entry : Sim.netlist().components())
		{
			if (Entry.first == static_cast<slg::ComponentId>(Id))
			{
				bIsConst = Entry.second.kind == slg::Kind::Const;
			}
		}
		if (!bIsConst)
		{
			Out.Add(FString::Printf(TEXT("#%d is not a const."), Id));
			return Out;
		}
		const slg::Spec Spec = slg::makeConst(static_cast<std::uint16_t>(Value));
		slg::EditBatch Batch = Sim.newBatch();
		Batch.replace(static_cast<slg::ComponentId>(Id), Spec, slg::restSeed(Spec));
		if (Apply(Batch))
		{
			Out.Add(FString::Printf(TEXT("#%d = const %d."), Id, Value));
		}
		return Out;
	}

	if (Verb == TEXT("pulse") || Verb == TEXT("level"))
	{
		int32 Id = 0;
		const FSlgBinding* Binding = (Args.Num() > 1 && ParseId(Args[1], Id)) ? FindBinding(Id) : nullptr;
		if (Binding == nullptr || Binding->Role != ESlgBindingRole::Sensor)
		{
			Out.Add(TEXT("Usage: /logic pulse|level #<sensor id>"));
			return Out;
		}
		if (const FString Why = Refusal(Id); !Why.IsEmpty())
		{
			Out.Add(Why);
			return Out;
		}
		Driver.setSensorMode(static_cast<slg::ComponentId>(Id),
			Verb == TEXT("pulse") ? slg::host::SensorMode::Pulse : slg::host::SensorMode::Level);
		if (FSlgBinding* Mutable = FindBindingMutable(Id))
		{
			Mutable->bPulse = Verb == TEXT("pulse");
			Mutable->LastReading = -1;
		}
		Out.Add(FString::Printf(TEXT("#%d reads as %s."), Id, *Verb));
		return Out;
	}

	// 0.8: the logic panel (SatisfactoryLogicPanel.cpp) opens on the player's own screen through their remote call object.
	if (Verb == TEXT("ui") || Verb == TEXT("panel"))
	{
		USatisfactoryLogicRemoteCallObject* Remote = Player != nullptr
			? Player->GetRemoteCallObjectOfClass<USatisfactoryLogicRemoteCallObject>() : nullptr;
		if (Remote == nullptr)
		{
			Out.Add(TEXT("The logic panel needs a player with the mod installed (the server console has no screen)."));
			return Out;
		}
		Remote->Client_OpenPanel();
		Out.Add(TEXT("Logic panel opened. Esc or Close shuts it."));
		return Out;
	}

	// 0.8: every part's value at this moment: what each sensor reads and what each output part sends.
	if (Verb == TEXT("values"))
	{
		int32 Lines = 0;
		bool bCut = false;
		for (const FSlgBinding& Binding : Bindings)
		{
			if (Binding.Role != ESlgBindingRole::Sensor)
			{
				continue;
			}
			if (++Lines > MaxListedLines)
			{
				bCut = true;
				break;
			}
			uint8 Reading = 0;
			const bool bRead = ReadSensor(Binding, Reading);
			Out.Add(bRead
				? FString::Printf(TEXT("#%lld in %u%s"), Binding.ComponentId, static_cast<uint32>(Reading), *DescribeBinding(Binding))
				: FString::Printf(TEXT("#%lld in ?%s (nothing to read)"), Binding.ComponentId, *DescribeBinding(Binding)));
		}
		const std::span<const slg::ComponentId> ActuatorIds = Sim.actuatorIds();
		const std::span<const slg::Signal> Commands = Sim.commands();
		for (size_t Index = 0; !bCut && Index < ActuatorIds.size() && Index < Commands.size(); ++Index)
		{
			if (++Lines > MaxListedLines)
			{
				bCut = true;
				break;
			}
			const int64 Id = static_cast<int64>(ActuatorIds[Index]);
			const FSlgBinding* Binding = FindBinding(Id);
			Out.Add(FString::Printf(TEXT("#%lld out %u%s"), Id, static_cast<uint32>(Commands[Index]),
				Binding != nullptr ? *DescribeBinding(*Binding) : TEXT(" (not connected)")));
		}
		if (bCut)
		{
			Out.Add(TEXT("... (values cut)"));
		}
		if (Out.Num() == 0)
		{
			Out.Add(TEXT("No sensors or outputs yet. /logic help"));
		}
		return Out;
	}

	if (Verb == TEXT("list"))
	{
		int32 Lines = 0;
		for (const auto& Entry : Sim.netlist().components())
		{
			if (++Lines > MaxListedLines)
			{
				Out.Add(TEXT("... (list cut)"));
				break;
			}
			FString Line = FString::Printf(TEXT("#%u %s"), static_cast<uint32>(Entry.first), *DescribeSpec(Entry.second));
			if (const FSlgBinding* Binding = FindBinding(static_cast<int64>(Entry.first)))
			{
				Line += DescribeBinding(*Binding);
			}
			Out.Add(Line);
		}
		for (const slg::Wire& Wire : Sim.netlist().wires())
		{
			if (Lines > MaxListedLines)
			{
				break; // already cut while listing the parts
			}
			if (++Lines > MaxListedLines)
			{
				Out.Add(TEXT("... (list cut)"));
				break;
			}
			Out.Add(FString::Printf(TEXT("connect %s -> %s"), *DescribePin(Wire.a), *DescribePin(Wire.b)));
		}
		if (Lines == 0)
		{
			Out.Add(TEXT("No parts yet. /logic help"));
		}
		return Out;
	}

	if (Verb == TEXT("resync"))
	{
		Driver.resync();
		Out.Add(TEXT("Every output will be written again on the next logic step."));
		return Out;
	}

	if (Verb == TEXT("clear"))
	{
		if (Args.Num() < 2 || Args[1].ToLower() != TEXT("confirm"))
		{
			Out.Add(TEXT("This removes every part, connection and link. Type /logic clear confirm"));
			return Out;
		}
		slg::EditBatch Batch = Sim.newBatch();
		for (const auto& Entry : Sim.netlist().components())
		{
			Batch.remove(Entry.first);
		}
		if (Apply(Batch))
		{
			for (const FSlgBinding& Binding : Bindings)
			{
				ReleaseBinding(Binding);
			}
			Bindings.Reset();
			PartOwners.Reset();
			Out.Add(TEXT("All logic removed. Switches, machines and lights keep their current state; overridden splitters get their own rules back."));
		}
		return Out;
	}

	if (Verb == TEXT("permissions"))
	{
		static const TCHAR* Names[] = { TEXT("everyone"), TEXT("owners"), TEXT("admins") };
		if (Args.Num() >= 2)
		{
			const FString Wanted = Args[1].ToLower();
			int32 Found = INDEX_NONE;
			for (int32 Index = 0; Index < 3; ++Index)
			{
				Found = Wanted == Names[Index] ? Index : Found;
			}
			if (Found == INDEX_NONE)
			{
				Out.Add(TEXT("Usage: /logic permissions [everyone|owners|admins]"));
				return Out;
			}
			Permission = static_cast<ESlgPermission>(Found);
		}
		const TCHAR* What = Permission == ESlgPermission::Everyone ? TEXT("every player can change any part")
			: (Permission == ESlgPermission::Owners ? TEXT("every player adds parts; only a part's owner or an admin changes or removes it")
				: TEXT("only server admins change the logic; everyone can look"));
		Out.Add(FString::Printf(TEXT("Permissions: %s (%s). You are %s."), Names[FMath::Clamp(static_cast<int32>(Permission), 0, 2)], What,
			IsAdmin(Player) ? TEXT("an admin") : TEXT("not an admin")));
		return Out;
	}

	if (Verb == TEXT("templates") || (Verb == TEXT("preset") && Args.Num() < 2))
	{
		Out.Add(TEXT("Built-in (/logic preset <name> <arguments>):"));
		for (const FSlgPreset& Preset : Presets())
		{
			Out.Add(FString::Printf(TEXT("  %s %s - %s"), Preset.Name, Preset.Arguments, Preset.What));
		}
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *FPaths::Combine(TemplateDir(), TEXT("*.slg")), true, false);
		Files.Sort();
		Out.Add(FString::Printf(TEXT("Saved on this server (/logic import <name>): %s"),
			Files.Num() == 0 ? TEXT("none yet (/logic export <name>)") : *FString::Join(Files, TEXT(", ")).Replace(TEXT(".slg"), TEXT(""))));
		return Out;
	}

	if (Verb == TEXT("export"))
	{
		const FString Name = Args.Num() >= 2 && Args.Num() <= 3 ? TemplateName(Args[1]) : FString();
		const bool bConfirm = Args.Num() == 3 && Args[2].Equals(TEXT("confirm"), ESearchCase::IgnoreCase);
		if (Name.IsEmpty() || (Args.Num() == 3 && !bConfirm))
		{
			Out.Add(TEXT("Usage: /logic export <name> [confirm]  (letters, digits, - and _; saves every part and connection on this server)"));
			return Out;
		}
		const FString Dir = TemplateDir();
		const FString Path = FPaths::Combine(Dir, Name + TEXT(".slg"));
		const bool bExists = IFileManager::Get().FileExists(*Path);
		if (bExists && !bConfirm)
		{
			Out.Add(FString::Printf(TEXT("A template \"%s\" exists already. /logic export %s confirm replaces it."), *Name, *Name));
			return Out;
		}
		if (bExists && Permission != ESlgPermission::Everyone && !IsAdmin(Player))
		{
			Out.Add(TEXT("Only an admin can replace a template while /logic permissions is not \"everyone\"."));
			return Out;
		}
		if (!bExists)
		{
			TArray<FString> Saved;
			IFileManager::Get().FindFiles(Saved, *FPaths::Combine(Dir, TEXT("*.slg")), true, false);
			if (Saved.Num() >= MaxTemplates)
			{
				Out.Add(FString::Printf(TEXT("The server keeps at most %d templates. Replace one with /logic export <name> confirm."), MaxTemplates));
				return Out;
			}
		}
		TMap<uint32, int32> Order;
		TArray<FString> Lines;
		Lines.Add(TEXT("; Satisfactory Logic template. One /logic command per line; %k is the k-th part this file makes."));
		int32 Unnamed = 0;
		for (const auto& Entry : Sim.netlist().components())
		{
			// The line first: a part that cannot be written gets no %k, so the numbers after it stay right.
			const FSlgBinding* Binding = FindBinding(static_cast<int64>(Entry.first));
			bool bNamed = true;
			const FString Line = Binding != nullptr ? LinkCommand(*Binding, bNamed) : SpecCommand(Entry.second);
			if (Line.IsEmpty())
			{
				continue;
			}
			Unnamed += bNamed ? 0 : 1;
			Lines.Add(Line);
			Order.Add(static_cast<uint32>(Entry.first), Order.Num() + 1);
			if (Binding != nullptr && Binding->bPulse)
			{
				Lines.Add(FString::Printf(TEXT("pulse %%%d"), Order.Num()));
			}
		}
		for (const slg::Wire& Wire : Sim.netlist().wires())
		{
			const FString From = TemplatePin(Wire.a, Order);
			const FString To = TemplatePin(Wire.b, Order);
			if (!From.IsEmpty() && !To.IsEmpty())
			{
				Lines.Add(TEXT("connect ") + From + TEXT(" ") + To);
			}
		}
		if (Order.Num() == 0)
		{
			Out.Add(TEXT("There is nothing to export yet."));
			return Out;
		}
		if (Unnamed > 0)
		{
			// Import is all or nothing, so a line without a building name would make the whole template fail.
			Out.Add(FString::Printf(TEXT("%d input/output buildings have no /logic name, so the template could not be imported. Name them and export again. Nothing was saved."),
				Unnamed));
			return Out;
		}
		IFileManager::Get().MakeDirectory(*Dir, true);
		if (!FFileHelper::SaveStringToFile(FString::Join(Lines, TEXT("\n")) + TEXT("\n"), *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		{
			Out.Add(TEXT("Could not write the template on the server."));
			return Out;
		}
		Out.Add(FString::Printf(TEXT("Saved \"%s\": %d parts, %d lines. Load it in any world of this server with /logic import %s"),
			*Name, Order.Num(), Lines.Num() - 1, *Name));
		return Out;
	}

	if (Verb == TEXT("import") || Verb == TEXT("preset"))
	{
		TArray<FString> Lines;
		FString Source;
		if (Verb == TEXT("preset"))
		{
			for (const FSlgPreset& Preset : Presets())
			{
				if (Args[1].Equals(Preset.Name, ESearchCase::IgnoreCase))
				{
					for (const TCHAR* Line : Preset.Lines)
					{
						Lines.Add(Line);
					}
					Source = FString::Printf(TEXT("preset %s %s"), Preset.Name, Preset.Arguments);
				}
			}
			if (Lines.Num() == 0)
			{
				Out.Add(FString::Printf(TEXT("No preset \"%s\". /logic preset lists them."), *Args[1]));
				return Out;
			}
		}
		else
		{
			const FString Name = Args.Num() >= 2 ? TemplateName(Args[1]) : FString();
			const FString Path = FPaths::Combine(TemplateDir(), Name + TEXT(".slg"));
			FString Text;
			if (Name.IsEmpty() || IFileManager::Get().FileSize(*Path) > MaxTemplateBytes || !FFileHelper::LoadFileToString(Text, *Path))
			{
				Out.Add(TEXT("Usage: /logic import <name> [arguments]  (/logic templates lists the saved ones; at most 1 MB)"));
				return Out;
			}
			Text.ParseIntoArrayLines(Lines, true);
			Source = TEXT("template ") + Name;
		}
		if (Lines.Num() > MaxTemplateLines)
		{
			Out.Add(FString::Printf(TEXT("%s has %d lines; at most %d run in one import."), *Source, Lines.Num(), MaxTemplateLines));
			return Out;
		}
		// $1..$9 are the arguments after the name; %k the id of the k-th part made so far. All or nothing.
		TArray<int64> Made;
		auto Undo = [this, &Sim, &Driver, &Made]()
		{
			slg::EditBatch Batch = Sim.newBatch();
			for (const int64 Id : Made)
			{
				Batch.remove(static_cast<slg::ComponentId>(Id));
			}
			if (Made.Num() > 0 && Driver.apply(Batch) == slg::Status::Ok)
			{
				for (const int64 Id : Made)
				{
					RemoveBindingsOf(Id);
				}
			}
		};
		for (const FString& RawLine : Lines)
		{
			FString Line = RawLine.TrimStartAndEnd();
			if (Line.IsEmpty() || Line.StartsWith(TEXT(";")))
			{
				continue;
			}
			for (int32 Arg = 9; Arg >= 1; --Arg)
			{
				const FString Key = FString::Printf(TEXT("$%d"), Arg);
				if (Line.Contains(Key))
				{
					if (Args.Num() <= Arg + 1)
					{
						Undo();
						Out.Add(FString::Printf(TEXT("%s needs more arguments: %s"), *Source, *RawLine));
						return Out;
					}
					Line = Line.Replace(*Key, *Args[Arg + 1]);
				}
			}
			// %k in one pass: % and all the digits after it; an unknown k leaves the line unresolved.
			bool bUnresolved = false;
			{
				FString Resolved;
				for (int32 Index = 0; Index < Line.Len(); ++Index)
				{
					if (Line[Index] != TEXT('%') || Index + 1 >= Line.Len() || !FChar::IsDigit(Line[Index + 1]))
					{
						Resolved.AppendChar(Line[Index]);
						continue;
					}
					int32 End = Index + 1;
					while (End < Line.Len() && FChar::IsDigit(Line[End]))
					{
						++End;
					}
					const int32 K = End - Index - 1 <= 6 ? FCString::Atoi(*Line.Mid(Index + 1, End - Index - 1)) : 0;
					if (K >= 1 && K <= Made.Num())
					{
						Resolved += FString::Printf(TEXT("#%lld"), Made[K - 1]);
					}
					else
					{
						bUnresolved = true; // a part the template has not made (yet)
					}
					Index = End - 1;
				}
				Line = Resolved;
			}
			TArray<FString> LineArgs;
			Line.ParseIntoArrayWS(LineArgs);
			if (LineArgs.Num() > 0 && LineArgs[0].Equals(TEXT("/logic"), ESearchCase::IgnoreCase))
			{
				LineArgs.RemoveAt(0);
			}
			const FString LineVerb = LineArgs.Num() > 0 ? LineArgs[0].ToLower() : FString();
			const bool bMakes = LineVerb == TEXT("add") || LineVerb == TEXT("sensor") || LineVerb == TEXT("actuator");
			const bool bAllowed = bMakes || LineVerb == TEXT("connect") || LineVerb == TEXT("pulse") || LineVerb == TEXT("level")
				|| LineVerb == TEXT("set");
			if (!bAllowed || bUnresolved)
			{
				Undo();
				Out.Add(FString::Printf(TEXT("%s: this line cannot run here, nothing was made: %s"), *Source, *RawLine));
				return Out;
			}
			// A made part is seen in the netlist, not in the reply text: its id is the next id before the line.
			const slg::ComponentId NextBefore = Sim.netlist().nextId();
			const TArray<FString> Reply = ExecuteCommand(LineArgs, Player);
			const bool bGrew = Sim.netlist().nextId() != NextBefore;
			const int64 NewId = bMakes && bGrew ? static_cast<int64>(NextBefore) : 0;
			bool bDone = bMakes ? NewId > 0 : true;
			for (const FString& ReplyLine : Reply)
			{
				if (!bMakes && (ReplyLine.StartsWith(TEXT("Refused")) || ReplyLine.StartsWith(TEXT("Usage"))
					|| ReplyLine.Contains(TEXT("belongs to")) || ReplyLine.Contains(TEXT("only an admin"))
					|| ReplyLine.Contains(TEXT("is not a const")) || ReplyLine.StartsWith(TEXT("Only server admins"))))
				{
					bDone = false;
				}
			}
			if (!bDone)
			{
				Undo();
				Out.Add(FString::Printf(TEXT("%s failed at: %s"), *Source, *Line));
				Out.Append(Reply);
				Out.Add(TEXT("Nothing was made."));
				return Out;
			}
			if (bMakes)
			{
				Made.Add(NewId);
			}
		}
		Driver.resync();
		TArray<FString> Ids;
		for (const int64 Id : Made)
		{
			Ids.Add(FString::Printf(TEXT("#%lld"), Id));
		}
		Out.Add(FString::Printf(TEXT("%s: made %d parts (%s)."), *Source, Made.Num(), *FString::Join(Ids, TEXT(" "))));
		return Out;
	}

	Out.Add(FString::Printf(TEXT("Unknown subcommand \"%s\"."), *Verb));
	Out.Append(UsageLines());
	return Out;
}
