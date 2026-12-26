// /logic selftest (1.1): checks on a real server what no test of the core can reach: that placed pieces and cables make
// the right parts and wires, and that everything goes away again. It uses the same functions as the players. The world
// may be paused (a server does that when it is empty), so every step that normally waits for a tick is called here.

#include "SatisfactoryLogicSubsystem.h"

#include "SatisfactoryLogic.h"
#include "SatisfactoryLogicBuildables.h"
#include "SatisfactoryLogicCable.h"
#include "SatisfactoryLogicInternal.h"
#include "SatisfactoryLogicPieces.h"
#include "Buildables/FGBuildable.h"
#include "Buildables/FGBuildableSplitterSmart.h"
#include "Engine/World.h"
#include "FGBuildableSubsystem.h"
#include "FGDismantleInterface.h"
#include "Resources/FGWildCardDescriptor.h"
#include "Resources/FGBuildingDescriptor.h"
#include "UObject/SoftObjectPath.h"

using namespace SlgInternal;

namespace SlgSelfTestLocal
{
	const TCHAR* const SplitterDescriptorPath = TEXT("/Game/FactoryGame/Buildable/Factory/CA_SplitterSmart/"
		"Desc_ConveyorAttachmentSplitterSmart.Desc_ConveyorAttachmentSplitterSmart_C");

	/** High above the middle of the map: nothing is built there, and nothing there touches a real factory. */
	const FVector Site(0.0, 0.0, 180000.0);

	struct FReport
	{
		TArray<FString> Lines;
		int32 Passed = 0;
		int32 Failed = 0;

		void Check(bool bGood, const TCHAR* What)
		{
			(bGood ? Passed : Failed) += 1;
			Lines.Add(FString::Printf(TEXT("%s  %s"), bGood ? TEXT("ok  ") : TEXT("FAIL"), What));
		}
	};

	AFGBuildable* Spawn(UWorld* World, UClass* BuildingClass, int32 Place)
	{
		AFGBuildableSubsystem* Buildables = AFGBuildableSubsystem::Get(World);
		if (Buildables == nullptr || BuildingClass == nullptr)
		{
			return nullptr;
		}
		const FTransform Where(Site + FVector(400.0 * Place, 0.0, 0.0));
		AFGBuildable* Building = Buildables->BeginSpawnBuildable(BuildingClass, Where);
		if (Building != nullptr)
		{
			Building->FinishSpawning(Where);
		}
		return Building;
	}

	bool IsGone(const AFGBuildable* Building)
	{
		return !IsValid(Building) || Building->GetIsDismantled() || Building->IsActorBeingDestroyed();
	}

	/** As the build gun does: the children first, then the thing itself. */
	void Dismantle(AFGBuildable* Building)
	{
		if (IsGone(Building))
		{
			return;
		}
		TArray<AActor*> Children;
		IFGDismantleInterface::Execute_GetChildDismantleActors(Building, Children);
		for (AActor* Child : Children)
		{
			if (AFGBuildable* ChildBuilding = Cast<AFGBuildable>(Child); !IsGone(ChildBuilding))
			{
				IFGDismantleInterface::Execute_Dismantle(ChildBuilding);
			}
		}
		if (!IsGone(Building))
		{
			IFGDismantleInterface::Execute_Dismantle(Building);
		}
	}

	bool AllGoTo(const AFGBuildableSplitterSmart* Splitter, int32 Output)
	{
		const TArray<FSplitterSortRule> Rules = Splitter->GetSortRules();
		for (const FSplitterSortRule& Rule : Rules)
		{
			if (Rule.OutputIndex != Output)
			{
				return false;
			}
		}
		return Rules.Num() > 0;
	}
}

