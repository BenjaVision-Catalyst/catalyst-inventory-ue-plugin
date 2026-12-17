#include "CILargeQuantityFragment.h"

#include "Components/ACFInventoryComponent.h"
#include "Components/ACFEquipmentComponent.h"
#include "Items/ACFItem.h"
#include "Modules/ModuleManager.h"
#include "Net/UnrealNetwork.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, CatalystInventoryACF)

namespace
{
    UCILargeQuantityFragment* Fragment(UACFItem* Item)
    {
        if (!IsValid(Item) || Item->GetItemInfo().MaxInventoryStack != 1)
        {
            return nullptr;
        }
        return Cast<UCILargeQuantityFragment>(Item->GetFragmentByClass(UCILargeQuantityFragment::StaticClass()));
    }

    UCILargeQuantityFragment* Resolve(UACFInventoryComponent& Inventory, FGuid Id, int64 Expected,
        FInventoryItem& Entry)
    {
        if (!Inventory.GetOwner() || !Inventory.GetOwner()->HasAuthority() || !Id.IsValid()
            || !Inventory.GetItemByGuid(Id, Entry) || Entry.Count != 1 || Entry.bIsEquipped)
        {
            return nullptr;
        }
        auto* Value = Fragment(Entry.Item);
        return Value && Expected > 0 && Expected <= Value->Capacity && Value->GetQuantity() == Expected
            ? Value : nullptr;
    }
}

void UCILargeQuantityFragment::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UCILargeQuantityFragment, EntryId);
    DOREPLIFETIME(UCILargeQuantityFragment, Quantity);
}

void UCILargeQuantityFragment::PostRepNotifies()
{
    Super::PostRepNotifies();
    AttachToClientItem();
}

void UCILargeQuantityFragment::AttachToClientItem()
{
    auto* Owner = GetTypedOuter<AActor>();
    if (!Owner || Owner->HasAuthority() || !EntryId.IsValid())
    {
        return;
    }
    TInlineComponentArray<UACFInventoryComponent*> Inventories(Owner);
    for (auto* Inventory : Inventories)
    {
        FInventoryItem Entry;
        if (!Inventory->GetItemByGuid(EntryId, Entry) || !Entry.Item)
        {
            continue;
        }
        for (auto& Slot : Entry.Item->Fragments)
        {
            if (Slot && Slot->GetClass() == GetClass())
            {
                Slot = this;
                for (auto* Candidate : Inventories)
                {
                    Candidate->OnInventoryChanged.RemoveDynamic(this, &ThisClass::AttachToClientItem);
                }
                return;
            }
        }
    }
    // The inventory delta may arrive after the subobject.
    for (auto* Inventory : Inventories)
    {
        Inventory->OnInventoryChanged.AddUniqueDynamic(this, &ThisClass::AttachToClientItem);
    }
}

bool UCILargeQuantityFragment::IsManaged(TSubclassOf<UACFItem> Type)
{
    return Type && Fragment(Type.GetDefaultObject());
}

int64 UCILargeQuantityFragment::Units(const FInventoryItem& Entry)
{
    if (!IsManaged(Entry.ItemClass))
    {
        return Entry.Count;
    }
    auto* Value = Fragment(Entry.Item);
    return Value && Entry.Count == 1 ? Value->Quantity : 0;
}

int64 UCILargeQuantityFragment::Limit(TSubclassOf<UACFItem> Type)
{
    if (!Type)
    {
        return 0;
    }
    auto* Item = Type.GetDefaultObject();
    auto* Value = Fragment(Item);
    return Value ? Value->Capacity : Item->GetItemInfo().MaxInventoryStack;
}

bool UCILargeQuantityFragment::Adjust(UACFInventoryComponent& Inventory, FGuid Id, int64 Expected, int64 Delta)
{
    FInventoryItem Entry;
    auto* Value = Resolve(Inventory, Id, Expected, Entry);
    if (!Value || !Delta || Delta < -Expected || Delta > Value->Capacity - Expected)
    {
        return false;
    }
    if (Delta == -Expected)
    {
        Inventory.RemoveItem(Entry, 1);
        return !Inventory.GetItemByGuid(Id, Entry);
    }
    Value->Quantity += Delta;
    Inventory.OnInventoryChanged.Broadcast();
    return true;
}

