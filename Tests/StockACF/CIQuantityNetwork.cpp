#include "CIQuantityNetwork.h"
#include "CIQuantityProbe.h"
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
        if (Step <= 9 && ObserveReserve())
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
