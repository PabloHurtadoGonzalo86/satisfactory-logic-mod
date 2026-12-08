#include "SatisfactoryLogicRemoteCallObject.h"

#include "SatisfactoryLogic.h"
#include "SatisfactoryLogicPanel.h"
#include "SatisfactoryLogicSubsystem.h"
#include "Engine/World.h"
#include "FGPlayerController.h"
#include "FGPlayerState.h"
#include "SatisfactoryModLoader.h"
#include "TimerManager.h"
#include "Net/UnrealNetwork.h"

namespace
{
	constexpr int32 MaxRunsPerSecond = 8;
	constexpr int32 MaxReplyLines = 120;
	constexpr int32 MaxCommandLength = 1024;
	constexpr int32 MaxReplyChars = 30000;
}

void USatisfactoryLogicRemoteCallObject::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(USatisfactoryLogicRemoteCallObject, mForceNetField_USatisfactoryLogicRemoteCallObject);
}

bool USatisfactoryLogicRemoteCallObject::Server_Run_Validate(const FString& CommandLine, bool bLive)
{
	// Never false: a false here drops the player's connection. Long lines are refused in the implementation.
	return true;
}

void USatisfactoryLogicRemoteCallObject::Server_Run_Implementation(const FString& CommandLine, bool bLive)
{
	UWorld* World = GetWorld();
	AFGPlayerController* Player = GetOwnerPlayerController();
	if (World == nullptr || Player == nullptr)
	{
		return;
	}
	if (CommandLine.Len() > MaxCommandLength)
	{
		Client_Reply(TArray<FString>{FString(TEXT("Command too long."))}, false);
		return;
	}
	// The panel obeys SML's DisabledChatCommands like the chat does.
	if (FSatisfactoryModLoader::GetSMLConfiguration().DisabledChatCommands.Contains(TEXT("SatisfactoryLogic:logic")))
	{
		Client_Reply(TArray<FString>{FString(TEXT("This command has been disabled by server owner."))}, false);
		return;
	}
	const double Now = World->GetRealTimeSeconds();
	if (WindowStartSeconds < 0.0 || Now - WindowStartSeconds >= 1.0)
	{
		WindowStartSeconds = Now;
		RunsInWindow = 0;
	}
	if (++RunsInWindow > MaxRunsPerSecond)
	{
		if (!bLive)
		{
			Client_Reply(TArray<FString>{FString(TEXT("Too many commands at once; wait a second."))}, false);
		}
		return;
	}

	TArray<FString> Args;
	CommandLine.ParseIntoArrayWS(Args);
	if (Args.Num() > 0 && (Args[0].Equals(TEXT("/logic"), ESearchCase::IgnoreCase) || Args[0].Equals(TEXT("logic"), ESearchCase::IgnoreCase)))
	{
		Args.RemoveAt(0);
	}
	// Only the panel's own refresh ("values") is a quiet live poll; the client's bLive flag cannot hide anything else.
	const bool bPoll = bLive && Args.Num() == 1 && Args[0].Equals(TEXT("values"), ESearchCase::IgnoreCase);
	TArray<FString> Lines;
	ASatisfactoryLogicSubsystem* Logic = ASatisfactoryLogicSubsystem::Get(World);
	if (Logic == nullptr)
	{
		Lines.Add(TEXT("Satisfactory Logic is not running in this world (the server needs the mod too)."));
	}
	else
	{
		if (!bPoll)
		{
			const APlayerState* State = Player->GetPlayerState<APlayerState>();
			UE_LOG(LogSatisfactoryLogic, Display, TEXT("[SATLOGIC] event=PanelCommand player=%s args=%s"),
				State != nullptr ? *State->GetPlayerName() : TEXT("?"), *FString::Join(Args, TEXT(" ")));
		}
		Lines = Logic->ExecuteCommand(Args, Player);
	}
	int32 Chars = 0;
	for (int32 Index = 0; Index < Lines.Num(); ++Index)
	{
		Chars += Lines[Index].Len() + 1;
		if (Index >= MaxReplyLines || Chars > MaxReplyChars)
		{
			Lines.SetNum(Index);
			Lines.Add(TEXT("... (cut)"));
			break;
		}
	}
	Client_Reply(Lines, bPoll);
}

void USatisfactoryLogicRemoteCallObject::Client_Reply_Implementation(const TArray<FString>& Lines, bool bLive)
{
	SatisfactoryLogicPanel::ShowReply(Lines, bLive);
}

void USatisfactoryLogicRemoteCallObject::Client_OpenPanel_Implementation()
{
	// One tick later: in single player the chat box closes right after this and would take the input mode back.
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]() { SatisfactoryLogicPanel::Open(this); }));
	}
}
