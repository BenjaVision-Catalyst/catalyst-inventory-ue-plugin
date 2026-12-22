#include "CIInventoryView.h"

#include <algorithm>
#include "Styling/CoreStyle.h"

#include "Engine/LocalPlayer.h"
#include "Blueprint/WidgetTree.h"
#include "CIEquipmentTile.h"
#include "CIEquipmentRow.h"
#include "CIInventoryTile.h"
#include "CIInventoryShell.h"
#include "CIInventoryRowData.h"
#include "Presentation/CFMenu.h"
#include "CIResourceTile.h"
#include "Components/HorizontalBox.h"
#include "Components/NamedSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/WidgetSwitcher.h"
#include "Model/CFObject.h"
#include "Presentation/CFSpanGrid.h"

void UCIInventoryView::BindToPlayer(TSharedPtr<ICFPlayerMagritteSource> InSource,
    std::string InProfileFieldId, std::string InInventoryFieldId)
{
    if (MainPanel)
    {
        return;
    }
    DetachSource();
    Source = MoveTemp(InSource);
    ProfileFieldId = std::move(InProfileFieldId);
    InventoryFieldId = std::move(InInventoryFieldId);
    if (bConstructed)
    {
        AttachSource();
    }
}

namespace
{
struct FGridGroup
{
    std::string Label;
    TArray<FCFMagritteBinding> Items;
    TArray<std::string> Fields;
};

TArray<FGridGroup> ReadGridGroups(const FCFMagritteBinding& Binding, const TFunction<bool(FName)>& Filter)
{
    TArray<FGridGroup> Groups;
    for (const auto& Field : Binding.Describe().orderedChildren())
    {
        if (!Field->isRelation() || !Field->isMultiple() || !Field->flag("visible"))
        {
            continue;
        }
        const auto Group = Field->property("group");
        const auto* Label = std::get_if<std::string>(&Group.data);
        const std::string Name = Label ? *Label : std::string();
        auto* Current = Groups.FindByPredicate([&Name](const FGridGroup& Entry) { return Entry.Label == Name; });
        if (!Current)
        {
            Current = &Groups.Emplace_GetRef(FGridGroup{Name, {}, {}});
        }
        auto Items = Binding.Related(Field->id, MAX_int32);
        if (Filter)
        {
            Items.RemoveAll([&](const auto& Row) {
                return !Filter(FName(*CIInventoryRowData::Read(Row, "definitionIdentifier").ToString()));
            });
        }
        for (int32 Index = 0; Index < Items.Num(); ++Index)
        {
            Current->Fields.Add(Field->id);
        }
        Current->Items.Append(MoveTemp(Items));
    }
    return Groups;
}

bool SameDescription(const magritte::Description& Before, const magritte::Description& After)
{
    return &Before == &After || (Before.id == After.id && Before.className == After.className
        && Before.properties == After.properties);
}

bool SameItemContent(const FCFMagritteBinding& Before, const FCFMagritteBinding& After, int32 Depth = 0,
    bool bCompareModValues = false)
{
    if (Depth > 8 || !SameDescription(Before.Describe(), After.Describe()))
    {
        return false;
    }
    const auto OldFields = Before.Describe().orderedChildren();
    const auto NewFields = After.Describe().orderedChildren();
    if (OldFields.size() != NewFields.size())
    {
        return false;
    }
    if (Before.ObjectId() != After.ObjectId() && !bCompareModValues)
    {
        const auto Slot = std::ranges::find_if(OldFields,
            [](const auto& Field) { return Field->id == "equipmentSlotIdentifier"; });
        if (Slot == OldFields.end() || Before.Read(**Slot).isNil() || !(Before.Read(**Slot) == After.Read(**Slot)))
        {
            return false;
        }
    }
    for (size_t Index = 0; Index < OldFields.size(); ++Index)
    {
        const auto& Field = *OldFields[Index];
        const auto& Replacement = *NewFields[Index];
        if (!SameDescription(Field, Replacement))
        {
            return false;
        }
        // Choices are read from the latest binding when the player opens the picker.
        if (Field.id == "compatibleEquipment")
        {
            continue;
        }
        // The same mod can have different record IDs on an owned item and on its slot.
        const bool bModSlots = Field.id == "modSlots";
        if (!bModSlots && !(Before.Read(Field) == After.Read(Replacement)))
        {
            return false;
        }
        if (Field.isRelation() && !Field.isMultiple())
        {
            const auto Old = Before.Follow(Field);
            const auto New = After.Follow(Replacement);
            if (Old.IsSet() != New.IsSet() || (Old && !SameItemContent(*Old, *New, Depth + 1)))
            {
                return false;
            }
        }
        else if (Field.isRelation())
        {
            const auto Old = Before.Related(Field.id, 32);
            const auto New = After.Related(Replacement.id, 32);
            if (Old.Num() != New.Num())
            {
                return false;
            }
            for (int32 Entry = 0; Entry < Old.Num(); ++Entry)
            {
                if (!SameItemContent(Old[Entry], New[Entry], Depth + 1, bModSlots))
                {
                    return false;
                }
            }
        }
    }
    return true;
}

bool UsesWeaponSpan(const FCFMagritteBinding& Item)
{
    for (const auto& Field : Item.Describe().children)
    {
        if (Field->id == "presentationKind")
        {
            const auto Value = Item.Read(*Field);
            const auto* Kind = std::get_if<std::string>(&Value.data);
            return Kind && (*Kind == "weapon" || *Kind == "tool");
        }
    }
    return false;
}

struct FTileUpdate
{
    UCIInventoryTile* Tile;
    FCFMagritteBinding Binding;
    bool bChanged;
};

struct FResourceAppend
{
    FString Heading;
    FName Group;
    FCFMagritteBinding Binding;
};

UCIResourceTile* MakeResourceTile(UCFSpanGrid& Grid, const FCFMagritteBinding& Item, FName Group,
    UCIInventoryTileTheme* Theme, const TMap<FString, TObjectPtr<UTexture>>& Icons)
{
    auto* Tile = NewObject<UCIResourceTile>(&Grid);
    Tile->Theme = Theme;
    Tile->BindItem(Item);
    Tile->Icon = Icons.FindRef(Tile->GetArtDefinitionIdentifier()).Get();
    if (Tile->FallbackIconIdentifier == TEXT("Resources"))
    {
        Tile->FallbackIconIdentifier = Group;
    }
    Tile->CategoryIcon = Icons.FindRef(TEXT("resource-category:") + Tile->FallbackIconIdentifier.ToString().ToLower());
    return Tile;
}

bool CollectGridUpdates(UCFSpanGrid& Grid, const FCFMagritteBinding& Before, const FCFMagritteBinding& After,
    TArray<FTileUpdate>& Updates, TArray<FResourceAppend>* Appends, bool& bInsertBeforeTail, const TFunction<bool(FName)>& Filter)
{
    TArray<UCIInventoryTile*> Tiles;
    for (auto* Child : Grid.GetAllChildren())
    {
        const auto* RowBox = Cast<USizeBox>(Child);
        if (const auto* Row = RowBox ? Cast<UHorizontalBox>(RowBox->GetContent()) : nullptr)
        {
            for (auto* Cell : Row->GetAllChildren())
            {
                if (auto* Tile = Cast<UCIInventoryTile>(Cell))
                {
                    Tiles.Add(Tile);
                }
            }
        }
    }
    const auto OldGroups = ReadGridGroups(Before, Filter);
    const auto NewGroups = ReadGridGroups(After, Filter);
    if (OldGroups.Num() != NewGroups.Num())
    {
        return false;
    }

    int32 TileIndex = 0;
    bool bAppending = false;
    for (int32 GroupIndex = 0; GroupIndex < OldGroups.Num(); ++GroupIndex)
    {
        const auto& Old = OldGroups[GroupIndex];
        const auto& New = NewGroups[GroupIndex];
        if (Old.Label != New.Label || (!Appends && Old.Fields != New.Fields)
            || Old.Items.Num() > New.Items.Num())
        {
            return false;
        }
        bInsertBeforeTail |= bAppending && !Old.Items.IsEmpty();
        for (int32 ItemIndex = 0; ItemIndex < Old.Items.Num(); ++ItemIndex)
        {
            if (!Tiles.IsValidIndex(TileIndex))
            {
                return false;
            }
            auto* Tile = Tiles[TileIndex++];
            const auto& Item = New.Items[ItemIndex];
            if ((Appends && Old.Items[ItemIndex].ObjectId() != Item.ObjectId())
                || (Tile->IsA<UCIEquipmentTile>() && UsesWeaponSpan(Old.Items[ItemIndex]) != UsesWeaponSpan(Item)))
            {
                return false;
            }
            Updates.Add({Tile, Item, !SameItemContent(Old.Items[ItemIndex], Item)});
        }
        if (Appends)
        {
            for (int32 Index = Old.Items.Num(); Index < New.Items.Num(); ++Index)
            {
                bAppending = true;
                Appends->Add({Index == 0 ? UTF8_TO_TCHAR(New.Label.c_str()) : TEXT(""),
                    FName(UTF8_TO_TCHAR(New.Fields[Index].c_str())), New.Items[Index]});
            }
        }
    }
    return TileIndex == Tiles.Num();
}
class FCIInventorySection final : public FCFObject
{
public:
    FCIInventorySection(FCFMagritteBinding InBinding, UCIInventoryTileTheme* InTheme,
        const TMap<FString, TObjectPtr<UTexture>>& InIcons, bool bInHalfSize, bool bInProjected, const TFunction<bool(FName)>& InFilter)
        : Binding(MoveTemp(InBinding)), Theme(InTheme), Icons(InIcons), bHalfSize(bInHalfSize), bProjected(bInProjected), Filter(InFilter) {}

