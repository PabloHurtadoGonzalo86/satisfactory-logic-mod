// The server half of Satisfactory Logic (docs/spec/02-api-nucleo.md sections 4, 7 and 8).
//
// SML spawns this actor on the server only (SpawnOnServer). It owns the engine-independent core (slg::Simulator and
// slg::host::FrameDriver), runs it from PreFactoryTick through a factory tick handler, saves both core blobs and the
// links to vanilla buildings with the world, and executes the /logic chat command.
//
// Inputs (sensors) read a vanilla power switch (its lever, or whether the power circuit on one of its two sides has
// power) and, since 0.2, any factory building: how full an inventory or a fluid buffer is, or whether it is producing.
// Outputs (actuators) turn a power switch on or off and, since 0.2, put a machine in standby, send everything a smart
// splitter sorts to one output, or turn a light on or off. 0.4 added power circuits, fluids, the clock and signs; 0.5
// adds logistics: docked and transferring vehicles, rail signals and switches, load or unload mode, and the depot.

#pragma once

#include "CoreMinimal.h"
#include "Buildables/FGBuildableSplitterSmart.h"
#include "FGSaveInterface.h"
#include "Subsystem/ModSubsystem.h"
#include "SatisfactoryLogicSubsystem.generated.h"

class AFGBuildable;
class AFGBuildableCircuitSwitch;
class AFGBuildableSubsystem;
class AFGPlayerController;
class UFGItemDescriptor;
class UFGRecipe;
class USatisfactoryLogicTickHandler;
struct FSlgRuntime;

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
	ChannelTx
};

/** 0.6: who may change the logic with /logic. Saved with the world; only a server admin changes it. */
UENUM()
enum class ESlgPermission : uint8
{
	/** Every player (the only behaviour before 0.6). */
	Everyone,
	/** Every player adds parts; only a part's owner (or an admin) changes or removes it. */
	Owners,
	/** Only server admins change anything; everyone else can only look. */
	Admins
};

/** 0.6: who made a part, for the Owners permission. */
USTRUCT()
struct FSlgPartOwner
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	int64 ComponentId = 0;

	/** The player's unique net id as text (or the name when there is none). */
	UPROPERTY(SaveGame)
	FString OwnerId;

	/** The player's name when the part was made, to show it. */
	UPROPERTY(SaveGame)
	FString OwnerName;
};

/** Links one sensor or actuator of the logic network to a vanilla building. Saved with the world. */
USTRUCT()
struct FSlgBinding
{
	GENERATED_BODY()

	/** slg::ComponentId (1..0xFFFFFFFE). Stored as int64 because UPROPERTY has no unsigned 32-bit Blueprint type. */
	UPROPERTY(SaveGame)
	int64 ComponentId = 0;

	UPROPERTY(SaveGame)
	ESlgBindingRole Role = ESlgBindingRole::Sensor;

	/** Only meaningful for sensors. */
	UPROPERTY(SaveGame)
	ESlgSensorSource Source = ESlgSensorSource::Lever;

	/**
	 * The switch, for the lever/power0/power1 sensors and the power switch actuator (the only links 0.1 had).
	 * Null or pending kill once the switch is dismantled; the sensor then keeps its last value.
	 */
	UPROPERTY(SaveGame)
	TObjectPtr<AFGBuildableCircuitSwitch> Switch = nullptr;

	/** 0.2: the building of every other sensor and actuator. Same rule when it is dismantled. */
	UPROPERTY(SaveGame)
	TObjectPtr<AFGBuildable> Target = nullptr;

	/**
	 * 0.2, fill sensors: -1 reads fullness 0..15. Otherwise the sensor reads 15 or 0 by comparing the number of items
	 * in the read slots with this value: items >= Threshold, or items < Threshold when bBelowThreshold.
	 * 0.4, battery, load and flow sensors: the same with a percent of the charge, the load or the flow.
	 */
	UPROPERTY(SaveGame)
	int32 Threshold = -1;

	UPROPERTY(SaveGame)
	bool bBelowThreshold = false;

	/** 0.2: only meaningful for actuators. */
	UPROPERTY(SaveGame)
	ESlgActuatorKind ActuatorKind = ESlgActuatorKind::PowerSwitch;

	/** 0.2, splitter actuator: the FSplitterSortRule::OutputIndex every rule gets while the signal is > 0. */
	UPROPERTY(SaveGame)
	int32 SplitterOutput = 0;

	/** 0.2, splitter actuator: true while the splitter runs with the rewritten rules and SavedSortRules holds its own. */
	UPROPERTY(SaveGame)
	bool bSplitterOverride = false;

