#pragma once

#include "CoreMinimal.h"
#include "Actors/ACFCharacter.h"
#include "CIReserveEquipmentComponent.h"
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
class UCISecondReserve : public UCIReserveProbeItem
{
    GENERATED_BODY()
};

UCLASS()
class UCIReserveProbeEquipment : public UCIReserveEquipmentComponent
{
    GENERATED_BODY()
public:
    UCIReserveProbeEquipment();
    void MeasureStockCollapse() { UACFInventoryComponent::CollapseItemsOfClass_Implementation(UCIReserveProbeItem::StaticClass()); }
    void RestoreEquipment() { OnComponentLoaded(); }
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
