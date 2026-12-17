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
    UFUNCTION(BlueprintPure, Category = "Inventory|Reserves")
    int32 ReserveSpace(TSubclassOf<UACFItem> Type) const;
    // Game-owned changes use these authority calls. ACF actions retain their
    // inherited equipment path. Never debit a second time for a stock action.
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Inventory|Reserves")
    int32 GrantReserve(TSubclassOf<UACFItem> Type, int32 Requested, bool bEquip = false);

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Inventory|Reserves")
    bool SpendReserve(FGuid Target, int32 ExpectedCount, int32 Requested);

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Inventory|Reserves")
    int32 AddToReserve(FGuid Target, int32 Requested);

    // Refuse partial admission and undo the output if grant callbacks
    // invalidate capacity before settlement.
    bool GrantCraftOutput(const FBaseItem& Output, FInventoryItem& Granted);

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
    bool bRequireFullGrant = false;
    bool bTransferring = false;
    bool bAdmittingReserve = false;
};
