// 0.8: the logic console, client only; since 1.1 it is the "Advanced" tab of the Terminal window. It sends /logic command lines
// to the server through USatisfactoryLogicRemoteCallObject and shows the replies; nothing here runs on a server.

#pragma once

#include "CoreMinimal.h"

class USatisfactoryLogicRemoteCallObject;

namespace SlgWidgets
{
	class SSlgPage;
}

namespace SatisfactoryLogicPanel
{
	/** Opens the window on the console for the local player that owns Remote. */
	void Open(USatisfactoryLogicRemoteCallObject* Remote);

	/** Shows a reply from the server: bLive replies fill the live values box, the others the output box. */
	void ShowReply(const TArray<FString>& Lines, bool bLive);

	/** The console as a page of the window. */
	TSharedRef<SlgWidgets::SSlgPage> MakePage(USatisfactoryLogicRemoteCallObject* Remote);
}
