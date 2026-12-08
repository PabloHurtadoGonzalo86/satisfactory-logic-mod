#include "SatisfactoryLogicChatCommand.h"

#include "SatisfactoryLogic.h"
#include "SatisfactoryLogicSubsystem.h"
#include "Command/CommandSender.h"
#include "Engine/World.h"
#include "FGPlayerController.h"

ASatisfactoryLogicChatCommand::ASatisfactoryLogicChatCommand()
{
	CommandName = TEXT("logic");
	Usage = NSLOCTEXT("SatisfactoryLogic", "ChatCommand.Usage", "/logic help");
	MinNumberOfArguments = 0;
	bOnlyUsableByPlayer = false;
}

EExecutionStatus ASatisfactoryLogicChatCommand::ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label)
{
	// SML's RunChatCommand removes the command name before the call, while its own help command reads Arguments[1];
	// dropping a leading copy of the label works with either layout.
	TArray<FString> Args = Arguments;
	if (Args.Num() > 0 && Args[0].Equals(Label, ESearchCase::IgnoreCase))
	{
		Args.RemoveAt(0);
	}

	UE_LOG(LogSatisfactoryLogic, Display, TEXT("[SATLOGIC] event=Command sender=%s args=%s"),
		Sender != nullptr ? *Sender->GetSenderName() : TEXT("none"), *FString::Join(Args, TEXT(" ")));

	ASatisfactoryLogicSubsystem* Logic = ASatisfactoryLogicSubsystem::Get(GetWorld());
	TArray<FString> Lines;
	if (Logic == nullptr)
	{
		Lines.Add(TEXT("Satisfactory Logic is not running in this world (the server needs the mod too)."));
	}
	else
	{
		// The controller lets the subsystem find the building the player is looking at; the server console has none.
		AFGPlayerController* Player = (Sender != nullptr && Sender->IsPlayerSender()) ? Sender->GetPlayer() : nullptr;
		if (Sender != nullptr && Sender->IsPlayerSender() && Player == nullptr)
		{
			// A player without a controller must not pass for the server console (which counts as an admin).
			Lines.Add(TEXT("Satisfactory Logic could not tell who you are; try again in a moment."));
		}
		else
		{
			Lines = Logic->ExecuteCommand(Args, Player);
		}
	}

	for (const FString& Line : Lines)
	{
		if (Sender != nullptr)
		{
			Sender->SendChatMessage(Line);
		}
		UE_LOG(LogSatisfactoryLogic, Display, TEXT("[SATLOGIC] reply=%s"), *Line);
	}
	return Logic != nullptr ? EExecutionStatus::COMPLETED : EExecutionStatus::UNCOMPLETED;
}
