#include "SatisfactoryLogicNet.h"

#include "SatisfactoryLogicBuildables.h"
#include "SatisfactoryLogicHint.h"
#include "SatisfactoryLogicInternal.h"
#include "SatisfactoryLogicSubsystem.h"
#include "SatisfactoryLogicWindow.h"
#include "Buildables/FGBuildable.h"
#include "Engine/World.h"
#include "FGPlayerController.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "SatisfactoryModLoader.h"

namespace SlgNetLocal
{
	constexpr int32 MaxEditsPerSecond = 10;
	constexpr int32 MaxTargetListsPerSecond = 2;
	/** Opening, closing and opening again is normal; the client asks again by itself after a few seconds. */
	constexpr int32 MaxWatchesPerSecond = 5;
	/** How far a player can be from a piece and still wire it from its window. */
	constexpr double MaxPlayerDistance = 6000.0;
	constexpr double LeaseSeconds = 6.0;
	constexpr double SnapshotPauseSeconds = 1.0;
	/** Values are unreliable: repeated now and then even when nothing changes, in case the last message was lost. */
	constexpr double ValuesRepeatSeconds = 1.0;
	/** Fewer than in 1.1: a part can carry names, a message and the machines of a sensor. */
	constexpr int32 PartsPerChunk = 24;
	constexpr int32 WiresPerChunk = 128;
	constexpr int32 ChunksPerPush = 2;
	constexpr int32 ValuesPerMessage = 1000;
	/** More than the core can hold; a client never builds arrays for a count nobody could mean. */
	constexpr int32 MaxChunks = 4096;
	/** The revision of the empty snapshot that only carries a refusal. Not 0: the pages read 0 as "nothing arrived". */
	constexpr int32 RefusedRevision = MAX_int32;

	/** A server owner who turned /logic off means the logic, not only the word. */
	bool IsTurnedOff()
	{
		return FSatisfactoryModLoader::GetSMLConfiguration().DisabledChatCommands.Contains(TEXT("SatisfactoryLogic:logic"));
	}

	/** Counts one request; false when there were too many in this second. */
	template <typename RateType>
	bool Count(RateType& Rate, int32 MaxPerSecond, double Now)
	{
		if (Rate.WindowStart < 0.0 || Now - Rate.WindowStart >= 1.0)
		{
			Rate.WindowStart = Now;
			Rate.Used = 0;
		}
		return ++Rate.Used <= MaxPerSecond;
	}
}

using namespace SlgNetLocal;

const FSlgPartInfo* FSlgCircuitView::FindPart(int64 PartId) const
{
	return Parts.FindByPredicate([PartId](const FSlgPartInfo& Part) { return Part.Id == PartId; });
}

int32 FSlgCircuitView::ValueOf(int64 PartId) const
{
	const int32 Index = Parts.IndexOfByPredicate([PartId](const FSlgPartInfo& Part) { return Part.Id == PartId; });
	return Values.IsValidIndex(Index) ? static_cast<int32>(Values[Index]) : -1;
}

void USatisfactoryLogicNet::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(USatisfactoryLogicNet, mForceNetField_USatisfactoryLogicNet);
}

