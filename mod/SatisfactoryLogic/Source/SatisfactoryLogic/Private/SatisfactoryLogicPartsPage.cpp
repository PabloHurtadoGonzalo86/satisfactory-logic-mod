// The first tab of the Terminal: every part of the circuit in one list, with its state as it changes. A part that has no
// building (the circuits made with /logic) can be opened and deleted here; it is the only place where it can be seen.

#include "SatisfactoryLogicBuildables.h"
#include "SatisfactoryLogicNet.h"
#include "SatisfactoryLogicText.h"
#include "SatisfactoryLogicWidgets.h"
#include "SatisfactoryLogicWindow.h"
#include "FGPlayerController.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"

namespace SlgPartsPageLocal
{
	using namespace SlgWidgets;

	/** Enough for any circuit a person reads; more rows would only slow the window down. */
	constexpr int32 MaxRows = 500;

	class SSlgPartsPage : public SSlgPage
	{
	public:
		SLATE_BEGIN_ARGS(SSlgPartsPage) {}
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs, USatisfactoryLogicNet* InNet, AFGPlayerController* InController)
		{
			Net = InNet;
			Controller = InController;
			if (InNet != nullptr)
			{
				InNet->OnResult.AddSP(this, &SSlgPartsPage::OnResult);
			}
			// The filter stays outside of what is drawn again on every change, so typing in it is never interrupted.
			ChildSlot
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 6.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 12.0f, 0.0f)
					[
						SNew(SBox).WidthOverride(260.0f)
						[
							SNew(SEditableTextBox)
							.HintText(SlgText::Get(ESlgText::FilterHint))
							.OnTextChanged_Lambda([this](const FText& NewText) 
							{
								Filter = NewText.ToString().TrimStartAndEnd();
								Rebuild();
							})
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SCheckBox)
						.OnCheckStateChanged_Lambda([this](ECheckBoxState State) 
						{
							bOnlyProblems = State == ECheckBoxState::Checked;
							Rebuild();
						})
						[
							Text(SlgText::Str(ESlgText::OnlyProblems))
						]
					]
				]
				+ SVerticalBox::Slot().FillHeight(1.0f) [ SAssignNew(Scroll, SScrollBox) ]
			];
			Rebuild();
		}

		virtual void Refresh() override
		{
			if (CurrentRevision() != ShownRevision)
			{
				Rebuild();
			}
		}

	private:
		int32 CurrentRevision() const
		{
			const USatisfactoryLogicNet* Link = Net.Get();
			return Link != nullptr && Link->GetCircuit().bReady ? Link->GetCircuit().Revision : 0;
		}

		void OnResult(int32 RequestId, ESlgResult Result, int64 Detail)
		{
			Message = Result == ESlgResult::Ok ? FString() : SlgText::ResultSentence(Result, Detail);
			Rebuild();
		}

		/** By position: the values come in the order of the parts, and a list of 500 is not searched for every row. */
		int32 ValueAt(int32 Index) const
		{
			const USatisfactoryLogicNet* Link = Net.Get();
			if (Link == nullptr || CurrentRevision() != ShownRevision || !Link->GetCircuit().Values.IsValidIndex(Index))
			{
				return -1;
			}
			return static_cast<int32>(Link->GetCircuit().Values[Index]);
		}

		void Rebuild()
		{
			ShownRevision = CurrentRevision();
			TSharedRef<SVerticalBox> Lines = SNew(SVerticalBox);
			const USatisfactoryLogicNet* Link = Net.Get();
			if (!Message.IsEmpty())
			{
				Lines->AddSlot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 6.0f) [ Text(Message, WarningColor, 12, "Bold") ];
			}
			if (Link == nullptr || !Link->GetCircuit().bReady)
			{
				Lines->AddSlot().AutoHeight() [ Text(SlgText::Str(ESlgText::NoAnswerYet), DimColor) ];
			}
			else if (Link->GetCircuit().RunState != ESlgResult::Ok)
			{
				// The list is empty because the logic does not run, not because the circuit is gone.
				Lines->AddSlot().AutoHeight() [ Text(SlgText::RunStateSentence(Link->GetCircuit().RunState), WarningColor, 12) ];
			}
			else
			{
				const FSlgCircuitView& Circuit = Link->GetCircuit();
				const int32 Total = Circuit.Parts.Num();
				Lines->AddSlot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 6.0f)
				[
					Heading(Total == 0 ? SlgText::Str(ESlgText::NoParts)
						: SlgText::Fill(ESlgText::PartsHeader, FString::FromInt(Total), FString::FromInt(Circuit.Wires.Num())))
				];
				int32 Shown = 0;
				bool bCut = false;
				for (int32 Index = 0; Index < Total; ++Index)
				{
					const FString About = AboutPart(Circuit.Parts[Index]);
					if (!IsWanted(Circuit.Parts[Index], About))
					{
						continue;
					}
					if (Shown == MaxRows)
					{
						bCut = true;
						break;
					}
					++Shown;
					Lines->AddSlot().AutoHeight().Padding(0.0f, 1.0f) [ PartRow(Circuit.Parts[Index], Index, About) ];
				}
				if (bCut)
				{
					Lines->AddSlot().AutoHeight()
					[
						Text(SlgText::Fill(ESlgText::ListCut, FString::FromInt(MaxRows), FString::FromInt(Total)), WarningColor)
					];
				}
			}
			Scroll->ClearChildren();
			Scroll->AddSlot() [ Lines ];
		}

		/** What it does and what is wrong with it. */
		FString AboutPart(const FSlgPartInfo& Part) const
		{
			FString About = SlgText::SettingText(Part);
			if (Part.TargetClass != nullptr)
			{
				About = SlgText::MachineTitle(Part.TargetName, Part.TargetClass.Get()) + TEXT(": ") + About;
			}
			if (Part.Status != ESlgPieceStatus::Ok)
			{
				uint8 Mask = 0;
				for (const FSlgWireInfo& Wire : Net->GetCircuit().Wires)
				{
					if (Wire.To == Part.Id && Wire.ToPin < 8)
					{
						Mask |= static_cast<uint8>(1u << Wire.ToPin);
					}
				}
				About += (About.IsEmpty() ? TEXT("") : TEXT("  -  ")) + SlgText::StatusSentence(Part.Status, SlgText::KindOfPart(Part), Mask);
			}
			if (!Part.bHasBuilding)
			{
				About += (About.IsEmpty() ? TEXT("(") : TEXT("  (")) + SlgText::Str(ESlgText::LoosePart) + TEXT(")");
			}

			return About;
		}

		static FString TitleOf(const FSlgPartInfo& Part)
		{
			const FString Title = FString::Printf(TEXT("#%lld  "), Part.Id);
			return Part.Name.IsEmpty() ? Title + SlgText::PartName(Part)
				: Title + Part.Name + TEXT(" (") + SlgText::PartName(Part) + TEXT(")");
		}

		/** What is typed above the list, and the box next to it. */
		bool IsWanted(const FSlgPartInfo& Part, const FString& About) const
		{
			if (bOnlyProblems && Part.Status == ESlgPieceStatus::Ok)
			{
				return false;
			}
			return Filter.IsEmpty() || TitleOf(Part).Contains(Filter) || About.Contains(Filter)
				|| Part.MoreMachines.ContainsByPredicate([this](const FSlgMachineInfo& Machine) { return Machine.Name.Contains(Filter); });
		}

		TSharedRef<SWidget> PartRow(const FSlgPartInfo& Part, int32 Index, const FString& About)
		{
			const int64 Id = Part.Id;
			const FString Title = TitleOf(Part);
			TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(200.0f)
					[
						Text(Title, TextColor, 11, "Bold")
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(56.0f)
					[
						SNew(STextBlock)
						.Font(Font("Bold", 11))
						.Text_Lambda([this, Index]()
						{
							const int32 Value = ValueAt(Index);
							return Value < 0 ? FText::FromString(TEXT("...")) : SlgText::Get(Value > 0 ? ESlgText::On : ESlgText::Off);
						})
						.ColorAndOpacity_Lambda([this, Index]() { return FSlateColor(ValueAt(Index) > 0 ? OnColor : DimColor); })
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
				[
					Text(About, DimColor)
				];
			Row->AddSlot().AutoWidth().Padding(6.0f, 0.0f, 0.0f, 0.0f)
			[
				Button(SlgText::Str(ESlgText::Open), [this, Id]() { OpenPart(Id); })
			];
			if (Part.bHasBuilding || !Part.TargetKey.IsEmpty())
			{
				// A part without a building has no place of its own; its machine has.
				Row->AddSlot().AutoWidth().Padding(6.0f, 0.0f, 0.0f, 0.0f)
				[
					Button(SlgText::Str(ESlgText::Locate), [this, Id, bMachine = !Part.bHasBuilding, Words = SlgText::PartTitle(Part)]()
					{
						if (USatisfactoryLogicNet* Link = Net.Get())
						{
							Link->Locate(Id, bMachine, FString(), Words);
						}
					})
				];
			}
			if (!Part.bHasBuilding && Part.bMayEdit)
			{
				const bool bAsking = AskingToDelete == Id;
				Row->AddSlot().AutoWidth().Padding(6.0f, 0.0f, 0.0f, 0.0f)
				[
					Button(bAsking ? SlgText::Fill(ESlgText::DeleteSure, FString::Printf(TEXT("%lld"), Id)) : SlgText::Str(ESlgText::DeletePart),
						[this, Id]() { Delete(Id); }, bAsking)
				];
			}
			return Row;
		}

		void OpenPart(int64 Id)
		{
			AFGPlayerController* Player = Controller.Get();
			if (Player == nullptr)
			{
				return;
			}
			if (ASatisfactoryLogicGate* Piece = SatisfactoryLogicUi::FindLocalPiece(Player->GetWorld(), Id))
			{
				SatisfactoryLogicUi::OpenPiece(Piece, Player);
			}
			else
			{
				SatisfactoryLogicUi::OpenPart(Id, Player);
			}
		}

		/** The first click asks, the second one deletes: there is no undo. */
		void Delete(int64 Id)
		{
			USatisfactoryLogicNet* Link = Net.Get();
			if (AskingToDelete != Id)
			{
				AskingToDelete = Id;
			}
			else if (Link != nullptr)
			{
				AskingToDelete = 0;
				Link->Server_DeleteLoosePart(Id, Link->NextRequestId());
			}
			Message.Reset();
			Rebuild();
		}

		TWeakObjectPtr<USatisfactoryLogicNet> Net;
		TWeakObjectPtr<AFGPlayerController> Controller;
		TSharedPtr<SScrollBox> Scroll;
		FString Filter;
		bool bOnlyProblems = false;
		int32 ShownRevision = -1;
		int64 AskingToDelete = 0;
		FString Message;
	};
}

TSharedRef<SlgWidgets::SSlgPage> SatisfactoryLogicUi::MakePartsPage(USatisfactoryLogicNet* Net, AFGPlayerController* Controller)
{
	return SNew(SlgPartsPageLocal::SSlgPartsPage, Net, Controller);
}
