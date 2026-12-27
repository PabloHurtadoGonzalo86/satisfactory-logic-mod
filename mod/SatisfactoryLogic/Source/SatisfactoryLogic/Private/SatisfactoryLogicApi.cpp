// 1.1: the part of the subsystem that the placed pieces, the cables and the windows use. The command line stays in
// SatisfactoryLogicSubsystem.cpp; both end in the same core and the same links.

#include "SatisfactoryLogicSubsystem.h"

#include "SatisfactoryLogic.h"
#include "SatisfactoryLogicBuildables.h"
#include "SatisfactoryLogicCable.h"
#include "SatisfactoryLogicInternal.h"
#include "SatisfactoryLogicKinds.h"
#include "SatisfactoryLogicNet.h"
#include "SatisfactoryLogicPieceParts.h"
#include "Buildables/FGBuildable.h"
#include "Buildables/FGBuildableCircuitSwitch.h"
#include "Buildables/FGBuildableSplitterSmart.h"
#include "Buildables/FGBuildableWidgetSign.h"
#include "Engine/World.h"
#include "FGBuildableSubsystem.h"
#include "FGCharacterPlayer.h"
#include "FGDismantleInterface.h"
#include "FGInventoryComponent.h"
#include "FGPlayerController.h"
#include "FGSignTypes.h"
#include "GameFramework/Pawn.h"
#include "Resources/FGItemDescriptor.h"
#include "TimerManager.h"

#include "slg/wiring.hpp"

#include <algorithm>

using namespace SlgInternal;

static_assert(SlgPieceParts::OutPin == slg::kOut, "The port table and the core disagree about the output pin");

namespace SlgApiLocal
{
	/** A saved cable whose piece never appears is given up after this long. */
	constexpr double OrphanSeconds = 10.0;
	constexpr double PartRetrySeconds = 1.0;
	constexpr double TargetRadius = 5000.0;
	constexpr int32 MaxTargets = 60;
	/** A lever answers the same key press once, and a player cannot flood the core with edits. */
	constexpr double LeverPauseSeconds = 0.1;
	/** A raw number that changes all the time is sent at most this often. */
	constexpr double RawPauseSeconds = 0.5;
	/** How often the states of all parts are compared while a window is open; a viewer gets one snapshot a second at most. */
	constexpr double StatusPauseSeconds = 1.0;
	/** 1.2: how long an output stays as the player tests it. */
	constexpr double TestSeconds = 5.0;

	/** What a placed piece needs in the core. */
	bool SpecOf(ESlgPieceKind Kind, slg::Spec& OutSpec)
	{
		switch (Kind)
		{
		case ESlgPieceKind::And: OutSpec = slg::makeGate(slg::GateOp::And, false, 2); return true;
		case ESlgPieceKind::Or: OutSpec = slg::makeGate(slg::GateOp::Or, false, 2); return true;
		case ESlgPieceKind::Not: OutSpec = slg::makeNot(); return true;
		case ESlgPieceKind::Xor: OutSpec = slg::makeGate(slg::GateOp::Xor, false, 2); return true;
		case ESlgPieceKind::Nand: OutSpec = slg::makeGate(slg::GateOp::And, true, 2); return true;
		case ESlgPieceKind::Nor: OutSpec = slg::makeGate(slg::GateOp::Or, true, 2); return true;
		case ESlgPieceKind::Latch: OutSpec = slg::makeLatch(); return true;
		case ESlgPieceKind::Toggle: OutSpec = slg::makeToggle(); return true;
		case ESlgPieceKind::Sensor: OutSpec = slg::makeSensor(); return true;
		case ESlgPieceKind::Output: OutSpec = slg::makeActuator(); return true;
		case ESlgPieceKind::Lever: OutSpec = slg::makeConst(0); return true;
		case ESlgPieceKind::Delay: OutSpec = slg::makeDelay(20); return true;
		case ESlgPieceKind::Clock: OutSpec = slg::makeClock(20, 10); return true;
		case ESlgPieceKind::Pulse: OutSpec = slg::makePulse(50); return true;
		case ESlgPieceKind::None: break;
		}
		return false;
	}

	bool IsTimer(slg::Kind Kind)
	{
		return Kind == slg::Kind::Delay || Kind == slg::Kind::Clock || Kind == slg::Kind::Pulse;
	}

	/** 1.2: a timer with these times (tenths of a second; a clock: ON, then OFF); false when the core would refuse them. */
	bool TimerSpec(slg::Kind Kind, int32 TimeA, int32 TimeB, slg::Spec& OutSpec)
	{
		const slg::Limits Limits;
		if (TimeA < 1 || TimeA > MAX_uint16 || TimeB < 0 || TimeB > MAX_uint16)
		{
			return false;
		}
		if (Kind == slg::Kind::Clock)
		{
			if (TimeB < 1 || TimeA + TimeB > static_cast<int32>(Limits.maxClockPeriod))
			{
				return false;
			}
			OutSpec = slg::makeClock(static_cast<std::uint16_t>(TimeA + TimeB), static_cast<std::uint16_t>(TimeA));
		}
		else
		{
			OutSpec = Kind == slg::Kind::Delay ? slg::makeDelay(static_cast<std::uint16_t>(TimeA))
				: slg::makePulse(static_cast<std::uint16_t>(TimeA));
		}
		return slg::validate(OutSpec, slg::restSeed(OutSpec), Limits) == slg::Status::Ok;
	}

	void TimesOf(const slg::Spec& Spec, int32& OutA, int32& OutB)
	{
		const bool bClock = Spec.kind == slg::Kind::Clock;
		OutA = static_cast<int32>(bClock ? Spec.p1 : Spec.p0);
		OutB = bClock ? static_cast<int32>(Spec.p0) - static_cast<int32>(Spec.p1) : 0;
	}

	/** Same kind of part; a lever keeps whatever position it was left in, and a timer its times. */
	bool SamePart(const slg::Spec& Wanted, const slg::Spec& Found)
	{
		if (Wanted.kind != Found.kind)
		{
			return false;
		}
		return Wanted.kind == slg::Kind::Const || IsTimer(Wanted.kind) || (Wanted.p0 == Found.p0 && Wanted.p1 == Found.p1 && Wanted.p2 == Found.p2);
	}

	/** The inputs that must have a wire for the part to mean anything. */
	uint8 NeededInputs(const slg::Spec& Spec)
	{
		switch (Spec.kind)
		{
		case slg::Kind::Gate: return static_cast<uint8>((1u << FMath::Clamp(static_cast<int32>(Spec.p2), 0, 8)) - 1u);
		case slg::Kind::Latch: return 3;
		case slg::Kind::Toggle:
		case slg::Kind::Delay:
		case slg::Kind::Pulse:
		case slg::Kind::Actuator: return 1;
		default: return 0;
		}
	}

	/** Per part, bit n: input n has a wire. */
	TMap<int64, uint8> WireMasks(const slg::Simulator& Sim)
	{
		TMap<int64, uint8> Masks;
		for (const slg::Wire& Wire : Sim.netlist().wires())
		{
			for (const slg::Pin& Pin : { Wire.a, Wire.b })
			{
				if (Pin.index < 8)
				{
					Masks.FindOrAdd(static_cast<int64>(Pin.component)) |= static_cast<uint8>(1u << Pin.index);
				}
			}
		}
		return Masks;
	}

	slg::Pin MakePin(int64 PartId, uint8 Index)
	{
		slg::Pin Pin;
		Pin.component = static_cast<slg::ComponentId>(PartId);
		Pin.index = Index;
		return Pin;
	}

	bool HasWire(const slg::Simulator& Sim, const slg::Pin& A, const slg::Pin& B)
	{
		for (const slg::Wire& Wire : Sim.netlist().wires())
		{
			if ((Wire.a == A && Wire.b == B) || (Wire.a == B && Wire.b == A))
			{
				return true;
			}
		}
		return false;
	}

	ESlgResult ResultOf(slg::CableVerdict Verdict)
	{
		switch (Verdict)
		{
		case slg::CableVerdict::Ok:
		case slg::CableVerdict::AlreadyThere: return ESlgResult::Ok;
		case slg::CableVerdict::NotOutputToInput: return ESlgResult::NotOutputToInput;
		case slg::CableVerdict::InputTaken: return ESlgResult::InputTaken;
		case slg::CableVerdict::SamePart: return ESlgResult::SamePart;
		case slg::CableVerdict::UnknownPart: return ESlgResult::UnknownPart;
		case slg::CableVerdict::BadPin: return ESlgResult::BadPin;
		}
		return ESlgResult::Refused;
	}

	const TCHAR* ResultName(ESlgResult Result)
	{
		switch (Result)
		{
		case ESlgResult::InputTaken: return TEXT("InputTaken");
		case ESlgResult::NotOutputToInput: return TEXT("NotOutputToInput");
		case ESlgResult::SamePart: return TEXT("SamePart");
		case ESlgResult::UnknownPart: return TEXT("UnknownPart");
		case ESlgResult::BadPin: return TEXT("BadPin");
		default: return TEXT("Refused");
		}
	}