// A false from any of these would drop the player's connection, so bad values are refused in the implementations.
bool USatisfactoryLogicNet::Server_Connect_Validate(ASatisfactoryLogicGate*, ASatisfactoryLogicGate*, uint8, int32) { return true; }
bool USatisfactoryLogicNet::Server_Disconnect_Validate(ASatisfactoryLogicGate*, int64, uint8, int32) { return true; }
bool USatisfactoryLogicNet::Server_Configure_Validate(ASatisfactoryLogicGate*, int64, const FSlgLinkSettings&, bool, int32) { return true; }
bool USatisfactoryLogicNet::Server_SetLever_Validate(ASatisfactoryLogicGate*, int64, bool, int32) { return true; }
bool USatisfactoryLogicNet::Server_DeleteLoosePart_Validate(int64, int32) { return true; }
bool USatisfactoryLogicNet::Server_ListTargets_Validate(ASatisfactoryLogicGate*, ESlgBindingRole, int32) { return true; }
bool USatisfactoryLogicNet::Server_WatchCircuit_Validate(bool) { return true; }
bool USatisfactoryLogicNet::Server_RenamePart_Validate(ASatisfactoryLogicGate*, int64, const FString&, int32) { return true; }
bool USatisfactoryLogicNet::Server_RenameMachine_Validate(ASatisfactoryLogicGate*, int64, const FString&, const FString&, int32) { return true; }
bool USatisfactoryLogicNet::Server_AskMachineName_Validate(AFGBuildable*, int32) { return true; }
bool USatisfactoryLogicNet::Server_NameMachine_Validate(AFGBuildable*, const FString&, int32) { return true; }
bool USatisfactoryLogicNet::Server_AddMachine_Validate(ASatisfactoryLogicGate*, int64, AFGBuildable*, int32) { return true; }
bool USatisfactoryLogicNet::Server_RemoveMachine_Validate(ASatisfactoryLogicGate*, int64, const FString&, int32) { return true; }
bool USatisfactoryLogicNet::Server_SetTimes_Validate(ASatisfactoryLogicGate*, int64, int32, int32, int32) { return true; }
bool USatisfactoryLogicNet::Server_TestOutput_Validate(ASatisfactoryLogicGate*, int64, bool, int32) { return true; }
bool USatisfactoryLogicNet::Server_Locate_Validate(int64, bool, const FString&, int32) { return true; }

ASatisfactoryLogicSubsystem* USatisfactoryLogicNet::Admit(FRate& Rate, int32 MaxPerSecond, int32 RequestId)
{
	UWorld* World = GetWorld();
	// The API takes a missing player for the server itself, so a request without one never reaches it.
	if (World == nullptr || GetOwnerPlayerController() == nullptr)
	{
		return nullptr;
	}
	if (!Count(Rate, MaxPerSecond, World->GetRealTimeSeconds()))
	{
		if (Rate.Used == MaxPerSecond + 1)
		{
			Client_Result(RequestId, ESlgResult::RateLimited, 0);
		}
		return nullptr;
	}
	if (IsTurnedOff())
	{
		Client_Result(RequestId, ESlgResult::NoPermission, 0);
		return nullptr;
	}
	ASatisfactoryLogicSubsystem* Logic = ASatisfactoryLogicSubsystem::Get(World);
	if (Logic == nullptr)
	{
		Client_Result(RequestId, ESlgResult::NotRunning, 0);
	}
	return Logic;
}

bool USatisfactoryLogicNet::IsPlayerNear(const AActor* Thing) const
{
	const AFGPlayerController* Player = GetOwnerPlayerController();
	const APawn* Pawn = Player != nullptr ? Player->GetPawn() : nullptr;
	return Pawn != nullptr && Thing != nullptr
		&& FVector::Dist(Pawn->GetActorLocation(), Thing->GetActorLocation()) <= MaxPlayerDistance;
}

int64 USatisfactoryLogicNet::PartIdOf(const ASatisfactoryLogicGate* Piece, int64 PartId)
{
	return IsValid(Piece) ? static_cast<int64>(Piece->GetPartId()) : PartId;
}

void USatisfactoryLogicNet::Server_Connect_Implementation(ASatisfactoryLogicGate* From, ASatisfactoryLogicGate* To, uint8 InPin,
	int32 RequestId)
{
	ASatisfactoryLogicSubsystem* Logic = Admit(EditRate, MaxEditsPerSecond, RequestId);
	if (Logic == nullptr)
	{
		return;
	}
	ESlgResult Result = ESlgResult::UnknownPart;
	if (IsValid(From) && IsValid(To))
	{
		Result = IsPlayerNear(From) || IsPlayerNear(To)
			? Logic->SpawnCable(From, To, InPin, GetOwnerPlayerController()) : ESlgResult::TooFar;
	}
	Client_Result(RequestId, Result, 0);
}

