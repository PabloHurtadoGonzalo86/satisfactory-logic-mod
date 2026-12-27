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
#include "TimerManager.h"
#include "Buildables/FGBuildableSplitterSmart.h"
#include "FGSaveInterface.h"
#include "SatisfactoryLogicTypes.h"
#include "Subsystem/ModSubsystem.h"
#include "SatisfactoryLogicSubsystem.generated.h"

class AFGBuildable;
class AFGBuildableCircuitSwitch;
class AFGBuildableSubsystem;
class AFGPlayerController;
class ASatisfactoryLogicCable;
class ASatisfactoryLogicGate;
class UFGItemDescriptor;
class UFGRecipe;
class USatisfactoryLogicTickHandler;
struct FSlgRuntime;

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

	// 1.2. Every default is what a link of 1.1 did.

	/** Sensors with a threshold: ON only when the number is exactly the threshold. */
	UPROPERTY(SaveGame)
	bool bExactly = false;

	/**
	 * Sensors with a threshold, -1 without: once ON it stays ON until the number falls below this one (at least N), or
	 * reaches it (below N). bHeldOn is that memory; only the factory call changes it.
	 */
	UPROPERTY(SaveGame)
	int32 OffThreshold = -1;
	UPROPERTY(SaveGame)
	bool bHeldOn = false;

	/** Sensors of one machine: more machines read together with Target, and how they make one number. */
	UPROPERTY(SaveGame)
	TArray<TObjectPtr<AFGBuildable>> MoreTargets;
	UPROPERTY(SaveGame)
	ESlgCombine Combine = ESlgCombine::Lowest;

	/** Sign actuator. Signal is what it did before 1.2. */
	UPROPERTY(SaveGame)
	ESlgSignMode SignMode = ESlgSignMode::Signal;

	/** Not saved, sign actuator: what it shows now, and when that was last worked out (world seconds). */
	FString LastSignText;
	double LastSignSeconds = -1.0;

	/** Message actuator: the text, and whether it has been sent for the signal that is ON now. */
	UPROPERTY(SaveGame)
	FString MessageText;
	UPROPERTY(SaveGame)
	bool bMessageSent = false;
};

/** 1.2: a name a player gave to a part, so that windows and commands can speak of it. */
USTRUCT()
struct FSlgPartName
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	int64 ComponentId = 0;

	UPROPERTY(SaveGame)
	FString Name;
};

/** 1.2, not saved: a player holds an output ON or OFF for a moment to see what it does. */
struct FSlgOutputTest
{
	uint8 Value = 0;
	bool bWritten = false;
	double EndsAt = 0.0;
	/** What the link remembered before the test: a fuse or a message must not act twice on the same signal. */
	bool bWasOn = false;
	bool bMessageSent = false;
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

/** 1.1, not saved: the splitter and side of a part whose splitter another part took over, for the way back. */
struct FSlgReleasedSide
{
	TWeakObjectPtr<AFGBuildable> Splitter;
	int32 Output = -1;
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

	// 1.1: the API of the placed pieces, the cables and the windows (SatisfactoryLogicApi.cpp). Game thread, server,
	// outside the factory tick. A null Player is the server itself and passes every permission, so never pass null on
	// behalf of a real player.

	/** From BeginPlay of a piece. Its part is made or found again in the next drain. */
	void RegisterPiece(ASatisfactoryLogicGate* Piece);
	/** From EndPlay; the core is not edited (the world may only be closing). */
	void UnregisterPiece(ASatisfactoryLogicGate* Piece);
	void RegisterCable(ASatisfactoryLogicCable* Cable);
	void UnregisterCable(ASatisfactoryLogicCable* Cable);

	/** Removes the part and the wires of its cables. Safe to call twice. */
	void OnPieceDismantled(ASatisfactoryLogicGate* Piece);
	/** Removes the wire of the cable. Safe to call twice. */
	void OnCableDismantled(ASatisfactoryLogicCable* Cable);

