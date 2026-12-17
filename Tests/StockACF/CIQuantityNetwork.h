#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "CIQuantityNetwork.generated.h"

class UACFStorageComponent;

UCLASS()
class ACIQuantityNetMode : public AGameModeBase
{
    GENERATED_BODY()
public:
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

    int32 Step = 0;
    double Started = 0;
    FGuid Second;
};
