#pragma once

#include "Components/PanelWidget.h"
#include "Presentation/CFControllerHold.h"
#include "CIInventorySlotPicker.h"
#include "CIInventoryResourceActions.h"
#include "CIInventoryShell.generated.h"

class UCFMenu;
class UCFMenuItem;
class UCIInventoryTileTheme;
class UWidgetSwitcher;
struct FCIInventorySavedSetsPresentation;
struct FCIInventoryNavigationInput;

struct FCIInventorySavedSet
{
    FString Name;
    FString Identifier;

    bool operator==(const FCIInventorySavedSet&) const = default;
};

/** Projects the Inventory menu and active tab panel into viewport space. */
UCLASS(BlueprintType, Blueprintable)
class CATALYSTINVENTORY_API UCIInventoryShell : public UPanelWidget
{
    GENERATED_BODY()

public:
    void SetLayoutTheme(UCIInventoryTileTheme* InTheme);
    void SetActionSection(FName Section);
    void SetSavedSets(TArray<FCIInventorySavedSet> Sets);
    void SetCreateSavedSetAction(TFunction<void(bool)> Action);
    void SetEquipSavedSetAction(TFunction<void(FString)> Action);
    void SetOverwriteSavedSetAction(TFunction<void(FString)> Action);
    void SetDeleteSavedSetAction(TFunction<void(FString)> Action);
    void SetRenameSavedSetAction(TFunction<bool(FString, FString)> Action);
    void CloseSavedSetOptions();
    void SetCloseAction(FSimpleDelegate Action);
    void SetPagedSources(TFunction<void(bool)> Resources, FCIInventoryInspectorSource Inspector);
    void SetInventoryProfile(const TOptional<FCFMagritteBinding>& Profile);
    void RefreshGridNavigation(TOptional<float> ResourceOffset = {});
    void SetSlotPickerSource(FCIInventorySlotPickerSource Source);
    bool HasResourceInteraction() const;
    void SetResourceActions(FCIInventoryResourceActions Actions);
    void RestoreSavedSetsState(const UCIInventoryShell& Previous);
#if WITH_DEV_AUTOMATION_TESTS
    TOptional<FCIInventorySlotPicker> GetSlotPickerForTest(const FCFMagritteBinding& Slot) const
    {
        return SlotPickerSource ? SlotPickerSource(Slot) : TOptional<FCIInventorySlotPicker>();
    }
    bool CreateGearSetForTest() const
    {
        if (!CreateSavedSet) { return false; }
        CreateSavedSet(false);
        return true;
    }

    bool RenameSetForTest(const FString& Id, const FString& Name) const
    {
        return RenameSavedSet && RenameSavedSet(Id, Name);
    }

    bool EquipSetForTest(const FString& Id) const
    {
        if (!EquipSavedSet) { return false; }
        EquipSavedSet(Id);
        return true;
    }

    bool OverwriteSetForTest(const FString& Id) const
    {
        if (!OverwriteSavedSet) { return false; }
        OverwriteSavedSet(Id);
        return true;
    }

    bool DeleteSetForTest(const FString& Id) const
    {
        if (!DeleteSavedSet) { return false; }
        DeleteSavedSet(Id);
        return true;
    }

    bool ConfirmSlotChoiceForTest(const FCFMagritteBinding& Slot, const FString& Identifier) const;
    bool OpenPagedPickerForTest(const FCFMagritteBinding& Slot) const;
    int32 FocusLastChoiceForTest() const;
    void ConfirmPagedChoiceForTest() const;
    void CloseInventoryForTest() const;
    void ScrollResourcesForTest() const;
    TOptional<FCFMagritteBinding> GetLoadedInspectorForTest() const;
    FIntPoint GetFocusedGridCellForTest() const;
    const class UCIInventoryTile* GetFocusedTileForTest() const;
    FText GetBatchLabelForTest() const { return ResourceActions.BatchLabel ? ResourceActions.BatchLabel() : FText::GetEmpty(); }
    FText GetInspectorLabelForTest() const;
    TSharedPtr<SWidget> GetInspectorWidgetForTest() const;
    TSharedPtr<SWidget> GetSlotPickerWidgetForTest() const;
    double GetGridTileLiftForTest(FIntPoint Cell) const;
    TArray<FVector2D> GetFocusedTileOutlineForTest(FVector2D Size, bool bLifted) const;
    int32 GetResourceReflowTileCountForTest() const;
    FVector GetInspectorScrollStateForTest(FVector2D ViewSize) const;
    int32 GetInspectorStrokeCountForTest() const;
    TArray<FVector2D> GetInspectorStrokeForTest(int32 Index) const;
    TPair<bool, int32> GetInspectorScrollbarStateForTest() const;
#endif
    /** Bind Create or Equip for the selected row. An unbound action is disabled. */
    void SetSavedSetConfirmAction(bool bEquip, FSimpleDelegate Action);

    UFUNCTION(BlueprintPure, Category = "Inventory|Layout")
    UCFMenu* GetMenu() const;

    UFUNCTION(BlueprintPure, Category = "Inventory|Layout")
    UWidgetSwitcher* GetMainPanel() const;

protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void ReleaseSlateResources(bool bReleaseChildren) override;
    virtual void OnSlotAdded(UPanelSlot* Slot) override;
    virtual void OnSlotRemoved(UPanelSlot* Slot) override;

private:
    void UpdateContent();
    void UnbindMenu();

    UFUNCTION()
    void OnMenuSelectionChanged(int32 Index, UCFMenuItem* Item);

    UPROPERTY(Transient)
    TObjectPtr<UCIInventoryTileTheme> LayoutTheme;

    TWeakObjectPtr<UCFMenu> BoundMenu;
    FName ActionSection;
    TArray<FCIInventorySavedSet> SavedSets;
    TFunction<void(bool)> CreateSavedSet;
    TFunction<void(FString)> EquipSavedSet;
    TFunction<void(FString)> OverwriteSavedSet;
    TFunction<void(FString)> DeleteSavedSet;
    TFunction<bool(FString, FString)> RenameSavedSet;
    FSimpleDelegate SavedSetConfirm;
    FSimpleDelegate CloseAction;
    FCIInventorySlotPickerSource SlotPickerSource;
    TFunction<void(bool)> RequestResourcePage;
    FCIInventoryInspectorSource InspectorSource;
    TOptional<FCFMagritteBinding> InventoryProfile;
    FCIInventoryResourceActions ResourceActions;
    bool bConfirmEquips = false;
    bool bRestoreSavedSetsOpen = false;
    int32 RestoredSavedSetIndex = 0;
    bool bRestoreResourceRadialsOpen = false;
    FString RestoredLiftedResourceId;
    FKey RestoredResourceFollowupKey;
    TOptional<float> RestoredResourceScrollOffset;
    FIntPoint RestoredGridFocus = FIntPoint::ZeroValue;
    TMap<FName, TPair<FIntPoint, FString>> RestoredTabSelections;
    TSharedPtr<const FCIInventoryNavigationInput> RestoredNavigationInput;
    TSharedPtr<const FCIInventorySavedSetsPresentation> RestoredSavedSetsPresentation;
    TOptional<FCFControllerHold> RestoredOverwriteConfirmation;
    TOptional<FCFControllerHold> RestoredDeleteConfirmation;

    TSharedPtr<class SCIInventoryShell> Shell;
};
