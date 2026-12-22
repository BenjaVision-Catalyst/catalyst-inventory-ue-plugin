#pragma once

#include "CoreMinimal.h"

struct FCIRecipeInput
{
    FName Id;
    FString Label;
    int32 Count = 0;
};

struct FCIRecipeLevel
{
    FString Name;
    int32 Output = 0;
    int32 Seconds = 0;
    int32 Energy = 0;
    int32 Wear = 0;
    int32 Abrasive = 0;
    TArray<FCIRecipeInput> Inputs;
};

struct FCIMachineRecipe
{
    FString Id;
    FString Offer;
    FString Operation;
    FString Effect;
    FName Product;
    FString Label;
    int32 Proficiency = 0;
    TArray<FCIRecipeLevel> Levels;
};

/** Read-only projection of Gateway offers. No client definition can authorize a debit. */
struct CATALYSTINVENTORY_API FCIMachineDefinition
{
    FString Id;
    FString Label;
    int32 QueueCapacity = 0;
    TArray<FString> Operations;
    TArray<FCIMachineRecipe> Recipes;

    static TOptional<FCIMachineDefinition> Read(const FString& Json, const FString& ExpectedId);
    const FCIMachineRecipe* Find(const FString& Offer) const;
    const FCIRecipeInput* Input(FName Material) const;
    FString ProductLabel(const FString& Offer) const;
};