	/** The full judgement of a new cable; the ends may come in any order. The core has the last word when it is linked. */
	ESlgResult CheckCable(const ASatisfactoryLogicGate* A, uint8 PinA, const ASatisfactoryLogicGate* B, uint8 PinB,
		AFGPlayerController* Player) const;
	/** Builds the cable actor the build gun would build, and charges the player for it. */
	ESlgResult SpawnCable(ASatisfactoryLogicGate* From, ASatisfactoryLogicGate* To, uint8 InPin, AFGPlayerController* Player,
		ASatisfactoryLogicCable** OutCable = nullptr);
	/** Frees one input, whether a cable or a /logic command wired it. */
	ESlgResult Disconnect(int64 PartId, uint8 InPin, AFGPlayerController* Player);
	/** OutDetail: the part in the way (TargetBusy), or another output on the same machine (Ok, a warning). */
	ESlgResult ConfigureLink(int64 PartId, const FSlgLinkSettings& Settings, bool bTakeOver, AFGPlayerController* Player,
		int64& OutDetail);
	ESlgResult SetLever(int64 PartId, bool bOn, AFGPlayerController* Player);
	/** The use key on a lever: the other state, one player at a time and at most a few times a second. */
	ESlgResult FlipLever(ASatisfactoryLogicGate* Lever, AFGPlayerController* Player);
	/** Only for a part no building owns. */
	ESlgResult DeleteLoosePart(int64 PartId, AFGPlayerController* Player);
	// 1.2.

	/** Names a part; an empty name takes it away. */
	ESlgResult SetPartName(int64 PartId, const FString& Name, AFGPlayerController* Player);
	/** Names a machine, for the windows and for /logic name; a power switch gets the game's own tag. */
	ESlgResult SetBuildingName(AFGBuildable* Building, const FString& Name, AFGPlayerController* Player);
	/** 1.2.1: the name of a machine, or empty. */
	FString GetBuildingName(AFGBuildable* Building) const { return NameOf(Building); }
	/** The machine of the link with that key (FSlgMachineInfo); empty: the first. Null when it is gone. */
	AFGBuildable* MachineOf(int64 PartId, const FString& Key) const;
	/** One more machine for a sensor. */
	ESlgResult AddMachine(int64 PartId, AFGBuildable* Building, AFGPlayerController* Player);
	/** By its key (FSlgMachineInfo); an empty key takes away the ones that are gone. The last machine stays. */
	ESlgResult RemoveMachine(int64 PartId, const FString& Key, AFGPlayerController* Player);
	/** Tenths of a second: the delay, the pulse, or the ON and OFF of a clock. */
	ESlgResult SetTimes(int64 PartId, int32 TimeA, int32 TimeB, AFGPlayerController* Player);
	/** Holds an output ON or OFF for a few seconds; then the circuit decides again. */
	ESlgResult TestOutput(int64 PartId, bool bOn, AFGPlayerController* Player);

	/** May this player build or change logic at all. */
	ESlgResult CheckPermission(AFGPlayerController* Player) const;

	/** The machines within 50 m that have something for this role, the nearest first. */
	void ListTargetsNear(const FVector& Centre, ESlgBindingRole InRole, TArray<FSlgTargetInfo>& OutTargets) const;

	/** Ok, Frozen or NotRunning: why a snapshot can be empty although nothing is lost. */
	ESlgResult GetRunState() const;
	void BuildSnapshot(AFGPlayerController* Player, TArray<FSlgPartInfo>& OutParts, TArray<FSlgWireInfo>& OutWires) const;
	/** One value per part, ascending id: the order of BuildSnapshot. */
	void BuildValues(TArray<uint8>& OutValues) const;
	/** Changes when a snapshot would differ in more than values; the states of the parts are looked at only while watched. */
	int32 GetViewRevision() const { return ViewRevision; }
	/** The placed piece of a part, or null. */
	ASatisfactoryLogicGate* FindPiece(int64 PartId) const;

	/** Fires after each refresh of the views (4 times a second); the network objects that watch the circuit listen. */
	FSimpleMulticastDelegate OnViewsUpdated;

	/** Console command SatLogic.SelfTest: spawns pieces and cables through this API, checks the rules and removes everything again. */
	TArray<FString> RunSelfTest();
	/**
	 * The part of the self-test that needs a save and a restart in the middle: first with bFinish false (leaves three pieces
	 * and two cables high in the air), then with bFinish true (checks that they came back once, and removes them).
	 */
	TArray<FString> RunSaveTest(bool bFinish);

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

	/**
	 * Reads one sensor binding. False when there is nothing to read (building gone, circuit not found). OutRaw is the
	 * number behind the signal (items, percent, hour...), for the windows; it is left alone when there is none.
	 */
	bool ReadSensor(const FSlgBinding& Binding, uint8& OutValue, int64* OutRaw = nullptr) const;
	/** The same for one machine: Building takes the place of Binding.Target, and only the comparison of 1.1 is known. */
	bool ReadOne(const FSlgBinding& Binding, AFGBuildable* Building, uint8& OutValue, int64* OutRaw) const;

