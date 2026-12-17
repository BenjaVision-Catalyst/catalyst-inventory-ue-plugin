#pragma once

#include "CoreMinimal.h"
#include "ACFCraftingComponent.h"
#include "ACFItemsManagerComponent.h"
#include "CIItemsManagerComponent.generated.h"

class UCIReserveEquipmentComponent;

/** ACF's vendor query omits the hard weight stop for weightless stacks. */
UCLASS(ClassGroup = (Inventory), meta = (BlueprintSpawnableComponent))
class CATALYSTINVENTORYACF_API UCITradeStation : public UACFCraftingComponent
{
    GENERATED_BODY()
public:
    // Display eligibility only. The server resolves its own offer again.
    UFUNCTION(BlueprintPure, Category = "Inventory|Crafting")
    bool CanCraftForInventory(const FACFCraftingRecipe& Recipe, APawn* Pawn) const;

    bool CanReceive(TSubclassOf<UACFItem> Type, int32 Count);
};

/** Install as the controller's single ACF items manager. Only managed reserve recipes use Inventory settlement. */
UCLASS(ClassGroup = (Inventory), meta = (BlueprintSpawnableComponent))
class CATALYSTINVENTORYACF_API UCIItemsManagerComponent : public UACFItemsManagerComponent
{
    GENERATED_BODY()
public:
    UCIItemsManagerComponent();

    // Server interaction code opens the station and clears it on exit.
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Inventory|Trade")
    void SetActiveStation(UACFVendorComponent* Station);

    virtual void BuyItems_Implementation(const FInventoryItem& Item, APawn* Pawn, UACFVendorComponent* Vendor) override;
    virtual void SellItemsToVendor_Implementation(const FInventoryItem& Item, APawn* Pawn, int32 Count,
        UACFVendorComponent* Vendor) override;
    virtual void CraftItem_Implementation(const FACFCraftingRecipe& Recipe, APawn* Pawn,
        UACFCraftingComponent* Station) override;
    virtual void UpgradeItem_Implementation(const FInventoryItem& Item, APawn* Pawn,
        UACFCraftingComponent* Station) override;

private:
    UCIReserveEquipmentComponent* Resolve(APawn* Pawn, UACFVendorComponent* Station) const;
    TWeakObjectPtr<UACFVendorComponent> ActiveStation;
    TWeakObjectPtr<APawn> ActivePawn;
    bool bSettling = false;
};
