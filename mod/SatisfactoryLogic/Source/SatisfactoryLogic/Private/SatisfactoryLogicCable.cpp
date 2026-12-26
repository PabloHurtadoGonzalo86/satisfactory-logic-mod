#include "SatisfactoryLogicCable.h"

#include "SatisfactoryLogicBuildables.h"
#include "SatisfactoryLogicCableHologram.h"
#include "SatisfactoryLogicPieceParts.h"
#include "SatisfactoryLogicSubsystem.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "FactoryGame.h"
#include "FGPlayerController.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "UObject/SoftObjectPath.h"

using namespace SlgPieceParts;

namespace SlgCableLocal
{
	constexpr double ThicknessOff = 4.0;
	constexpr double ThicknessOn = 8.0;
	constexpr float AimRadius = 12.0f;
}

ASatisfactoryLogicCable::ASatisfactoryLogicCable()
{
	// The body is a stub until the ends are known. The hologram copies it, so there is always something to show.
	Tube = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Tube"));
	Tube->SetupAttachment(RootComponent);
	Tube->SetMobility(EComponentMobility::Movable);
	Tube->SetStaticMesh(GetVanillaMesh(CylinderMeshPath));
	Tube->SetRelativeScale3D(FVector(0.08, 0.08, 0.3));
	Tube->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	AimShape = CreateDefaultSubobject<UCapsuleComponent>(TEXT("AimShape"));
	AimShape->SetupAttachment(RootComponent);
	AimShape->SetMobility(EComponentMobility::Movable);
	AimShape->InitCapsuleSize(SlgCableLocal::AimRadius, SlgCableLocal::AimRadius);
	AimShape->SetCollisionProfileName(CollisionProfileWireMesh);
	AimShape->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	AimShape->SetCanEverAffectNavigation(false);

	mHologramClass = ASatisfactoryLogicCableHologram::StaticClass();
	mDisplayName = FText::FromString(TEXT("Cable lógico / Logic Cable"));
	mDescription = FText::FromString(TEXT("Carries ON or OFF from an output (ball) to an input (cube). Click one, then the other. | Lleva ON u OFF desde una salida (bola) hasta una entrada (cubo). Pulsa en una y luego en la otra."));
	NetDormancy = ENetDormancy::DORM_Awake;
	mToggleDormancyOnInteraction = false;
	// The build effect works on the mesh as it was placed; this one is stretched while the effect would run.
	mSkipBuildEffect = true;
}

void ASatisfactoryLogicCable::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ASatisfactoryLogicCable, From);
	DOREPLIFETIME(ASatisfactoryLogicCable, To);
	DOREPLIFETIME(ASatisfactoryLogicCable, ToPin);
	DOREPLIFETIME(ASatisfactoryLogicCable, bLinked);
}

ESlgResult ASatisfactoryLogicCable::PrecheckCable(const ASatisfactoryLogicGate* A, uint8 PinA, const ASatisfactoryLogicGate* B, uint8 PinB)
{
	if (!IsValid(A) || !IsValid(B) || A->GetIsDismantled() || B->GetIsDismantled())
	{
		return ESlgResult::UnknownPart;
	}
	const FSlgPortDef* PortA = A->FindPort(PinA);
	const FSlgPortDef* PortB = B->FindPort(PinB);
	if (PortA == nullptr || PortB == nullptr)
	{
		return ESlgResult::BadPin;
	}
	if (A == B)
	{
		return ESlgResult::SamePart;
	}
	if (PortA->bOutput == PortB->bOutput)
	{
		return ESlgResult::NotOutputToInput;
	}
	if (A->IsBuildableInsideBlueprintDesigner() || B->IsBuildableInsideBlueprintDesigner())
	{
		return ESlgResult::InBlueprintDesigner;
	}
	if (FVector::Dist(A->GetPortLocation(PinA), B->GetPortLocation(PinB)) > MaxLength)
	{
		return ESlgResult::TooFar;
	}
	return ESlgResult::Ok;
}

void ASatisfactoryLogicCable::BeginPlay()
{
	Super::BeginPlay();
	AttachToEnds();
	RebuildVisual();
	if (HasAuthority())
	{
		SetNetDormancy(DORM_Awake);
		RegisterWithSubsystem();
	}
}

void ASatisfactoryLogicCable::RegisterWithSubsystem()
{
	if (ASatisfactoryLogicSubsystem* Subsystem = ASatisfactoryLogicSubsystem::Get(GetWorld()))
	{
		Subsystem->RegisterCable(this);
		return;
	}
	// Right after a world starts the subsystem may not be there yet.
	GetWorldTimerManager().SetTimer(RetryTimer, this, &ASatisfactoryLogicCable::RegisterWithSubsystem, 1.0f, false);
}

void ASatisfactoryLogicCable::EndPlay(const EEndPlayReason::Type endPlayReason)
{
	DetachFromEnds();
	if (HasAuthority())
	{
		if (ASatisfactoryLogicSubsystem* Subsystem = ASatisfactoryLogicSubsystem::Get(GetWorld()))
		{
			Subsystem->UnregisterCable(this);
		}
	}
	Super::EndPlay(endPlayReason);
}

