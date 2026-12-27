// Types shared by the subsystem, the placed pieces, the network object and the windows (1.1).
//
// The three link enums moved here from SatisfactoryLogicSubsystem.h unchanged: saves store their value names, so no
// name may change or go away. Everything new in this file is replicated or client-only and never saved.

#pragma once

#include "CoreMinimal.h"
#include "Templates/SubclassOf.h"
#include "SatisfactoryLogicTypes.generated.h"

class AFGBuildable;

UENUM()
enum class ESlgBindingRole : uint8
{
	Sensor,
	Actuator
};

UENUM()
enum class ESlgSensorSource : uint8
{
	/** The switch's own lever: on = 15, off = 0. A player flips it by hand. */
	Lever,
	/** Power on the circuit connected to side 0 of the switch: 15 with power, 0 without. */
	PowerSide0,
	/** Same for side 1. */
	PowerSide1,
	// The values below were added in 0.2; keep the order (saves store the number).
	/** Fullness 0..15 of the input inventory (the fuel slot of a fuel generator, the storage of a container). */
	FillInput,
	/** Fullness 0..15 of the output inventory (machines and miners). */
	FillOutput,
	/** Fullness 0..15 of a fluid buffer (content against capacity). */
	Fluid,
	/** 15 while the building is producing, else 0. */
	Running,
	// The values below were added in 0.4; keep the order.
	/** Charge 0..15 of all batteries on the building's power circuit (0 without batteries), or 15/0 against a percent. */
	Battery,
	/** 15 while the fuse of the building's power circuit is blown, else 0. */
	Fuse,
	/** Consumption against production capacity of the building's power circuit, 0..15, or 15/0 against a percent. */
	Load,
	/** Flow through a pipeline pump or valve against its maximum, 0..15, or 15/0 against a percent. */
	Flow,
	/** The world's clock, no building: 15 by day, 0 by night. */
	Day,
	/** The world's clock, no building: the hour 0..23 halved (0..11), or 15/0 against an hour. */
	Hour,
	// The values below were added in 0.5; keep the order.
	/** 15 while a train, truck or drone is docked at the station, platform, truck station or drone port, else 0. */
	Docked,
	/** 15 while a freight platform, truck station or drone port is loading or unloading, else 0. */
	Transfer,
	/** A rail signal: 15 while it shows clear (green), else 0. */
	RailSignal,
	/** A rail switch: its position (0 = first track), saturated at 15. */
	RailSwitch,
	/** The dimensional depot, no building: how full one item is against its limit (0..15), or 15/0 against N items. */
	Depot,
	// The values below were added in 0.6; keep the order.
	/** The AWESOME Sink, no building: progress towards the next coupon 0..15, or 15/0 against a percent. */
	Sink,
	/** The AWESOME Sink, no building: coupons to print, saturated at 15, or 15/0 against N coupons. */
	Coupons,
	/** The game phase (space elevator), no building: 0 for the first phase, 1 for the next... saturated at 15. */
	Phase,
	/** Players connected to the server, no building: the count saturated at 15, or 15/0 against N players. */
	Players,
	/** A personnel elevator: the floor its cabin is at, 0 the lowest, saturated at 15. */
	Elevator,
	// The values below were added in 0.7; keep the order.
	/** A door: 15 while it is open or opening, 0 while it is closed or closing. */
	Door,
	/** A nuclear power plant's warning: 0 none, 1 waste full, 2 the fuel does not match the waste inside. */
	Nuclear,
	/** A manufacturer: 15 while its recipe is Recipes[0], else 0. */
	Recipe,
	/** A named wireless channel, no building: the highest value sent on it by the tx outputs, one frame later. */
	ChannelRx
};

