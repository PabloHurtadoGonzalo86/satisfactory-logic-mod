#include "SatisfactoryLogicPanel.h"

#include "SatisfactoryLogicRemoteCallObject.h"
#include "SatisfactoryLogicText.h"
#include "SatisfactoryLogicWidgets.h"
#include "SatisfactoryLogicWindow.h"
#include "FGPlayerController.h"
#include "Input/Reply.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"

namespace SlgPanelLocal
{
	using namespace SlgWidgets;

	class SSlgPanel;

	/** The console on screen, if any; weak, the window owns it. */
	TWeakPtr<SSlgPanel> GPanel;

	constexpr float LiveRefreshSeconds = 1.0f;

	class SSlgPanel : public SSlgPage
	{
	public:
		SLATE_BEGIN_ARGS(SSlgPanel) {}
			SLATE_ARGUMENT(TWeakObjectPtr<USatisfactoryLogicRemoteCallObject>, Remote)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			Remote = InArgs._Remote;
			TSharedRef<SHorizontalBox> Buttons = SNew(SHorizontalBox);
			struct FShortcut
			{
				ESlgText Caption;
				const TCHAR* Command;
			};
			const FShortcut Shortcuts[] = {
				{ESlgText::ConsoleList, TEXT("list")},
				{ESlgText::ConsoleStatus, TEXT("status")},
				{ESlgText::ConsoleNear, TEXT("near")},
				{ESlgText::ConsoleLook, TEXT("look")},
				{ESlgText::ConsoleTemplates, TEXT("templates")},
				{ESlgText::ConsoleHelp, TEXT("help")},
			};
			for (const FShortcut& Entry : Shortcuts)
			{
				const FString Command = Entry.Command;
				Buttons->AddSlot().AutoWidth().Padding(0.0f, 0.0f, 6.0f, 0.0f)
				[
					SNew(SButton)
					.Text(SlgText::Get(Entry.Caption))
					.OnClicked_Lambda([this, Command]() { Send(Command, false); return FReply::Handled(); })
				];
			}

			ChildSlot
			[
				SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 8.0f)
					[
						Buttons
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Text(SlgText::Get(ESlgText::ConsoleLive))
						.Font(Font("Bold", 11))
						.ColorAndOpacity(HeadingColor)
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
						.Text(SlgText::Get(ESlgText::ConsoleAnswer))
						.Font(Font("Bold", 11))
						.ColorAndOpacity(HeadingColor)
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
							.HintText(SlgText::Get(ESlgText::ConsoleHint))
							.ClearKeyboardFocusOnCommit(false)
							.OnTextCommitted(this, &SSlgPanel::OnCommitted)
						]
					]
			];

			RegisterActiveTimer(LiveRefreshSeconds, FWidgetActiveTimerDelegate::CreateSP(this, &SSlgPanel::RefreshLive));
		}

		virtual TSharedPtr<SWidget> GetFocusTarget() const override { return Input; }

		void Send(const FString& Line, bool bLive)
		{
			USatisfactoryLogicRemoteCallObject* Link = Remote.Get();
			if (Link == nullptr)
			{
				SatisfactoryLogicUi::Close();
				return;
			}
			if (Line.Len() > 1000)
			{
				Output->SetText(SlgText::Get(ESlgText::ConsoleTooLong));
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
		if (!IsRunningDedicatedServer() && Remote != nullptr)
		{
			SatisfactoryLogicUi::OpenTerminal(Remote->GetOwnerPlayerController(), true);
		}
	}

	TSharedRef<SlgWidgets::SSlgPage> MakePage(USatisfactoryLogicRemoteCallObject* Remote)
	{
		TSharedRef<SlgPanelLocal::SSlgPanel> Panel = SNew(SlgPanelLocal::SSlgPanel).Remote(Remote);
		SlgPanelLocal::GPanel = Panel;
		if (Remote != nullptr)
		{
			Panel->Send(TEXT("list"), false);
			Panel->Send(TEXT("values"), true);
		}
		return Panel;
	}

	void ShowReply(const TArray<FString>& Lines, bool bLive)
	{
		if (TSharedPtr<SlgPanelLocal::SSlgPanel> Panel = SlgPanelLocal::GPanel.Pin())
		{
			Panel->SetLines(Lines, bLive);
		}
	}
}
