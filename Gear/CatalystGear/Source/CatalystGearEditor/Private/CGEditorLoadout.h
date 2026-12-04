#pragma once

#include "CUEditorSession.h"
#include "Widgets/SCompoundWidget.h"

class STextBlock;
class SVerticalBox;
class UCCEditorGateways;

class SCGEditorLoadout final : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SCGEditorLoadout) {}
    SLATE_END_ARGS()

    void Construct(const FArguments& Args);
    ~SCGEditorLoadout() override;

    bool Open();
    bool Equip(const FString& Item);
    bool HasLoadout() const;
    FText GetDisplayedLoadout() const;

private:
    struct FItem
    {
        FString Identifier;
        FString Name;
        FString Slot;
        bool bEquipped = false;
    };

    bool HasCurrentSession() const;
    bool Request(uint16 Operation, TConstArrayView<uint8> Body);
    void Complete(const FCCConnectReply& Reply);
    void RetirePending();
    void RebuildItems();
    FText Status() const;
    FText EquippedItemsText() const;
    static TOptional<TArray<FItem>> Decode(TConstArrayView<uint8> Body);

    TWeakObjectPtr<UCUEditorSession> Users;
    TWeakObjectPtr<UCCEditorGateways> Gateways;
    TOptional<FCUEditorSessionContext> Context;
    TOptional<TArray<FItem>> Loadout;
    uint64 PendingRequest = 0;
    uint16 PendingOperation = 0;
    FText LastError;
    TSharedPtr<STextBlock> LoadoutText;
    TSharedPtr<SVerticalBox> ItemButtons;
};