	/** 0.2, splitter actuator: the rules the splitter had before the override, put back when the signal returns to 0. */
	UPROPERTY(SaveGame)
	TArray<FSplitterSortRule> SavedSortRules;

	/**
	 * 0.2.1, sensors: read with /logic pulse. The driver's Pulse mode turns every offered reading into a one-step pulse
	 * (spec 02 section 7.2), so a pulse sensor is offered a reading only when it differs from the previous one.
	 */
	UPROPERTY(SaveGame)
	bool bPulse = false;

	/** Not saved: the last reading of a pulse sensor, -1 before the first one (which only sets it, never pulses). */
	int32 LastReading = -1;

	/** Not saved, 0.4 fuse reset actuator: the last written signal was > 0. Only a 0 -> >0 change resets the fuse. */
	bool bWasOn = false;

	/** 0.4, sign actuator: the sign's text elements that held {v} when the output was made, and those texts. */
	UPROPERTY(SaveGame)
	TArray<FString> SignKeys;
	UPROPERTY(SaveGame)
	TArray<FString> SignTemplates;

	/** Not saved, sign actuator: when it was last written (world seconds), to write a sign at most twice a second. */
	double LastWriteSeconds = -1.0;

	/** Not saved: the last write was put off on purpose (not a failure); the driver offers the value again. */
	bool bDeferred = false;

	/** 0.5, depot sensor: the item it reads in the dimensional depot. */
	UPROPERTY(SaveGame)
	TSubclassOf<UFGItemDescriptor> Item = nullptr;

	/** 0.6, fill and depot sensors: > 0 reads items / Scale saturated at 15 (one step every Scale items). */
	UPROPERTY(SaveGame)
	int32 Scale = 0;

	/** 0.7, door actuator: with a signal > 0 the door is held open instead of automatic. */
	UPROPERTY(SaveGame)
	bool bDoorStaysOpen = false;

	/** 0.7, recipe sensor (one recipe) and actuator (the recipe for signal 0, 1, ...). */
	UPROPERTY(SaveGame)
	TArray<TSubclassOf<UFGRecipe>> Recipes;

	/** 0.7, rx sensor and tx actuator: the channel name (letters, digits, - and _, lowercase). */
	UPROPERTY(SaveGame)
	FString Channel;

	/** 0.7, tx actuator: the value it sends now. Saved: after a load the driver does not write actuators again. */
	UPROPERTY(SaveGame)
	uint8 ChannelValue = 0;
};

/** 0.2: a name given to a building with /logic name, so commands can find buildings that have no name tag. */
USTRUCT()
struct FSlgBuildingName
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	FString Name;

	UPROPERTY(SaveGame)
	TObjectPtr<AFGBuildable> Building = nullptr;
};

UCLASS()
class SATISFACTORYLOGIC_API ASatisfactoryLogicSubsystem : public AModSubsystem, public IFGSaveInterface
{
	GENERATED_BODY()
public:
	ASatisfactoryLogicSubsystem();

	/** The subsystem of this world, or nullptr (a remote client never has one). */
	static ASatisfactoryLogicSubsystem* Get(UWorld* World);

	/**
	 * Runs one /logic command line (arguments without the command name) and returns the reply lines.
	 * Only call it on the server, outside the factory tick (chat commands run on the game thread between ticks).
	 * Player is the sender's controller, or nullptr (server console): it is only used to find the building the
	 * player is looking at.
	 */
	TArray<FString> ExecuteCommand(const TArray<FString>& Args, AFGPlayerController* Player);

	/** Called by the tick handler from PreFactoryTick. Spec 02 section 7.1. */
	void OnPreFactoryTick(AFGBuildableSubsystem* BuildableSubsystem, float DeltaSeconds);

	//~ Begin IFGSaveInterface
	virtual void PreSaveGame_Implementation(int32 saveVersion, int32 gameVersion) override;
	virtual void PostSaveGame_Implementation(int32 saveVersion, int32 gameVersion) override;
	virtual void PreLoadGame_Implementation(int32 saveVersion, int32 gameVersion) override;
	virtual void PostLoadGame_Implementation(int32 saveVersion, int32 gameVersion) override;
	virtual void GatherDependencies_Implementation(TArray<UObject*>& out_dependentObjects) override;
	virtual bool NeedTransform_Implementation() override;
	virtual bool ShouldSave_Implementation() const override;
	//~ End IFGSaveInterface

	//~ Begin AActor interface
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void BeginDestroy() override;
	//~ End AActor interface

protected:
	//~ Begin AModSubsystem interface
	virtual void BeginPlay() override;
	//~ End AModSubsystem interface

private:
	/** Builds the core from the saved blobs (or empty). Spec 02 section 7.6, "start the world". */
	void StartCore();
	void DestroyCore();

