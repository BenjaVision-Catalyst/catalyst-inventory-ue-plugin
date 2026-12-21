#include "CIInventorySessionView.h"

#include "Blueprint/WidgetTree.h"
#include "CIInventoryModel.h"
#include "CIInventoryShell.h"
#include "CIInventoryView.h"
#include "Components/SizeBox.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SWidget.h"

namespace
{
void CloseSavedSetOptions(const UCIInventoryView* View)
{
    if (auto* Shell = View ? View->GetInventoryShell() : nullptr)
    {
        Shell->CloseSavedSetOptions();
    }
}
}

void UCIInventorySessionView::BindToPlayer(TSharedPtr<ICFPlayerMagritteSource> InSource,
    TSubclassOf<UCIInventoryView> InViewClass, TFunction<void(bool)> InCreateSavedSet,
    TFunction<void(FString)> InEquipSavedSet, TFunction<void(FString)> InOverwriteSavedSet,
    TFunction<void(FString)> InDeleteSavedSet, TFunction<bool(FString, FString)> InRenameSavedSet)
{
    Unsubscribe();
    Source = MoveTemp(InSource);
    ViewClass = InViewClass;
    CreateSavedSet = MoveTemp(InCreateSavedSet);
    EquipSavedSet = MoveTemp(InEquipSavedSet);
    OverwriteSavedSet = MoveTemp(InOverwriteSavedSet);
    DeleteSavedSet = MoveTemp(InDeleteSavedSet);
    RenameSavedSet = MoveTemp(InRenameSavedSet);
    ViewState.Reset();
    if (Panel && Source)
    {
        Changed = Source->OnChanged().AddUObject(this, &UCIInventorySessionView::Refresh);
    }
    Refresh();
}

UCIInventoryView* UCIInventorySessionView::GetInventoryView() const
{
    return Panel ? Cast<UCIInventoryView>(Panel->GetContent()) : nullptr;
}

void UCIInventorySessionView::SetCloseAction(FSimpleDelegate Action)
{
    CloseAction = MoveTemp(Action);
    if (auto* View = GetInventoryView())
    {
        View->GetInventoryShell()->SetCloseAction(CloseAction);
    }
}

void UCIInventorySessionView::SetResourceActions(FCIInventoryResourceActions Actions)
{
    ResourceActions = MoveTemp(Actions);
    if (auto* Inventory = GetInventoryView())
    {
        Inventory->GetInventoryShell()->SetResourceActions(ResourceActions);
        Inventory->SetResourceFilter(ResourceActions.ResourceFilter);
    }
}

void UCIInventorySessionView::SetPagedSources(TFunction<void(bool)> Resources, FCIInventoryInspectorSource Inspector)
{
    RequestResourcePage = MoveTemp(Resources);
    InspectorSource = MoveTemp(Inspector);
    if (auto* View = GetInventoryView())
    {
        View->GetInventoryShell()->SetPagedSources(RequestResourcePage, InspectorSource);
    }
}

void UCIInventorySessionView::SetSlotPickerSource(FCIInventorySlotPickerSource InSource)
{
    SlotPickerSource = MoveTemp(InSource);
    if (auto* Inventory = GetInventoryView())
    {
        Inventory->GetInventoryShell()->SetSlotPickerSource(SlotPickerSource);
    }
}

TSharedRef<SWidget> UCIInventorySessionView::RebuildWidget()
{
    if (!Panel)
    {
        Panel = WidgetTree->ConstructWidget<USizeBox>();
        WidgetTree->RootWidget = Panel;
    }
    return Super::RebuildWidget();
}

void UCIInventorySessionView::NativeConstruct()
{
    Super::NativeConstruct();
    if (Source && !Changed.IsValid())
    {
        Changed = Source->OnChanged().AddUObject(this, &UCIInventorySessionView::Refresh);
    }
    Refresh();
}

void UCIInventorySessionView::NativeDestruct()
{
    Unsubscribe();
    CloseSavedSetOptions(GetInventoryView());
    Panel->ClearChildren();
    ViewState.Reset();
    Super::NativeDestruct();
}

void UCIInventorySessionView::Unsubscribe()
{
    if (Source && Changed.IsValid())
    {
        Source->OnChanged().Remove(Changed);
        Changed.Reset();
    }
}