void USatisfactoryLogicNet::Server_Disconnect_Implementation(ASatisfactoryLogicGate* Piece, int64 PartId, uint8 InPin, int32 RequestId)
{
	if (ASatisfactoryLogicSubsystem* Logic = Admit(EditRate, MaxEditsPerSecond, RequestId))
	{
		Client_Result(RequestId, Logic->Disconnect(PartIdOf(Piece, PartId), InPin, GetOwnerPlayerController()), 0);
	}
}

void USatisfactoryLogicNet::Server_Configure_Implementation(ASatisfactoryLogicGate* Piece, int64 PartId,
	const FSlgLinkSettings& Settings, bool bTakeOver, int32 RequestId)
{
	if (ASatisfactoryLogicSubsystem* Logic = Admit(EditRate, MaxEditsPerSecond, RequestId))
	{
		int64 Detail = 0;
		const ESlgResult Result = Logic->ConfigureLink(PartIdOf(Piece, PartId), Settings, bTakeOver, GetOwnerPlayerController(), Detail);
		Client_Result(RequestId, Result, Detail);
	}
}

void USatisfactoryLogicNet::Server_SetLever_Implementation(ASatisfactoryLogicGate* Piece, int64 PartId, bool bOn, int32 RequestId)
{
	if (ASatisfactoryLogicSubsystem* Logic = Admit(EditRate, MaxEditsPerSecond, RequestId))
	{
		Client_Result(RequestId, Logic->SetLever(PartIdOf(Piece, PartId), bOn, GetOwnerPlayerController()), 0);
	}
}

void USatisfactoryLogicNet::Server_DeleteLoosePart_Implementation(int64 PartId, int32 RequestId)
{
	if (ASatisfactoryLogicSubsystem* Logic = Admit(EditRate, MaxEditsPerSecond, RequestId))
	{
		Client_Result(RequestId, Logic->DeleteLoosePart(PartId, GetOwnerPlayerController()), 0);
	}
}

void USatisfactoryLogicNet::Server_ListTargets_Implementation(ASatisfactoryLogicGate* Piece, ESlgBindingRole InRole, int32 RequestId)
{
	ASatisfactoryLogicSubsystem* Logic = Admit(TargetRate, MaxTargetListsPerSecond, RequestId);
	if (Logic == nullptr)
	{
		return;
	}
	const AActor* Centre = Piece;
	if (!IsValid(Centre))
	{
		Centre = GetOwnerPlayerController()->GetPawn();
	}
	TArray<FSlgTargetInfo> Targets;
	if (Centre != nullptr)
	{
		Logic->ListTargetsNear(Centre->GetActorLocation(), InRole, Targets);
	}
	Client_Targets(RequestId, Targets);
}

void USatisfactoryLogicNet::Server_RenamePart_Implementation(ASatisfactoryLogicGate* Piece, int64 PartId, const FString& Name,
	int32 RequestId)
{
	if (ASatisfactoryLogicSubsystem* Logic = Admit(EditRate, MaxEditsPerSecond, RequestId))
	{
		Client_Result(RequestId, Logic->SetPartName(PartIdOf(Piece, PartId), Name, GetOwnerPlayerController()), 0);
	}
}

void USatisfactoryLogicNet::Server_RenameMachine_Implementation(ASatisfactoryLogicGate* Piece, int64 PartId, const FString& Key,
	const FString& Name, int32 RequestId)
{
	if (ASatisfactoryLogicSubsystem* Logic = Admit(EditRate, MaxEditsPerSecond, RequestId))
	{
		AFGBuildable* Machine = Logic->MachineOf(PartIdOf(Piece, PartId), Key);
		Client_Result(RequestId, Logic->SetBuildingName(Machine, Name, GetOwnerPlayerController()), 0);
	}
}

void USatisfactoryLogicNet::Server_AskMachineName_Implementation(AFGBuildable* Machine, int32 RequestId)
{
	if (const ASatisfactoryLogicSubsystem* Logic = Admit(EditRate, MaxEditsPerSecond, RequestId))
	{
		if (!IsValid(Machine) || !SlgInternal::IsUsableBuilding(Machine))
		{
			Client_Result(RequestId, ESlgResult::BadTarget, 0);
			return;
		}
		Client_MachineName(RequestId, Logic->GetBuildingName(Machine));
	}
}

