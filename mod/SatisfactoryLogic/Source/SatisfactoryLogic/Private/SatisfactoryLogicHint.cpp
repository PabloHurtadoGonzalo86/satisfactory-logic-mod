#include "SatisfactoryLogicHint.h"

#include "SatisfactoryLogicBuildables.h"
#include "SatisfactoryLogicCableHologram.h"
#include "SatisfactoryLogicInternal.h"
#include "SatisfactoryLogicText.h"
#include "SatisfactoryLogicWidgets.h"
#include "SatisfactoryLogicWindow.h"
#include "CollisionQueryParams.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Buildables/FGBuildable.h"
#include "Engine/HitResult.h"
#include "FGCharacterPlayer.h"
#include "FGOutlineComponent.h"
#include "FGPlayerController.h"
#include "GameFramework/Pawn.h"
#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"
#include "Widgets/SLeafWidget.h"

namespace SlgHintLocal
{
	constexpr float ScanSeconds = 0.25f;
	constexpr double LabelRadius = 1500.0;
	/** The nearest ones only: a wall of forty gates must stay readable. */
	constexpr int32 MaxLabels = 24;
	constexpr double PortReach = 1000.0;
	/** How far from the line of sight a port may be and still count as pointed at, cm. */
	constexpr double PortAim = 14.0;
	constexpr double ResultSeconds = 5.0;
	/** 1.2: long enough to turn round and walk towards it. */
	constexpr double MarkSeconds = 15.0;
	/** 1.2: how far a machine can be to be named at the crosshair. */
	constexpr double MachineReach = 2000.0;
	constexpr int32 MaxUsers = 4;
	/** 1.2.1: how close to a machine the key that names it works, cm. */
	constexpr double NameReach = 800.0;
	/** Without a part that uses the machine, the key is only announced this close to some piece. */
	constexpr double NameHintRadius = 5000.0;
	/** Below the crosshair and the game's own look-at text. */
	constexpr double CrosshairOffset = 60.0;

	struct FLabel
	{
		FVector World = FVector::ZeroVector;
		FString Words;
		bool bOn = false;
	};

	TArray<FLabel> GLabels;
	FString GPortName;
	FString GResult;
	double GResultEnds = -1.0;
	FString GMark;
	FVector GMarkPlace = FVector::ZeroVector;
	double GMarkEnds = -1.0;
	TWeakObjectPtr<AActor> GMarked;
	TWeakPtr<SWidget> GLayer;
	TWeakObjectPtr<APlayerController> GPlayer;
	FTSTicker::FDelegateHandle GTicker;
	FTSTicker::FDelegateHandle GKeyTicker;
	/** The key went down in the game itself; a release alone can also come from a text box of the game. */
	bool bNameKeyDown = false;

	/** L for logic: the game has nothing on it by default. */
	const FKey& NameKey()
	{
		return EKeys::L;
	}

	void LightUp(AActor* Thing, bool bOn)
	{
		UFGOutlineComponent* Outliner = Thing != nullptr ? UFGOutlineComponent::Get(Thing->GetWorld()) : nullptr;
		if (Outliner == nullptr)
		{
			return;
		}
		if (bOn)
		{
			Outliner->ShowOutline(Thing, EOutlineColor::OC_USABLE);
		}
		else
		{
			Outliner->HideOutline(Thing);
		}
	}

	void EndMark()
	{
		LightUp(GMarked.Get(), false);
		GMarked.Reset();
		GMark.Reset();
	}

	/** Which way to turn to see a place that is not on the screen. */
	FString WayTo(const APlayerController* Player, const FVector& Place)
	{
		FVector Eye;
		FRotator Look;
		Player->GetPlayerViewPoint(Eye, Look);
		const FVector Local = FRotator(0.0, Look.Yaw, 0.0).UnrotateVector(Place - Eye);
		if (FMath::Abs(Local.Y) > FMath::Abs(Local.X))
		{
			return SlgText::Str(Local.Y > 0.0 ? ESlgText::LocatedRight : ESlgText::LocatedLeft);
		}
		return SlgText::Str(Local.X < 0.0 ? ESlgText::LocatedBehind : ESlgText::LocatedAhead);
	}

