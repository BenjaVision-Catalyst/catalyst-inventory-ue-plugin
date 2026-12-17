#pragma once

#include "CoreMinimal.h"
#include "Components/ACFEquipmentComponent.h"
#include "CIReserveEquipmentComponent.generated.h"

/** One native ACF entry per opted-in, weightless, fungible item class. */
UCLASS()
class CATALYSTINVENTORYACF_API UCIReserveEquipmentComponent : public UACFEquipmentComponent
{
    GENERATED_BODY()

public:
    // Bind to the owner's confirmed Gear result. No local default or cached limit.
    TDelegate<int32(TSubclassOf<UACFItem>)> CapacityFor;

    bool IsReserve(TSubclassOf<UACFItem> Type) const;
    bool HasValidReserves() const;
    int32 ReserveSpace(TSubclassOf<UACFItem> Type) const;
    int32 AddToReserve(FGuid Target, int32 Requested);

    // Server grant. For transfers use ACF MoveItemsFromInventory so the
    // source is debited by the actual accepted count.
    int32 AdmitItem(const FInventoryItem& Item, bool bEquip, bool bMerge);

    virtual void RemoveItem_Implementation(const FInventoryItem& Item, int32 Count) override;
    virtual void MoveItemsFromInventory_Implementation(const TArray<FInventoryItem>& Items,
        UACFInventoryComponent* Source) override;
    virtual void CollapseItemsOfClass_Implementation(TSubclassOf<UACFItem> Type) override;
    virtual void CollapseInventory_Implementation() override;

protected:
    UPROPERTY(EditDefaultsOnly, Category = "Inventory|Reserves")
    TSet<TSubclassOf<UACFItem>> ReserveTypes;

    virtual int32 Internal_AddItem(const FBaseItem& Request, bool bEquip, float DropChance,
        FGameplayTag EquipSlot) override;

private:
    bool bTransferring = false;
    bool bAdmittingReserve = false;
};
