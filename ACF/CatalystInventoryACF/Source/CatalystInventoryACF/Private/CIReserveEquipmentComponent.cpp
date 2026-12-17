#include "CIReserveEquipmentComponent.h"

bool UCIReserveEquipmentComponent::IsReserve(TSubclassOf<UACFItem> Type) const
{
    return Type && ReserveTypes.Contains(Type);
}

bool UCIReserveEquipmentComponent::HasValidReserves() const
{
    TSet<TSubclassOf<UACFItem>> Seen;
    for (const auto& Entry : GetInventoryListConst().GetAllItems())
    {
        if (!IsReserve(Entry.ItemClass)) continue;
        if (!Entry.GetItemGuid().IsValid() || Entry.Count <= 0 || Seen.Contains(Entry.ItemClass)) return false;
        Seen.Add(Entry.ItemClass);
    }
    return true;
}

void UCIReserveEquipmentComponent::RemoveItem_Implementation(const FInventoryItem& Item, int32 Count)
{
    // Stock removal subtracts the signed argument from the entry.
    if (Count <= 0)
    {
        FInventoryItem Live;
        if (GetItemByGuid(Item.GetItemGuid(), Live) && IsReserve(Live.ItemClass)) return;
    }
    Super::RemoveItem_Implementation(Item, Count);
}

void UCIReserveEquipmentComponent::MoveItemsFromInventory_Implementation(
    const TArray<FInventoryItem>& Items, UACFInventoryComponent* Source)
{
    if (!Items.ContainsByPredicate([this](const FInventoryItem& Item) { return IsReserve(Item.ItemClass); }))
    {
        Super::MoveItemsFromInventory_Implementation(Items, Source);
        return;
    }
    if (bTransferring || !IsValid(Source) || Source == this) return;
    TGuardValue<bool> Guard(bTransferring, true);
    // Snapshot the request because ACF debits source storage during the call.
    const TArray<FInventoryItem> Requests = Items;
    for (const auto& Request : Requests)
    {
        if (!IsValid(Source)) break;
        FInventoryItem Live;
        if (!Source->GetItemByGuid(Request.GetItemGuid(), Live) || Live.ItemClass != Request.ItemClass
            || Request.Count <= 0 || Request.Count > Live.Count) continue;
        Live.Count = Request.Count;
        Super::MoveItemsFromInventory_Implementation({Live}, Source);
    }
}

void UCIReserveEquipmentComponent::CollapseItemsOfClass_Implementation(TSubclassOf<UACFItem> Type)
{
    if (!IsReserve(Type)) Super::CollapseItemsOfClass_Implementation(Type);
}

void UCIReserveEquipmentComponent::CollapseInventory_Implementation()
{
    // Stock collapse leaves single entries alone. Never redistribute duplicates.
    if (HasValidReserves()) Super::CollapseInventory_Implementation();
}

int32 UCIReserveEquipmentComponent::ReserveSpace(TSubclassOf<UACFItem> Type) const
{
    if (!IsReserve(Type) || !CapacityFor.IsBound() || !HasValidReserves()) return 0;
    const auto Info = Type.GetDefaultObject()->GetItemInfo();
    if (Info.ItemWeight != 0.f || Info.MaxInventoryStack <= 1) return 0;
    TArray<FInventoryItem> Entries;
    GetAllItemsOfClassInInventory(Type, Entries);
    if (Entries.IsEmpty() && GetAvailableSlots() <= 0) return 0;
    const int32 Count = Entries.IsEmpty() ? 0 : Entries[0].Count;
    const int32 Limit = CapacityFor.Execute(Type);
    return Limit > Count ? Limit - Count : 0;
}

int32 UCIReserveEquipmentComponent::AdmitItem(const FInventoryItem& Item, bool bEquip, bool bMerge)
{
    if (!GetOwner() || !GetOwner()->HasAuthority() || !Item.ItemClass || Item.Count <= 0) return 0;
    if (IsReserve(Item.ItemClass))
    {
        if (!bMerge || Item.ItemClass.GetDefaultObject()->GetItemInfo().MaxInventoryStack <= 1) return 0;
    }
    return AddInventoryItemWithOptions(Item, bEquip, bMerge);
}

