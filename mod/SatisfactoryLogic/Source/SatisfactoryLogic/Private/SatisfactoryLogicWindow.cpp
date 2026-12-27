#include "SatisfactoryLogicWindow.h"

#include "SatisfactoryLogicBuildables.h"
#include "SatisfactoryLogicNet.h"
#include "SatisfactoryLogicPanel.h"
#include "SatisfactoryLogicRemoteCallObject.h"
#include "SatisfactoryLogicText.h"
#include "SatisfactoryLogicWidgets.h"
#include "Buildables/FGBuildable.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FGCharacterBase.h"
#include "FGPlayerController.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "TimerManager.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

namespace SlgWindowLocal
{
	using namespace SlgWidgets;

	constexpr float RefreshSeconds = 0.25f;
	/** The server forgets a viewer after 6 seconds without this. */
	constexpr double LeaseSeconds = 3.0;

	struct FPage
	{
		enum class EKind : uint8 { Piece, Part, Parts, Console, Machine };
		EKind Kind = EKind::Parts;
		TWeakObjectPtr<ASatisfactoryLogicGate> Piece;
		TWeakObjectPtr<AFGBuildable> Machine;
		int64 PartId = 0;
	};

	/** A dead character stays with its controller until it respawns or is revived, so the pawn alone does not tell. */
	bool IsPawnAlive(const APawn* Pawn)
	{
		const AFGCharacterBase* Character = Cast<AFGCharacterBase>(Pawn);
		return Pawn != nullptr && (Character == nullptr || Character->IsAliveAndWell());
	}

	class SSlgHost;
	TWeakPtr<SSlgHost> GHost;
	TWeakObjectPtr<UGameViewportClient> GViewport;
	TWeakObjectPtr<AFGPlayerController> GController;

