#include "SatisfactoryLogicRemoteCallObject.h"

#include "SatisfactoryLogic.h"
#include "SatisfactoryLogicPanel.h"
#include "SatisfactoryLogicSubsystem.h"
#include "Engine/World.h"
#include "FGPlayerController.h"
#include "Net/UnrealNetwork.h"

namespace
{
	constexpr int32 MaxRunsPerSecond = 8;
	constexpr int32 MaxReplyLines = 120;
	constexpr int32 MaxCommandLength = 1024;
}

void USatisfactoryLogicRemoteCallObject::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(USatisfactoryLogicRemoteCallObject, mForceNetField_USatisfactoryLogicRemoteCallObject);
}

bool USatisfactoryLogicRemoteCallObject::Server_Run_Validate(const FString& CommandLine, bool bLive)
{
	return CommandLine.Len() <= MaxCommandLength;
}

void USatisfactoryLogicRemoteCallObject::Server_Run_Implementation(const FString& CommandLine, bool bLive)
{
	UWorld* World = GetWorld();
	AFGPlayerController* Player = GetOwnerPlayerController();
	if (World == nullptr || Player == nullptr)
	{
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
	TArray<FString> Lines;
	ASatisfactoryLogicSubsystem* Logic = ASatisfactoryLogicSubsystem::Get(World);
	if (Logic == nullptr)
	{
		Lines.Add(TEXT("Satisfactory Logic is not running in this world (the server needs the mod too)."));
	}
	else
	{
		if (!bLive)
		{
			UE_LOG(LogSatisfactoryLogic, Display, TEXT("[SATLOGIC] event=PanelCommand args=%s"), *FString::Join(Args, TEXT(" ")));
		}
		Lines = Logic->ExecuteCommand(Args, Player);
	}
	if (Lines.Num() > MaxReplyLines)
	{
		Lines.SetNum(MaxReplyLines);
		Lines.Add(TEXT("... (cut)"));
	}
	Client_Reply(Lines, bLive);
}

void USatisfactoryLogicRemoteCallObject::Client_Reply_Implementation(const TArray<FString>& Lines, bool bLive)
{
	SatisfactoryLogicPanel::ShowReply(Lines, bLive);
}

void USatisfactoryLogicRemoteCallObject::Client_OpenPanel_Implementation()
{
	SatisfactoryLogicPanel::Open(this);
}
