#include "CIQuantityProbe.h"

#include "CILargeQuantityFragment.h"
#include "Actors/ACFCharacter.h"
#include "Components/ACFEquipmentComponent.h"
#include "Components/ACFStorageComponent.h"
#include "Engine/World.h"
#include "Items/ACFWorldItem.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"

UCIProofBalance::UCIProofBalance()
{
    auto Info = GetItemInfo();
    Info.ItemWeight = 0.f;
    Info.MaxInventoryStack = 1;
    SetItemDescriptor(Info);
    Fragments.Add(CreateDefaultSubobject<UCILargeQuantityFragment>(TEXT("Balance")));
}

UCIProofReserve::UCIProofReserve()
{
    auto Info = GetItemInfo();
    Info.ItemWeight = 0.f;
    Info.MaxInventoryStack = 1;
    SetItemDescriptor(Info);
    auto* Reserve = CreateDefaultSubobject<UCILargeQuantityFragment>(TEXT("Reserve"));
    Reserve->Capacity = 2000;
    Fragments.Add(Reserve);
}

UCIProofConsumable::UCIProofConsumable()
{
    auto Info = GetItemInfo();
    Info.ItemWeight = 0.f;
    Info.MaxInventoryStack = 100;
    SetItemDescriptor(Info);
}

namespace
{
    UACFStorageComponent* Container(UWorld& World)
    {
        auto* Actor = World.SpawnActor<AActor>();
        auto* Inventory = NewObject<UACFStorageComponent>(Actor);
        Inventory->RegisterComponent();
        Actor->DispatchBeginPlay();
        return Inventory;
    }

    int64 Units(UACFInventoryComponent& Inventory, FGuid Guid)
    {
        FInventoryItem Entry;
        if (!Inventory.GetItemByGuid(Guid, Entry) || Entry.Count != 1 || !Entry.Item) return -1;
        auto* Value = Cast<UCILargeQuantityFragment>(
            Entry.Item->GetFragmentByClass(UCILargeQuantityFragment::StaticClass()));
        return Value ? Value->GetQuantity() : -1;
    }
}

#define CI_VERIFY(Condition) if (!(Condition)) { UE_LOG(LogTemp, Error, TEXT("CIProof failed: %s"), TEXT(#Condition)); return false; }

