#pragma once

#include "CoreMinimal.h"
#include "Game/ACFGameMode.h"
#include "GameFramework/PlayerController.h"
#include "Items/ACFItem.h"
#include "ACFCraftRecipeDataAsset.h"
#include "CIQuantityNetwork.generated.h"

class UACFStorageComponent;

UCLASS()
class UCITradeMaterial : public UACFItem
{
    GENERATED_BODY()
public:
    UCITradeMaterial();
};

UCLASS()
class ACITradeShop : public AActor
{
    GENERATED_BODY()
public:
    ACITradeShop();
    UPROPERTY()
    TObjectPtr<class UCITradeStation> Station;
};

UCLASS()
class ACITradeController : public APlayerController
{
    GENERATED_BODY()
public:
    ACITradeController();

    UFUNCTION()
    void CountCraft(const FACFCraftingRecipe& Recipe);
    int32 Crafts = 0;

    UFUNCTION()
    void ReduceCapacityOnGrant(const FBaseItem& Added);
    int32 GrantNotifications = 0;
};

UCLASS()
class ACIQuantityNetMode : public AACFGameMode
{
    GENERATED_BODY()
public:
    ACIQuantityNetMode();
    virtual void PostLogin(APlayerController* NewPlayer) override;
    virtual void Logout(AController* Exiting) override;
    bool bPassed = false;
};

UCLASS()
class ACIQuantityNetProbe : public AActor
{
    GENERATED_BODY()
public:
    ACIQuantityNetProbe();
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    void Start(bool bLoad);

private:
    UPROPERTY()
    TObjectPtr<UACFStorageComponent> Storage;

    UPROPERTY(Replicated)
    FGuid Original;

    UPROPERTY(Replicated)
    bool bRestored = false;

    UFUNCTION(Server, Reliable)
    void Confirm(int32 Stage);

    UFUNCTION(Client, Reliable)
    void FinishProbe();

    UPROPERTY(Replicated)
    TObjectPtr<class ACIReserveProbePawn> Subject;

    UPROPERTY(Replicated)
    TObjectPtr<ACITradeShop> Shop;

    bool StartTrade();
    bool ObserveTrade();
    int32 TradeStage = 0;
    bool StartReserve();
    bool AdvanceReserve();
    bool ObserveReserve();
    FGuid SharedId, PrimaryId, SecondaryId;
    int32 Step = 0;
    double Started = 0;
    FGuid Second;
};
