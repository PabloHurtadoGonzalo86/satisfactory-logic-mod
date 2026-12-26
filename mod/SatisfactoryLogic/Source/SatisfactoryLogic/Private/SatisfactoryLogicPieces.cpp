#include "SatisfactoryLogicPieces.h"

#include "SatisfactoryLogicPieceParts.h"
#include "SatisfactoryLogicSubsystem.h"
#include "SatisfactoryLogicText.h"
#include "Engine/StaticMesh.h"
#include "FGCharacterPlayer.h"
#include "FGPlayerController.h"
#include "Resources/FGItemDescriptor.h"
#include "UObject/SoftObjectPath.h"
#include "UObject/StrongObjectPtr.h"

namespace SlgPieceParts
{
	UStaticMesh* GetVanillaMesh(const TCHAR* Path)
	{
		static TMap<FString, TStrongObjectPtr<UStaticMesh>> Cache;
		TStrongObjectPtr<UStaticMesh>& Slot = Cache.FindOrAdd(Path);
		if (!Slot.IsValid())
		{
			Slot.Reset(LoadObject<UStaticMesh>(nullptr, Path));
		}
		return Slot.Get();
	}

	TConstArrayView<FSlgPortDef> PortsOf(ESlgPieceKind Kind)
	{
		const auto Port = [](bool bOutput, uint8 Pin, double Y, double Z, ESlgText Label)
		{
			FSlgPortDef Def;
			Def.bOutput = bOutput;
			Def.Pin = Pin;
			Def.LocalPos = FVector(0.0, Y, Z);
			Def.LabelId = static_cast<uint16>(Label);
			return Def;
		};
		constexpr double InY = -55.0;
		constexpr double OutY = 55.0;
		static const TArray<FSlgPortDef> TwoInputs = {
			Port(false, 0, InY, 90.0, ESlgText::PortInput1),
			Port(false, 1, InY, 40.0, ESlgText::PortInput2),
			Port(true, OutPin, OutY, 65.0, ESlgText::PortOutput),
		};
		static const TArray<FSlgPortDef> OneInput = {
			Port(false, 0, InY, 65.0, ESlgText::PortInput),
			Port(true, OutPin, OutY, 65.0, ESlgText::PortOutput),
		};
		static const TArray<FSlgPortDef> LatchPorts = {
			Port(false, 0, InY, 90.0, ESlgText::PortTurnOn),
			Port(false, 1, InY, 40.0, ESlgText::PortTurnOff),
			Port(true, OutPin, OutY, 65.0, ESlgText::PortOutput),
		};
		static const TArray<FSlgPortDef> OnlyOutput = { Port(true, OutPin, OutY, 65.0, ESlgText::PortOutput) };
		static const TArray<FSlgPortDef> OnlyInput = { Port(false, 0, InY, 65.0, ESlgText::PortInput) };
		switch (Kind)
		{
		case ESlgPieceKind::And:
		case ESlgPieceKind::Or:
		case ESlgPieceKind::Xor:
		case ESlgPieceKind::Nand:
		case ESlgPieceKind::Nor:
			return TwoInputs;
		case ESlgPieceKind::Not:
		case ESlgPieceKind::Toggle:
			return OneInput;
		case ESlgPieceKind::Latch:
			return LatchPorts;
		case ESlgPieceKind::Sensor:
		case ESlgPieceKind::Lever:
			return OnlyOutput;
		case ESlgPieceKind::Output:
			return OnlyInput;
		case ESlgPieceKind::None:
			break;
		}
		return TConstArrayView<FSlgPortDef>();
	}

	void AddIronOre(TArray<FItemAmount>& Ingredients, int32 Amount)
	{
		if (UClass* IronOre = LoadClass<UFGItemDescriptor>(nullptr, VanillaIronOrePath))
		{
			Ingredients.Add(FItemAmount(IronOre, Amount));
		}
	}

	void AddGateIngredients(TArray<FItemAmount>& Ingredients)
	{
		AddIronOre(Ingredients, 2);
	}

	AFGPlayerController* LocalControllerOf(AFGCharacterPlayer* Character)
	{
		if (Character == nullptr || !Character->IsLocallyControlled() || IsRunningDedicatedServer())
		{
			return nullptr;
		}
		return Cast<AFGPlayerController>(Character->GetController());
	}
}