	/** Draws text and nothing else; it never takes the mouse. */
	class SSlgHintLayer : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SSlgHintLayer)
		{
			_Visibility = EVisibility::HitTestInvisible;
		}
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			// The camera moves every frame, so nothing about this widget can be kept from the last one.
			ForceVolatile(true);
		}

		virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override
		{
			return FVector2D::ZeroVector;
		}

		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
			FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override
		{
			const APlayerController* Player = GPlayer.Get();
			if (Player == nullptr || SatisfactoryLogicUi::IsOpen())
			{
				return LayerId;
			}
			// The game projects to pixels of the viewport; this widget draws in units scaled by the interface size.
			const double Scale = FMath::Max(static_cast<double>(AllottedGeometry.GetAccumulatedLayoutTransform().GetScale()), 0.01);
			for (const FLabel& Label : GLabels)
			{
				FVector2D Pixel;
				if (Player->ProjectWorldLocationToScreen(Label.World, Pixel, true))
				{
					Draw(OutDrawElements, LayerId, AllottedGeometry, Label.Words, Pixel / Scale, 10,
						Label.bOn ? SlgWidgets::OnColor : SlgWidgets::TextColor);
				}
			}

			const FVector2D Centre = FVector2D(AllottedGeometry.GetLocalSize()) * 0.5;
			double Line = CrosshairOffset;
			const ASatisfactoryLogicCableHologram* Tool = ASatisfactoryLogicCableHologram::GetLocal();
			const FString Words = Tool != nullptr ? Tool->GetHintText().ToString() : GPortName;
			if (!Words.IsEmpty())
			{
				Draw(OutDrawElements, LayerId, AllottedGeometry, Words, Centre + FVector2D(0.0, Line), 14, SlgWidgets::TextColor);
				Line += 28.0;
			}
			if (!GResult.IsEmpty() && FPlatformTime::Seconds() < GResultEnds)
			{
				Draw(OutDrawElements, LayerId, AllottedGeometry, GResult, Centre + FVector2D(0.0, Line), 14, SlgWidgets::WarningColor);
				Line += 28.0;
			}
			if (!GMark.IsEmpty() && FPlatformTime::Seconds() < GMarkEnds)
			{
				FVector Eye;
				FRotator Look;
				Player->GetPlayerViewPoint(Eye, Look);
				const FString Marked = SlgText::Fill(ESlgText::LocatedAway, GMark,
					FString::FromInt(FMath::RoundToInt32(FVector::Dist(Eye, GMarkPlace) / 100.0)));
				const FVector2D Size = FVector2D(AllottedGeometry.GetLocalSize());
				FVector2D Pixel;
				const bool bProjected = Player->ProjectWorldLocationToScreen(GMarkPlace, Pixel, true);
				const FVector2D At = Pixel / Scale;
				if (bProjected && At.X > 0.0 && At.Y > 0.0 && At.X < Size.X && At.Y < Size.Y)
				{
					Draw(OutDrawElements, LayerId, AllottedGeometry, TEXT("[ + ]"), At - FVector2D(0.0, 14.0), 20, SlgWidgets::ChosenColor);
					Draw(OutDrawElements, LayerId, AllottedGeometry, Marked, At + FVector2D(0.0, 20.0), 14, SlgWidgets::ChosenColor);
				}
				else
				{
					Draw(OutDrawElements, LayerId, AllottedGeometry, Marked + TEXT(", ") + WayTo(Player, GMarkPlace),
						Centre + FVector2D(0.0, Line), 14, SlgWidgets::ChosenColor);
				}
			}
			return LayerId + 1;
		}

	private:
		/** Centred on a point. The width is an estimate: measuring needs the renderer, and a label can be a little off. */
		static void Draw(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, const FString& Words,
			const FVector2D& At, int32 Size, const FLinearColor& Color)
		{
			const FSlateFontInfo LabelFont = SlgWidgets::Font("Bold", Size);
			const FVector2D Corner(At.X - 0.36 * Size * Words.Len(), At.Y);
			const FVector2D Area(4000.0, 4.0 * Size);
			// A dark copy behind, so the words can be read against snow and sky.
			FSlateDrawElement::MakeText(Out, Layer, Geometry.ToPaintGeometry(Area, FSlateLayoutTransform(Corner + FVector2D(1.5, 1.5))),
				Words, LabelFont, ESlateDrawEffect::None, FLinearColor(0.0f, 0.0f, 0.0f, 0.9f));
			FSlateDrawElement::MakeText(Out, Layer + 1, Geometry.ToPaintGeometry(Area, FSlateLayoutTransform(Corner)),
				Words, LabelFont, ESlateDrawEffect::None, Color);
		}
	};

	/** The building at the crosshair that is not a piece, or null. */
	AFGBuildable* AimedMachine(UWorld* World, const FVector& Eye, const FVector& Forward, const APawn* Pawn, double& OutDistance)
	{
		FHitResult Hit;
		FCollisionQueryParams Query(FName(TEXT("SlgMachine")), false, Pawn);
		if (!World->LineTraceSingleByChannel(Hit, Eye, Eye + Forward * MachineReach, ECC_Visibility, Query))
		{
			return nullptr;
		}
		OutDistance = Hit.Distance;
		AFGBuildable* Machine = Cast<AFGBuildable>(Hit.GetActor());
		return Machine == nullptr || Machine->IsA<ASatisfactoryLogicGate>() ? nullptr : Machine;
	}

	/** 1.2.1: on foot, with the hands free, and close to a machine that can have a name. */
	bool CanName(const APawn* Pawn, const AFGBuildable* Machine, double Distance)
	{
		const AFGCharacterPlayer* Character = Cast<AFGCharacterPlayer>(Pawn);
		return Character != nullptr && !Character->IsBuildGunEquipped() && Machine != nullptr && Distance <= NameReach
			&& SlgInternal::IsUsableBuilding(Machine);
	}

	/** 1.2: the machine at the crosshair, by its name, and the pieces that read or drive it. */
	FString MachineWords(UWorld* World, const FVector& Eye, const FVector& Forward, const APawn* Pawn)
	{
		double Distance = 0.0;
		const AFGBuildable* Machine = AimedMachine(World, Eye, Forward, Pawn, Distance);
		if (Machine == nullptr)
		{
			return FString();
		}
		const FString KeyWords = CanName(Pawn, Machine, Distance)
			? SlgText::Fill(ESlgText::NameKeyHint, NameKey().GetDisplayName().ToString()) : FString();
		bool bPieceNear = false;
		FString Name;
		TArray<FString> Users;
		int32 More = 0;
		for (TActorIterator<ASatisfactoryLogicGate> It(World); It; ++It)
		{
			bPieceNear |= FVector::DistSquared(Eye, It->GetActorLocation()) <= NameHintRadius * NameHintRadius;
			const FSlgPieceNames& Names = It->GetNames();
			const int32 Index = Names.Machines.IndexOfByPredicate([Machine](const TObjectPtr<AFGBuildable>& Entry) { return Entry.Get() == Machine; });
			if (Index == INDEX_NONE)
			{
				continue;
			}
			if (Names.MachineNames.IsValidIndex(Index) && !Names.MachineNames[Index].IsEmpty())
			{
				Name = Names.MachineNames[Index];
			}
			if (Users.Num() < MaxUsers)
			{
				Users.Add(FString::Printf(TEXT("%s #%d"), Names.Name.IsEmpty() ? *SlgText::KindName(It->GetPieceKind()).ToString() : *Names.Name,
					It->GetPartId()));
			}
			else
			{
				++More;
			}
		}
		if (Users.Num() == 0)
		{
			return bPieceNear ? KeyWords : FString();
		}
		FString Words = FString::Join(Users, TEXT(", "));
		if (More > 0)
		{
			Words += FString::Printf(TEXT(" +%d"), More);
		}
		Words = SlgText::MachineTitle(Name, Machine->GetClass()) + TEXT(": ") + SlgText::Fill(ESlgText::UsedBy, Words);
		return KeyWords.IsEmpty() ? Words : Words + TEXT("  -  ") + KeyWords;
	}

	/** 1.2.1: every frame, because a key that is pressed and released between two scans would be lost. */
	bool TickNameKey(float DeltaTime)
	{
		AFGPlayerController* Player = Cast<AFGPlayerController>(GPlayer.Get());
		APawn* Pawn = Player != nullptr ? Player->GetPawn() : nullptr;
		if (Pawn == nullptr || Player->bShowMouseCursor || SatisfactoryLogicUi::IsOpen())
		{
			bNameKeyDown = false;
			return true;
		}
		bNameKeyDown |= Player->WasInputKeyJustPressed(NameKey());
		// On release, so that a held key does not write into the box that opens.
		if (!bNameKeyDown || !Player->WasInputKeyJustReleased(NameKey()))
		{
			return true;
		}
		bNameKeyDown = false;
		FVector Eye;
		FRotator Look;
		Player->GetPlayerViewPoint(Eye, Look);
		double Distance = 0.0;
		AFGBuildable* Machine = AimedMachine(Player->GetWorld(), Eye, Look.Vector(), Pawn, Distance);
		if (CanName(Pawn, Machine, Distance))
		{
			SatisfactoryLogicUi::OpenMachine(Machine, Player);
		}
		return true;
	}

	void ScanPieces(UWorld* World, const APlayerController* Player, const APawn* Pawn)
	{
		GLabels.Reset();
		GPortName.Reset();
		FVector Eye;
		FRotator Look;
		Player->GetPlayerViewPoint(Eye, Look);
		const FVector Forward = Look.Vector();

		struct FNear
		{
			const ASatisfactoryLogicGate* Piece = nullptr;
			double Distance = 0.0;
		};
		TArray<FNear> Near;
		for (TActorIterator<ASatisfactoryLogicGate> It(World); It; ++It)
		{
			const double Distance = FVector::Dist(Eye, It->GetActorLocation());
			if (Distance <= LabelRadius && It->GetPieceKind() != ESlgPieceKind::None && !It->GetIsDismantled())
			{
				Near.Add(FNear{ *It, Distance });
			}
		}
		Near.Sort([](const FNear& Left, const FNear& Right) { return Left.Distance < Right.Distance; });

		double BestAim = PortAim;
		for (int32 Index = 0; Index < Near.Num() && Index < MaxLabels; ++Index)
		{
			const ASatisfactoryLogicGate* Piece = Near[Index].Piece;
			const FVector Top = Piece->GetActorTransform().TransformPosition(FVector(0.0, 0.0, 175.0));
			FCollisionQueryParams Query(FName(TEXT("SlgHint")), false, Pawn);
			Query.AddIgnoredActor(Piece);
			if (World->LineTraceTestByChannel(Eye, Top, ECC_Visibility, Query))
			{
				continue; // behind a wall
			}
			FLabel Label;
			Label.World = Top;
			Label.Words = SlgText::ShortLabel(Piece->GetPieceKind(), Piece->GetView(), Piece->GetNames());
			Label.bOn = Piece->GetView().Value > 0;
			GLabels.Add(Label);

			for (const FSlgPortDef& Port : Piece->GetPorts())
			{
				const FVector Offset = Piece->GetPortLocation(Port.Pin) - Eye;
				const double Along = FVector::DotProduct(Offset, Forward);
				const double Aside = (Offset - Forward * Along).Size();
				if (Along > 0.0 && Along < PortReach && Aside < BestAim)
				{
					BestAim = Aside;
					GPortName = SlgText::Str(static_cast<ESlgText>(Port.LabelId));
					if (!Port.bOutput && (Piece->GetView().InputMask & (1u << Port.Pin)) == 0)
					{
						GPortName += TEXT(" (") + SlgText::Str(ESlgText::Free) + TEXT(")");
					}
				}
			}
		}
		if (GPortName.IsEmpty())
		{
			GPortName = MachineWords(World, Eye, Forward, Pawn);
		}
	}

	bool Tick(float DeltaTime)
	{
		if (!GMark.IsEmpty() && FPlatformTime::Seconds() >= GMarkEnds)
		{
			EndMark();
		}
		UGameViewportClient* Viewport = GEngine != nullptr ? GEngine->GameViewport.Get() : nullptr;
		UWorld* World = Viewport != nullptr ? Viewport->GetWorld() : nullptr;
		APlayerController* Player = World != nullptr && World->IsGameWorld() ? World->GetFirstPlayerController() : nullptr;
		const APawn* Pawn = Player != nullptr && Player->IsA<AFGPlayerController>() ? Player->GetPawn() : nullptr;
		if (Pawn == nullptr)
		{
			GPlayer.Reset();
			GLabels.Reset();
			GPortName.Reset();
			return true;
		}
		GPlayer = Player;
		if (!GLayer.IsValid())
		{
			// The viewport drops its widgets when the world changes; a new world gets a new layer.
			TSharedRef<SSlgHintLayer> Layer = SNew(SSlgHintLayer);
			Viewport->AddViewportWidgetContent(Layer, 5);
			GLayer = Layer;
		}
		ScanPieces(World, Player, Pawn);
		return true;
	}
}

