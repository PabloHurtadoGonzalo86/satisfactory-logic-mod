// "/logic": the control surface of Satisfactory Logic 0.1. SML runs chat commands on the server (the client sends the
// line through SML's own remote call object), so the command reaches the server subsystem directly.

#pragma once

#include "CoreMinimal.h"
#include "Command/ChatCommandInstance.h"
#include "SatisfactoryLogicChatCommand.generated.h"

UCLASS()
class SATISFACTORYLOGIC_API ASatisfactoryLogicChatCommand : public AChatCommandInstance
{
	GENERATED_BODY()
public:
	ASatisfactoryLogicChatCommand();

	virtual EExecutionStatus ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label) override;
};