/** What an actuator drives. Added in 0.2; a 0.1 save has no value and loads as PowerSwitch. */
UENUM()
enum class ESlgActuatorKind : uint8
{
	/** Switch on with a signal > 0, off with 0. Uses FSlgBinding::Switch. */
	PowerSwitch,
	/** A factory building runs with a signal > 0 and is put in standby (production paused) with 0. */
	Standby,
	/** A smart or programmable splitter: with a signal > 0 every sort rule points at one output; with 0 the rules it had are put back. */
	Splitter,
	/** A light or a light control panel: on with a signal > 0, off with 0. */
	Light,
	/** 0.4: when the signal goes from 0 to > 0, reset the blown fuse of the building's power circuit. */
	FuseReset,
	/** 0.4: the flow limit of a pipeline valve or pump: 0 closed, 15 fully open, n = n/15 of its maximum. */
	Valve,
	/** 0.4: a sign as a display: the value replaces {v} in the sign texts saved when the output was made. */
	Sign,
	/** 0.5: a freight platform or truck station loads with a signal > 0 and unloads with 0. */
	LoadMode,
	/** 0.5: a rail switch goes to position min(signal, positions - 1): 0 the first track, 1 the second... */
	RailSwitch,
	/** 0.6: a personnel elevator is sent to floor min(signal, floors - 1), 0 the lowest, when the signal changes. */
	ElevatorCall,
	/** 0.7: a door that can be locked: locked with 0; with a signal > 0 automatic, or held open (bDoorStaysOpen). */
	Door,
	/** 0.7: a manufacturer is set to Recipes[min(signal, count - 1)] once its input and output inventories are empty. */
	Recipe,
	/** 0.7: sends the signal on a named wireless channel (FSlgBinding::Channel), read by the rx inputs. */
	ChannelTx,
	/** 1.2: no machine; when the signal goes from 0 to > 0, a text in everybody's chat (FSlgBinding::MessageText). */
	Message
};

/** 1.2: how a sensor with several machines makes one number of them. Saved by name. */
UENUM()
enum class ESlgCombine : uint8
{
	/** The machine with the least: "all of them have at least N". */
	Lowest,
	/** The machine with the most: "any of them has at least N". */
	Highest,
	/** Items only: all of them together. */
	Total
};

/** 1.2: what a sign shows. Saved by name. */
UENUM()
enum class ESlgSignMode : uint8
{
	/** The signal 0..15, the only way before 1.2. */
	Signal,
	OnOff,
	/** The number behind the sensor that is wired to it; ON or OFF when there is none. */
	Number
};

/** What a placed piece is. */
UENUM()
enum class ESlgPieceKind : uint8
{
	None,
	And,
	Or,
	Not,
	Xor,
	Nand,
	Nor,
	Latch,
	Toggle,
	Sensor,
	Output,
	Lever,
	// Added in 1.2.
	Delay,
	Clock,
	Pulse
};

/** Why a piece does or does not work; the windows turn it into one sentence. */
UENUM()
enum class ESlgPieceStatus : uint8
{
	Starting,
	Ok,
	/** A sensor or output with nothing chosen yet. */
	NoTarget,
	/** Its machine was dismantled. */
	TargetGone,
	/** The machine is there, but there is nothing to read now; the last value is kept. */
	NoReading,
	/** An input has no cable; FSlgPieceView::InputMask says which. */
	InputMissing,
	/** A splitter output whose splitter has no rule to redirect. */
	NoNormalRule,
	PartFailed,
	/** The saved logic could not be read and nothing runs. */
	Frozen,
	/** 1.2: a splitter with no belt on its input, or on none of its outputs. */
	NoBelt,
	/** 1.2: a sensor with several machines that lost some of them; it reads the others. */
	SomeGone
};

/** The answer to one request of a player. */
UENUM()
enum class ESlgResult : uint8
{
	Ok,
	NotRunning,
	Frozen,
	NoPermission,
	NotYours,
	UnknownPart,
	BadPin,
	NotOutputToInput,
	InputTaken,
	SamePart,
	TooFar,
	InBlueprintDesigner,
	CannotAfford,
	BadTarget,
	WrongKind,
	BadNumber,
	/** Another part already controls the splitter; the detail is its number. */
	TargetBusy,
	NoNormalRule,
	RateLimited,
	StaleView,
	Refused,
	// Added in 1.2.
	NameTaken,
	BadName,
	/** The sensor has as many machines as it can read. */
	TooMany,
	/** A test needs a cable on the piece, so that there is something to go back to. */
	NotWired,
	// Added in 1.2.1.
	NameTooLong
};

