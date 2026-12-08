#include "SatisfactoryLogicPanel.h"

#include "SatisfactoryLogicRemoteCallObject.h"
#include "Brushes/SlateColorBrush.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "FGPlayerController.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Input/Events.h"
#include "Input/Reply.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	class SSlgPanel;

	/** The open panel, the widget added to the viewport and where it went; all weak, the viewport owns the widgets. */
	TWeakPtr<SSlgPanel> GPanel;
	TWeakPtr<SWidget> GRoot;
	TWeakObjectPtr<UGameViewportClient> GViewport;
	TWeakObjectPtr<APlayerController> GController;

	constexpr float LiveRefreshSeconds = 1.0f;

	/** A flat colour brush needs no texture, so the panel does not depend on which engine images the game ships. */
	const FSlateBrush* FlatBrush()
	{
		static const FSlateColorBrush Brush(FLinearColor::White);
		return &Brush;
	}

	FSlateFontInfo Font(const ANSICHAR* Typeface, int32 Size)
	{
		return FCoreStyle::GetDefaultFontStyle(Typeface, Size);
	}

	class SSlgPanel : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SSlgPanel) {}
			SLATE_ARGUMENT(TWeakObjectPtr<USatisfactoryLogicRemoteCallObject>, Remote)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			Remote = InArgs._Remote;
			const FLinearColor TextColor(0.92f, 0.92f, 0.92f);
			const FLinearColor Heading(1.0f, 0.62f, 0.2f);

			TSharedRef<SHorizontalBox> Buttons = SNew(SHorizontalBox);
			const TCHAR* const Commands[][2] = {
				{TEXT("List"), TEXT("list")},
				{TEXT("Status"), TEXT("status")},
				{TEXT("Near"), TEXT("near")},
				{TEXT("Look"), TEXT("look")},
				{TEXT("Templates"), TEXT("templates")},
				{TEXT("Help"), TEXT("help")},
			};
			for (const auto& Entry : Commands)
			{
				const FString Command = Entry[1];
				Buttons->AddSlot().AutoWidth().Padding(0.0f, 0.0f, 6.0f, 0.0f)
				[
					SNew(SButton)
					.Text(FText::FromString(Entry[0]))
					.OnClicked_Lambda([this, Command]() { Send(Command, false); return FReply::Handled(); })
				];
			}
			Buttons->AddSlot().FillWidth(1.0f) [ SNew(SBox) ];
			Buttons->AddSlot().AutoWidth()
			[
				SNew(SButton)
				.Text(FText::FromString(TEXT("Close")))
				.OnClicked_Lambda([]() { SatisfactoryLogicPanel::Close(); return FReply::Handled(); })
			];

			ChildSlot
			[
				SNew(SBorder)
				.BorderImage(FlatBrush())
				.BorderBackgroundColor(FLinearColor(0.03f, 0.03f, 0.04f, 0.94f))
				.Padding(14.0f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 8.0f)
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("Satisfactory Logic")))
						.Font(Font("Bold", 18))
						.ColorAndOpacity(Heading)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 8.0f)
					[
						Buttons
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("Live values (every second)")))
						.Font(Font("Bold", 11))
						.ColorAndOpacity(Heading)
					]
					+ SVerticalBox::Slot().FillHeight(0.4f).Padding(0.0f, 2.0f, 0.0f, 8.0f)
					[
						SNew(SScrollBox)
						+ SScrollBox::Slot()
						[
							SAssignNew(Live, STextBlock)
							.Text(FText::FromString(TEXT("...")))
							.Font(Font("Regular", 10))
							.ColorAndOpacity(TextColor)
							.AutoWrapText(true)
						]
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("Output")))
						.Font(Font("Bold", 11))
						.ColorAndOpacity(Heading)
					]
					+ SVerticalBox::Slot().FillHeight(0.6f).Padding(0.0f, 2.0f, 0.0f, 8.0f)
					[
						SAssignNew(OutputScroll, SScrollBox)
						+ SScrollBox::Slot()
						[
							SAssignNew(Output, STextBlock)
							.Text(FText::GetEmpty())
							.Font(Font("Regular", 10))
							.ColorAndOpacity(TextColor)
							.AutoWrapText(true)
						]
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 6.0f, 0.0f)
						[
							SNew(STextBlock)
							.Text(FText::FromString(TEXT("/logic")))
							.Font(Font("Bold", 11))
							.ColorAndOpacity(TextColor)
						]
						+ SHorizontalBox::Slot().FillWidth(1.0f)
						[
							SAssignNew(Input, SEditableTextBox)
							.HintText(FText::FromString(TEXT("a command, e.g. add and 2   (Enter runs it, Esc closes the panel)")))
							.ClearKeyboardFocusOnCommit(false)
							.OnTextCommitted(this, &SSlgPanel::OnCommitted)
						]
					]
				]
			];

			RegisterActiveTimer(LiveRefreshSeconds, FWidgetActiveTimerDelegate::CreateSP(this, &SSlgPanel::RefreshLive));
		}

		TSharedPtr<SEditableTextBox> GetInput() const { return Input; }

		void Send(const FString& Line, bool bLive)
		{
			USatisfactoryLogicRemoteCallObject* Link = Remote.Get();
			if (Link == nullptr)
			{
				SatisfactoryLogicPanel::Close();
				return;
			}
			if (Line.Len() > 1000)
			{
				Output->SetText(FText::FromString(TEXT("Command too long.")));
				return;
			}
			if (!bLive)
			{
				LastCommand = Line;
			}
			Link->Server_Run(Line, bLive);
		}

		void SetLines(const TArray<FString>& Lines, bool bLive)
		{
			if (bLive)
			{
				Live->SetText(FText::FromString(FString::Join(Lines, TEXT("\n"))));
				return;
			}
			FString Shown = FString::Printf(TEXT("> /logic %s\n"), *LastCommand);
			Shown += FString::Join(Lines, TEXT("\n"));
			Output->SetText(FText::FromString(Shown));
			OutputScroll->ScrollToStart();
		}

		virtual bool SupportsKeyboardFocus() const override { return true; }

		virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override
		{
			if (InKeyEvent.GetKey() == EKeys::Escape)
			{
				SatisfactoryLogicPanel::Close();
				return FReply::Handled();
			}
			return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
		}

	private:
		void OnCommitted(const FText& NewText, ETextCommit::Type CommitType)
		{
			if (CommitType != ETextCommit::OnEnter)
			{
				return;
			}
			const FString Line = NewText.ToString().TrimStartAndEnd();
			Input->SetText(FText::GetEmpty());
			if (!Line.IsEmpty())
			{
				Send(Line, false);
			}
		}

		EActiveTimerReturnType RefreshLive(double CurrentTime, float DeltaTime)
		{
			Send(TEXT("values"), true);
			return EActiveTimerReturnType::Continue;
		}

		TWeakObjectPtr<USatisfactoryLogicRemoteCallObject> Remote;
		TSharedPtr<STextBlock> Live;
		TSharedPtr<STextBlock> Output;
		TSharedPtr<SScrollBox> OutputScroll;
		TSharedPtr<SEditableTextBox> Input;
		FString LastCommand;
	};
}

