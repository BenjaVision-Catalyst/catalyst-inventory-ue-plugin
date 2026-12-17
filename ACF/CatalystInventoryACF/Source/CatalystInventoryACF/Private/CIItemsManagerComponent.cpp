#include "CIItemsManagerComponent.h"
#include "CIReserveEquipmentComponent.h"
#include "GameFramework/PlayerController.h"

namespace
{
    bool LiveEntry(UACFInventoryComponent& Inventory, const FInventoryItem& Request, int32 Count, FInventoryItem& Live)
    {
        return Count > 0 && Request.GetItemGuid().IsValid()
            && Inventory.GetItemByGuid(Request.GetItemGuid(), Live)
            && Live.ItemClass && Live.ItemClass == Request.ItemClass && Live.Count >= Count;
    }

    bool ValidCost(float Cost)
    {
        return FMath::IsFinite(Cost) && Cost >= 0.f;
    }

    bool CanDeliver(UCIReserveEquipmentComponent& Inventory, TSubclassOf<UACFItem> Type, int32 Count)
    {
        if (!Type || Count <= 0) return false;
        if (!Inventory.IsReserve(Type))
        {
            return Inventory.GetCurrentInventoryTotalWeight() < Inventory.GetMaxInventoryWeight()
                && Inventory.NumberOfItemCanTake(Type) >= Count;
        }
        // ACF refuses to create even a weightless entry at the hard weight limit.
        return Inventory.ReserveSpace(Type) >= Count
            && (Inventory.GetTotalCountOfItemsByClass(Type) > 0
                || Inventory.GetCurrentInventoryTotalWeight() < Inventory.GetMaxInventoryWeight());
    }

    bool HasInputs(UCIReserveEquipmentComponent& Inventory, const TArray<FBaseItem>& Inputs,
        TSubclassOf<UACFItem> Upgrade = nullptr)
    {
        // ACF checks each row separately. Repeated material rows share one balance.
        TMap<TSubclassOf<UACFItem>, int64> Totals;
        for (const auto& Input : Inputs)
        {
            if (!Input.ItemClass || Input.Count <= 0 || Input.ItemClass == Upgrade) return false;
            int64& Total = Totals.FindOrAdd(Input.ItemClass);
            Total += Input.Count;
            if (Total > Inventory.GetTotalCountOfItemsByClass(Input.ItemClass)) return false;
        }
        return true;
    }

    bool Matches(const FACFCraftingRecipe& A, const FACFCraftingRecipe& B)
    {
        if (A.OutputItem.ItemClass != B.OutputItem.ItemClass || A.OutputItem.Count != B.OutputItem.Count
            || A.CraftingCost != B.CraftingCost || A.RequiredItems.Num() != B.RequiredItems.Num()) return false;
        for (int32 Index = 0; Index < A.RequiredItems.Num(); ++Index)
        {
            const auto& X = A.RequiredItems[Index];
            const auto& Y = B.RequiredItems[Index];
            if (X.ItemClass != Y.ItemClass || X.Count != Y.Count) return false;
        }
        return true;
    }

    bool CanPay(UCIReserveEquipmentComponent& Inventory, const FACFCraftingRecipe& Recipe, float Cost)
    {
        return ValidCost(Cost) && Cost <= Inventory.GetCurrentCurrencyAmount()
            && HasInputs(Inventory, Recipe.RequiredItems);
    }

    bool Eligible(UCIReserveEquipmentComponent& Inventory, const FACFCraftingRecipe& Recipe, float Cost)
    {
        return CanPay(Inventory, Recipe, Cost)
            && CanDeliver(Inventory, Recipe.OutputItem.ItemClass, Recipe.OutputItem.Count);
    }
}

bool UCITradeStation::CanCraftForInventory(const FACFCraftingRecipe& Recipe, APawn* Pawn) const
{
    if (!IsValid(Pawn)) return false;
    auto* Inventory = Cast<UCIReserveEquipmentComponent>(GetPawnEquipment(Pawn));
    if (!Inventory || !Inventory->HasValidReserves() || GetPawnCurrencyComponent(Pawn) != Inventory) return false;
    for (const auto& Offered : GetCraftableRecipes())
    {
        if (!Matches(Offered, Recipe)) continue;
        return Eligible(*Inventory, Offered, GetVendorPriceMultiplierOnSell() * Offered.CraftingCost)
            && (Inventory->IsReserve(Offered.OutputItem.ItemClass) || CanPawnCraftItem(Offered, Pawn));
    }
    return false;
}

bool UCITradeStation::CanReceive(TSubclassOf<UACFItem> Type, int32 Count)
{
    return Count > 0 && GetCurrentInventoryTotalWeight() < MaxInventoryWeight
        && NumberOfItemCanTake(Type) >= Count;
}

UCIItemsManagerComponent::UCIItemsManagerComponent()
{
    SetIsReplicatedByDefault(true);
}

void UCIItemsManagerComponent::SetActiveStation(UACFVendorComponent* Station)
{
    auto* Controller = Cast<APlayerController>(GetOwner());
    if (!Controller || !Controller->HasAuthority()) return;
    ActivePawn = Controller->GetPawn();
    ActiveStation = Station;
}

