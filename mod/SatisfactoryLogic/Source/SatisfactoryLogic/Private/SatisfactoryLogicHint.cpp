#include "SatisfactoryLogicHint.h"

#include "SatisfactoryLogicBuildables.h"
#include "SatisfactoryLogicCableHologram.h"
#include "SatisfactoryLogicText.h"
#include "SatisfactoryLogicWidgets.h"
#include "SatisfactoryLogicWindow.h"
#include "CollisionQueryParams.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FGPlayerController.h"
#include "GameFramework/Pawn.h"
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
	TWeakPtr<SWidget> GLayer;
	TWeakObjectPtr<APlayerController> GPlayer;
	FTSTicker::FDelegateHandle GTicker;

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
			Label.Words = SlgText::ShortLabel(Piece->GetPieceKind(), Piece->GetView());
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
	}

	bool Tick(float DeltaTime)
	{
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
		}
	}

	void Shutdown()
	{
		if (SlgHintLocal::GTicker.IsValid())
		{
			FTSTicker::GetCoreTicker().RemoveTicker(SlgHintLocal::GTicker);
			SlgHintLocal::GTicker.Reset();
		}
	}

	void ShowResult(ESlgResult Result, int64 Detail)
	{
		SlgHintLocal::GResult = SlgText::ResultSentence(Result, Detail);
		SlgHintLocal::GResultEnds = FPlatformTime::Seconds() + SlgHintLocal::ResultSeconds;
	}
}
