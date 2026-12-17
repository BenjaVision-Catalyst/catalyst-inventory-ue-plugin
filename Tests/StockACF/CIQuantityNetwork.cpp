#include "CIQuantityNetwork.h"
#include "CIQuantityProbe.h"
#include "CIItemsManagerComponent.h"
#include "CIReserveProbe.h"
#include "CILargeQuantityFragment.h"
#include "Components/ACFStorageComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"

namespace
{
    constexpr int64 Initial = 500000259;
    using FQuantity = UCILargeQuantityFragment;

    int64 Amount(const FInventoryItem& Item)
    {
        if (!Item.Item || Item.Count != 1) return -1;
        auto* Value = Cast<FQuantity>(Item.Item->GetFragmentByClass(FQuantity::StaticClass()));
        return Value ? Value->GetQuantity() : -1;
    }
}

ACITradeShop::ACITradeShop()
{
    bReplicates = true;
    bAlwaysRelevant = true;
    Station = CreateDefaultSubobject<UCITradeStation>(TEXT("Station"));
}

ACITradeController::ACITradeController()
{
    CreateDefaultSubobject<UCIItemsManagerComponent>(TEXT("Items Manager"));
}

ACIQuantityNetMode::ACIQuantityNetMode()
{
    PlayerControllerClass = ACITradeController::StaticClass();
}

UCITradeMaterial::UCITradeMaterial()
{
    auto Info = GetItemInfo();
    Info.ItemWeight = 0.f;
    Info.MaxInventoryStack = 100;
    Info.bUpgradable = true;
    Info.NextLevelClass = UCIReserveProbeItem::StaticClass();
    Info.UpgradeCurrencyCost = 3.f;
    SetItemDescriptor(Info);
}

