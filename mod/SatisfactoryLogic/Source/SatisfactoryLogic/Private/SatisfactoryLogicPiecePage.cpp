// The page about one piece: what it is, whether it is ON, what it reads or drives, and its cables. The server decides
// everything; this page only holds the choices that have not been applied yet.

#include "SatisfactoryLogicBuildables.h"
#include "SatisfactoryLogicCable.h"
#include "SatisfactoryLogicInternal.h"
#include "SatisfactoryLogicKinds.h"
#include "SatisfactoryLogicNet.h"
#include "SatisfactoryLogicPieceParts.h"
#include "SatisfactoryLogicText.h"
#include "SatisfactoryLogicWidgets.h"
#include "SatisfactoryLogicWindow.h"
#include "Buildables/FGBuildable.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FGOutlineComponent.h"
#include "FGPlayerController.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"

namespace SlgPiecePageLocal
{
	using namespace SlgWidgets;

	/** The nearby pieces offered as the other end of a cable. */
	constexpr double PickRadius = 6000.0;
	constexpr int32 MaxPicks = 40;

	enum class ECompare : uint8 { Any, AtLeast, Below, Exactly };
	enum class EPicking : uint8 { Nothing, Machine, MoreMachines, FromPiece, ToPiece };
	/** The boxes one can type in. What is typed lives in the page, because the widgets are made again on every change. */
	enum class EBox : uint8 { PartName, MachineName, Number, OffNumber, TimeA, TimeB, Message, Filter, Count };
	constexpr int32 BoxCount = static_cast<int32>(EBox::Count);

	class SSlgPiecePage : public SSlgPage
	{
	public:
		SLATE_BEGIN_ARGS(SSlgPiecePage) {}
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs, USatisfactoryLogicNet* InNet, AFGPlayerController* InController,
			ASatisfactoryLogicGate* InPiece, int64 InPartId)
		{
			Net = InNet;
			Controller = InController;
			Piece = InPiece;
			bPlaced = InPiece != nullptr;
			LoosePartId = InPartId;
			if (InNet != nullptr)
			{
				InNet->OnResult.AddSP(this, &SSlgPiecePage::OnResult);
				InNet->OnTargets.AddSP(this, &SSlgPiecePage::OnTargets);
				InNet->OnMachineName.AddSP(this, &SSlgPiecePage::OnMachineName);
			}
			ChildSlot [ SAssignNew(Scroll, SScrollBox) ];
			Refresh();
		}

		virtual ~SSlgPiecePage() override
		{
			Outline(nullptr);
		}

		virtual void Refresh() override
		{
			const USatisfactoryLogicNet* Link = Net.Get();
			const int32 Revision = Link != nullptr && Link->GetCircuit().bReady ? Link->GetCircuit().Revision : 0;
			FString Signature = FString::Printf(TEXT("%d/%lld"), Revision, PartId());
			if (const ASatisfactoryLogicGate* Placed = Piece.Get())
			{
				for (const ASatisfactoryLogicCable* Cable : Placed->GetCables())
				{
					Signature += FString::Printf(TEXT("/%u%d"), Cable->GetUniqueID(), Cable->IsLinked() ? 1 : 0);
				}
			}
			if (Signature == LastSignature)
			{
				return;
			}
			if (IsTyping())
			{
				return; // drawing again would take the box away from under the player's fingers; it is done afterwards
			}
			LastSignature = Signature;
			if (!bDirty)
			{
				LoadDraft();
			}
			else if (const FSlgPartInfo* Info = Part(); Info != nullptr && Info->bHasLink && !Draft.bChangeTarget && !bWorld)
			{
				// The choices wait for Apply, but the machine they are for may have changed meanwhile.
				LoadMachine(*Info);
				DraftTarget = Info->Link.Target.Get();
			}
			LoadNamesAndTimes();
			Rebuild();
		}

		virtual bool IsStillThere() const override
		{
			return !bPlaced || IsValid(Piece.Get());
		}

	private:
		struct FTarget
		{
			TWeakObjectPtr<AFGBuildable> Building;
			FString Name;
			int32 Metres = 0;
			int64 ControlledBy = 0;
			int32 Raw = -1;
			ESlgSensorSource RawSource = ESlgSensorSource::Lever;
		};

		// -- Typing ----------------------------------------------------------------------------------------------------

		FString& Typed(EBox Box) { return TypedText[static_cast<int32>(Box)]; }
		const FString& Typed(EBox Box) const { return TypedText[static_cast<int32>(Box)]; }
		bool& IsChanged(EBox Box) { return bTypedChanged[static_cast<int32>(Box)]; }

		/** The choices differ from what the server has until they are applied. */
		void MarkEdited(bool bEditsDraft)
		{
			bDirty |= bEditsDraft;
			DraftEdits += bEditsDraft ? 1 : 0;
		}

		/** A new request that saves a box; the text is kept to know if the player writes on before the answer. */
		int32 RequestFor(EBox Box, USatisfactoryLogicNet& Link)
		{
			const int32 Index = static_cast<int32>(Box);
			SentText[Index] = TypedText[Index];
			BoxRequests[Index] = Link.NextRequestId();
			return BoxRequests[Index];
		}

		bool IsTyping() const
		{
			for (const TSharedPtr<SEditableTextBox>& Box : Boxes)
			{
				if (Box.IsValid() && Box->HasAnyUserFocusOrFocusedDescendants())
				{
					return true;
				}
			}
			return false;
		}

		/** A box whose text stays in the page. OnEnter runs with the Enter key. */
		TSharedRef<SWidget> TextBox(EBox Box, float Width, const FString& Hint, bool bEnabled, bool bEditsDraft,
			TFunction<void()> OnEnter = TFunction<void()>())
		{
			return SNew(SBox).WidthOverride(Width)
			[
				SAssignNew(Boxes[static_cast<int32>(Box)], SEditableTextBox)
				.Text(FText::FromString(Typed(Box)))
				.HintText(FText::FromString(Hint))
				.IsEnabled(bEnabled)
				.ClearKeyboardFocusOnCommit(true) // or the page would wait for the end of the typing
				.OnTextChanged_Lambda([this, Box, bEditsDraft](const FText& NewText)
				{
					Typed(Box) = NewText.ToString();
					IsChanged(Box) = true;
					MarkEdited(bEditsDraft);
				})
				.OnTextCommitted_Lambda([OnEnter](const FText&, ETextCommit::Type How)
				{
					if (How == ETextCommit::OnEnter && OnEnter)
					{
						OnEnter();
					}
				})
			];
		}

		/** "Label: [box] [Save]" */
		void AddTextRow(const FString& Label, TSharedRef<SWidget> Box, TFunction<void()> OnSave, bool bEnabled, float Above = 4.0f)
		{
			Add(SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(210.0f) [ Text(Label + TEXT(":")) ]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center) [ Box ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(6.0f, 0.0f, 0.0f, 0.0f)
				[
					Button(SlgText::Str(ESlgText::Save), OnSave, false, bEnabled)
				], Above);
		}

		/** What the server has, in every box the player has not touched. */
		void LoadNamesAndTimes()
		{
			const FSlgPartInfo* Info = Part();
			if (Info == nullptr)
			{
				return;
			}
			if (!IsChanged(EBox::PartName))
			{
				Typed(EBox::PartName) = Info->Name;
			}
			// While another machine is only chosen here, the box is about that one (ChooseTarget).
			if (!Draft.bChangeTarget)
			{
				if (Info->TargetKey != MachineNameKey)
				{
					// Another machine now: what was typed was for the one before, unless that one has just been applied.
					MachineNameKey = Info->TargetKey;
					IsChanged(EBox::MachineName) &= NameTarget.IsValid() && NameTarget.Get() == Info->Link.Target.Get();
				}
				NameTarget.Reset();
				if (!IsChanged(EBox::MachineName))
				{
					Typed(EBox::MachineName) = Info->TargetName;
				}
			}
			if (!IsChanged(EBox::TimeA) && !IsChanged(EBox::TimeB))
			{
				const bool bClock = Kind() == ESlgPieceKind::Clock;
				Typed(EBox::TimeA) = SlgText::Seconds(bClock ? Info->P1 : Info->P0);
				Typed(EBox::TimeB) = SlgText::Seconds(bClock ? Info->P0 - Info->P1 : 0);
			}
		}

		void SavePartName()
		{
			if (USatisfactoryLogicNet* Link = Net.Get())
			{
				const int32 Request = RequestFor(EBox::PartName, *Link);
				Link->Server_RenamePart(Piece.Get(), PartId(), Typed(EBox::PartName), Request);
			}
		}

