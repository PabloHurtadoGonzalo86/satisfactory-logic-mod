// Helpers of the server half that more than one .cpp needs: the core object, and the functions 1.0 kept local to
// SatisfactoryLogicSubsystem.cpp, moved here unchanged. Private to the module.

#pragma once

#include "CoreMinimal.h"
#include "Buildables/FGBuildableSplitterSmart.h"
#include "FGBuildableDoor.h"
#include "SatisfactoryLogicSubsystem.h"
#include "Templates/SubclassOf.h"

#include "slg/host/frame_driver.hpp"
#include "slg/host/fullness.hpp"
#include "slg/host/step_pacer.hpp"
#include "slg/simulator.hpp"
#include "slg/types.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

class AFGBuildable;
class AFGBuildableCircuitSwitch;
class AFGBuildableElevator;
class AFGBuildableElevatorFloorStop;
class AFGBuildableGeneratorNuclear;
class AFGBuildableManufacturer;
class AFGBuildableWidgetSign;
class AFGPlayerController;
class FProperty;
class UFGInventoryComponent;
class UFGItemDescriptor;
class UFGPowerCircuit;
class UFGRecipe;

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

namespace SlgInternal
{
	/** About 10 s at 60 frames per second before giving up on the buildable subsystem. */
	inline constexpr int32 MaxRegisterAttempts = 600;
	/**
	 * 1: 0.1 (power switches only). 2: 0.2 (any building, names, splitter restores). 3: 1.2 (exactly, margins, several
	 * machines, messages): an older version would read those links wrong, so it must refuse them. Older ones load as they are.
	 */
	inline constexpr int32 CurrentLogicSaveVersion = 3;
	inline constexpr int32 MaxListedLines = 60;
	/** How far a player can aim at a building, in cm. */
	inline constexpr double MaxAimDistance = 5000.0;
	/** Half size of the box around the aimed point used to find a building drawn as instances (cm). */
	inline constexpr double AimBoxHalfSize = 25.0;
	/** 0.6: limits for templates on the server (a file is read whole; every line runs a full command). */
	inline constexpr int32 MaxTemplates = 200;
	inline constexpr int64 MaxTemplateBytes = 1024 * 1024;
	inline constexpr int32 MaxTemplateLines = 512;
	/** 1.2: the machines one sensor can read, and the characters of a name and of a chat message. */
	inline constexpr int32 MaxMachines = 16;
	inline constexpr int32 MaxNameLength = 32;
	inline constexpr int32 MaxMessageLength = 120;
	/** Last resort around the aimed point: the closest building pivot within this distance (cm). */
	/** Fixed point of the per-slot fill average (one full slot). */
	inline constexpr int64 FillScale = 1 << 20;

	const TCHAR* StatusName(slg::Status Status);

	/** The spec of a part, or null. */
	const slg::Spec* FindSpec(const slg::Simulator& Sim, int64 PartId);

	bool IsLive(const AFGBuildable* Building);

	/** The (first) machine of a link. */
	AFGBuildable* TargetOf(const FSlgBinding& Binding);

	/**
	 * 1.2: a name as it is kept: no spaces around it and one at most between two words. False when it is not a name: 1 to 32
	 * letters of any language, digits, spaces, - and _, with at least one letter, and not the word "here".
	 */
	/** Ok, BadName or NameTooLong. */
	ESlgResult CleanName(const FString& Text, FString& OutName);

	/** 1.2: one line of plain words for the chat; false when nothing is left. */
	bool CleanMessage(const FString& Text, FString& OutMessage);

	/** 1.2: ">=80", ">=80%:60%" (OFF below 60), "<20", "<20:80" (OFF from 80 on) or "=80"; empty without a threshold. */
	FString CompareText(const FSlgBinding& Binding, const TCHAR* Unit);

	/** 1.2: reads CompareText back into a sensor link. The % is optional and only allowed for a percent. */
	bool ParseCompare(const FString& Text, int32 Max, bool bPercent, FSlgBinding& OutLink);

	/** 1.2: the words of /logic combine and /logic show. */
	const TCHAR* CombineWord(ESlgCombine How);
	const TCHAR* SignModeWord(ESlgSignMode Mode);

	/** True for a word that wants to be a comparison, right or wrong. */
	bool LooksLikeCompare(const FString& Text);

	std::span<const std::uint8_t> AsSpan(const TArray<uint8>& Bytes);

	TArray<uint8> ToArray(const std::vector<std::uint8_t>& Bytes);

	FString DescribeSpec(const slg::Spec& Spec);

	bool ParseInt(const FString& Text, int32 Min, int32 Max, int32& Out);

	/** A part id, written "#7" (as the chat shows it) or "7". */
	bool ParseId(const FString& Text, int32& Out);

