#include "SatisfactoryLogicSubsystem.h"

#include "SatisfactoryLogic.h"
#include "SatisfactoryLogicTickHandler.h"
#include "Buildables/FGBuildableCircuitSwitch.h"
#include "Engine/World.h"
#include "FGBuildableSubsystem.h"
#include "FGBuildingTagInterface.h"
#include "FGCircuitSubsystem.h"
#include "FGPowerCircuit.h"
#include "Subsystem/SubsystemActorManager.h"
#include "TimerManager.h"

#include "slg/host/frame_driver.hpp"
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
	constexpr int32 CurrentLogicSaveVersion = 1;
	constexpr int32 MaxListedLines = 60;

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
			return FString::Printf(TEXT("%s%s %u inputs"), Spec.p1 != 0 ? TEXT("n") : TEXT(""), Op,
				static_cast<uint32>(Spec.p2));
		}
		case slg::Kind::Delay: return FString::Printf(TEXT("delay %u"), static_cast<uint32>(Spec.p0));
		case slg::Kind::Compare: return Spec.p0 == 0 ? TEXT("compare (in 0 = A, in 1 = B: A if B <= A, else 0)") : TEXT("subtract (in 0 = A, in 1 = B: max(A - B, 0))");
		case slg::Kind::Latch: return TEXT("latch (in 0 = set, in 1 = reset; reset wins)");
		case slg::Kind::Toggle: return TEXT("toggle (flips on each rising edge of in 0)");
		case slg::Kind::Clock:
			return FString::Printf(TEXT("clock period %u high %u"), static_cast<uint32>(Spec.p0), static_cast<uint32>(Spec.p1));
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
		}
		return TEXT("?");
	}

	TArray<FString> UsageLines()
	{
		return {
			TEXT("Satisfactory Logic 0.1.0 - signals are 0..15, one logic step every 0.1 s."),
			TEXT("/logic switches  -> list power switches (name them in the switch's menu)"),
			TEXT("/logic sensor lever|power0|power1 <switch name or @n>  -> input from a power switch"),
			TEXT("/logic actuator <switch name or @n>  -> output that turns a power switch on (>0) or off (0)"),
			TEXT("/logic add const <0-15> | not | and|or|xor|nand|nor|xnor [inputs 1-8] | delay <1-255>"),
			TEXT("/logic add compare | subtract | latch | toggle | clock <period> <high>"),
			TEXT("/logic connect #<from> #<to>.<input>   e.g. connect #1 #3.0 = output of part 1 to input 0 of part 3"),
			TEXT("/logic disconnect #a #b.n | remove #id | set #const <0-15> | pulse #sensor | level #sensor"),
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
	}
	LogicSaveVersion = CurrentLogicSaveVersion;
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

void ASatisfactoryLogicSubsystem::OnPreFactoryTick(AFGBuildableSubsystem* /*BuildableSubsystem*/, float DeltaSeconds)
{
	++FactoryCalls;
	// 1. Authority, a core to run and a readable save.
	if (!HasAuthority() || Runtime == nullptr || bFrozen)
	{
		return;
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

	// 4. One reading per resolved sensor; no reading, no offer (the logic keeps the last good value).
	for (const FSlgBinding& Binding : Bindings)
	{
		uint8 Value = 0;
		if (Binding.Role == ESlgBindingRole::Sensor && ReadSensor(Binding, Value))
		{
			Driver.offer(static_cast<slg::ComponentId>(Binding.ComponentId), Value);
		}
	}

	// 5. Run the steps.
	const slg::Status Status = Driver.runCall(Steps, DtMicros);
	if (Status == slg::Status::Ok)
	{
		// 6. Only changes are written, and only with authority on a switch that still exists.
		for (const slg::host::ActuatorChange& Change : Driver.changes())
		{
			const FSlgBinding* Binding = FindBinding(static_cast<int64>(Change.id));
			if (Binding == nullptr || Binding->Role != ESlgBindingRole::Actuator)
			{
				// An actuator that drives nothing: accept the value so it is not offered again on every call.
				Driver.acknowledge(Change.id);
				continue;
			}
			AFGBuildableCircuitSwitch* Switch = Binding->Switch.Get();
			if (!IsValid(Switch) || !Switch->HasAuthority())
			{
				++FailedWrites;
				continue;
			}
			const bool bWantOn = Change.value > 0;
			if (Switch->IsSwitchOn() != bWantOn)
			{
				Switch->SetSwitchOn(bWantOn);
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

void ASatisfactoryLogicSubsystem::RemoveBindingsOf(int64 ComponentId)
{
	Bindings.RemoveAll([ComponentId](const FSlgBinding& Binding) { return Binding.ComponentId == ComponentId; });
}

// -------------------------------------------------------------------------------------------------------------------
// /logic
// -------------------------------------------------------------------------------------------------------------------

TArray<FString> ASatisfactoryLogicSubsystem::ExecuteCommand(const TArray<FString>& Args)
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

	// "@n" (index of /logic switches), an exact name tag, a unique part of a name tag, or an exact actor name.
	auto FindSwitch = [&ListSwitches](const FString& Query, FString& Error) -> AFGBuildableCircuitSwitch*
	{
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
			if (Tag.Equals(Query, ESearchCase::IgnoreCase) || Switch->GetName() == Query)
			{
				Exact.Add(Switch);
			}
			else if (!Tag.IsEmpty() && Tag.Contains(Query, ESearchCase::IgnoreCase))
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

	auto AddPart = [&Sim, &Apply, &Out](const slg::Spec& Spec) -> slg::ComponentId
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
		return Apply(Batch) ? Id : 0;
	};

	// Everything after Args[From], joined with spaces (switch names may contain spaces).
	auto Rest = [&Args](int32 From)
	{
		TArray<FString> Parts;
		for (int32 Index = From; Index < Args.Num(); ++Index)
		{
			Parts.Add(Args[Index]);
		}
		return FString::Join(Parts, TEXT(" "));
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

	if (Verb == TEXT("sensor") || Verb == TEXT("actuator"))
	{
		const bool bSensor = Verb == TEXT("sensor");
		ESlgSensorSource Source = ESlgSensorSource::Lever;
		int32 NameFrom = 1;
		if (bSensor)
		{
			const FString Kind = Args.Num() > 1 ? Args[1].ToLower() : FString();
			if (Kind == TEXT("lever")) { Source = ESlgSensorSource::Lever; }
			else if (Kind == TEXT("power0")) { Source = ESlgSensorSource::PowerSide0; }
			else if (Kind == TEXT("power1")) { Source = ESlgSensorSource::PowerSide1; }
			else
			{
				Out.Add(TEXT("Usage: /logic sensor lever|power0|power1 <switch name or #n>"));
				return Out;
			}
			NameFrom = 2;
		}
		const FString Query = Rest(NameFrom);
		if (Query.IsEmpty())
		{
			Out.Add(TEXT("Which switch? Use /logic switches."));
			return Out;
		}
		FString Error;
		AFGBuildableCircuitSwitch* Switch = FindSwitch(Query, Error);
		if (Switch == nullptr)
		{
			Out.Add(Error);
			return Out;
		}
		const slg::ComponentId Id = AddPart(bSensor ? slg::makeSensor() : slg::makeActuator());
		if (Id == 0)
		{
			return Out;
		}
		FSlgBinding Binding;
		Binding.ComponentId = static_cast<int64>(Id);
		Binding.Role = bSensor ? ESlgBindingRole::Sensor : ESlgBindingRole::Actuator;
		Binding.Source = Source;
		Binding.Switch = Switch;
		Bindings.Add(Binding);
		if (!bSensor)
		{
			// A new actuator starts "confirmed" at its current command and is never written at creation (spec 02
			// section 7.5). The player expects the switch to follow the logic right away, so ask for one delivery.
			Driver.resync();
		}
		Out.Add(bSensor
			? FString::Printf(TEXT("#%u = input from %s (%s)."), static_cast<uint32>(Id), *SwitchLabel(Switch), SourceName(Source))
			: FString::Printf(TEXT("#%u = output to %s. Connect something to #%u.0."), static_cast<uint32>(Id),
				*SwitchLabel(Switch), static_cast<uint32>(Id)));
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
		else { bOk = false; }

		if (!bOk)
		{
			Out.Add(TEXT("Usage: /logic add const <0-15> | not | and|or|xor|nand|nor|xnor [1-8] | delay <1-255> | compare | subtract | latch | toggle | clock <period 2-4096> <high 1..period-1>"));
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
		Driver.setSensorMode(static_cast<slg::ComponentId>(Id),
			Verb == TEXT("pulse") ? slg::host::SensorMode::Pulse : slg::host::SensorMode::Level);
		Out.Add(FString::Printf(TEXT("#%d reads as %s."), Id, *Verb));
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
				Line += Binding->Role == ESlgBindingRole::Sensor
					? FString::Printf(TEXT(" <- %s %s"), *SwitchLabel(Binding->Switch.Get()), SourceName(Binding->Source))
					: FString::Printf(TEXT(" -> %s"), *SwitchLabel(Binding->Switch.Get()));
			}
			Out.Add(Line);
		}
		for (const slg::Wire& Wire : Sim.netlist().wires())
		{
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
			Bindings.Reset();
			Out.Add(TEXT("All logic removed. Switches keep their current position."));
		}
		return Out;
	}

	Out.Add(FString::Printf(TEXT("Unknown subcommand \"%s\"."), *Verb));
	Out.Append(UsageLines());
	return Out;
}