#define CI_TRADE_CHECK(Condition) do { if (!(Condition)) { UE_LOG(LogTemp, Error, TEXT("CITrade failed line %d"), __LINE__); return false; } } while (false)
static bool CheckTrade(ACIReserveProbePawn& Pawn, UCIReserveProbeEquipment& Inventory)
{
    auto* Manager = Pawn.GetController()->FindComponentByClass<UCIItemsManagerComponent>();
    auto* Shop = Pawn.GetWorld()->SpawnActor<AActor>();
    CI_TRADE_CHECK(Manager && Shop);
    auto* Station = NewObject<UCITradeStation>(Shop);
    Station->RegisterComponent();
    CI_TRADE_CHECK(Station->GetVendorCurrencyComp() == Station);
    const auto Type = UCIReserveProbeItem::StaticClass();
    const auto Material = UCITradeMaterial::StaticClass();
    Inventory.SetCurrency(100);
    Station->SetCurrency(100);
    Station->AddItemToInventoryByClass(Type, 10, false);
    Inventory.AddItemToInventoryByClass(Material, 8, false);
    CI_TRADE_CHECK(Inventory.GrantReserve(Type, 1998) == 1998);
    FInventoryItem Offer, Stock, Input;
    CI_TRADE_CHECK(Station->FindFirstItemOfClassInInventory(Type, Offer)
        && Inventory.FindFirstItemOfClassInInventory(Type, Stock)
        && Inventory.FindFirstItemOfClassInInventory(Material, Input));
    auto Check = [&](int32 Units, int32 Materials, int32 PlayerMoney, int32 VendorUnits, int32 VendorMoney)
    {
        FInventoryItem Current;
        const bool Ok = Inventory.HasValidReserves() && Inventory.GetItemByGuid(Stock.GetItemGuid(), Current)
            && Current.Count == Units && Inventory.GetTotalCountOfItemsByClass(Material) == Materials
            && Inventory.GetCurrentCurrencyAmount() == PlayerMoney
            && Station->GetTotalCountOfItemsByClass(Type) == VendorUnits
            && Station->GetCurrentCurrencyAmount() == VendorMoney;
        if (!Ok) UE_LOG(LogTemp, Error, TEXT("CITrade balances %d %d %.2f %d %.2f"),
            Inventory.GetTotalCountOfItemsByClass(Type), Inventory.GetTotalCountOfItemsByClass(Material),
            Inventory.GetCurrentCurrencyAmount(), Station->GetTotalCountOfItemsByClass(Type),
            Station->GetCurrentCurrencyAmount());
        return Ok;
    };
    Offer.Count = 2;
    Station->BuyItems(Offer, &Pawn);
    CI_TRADE_CHECK(Check(1998, 8, 100, 10, 100));
    Manager->SetActiveStation(Station);
    Inventory.SetCurrency(9);
    Station->BuyItems(Offer, &Pawn);
    CI_TRADE_CHECK(Check(1998, 8, 9, 10, 100));
    Inventory.SetCurrency(100);
    auto Stale = Offer;
    Stale.ResetGuid();
    Station->BuyItems(Stale, &Pawn);
    CI_TRADE_CHECK(Check(1998, 8, 100, 10, 100));
    Offer.Count = 3;
    Station->BuyItems(Offer, &Pawn);
    CI_TRADE_CHECK(Check(1998, 8, 100, 10, 100));
    Offer.Count = 2;
    Station->BuyItems(Offer, &Pawn);
    CI_TRADE_CHECK(Check(2000, 8, 90, 8, 110));
    Station->SetCurrency(3);
    Station->SellItemsToVendor(Stock, &Pawn, 4);
    CI_TRADE_CHECK(Check(2000, 8, 90, 8, 3));
    Station->SetCurrency(110);
    Station->SetMaxInventorySlots(1);
    Station->AddItemToInventoryByClass(Type, 247, false);
    Station->SellItemsToVendor(Stock, &Pawn, 4);
    CI_TRADE_CHECK(Check(2000, 8, 90, 255, 110));
    Station->RemoveItem(Offer, 247);
    Station->SetMaxInventoryWeight(0);
    Station->SellItemsToVendor(Stock, &Pawn, 4);
    CI_TRADE_CHECK(Check(2000, 8, 90, 8, 110));
    Station->SetMaxInventoryWeight(180);
    Station->SellItemsToVendor(Stock, &Pawn, 4);
    CI_TRADE_CHECK(Check(1996, 8, 94, 12, 106));

    FACFCraftingRecipe Recipe;
    Recipe.OutputItem = FBaseItem(Type, 4);
    Recipe.RequiredItems = {FBaseItem(Material, 3)};
    Recipe.CraftingCost = 7;
    auto* Asset = NewObject<UACFCraftRecipeDataAsset>(Shop);
    Asset->SetCraftingRecipe(Recipe);
    Station->AddRecipe(Asset);
    auto Forged = Recipe;
    Forged.CraftingCost = 0;
    Station->CraftItem(Forged, &Pawn);
    CI_TRADE_CHECK(Check(1996, 8, 94, 12, 106));
    // Full inventory: an existing reserve and a material stack that survives
    // the recipe. Characterize the stock gate independently of insertion.
    Inventory.SetMaxInventorySlots(2);
    CI_TRADE_CHECK(Inventory.GetAvailableSlots() == 0 && Inventory.ReserveSpace(Type) == 4);
    const int32 StockSpace = Inventory.NumberOfItemCanTake(Type);
    CI_TRADE_CHECK(Inventory.HasEnoughItemsOfType(Recipe.RequiredItems)
        && Station->GetPawnCurrency(&Pawn) >= Recipe.CraftingCost * Station->GetVendorPriceMultiplierOnSell());
    CI_TRADE_CHECK(StockSpace == -1741 && !Station->CanPawnCraftItem(Recipe, &Pawn));
    Station->CraftItem(Recipe, &Pawn);
    CI_TRADE_CHECK(Check(1996, 8, 94, 12, 106));
    // Separate control, not a replacement craft. Use the existing ACF grant
    // path then restore the fixture before testing the next slot count.
    CI_TRADE_CHECK(Inventory.GrantReserve(Type, 4) == 4 && Inventory.GetAvailableSlots() == 0);
    CI_TRADE_CHECK(Check(2000, 8, 94, 12, 106));
    CI_TRADE_CHECK(Inventory.SpendReserve(Stock.GetItemGuid(), 2000, 4));
    CI_TRADE_CHECK(Check(1996, 8, 94, 12, 106));
    UE_LOG(LogTemp, Display, TEXT("CITrade zero slots Gear=4 stock=%d craft refused without debit, grant retained GUID"), StockSpace);
    Inventory.SetMaxInventorySlots(3);
    // ACF's own descriptor preflight can reject a valid Gear limit.
    Station->CraftItem(Recipe, &Pawn);
    CI_TRADE_CHECK(Check(1996, 8, 94, 12, 106));
    Inventory.SetMaxInventorySlots(12);
    auto Repeated = Recipe;
    Repeated.RequiredItems.Add(FBaseItem(Material, 6));
    auto* Other = NewObject<UACFCraftRecipeDataAsset>(Shop);
    Other->SetCraftingRecipe(Repeated);
    Station->AddRecipe(Other);
    Station->CraftItem(Repeated, &Pawn);
    CI_TRADE_CHECK(Check(1996, 8, 94, 12, 106));
    Inventory.SetCurrency(6);
    Station->CraftItem(Recipe, &Pawn);
    CI_TRADE_CHECK(Check(1996, 8, 6, 12, 106));
    Inventory.SetCurrency(94);
    Inventory.CapacityFor.BindLambda([](TSubclassOf<UACFItem>) { return 1600; });
    Station->CraftItem(Recipe, &Pawn);
    Station->BuyItems(Offer, &Pawn);
    Station->UpgradeItem(Input, &Pawn);
    CI_TRADE_CHECK(Check(1996, 8, 94, 12, 106));
    Inventory.CapacityFor.BindLambda([](TSubclassOf<UACFItem>) { return 2000; });
    Station->CraftItem(Recipe, &Pawn);
    CI_TRADE_CHECK(Check(2000, 5, 87, 12, 106));
    Station->CraftItem(Recipe, &Pawn);
    Station->UpgradeItem(Input, &Pawn);
    CI_TRADE_CHECK(Check(2000, 5, 87, 12, 106));
    Station->SellItemsToVendor(Stock, &Pawn, 1);
    Station->UpgradeItem(Input, &Pawn);
    CI_TRADE_CHECK(Check(2000, 4, 85, 13, 105));
    Manager->SetActiveStation(nullptr);
    Shop->Destroy();
    UE_LOG(LogTemp, Display, TEXT("CITrade passed buy sell craft upgrade and rejection balances"));
    return true;
}
#undef CI_TRADE_CHECK