TArray<FString> ASatisfactoryLogicSubsystem::RunSelfTest()
{
	using namespace SlgSelfTestLocal;
	UWorld* World = GetWorld();
	if (World == nullptr || !HasAuthority() || Runtime == nullptr || bFrozen)
	{
		return { FString(TEXT("The logic is not running; nothing was tested.")) };
	}
	if (World->GetNumPlayerControllers() > 0)
	{
		return { FString(TEXT("The self-test builds and removes things: run it only when nobody is connected.")) };
	}

	// What the world must look like again at the end.
	DrainPending();
	const size_t PartsBefore = Runtime->Sim.netlist().components().size();
	const size_t WiresBefore = Runtime->Sim.netlist().wires().size();
	const int32 BindingsBefore = Bindings.Num();
	const auto WireCount = [this]() { return Runtime->Sim.netlist().wires().size(); };

	FReport Report;
	const auto NewPiece = [World](UClass* PieceClass, int32 Place)
	{
		return Cast<ASatisfactoryLogicGate>(Spawn(World, PieceClass, Place));
	};
	ASatisfactoryLogicGate* Lever = NewPiece(ASatisfactoryLogicLever::StaticClass(), 0);
	ASatisfactoryLogicGate* And = NewPiece(ASatisfactoryLogicGateAnd::StaticClass(), 1);
	ASatisfactoryLogicGate* Not = NewPiece(ASatisfactoryLogicGateNot::StaticClass(), 2);
	ASatisfactoryLogicGate* OutputA = NewPiece(ASatisfactoryLogicOutput::StaticClass(), 3);
	ASatisfactoryLogicGate* OutputB = NewPiece(ASatisfactoryLogicOutput::StaticClass(), 4);
	ASatisfactoryLogicGate* Sensor = NewPiece(ASatisfactoryLogicSensor::StaticClass(), 5);
	const TArray<ASatisfactoryLogicGate*> Built = { Lever, And, Not, OutputA, OutputB, Sensor };
	DrainPending();

	bool bAllParts = true;
	for (const ASatisfactoryLogicGate* Piece : Built)
	{
		bAllParts = bAllParts && IsValid(Piece) && Piece->GetPartId() > 0 && FindPiece(Piece->GetPartId()) == Piece;
	}
	Report.Check(bAllParts, TEXT("each placed piece gets its own part"));
	AFGBuildable* SplitterBuilding = nullptr;

	if (bAllParts)
	{
		// Cables.
		ASatisfactoryLogicCable* First = nullptr;
		Report.Check(SpawnCable(Lever, And, 0, nullptr, &First) == ESlgResult::Ok, TEXT("a cable from the lever to the AND"));
		Report.Check(SpawnCable(Not, And, 0, nullptr) == ESlgResult::InputTaken,
			TEXT("a second cable on the same input is refused, also before the first one is linked"));
		DrainPending();
		Report.Check(IsValid(First) && First->IsLinked() && WireCount() == WiresBefore + 1, TEXT("the cable makes one wire"));
		Report.Check(SpawnCable(Not, And, 0, nullptr) == ESlgResult::InputTaken, TEXT("a second cable on a taken input is refused"));
		Report.Check(CheckCable(Lever, 0xFF, Not, 0xFF, nullptr) == ESlgResult::NotOutputToInput, TEXT("output to output is refused"));
		Report.Check(CheckCable(And, 0xFF, And, 1, nullptr) == ESlgResult::SamePart, TEXT("a piece joined to itself is refused"));

		// Cables of a save that find their input taken: they stay, dark, take nothing with them when they go, and connect as
		// soon as the input is free.
		AFGBuildableSubsystem* Buildables = AFGBuildableSubsystem::Get(World);
		const FTransform Where(Not->GetPortLocation(0xFF));
		const auto LoadedCable = [this, Buildables, &Where, Not, And]()
		{
			ASatisfactoryLogicCable* Cable = Buildables != nullptr ? Cast<ASatisfactoryLogicCable>(
				Buildables->BeginSpawnBuildable(ASatisfactoryLogicCable::StaticClass(), Where)) : nullptr;
			if (Cable != nullptr)
			{
				Cable->SetEnds(Not, And, 0);
				Cable->FinishSpawning(Where);
				DrainPending();
				DestroyDoomedCables();
			}
			return Cable;
		};
		ASatisfactoryLogicCable* Late = LoadedCable();
		Report.Check(!IsGone(Late) && !Late->IsLinked() && WireCount() == WiresBefore + 1,
			TEXT("a loaded cable on a taken input stays and is not linked"));
		Dismantle(Late);
		DrainPending();
		Report.Check(IsValid(First) && First->IsLinked() && WireCount() == WiresBefore + 1, TEXT("removing it leaves the good wire alone"));
		ASatisfactoryLogicCable* Waiting = LoadedCable();
		Dismantle(First);
		DrainPending();
		Report.Check(IsGone(First) && !IsGone(Waiting) && Waiting->IsLinked() && WireCount() == WiresBefore + 1,
			TEXT("a waiting cable connects as soon as its input is free"));

		// Dismantling a piece in the middle of a circuit.
		ASatisfactoryLogicCable* Second = nullptr;
		Report.Check(SpawnCable(And, Not, 0, nullptr, &Second) == ESlgResult::Ok, TEXT("a cable from the AND to the NOT"));
		DrainPending();
		Report.Check(WireCount() == WiresBefore + 2, TEXT("two wires now"));
		Dismantle(And);
		DrainPending();
		DestroyDoomedCables();
		Report.Check(IsGone(Waiting) && IsGone(Second) && WireCount() == WiresBefore, TEXT("dismantling a piece removes its two cables"));
		Report.Check(FindPiece(Lever->GetPartId()) == Lever && FindPiece(Not->GetPartId()) == Not, TEXT("the pieces at the other ends stay"));

		// Taking a splitter over from another part, and giving it back.
		const TSubclassOf<UFGBuildingDescriptor> Descriptor = FSoftClassPath(SplitterDescriptorPath).TryLoadClass<UFGBuildingDescriptor>();
		SplitterBuilding = Descriptor != nullptr ? Spawn(World, UFGBuildingDescriptor::GetBuildableClass(Descriptor), 6) : nullptr;
		AFGBuildableSplitterSmart* Splitter = Cast<AFGBuildableSplitterSmart>(SplitterBuilding);
		Report.Check(Splitter != nullptr, TEXT("a smart splitter for the test"));
		if (Splitter != nullptr)
		{
			Splitter->SetSortRules({ FSplitterSortRule(UFGWildCardDescriptor::StaticClass(), 2) });
			const int64 IdA = OutputA->GetPartId();
			const int64 IdB = OutputB->GetPartId();
			FSlgLinkSettings Settings;
			Settings.Role = ESlgBindingRole::Actuator;
			Settings.Output = ESlgActuatorKind::Splitter;
			Settings.Target = Splitter;
			Settings.bChangeTarget = true;
			int64 Detail = 0;
			Report.Check(ConfigureLink(IdA, Settings, false, nullptr, Detail) == ESlgResult::BadNumber, TEXT("no side chosen is refused"));
			Settings.SplitterOutput = 0;
			Report.Check(ConfigureLink(IdA, Settings, false, nullptr, Detail) == ESlgResult::Ok, TEXT("the first output takes the splitter"));
			SpawnCable(Lever, OutputA, 0, nullptr);
			SpawnCable(Lever, OutputB, 0, nullptr);
			DrainPending();
			const auto Write = [this](int64 PartId, uint8 Value)
			{
				FSlgBinding* Binding = FindBindingMutable(PartId);
				return Binding != nullptr && WriteActuator(*Binding, Value);
			};
			Report.Check(Write(IdA, 15) && AllGoTo(Splitter, 0), TEXT("ON sends everything to side 0"));
			Report.Check(ConfigureLink(IdB, Settings, false, nullptr, Detail) == ESlgResult::TargetBusy && Detail == IdA,
				TEXT("another output is told who has the splitter"));
			Report.Check(ConfigureLink(IdB, Settings, true, nullptr, Detail) == ESlgResult::Ok && FindBinding(IdA) == nullptr
				&& FindPiece(IdA) == OutputA, TEXT("taking over moves the link and leaves the old piece"));
			Report.Check(ReleasedSides.Contains(IdA), TEXT("the old output remembers its side for the way back"));
			ApplyPendingRestores();
			Report.Check(AllGoTo(Splitter, 2), TEXT("the splitter has its own rule (side 2) again after the take-over"));
			Report.Check(Write(IdB, 15) && AllGoTo(Splitter, 0), TEXT("the new output drives it"));
			Report.Check(Write(IdB, 0) && AllGoTo(Splitter, 2), TEXT("OFF gives back side 2"));
			Write(IdB, 15);
			Report.Check(Disconnect(IdB, 0, nullptr) == ESlgResult::Ok && Write(IdB, 15) && AllGoTo(Splitter, 2),
				TEXT("disconnecting its input while ON gives back side 2"));
		}

		// A sensor on the world, and the lever.
		FSlgLinkSettings Clock;
		Clock.Role = ESlgBindingRole::Sensor;
		Clock.Source = ESlgSensorSource::Hour;
		Clock.Threshold = 24;
		int64 Unused = 0;
		Report.Check(ConfigureLink(Sensor->GetPartId(), Clock, false, nullptr, Unused) == ESlgResult::BadNumber, TEXT("hour 24 is refused"));
		Clock.Threshold = 6;
		Report.Check(ConfigureLink(Sensor->GetPartId(), Clock, false, nullptr, Unused) == ESlgResult::Ok, TEXT("a sensor reads the hour"));
		Report.Check(SetLever(Lever->GetPartId(), true, nullptr) == ESlgResult::Ok && WireCount() >= WiresBefore, TEXT("the lever turns ON"));
	}

	// Everything goes, whatever happened above.
	for (ASatisfactoryLogicGate* Piece : Built)
	{
		Dismantle(Piece);
	}
	DrainPending();
	DestroyDoomedCables();
	ApplyPendingRestores();
	Dismantle(SplitterBuilding);
	const slg::Netlist& After = Runtime->Sim.netlist();
	Report.Check(After.components().size() == PartsBefore && After.wires().size() == WiresBefore && Bindings.Num() == BindingsBefore,
		TEXT("parts, connections and links are as before the test"));

	int32 LiveCables = 0;
	for (const TWeakObjectPtr<ASatisfactoryLogicCable>& Entry : Cables)
	{
		LiveCables += IsGone(Entry.Get()) ? 0 : 1;
	}
	Report.Lines.Add(FString::Printf(TEXT("World now: %d parts, %d connections, %d links, %d cables. Compare these after a save and a restart."),
		static_cast<int32>(After.components().size()), static_cast<int32>(After.wires().size()), Bindings.Num(), LiveCables));
	Report.Lines.Add(FString::Printf(TEXT("SELFTEST %s: %d passed, %d failed"), Report.Failed == 0 ? TEXT("PASS") : TEXT("FAIL"),
		Report.Passed, Report.Failed));
	UE_LOG(LogSatisfactoryLogic, Display, TEXT("[SATLOGIC] event=SelfTest passed=%d failed=%d"), Report.Passed, Report.Failed);
	return Report.Lines;
}
