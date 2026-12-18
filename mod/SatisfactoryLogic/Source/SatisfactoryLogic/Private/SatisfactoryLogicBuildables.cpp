#include "SatisfactoryLogicBuildables.h"

#include "SatisfactoryLogicPanel.h"
#include "SatisfactoryLogicRemoteCallObject.h"
#include "SatisfactoryLogicSubsystem.h"
#include "Net/UnrealNetwork.h"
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

	// 0.9.1: the light control panel, for the gates that remember.
	const TCHAR* const VanillaPanelMeshPath =
		TEXT("/Game/FactoryGame/Buildable/Factory/LightsControlPanel/Mesh/SM_LightControlPanel_01.SM_LightControlPanel_01");

	/** A mesh is looked up once per path: the engine runs the constructor for every placed building, not only the first. */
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

	/** Opens the logic panel on the screen of the player who pressed use (their own machine only). */
	void OpenPanelFor(AActor* Context, AFGCharacterPlayer* byCharacter)
	{
		// The game calls OnUse on the server and on the client; the panel is a screen, so only the player's own machine acts.
		if (byCharacter == nullptr || !byCharacter->IsLocallyControlled() || IsRunningDedicatedServer())
		{
			return;
		}
		AFGPlayerController* Controller = Cast<AFGPlayerController>(byCharacter->GetController());
		USatisfactoryLogicRemoteCallObject* Remote = Controller != nullptr
			? Controller->GetRemoteCallObjectOfClass<USatisfactoryLogicRemoteCallObject>() : nullptr;
		UWorld* World = Context != nullptr ? Context->GetWorld() : nullptr;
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

	/** Ingredients of every gate: two pieces of Iron Ore. */
	void AddGateIngredients(TArray<FItemAmount>& Ingredients)
	{
		if (UClass* IronOre = LoadClass<UFGItemDescriptor>(nullptr, VanillaIronOrePath))
		{
			Ingredients.Add(FItemAmount(IronOre, 2));
		}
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
	if (UStaticMesh* VanillaMesh = GetVanillaMesh(VanillaMeshPath))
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
	OpenPanelFor(this, byCharacter);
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

// ---------------------------------------------------------------------------------------------------------------------
// 0.9.1: logic gate buildings
// ---------------------------------------------------------------------------------------------------------------------

ASatisfactoryLogicGate::ASatisfactoryLogicGate()
{
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	RootComponent = Mesh;
	Mesh->SetMobility(EComponentMobility::Static);
	mHologramClass = AFGFactoryHologram::StaticClass();
}

void ASatisfactoryLogicGate::ConfigureGate(const TCHAR* Title, const TCHAR* Description, const TCHAR* InAddLine, const TCHAR* MeshPath)
{
	AddLine = InAddLine;
	mDisplayName = FText::FromString(Title);
	mDescription = FText::FromString(Description);
	if (UStaticMesh* GateMesh = GetVanillaMesh(MeshPath))
	{
		Mesh->SetStaticMesh(GateMesh);
	}
}

void ASatisfactoryLogicGate::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ASatisfactoryLogicGate, PartId);
}

void ASatisfactoryLogicGate::BeginPlay()
{
	Super::BeginPlay();
	// A saved gate already has its part (the core restores it); only a newly placed one makes a part.
	if (HasAuthority() && PartId == 0 && !AddLine.IsEmpty())
	{
		CreatePart();
	}
}

void ASatisfactoryLogicGate::CreatePart()
{
	ASatisfactoryLogicSubsystem* Subsystem = ASatisfactoryLogicSubsystem::Get(GetWorld());
	if (Subsystem != nullptr)
	{
		TArray<FString> Args;
		Args.Add(TEXT("add"));
		TArray<FString> Words;
		AddLine.ParseIntoArrayWS(Words);
		Args.Append(Words);
		// The server console path of ExecuteCommand: no player, so the part belongs to "(server)".
		for (const FString& Line : Subsystem->ExecuteCommand(Args, nullptr))
		{
			int32 Hash = INDEX_NONE;
			if (Line.FindChar(TEXT('#'), Hash))
			{
				PartId = FCString::Atoi(*Line.Mid(Hash + 1));
				break;
			}
		}
	}
	if (PartId == 0 && ++CreateAttempts < 30)
	{
		// The core may not be running yet right after a world starts: try again in a second.
		GetWorldTimerManager().SetTimer(RetryTimer, this, &ASatisfactoryLogicGate::CreatePart, 1.0f, false);
	}
}

void ASatisfactoryLogicGate::Dismantle_Implementation()
{
	if (HasAuthority() && PartId > 0)
	{
		if (ASatisfactoryLogicSubsystem* Subsystem = ASatisfactoryLogicSubsystem::Get(GetWorld()))
		{
			TArray<FString> Args;
			Args.Add(TEXT("remove"));
			Args.Add(FString::Printf(TEXT("#%d"), PartId));
			Subsystem->ExecuteCommand(Args, nullptr);
		}
		PartId = 0;
	}
	Super::Dismantle_Implementation();
}

