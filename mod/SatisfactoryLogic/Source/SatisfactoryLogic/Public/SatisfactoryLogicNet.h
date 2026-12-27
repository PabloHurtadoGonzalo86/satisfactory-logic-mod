// 1.1: what the windows ask the server and what the server answers. It lives beside
// USatisfactoryLogicRemoteCallObject, which keeps carrying the command console.
//
// A request about a placed piece carries the piece itself: a part number seen a moment ago can be out of date after
// /logic clear or a dismantle. The number is used only for parts that have no building.

#pragma once

#include "CoreMinimal.h"
#include "FGRemoteCallObject.h"
#include "SatisfactoryLogicTypes.h"
#include "SatisfactoryLogicNet.generated.h"

class AFGBuildable;
class AFGPlayerController;
class ASatisfactoryLogicGate;
class ASatisfactoryLogicSubsystem;

/** The client's copy of the circuit. */
USTRUCT()
struct FSlgCircuitView
{
	GENERATED_BODY()

	int32 Revision = 0;
	bool bReady = false;
	/** Not Ok: why there are no parts (frozen, not running, turned off). It does not mean that they are lost. */
	ESlgResult RunState = ESlgResult::Ok;

	/** A property, so that the garbage collector clears a machine that goes away. */
	UPROPERTY(Transient)
	TArray<FSlgPartInfo> Parts;

	TArray<FSlgWireInfo> Wires;
	/** One per part, in the same order; empty until the first values of this revision arrive. */
	TArray<uint8> Values;

	const FSlgPartInfo* FindPart(int64 PartId) const;
	/** The last value of a part, or -1 when none has arrived. */
	int32 ValueOf(int64 PartId) const;
};

DECLARE_MULTICAST_DELEGATE_ThreeParams(FSlgOnResult, int32 /*RequestId*/, ESlgResult, int64 /*Detail*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FSlgOnMachineName, int32 /*RequestId*/, const FString&);
DECLARE_MULTICAST_DELEGATE_TwoParams(FSlgOnTargets, int32 /*RequestId*/, const TArray<FSlgTargetInfo>&);

UCLASS(NotBlueprintable)
class SATISFACTORYLOGIC_API USatisfactoryLogicNet : public UFGRemoteCallObject
{
	GENERATED_BODY()
public:
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_Connect(ASatisfactoryLogicGate* From, ASatisfactoryLogicGate* To, uint8 InPin, int32 RequestId);

	UFUNCTION(Server, Reliable, WithValidation)
	void Server_Disconnect(ASatisfactoryLogicGate* Piece, int64 PartId, uint8 InPin, int32 RequestId);

	UFUNCTION(Server, Reliable, WithValidation)
	void Server_Configure(ASatisfactoryLogicGate* Piece, int64 PartId, const FSlgLinkSettings& Settings, bool bTakeOver,
		int32 RequestId);

	/** An absolute state, for the windows; the use key goes through the lever itself. */
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_SetLever(ASatisfactoryLogicGate* Piece, int64 PartId, bool bOn, int32 RequestId);

	UFUNCTION(Server, Reliable, WithValidation)
	void Server_DeleteLoosePart(int64 PartId, int32 RequestId);

	/** The machines near the piece, or near the player when the part has no building. */
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_ListTargets(ASatisfactoryLogicGate* Piece, ESlgBindingRole InRole, int32 RequestId);

	// 1.2. A machine is named by its key (FSlgMachineInfo::Key), because one that is far away does not exist on the client;
	// an empty key is the first machine of the link.

	/** An empty name takes the name away. */
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_RenamePart(ASatisfactoryLogicGate* Piece, int64 PartId, const FString& Name, int32 RequestId);

	UFUNCTION(Server, Reliable, WithValidation)
	void Server_RenameMachine(ASatisfactoryLogicGate* Piece, int64 PartId, const FString& Key, const FString& Name, int32 RequestId);

	// 1.2.1. The machine itself, for one that no part uses (yet): it is near the player, so it exists on the client too.

	UFUNCTION(Server, Reliable, WithValidation)
	void Server_AskMachineName(AFGBuildable* Machine, int32 RequestId);

	/** An empty name takes the name away. */
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_NameMachine(AFGBuildable* Machine, const FString& Name, int32 RequestId);

