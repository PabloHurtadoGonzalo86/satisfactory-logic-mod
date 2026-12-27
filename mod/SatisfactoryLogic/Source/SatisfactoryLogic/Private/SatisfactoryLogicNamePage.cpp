// 1.2.1: the page that names one machine, opened by looking at it. The machine does not need a part that uses it.

#include "SatisfactoryLogicHint.h"
#include "SatisfactoryLogicNet.h"
#include "SatisfactoryLogicText.h"
#include "SatisfactoryLogicWidgets.h"
#include "SatisfactoryLogicWindow.h"
#include "Buildables/FGBuildable.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"

namespace SlgNamePageLocal
{
	using namespace SlgWidgets;

	class SSlgNamePage : public SSlgPage
	{
	public:
		SLATE_BEGIN_ARGS(SSlgNamePage) {}
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs, USatisfactoryLogicNet* InNet, AFGBuildable* InMachine)
		{
			Net = InNet;
			Machine = InMachine;
			const FString Type = InMachine != nullptr ? SlgText::BuildingName(InMachine->GetClass()) : FString();
			ChildSlot
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					Text(Type, TextColor, 16, "Bold")
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 14.0f, 0.0f, 4.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SBox).WidthOverride(210.0f) [ Text(SlgText::Str(ESlgText::NameMachine) + TEXT(":")) ]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SBox).WidthOverride(360.0f)
						[
							SAssignNew(Box, SEditableTextBox)
							.HintText(SlgText::Get(ESlgText::NameHint))
							.OnTextChanged_Lambda([this](const FText&) { bTyped |= !bFilling; })
							.OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type How)
							{
								if (How == ETextCommit::OnEnter)
								{
									Save();
								}
							})
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(6.0f, 0.0f, 0.0f, 0.0f)
					[
						SNew(SButton)
						.Text(SlgText::Get(ESlgText::Save))
						.IsEnabled_Lambda([this]() { return bKnown && SaveRequest == 0; })
						.OnClicked_Lambda([this]() { Save(); return FReply::Handled(); })
					]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					Text(SlgText::Str(ESlgText::NamePageHelp), DimColor)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 10.0f, 0.0f, 0.0f)
				[
					SNew(STextBlock)
					.Font(Font("Bold", 12))
					.AutoWrapText(true)
					.ColorAndOpacity(FSlateColor(WarningColor))
					.Text_Lambda([this]() { return FText::FromString(Message); })
				]
			];
			Message = SlgText::Str(InNet != nullptr ? ESlgText::Loading : ESlgText::NoAnswerYet);
			if (InNet != nullptr)
			{
				InNet->OnResult.AddSP(this, &SSlgNamePage::OnResult);
				InNet->OnMachineName.AddSP(this, &SSlgNamePage::OnMachineName);
				AskRequest = InNet->NextRequestId();
				InNet->Server_AskMachineName(InMachine, AskRequest);
			}
		}

		virtual bool IsStillThere() const override { return IsValid(Machine.Get()); }
		virtual TSharedPtr<SWidget> GetFocusTarget() const override { return Box; }

	private:
		void Save()
		{
			USatisfactoryLogicNet* Link = Net.Get();
			// Not before the name it has now is known: an empty box would take away a name the player has never seen.
			if (Link == nullptr || !bKnown || SaveRequest != 0 || !IsValid(Machine.Get()))
			{
				return;
			}
			Message.Reset();
			SaveRequest = Link->NextRequestId();
			Link->Server_NameMachine(Machine.Get(), Box->GetText().ToString(), SaveRequest);
		}

		void OnMachineName(int32 RequestId, const FString& Name)
		{
			if (RequestId != AskRequest)
			{
				return;
			}
			bKnown = true;
			Message.Reset();
			// An empty box was emptied before this name could be seen, so that does not mean "take it away".
			if (!bTyped || Box->GetText().ToString().TrimStartAndEnd().IsEmpty())
			{
				bFilling = true;
				Box->SetText(FText::FromString(Name));
				bFilling = false;
			}
		}

		void OnResult(int32 RequestId, ESlgResult Result, int64 Detail)
		{
			if (RequestId == 0 || (RequestId != AskRequest && RequestId != SaveRequest))
			{
				return;
			}
			const bool bSaved = RequestId == SaveRequest && Result == ESlgResult::Ok;
			SaveRequest = 0;
			if (bSaved)
			{
				SatisfactoryLogicHint::ShowResult(Result, Detail);
				SatisfactoryLogicUi::Close(); // this page ends with it
				return;
			}
			Message = SlgText::ResultSentence(Result, Detail);
		}

		TWeakObjectPtr<USatisfactoryLogicNet> Net;
		TWeakObjectPtr<AFGBuildable> Machine;
		TSharedPtr<SEditableTextBox> Box;
		FString Message;
		int32 AskRequest = 0;
		int32 SaveRequest = 0;
		/** The server has said which name it has now. */
		bool bKnown = false;
		bool bTyped = false;
		bool bFilling = false;
	};
}

TSharedRef<SlgWidgets::SSlgPage> SatisfactoryLogicUi::MakeNamePage(USatisfactoryLogicNet* Net, AFGBuildable* Machine)
{
	return SNew(SlgNamePageLocal::SSlgNamePage, Net, Machine);
}
