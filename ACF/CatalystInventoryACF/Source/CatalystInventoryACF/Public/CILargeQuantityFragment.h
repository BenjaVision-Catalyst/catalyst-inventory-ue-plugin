#pragma once

#include "CoreMinimal.h"
#include "Items/ACFItemFragment.h"
#include "CILargeQuantityFragment.generated.h"

class UACFInventoryComponent;
class UACFItem;

/** One non-stackable ACF entry per logical stack. Never use for native Count consumers. */
UCLASS(EditInlineNew, DefaultToInstanced)
class CATALYSTINVENTORYACF_API UCILargeQuantityFragment : public UACFItemFragment
{
    GENERATED_BODY()

public:
    // ACF moves live fragments from their item to the owning actor on insertion.
    // The resulting path is not a matching default subobject path on the client.
    virtual bool IsNameStableForNetworking() const override { return false; }
    virtual void PostRepNotifies() override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    UPROPERTY(EditDefaultsOnly, Category = "Inventory", meta = (ClampMin = "256"))
    int64 Capacity = MAX_int64;

    int64 GetQuantity() const { return Quantity; }

    // Authority only. Capacity comes from the item's authored fragment.
    // Call after ACF has reconstructed the inventory on load, before exposing it to players.
    static bool RegisterLoadedQuantities(UACFInventoryComponent& Inventory);
    static FGuid AddStack(UACFInventoryComponent& Inventory, TSubclassOf<UACFItem> Type, int64 Units);
    static FGuid Split(UACFInventoryComponent& Inventory, FGuid Source, int64 Expected, int64 Units);
    static bool Combine(UACFInventoryComponent& Inventory, FGuid Source, int64 Expected,
        FGuid Target, int64 ExpectedTarget, int64 Units);

private:
    // ACF rebuilds a local item per FastArray entry. Its live fragment is a
    // separate replicated subobject, so associate by inventory GUID, never by slot.
    UPROPERTY(Replicated)
    FGuid EntryId;

    UFUNCTION()
    void AttachToClientItem();

    UPROPERTY(SaveGame, Replicated)
    int64 Quantity = 1;
};