	/**
	 * Who built a piece, if that player is connected. The hologram says it for a piece placed by hand; a piece pasted from
	 * a blueprint never had that hologram, so the building itself is asked.
	 */
	AFGPlayerController* ConnectedBuilderOf(ASatisfactoryLogicGate* Piece)
	{
		if (AFGPlayerController* Player = Piece->Builder.Get())
		{
			return Player;
		}
		if (const APawn* Pawn = Piece->GetInstigator())
		{
			if (AFGPlayerController* Player = Cast<AFGPlayerController>(Pawn->GetController()))
			{
				return Player;
			}
		}
		const FPlayerInfoHandle BuiltBy = Piece->GetBuilderHandle();
		const UWorld* World = Piece->GetWorld();
		if (BuiltBy.IsValid() && World != nullptr)
		{
			for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
			{
				AFGPlayerController* Player = Cast<AFGPlayerController>(It->Get());
				if (Player != nullptr && Player->IsSameAccount(BuiltBy))
				{
					return Player;
				}
			}
		}
		return nullptr;
	}

	bool NeedsTarget(const FSlgBinding& Binding)
	{
		return Binding.Role == ESlgBindingRole::Sensor ? !SlgKinds::IsWorldSource(Binding.Source)
			: !SlgKinds::IsWorldOutput(Binding.ActuatorKind);
	}

	/** 1.2: how many machines a link reads or drives that still exist, and how many are gone. */
	void CountMachines(const FSlgBinding& Binding, int32& OutLive, int32& OutGone)
	{
		OutLive = IsLive(TargetOf(Binding)) ? 1 : 0;
		OutGone = 1 - OutLive;
		for (const TObjectPtr<AFGBuildable>& More : Binding.MoreTargets)
		{
			(IsLive(More.Get()) ? OutLive : OutGone) += 1;
		}
	}

	FSlgLinkSettings SettingsOf(const FSlgBinding& Binding)
	{
		FSlgLinkSettings Settings;
		Settings.Role = Binding.Role;
		Settings.Source = Binding.Source;
		Settings.Output = Binding.ActuatorKind;
		Settings.Target = TargetOf(Binding);
		Settings.Threshold = Binding.Threshold;
		Settings.bBelow = Binding.bBelowThreshold;
		Settings.SplitterOutput = Binding.ActuatorKind == ESlgActuatorKind::Splitter ? Binding.SplitterOutput : -1;
		Settings.bDoorStaysOpen = Binding.bDoorStaysOpen;
		Settings.SignField = Binding.SignKeys.Num() > 0 ? Binding.SignKeys[0] : FString();
		Settings.bExact = Binding.bExactly;
		Settings.OffThreshold = Binding.OffThreshold;
		Settings.Combine = Binding.Combine;
		Settings.SignMode = Binding.SignMode;
		Settings.MessageText = Binding.MessageText;
		return Settings;
	}
}

using namespace SlgApiLocal;

// -------------------------------------------------------------------------------------------------------------------
// Registration
// -------------------------------------------------------------------------------------------------------------------

void ASatisfactoryLogicSubsystem::RegisterPiece(ASatisfactoryLogicGate* Piece)
{
	Pieces.AddUnique(Piece);
	PendingPieces.AddUnique(Piece);
}

void ASatisfactoryLogicSubsystem::UnregisterPiece(ASatisfactoryLogicGate* Piece)
{
	Pieces.Remove(Piece);
	PendingPieces.Remove(Piece);
	if (Piece != nullptr && FindPiece(Piece->GetPartId()) == Piece)
	{
		PieceByPart.Remove(Piece->GetPartId());
	}
}

void ASatisfactoryLogicSubsystem::RegisterCable(ASatisfactoryLogicCable* Cable)
{
	Cables.AddUnique(Cable);
	PendingCables.AddUnique(Cable);
}

void ASatisfactoryLogicSubsystem::UnregisterCable(ASatisfactoryLogicCable* Cable)
{
	Cables.Remove(Cable);
	PendingCables.Remove(Cable);
	DoomedCables.Remove(Cable);
}

ASatisfactoryLogicGate* ASatisfactoryLogicSubsystem::FindPiece(int64 PartId) const
{
	const TWeakObjectPtr<ASatisfactoryLogicGate>* Found = PieceByPart.Find(PartId);
	ASatisfactoryLogicGate* Piece = Found != nullptr ? Found->Get() : nullptr;
	return IsLive(Piece) ? Piece : nullptr;
}

// -------------------------------------------------------------------------------------------------------------------
// Drain and reconcile
// -------------------------------------------------------------------------------------------------------------------

void ASatisfactoryLogicSubsystem::DrainPending()
{
	if (Runtime == nullptr || bFrozen)
	{
		return;
	}
	ReconcileStructure();

	// Pieces first: a cable needs the parts of both of its ends.
	const TArray<TWeakObjectPtr<ASatisfactoryLogicGate>> NewPieces = MoveTemp(PendingPieces);
	PendingPieces.Reset();
	for (const TWeakObjectPtr<ASatisfactoryLogicGate>& Entry : NewPieces)
	{
		if (ASatisfactoryLogicGate* Piece = Entry.Get(); IsLive(Piece))
		{
			EnsurePart(Piece);
		}
	}

	const TArray<TWeakObjectPtr<ASatisfactoryLogicCable>> NewCables = MoveTemp(PendingCables);
	PendingCables.Reset();
	for (const TWeakObjectPtr<ASatisfactoryLogicCable>& Entry : NewCables)
	{
		ASatisfactoryLogicCable* Cable = Entry.Get();
		if (IsLive(Cable) && !LinkCable(Cable))
		{
			PendingCables.Add(Cable);
		}
	}
}

int32 ASatisfactoryLogicSubsystem::ReconcileStructure(AFGPlayerController* Player, bool* bOutGivenBack)
{
	const uint64 Hash = Runtime->Sim.netlist().structureHash();
	if (Hash == LastStructureHash)
	{
		return 0;
	}
	LastStructureHash = Hash;
	++ViewRevision;

	// A command (clear, disconnect, connect elsewhere) can take a wire away from under its cable. A wire that never had
	// a cable is none of this function's business: that is a circuit made with /logic.
	TArray<ASatisfactoryLogicCable*> Lost;
	for (const TWeakObjectPtr<ASatisfactoryLogicCable>& Entry : Cables)
	{
		ASatisfactoryLogicCable* Cable = Entry.Get();
		if (!IsLive(Cable) || !Cable->IsLinked())
		{
			continue;
		}
		const ASatisfactoryLogicGate* From = Cable->GetFrom();
		const ASatisfactoryLogicGate* To = Cable->GetTo();
		if (!IsValid(From) || !IsValid(To)
			|| !HasWire(Runtime->Sim, MakePin(From->GetPartId(), slg::kOut), MakePin(To->GetPartId(), Cable->GetToPin())))
		{
			Cable->SetLinked(false);
			DoomedCables.AddUnique(Cable);
			Lost.Add(Cable);
		}
	}
	const bool bGivenBack = Lost.Num() > 0 && GiveBackCables(Lost, Player);
	if (bOutGivenBack != nullptr)
	{
		*bOutGivenBack = bGivenBack;
	}

	// A dark cable of a save waits for its input. Whatever freed it, the cable is asked again now: after a restart it would
	// be, and the circuit must not depend on that. An unknown part is a cleared piece, renewed below before the cables.
	for (const TWeakObjectPtr<ASatisfactoryLogicCable>& Entry : Cables)
	{
		ASatisfactoryLogicCable* Cable = Entry.Get();
		if (!IsLive(Cable) || Cable->IsLinked() || !IsLive(Cable->GetFrom()) || !IsLive(Cable->GetTo())
			|| DoomedCables.Contains(Entry) || PendingCables.Contains(Entry))
		{
			continue;
		}
		bool bWireThere = false;
		const ESlgResult Result = JudgeCable(Cable, bWireThere);
		if (Result == ESlgResult::Ok || Result == ESlgResult::UnknownPart)
		{
			PendingCables.Add(Cable);
		}
	}
	for (const TWeakObjectPtr<ASatisfactoryLogicGate>& Entry : Pieces)
	{
		ASatisfactoryLogicGate* Piece = Entry.Get();
		if (IsLive(Piece) && Piece->GetPartId() > 0 && FindSpec(Runtime->Sim, Piece->GetPartId()) == nullptr)
		{
			PendingPieces.AddUnique(Piece); // cleared: it gets a fresh part
		}
	}
	return Lost.Num();
}