namespace SatisfactoryLogicPanel
{
	void Open(USatisfactoryLogicRemoteCallObject* Remote)
	{
		if (IsRunningDedicatedServer() || Remote == nullptr)
		{
			return;
		}
		AFGPlayerController* Controller = Remote->GetOwnerPlayerController();
		UWorld* World = Controller != nullptr ? Controller->GetWorld() : nullptr;
		UGameViewportClient* Viewport = World != nullptr ? World->GetGameViewport() : nullptr;
		if (Controller == nullptr || !Controller->IsLocalController() || Viewport == nullptr)
		{
			return;
		}

		TSharedPtr<SSlgPanel> Panel = GPanel.Pin();
		if (!Panel.IsValid())
		{
			Panel = SNew(SSlgPanel).Remote(Remote);
			TSharedRef<SWidget> Root =
				SNew(SBox)
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				[
					SNew(SBox)
					.WidthOverride(920.0f)
					.HeightOverride(660.0f)
					[
						Panel.ToSharedRef()
					]
				];
			Viewport->AddViewportWidgetContent(Root, 100);
			GPanel = Panel;
			GRoot = Root;
			GViewport = Viewport;
			GController = Controller;
			Panel->Send(TEXT("list"), false);
			Panel->Send(TEXT("values"), true);
		}

		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(Panel->GetInput());
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Controller->SetInputMode(Mode);
		Controller->SetShowMouseCursor(true);
		Controller->FlushPressedKeys();
	}

	void ShowReply(const TArray<FString>& Lines, bool bLive)
	{
		if (TSharedPtr<SSlgPanel> Panel = GPanel.Pin())
		{
			Panel->SetLines(Lines, bLive);
		}
	}

	void Close()
	{
		TSharedPtr<SWidget> Root = GRoot.Pin();
		UGameViewportClient* Viewport = GViewport.Get();
		if (Root.IsValid() && Viewport != nullptr)
		{
			Viewport->RemoveViewportWidgetContent(Root.ToSharedRef());
		}
		if (APlayerController* Controller = GController.Get())
		{
			Controller->SetInputMode(FInputModeGameOnly());
			Controller->SetShowMouseCursor(false);
			Controller->FlushPressedKeys();
		}
		GPanel.Reset();
		GRoot.Reset();
		GViewport.Reset();
		GController.Reset();
	}
}
