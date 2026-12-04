#pragma once

#include "Blueprint/UserWidget.h"
#include "CIInventorySlotPicker.h"
#include "CIInventoryResourceActions.h"
#include "CIInventorySessionView.generated.h"

class ICFPlayerMagritteSource;
class UCIInventoryView;
class USizeBox;
struct FCFViewState;

/** Hosts the current local player's Inventory presentation as their profile changes. */
UCLASS(BlueprintType)
class CATALYSTINVENTORY_API UCIInventorySessionView : public UUserWidget
{
    GENERATED_BODY()

public:
    /** Saved-set actions use the same authorized game profile connection as the presentation source. */
    void BindToPlayer(TSharedPtr<ICFPlayerMagritteSource> InSource,
        TSubclassOf<UCIInventoryView> InViewClass = {}, TFunction<void(bool bOutfit)> InCreateSavedSet = {},
        TFunction<void(FString SetIdentifier)> InEquipSavedSet = {},
        TFunction<void(FString SetIdentifier)> InOverwriteSavedSet = {},
        TFunction<void(FString SetIdentifier)> InDeleteSavedSet = {},
        TFunction<bool(FString SetIdentifier, FString Name)> InRenameSavedSet = {});

    UFUNCTION(BlueprintPure, Category = "Catalyst|Inventory")
    UCIInventoryView* GetInventoryView() const;
    /** Keep a live Inventory presentation mounted across compatible profile updates. */
    void EnableInPlaceUpdates() { bUpdateInPlace = true; }
    void SetCloseAction(FSimpleDelegate Action);
    void SetPagedSources(TFunction<void(bool)> Resources, FCIInventoryInspectorSource Inspector);
    void SetSlotPickerSource(FCIInventorySlotPickerSource Source);
    void SetResourceActions(FCIInventoryResourceActions Actions);

protected:
    TSharedRef<SWidget> RebuildWidget() override;
    void NativeConstruct() override;
    void NativeDestruct() override;

private:
    void Refresh();
    void Unsubscribe();

    UPROPERTY(Transient)
    TObjectPtr<USizeBox> Panel;

    UPROPERTY(Transient)
    TSubclassOf<UCIInventoryView> ViewClass;

    TSharedPtr<ICFPlayerMagritteSource> Source;
    TSharedPtr<FCFViewState> ViewState;
    FDelegateHandle Changed;
    bool bUpdateInPlace = false;
    TFunction<void(bool)> CreateSavedSet;
    TFunction<void(FString)> EquipSavedSet;
    TFunction<void(FString)> OverwriteSavedSet;
    TFunction<void(FString)> DeleteSavedSet;
    TFunction<bool(FString, FString)> RenameSavedSet;
    FSimpleDelegate CloseAction;
    FCIInventorySlotPickerSource SlotPickerSource;
    TFunction<void(bool)> RequestResourcePage;
    FCIInventoryInspectorSource InspectorSource;
    FCIInventoryResourceActions ResourceActions;
};