void USatisfactoryLogicNet::Server_NameMachine_Implementation(AFGBuildable* Machine, const FString& Name, int32 RequestId)
{
	if (ASatisfactoryLogicSubsystem* Logic = Admit(EditRate, MaxEditsPerSecond, RequestId))
	{
		const ESlgResult Result = IsValid(Machine) && !IsPlayerNear(Machine) ? ESlgResult::TooFar
			: Logic->SetBuildingName(Machine, Name, GetOwnerPlayerController());
		Client_Result(RequestId, Result, 0);
	}
}

void USatisfactoryLogicNet::Server_AddMachine_Implementation(ASatisfactoryLogicGate* Piece, int64 PartId, AFGBuildable* Machine,
	int32 RequestId)
{
	if (ASatisfactoryLogicSubsystem* Logic = Admit(EditRate, MaxEditsPerSecond, RequestId))
	{
		Client_Result(RequestId, Logic->AddMachine(PartIdOf(Piece, PartId), Machine, GetOwnerPlayerController()), 0);
	}
}

void USatisfactoryLogicNet::Server_RemoveMachine_Implementation(ASatisfactoryLogicGate* Piece, int64 PartId, const FString& Key,
	int32 RequestId)
{
	if (ASatisfactoryLogicSubsystem* Logic = Admit(EditRate, MaxEditsPerSecond, RequestId))
	{
		Client_Result(RequestId, Logic->RemoveMachine(PartIdOf(Piece, PartId), Key, GetOwnerPlayerController()), 0);
	}
}

void USatisfactoryLogicNet::Server_SetTimes_Implementation(ASatisfactoryLogicGate* Piece, int64 PartId, int32 TimeA, int32 TimeB,
	int32 RequestId)
{
	if (ASatisfactoryLogicSubsystem* Logic = Admit(EditRate, MaxEditsPerSecond, RequestId))
	{
		Client_Result(RequestId, Logic->SetTimes(PartIdOf(Piece, PartId), TimeA, TimeB, GetOwnerPlayerController()), 0);
	}
}

void USatisfactoryLogicNet::Server_TestOutput_Implementation(ASatisfactoryLogicGate* Piece, int64 PartId, bool bOn, int32 RequestId)
{
	if (ASatisfactoryLogicSubsystem* Logic = Admit(EditRate, MaxEditsPerSecond, RequestId))
	{
		Client_Result(RequestId, Logic->TestOutput(PartIdOf(Piece, PartId), bOn, GetOwnerPlayerController()), 0);
	}
}

void USatisfactoryLogicNet::Server_Locate_Implementation(int64 PartId, bool bMachine, const FString& Key, int32 RequestId)
{
	ASatisfactoryLogicSubsystem* Logic = Admit(TargetRate, MaxTargetListsPerSecond, RequestId);
	if (Logic == nullptr)
	{
		return;
	}
	AActor* Thing = bMachine ? static_cast<AActor*>(Logic->MachineOf(PartId, Key)) : static_cast<AActor*>(Logic->FindPiece(PartId));
	if (!IsValid(Thing))
	{
		Client_Result(RequestId, ESlgResult::BadTarget, 0);
		return;
	}
	Client_Located(RequestId, Thing->GetActorLocation(), Thing);
}

void USatisfactoryLogicNet::TellResult(AFGPlayerController* Player, ESlgResult Result)
{
	if (IsValid(Player))
	{
		if (USatisfactoryLogicNet* Net = Player->GetRemoteCallObjectOfClass<USatisfactoryLogicNet>())
		{
			Net->Client_Result(0, Result, 0);
		}
	}
}

// -------------------------------------------------------------------------------------------------------------------
// Watching the circuit (server)
// -------------------------------------------------------------------------------------------------------------------