void ACIQuantityNetMode::PostLogin(APlayerController* NewPlayer)
{
    Super::PostLogin(NewPlayer);
    if (GetNetMode() != NM_DedicatedServer) return;
    auto* Probe = GetWorld()->SpawnActor<ACIQuantityNetProbe>();
    Probe->SetOwner(NewPlayer);
    Probe->Start(false);
}

void ACIQuantityNetMode::Logout(AController* Exiting)
{
    Super::Logout(Exiting);
    FPlatformMisc::RequestExitWithStatus(false, bPassed ? 0 : 1);
}

void ACIQuantityNetProbe::FinishProbe_Implementation()
{
    UE_LOG(LogTemp, Display, TEXT("CINet owner verified"));
    FPlatformMisc::RequestExitWithStatus(false, 0);
}

ACIQuantityNetProbe::ACIQuantityNetProbe()
{
    bReplicates = true;
    bOnlyRelevantToOwner = true;
    bReplicateUsingRegisteredSubObjectList = true;
    PrimaryActorTick.bCanEverTick = true;
    Storage = CreateDefaultSubobject<UACFStorageComponent>(TEXT("Inventory"));
}

void ACIQuantityNetProbe::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ACIQuantityNetProbe, Subject);
    DOREPLIFETIME(ACIQuantityNetProbe, Shop);
    DOREPLIFETIME(ACIQuantityNetProbe, Original);
    DOREPLIFETIME(ACIQuantityNetProbe, bRestored);
}

