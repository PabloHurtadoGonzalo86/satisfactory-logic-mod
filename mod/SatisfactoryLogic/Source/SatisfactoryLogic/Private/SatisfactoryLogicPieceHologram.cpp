#include "SatisfactoryLogicPieceHologram.h"

#include "SatisfactoryLogicBuildables.h"
#include "SatisfactoryLogicKinds.h"
#include "SatisfactoryLogicSubsystem.h"
#include "Buildables/FGBuildable.h"
#include "Engine/HitResult.h"
#include "FGPlayerController.h"
#include "GameFramework/Pawn.h"

namespace SlgPieceHologramLocal
{
	/** Between the piece and the middle of its machine; the largest machines are about 40 m long. */
	constexpr double MaxSnapDistance = 5000.0;
	/** A surface leaning more than this is a side of the machine, not its top. */
	constexpr double TopNormal = 0.7;
	constexpr double OutwardOffset = 25.0;
	constexpr double HalfHeight = 50.0;
}

USatisfactoryLogicCDNoPermission::USatisfactoryLogicCDNoPermission()
{
	mDisqfualifyingText = FText::FromString(TEXT("Solo los administradores pueden cambiar la lógica aquí / Only admins can change logic here"));
}

bool ASatisfactoryLogicPieceHologram::WantsMachine(ESlgBindingRole& OutRole) const
{
	const UClass* Built = GetBuildClass().Get();
	const ASatisfactoryLogicGate* Defaults = Built != nullptr ? Cast<ASatisfactoryLogicGate>(Built->GetDefaultObject()) : nullptr;
	if (Defaults == nullptr)
	{
		return false;
	}
	OutRole = Defaults->GetPieceKind() == ESlgPieceKind::Sensor ? ESlgBindingRole::Sensor : ESlgBindingRole::Actuator;
	return Defaults->GetPieceKind() == ESlgPieceKind::Sensor || Defaults->GetPieceKind() == ESlgPieceKind::Output;
}

bool ASatisfactoryLogicPieceHologram::IsMachineForThis(const AActor* Candidate) const
{
	ESlgBindingRole Wanted = ESlgBindingRole::Sensor;
	const AFGBuildable* Building = Cast<AFGBuildable>(Candidate);
	// Foundations and walls offer no kind at all, so they stay ordinary surfaces.
	return IsValid(Building) && WantsMachine(Wanted) && SlgListKinds(Building, Wanted).Num() > 0;
}

bool ASatisfactoryLogicPieceHologram::IsValidHitActor(AActor* hitActor) const
{
	return IsMachineForThis(hitActor) || Super::IsValidHitActor(hitActor);
}

bool ASatisfactoryLogicPieceHologram::TrySnapToActor(const FHitResult& hitResult)
{
	SnapTarget = nullptr;
	AActor* HitActor = hitResult.GetActor();
	if (!IsMachineForThis(HitActor))
	{
		return Super::TrySnapToActor(hitResult);
	}
	SnapTarget = Cast<AFGBuildable>(HitActor);
	const FVector Normal = hitResult.ImpactNormal.GetSafeNormal();
	if (FMath::Abs(Normal.Z) > SlgPieceHologramLocal::TopNormal)
	{
		SetActorLocationAndRotation(hitResult.ImpactPoint, FRotator(0.0, ApplyScrollRotationTo(0.0f), 0.0));
		return true;
	}
	const FVector Outward = FVector(Normal.X, Normal.Y, 0.0).GetSafeNormal();
	const FVector Place = hitResult.ImpactPoint + Outward * SlgPieceHologramLocal::OutwardOffset
		- FVector(0.0, 0.0, SlgPieceHologramLocal::HalfHeight);
	SetActorLocationAndRotation(Place, FRotator(0.0, Outward.Rotation().Yaw, 0.0));
	return true;
}

void ASatisfactoryLogicPieceHologram::CheckValidFloor()
{
	// A machine is not a floor to the game. The target travels with the construct message, so the server skips it too.
	if (!IsValid(SnapTarget))
	{
		Super::CheckValidFloor();
	}
}

void ASatisfactoryLogicPieceHologram::CheckValidPlacement()
{
	Super::CheckValidPlacement();
	if (SnapTarget != nullptr
		&& (!IsMachineForThis(SnapTarget)
			|| FVector::Dist(SnapTarget->GetActorLocation(), GetActorLocation()) > SlgPieceHologramLocal::MaxSnapDistance))
	{
		AddConstructDisqualifier(UFGCDInvalidPlacement::StaticClass());
	}
	// Only the server has the subsystem; a client learns the answer from the server.
	const ASatisfactoryLogicSubsystem* Logic = ASatisfactoryLogicSubsystem::Get(GetWorld());
	AFGPlayerController* Builder = Logic != nullptr ? BuilderOf(this) : nullptr;
	if (Builder != nullptr && Logic->CheckPermission(Builder) != ESlgResult::Ok)
	{
		AddConstructDisqualifier(USatisfactoryLogicCDNoPermission::StaticClass());
	}
}

void ASatisfactoryLogicPieceHologram::ConfigureActor(AFGBuildable* inBuildable) const
{
	Super::ConfigureActor(inBuildable);
	if (ASatisfactoryLogicGate* Piece = Cast<ASatisfactoryLogicGate>(inBuildable))
	{
		Piece->Builder = BuilderOf(this);
		Piece->SetSuggestedTarget(IsValid(SnapTarget) ? SnapTarget.Get() : nullptr);
	}
}

AFGPlayerController* ASatisfactoryLogicPieceHologram::BuilderOf(const AFGHologram* Hologram)
{
	if (Hologram == nullptr)
	{
		return nullptr;
	}
	// The build gun owns the hologram and the character owns the build gun.
	const AActor* Gun = Hologram->GetOwner();
	const APawn* Holder = nullptr;
	if (Gun != nullptr)
	{
		Holder = Cast<APawn>(Gun->GetOwner());
		Holder = Holder != nullptr ? Holder : Gun->GetInstigator();
	}
	Holder = Holder != nullptr ? Holder : Hologram->GetInstigator();
	Holder = Holder != nullptr ? Holder : Hologram->GetConstructionInstigator();
	return Holder != nullptr ? Cast<AFGPlayerController>(Holder->GetController()) : nullptr;
}