bool UCILargeQuantityFragment::CollectBalance(UACFEquipmentComponent& Inventory,
    UACFInventoryComponent& Storage, FGuid Id)
{
    FInventoryItem Entry;
    if (&Inventory == &Storage || !Inventory.GetOwner() || !Inventory.GetOwner()->HasAuthority()
        || !Storage.GetItemByGuid(Id, Entry) || !Resolve(Storage, Id, Units(Entry), Entry)
        || Entry.Item->GetItemInfo().ItemWeight != 0.f
        || Inventory.GetCurrentInventoryTotalWeight() >= Inventory.GetMaxInventoryWeight())
    {
        return false;
    }
    const int64 Amount = Units(Entry);
    for (const auto& Candidate : Inventory.GetInventory())
    {
        if (Candidate.ItemClass != Entry.ItemClass)
        {
            continue;
        }
        FInventoryItem Target;
        auto* Credit = Resolve(Inventory, Candidate.GetItemGuid(), Units(Candidate), Target);
        if (Credit && Amount <= Credit->Capacity - Credit->Quantity)
        {
            Credit->Quantity += Amount;
            if (!Adjust(Storage, Id, Amount, -Amount))
            {
                Credit->Quantity -= Amount;
                return false;
            }
            Inventory.OnInventoryChanged.Broadcast();
            return true;
        }
    }
    Inventory.MoveItemsFromInventory({Entry}, &Storage);
    return !Storage.GetItemByGuid(Id, Entry);
}

bool UCILargeQuantityFragment::RegisterLoadedQuantities(UACFInventoryComponent& Inventory)
{
    auto* Owner = Inventory.GetOwner();
    if (!Owner || !Owner->HasAuthority())
    {
        return false;
    }

    TArray<UCILargeQuantityFragment*> Values;
    for (const auto& Entry : Inventory.GetInventory())
    {
        if (!Entry.ItemClass || !Fragment(Entry.ItemClass.GetDefaultObject()))
        {
            continue;
        }
        auto* Value = Fragment(Entry.Item);
        if (!Value || Entry.Count != 1 || !Value->IsIn(Owner) || Value->Quantity <= 0
            || Value->Quantity > Value->Capacity || Values.Contains(Value))
        {
            return false;
        }
        Value->EntryId = Entry.GetItemGuid();
        Values.Add(Value);
    }
    const auto Registered = Inventory.GetRegisteredFragments();
    for (auto* Value : Values)
    {
        if (!Registered.Contains(Value) && !Inventory.RegisterFragment(Value))
        {
            return false;
        }
    }
    return true;
}

FGuid UCILargeQuantityFragment::AddStack(UACFInventoryComponent& Inventory, TSubclassOf<UACFItem> Type, int64 Units)
{
    auto* Owner = Inventory.GetOwner();
    if (!Owner || !Owner->HasAuthority() || !Type || Type->HasAnyClassFlags(CLASS_Abstract)
        || Units <= 0 || Inventory.GetAvailableSlots() <= 0)
    {
        return {};
    }
    FInventoryItem Entry;
    Entry.ItemClass = Type;
    Entry.Item = NewObject<UACFItem>(Owner, Type);
    auto* Value = Fragment(Entry.Item);
    if (!Value || Value->Capacity <= MAX_uint8 || Units > Value->Capacity)
    {
        return {};
    }
    Value->EntryId = Entry.GetItemGuid();
    Value->Quantity = Units;
    return Inventory.AddInventoryItemWithOptions(Entry, false, false) == 1 ? Entry.GetItemGuid() : FGuid();
}

FGuid UCILargeQuantityFragment::Split(UACFInventoryComponent& Inventory, FGuid Source, int64 Expected, int64 Units)
{
    FInventoryItem Entry;
    auto* Value = Resolve(Inventory, Source, Expected, Entry);
    if (!Value || Units <= 0 || Units >= Expected)
    {
        return {};
    }
    // ACF broadcasts synchronously on successful insertion. Observers must see both final quantities.
    Value->Quantity -= Units;
    const FGuid Result = AddStack(Inventory, Entry.ItemClass, Units);
    if (!Result.IsValid())
    {
        Value->Quantity = Expected;
    }
    return Result;
}

bool UCILargeQuantityFragment::Combine(UACFInventoryComponent& Inventory, FGuid Source, int64 Expected,
    FGuid Target, int64 ExpectedTarget, int64 Units)
{
    FInventoryItem From, To;
    auto* Debit = Resolve(Inventory, Source, Expected, From);
    auto* Credit = Resolve(Inventory, Target, ExpectedTarget, To);
    if (!Debit || !Credit || Debit == Credit || From.ItemClass != To.ItemClass
        || Units <= 0 || Units > Expected || Units > Credit->Capacity - ExpectedTarget)
    {
        return false;
    }
    Credit->Quantity += Units;
    if (Units == Expected)
    {
        Inventory.RemoveItem(From, 1);
        if (Inventory.GetItemByGuid(Source, From))
        {
            Credit->Quantity = ExpectedTarget;
            return false;
        }
    }
    else
    {
        Debit->Quantity -= Units;
        Inventory.OnInventoryChanged.Broadcast();
    }
    return true;
}