		/** bApplied: the chosen machine is already the one of the part, so the request goes through the part and works from afar. */
		void SaveMachineName(bool bApplied = false)
		{
			if (USatisfactoryLogicNet* Link = Net.Get())
			{
				if (Draft.bChangeTarget && !bNameKnown && Typed(EBox::MachineName).TrimStartAndEnd().IsEmpty())
				{
					return; // an empty box would take away a name the player has not seen yet
				}
				const int32 Request = RequestFor(EBox::MachineName, *Link);
				if (Draft.bChangeTarget && !bApplied)
				{
					Link->Server_NameMachine(DraftTarget.Get(), Typed(EBox::MachineName), Request);
					return;
				}
				Link->Server_RenameMachine(Piece.Get(), PartId(), Draft.bChangeTarget ? FString() : MachineNameKey,
					Typed(EBox::MachineName), Request);
			}
		}

		/** "2", "2.5" or "2,5" seconds as tenths; false when it is anything else. */
		static bool ParseSeconds(const FString& Words, int32& OutTenths)
		{
			const FString Clean = Words.TrimStartAndEnd().Replace(TEXT(","), TEXT("."));
			FString Whole = Clean;
			FString Tenth = TEXT("0");
			Clean.Split(TEXT("."), &Whole, &Tenth);
			if (Whole.IsEmpty() || Whole.Len() > 4 || Tenth.Len() != 1)
			{
				return false;
			}
			for (const TCHAR Digit : Whole + Tenth)
			{
				if (Digit < TEXT('0') || Digit > TEXT('9'))
				{
					return false;
				}
			}
			OutTenths = FCString::Atoi(*Whole) * 10 + FCString::Atoi(*Tenth);
			return OutTenths >= 1;
		}

		/** Longest delay, pulse and clock of the core (slg::Limits), in tenths of a second. */
		int32 MaxTenths() const
		{
			return Kind() == ESlgPieceKind::Delay ? 255 : 4096;
		}

		/** Empty when the times can be saved. */
		FString WhatTimesMiss(int32& OutA, int32& OutB) const
		{
			OutA = 0;
			OutB = 0;
			const bool bClock = Kind() == ESlgPieceKind::Clock;
			const bool bGood = ParseSeconds(Typed(EBox::TimeA), OutA) && (!bClock || ParseSeconds(Typed(EBox::TimeB), OutB))
				&& OutA + OutB <= MaxTenths();
			return bGood ? FString()
				: SlgText::Fill(bClock ? ESlgText::TimeRangeClock : ESlgText::TimeRange, SlgText::Seconds(MaxTenths()));
		}

		void SaveTimes()
		{
			int32 TimeA = 0;
			int32 TimeB = 0;
			USatisfactoryLogicNet* Link = Net.Get();
			if (Link != nullptr && WhatTimesMiss(TimeA, TimeB).IsEmpty())
			{
				const int32 Request = RequestFor(EBox::TimeA, *Link);
				SentText[static_cast<int32>(EBox::TimeB)] = Typed(EBox::TimeB); // both boxes go in one request
				Link->Server_SetTimes(Piece.Get(), PartId(), TimeA, TimeB, Request);
			}
		}

		// -- What the page is about ------------------------------------------------------------------------------------

		int64 PartId() const
		{
			const ASatisfactoryLogicGate* Placed = Piece.Get();
			return Placed != nullptr ? static_cast<int64>(Placed->GetPartId()) : LoosePartId;
		}

		const FSlgPartInfo* Part() const
		{
			const USatisfactoryLogicNet* Link = Net.Get();
			return Link != nullptr && Link->GetCircuit().bReady ? Link->GetCircuit().FindPart(PartId()) : nullptr;
		}

		ESlgPieceKind Kind() const
		{
			if (const ASatisfactoryLogicGate* Placed = Piece.Get())
			{
				return Placed->GetPieceKind();
			}
			const FSlgPartInfo* Info = Part();
			return Info != nullptr ? SlgText::KindOfPart(*Info) : ESlgPieceKind::None;
		}

		bool IsOn() const
		{
			if (const ASatisfactoryLogicGate* Placed = Piece.Get())
			{
				return Placed->GetView().Value > 0;
			}
			const USatisfactoryLogicNet* Link = Net.Get();
			return Link != nullptr && Link->GetCircuit().ValueOf(PartId()) > 0;
		}

		FString LiveText() const
		{
			FString Line = SlgText::Str(ESlgText::Now) + TEXT(" ") + SlgText::Str(IsOn() ? ESlgText::On : ESlgText::Off);
			const ASatisfactoryLogicGate* Placed = Piece.Get();
			if (Placed != nullptr && Placed->GetView().Raw >= 0)
			{
				Line += FString::Printf(TEXT("  (%d %s"), Placed->GetView().Raw, *SlgText::UnitName(Placed->GetView().Source)).TrimEnd()
					+ TEXT(")");
			}
			if (Placed != nullptr && Placed->GetView().bTesting)
			{
				Line += TEXT("  -  ") + SlgText::Str(ESlgText::Trying);
			}
			return Line;
		}

		FString StatusText() const
		{
			if (bDirty)
			{
				return SlgText::Str(ESlgText::StatusPressApply); // changed in this window, not sent yet
			}
			if (const ASatisfactoryLogicGate* Placed = Piece.Get())
			{
				if (Placed->GetView().Status == ESlgPieceStatus::NoTarget && (DraftTarget.IsValid() || bWorld))
				{
					return SlgText::Str(ESlgText::StatusPressApply); // suggested by where it was placed, not sent yet
				}
				return SlgText::StatusSentence(Placed->GetView().Status, Placed->GetPieceKind(), Placed->GetView().InputMask);
			}
			const FSlgPartInfo* Info = Part();
			if (Info == nullptr)
			{
				const USatisfactoryLogicNet* Link = Net.Get();
				if (Link == nullptr || !Link->GetCircuit().bReady)
				{
					return SlgText::Str(Link != nullptr ? ESlgText::Loading : ESlgText::NoAnswerYet);
				}
				return Link->GetCircuit().RunState != ESlgResult::Ok ? SlgText::RunStateSentence(Link->GetCircuit().RunState)
					: SlgText::Str(ESlgText::ResultUnknownPart); // deleted while this window was open
			}
			uint8 Mask = 0;
			for (const FSlgWireInfo& Wire : Net->GetCircuit().Wires)
			{
				if (Wire.To == Info->Id && Wire.ToPin < 8)
				{
					Mask |= static_cast<uint8>(1u << Wire.ToPin);
				}
			}
			return SlgText::StatusSentence(Info->Status, Kind(), Mask);
		}

		FString NameOfPart(int64 Id) const
		{
			const USatisfactoryLogicNet* Link = Net.Get();
			const FSlgPartInfo* Info = Link != nullptr ? Link->GetCircuit().FindPart(Id) : nullptr;
			return Info != nullptr ? SlgText::PartTitle(*Info) : FString::Printf(TEXT("? #%lld"), Id);
		}

		// -- The choices not applied yet -------------------------------------------------------------------------------

		void LoadDraft()
		{
			const ESlgPieceKind PieceKind = Kind();
			if (PieceKind != ESlgPieceKind::Sensor && PieceKind != ESlgPieceKind::Output)
			{
				return;
			}
			Draft = FSlgLinkSettings();
			DraftTarget.Reset();
			Draft.Role = PieceKind == ESlgPieceKind::Sensor ? ESlgBindingRole::Sensor : ESlgBindingRole::Actuator;
			TargetClass = nullptr;
			TargetLabel.Reset();
			bWorld = false;
			Compare = ECompare::Any;
			Typed(EBox::Number).Reset();
			Typed(EBox::OffNumber).Reset();
			Typed(EBox::Message).Reset();
			const FSlgPartInfo* Info = Part();
			if (Info != nullptr && Info->bHasLink)
			{
				Draft = Info->Link;
				DraftTarget = Info->Link.Target.Get();
				Draft.Target = nullptr;
				Draft.bChangeTarget = false;
				LoadMachine(*Info);
				bWorld = Draft.Role == ESlgBindingRole::Sensor ? SlgKinds::IsWorldSource(Draft.Source)
					: SlgKinds::IsWorldOutput(Draft.Output);
				Typed(EBox::Message) = Draft.MessageText;
				if (Draft.Threshold >= 0)
				{
					Compare = Draft.bExact ? ECompare::Exactly : (Draft.bBelow ? ECompare::Below : ECompare::AtLeast);
					Typed(EBox::Number) = FString::FromInt(Draft.Threshold);
					if (Draft.OffThreshold >= 0)
					{
						Typed(EBox::OffNumber) = FString::FromInt(Draft.OffThreshold);
					}
				}
				return;
			}
			const ASatisfactoryLogicGate* Placed = Piece.Get();
			if (Placed != nullptr && IsValid(Placed->GetSuggestedTarget()))
			{
				ChooseTarget(Placed->GetSuggestedTarget(), FString(), 0);
			}
		}

