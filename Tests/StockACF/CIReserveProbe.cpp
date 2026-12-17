#include "CIReserveProbe.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/ACFStorageComponent.h"
#include "Items/ACFWorldItem.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "NativeGameplayTags.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_CIReserveSlot, "ItemSlot.Ammo");

ACIReserveProbePawn::ACIReserveProbePawn(const FObjectInitializer& Initializer)
    : Super(Initializer.SetDefaultSubobjectClass<UCIReserveProbeEquipment>(TEXT("Equipment Component")))
{
}

UCIReserveProbeItem::UCIReserveProbeItem()
{
    auto Info = GetItemInfo();
    Info.ItemWeight = 0.f;
    Info.MaxInventoryStack = MAX_uint8;
    Info.ItemSlots.Add(TAG_CIReserveSlot);
    SetItemDescriptor(Info);
}

UCIReserveProbeConsumer::UCIReserveProbeConsumer()
{
    AmmoSlot = TAG_CIReserveSlot;
    AllowedProjectiles.Add(UCIReserveProbeItem::StaticClass());
    bConsumeAmmo = true;
    bUseMagazine = true;
    AmmoMagazine = 100;
}

int32 UCIReserveProbeEquipment::Internal_AddItem(const FBaseItem& Request, bool bEquip,
    float DropChance, FGameplayTag EquipSlot)
{
    if (Request.ItemClass != UCIReserveProbeItem::StaticClass())
    {
        return Super::Internal_AddItem(Request, bEquip, DropChance, EquipSlot);
    }
    if (!GetOwner() || !GetOwner()->HasAuthority() || Request.Count <= 0 || !CapacityFor.IsBound())
    {
        return 0;
    }

    TArray<FInventoryItem> Entries;
    GetAllItemsOfClassInInventory(Request.ItemClass, Entries);
    if (Entries.Num() > 1) return 0;
    const int32 Limit = CapacityFor.Execute(Request.ItemClass);
    const int32 Existing = Entries.IsEmpty() ? 0 : Entries[0].Count;
    if (Existing < 0 || Limit <= Existing) return 0;
    const int32 Accepted = FMath::Min(Request.Count, Limit - Existing);

    // ACF creates the live item, owns the GUID and equips it. Only this weightless
    // test type uses a Gear limit for further additions to the same native entry.
    int32 Created = 0;
    if (Entries.IsEmpty())
    {
        FBaseItem First(Request);
        First.Count = FMath::Min(Accepted, int32(MAX_uint8));
        Created = Super::Internal_AddItem(First, bEquip, DropChance, EquipSlot);
        if (Created <= 0 || Created == Accepted) return Created;
        GetAllItemsOfClassInInventory(Request.ItemClass, Entries);
        if (Entries.Num() != 1 || Entries[0].Count != Created) return Created;
    }

    auto& Entry = Entries[0];
    const int32 Added = Accepted - Created;
    Entry.Count += Added;
    GetInventoryList().ChangeEntry(Entry);
    HandleItemAdded(Entry, Added, bEquip && !Entry.bIsEquipped, EquipSlot);
    OnInventoryChanged.Broadcast();
    OnItemAdded.Broadcast(FBaseItem(Request.ItemClass, Added));
    return Accepted;
}

#define CI_RESERVE_CHECK(Condition) if (!(Condition)) { UE_LOG(LogTemp, Error, TEXT("CIReserve failed: %s"), TEXT(#Condition)); return false; }