void ACIQuantityNetProbe::Start(bool bLoad)
{
    bRestored = bLoad;
    if (!bLoad)
    {
        Original = FQuantity::AddStack(*Storage, UCIProofBalance::StaticClass(), Initial);
    }
    else
    {
        auto* Source = GetWorld()->SpawnActor<ACIQuantityNetProbe>();
        Original = FQuantity::AddStack(*Source->Storage, UCIProofBalance::StaticClass(), Initial);
        TArray<uint8> Bytes;
        FMemoryWriter Writer(Bytes);
        FObjectAndNameAsStringProxyArchive Save(Writer, false);
        Save.ArIsSaveGame = true;
        Source->Storage->Serialize(Save);
        Source->Destroy();
        FMemoryReader Reader(Bytes);
        FObjectAndNameAsStringProxyArchive Load(Reader, false);
        Load.ArIsSaveGame = true;
        Storage->Serialize(Load);
        if (Save.IsError() || Load.IsError() || !FQuantity::RegisterLoadedQuantities(*Storage))
        {
            UE_LOG(LogTemp, Error, TEXT("CINet restore failed"));
            return;
        }
    }
    Started = FPlatformTime::Seconds();
    UE_LOG(LogTemp, Display, TEXT("CINet server restored=%d registered=%d"), bRestored, Storage->GetRegisteredFragments().Num());
}

void ACIQuantityNetProbe::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const double Now = FPlatformTime::Seconds();
    if (HasAuthority())
    {
        if (Started && Now - Started > 20)
        {
            UE_LOG(LogTemp, Error, TEXT("CINet server timeout at %d"), Step);
            FPlatformMisc::RequestExitWithStatus(false, 1);
        }
        return;
    }
    if (GetNetMode() != NM_Client || !Original.IsValid()) return;
    if (!Started) Started = Now;
    if (Step >= 4)
    {
        if ((Step <= 9 && ObserveReserve()) || (Step == 10 && ObserveTrade()))
        {
            Confirm(Step++);
            Started = Now;
        }
        else if (Now - Started > 10)
        {
            UE_LOG(LogTemp, Error, TEXT("CINet reserve timeout step=%d pawn=%s"), Step, *GetNameSafe(Subject));
            FPlatformMisc::RequestExitWithStatus(false, 1);
        }
        return;
    }
    const auto Items = Storage->GetInventory();
    int64 Primary = -1, Split = -1;
    for (const auto& Entry : Items)
    {
        if (Entry.GetItemGuid() == Original) Primary = Amount(Entry);
        else Split = Amount(Entry);
    }
    const int64 ExpectedSplit[] = {0, 259, 255, 0};
    if (Step < 4 && Items.Num() == (ExpectedSplit[Step] ? 2 : 1)
        && Primary == Initial - ExpectedSplit[Step] && (!ExpectedSplit[Step] || Split == ExpectedSplit[Step]))
    {
        UE_LOG(LogTemp, Display, TEXT("CINet client restored=%d step=%d values=%lld,%lld"), bRestored, Step, Primary, Split);
        Confirm(Step++);
        Started = Now;
    }
    else if (Now - Started > 6)
    {
        UE_LOG(LogTemp, Error, TEXT("CINet client restored=%d step=%d entries=%d values=%lld,%lld"), bRestored, Step, Items.Num(), Primary, Split);
        ForEachObjectWithOuter(this, [](UObject* Obj) {
            if (auto* F = Cast<FQuantity>(Obj))
                UE_LOG(LogTemp, Display, TEXT("CINet fragment %s=%lld"), *F->GetPathName(), F->GetQuantity());
        });
        FPlatformMisc::RequestExitWithStatus(false, 1);
    }
}