void ASatisfactoryLogicSubsystem::EnsurePart(ASatisfactoryLogicGate* Piece)
{
	slg::Spec Wanted;
	if (Piece->IsBuildableInsideBlueprintDesigner() || !SpecOf(Piece->GetPieceKind(), Wanted))
	{
		return; // a blueprint is a drawing: it runs only once it is placed in the world
	}
	if (IsTimer(Wanted.kind))
	{
		// The building remembers its times for the day it needs a new part: after /logic clear, or pasted from a blueprint.
		slg::Spec Remembered;
		if (TimerSpec(Wanted.kind, Piece->SavedTimeA, Piece->SavedTimeB, Remembered))
		{
			Wanted = Remembered;
		}
		TimesOf(Wanted, Piece->SavedTimeA, Piece->SavedTimeB);
	}
	const int64 OldId = Piece->GetPartId();
	bool bOldPartGone = false;
	if (OldId > 0)
	{
		const slg::Spec* Found = FindSpec(Runtime->Sim, OldId);
		const ASatisfactoryLogicGate* Claimant = FindPiece(OldId);
		if (Found != nullptr && SamePart(Wanted, *Found) && (Claimant == nullptr || Claimant == Piece))
		{
			PieceByPart.Add(OldId, Piece);
			Piece->bPartFailed = false;
			if (IsTimer(Found->kind))
			{
				TimesOf(*Found, Piece->SavedTimeA, Piece->SavedTimeB);
			}
			return;
		}
		if (Claimant == Piece)
		{
			PieceByPart.Remove(OldId);
		}
		bOldPartGone = Found == nullptr;
	}

	AFGPlayerController* Player = ConnectedBuilderOf(Piece);
	// The hologram asks this for a piece placed by hand; a pasted one arrives here unasked. Only for a piece that never had
	// a part: one that lost it was allowed once. A builder who is known but not connected waits, as he was refused before.
	if (OldId <= 0 && Permission == ESlgPermission::Admins
		&& (Player != nullptr ? !IsAdmin(Player) : Piece->GetBuilderHandle().IsValid()))
	{
		if (!Piece->bPartFailed)
		{
			UE_LOG(LogSatisfactoryLogic, Warning, TEXT("[SATLOGIC] event=PieceRefused piece=%s builder=%s reason=NoPermission"),
				*Piece->GetName(), Player != nullptr ? *PlayerLabel(Player) : TEXT("(not connected)"));
			USatisfactoryLogicNet::TellResult(Player, ESlgResult::NoPermission);
		}
		Piece->bPartFailed = true;
		return;
	}

	slg::EditBatch Batch = Runtime->Sim.newBatch();
	const slg::ComponentId NewId = Batch.add(Wanted, slg::restSeed(Wanted));
	const slg::Status Status = Runtime->Driver->apply(Batch);
	// The saved number is an int32 since 0.9.1; the core would need two thousand million parts to pass it.
	if (Status != slg::Status::Ok || static_cast<int64>(NewId) > MAX_int32)
	{
		Piece->bPartFailed = true;
		Piece->SetPartId(0);
		if (bOldPartGone)
		{
			// Nothing has that number any more: its name would stay taken for ever.
			PartOwners.RemoveAll([OldId](const FSlgPartOwner& Entry) { return Entry.ComponentId == OldId; });
			PartNames.RemoveAll([OldId](const FSlgPartName& Entry) { return Entry.ComponentId == OldId; });
		}
		UE_LOG(LogSatisfactoryLogic, Warning, TEXT("[SATLOGIC] event=PieceFailed piece=%s status=%s"), *Piece->GetName(),
			StatusName(Status));
		return;
	}
	const int64 PartId = static_cast<int64>(NewId);
	Piece->bPartFailed = false;
	Piece->SetPartId(static_cast<int32>(PartId));
	PieceByPart.Add(PartId, Piece);
	// A piece that gets a new number keeps its owner, who may not be connected now.
	FSlgPartOwner* OldOwner = bOldPartGone ? PartOwners.FindByPredicate([OldId](const FSlgPartOwner& Entry)
	{
		return Entry.ComponentId == OldId;
	}) : nullptr;
	if (OldOwner != nullptr)
	{
		OldOwner->ComponentId = PartId;
	}
	else
	{
		RecordOwner(PartId, Player);
	}
	for (FSlgPartName& Entry : PartNames)
	{
		if (bOldPartGone && Entry.ComponentId == OldId)
		{
			Entry.ComponentId = PartId;
		}
	}
	LastStructureHash = Runtime->Sim.netlist().structureHash();
	++ViewRevision;
	UE_LOG(LogSatisfactoryLogic, Display, TEXT("[SATLOGIC] event=PieceSynced piece=%s part=%lld old=%lld owner=%s"),
		*Piece->GetName(), PartId, OldId, *PlayerLabel(Player));

	// The machine the piece was put on: the usual choice for it, which the player can change. A splitter waits for its
	// side, so there it stays a suggestion for the window.
	AFGBuildable* Suggested = Piece->GetSuggestedTarget();
	if (IsLive(Suggested) && (Wanted.kind == slg::Kind::Sensor || Wanted.kind == slg::Kind::Actuator))
	{
		FSlgLinkSettings Settings;
		Settings.Role = Wanted.kind == slg::Kind::Sensor ? ESlgBindingRole::Sensor : ESlgBindingRole::Actuator;
		const TArray<FSlgKindRow> Rows = SlgListKinds(Suggested, Settings.Role);
		UE_LOG(LogSatisfactoryLogic, Display, TEXT("[SATLOGIC] event=SnapReceived part=%lld target=%s kinds=%d"), PartId,
			*Suggested->GetName(), Rows.Num());
		if (Rows.Num() > 0 && (Settings.Role == ESlgBindingRole::Sensor
			|| (Rows[0].Output != ESlgActuatorKind::Splitter && Rows[0].Output != ESlgActuatorKind::Sign)))
		{
			Settings.Source = Rows[0].Source;
			Settings.Output = Rows[0].Output;
			Settings.Target = Suggested;
			Settings.bChangeTarget = true;
			int64 Detail = 0;
			ConfigureLink(PartId, Settings, false, Player, Detail);
		}
	}
}

ESlgResult ASatisfactoryLogicSubsystem::JudgeCable(const ASatisfactoryLogicCable* Cable, bool& bOutWireThere) const
{
	const slg::CableVerdict Verdict = slg::judgeCable(Runtime->Sim.netlist(), MakePin(Cable->GetFrom()->GetPartId(), slg::kOut),
		MakePin(Cable->GetTo()->GetPartId(), Cable->GetToPin()));
	bOutWireThere = Verdict == slg::CableVerdict::AlreadyThere;
	if (bOutWireThere)
	{
		// The wire of this cable came back with the save, or a command got there first. Two cables cannot share it.
		for (const TWeakObjectPtr<ASatisfactoryLogicCable>& Entry : Cables)
		{
			const ASatisfactoryLogicCable* Other = Entry.Get();
			if (Other != Cable && IsLive(Other) && Other->IsLinked() && Other->GetTo() == Cable->GetTo()
				&& Other->GetToPin() == Cable->GetToPin())
			{
				return ESlgResult::InputTaken;
			}
		}
	}
	return ResultOf(Verdict);
}

bool ASatisfactoryLogicSubsystem::LinkCable(ASatisfactoryLogicCable* Cable)
{
	const ASatisfactoryLogicGate* From = Cable->GetFrom();
	const ASatisfactoryLogicGate* To = Cable->GetTo();
	const double Now = GetWorld()->GetTimeSeconds();
	if (!IsLive(From) || !IsLive(To))
	{
		if (Cable->MissingEndSince < 0.0)
		{
			Cable->MissingEndSince = Now;
		}
		else if (Now - Cable->MissingEndSince > OrphanSeconds)
		{
			UE_LOG(LogSatisfactoryLogic, Warning, TEXT("[SATLOGIC] event=CableOrphan cable=%s"), *Cable->GetName());
			DoomedCables.AddUnique(Cable);
			return true;
		}
		return false;
	}
	Cable->MissingEndSince = -1.0;
	if (From->GetPartId() <= 0 || To->GetPartId() <= 0)
	{
		return false; // the core refused one of the parts so far; UpdateViews keeps asking for it
	}

	bool bWireThere = false;
	ESlgResult Result = JudgeCable(Cable, bWireThere);
	if (Result == ESlgResult::Ok && !bWireThere)
	{
		slg::EditBatch Batch = Runtime->Sim.newBatch();
		Batch.connect(MakePin(From->GetPartId(), slg::kOut), MakePin(To->GetPartId(), Cable->GetToPin()));
		if (Runtime->Driver->apply(Batch) == slg::Status::Ok)
		{
			LastStructureHash = Runtime->Sim.netlist().structureHash();
			ResyncIfActuator(To->GetPartId());
		}
		else
		{
			Result = ESlgResult::Refused;
		}
	}

	if (Result == ESlgResult::Ok)
	{
		Cable->bJustBuilt = false;
		Cable->SetLinked(true);
		++ViewRevision;
		UE_LOG(LogSatisfactoryLogic, Display, TEXT("[SATLOGIC] event=CableLinked from=%d to=%d.%d already=%d"),
			From->GetPartId(), To->GetPartId(), static_cast<int32>(Cable->GetToPin()),
			bWireThere ? 1 : 0);
		return true;
	}

	UE_LOG(LogSatisfactoryLogic, Warning, TEXT("[SATLOGIC] event=CableRefused from=%d to=%d.%d reason=%s new=%d"),
		From->GetPartId(), To->GetPartId(), static_cast<int32>(Cable->GetToPin()), ResultName(Result), Cable->bJustBuilt ? 1 : 0);
	if (Cable->bJustBuilt)
	{
		// The player paid for it a moment ago: give the ore back and say why.
		AFGPlayerController* Player = Cable->Builder.Get();
		GiveBackCables({ Cable }, Player);
		USatisfactoryLogicNet::TellResult(Player, Result);
		DoomedCables.AddUnique(Cable);
	}
	// A cable from a save stays, dark and not connected: "Disconnect" in the window or dismantling it removes it.
	return true;
}