		/** The machine of the server; when the first of several is gone, the next one, which is also what the server takes. */
		void LoadMachine(const FSlgPartInfo& Info)
		{
			TargetClass = Info.TargetClass;
			FString Name = Info.TargetName;
			for (const FSlgMachineInfo& Machine : Info.MoreMachines)
			{
				if (TargetClass == nullptr && Machine.Class != nullptr)
				{
					TargetClass = Machine.Class;
					Name = Machine.Name;
				}
			}
			TargetLabel = Name.IsEmpty() ? SlgText::BuildingName(TargetClass.Get()) : Name;
		}

		void ChooseTarget(AFGBuildable* Building, const FString& Name, int64 ControlledBy)
		{
			DraftTarget = Building;
			Draft.bChangeTarget = true;
			TargetClass = Building->GetClass();
			TargetLabel = Name.IsEmpty() ? SlgText::BuildingName(TargetClass.Get()) : Name;
			AskName(Building);
			bWorld = false;
			const ESlgCombine Combine = Draft.Combine;
			ChooseFirstKind();
			if (Combine != ESlgCombine::Total || ChosenUnit() == ESlgUnit::Items)
			{
				Draft.Combine = Combine; // the other machines of the sensor stay, and so does how they are joined
			}
			if (Draft.Output != ESlgActuatorKind::Splitter)
			{
				return;
			}
			const FSlgPartInfo* Own = Part();
			if (Own != nullptr && !Own->bHasLink && Own->Link.SplitterOutput >= 0 && Own->Link.Target.Get() == Building)
			{
				// This part had this very splitter before another one took it over: offer its own old side.
				Draft.SplitterOutput = Own->Link.SplitterOutput;
			}
			else if (ControlledBy > 0 && Net.IsValid())
			{
				// Taking a splitter over: the side it uses today is the likely one, and the player still sees and applies it.
				if (const FSlgPartInfo* Other = Net->GetCircuit().FindPart(ControlledBy))
				{
					Draft.SplitterOutput = Other->Link.SplitterOutput;
				}
			}
		}

		/** 1.2.1: the name of a machine that is chosen and not applied yet. Only the server knows it. */
		void AskName(AFGBuildable* Building)
		{
			if (NameTarget.Get() != Building)
			{
				NameTarget = Building;
				bNameKnown = false;
				NameRequest = 0;
				IsChanged(EBox::MachineName) = false;
				Typed(EBox::MachineName).Reset();
			}
			if (bNameKnown)
			{
				ShowChosenName();
			}
			if (bNameKnown || NameRequest != 0)
			{
				return; // asked already
			}
			if (USatisfactoryLogicNet* Link = Net.Get())
			{
				NameRequest = Link->NextRequestId();
				Link->Server_AskMachineName(Building, NameRequest);
			}
		}

		void OnMachineName(int32 RequestId, const FString& Name)
		{
			if (RequestId != NameRequest)
			{
				return;
			}
			NameRequest = 0;
			if (!Draft.bChangeTarget)
			{
				return; // no longer chosen; it is asked again if it is chosen again
			}
			bNameKnown = true;
			ChosenName = Name;
			// An empty box was emptied before this name could be seen, so that does not mean "take it away".
			if (!IsChanged(EBox::MachineName) || Typed(EBox::MachineName).TrimStartAndEnd().IsEmpty())
			{
				IsChanged(EBox::MachineName) = false;
				Typed(EBox::MachineName) = Name;
			}
			ShowChosenName();
			Rebuild();
		}

		void ShowChosenName()
		{
			TargetLabel = ChosenName.IsEmpty() ? SlgText::BuildingName(TargetClass.Get()) : ChosenName;
		}

		void ChooseWorld()
		{
			DraftTarget.Reset();
			Draft.bChangeTarget = false;
			TargetClass = nullptr;
			TargetLabel.Reset();
			bWorld = true;
			ChooseFirstKind();
		}

		/** The machine as the kind table wants it: the thing itself, or its class when it is too far to be here. */
		const AFGBuildable* TargetForKinds() const
		{
			if (bWorld)
			{
				return nullptr;
			}
			if (const AFGBuildable* Building = DraftTarget.Get())
			{
				return Building;
			}
			return TargetClass != nullptr ? Cast<AFGBuildable>(TargetClass->GetDefaultObject()) : nullptr;
		}

		TArray<FSlgKindRow> KindRows() const
		{
			const AFGBuildable* Building = TargetForKinds();
			return Building == nullptr && !bWorld ? TArray<FSlgKindRow>() : SlgListKinds(Building, Draft.Role);
		}

		bool IsChosen(const FSlgKindRow& Row) const
		{
			return Draft.Role == ESlgBindingRole::Sensor ? Row.Source == Draft.Source : Row.Output == Draft.Output;
		}

		void ChooseFirstKind()
		{
			const TArray<FSlgKindRow> Rows = KindRows();
			if (Rows.Num() > 0)
			{
				ChooseKind(Rows[0]);
			}
		}

		void ChooseKind(const FSlgKindRow& Row)
		{
			Draft.Source = Row.Source;
			Draft.Output = Row.Output;
			Draft.SplitterOutput = -1;
			Draft.SignField.Reset();
			Draft.bDoorStaysOpen = false;
			Draft.SignMode = ESlgSignMode::Signal;
			Draft.Combine = ESlgCombine::Lowest;
			// An hour without a number would mean nothing to the player: that kind always asks for one.
			Compare = Row.Unit == ESlgUnit::Hour ? ECompare::AtLeast : ECompare::Any;
			Typed(EBox::Number).Reset();
			Typed(EBox::OffNumber).Reset();
			if (Draft.Role == ESlgBindingRole::Actuator && Row.Output == ESlgActuatorKind::Sign)
			{
				const TArray<FString> Fields = SlgKinds::SignFields(TargetForKinds());
				if (Fields.Num() > 0)
				{
					Draft.SignField = Fields[0];
				}
			}
		}

		ESlgUnit ChosenUnit() const
		{
			for (const FSlgKindRow& Row : KindRows())
			{
				if (IsChosen(Row))
				{
					return Row.Unit;
				}
			}
			return ESlgUnit::None;
		}

		bool ParseNumber(EBox Box, int32& OutNumber) const
		{
			const FString Digits = Typed(Box).TrimStartAndEnd();
			if (Digits.IsEmpty() || Digits.Len() > 9)
			{
				return false;
			}
			for (const TCHAR Digit : Digits)
			{
				if (Digit < TEXT('0') || Digit > TEXT('9'))
				{
					return false;
				}
			}
			OutNumber = FCString::Atoi(*Digits);
			return OutNumber <= SlgKinds::MaxNumber(ChosenUnit());
		}

		/** -1 without a second number; false when what is written cannot be used with the first one. */
		bool ParseMargin(int32 Number, int32& OutOff) const
		{
			OutOff = -1;
			if (Compare == ECompare::Exactly || Typed(EBox::OffNumber).TrimStartAndEnd().IsEmpty())
			{
				return true;
			}
			return ParseNumber(EBox::OffNumber, OutOff) && (Compare == ECompare::Below ? OutOff >= Number : OutOff <= Number);
		}

		/** A first number and no second one, for an amount that goes up and down. */
		bool LacksMargin() const
		{
			const ESlgUnit Unit = ChosenUnit();
			return (Unit == ESlgUnit::Items || Unit == ESlgUnit::Percent) && !Typed(EBox::Number).TrimStartAndEnd().IsEmpty()
				&& Typed(EBox::OffNumber).TrimStartAndEnd().IsEmpty();
		}

		/** Empty when it can be applied; otherwise what is missing. */
		FString WhatIsMissing() const
		{
			const TArray<FSlgKindRow> Rows = KindRows();
			if (!Rows.ContainsByPredicate([this](const FSlgKindRow& Row) { return IsChosen(Row); }))
			{
				return SlgText::Str(ESlgText::StatusNoTarget);
			}
			if (Draft.Role == ESlgBindingRole::Sensor)
			{
				const ESlgUnit Unit = ChosenUnit();
				int32 Number = 0;
				if (Unit != ESlgUnit::None && Compare != ECompare::Any && !ParseNumber(EBox::Number, Number))
				{
					return SlgText::Fill(ESlgText::NumberRange, FString::FromInt(SlgKinds::MaxNumber(Unit)));
				}
				int32 Off = -1;
				if (Unit != ESlgUnit::None && Compare != ECompare::Any && !ParseMargin(Number, Off))
				{
					return Compare == ECompare::Below
						? SlgText::Fill(ESlgText::MarginRangeHigh, FString::FromInt(Number), FString::FromInt(SlgKinds::MaxNumber(Unit)))
						: SlgText::Fill(ESlgText::MarginRangeLow, FString::FromInt(Number));
				}
				return FString();
			}
			if (Draft.Output == ESlgActuatorKind::Splitter && Draft.SplitterOutput < 0)
			{
				return SlgText::Str(ESlgText::ChooseSide);
			}
			if (Draft.Output == ESlgActuatorKind::Sign && Draft.SignField.IsEmpty())
			{
				return SlgText::Str(ESlgText::SignNoFields);
			}
			if (Draft.Output == ESlgActuatorKind::Message)
			{
				const FString Words = Typed(EBox::Message).Replace(TEXT("<"), TEXT("")).Replace(TEXT(">"), TEXT("")).TrimStartAndEnd();
				if (Words.IsEmpty())
				{
					return SlgText::Str(ESlgText::MessageMissing);
				}
				if (Words.Len() > SlgInternal::MaxMessageLength)
				{
					return SlgText::Fill(ESlgText::MessageTooLong, FString::FromInt(SlgInternal::MaxMessageLength));
				}
			}
			return FString();
		}

