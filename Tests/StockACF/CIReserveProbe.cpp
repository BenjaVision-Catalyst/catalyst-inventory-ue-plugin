#include "CIReserveProbe.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/ACFStorageComponent.h"
#include "Items/ACFWorldItem.h"
#include "Engine/World.h"
#include "ItemActors/ACFRangedWeaponActor.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"
#include "Misc/CommandLine.h"
#include "NativeGameplayTags.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_CIProbeMoveset, "Moveset");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_CIReserveSlot, "ItemSlot.Ammo");

ACIReserveProbePawn::ACIReserveProbePawn(const FObjectInitializer& Initializer)
    : Super(Initializer.SetDefaultSubobjectClass<UCIReserveProbeEquipment>(TEXT("Equipment Component")))
{
}

UCIReserveProbeItem::UCIReserveProbeItem()
{
    auto Info = GetItemInfo();
    Info.ItemWeight = 0.f;
    Info.CurrencyValue = 5.f;
    Info.MaxInventoryStack = MAX_uint8;
    Info.ItemSlots.Add(TAG_CIReserveSlot);
    SetItemDescriptor(Info);
}

UCIReserveProbeConsumer::UCIReserveProbeConsumer()
{
    ConfigureDefaults();
}

void UCIReserveProbeConsumer::ConfigureDefaults()
{
    AmmoSlot = TAG_CIReserveSlot;
    AllowedProjectiles.AddUnique(UCIReserveProbeItem::StaticClass());
    bConsumeAmmo = true;
    bUseMagazine = true;
    AmmoMagazine = 100;
}

UCIReserveProbeEquipment::UCIReserveProbeEquipment()
{
    ReserveTypes.Add(UCIReserveProbeItem::StaticClass());
    ReserveTypes.Add(UCISecondReserve::StaticClass());
}

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_CIPrimary, "ItemSlot.Test.Primary");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_CISecondary, "ItemSlot.Test.Secondary");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_CIProbeType, "Item.Test.SharedReserve");

UCIProbePrimary::UCIProbePrimary()
{
    WeaponType = TAG_CIProbeType;
    ItemInfo.ItemSlots = {TAG_CIPrimary};
    ItemInfo.MaxInventoryStack = 1;
    ItemInfo.ItemWeight = 0.f;
}

UCIProbeSecondary::UCIProbeSecondary()
{
    ItemInfo.ItemSlots = {TAG_CISecondary};
}

TSubclassOf<AACFItemActor> UCIProbePrimary::GetItemActorClass_Implementation() const
{
    return LoadClass<AACFRangedWeaponActor>(nullptr, TEXT("/Game/BP_CISharedReserve.BP_CISharedReserve_C"));
}

UCIReserveProbeEquipment* FCIProbePair::Configure(ACIReserveProbePawn* Pawn, int32 Limit)
{
    if (!Pawn) return nullptr;
    auto* Equipment = Cast<UCIReserveProbeEquipment>(Pawn->GetEquipmentComponent());
    if (!Equipment) return nullptr;
    Equipment->SetMaxInventorySlots(3);
    Equipment->SetAvailableEquipmentSlot({TAG_CIReserveSlot, TAG_CIPrimary, TAG_CISecondary});
    Equipment->SetAllowedWeaponTypes({TAG_CIProbeType});
    Equipment->CapacityFor.BindLambda([Limit](TSubclassOf<UACFItem> Type)
    {
        return Type == UCIReserveProbeItem::StaticClass() ? Limit : 0;
    });
    return Equipment;
}

bool FCIProbePair::Equip(UCIReserveProbeEquipment& Equipment)
{
    if (Equipment.GrantReserve(UCIReserveProbeItem::StaticClass(), 2000, true) != 2000) return false;
    Equipment.AddItemToInventoryByClass(UCIProbePrimary::StaticClass(), 1, true);
    Equipment.AddItemToInventoryByClass(UCIProbeSecondary::StaticClass(), 1, true);
    return Equipment.GetInventory().Num() == 3;
}

bool FCIProbePair::Read(UCIReserveProbeEquipment& Equipment)
{
    FEquippedItem Left, Right;
    if (Equipment.GetInventory().Num() != 3
        || !Equipment.GetEquippedItemSlot(TAG_CIPrimary, Left)
        || !Equipment.GetEquippedItemSlot(TAG_CISecondary, Right)) return false;
    auto* Primary = Cast<AACFRangedWeaponActor>(Left.ItemActor);
    auto* Secondary = Cast<AACFRangedWeaponActor>(Right.ItemActor);
    if (!Primary || !Secondary || Primary == Secondary) return false;
    A = Primary->GetShootingComponent();
    B = Secondary->GetShootingComponent();
    FInventoryItem X, Y;
    if (!A || !B || A == B || !A->TryGetAmmoInventorySlot(X) || !B->TryGetAmmoInventorySlot(Y)
        || X.GetItemGuid() != Y.GetItemGuid() || X.ItemClass != UCIReserveProbeItem::StaticClass()) return false;
    Reserve = X.GetItemGuid();
    First = Left.ItemGuid;
    Second = Right.ItemGuid;
    Count = X.Count;
    return Reserve.IsValid() && First.IsValid() && Second.IsValid() && First != Second;
}

