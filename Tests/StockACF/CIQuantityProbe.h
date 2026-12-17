#pragma once

#include "CoreMinimal.h"
#include "Items/ACFItem.h"
#include "Items/ACFProjectile.h"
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

// Test only. Compare stock Count to a single fragment's logical quantity.
UCLASS()
class UCIProofReserve : public UACFProjectile
{
    GENERATED_BODY()
public:
    UCIProofReserve();
};

bool CIProbeQuantities(UWorld& World);
