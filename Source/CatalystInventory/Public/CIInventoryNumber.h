#pragma once

#include "Internationalization/Text.h"
#include "Math/UnrealMathUtility.h"

namespace CIInventoryNumber
{

struct FFormat
{
    int32 MinimumDecimals = 0;
    int32 MaximumDecimals = 0;
    bool bAlwaysSign = false;
    bool bPercent = false;
    int32 CompactDecimals = INDEX_NONE;
};

/** Format a display value without changing the underlying stat or item quantity. */
inline FText Format(double Value, const FFormat& Style = {})
{
    const bool bCompact = Style.CompactDecimals != INDEX_NONE && FMath::Abs(Value) >= 1000.0;
    FNumberFormattingOptions Options;
    Options.SetRoundingMode(ERoundingMode::HalfFromZero);
    Options.SetAlwaysSign(Style.bAlwaysSign);

    if (Style.bPercent)
    {
        Options.SetMinimumFractionalDigits(0);
        Options.SetMaximumFractionalDigits(1);
        return FText::AsPercent(Value, &Options);
    }

    Options.SetMinimumFractionalDigits(bCompact ? Style.CompactDecimals : Style.MinimumDecimals);
    Options.SetMaximumFractionalDigits(bCompact ? Style.CompactDecimals : Style.MaximumDecimals);
    const FText Number = FText::AsNumber(bCompact ? Value / 1000.0 : Value, &Options);
    return bCompact
        ? FText::Format(NSLOCTEXT("CatalystInventory", "ThousandsLowercase", "{0}k"), Number)
        : Number;
}

}