bool CIProbeReserve(UWorld& World)
{
    int32 Base = 1600, Boosted = 2000;
    FParse::Value(FCommandLine::Get(), TEXT("CIBaseCapacity="), Base);
    FParse::Value(FCommandLine::Get(), TEXT("CIGearCapacity="), Boosted);
    CI_RESERVE_CHECK(Base == 1600 && Boosted == 2000);
    auto* Pawn = World.SpawnActor<ACIReserveProbePawn>(FVector(0, 0, 15000), FRotator::ZeroRotator);
    CI_RESERVE_CHECK(Pawn);
    auto* Inventory = Cast<UCIReserveProbeEquipment>(Pawn->GetEquipmentComponent());
    CI_RESERVE_CHECK(Inventory && Pawn->FindComponentByClass<UACFEquipmentComponent>() == Inventory);
    auto* Consumer = NewObject<UCIReserveProbeConsumer>(Pawn);
    Consumer->RegisterComponent();
    Consumer->SetupShootingComponent(Pawn, Pawn->GetMesh());
    Inventory->SetAvailableEquipmentSlot({TAG_CIReserveSlot});
    Inventory->SetMaxInventorySlots(1);
    const auto Type = UCIReserveProbeItem::StaticClass();
    auto ApplyGear = [Inventory, Type](int32 Confirmed)
    {
        Inventory->CapacityFor.BindLambda([Confirmed, Type](TSubclassOf<UACFItem> Item)
        {
            return Item == Type ? Confirmed : 0;
        });
    };
    ApplyGear(Boosted);
    Inventory->AddItemToInventoryByClass(Type, Boosted + 1, true);
    FInventoryItem Entry;
    CI_RESERVE_CHECK(Consumer->TryGetAmmoInventorySlot(Entry));
    const FGuid Id = Entry.GetItemGuid();
    auto Check = [&](int32 Count, int32 Magazine)
    {
        FInventoryItem Live;
        return Inventory->GetInventory().Num() == 1 && Inventory->GetAvailableSlots() == 0
            && Consumer->TryGetAmmoInventorySlot(Live) && Live.GetItemGuid() == Id && Live.Count == Count
            && Consumer->GetTotalEquippedAmmoCount() == Count
            && Consumer->GetTotalAmmoCount() == Count && Consumer->GetCurrentAmmoInMagazine() == Magazine;
    };
    Consumer->Reload(true);
    CI_RESERVE_CHECK(Check(2000, 100));
    UE_LOG(LogTemp, Display, TEXT("CIReserve slots=1 total=2000 magazine=100 stock capacity query=%d"),
        Inventory->NumberOfItemCanTake(Type));
    ApplyGear(Base);
    Inventory->AddItemToInventoryByClass(Type, 1, false);
    CI_RESERVE_CHECK(Check(2000, 100));
    Consumer->RemoveAmmo();
    CI_RESERVE_CHECK(Check(1999, 99));
    Consumer->Reload(true);
    CI_RESERVE_CHECK(Check(1999, 100));
    for (int32 Remaining = 1999; Remaining > 1599; Remaining -= 100)
    {
        Consumer->RemoveAmmo(100);
        CI_RESERVE_CHECK(Check(Remaining - 100, 0));
        Consumer->Reload(true);
        CI_RESERVE_CHECK(Check(Remaining - 100, 100));
    }
    // One space in the reserve, no free slots. Test stock queries separately from transfers.
    const int32 Reported = Inventory->NumberOfItemCanTake(Type);
    const int32 Exact = Inventory->AddCountToEntry(Id, 1);
    UE_LOG(LogTemp, Display, TEXT("CIReserve 1599/1600 capacity query=%d exact add=%d"), Reported, Exact);
    CI_RESERVE_CHECK(Exact == 0 && Check(1599, 100));
    auto* Bag = World.SpawnActor<AACFWorldItem>();
    CI_RESERVE_CHECK(Bag);
    Bag->DispatchBeginPlay();
    auto* Source = Bag->FindComponentByClass<UACFStorageComponent>();
    CI_RESERVE_CHECK(Source);
    Bag->AddItem(FBaseItem(Type, 101));
    Inventory->MoveItemsFromInventory(Bag->GetItems(), Source);
    CI_RESERVE_CHECK(Check(1600, 100) && Source->GetTotalCountOfItemsByClass(Type) == 100);
    ApplyGear(Boosted);
    Inventory->MoveItemsFromInventory(Bag->GetItems(), Source);
    CI_RESERVE_CHECK(Check(1700, 100) && (!IsValid(Bag) || Bag->GetItems().IsEmpty()));
    Inventory->AddItemToInventoryByClass(Type, MAX_int32, false);
    CI_RESERVE_CHECK(Check(2000, 100));
    UE_LOG(LogTemp, Display, TEXT("CIReserve same GUID survived 2000 -> 1999 -> 1599 -> 1600 -> 2000"));
    // Exercise every normal single-unit decrement, including below the descriptor limit.
    for (int32 Remaining = 2000; Remaining > 0; --Remaining)
    {
        Consumer->RemoveAmmo();
        const int32 Left = Remaining - 1;
        if (!Left) break;
        CI_RESERVE_CHECK(Check(Left, Left % 100));
        if (Left % 100 == 0 || Left == 37)
        {
            CI_RESERVE_CHECK(Consumer->NeedsReload() == (Left != 37));
            Consumer->Reload(true);
            CI_RESERVE_CHECK(Check(Left, FMath::Min(Left, 100)));
        }
    }
    CI_RESERVE_CHECK(Inventory->GetInventory().IsEmpty() && Consumer->GetTotalAmmoCount() == 0
        && Consumer->GetCurrentAmmoInMagazine() == 0 && !Consumer->TryGetAmmoInventorySlot(Entry));
    Inventory->CapacityFor.Unbind();
    Pawn->Destroy();
    UE_LOG(LogTemp, Display, TEXT("CIReserve single removals=2000 partial reload=37 depletion=0 passed"));
    return true;
}
#undef CI_RESERVE_CHECK
