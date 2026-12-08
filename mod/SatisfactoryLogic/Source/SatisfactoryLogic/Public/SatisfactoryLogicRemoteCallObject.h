// 0.8: the logic panel's link to the server. A remote call object (RCO) lives on each player controller, on the
// server and on the owning client, and carries RPCs both ways; SML registers it through the game instance module.

#pragma once

#include "CoreMinimal.h"
#include "FGRemoteCallObject.h"
#include "SatisfactoryLogicRemoteCallObject.generated.h"

UCLASS(NotBlueprintable)
class SATISFACTORYLOGIC_API USatisfactoryLogicRemoteCallObject : public UFGRemoteCallObject
{
	GENERATED_BODY()
public:
	/** Client to server: one /logic command line (with or without "/logic"). The reply comes back in Client_Reply. */
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_Run(const FString& CommandLine, bool bLive);

	/** Server to client: the lines a command produced; bLive marks the panel's own refresh of the live values. */
	UFUNCTION(Client, Reliable)
	void Client_Reply(const TArray<FString>& Lines, bool bLive);

	/** Server to client: open the logic panel (/logic ui). */
	UFUNCTION(Client, Reliable)
	void Client_OpenPanel();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	/** An RCO without at least one replicated property does not work; this one only has to exist (as in mod/SlgSpike). */
	UPROPERTY(Replicated)
	bool mForceNetField_USatisfactoryLogicRemoteCallObject = false;

	/** Server: a client may run a few commands a second, no more. */
	double WindowStartSeconds = -1.0;
	int32 RunsInWindow = 0;
};