bool FCIProbePair::Save(UCIReserveProbeEquipment& Equipment, TArray<uint8>& Bytes)
{
    FMemoryWriter Writer(Bytes);
    FObjectAndNameAsStringProxyArchive Archive(Writer, false);
    Archive.ArIsSaveGame = true;
    Equipment.Serialize(Archive);
    return !Archive.IsError() && !Bytes.IsEmpty();
}

bool FCIProbePair::Load(UCIReserveProbeEquipment& Equipment, TArray<uint8>& Bytes)
{
    FMemoryReader Reader(Bytes);
    FObjectAndNameAsStringProxyArchive Archive(Reader, false);
    Archive.ArIsSaveGame = true;
    Equipment.Serialize(Archive);
    if (Archive.IsError() || !Reader.AtEnd()) return false;
    Equipment.RestoreEquipment();
    return true;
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
    CI_RESERVE_CHECK(Inventory->ReserveSpace(Type) == 1 && Inventory->AddToReserve(FGuid::NewGuid(), 1) == 0);
    CI_RESERVE_CHECK(Inventory->AddToReserve(Id, 10) == 1 && Inventory->ReserveSpace(Type) == 0);
    Consumer->RemoveAmmo();
    Consumer->Reload();
    CI_RESERVE_CHECK(Check(1599, 100));
    auto* Bag = World.SpawnActor<AACFWorldItem>();
    CI_RESERVE_CHECK(Bag);
    Bag->DispatchBeginPlay();
    auto* Source = Bag->FindComponentByClass<UACFStorageComponent>();
    CI_RESERVE_CHECK(Source);
    CI_RESERVE_CHECK(Inventory->ReserveSpace(Type) == 1 && !Source->CanPawnGatherItems(Pawn, FBaseItem(Type, 1)));
    Bag->AddItem(FBaseItem(Type, 101));
    const auto Stale = Bag->GetItems();
    Inventory->MoveItemsFromInventory(Stale, Source);
    CI_RESERVE_CHECK(Check(1600, 100) && Source->GetTotalCountOfItemsByClass(Type) == 100);
    ApplyGear(Boosted);
    Inventory->MoveItemsFromInventory(Stale, Source);
    CI_RESERVE_CHECK(Check(1600, 100) && Source->GetTotalCountOfItemsByClass(Type) == 100);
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
    auto Spawn = [&World](double Z) {
        return World.SpawnActor<ACIReserveProbePawn>(FVector(0, 0, Z), FRotator::ZeroRotator);
    };
    auto* Original = Spawn(20000);
    auto* Equipment = FCIProbePair::Configure(Original, Boosted);
    CI_RESERVE_CHECK(Equipment && FCIProbePair::Equip(*Equipment));
    FCIProbePair Pair;
    CI_RESERVE_CHECK(Pair.Read(*Equipment) && Pair.Count == 2000);
    CI_RESERVE_CHECK(Pair.A->GetCurrentAmmoInMagazine() == 100 && Pair.B->GetCurrentAmmoInMagazine() == 100);
    Pair.A->RemoveAmmo(23);
    CI_RESERVE_CHECK(Pair.B->GetTotalAmmoCount() == 1977);
    Pair.B->RemoveAmmo(17);
    CI_RESERVE_CHECK(Pair.A->GetTotalAmmoCount() == 1960 && Pair.B->GetTotalAmmoCount() == 1960);
    TArray<uint8> Bytes;
    CI_RESERVE_CHECK(FCIProbePair::Save(*Equipment, Bytes));
    Original->Destroy();
    auto* Restored = Spawn(25000);
    auto* Loaded = FCIProbePair::Configure(Restored, Base);
    CI_RESERVE_CHECK(Loaded && FCIProbePair::Load(*Loaded, Bytes));
    FCIProbePair After;
    CI_RESERVE_CHECK(After.Read(*Loaded) && After.Count == 1960 && Loaded->ReserveSpace(Type) == 0);
    CI_RESERVE_CHECK(After.First == Pair.First && After.Second == Pair.Second && After.Reserve == Pair.Reserve);
    UE_LOG(LogTemp, Display, TEXT("CIReserve restored three GUIDs count=%d magazines=%d,%d"),
        After.Count, After.A->GetCurrentAmmoInMagazine(), After.B->GetCurrentAmmoInMagazine());
    After.B->RemoveAmmo();
    After.A->Reload();
    CI_RESERVE_CHECK(After.A->GetTotalAmmoCount() == 1959 && After.B->GetTotalAmmoCount() == 1959);
    Restored->Destroy();

    // Characterise stock entry points that bypass the virtual add. Never run
    // these destructive negative controls on a player inventory.
    auto* Scratch = Spawn(30000);
    auto* Admission = FCIProbePair::Configure(Scratch, Boosted);
    CI_RESERVE_CHECK(Admission);
    const auto Other = UCISecondReserve::StaticClass();
    Admission->CapacityFor.Unbind();
    CI_RESERVE_CHECK(Admission->AdmitItem(FInventoryItem(FBaseItem(Type, 1)), false, true) == 0);
    Admission->CapacityFor.BindLambda([Type, Boosted](TSubclassOf<UACFItem> Item) {
        return Item == Type ? Boosted : 37;
    });
    CI_RESERVE_CHECK(Admission->AdmitItem(FInventoryItem(FBaseItem(Other, 50)), false, true) == 37);
    CI_RESERVE_CHECK(Admission->ReserveSpace(Other) == 0 && Admission->ReserveSpace(Type) == Boosted);
    CI_RESERVE_CHECK(Admission->AdmitItem(FInventoryItem(FBaseItem(Type, 1)), false, false) == 0);
    Admission->AddItemToInventoryByClass(Type, Boosted - 1, false);
    CI_RESERVE_CHECK(Admission->ReserveSpace(Type) == 1);
    CI_RESERVE_CHECK(Admission->AddInventoryItemWithOptions(FInventoryItem(FBaseItem(Type, 7)), false, true) == 1);
    CI_RESERVE_CHECK(Admission->ReserveSpace(Type) == 0 && Admission->GetInventory().Num() == 2);
    const FInventoryItem Forced(FBaseItem(Type, 1));
    CI_RESERVE_CHECK(Admission->AdmitItem(Forced, false, false) == 0);
    CI_RESERVE_CHECK(Admission->AdmitItem(Forced, false, true) == 0);
    Admission->CollapseInventory();
    CI_RESERVE_CHECK(Admission->HasValidReserves() && Admission->GetTotalCountOfItemsByClass(Type) == Boosted);
    CI_RESERVE_CHECK(Admission->GetTotalCountOfItemsByClass(Other) == 37);
    FInventoryItem Small;
    CI_RESERVE_CHECK(Admission->FindFirstItemOfClassInInventory(Other, Small));
    CI_RESERVE_CHECK(Admission->AddToReserve(Small.GetItemGuid(), 1) == 0);
    UACFInventoryComponent* Raw = Admission;
    Raw->RemoveItem(Small, -1);
    Raw->AddItemToInventory(FBaseItem(Other, 1), false);
    Raw->AddInventoryItem(FInventoryItem(FBaseItem(Other, 1)));
    CI_RESERVE_CHECK(Admission->GetTotalCountOfItemsByClass(Other) == 37 && Admission->HasValidReserves());
    CI_RESERVE_CHECK(Raw->AddCountToEntry(Small.GetItemGuid(), 1) == 1);
    CI_RESERVE_CHECK(Admission->GetTotalCountOfItemsByClass(Other) == 38);
    UE_LOG(LogTemp, Display, TEXT("CIReserve guarded=37 raw exact GUID=38 stale transfer refused"));
    const int32 Bypass = Raw->AddInventoryItemWithOptions(FInventoryItem(FBaseItem(Type, 1)), false, false);
    const int32 Before = Admission->GetTotalCountOfItemsByClass(Type);
    const int32 Slots = Admission->GetInventory().Num();
    Admission->CollapseItemsOfClass(Type);
    CI_RESERVE_CHECK(Admission->GetTotalCountOfItemsByClass(Type) == Before);
    Admission->CollapseInventory();
    CI_RESERVE_CHECK(Admission->GetTotalCountOfItemsByClass(Type) == Before && Admission->ReserveSpace(Type) == 0);
    CI_RESERVE_CHECK(!Admission->HasValidReserves());
    Admission->MeasureStockCollapse();
    const int32 Collapsed = Admission->GetTotalCountOfItemsByClass(Type);
    UE_LOG(LogTemp, Display, TEXT("CIReserve no-merge accepted=%d slots=%d total=%d collapsed=%d"),
        Bypass, Slots, Before, Collapsed);
    CI_RESERVE_CHECK(Bypass == 1 && Slots == 3 && Before == Boosted + 1 && Collapsed == 510);
    Scratch->Destroy();
    return true;
}
#undef CI_RESERVE_CHECK