	/**
	 * Writes one actuator value. False when it could not be written (building gone, no authority). bTest: a player tests it,
	 * so it is written also when nothing is wired to it.
	 */
	bool WriteActuator(FSlgBinding& Binding, uint8 Value, bool bTest = false);

	/** 1.2: writes the outputs that are being tested and gives them back to the circuit in time. */
	void RunTests();
	/** Ends a test now and leaves the machine as the circuit wants it. Before anything that takes the link, the cable or
	 *  the part away: afterwards nobody would know what to put back. */
	void EndTest(int64 PartId);
	void EndAllTests();
	/** 1.2: the signs that show ON/OFF or a number; the core only reports a change of signal, not of the number. */
	void RefreshSigns();
	void WriteSign(FSlgBinding& Binding, const FString& Words) const;
	/** 1.2: what a sign with a mode shows now. */
	FString SignWords(const FSlgBinding& Binding) const;
	void SendChatLine(const FSlgBinding& Binding) const;
	/** 1.2: a message output: one line in the chat each time its signal turns on, at most one every ten seconds. */
	bool WriteMessage(FSlgBinding& Binding, bool bOn) const;
	/** 1.2: the command arguments with every part name replaced by its number. */
	TArray<FString> ResolvePartNames(const TArray<FString>& Args) const;
	FString PartNameOf(int64 PartId) const;
	/** " \"name\"", or empty. */
	FString PartNameSuffix(int64 PartId) const;

	/** Puts back the sort rules of every splitter released by remove/clear. Called from PreFactoryTick. */
	void ApplyPendingRestores();

	/** 1.1: gives waiting pieces their part and waiting cables their wire, and notices wires a command removed. */
	void DrainPending();
	void EnsurePart(ASatisfactoryLogicGate* Piece);
	/** False: ask again in the next drain (an end is not ready). */
	bool LinkCable(ASatisfactoryLogicCable* Cable);
	/** What the core would say to this cable now. Both ends must be there. bOutWireThere: its wire already exists. */
	ESlgResult JudgeCable(const ASatisfactoryLogicCable* Cable, bool& bOutWireThere) const;
	/**
	 * Follows every edit of the netlist that did not come through a cable or a piece. Returns how many cables lost their
	 * wire. Player: who ran the command that did it, to give the ore back; bOutGivenBack says whether that worked.
	 */
	int32 ReconcileStructure(AFGPlayerController* Player = nullptr, bool* bOutGivenBack = nullptr);
	/** Dismantles the cables that lost their wire; never from inside the factory tick. */
	void DestroyDoomedCables();
	void UpdateViews();
	/** Forgets the acknowledged value when the part is an output, so its machine follows the logic at once. */
	void ResyncIfActuator(int64 PartId);
	/** Removes only the link of a part: the part, its wires and its owner stay. */
	void RemoveLinkOnly(int64 PartId);
	ESlgResult CheckEdit(int64 PartId, AFGPlayerController* Player) const;
	ESlgPieceStatus StatusOf(int64 PartId, uint8 WiredInputs) const;
	/** What the cables cost, to the player; once per cable. False when there is nobody to give it to. */
	bool GiveBackCables(const TArray<ASatisfactoryLogicCable*>& Returned, AFGPlayerController* Player) const;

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

	/** 1.2: names of parts. */
	UPROPERTY(SaveGame)
	TArray<FSlgPartName> PartNames;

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

	/** 1.1, none of it saved: the pieces and cables register again when the world loads. */
	TArray<TWeakObjectPtr<ASatisfactoryLogicGate>> Pieces;
	TArray<TWeakObjectPtr<ASatisfactoryLogicGate>> PendingPieces;
	TMap<int64, TWeakObjectPtr<ASatisfactoryLogicGate>> PieceByPart;
	TArray<TWeakObjectPtr<ASatisfactoryLogicCable>> Cables;
	TArray<TWeakObjectPtr<ASatisfactoryLogicCable>> PendingCables;
	TArray<TWeakObjectPtr<ASatisfactoryLogicCable>> DoomedCables;
	TMap<int64, FSlgReleasedSide> ReleasedSides;
	TMap<int64, FSlgOutputTest> Tests;
	int32 ViewRevision = 1;
	uint32 LastStatusHash = 0;
	double NextStatusSeconds = 0.0;
	uint64 LastStructureHash = 0;
	double NextPartRetrySeconds = 0.0;
	FTimerHandle ViewTimer;
};