    FCFViewDescription MagritteDescription() const override
    {
        return {&Binding.Describe(), &Build};
    }

private:
    static UWidget* Build(const FCFObject& Object, const magritte::Description& Container, const FCFViewContext& Context)
    {
        const auto& Section = static_cast<const FCIInventorySection&>(Object);
        const auto Layout = Container.property("metadata:ciGrid");
        if (const auto* Kind = std::get_if<magritte::Value::Symbol>(&Layout.data))
        {
            return Section.BuildGrid(Context, Kind->utf8);
        }
        for (const auto& Field : Container.orderedChildren())
        {
            const auto Value = Section.Binding.Read(*Field);
            if (const auto* Text = std::get_if<std::string>(&Value.data))
            {
                auto* Widget = NewObject<UTextBlock>(&Context.Owner);
                Widget->SetText(FText::FromString(UTF8_TO_TCHAR(Text->c_str())));
                return Widget;
            }
        }
        return nullptr;
    }

    UWidget* BuildGrid(const FCFViewContext& Context, const std::string& Kind) const
    {
        const bool bResources = Kind == "resources" || Kind == "permissions";
        const bool bApparel = Kind == "apparel";
        const bool bMachine = Kind == "outputs" || Kind == "control";
        const int32 Columns = bMachine ? 1 : (bResources ? 4 : 6) * (bHalfSize ? 2 : 1);
        const int32 Span = bMachine || bResources ? 1 : (bApparel ? 2 : 3);
        const UCIInventoryTileTheme* GridTheme = Theme ? Theme : GetDefault<UCIInventoryTileTheme>();
        auto* Grid = NewObject<UCFSpanGrid>(&Context.Owner);
        auto* SurfaceTheme = bProjected ? GridTheme->CreateProjectedSurfaceTheme(Grid) : Theme;
        const float TileHeight = bMachine ? GetDefault<UCIEquipmentRowTheme>()->RowHeight : bResources ? GridTheme->ResourceTileHeight : GridTheme->EquipmentTileHeight;
        Grid->SetScrollBarVisibility(ESlateVisibility::Collapsed);
        if (bResources)
        {
            auto ScrollStyle = Grid->GetWidgetStyle();
            const auto& NoBrush = *FCoreStyle::Get().GetBrush("NoBrush");
            ScrollStyle.SetTopShadowBrush(NoBrush).SetBottomShadowBrush(NoBrush);
            Grid->SetWidgetStyle(ScrollStyle);
        }
        Grid->SetFillPanelHeight(!bResources && !bMachine);
        Grid->Configure(Columns, TileHeight * (bHalfSize ? .5f : 1.f), GridTheme->TileGap,
            GridTheme->RowGap, GridTheme->GroupGap,
            GridTheme->GroupLabelHeight, GridTheme->GroupLabelPadding, GridTheme->GroupLabelFont,
            GridTheme->GroupLabelTint);

        bool bHasItems = false;
        for (const auto& Group : ReadGridGroups(Binding, Filter))
        {
            if (Group.Items.IsEmpty())
            {
                continue;
            }
            Grid->AddHeading(FText::FromString(UTF8_TO_TCHAR(Group.Label.c_str())));
            for (int32 Index = 0; Index < Group.Items.Num(); ++Index)
            {
                const auto& Item = Group.Items[Index];
                UCIInventoryTile* Tile;
                if (bResources)
                {
                    Tile = MakeResourceTile(*Grid, Item, FName(UTF8_TO_TCHAR(Group.Fields[Index].c_str())), SurfaceTheme, Icons);
                }
                else
                {
                    if (bMachine)
                    {
                        Tile = NewObject<UCIMachineRow>(Grid);
                        UCIEquipmentRowTheme::Project(*Tile, *GridTheme);
                    }
                    else
                    {
                        Tile = bApparel ? NewObject<UCIInventoryTile>(Grid) : NewObject<UCIEquipmentTile>(Grid);
                        Tile->Theme = SurfaceTheme;
                    }
                    Tile->BindItem(Item);
                    Tile->Icon = Icons.FindRef(Tile->GetArtDefinitionIdentifier()).Get();
                }
                const auto* Equipment = Cast<UCIEquipmentTile>(Tile);
                const bool bToolsWeapons = Equipment && (Equipment->PresentationKind == TEXT("weapon")
                    || Equipment->PresentationKind == TEXT("tool"));
                Tile->GridColumnSpan = bToolsWeapons ? 2 : Span;
                Grid->AddItem(*Tile, Tile->GridColumnSpan);
                bHasItems = true;
            }
        }
        if (Kind == "resources" && !bHasItems)
        {
            Grid->AddHeading(NSLOCTEXT("Inventory", "EmptyResources", "No resources in inventory"));
        }
        return Grid;
    }

