#pragma once

#include "CoreMinimal.h"
#include "Actors/ACFCharacter.h"
#include "Components/ACFEquipmentComponent.h"
#include "Components/ACFShootingComponent.h"
#include "Items/ACFProjectile.h"
#include "CIReserveProbe.generated.h"

// Isolated qualification classes only. No changes to the gameplay plugin.
UCLASS()
class UCIReserveProbeItem : public UACFProjectile
{
    GENERATED_BODY()
public:
    UCIReserveProbeItem();
};

UCLASS()
class UCIReserveProbeEquipment : public UACFEquipmentComponent
{
    GENERATED_BODY()
public:
    // The fixture supplies the result of the Gear stat rule, never a local formula.
    TDelegate<int32(TSubclassOf<UACFItem>)> CapacityFor;

protected:
    virtual int32 Internal_AddItem(const FBaseItem& Request, bool bEquip, float DropChance,
        FGameplayTag EquipSlot) override;
};

UCLASS()
class UCIReserveProbeConsumer : public UACFShootingComponent
{
    GENERATED_BODY()
public:
    UCIReserveProbeConsumer();
};

UCLASS()
class ACIReserveProbePawn : public AACFCharacter
{
    GENERATED_BODY()
public:
    explicit ACIReserveProbePawn(const FObjectInitializer& Initializer);
};

bool CIProbeReserve(UWorld& World);
