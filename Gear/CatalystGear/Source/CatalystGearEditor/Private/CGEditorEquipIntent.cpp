#include "CGEditorEquipIntent.h"

#include "Dom/JsonValue.h"
#include "Serialization/JsonSerializer.h"

bool CGEditorEquipIntent::IsWearableSlot(const FString& Slot)
{
    return Slot == TEXT("Mask") || Slot == TEXT("Backpack") || Slot == TEXT("Chest")
        || Slot == TEXT("Gloves") || Slot == TEXT("KneePads");
}

TArray<uint8> CGEditorEquipIntent::Encode(const FString& VerifiedSubject, const FString& OwnedItem)
{
    constexpr int32 MaximumItemIdentifierBytes = 256;
    const auto ItemBytes = StringCast<UTF8CHAR>(*OwnedItem, OwnedItem.Len());
    if (VerifiedSubject.IsEmpty() || OwnedItem.IsEmpty() || ItemBytes.Length() > MaximumItemIdentifierBytes)
    {
        return {};
    }

    const TArray<TSharedPtr<FJsonValue>> Command = {
        MakeShared<FJsonValueString>(VerifiedSubject), MakeShared<FJsonValueString>(OwnedItem)};
    FString Json;
    if (!FJsonSerializer::Serialize(Command, TJsonWriterFactory<>::Create(&Json)))
    {
        return {};
    }
    const auto Bytes = StringCast<UTF8CHAR>(*Json, Json.Len());
    return TArray<uint8>(reinterpret_cast<const uint8*>(Bytes.Get()), Bytes.Length());
}