    FCFMagritteBinding Binding;
    UCIInventoryTileTheme* Theme;
    const TMap<FString, TObjectPtr<UTexture>>& Icons;
    bool bHalfSize;
    bool bProjected;
    const TFunction<bool(FName)>& Filter;
};
}

bool UCIInventoryView::UpdateMountedInventory(const FCFMagritteBinding& Binding)
{
    if (!Inventory || !MainPanel || Inventory->ObjectId() != Binding.ObjectId()
        || !SameDescription(Inventory->Describe(), Binding.Describe()))
    {
        return false;
    }

    TArray<const magritte::Description*> Descriptions;
    for (const auto& Field : Binding.Describe().orderedChildren())
    {
        if (Field->isRelation() && !Field->isMultiple() && Field->flag("visible"))
        {
            Descriptions.Add(Field.get());
        }
    }
    if (Descriptions.Num() != SectionDescriptions.Num())
    {
        return false;
    }

    TArray<FTileUpdate> Updates;
    TArray<FResourceAppend> ResourceAppends;
    UCFSpanGrid* ResourceGrid = nullptr;
    UNamedSlot* ResourceSlot = nullptr;
    TOptional<FCFMagritteBinding> ReflowResources;
    for (int32 Index = 0; Index < Descriptions.Num(); ++Index)
    {
        if (!SameDescription(*SectionDescriptions[Index], *Descriptions[Index]))
        {
            return false;
        }
        auto* Slot = CastChecked<UNamedSlot>(MainPanel->GetChildAt(Index));
        auto* Content = Slot->GetContent();
        if (!Content)
        {
            continue;
        }
        const auto Before = Inventory->Follow(*SectionDescriptions[Index]);
        const auto After = Binding.Follow(*Descriptions[Index]);
        if (!Before || !After || !SameDescription(Before->Describe(), After->Describe()))
        {
            return false;
        }
        if (auto* Grid = Cast<UCFSpanGrid>(Content))
        {
            const bool bResources = Descriptions[Index]->id == "resources";
            if (bResources)
            {
                ResourceGrid = Grid;
            }
            const int32 FirstUpdate = Updates.Num();
            bool bInsertBeforeTail = false;
            if (!CollectGridUpdates(*Grid, *Before, *After, Updates, bResources ? &ResourceAppends : nullptr,
                bInsertBeforeTail, ResourceFilter))
            {
                return false;
            }
            // A page can grow an earlier group while later groups already have
            // tiles. Preserve the mounted shell and rebuild only this section.
            if (bInsertBeforeTail)
            {
                Updates.RemoveAt(FirstUpdate, Updates.Num() - FirstUpdate, EAllowShrinking::No);
                ResourceSlot = Slot;
                ReflowResources = After;
            }
        }
        else if (!SameItemContent(*Before, *After))
        {
            return false;
        }
    }

    Inventory = Binding;
    SectionDescriptions = MoveTemp(Descriptions);
    for (const auto& Update : Updates)
    {
        Update.Tile->UpdateItemBinding(Update.Binding, Update.bChanged);
        if (Update.bChanged)
        {
            Update.Tile->Icon = FindItemIcon(Update.Tile->GetArtDefinitionIdentifier());
        }
    }
    if (ReflowResources)
    {
        auto* Shell = GetInventoryShell();
        const float Offset = ResourceGrid->GetScrollOffset();
        ResourceSlot->SetContent(FCIInventorySection(*ReflowResources, TileTheme, ItemIcons, bHalfSize, Shell != nullptr, ResourceFilter)
            .AsView({*WidgetTree, ViewState.ToSharedRef()}));
        if (Shell)
        {
            Shell->RefreshGridNavigation(Offset);
        }
    }
    else if (ResourceGrid && !ResourceAppends.IsEmpty())
    {
        const auto Existing = Updates.FindByPredicate([](const FTileUpdate& Update) { return Update.Tile->IsA<UCIResourceTile>(); });
        auto* Theme = Existing ? Cast<UCIInventoryTileTheme>(Existing->Tile->Theme) : nullptr;
        if (!Existing && ResourceGrid->GetChildrenCount() == 1)
        {
            ResourceGrid->RemoveChildAt(0); // Empty Resources heading.
        }
        if (!Theme)
        {
            const auto* GridTheme = TileTheme ? TileTheme.Get() : GetDefault<UCIInventoryTileTheme>();
            Theme = GridTheme->CreateProjectedSurfaceTheme(ResourceGrid);
        }
        for (const auto& Row : ResourceAppends)
        {
            if (!Row.Heading.IsEmpty())
            {
                ResourceGrid->AddHeading(FText::FromString(Row.Heading));
            }
            auto* Tile = MakeResourceTile(*ResourceGrid, Row.Binding, Row.Group, Theme, ItemIcons);
            ResourceGrid->AddItem(*Tile, 1);
        }
        if (auto* Shell = GetInventoryShell())
        {
            Shell->RefreshGridNavigation();
        }
    }
    PresentSection(MainPanel->GetActiveWidgetIndex(), nullptr);
    return true;
}