	UFUNCTION(Client, Reliable)
	void Client_MachineName(int32 RequestId, const FString& Name);

	UFUNCTION(Server, Reliable, WithValidation)
	void Server_AddMachine(ASatisfactoryLogicGate* Piece, int64 PartId, AFGBuildable* Machine, int32 RequestId);

	/** Here an empty key means every machine that is gone. */
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_RemoveMachine(ASatisfactoryLogicGate* Piece, int64 PartId, const FString& Key, int32 RequestId);

	/** Tenths of a second. */
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_SetTimes(ASatisfactoryLogicGate* Piece, int64 PartId, int32 TimeA, int32 TimeB, int32 RequestId);

	UFUNCTION(Server, Reliable, WithValidation)
	void Server_TestOutput(ASatisfactoryLogicGate* Piece, int64 PartId, bool bOn, int32 RequestId);

	/** Where a piece is, or one of its machines. */
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_Locate(int64 PartId, bool bMachine, const FString& Key, int32 RequestId);

	/** Thing is null when it is too far away to be on the client. */
	UFUNCTION(Client, Reliable)
	void Client_Located(int32 RequestId, const FVector& Place, AActor* Thing);

	/** Renewed every few seconds while a window is open, so a client that vanishes stops costing anything. */
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_WatchCircuit(bool bOn);

	/** RequestId 0: about something done in the world (a refused cable, a lever), not in a window. */
	UFUNCTION(Client, Reliable)
	void Client_Result(int32 RequestId, ESlgResult Result, int64 Detail);

	UFUNCTION(Client, Reliable)
	void Client_Targets(int32 RequestId, const TArray<FSlgTargetInfo>& Targets);

	UFUNCTION(Client, Reliable)
	void Client_Snapshot(int32 Revision, int32 ChunkIndex, int32 ChunkCount, ESlgResult RunState, const TArray<FSlgPartInfo>& Parts,
		const TArray<FSlgWireInfo>& Wires);

	UFUNCTION(Client, Unreliable)
	void Client_Values(int32 Revision, int32 FirstIndex, const TArray<uint8>& Values);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server: tells a player the outcome of something done in the world; null is ignored. */
	static void TellResult(AFGPlayerController* Player, ESlgResult Result);

	/** Client. */
	const FSlgCircuitView& GetCircuit() const { return Circuit; }
	int32 NextRequestId() { return ++LastRequestId; }
	/** Asks where it is; the answer closes the window and marks the place with these words. */
	void Locate(int64 PartId, bool bMachine, const FString& Key, const FString& Words);
	FSlgOnResult OnResult;
	FSlgOnTargets OnTargets;
	FSlgOnMachineName OnMachineName;

private:
	struct FRate
	{
		double WindowStart = -1.0;
		int32 Used = 0;
	};

	/** Server: the subsystem when this request may run; otherwise null, and the player has been told why. */
	ASatisfactoryLogicSubsystem* Admit(FRate& Rate, int32 MaxPerSecond, int32 RequestId);
	bool IsPlayerNear(const AActor* Thing) const;
	static int64 PartIdOf(const ASatisfactoryLogicGate* Piece, int64 PartId);

	/** Server, 4 times a second while the player watches: snapshot chunks first, then values. */
	void PushViews();
	void StopWatching();

	/** An RCO without at least one replicated property does not work. */
	UPROPERTY(Replicated)
	bool mForceNetField_USatisfactoryLogicNet = false;

	// Server side of one player.
	FRate EditRate;
	FRate TargetRate;
	FRate WatchRate;
	FDelegateHandle ViewsHandle;
	double LeaseEnds = -1.0;
	double LastSnapshotSeconds = -1.0;
	double LastValuesSeconds = -1.0;
	int32 SentRevision = 0;
	int32 NextChunk = 0;
	int32 ChunkCountToSend = 0;
	UPROPERTY(Transient)
	TArray<FSlgPartInfo> PartsToSend;
	TArray<FSlgWireInfo> WiresToSend;
	TArray<uint8> LastValues;

	// Client side.
	UPROPERTY(Transient)
	FSlgCircuitView Circuit;
	UPROPERTY(Transient)
	FSlgCircuitView Incoming;
	int32 LastRequestId = 0;
	int32 LocateRequest = -1;
	FString LocateWords;
};