bool ASatisfactoryLogicSubsystem::GiveBackCables(const TArray<ASatisfactoryLogicCable*>& Returned, AFGPlayerController* Player) const
{
	AFGCharacterPlayer* Character = Player != nullptr ? Cast<AFGCharacterPlayer>(Player->GetPawn()) : nullptr;
	UFGInventoryComponent* Inventory = IsValid(Character) ? Character->GetInventory() : nullptr;
	if (Inventory == nullptr)
	{
		return false;
	}
	TArray<FInventoryStack> Left;
	for (ASatisfactoryLogicCable* Cable : Returned)
	{
		TArray<FInventoryStack> Refund;
		IFGDismantleInterface::Execute_GetDismantleRefund(Cable, Refund, Inventory->GetNoBuildCost());
		// The cable stays in the world for a moment; from here on it is worth nothing to anybody else.
		Cable->bOreReturned = true;
		for (const FInventoryStack& Stack : Refund)
		{
			const int32 Added = Inventory->AddStack(Stack, true);
			if (Added < Stack.NumItems)
			{
				FInventoryStack Rest = Stack;
				Rest.NumItems -= Added;
				Left.Add(Rest);
			}
		}
	}
	if (Left.Num() > 0)
	{
		// All in one crate, however many cables went.
		FDismantleHelpers::DropRefundOnGround(Returned[0], Character->GetActorLocation(), Left, Character);
	}
	return true;
}

void ASatisfactoryLogicSubsystem::DestroyDoomedCables()
{
	const TArray<TWeakObjectPtr<ASatisfactoryLogicCable>> Doomed = MoveTemp(DoomedCables);
	DoomedCables.Reset();
	for (const TWeakObjectPtr<ASatisfactoryLogicCable>& Entry : Doomed)
	{
		if (ASatisfactoryLogicCable* Cable = Entry.Get(); IsLive(Cable))
		{
			IFGDismantleInterface::Execute_Dismantle(Cable);
		}
	}
}

void ASatisfactoryLogicSubsystem::ResyncIfActuator(int64 PartId)
{
	const slg::Spec* Spec = Runtime != nullptr ? FindSpec(Runtime->Sim, PartId) : nullptr;
	if (Spec != nullptr && Spec->kind == slg::Kind::Actuator)
	{
		Runtime->Driver->resync(static_cast<slg::ComponentId>(PartId));
	}
}

// -------------------------------------------------------------------------------------------------------------------
// Dismantling
// -------------------------------------------------------------------------------------------------------------------

void ASatisfactoryLogicSubsystem::OnCableDismantled(ASatisfactoryLogicCable* Cable)
{
	PendingCables.Remove(Cable);
	if (!IsValid(Cable) || !Cable->IsLinked())
	{
		return;
	}
	Cable->SetLinked(false);
	const ASatisfactoryLogicGate* From = Cable->GetFrom();
	const ASatisfactoryLogicGate* To = Cable->GetTo();
	if (Runtime == nullptr || bFrozen || !IsValid(From) || !IsValid(To))
	{
		return;
	}
	EndTest(To->GetPartId());
	slg::EditBatch Batch = Runtime->Sim.newBatch();
	Batch.disconnect(MakePin(From->GetPartId(), slg::kOut), MakePin(To->GetPartId(), Cable->GetToPin()));
	if (Runtime->Driver->apply(Batch) == slg::Status::Ok)
	{
		// LastStructureHash stays as it is: a command may have changed something else since the last drain, and the next
		// one must look at everything, also for a dark cable that can take this input now.
		++ViewRevision;
		ResyncIfActuator(To->GetPartId());
		UE_LOG(LogSatisfactoryLogic, Display, TEXT("[SATLOGIC] event=CableRemoved from=%d to=%d.%d"), From->GetPartId(), To->GetPartId(),
			static_cast<int32>(Cable->GetToPin()));
	}
}

void ASatisfactoryLogicSubsystem::OnPieceDismantled(ASatisfactoryLogicGate* Piece)
{
	PendingPieces.Remove(Piece);
	if (!IsValid(Piece))
	{
		return;
	}
	// The dismantle tool takes the cables along by itself (GetChildDismantleActors). This covers every other way a piece
	// can go; the actors are only marked, because the tool may still hold them in its own list.
	for (ASatisfactoryLogicCable* Cable : Piece->GetCables())
	{
		OnCableDismantled(Cable);
		DoomedCables.AddUnique(Cable);
	}
	const int64 PartId = Piece->GetPartId();
	if (PartId <= 0 || Runtime == nullptr || bFrozen || FindPiece(PartId) != Piece)
	{
		return; // no part, or another piece owns that number
	}
	EndTest(PartId);
	slg::EditBatch Batch = Runtime->Sim.newBatch();
	Batch.remove(static_cast<slg::ComponentId>(PartId));
	if (Runtime->Driver->apply(Batch) == slg::Status::Ok)
	{
		UE_LOG(LogSatisfactoryLogic, Display, TEXT("[SATLOGIC] event=PieceDismantled piece=%s part=%lld%s"), *Piece->GetName(), PartId,
			*PartNameSuffix(PartId));
		RemoveBindingsOf(PartId);
		++ViewRevision; // and not LastStructureHash, as above
	}
	PieceByPart.Remove(PartId);
	Piece->SetPartId(0);
}

// -------------------------------------------------------------------------------------------------------------------
// Requests of the players
// -------------------------------------------------------------------------------------------------------------------

ESlgResult ASatisfactoryLogicSubsystem::CheckPermission(AFGPlayerController* Player) const
{
	return Permission == ESlgPermission::Admins && !IsAdmin(Player) ? ESlgResult::NoPermission : ESlgResult::Ok;
}

ESlgResult ASatisfactoryLogicSubsystem::CheckEdit(int64 PartId, AFGPlayerController* Player) const
{
	if (Runtime == nullptr)
	{
		return bFrozen ? ESlgResult::Frozen : ESlgResult::NotRunning;
	}
	if (bFrozen)
	{
		return ESlgResult::Frozen;
	}
	if (const ESlgResult Allowed = CheckPermission(Player); Allowed != ESlgResult::Ok)
	{
		return Allowed;
	}
	if (FindSpec(Runtime->Sim, PartId) == nullptr)
	{
		return ESlgResult::UnknownPart;
	}
	return CanTouch(PartId, Player) ? ESlgResult::Ok : ESlgResult::NotYours;
}

ESlgResult ASatisfactoryLogicSubsystem::CheckCable(const ASatisfactoryLogicGate* A, uint8 PinA, const ASatisfactoryLogicGate* B,
	uint8 PinB, AFGPlayerController* Player) const
{
	const ESlgResult Static = ASatisfactoryLogicCable::PrecheckCable(A, PinA, B, PinB);
	if (Static != ESlgResult::Ok)
	{
		return Static;
	}
	if (Runtime == nullptr || bFrozen)
	{
		return bFrozen ? ESlgResult::Frozen : ESlgResult::NotRunning;
	}
	if (const ESlgResult Allowed = CheckPermission(Player); Allowed != ESlgResult::Ok)
	{
		return Allowed;
	}
	const bool bAIsInput = PinA != slg::kOut;
	const ASatisfactoryLogicGate* From = bAIsInput ? B : A;
	const ASatisfactoryLogicGate* To = bAIsInput ? A : B;
	const uint8 InPin = bAIsInput ? PinA : PinB;
	// A piece placed a moment ago has no part yet; the drain links the cable as soon as it does.
	for (const ASatisfactoryLogicGate* Piece : { From, To })
	{
		if (Piece->GetPartId() > 0 && !CanTouch(Piece->GetPartId(), Player))
		{
			return ESlgResult::NotYours;
		}
	}
	for (const TWeakObjectPtr<ASatisfactoryLogicCable>& Entry : Cables)
	{
		const ASatisfactoryLogicCable* Other = Entry.Get();
		if (IsLive(Other) && Other->GetTo() == To && Other->GetToPin() == InPin && !DoomedCables.Contains(Entry))
		{
			return ESlgResult::InputTaken;
		}
	}
	if (From->GetPartId() > 0 && To->GetPartId() > 0)
	{
		const slg::CableVerdict Verdict = slg::judgeCable(Runtime->Sim.netlist(), MakePin(From->GetPartId(), slg::kOut),
			MakePin(To->GetPartId(), InPin));
		return ResultOf(Verdict);
	}
	return ESlgResult::Ok;
}

ESlgResult ASatisfactoryLogicSubsystem::SpawnCable(ASatisfactoryLogicGate* From, ASatisfactoryLogicGate* To, uint8 InPin,
	AFGPlayerController* Player, ASatisfactoryLogicCable** OutCable)
{
	const ESlgResult Allowed = CheckCable(From, slg::kOut, To, InPin, Player);
	if (Allowed != ESlgResult::Ok)
	{
		return Allowed;
	}
	const TSubclassOf<UFGRecipe> Recipe = USatisfactoryLogicRecipeCable::StaticClass();
	UFGInventoryComponent* Inventory = nullptr;
	TArray<FItemAmount> Cost;
	if (Player != nullptr)
	{
		const AFGCharacterPlayer* Character = Cast<AFGCharacterPlayer>(Player->GetPawn());
		Inventory = IsValid(Character) ? Character->GetInventory() : nullptr;
		if (Inventory == nullptr)
		{
			return ESlgResult::CannotAfford;
		}
		if (!Inventory->GetNoBuildCost())
		{
			Cost = UFGRecipe::GetIngredients(this, Recipe);
		}
		for (const FItemAmount& Item : Cost)
		{
			if (!Inventory->HasItems(Item.ItemClass, Item.Amount))
			{
				return ESlgResult::CannotAfford;
			}
		}
	}
	AFGBuildableSubsystem* Buildables = AFGBuildableSubsystem::Get(GetWorld());
	if (Buildables == nullptr)
	{
		return ESlgResult::NotRunning;
	}
	const FTransform Place(FRotator::ZeroRotator, From->GetPortLocation(slg::kOut));
	ASatisfactoryLogicCable* Cable = Cast<ASatisfactoryLogicCable>(
		Buildables->BeginSpawnBuildable(ASatisfactoryLogicCable::StaticClass(), Place));
	if (Cable == nullptr)
	{
		return ESlgResult::Refused;
	}
	// Before it begins play: the recipe decides what dismantling gives back, the ends are what it registers with.
	Cable->SetBuiltWithRecipe(Recipe);
	Cable->SetEnds(From, To, InPin);
	Cable->Builder = Player;
	Cable->bJustBuilt = true;
	Cable->FinishSpawning(Place);
	for (const FItemAmount& Item : Cost)
	{
		Inventory->Remove(Item.ItemClass, Item.Amount);
	}
	if (OutCable != nullptr)
	{
		*OutCable = Cable;
	}
	return ESlgResult::Ok;
}

