#include "CIEquipmentTile.h"
#include "CIInventoryAttributeIcon.h"
#include "CIInventoryRowData.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Texture.h"
#include "Presentation/CFMagritteBinding.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
FString Identifier(const magritte::Value& Value)
{
    const auto* String = std::get_if<std::string>(&Value.data);
    return String ? FString(UTF8_TO_TCHAR(String->c_str())) : FString();
}

void ReadIdentifiers(const magritte::Value& Value, TArray<FString>& Out)
{
    if (Value.isCollection())
    {
        for (const auto& Element : Value.elements())
        {
            FString Id = Identifier(Element);
            if (!Id.IsEmpty())
            {
                Out.Add(MoveTemp(Id));
            }
            if (Out.Num() >= 16)
            {
                break;
            }
        }
    }
}

const FSlateBrush* ImageBrush(FSlateBrush& Brush, UTexture* Texture)
{
    Brush.SetResourceObject(Texture);
    Brush.DrawAs = ESlateBrushDrawType::Image;
    if (Texture)
    {
        Brush.SetImageSize(FVector2D(Texture->GetSurfaceWidth(), Texture->GetSurfaceHeight()));
    }
    return Texture ? &Brush : FCoreStyle::Get().GetBrush("NoBrush");
}
}

const UCIEquipmentTileTheme& UCIEquipmentTile::GetEquipmentTheme() const
{
    const auto* EquipmentTheme = Cast<UCIEquipmentTileTheme>(&GetTileTheme());
    return EquipmentTheme ? *EquipmentTheme : *GetDefault<UCIEquipmentTileTheme>();
}

void UCIEquipmentTile::BindItem(const FCFMagritteBinding& Item)
{
    Super::BindItem(Item);
    PresentationKind.Reset();
    ExpertiseLevel.Reset();
    ModSlots.Reset();
    OffensiveAttributes.Reset();
    DefensiveAttributes.Reset();
    UtilityAttributes.Reset();
    BrandId.Reset();
    TalentId.Reset();
    AttributeLabels.Reset();
    MaxedAttributes.Reset();
    MinorAttributes.Reset();
    for (const auto& Field : Item.Describe().orderedChildren())
    {
        const auto Value = Item.Read(*Field);
        if (Field->id == "presentationKind") { PresentationKind = Identifier(Value); }
        else if (Field->id == "equipmentSlotIdentifier")
        {
            FallbackIconIdentifier = FName(*Identifier(Value));
        }
        else if (Field->id == "brandIdentifier") { BrandId = Identifier(Value); }
        else if (Field->id == "talentIdentifier") { TalentId = Identifier(Value); }
        else if (Field->id == "offensiveAttributes") { ReadIdentifiers(Value, OffensiveAttributes); }
        else if (Field->id == "defensiveAttributes") { ReadIdentifiers(Value, DefensiveAttributes); }
        else if (Field->id == "utilityAttributes") { ReadIdentifiers(Value, UtilityAttributes); }
        else if (Field->id == "expertiseLevel")
        {
            if (const auto* Number = std::get_if<std::int64_t>(&Value.data); Number && *Number >= 0)
            {
                ExpertiseLevel = *Number;
            }
        }
    }
    for (const char* Kind : {"primary", "modifiers"})
    {
        const bool bMinor = std::string_view(Kind) == "modifiers";
        if (const auto Card = CIInventoryRowData::Card(Item, Kind))
        {
            for (const auto& Field : Card->Describe().orderedChildren())
            {
                const auto Id = Identifier(Field->property("metadata:ciAttributeIdentifier"));
                if (!Id.IsEmpty())
                {
                    AttributeLabels.Add(Id, CIInventoryRowData::DisplayValue(Field->property("label")));
                    if (bMinor)
                    {
                        MinorAttributes.Add(Id);
                    }
                    const auto Meter = Field->property("metadata:ciMeterMillionths");
                    if (const auto* Fill = std::get_if<std::int64_t>(&Meter.data); Fill && *Fill >= 1000000)
                    {
                        MaxedAttributes.AddUnique(Id);
                    }
                }
            }
        }
    }
    if (PresentationKind == TEXT("weapon") || PresentationKind == TEXT("tool") ||
        PresentationKind == TEXT("gear") || PresentationKind == TEXT("gadget") || PresentationKind == TEXT("mod"))
    {
        bShowCount = false;
        bShowTier = bShowTier && PresentationKind != TEXT("gadget");
        for (const auto& Slot : Item.Related("modSlots", 16))
        {
            FString SlotId, ModId;
            for (const auto& Field : Slot.Describe().orderedChildren())
            {
                if (Field->id == "slotIdentifier") { SlotId = Identifier(Slot.Read(*Field)); }
                else if (Field->id == "equippedModIdentifier") { ModId = Identifier(Slot.Read(*Field)); }
            }
            if (!SlotId.IsEmpty())
            {
                ModSlots.Emplace(MoveTemp(SlotId), MoveTemp(ModId));
            }
        }
    }
    else
    {
        PresentationKind.Reset();
    }
    RefreshMarkers();
    InvalidateLayoutAndVolatility();
}