int32 UCIReserveEquipmentComponent::GrantReserve(TSubclassOf<UACFItem> Type, int32 Requested, bool bEquip)
{
    if (!IsReserve(Type) || Requested <= 0) return 0;
    return AdmitItem(FInventoryItem(FBaseItem(Type, Requested)), bEquip, true);
}

bool UCIReserveEquipmentComponent::GrantCraftOutput(const FBaseItem& Output, FInventoryItem& Granted)
{
    if (!IsReserve(Output.ItemClass) || Output.Count <= 0) return false;
    TGuardValue<bool> FullGrant(bRequireFullGrant, true);
    const int32 Before = GetTotalCountOfItemsByClass(Output.ItemClass);
    const int32 Added = GrantReserve(Output.ItemClass, Output.Count);
    if (Added <= 0 || !FindFirstItemOfClassInInventory(Output.ItemClass, Granted)) return false;
    if (Added == Output.Count && Granted.Count == Before + Added
        && CapacityFor.IsBound() && CapacityFor.Execute(Output.ItemClass) >= Granted.Count) return true;

    if (Granted.Count > Before) RemoveItem(Granted, FMath::Min(Added, Granted.Count - Before));
    return false;
}

bool UCIReserveEquipmentComponent::SpendReserve(FGuid Target, int32 ExpectedCount, int32 Requested)
{
    if (!GetOwner() || !GetOwner()->HasAuthority() || bAdmittingReserve || bTransferring
        || !Target.IsValid() || Requested <= 0 || Requested > ExpectedCount || !HasValidReserves()) return false;

    FInventoryItem Live;
    if (!GetItemByGuid(Target, Live) || !IsReserve(Live.ItemClass) || Live.Count != ExpectedCount) return false;
    RemoveItem(Live, Requested);
    return true;
}

int32 UCIReserveEquipmentComponent::AddToReserve(FGuid Target, int32 Requested)
{
    FInventoryItem Entry;
    if (!Target.IsValid() || !GetItemByGuid(Target, Entry)
        || !IsReserve(Entry.ItemClass)) return 0;
    return Internal_AddItem(FBaseItem(Entry.ItemClass, Requested), false, Entry.DropChancePercentage, {});
}

int32 UCIReserveEquipmentComponent::Internal_AddItem(const FBaseItem& Request, bool bEquip,
    float DropChance, FGameplayTag EquipSlot)
{
    if (!IsReserve(Request.ItemClass))
    {
        return Super::Internal_AddItem(Request, bEquip, DropChance, EquipSlot);
    }
    if (!GetOwner() || !GetOwner()->HasAuthority() || Request.Count <= 0 || bAdmittingReserve)
    {
        return 0;
    }

    TGuardValue<bool> Guard(bAdmittingReserve, true);
    const int32 Accepted = FMath::Min(Request.Count, ReserveSpace(Request.ItemClass));
    if (Accepted <= 0 || (bRequireFullGrant && Accepted != Request.Count)) return 0;

    TArray<FInventoryItem> Entries;
    GetAllItemsOfClassInInventory(Request.ItemClass, Entries);
    // ACF creates the live item, assigns its GUID and handles equipment.
    int32 Created = 0;
    if (Entries.IsEmpty())
    {
        FBaseItem First(Request);
        First.Count = FMath::Min(Accepted, int32(Request.ItemClass.GetDefaultObject()->GetItemInfo().MaxInventoryStack));
        Created = Super::Internal_AddItem(First, bEquip, DropChance, EquipSlot);
        if (Created <= 0 || Created == Accepted) return Created;
        GetAllItemsOfClassInInventory(Request.ItemClass, Entries);
        if (Entries.Num() != 1 || Entries[0].Count != Created
            || ReserveSpace(Request.ItemClass) < Accepted - Created) return Created;
    }

    auto& Entry = Entries[0];
    const int32 Added = Accepted - Created;
    Entry.Count += Added;
    GetInventoryList().ChangeEntry(Entry);
    HandleItemAdded(Entry, Added, bEquip && !Entry.bIsEquipped, EquipSlot);
    OnInventoryChanged.Broadcast();
    OnItemAdded.Broadcast(FBaseItem(Request.ItemClass, Added));
    return Accepted;
}