namespace SatisfactoryLogicHint
{
	void Startup()
	{
		if (!IsRunningDedicatedServer() && !IsRunningCommandlet())
		{
			SlgHintLocal::GTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&SlgHintLocal::Tick),
				SlgHintLocal::ScanSeconds);
			SlgHintLocal::GKeyTicker = FTSTicker::GetCoreTicker().AddTicker(
				FTickerDelegate::CreateStatic(&SlgHintLocal::TickNameKey));
		}
	}

	void Shutdown()
	{
		if (SlgHintLocal::GTicker.IsValid())
		{
			FTSTicker::GetCoreTicker().RemoveTicker(SlgHintLocal::GTicker);
			SlgHintLocal::GTicker.Reset();
		}
		if (SlgHintLocal::GKeyTicker.IsValid())
		{
			FTSTicker::GetCoreTicker().RemoveTicker(SlgHintLocal::GKeyTicker);
			SlgHintLocal::GKeyTicker.Reset();
		}
	}

	void ShowResult(ESlgResult Result, int64 Detail)
	{
		SlgHintLocal::GResult = SlgText::ResultSentence(Result, Detail);
		SlgHintLocal::GResultEnds = FPlatformTime::Seconds() + SlgHintLocal::ResultSeconds;
	}

	void Mark(const FVector& Place, AActor* Thing, const FString& Words)
	{
		SlgHintLocal::EndMark();
		SlgHintLocal::GMark = Words;
		SlgHintLocal::GMarkPlace = Place;
		SlgHintLocal::GMarkEnds = FPlatformTime::Seconds() + SlgHintLocal::MarkSeconds;
		SlgHintLocal::GMarked = Thing;
		SlgHintLocal::LightUp(Thing, true);
	}
}