/** One port of a piece. The table is fixed per kind, so client and server agree without replicating it. */
struct FSlgPortDef
{
	bool bOutput = false;
	/** The core pin: an input number, or slg::kOut (0xFF). */
	uint8 Pin = 0;
	/** In the piece's own space, cm. */
	FVector LocalPos = FVector::ZeroVector;
	/** Text table id (ESlgText) of the port's name. */
	uint16 LabelId = 0;
};

/** What every client may know about one piece: enough for its lamp, its cables, its label and its window. */
USTRUCT()
struct FSlgPieceView
{
	GENERATED_BODY()

	UPROPERTY()
	uint8 Value = 0;

	UPROPERTY()
	ESlgPieceStatus Status = ESlgPieceStatus::Starting;

	/** Bit n: input n has a wire in the core. */
	UPROPERTY()
	uint8 InputMask = 0;

	UPROPERTY()
	ESlgSensorSource Source = ESlgSensorSource::Lever;

	UPROPERTY()
	ESlgActuatorKind Output = ESlgActuatorKind::PowerSwitch;

	UPROPERTY()
	int32 Threshold = -1;

	UPROPERTY()
	bool bBelow = false;

	/** The number behind a sensor (items, percent...), or -1. */
	UPROPERTY()
	int32 Raw = -1;

	/** 1.2: ON only when the number is exactly the threshold. */
	UPROPERTY()
	bool bExact = false;

	/** 1.2: the number that turns it OFF again, or -1 when it is the threshold itself. */
	UPROPERTY()
	int32 OffThreshold = -1;

	/** 1.2: how many machines a sensor reads. */
	UPROPERTY()
	uint8 Machines = 0;

	UPROPERTY()
	ESlgCombine Combine = ESlgCombine::Lowest;

	/** 1.2: a player is testing this output now. */
	UPROPERTY()
	bool bTesting = false;

	/** 1.2, delay, clock and pulse: tenths of a second (a clock: ON, then OFF). */
	UPROPERTY()
	int32 TimeA = 0;

	UPROPERTY()
	int32 TimeB = 0;

	bool operator==(const FSlgPieceView& Other) const
	{
		return EqualsIgnoringRaw(Other) && Raw == Other.Raw;
	}

	bool EqualsIgnoringRaw(const FSlgPieceView& Other) const
	{
		return Value == Other.Value && Status == Other.Status && InputMask == Other.InputMask && Source == Other.Source
			&& Output == Other.Output && Threshold == Other.Threshold && bBelow == Other.bBelow && bExact == Other.bExact
			&& OffThreshold == Other.OffThreshold && Machines == Other.Machines && Combine == Other.Combine
			&& bTesting == Other.bTesting && TimeA == Other.TimeA && TimeB == Other.TimeB;
	}
};

/** 1.2: the names around one piece. Apart from the view, because they hardly ever change. */
USTRUCT()
struct FSlgPieceNames
{
	GENERATED_BODY()

	/** The name of the piece itself; often empty. */
	UPROPERTY()
	FString Name;

	/** The name of its (first) machine; often empty. */
	UPROPERTY()
	FString TargetName;

	UPROPERTY()
	TSubclassOf<AFGBuildable> TargetClass = nullptr;

	/** Every machine it reads or drives. A machine that is far away is null on a client. */
	UPROPERTY()
	TArray<TObjectPtr<AFGBuildable>> Machines;

	/** The names of Machines, in the same order; empty for one without a name. */
	UPROPERTY()
	TArray<FString> MachineNames;

	/** In a .cpp: comparing the class needs the whole AFGBuildable, which this header only declares. */
	bool operator==(const FSlgPieceNames& Other) const;
};

/** What a sensor or output is connected to, as the window edits it. */
USTRUCT()
struct FSlgLinkSettings
{
	GENERATED_BODY()

	UPROPERTY()
	ESlgBindingRole Role = ESlgBindingRole::Sensor;

	UPROPERTY()
	ESlgSensorSource Source = ESlgSensorSource::FillInput;

