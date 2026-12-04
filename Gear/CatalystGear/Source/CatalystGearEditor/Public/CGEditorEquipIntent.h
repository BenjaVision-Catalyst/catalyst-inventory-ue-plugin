#pragma once

#include "CoreMinimal.h"

namespace CGEditorEquipIntent
{
inline constexpr uint16 Operation = 110;
inline constexpr uint16 SlotOperation = 111;
inline constexpr uint16 PagedSlotOperation = 115;

CATALYSTGEAREDITOR_API bool IsWearableSlot(const FString& Slot);
CATALYSTGEAREDITOR_API bool IsWeaponSlot(const FString& Slot);
CATALYSTGEAREDITOR_API TArray<uint8> Encode(const FString& VerifiedSubject, const FString& OwnedItem);
CATALYSTGEAREDITOR_API TArray<uint8> EncodeSlot(
    const FString& VerifiedSubject, const FString& Slot, const FString& OwnedItem);
}