	/** "#12" or "#12.out" is the output of part 12; "#12.0" .. "#12.7" are its inputs. The "#" is optional. */
	bool ParsePin(const FString& RawText, slg::Pin& Out);

	FString DescribePin(const slg::Pin& Pin);

	FString SwitchLabel(AFGBuildableCircuitSwitch* Switch);

	const TCHAR* SourceName(ESlgSensorSource Source);

	/** True when some wire touches input 0 of the component. */
	bool HasInputWire(const slg::Simulator& Sim, slg::ComponentId Id);

	/** One line of /logic near or /logic buildings: the @n index and the distance to the player (cm). */
	struct FSlgListedBuilding
	{
		int32 Index = 0;
		double Distance = 0.0;
	};

	bool UsesSwitch(const FSlgBinding& Binding);

	/** "Build_GeneratorCoal_C" -> "GeneratorCoal"; "Desc_Coal_C" -> "Coal". */
	FString ShortClassName(const UClass* Class);

	/**
	 * The buildings the sensors and actuators know how to use (0.4: power poles and wall outlets, for their circuit;
	 * 0.5: rail signals and switches; stations, platforms, truck stations and drone ports are factories already).
	 */
	bool IsUsableBuilding(const AFGBuildable* Building);

	/**
	 * 0.7: doors. The game has no public getter or setter for a door's state or configuration, so they are reached
	 * by reflection on the UPROPERTYs (no access transformer, which would rebuild the whole SDK). The write repeats
	 * what the game does when a player uses a door (seen in the CL 523335 server build): set mDoorConfiguration,
	 * mark it dirty for push-model replication (UNetPushModelHelpers), call OnRep_DoorConfiguration (which opens or closes the door on the
	 * server) and FlushNetDormancy.
	 */
	FProperty* DoorProperty(const TCHAR* Name);

	/** EDoorState: DS_Closed 0, DS_Closing 1, DS_Open 2, DS_Opening 3. False when the property is not found. */
	bool ReadDoorOpen(const AFGBuildableDoor* Door, bool& bOutOpen);

	/** mCanBeLocked; true when the property is not found (the write then fails on its own if it must). */
	bool DoorCanBeLocked(const AFGBuildableDoor* Door);

	bool WriteDoorConfiguration(AFGBuildableDoor* Door, EDoorConfiguration Wanted);

	/** 0.7: a nuclear plant's warning (EGeneratorNuclearWarning), by reflection: its getter is protected. */
	bool ReadNuclearWarning(const AFGBuildableGeneratorNuclear* Plant, uint8& OutValue);

	/** 0.7: the class name of a recipe without "_C" ("Recipe_IronPlate"), as export writes it. */
	FString RecipeToken(const UClass* Recipe);

	FString RecipeLabel(const UClass* Recipe);

	/** 0.5: train stations and platforms, truck stations and drone ports, where something docks. */
	bool IsDockSite(const AFGBuildable* Building);

	/** 0.5: the ones that move cargo in or out of what docks: freight platforms, truck stations and drone ports. */
	bool HasTransfer(const AFGBuildable* Building);

	/** 0.5: the ones the player switches between loading and unloading. */
	bool HasLoadMode(const AFGBuildable* Building);

	/**
	 * 0.5: is something docked. A freight platform and a truck station know the docked vehicle; a train station or an
	 * empty platform only its docking status (not None while a train docks, waits or transfers); a drone port the
	 * drone docked at it right now (its own or another port's).
	 */
	bool ReadDocked(const AFGBuildable* Building, bool& bOutDocked);

	/** 0.5: is cargo moving right now (loading or unloading). */
	bool ReadTransfer(const AFGBuildable* Building, bool& bOutMoving);

	/** 0.6: the floors of a personnel elevator from the lowest up (the game keeps them in build order). */
	TArray<AFGBuildableElevatorFloorStop*> FloorsByHeight(const AFGBuildableElevator* Elevator);

	/** 0.6: a count as a signal: saturated at 15, or 15/0 against a threshold. */
	uint8 CountReading(int64 Count, int32 Threshold, bool bBelow);

	/** 0.5: "Iron Plate", "iron_plate" and "IronPlate" all become "ironplate". */
	FString NormalizeItemName(const FString& Text);

	/**
	 * 0.5: an item by its in-game name ("Iron Plate") or its class name ("IronPlate", "Desc_IronPlate_C"), among the
	 * item classes loaded in this world. Null with the reason in OutError when none or several match.
	 */
	TSubclassOf<UFGItemDescriptor> FindItemClass(const FString& Query, FString& OutError);

	/**
	 * 0.7: a recipe this machine can use now (unlocked), by its in-game name with or without spaces ("Iron Plate",
	 * "CoatedIronPlate", a unique part of it) or its class name ("Recipe_IronPlate"). Null with the reason in OutError.
	 */
	TSubclassOf<UFGRecipe> FindRecipeFor(AFGBuildableManufacturer* Machine, const FString& Query, FString& OutError);

