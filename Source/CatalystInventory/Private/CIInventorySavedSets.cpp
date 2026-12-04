#include "CIInventorySavedSets.h"

namespace
{
constexpr uint16 CreateOperation = 104;
constexpr uint16 EquipOperation = 105;
constexpr uint16 OverwriteOperation = 106;
constexpr uint16 DeleteOperation = 107;
constexpr uint16 RenameOperation = 108;
}

FCIInventorySavedSets::FCIInventorySavedSets(FSubmit InSubmit)
    : Submit(MakeShared<FSubmit>(MoveTemp(InSubmit)))
{
}

bool FCIInventorySavedSets::Create(ECISavedSetKind Kind) const
{
    const uint8 Body = Kind == ECISavedSetKind::Outfit ? 1 : 0;
    return (*Submit)(CreateOperation, MakeArrayView(&Body, 1));
}

TOptional<FCIInventorySavedSetHandle> FCIInventorySavedSets::FromIdentifier(const FString& Identifier) const
{
    FGuid Id;
    if (!FGuid::ParseExact(Identifier, EGuidFormats::DigitsWithHyphens, Id) || !Id.IsValid())
    {
        return {};
    }
    return FCIInventorySavedSetHandle(Id, Submit);
}

FCIInventorySavedSetHandle::FCIInventorySavedSetHandle(FGuid InIdentifier, TSharedRef<FCIInventorySavedSets::FSubmit> InSubmit)
    : Identifier(InIdentifier), Submit(MoveTemp(InSubmit))
{
}

bool FCIInventorySavedSetHandle::Equip() const
{
    return SubmitChange(EquipOperation);
}

bool FCIInventorySavedSetHandle::Overwrite() const
{
    return SubmitChange(OverwriteOperation);
}

bool FCIInventorySavedSetHandle::Rename(const FString& Name) const
{
    const FString Trimmed = Name.TrimStartAndEnd();
    if (Trimmed.IsEmpty() || Trimmed.Len() > 48 || Trimmed.Contains(TEXT("\r")) || Trimmed.Contains(TEXT("\n")))
    {
        return false;
    }
    return SubmitChange(RenameOperation, Trimmed);
}

bool FCIInventorySavedSetHandle::Delete() const
{
    return SubmitChange(DeleteOperation);
}

bool FCIInventorySavedSetHandle::SubmitChange(uint16 Operation, const FString& Name) const
{
    const FString Text = Identifier.ToString(EGuidFormats::DigitsWithHyphensLower) + Name;
    const FTCHARToUTF8 Bytes(*Text, Text.Len());
    return (*Submit)(Operation, MakeArrayView(reinterpret_cast<const uint8*>(Bytes.Get()), Bytes.Length()));
}