bool UCIEquipmentTile::UsesSplitMarkerFooter() const
{
    return !IsRowPresentation() && (PresentationKind == TEXT("gear") || PresentationKind == TEXT("weapon"));
}

float UCIEquipmentTile::GetMarkerRowHeight() const
{
    const auto& Style = GetEquipmentTheme();
    if (!UsesSplitMarkerFooter())
    {
        return Style.MarkerSize;
    }
    const auto& Theme = GetInventoryTheme();
    const float LargestMarker = FMath::Max3(Theme.ModSquareSize,
        Theme.MajorAttributeCircleSize, Theme.MinorAttributeCircleSize);
    return FMath::Max(Style.MarkerSize, LargestMarker + Style.MaximumMarkerInset);
}

void UCIEquipmentTile::RefreshMarkers()
{
    if (!LeftMarkers || !RightAttributes)
    {
        return;
    }

    LeftMarkers->ClearChildren();
    RightAttributes->ClearChildren();
    const auto& Style = GetEquipmentTheme();
    const bool bSplitFooter = UsesSplitMarkerFooter();
    const float ModSquareSize = bSplitFooter ? GetInventoryTheme().ModSquareSize : Style.GlyphMarkerWidth;
    const float RowHeight = GetMarkerRowHeight();
    const float MaximumBadgeSpace = bSplitFooter ? Style.MaximumMarkerInset : 0.f;
    for (const auto& Slot : ModSlots)
    {
        const bool bFilled = !Slot.Value.IsEmpty();
        const FLinearColor Tint = bFilled ? Style.FilledMod : Style.EmptyMod;
        const auto Square = MakeShared<FSlateRoundedBoxBrush>(
            bFilled ? Tint : FLinearColor::Transparent, 0.f, Tint, 1.f);
        LeftMarkers->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, Style.MarkerGap, 0)
        [
            SNew(SBox).WidthOverride(ModSquareSize).HeightOverride(RowHeight)
            .Padding(FMargin(0.f, 0.f, 0.f, MaximumBadgeSpace))
            .HAlign(HAlign_Center).VAlign(VAlign_Center)
            .ToolTipText(FText::FromString(bFilled ? Slot.Key + TEXT(": ") + Slot.Value : Slot.Key))
            [
                SNew(SBox).WidthOverride(ModSquareSize).HeightOverride(ModSquareSize)
                [
                    SNew(SImage).Image_Lambda([Square]() -> const FSlateBrush* { return &*Square; })
                ]
            ]
        ];
    }
    if (!IsRowPresentation())
    {
        auto& AttributeBox = UsesSplitMarkerFooter() ? *RightAttributes : *LeftMarkers;
        PopulateAttributes(AttributeBox, MaxedAttributes);
    }
}

void UCIEquipmentTile::PopulateAttributes(SHorizontalBox& Box, const TArray<FString>& MaximumAttributes,
    const FString& ExcludedAttribute)
{
    const auto& Theme = GetInventoryTheme();
    const bool bUseTileSizes = UsesSplitMarkerFooter();
    const auto Populate = [&](const TArray<FString>& Attributes, FStringView Type)
    {
        for (const FString& Id : Attributes)
        {
            if (Id != ExcludedAttribute)
            {
                const float Size = bUseTileSizes
                    ? (MinorAttributes.Contains(Id) ? Theme.MinorAttributeCircleSize : Theme.MajorAttributeCircleSize)
                    : 0.f;
                AddAttributeMarker(Box, Id, Type, MaximumAttributes.Contains(Id), Size);
            }
        }
    };
    Populate(OffensiveAttributes, TEXTVIEW("offensive"));
    Populate(DefensiveAttributes, TEXTVIEW("defensive"));
    Populate(UtilityAttributes, TEXTVIEW("utility"));
}

void UCIEquipmentTile::AddAttributeMarker(SHorizontalBox& Box, const FString& Id, FStringView Type,
    bool bMaximum, float Size)
{
    const auto& Style = GetEquipmentTheme();
    const auto Tint = CIInventoryAttributeIcon::Tint(GetInventoryTheme(), Type);
    if (!Tint)
    {
        return;
    }
    const float MaximumBadgeSpace = UsesSplitMarkerFooter() || bMaximum ? Style.MaximumMarkerInset : 0.f;
    const float Diameter = Size > 0.f ? Size : CIInventoryAttributeIcon::Diameter;
    Box.AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, Style.MarkerGap, 0)
    [
        SNew(SBox)
        .WidthOverride(Diameter)
        .HeightOverride(GetMarkerRowHeight())
        .ToolTipText(AttributeLabels.Contains(Id) ? AttributeLabels.FindRef(Id) : FText::FromString(Id))
        [
            SNew(SOverlay)
            + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 0.f, MaximumBadgeSpace))
            [CIInventoryAttributeIcon::Build(*Tint, Diameter)]
            + SOverlay::Slot().VAlign(VAlign_Bottom).HAlign(HAlign_Center)
            [
                SNew(STextBlock).Text(FText::FromString(TEXT("▲")))
                .Font(FCoreStyle::GetDefaultFontStyle("Regular", Style.MaximumMarkerFontSize))
                .ColorAndOpacity(*Tint)
                .Visibility(bMaximum ? EVisibility::HitTestInvisible : EVisibility::Collapsed)
            ]
        ]
    ];
}

