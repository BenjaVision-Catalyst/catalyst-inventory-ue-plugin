#include "CGEditorLoadout.h"

#include "CCEditorGateways.h"
#include "Dom/JsonValue.h"
#include "Editor.h"
#include "Serialization/JsonSerializer.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "CatalystGearEditorLoadout"

namespace
{
constexpr uint16 OpenLoadoutOperation = 109;
constexpr uint16 EquipWearableOperation = 110;
constexpr int32 MaximumItemIdentifierBytes = 256;
constexpr int32 MaximumLoadoutBytes = 1024 * 1024;
}

void SCGEditorLoadout::Construct(const FArguments&)
{
    Users = GEditor ? GEditor->GetEditorSubsystem<UCUEditorSession>() : nullptr;
    Gateways = GEditor ? GEditor->GetEditorSubsystem<UCCEditorGateways>() : nullptr;

    ChildSlot
    [
        SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight().Padding(8)
        [
            SNew(SButton).Text(LOCTEXT("Open", "Open gear inventory"))
            .IsEnabled_Lambda([this]
            {
                return Users.IsValid() && Users->GetAuthenticatedContext().IsSet()
                    && (!PendingRequest || !HasCurrentSession());
            })
            .OnClicked_Lambda([this] { Open(); return FReply::Handled(); })
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(8)
        [
            SNew(STextBlock).Text(this, &SCGEditorLoadout::Status).AutoWrapText(true)
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(8)
        [
            SAssignNew(LoadoutText, STextBlock).Text(this, &SCGEditorLoadout::EquippedItemsText).AutoWrapText(true)
        ]
        + SVerticalBox::Slot().FillHeight(1).Padding(8)
        [
            SNew(SScrollBox)
            .Visibility_Lambda([this] { return HasLoadout() ? EVisibility::Visible : EVisibility::Collapsed; })
            + SScrollBox::Slot()[SAssignNew(ItemButtons, SVerticalBox)]
        ]
    ];
}

SCGEditorLoadout::~SCGEditorLoadout()
{
    RetirePending();
}

bool SCGEditorLoadout::Open()
{
    auto Selected = Users.IsValid() ? Users->GetAuthenticatedContext() : TOptional<FCUEditorSessionContext>{};
    if (!Selected || (PendingRequest && HasCurrentSession()))
    {
        return false;
    }
    if (Context != Selected)
    {
        RetirePending();
        Loadout.Reset();
        ItemButtons->ClearChildren();
    }
    Context = MoveTemp(Selected);
    return Request(OpenLoadoutOperation, {});
}

bool SCGEditorLoadout::Equip(const FString& Item)
{
    if (!HasLoadout() || PendingRequest)
    {
        return false;
    }
    const FItem* Choice = Loadout->FindByPredicate([&Item](const FItem& Row) { return Row.Identifier == Item; });
    if (!Choice || Choice->bEquipped)
    {
        return false;
    }
    const auto ItemBytes = StringCast<UTF8CHAR>(*Choice->Identifier, Choice->Identifier.Len());
    if (ItemBytes.Length() > MaximumItemIdentifierBytes)
    {
        return false;
    }

    // Bind the intent to the observed Users subject even if the Gateway signs in another user.
    const TArray<TSharedPtr<FJsonValue>> Command = {
        MakeShared<FJsonValueString>(Users->GetUserIdentifier()), MakeShared<FJsonValueString>(Choice->Identifier)};
    FString Json;
    if (!FJsonSerializer::Serialize(Command, TJsonWriterFactory<>::Create(&Json)))
    {
        return false;
    }
    const auto Bytes = StringCast<UTF8CHAR>(*Json, Json.Len());
    return Request(EquipWearableOperation, MakeArrayView(reinterpret_cast<const uint8*>(Bytes.Get()), Bytes.Length()));
}

bool SCGEditorLoadout::HasCurrentSession() const
{
    return Context && Users.IsValid() && Users->GetAuthenticatedContext() == Context;
}

bool SCGEditorLoadout::HasLoadout() const
{
    return Loadout.IsSet() && HasCurrentSession();
}

bool SCGEditorLoadout::Request(uint16 Operation, TConstArrayView<uint8> Body)
{
    if (!HasCurrentSession() || !Gateways.IsValid())
    {
        return false;
    }
    const auto Result = Gateways->TryRequestOnGateway(Context->Gateway, Context->GatewayGeneration,
        Users.Get(), Operation, Body, FCCConnectReplyCallback::CreateSP(SharedThis(this), &SCGEditorLoadout::Complete));
    if (Result.Result != ECCConnectResult::Queued)
    {
        LastError = LOCTEXT("RequestUnavailable", "Could not send the gear request.");
        return false;
    }
    PendingRequest = Result.RequestId;
    PendingOperation = Operation;
    LastError = {};
    return true;
}

void SCGEditorLoadout::Complete(const FCCConnectReply& Reply)
{
    if (!Context || Reply.Generation != Context->GatewayGeneration || Reply.RequestId != PendingRequest)
    {
        return;
    }
    const bool bEquip = PendingOperation == EquipWearableOperation;
    const bool bSucceeded = Reply.Operation == PendingOperation && Reply.Status == 0;
    PendingRequest = 0;
    PendingOperation = 0;
    if (!HasCurrentSession())
    {
        Loadout.Reset();
        ItemButtons->ClearChildren();
        return;
    }
    auto Committed = bSucceeded ? Decode(Reply.Body) : TOptional<TArray<FItem>>{};
    if (!Committed)
    {
        LastError = bEquip ? LOCTEXT("EquipUnconfirmed", "Equip could not be confirmed. Open gear inventory to refresh.")
            : LOCTEXT("OpenFailed", "Could not open the gear inventory.");
        return;
    }
    Loadout = MoveTemp(Committed);
    RebuildItems();
}

void SCGEditorLoadout::RetirePending()
{
    if (PendingRequest && Context && Gateways.IsValid())
    {
        Gateways->RetireGatewayRequest(Context->Gateway, Context->GatewayGeneration, PendingRequest);
    }
    PendingRequest = 0;
    PendingOperation = 0;
}

void SCGEditorLoadout::RebuildItems()
{
    ItemButtons->ClearChildren();
    for (const auto& Item : Loadout.GetValue())
    {
        ItemButtons->AddSlot().AutoHeight().Padding(0, 0, 0, 4)
        [
            SNew(SButton)
            .Text(FText::Format(Item.bEquipped ? LOCTEXT("EquippedItem", "{0} · {1} (equipped)")
                : LOCTEXT("EquipItem", "Equip {0} · {1}"), FText::FromString(Item.Name), FText::FromString(Item.Slot)))
            .IsEnabled_Lambda([this, bEquipped = Item.bEquipped] { return HasLoadout() && !PendingRequest && !bEquipped; })
            .OnClicked_Lambda([this, Identifier = Item.Identifier] { Equip(Identifier); return FReply::Handled(); })
        ];
    }
}

FText SCGEditorLoadout::Status() const
{
    if (!Users.IsValid() || !Users->GetAuthenticatedContext())
    {
        return LOCTEXT("SignInRequired", "Sign in through Catalyst Users.");
    }
    if (!HasCurrentSession())
    {
        return LOCTEXT("OpenRequired", "Open the gear inventory for this session.");
    }
    if (PendingRequest)
    {
        return PendingOperation == EquipWearableOperation
            ? LOCTEXT("Equipping", "Equipping…") : LOCTEXT("Opening", "Opening inventory…");
    }
    return LastError;
}

FText SCGEditorLoadout::EquippedItemsText() const
{
    if (!HasLoadout())
    {
        return FText::GetEmpty();
    }
    TArray<FText> Lines;
    for (const auto& Item : Loadout.GetValue())
    {
        if (Item.bEquipped)
        {
            Lines.Add(FText::Format(LOCTEXT("EquippedSlot", "{0}: {1}"), FText::FromString(Item.Slot), FText::FromString(Item.Name)));
        }
    }
    return Lines.IsEmpty() ? LOCTEXT("NoEquippedGear", "No gear equipped") : FText::Join(FText::FromString(TEXT("\n")), Lines);
}

FText SCGEditorLoadout::GetDisplayedLoadout() const
{
    return LoadoutText->GetText();
}

TOptional<TArray<SCGEditorLoadout::FItem>> SCGEditorLoadout::Decode(TConstArrayView<uint8> Body)
{
    if (Body.IsEmpty() || Body.Num() > MaximumLoadoutBytes || Body.Contains(0))
    {
        return {};
    }
    const FUTF8ToTCHAR Utf8(reinterpret_cast<const UTF8CHAR*>(Body.GetData()), Body.Num());
    const FTCHARToUTF8 RoundTrip(Utf8.Get(), Utf8.Length());
    if (RoundTrip.Length() != Body.Num() || FMemory::Memcmp(Body.GetData(), RoundTrip.Get(), Body.Num()) != 0)
    {
        return {};
    }
    TArray<TSharedPtr<FJsonValue>> Envelope;
    const FString Text(Utf8.Length(), Utf8.Get());
    const TArray<TSharedPtr<FJsonValue>>* Records = nullptr;
    double Version = 0;
    if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Envelope)
        || Envelope.Num() != 2 || !Envelope[0]->TryGetNumber(Version) || Version != 1
        || !Envelope[1]->TryGetArray(Records))
    {
        return {};
    }
    TArray<FItem> Items;
    TSet<FString> Identifiers;
    TSet<FString> EquippedSlots;
    for (const auto& Entry : *Records)
    {
        const TArray<TSharedPtr<FJsonValue>>* Fields = nullptr;
        FItem Item;
        if (!Entry->TryGetArray(Fields) || Fields->Num() != 4
            || !(*Fields)[0]->TryGetString(Item.Identifier) || Item.Identifier.IsEmpty()
            || !(*Fields)[1]->TryGetString(Item.Name) || Item.Name.IsEmpty()
            || !(*Fields)[2]->TryGetString(Item.Slot) || Item.Slot.IsEmpty()
            || !(*Fields)[3]->TryGetBool(Item.bEquipped)
            || Identifiers.Contains(Item.Identifier) || (Item.bEquipped && EquippedSlots.Contains(Item.Slot)))
        {
            return {};
        }
        Identifiers.Add(Item.Identifier);
        if (Item.bEquipped)
        {
            EquippedSlots.Add(Item.Slot);
        }
        Items.Add(MoveTemp(Item));
    }
    return Items;
}

#undef LOCTEXT_NAMESPACE