	void TryRegisterHandler();
	void UnregisterHandler();

	/** Reads one sensor binding. False when there is nothing to read (building gone, circuit not found). */
	bool ReadSensor(const FSlgBinding& Binding, uint8& OutValue) const;

	/** Writes one actuator value. False when it could not be written (building gone, no authority). */
	bool WriteActuator(FSlgBinding& Binding, uint8 Value);

	/** Puts back the sort rules of every splitter released by remove/clear. Called from PreFactoryTick. */
	void ApplyPendingRestores();

	const FSlgBinding* FindBinding(int64 ComponentId) const;
	FSlgBinding* FindBindingMutable(int64 ComponentId);
	void RemoveBindingsOf(int64 ComponentId);

	/** Queues the restore of a splitter actuator that is overriding its splitter. */
	void ReleaseBinding(const FSlgBinding& Binding);

	/** The buildings the logic can use, in the order /logic buildings numbers them (@0, @1...). */
	TArray<AFGBuildable*> ListUsableBuildings() const;

	/** The usable building the player is looking at, or nullptr with the reason in OutError. */
	AFGBuildable* FindAimedBuilding(AFGPlayerController* Player, FString& OutError) const;

	/**
	 * Finds a building: "" or "here" is the one the player is looking at, "@n" the index of /logic buildings, otherwise
	 * a name given with /logic name or a name tag (power switches), exactly or as a unique part.
	 */
	AFGBuildable* FindBuilding(const FString& Query, AFGPlayerController* Player, FString& OutError) const;

	/** The /logic name of a building, or its name tag, or empty. */
	FString NameOf(AFGBuildable* Building) const;

	/** How a building is shown in chat. */
	FString BuildingLabel(AFGBuildable* Building) const;

	/** One line about a binding for /logic list. */
	FString DescribeBinding(const FSlgBinding& Binding) const;

	/**
	 * 0.6: the /logic sensor or actuator command that makes this binding again, for /logic export. The building is
	 * written by its /logic name or name tag; bOutNamed is false when it has none (the line will not import).
	 */
	FString LinkCommand(const FSlgBinding& Binding, bool& bOutNamed) const;

	/** 0.6: true for the server console, the host of a listen server and server admins. */
	bool IsAdmin(AFGPlayerController* Player) const;

	/** 0.6: records who made a part (for the Owners permission). */
	void RecordOwner(int64 ComponentId, AFGPlayerController* Player);

	/** 0.6: may this player change or remove the part. */
	bool CanTouch(int64 ComponentId, AFGPlayerController* Player) const;

	/** Version of this plugin's own saved data (the game's versions belong to the game, spec 02 section 6.5). */
	UPROPERTY(SaveGame)
	int32 LogicSaveVersion;

	/** slg::Simulator::encode() at the last save ("SLGC", spec 02 section 6.2). */
	UPROPERTY(SaveGame)
	TArray<uint8> SimulatorBlob;

	/** slg::host::FrameDriver::encode() taken in the same instant ("SLGD", spec 02 section 7.5). */
	UPROPERTY(SaveGame)
	TArray<uint8> DriverBlob;

	UPROPERTY(SaveGame)
	TArray<FSlgBinding> Bindings;

	/** 0.2: names given with /logic name. */
	UPROPERTY(SaveGame)
	TArray<FSlgBuildingName> BuildingNames;

	/** 0.6: who may change the logic. */
	UPROPERTY(SaveGame)
	ESlgPermission Permission = ESlgPermission::Everyone;

	/** 0.6: who made each part (parts from before 0.6 have no entry: only admins touch them in Owners mode). */
	UPROPERTY(SaveGame)
	TArray<FSlgPartOwner> PartOwners;

	/** 0.2: splitters whose rules must be put back on the next factory tick (their actuator was removed). */
	UPROPERTY(SaveGame)
	TArray<FSlgBinding> PendingRestores;

	UPROPERTY()
	TObjectPtr<USatisfactoryLogicTickHandler> TickHandler;

	TWeakObjectPtr<AFGBuildableSubsystem> RegisteredOn;
	bool bHandlerRegistered = false;
	int32 RegisterAttempts = 0;

	/** Owned core. A raw pointer so the generated code never needs the core's types; freed in DestroyCore. */
	FSlgRuntime* Runtime = nullptr;

	/** The saved blob could not be read (newer format or corrupt): keep it untouched and run nothing. */
	bool bFrozen = false;
	FString FrozenReason;

	int64 FactoryCalls = 0;
	int64 FailedWrites = 0;
};