TSharedRef<SWidget> UCIEquipmentTile::BuildInventoryContent()
{
    SAssignNew(LeftMarkers, SHorizontalBox).Tag(TEXT("EquipmentTileLeftMarkers"));
    SAssignNew(RightAttributes, SHorizontalBox).Tag(TEXT("EquipmentTileRightAttributes"));
    RefreshMarkers();
    const auto EquipmentVisibility = [this] {
        return PresentationKind.IsEmpty() ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible;
    };
    return SNew(SBox)
        .MinDesiredWidth_Lambda([this] { return (PresentationKind.IsEmpty() || IsRowPresentation()) ? FOptionalSize()
            : FOptionalSize(GetEquipmentTheme().EquipmentSize.X); })
        .MinDesiredHeight_Lambda([this] { return (PresentationKind.IsEmpty() || IsRowPresentation()) ? FOptionalSize()
            : FOptionalSize(GetEquipmentTheme().EquipmentSize.Y); })
    [
        SNew(SOverlay)
        + SOverlay::Slot().HAlign(HAlign_Left)
        [
            SNew(SBox).WidthOverride_Lambda([this] { return FOptionalSize(GetEquipmentTheme().BrandWidth); }).Visibility_Lambda(EquipmentVisibility)
            [
                SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
                [
                    SNew(SImage)
                    .Image_Lambda([this] { return ImageBrush(BrandBrush, GetEquipmentTheme().BrandIcons.FindRef(BrandId)); })
                    .ColorAndOpacity_Lambda([this] { return FSlateColor(GetEquipmentTheme().BrandTint); })
                    .ToolTipText_Lambda([this] { return FText::FromString(BrandId); })
                ]
            ]
        ]
        + SOverlay::Slot()[Super::BuildInventoryContent()]
        + SOverlay::Slot()
        [
            SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("NoBrush"))
            .Padding_Lambda([this] { return FMargin(GetInventoryTheme().Spacing); })
            .Visibility_Lambda(EquipmentVisibility)
            [
                SNew(SOverlay)
                + SOverlay::Slot().VAlign(VAlign_Bottom)
                [
                    SNew(SHorizontalBox)
                    + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Bottom)
                    .Padding(TAttribute<FMargin>::CreateLambda([this] {
                        const auto& Style = GetEquipmentTheme();
                        const float Left = GetMarkerLeftInset() - GetInventoryTheme().Spacing;
                        const float Right = UsesSplitMarkerFooter() ? Style.MarkerGap : Style.BadgeSize;
                        return FMargin(Left, 0.f, Right, 0.f);
                    }))
                    [
                        SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
                        .HAlign(HAlign_Left)[LeftMarkers.ToSharedRef()]
                    ]
                    + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)
                    [
                        BuildExpertise()
                    ]
                    + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)
                    [
                        RightAttributes.ToSharedRef()
                    ]
                ]
                + SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center)
                [
                    IsRowPresentation() ? SNullWidget::NullWidget : BuildTalent()
                ]
            ]
        ]
    ];
}

TSharedRef<SWidget> UCIEquipmentTile::BuildTalent()
{
    return SNew(SBox)
        .WidthOverride_Lambda([this] { return FOptionalSize(GetEquipmentTheme().BadgeSize); })
        .HeightOverride_Lambda([this] { return FOptionalSize(GetEquipmentTheme().BadgeSize); })
        .ToolTipText_Lambda([this] { return FText::FromString(TalentId); })
        .Visibility_Lambda([this] { return TalentId.IsEmpty() ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible; })
        [
            SNew(SOverlay)
            + SOverlay::Slot()[SNew(SImage).Image_Lambda([this] {
                return ImageBrush(TalentBrush, GetEquipmentTheme().TalentIcons.FindRef(TalentId)); })]
            + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
            [
                SNew(STextBlock).Text(FText::FromString(TEXT("★")))
                .Visibility_Lambda([this] { return !TalentId.IsEmpty() && !GetEquipmentTheme().TalentIcons.FindRef(TalentId)
                    ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
            ]
        ];
}

TSharedRef<SWidget> UCIEquipmentTile::BuildExpertise()
{
    return SNew(STextBlock).Text_Lambda([this] { return ExpertiseLevel ? FText::AsNumber(*ExpertiseLevel) : FText::GetEmpty(); })
        .Font_Lambda([this] { return GetInventoryTheme().CountFont; })
        .ToolTipText(NSLOCTEXT("CatalystInventory", "Expertise", "Expertise"));
}

void UCIEquipmentTile::ReleaseSlateResources(bool bReleaseChildren)
{
    LeftMarkers.Reset();
    RightAttributes.Reset();
    Super::ReleaseSlateResources(bReleaseChildren);
}
