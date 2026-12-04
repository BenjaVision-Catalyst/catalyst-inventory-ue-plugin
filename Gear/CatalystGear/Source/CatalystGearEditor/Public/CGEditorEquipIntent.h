#pragma once

#include "CoreMinimal.h"

namespace CGEditorEquipIntent
{
inline constexpr uint16 Operation = 110;

CATALYSTGEAREDITOR_API bool IsWearableSlot(const FString& Slot);
CATALYSTGEAREDITOR_API TArray<uint8> Encode(const FString& VerifiedSubject, const FString& OwnedItem);
}