using namespace SlgPieceParts;

ASatisfactoryLogicSensor::ASatisfactoryLogicSensor()
{
	ConfigureGate(TEXT("Sensor"),
		TEXT("Reads a machine: ON while what you choose is true (for example, 80 items or more). Place it on the machine. | Lee una máquina: ON mientras se cumple lo que elijas (por ejemplo, 80 objetos o más). Colócalo sobre la máquina."),
		ESlgPieceKind::Sensor, VanillaMeshPath);
}

USatisfactoryLogicDescSensor::USatisfactoryLogicDescSensor()
{
	mBuildableClass = ASatisfactoryLogicSensor::StaticClass();
	mCategory = USatisfactoryLogicBuildCategory::StaticClass();
	mSubCategories.Add(USatisfactoryLogicBuildSubCategory::StaticClass());
	mMenuPriority = 10.0f;
}

USatisfactoryLogicRecipeSensor::USatisfactoryLogicRecipeSensor()
{
	AddGateIngredients(mIngredients);
	mProduct.Add(FItemAmount(USatisfactoryLogicDescSensor::StaticClass(), 1));
	mManufactoringDuration = 1.0f;
	mProducedIn.Add(TSoftClassPtr<UObject>(FSoftObjectPath(VanillaBuildGunPath)));
}

ASatisfactoryLogicOutput::ASatisfactoryLogicOutput()
{
	ConfigureGate(TEXT("Salida / Output"),
		TEXT("Controls a machine: a splitter, a power switch, a light, a door... Place it on the machine. | Controla una máquina: un divisor, un interruptor de energía, una luz, una puerta... Colócala sobre la máquina."),
		ESlgPieceKind::Output, VanillaMeshPath);
}

USatisfactoryLogicDescOutput::USatisfactoryLogicDescOutput()
{
	mBuildableClass = ASatisfactoryLogicOutput::StaticClass();
	mCategory = USatisfactoryLogicBuildCategory::StaticClass();
	mSubCategories.Add(USatisfactoryLogicBuildSubCategory::StaticClass());
	mMenuPriority = 11.0f;
}

USatisfactoryLogicRecipeOutput::USatisfactoryLogicRecipeOutput()
{
	AddGateIngredients(mIngredients);
	mProduct.Add(FItemAmount(USatisfactoryLogicDescOutput::StaticClass(), 1));
	mManufactoringDuration = 1.0f;
	mProducedIn.Add(TSoftClassPtr<UObject>(FSoftObjectPath(VanillaBuildGunPath)));
}

ASatisfactoryLogicLever::ASatisfactoryLogicLever()
{
	ConfigureGate(TEXT("Palanca / Lever"),
		TEXT("Press the use key to turn it ON or OFF by hand. | Pulsa la tecla de usar para ponerla en ON u OFF a mano."),
		ESlgPieceKind::Lever, VanillaPanelMeshPath);
}

void ASatisfactoryLogicLever::OnUse_Implementation(AFGCharacterPlayer* byCharacter, const FUseState& state)
{
	// The game calls this on the player's machine and on the server; only the server flips it, once.
	AFGPlayerController* Controller = byCharacter != nullptr ? Cast<AFGPlayerController>(byCharacter->GetController()) : nullptr;
	if (!HasAuthority() || Controller == nullptr)
	{
		return;
	}
	if (ASatisfactoryLogicSubsystem* Subsystem = ASatisfactoryLogicSubsystem::Get(GetWorld()))
	{
		Subsystem->FlipLever(this, Controller);
	}
}

USatisfactoryLogicDescLever::USatisfactoryLogicDescLever()
{
	mBuildableClass = ASatisfactoryLogicLever::StaticClass();
	mCategory = USatisfactoryLogicBuildCategory::StaticClass();
	mSubCategories.Add(USatisfactoryLogicBuildSubCategory::StaticClass());
	mMenuPriority = 12.0f;
}

USatisfactoryLogicRecipeLever::USatisfactoryLogicRecipeLever()
{
	AddGateIngredients(mIngredients);
	mProduct.Add(FItemAmount(USatisfactoryLogicDescLever::StaticClass(), 1));
	mManufactoringDuration = 1.0f;
	mProducedIn.Add(TSoftClassPtr<UObject>(FSoftObjectPath(VanillaBuildGunPath)));
}
