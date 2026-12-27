#include "SatisfactoryLogicInternal.h"

#include "SatisfactoryLogic.h"
#include "SatisfactoryLogicTickHandler.h"
#include "SatisfactoryLogicRemoteCallObject.h"
#include "Buildables/FGBuildable.h"
#include "Buildables/FGBuildableCircuitSwitch.h"
#include "Buildables/FGBuildablePipelinePump.h"
#include "Buildables/FGBuildableWidgetSign.h"
#include "Buildables/FGBuildablePowerPole.h"
#include "Buildables/FGBuildableFactory.h"
#include "Buildables/FGBuildableGenerator.h"
#include "Buildables/FGBuildableGeneratorFuel.h"
#include "Buildables/FGBuildableGeneratorNuclear.h"
#include "Buildables/FGBuildableLightSource.h"
#include "Buildables/FGBuildableLightsControlPanel.h"
#include "Buildables/FGBuildableManufacturer.h"
#include "Buildables/FGBuildablePipeReservoir.h"
#include "Buildables/FGBuildableResourceExtractorBase.h"
#include "Buildables/FGBuildableSplitterSmart.h"
#include "Buildables/FGBuildableStorage.h"
#include "Buildables/FGBuildableTrainPlatformCargo.h"
#include "Buildables/FGBuildableDockingStation.h"
#include "Buildables/FGBuildableDroneStation.h"
#include "Buildables/FGBuildableRailroadSignal.h"
#include "Buildables/FGBuildableRailroadSwitchControl.h"
#include "Buildables/FGBuildableTrainPlatform.h"
#include "FGCentralStorageSubsystem.h"
#include "FGRailroadTrackConnectionComponent.h"
#include "Buildables/FGBuildableElevator.h"
#include "Buildables/FGBuildableElevatorFloorStop.h"
#include "FGBuildableDoor.h"
#include "FGRecipe.h"
#include "FGRecipeManager.h"
#include "Net/NetPushModelHelpers.h"
#include "FGGamePhaseManager.h"
#include "FGResourceSinkSubsystem.h"
#include "GameFramework/GameStateBase.h"
#include "FGPlayerState.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Server/FGDSAuthenticationTypes.h"
#include "FGRailroadSignalBlock.h"
#include "UObject/UObjectIterator.h"
#include "UObject/UnrealType.h"
#include "CollisionQueryParams.h"
#include "Engine/EngineTypes.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "FGBuildableSubsystem.h"
#include "FGBuildingTagInterface.h"
#include "FGCircuitSubsystem.h"
#include "FGInventoryComponent.h"
#include "FGPlayerController.h"
#include "FGPowerCircuit.h"
#include "FGPowerConnectionComponent.h"
#include "FGPowerInfoComponent.h"
#include "FGSignTypes.h"
#include "FGTimeSubsystem.h"
#include "GameFramework/Pawn.h"
#include "Resources/FGItemDescriptor.h"
#include "Resources/FGNoneDescriptor.h"
#include "Subsystem/SubsystemActorManager.h"
#include "TimerManager.h"

#include <algorithm>

namespace SlgInternal
{
	const TCHAR* StatusName(slg::Status Status)
	{
		switch (Status)
		{
		case slg::Status::Ok: return TEXT("Ok");
		case slg::Status::BadSpec: return TEXT("BadSpec");
		case slg::Status::BadPin: return TEXT("BadPin");
		case slg::Status::UnknownComponent: return TEXT("UnknownComponent");
		case slg::Status::DuplicateId: return TEXT("DuplicateId");
		case slg::Status::RetiredId: return TEXT("RetiredId");
		case slg::Status::UnknownWire: return TEXT("UnknownWire");
		case slg::Status::DuplicateWire: return TEXT("DuplicateWire");
		case slg::Status::StaleBatch: return TEXT("StaleBatch");
		case slg::Status::LimitExceeded: return TEXT("LimitExceeded");
		case slg::Status::BadFrame: return TEXT("BadFrame");
		case slg::Status::WrongPhase: return TEXT("WrongPhase");
		case slg::Status::FormatCorrupt: return TEXT("FormatCorrupt");
		case slg::Status::FormatTooNew: return TEXT("FormatTooNew");
		}
		return TEXT("Unknown");
	}

	std::span<const std::uint8_t> AsSpan(const TArray<uint8>& Bytes)
	{
		return std::span<const std::uint8_t>(Bytes.GetData(), static_cast<std::size_t>(Bytes.Num()));
	}

	TArray<uint8> ToArray(const std::vector<std::uint8_t>& Bytes)
	{
		TArray<uint8> Out;
		Out.Append(Bytes.data(), static_cast<int32>(Bytes.size()));
		return Out;
	}

	FString DescribeSpec(const slg::Spec& Spec)
	{
		switch (Spec.kind)
		{
		case slg::Kind::Const: return FString::Printf(TEXT("const %u"), static_cast<uint32>(Spec.p0));
		case slg::Kind::Sensor: return TEXT("sensor");
		case slg::Kind::Actuator: return TEXT("actuator");
		case slg::Kind::Gate:
		{
			const TCHAR* Op = Spec.p0 == 0 ? TEXT("and") : (Spec.p0 == 1 ? TEXT("or") : TEXT("xor"));
			if (Spec.p0 == 1 && Spec.p1 == 1 && Spec.p2 == 1)
			{
				return TEXT("not");
			}
			if (Spec.p0 == 2 && Spec.p1 != 0)
			{
				return FString::Printf(TEXT("xnor %u inputs"), static_cast<uint32>(Spec.p2));
			}
			return FString::Printf(TEXT("%s%s %u inputs"), Spec.p1 != 0 ? TEXT("n") : TEXT(""), Op,
				static_cast<uint32>(Spec.p2));
		}
		case slg::Kind::Delay: return FString::Printf(TEXT("delay %u"), static_cast<uint32>(Spec.p0));
		case slg::Kind::Compare: return Spec.p0 == 0 ? TEXT("compare (in 0 = A, in 1 = B: A if B <= A, else 0)") : TEXT("subtract (in 0 = A, in 1 = B: max(A - B, 0))");
		case slg::Kind::Latch: return TEXT("latch (in 0 = set, in 1 = reset; reset wins)");
		case slg::Kind::Toggle: return TEXT("toggle (flips on each rising edge of in 0)");
		case slg::Kind::Clock:
			return FString::Printf(TEXT("clock period %u high %u"), static_cast<uint32>(Spec.p0), static_cast<uint32>(Spec.p1));
		case slg::Kind::Edge:
		{
			const TCHAR* Mode = Spec.p0 == 0 ? TEXT("rising") : (Spec.p0 == 1 ? TEXT("falling") : TEXT("both"));
			return FString::Printf(TEXT("edge %s (15 for one step when in 0 %s)"), Mode,
				Spec.p0 == 0 ? TEXT("goes from 0 to > 0") : (Spec.p0 == 1 ? TEXT("goes from > 0 to 0") : TEXT("changes between 0 and > 0")));
		}
		case slg::Kind::Pulse:
			return FString::Printf(TEXT("pulse %u steps (15 for %u steps after in 0 rises; a new rise restarts it)"),
				static_cast<uint32>(Spec.p0), static_cast<uint32>(Spec.p0));
		case slg::Kind::Counter:
			return FString::Printf(TEXT("counter 0..%u %s (in 0 = up, in 1 = down, in 2 = reset; counts rising edges)"),
				static_cast<uint32>(Spec.p0), Spec.p1 == 0 ? TEXT("clamp") : TEXT("wrap"));
		case slg::Kind::Random: return TEXT("random (in 0 = advance: a new value 0-15 every step while in 0 > 0)");
		case slg::Kind::DLatch: return TEXT("dlatch (in 0 = D, in 1 = enable: copies D while enable > 0, else holds)");
		case slg::Kind::Bit:
			return FString::Printf(TEXT("bit %u (15 if bit %u of in 0 is set, else 0)"), static_cast<uint32>(Spec.p0),
				static_cast<uint32>(Spec.p0));
		}
		return TEXT("?");
	}

