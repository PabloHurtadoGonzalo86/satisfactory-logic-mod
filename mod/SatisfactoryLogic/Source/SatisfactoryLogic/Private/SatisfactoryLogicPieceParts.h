// Shared by the .cpp files of the placed buildings: vanilla assets by path, the port table and the build recipe.

#pragma once

#include "CoreMinimal.h"
#include "ItemAmount.h"
#include "SatisfactoryLogicTypes.h"

class AFGCharacterPlayer;
class AFGPlayerController;
class UStaticMesh;

namespace SlgPieceParts
{
	// Paths of vanilla assets, read from the game's own container index (FactoryGame-LinuxServer.utoc, CL 523335).
	// The mod never copies them: it only asks the game for them by name.
	inline const TCHAR* const VanillaMeshPath =
		TEXT("/Game/FactoryGame/Buildable/Factory/SmartPowerSwitch/Mesh/SM_SmartPowerSwitch_01.SM_SmartPowerSwitch_01");
	/** 0.9.1: the light control panel, for the gates that remember. */
	inline const TCHAR* const VanillaPanelMeshPath =
		TEXT("/Game/FactoryGame/Buildable/Factory/LightsControlPanel/Mesh/SM_LightControlPanel_01.SM_LightControlPanel_01");
	inline const TCHAR* const VanillaIronOrePath =
		TEXT("/Game/FactoryGame/Resource/RawResources/OreIron/Desc_OreIron.Desc_OreIron_C");
	inline const TCHAR* const VanillaBuildGunPath =
		TEXT("/Game/FactoryGame/Equipment/BuildGun/BP_BuildGun.BP_BuildGun_C");
	/** Engine shapes, 100 cm across, all three in the game's own container. */
	inline const TCHAR* const CubeMeshPath = TEXT("/Engine/BasicShapes/Cube.Cube");
	inline const TCHAR* const SphereMeshPath = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	inline const TCHAR* const CylinderMeshPath = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");

	/** slg::kOut, repeated so that the files of the buildings need nothing of the core; checked in the subsystem. */
	inline constexpr uint8 OutPin = 0xFF;

	inline constexpr double PortMarkerScale = 0.16;
	inline constexpr double LampScale = 0.22;
	inline const FVector LampLocation(0.0, 0.0, 150.0);

	/** A mesh is looked up once per path: the engine runs the constructor for every placed building, not only the first. */
	UStaticMesh* GetVanillaMesh(const TCHAR* Path);

	/** Inputs on one side, the output on the other; the same table on the client and the server. */
	TConstArrayView<FSlgPortDef> PortsOf(ESlgPieceKind Kind);

	/** Iron Ore, as everything this mod adds. */
	void AddIronOre(TArray<FItemAmount>& Ingredients, int32 Amount);
	/** Ingredients of every logic piece: two pieces of Iron Ore. */
	void AddGateIngredients(TArray<FItemAmount>& Ingredients);

	/** The controller of a character when this machine plays it; null everywhere else, and always on a dedicated server. */
	AFGPlayerController* LocalControllerOf(AFGCharacterPlayer* Character);
}