void USatisfactoryLogicNet::Server_WatchCircuit_Implementation(bool bOn)
{
	UWorld* World = GetWorld();
	ASatisfactoryLogicSubsystem* Logic = World != nullptr ? ASatisfactoryLogicSubsystem::Get(World) : nullptr;
	if (Logic == nullptr || GetOwnerPlayerController() == nullptr)
	{
		return;
	}
	if (!bOn)
	{
		StopWatching(); // always: it only saves work
		return;
	}
	if (!Count(WatchRate, MaxWatchesPerSecond, World->GetRealTimeSeconds()))
	{
		return;
	}
	if (IsTurnedOff())
	{
		StopWatching();
		Client_Snapshot(RefusedRevision, 0, 1, ESlgResult::NoPermission, TArray<FSlgPartInfo>(), TArray<FSlgWireInfo>());
		return;
	}
	LeaseEnds = World->GetRealTimeSeconds() + LeaseSeconds;
	if (!ViewsHandle.IsValid())
	{
		ViewsHandle = Logic->OnViewsUpdated.AddUObject(this, &USatisfactoryLogicNet::PushViews);
		SentRevision = 0;
		NextChunk = 0;
		ChunkCountToSend = 0;
	}
}

void USatisfactoryLogicNet::StopWatching()
{
	if (ASatisfactoryLogicSubsystem* Logic = ASatisfactoryLogicSubsystem::Get(GetWorld()))
	{
		Logic->OnViewsUpdated.Remove(ViewsHandle);
	}
	ViewsHandle.Reset();
	PartsToSend.Reset();
	WiresToSend.Reset();
	LastValues.Reset();
}

void USatisfactoryLogicNet::PushViews()
{
	const UWorld* World = GetWorld();
	ASatisfactoryLogicSubsystem* Logic = ASatisfactoryLogicSubsystem::Get(GetWorld());
	AFGPlayerController* Player = GetOwnerPlayerController();
	if (World == nullptr || Logic == nullptr || Player == nullptr)
	{
		return;
	}
	const double Now = World->GetRealTimeSeconds();
	if (Now > LeaseEnds)
	{
		StopWatching();
		return;
	}

	// The pause also holds for a new subscription, or closing and opening the window would get around it.
	if (NextChunk >= ChunkCountToSend && Logic->GetViewRevision() != SentRevision
		&& (LastSnapshotSeconds < 0.0 || Now - LastSnapshotSeconds >= SnapshotPauseSeconds))
	{
		PartsToSend.Reset();
		WiresToSend.Reset();
		Logic->BuildSnapshot(Player, PartsToSend, WiresToSend);
		SentRevision = Logic->GetViewRevision();
		LastSnapshotSeconds = Now;
		LastValuesSeconds = -1.0;
		NextChunk = 0;
		ChunkCountToSend = FMath::Max3(1, FMath::DivideAndRoundUp(PartsToSend.Num(), PartsPerChunk),
			FMath::DivideAndRoundUp(WiresToSend.Num(), WiresPerChunk));
	}
	for (int32 Sent = 0; Sent < ChunksPerPush && NextChunk < ChunkCountToSend; ++Sent, ++NextChunk)
	{
		TArray<FSlgPartInfo> Parts;
		TArray<FSlgWireInfo> Wires;
		for (int32 Index = NextChunk * PartsPerChunk; Index < PartsToSend.Num() && Index < (NextChunk + 1) * PartsPerChunk; ++Index)
		{
			Parts.Add(PartsToSend[Index]);
		}
		for (int32 Index = NextChunk * WiresPerChunk; Index < WiresToSend.Num() && Index < (NextChunk + 1) * WiresPerChunk; ++Index)
		{
			Wires.Add(WiresToSend[Index]);
		}
		Client_Snapshot(SentRevision, NextChunk, ChunkCountToSend, Logic->GetRunState(), Parts, Wires);
	}
	if (NextChunk < ChunkCountToSend || Logic->GetViewRevision() != SentRevision)
	{
		return; // values of another revision would land on the wrong parts
	}

	TArray<uint8> Values;
	Logic->BuildValues(Values);
	if (Values == LastValues && LastValuesSeconds >= 0.0 && Now - LastValuesSeconds < ValuesRepeatSeconds)
	{
		return;
	}
	LastValuesSeconds = Now;
	for (int32 First = 0; First < Values.Num(); First += ValuesPerMessage)
	{
		const int32 Count = FMath::Min(ValuesPerMessage, Values.Num() - First);
		Client_Values(SentRevision, First, TArray<uint8>(Values.GetData() + First, Count));
	}
	LastValues = MoveTemp(Values);
}