	bool ParseInt(const FString& Text, int32 Min, int32 Max, int32& Out)
	{
		if (Text.IsEmpty() || !Text.IsNumeric() || Text.Contains(TEXT(".")) || Text.Contains(TEXT("-")))
		{
			return false;
		}
		const int64 Value = FCString::Atoi64(*Text);
		if (Value < Min || Value > Max)
		{
			return false;
		}
		Out = static_cast<int32>(Value);
		return true;
	}

	bool ParseId(const FString& Text, int32& Out)
	{
		return ParseInt(Text.StartsWith(TEXT("#")) ? Text.RightChop(1) : Text, 1, 2147483647, Out);
	}

	bool ParsePin(const FString& RawText, slg::Pin& Out)
	{
		const FString Text = RawText.StartsWith(TEXT("#")) ? RawText.RightChop(1) : RawText;
		FString Left = Text;
		FString Right;
		if (Text.Split(TEXT("."), &Left, &Right))
		{
			Right = Right.ToLower();
		}
		int32 Id = 0;
		if (!ParseInt(Left, 1, 2147483647, Id))
		{
			return false;
		}
		Out.component = static_cast<slg::ComponentId>(Id);
		if (Right.IsEmpty() || Right == TEXT("out") || Right == TEXT("o"))
		{
			Out.index = slg::kOut;
			return true;
		}
		int32 Index = 0;
		if (!ParseInt(Right, 0, 7, Index))
		{
			return false;
		}
		Out.index = static_cast<std::uint8_t>(Index);
		return true;
	}

	FString DescribePin(const slg::Pin& Pin)
	{
		return Pin.index == slg::kOut
			? FString::Printf(TEXT("#%u"), static_cast<uint32>(Pin.component))
			: FString::Printf(TEXT("#%u.%u"), static_cast<uint32>(Pin.component), static_cast<uint32>(Pin.index));
	}

	FString SwitchLabel(AFGBuildableCircuitSwitch* Switch)
	{
		if (!IsValid(Switch))
		{
			return TEXT("(switch missing)");
		}
		const FString Tag = IFGBuildingTagInterface::Execute_HasBuildingTag(Switch)
			? IFGBuildingTagInterface::Execute_GetBuildingTag(Switch)
			: FString();
		return Tag.IsEmpty() ? FString::Printf(TEXT("[%s]"), *Switch->GetName()) : FString::Printf(TEXT("\"%s\""), *Tag);
	}

	const TCHAR* SourceName(ESlgSensorSource Source)
	{
		switch (Source)
		{
		case ESlgSensorSource::Lever: return TEXT("lever");
		case ESlgSensorSource::PowerSide0: return TEXT("power0");
		case ESlgSensorSource::PowerSide1: return TEXT("power1");
		case ESlgSensorSource::FillInput: return TEXT("fill in");
		case ESlgSensorSource::FillOutput: return TEXT("fill out");
		case ESlgSensorSource::Fluid: return TEXT("fluid");
		case ESlgSensorSource::Running: return TEXT("running");
		case ESlgSensorSource::Battery: return TEXT("battery");
		case ESlgSensorSource::Fuse: return TEXT("fuse");
		case ESlgSensorSource::Load: return TEXT("load");
		case ESlgSensorSource::Flow: return TEXT("flow");
		case ESlgSensorSource::Day: return TEXT("day");
		case ESlgSensorSource::Hour: return TEXT("hour");
		case ESlgSensorSource::Docked: return TEXT("docked");
		case ESlgSensorSource::Transfer: return TEXT("transfer");
		case ESlgSensorSource::RailSignal: return TEXT("signal");
		case ESlgSensorSource::RailSwitch: return TEXT("railswitch");
		case ESlgSensorSource::Depot: return TEXT("depot");
		case ESlgSensorSource::Sink: return TEXT("sink");
		case ESlgSensorSource::Coupons: return TEXT("coupons");
		case ESlgSensorSource::Phase: return TEXT("phase");
		case ESlgSensorSource::Players: return TEXT("players");
		case ESlgSensorSource::Elevator: return TEXT("elevator");
		case ESlgSensorSource::Door: return TEXT("door");
		case ESlgSensorSource::Nuclear: return TEXT("nuclear warning");
		case ESlgSensorSource::Recipe: return TEXT("recipe");
		case ESlgSensorSource::ChannelRx: return TEXT("channel");
		}
		return TEXT("?");
	}

	bool HasInputWire(const slg::Simulator& Sim, slg::ComponentId Id)
	{
		for (const slg::Wire& Wire : Sim.netlist().wires())
		{
			if ((Wire.a.component == Id && Wire.a.index == 0) || (Wire.b.component == Id && Wire.b.index == 0))
			{
				return true;
			}
		}
		return false;
	}

	bool UsesSwitch(const FSlgBinding& Binding)
	{
		return Binding.Role == ESlgBindingRole::Sensor
			? (Binding.Source == ESlgSensorSource::Lever || Binding.Source == ESlgSensorSource::PowerSide0
				|| Binding.Source == ESlgSensorSource::PowerSide1)
			: Binding.ActuatorKind == ESlgActuatorKind::PowerSwitch;
	}

	FString ShortClassName(const UClass* Class)
	{
		if (Class == nullptr)
		{
			return TEXT("none");
		}
		FString ClassName = Class->GetName();
		ClassName.RemoveFromStart(TEXT("Build_"));
		ClassName.RemoveFromStart(TEXT("Desc_"));
		ClassName.RemoveFromEnd(TEXT("_C"));
		return ClassName;
	}