void ASatisfactoryLogicCable::Dismantle_Implementation()
{
	if (HasAuthority())
	{
		if (ASatisfactoryLogicSubsystem* Subsystem = ASatisfactoryLogicSubsystem::Get(GetWorld()))
		{
			Subsystem->OnCableDismantled(this);
		}
	}
	DetachFromEnds();
	Super::Dismantle_Implementation();
}

void ASatisfactoryLogicCable::GetDismantleRefund_Implementation(TArray<FInventoryStack>& out_refund, bool noBuildCostEnabled) const
{
	if (!bOreReturned)
	{
		Super::GetDismantleRefund_Implementation(out_refund, noBuildCostEnabled);
	}
}

bool ASatisfactoryLogicCable::IsUseable_Implementation() const
{
	return false;
}

void ASatisfactoryLogicCable::SetEnds(ASatisfactoryLogicGate* InFrom, ASatisfactoryLogicGate* InTo, uint8 InToPin)
{
	From = InFrom;
	To = InTo;
	ToPin = InToPin;
}

void ASatisfactoryLogicCable::SetLinked(bool bInLinked)
{
	if (bLinked != bInLinked)
	{
		bLinked = bInLinked;
		ForceNetUpdate();
		RebuildVisual();
	}
}

void ASatisfactoryLogicCable::OnRep_Ends()
{
	AttachToEnds();
	RebuildVisual();
}

void ASatisfactoryLogicCable::AttachToEnds()
{
	if (AttachedFrom.Get() == From.Get() && AttachedTo.Get() == To.Get())
	{
		return;
	}
	DetachFromEnds();
	AttachedFrom = From.Get();
	AttachedTo = To.Get();
	if (IsValid(From))
	{
		From->AddCable(this);
		SourceHandle = From->OnViewChanged.AddUObject(this, &ASatisfactoryLogicCable::RebuildVisual);
	}
	if (IsValid(To))
	{
		To->AddCable(this);
	}
}

void ASatisfactoryLogicCable::DetachFromEnds()
{
	if (ASatisfactoryLogicGate* Source = AttachedFrom.Get())
	{
		Source->OnViewChanged.Remove(SourceHandle);
		Source->RemoveCable(this);
	}
	if (ASatisfactoryLogicGate* Sink = AttachedTo.Get())
	{
		Sink->RemoveCable(this);
	}
	SourceHandle.Reset();
	AttachedFrom.Reset();
	AttachedTo.Reset();
}

void ASatisfactoryLogicCable::RebuildVisual()
{
	const bool bShow = IsValid(From) && IsValid(To);
	if (Tube == nullptr || AimShape == nullptr)
	{
		return;
	}
	Tube->SetVisibility(bShow);
	if (!bShow)
	{
		return; // an end has not reached this client yet: OnRep_Ends comes back here
	}
	const FVector Start = From->GetPortLocation(OutPin);
	const FVector End = To->GetPortLocation(ToPin);
	const FVector Along = End - Start;
	const double Length = FMath::Max(Along.Size(), 1.0);
	const FVector Middle = Start + Along * 0.5;
	const FRotator Rotation = FRotationMatrix::MakeFromZ(Along.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector)).Rotator();
	const bool bOn = bLinked && From->GetView().Value > 0;
	const double Thickness = (bOn ? SlgCableLocal::ThicknessOn : SlgCableLocal::ThicknessOff) / 100.0;
	Tube->SetWorldLocationAndRotation(Middle, Rotation);
	Tube->SetWorldScale3D(FVector(Thickness, Thickness, Length / 100.0));
	// The engine asks for a half height of at least the radius.
	const float HalfHeight = FMath::Max(static_cast<float>(Length * 0.5), SlgCableLocal::AimRadius);
	if (!FMath::IsNearlyEqual(AimShape->GetUnscaledCapsuleHalfHeight(), HalfHeight))
	{
		AimShape->SetCapsuleSize(SlgCableLocal::AimRadius, HalfHeight);
	}
	AimShape->SetWorldLocationAndRotation(Middle, Rotation);
}

USatisfactoryLogicDescCable::USatisfactoryLogicDescCable()
{
	mBuildableClass = ASatisfactoryLogicCable::StaticClass();
	mCategory = USatisfactoryLogicBuildCategory::StaticClass();
	mSubCategories.Add(USatisfactoryLogicBuildSubCategory::StaticClass());
	mMenuPriority = 13.0f;
}

USatisfactoryLogicRecipeCable::USatisfactoryLogicRecipeCable()
{
	AddIronOre(mIngredients, 1);
	mProduct.Add(FItemAmount(USatisfactoryLogicDescCable::StaticClass(), 1));
	mManufactoringDuration = 1.0f;
	mProducedIn.Add(TSoftClassPtr<UObject>(FSoftObjectPath(VanillaBuildGunPath)));
}
