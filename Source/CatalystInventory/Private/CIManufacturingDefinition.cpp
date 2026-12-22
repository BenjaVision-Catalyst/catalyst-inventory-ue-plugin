#include "CIManufacturingDefinition.h"
#include "Serialization/JsonSerializer.h"

namespace
{
using FDefinitionObject = TSharedPtr<FJsonObject>;
using FDefinitionArray = TArray<TSharedPtr<FJsonValue>>;

bool DefinitionText(const FDefinitionObject& Row, const TCHAR* Key, FString& Out)
{
    return Row->HasTypedField<EJson::String>(Key) && Row->TryGetStringField(Key, Out) && !Out.IsEmpty();
}

bool DefinitionNumber(const FDefinitionObject& Row, const TCHAR* Key, int32& Out, int32 Minimum = 1)
{
    double Number;
    if (!Row->HasTypedField<EJson::Number>(Key) || !Row->TryGetNumberField(Key, Number)
        || !FMath::IsFinite(Number) || Number < Minimum || Number > MAX_int32 || Number != int32(Number)) return false;
    Out = int32(Number);
    return true;
}

bool ReadRecipeLevel(const FDefinitionObject& Row, FCIRecipeLevel& Level, int32 Index)
{
    static const TCHAR* Names[] = {TEXT("Single"), TEXT("Bulk"), TEXT("Mass")};
    static constexpr int32 Outputs[] = {1, 10, 100};
    const FDefinitionArray* Inputs;
    if (!DefinitionText(Row, TEXT("name"), Level.Name) || Level.Name != Names[Index]
        || !DefinitionNumber(Row, TEXT("output"), Level.Output) || Level.Output != Outputs[Index]
        || !DefinitionNumber(Row, TEXT("seconds"), Level.Seconds)
        || !DefinitionNumber(Row, TEXT("energy"), Level.Energy, 0)
        || !DefinitionNumber(Row, TEXT("wear"), Level.Wear, 0)
        || !DefinitionNumber(Row, TEXT("abrasive"), Level.Abrasive, 0)
        || !Row->TryGetArrayField(TEXT("inputs"), Inputs) || Inputs->IsEmpty()) return false;
    for (const auto& Value : *Inputs)
    {
        const FDefinitionObject* Input;
        FString Id;
        FCIRecipeInput Material;
        if (!Value->TryGetObject(Input) || !DefinitionText(*Input, TEXT("id"), Id)
            || !DefinitionText(*Input, TEXT("label"), Material.Label)
            || !DefinitionNumber(*Input, TEXT("count"), Material.Count)) return false;
        Material.Id = FName(*Id);
        if (Material.Id.IsNone() || Level.Inputs.ContainsByPredicate([&](const auto& Other) { return Other.Id == Material.Id; })) return false;
        Level.Inputs.Add(MoveTemp(Material));
    }
    return true;
}
}

TOptional<FCIMachineDefinition> FCIMachineDefinition::Read(const FString& Json, const FString& ExpectedId)
{
    FCIMachineDefinition Machine;
    FDefinitionObject Root;
    const FDefinitionArray* Rows;
    int32 Schema;
    if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root
        || !DefinitionNumber(Root, TEXT("schema"), Schema) || Schema != 1
        || !DefinitionText(Root, TEXT("id"), Machine.Id) || Machine.Id != ExpectedId
        || !DefinitionText(Root, TEXT("label"), Machine.Label)
        || !DefinitionNumber(Root, TEXT("queueCapacity"), Machine.QueueCapacity)
        || !Root->TryGetStringArrayField(TEXT("operations"), Machine.Operations)
        || !Root->TryGetArrayField(TEXT("recipes"), Rows) || Rows->IsEmpty()) return {};
    for (const auto& Value : *Rows)
    {
        const FDefinitionObject* Row;
        const FDefinitionArray* Levels;
        FCIMachineRecipe Recipe;
        FString Product;
        if (!Value->TryGetObject(Row) || !DefinitionText(*Row, TEXT("id"), Recipe.Id)
            || !DefinitionText(*Row, TEXT("offer"), Recipe.Offer) || !Recipe.Offer.StartsWith(Recipe.Id + TEXT(".v"))
            || !DefinitionText(*Row, TEXT("operation"), Recipe.Operation) || !Machine.Operations.Contains(Recipe.Operation)
            || !DefinitionText(*Row, TEXT("effect"), Recipe.Effect)
            || !DefinitionText(*Row, TEXT("product"), Product) || !DefinitionText(*Row, TEXT("label"), Recipe.Label)
            || !DefinitionNumber(*Row, TEXT("proficiency"), Recipe.Proficiency)
            || !(*Row)->TryGetArrayField(TEXT("levels"), Levels) || Levels->Num() != 3
            || Machine.Recipes.ContainsByPredicate([&](const auto& Existing) { return Existing.Id == Recipe.Id; })) return {};
        Recipe.Product = FName(*Product);
        for (int32 I = 0; I < Levels->Num(); ++I)
        {
            const FDefinitionObject* Level;
            if (!(*Levels)[I]->TryGetObject(Level) || !ReadRecipeLevel(*Level, Recipe.Levels.AddDefaulted_GetRef(), I)) return {};
        }
        Machine.Recipes.Add(MoveTemp(Recipe));
    }
    return Machine;
}

const FCIMachineRecipe* FCIMachineDefinition::Find(const FString& Offer) const
{
    return Recipes.FindByPredicate([&](const auto& Recipe) { return Recipe.Offer == Offer; });
}

const FCIRecipeInput* FCIMachineDefinition::Input(FName Material) const
{
    for (const auto& Recipe : Recipes)
        for (const auto& Level : Recipe.Levels)
            for (const auto& Ingredient : Level.Inputs)
                if (Ingredient.Id == Material) return &Ingredient;
    return nullptr;
}

FString FCIMachineDefinition::ProductLabel(const FString& Offer) const
{
    if (const auto* Recipe = Find(Offer)) return Recipe->Label;
    // Keep retired offers identifiable until the pinned jobs drain.
    return Offer;
}
