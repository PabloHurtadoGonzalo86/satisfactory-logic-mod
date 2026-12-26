#include "SatisfactoryLogicCableHologram.h"

#include "SatisfactoryLogicBuildables.h"
#include "SatisfactoryLogicCable.h"
#include "SatisfactoryLogicPieceHologram.h"
#include "SatisfactoryLogicPieceParts.h"
#include "SatisfactoryLogicSubsystem.h"
#include "SatisfactoryLogicText.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "FGPlayerController.h"

namespace SlgCableHologramLocal
{
	TWeakObjectPtr<ASatisfactoryLogicCableHologram> LocalTool;
	constexpr double PreviewThickness = 0.06;

	bool IsOutput(const ASatisfactoryLogicGate* Piece, uint8 Pin)
	{
		const FSlgPortDef* Port = IsValid(Piece) ? Piece->FindPort(Pin) : nullptr;
		return Port != nullptr && Port->bOutput;
	}
}

USatisfactoryLogicCDPortPair::USatisfactoryLogicCDPortPair()
{
	mDisqfualifyingText = FText::FromString(TEXT("Une una salida (bola) con una entrada (cubo) / Join an output (ball) to an input (cube)"));
}

USatisfactoryLogicCDBlueprintCable::USatisfactoryLogicCDBlueprintCable()
{
	mDisqfualifyingText = FText::FromString(TEXT("No se pueden cablear planos todavía / Blueprints cannot be wired yet"));
}

ASatisfactoryLogicCableHologram::ASatisfactoryLogicCableHologram()
{
	PreviewTube = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PreviewTube"));
	PreviewTube->SetupAttachment(RootComponent);
	PreviewTube->SetMobility(EComponentMobility::Movable);
	PreviewTube->SetStaticMesh(SlgPieceParts::GetVanillaMesh(SlgPieceParts::CylinderMeshPath));
	PreviewTube->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PreviewTube->SetVisibility(false);

	mUseBuildClearanceOverlapSnapp = false;
	mCanNudgeHologram = false;
	mCanLockHologram = false;
}

void ASatisfactoryLogicCableHologram::BeginPlay()
{
	Super::BeginPlay();
	AddValidHitClass(ASatisfactoryLogicGate::StaticClass());
	SetNeedsValidFloor(false);
	if (IsLocalHologram() && !IsRunningDedicatedServer())
	{
		SlgCableHologramLocal::LocalTool = this;
	}
}

ASatisfactoryLogicCableHologram* ASatisfactoryLogicCableHologram::GetLocal()
{
	return SlgCableHologramLocal::LocalTool.Get();
}

void ASatisfactoryLogicCableHologram::ClearHover()
{
	if (Step == 0)
	{
		PieceA = nullptr;
		PinA = NoPin;
	}
	PieceB = nullptr;
	PinB = NoPin;
}

void ASatisfactoryLogicCableHologram::UpdatePreview(const FVector& FreeEnd)
{
	const bool bShow = Step == 1 && IsValid(PieceA);
	PreviewTube->SetVisibility(bShow);
	if (!bShow)
	{
		return;
	}
	const FVector Start = PieceA->GetPortLocation(PinA);
	const FVector Along = FreeEnd - Start;
	PreviewTube->SetWorldLocationAndRotation(Start + Along * 0.5,
		FRotationMatrix::MakeFromZ(Along.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector)).Rotator());
	PreviewTube->SetWorldScale3D(FVector(SlgCableHologramLocal::PreviewThickness, SlgCableHologramLocal::PreviewThickness,
		FMath::Max(Along.Size(), 1.0) / 100.0));
}

bool ASatisfactoryLogicCableHologram::TrySnapToActor(const FHitResult& hitResult)
{
	ClearHover();
	ASatisfactoryLogicGate* Piece = Cast<ASatisfactoryLogicGate>(hitResult.GetActor());
	if (!IsValid(Piece) || Piece->GetIsDismantled())
	{
		return false;
	}
	TOptional<bool> bWantOutput;
	if (Step == 1)
	{
		bWantOutput = !SlgCableHologramLocal::IsOutput(PieceA, PinA);
	}
	const int32 Index = Piece->FindNearestPort(hitResult.ImpactPoint, bWantOutput);
	if (Index == INDEX_NONE)
	{
		return false; // e.g. a lever as the second piece of a cable that starts at an output
	}
	const uint8 Pin = Piece->GetPorts()[Index].Pin;
	if (Step == 0)
	{
		PieceA = Piece;
		PinA = Pin;
	}
	else
	{
		PieceB = Piece;
		PinB = Pin;
	}
	const FVector PortLocation = Piece->GetPortLocation(Pin);
	SetActorLocationAndRotation(PortLocation, FRotator::ZeroRotator);
	UpdatePreview(PortLocation);
	return true;
}

void ASatisfactoryLogicCableHologram::SetHologramLocationAndRotation(const FHitResult& hitResult)
{
	SetActorLocationAndRotation(hitResult.ImpactPoint, FRotator::ZeroRotator);
	UpdatePreview(hitResult.ImpactPoint);
}

void ASatisfactoryLogicCableHologram::OnInvalidHitResult()
{
	Super::OnInvalidHitResult();
	ClearHover();
}

