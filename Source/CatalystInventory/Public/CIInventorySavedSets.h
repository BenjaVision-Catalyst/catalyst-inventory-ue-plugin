#pragma once

#include "CoreMinimal.h"

enum class ECISavedSetKind : uint8 { Gear, Outfit };
class FCIInventorySavedSetHandle;

/** Saved loadouts scoped to one signed-in Inventory session. */
class CATALYSTINVENTORY_API FCIInventorySavedSets
{
public:
    using FSubmit = TFunction<bool(uint16, TConstArrayView<uint8>)>;

    explicit FCIInventorySavedSets(FSubmit InSubmit);

    /** A true result means the operation was submitted. The committed profile publishes the result. */
    bool Create(ECISavedSetKind Kind) const;
    TOptional<FCIInventorySavedSetHandle> FromIdentifier(const FString& Identifier) const;

private:
    TSharedRef<FSubmit> Submit;
};

/** A reference to an owned saved loadout. Mutations resolve against its original session. */
class CATALYSTINVENTORY_API FCIInventorySavedSetHandle
{
public:
    bool Equip() const;
    bool Overwrite() const;
    bool Rename(const FString& Name) const;
    bool Delete() const;

private:
    friend class FCIInventorySavedSets;

    FCIInventorySavedSetHandle(FGuid InIdentifier, TSharedRef<FCIInventorySavedSets::FSubmit> InSubmit);
    bool SubmitChange(uint16 Operation, const FString& Name = {}) const;

    FGuid Identifier;
    TSharedRef<FCIInventorySavedSets::FSubmit> Submit;
};