bool CIProbeQuantities(UWorld& World)
{
    using FStack = UCILargeQuantityFragment;
    auto* Character = World.SpawnActor<AACFCharacter>(FVector(0, 0, 10000), FRotator::ZeroRotator);
    CI_VERIFY(Character);
    auto* Inventory = Character->GetEquipmentComponent();
    CI_VERIFY(Inventory);
    Inventory->SetMaxInventorySlots(2);
    constexpr int64 Amount = 500000259;
    const auto Type = UCIProofBalance::StaticClass();
    const FGuid Id = FStack::AddStack(*Inventory, Type, Amount);
    CI_VERIFY(Id.IsValid() && Units(*Inventory, Id) == Amount);
    CI_VERIFY(!FStack::Split(*Inventory, Id, Amount - 1, 1).IsValid());
    CI_VERIFY(!FStack::Split(*Inventory, Id, Amount, 0).IsValid());
    const auto Other = FStack::Split(*Inventory, Id, Amount, 259);
    CI_VERIFY(Units(*Inventory, Other) == 259 && Units(*Inventory, Id) == Amount - 259);
    CI_VERIFY(!FStack::Split(*Inventory, Other, 259, 1).IsValid() && Units(*Inventory, Other) == 259);
    CI_VERIFY(FStack::Combine(*Inventory, Other, 259, Id, Amount - 259, 4));
    CI_VERIFY(Units(*Inventory, Other) == 255 && Units(*Inventory, Id) == Amount - 255);
    CI_VERIFY(FStack::Combine(*Inventory, Other, 255, Id, Amount - 255, 255));
    CI_VERIFY(Inventory->GetRegisteredFragments().Num() == 1);
    CI_VERIFY(Inventory->GetInventory().Num() == 1 && Units(*Inventory, Id) == Amount);

    auto* Bag = World.SpawnActor<AACFWorldItem>();
    Bag->DispatchBeginPlay();
    auto* Storage = Bag->FindComponentByClass<UACFStorageComponent>();
    Storage->MoveItemsFromInventory(Inventory->GetInventory(), Inventory);
    CI_VERIFY(Bag->GetItems().Num() == 1 && Units(*Storage, Id) == Amount && Inventory->GetInventory().IsEmpty());
    CI_VERIFY(Storage->GetRegisteredFragments().Num() == 1 && Inventory->GetRegisteredFragments().IsEmpty());
    Inventory->SetMaxInventorySlots(0);
    Inventory->MoveItemsFromInventory(Bag->GetItems(), Storage);
    CI_VERIFY(Units(*Storage, Id) == Amount && Inventory->GetInventory().IsEmpty());
    Inventory->SetMaxInventorySlots(2);
    Inventory->MoveItemsFromInventory(Bag->GetItems(), Storage);
    CI_VERIFY(Units(*Inventory, Id) == Amount && (!IsValid(Bag) || Bag->GetItems().IsEmpty()));
    CI_VERIFY(Inventory->GetRegisteredFragments().Num() == 1);
    UE_LOG(LogTemp, Display, TEXT("CIProof split/combine and pickup passed"));

    TArray<uint8> Bytes;
    {
        FMemoryWriter Writer(Bytes);
        FObjectAndNameAsStringProxyArchive Save(Writer, false);
        Save.ArIsSaveGame = true;
        Inventory->Serialize(Save);
        CI_VERIFY(!Save.IsError());
    }
    auto* Restored = Container(World);
    FMemoryReader Reader(Bytes);
    FObjectAndNameAsStringProxyArchive Load(Reader, false);
    Load.ArIsSaveGame = true;
    Restored->Serialize(Load);
    CI_VERIFY(!Load.IsError() && Reader.AtEnd() && Units(*Restored, Id) == Amount);
    UE_LOG(LogTemp, Display, TEXT("CIProof SaveGame passed, registered fragments after load=%d"),
        Restored->GetRegisteredFragments().Num());
    CI_VERIFY(FStack::RegisterLoadedQuantities(*Restored));
    CI_VERIFY(FStack::RegisterLoadedQuantities(*Restored));
    CI_VERIFY(Restored->GetRegisteredFragments().Num() == 1);
    CI_VERIFY(Units(*Restored, Id) == Amount);
    UE_LOG(LogTemp, Display, TEXT("CIProof post-load registration passed"));
    const auto Full = FStack::AddStack(*Inventory, Type, MAX_int64);
    CI_VERIFY(Units(*Inventory, Full) == MAX_int64);
    CI_VERIFY(!FStack::Combine(*Inventory, Id, Amount, Full, MAX_int64, 1));
    CI_VERIFY(Units(*Inventory, Id) == Amount && Units(*Inventory, Full) == MAX_int64);

    // Verify the stock consumer boundary without overriding native count or equip behaviour.
    Inventory->SetMaxInventorySlots(3);
    auto* Reserve = UCIProofReserve::StaticClass();
    CI_VERIFY(!FStack::AddStack(*Inventory, Reserve, 2001).IsValid());
    const FGuid ReserveId = FStack::AddStack(*Inventory, Reserve, 2000);
    CI_VERIFY(Units(*Inventory, ReserveId) == 2000 && Inventory->GetAvailableSlots() == 0);
    CI_VERIFY(Inventory->GetTotalCountOfItemsByClass(Reserve) == 1);
    UE_LOG(LogTemp, Display, TEXT("CIProof one reserve entry: fragment=2000 native total=1"));

    auto* Supplies = Container(World);
    CI_VERIFY(!FStack::AddStack(*Supplies, UCIProofConsumable::StaticClass(), 2000).IsValid());
    Supplies->SetMaxInventorySlots(20);
    auto* Consumable = UCIProofConsumable::StaticClass();
    Supplies->AddItemToInventoryByClass(Consumable, 2000, false);
    CI_VERIFY(Supplies->GetInventory().Num() == 20 && Supplies->GetTotalCountOfItemsByClass(Consumable) == 2000);
    for (const auto& Entry : Supplies->GetInventory())
    {
        CI_VERIFY(Entry.Count == 100);
    }
    const auto Entries = Supplies->GetInventory();
    Supplies->RemoveItem(Entries[0], 100);
    Supplies->RemoveItem(Entries[1], 1);
    CI_VERIFY(Supplies->GetTotalCountOfItemsByClass(Consumable) == 1899);
    UE_LOG(LogTemp, Display, TEXT("CIProof native consumable 20 x 100 and removal passed"));
    return true;
}
#undef CI_VERIFY