	/** Fills the whole screen: a click beside the panel must not hand the keyboard back to the game, or Esc would be lost. */
	class SSlgHost : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SSlgHost) {}
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs, AFGPlayerController* InController, const FPage& InPage)
		{
			Controller = InController;
			Pawn = InController->GetPawn();
			Page = InPage;
			ChildSlot
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				SNew(SBox)
				.WidthOverride(920.0f)
				.HeightOverride(660.0f)
				[
					SNew(SBorder)
					.BorderImage(FlatBrush())
					.BorderBackgroundColor(FSlateColor(BackColor))
					.Padding(FMargin(14.0f))
					[
						SAssignNew(Frame, SBox)
					]
				]
			];
			Rebuild();
			RegisterActiveTimer(RefreshSeconds, FWidgetActiveTimerDelegate::CreateSP(this, &SSlgHost::OnTimer));
		}

		void SetPage(const FPage& InPage)
		{
			Page = InPage;
			Rebuild();
			TakeFocus();
		}

		void TakeFocus()
		{
			TSharedPtr<SWidget> Target = Content.IsValid() ? Content->GetFocusTarget() : nullptr;
			FSlateApplication::Get().SetKeyboardFocus(Target.IsValid() ? Target : TSharedPtr<SWidget>(AsShared()),
				EFocusCause::SetDirectly);
		}

		virtual bool SupportsKeyboardFocus() const override { return true; }

		/** Before the focused widget sees the key, so that a text box cannot swallow Esc. */
		virtual FReply OnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override
		{
			if (InKeyEvent.GetKey() == EKeys::Escape)
			{
				SatisfactoryLogicUi::Close();
				return FReply::Handled();
			}
			return SCompoundWidget::OnPreviewKeyDown(MyGeometry, InKeyEvent);
		}

		virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override
		{
			return FReply::Handled().SetUserFocus(AsShared(), EFocusCause::Mouse);
		}

	private:
		USatisfactoryLogicNet* GetNet() const
		{
			AFGPlayerController* Player = Controller.Get();
			return Player != nullptr ? Player->GetRemoteCallObjectOfClass<USatisfactoryLogicNet>() : nullptr;
		}

		void Rebuild()
		{
			Content.Reset();
			Renew();
			TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
			TSharedRef<SHorizontalBox> Bar = SNew(SHorizontalBox);
			Bar->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center)
			[
				Text(SlgText::Str(ESlgText::WindowTitle), HeadingColor, 18, "Bold")
			];
			for (const bool bSpanish : { true, false })
			{
				Bar->AddSlot().AutoWidth().Padding(0.0f, 0.0f, 4.0f, 0.0f)
				[
					Button(bSpanish ? TEXT("ES") : TEXT("EN"), [this, bSpanish]() { ChooseLanguage(bSpanish); },
						SlgText::IsLanguageChosen() && SlgText::IsSpanish() == bSpanish)
				];
			}
			Bar->AddSlot().AutoWidth().Padding(8.0f, 0.0f, 0.0f, 0.0f)
			[
				Button(TEXT("  X  "), []() { SatisfactoryLogicUi::Close(); })
			];
			Box->AddSlot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 8.0f) [ Bar ];

			AFGPlayerController* Player = Controller.Get();
			if (!SlgText::IsLanguageChosen())
			{
				// Asked once, in both languages because nobody knows yet which one is the right one.
				Box->AddSlot().AutoHeight().Padding(0.0f, 40.0f, 0.0f, 12.0f)
				[
					Text(TEXT("¿En qué idioma quieres las ventanas?  /  Which language do you want in the windows?"), TextColor, 14)
				];
				Box->AddSlot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 10.0f, 0.0f)
					[
						Button(TEXT("  Español  "), [this]() { ChooseLanguage(true); })
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						Button(TEXT("  English  "), [this]() { ChooseLanguage(false); })
					]
				];
			}
			else if (Player != nullptr)
			{
				if (Page.Kind == FPage::EKind::Parts || Page.Kind == FPage::EKind::Console)
				{
					const bool bConsole = Page.Kind == FPage::EKind::Console;
					Box->AddSlot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 8.0f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 6.0f, 0.0f)
						[
							Button(SlgText::Str(ESlgText::TabParts), [this]() { ShowTab(FPage::EKind::Parts); }, !bConsole)
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							Button(SlgText::Str(ESlgText::TabAdvanced), [this]() { ShowTab(FPage::EKind::Console); }, bConsole)
						]
					];
				}
				switch (Page.Kind)
				{
				case FPage::EKind::Piece:
				case FPage::EKind::Part:
					Content = SatisfactoryLogicUi::MakePiecePage(GetNet(), Player, Page.Piece.Get(), Page.PartId);
					break;
				case FPage::EKind::Machine:
					Content = SatisfactoryLogicUi::MakeNamePage(GetNet(), Page.Machine.Get());
					break;
				case FPage::EKind::Parts:
					Content = SatisfactoryLogicUi::MakePartsPage(GetNet(), Player);
					break;
				case FPage::EKind::Console:
					Content = SatisfactoryLogicPanel::MakePage(Player->GetRemoteCallObjectOfClass<USatisfactoryLogicRemoteCallObject>());
					break;
				}
				Box->AddSlot().FillHeight(1.0f) [ Content.ToSharedRef() ];
			}
			Frame->SetContent(Box);
		}

		void ChooseLanguage(bool bSpanish)
		{
			SlgText::ChooseLanguage(bSpanish);
			Rebuild();
			TakeFocus();
		}

		void ShowTab(FPage::EKind Kind)
		{
			FPage Next;
			Next.Kind = Kind;
			SetPage(Next);
		}

		void Renew()
		{
			const double Now = FPlatformTime::Seconds();
			if (LastLease >= 0.0 && Now - LastLease < LeaseSeconds)
			{
				return;
			}
			if (USatisfactoryLogicNet* Net = GetNet())
			{
				LastLease = Now;
				Net->Server_WatchCircuit(true);
			}
		}

		EActiveTimerReturnType OnTimer(double CurrentTime, float DeltaTime)
		{
			const AFGPlayerController* Player = Controller.Get();
			// Died, respawned, entered a vehicle or left the world: this window belongs to a moment that is over.
			const bool bSamePawn = Player != nullptr && Pawn.IsValid() && Player->GetPawn() == Pawn.Get();
			const bool bPieceGone = Page.Kind == FPage::EKind::Piece && !IsValid(Page.Piece.Get());
			if (!bSamePawn || !IsPawnAlive(Pawn.Get()) || bPieceGone || (Content.IsValid() && !Content->IsStillThere()))
			{
				SatisfactoryLogicUi::Close();
				return EActiveTimerReturnType::Stop;
			}
			Renew();
			if (Content.IsValid())
			{
				Content->Refresh();
			}
			// A page that redraws itself can take the focused button away, and Esc must always work.
			if (!HasAnyUserFocusOrFocusedDescendants())
			{
				TakeFocus();
			}
			return EActiveTimerReturnType::Continue;
		}

		TWeakObjectPtr<AFGPlayerController> Controller;
		TWeakObjectPtr<APawn> Pawn;
		FPage Page;
		TSharedPtr<SBox> Frame;
		TSharedPtr<SSlgPage> Content;
		double LastLease = -1.0;
	};

	void OpenNow(AFGPlayerController* Controller, const FPage& Page)
	{
		UWorld* World = Controller->GetWorld();
		UGameViewportClient* Viewport = World != nullptr ? World->GetGameViewport() : nullptr;
		if (!Controller->IsLocalController() || Viewport == nullptr || !IsPawnAlive(Controller->GetPawn()))
		{
			return;
		}
		if (TSharedPtr<SSlgHost> Open = GHost.Pin(); Open.IsValid() && GController.Get() == Controller)
		{
			Open->SetPage(Page);
			return;
		}
		SatisfactoryLogicUi::Close();

		TSharedRef<SSlgHost> Host = SNew(SSlgHost, Controller, Page);
		Viewport->AddViewportWidgetContent(Host, 100);
		GHost = Host;
		GViewport = Viewport;
		GController = Controller;

		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(Host);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Controller->SetInputMode(Mode);
		Controller->SetShowMouseCursor(true);
		Controller->FlushPressedKeys();
		Host->TakeFocus();
	}

	/** The use key and the buttons run inside the handling of their own event; the window changes one tick later. */
	void OpenLater(AFGPlayerController* Controller, const FPage& Page)
	{
		if (IsRunningDedicatedServer() || !IsValid(Controller) || !Controller->IsLocalController())
		{
			return;
		}
		const TWeakObjectPtr<AFGPlayerController> Weak = Controller;
		Controller->GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateLambda([Weak, Page]()
		{
			if (AFGPlayerController* Player = Weak.Get())
			{
				OpenNow(Player, Page);
			}
		}));
	}
}