	UPROPERTY()
	ESlgActuatorKind Output = ESlgActuatorKind::PowerSwitch;

	UPROPERTY()
	TObjectPtr<AFGBuildable> Target = nullptr;

	/** False: keep the stored machine. A far machine is null on the client, which must not read as "no machine". */
	UPROPERTY()
	bool bChangeTarget = false;

	/** -1: the signal follows the amount 0..15. */
	UPROPERTY()
	int32 Threshold = -1;

	UPROPERTY()
	bool bBelow = false;

	/** FSplitterSortRule::OutputIndex, or -1 while the player has not chosen a side. */
	UPROPERTY()
	int32 SplitterOutput = -1;

	UPROPERTY()
	bool bDoorStaysOpen = false;

	/** The text field of a sign that shows the value. */
	UPROPERTY()
	FString SignField;

	// Added in 1.2.
	UPROPERTY()
	bool bExact = false;

	UPROPERTY()
	int32 OffThreshold = -1;

	UPROPERTY()
	ESlgCombine Combine = ESlgCombine::Lowest;

	UPROPERTY()
	ESlgSignMode SignMode = ESlgSignMode::Signal;

	UPROPERTY()
	FString MessageText;
};

/** 1.2: one more machine of a sensor, as the window lists it. */
USTRUCT()
struct FSlgMachineInfo
{
	GENERATED_BODY()

	/** The server's own name of the actor: what the window sends back to take it away or find it. Empty: it is gone. */
	UPROPERTY()
	FString Key;

	UPROPERTY()
	FString Name;

	UPROPERTY()
	TSubclassOf<AFGBuildable> Class = nullptr;
};

/** One part of the circuit for the Terminal's list and the piece window. */
USTRUCT()
struct FSlgPartInfo
{
	GENERATED_BODY()

	UPROPERTY()
	int64 Id = 0;

	/** slg::Kind and its three parameters. */
	UPROPERTY()
	uint8 CoreKind = 0;

	UPROPERTY()
	int32 P0 = 0;

	UPROPERTY()
	int32 P1 = 0;

	UPROPERTY()
	int32 P2 = 0;

	/** 1.2: the name of the part itself; often empty. */
	UPROPERTY()
	FString Name;

	UPROPERTY()
	bool bHasLink = false;

	UPROPERTY()
	FSlgLinkSettings Link;

	/** The name given with /logic name or the building's tag; often empty. */
	UPROPERTY()
	FString TargetName;

	UPROPERTY()
	TSubclassOf<AFGBuildable> TargetClass = nullptr;

	/** 1.2: the server's own name of the (first) machine; empty when it is gone. */
	UPROPERTY()
	FString TargetKey;

	/** 1.2: the machines of a sensor after the first one. */
	UPROPERTY()
	TArray<FSlgMachineInfo> MoreMachines;

	/** A placed piece owns this part; false for parts made with /logic. */
	UPROPERTY()
	bool bHasBuilding = false;

	UPROPERTY()
	bool bMayEdit = false;

	UPROPERTY()
	ESlgPieceStatus Status = ESlgPieceStatus::Starting;
};

USTRUCT()
struct FSlgWireInfo
{
	GENERATED_BODY()

	UPROPERTY()
	int64 From = 0;

	UPROPERTY()
	uint8 FromPin = 0;

	UPROPERTY()
	int64 To = 0;

	UPROPERTY()
	uint8 ToPin = 0;

	UPROPERTY()
	bool bHasCable = false;
};

/** One machine a sensor or output could use. */
USTRUCT()
struct FSlgTargetInfo
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<AFGBuildable> Building = nullptr;

	UPROPERTY()
	FString Name;

	UPROPERTY()
	int32 Metres = 0;

	/** The part that already drives this machine, or 0. */
	UPROPERTY()
	int64 ControlledBy = 0;

	/** 1.2, sensors: what its usual reading counts now, or -1. */
	UPROPERTY()
	int32 Raw = -1;

	UPROPERTY()
	ESlgSensorSource RawSource = ESlgSensorSource::Lever;
};