ESlgResult ASatisfactoryLogicSubsystem::Disconnect(int64 PartId, uint8 InPin, AFGPlayerController* Player)
{
	if (const ESlgResult Allowed = CheckEdit(PartId, Player); Allowed != ESlgResult::Ok)
	{
		return Allowed;
	}
	if (InPin == slg::kOut)
	{
		return ESlgResult::BadPin;
	}
	EndTest(PartId);
	bool bFound = false;
	if (ASatisfactoryLogicGate* Piece = FindPiece(PartId))
	{
		for (ASatisfactoryLogicCable* Cable : Piece->GetCables())
		{
			// A doomed cable has given its ore back already and goes by itself.
			if (Cable->GetTo() == Piece && Cable->GetToPin() == InPin
				&& !DoomedCables.Contains(TWeakObjectPtr<ASatisfactoryLogicCable>(Cable)))
			{
				GiveBackCables({ Cable }, Player);
				IFGDismantleInterface::Execute_Dismantle(Cable);
				bFound = true;
			}
		}
	}
	// Whatever is left on that input was wired with a command.
	const slg::Pin In = MakePin(PartId, InPin);
	slg::EditBatch Batch = Runtime->Sim.newBatch();
	for (const slg::Wire& Wire : Runtime->Sim.netlist().wires())
	{
		if (Wire.a == In || Wire.b == In)
		{
			Batch.disconnect(Wire.a, Wire.b);
		}
	}
	if (!Batch.empty())
	{
		if (Runtime->Driver->apply(Batch) != slg::Status::Ok)
		{
			return ESlgResult::Refused;
		}
		ResyncIfActuator(PartId);
		bFound = true;
	}
	if (bFound)
	{
		UE_LOG(LogSatisfactoryLogic, Display, TEXT("[SATLOGIC] event=Disconnected to=%lld.%d player=%s"), PartId, static_cast<int32>(InPin),
			*PlayerLabel(Player));
	}
	return bFound ? ESlgResult::Ok : ESlgResult::BadPin;
}

void ASatisfactoryLogicSubsystem::RemoveLinkOnly(int64 PartId)
{
	EndTest(PartId);
	if (const FSlgBinding* Binding = FindBinding(PartId))
	{
		ReleaseBinding(*Binding);
		if (Binding->Role == ESlgBindingRole::Actuator && Binding->ActuatorKind == ESlgActuatorKind::Splitter)
		{
			ReleasedSides.Add(PartId, FSlgReleasedSide{ Binding->Target.Get(), Binding->SplitterOutput });
		}
	}
	Bindings.RemoveAll([PartId](const FSlgBinding& Binding) { return Binding.ComponentId == PartId; });
	Tests.Remove(PartId);
	++ViewRevision;
}

ESlgResult ASatisfactoryLogicSubsystem::ConfigureLink(int64 PartId, const FSlgLinkSettings& Settings, bool bTakeOver,
	AFGPlayerController* Player, int64& OutDetail)
{
	OutDetail = 0;
	if (const ESlgResult Allowed = CheckEdit(PartId, Player); Allowed != ESlgResult::Ok)
	{
		return Allowed;
	}
	const slg::Spec* Spec = FindSpec(Runtime->Sim, PartId);
	const bool bSensor = Settings.Role == ESlgBindingRole::Sensor;
	if (Spec->kind != (bSensor ? slg::Kind::Sensor : slg::Kind::Actuator))
	{
		return ESlgResult::WrongKind;
	}
	EndTest(PartId);
	const FSlgBinding* Old = FindBinding(PartId);

	// 1. The machine.
	const bool bWorld = bSensor ? SlgKinds::IsWorldSource(Settings.Source) : SlgKinds::IsWorldOutput(Settings.Output);
	AFGBuildable* Building = nullptr;
	if (!bWorld)
	{
		Building = Settings.bChangeTarget ? Settings.Target.Get() : (Old != nullptr ? TargetOf(*Old) : nullptr);
		if (!Settings.bChangeTarget && !IsLive(Building) && Old != nullptr)
		{
			// 1.2: the first of several machines is gone; the next one takes its place.
			for (const TObjectPtr<AFGBuildable>& More : Old->MoreTargets)
			{
				Building = IsLive(Building) ? Building : More.Get();
			}
		}
		if (!IsLive(Building) || !IsUsableBuilding(Building))
		{
			return ESlgResult::BadTarget;
		}
		if (Settings.bChangeTarget && Player != nullptr)
		{
			const ASatisfactoryLogicGate* Piece = FindPiece(PartId);
			const AActor* Near = Piece != nullptr ? static_cast<const AActor*>(Piece) : Player->GetPawn();
			const bool bSameAsBefore = Old != nullptr && TargetOf(*Old) == Building;
			if (!bSameAsBefore && (Near == nullptr
				|| FVector::Dist(Near->GetActorLocation(), Building->GetActorLocation()) > TargetRadius * 1.1))
			{
				return ESlgResult::TooFar;
			}
		}
	}

	// 2. What is read or driven, and the number.
	const TArray<FSlgKindRow> Rows = SlgListKinds(Building, Settings.Role);
	const FSlgKindRow* Row = Rows.FindByPredicate([&Settings, bSensor](const FSlgKindRow& Candidate)
	{
		return bSensor ? Candidate.Source == Settings.Source : Candidate.Output == Settings.Output;
	});
	if (Row == nullptr)
	{
		return ESlgResult::WrongKind;
	}
	if (Settings.Threshold < -1 || (Settings.Threshold >= 0 && Settings.Threshold > SlgKinds::MaxNumber(Row->Unit)))
	{
		return ESlgResult::BadNumber;
	}
	const bool bMargin = bSensor && Settings.Threshold >= 0 && !Settings.bExact && Settings.OffThreshold >= 0;
	if (bMargin && (Settings.OffThreshold > SlgKinds::MaxNumber(Row->Unit)
		|| (Settings.bBelow ? Settings.OffThreshold < Settings.Threshold : Settings.OffThreshold > Settings.Threshold)))
	{
		return ESlgResult::BadNumber;
	}
	FString Message;
	if (!bSensor && Settings.Output == ESlgActuatorKind::Message && !CleanMessage(Settings.MessageText, Message))
	{
		return ESlgResult::BadName;
	}

	// 3. The new link, with what the window does not offer kept when the kind stays the same.
	const bool bSameKind = Old != nullptr && Old->Role == Settings.Role
		&& (bSensor ? Old->Source == Settings.Source : Old->ActuatorKind == Settings.Output);
	FSlgBinding New;
	if (bSameKind)
	{
		New = *Old;
		New.bSplitterOverride = false;
		New.SavedSortRules.Reset();
		New.bWasOn = false;
		New.LastReading = -1;
		New.LastWriteSeconds = -1.0;
		New.bDeferred = false;
		New.LastSignText.Reset();
	}
	// The other machines stay while they have what is read now; the ones that are gone are forgotten here.
	New.MoreTargets.Reset();
	if (bSensor && Old != nullptr && SlgKinds::CanCombine(Settings.Source))
	{
		for (const TObjectPtr<AFGBuildable>& More : Old->MoreTargets)
		{
			const auto HasSource = [&Settings](const FSlgKindRow& Candidate) { return Candidate.Source == Settings.Source; };
			if (IsLive(More.Get()) && More.Get() != Building && SlgListKinds(More.Get(), Settings.Role).ContainsByPredicate(HasSource))
			{
				New.MoreTargets.AddUnique(More);
			}
		}
	}
	New.Combine = Settings.Combine == ESlgCombine::Total && Row->Unit != ESlgUnit::Items ? ESlgCombine::Lowest : Settings.Combine;
	New.ComponentId = PartId;
	New.Role = Settings.Role;
	New.Source = bSensor ? Settings.Source : ESlgSensorSource::Lever;
	New.ActuatorKind = bSensor ? ESlgActuatorKind::PowerSwitch : Settings.Output;
	New.Threshold = bSensor ? Settings.Threshold : -1;
	New.bExactly = New.Threshold >= 0 && Settings.bExact;
	New.bBelowThreshold = New.Threshold >= 0 && Settings.bBelow && !New.bExactly;
	New.OffThreshold = bMargin ? Settings.OffThreshold : -1;
	New.bHeldOn = false;
	New.SignMode = !bSensor && Settings.Output == ESlgActuatorKind::Sign ? Settings.SignMode : ESlgSignMode::Signal;
	New.MessageText = Message;
	New.Scale = New.Threshold >= 0 ? 0 : New.Scale; // "one step every N items" would win over the number
	New.bDoorStaysOpen = Settings.bDoorStaysOpen;
	New.Switch = nullptr;
	New.Target = nullptr;
	if (UsesSwitch(New))
	{
		New.Switch = Cast<AFGBuildableCircuitSwitch>(Building);
	}
	else
	{
		New.Target = Building;
	}

	// 4. What only one kind of output needs.
	int64 TakenFrom = 0;
	if (!bSensor && Settings.Output == ESlgActuatorKind::Splitter)
	{
		if (Settings.SplitterOutput < 0 || Settings.SplitterOutput > 2)
		{
			return ESlgResult::BadNumber;
		}
		for (const FSlgBinding& Other : Bindings)
		{
			if (Other.ComponentId != PartId && Other.Role == ESlgBindingRole::Actuator
				&& Other.ActuatorKind == ESlgActuatorKind::Splitter && Other.Target.Get() == Building)
			{
				TakenFrom = Other.ComponentId;
			}
		}
		if (TakenFrom != 0)
		{
			OutDetail = TakenFrom;
			if (!bTakeOver)
			{
				return ESlgResult::TargetBusy;
			}
			if (const ESlgResult Allowed = CheckEdit(TakenFrom, Player); Allowed != ESlgResult::Ok)
			{
				return Allowed;
			}
		}
		const AFGBuildableSplitterSmart* Splitter = Cast<AFGBuildableSplitterSmart>(Building);
		if (Splitter == nullptr || RedirectRules(Splitter->GetSortRules(), Settings.SplitterOutput).Num() == 0)
		{
			return ESlgResult::NoNormalRule;
		}
		New.SplitterOutput = Settings.SplitterOutput;
	}
	if (!bSensor && Settings.Output == ESlgActuatorKind::Sign)
	{
		const AFGBuildableWidgetSign* Sign = Cast<AFGBuildableWidgetSign>(Building);
		if (Sign == nullptr || !SlgKinds::SignFields(Sign).Contains(Settings.SignField))
		{
			return ESlgResult::BadTarget;
		}
		// Keep the words around {v} of a link made with /logic; a plain field shows the bare value.
		const bool bKeep = bSameKind && TargetOf(*Old) == Building && Old->SignKeys.Contains(Settings.SignField);
		if (!bKeep)
		{
			FPrefabSignData Data;
			Sign->GetSignPrefabData(Data);
			const FString* Text = Data.TextElementData.Find(Settings.SignField);
			New.SignKeys = { Settings.SignField };
			New.SignTemplates = { Text != nullptr && Text->Contains(TEXT("{v}")) ? *Text : FString(TEXT("{v}")) };
		}
	}
	if (!bSensor && !bWorld && TakenFrom == 0)
	{
		// Two outputs on one machine are allowed (they may take turns), but the player should know.
		for (const FSlgBinding& Other : Bindings)
		{
			if (Other.ComponentId != PartId && Other.Role == ESlgBindingRole::Actuator && TargetOf(Other) == Building)
			{
				OutDetail = Other.ComponentId;
			}
		}
	}

	// 5. Everything is accepted: change it. Released splitters get their own rules back before the next write.
	if (TakenFrom != 0)
	{
		RemoveLinkOnly(TakenFrom);
		UE_LOG(LogSatisfactoryLogic, Display, TEXT("[SATLOGIC] event=TakeOver from=%lld to=%lld target=%s"), TakenFrom, PartId,
			*Building->GetName());
	}
	if (FSlgBinding* Stored = FindBindingMutable(PartId))
	{
		ReleaseBinding(*Stored);
		*Stored = New;
	}
	else
	{
		Bindings.Add(New);
	}
	if (bSensor && !New.bPulse)
	{
		Runtime->Driver->setSensorMode(static_cast<slg::ComponentId>(PartId), slg::host::SensorMode::Level);
	}
	ReleasedSides.Remove(PartId);
	Tests.Remove(PartId);
	if (ASatisfactoryLogicGate* Piece = FindPiece(PartId))
	{
		// Chosen now. Kept any longer, the first machine would come back by itself after /logic clear.
		Piece->SetSuggestedTarget(nullptr);
	}
	ResyncIfActuator(PartId);
	++ViewRevision;
	UE_LOG(LogSatisfactoryLogic, Display, TEXT("[SATLOGIC] event=LinkConfigured part=%lld%s player=%s"), PartId,
		*DescribeBinding(New), *PlayerLabel(Player));
	return ESlgResult::Ok;
}

