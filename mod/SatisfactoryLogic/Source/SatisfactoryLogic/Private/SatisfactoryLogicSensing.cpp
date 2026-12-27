// 1.2: sensors that compare in more ways and read several machines, outputs a player can test, signs that show a number
// and messages in the chat. Everything here runs on the server, from the factory call.

#include "SatisfactoryLogicSubsystem.h"

#include "SatisfactoryLogic.h"
#include "SatisfactoryLogicInternal.h"
#include "SatisfactoryLogicKinds.h"
#include "Buildables/FGBuildable.h"
#include "Buildables/FGBuildableWidgetSign.h"
#include "Engine/World.h"
#include "FGChatManager.h"
#include "FGSignTypes.h"

using namespace SlgInternal;

namespace SlgSensingLocal
{
	/** Each write makes every client draw the sign again. */
	constexpr double SignPauseSeconds = 0.5;
	/** An alarm that flickers must not fill the chat. */
	constexpr double MessagePauseSeconds = 10.0;

	bool IsTrue(const FSlgBinding& Binding, int64 Number)
	{
		if (Binding.bExactly)
		{
			return Number == Binding.Threshold;
		}
		const int32 Limit = Binding.OffThreshold >= 0 && Binding.bHeldOn ? Binding.OffThreshold : Binding.Threshold;
		return Binding.bBelowThreshold ? Number < Limit : Number >= Limit;
	}

	int64 Join(ESlgCombine How, int64 Left, int64 Right)
	{
		switch (How)
		{
		case ESlgCombine::Lowest: return FMath::Min(Left, Right);
		case ESlgCombine::Highest: return FMath::Max(Left, Right);
		case ESlgCombine::Total: return Left + Right;
		}
		return Left;
	}
}

using namespace SlgSensingLocal;

bool ASatisfactoryLogicSubsystem::ReadSensor(const FSlgBinding& Binding, uint8& OutValue, int64* OutRaw) const
{
	if (!Binding.bExactly && Binding.OffThreshold < 0 && Binding.MoreTargets.Num() == 0)
	{
		return ReadOne(Binding, Binding.Target.Get(), OutValue, OutRaw); // every link of 1.1
	}

	TArray<AFGBuildable*, TInlineAllocator<MaxMachines>> Machines;
	Machines.Add(Binding.Target.Get());
	for (const TObjectPtr<AFGBuildable>& More : Binding.MoreTargets)
	{
		Machines.Add(More.Get());
	}
	bool bAny = false;
	int64 Level = 0;
	int64 Raw = -1;
	for (AFGBuildable* Machine : Machines)
	{
		if (Binding.MoreTargets.Num() > 0 && !IsLive(Machine))
		{
			continue; // gone: the others go on, and the status says so
		}
		uint8 OneLevel = 0;
		int64 OneRaw = -1;
		if (!ReadOne(Binding, Machine, OneLevel, &OneRaw))
		{
			return false; // there, but not readable now: guessing without it could turn something on
		}
		Level = bAny ? Join(Binding.Combine, Level, OneLevel) : OneLevel;
		Raw = bAny ? Join(Binding.Combine, Raw, OneRaw) : OneRaw;
		bAny = true;
	}
	if (!bAny)
	{
		return false;
	}
	if (OutRaw != nullptr && Raw >= 0)
	{
		*OutRaw = Raw;
	}
	if (Binding.Threshold < 0 && Binding.Combine == ESlgCombine::Total && Binding.Scale > 0 && Raw >= 0)
	{
		OutValue = static_cast<uint8>(FMath::Clamp<int64>(Raw / Binding.Scale, 0, 15)); // of the sum, not the sum of each
	}
	else if (Binding.Threshold < 0 || Raw < 0)
	{
		OutValue = static_cast<uint8>(FMath::Clamp<int64>(Level, 0, 15));
	}
	else
	{
		OutValue = IsTrue(Binding, Raw) ? 15 : 0;
	}
	return true;
}