	bool IsUsableBuilding(const AFGBuildable* Building)
	{
		return Building->IsA<AFGBuildableFactory>() || Building->IsA<AFGBuildableSplitterSmart>()
			|| Building->IsA<AFGBuildableLightSource>() || Building->IsA<AFGBuildableLightsControlPanel>()
			|| Building->IsA<AFGBuildableCircuitSwitch>() || Building->IsA<AFGBuildablePowerPole>()
			|| Building->IsA<AFGBuildableWidgetSign>() || Building->IsA<AFGBuildableRailroadSignal>()
			|| Building->IsA<AFGBuildableRailroadSwitchControl>() || Building->IsA<AFGBuildableDoor>();
	}

	FProperty* DoorProperty(const TCHAR* Name)
	{
		FProperty* Property = FindFProperty<FProperty>(AFGBuildableDoor::StaticClass(), Name);
		return Property != nullptr && Property->GetElementSize() == 1 ? Property : nullptr;
	}

	bool ReadDoorOpen(const AFGBuildableDoor* Door, bool& bOutOpen)
	{
		static FProperty* const State = DoorProperty(TEXT("mDoorState"));
		if (State == nullptr)
		{
			return false;
		}
		const uint8 Value = *State->ContainerPtrToValuePtr<uint8>(Door);
		bOutOpen = Value == static_cast<uint8>(EDoorState::DS_Open) || Value == static_cast<uint8>(EDoorState::DS_Opening);
		return true;
	}

	bool DoorCanBeLocked(const AFGBuildableDoor* Door)
	{
		const FBoolProperty* CanLock = FindFProperty<FBoolProperty>(AFGBuildableDoor::StaticClass(), TEXT("mCanBeLocked"));
		return CanLock == nullptr || CanLock->GetPropertyValue_InContainer(Door);
	}

	bool WriteDoorConfiguration(AFGBuildableDoor* Door, EDoorConfiguration Wanted)
	{
		static FProperty* const Configuration = DoorProperty(TEXT("mDoorConfiguration"));
		static UFunction* const OnRep = AFGBuildableDoor::StaticClass()->FindFunctionByName(TEXT("OnRep_DoorConfiguration"));
		if (Configuration == nullptr || OnRep == nullptr || OnRep->ParmsSize != 0)
		{
			return false;
		}
		uint8* Value = Configuration->ContainerPtrToValuePtr<uint8>(Door);
		if (*Value == static_cast<uint8>(Wanted))
		{
			return true;
		}
		*Value = static_cast<uint8>(Wanted);
		// The engine helper finds the rep index by name, so the macro's argument form does not matter here.
		UNetPushModelHelpers::MarkPropertyDirty(Door, Configuration->GetFName());
		Door->ProcessEvent(OnRep, nullptr);
		Door->FlushNetDormancy();
		return true;
	}

	bool ReadNuclearWarning(const AFGBuildableGeneratorNuclear* Plant, uint8& OutValue)
	{
		static FProperty* const Warning = []() -> FProperty*
		{
			FProperty* Property = FindFProperty<FProperty>(AFGBuildableGeneratorNuclear::StaticClass(), TEXT("mCurrentGeneratorNuclearWarning"));
			return Property != nullptr && Property->GetElementSize() == 1 ? Property : nullptr;
		}();
		if (Warning == nullptr)
		{
			return false;
		}
		OutValue = FMath::Min<uint8>(*Warning->ContainerPtrToValuePtr<uint8>(Plant), 15);
		return true;
	}

	FString RecipeToken(const UClass* Recipe)
	{
		if (Recipe == nullptr)
		{
			return TEXT("@unknown-recipe");
		}
		FString Name = Recipe->GetName();
		Name.RemoveFromEnd(TEXT("_C"));
		return Name;
	}

	FString RecipeLabel(const UClass* Recipe)
	{
		return Recipe != nullptr ? UFGRecipe::GetRecipeName(const_cast<UClass*>(Recipe)).ToString() : FString(TEXT("(recipe missing)"));
	}

	bool IsDockSite(const AFGBuildable* Building)
	{
		return Building->IsA<AFGBuildableTrainPlatform>() || Building->IsA<AFGBuildableDockingStation>()
			|| Building->IsA<AFGBuildableDroneStation>();
	}

	bool HasTransfer(const AFGBuildable* Building)
	{
		return Building->IsA<AFGBuildableTrainPlatformCargo>() || Building->IsA<AFGBuildableDockingStation>()
			|| Building->IsA<AFGBuildableDroneStation>();
	}

	bool HasLoadMode(const AFGBuildable* Building)
	{
		return Building->IsA<AFGBuildableTrainPlatformCargo>() || Building->IsA<AFGBuildableDockingStation>();
	}

	bool ReadDocked(const AFGBuildable* Building, bool& bOutDocked)
	{
		if (const AFGBuildableTrainPlatformCargo* Cargo = Cast<AFGBuildableTrainPlatformCargo>(Building))
		{
			bOutDocked = Cargo->GetDockedActor() != nullptr;
			return true;
		}
		if (const AFGBuildableTrainPlatform* Platform = Cast<AFGBuildableTrainPlatform>(Building))
		{
			bOutDocked = Platform->GetDockingStatus() != ETrainPlatformDockingStatus::ETPDS_None;
			return true;
		}
		if (const AFGBuildableDockingStation* Station = Cast<AFGBuildableDockingStation>(Building))
		{
			bOutDocked = Station->GetDockedActor() != nullptr;
			return true;
		}
		if (const AFGBuildableDroneStation* Port = Cast<AFGBuildableDroneStation>(Building))
		{
			bOutDocked = Port->GetDockedDrone() != nullptr;
			return true;
		}
		return false;
	}

	bool ReadTransfer(const AFGBuildable* Building, bool& bOutMoving)
	{
		if (const AFGBuildableTrainPlatformCargo* Cargo = Cast<AFGBuildableTrainPlatformCargo>(Building))
		{
			bOutMoving = Cargo->IsLoadUnloading();
			return true;
		}
		if (const AFGBuildableDockingStation* Station = Cast<AFGBuildableDockingStation>(Building))
		{
			bOutMoving = Station->IsLoadUnloading();
			return true;
		}
		if (const AFGBuildableDroneStation* Port = Cast<AFGBuildableDroneStation>(Building))
		{
			bOutMoving = Port->IsTransferringItems();
			return true;
		}
		return false;
	}

	TArray<AFGBuildableElevatorFloorStop*> FloorsByHeight(const AFGBuildableElevator* Elevator)
	{
		TArray<AFGBuildableElevatorFloorStop*> Floors;
		for (AFGBuildableElevatorFloorStop* Floor : Elevator->GetElevatorFloorStops())
		{
			if (IsValid(Floor))
			{
				Floors.Add(Floor);
			}
		}
		Floors.Sort([](const AFGBuildableElevatorFloorStop& A, const AFGBuildableElevatorFloorStop& B)
		{
			return A.GetActorLocation().Z < B.GetActorLocation().Z;
		});
		return Floors;
	}