void UCIInventoryView::PresentSection(int32 Index, UCFMenuItem*)
{
    if (!Inventory || !ViewState || !MainPanel || !SectionDescriptions.IsValidIndex(Index))
    {
        return;
    }

    const auto& Description = *SectionDescriptions[Index];
    ViewState->SelectionByObject.insert_or_assign(Inventory->ObjectId(), Description.id);
    auto Section = Inventory->Follow(Description);
    auto* Shell = GetInventoryShell();
    if (Shell)
    {
        Shell->SetInventoryProfile(Inventory);
        const auto Layout = Section ? Section->Describe().property("metadata:ciGrid") : magritte::Value();
        const auto* Kind = std::get_if<magritte::Value::Symbol>(&Layout.data);
        Shell->SetActionSection(Kind ? FName(UTF8_TO_TCHAR(Kind->utf8.c_str())) : NAME_None);
        TArray<FCIInventorySavedSet> Sets;
        if (Section && Kind && (Kind->utf8 == "gear" || Kind->utf8 == "apparel"))
        {
            for (const auto& Entry : Section->Related(Kind->utf8 + "SavedSets", 32))
            {
                FCIInventorySavedSet Set;
                for (const auto& Field : Entry.Describe().orderedChildren())
                {
                    const auto Value = Entry.Read(*Field);
                    if (const auto* Text = std::get_if<std::string>(&Value.data))
                    {
                        if (Field->id == "displayName")
                        {
                            Set.Name = UTF8_TO_TCHAR(Text->c_str());
                        }
                        else if (Field->id == "itemIdentifier")
                        {
                            Set.Identifier = UTF8_TO_TCHAR(Text->c_str());
                        }
                    }
                }
                if (!Set.Name.IsEmpty())
                {
                    Sets.Add(MoveTemp(Set));
                }
            }
        }
        Shell->SetSavedSets(MoveTemp(Sets));
    }
    auto* Slot = CastChecked<UNamedSlot>(MainPanel->GetChildAt(Index));
    if (!Slot->GetContent() && Section)
    {
        Slot->SetContent(FCIInventorySection(MoveTemp(*Section), TileTheme, ItemIcons, bHalfSize, Shell != nullptr, ResourceFilter)
            .AsView({*WidgetTree, ViewState.ToSharedRef()}));
    }
}