ESlgResult ASatisfactoryLogicSubsystem::SetLever(int64 PartId, bool bOn, AFGPlayerController* Player)
{
	if (const ESlgResult Allowed = CheckEdit(PartId, Player); Allowed != ESlgResult::Ok)
	{
		return Allowed;
	}
	if (FindSpec(Runtime->Sim, PartId)->kind != slg::Kind::Const)
	{
		return ESlgResult::WrongKind;
	}
	const slg::Spec Spec = slg::makeConst(static_cast<std::uint16_t>(bOn ? 15 : 0));
	slg::EditBatch Batch = Runtime->Sim.newBatch();
	Batch.replace(static_cast<slg::ComponentId>(PartId), Spec, slg::restSeed(Spec));
	return Runtime->Driver->apply(Batch) == slg::Status::Ok ? ESlgResult::Ok : ESlgResult::Refused;
}

ESlgResult ASatisfactoryLogicSubsystem::FlipLever(ASatisfactoryLogicGate* Lever, AFGPlayerController* Player)
{
	if (!IsLive(Lever) || Runtime == nullptr)
	{
		return ESlgResult::NotRunning;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - Lever->LastFlipSeconds < LeverPauseSeconds)
	{
		return ESlgResult::RateLimited;
	}
	const slg::Spec* Spec = FindSpec(Runtime->Sim, Lever->GetPartId());
	const ESlgResult Result = SetLever(Lever->GetPartId(), Spec == nullptr || Spec->p0 == 0, Player);
	if (Result == ESlgResult::Ok)
	{
		Lever->LastFlipSeconds = Now;
		UpdateViews(); // the lamp answers the key at once
	}
	else
	{
		USatisfactoryLogicNet::TellResult(Player, Result);
	}
	return Result;
}

ESlgResult ASatisfactoryLogicSubsystem::DeleteLoosePart(int64 PartId, AFGPlayerController* Player)
{
	if (const ESlgResult Allowed = CheckEdit(PartId, Player); Allowed != ESlgResult::Ok)
	{
		return Allowed;
	}
	if (FindPiece(PartId) != nullptr)
	{
		return ESlgResult::WrongKind; // dismantle the building
	}
	EndTest(PartId);
	slg::EditBatch Batch = Runtime->Sim.newBatch();
	Batch.remove(static_cast<slg::ComponentId>(PartId));
	if (Runtime->Driver->apply(Batch) != slg::Status::Ok)
	{
		return ESlgResult::Refused;
	}
	RemoveBindingsOf(PartId);
	++ViewRevision;
	return ESlgResult::Ok;
}

ESlgResult ASatisfactoryLogicSubsystem::AddMachine(int64 PartId, AFGBuildable* Building, AFGPlayerController* Player)
{
	if (const ESlgResult Allowed = CheckEdit(PartId, Player); Allowed != ESlgResult::Ok)
	{
		return Allowed;
	}
	FSlgBinding* Binding = FindBindingMutable(PartId);
	if (Binding == nullptr || Binding->Role != ESlgBindingRole::Sensor || !SlgKinds::CanCombine(Binding->Source))
	{
		return ESlgResult::WrongKind;
	}
	if (!IsLive(Building) || Binding->Target.Get() == Building || Binding->MoreTargets.Contains(Building))
	{
		return ESlgResult::BadTarget;
	}
	const ESlgSensorSource Source = Binding->Source;
	if (!SlgListKinds(Building, ESlgBindingRole::Sensor).ContainsByPredicate([Source](const FSlgKindRow& Row) { return Row.Source == Source; }))
	{
		return ESlgResult::WrongKind;
	}
	if (Player != nullptr)
	{
		const ASatisfactoryLogicGate* Piece = FindPiece(PartId);
		const AActor* Near = Piece != nullptr ? static_cast<const AActor*>(Piece) : Player->GetPawn();
		if (Near == nullptr || FVector::Dist(Near->GetActorLocation(), Building->GetActorLocation()) > TargetRadius * 1.1)
		{
			return ESlgResult::TooFar;
		}
	}
	if (Binding->MoreTargets.Num() + 1 >= MaxMachines)
	{
		return ESlgResult::TooMany;
	}
	Binding->MoreTargets.Add(Building);
	Binding->bHeldOn = false;
	Binding->LastReading = -1; // the next reading is a start, not a change
	++ViewRevision;
	UE_LOG(LogSatisfactoryLogic, Display, TEXT("[SATLOGIC] event=MachineAdded part=%lld%s player=%s"), PartId, *DescribeBinding(*Binding),
		*PlayerLabel(Player));
	return ESlgResult::Ok;
}

