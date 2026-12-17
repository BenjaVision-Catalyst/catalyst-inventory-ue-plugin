#pragma once

#include "CoreMinimal.h"
#include "Actors/ACFCharacter.h"
#include "Components/ACFEquipmentComponent.h"
#include "Components/ACFShootingComponent.h"
#include "Items/ACFProjectile.h"
#include "Items/ACFRangedWeapon.h"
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
    int32 ReserveSpace() const;
    int32 AddToReserve(FGuid Target, int32 Requested);
    virtual void CollapseItemsOfClass_Implementation(TSubclassOf<UACFItem> Type) override;
    virtual void CollapseInventory_Implementation() override;
    void MeasureStockCollapse() { Super::CollapseItemsOfClass_Implementation(UCIReserveProbeItem::StaticClass()); }
    void RestoreEquipment() { OnComponentLoaded(); }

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
    void ConfigureDefaults();
};

UCLASS()
class ACIReserveProbePawn : public AACFCharacter
{
    GENERATED_BODY()
public:
    explicit ACIReserveProbePawn(const FObjectInitializer& Initializer);
};

UCLASS()
class UCIProbePrimary : public UACFRangedWeapon
{
    GENERATED_BODY()
public:
    UCIProbePrimary();
    virtual TSubclassOf<AACFItemActor> GetItemActorClass_Implementation() const override;
};

UCLASS()
class UCIProbeSecondary : public UCIProbePrimary
{
    GENERATED_BODY()
public:
    UCIProbeSecondary();
};

struct FCIProbePair
{
    static UCIReserveProbeEquipment* Configure(ACIReserveProbePawn* Pawn, int32 Limit);
    static bool Equip(UCIReserveProbeEquipment& Equipment);
    static bool Save(UCIReserveProbeEquipment& Equipment, TArray<uint8>& Bytes);
    static bool Load(UCIReserveProbeEquipment& Equipment, TArray<uint8>& Bytes);

    bool Read(UCIReserveProbeEquipment& Equipment);
    FGuid Reserve, First, Second;
    int32 Count = 0;
    UACFShootingComponent* A = nullptr;
    UACFShootingComponent* B = nullptr;
};

bool CIProbeReserve(UWorld& World);