void UCIInventorySessionView::Refresh()
{
    if (!Panel)
    {
        return;
    }
    const auto* Player = GetOwningLocalPlayer();
    const auto User = Player && Source ? Source->SignedInUser(*Player) : TOptional<FCFMagritteBinding>();
    const auto Profile = User ? User->Follow("profile") : TOptional<FCFMagritteBinding>();
    auto Inventory = Profile ? Profile->Follow("inventory") : TOptional<FCFMagritteBinding>();
    auto* Mounted = GetInventoryView();
    if (!Inventory)
    {
        CloseSavedSetOptions(Mounted);
        if (Mounted)
        {
            Panel->ClearChildren();
        }
        ViewState.Reset();
        return;
    }
    const auto* Previous = ViewState ? Mounted : nullptr;
    if (bUpdateInPlace && Previous && Mounted->UpdateMountedInventory(*Inventory))
    {
        return;
    }
    CloseSavedSetOptions(Mounted);
    if (!ViewState)
    {
        ViewState = MakeShared<FCFViewState>();
    }
    const auto* PreviousShell = Previous && Previous->GetInventoryBinding()
        && Previous->GetInventoryBinding()->ObjectId() == Inventory->ObjectId() ? Previous->GetInventoryShell() : nullptr;
    const auto PreviousWidget = PreviousShell ? PreviousShell->GetCachedWidget() : TSharedPtr<SWidget>();
    const bool bRestoreFocus = PreviousWidget && PreviousWidget->HasKeyboardFocus();
    FCIInventoryModel Model(MoveTemp(*Inventory), ViewClass);
    auto* Owner = GetOwningPlayer();
    auto* Content = Cast<UCIInventoryView>(Model.AsView({Owner ? static_cast<UObject&>(*Owner) : static_cast<UObject&>(*this),
        ViewState.ToSharedRef()}));
    if (auto* Shell = Content ? Content->GetInventoryShell() : nullptr)
    {
        Shell->SetCloseAction(CloseAction);
        Shell->SetSlotPickerSource(SlotPickerSource);
        Shell->SetPagedSources(RequestResourcePage, InspectorSource);
        Shell->SetResourceActions(ResourceActions);
        Content->SetResourceFilter(ResourceActions.ResourceFilter);
        if (CreateSavedSet)
        {
            Shell->SetCreateSavedSetAction([WeakThis = TWeakObjectPtr<UCIInventorySessionView>(this)](bool bOutfit) {
                if (auto* Self = WeakThis.Get(); Self && Self->CreateSavedSet)
                {
                    Self->CreateSavedSet(bOutfit);
                }
            });
        }
        if (EquipSavedSet)
        {
            Shell->SetEquipSavedSetAction([WeakThis = TWeakObjectPtr<UCIInventorySessionView>(this)](FString Identifier) {
                if (auto* Self = WeakThis.Get(); Self && Self->EquipSavedSet)
                {
                    Self->EquipSavedSet(MoveTemp(Identifier));
                }
            });
        }
        if (OverwriteSavedSet)
        {
            Shell->SetOverwriteSavedSetAction([WeakThis = TWeakObjectPtr<UCIInventorySessionView>(this)](FString Identifier) {
                if (auto* Self = WeakThis.Get(); Self && Self->OverwriteSavedSet)
                {
                    Self->OverwriteSavedSet(MoveTemp(Identifier));
                }
            });
        }
        if (DeleteSavedSet)
        {
            Shell->SetDeleteSavedSetAction([WeakThis = TWeakObjectPtr<UCIInventorySessionView>(this)](FString Identifier) {
                if (auto* Self = WeakThis.Get(); Self && Self->DeleteSavedSet)
                {
                    Self->DeleteSavedSet(MoveTemp(Identifier));
                }
            });
        }
        if (RenameSavedSet)
        {
            Shell->SetRenameSavedSetAction([WeakThis = TWeakObjectPtr<UCIInventorySessionView>(this)](FString Identifier, FString Name) {
                auto* Self = WeakThis.Get();
                return Self && Self->RenameSavedSet && Self->RenameSavedSet(MoveTemp(Identifier), MoveTemp(Name));
            });
        }
        if (PreviousShell)
        {
            Shell->RestoreSavedSetsState(*PreviousShell);
        }
    }
    Panel->SetContent(Content);
    if (bRestoreFocus && Content && FSlateApplication::IsInitialized())
    {
        if (auto* Shell = Content->GetInventoryShell())
        {
            FSlateApplication::Get().SetKeyboardFocus(Shell->TakeWidget(), EFocusCause::SetDirectly);
        }
    }
}