// -------------------------------------------------------------------------------------------------------------------
// Client
// -------------------------------------------------------------------------------------------------------------------

void USatisfactoryLogicNet::Client_Result_Implementation(int32 RequestId, ESlgResult Result, int64 Detail)
{
	if (RequestId == 0)
	{
		// The hint layer draws nothing while a window is open, and a cable made in the window can be refused a moment after
		// the window was told "done". So an open page hears it too.
		SatisfactoryLogicHint::ShowResult(Result, Detail);
	}
	OnResult.Broadcast(RequestId, Result, Detail);
}

void USatisfactoryLogicNet::Client_MachineName_Implementation(int32 RequestId, const FString& Name)
{
	OnMachineName.Broadcast(RequestId, Name);
}

void USatisfactoryLogicNet::Client_Targets_Implementation(int32 RequestId, const TArray<FSlgTargetInfo>& Targets)
{
	OnTargets.Broadcast(RequestId, Targets);
}

void USatisfactoryLogicNet::Locate(int64 PartId, bool bMachine, const FString& Key, const FString& Words)
{
	LocateRequest = NextRequestId();
	LocateWords = Words;
	Server_Locate(PartId, bMachine, Key, LocateRequest);
}

void USatisfactoryLogicNet::Client_Located_Implementation(int32 RequestId, const FVector& Place, AActor* Thing)
{
	if (RequestId == LocateRequest)
	{
		SatisfactoryLogicUi::Close(); // the mark is out there, behind the window
		SatisfactoryLogicHint::Mark(Place, Thing, LocateWords);
	}
}

void USatisfactoryLogicNet::Client_Snapshot_Implementation(int32 Revision, int32 ChunkIndex, int32 ChunkCount,
	ESlgResult RunState, const TArray<FSlgPartInfo>& Parts, const TArray<FSlgWireInfo>& Wires)
{
	if (ChunkIndex < 0 || ChunkCount < 1 || ChunkCount > MaxChunks || ChunkIndex >= ChunkCount)
	{
		return;
	}
	// Reliable messages of one object arrive in order, so the first chunk always opens a new snapshot.
	if (ChunkIndex == 0)
	{
		Incoming = FSlgCircuitView();
		Incoming.Revision = Revision;
		Incoming.RunState = RunState;
	}
	Incoming.Parts.Append(Parts);
	Incoming.Wires.Append(Wires);
	if (ChunkIndex == ChunkCount - 1)
	{
		// Keep showing the old values until the new ones land, unless the parts themselves changed.
		if (Circuit.Values.Num() == Incoming.Parts.Num() && Circuit.Parts.Num() == Incoming.Parts.Num())
		{
			Incoming.Values = Circuit.Values;
		}
		Incoming.bReady = true;
		Circuit = MoveTemp(Incoming);
		Incoming = FSlgCircuitView();
	}
}

void USatisfactoryLogicNet::Client_Values_Implementation(int32 Revision, int32 FirstIndex, const TArray<uint8>& Values)
{
	if (!Circuit.bReady || Revision != Circuit.Revision || FirstIndex < 0 || FirstIndex > Circuit.Parts.Num() - Values.Num())
	{
		return;
	}
	if (Circuit.Values.Num() != Circuit.Parts.Num())
	{
		Circuit.Values.SetNumZeroed(Circuit.Parts.Num());
	}
	for (int32 Index = 0; Index < Values.Num(); ++Index)
	{
		Circuit.Values[FirstIndex + Index] = Values[Index];
	}
}
