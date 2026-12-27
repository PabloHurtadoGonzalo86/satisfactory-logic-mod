// 1.1: words over the game itself, client only: the port at the crosshair, the next step of the cable tool, the server's
// answer to something done in the world, and a short label over the pieces nearby.

#pragma once

#include "CoreMinimal.h"
#include "SatisfactoryLogicTypes.h"

class AActor;

namespace SatisfactoryLogicHint
{
	/** From the module's start and end; nothing happens on a dedicated server. */
	void Startup();
	void Shutdown();

	/** One sentence under the crosshair for a few seconds. */
	void ShowResult(ESlgResult Result, int64 Detail);

	/** 1.2: marks a place for some seconds, with its distance; Thing is lit up when it is here. */
	void Mark(const FVector& Place, AActor* Thing, const FString& Words);
}