UTexture* UCIInventoryView::FindItemIcon(const FString& DefinitionIdentifier) const
{
    return ItemIcons.FindRef(DefinitionIdentifier).Get();
}

UCIInventoryShell* UCIInventoryView::GetInventoryShell() const
{
    return WidgetTree ? Cast<UCIInventoryShell>(WidgetTree->RootWidget) : nullptr;
}

void UCIInventoryView::SetResourceFilter(TFunction<bool(FName)> Filter)
{
    if ((!ResourceFilter && !Filter) || !MainPanel || !GetInventoryShell()) return;
    ResourceFilter = MoveTemp(Filter);
    auto* Menu = GetInventoryShell()->GetMenu();
    int32 Resources = INDEX_NONE;
    for (int32 Index = 0; Index < SectionDescriptions.Num(); ++Index)
    {
        const bool bResource = SectionDescriptions[Index]->id == "resources";
        if (bResource) Resources = Index;
        if (auto* Tab = Menu->GetChildAt(Index))
        {
            const bool bEnabled = !ResourceFilter || bResource;
            Tab->SetIsEnabled(bEnabled);
            Tab->SetRenderOpacity(bEnabled ? 1.f : .35f);
        }
        CastChecked<UNamedSlot>(MainPanel->GetChildAt(Index))->SetContent(nullptr);
    }
    if (ResourceFilter && Resources != INDEX_NONE) Menu->SelectItem(Resources);
    PresentSection(MainPanel->GetActiveWidgetIndex(), nullptr);
    GetInventoryShell()->RefreshGridNavigation(0.f);
}

