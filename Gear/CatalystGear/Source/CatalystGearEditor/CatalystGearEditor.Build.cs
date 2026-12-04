using UnrealBuildTool;

public class CatalystGearEditor : ModuleRules
{
    public CatalystGearEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "EditorSubsystem", "Json", "Slate", "SlateCore", "ToolMenus",
            "UnrealEd", "CatalystConnect", "CatalystConnectEditor", "CatalystUsersEditor", "CatalystFoundation", "MagritteNative"
        });
    }
}