bool ASatisfactoryLogicCableHologram::DoMultiStepPlacement(bool isInputFromARelease)
{
	if (Step == 0)
	{
		if (IsValid(PieceA) && PinA != NoPin)
		{
			Step = 1;
			// The build gun gives the right mouse button to a tool only while the tool says it is half done.
			SetIsChanged(true);
		}
		return false;
	}
	return IsValid(PieceB) && PinB != NoPin;
}

bool ASatisfactoryLogicCableHologram::HandleReset()
{
	if (Step == 0)
	{
		return Super::HandleReset();
	}
	Step = 0;
	ClearHover();
	PreviewTube->SetVisibility(false);
	SetIsChanged(false);
	return true;
}

void ASatisfactoryLogicCableHologram::CheckClearance()
{
	// A cable goes through things.
}

void ASatisfactoryLogicCableHologram::CheckValidPlacement()
{
	// Super is left out on purpose: it judges floors, clearance and attachment points, and a cable has none of them.
	if (IsLocalHologram() && Step == 0)
	{
		if (!IsValid(PieceA) || PinA == NoPin)
		{
			AddConstructDisqualifier(UFGCDWireSnap::StaticClass());
		}
		else if (PieceA->IsBuildableInsideBlueprintDesigner())
		{
			AddConstructDisqualifier(USatisfactoryLogicCDBlueprintCable::StaticClass());
		}
		return;
	}

	// The second click, or the server rebuilding a client's hologram: always a complete cable, whatever arrived.
	ESlgResult Result = ASatisfactoryLogicCable::PrecheckCable(PieceA, PinA, PieceB, PinB);
	if (Result == ESlgResult::Ok)
	{
		// Only the server knows who may wire what and which inputs are taken.
		if (const ASatisfactoryLogicSubsystem* Logic = ASatisfactoryLogicSubsystem::Get(GetWorld()))
		{
			AFGPlayerController* Builder = ASatisfactoryLogicPieceHologram::BuilderOf(this);
			Result = Builder != nullptr ? Logic->CheckCable(PieceA, PinA, PieceB, PinB, Builder) : ESlgResult::NoPermission;
		}
	}
	switch (Result)
	{
	case ESlgResult::Ok:
		return;
	case ESlgResult::UnknownPart:
	case ESlgResult::BadPin:
		AddConstructDisqualifier(UFGCDWireSnap::StaticClass());
		return;
	case ESlgResult::SamePart:
	case ESlgResult::NotOutputToInput:
		AddConstructDisqualifier(USatisfactoryLogicCDPortPair::StaticClass());
		return;
	case ESlgResult::TooFar:
		AddConstructDisqualifier(UFGCDWireTooLong::StaticClass());
		return;
	case ESlgResult::InBlueprintDesigner:
		AddConstructDisqualifier(USatisfactoryLogicCDBlueprintCable::StaticClass());
		return;
	case ESlgResult::InputTaken:
		AddConstructDisqualifier(UFGCDWireTooManyConnections::StaticClass());
		return;
	case ESlgResult::NoPermission:
	case ESlgResult::NotYours:
		AddConstructDisqualifier(USatisfactoryLogicCDNoPermission::StaticClass());
		return;
	default:
		AddConstructDisqualifier(UFGCDInvalidPlacement::StaticClass());
		return;
	}
}

void ASatisfactoryLogicCableHologram::ConfigureActor(AFGBuildable* inBuildable) const
{
	Super::ConfigureActor(inBuildable);
	ASatisfactoryLogicCable* Cable = Cast<ASatisfactoryLogicCable>(inBuildable);
	if (Cable == nullptr)
	{
		return;
	}
	if (SlgCableHologramLocal::IsOutput(PieceA, PinA))
	{
		Cable->SetEnds(PieceA, PieceB, PinB);
	}
	else
	{
		Cable->SetEnds(PieceB, PieceA, PinA);
	}
	Cable->Builder = ASatisfactoryLogicPieceHologram::BuilderOf(this);
	Cable->bJustBuilt = true;
}

FText ASatisfactoryLogicCableHologram::GetHintText() const
{
	const ASatisfactoryLogicGate* Piece = Step == 0 ? PieceA.Get() : PieceB.Get();
	const uint8 Pin = Step == 0 ? PinA : PinB;
	const FSlgPortDef* Port = IsValid(Piece) ? Piece->FindPort(Pin) : nullptr;
	if (Port == nullptr)
	{
		if (Step == 0)
		{
			return SlgText::Get(ESlgText::HintFirstPort);
		}
		return SlgText::Get(SlgCableHologramLocal::IsOutput(PieceA, PinA) ? ESlgText::HintPickInput : ESlgText::HintPickOutput);
	}
	const FString Name = FString::Printf(TEXT("%s: %s"), *SlgText::KindName(Piece->GetPieceKind()).ToString(),
		*SlgText::Get(static_cast<ESlgText>(Port->LabelId)).ToString());
	// A hint, not a refusal: this client may be a moment behind the server.
	if (!Port->bOutput && (Piece->GetView().InputMask & (1u << Pin)) != 0)
	{
		return FText::FromString(FString::Printf(TEXT("%s (%s)"), *Name, *SlgText::Get(ESlgText::HintTaken).ToString()));
	}
	return FText::FromString(Name);
}
