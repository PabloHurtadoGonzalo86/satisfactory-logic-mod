#include "SatisfactoryLogicBuildables.h"

#include "SatisfactoryLogicPanel.h"
#include "SatisfactoryLogicRemoteCallObject.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "FGCharacterPlayer.h"
#include "FGPlayerController.h"
#include "FGUseableInterface.h"
#include "Hologram/FGFactoryHologram.h"
#include "Internationalization/Text.h"
#include "TimerManager.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/SoftObjectPath.h"

namespace
{
	// Paths of vanilla assets, read from the game's own container index (FactoryGame-LinuxServer.utoc, CL 523335).
	// The mod never copies them: it only asks the game for them by name.
	const TCHAR* const VanillaMeshPath =
		TEXT("/Game/FactoryGame/Buildable/Factory/SmartPowerSwitch/Mesh/SM_SmartPowerSwitch_01.SM_SmartPowerSwitch_01");
	const TCHAR* const VanillaIronOrePath =
		TEXT("/Game/FactoryGame/Resource/RawResources/OreIron/Desc_OreIron.Desc_OreIron_C");
	const TCHAR* const VanillaBuildGunPath =
		TEXT("/Game/FactoryGame/Equipment/BuildGun/BP_BuildGun.BP_BuildGun_C");

	/** The mesh is looked up once: the engine runs this constructor for every placed building, not only the first. */
	UStaticMesh* GetVanillaMesh()
	{
		static TStrongObjectPtr<UStaticMesh> Cached;
		if (!Cached.IsValid())
		{
			Cached.Reset(LoadObject<UStaticMesh>(nullptr, VanillaMeshPath));
		}
		return Cached.Get();
	}
}

USatisfactoryLogicBuildCategory::USatisfactoryLogicBuildCategory()
{
	mDisplayName = FText::FromString(TEXT("Logic"));
	mMenuPriority = 90.0f;
}

USatisfactoryLogicBuildSubCategory::USatisfactoryLogicBuildSubCategory()
{
	mDisplayName = FText::FromString(TEXT("Logic"));
	mMenuPriority = 1.0f;
}

ASatisfactoryLogicTerminal::ASatisfactoryLogicTerminal()
{
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	RootComponent = Mesh;
	Mesh->SetMobility(EComponentMobility::Static);
	if (UStaticMesh* VanillaMesh = GetVanillaMesh())
	{
		Mesh->SetStaticMesh(VanillaMesh);
	}

	// A build gun without a hologram class crashes on selection, so the stock factory hologram is set here.
	mHologramClass = AFGFactoryHologram::StaticClass();
	mDisplayName = FText::FromString(TEXT("Logic Terminal"));
	mDescription = FText::FromString(TEXT("Press the use key on it to open the logic panel: build, wire and watch logic circuits with no chat."));
}

void ASatisfactoryLogicTerminal::UpdateUseState_Implementation(AFGCharacterPlayer* byCharacter, const FVector& atLocation,
	UPrimitiveComponent* componentHit, FUseState& out_useState)
{
	out_useState.SetUseState(UFGUseState_Valid::StaticClass());
}

bool ASatisfactoryLogicTerminal::IsUseable_Implementation() const
{
	return true;
}

FText ASatisfactoryLogicTerminal::GetLookAtDecription_Implementation(AFGCharacterPlayer* byCharacter, const FUseState& state) const
{
	return FText::FromString(TEXT("Open the logic panel"));
}

void ASatisfactoryLogicTerminal::OnUse_Implementation(AFGCharacterPlayer* byCharacter, const FUseState& state)
{
	// The game calls this on the server and on the client; the panel is a screen, so only the player's own machine acts.
	if (byCharacter == nullptr || !byCharacter->IsLocallyControlled() || IsRunningDedicatedServer())
	{
		return;
	}
	AFGPlayerController* Controller = Cast<AFGPlayerController>(byCharacter->GetController());
	USatisfactoryLogicRemoteCallObject* Remote = Controller != nullptr
		? Controller->GetRemoteCallObjectOfClass<USatisfactoryLogicRemoteCallObject>() : nullptr;
	UWorld* World = GetWorld();
	if (Remote == nullptr || World == nullptr)
	{
		return;
	}
	// One tick later, as Client_OpenPanel does: the use key press must be over before the panel takes the input mode.
	World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(Remote, [Remote]()
	{
		SatisfactoryLogicPanel::Open(Remote);
	}));
}

USatisfactoryLogicDescTerminal::USatisfactoryLogicDescTerminal()
{
	mBuildableClass = ASatisfactoryLogicTerminal::StaticClass();
	mCategory = USatisfactoryLogicBuildCategory::StaticClass();
	mSubCategories.Add(USatisfactoryLogicBuildSubCategory::StaticClass());
	mMenuPriority = 1.0f;
}

USatisfactoryLogicRecipeTerminal::USatisfactoryLogicRecipeTerminal()
{
	if (UClass* IronOre = LoadClass<UFGItemDescriptor>(nullptr, VanillaIronOrePath))
	{
		mIngredients.Add(FItemAmount(IronOre, 5));
	}
	mProduct.Add(FItemAmount(USatisfactoryLogicDescTerminal::StaticClass(), 1));
	mManufactoringDuration = 1.0f;
	mProducedIn.Add(TSoftClassPtr<UObject>(FSoftObjectPath(VanillaBuildGunPath)));
}
