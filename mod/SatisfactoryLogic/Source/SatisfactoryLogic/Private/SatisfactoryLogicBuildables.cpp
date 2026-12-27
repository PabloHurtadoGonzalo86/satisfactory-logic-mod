#include "SatisfactoryLogicBuildables.h"

#include "SatisfactoryLogicCable.h"
#include "SatisfactoryLogicPieceHologram.h"
#include "SatisfactoryLogicPieceParts.h"
#include "SatisfactoryLogicSubsystem.h"
#include "SatisfactoryLogicText.h"
#include "SatisfactoryLogicWindow.h"
#include "Net/UnrealNetwork.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "FactoryGame.h"
#include "FGCharacterPlayer.h"
#include "FGPlayerController.h"
#include "FGUseableInterface.h"
#include "Hologram/FGFactoryHologram.h"
#include "Internationalization/Text.h"
#include "TimerManager.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/SoftObjectPath.h"

using namespace SlgPieceParts;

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
	mDisplayName = FText::FromString(TEXT("Terminal lógico / Logic Terminal"));
	mDescription = FText::FromString(TEXT("Press the use key: every part of the circuit with its live state. | Pulsa la tecla de usar: todas las piezas del circuito y su estado."));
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
	return SlgText::Get(ESlgText::LookTerminal);
}

void ASatisfactoryLogicTerminal::OnUse_Implementation(AFGCharacterPlayer* byCharacter, const FUseState& state)
{
	// The game calls OnUse on the server and on the client; a window belongs to the player's own machine only.
	if (AFGPlayerController* Controller = LocalControllerOf(byCharacter))
	{
		SatisfactoryLogicUi::OpenTerminal(Controller);
	}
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
	// A build gun without a hologram class crashes on selection, so it is always set here.
	mHologramClass = ASatisfactoryLogicPieceHologram::StaticClass();
	// Vanilla buildings sleep on the network until something wakes them; a piece changes on its own at any time.
	NetDormancy = ENetDormancy::DORM_Awake;
	mToggleDormancyOnInteraction = false;
}

void ASatisfactoryLogicGate::ConfigureGate(const TCHAR* Title, const TCHAR* Description, ESlgPieceKind InKind, const TCHAR* MeshPath)
{
	Kind = InKind;
	mDisplayName = FText::FromString(Title);
	mDescription = FText::FromString(Description);
	if (UStaticMesh* GateMesh = GetVanillaMesh(MeshPath))
	{
		Mesh->SetStaticMesh(GateMesh);
	}

	// Movable although the body is static: their visibility changes, and a hologram copies them.
	int32 Index = 0;
	for (const FSlgPortDef& Port : PortsOf(Kind))
	{
		UStaticMeshComponent* Marker = CreateDefaultSubobject<UStaticMeshComponent>(
			FName(*FString::Printf(TEXT("PortMarker%d"), Index)));
		Marker->SetupAttachment(Mesh);
		Marker->SetMobility(EComponentMobility::Movable);
		Marker->SetStaticMesh(GetVanillaMesh(Port.bOutput ? SphereMeshPath : CubeMeshPath));
		Marker->SetRelativeLocation(Port.LocalPos);
		Marker->SetRelativeScale3D(FVector(PortMarkerScale));
		Marker->SetCollisionProfileName(CollisionProfileBuildingMesh);
		PortMarkers.Add(Marker);
		++Index;
	}

	Lamp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Lamp"));
	Lamp->SetupAttachment(Mesh);
	Lamp->SetMobility(EComponentMobility::Movable);
	Lamp->SetStaticMesh(GetVanillaMesh(SphereMeshPath));
	Lamp->SetRelativeLocation(LampLocation);
	Lamp->SetRelativeScale3D(FVector(LampScale));
	Lamp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Lamp->SetVisibility(false);
}

void ASatisfactoryLogicGate::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ASatisfactoryLogicGate, PartId);
	DOREPLIFETIME(ASatisfactoryLogicGate, View);
	DOREPLIFETIME(ASatisfactoryLogicGate, Names);
	DOREPLIFETIME(ASatisfactoryLogicGate, SuggestedTarget);
}

void ASatisfactoryLogicGate::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority())
	{
		SetNetDormancy(DORM_Awake);
		RegisterWithSubsystem();
	}
	RefreshLamp();
}