	uint8 CountReading(int64 Count, int32 Threshold, bool bBelow)
	{
		if (Threshold >= 0)
		{
			return (bBelow ? Count < Threshold : Count >= Threshold) ? 15 : 0;
		}
		return static_cast<uint8>(FMath::Clamp<int64>(Count, 0, 15));
	}

	FString NormalizeItemName(const FString& Text)
	{
		FString Out;
		for (const TCHAR Char : Text)
		{
			if (FChar::IsAlnum(Char))
			{
				Out.AppendChar(FChar::ToLower(Char));
			}
		}
		return Out;
	}

	TSubclassOf<UFGItemDescriptor> FindItemClass(const FString& Query, FString& OutError)
	{
		const FString Wanted = NormalizeItemName(Query);
		if (Wanted.IsEmpty())
		{
			OutError = TEXT("Name the item, e.g. /logic sensor depot Iron Plate");
			return nullptr;
		}
		TArray<UClass*> Exact;
		TArray<UClass*> Partial;
		for (TObjectIterator<UClass> It; It; ++It)
		{
			UClass* Class = *It;
			if (!Class->IsChildOf(UFGItemDescriptor::StaticClass())
				|| Class->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists))
			{
				continue;
			}
			const FString ClassName = Class->GetName();
			if (ClassName.StartsWith(TEXT("SKEL_")) || ClassName.StartsWith(TEXT("REINST_")) || ClassName.StartsWith(TEXT("TRASHCLASS_")))
			{
				continue;
			}
			const FString Short = NormalizeItemName(ShortClassName(Class));
			const FString Display = NormalizeItemName(UFGItemDescriptor::GetItemName(Class).ToString());
			if (Short == Wanted || Display == Wanted || NormalizeItemName(ClassName) == Wanted)
			{
				Exact.AddUnique(Class);
			}
			else if (!Display.IsEmpty() && Display.Contains(Wanted))
			{
				Partial.AddUnique(Class);
			}
		}
		const TArray<UClass*>& Found = Exact.Num() > 0 ? Exact : Partial;
		if (Found.Num() == 1)
		{
			return Found[0];
		}
		if (Found.Num() == 0)
		{
			OutError = FString::Printf(TEXT("No item called \"%s\". Use its name as the game shows it, e.g. Iron Plate."), *Query);
			return nullptr;
		}
		TArray<FString> Names;
		for (int32 Index = 0; Index < Found.Num() && Index < 6; ++Index)
		{
			Names.Add(UFGItemDescriptor::GetItemName(Found[Index]).ToString());
		}
		OutError = FString::Printf(TEXT("\"%s\" matches %d items: %s%s. Be more precise."), *Query, Found.Num(),
			*FString::Join(Names, TEXT(", ")), Found.Num() > 6 ? TEXT(", ...") : TEXT(""));
		return nullptr;
	}

	TSubclassOf<UFGRecipe> FindRecipeFor(AFGBuildableManufacturer* Machine, const FString& Query, FString& OutError)
	{
		const FString Wanted = NormalizeItemName(Query);
		AFGRecipeManager* Manager = AFGRecipeManager::Get(Machine->GetWorld());
		if (Wanted.IsEmpty() || Manager == nullptr)
		{
			OutError = TEXT("Name the recipe, e.g. IronPlate or CoatedIronPlate (no spaces).");
			return nullptr;
		}
		TArray<TSubclassOf<UFGRecipe>> Available;
		Manager->GetAvailableRecipesForProducer(Machine->GetClass(), Available);
		TArray<TSubclassOf<UFGRecipe>> Exact;
		TArray<TSubclassOf<UFGRecipe>> Partial;
		for (const TSubclassOf<UFGRecipe>& Recipe : Available)
		{
			if (Recipe.Get() == nullptr)
			{
				continue;
			}
			const FString Token = RecipeToken(Recipe.Get());
			FString Bare = Token;
			Bare.RemoveFromStart(TEXT("Recipe_"));
			const FString Display = NormalizeItemName(RecipeLabel(Recipe.Get()));
			if (NormalizeItemName(Token) == Wanted || NormalizeItemName(Bare) == Wanted || Display == Wanted)
			{
				Exact.Add(Recipe);
			}
			else if (!Display.IsEmpty() && Display.Contains(Wanted))
			{
				Partial.Add(Recipe);
			}
		}
		const TArray<TSubclassOf<UFGRecipe>>& Found = Exact.Num() > 0 ? Exact : Partial;
		if (Found.Num() == 1)
		{
			return Found[0];
		}
		const TArray<TSubclassOf<UFGRecipe>>& Listed = Found.Num() == 0 ? Available : Found;
		TArray<FString> Names;
		for (int32 Index = 0; Index < Listed.Num() && Names.Num() < 8; ++Index)
		{
			if (Listed[Index].Get() != nullptr)
			{
				Names.Add(RecipeLabel(Listed[Index].Get()).Replace(TEXT(" "), TEXT("")));
			}
		}
		const FString List = FString::Join(Names, TEXT(", ")) + (Listed.Num() > 8 ? TEXT(", ...") : TEXT(""));
		OutError = Found.Num() == 0
			? FString::Printf(TEXT("This machine has no unlocked recipe \"%s\". It can make: %s"), *Query, *List)
			: FString::Printf(TEXT("\"%s\" matches %d recipes: %s. Be more precise."), *Query, Found.Num(), *List);
		return nullptr;
	}

	bool SignTemplatesOf(const AFGBuildableWidgetSign* Sign, TArray<FString>& OutKeys, TArray<FString>& OutTemplates)
	{
		FPrefabSignData Data;
		Sign->GetSignPrefabData(Data);
		for (const TPair<FString, FString>& Element : Data.TextElementData)
		{
			if (Element.Value.Contains(TEXT("{v}")))
			{
				OutKeys.Add(Element.Key);
				OutTemplates.Add(Element.Value);
			}
		}
		return OutKeys.Num() > 0;
	}

	bool PickInventory(AFGBuildable* Building, bool bOutput, UFGInventoryComponent*& OutInventory, int32& OutOnlySlot)
	{
		OutInventory = nullptr;
		OutOnlySlot = INDEX_NONE;
		if (AFGBuildableGeneratorFuel* Generator = Cast<AFGBuildableGeneratorFuel>(Building))
		{
			if (!bOutput)
			{
				OutInventory = Generator->GetFuelInventory();
				// Only the fuel slot: a coal generator keeps its water (counted in litres) in the same inventory.
				if (OutInventory != nullptr && OutInventory->IsValidIndex(Generator->GetFuelInventoryIndex()))
				{
					OutOnlySlot = Generator->GetFuelInventoryIndex();
				}
			}
			else if (AFGBuildableGeneratorNuclear* Nuclear = Cast<AFGBuildableGeneratorNuclear>(Building))
			{
				OutInventory = Nuclear->GetWasteInventory();
			}
		}
		else if (AFGBuildableManufacturer* Manufacturer = Cast<AFGBuildableManufacturer>(Building))
		{
			OutInventory = bOutput ? Manufacturer->GetOutputInventory() : Manufacturer->GetInputInventory();
		}
		else if (AFGBuildableResourceExtractorBase* Extractor = Cast<AFGBuildableResourceExtractorBase>(Building))
		{
			OutInventory = bOutput ? Extractor->GetOutputInventory() : nullptr;
		}
		else if (AFGBuildableStorage* Storage = Cast<AFGBuildableStorage>(Building))
		{
			OutInventory = bOutput ? nullptr : Storage->GetStorageInventory();
		}
		else if (AFGBuildableTrainPlatformCargo* Platform = Cast<AFGBuildableTrainPlatformCargo>(Building))
		{
			OutInventory = bOutput ? nullptr : Platform->GetInventory();
		}
		else if (AFGBuildableDockingStation* TruckStation = Cast<AFGBuildableDockingStation>(Building))
		{
			// 0.5: the cargo, whether the station loads or unloads (the fuel has its own inventory, not read).
			OutInventory = bOutput ? nullptr : TruckStation->GetInventory();
		}
		else if (AFGBuildableDroneStation* Port = Cast<AFGBuildableDroneStation>(Building))
		{
			// 0.5: in = what the port sends (fed by belts, docked drones load from it), out = what drones unloaded here.
			OutInventory = bOutput ? Port->GetInputInventory() : Port->GetOutputInventory();
		}
		return IsValid(OutInventory);
	}

	bool ReadInventory(UFGInventoryComponent* Inventory, int32 OnlySlot, uint8& OutFill, int64& OutItems)
	{
		if (!IsValid(Inventory))
		{
			return false;
		}
		int64 Filled = 0;
		int64 Slots = 0;
		int64 LastItems = 0;
		int64 LastCapacity = 0;
		OutItems = 0;
		const int32 Size = Inventory->GetSizeLinear();
		for (int32 Index = 0; Index < Size; ++Index)
		{
			if (OnlySlot != INDEX_NONE && Index != OnlySlot)
			{
				continue;
			}
			++Slots;
			FInventoryStack Stack;
			if (!Inventory->GetStackFromIndex(Index, Stack) || !Stack.HasItems())
			{
				continue;
			}
			const TSubclassOf<UFGItemDescriptor> ItemClass = Stack.Item.GetItemClass();
			int64 Capacity = Inventory->GetSlotSize(Index, ItemClass);
			if (Capacity <= 0)
			{
				Capacity = UFGItemDescriptor::GetStackSize(ItemClass);
			}
			const int64 Items = Stack.NumItems;
			if (Capacity <= 0)
			{
				Capacity = Items; // unknown slot size: count the slot as full
			}
			OutItems += Items;
			LastItems = Items;
			LastCapacity = Capacity;
			Filled += Items >= Capacity ? FillScale : Items * FillScale / Capacity;
		}
		if (Slots == 0)
		{
			return false;
		}
		OutFill = Slots == 1
			? static_cast<uint8>(slg::host::fullness(LastItems, LastCapacity))
			: static_cast<uint8>(slg::host::fullness(Filled, Slots * FillScale));
		return true;
	}

	const slg::Spec* FindSpec(const slg::Simulator& Sim, int64 PartId)
	{
		// Ascending by id. This runs for every part several times a second, so it does not walk the list.
		const auto Parts = Sim.netlist().components();
		const auto Found = std::lower_bound(Parts.begin(), Parts.end(), PartId,
			[](const auto& Entry, int64 Id) { return static_cast<int64>(Entry.first) < Id; });
		return Found != Parts.end() && static_cast<int64>(Found->first) == PartId ? &Found->second : nullptr;
	}

	bool IsLive(const AFGBuildable* Building)
	{
		return IsValid(Building) && !Building->GetIsDismantled();
	}

	AFGBuildable* TargetOf(const FSlgBinding& Binding)
	{
		return UsesSwitch(Binding) ? static_cast<AFGBuildable*>(Binding.Switch.Get()) : Binding.Target.Get();
	}

	ESlgResult CleanName(const FString& Text, FString& OutName)
	{
		OutName.Reset();
		bool bLetter = false;
		// Bounded before anything else: the text comes from a player's machine.
		for (int32 Index = 0; Index < Text.Len() && Index < 4 * MaxNameLength; ++Index)
		{
			const uint32 Code = static_cast<uint32>(Text[Index]);
			if (Code == TEXT(' ') || Code == 0xA0)
			{
				if (!OutName.IsEmpty() && !OutName.EndsWith(TEXT(" ")))
				{
					OutName.AppendChar(TEXT(' '));
				}
				continue;
			}
			const bool bAscii = (Code >= 'a' && Code <= 'z') || (Code >= 'A' && Code <= 'Z');
			// Letters of other languages; not the invisible and direction marks, nor half characters.
			const bool bOther = (Code >= 0xC0 || Code == 0xAA || Code == 0xBA) && Code != 0xD7 && Code != 0xF7 && !(Code >= 0x2000 && Code <= 0x2BFF)
				&& Code != 0x3000 && !(Code >= 0xD800 && Code <= 0xF8FF) && Code < 0xFE00;
			const bool bDigit = Code >= '0' && Code <= '9';
			if (!bAscii && !bOther && !bDigit && Code != '-' && Code != '_')
			{
				return ESlgResult::BadName;
			}
			bLetter = bLetter || bAscii || bOther;
			OutName.AppendChar(Text[Index]);
		}
		OutName.TrimEndInline();
		if (!bLetter || OutName.Equals(TEXT("here"), ESearchCase::IgnoreCase))
		{
			return ESlgResult::BadName;
		}
		return Text.Len() < 4 * MaxNameLength && OutName.Len() <= MaxNameLength ? ESlgResult::Ok : ESlgResult::NameTooLong;
	}

	bool CleanMessage(const FString& Text, FString& OutMessage)
	{
		OutMessage.Reset();
		for (int32 Index = 0; Index < Text.Len() && OutMessage.Len() < MaxMessageLength; ++Index)
		{
			const uint32 Code = static_cast<uint32>(Text[Index]);
			// < and > are markup in the game's chat. A line break or a tab becomes a space.
			if (Code < 0x20 || Code == 0x7F || Code == 0x2028 || Code == 0x2029)
			{
				OutMessage.AppendChar(TEXT(' '));
			}
			else if (Code != '<' && Code != '>')
			{
				OutMessage.AppendChar(Text[Index]);
			}
		}
		OutMessage.TrimStartAndEndInline();
		return !OutMessage.IsEmpty();
	}

	FString CompareText(const FSlgBinding& Binding, const TCHAR* Unit)
	{
		if (Binding.Threshold < 0)
		{
			return FString();
		}
		const TCHAR* Sign = Binding.bExactly ? TEXT("=") : (Binding.bBelowThreshold ? TEXT("<") : TEXT(">="));
		FString Words = FString::Printf(TEXT("%s%d%s"), Sign, Binding.Threshold, Unit);
		if (!Binding.bExactly && Binding.OffThreshold >= 0)
		{
			Words += FString::Printf(TEXT(":%d%s"), Binding.OffThreshold, Unit);
		}
		return Words;
	}

	const TCHAR* CombineWord(ESlgCombine How)
	{
		return How == ESlgCombine::Total ? TEXT("total") : (How == ESlgCombine::Highest ? TEXT("highest") : TEXT("lowest"));
	}

	const TCHAR* SignModeWord(ESlgSignMode Mode)
	{
		return Mode == ESlgSignMode::Number ? TEXT("number") : (Mode == ESlgSignMode::OnOff ? TEXT("onoff") : TEXT("signal"));
	}

	bool LooksLikeCompare(const FString& Text)
	{
		return Text.StartsWith(TEXT(">=")) || Text.StartsWith(TEXT("<")) || Text.StartsWith(TEXT("="));
	}

	bool ParseCompare(const FString& Text, int32 Max, bool bPercent, FSlgBinding& OutLink)
	{
		if (!LooksLikeCompare(Text))
		{
			return false;
		}
		const bool bExactly = Text.StartsWith(TEXT("="));
		const bool bBelow = Text.StartsWith(TEXT("<"));
		const FString Numbers = Text.RightChop(bExactly || bBelow ? 1 : 2);
		FString First = Numbers;
		FString Second;
		const bool bMargin = Numbers.Split(TEXT(":"), &First, &Second);
		const auto Number = [Max, bPercent](const FString& Word, int32& Out)
		{
			return ParseInt(bPercent && Word.EndsWith(TEXT("%")) ? Word.LeftChop(1) : Word, 0, Max, Out);
		};
		int32 On = -1;
		int32 Off = -1;
		if (!Number(First, On) || (bMargin && (bExactly || !Number(Second, Off) || (bBelow ? Off < On : Off > On))))
		{
			return false;
		}
		OutLink.Threshold = On;
		OutLink.bBelowThreshold = bBelow;
		OutLink.bExactly = bExactly;
		OutLink.OffThreshold = Off;
		return true;
	}

	int64 ToLitres(float CubicMeters)
	{
		const double Litres = static_cast<double>(CubicMeters) * 1000.0;
		if (!FMath::IsFinite(Litres) || Litres <= 0.0)
		{
			return 0;
		}
		return static_cast<int64>(FMath::RoundToDouble(FMath::Min(Litres, 1.0e15)));
	}

	TArray<FSplitterSortRule> RedirectRules(const TArray<FSplitterSortRule>& Rules, int32 Output)
	{
		TArray<FSplitterSortRule> Redirected;
		for (const FSplitterSortRule& Rule : Rules)
		{
			const UClass* ItemClass = Rule.ItemClass.Get();
			if (ItemClass == nullptr || ItemClass->IsChildOf(UFGNoneDescriptor::StaticClass()))
			{
				continue;
			}
			bool bAlreadyThere = false;
			for (const FSplitterSortRule& Kept : Redirected)
			{
				bAlreadyThere = bAlreadyThere || Kept.ItemClass == Rule.ItemClass;
			}
			if (!bAlreadyThere)
			{
				Redirected.Add(FSplitterSortRule(Rule.ItemClass, Output));
			}
		}
		return Redirected;
	}

	bool SameRules(const TArray<FSplitterSortRule>& Left, const TArray<FSplitterSortRule>& Right)
	{
		if (Left.Num() != Right.Num())
		{
			return false;
		}
		for (int32 Index = 0; Index < Left.Num(); ++Index)
		{
			if (Left[Index].ItemClass != Right[Index].ItemClass || Left[Index].OutputIndex != Right[Index].OutputIndex)
			{
				return false;
			}
		}
		return true;
	}

	FString DescribeRules(const TArray<FSplitterSortRule>& Rules)
	{
		if (Rules.Num() == 0)
		{
			return TEXT("(no rules)");
		}
		TArray<FString> Parts;
		for (const FSplitterSortRule& Rule : Rules)
		{
			Parts.Add(FString::Printf(TEXT("[%s -> %d]"), *ShortClassName(Rule.ItemClass.Get()), Rule.OutputIndex));
		}
		return FString::Join(Parts, TEXT(" "));
	}

	bool ParseSplitterOutput(const FString& Text, int32& Out)
	{
		const FString Lower = Text.ToLower();
		if (Lower == TEXT("left")) { Out = 0; return true; }
		if (Lower == TEXT("center") || Lower == TEXT("centre") || Lower == TEXT("middle")) { Out = 1; return true; }
		if (Lower == TEXT("right")) { Out = 2; return true; }
		return ParseInt(Text, 0, 2, Out); // the number export writes
	}

	UFGPowerCircuit* CircuitOf(AFGBuildable* Building)
	{
		if (const AFGBuildableFactory* Factory = Cast<AFGBuildableFactory>(Building))
		{
			if (UFGPowerInfoComponent* Info = Factory->GetPowerInfo())
			{
				if (UFGPowerCircuit* Circuit = Info->GetPowerCircuit())
				{
					return Circuit;
				}
			}
		}
		TInlineComponentArray<UFGPowerConnectionComponent*> Connections(Building);
		for (UFGPowerConnectionComponent* Connection : Connections)
		{
			if (Connection != nullptr)
			{
				if (UFGPowerCircuit* Circuit = Connection->GetPowerCircuit())
				{
					return Circuit;
				}
			}
		}
		return nullptr;
	}

	bool HasPowerCircuit(AFGBuildable* Building)
	{
		return !Building->IsA<AFGBuildableCircuitSwitch>() && CircuitOf(Building) != nullptr;
	}

	uint8 PercentReading(double Part, double Whole, int32 Threshold, bool bBelow)
	{
		const double SafePart = FMath::IsFinite(Part) ? FMath::Max(Part, 0.0) : 0.0;
		const double SafeWhole = FMath::IsFinite(Whole) ? FMath::Max(Whole, 0.0) : 0.0;
		if (Threshold >= 0)
		{
			// part >= T% of whole  <=>  100 * part >= T * whole (a circuit with no capacity and no part is at 0 %).
			const bool bAtLeast = 100.0 * SafePart >= static_cast<double>(Threshold) * SafeWhole && !(SafeWhole <= 0.0 && SafePart <= 0.0 && Threshold > 0);
			return (bBelow ? !bAtLeast : bAtLeast) ? 15 : 0;
		}
		if (SafeWhole <= 0.0)
		{
			return SafePart > 0.0 ? 15 : 0;
		}
		return static_cast<uint8>(slg::host::fullness(static_cast<int64>(FMath::RoundToDouble(SafePart * 1000.0)),
			static_cast<int64>(FMath::RoundToDouble(SafeWhole * 1000.0))));
	}

	int64 PercentOf(double Part, double Whole)
	{
		if (!FMath::IsFinite(Part) || !FMath::IsFinite(Whole) || Whole <= 0.0 || Part <= 0.0)
		{
			return 0;
		}
		return static_cast<int64>(FMath::Min(FMath::FloorToDouble(100.0 * Part / Whole), 1.0e6));
	}

	bool HasStandby(const AFGBuildable* Building)
	{
		return Building->IsA<AFGBuildableManufacturer>() || Building->IsA<AFGBuildableGenerator>()
			|| Building->IsA<AFGBuildableResourceExtractorBase>();
	}

	FString Capabilities(AFGBuildable* Building)
	{
		TArray<FString> Parts;
		UFGInventoryComponent* Inventory = nullptr;
		int32 OnlySlot = INDEX_NONE;
		if (PickInventory(Building, false, Inventory, OnlySlot))
		{
			Parts.Add(TEXT("fill in"));
		}
		if (PickInventory(Building, true, Inventory, OnlySlot))
		{
			Parts.Add(TEXT("fill out"));
		}
		if (Building->IsA<AFGBuildablePipeReservoir>())
		{
			Parts.Add(TEXT("fluid"));
		}
		if (Building->IsA<AFGBuildableFactory>())
		{
			Parts.Add(TEXT("running"));
		}
		if (HasStandby(Building))
		{
			Parts.Add(TEXT("standby"));
		}
		if (HasPowerCircuit(Building))
		{
			Parts.Add(TEXT("battery fuse load"));
		}
		if (Building->IsA<AFGBuildablePipelinePump>())
		{
			Parts.Add(TEXT("flow valve"));
		}
		if (Building->IsA<AFGBuildableWidgetSign>())
		{
			Parts.Add(TEXT("sign"));
		}
		if (IsDockSite(Building))
		{
			Parts.Add(TEXT("docked"));
		}
		if (HasTransfer(Building))
		{
			Parts.Add(TEXT("transfer"));
		}
		if (HasLoadMode(Building))
		{
			Parts.Add(TEXT("loadmode"));
		}
		if (Building->IsA<AFGBuildableRailroadSignal>())
		{
			Parts.Add(TEXT("signal"));
		}
		if (Building->IsA<AFGBuildableRailroadSwitchControl>())
		{
			Parts.Add(TEXT("railswitch"));
		}
		if (Building->IsA<AFGBuildableElevator>())
		{
			Parts.Add(TEXT("elevator"));
		}
		if (Building->IsA<AFGBuildableDoor>())
		{
			Parts.Add(TEXT("door"));
		}
		if (Building->IsA<AFGBuildableManufacturer>())
		{
			Parts.Add(TEXT("recipe"));
		}
		if (Building->IsA<AFGBuildableGeneratorNuclear>())
		{
			Parts.Add(TEXT("nuclear"));
		}
		if (Building->IsA<AFGBuildableSplitterSmart>())
		{
			Parts.Add(TEXT("splitter"));
		}
		if (Building->IsA<AFGBuildableLightSource>() || Building->IsA<AFGBuildableLightsControlPanel>())
		{
			Parts.Add(TEXT("light"));
		}
		if (Building->IsA<AFGBuildableCircuitSwitch>())
		{
			Parts.Add(TEXT("lever power0 power1 switch"));
		}
		return FString::Join(Parts, TEXT(", "));
	}

	FString SpecCommand(const slg::Spec& Spec)
	{
		switch (Spec.kind)
		{
		case slg::Kind::Const: return FString::Printf(TEXT("add const %u"), static_cast<uint32>(Spec.p0));
		case slg::Kind::Gate:
		{
			if (Spec.p0 == 1 && Spec.p1 == 1 && Spec.p2 == 1)
			{
				return TEXT("add not");
			}
			const TCHAR* Op = Spec.p0 == 0 ? TEXT("and") : (Spec.p0 == 1 ? TEXT("or") : TEXT("xor"));
			const FString Name = Spec.p0 == 2 && Spec.p1 != 0 ? FString(TEXT("xnor")) : FString(Spec.p1 != 0 ? TEXT("n") : TEXT("")) + Op;
			return FString::Printf(TEXT("add %s %u"), *Name, static_cast<uint32>(Spec.p2));
		}
		case slg::Kind::Delay: return FString::Printf(TEXT("add delay %u"), static_cast<uint32>(Spec.p0));
		case slg::Kind::Compare: return Spec.p0 == 0 ? TEXT("add compare") : TEXT("add subtract");
		case slg::Kind::Latch: return TEXT("add latch");
		case slg::Kind::Toggle: return TEXT("add toggle");
		case slg::Kind::Clock: return FString::Printf(TEXT("add clock %u %u"), static_cast<uint32>(Spec.p0), static_cast<uint32>(Spec.p1));
		case slg::Kind::Edge: return Spec.p0 == 0 ? TEXT("add edge rising") : (Spec.p0 == 1 ? TEXT("add edge falling") : TEXT("add edge both"));
		case slg::Kind::Pulse: return FString::Printf(TEXT("add pulse %u"), static_cast<uint32>(Spec.p0));
		case slg::Kind::Counter:
			return FString::Printf(TEXT("add counter %u %s"), static_cast<uint32>(Spec.p0), Spec.p1 == 0 ? TEXT("clamp") : TEXT("wrap"));
		case slg::Kind::Random: return TEXT("add random");
		case slg::Kind::DLatch: return TEXT("add dlatch");
		case slg::Kind::Bit: return FString::Printf(TEXT("add bit %u"), static_cast<uint32>(Spec.p0));
		case slg::Kind::Sensor:
		case slg::Kind::Actuator:
			break;
		}
		return FString();
	}

	FString TemplateName(const FString& Text)
	{
		if (Text.IsEmpty() || Text.Len() > 40)
		{
			return FString();
		}
		for (const TCHAR Char : Text)
		{
			if (!FChar::IsAlnum(Char) && Char != TEXT('-') && Char != TEXT('_'))
			{
				return FString();
			}
		}
		return Text.ToLower();
	}

	FString TemplateDir()
	{
		return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("SatisfactoryLogic"), TEXT("Templates"));
	}

	FString TemplatePin(const slg::Pin& Pin, const TMap<uint32, int32>& Order)
	{
		const int32* K = Order.Find(static_cast<uint32>(Pin.component));
		if (K == nullptr)
		{
			return FString();
		}
		return Pin.index == slg::kOut ? FString::Printf(TEXT("%%%d"), *K) : FString::Printf(TEXT("%%%d.%u"), *K, static_cast<uint32>(Pin.index));
	}

	const TArray<FSlgPreset>& Presets()
	{
		static const TArray<FSlgPreset> List = {
			{ TEXT("hysteresis"), TEXT("<building> <low> <high> <switch>"),
				TEXT("turns the switch on when the building holds fewer than <low> items and off at <high> or more"),
				{ TEXT("sensor fill $1 <$2"), TEXT("sensor fill $1 >=$3"), TEXT("add latch"), TEXT("connect %1 %3.0"),
				  TEXT("connect %2 %3.1"), TEXT("actuator switch $4"), TEXT("connect %3 %4.0") } },
			{ TEXT("battery-backup"), TEXT("<pole or building> <low%> <high%> <switch>"),
				TEXT("turns the backup plant's switch on when the batteries fall below <low%> and off at <high%>"),
				{ TEXT("sensor battery $1 <$2"), TEXT("sensor battery $1 >=$3"), TEXT("add latch"), TEXT("connect %1 %3.0"),
				  TEXT("connect %2 %3.1"), TEXT("actuator switch $4"), TEXT("connect %3 %4.0") } },
			{ TEXT("blinker"), TEXT("<light>"), TEXT("blinks the light once a second"),
				{ TEXT("add clock 10 5"), TEXT("actuator light $1"), TEXT("connect %1 %2.0") } },
			{ TEXT("night-lights"), TEXT("<light or light panel>"), TEXT("turns the light on at night and off by day"),
				{ TEXT("sensor day"), TEXT("add not"), TEXT("connect %1 %2.0"), TEXT("actuator light $1"), TEXT("connect %2 %3.0") } },
			{ TEXT("unload-if-room"), TEXT("<freight platform or truck station> <container> <max items>"),
				TEXT("unloads while the container holds fewer than <max items>, else switches to loading"),
				{ TEXT("sensor fill $2 <$3"), TEXT("add not"), TEXT("connect %1 %2.0"), TEXT("actuator loadmode $1"),
				  TEXT("connect %2 %3.0") } },
		};
		return List;
	}

	FString PlayerKey(const AFGPlayerController* Player)
	{
		const APlayerState* State = Player != nullptr ? Player->GetPlayerState<APlayerState>() : nullptr;
		if (State == nullptr)
		{
			return TEXT("(server)");
		}
		const FUniqueNetIdRepl& Id = State->GetUniqueId();
		return Id.IsValid() ? Id.ToString() : State->GetPlayerName();
	}

	FString PlayerLabel(const AFGPlayerController* Player)
	{
		const APlayerState* State = Player != nullptr ? Player->GetPlayerState<APlayerState>() : nullptr;
		return State != nullptr ? State->GetPlayerName() : FString(TEXT("(server)"));
	}

	TArray<FString> UsageLines()
	{
		return {
			TEXT("Satisfactory Logic 1.2.1 - signals are 0..15, one logic step every 0.1 s."),
			TEXT("/logic ui  -> the logic panel on screen (buttons, live values, a command box) | values  -> every part's value now"),
			TEXT("[building] = a /logic name, @n from /logic near, or nothing for the building you are looking at."),
			TEXT("/logic near [word] [metres] | buildings [word] | look | name <name> [building] | unname <name>"),
			TEXT("/logic label #part [name]  -> names a part (nothing: takes it away); a name works wherever #part does, with _ for spaces"),
			TEXT("N can be a margin in any sensor: >=80:60 is ON from 80 and OFF below 60; <20:80 the other way round; =80 is exactly 80"),
			TEXT("/logic also #sensor [building] | combine #sensor lowest|highest|total  -> one sensor, several machines (all, any, together)"),
			TEXT("/logic actuator message <text>  -> a chat message when it turns on | show #output signal|onoff|number  -> what a sign shows"),
			TEXT("/logic sensor fill [in|out] [building] [>=N|<N]  -> how full (0-15), or 15/0 against N items"),
			TEXT("/logic sensor fluid [building] [>=N%|<N%] | running [building] | lever|power0|power1 [switch]  (switches: /logic switches)"),
			TEXT("/logic actuator standby [building] (runs while > 0) | light [building] | splitter left|center|right [building]"),
			TEXT("/logic actuator [switch] <switch name or @n>  -> turns a power switch on (>0) or off (0)"),
			TEXT("/logic sensor battery|load [building] [>=N%|<N%] | fuse [building]  -> the building's power circuit"),
			TEXT("/logic actuator fuse [building]  -> resets the blown fuse of its circuit when the signal goes from 0 to > 0"),
			TEXT("/logic sensor flow [pump or valve] [>=N%|<N%] | actuator valve [pump or valve]  -> 0 closed .. 15 fully open"),
			TEXT("/logic sensor day | hour [>=H|<H]  -> the clock | actuator sign [sign]  -> the value replaces {v} in the sign's texts"),
			TEXT("/logic sensor docked|transfer [station, platform, truck station or drone port]  -> 15 while docked / moving cargo"),
			TEXT("/logic sensor signal [rail signal] (15 = clear) | railswitch [switch] (its position) | depot <item> [>=N|<N]"),
			TEXT("/logic actuator loadmode [freight platform or truck station] (load > 0, unload 0) | railswitch [switch] (position)"),
			TEXT("/logic sensor sink [>=N%|<N%] | coupons [>=N|<N] | phase | players [>=N|<N] | elevator [elevator]  (its floor)"),
			TEXT("/logic actuator elevator [elevator]  -> sends the cabin to floor <signal> (0 the lowest) when the signal changes"),
			TEXT("/logic sensor door [door] (15 = open) | actuator door [open] [door]  -> locked with 0, automatic (or held open) when > 0"),
			TEXT("/logic sensor recipe <recipe> [machine] (15 = makes it) | nuclear [plant] (0 ok, 1 waste full, 2 fuel and waste differ)"),
			TEXT("/logic actuator recipe <r0>,<r1>,... [machine]  -> recipe number <signal>, set once the machine is empty (no spaces)"),
			TEXT("/logic actuator tx <channel> | sensor rx <channel>  -> wireless: rx reads the highest value sent on the channel"),
			TEXT("/logic sensor fill ... /N | depot <item> /N  -> one step every N items (0-15), for counts bigger than 15"),
			TEXT("/logic export <name> | import <name> [args] | preset [<name> args] | templates  -> save and reuse circuits"),
			TEXT("/logic permissions [everyone|owners|admins]  -> who may change the logic (admins change it)"),
			TEXT("/logic add const <0-15> | not | and|or|xor|nand|nor|xnor [inputs 1-8] | delay <1-255>"),
			TEXT("/logic add compare | subtract | latch | toggle | clock <period> <high>"),
			TEXT("/logic add edge [rising|falling|both] | pulse <steps 1-4096> | counter <max 1-15> [clamp|wrap] | random | dlatch | bit <0-3>"),
			TEXT("/logic connect #<from> #<to>.<input>   e.g. connect #1 #3.0 = output of part 1 to input 0 of part 3"),
			TEXT("/logic disconnect #a #b.n | remove #id | set #const <0-15>"),
			TEXT("/logic pulse #sensor | level #sensor  -> how a sensor is read (only the instant it changes, or its level); not the pulse part"),
			TEXT("/logic list | status | resync | clear confirm"),
		};
	}
}
