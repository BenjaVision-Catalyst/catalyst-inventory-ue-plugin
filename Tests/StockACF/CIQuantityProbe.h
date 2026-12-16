#pragma once

#include "CoreMinimal.h"
#include "Items/ACFItem.h"
#include "CIQuantityProbe.generated.h"

UCLASS()
class UCIProofBalance : public UACFItem
{
    GENERATED_BODY()
public:
    UCIProofBalance();
};

UCLASS()
class UCIProofConsumable : public UACFItem
{
    GENERATED_BODY()
public:
    UCIProofConsumable();
};

bool CIProbeQuantities(UWorld& World);
