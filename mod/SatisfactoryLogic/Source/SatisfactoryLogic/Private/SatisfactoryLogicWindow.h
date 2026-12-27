// 1.1: the windows of the mod. One frame (title, language, X, Esc) with one page inside: a piece, the list of parts, or
// the command console of 0.8. Only on the machine of the player; on a dedicated server every function does nothing.

#pragma once

#include "CoreMinimal.h"
#include "Templates/SharedPointer.h"

class AFGBuildable;
class AFGPlayerController;
class ASatisfactoryLogicGate;
class USatisfactoryLogicNet;
class USatisfactoryLogicRemoteCallObject;

namespace SlgWidgets
{
	class SSlgPage;
}

namespace SatisfactoryLogicUi
{
	void OpenPiece(ASatisfactoryLogicGate* Piece, AFGPlayerController* Controller);
	/** A part that has no building. */
	void OpenPart(int64 PartId, AFGPlayerController* Controller);
	/** 1.2.1: the name of a machine, whether a part uses it or not. */
	void OpenMachine(AFGBuildable* Machine, AFGPlayerController* Controller);
	void OpenTerminal(AFGPlayerController* Controller, bool bAdvanced = false);
	void Close();
	bool IsOpen();

	/** The placed piece of a part on this machine, or null. */
	ASatisfactoryLogicGate* FindLocalPiece(const UWorld* World, int64 PartId);

	// The pages, each in its own file.
	TSharedRef<SlgWidgets::SSlgPage> MakePiecePage(USatisfactoryLogicNet* Net, AFGPlayerController* Controller,
		ASatisfactoryLogicGate* Piece, int64 PartId);
	TSharedRef<SlgWidgets::SSlgPage> MakeNamePage(USatisfactoryLogicNet* Net, AFGBuildable* Machine);
	TSharedRef<SlgWidgets::SSlgPage> MakePartsPage(USatisfactoryLogicNet* Net, AFGPlayerController* Controller);
}
