#include "CGEditorLoadoutProjection.h"

#include "CGEditorEquipIntent.h"
#include "Presentation/CFMagritteBinding.h"

namespace
{
std::string TextField(const FCFMagritteBinding& Card, const char* Id)
{
    for (const auto& Field : Card.Describe().children)
    {
        if (Field->id == Id)
        {
            const auto Value = Card.Read(*Field);
            if (const auto* Text = std::get_if<std::string>(&Value.data))
            {
                return *Text;
            }
            break;
        }
    }
    return {};
}

const char* EmptyWeaponLabel(const std::string& Slot)
{
    if (Slot == "MeleeWeapon")
    {
        return "Melee weapon";
    }
    if (Slot == "LeftHandWeapon")
    {
        return "Off-hand weapon";
    }
    return "Ranged weapon";
}
}

bool CGEditorLoadoutProjection::ApplyEquip(const std::shared_ptr<magritte::Graph>& Graph, const std::string& UserId,
    const FString& Slot, const FString& Item, const std::string& CachedChoice)
{
    const auto User = FCFMagritteBinding::Find(Graph, UserId);
    const auto Profile = User ? User->Follow("profile") : TOptional<FCFMagritteBinding>();
    const auto Inventory = Profile ? Profile->Follow("inventory") : TOptional<FCFMagritteBinding>();
    const auto Gear = Inventory ? Inventory->Follow("gear") : TOptional<FCFMagritteBinding>();
    if (!Gear)
    {
        return false;
    }

    const bool bWeapon = CGEditorEquipIntent::IsWeaponSlot(Slot);
    const auto Cards = Gear->Related(bWeapon ? "toolsWeapons" : "equippedGear", 8);
    const std::string SlotId(TCHAR_TO_UTF8(*Slot));
    const auto* Target = Cards.FindByPredicate([&SlotId](const auto& Card)
    {
        return TextField(Card, "equipmentSlotIdentifier") == SlotId;
    });
    if (!Target)
    {
        return false;
    }

    const std::string ItemId(TCHAR_TO_UTF8(*Item));
    const auto Owned = Target->Related("compatibleEquipment", MAX_int32);
    const auto* Choice = Owned.FindByPredicate([&ItemId](const auto& Card)
    {
        return TextField(Card, "itemIdentifier") == ItemId;
    });
    const auto ChoiceId = Choice ? Choice->ObjectId() : CachedChoice;
    if (ChoiceId.empty() || !Graph->objects.contains(ChoiceId))
    {
        return false;
    }

    auto& Destination = Graph->objects.at(Target->ObjectId()).values;
    const auto Compatibility = Destination.find("compatibleEquipment");
    const auto Count = Destination.find("inventoryTypeCount");
    if (Compatibility == Destination.end() || (bWeapon && Count == Destination.end()))
    {
        return false;
    }
    const auto Choices = Compatibility->second;
    const auto SlotCount = Count == Destination.end() ? TOptional<magritte::Value>() : TOptional<magritte::Value>(Count->second);
    Destination = Graph->objects.at(ChoiceId).values;
    Destination["equipmentSlotIdentifier"] = magritte::Value(SlotId);
    Destination["compatibleEquipment"] = Choices;

    if (SlotCount)
    {
        Destination["inventoryTypeCount"] = *SlotCount;
    }
    if (bWeapon)
    {
        for (const auto& Card : Cards)
        {
            if (Card.ObjectId() == Target->ObjectId() || TextField(Card, "itemIdentifier") != ItemId)
            {
                continue;
            }
            const auto OriginSlot = TextField(Card, "equipmentSlotIdentifier");
            auto& Origin = Graph->objects.at(Card.ObjectId()).values;
            const auto OriginChoices = Origin.find("compatibleEquipment");
            const auto OriginCount = Origin.find("inventoryTypeCount");
            if (OriginChoices == Origin.end() || OriginCount == Origin.end())
            {
                continue;
            }
            Origin = {
                {"itemIdentifier", magritte::Value(OriginSlot)},
                {"definitionIdentifier", magritte::Value(OriginSlot)},
                {"displayName", magritte::Value(EmptyWeaponLabel(OriginSlot))},
                {"presentationKind", magritte::Value("weapon")},
                {"isEmptySlot", magritte::Value(true)},
                {"equipmentSlotIdentifier", magritte::Value(OriginSlot)},
                {"compatibleEquipment", OriginChoices->second},
                {"inventoryTypeCount", OriginCount->second},
            };
        }
    }
    return true;
}