void ACIQuantityNetProbe::Confirm_Implementation(int32 Stage)
{
    if (Stage != Step) return;
    switch (Step++)
    {
    case 0:
        Second = FQuantity::Split(*Storage, Original, Initial, 259);
        break;
    case 1:
        FQuantity::Combine(*Storage, Second, 259, Original, Initial - 259, 4);
        break;
    case 2:
        FQuantity::Combine(*Storage, Second, 255, Original, Initial - 255, 255);
        break;
    case 3:
        if (!bRestored)
        {
            auto* Next = GetWorld()->SpawnActor<ACIQuantityNetProbe>();
            Next->SetOwner(GetOwner());
            Next->Start(true);
            Destroy();
        }
        else if (!StartReserve())
        {
            UE_LOG(LogTemp, Error, TEXT("CINet could not equip shared reserve"));
            FPlatformMisc::RequestExitWithStatus(false, 1);
        }
        return;
    case 4:
    case 5:
    case 6:
    case 7:
    case 8:
        if (!AdvanceReserve())
        {
            UE_LOG(LogTemp, Error, TEXT("CINet reserve failed step=%d"), Step);
            FPlatformMisc::RequestExitWithStatus(false, 1);
        }
        break;
    case 9:
        if (!StartTrade()) FPlatformMisc::RequestExitWithStatus(false, 1);
        break;
    case 10:
        UE_LOG(LogTemp, Display, TEXT("CINet passed"));
        GetWorld()->GetAuthGameMode<ACIQuantityNetMode>()->bPassed = true;
        FinishProbe();
        return;
    }
    ForceNetUpdate();
}

bool ACIQuantityNetProbe::StartReserve()
{
    Subject = GetWorld()->SpawnActor<ACIReserveProbePawn>();
    if (!Subject) return false;
    CastChecked<APlayerController>(GetOwner())->Possess(Subject);
    Subject->GetCharacterMovement()->DisableMovement();
    auto* Equipment = FCIProbePair::Configure(Subject, 2000);
    if (!Equipment || !CheckTrade(*Subject, *Equipment)) return false;
    Subject->Destroy();
    Subject = GetWorld()->SpawnActor<ACIReserveProbePawn>();
    if (!Subject) return false;
    CastChecked<APlayerController>(GetOwner())->Possess(Subject);
    Subject->GetCharacterMovement()->DisableMovement();
    Equipment = FCIProbePair::Configure(Subject, 2000);
    FCIProbePair Pair;
    return Equipment && FCIProbePair::Equip(*Equipment) && Pair.Read(*Equipment) && Pair.Count == 2000;
}

bool ACIQuantityNetProbe::AdvanceReserve()
{
    auto* Equipment = CastChecked<UCIReserveProbeEquipment>(Subject->GetEquipmentComponent());
    FCIProbePair Pair;
    if (!Pair.Read(*Equipment)) return false;
    switch (Step)
    {
    case 5:
        Pair.A->RemoveAmmo(23);
        break;
    case 6:
        Pair.B->RemoveAmmo(17);
        break;
    case 7:
    {
        TArray<uint8> Bytes;
        if (!FCIProbePair::Save(*Equipment, Bytes)) return false;
        Subject->Destroy();
        Subject = GetWorld()->SpawnActor<ACIReserveProbePawn>();
        if (!Subject) return false;
        CastChecked<APlayerController>(GetOwner())->Possess(Subject);
        Subject->GetCharacterMovement()->DisableMovement();
        auto* Loaded = FCIProbePair::Configure(Subject, 1600);
        if (!Loaded || !FCIProbePair::Load(*Loaded, Bytes)) return false;
        break;
    }
    case 8:
        Pair.B->RemoveAmmo();
        break;
    case 9:
        Pair.B->Reload();
        break;
    }
    Subject->ForceNetUpdate();
    return true;
}

bool ACIQuantityNetProbe::ObserveReserve()
{
    if (!IsValid(Subject)) return false;
    auto* Equipment = Cast<UCIReserveProbeEquipment>(Subject->GetEquipmentComponent());
    FCIProbePair Pair;
    if (!Equipment || !Pair.Read(*Equipment)) return false;
    const int32 Counts[] = {2000, 1977, 1960, 1960, 1959, 1959};
    const int32 FirstMag[] = {100, 77, 77, 100, 100, 100};
    const int32 SecondMag[] = {100, 100, 83, 100, 99, 100};
    const int32 Index = Step - 4;
    if (Pair.Count != Counts[Index] || Pair.A->GetCurrentAmmoInMagazine() != FirstMag[Index]
        || Pair.B->GetCurrentAmmoInMagazine() != SecondMag[Index]) return false;
    if (Step == 4)
    {
        SharedId = Pair.Reserve;
        PrimaryId = Pair.First;
        SecondaryId = Pair.Second;
    }
    if (Pair.Reserve != SharedId || Pair.First != PrimaryId || Pair.Second != SecondaryId) return false;
    UE_LOG(LogTemp, Display, TEXT("CINet shared step=%d count=%d magazines=%d,%d snapshots=%d,%d"),
        Step, Pair.Count, Pair.A->GetCurrentAmmoInMagazine(), Pair.B->GetCurrentAmmoInMagazine(),
        Pair.A->GetTotalAmmoCount(), Pair.B->GetTotalAmmoCount());
    return true;
}