		void Send(bool bTakeOver)
		{
			USatisfactoryLogicNet* Link = Net.Get();
			if (Link == nullptr || !WhatIsMissing().IsEmpty())
			{
				return;
			}
			FSlgLinkSettings Settings = Draft;
			Settings.Target = DraftTarget.Get();
			int32 Number = -1;
			if (Draft.Role != ESlgBindingRole::Sensor || ChosenUnit() == ESlgUnit::None || Compare == ECompare::Any
				|| !ParseNumber(EBox::Number, Number))
			{
				Number = -1;
			}
			int32 Off = -1;
			if (Number < 0 || !ParseMargin(Number, Off))
			{
				Off = -1;
			}
			Settings.Threshold = Number;
			Settings.OffThreshold = Off;
			Settings.bBelow = Number >= 0 && Compare == ECompare::Below;
			Settings.bExact = Number >= 0 && Compare == ECompare::Exactly;
			Settings.MessageText = Draft.Output == ESlgActuatorKind::Message ? Typed(EBox::Message) : FString();
			ConfigureRequest = Link->NextRequestId();
			SentEdits = DraftEdits;
			Link->Server_Configure(Piece.Get(), PartId(), Settings, bTakeOver, ConfigureRequest);
		}

		// -- Answers ---------------------------------------------------------------------------------------------------

		void OnResult(int32 RequestId, ESlgResult Result, int64 Detail)
		{
			if (RequestId != 0)
			{
				BusyWith = 0; // 0 is news from the world, not the answer to a question of this page
			}
			if (RequestId != 0 && RequestId == NameRequest)
			{
				NameRequest = 0; // refused: the next time it is asked again
			}
			bool bApplied = false;
			if (RequestId == ConfigureRequest)
			{
				if (Result == ESlgResult::Ok)
				{
					// The next snapshot is the truth again, unless the player went on choosing before this answer came.
					bDirty = DraftEdits != SentEdits;
					bApplied = !bDirty;
				}
				else if (Result == ESlgResult::TargetBusy)
				{
					BusyWith = Detail;
				}
			}
			for (int32 Box = 0; Box < BoxCount; ++Box)
			{
				if (RequestId == BoxRequests[Box] && Result == ESlgResult::Ok)
				{
					// Saved: the next snapshot fills the box again, unless the player wrote on before this answer came.
					bTypedChanged[Box] = !TypedText[Box].Equals(SentText[Box]); // Equals, as != takes a and A for the same
					if (static_cast<EBox>(Box) == EBox::TimeA)
					{
						IsChanged(EBox::TimeB) = !Typed(EBox::TimeB).Equals(SentText[static_cast<int32>(EBox::TimeB)]);
					}
				}
			}
			if (RequestId == TargetsRequest)
			{
				bAskingTargets = false;
			}
			const bool bNameAnswer = RequestId != 0 && RequestId == BoxRequests[static_cast<int32>(EBox::MachineName)];
			if (bNameAnswer && Result == ESlgResult::Ok && Draft.bChangeTarget)
			{
				ChosenName = SentText[static_cast<int32>(EBox::MachineName)].TrimStartAndEnd();
				ShowChosenName(); // no snapshot tells it: no part uses this machine yet
			}
			const bool bAfterApply = bNameAnswer && bNameAfterApply;
			bNameAfterApply &= !bNameAnswer;
			if (!bAfterApply || Result != ESlgResult::Ok) // a good one adds nothing to what Apply has already said
			{
				const FString Sentence = SlgText::ResultSentence(Result, Detail);
				Message = bAfterApply ? SlgText::Fill(ESlgText::NameNotSaved, Sentence) : Sentence;
				bMessageIsGood = Result == ESlgResult::Ok && Detail == 0;
			}
			Rebuild();
			// 1.2.1: a name that was typed and not saved goes with Apply. The very last thing here, because without a
			// dedicated server the answer comes back inside the request.
			if (bApplied && !bWorld && IsChanged(EBox::MachineName))
			{
				const int32 Before = BoxRequests[static_cast<int32>(EBox::MachineName)];
				bNameAfterApply = true;
				SaveMachineName(true);
				bNameAfterApply &= BoxRequests[static_cast<int32>(EBox::MachineName)] != Before;
			}
		}

		void OnTargets(int32 RequestId, const TArray<FSlgTargetInfo>& InTargets)
		{
			if (RequestId == TargetsRequest)
			{
				bAskingTargets = false;
				Targets.Reset();
				for (const FSlgTargetInfo& Target : InTargets)
				{
					Targets.Add(FTarget{ Target.Building.Get(), Target.Name, Target.Metres, Target.ControlledBy, Target.Raw,
						Target.RawSource });
				}
				Rebuild();
			}
		}

		// -- Drawing ---------------------------------------------------------------------------------------------------

		/** Every choice goes through here: forget the last answer, do it, draw again. */
		void Change(TFunctionRef<void()> Action, bool bEditsDraft)
		{
			Message.Reset();
			BusyWith = 0;
			MarkEdited(bEditsDraft);
			Action();
			Rebuild();
		}

		void Outline(AActor* Thing)
		{
			UFGOutlineComponent* Outliner = nullptr;
			const AFGPlayerController* Player = Controller.Get();
			if (const UWorld* World = Player != nullptr ? Player->GetWorld() : nullptr)
			{
				Outliner = UFGOutlineComponent::Get(World);
			}
			if (Outliner != nullptr)
			{
				if (AActor* Before = Outlined.Get())
				{
					Outliner->HideOutline(Before);
				}
				if (Thing != nullptr)
				{
					Outliner->ShowOutline(Thing, EOutlineColor::OC_USABLE);
				}
			}
			Outlined = Thing;
		}

		/** A row of a list of things in the world: pointing at it lights the thing up behind the window. */
		TSharedRef<SWidget> WorldRow(const FString& Words, AActor* Thing, TFunction<void()> OnClick)
		{
			const TWeakObjectPtr<AActor> Weak = Thing;
			return SNew(SBox).Padding(FMargin(0.0f, 1.0f))
			[
				SNew(SButton)
				.Text(FText::FromString(Words))
				.OnHovered_Lambda([this, Weak]() { Outline(Weak.Get()); })
				.OnUnhovered_Lambda([this]() { Outline(nullptr); })
				.OnClicked_Lambda([OnClick]() { OnClick(); return FReply::Handled(); })
			];
		}

		void Add(TSharedRef<SWidget> Widget, float Above = 2.0f)
		{
			Lines->AddSlot().AutoHeight().Padding(0.0f, Above, 0.0f, 2.0f) [ Widget ];
		}