void UCIInventoryView::SetHalfSize(bool bEnabled)
{
    if (bHalfSize == bEnabled || !MainPanel)
    {
        return;
    }
    bHalfSize = bEnabled;
    for (int32 Index = 0; Index < MainPanel->GetNumWidgets(); ++Index)
    {
        CastChecked<UNamedSlot>(MainPanel->GetChildAt(Index))->SetContent(nullptr);
    }
    PresentSection(MainPanel->GetActiveWidgetIndex(), nullptr);
}

void UCIInventoryView::NativeConstruct()
{
    Super::NativeConstruct();
    bConstructed = true;
    if (InventoryTile && TileTheme)
    {
        InventoryTile->Theme = TileTheme;
    }
    if (!MainPanel)
    {
        AttachSource();
    }
}

void UCIInventoryView::NativeDestruct()
{
    bConstructed = false;
    DetachSource();
    if (Source)
    {
        Inventory.Reset();
    }
    Super::NativeDestruct();
}

void UCIInventoryView::AttachSource()
{
    if (Source)
    {
        SourceChanged = Source->OnChanged().AddUObject(this, &UCIInventoryView::RefreshInventory);
    }
    RefreshInventory();
}

void UCIInventoryView::DetachSource()
{
    if (Source && SourceChanged.IsValid())
    {
        Source->OnChanged().Remove(SourceChanged);
        SourceChanged.Reset();
    }
}

void UCIInventoryView::RefreshInventory()
{
    const ULocalPlayer* Player = GetOwningLocalPlayer();
    Inventory.Reset();
    if (Player && Source)
    {
        const auto User = Source->SignedInUser(*Player);
        if (User)
        {
            const auto Profile = User->Follow(ProfileFieldId);
            if (Profile)
            {
                Inventory = Profile->Follow(InventoryFieldId);
            }
        }
    }
    if (InventoryTile)
    {
        const auto Item = Inventory ? Inventory->FirstRelated("items") : TOptional<FCFMagritteBinding>();
        InventoryTile->SetVisibility(Item ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
        if (Item)
        {
            InventoryTile->BindItem(*Item);
            const FString& ArtId = InventoryTile->GetArtDefinitionIdentifier();
            InventoryTile->Icon = ArtId.IsEmpty() ? nullptr : ItemIcons.FindRef(ArtId).Get();
        }
    }
    OnInventoryBindingChanged();
}