void ASatisfactoryLogicGate::UpdateUseState_Implementation(AFGCharacterPlayer* byCharacter, const FVector& atLocation,
	UPrimitiveComponent* componentHit, FUseState& out_useState)
{
	out_useState.SetUseState(UFGUseState_Valid::StaticClass());
}

bool ASatisfactoryLogicGate::IsUseable_Implementation() const
{
	return true;
}

FText ASatisfactoryLogicGate::GetLookAtDecription_Implementation(AFGCharacterPlayer* byCharacter, const FUseState& state) const
{
	return FText::FromString(FString::Printf(TEXT("%s #%d - open the logic panel"), *mDisplayName.ToString(), PartId));
}

void ASatisfactoryLogicGate::OnUse_Implementation(AFGCharacterPlayer* byCharacter, const FUseState& state)
{
	OpenPanelFor(this, byCharacter);
}

ASatisfactoryLogicGateAnd::ASatisfactoryLogicGateAnd()
{
	ConfigureGate(TEXT("AND Gate"), TEXT("Output is 15 when both inputs are on (a signal above 0), else 0."), TEXT("and 2"), VanillaMeshPath);
}

USatisfactoryLogicDescGateAnd::USatisfactoryLogicDescGateAnd()
{
	mBuildableClass = ASatisfactoryLogicGateAnd::StaticClass();
	mCategory = USatisfactoryLogicBuildCategory::StaticClass();
	mSubCategories.Add(USatisfactoryLogicBuildSubCategory::StaticClass());
	mMenuPriority = 2.0f;
}

USatisfactoryLogicRecipeGateAnd::USatisfactoryLogicRecipeGateAnd()
{
	AddGateIngredients(mIngredients);
	mProduct.Add(FItemAmount(USatisfactoryLogicDescGateAnd::StaticClass(), 1));
	mManufactoringDuration = 1.0f;
	mProducedIn.Add(TSoftClassPtr<UObject>(FSoftObjectPath(VanillaBuildGunPath)));
}

ASatisfactoryLogicGateOr::ASatisfactoryLogicGateOr()
{
	ConfigureGate(TEXT("OR Gate"), TEXT("Output is 15 when either input is on, else 0."), TEXT("or 2"), VanillaMeshPath);
}

USatisfactoryLogicDescGateOr::USatisfactoryLogicDescGateOr()
{
	mBuildableClass = ASatisfactoryLogicGateOr::StaticClass();
	mCategory = USatisfactoryLogicBuildCategory::StaticClass();
	mSubCategories.Add(USatisfactoryLogicBuildSubCategory::StaticClass());
	mMenuPriority = 3.0f;
}

USatisfactoryLogicRecipeGateOr::USatisfactoryLogicRecipeGateOr()
{
	AddGateIngredients(mIngredients);
	mProduct.Add(FItemAmount(USatisfactoryLogicDescGateOr::StaticClass(), 1));
	mManufactoringDuration = 1.0f;
	mProducedIn.Add(TSoftClassPtr<UObject>(FSoftObjectPath(VanillaBuildGunPath)));
}

ASatisfactoryLogicGateNot::ASatisfactoryLogicGateNot()
{
	ConfigureGate(TEXT("NOT Gate"), TEXT("Output is 15 when the input is off, 0 when it is on."), TEXT("not"), VanillaMeshPath);
}

USatisfactoryLogicDescGateNot::USatisfactoryLogicDescGateNot()
{
	mBuildableClass = ASatisfactoryLogicGateNot::StaticClass();
	mCategory = USatisfactoryLogicBuildCategory::StaticClass();
	mSubCategories.Add(USatisfactoryLogicBuildSubCategory::StaticClass());
	mMenuPriority = 4.0f;
}

USatisfactoryLogicRecipeGateNot::USatisfactoryLogicRecipeGateNot()
{
	AddGateIngredients(mIngredients);
	mProduct.Add(FItemAmount(USatisfactoryLogicDescGateNot::StaticClass(), 1));
	mManufactoringDuration = 1.0f;
	mProducedIn.Add(TSoftClassPtr<UObject>(FSoftObjectPath(VanillaBuildGunPath)));
}

ASatisfactoryLogicGateXor::ASatisfactoryLogicGateXor()
{
	ConfigureGate(TEXT("XOR Gate"), TEXT("Output is 15 when exactly one input is on, else 0."), TEXT("xor 2"), VanillaMeshPath);
}

USatisfactoryLogicDescGateXor::USatisfactoryLogicDescGateXor()
{
	mBuildableClass = ASatisfactoryLogicGateXor::StaticClass();
	mCategory = USatisfactoryLogicBuildCategory::StaticClass();
	mSubCategories.Add(USatisfactoryLogicBuildSubCategory::StaticClass());
	mMenuPriority = 5.0f;
}

