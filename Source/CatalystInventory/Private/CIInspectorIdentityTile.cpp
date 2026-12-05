#include "CIInspectorIdentityTile.h"
#include "CIInventoryRowData.h"
#include "CIResourceTile.h"

#include "SCIInspectorConsumableIcon.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

void UCIInspectorIdentityTile::InitializeFrom(const UCIInventoryTile& Source, const TOptional<FCFMagritteBinding>& Details)
{
    if (const auto& Item = Details ? Details : Source.GetInspectorItem())
    {
        BindItem(*Item);
    }
    TierId = Source.TierId;
    bShowTier = Source.bShowTier;
    Label = Source.GetItemLabel();
    Icon = Source.GetInspectorIcon();
    FallbackIconIdentifier = Source.FallbackIconIdentifier;
    bShowCount = Source.IsA<UCIResourceTile>() && Source.bShowCount;
    Count = Source.Count;
}

TSharedRef<SWidget> UCIInspectorIdentityTile::BuildInventoryContent()
{
    const auto& Style = GetInventoryTheme();
    const auto Text = [&Style](const FText& Value, const FSlateFontInfo& Font, bool bWrap = true)
    {
        return SNew(STextBlock).Text(Value).Font(Font).ColorAndOpacity(FSlateColor(Style.TextTint)).AutoWrapText(bWrap);
    };
    auto Identity = SNew(SVerticalBox).Tag(TEXT("InventoryInspectorIdentity"));
    auto TitleFont = Style.InspectorTitleFont;
    TitleFont.Size = Style.GroupLabelFont.Size;
    Identity->AddSlot().AutoHeight()[Text(Label, TitleFont)];

    FText Manufacturer, Detail, ConsumableIcon;
    if (const auto& Item = GetInspectorItem())
    {
        Manufacturer = CIInventoryRowData::Read(*Item, "inspectorManufacturer");
        ConsumableIcon = CIInventoryRowData::Read(*Item, "inspectorConsumableIcon");
        const auto EmptySlot = CIInventoryRowData::ReadValue(*Item, "isEmptySlot");
        const auto* IsEmpty = std::get_if<bool>(&EmptySlot.data);
        const bool bGear = CIInventoryRowData::Read(*Item, "presentationKind").ToString() == TEXT("gear");
        if (bGear && !(IsEmpty && *IsEmpty))
        {
            const auto Armour = CIInventoryRowData::FormatArmour(CIInventoryRowData::ReadValue(*Item, "inspectorArmour"));
            if (!Armour.IsEmpty())
            {
                Detail = FText::Format(NSLOCTEXT("Inventory", "InspectorArmor", "{0} Armor"), Armour);
            }
        }
        else
        {
            Detail = CIInventoryRowData::Read(*Item, "inspectorCategory");
        }
    }
    if (!Manufacturer.IsEmpty())
    {
        Identity->AddSlot().AutoHeight()
        [
            SNew(STextBlock).Text(Manufacturer).Font(Style.GroupLabelFont)
            .ColorAndOpacity(FSlateColor(Style.GroupLabelTint)).AutoWrapText(true)
        ];
    }
    if (bShowCount)
    {
        Identity->AddSlot().AutoHeight()
        [Text(FText::Format(NSLOCTEXT("Inventory", "ResourceQuantity", "Quantity {0}"), FText::AsNumber(Count)),
            Style.GroupLabelFont)];
    }
    const FString IconId = ConsumableIcon.ToString();
    const bool bFuel = IconId == TEXT("fuel");
    const bool bHasConsumableIcon = bFuel || IconId == TEXT("cartridge");
    if (!Detail.IsEmpty() || bHasConsumableIcon)
    {
        auto TypeLine = SNew(SHorizontalBox);
        if (!Detail.IsEmpty())
        {
            TypeLine->AddSlot().AutoWidth().VAlign(VAlign_Center)[Text(Detail, Style.LabelFont, false)];
        }
        if (bHasConsumableIcon)
        {
            TypeLine->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(5.f, 0.f)
            [
                SNew(SCIInspectorConsumableIcon).Tint(Style.TextTint).Fuel(bFuel)
            ];
        }
        Identity->AddSlot().AutoHeight()[TypeLine];
    }

    auto Header = SNew(SHorizontalBox);
    if (Icon || !FallbackIconIdentifier.IsNone())
    {
        Header->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
        [
            SNew(SBox).WidthOverride(Style.IconSize).HeightOverride(Style.IconSize)[BuildTileIcon()]
        ];
    }
    Header->AddSlot().FillWidth(1.f)[Identity];
    return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("NoBrush")).Padding(8.f)[Header];
}
