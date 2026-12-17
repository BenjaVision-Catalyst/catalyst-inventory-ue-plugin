using UnrealBuildTool;

public class CatalystInventoryACF : ModuleRules
{
    public CatalystInventoryACF(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "InventorySystem", "CraftingSystem", "GameplayTags", "NetCore"
        });
    }
}
