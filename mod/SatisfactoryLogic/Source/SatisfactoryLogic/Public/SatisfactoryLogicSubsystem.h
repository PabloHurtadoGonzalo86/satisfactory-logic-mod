// The server half of Satisfactory Logic (docs/spec/02-api-nucleo.md sections 4, 7 and 8).
//
// SML spawns this actor on the server only (SpawnOnServer). It owns the engine-independent core (slg::Simulator and
// slg::host::FrameDriver), runs it from PreFactoryTick through a factory tick handler, saves both core blobs and the
// links to vanilla power switches with the world, and executes the /logic chat command.
//
// Inputs (sensors) read a vanilla power switch: its lever (on = 15) or whether the power circuit on one of its two
// sides has power (15) or not (0). Outputs (actuators) turn a vanilla power switch on (value > 0) or off (0).

#pragma once

#include "CoreMinimal.h"
#include "FGSaveInterface.h"
#include "Subsystem/ModSubsystem.h"
#include "SatisfactoryLogicSubsystem.generated.h"

class AFGBuildableCircuitSwitch;
class AFGBuildableSubsystem;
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
	PowerSide1
};

/** Links one sensor or actuator of the logic network to a vanilla power switch. Saved with the world. */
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

	/** The switch. Null or pending kill once the switch is dismantled; the sensor then keeps its last value. */
	UPROPERTY(SaveGame)
	TObjectPtr<AFGBuildableCircuitSwitch> Switch = nullptr;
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
	 */
	TArray<FString> ExecuteCommand(const TArray<FString>& Args);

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

	/** Reads one sensor binding. False when there is nothing to read (switch gone, circuit not found). */
	bool ReadSensor(const FSlgBinding& Binding, uint8& OutValue) const;

	const FSlgBinding* FindBinding(int64 ComponentId) const;
	void RemoveBindingsOf(int64 ComponentId);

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