ESlgResult ASatisfactoryLogicSubsystem::RemoveMachine(int64 PartId, const FString& Key, AFGPlayerController* Player)
{
	if (const ESlgResult Allowed = CheckEdit(PartId, Player); Allowed != ESlgResult::Ok)
	{
		return Allowed;
	}
	FSlgBinding* Binding = FindBindingMutable(PartId);
	if (Binding == nullptr || Binding->Role != ESlgBindingRole::Sensor || !SlgKinds::CanCombine(Binding->Source))
	{
		return ESlgResult::WrongKind;
	}
	TArray<TObjectPtr<AFGBuildable>> Left;
	int32 Taken = 0;
	TArray<TObjectPtr<AFGBuildable>> All = { Binding->Target };
	All.Append(Binding->MoreTargets);
	for (const TObjectPtr<AFGBuildable>& Machine : All)
	{
		const bool bTake = Key.IsEmpty() ? !IsLive(Machine.Get()) : IsValid(Machine.Get()) && Machine->GetName() == Key;
		Taken += bTake ? 1 : 0;
		if (!bTake && IsLive(Machine.Get())) // the ones that are gone go too: one of them must not be all that is left
		{
			Left.Add(Machine);
		}
	}
	if (Taken == 0 || Left.Num() == 0)
	{
		return ESlgResult::BadTarget; // the only machine is changed, not taken away
	}
	Binding->Target = Left[0];
	Left.RemoveAt(0);
	Binding->MoreTargets = MoveTemp(Left);
	Binding->bHeldOn = false;
	Binding->LastReading = -1;
	++ViewRevision;
	UE_LOG(LogSatisfactoryLogic, Display, TEXT("[SATLOGIC] event=MachineRemoved part=%lld%s player=%s"), PartId, *DescribeBinding(*Binding),
		*PlayerLabel(Player));
	return ESlgResult::Ok;
}

ESlgResult ASatisfactoryLogicSubsystem::SetTimes(int64 PartId, int32 TimeA, int32 TimeB, AFGPlayerController* Player)
{
	if (const ESlgResult Allowed = CheckEdit(PartId, Player); Allowed != ESlgResult::Ok)
	{
		return Allowed;
	}
	const slg::Kind Kind = FindSpec(Runtime->Sim, PartId)->kind;
	if (!IsTimer(Kind))
	{
		return ESlgResult::WrongKind;
	}
	slg::Spec Spec;
	if (!TimerSpec(Kind, TimeA, TimeB, Spec))
	{
		return ESlgResult::BadNumber;
	}
	slg::EditBatch Batch = Runtime->Sim.newBatch();
	Batch.replace(static_cast<slg::ComponentId>(PartId), Spec, slg::restSeed(Spec));
	if (Runtime->Driver->apply(Batch) != slg::Status::Ok)
	{
		return ESlgResult::Refused;
	}
	if (ASatisfactoryLogicGate* Piece = FindPiece(PartId))
	{
		TimesOf(Spec, Piece->SavedTimeA, Piece->SavedTimeB);
	}
	++ViewRevision;
	UE_LOG(LogSatisfactoryLogic, Display, TEXT("[SATLOGIC] event=TimesSet part=%lld a=%d b=%d player=%s"), PartId, TimeA, TimeB,
		*PlayerLabel(Player));
	return ESlgResult::Ok;
}

ESlgResult ASatisfactoryLogicSubsystem::TestOutput(int64 PartId, bool bOn, AFGPlayerController* Player)
{
	if (const ESlgResult Allowed = CheckEdit(PartId, Player); Allowed != ESlgResult::Ok)
	{
		return Allowed;
	}
	FSlgBinding* Binding = FindBindingMutable(PartId);
	if (Binding == nullptr || Binding->Role != ESlgBindingRole::Actuator || SlgKinds::IsCommandOnly(SettingsOf(*Binding)))
	{
		return ESlgResult::WrongKind;
	}
	if (NeedsTarget(*Binding) && !IsLive(TargetOf(*Binding)))
	{
		return ESlgResult::BadTarget;
	}
	// Afterwards the circuit decides again. With nothing wired only a splitter (its own rules) and a message can go back.
	if (Binding->ActuatorKind != ESlgActuatorKind::Splitter && Binding->ActuatorKind != ESlgActuatorKind::Message
		&& !HasInputWire(Runtime->Sim, static_cast<slg::ComponentId>(PartId)))
	{
		return ESlgResult::NotWired;
	}
	EndTest(PartId); // a second try starts from what the circuit wants, too
	FSlgOutputTest Test;
	Test.bWasOn = Binding->bWasOn;
	Test.bMessageSent = Binding->bMessageSent;
	Binding->bWasOn = false; // a fuse and a message act on the change to ON
	Binding->bMessageSent = false;
	Binding->LastWriteSeconds = -1.0;
	Test.Value = bOn ? 15 : 0;
	Test.EndsAt = GetWorld()->GetTimeSeconds() + TestSeconds;
	Tests.Add(PartId, Test);
	Runtime->Driver->resync(static_cast<slg::ComponentId>(PartId));
	UE_LOG(LogSatisfactoryLogic, Display, TEXT("[SATLOGIC] event=Test part=%lld value=%d player=%s"), PartId, bOn ? 15 : 0,
		*PlayerLabel(Player));
	return ESlgResult::Ok;
}

void ASatisfactoryLogicSubsystem::ListTargetsNear(const FVector& Centre, ESlgBindingRole InRole,
	TArray<FSlgTargetInfo>& OutTargets) const
{
	struct FNear
	{
		AFGBuildable* Building = nullptr;
		double Distance = 0.0;
	};
	TArray<FNear> Found;
	for (AFGBuildable* Building : ListUsableBuildings())
	{
		const double Distance = FVector::Dist(Building->GetActorLocation(), Centre);
		if (Distance <= TargetRadius && IsLive(Building) && SlgListKinds(Building, InRole).Num() > 0)
		{
			Found.Add(FNear{ Building, Distance });
		}
	}
	Found.Sort([](const FNear& Left, const FNear& Right) { return Left.Distance < Right.Distance; });
	for (int32 Index = 0; Index < Found.Num() && Index < MaxTargets; ++Index)
	{
		FSlgTargetInfo Info;
		Info.Building = Found[Index].Building;
		Info.Name = NameOf(Found[Index].Building);
		Info.Metres = FMath::RoundToInt32(Found[Index].Distance / 100.0);
		if (InRole == ESlgBindingRole::Sensor)
		{
			// The first reading with a number tells apart eight machines of the same kind.
			for (const FSlgKindRow& Row : SlgListKinds(Found[Index].Building, InRole))
			{
				FSlgBinding Probe;
				Probe.Source = Row.Source;
				uint8 Level = 0;
				int64 Raw = -1;
				if (Row.Unit != ESlgUnit::None && !UsesSwitch(Probe) && ReadOne(Probe, Found[Index].Building, Level, &Raw) && Raw >= 0)
				{
					Info.Raw = static_cast<int32>(FMath::Min<int64>(Raw, MAX_int32));
					Info.RawSource = Row.Source;
					break;
				}
			}
		}
		for (const FSlgBinding& Binding : Bindings)
		{
			if (InRole == ESlgBindingRole::Actuator && Binding.Role == ESlgBindingRole::Actuator
				&& TargetOf(Binding) == Found[Index].Building)
			{
				Info.ControlledBy = Binding.ComponentId;
			}
		}
		OutTargets.Add(Info);
	}
}

// -------------------------------------------------------------------------------------------------------------------
// What the players see
// -------------------------------------------------------------------------------------------------------------------

ESlgResult ASatisfactoryLogicSubsystem::GetRunState() const
{
	if (bFrozen)
	{
		return ESlgResult::Frozen;
	}
	return Runtime != nullptr ? ESlgResult::Ok : ESlgResult::NotRunning;
}

ESlgPieceStatus ASatisfactoryLogicSubsystem::StatusOf(int64 PartId, uint8 WiredInputs) const
{
	if (bFrozen)
	{
		return ESlgPieceStatus::Frozen;
	}
	const slg::Spec* Spec = Runtime != nullptr ? FindSpec(Runtime->Sim, PartId) : nullptr;
	if (Spec == nullptr)
	{
		return ESlgPieceStatus::Starting;
	}
	const bool bSensor = Spec->kind == slg::Kind::Sensor;
	if (bSensor || Spec->kind == slg::Kind::Actuator)
	{
		const FSlgBinding* Binding = FindBinding(PartId);
		if (Binding == nullptr)
		{
			return ESlgPieceStatus::NoTarget;
		}
		int32 LiveMachines = 0;
		int32 GoneMachines = 0;
		CountMachines(*Binding, LiveMachines, GoneMachines);
		if (NeedsTarget(*Binding) && LiveMachines == 0)
		{
			return ESlgPieceStatus::TargetGone;
		}
		uint8 Reading = 0;
		if (bSensor && !ReadSensor(*Binding, Reading))
		{
			return ESlgPieceStatus::NoReading;
		}
		if (NeedsTarget(*Binding) && GoneMachines > 0)
		{
			return ESlgPieceStatus::SomeGone;
		}
		if (!bSensor && Binding->ActuatorKind == ESlgActuatorKind::Splitter && !Binding->bSplitterOverride)
		{
			const AFGBuildableSplitterSmart* Splitter = Cast<AFGBuildableSplitterSmart>(Binding->Target.Get());
			if (Splitter != nullptr && RedirectRules(Splitter->GetSortRules(), Binding->SplitterOutput).Num() == 0)
			{
				return ESlgPieceStatus::NoNormalRule;
			}
		}
		if (!bSensor && Binding->ActuatorKind == ESlgActuatorKind::Splitter && SlgKinds::LacksBelts(Binding->Target.Get()))
		{
			return ESlgPieceStatus::NoBelt;
		}
	}
	const uint8 Needed = NeededInputs(*Spec);
	return (Needed & ~WiredInputs) != 0 ? ESlgPieceStatus::InputMissing : ESlgPieceStatus::Ok;
}