bool ACIQuantityNetProbe::StartTrade()
{
    auto* Inventory = CastChecked<UCIReserveProbeEquipment>(Subject->GetEquipmentComponent());
    Inventory->CapacityFor.BindLambda([](TSubclassOf<UACFItem>) { return 2000; });
    Inventory->SetMaxInventorySlots(12);
    Inventory->SetCurrency(300);
    Inventory->AddItemToInventoryByClass(UCITradeMaterial::StaticClass(), 6, false);
    Shop = GetWorld()->SpawnActor<ACITradeShop>();
    if (!Shop) return false;
    Shop->Station->SetCurrency(100);
    Shop->Station->AddItemToInventoryByClass(UCIReserveProbeItem::StaticClass(), 50, false);
    auto* Asset = LoadObject<UACFCraftRecipeDataAsset>(nullptr, TEXT("/Game/DA_CITradeRecipe.DA_CITradeRecipe"));
    if (!Asset) return false;
    Shop->Station->AddRecipe(Asset);
    GetOwner()->FindComponentByClass<UCIItemsManagerComponent>()->SetActiveStation(Shop->Station);
    return true;
}

bool ACIQuantityNetProbe::ObserveTrade()
{
    if (!IsValid(Shop) || !IsValid(Subject)) return false;
    auto* Inventory = Subject->GetEquipmentComponent();
    auto* Station = Shop->Station.Get();
    const auto Type = UCIReserveProbeItem::StaticClass();
    const auto Recipes = Station->GetCraftableRecipes();
    if (Recipes.Num() != 1) return false;
    FInventoryItem Offer, Live;
    if (!Station->FindFirstItemOfClassInInventory(Type, Offer) || !Inventory->GetItemByGuid(SharedId, Live)) return false;
    const int32 Units[] = {1959, 2000, 1996, 2000};
    const int32 Materials[] = {6, 6, 6, 3};
    const int32 Wallet[] = {300, 95, 99, 92};
    const int32 VendorStock[] = {50, 9, 13, 13};
    const int32 Till[] = {100, 305, 301, 301};
    if (Live.Count != Units[TradeStage] || Offer.Count != VendorStock[TradeStage]
        || Inventory->GetTotalCountOfItemsByClass(UCITradeMaterial::StaticClass()) != Materials[TradeStage]
        || Inventory->GetCurrentCurrencyAmount() != Wallet[TradeStage]
        || Station->GetCurrentCurrencyAmount() != Till[TradeStage]) return false;
    UE_LOG(LogTemp, Display, TEXT("CITrade client stage=%d units=%d materials=%d wallet=%d stock=%d till=%d"),
        TradeStage, Live.Count, Materials[TradeStage], Wallet[TradeStage], Offer.Count, Till[TradeStage]);
    // Reliable calls on the same controller. A rejected request must leave the
    // full balances available for the following valid one.
    switch (TradeStage++)
    {
    case 0:
        Offer.Count = 42;
        Station->BuyItems(Offer, Subject);
        Offer.Count = 41;
        Station->BuyItems(Offer, Subject);
        break;
    case 1:
        Station->CraftItem(Recipes[0], Subject);
        Station->SellItemsToVendor(Live, Subject, 4);
        break;
    case 2:
        Station->CraftItem(Recipes[0], Subject);
        break;
    case 3:
        return true;
    }
    return false;
}