UCIReserveEquipmentComponent* UCIItemsManagerComponent::Resolve(APawn* Pawn, UACFVendorComponent* Station) const
{
    if (bSettling || !IsValid(Pawn) || !IsValid(Station) || !GetOwner() || !GetOwner()->HasAuthority()
        || Pawn->GetController() != GetOwner() || Pawn != ActivePawn.Get() || ActiveStation.Get() != Station
        || !Station->IsRegistered() || Station->GetWorld() != GetWorld() || Station->GetOwner() == Pawn) return nullptr;
    auto* Inventory = Cast<UCIReserveEquipmentComponent>(Station->GetPawnEquipment(Pawn));
    if (!Inventory || !Inventory->HasValidReserves() || Station->GetPawnCurrencyComponent(Pawn) != Inventory)
        return nullptr;
    return Inventory;
}

void UCIItemsManagerComponent::BuyItems_Implementation(const FInventoryItem& Item, APawn* Pawn,
    UACFVendorComponent* Vendor)
{
    auto* Inventory = Resolve(Pawn, Vendor);
    FInventoryItem Live;
    if (!Inventory || !LiveEntry(*Vendor, Item, Item.Count, Live)) return;
    TGuardValue<bool> Guard(bSettling, true);
    const float Price = Live.ItemClass.GetDefaultObject()->GetItemInfo().CurrencyValue
        * Item.Count * Vendor->GetVendorPriceMultiplierOnSell();
    if (!ValidCost(Price) || !(Price <= Inventory->GetCurrentCurrencyAmount())
        || !CanDeliver(*Inventory, Live.ItemClass, Item.Count)) return;
    Live.Count = Item.Count;
    Super::BuyItems_Implementation(Live, Pawn, Vendor);
}

void UCIItemsManagerComponent::SellItemsToVendor_Implementation(const FInventoryItem& Item, APawn* Pawn,
    int32 Count, UACFVendorComponent* Vendor)
{
    auto* Inventory = Resolve(Pawn, Vendor);
    FInventoryItem Live;
    if (!Inventory || !LiveEntry(*Inventory, Item, Count, Live)) return;
    TGuardValue<bool> Guard(bSettling, true);
    const float Price = Live.ItemClass.GetDefaultObject()->GetItemInfo().CurrencyValue
        * Count * Vendor->GetVendorPriceMultiplierOnBuy();
    if (!ValidCost(Price)) return;
    auto* Station = Cast<UCITradeStation>(Vendor);
    if (!Station || !Station->CanReceive(Live.ItemClass, Count)) return;
    Super::SellItemsToVendor_Implementation(Live, Pawn, Count, Vendor);
}

void UCIItemsManagerComponent::CraftItem_Implementation(const FACFCraftingRecipe& Recipe, APawn* Pawn,
    UACFCraftingComponent* Station)
{
    auto* Inventory = Resolve(Pawn, Station);
    if (!Inventory) return;
    TGuardValue<bool> Guard(bSettling, true);
    for (const auto& Offered : Station->GetCraftableRecipes())
    {
        if (!Matches(Offered, Recipe)) continue;
        const float Cost = Station->GetVendorPriceMultiplierOnSell() * Offered.CraftingCost;
        if (!Eligible(*Inventory, Offered, Cost)) return;
        const auto& Output = Offered.OutputItem;
        if (!Inventory->IsReserve(Output.ItemClass))
        {
            Super::CraftItem_Implementation(Offered, Pawn, Station);
            return;
        }

        // Stock CanPawnCraftItem uses the byte descriptor. Secure the full
        // managed output before debiting anything. Grant notifications can
        // run callbacks, so recheck payment and undo any incomplete grant.
        FInventoryItem Granted;
        if (!Inventory->GrantCraftOutput(Output, Granted)) return;
        if (!CanPay(*Inventory, Offered, Cost))
        {
            Inventory->RemoveItem(Granted, Output.Count);
            return;
        }

        Inventory->RemoveCurrency(Cost);
        Inventory->ConsumeItems(Offered.RequiredItems);
        OnItemCrafted.Broadcast(Offered);
        return;
    }
}

void UCIItemsManagerComponent::UpgradeItem_Implementation(const FInventoryItem& Item, APawn* Pawn,
    UACFCraftingComponent* Station)
{
    auto* Inventory = Resolve(Pawn, Station);
    FInventoryItem Live;
    if (!Inventory || !LiveEntry(*Inventory, Item, 1, Live)) return;
    TGuardValue<bool> Guard(bSettling, true);
    const auto Info = Live.ItemClass.GetDefaultObject()->GetItemInfo();
    if (!Info.bUpgradable || !ValidCost(Station->GetVendorPriceMultiplierOnSell() * Info.UpgradeCurrencyCost)
        || !HasInputs(*Inventory, Info.RequiredItemsToUpgrade, Live.ItemClass)
        || !CanDeliver(*Inventory, Info.NextLevelClass, 1)) return;
    Super::UpgradeItem_Implementation(Live, Pawn, Station);
}