	/** 0.4: the sign texts with {v} in them, as keys and texts. False when there is none. */
	bool SignTemplatesOf(const AFGBuildableWidgetSign* Sign, TArray<FString>& OutKeys, TArray<FString>& OutTemplates);

	/**
	 * The inventory "fill" reads. Input: the fuel slot of a fuel generator, the input of a manufacturer, the storage of a
	 * container or of a freight platform. Output: the output of a manufacturer or a miner, the waste of a nuclear plant.
	 * OutOnlySlot is the one slot to read, or INDEX_NONE for all of them.
	 */
	bool PickInventory(AFGBuildable* Building, bool bOutput, UFGInventoryComponent*& OutInventory, int32& OutOnlySlot);

	/**
	 * Fill rule: every slot counts the same, as items / slot size of its own item (GetSlotSize, else the item's stack
	 * size), and an empty slot as 0. OutFill is fullness() of the average: with one slot it is exactly
	 * fullness(items, slot size), e.g. coal in a coal generator is fullness(items, 100). OutItems is the item count of
	 * the read slots (fluids in litres), used by threshold sensors.
	 */
	bool ReadInventory(UFGInventoryComponent* Inventory, int32 OnlySlot, uint8& OutFill, int64& OutItems);

	/** m^3 (float, as the reservoir reports it) to whole litres; NaN or negative is 0. */
	int64 ToLitres(float CubicMeters);

	/** Every rule of the splitter pointed at one output. "None" rules are dropped: they would block that output. */
	TArray<FSplitterSortRule> RedirectRules(const TArray<FSplitterSortRule>& Rules, int32 Output);

	bool SameRules(const TArray<FSplitterSortRule>& Left, const TArray<FSplitterSortRule>& Right);

	/** "[Coal -> 1] [WildCard -> 0]": the class names and OutputIndex values, to calibrate left/center/right in game. */
	FString DescribeRules(const TArray<FSplitterSortRule>& Rules);

	/**
	 * Splitter outputs as FSplitterSortRule::OutputIndex. The words left, center and right are the ones 0.2 chose and
	 * saved templates use, so they keep their numbers 0, 1 and 2; on a floor splitter the real sides are straight, right
	 * and left (SlgKinds::SplitterSideText).
	 */
	bool ParseSplitterOutput(const FString& Text, int32& Out);

	/**
	 * 0.4: the power circuit a building is on, valid for this tick only (resolve, use and drop). A factory uses its
	 * power info; anything else (poles, wall outlets) its first power connection that is on a circuit. Switches are
	 * refused by the commands: they sit between two circuits (use power0/power1).
	 */
	UFGPowerCircuit* CircuitOf(AFGBuildable* Building);

	/** 0.4: true for a building whose power circuit the battery, fuse and load sensors can read. */
	bool HasPowerCircuit(AFGBuildable* Building);

	/** 0.4: part / whole as a percent threshold (15/0) or as fullness 0..15, in thousandths to keep the arithmetic integer. */
	uint8 PercentReading(double Part, double Whole, int32 Threshold, bool bBelow);

	/** 1.1: part / whole as a whole percent, for the windows; 0 when there is no whole. */
	int64 PercentOf(double Part, double Whole);

	/**
	 * Standby only where pausing production means something: machines, generators and extractors. Storage, fluid
	 * buffers, train platforms and the trading post are factories too, but what a pause does there is unknown.
	 */
	bool HasStandby(const AFGBuildable* Building);

	/** What /logic can do with a building, for /logic buildings and /logic look. */
	FString Capabilities(AFGBuildable* Building);

	/** 0.6: the /logic add command that makes this part again (sensors and actuators are written from their link). */
	FString SpecCommand(const slg::Spec& Spec);

	/** 0.6: a template name: letters, digits, - and _, at most 40, lower case. Empty when it has anything else. */
	FString TemplateName(const FString& Text);

	/** 0.6: where /logic export writes templates on the server (shared by every world of this server). */
	FString TemplateDir();

	/** 0.6: a pin of a template line: %k is the output of the k-th part the template made, %k.n its input n. */
	FString TemplatePin(const slg::Pin& Pin, const TMap<uint32, int32>& Order);

	/** 0.6: the built-in templates: name, the arguments they take, what they do, and their lines ($n = argument n). */
	struct FSlgPreset
	{
		const TCHAR* Name;
		const TCHAR* Arguments;
		const TCHAR* What;
		TArray<const TCHAR*> Lines;
	};

	const TArray<FSlgPreset>& Presets();

	/** 0.6: a stable key for a player (unique net id, else the name) and the name to show. */
	FString PlayerKey(const AFGPlayerController* Player);

	FString PlayerLabel(const AFGPlayerController* Player);

	TArray<FString> UsageLines();
}