// -------------------------------------------------------------------------------------------------------------------
// Tests
// -------------------------------------------------------------------------------------------------------------------

void ASatisfactoryLogicSubsystem::RunTests()
{
	if (Tests.Num() == 0)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	for (auto It = Tests.CreateIterator(); It; ++It)
	{
		FSlgBinding* Binding = FindBindingMutable(It.Key());
		if (Binding == nullptr || Binding->Role != ESlgBindingRole::Actuator)
		{
			It.RemoveCurrent();
			continue;
		}
		if (Now >= It.Value().EndsAt)
		{
			// The core delivers its own value in this same call. A splitter with nothing wired gets its rules back there too.
			Binding->LastSignText.Reset();
			Binding->bWasOn = It.Value().bWasOn;
			Binding->bMessageSent = It.Value().bMessageSent;
			Runtime->Driver->resync(static_cast<slg::ComponentId>(It.Key()));
			++ViewRevision;
			It.RemoveCurrent();
			continue;
		}
		if (!It.Value().bWritten)
		{
			It.Value().bWritten = WriteActuator(*Binding, It.Value().Value, true);
			Binding->bDeferred = false;
		}
	}
}

void ASatisfactoryLogicSubsystem::EndTest(int64 PartId)
{
	const FSlgOutputTest* Found = Tests.Find(PartId);
	if (Found == nullptr)
	{
		return;
	}
	const FSlgOutputTest Test = *Found;
	Tests.Remove(PartId);
	++ViewRevision;
	FSlgBinding* Binding = FindBindingMutable(PartId);
	if (Runtime == nullptr || Binding == nullptr || Binding->Role != ESlgBindingRole::Actuator)
	{
		return;
	}
	const bool bActsOnRise = Binding->ActuatorKind == ESlgActuatorKind::FuseReset || Binding->ActuatorKind == ESlgActuatorKind::Message;
	if (Test.bWritten && !bActsOnRise)
	{
		Binding->LastWriteSeconds = -1.0;
		Binding->LastSignText.Reset();
		if (Binding->ActuatorKind == ESlgActuatorKind::Sign && Binding->SignMode != ESlgSignMode::Signal)
		{
			WriteSign(*Binding, SignWords(*Binding));
		}
		else
		{
			const std::optional<slg::Signal> Value = Runtime->Sim.outputOf(static_cast<slg::ComponentId>(PartId));
			WriteActuator(*Binding, Value.has_value() ? static_cast<uint8>(*Value) : uint8(0), true);
			Binding->bDeferred = false;
		}
	}
	Binding->bWasOn = Test.bWasOn;
	Binding->bMessageSent = Test.bMessageSent;
	Runtime->Driver->resync(static_cast<slg::ComponentId>(PartId));
}

void ASatisfactoryLogicSubsystem::EndAllTests()
{
	TArray<int64> Parts;
	Tests.GetKeys(Parts);
	for (const int64 PartId : Parts)
	{
		EndTest(PartId);
	}
}

// -------------------------------------------------------------------------------------------------------------------
// Signs and messages
// -------------------------------------------------------------------------------------------------------------------

void ASatisfactoryLogicSubsystem::WriteSign(FSlgBinding& Binding, const FString& Words) const
{
	AFGBuildableWidgetSign* Sign = Cast<AFGBuildableWidgetSign>(Binding.Target.Get());
	if (!IsLive(Sign) || !Sign->HasAuthority() || Binding.SignKeys.Num() != Binding.SignTemplates.Num())
	{
		return;
	}
	FPrefabSignData Data;
	Sign->GetSignPrefabData(Data);
	for (int32 Index = 0; Index < Binding.SignKeys.Num(); ++Index)
	{
		Data.TextElementData.Add(Binding.SignKeys[Index], Binding.SignTemplates[Index].Replace(TEXT("{v}"), *Words));
	}
	Sign->SetPrefabSignData(Data);
}

