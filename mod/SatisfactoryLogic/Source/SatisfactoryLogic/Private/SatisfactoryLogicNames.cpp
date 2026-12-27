// 1.2: names. A machine keeps its name in the list /logic name has always used (a power switch in the game's own tag), and
// a part has a name of its own. Windows and commands read and write the same ones.

#include "SatisfactoryLogicSubsystem.h"

#include "SatisfactoryLogic.h"
#include "SatisfactoryLogicBuildables.h"
#include "SatisfactoryLogicInternal.h"
#include "Buildables/FGBuildable.h"
#include "FGBuildingTagInterface.h"
#include "FGPlayerController.h"

using namespace SlgInternal;

namespace SlgNamesLocal
{
	/** A command splits its line at the spaces, so there a space is written as _. */
	bool SameName(const FString& Left, const FString& Right)
	{
		return Left.Replace(TEXT(" "), TEXT("_")).Equals(Right.Replace(TEXT(" "), TEXT("_")), ESearchCase::IgnoreCase);
	}

	bool HasTag(const AFGBuildable* Building)
	{
		// Execute_ on an object that does not implement the interface asserts.
		return Building->GetClass()->ImplementsInterface(UFGBuildingTagInterface::StaticClass());
	}
}

using namespace SlgNamesLocal;

FString ASatisfactoryLogicSubsystem::PartNameOf(int64 PartId) const
{
	const FSlgPartName* Found = PartNames.FindByPredicate([PartId](const FSlgPartName& Entry) { return Entry.ComponentId == PartId; });
	return Found != nullptr ? Found->Name : FString();
}

FString ASatisfactoryLogicSubsystem::PartNameSuffix(int64 PartId) const
{
	const FString Name = PartNameOf(PartId);
	return Name.IsEmpty() ? FString() : FString::Printf(TEXT(" \"%s\""), *Name);
}

ESlgResult ASatisfactoryLogicSubsystem::SetPartName(int64 PartId, const FString& Name, AFGPlayerController* Player)
{
	if (const ESlgResult Allowed = CheckEdit(PartId, Player); Allowed != ESlgResult::Ok)
	{
		return Allowed;
	}
	FString Clean;
	const bool bRemove = Name.TrimStartAndEnd().IsEmpty();
	if (!bRemove)
	{
		if (const ESlgResult Good = CleanName(Name, Clean); Good != ESlgResult::Ok)
		{
			return Good;
		}
		for (const FSlgPartName& Entry : PartNames)
		{
			if (Entry.ComponentId != PartId && SameName(Entry.Name, Clean))
			{
				return ESlgResult::NameTaken;
			}
		}
	}
	PartNames.RemoveAll([PartId](const FSlgPartName& Entry) { return Entry.ComponentId == PartId; });
	if (!bRemove)
	{
		FSlgPartName Entry;
		Entry.ComponentId = PartId;
		Entry.Name = Clean;
		PartNames.Add(Entry);
	}
	++ViewRevision;
	UE_LOG(LogSatisfactoryLogic, Display, TEXT("[SATLOGIC] event=PartNamed part=%lld name=%s player=%s"), PartId, *Clean,
		*PlayerLabel(Player));
	return ESlgResult::Ok;
}

