// The page about one piece: what it is, whether it is ON, what it reads or drives, and its cables. The server decides
// everything; this page only holds the choices that have not been applied yet.

#include "SatisfactoryLogicBuildables.h"
#include "SatisfactoryLogicCable.h"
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

	enum class ECompare : uint8 { Any, AtLeast, Below };
	enum class EPicking : uint8 { Nothing, Machine, FromPiece, ToPiece };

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
			LastSignature = Signature;
			if (!bDirty)
			{
				LoadDraft();
			}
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
		};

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
			return FString::Printf(TEXT("%s #%lld"), Info != nullptr ? *SlgText::PartName(*Info) : TEXT("?"), Id);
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
			NumberText.Reset();
			const FSlgPartInfo* Info = Part();
			if (Info != nullptr && Info->bHasLink)
			{
				Draft = Info->Link;
				DraftTarget = Info->Link.Target.Get();
				Draft.Target = nullptr;
				Draft.bChangeTarget = false;
				TargetClass = Info->TargetClass;
				TargetLabel = Info->TargetName.IsEmpty() ? SlgText::BuildingName(TargetClass.Get()) : Info->TargetName;
				bWorld = Draft.Role == ESlgBindingRole::Sensor && SlgKinds::IsWorldSource(Draft.Source);
				if (Draft.Threshold >= 0)
				{
					Compare = Draft.bBelow ? ECompare::Below : ECompare::AtLeast;
					NumberText = FString::FromInt(Draft.Threshold);
				}
				return;
			}
			const ASatisfactoryLogicGate* Placed = Piece.Get();
			if (Placed != nullptr && IsValid(Placed->GetSuggestedTarget()))
			{
				ChooseTarget(Placed->GetSuggestedTarget(), FString(), 0);
			}
		}

		void ChooseTarget(AFGBuildable* Building, const FString& Name, int64 ControlledBy)
		{
			DraftTarget = Building;
			Draft.bChangeTarget = true;
			TargetClass = Building->GetClass();
			TargetLabel = Name.IsEmpty() ? SlgText::BuildingName(TargetClass.Get()) : Name;
			bWorld = false;
			ChooseFirstKind();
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
			// An hour without a number would mean nothing to the player: that kind always asks for one.
			Compare = Row.Unit == ESlgUnit::Hour ? ECompare::AtLeast : ECompare::Any;
			NumberText.Reset();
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

		bool ParseNumber(int32& OutNumber) const
		{
			const FString Digits = NumberText.TrimStartAndEnd();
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
				if (Unit != ESlgUnit::None && Compare != ECompare::Any && !ParseNumber(Number))
				{
					return SlgText::Fill(ESlgText::NumberRange, FString::FromInt(SlgKinds::MaxNumber(Unit)));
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
				|| !ParseNumber(Number))
			{
				Number = -1;
			}
			Settings.Threshold = Number;
			Settings.bBelow = Number >= 0 && Compare == ECompare::Below;
			ConfigureRequest = Link->NextRequestId();
			Link->Server_Configure(Piece.Get(), PartId(), Settings, bTakeOver, ConfigureRequest);
		}

		// -- Answers ---------------------------------------------------------------------------------------------------

		void OnResult(int32 RequestId, ESlgResult Result, int64 Detail)
		{
			if (RequestId != 0)
			{
				BusyWith = 0; // 0 is news from the world, not the answer to a question of this page
			}
			if (RequestId == ConfigureRequest)
			{
				if (Result == ESlgResult::Ok)
				{
					bDirty = false; // the next snapshot is the truth again
				}
				else if (Result == ESlgResult::TargetBusy)
				{
					BusyWith = Detail;
				}
			}
			if (RequestId == TargetsRequest)
			{
				bAskingTargets = false;
			}
			Message = SlgText::ResultSentence(Result, Detail);
			bMessageIsGood = Result == ESlgResult::Ok && Detail == 0;
			Rebuild();
		}

		void OnTargets(int32 RequestId, const TArray<FSlgTargetInfo>& InTargets)
		{
			if (RequestId == TargetsRequest)
			{
				bAskingTargets = false;
				Targets.Reset();
				for (const FSlgTargetInfo& Target : InTargets)
				{
					Targets.Add(FTarget{ Target.Building.Get(), Target.Name, Target.Metres, Target.ControlledBy });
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
			bDirty |= bEditsDraft;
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
			const bool bHadNumberFocus = NumberBox.IsValid() && NumberBox->HasAnyUserFocusOrFocusedDescendants();
			NumberBox.Reset();
			Lines = SNew(SVerticalBox);

			const ESlgPieceKind PieceKind = Kind();
			const FSlgPartInfo* Info = Part();
			FString Title = Info != nullptr ? SlgText::PartName(*Info) : SlgText::KindName(PieceKind).ToString();
			if (PartId() > 0)
			{
				Title += FString::Printf(TEXT(" #%lld"), PartId());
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
				if (PieceKind == ESlgPieceKind::Lever)
				{
					AddLever(Info->bMayEdit);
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
			if (bHadNumberFocus && NumberBox.IsValid())
			{
				FSlateApplication::Get().SetKeyboardFocus(NumberBox, EFocusCause::SetDirectly);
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

		void AskTargets()
		{
			USatisfactoryLogicNet* Link = Net.Get();
			if (Link == nullptr)
			{
				return;
			}
			Picking = EPicking::Machine;
			Targets.Reset();
			bAskingTargets = true;
			TargetsRequest = Link->NextRequestId();
			Link->Server_ListTargets(Piece.Get(), Draft.Role, TargetsRequest);
		}

		void AddLink(bool bMayEdit)
		{
			const bool bSensor = Draft.Role == ESlgBindingRole::Sensor;

			// 1. The machine.
			const FString Machine = bWorld ? SlgText::Str(ESlgText::TheWorld)
				: (TargetLabel.IsEmpty() ? SlgText::Str(ESlgText::NoMachine) : TargetLabel);
			Add(Text(SlgText::Str(ESlgText::Machine) + TEXT(": ") + Machine, HeadingColor, 12, "Bold"), 12.0f);
			TSharedRef<SWrapBox> Choice = MakeWrap();
			Choice->AddSlot()
			[
				Button(SlgText::Str(ESlgText::ChooseMachine), [this]() { Change([this]() { AskTargets(); }, false); },
					Picking == EPicking::Machine, bMayEdit)
			];
			if (bSensor)
			{
				Choice->AddSlot()
				[
					Button(SlgText::Str(ESlgText::TheWorld), [this]()
					{
						Change([this]() { Picking = EPicking::Nothing; ChooseWorld(); }, true);
					}, bWorld, bMayEdit)
				];
			}
			Add(Choice);
			if (Picking == EPicking::Machine)
			{
				AddTargets();
				return; // one question at a time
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
		}

		void AddTargets()
		{
			Add(Heading(SlgText::Str(ESlgText::NearbyMachines)), 8.0f);
			if (bAskingTargets || Targets.Num() == 0)
			{
				Add(Text(SlgText::Str(bAskingTargets ? ESlgText::Loading : ESlgText::NoMachinesNear), DimColor));
			}
			for (const FTarget& Target : Targets)
			{
				AFGBuildable* Building = Target.Building.Get();
				if (!IsValid(Building))
				{
					continue; // not on this machine (yet): it could be named, but not sent back
				}
				const FString Type = SlgText::BuildingName(Building->GetClass());
				FString Words = Target.Name.IsEmpty() ? Type : FString::Printf(TEXT("%s (%s)"), *Target.Name, *Type);
				Words += FString::Printf(TEXT("  -  %d m"), Target.Metres);
				if (Target.ControlledBy > 0)
				{
					Words += TEXT("  -  ") + SlgText::Fill(ESlgText::ControlledBy, FString::Printf(TEXT("%lld"), Target.ControlledBy));
				}
				const TWeakObjectPtr<AFGBuildable> Weak = Building;
				Add(WorldRow(Words, Building, [this, Weak, Name = Target.Name, ControlledBy = Target.ControlledBy]()
				{
					Change([this, &Weak, &Name, ControlledBy]()
					{
						Picking = EPicking::Nothing;
						if (AFGBuildable* Chosen = Weak.Get(); IsValid(Chosen))
						{
							ChooseTarget(Chosen, Name, ControlledBy);
						}
					}, true);
				}), 0.0f);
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
			for (const ECompare Mode : { ECompare::Any, ECompare::AtLeast, ECompare::Below })
			{
				if (Mode == ECompare::Any && ChosenUnit() == ESlgUnit::Hour && Compare != ECompare::Any)
				{
					continue;
				}
				const FString Words = Mode == ECompare::Any ? SlgText::Str(ESlgText::ModeAny)
					: SlgText::Str(Mode == ECompare::AtLeast ? ESlgText::ModeAtLeastThis : ESlgText::ModeBelowThis);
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
						SNew(SBox).WidthOverride(110.0f)
						[
							SAssignNew(NumberBox, SEditableTextBox)
							.Text(FText::FromString(NumberText))
							.HintText(SlgText::Get(ESlgText::NumberHint))
							.IsEnabled(bMayEdit)
							.SelectAllTextWhenFocused(true)
							.OnTextChanged_Lambda([this](const FText& NewText)
							{
								NumberText = NewText.ToString();
								bDirty = true;
							})
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6.0f, 0.0f, 0.0f, 0.0f)
					[
						Text(Unit)
					]
				];
			}
			Add(Wrap);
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
					*SlgText::ShortLabel(Pick.Other->GetPieceKind(), Pick.Other->GetView()));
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
		FString NumberText;
		bool bDirty = false;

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
		TSharedPtr<SEditableTextBox> NumberBox;
	};
}

TSharedRef<SlgWidgets::SSlgPage> SatisfactoryLogicUi::MakePiecePage(USatisfactoryLogicNet* Net, AFGPlayerController* Controller,
	ASatisfactoryLogicGate* Piece, int64 PartId)
{
	return SNew(SlgPiecePageLocal::SSlgPiecePage, Net, Controller, Piece, PartId);
}
