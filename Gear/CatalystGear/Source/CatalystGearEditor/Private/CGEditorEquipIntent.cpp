#include "CGEditorEquipIntent.h"

#include "Dom/JsonValue.h"
#include "Serialization/JsonSerializer.h"

bool CGEditorEquipIntent::IsWearableSlot(const FString& Slot)
{
    return Slot == TEXT("Mask") || Slot == TEXT("Backpack") || Slot == TEXT("Chest")
        || Slot == TEXT("Gloves") || Slot == TEXT("KneePads");
}

bool CGEditorEquipIntent::IsWeaponSlot(const FString& Slot)
{
    return Slot == TEXT("MeleeWeapon") || Slot == TEXT("LeftHandWeapon") || Slot == TEXT("RangedWeapon");
}

namespace
{
TArray<uint8> EncodeEquipment(const FString& VerifiedSubject, const FString& OwnedItem, const FString* WeaponSlot)
{
    constexpr int32 MaximumItemIdentifierBytes = 256;
    const auto ItemBytes = StringCast<UTF8CHAR>(*OwnedItem, OwnedItem.Len());
    if (VerifiedSubject.IsEmpty() || OwnedItem.IsEmpty() || ItemBytes.Length() > MaximumItemIdentifierBytes)
    {
        return {};
    }

    TArray<TSharedPtr<FJsonValue>> Command = { MakeShared<FJsonValueString>(VerifiedSubject) };
    if (WeaponSlot)
    {
        Command.Add(MakeShared<FJsonValueString>(*WeaponSlot));
    }
    Command.Add(MakeShared<FJsonValueString>(OwnedItem));
    FString Json;
    if (!FJsonSerializer::Serialize(Command, TJsonWriterFactory<>::Create(&Json)))
    {
        return {};
    }
    const auto Bytes = StringCast<UTF8CHAR>(*Json, Json.Len());
    return TArray<uint8>(reinterpret_cast<const uint8*>(Bytes.Get()), Bytes.Length());
}
}

TArray<uint8> CGEditorEquipIntent::Encode(const FString& VerifiedSubject, const FString& OwnedItem)
{
    return EncodeEquipment(VerifiedSubject, OwnedItem, nullptr);
}

TArray<uint8> CGEditorEquipIntent::EncodeSlot(
    const FString& VerifiedSubject, const FString& Slot, const FString& OwnedItem)
{
    return IsWearableSlot(Slot) || IsWeaponSlot(Slot)
        ? EncodeEquipment(VerifiedSubject, OwnedItem, &Slot) : TArray<uint8>();
}