void ASatisfactoryLogicGate::RegisterWithSubsystem()
{
	if (ASatisfactoryLogicSubsystem* Subsystem = ASatisfactoryLogicSubsystem::Get(GetWorld()))
	{
		Subsystem->RegisterPiece(this);
		return;
	}
	// Right after a world starts the subsystem may not be there yet.
	GetWorldTimerManager().SetTimer(RetryTimer, this, &ASatisfactoryLogicGate::RegisterWithSubsystem, 1.0f, false);
}

void ASatisfactoryLogicGate::EndPlay(const EEndPlayReason::Type endPlayReason)
{
	GetWorldTimerManager().ClearTimer(RetryTimer);
	if (HasAuthority())
	{
		if (ASatisfactoryLogicSubsystem* Subsystem = ASatisfactoryLogicSubsystem::Get(GetWorld()))
		{
			Subsystem->UnregisterPiece(this);
		}
	}
	Super::EndPlay(endPlayReason);
}

void ASatisfactoryLogicGate::Dismantle_Implementation()
{
	if (HasAuthority())
	{
		if (ASatisfactoryLogicSubsystem* Subsystem = ASatisfactoryLogicSubsystem::Get(GetWorld()))
		{
			Subsystem->OnPieceDismantled(this);
		}
	}
	Super::Dismantle_Implementation();
}

void ASatisfactoryLogicGate::GetChildDismantleActors_Implementation(TArray<AActor*>& out_ChildDismantleActors) const
{
	Super::GetChildDismantleActors_Implementation(out_ChildDismantleActors);
	// The game gathers the refund of every child before it dismantles anything, so the ore of the cables comes back too.
	for (ASatisfactoryLogicCable* Cable : GetCables())
	{
		out_ChildDismantleActors.AddUnique(Cable);
	}
}

void ASatisfactoryLogicGate::PostSerializedFromBlueprint(bool isBlueprintWorld)
{
	Super::PostSerializedFromBlueprint(isBlueprintWorld);
	// The number belongs to the original; a pasted piece gets a part of its own when it begins play.
	PartId = 0;
}

TConstArrayView<FSlgPortDef> ASatisfactoryLogicGate::GetPorts() const
{
	return PortsOf(Kind);
}

const FSlgPortDef* ASatisfactoryLogicGate::FindPort(uint8 Pin) const
{
	for (const FSlgPortDef& Port : GetPorts())
	{
		if (Port.Pin == Pin)
		{
			return &Port;
		}
	}
	return nullptr;
}

FVector ASatisfactoryLogicGate::GetPortLocation(uint8 Pin) const
{
	const FSlgPortDef* Port = FindPort(Pin);
	return Port != nullptr ? GetActorTransform().TransformPosition(Port->LocalPos) : GetActorLocation();
}

int32 ASatisfactoryLogicGate::FindNearestPort(const FVector& World, TOptional<bool> bWantOutput) const
{
	const FVector Local = GetActorTransform().InverseTransformPosition(World);
	const TConstArrayView<FSlgPortDef> Ports = GetPorts();
	int32 Best = INDEX_NONE;
	double BestDistance = 0.0;
	for (int32 Index = 0; Index < Ports.Num(); ++Index)
	{
		if (bWantOutput.IsSet() && Ports[Index].bOutput != bWantOutput.GetValue())
		{
			continue;
		}
		const double Distance = FVector::DistSquared(Ports[Index].LocalPos, Local);
		if (Best == INDEX_NONE || Distance < BestDistance)
		{
			Best = Index;
			BestDistance = Distance;
		}
	}
	return Best;
}

void ASatisfactoryLogicGate::SetPartId(int32 InPartId)
{
	if (PartId != InPartId)
	{
		PartId = InPartId;
		ForceNetUpdate();
		OnViewChanged.Broadcast();
	}
}

void ASatisfactoryLogicGate::SetView(const FSlgPieceView& InView)
{
	const bool bValueChanged = View.Value != InView.Value || View.Status != InView.Status;
	View = InView;
	if (bValueChanged)
	{
		ForceNetUpdate();
	}
	// OnRep functions run on clients only; the host of a listen server and single player see the lamp through this.
	OnRep_View();
}