		static TSharedRef<SWrapBox> MakeWrap()
		{
			return SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6.0f, 4.0f));
		}

		void Rebuild()
		{
			Outline(nullptr);
			int32 Focused = INDEX_NONE;
			for (int32 Box = 0; Box < BoxCount; ++Box)
			{
				if (Boxes[Box].IsValid() && Boxes[Box]->HasAnyUserFocusOrFocusedDescendants())
				{
					Focused = Box;
				}
				Boxes[Box].Reset();
			}
			Lines = SNew(SVerticalBox);

			const ESlgPieceKind PieceKind = Kind();
			const FSlgPartInfo* Info = Part();
			FString Title = Info != nullptr ? SlgText::PartName(*Info) : SlgText::KindName(PieceKind).ToString();
			if (PartId() > 0)
			{
				Title += FString::Printf(TEXT(" #%lld"), PartId());
			}
			if (Info != nullptr && !Info->Name.IsEmpty())
			{
				Title = Info->Name + TEXT("  -  ") + Title;
			}
			Add(Text(Title, TextColor, 16, "Bold"), 0.0f);
			const FString Help = SlgText::KindHelp(PieceKind).ToString();
			if (!Help.IsEmpty())
			{
				Add(Text(Help, DimColor));
			}
			Add(SNew(STextBlock)
				.Font(Font("Bold", 14))
				.Text_Lambda([this]() { return FText::FromString(LiveText()); })
				.ColorAndOpacity_Lambda([this]() { return FSlateColor(IsOn() ? OnColor : TextColor); }), 8.0f);
			Add(SNew(STextBlock)
				.Font(Font("Regular", 11))
				.AutoWrapText(true)
				.Text_Lambda([this]() { return FText::FromString(StatusText()); })
				.ColorAndOpacity(FSlateColor(WarningColor)));

			if (Info == nullptr)
			{
				// With the circuit here but no part in it, the status line above already says why.
				const USatisfactoryLogicNet* Link = Net.Get();
				if (Link == nullptr || !Link->GetCircuit().bReady)
				{
					Add(Text(SlgText::Str(ESlgText::NoAnswerYet), DimColor), 10.0f);
				}
			}
			else
			{
				if (!Info->bMayEdit)
				{
					Add(Text(SlgText::Str(ESlgText::ReadOnly), WarningColor), 8.0f);
				}
				AddMessage();
				AddTextRow(SlgText::Str(ESlgText::NamePart), TextBox(EBox::PartName, 260.0f, SlgText::Str(ESlgText::NameHint),
					Info->bMayEdit, false, [this]() { SavePartName(); }), [this]() { SavePartName(); }, Info->bMayEdit, 8.0f);
				if (PieceKind == ESlgPieceKind::Lever)
				{
					AddLever(Info->bMayEdit);
				}
				else if (PieceKind == ESlgPieceKind::Delay || PieceKind == ESlgPieceKind::Pulse || PieceKind == ESlgPieceKind::Clock)
				{
					AddTimes(PieceKind, Info->bMayEdit);
				}
				else if (PieceKind == ESlgPieceKind::Sensor || PieceKind == ESlgPieceKind::Output)
				{
					if (Info->bHasLink && SlgKinds::IsCommandOnly(Info->Link))
					{
						Add(Text(SlgText::SettingText(*Info)), 8.0f);
						Add(Text(SlgText::Str(ESlgText::CommandOnly), DimColor));
					}
					else
					{
						AddLink(Info->bMayEdit);
					}
				}
				AddCables(*Info, PieceKind);
			}

			Scroll->ClearChildren();
			Scroll->AddSlot() [ Lines.ToSharedRef() ];
			if (Focused != INDEX_NONE && Boxes[Focused].IsValid())
			{
				FSlateApplication::Get().SetKeyboardFocus(Boxes[Focused], EFocusCause::SetDirectly);
			}
		}

		void AddMessage()
		{
			if (Message.IsEmpty())
			{
				return;
			}
			Add(Text(Message, bMessageIsGood ? OnColor : WarningColor, 12, "Bold"), 8.0f);
			if (BusyWith > 0)
			{
				TSharedRef<SWrapBox> Wrap = MakeWrap();
				Wrap->AddSlot() [ Button(SlgText::Str(ESlgText::UseItHere), [this]() { Send(true); }) ];
				Wrap->AddSlot() [ Button(SlgText::Str(ESlgText::Cancel), [this]() { Change([]() {}, false); }) ];
				Add(Wrap);
			}
		}

		void AddLever(bool bMayEdit)
		{
			TSharedRef<SWrapBox> Wrap = MakeWrap();
			for (const bool bOn : { true, false })
			{
				Wrap->AddSlot()
				[
					Button(SlgText::Str(bOn ? ESlgText::TurnOn : ESlgText::TurnOff), [this, bOn]()
					{
						if (USatisfactoryLogicNet* Link = Net.Get())
						{
							Link->Server_SetLever(Piece.Get(), PartId(), bOn, Link->NextRequestId());
						}
					}, false, bMayEdit)
				];
			}
			Add(Wrap, 10.0f);
		}

		void AddTimes(ESlgPieceKind PieceKind, bool bMayEdit)
		{
			const bool bClock = PieceKind == ESlgPieceKind::Clock;
			const ESlgText First = bClock ? ESlgText::TimeOn : (PieceKind == ESlgPieceKind::Delay ? ESlgText::TimeDelay : ESlgText::TimePulse);
			const auto Save = [this]() { SaveTimes(); };
			if (bClock)
			{
				Add(SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SBox).WidthOverride(210.0f) [ Text(SlgText::Str(First) + TEXT(":")) ]
					]
					+ SHorizontalBox::Slot().AutoWidth() [ TextBox(EBox::TimeA, 110.0f, TEXT("1"), bMayEdit, false, Save) ], 8.0f);
				AddTextRow(SlgText::Str(ESlgText::TimeOff), TextBox(EBox::TimeB, 110.0f, TEXT("1"), bMayEdit, false, Save), Save, bMayEdit);
			}
			else
			{
				AddTextRow(SlgText::Str(First), TextBox(EBox::TimeA, 110.0f, TEXT("2"), bMayEdit, false, Save), Save, bMayEdit, 8.0f);
			}
			Add(SNew(STextBlock)
				.Font(Font("Regular", 11))
				.AutoWrapText(true)
				.ColorAndOpacity(FSlateColor(WarningColor))
				.Text_Lambda([this]()
				{
					int32 TimeA = 0;
					int32 TimeB = 0;
					return FText::FromString(WhatTimesMiss(TimeA, TimeB));
				}));
		}

		void AskTargets(EPicking What)
		{
			USatisfactoryLogicNet* Link = Net.Get();
			if (Link == nullptr)
			{
				return;
			}
			Picking = What;
			Typed(EBox::Filter).Reset();
			Targets.Reset();
			bAskingTargets = true;
			TargetsRequest = Link->NextRequestId();
			Link->Server_ListTargets(Piece.Get(), Draft.Role, TargetsRequest);
		}

		void AddLink(bool bMayEdit)
		{
			const bool bSensor = Draft.Role == ESlgBindingRole::Sensor;

			// 1. The machine.
			const FString Machine = bWorld ? SlgText::Str(bSensor ? ESlgText::TheWorld : ESlgText::TheChat)
				: (TargetLabel.IsEmpty() ? SlgText::Str(ESlgText::NoMachine) : TargetLabel);
			Add(Text(SlgText::Str(ESlgText::Machine) + TEXT(": ") + Machine, HeadingColor, 12, "Bold"), 12.0f);
			TSharedRef<SWrapBox> Choice = MakeWrap();
			Choice->AddSlot()
			[
				Button(SlgText::Str(ESlgText::ChooseMachine), [this]() { Change([this]() { AskTargets(EPicking::Machine); }, false); },
					Picking == EPicking::Machine, bMayEdit)
			];
			Choice->AddSlot()
			[
				Button(SlgText::Str(bSensor ? ESlgText::TheWorld : ESlgText::TheChat), [this]()
				{
					Change([this]() { Picking = EPicking::Nothing; ChooseWorld(); }, true);
				}, bWorld, bMayEdit)
			];
			const FSlgPartInfo* Info = Part();
			// The buttons about the machine itself speak of the one the server has, not of one that is only chosen here.
			const bool bSame = Info != nullptr && Info->bHasLink && !Draft.bChangeTarget && !bWorld;
			const bool bSaved = bSame && !Info->TargetKey.IsEmpty();
			if (bSaved)
			{
				Choice->AddSlot() [ LocateButton(FString(), TargetLabel) ];
			}
			Add(Choice);
			if (Picking == EPicking::Machine)
			{
				AddTargets();
				return; // one question at a time
			}
			// 1.2.1: also for a machine that is only chosen here, so that the box does not appear out of nowhere after Apply.
			const bool bChosen = Draft.bChangeTarget && DraftTarget.IsValid() && !bWorld;
			if (bSaved || bChosen)
			{
				AddTextRow(SlgText::Str(ESlgText::NameMachine), TextBox(EBox::MachineName, 260.0f, SlgText::Str(ESlgText::NameHint),
					bMayEdit, false, [this]() { SaveMachineName(); }), [this]() { SaveMachineName(); }, bMayEdit);
			}
			if (bSensor && bSame && (bSaved || Info->MoreMachines.Num() > 0) && SlgKinds::CanCombine(Draft.Source))
			{
				AddMachines(*Info, bMayEdit);
				if (Picking == EPicking::MoreMachines)
				{
					AddTargets();
					return;
				}
			}

			// 2. What to read or do.
			const TArray<FSlgKindRow> Kinds = KindRows();
			if (Kinds.Num() == 0)
			{
				return;
			}
			Add(Heading(SlgText::Str(bSensor ? ESlgText::WhatToRead : ESlgText::WhatToDo)), 10.0f);
			TSharedRef<SWrapBox> KindWrap = MakeWrap();
			for (const FSlgKindRow& Row : Kinds)
			{
				KindWrap->AddSlot()
				[
					Button(bSensor ? SlgText::SourceName(Row.Source) : SlgText::OutputName(Row.Output),
						[this, Row]() { Change([this, &Row]() { ChooseKind(Row); }, true); }, IsChosen(Row), bMayEdit)
				];
			}
			Add(KindWrap);

			// 3. The details of that kind.
			if (bSensor)
			{
				AddCompare(bMayEdit);
			}
			else if (Draft.Output == ESlgActuatorKind::Splitter)
			{
				AddSides(bMayEdit);
			}
			else if (Draft.Output == ESlgActuatorKind::Door)
			{
				Add(Heading(SlgText::Str(ESlgText::DoorWithOn)), 10.0f);
				TSharedRef<SWrapBox> Wrap = MakeWrap();
				for (const bool bHeld : { false, true })
				{
					Wrap->AddSlot()
					[
						Button(SlgText::Str(bHeld ? ESlgText::DoorHeld : ESlgText::DoorAutomatic), [this, bHeld]()
						{
							Change([this, bHeld]() { Draft.bDoorStaysOpen = bHeld; }, true);
						}, Draft.bDoorStaysOpen == bHeld, bMayEdit)
					];
				}
				Add(Wrap);
			}
			else if (Draft.Output == ESlgActuatorKind::Sign)
			{
				Add(Heading(SlgText::Str(ESlgText::SignField)), 10.0f);
				TSharedRef<SWrapBox> Wrap = MakeWrap();
				for (const FString& Field : SlgKinds::SignFields(TargetForKinds()))
				{
					Wrap->AddSlot()
					[
						Button(Field, [this, Field]() { Change([this, &Field]() { Draft.SignField = Field; }, true); },
							Draft.SignField == Field, bMayEdit)
					];
				}
				Add(Wrap);
				Add(Heading(SlgText::Str(ESlgText::SignShows)), 10.0f);
				TSharedRef<SWrapBox> Modes = MakeWrap();
				for (const ESlgSignMode Mode : { ESlgSignMode::Signal, ESlgSignMode::OnOff, ESlgSignMode::Number })
				{
					const ESlgText Words = Mode == ESlgSignMode::Signal ? ESlgText::SignSignal
						: (Mode == ESlgSignMode::OnOff ? ESlgText::SignOnOff : ESlgText::SignNumber);
					Modes->AddSlot()
					[
						Button(SlgText::Str(Words), [this, Mode]() { Change([this, Mode]() { Draft.SignMode = Mode; }, true); },
							Draft.SignMode == Mode, bMayEdit)
					];
				}
				Add(Modes);
			}
			else if (Draft.Output == ESlgActuatorKind::Message)
			{
				Add(Heading(SlgText::Str(ESlgText::MessageText)), 10.0f);
				Add(TextBox(EBox::Message, 620.0f, SlgText::Str(ESlgText::MessageText), bMayEdit, true));
			}

			// 4. Apply, or why not yet. Both follow the number while it is being typed.
			Add(SNew(STextBlock)
				.Font(Font("Regular", 11))
				.AutoWrapText(true)
				.ColorAndOpacity(FSlateColor(WarningColor))
				.Text_Lambda([this]() { return FText::FromString(WhatIsMissing()); }), 8.0f);
			Add(SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SButton)
					.Text(SlgText::Get(ESlgText::Apply))
					.ButtonColorAndOpacity_Lambda([this]() { return FSlateColor(bDirty ? ChosenColor : FLinearColor::White); })
					.IsEnabled_Lambda([this, bMayEdit]() { return bMayEdit && WhatIsMissing().IsEmpty(); })
					.OnClicked_Lambda([this]() { Send(false); return FReply::Handled(); })
				]);
			if (!bSensor && Info != nullptr && Info->bHasLink && !bDirty)
			{
				AddTry(bMayEdit);
			}
		}

		TSharedRef<SWidget> LocateButton(const FString& Key, const FString& Words)
		{
			return Button(SlgText::Str(ESlgText::Locate), [this, Key, Words]()
			{
				if (USatisfactoryLogicNet* Link = Net.Get())
				{
					Link->Locate(PartId(), true, Key, Words);
				}
			});
		}

		void AddTry(bool bMayEdit)
		{
			Add(Heading(SlgText::Str(ESlgText::TryIt)), 10.0f);
			TSharedRef<SWrapBox> Wrap = MakeWrap();
			for (const bool bOn : { true, false })
			{
				Wrap->AddSlot()
				[
					// Not while something waits for Apply: the server tries what it has, not what is typed here.
					SNew(SBox)
					.IsEnabled_Lambda([this]() { return !bDirty; })
					[
						Button(SlgText::Str(bOn ? ESlgText::TryOn : ESlgText::TryOff), [this, bOn]()
						{
							if (USatisfactoryLogicNet* Link = Net.Get())
							{
								Link->Server_TestOutput(Piece.Get(), PartId(), bOn, Link->NextRequestId());
							}
						}, false, bMayEdit)
					]
				];
			}
			Add(Wrap);
		}

		/** The machines of a sensor that reads several, and how to have one more. */
		void AddMachines(const FSlgPartInfo& Info, bool bMayEdit)
		{
			if (Info.MoreMachines.Num() > 0)
			{
				Add(Heading(SlgText::Str(ESlgText::MachinesRead)), 8.0f);
				AddMachineRow(Info.TargetKey, Info.TargetKey.IsEmpty() ? SlgText::Str(ESlgText::MachineGone)
					: SlgText::MachineTitle(Info.TargetName, Info.TargetClass.Get()), bMayEdit);
				for (const FSlgMachineInfo& Machine : Info.MoreMachines)
				{
					AddMachineRow(Machine.Key, Machine.Key.IsEmpty() ? SlgText::Str(ESlgText::MachineGone)
						: SlgText::MachineTitle(Machine.Name, Machine.Class.Get()), bMayEdit);
				}
				Add(Heading(SlgText::Str(ESlgText::HowToCombine)), 6.0f);
				TSharedRef<SWrapBox> Ways = MakeWrap();
				const bool bNumbers = ChosenUnit() != ESlgUnit::None;
				for (const ESlgCombine Way : { ESlgCombine::Lowest, ESlgCombine::Highest, ESlgCombine::Total })
				{
					if (Way == ESlgCombine::Total && ChosenUnit() != ESlgUnit::Items)
					{
						continue; // 40 % and 60 % do not add up to anything
					}
					Ways->AddSlot()
					[
						Button(SlgText::CombineName(Way, bNumbers), [this, Way]() { Change([this, Way]() { Draft.Combine = Way; }, true); },
							Draft.Combine == Way, bMayEdit)
					];
				}
				Add(Ways);
			}
			Add(SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()
				[
					// Not while something waits for Apply: the list would be for what is read now, not for what is chosen.
					SNew(SButton)
					.Text(SlgText::Get(ESlgText::AddMachine))
					.IsEnabled_Lambda([this, bMayEdit]() { return bMayEdit && !bDirty; })
					.OnClicked_Lambda([this]()
					{
						Change([this]() { AskTargets(EPicking::MoreMachines); }, false);
						return FReply::Handled();
					})
				], 6.0f);
		}

		void AddMachineRow(const FString& Key, const FString& Words, bool bMayEdit)
		{
			TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(330.0f) [ Text(Words, Key.IsEmpty() ? WarningColor : TextColor) ]
				];
			if (!Key.IsEmpty())
			{
				Row->AddSlot().AutoWidth().Padding(0.0f, 0.0f, 6.0f, 0.0f) [ LocateButton(Key, Words) ];
			}
			Row->AddSlot().AutoWidth()
			[
				Button(SlgText::Str(ESlgText::RemoveMachine), [this, Key]()
				{
					if (USatisfactoryLogicNet* Link = Net.Get())
					{
						Link->Server_RemoveMachine(Piece.Get(), PartId(), Key, Link->NextRequestId());
					}
				}, false, bMayEdit)
			];
			Add(Row, 0.0f);
		}

		void AddTargets()
		{
			Add(Heading(SlgText::Str(ESlgText::NearbyMachines)), 8.0f);
			if (bAskingTargets || Targets.Num() == 0)
			{
				Add(Text(SlgText::Str(bAskingTargets ? ESlgText::Loading : ESlgText::NoMachinesNear), DimColor));
			}
			else
			{
				Add(TextBox(EBox::Filter, 260.0f, SlgText::Str(ESlgText::FilterHint), true, false));
			}
			const bool bMore = Picking == EPicking::MoreMachines;
			// By the machine itself: a key is the name an actor has on the server, and here it may have another one.
			const ASatisfactoryLogicGate* Reader = Piece.Get();
			const auto IsRead = [Reader](const AFGBuildable* Candidate)
			{
				return Reader != nullptr && Reader->GetNames().Machines.ContainsByPredicate(
					[Candidate](const TObjectPtr<AFGBuildable>& Machine) { return Machine.Get() == Candidate; });
			};
			int32 Rows = 0;
			for (const FTarget& Target : Targets)
			{
				AFGBuildable* Building = Target.Building.Get();
				if (!IsValid(Building))
				{
					continue; // not on this machine (yet): it could be named, but not sent back
				}
				if (bMore && !SlgListKinds(Building, ESlgBindingRole::Sensor).ContainsByPredicate(
					[this](const FSlgKindRow& Row) { return Row.Source == Draft.Source; }))
				{
					continue; // it has nothing of what this sensor reads
				}
				if (bMore && IsRead(Building))
				{
					continue; // it is read already
				}
				++Rows;
				const FString Type = SlgText::BuildingName(Building->GetClass());
				FString Words = Target.Name.IsEmpty() ? Type : FString::Printf(TEXT("%s (%s)"), *Target.Name, *Type);
				if (Target.Raw >= 0)
				{
					Words += TEXT("  -  ") + FString::Printf(TEXT("%d %s"), Target.Raw, *SlgText::UnitName(Target.RawSource)).TrimEnd();
				}
				Words += FString::Printf(TEXT("  -  %d m"), Target.Metres);
				if (Target.ControlledBy > 0)
				{
					Words += TEXT("  -  ") + SlgText::Fill(ESlgText::ControlledBy, FString::Printf(TEXT("%lld"), Target.ControlledBy));
				}
				const TWeakObjectPtr<AFGBuildable> Weak = Building;
				TSharedRef<SWidget> Row = WorldRow(Words, Building, [this, Weak, bMore, Name = Target.Name, ControlledBy = Target.ControlledBy]()
				{
					if (bMore)
					{
						Change([this, &Weak]()
						{
							Picking = EPicking::Nothing;
							USatisfactoryLogicNet* Link = Net.Get();
							if (AFGBuildable* Chosen = Weak.Get(); Link != nullptr && IsValid(Chosen))
							{
								Link->Server_AddMachine(Piece.Get(), PartId(), Chosen, Link->NextRequestId());
							}
						}, false);
						return;
					}
					Change([this, &Weak, &Name, ControlledBy]()
					{
						Picking = EPicking::Nothing;
						if (AFGBuildable* Chosen = Weak.Get(); IsValid(Chosen))
						{
							ChooseTarget(Chosen, Name, ControlledBy);
						}
					}, true);
				});
				// Rows hide while the player types; drawing the page again would take the box away.
				Row->SetVisibility(TAttribute<EVisibility>::CreateLambda([this, Words]()
				{
					const FString Wanted = Typed(EBox::Filter).TrimStartAndEnd();
					return Wanted.IsEmpty() || Words.Contains(Wanted) ? EVisibility::Visible : EVisibility::Collapsed;
				}));
				Add(Row, 0.0f);
			}
			if (Rows == 0 && Targets.Num() > 0 && !bAskingTargets)
			{
				Add(Text(SlgText::Str(ESlgText::NoMachinesNear), DimColor));
			}
			Add(CancelButton());
		}

		TSharedRef<SWidget> CancelButton()
		{
			return SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()
				[
					Button(SlgText::Str(ESlgText::Cancel), [this]() { Change([this]() { Picking = EPicking::Nothing; }, false); })
				];
		}

		void AddCompare(bool bMayEdit)
		{
			if (ChosenUnit() == ESlgUnit::None)
			{
				return;
			}
			Add(Heading(SlgText::Str(ESlgText::WhenOn)), 10.0f);
			const FString Unit = SlgText::UnitName(Draft.Source);
			TSharedRef<SWrapBox> Wrap = MakeWrap();
			for (const ECompare Mode : { ECompare::Any, ECompare::AtLeast, ECompare::Below, ECompare::Exactly })
			{
				if (Mode == ECompare::Any && ChosenUnit() == ESlgUnit::Hour && Compare != ECompare::Any)
				{
					continue;
				}
				const FString Words = Mode == ECompare::Any ? SlgText::Str(ESlgText::ModeAny)
					: SlgText::Str(Mode == ECompare::AtLeast ? ESlgText::ModeAtLeastThis
						: (Mode == ECompare::Below ? ESlgText::ModeBelowThis : ESlgText::ModeExactlyThis));
				Wrap->AddSlot()
				[
					Button(Words, [this, Mode]() { Change([this, Mode]() { Compare = Mode; }, true); }, Compare == Mode, bMayEdit)
				];
			}
			if (Compare != ECompare::Any)
			{
				Wrap->AddSlot()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						Text(SlgText::Str(ESlgText::NumberHint) + TEXT(": "))
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						TextBox(EBox::Number, 110.0f, SlgText::Str(ESlgText::NumberHint), bMayEdit, true)
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.0f, 0.0f, 0.0f, 0.0f)
					[
						Text(Unit)
					]
				];
			}
			Add(Wrap);
			if (Compare == ECompare::AtLeast || Compare == ECompare::Below)
			{
				Add(SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SBox).WidthOverride(290.0f)
						[
							Text(SlgText::Str(Compare == ECompare::Below ? ESlgText::MarginFrom : ESlgText::MarginBelow) + TEXT(":"))
						]
					]
					+ SHorizontalBox::Slot().AutoWidth() [ TextBox(EBox::OffNumber, 110.0f, FString(), bMayEdit, true) ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.0f, 0.0f, 0.0f, 0.0f) [ Text(Unit) ]);
				// 1.2.1: it is optional, but leaving it out by accident is easy.
				Add(SNew(STextBlock)
					.Font(Font("Regular", 11))
					.AutoWrapText(true)
					.ColorAndOpacity_Lambda([this]() { return FSlateColor(LacksMargin() ? WarningColor : DimColor); })
					.Text_Lambda([this]() { return SlgText::Get(LacksMargin() ? ESlgText::MarginMissing : ESlgText::MarginHelp); }), 0.0f);
			}
		}

		void AddSides(bool bMayEdit)
		{
			const bool bLift = SlgKinds::IsLiftSplitter(DraftTarget.Get());
			if (!bLift)
			{
				Add(Heading(SlgText::Str(ESlgText::SplitterSide)), 10.0f);
			}
			// Left, straight, right: the order the player sees them standing behind the splitter.
			TSharedRef<SWrapBox> Wrap = MakeWrap();
			const int32 BeltOrder[] = { 2, 0, 1 };
			const int32 LiftOrder[] = { 0, 1, 2 };
			for (const int32 Side : bLift ? LiftOrder : BeltOrder)
			{
				const ESlgText Words = Side == 0 ? ESlgText::SideStraight : (Side == 1 ? ESlgText::SideRight : ESlgText::SideLeft);
				Wrap->AddSlot()
				[
					Button(bLift ? SlgText::Fill(ESlgText::LiftOutput, FString::FromInt(Side + 1)) : SlgText::Str(Words),
						[this, Side]() { Change([this, Side]() { Draft.SplitterOutput = Side; }, true); },
						Draft.SplitterOutput == Side, bMayEdit)
				];
			}
			Add(Wrap);
		}

		// -- Cables ----------------------------------------------------------------------------------------------------

		TSharedRef<SWidget> CableRow(const FString& Port, const FString& Where, TSharedPtr<SWidget> Action)
		{
			TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(150.0f) [ Text(Port) ]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(330.0f) [ Text(Where, DimColor) ]
				];
			if (Action.IsValid())
			{
				Row->AddSlot().AutoWidth() [ Action.ToSharedRef() ];
			}
			return Row;
		}

		TSharedRef<SWidget> DisconnectButton(ASatisfactoryLogicGate* OnPiece, int64 OnPart, uint8 Pin, bool bMayEdit)
		{
			const TWeakObjectPtr<ASatisfactoryLogicGate> Weak = OnPiece;
			return Button(SlgText::Str(ESlgText::Disconnect), [this, Weak, OnPart, Pin]()
			{
				if (USatisfactoryLogicNet* Link = Net.Get())
				{
					Link->Server_Disconnect(Weak.Get(), OnPart, Pin, Link->NextRequestId());
				}
			}, false, bMayEdit);
		}

		void AddCables(const FSlgPartInfo& Info, ESlgPieceKind PieceKind)
		{
			const USatisfactoryLogicNet* Link = Net.Get();
			if (Link == nullptr)
			{
				return;
			}
			Add(Heading(SlgText::Str(ESlgText::Connections)), 14.0f);
			const UWorld* World = Controller.IsValid() ? Controller->GetWorld() : nullptr;
			ASatisfactoryLogicGate* Placed = Piece.Get();

			// The inputs of this kind, plus any other input a command wired (parts that have no building).
			TArray<uint8> Inputs;
			bool bHasOutput = PieceKind == ESlgPieceKind::None;
			for (const FSlgPortDef& Port : SlgPieceParts::PortsOf(PieceKind))
			{
				if (Port.bOutput)
				{
					bHasOutput = true;
				}
				else
				{
					Inputs.Add(Port.Pin);
				}
			}
			for (const FSlgWireInfo& Wire : Link->GetCircuit().Wires)
			{
				if (Wire.To == Info.Id)
				{
					Inputs.AddUnique(Wire.ToPin);
				}
			}
			for (const uint8 Pin : Inputs)
			{
				FString Where;
				for (const FSlgWireInfo& Wire : Link->GetCircuit().Wires)
				{
					if (Wire.To == Info.Id && Wire.ToPin == Pin)
					{
						Where = SlgText::Fill(ESlgText::ConnectedFrom, NameOfPart(Wire.From));
					}
				}
				if (Where.IsEmpty() && Placed != nullptr)
				{
					// A cable from the save that the logic did not accept: it is there, dark, and can be taken off here.
					for (const ASatisfactoryLogicCable* Cable : Placed->GetCables())
					{
						if (Cable->GetTo() == Placed && Cable->GetToPin() == Pin && IsValid(Cable->GetFrom()))
						{
							Where = SlgText::Fill(ESlgText::ConnectedFrom, NameOfPart(Cable->GetFrom()->GetPartId()));
						}
					}
				}
				const bool bFree = Where.IsEmpty();
				TSharedPtr<SWidget> Action;
				if (!bFree)
				{
					Action = DisconnectButton(Placed, Info.Id, Pin, Info.bMayEdit);
				}
				else if (Placed != nullptr)
				{
					Action = Button(SlgText::Str(ESlgText::ConnectFrom), [this, Pin]()
					{
						Change([this, Pin]() { Picking = EPicking::FromPiece; PickingPin = Pin; }, false);
					}, Picking == EPicking::FromPiece && PickingPin == Pin, Info.bMayEdit);
				}
				Add(CableRow(SlgText::InputName(PieceKind, Pin), bFree ? SlgText::Str(ESlgText::Free) : Where, Action));
				if (bFree && Placed != nullptr && Picking == EPicking::FromPiece && PickingPin == Pin)
				{
					AddPicks(World, Placed);
				}
			}
			if (bHasOutput)
			{
				bool bFirst = true;
				for (const FSlgWireInfo& Wire : Link->GetCircuit().Wires)
				{
					if (Wire.From != Info.Id)
					{
						continue;
					}
					const FSlgPartInfo* Other = Link->GetCircuit().FindPart(Wire.To);
					const FString Where = NameOfPart(Wire.To) + TEXT(", ")
						+ SlgText::InputName(Other != nullptr ? SlgText::KindOfPart(*Other) : ESlgPieceKind::None, Wire.ToPin);
					Add(CableRow(bFirst ? SlgText::Str(ESlgText::PortOutput) : FString(), SlgText::Fill(ESlgText::ConnectedTo, Where),
						DisconnectButton(SatisfactoryLogicUi::FindLocalPiece(World, Wire.To), Wire.To, Wire.ToPin,
							Info.bMayEdit && Other != nullptr && Other->bMayEdit)));
					bFirst = false;
				}
				if (Placed != nullptr)
				{
					Add(CableRow(bFirst ? SlgText::Str(ESlgText::PortOutput) : FString(), bFirst ? SlgText::Str(ESlgText::Free) : FString(),
						Button(SlgText::Str(ESlgText::ConnectTo), [this]() { Change([this]() { Picking = EPicking::ToPiece; }, false); },
							Picking == EPicking::ToPiece, Info.bMayEdit)));
					if (Picking == EPicking::ToPiece)
					{
						AddPicks(World, Placed);
					}
				}
			}
			if (!Info.bHasBuilding)
			{
				Add(Text(SlgText::Str(ESlgText::LooseConnect), DimColor), 8.0f);
			}
		}

		bool IsInputFree(const ASatisfactoryLogicGate* Other, uint8 Pin) const
		{
			for (const ASatisfactoryLogicCable* Cable : Other->GetCables())
			{
				if (Cable->GetTo() == Other && Cable->GetToPin() == Pin)
				{
					return false;
				}
			}
			return (Other->GetView().InputMask & (1u << Pin)) == 0;
		}

		/** The other ends a cable could go to, the nearest first. */
		void AddPicks(const UWorld* World, ASatisfactoryLogicGate* Placed)
		{
			struct FPick
			{
				ASatisfactoryLogicGate* Other = nullptr;
				uint8 Pin = 0;
				double Distance = 0.0;
			};
			const bool bWantOutput = Picking == EPicking::FromPiece;
			TArray<FPick> Picks;
			if (World != nullptr)
			{
				for (TActorIterator<ASatisfactoryLogicGate> It(World); It; ++It)
				{
					ASatisfactoryLogicGate* Other = *It;
					const double Distance = FVector::Dist(Other->GetActorLocation(), Placed->GetActorLocation());
					if (Other == Placed || Distance > PickRadius || Other->GetPartId() <= 0)
					{
						continue;
					}
					for (const FSlgPortDef& Port : Other->GetPorts())
					{
						if (Port.bOutput == bWantOutput && (Port.bOutput || IsInputFree(Other, Port.Pin)))
						{
							Picks.Add(FPick{ Other, Port.Pin, Distance });
						}
					}
				}
			}
			Picks.StableSort([](const FPick& Left, const FPick& Right) { return Left.Distance < Right.Distance; });
			Add(Heading(SlgText::Str(ESlgText::NearbyPieces)));
			if (Picks.Num() == 0)
			{
				Add(Text(SlgText::Str(ESlgText::NoPiecesNear), DimColor));
			}
			for (int32 Index = 0; Index < Picks.Num() && Index < MaxPicks; ++Index)
			{
				const FPick& Pick = Picks[Index];
				FString Words = FString::Printf(TEXT("#%d  %s"), Pick.Other->GetPartId(),
					*SlgText::ShortLabel(Pick.Other->GetPieceKind(), Pick.Other->GetView(), Pick.Other->GetNames()));
				if (!bWantOutput)
				{
					Words += TEXT("  -  ") + SlgText::InputName(Pick.Other->GetPieceKind(), Pick.Pin);
				}
				Words += FString::Printf(TEXT("  -  %d m"), FMath::RoundToInt32(Pick.Distance / 100.0));
				const TWeakObjectPtr<ASatisfactoryLogicGate> Weak = Pick.Other;
				Add(WorldRow(Words, Pick.Other, [this, Weak, bWantOutput, OtherPin = Pick.Pin]()
				{
					Change([this, &Weak, bWantOutput, OtherPin]()
					{
						Picking = EPicking::Nothing;
						USatisfactoryLogicNet* Connection = Net.Get();
						ASatisfactoryLogicGate* Mine = Piece.Get();
						ASatisfactoryLogicGate* Theirs = Weak.Get();
						if (Connection != nullptr && IsValid(Mine) && IsValid(Theirs))
						{
							Connection->Server_Connect(bWantOutput ? Theirs : Mine, bWantOutput ? Mine : Theirs,
								bWantOutput ? PickingPin : OtherPin, Connection->NextRequestId());
						}
					}, false);
				}), 0.0f);
			}
			Add(CancelButton());
		}

		TWeakObjectPtr<USatisfactoryLogicNet> Net;
		TWeakObjectPtr<AFGPlayerController> Controller;
		TWeakObjectPtr<ASatisfactoryLogicGate> Piece;
		TWeakObjectPtr<AActor> Outlined;
		bool bPlaced = false;
		int64 LoosePartId = 0;
		FString LastSignature;

		/** Its Target stays empty: a widget cannot keep an object alive, so the machine lives in the weak pointer below. */
		FSlgLinkSettings Draft;
		TWeakObjectPtr<AFGBuildable> DraftTarget;
		TSubclassOf<AFGBuildable> TargetClass;
		FString TargetLabel;
		bool bWorld = false;
		ECompare Compare = ECompare::Any;
		bool bDirty = false;
		/** Counts the changes of the draft, and how many there were when it was last sent. */
		int32 DraftEdits = 0;
		int32 SentEdits = 0;

		FString TypedText[BoxCount];
		FString SentText[BoxCount];
		/** The machine the name box is about. */
		FString MachineNameKey;
		/** 1.2.1: the machine that is chosen and not applied yet, its name on the server, and the question about it. */
		TWeakObjectPtr<AFGBuildable> NameTarget;
		FString ChosenName;
		int32 NameRequest = 0;
		bool bNameKnown = false;
		/** The name was sent by Apply and not by its own button. */
		bool bNameAfterApply = false;
		/** Typed and not saved yet. */
		bool bTypedChanged[BoxCount] = {};
		/** The request that saves a box, 0 when there was none; a real number is never 0. */
		int32 BoxRequests[BoxCount] = {};
		TSharedPtr<SEditableTextBox> Boxes[BoxCount];

		EPicking Picking = EPicking::Nothing;
		uint8 PickingPin = 0;
		TArray<FTarget> Targets;
		bool bAskingTargets = false;
		int32 TargetsRequest = -1;
		int32 ConfigureRequest = -1;
		int64 BusyWith = 0;
		FString Message;
		bool bMessageIsGood = false;

		TSharedPtr<SScrollBox> Scroll;
		TSharedPtr<SVerticalBox> Lines;
	};
}

TSharedRef<SlgWidgets::SSlgPage> SatisfactoryLogicUi::MakePiecePage(USatisfactoryLogicNet* Net, AFGPlayerController* Controller,
	ASatisfactoryLogicGate* Piece, int64 PartId)
{
	return SNew(SlgPiecePageLocal::SSlgPiecePage, Net, Controller, Piece, PartId);
}