USatisfactoryLogicRecipeGateXor::USatisfactoryLogicRecipeGateXor()
{
	AddGateIngredients(mIngredients);
	mProduct.Add(FItemAmount(USatisfactoryLogicDescGateXor::StaticClass(), 1));
	mManufactoringDuration = 1.0f;
	mProducedIn.Add(TSoftClassPtr<UObject>(FSoftObjectPath(VanillaBuildGunPath)));
}

ASatisfactoryLogicGateNand::ASatisfactoryLogicGateNand()
{
	ConfigureGate(TEXT("NAND Gate"), TEXT("Output is 0 only when both inputs are on."), TEXT("nand 2"), VanillaMeshPath);
}

USatisfactoryLogicDescGateNand::USatisfactoryLogicDescGateNand()
{
	mBuildableClass = ASatisfactoryLogicGateNand::StaticClass();
	mCategory = USatisfactoryLogicBuildCategory::StaticClass();
	mSubCategories.Add(USatisfactoryLogicBuildSubCategory::StaticClass());
	mMenuPriority = 6.0f;
}

USatisfactoryLogicRecipeGateNand::USatisfactoryLogicRecipeGateNand()
{
	AddGateIngredients(mIngredients);
	mProduct.Add(FItemAmount(USatisfactoryLogicDescGateNand::StaticClass(), 1));
	mManufactoringDuration = 1.0f;
	mProducedIn.Add(TSoftClassPtr<UObject>(FSoftObjectPath(VanillaBuildGunPath)));
}

ASatisfactoryLogicGateNor::ASatisfactoryLogicGateNor()
{
	ConfigureGate(TEXT("NOR Gate"), TEXT("Output is 15 only when both inputs are off."), TEXT("nor 2"), VanillaMeshPath);
}

USatisfactoryLogicDescGateNor::USatisfactoryLogicDescGateNor()
{
	mBuildableClass = ASatisfactoryLogicGateNor::StaticClass();
	mCategory = USatisfactoryLogicBuildCategory::StaticClass();
	mSubCategories.Add(USatisfactoryLogicBuildSubCategory::StaticClass());
	mMenuPriority = 7.0f;
}

USatisfactoryLogicRecipeGateNor::USatisfactoryLogicRecipeGateNor()
{
	AddGateIngredients(mIngredients);
	mProduct.Add(FItemAmount(USatisfactoryLogicDescGateNor::StaticClass(), 1));
	mManufactoringDuration = 1.0f;
	mProducedIn.Add(TSoftClassPtr<UObject>(FSoftObjectPath(VanillaBuildGunPath)));
}

ASatisfactoryLogicGateLatch::ASatisfactoryLogicGateLatch()
{
	ConfigureGate(TEXT("Logic Latch"), TEXT("Remembers: set turns the output on, reset turns it off."), TEXT("latch"), VanillaPanelMeshPath);
}

USatisfactoryLogicDescGateLatch::USatisfactoryLogicDescGateLatch()
{
	mBuildableClass = ASatisfactoryLogicGateLatch::StaticClass();
	mCategory = USatisfactoryLogicBuildCategory::StaticClass();
	mSubCategories.Add(USatisfactoryLogicBuildSubCategory::StaticClass());
	mMenuPriority = 8.0f;
}

USatisfactoryLogicRecipeGateLatch::USatisfactoryLogicRecipeGateLatch()
{
	AddGateIngredients(mIngredients);
	mProduct.Add(FItemAmount(USatisfactoryLogicDescGateLatch::StaticClass(), 1));
	mManufactoringDuration = 1.0f;
	mProducedIn.Add(TSoftClassPtr<UObject>(FSoftObjectPath(VanillaBuildGunPath)));
}

ASatisfactoryLogicGateToggle::ASatisfactoryLogicGateToggle()
{
	ConfigureGate(TEXT("Logic Toggle"), TEXT("Flips its output on every rising edge of the input."), TEXT("toggle"), VanillaPanelMeshPath);
}

USatisfactoryLogicDescGateToggle::USatisfactoryLogicDescGateToggle()
{
	mBuildableClass = ASatisfactoryLogicGateToggle::StaticClass();
	mCategory = USatisfactoryLogicBuildCategory::StaticClass();
	mSubCategories.Add(USatisfactoryLogicBuildSubCategory::StaticClass());
	mMenuPriority = 9.0f;
}

USatisfactoryLogicRecipeGateToggle::USatisfactoryLogicRecipeGateToggle()
{
	AddGateIngredients(mIngredients);
	mProduct.Add(FItemAmount(USatisfactoryLogicDescGateToggle::StaticClass(), 1));
	mManufactoringDuration = 1.0f;
	mProducedIn.Add(TSoftClassPtr<UObject>(FSoftObjectPath(VanillaBuildGunPath)));
}