bool FSlgPieceNames::operator==(const FSlgPieceNames& Other) const
{
	return Name.Equals(Other.Name, ESearchCase::CaseSensitive) && TargetName.Equals(Other.TargetName, ESearchCase::CaseSensitive)
		&& TargetClass.Get() == Other.TargetClass.Get() && Machines == Other.Machines && MachineNames == Other.MachineNames;
}

void ASatisfactoryLogicGate::SetNames(const FSlgPieceNames& InNames)
{
	Names = InNames;
	ForceNetUpdate();
	OnRep_View();
}

void ASatisfactoryLogicGate::OnRep_View()
{
	RefreshLamp();
	OnViewChanged.Broadcast();
}

void ASatisfactoryLogicGate::RefreshLamp()
{
	if (Lamp != nullptr)
	{
		Lamp->SetVisibility(View.Value > 0);
	}
}

void ASatisfactoryLogicGate::AddCable(ASatisfactoryLogicCable* Cable)
{
	AttachedCables.RemoveAll([](const TWeakObjectPtr<ASatisfactoryLogicCable>& Entry) { return !Entry.IsValid(); });
	AttachedCables.AddUnique(Cable);
}

void ASatisfactoryLogicGate::RemoveCable(ASatisfactoryLogicCable* Cable)
{
	AttachedCables.Remove(Cable);
}

TArray<ASatisfactoryLogicCable*> ASatisfactoryLogicGate::GetCables() const
{
	TArray<ASatisfactoryLogicCable*> Live;
	for (const TWeakObjectPtr<ASatisfactoryLogicCable>& Entry : AttachedCables)
	{
		ASatisfactoryLogicCable* Cable = Entry.Get();
		if (IsValid(Cable) && !Cable->GetIsDismantled())
		{
			Live.Add(Cable);
		}
	}
	return Live;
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
	return SlgText::DescribePiece(Kind, View, Names);
}

void ASatisfactoryLogicGate::OnUse_Implementation(AFGCharacterPlayer* byCharacter, const FUseState& state)
{
	if (AFGPlayerController* Controller = LocalControllerOf(byCharacter))
	{
		SatisfactoryLogicUi::OpenPiece(this, Controller);
	}
}

ASatisfactoryLogicGateAnd::ASatisfactoryLogicGateAnd()
{
	ConfigureGate(TEXT("Puerta AND / AND Gate"),
		TEXT("ON only while both inputs are ON. | ON solo mientras las dos entradas están ON."),
		ESlgPieceKind::And, VanillaMeshPath);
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
	ConfigureGate(TEXT("Puerta OR / OR Gate"),
		TEXT("ON while any input is ON. | ON mientras alguna entrada está ON."),
		ESlgPieceKind::Or, VanillaMeshPath);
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
	ConfigureGate(TEXT("Puerta NOT / NOT Gate"),
		TEXT("The opposite of its input: ON while it is OFF. | Lo contrario de su entrada: ON mientras está OFF."),
		ESlgPieceKind::Not, VanillaMeshPath);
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
	ConfigureGate(TEXT("Puerta XOR / XOR Gate"),
		TEXT("ON while exactly one input is ON. | ON mientras solo una de las entradas está ON."),
		ESlgPieceKind::Xor, VanillaMeshPath);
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
	ConfigureGate(TEXT("Puerta NAND / NAND Gate"),
		TEXT("OFF only while both inputs are ON. | OFF solo mientras las dos entradas están ON."),
		ESlgPieceKind::Nand, VanillaMeshPath);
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
	ConfigureGate(TEXT("Puerta NOR / NOR Gate"),
		TEXT("ON only while both inputs are OFF. | ON solo mientras las dos entradas están OFF."),
		ESlgPieceKind::Nor, VanillaMeshPath);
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
	ConfigureGate(TEXT("Memoria / Latch"),
		TEXT("Remembers: one input turns it ON, the other OFF. | Recuerda: una entrada la pone ON y la otra OFF."),
		ESlgPieceKind::Latch, VanillaPanelMeshPath);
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
	ConfigureGate(TEXT("Conmutador / Toggle"),
		TEXT("Changes between ON and OFF each time its input turns ON. | Cambia entre ON y OFF cada vez que su entrada pasa a ON."),
		ESlgPieceKind::Toggle, VanillaPanelMeshPath);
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

