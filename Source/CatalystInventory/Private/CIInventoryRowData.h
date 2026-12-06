#pragma once

#include "CIInventoryTile.h"
#include "CIInventoryNumber.h"

namespace CIInventoryRowData
{
inline FText DisplayValue(const magritte::Value& Value)
{
    if (const auto* Text = std::get_if<std::string>(&Value.data))
    {
        return FText::FromString(UTF8_TO_TCHAR(Text->c_str()));
    }
    if (const auto* Number = std::get_if<std::int64_t>(&Value.data))
    {
        return FText::AsNumber(*Number);
    }
    if (const auto* Number = std::get_if<double>(&Value.data))
    {
        return CIInventoryNumber::Format(*Number, {.MaximumDecimals = 3});
    }
    return FText::GetEmpty();
}

inline TOptional<double> Number(const magritte::Value& Value)
{
    if (const auto* Integer = std::get_if<std::int64_t>(&Value.data))
    {
        return double(*Integer);
    }
    if (const auto* Real = std::get_if<double>(&Value.data); Real && FMath::IsFinite(*Real))
    {
        return *Real;
    }
    if (const auto* Text = std::get_if<std::string>(&Value.data))
    {
        double Parsed;
        if (LexTryParseString(Parsed, UTF8_TO_TCHAR(Text->c_str())) && FMath::IsFinite(Parsed))
        {
            return Parsed;
        }
    }
    return {};
}

inline FText FormatCompactNumber(double Value)
{
    return CIInventoryNumber::Format(Value, {.CompactDecimals = 0});
}

inline FText LegacyNumberLabel(const magritte::Value& Data)
{
    const auto* Source = std::get_if<std::string>(&Data.data);
    if (!Source)
    {
        return DisplayValue(Data);
    }

    FString Text(UTF8_TO_TCHAR(Source->c_str()));
    for (int32 Index = 1; Index < Text.Len(); ++Index)
    {
        if (Text[Index] == TEXT('K') && FChar::IsDigit(Text[Index - 1])
            && (Index + 1 == Text.Len() || FChar::IsWhitespace(Text[Index + 1]) || Text[Index + 1] == TEXT('/')))
        {
            Text[Index] = TEXT('k');
        }

        if (Text[Index] != TEXT('%') || !FChar::IsDigit(Text[Index - 1]))
        {
            continue;
        }

        // Legacy gateways send percentages as invariant text, including mode-specific labels.
        int32 Start = Index - 1;
        while (Start > 0 && (FChar::IsDigit(Text[Start - 1]) || Text[Start - 1] == TEXT('.')))
        {
            --Start;
        }
        if (Start > 0 && (Text[Start - 1] == TEXT('+') || Text[Start - 1] == TEXT('-')))
        {
            --Start;
        }

        const FString Token = Text.Mid(Start, Index - Start);
        double Percentage;
        if (LexTryParseString(Percentage, *Token) && FMath::IsFinite(Percentage))
        {
            const FString Label = CIInventoryNumber::Format(Percentage / 100.0,
                {.bAlwaysSign = Token[0] == TEXT('+'), .bPercent = true}).ToString();
            Text = Text.Left(Start) + Label + Text.Mid(Index + 1);
            Index = Start + Label.Len() - 1;
        }
    }
    return FText::FromString(MoveTemp(Text));
}

inline FText FormatArmour(const magritte::Value& Data)
{
    const auto Value = Number(Data);
    const auto* Text = std::get_if<std::string>(&Data.data);
    return Value
        ? CIInventoryNumber::Format(*Value, {.bAlwaysSign = Text && Text->starts_with('+'), .CompactDecimals = 0})
        : LegacyNumberLabel(Data);
}

inline TOptional<double> NumberLabelMagnitude(const magritte::Description& Field)
{
    const auto Metadata = Field.property("metadata:ciNumberLabels");
    const auto* Labels = std::get_if<magritte::Value::Array>(&Metadata.data);
    if (Labels && Labels->size() == 1)
    {
        const auto* Label = std::get_if<magritte::Value::Array>(&Labels->front().data);
        if (Label && Label->size() == 5)
        {
            return Number((*Label)[0]);
        }
    }
    return {};
}

inline FText FormatNumberLabel(const magritte::Description& Field, const magritte::Value& Data)
{
    const auto Metadata = Field.property("metadata:ciNumberLabels");
    const auto* Labels = std::get_if<magritte::Value::Array>(&Metadata.data);
    if (!Labels || Labels->empty())
    {
        return LegacyNumberLabel(Data);
    }

    TArray<FText> Texts;
    for (const auto& Entry : *Labels)
    {
        // Wire order is magnitude, style, suffix, prefix, and whether bonuses show a sign.
        const auto* Label = std::get_if<magritte::Value::Array>(&Entry.data);
        if (!Label || Label->size() != 5)
        {
            return LegacyNumberLabel(Data);
        }

        const auto Magnitude = Number((*Label)[0]);
        const auto* Style = std::get_if<std::string>(&(*Label)[1].data);
        const auto* Signed = std::get_if<bool>(&(*Label)[4].data);
        if (!Magnitude || !Style || !Signed || (*Style != "points" && *Style != "percent" && *Style != "compact"))
        {
            return LegacyNumberLabel(Data);
        }

        const int32 Decimals = *Style == "points" && *Magnitude != FMath::TruncToDouble(*Magnitude) ? 2 : 0;
        const auto NumberText = CIInventoryNumber::Format(*Magnitude, {
            .MinimumDecimals = Decimals, .MaximumDecimals = Decimals,
            .bAlwaysSign = *Signed && *Magnitude > 0.0, .bPercent = *Style == "percent",
            .CompactDecimals = *Style == "compact" ? 1 : INDEX_NONE});
        Texts.Add(FText::Format(NSLOCTEXT("CatalystInventory", "NumericValueWithUnits", "{0}{1}{2}"),
            DisplayValue((*Label)[3]), NumberText, DisplayValue((*Label)[2])));
    }
    return FText::Join(NSLOCTEXT("CatalystInventory", "NumericValueSeparator", " / "), Texts);
}

inline double DamagePerSecond(double Damage, double RoundsPerMinute)
{
    return Damage * RoundsPerMinute / 60.0;
}

inline FText NormalizeLabel(const FText& Label)
{
    const FString Name = Label.ToString();
    // Older profiles still send these labels for the same stat.
    if (Name == TEXT("Utility Tier") || Name == TEXT("Current tier"))
    {
        return NSLOCTEXT("CatalystInventory", "UtilityLabel", "Utility");
    }
    return Label;
}

inline magritte::Value ReadValue(const FCFMagritteBinding& Item, std::string_view Id)
{
    for (const auto& Field : Item.Describe().orderedChildren())
    {
        if (Field->id == Id)
        {
            return Item.Read(*Field);
        }
    }
    return {};
}

inline FText Read(const FCFMagritteBinding& Item, std::string_view Id)
{
    return DisplayValue(ReadValue(Item, Id));
}

inline FText Manufacturer(const FCFMagritteBinding& Item)
{
    const auto Name = Read(Item, "inspectorManufacturer");
    return Name.IsEmpty() ? Read(Item, "brandName") : Name;
}

inline TOptional<FCFMagritteBinding> Card(const FCFMagritteBinding& Item, std::string_view Kind)
{
    if (const auto Inspector = Item.Follow("inspector"))
    {
        for (const auto& Field : Inspector->Describe().orderedChildren())
        {
            const auto Metadata = Field->property("metadata:ciCard");
            const auto* Name = std::get_if<std::string>(&Metadata.data);
            if (Name && *Name == Kind)
            {
                return Inspector->Follow(Field->id);
            }
        }
    }
    return {};
}
}
