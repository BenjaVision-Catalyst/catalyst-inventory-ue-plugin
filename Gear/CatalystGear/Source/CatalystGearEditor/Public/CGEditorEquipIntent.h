#pragma once

#include "CoreMinimal.h"

namespace CGEditorEquipIntent
{
inline constexpr uint16 Operation = 110;
inline constexpr uint16 WeaponOperation = 111;

CATALYSTGEAREDITOR_API bool IsWearableSlot(const FString& Slot);
CATALYSTGEAREDITOR_API bool IsWeaponSlot(const FString& Slot);
CATALYSTGEAREDITOR_API TArray<uint8> Encode(const FString& VerifiedSubject, const FString& OwnedItem);
CATALYSTGEAREDITOR_API TArray<uint8> EncodeWeapon(
    const FString& VerifiedSubject, const FString& Slot, const FString& OwnedItem);
}