FString ASatisfactoryLogicSubsystem::SignWords(const FSlgBinding& Binding) const
{
	const slg::ComponentId Id = static_cast<slg::ComponentId>(Binding.ComponentId);
	if (Binding.SignMode == ESlgSignMode::Number)
	{
		// The number belongs to the sensor at the other end of the cable; a gate in between has only ON and OFF.
		for (const slg::Wire& Wire : Runtime->Sim.netlist().wires())
		{
			const bool bA = Wire.a.component == Id;
			if (!bA && Wire.b.component != Id)
			{
				continue;
			}
			const FSlgBinding* Source = FindBinding(static_cast<int64>(bA ? Wire.b.component : Wire.a.component));
			if (Source == nullptr || Source->Role != ESlgBindingRole::Sensor)
			{
				continue;
			}
			uint8 Level = 0;
			int64 Raw = -1;
			if (ReadSensor(*Source, Level, &Raw) && Raw >= 0)
			{
				const bool bPercent = SlgKinds::UnitOf(Source->Source) == ESlgUnit::Percent;
				return FString::Printf(TEXT("%lld%s"), Raw, bPercent ? TEXT("%") : TEXT(""));
			}
		}
	}
	const std::optional<slg::Signal> Value = Runtime->Sim.outputOf(Id);
	return Value.has_value() && *Value > 0 ? TEXT("ON") : TEXT("OFF");
}

void ASatisfactoryLogicSubsystem::RefreshSigns()
{
	const double Now = GetWorld()->GetTimeSeconds();
	for (FSlgBinding& Binding : Bindings)
	{
		if (Binding.Role != ESlgBindingRole::Actuator || Binding.ActuatorKind != ESlgActuatorKind::Sign
			|| Binding.SignMode == ESlgSignMode::Signal
			|| (Binding.LastSignSeconds >= 0.0 && Now - Binding.LastSignSeconds < SignPauseSeconds))
		{
			continue;
		}
		Binding.LastSignSeconds = Now;
		if (Tests.Contains(Binding.ComponentId) || !HasInputWire(Runtime->Sim, static_cast<slg::ComponentId>(Binding.ComponentId)))
		{
			continue;
		}
		const FString Words = SignWords(Binding);
		if (Words != Binding.LastSignText)
		{
			Binding.LastSignText = Words;
			WriteSign(Binding, Words);
		}
	}
}

void ASatisfactoryLogicSubsystem::SendChatLine(const FSlgBinding& Binding) const
{
	AFGChatManager* Chat = AFGChatManager::Get(GetWorld());
	if (Chat == nullptr || Binding.MessageText.IsEmpty())
	{
		return;
	}
	const FString Name = PartNameOf(Binding.ComponentId);
	FChatMessageStruct Message;
	Message.MessageType = EFGChatMessageType::CMT_CustomMessage;
	Message.MessageSender = FText::FromString(Name.IsEmpty() ? FString(TEXT("Satisfactory Logic")) : Name);
	Message.MessageSenderColor = FLinearColor(1.0f, 0.62f, 0.2f);
	Message.MessageText = FText::FromString(Binding.MessageText);
	Chat->BroadcastChatMessage(Message);
	UE_LOG(LogSatisfactoryLogic, Display, TEXT("[SATLOGIC] event=Message part=%lld text=%s"), Binding.ComponentId, *Binding.MessageText);
}

bool ASatisfactoryLogicSubsystem::WriteMessage(FSlgBinding& Binding, bool bOn) const
{
	if (!bOn)
	{
		Binding.bMessageSent = false;
		return true;
	}
	if (Binding.bMessageSent)
	{
		return true; // saved: a restart while it is ON does not say it again
	}
	Binding.bMessageSent = true;
	const double Now = GetWorld()->GetTimeSeconds();
	if (Binding.LastWriteSeconds < 0.0 || Now - Binding.LastWriteSeconds >= MessagePauseSeconds)
	{
		Binding.LastWriteSeconds = Now;
		SendChatLine(Binding);
	}
	return true;
}