namespace SatisfactoryLogicUi
{
	void OpenPiece(ASatisfactoryLogicGate* Piece, AFGPlayerController* Controller)
	{
		SlgWindowLocal::FPage Page;
		Page.Kind = SlgWindowLocal::FPage::EKind::Piece;
		Page.Piece = Piece;
		SlgWindowLocal::OpenLater(Controller, Page);
	}

	void OpenPart(int64 PartId, AFGPlayerController* Controller)
	{
		SlgWindowLocal::FPage Page;
		Page.Kind = SlgWindowLocal::FPage::EKind::Part;
		Page.PartId = PartId;
		SlgWindowLocal::OpenLater(Controller, Page);
	}

	void OpenMachine(AFGBuildable* Machine, AFGPlayerController* Controller)
	{
		SlgWindowLocal::FPage Page;
		Page.Kind = SlgWindowLocal::FPage::EKind::Machine;
		Page.Machine = Machine;
		SlgWindowLocal::OpenLater(Controller, Page);
	}

	void OpenTerminal(AFGPlayerController* Controller, bool bAdvanced)
	{
		SlgWindowLocal::FPage Page;
		Page.Kind = bAdvanced ? SlgWindowLocal::FPage::EKind::Console : SlgWindowLocal::FPage::EKind::Parts;
		SlgWindowLocal::OpenLater(Controller, Page);
	}

	bool IsOpen()
	{
		return SlgWindowLocal::GHost.IsValid();
	}

	void Close()
	{
		TSharedPtr<SlgWindowLocal::SSlgHost> Host = SlgWindowLocal::GHost.Pin();
		if (!Host.IsValid())
		{
			return;
		}
		// Reset first: removing the widget can come back here.
		SlgWindowLocal::GHost.Reset();
		if (UGameViewportClient* Viewport = SlgWindowLocal::GViewport.Get())
		{
			Viewport->RemoveViewportWidgetContent(Host.ToSharedRef());
		}
		if (AFGPlayerController* Controller = SlgWindowLocal::GController.Get())
		{
			Controller->SetInputMode(FInputModeGameOnly());
			Controller->SetShowMouseCursor(false);
			Controller->FlushPressedKeys();
			if (USatisfactoryLogicNet* Net = Controller->GetRemoteCallObjectOfClass<USatisfactoryLogicNet>())
			{
				Net->Server_WatchCircuit(false);
			}
		}
		SlgWindowLocal::GViewport.Reset();
		SlgWindowLocal::GController.Reset();
	}

	ASatisfactoryLogicGate* FindLocalPiece(const UWorld* World, int64 PartId)
	{
		if (World != nullptr && PartId > 0)
		{
			for (TActorIterator<ASatisfactoryLogicGate> It(World); It; ++It)
			{
				if (static_cast<int64>(It->GetPartId()) == PartId)
				{
					return *It;
				}
			}
		}
		return nullptr;
	}
}