void ASatisfactoryLogicSubsystem::UpdateViews()
{
	DestroyDoomedCables();
	const double Now = GetWorld()->GetTimeSeconds();
	const bool bRunning = Runtime != nullptr && !bFrozen;
	const TMap<int64, uint8> Masks = bRunning ? WireMasks(Runtime->Sim) : TMap<int64, uint8>();
	const bool bRetryParts = bRunning && Now >= NextPartRetrySeconds;
	if (bRetryParts)
	{
		NextPartRetrySeconds = Now + PartRetrySeconds;
	}
	Pieces.RemoveAll([](const TWeakObjectPtr<ASatisfactoryLogicGate>& Entry) { return !Entry.IsValid(); });
	const TArray<TWeakObjectPtr<ASatisfactoryLogicGate>> Current = Pieces;
	for (const TWeakObjectPtr<ASatisfactoryLogicGate>& Entry : Current)
	{
		ASatisfactoryLogicGate* Piece = Entry.Get();
		if (!IsLive(Piece))
		{
			continue;
		}
		const int64 PartId = Piece->GetPartId();
		FSlgPieceView View;
		View.InputMask = Masks.FindRef(PartId);
		View.Status = StatusOf(PartId, View.InputMask);
		if (PartId <= 0 && bRunning)
		{
			View.Status = Piece->bPartFailed ? ESlgPieceStatus::PartFailed : ESlgPieceStatus::Starting;
			if (bRetryParts)
			{
				PendingPieces.AddUnique(Piece);
			}
		}
		if (bRunning && PartId > 0)
		{
			const slg::ComponentId CoreId = static_cast<slg::ComponentId>(PartId);
			const std::optional<slg::Signal> Value = Piece->GetPieceKind() == ESlgPieceKind::Sensor
				? Runtime->Driver->reading(CoreId) : Runtime->Sim.outputOf(CoreId);
			View.Value = Value.has_value() ? static_cast<uint8>(*Value) : uint8(0);
			if (const slg::Spec* Spec = FindSpec(Runtime->Sim, PartId); Spec != nullptr && IsTimer(Spec->kind))
			{
				TimesOf(*Spec, View.TimeA, View.TimeB);
			}
			if (const FSlgOutputTest* Test = Tests.Find(PartId))
			{
				View.bTesting = true;
				View.Value = Test->Value; // what the machine gets, not what the circuit says
			}
		}
		FSlgPieceNames Names;
		Names.Name = PartNameOf(PartId);
		if (const FSlgBinding* Binding = FindBinding(PartId))
		{
			if (AFGBuildable* Building = TargetOf(*Binding); IsLive(Building))
			{
				Names.TargetName = NameOf(Building);
				Names.TargetClass = Building->GetClass();
				Names.Machines.Add(Building);
				Names.MachineNames.Add(Names.TargetName);
			}
			for (const TObjectPtr<AFGBuildable>& More : Binding->MoreTargets)
			{
				if (IsLive(More.Get()))
				{
					Names.Machines.Add(More);
					Names.MachineNames.Add(NameOf(More.Get()));
				}
			}
			View.Machines = static_cast<uint8>(FMath::Min(Names.Machines.Num(), 255));
			View.Combine = Binding->Combine;
			View.bExact = Binding->bExactly;
			View.OffThreshold = Binding->OffThreshold;
			View.Source = Binding->Source;
			View.Output = Binding->ActuatorKind;
			View.Threshold = Binding->Threshold;
			View.bBelow = Binding->bBelowThreshold;
			uint8 Reading = 0;
			int64 Raw = -1;
			if (Binding->Role == ESlgBindingRole::Sensor && ReadSensor(*Binding, Reading, &Raw))
			{
				View.Raw = static_cast<int32>(FMath::Clamp<int64>(Raw, -1, MAX_int32));
			}
		}
		if (!(Names == Piece->GetNames()))
		{
			Piece->SetNames(Names);
		}
		const FSlgPieceView& Before = Piece->GetView();
		if (View == Before)
		{
			continue;
		}
		// The amount in a container on a busy belt changes all the time; that alone is not worth four messages a second.
		if (View.EqualsIgnoringRaw(Before) && Now - Piece->LastRawSeconds < RawPauseSeconds)
		{
			continue;
		}
		Piece->LastRawSeconds = Now;
		Piece->SetView(View);
	}
	// The world changes the state of a part without any edit (its machine is dismantled, a reading fails), and that state
	// travels in the snapshot. The last hash is kept while nobody looks, so a window opened later notices as well.
	if (bRunning && OnViewsUpdated.IsBound() && Now >= NextStatusSeconds)
	{
		NextStatusSeconds = Now + StatusPauseSeconds;
		uint32 Hash = 0;
		for (const auto& Entry : Runtime->Sim.netlist().components())
		{
			const int64 PartId = static_cast<int64>(Entry.first);
			Hash = HashCombine(Hash, static_cast<uint32>(StatusOf(PartId, Masks.FindRef(PartId))));
		}
		if (Hash != LastStatusHash)
		{
			LastStatusHash = Hash;
			++ViewRevision;
		}
	}
	OnViewsUpdated.Broadcast();
}

void ASatisfactoryLogicSubsystem::BuildSnapshot(AFGPlayerController* Player, TArray<FSlgPartInfo>& OutParts,
	TArray<FSlgWireInfo>& OutWires) const
{
	if (Runtime == nullptr || bFrozen)
	{
		return;
	}
	const TMap<int64, uint8> Masks = WireMasks(Runtime->Sim);
	const bool bAllowed = CheckPermission(Player) == ESlgResult::Ok;
	for (const auto& Entry : Runtime->Sim.netlist().components())
	{
		FSlgPartInfo Info;
		Info.Id = static_cast<int64>(Entry.first);
		Info.CoreKind = static_cast<uint8>(Entry.second.kind);
		Info.P0 = static_cast<int32>(Entry.second.p0);
		Info.P1 = static_cast<int32>(Entry.second.p1);
		Info.P2 = static_cast<int32>(Entry.second.p2);
		Info.Name = PartNameOf(Info.Id);
		Info.bHasBuilding = FindPiece(Info.Id) != nullptr;
		Info.bMayEdit = bAllowed && CanTouch(Info.Id, Player);
		Info.Status = StatusOf(Info.Id, Masks.FindRef(Info.Id));
		if (const FSlgBinding* Binding = FindBinding(Info.Id))
		{
			Info.bHasLink = true;
			Info.Link = SettingsOf(*Binding);
			if (AFGBuildable* Building = TargetOf(*Binding); IsLive(Building))
			{
				Info.TargetName = NameOf(Building);
				Info.TargetKey = Building->GetName();
				Info.TargetClass = Building->GetClass();
			}
			for (const TObjectPtr<AFGBuildable>& More : Binding->MoreTargets)
			{
				FSlgMachineInfo& Machine = Info.MoreMachines.AddDefaulted_GetRef();
				if (AFGBuildable* Building = More.Get(); IsLive(Building))
				{
					Machine.Key = Building->GetName();
					Machine.Name = NameOf(Building);
					Machine.Class = Building->GetClass();
				}
			}
		}
		else if (const FSlgReleasedSide* Released = ReleasedSides.Find(Info.Id))
		{
			// No link, but the window can offer the old side if the player gives the splitter back.
			Info.Link.Role = ESlgBindingRole::Actuator;
			Info.Link.Output = ESlgActuatorKind::Splitter;
			Info.Link.Target = Released->Splitter.Get();
			Info.Link.SplitterOutput = Released->Output;
		}
		OutParts.Add(MoveTemp(Info));
	}

	TSet<TPair<int64, uint8>> Cabled;
	for (const TWeakObjectPtr<ASatisfactoryLogicCable>& Entry : Cables)
	{
		const ASatisfactoryLogicCable* Cable = Entry.Get();
		if (IsLive(Cable) && Cable->IsLinked() && IsValid(Cable->GetTo()))
		{
			Cabled.Add(TPair<int64, uint8>(Cable->GetTo()->GetPartId(), Cable->GetToPin()));
		}
	}
	for (const slg::Wire& Wire : Runtime->Sim.netlist().wires())
	{
		// Wires have no direction in the core; show them from the output to the input.
		const bool bFlip = Wire.a.index != slg::kOut && Wire.b.index == slg::kOut;
		const slg::Pin& From = bFlip ? Wire.b : Wire.a;
		const slg::Pin& To = bFlip ? Wire.a : Wire.b;
		FSlgWireInfo Info;
		Info.From = static_cast<int64>(From.component);
		Info.FromPin = From.index;
		Info.To = static_cast<int64>(To.component);
		Info.ToPin = To.index;
		Info.bHasCable = Cabled.Contains(TPair<int64, uint8>(Info.To, Info.ToPin));
		OutWires.Add(Info);
	}
}

void ASatisfactoryLogicSubsystem::BuildValues(TArray<uint8>& OutValues) const
{
	if (Runtime == nullptr || bFrozen)
	{
		return;
	}
	for (const auto& Entry : Runtime->Sim.netlist().components())
	{
		const std::optional<slg::Signal> Value = Entry.second.kind == slg::Kind::Sensor
			? Runtime->Driver->reading(Entry.first) : Runtime->Sim.outputOf(Entry.first);
		OutValues.Add(Value.has_value() ? static_cast<uint8>(*Value) : uint8(0));
	}
}
