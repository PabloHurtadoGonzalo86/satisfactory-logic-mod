// 0.8: the logic panel, a plain Slate window on the player's own screen (client only). It sends /logic command lines
// to the server through USatisfactoryLogicRemoteCallObject and shows the replies; nothing here runs on a server.

#pragma once

#include "CoreMinimal.h"

class USatisfactoryLogicRemoteCallObject;

namespace SatisfactoryLogicPanel
{
	/** Opens the panel for the local player that owns Remote, or focuses it when it is already open. */
	void Open(USatisfactoryLogicRemoteCallObject* Remote);

	/** Shows a reply from the server: bLive replies fill the live values box, the others the output box. */
	void ShowReply(const TArray<FString>& Lines, bool bLive);

	/** Closes the panel and gives the keyboard and mouse back to the game. */
	void Close();
}