ESlgResult ASatisfactoryLogicSubsystem::SetBuildingName(AFGBuildable* Building, const FString& Name, AFGPlayerController* Player)
{
	if (bFrozen || Runtime == nullptr)
	{
		return bFrozen ? ESlgResult::Frozen : ESlgResult::NotRunning;
	}
	if (const ESlgResult Allowed = CheckPermission(Player); Allowed != ESlgResult::Ok)
	{
		return Allowed;
	}
	if (!IsLive(Building) || !IsUsableBuilding(Building))
	{
		return ESlgResult::BadTarget;
	}
	FString Clean;
	const bool bRemove = Name.TrimStartAndEnd().IsEmpty();
	if (const ESlgResult Good = bRemove ? ESlgResult::Ok : CleanName(Name, Clean); Good != ESlgResult::Ok)
	{
		return Good;
	}
	// A new name for a named machine takes the old one away, which only an admin may do while parts have owners.
	const FString Old = NameOf(Building);
	if (Permission == ESlgPermission::Owners && !IsAdmin(Player) && !Old.IsEmpty() && !Old.Equals(Clean, ESearchCase::IgnoreCase))
	{
		return ESlgResult::NoPermission;
	}
	BuildingNames.RemoveAll([](const FSlgBuildingName& Entry) { return !IsValid(Entry.Building.Get()); });
	if (!bRemove)
	{
		for (AFGBuildable* Other : ListUsableBuildings())
		{
			if (Other != Building && SameName(NameOf(Other), Clean))
			{
				return ESlgResult::NameTaken;
			}
		}
	}
	BuildingNames.RemoveAll([Building](const FSlgBuildingName& Entry) { return Entry.Building.Get() == Building; });
	if (HasTag(Building))
	{
		// The entry above would hide the tag, so it is gone even when the tag is what changes.
		IFGBuildingTagInterface::Execute_SetBuildingTag(Building, Clean);
		IFGBuildingTagInterface::Execute_SetHasBuildingTag(Building, !bRemove);
	}
	else if (!bRemove)
	{
		FSlgBuildingName Entry;
		Entry.Name = Clean;
		Entry.Building = Building;
		BuildingNames.Add(Entry);
	}
	++ViewRevision;
	UE_LOG(LogSatisfactoryLogic, Display, TEXT("[SATLOGIC] event=MachineNamed machine=%s name=%s player=%s"), *Building->GetName(), *Clean,
		*PlayerLabel(Player));
	return ESlgResult::Ok;
}

AFGBuildable* ASatisfactoryLogicSubsystem::MachineOf(int64 PartId, const FString& Key) const
{
	const FSlgBinding* Binding = FindBinding(PartId);
	if (Binding == nullptr)
	{
		return nullptr;
	}
	AFGBuildable* First = TargetOf(*Binding);
	if (Key.IsEmpty())
	{
		return IsLive(First) ? First : nullptr;
	}
	if (IsLive(First) && First->GetName() == Key)
	{
		return First;
	}
	for (const TObjectPtr<AFGBuildable>& More : Binding->MoreTargets)
	{
		if (AFGBuildable* Building = More.Get(); IsLive(Building) && Building->GetName() == Key)
		{
			return Building;
		}
	}
	return nullptr;
}

TArray<FString> ASatisfactoryLogicSubsystem::ResolvePartNames(const TArray<FString>& Args) const
{
	TArray<FString> Resolved = Args;
	if (Args.Num() < 2 || PartNames.Num() == 0)
	{
		return Resolved;
	}
	static const TCHAR* const OnePart[] = { TEXT("remove"), TEXT("set"), TEXT("pulse"), TEXT("level"), TEXT("label"), TEXT("also"),
		TEXT("combine"), TEXT("show") };
	static const TCHAR* const TwoParts[] = { TEXT("connect"), TEXT("disconnect"), TEXT("wire"), TEXT("unwire") };
	const FString Verb = Args[0].ToLower();
	int32 Count = 0;
	for (const TCHAR* Word : OnePart)
	{
		Count = Verb == Word ? 1 : Count;
	}
	for (const TCHAR* Word : TwoParts)
	{
		Count = Verb == Word ? 2 : Count;
	}
	for (int32 Index = 1; Index <= Count && Index < Args.Num(); ++Index)
	{
		// "horno.0" is input 0 of the part "horno"; a name has no dots and at least one letter, so it is never a number.
		const FString Whole = Args[Index].StartsWith(TEXT("#")) ? Args[Index].RightChop(1) : Args[Index];
		FString Name = Whole;
		FString Port;
		const bool bPort = Whole.Split(TEXT("."), &Name, &Port);
		const FSlgPartName* Found = PartNames.FindByPredicate([&Name](const FSlgPartName& Entry) { return SameName(Entry.Name, Name); });
		if (Found != nullptr)
		{
			Resolved[Index] = FString::Printf(TEXT("#%lld%s%s"), Found->ComponentId, bPort ? TEXT(".") : TEXT(""), *Port);
		}
	}
	return Resolved;
}
