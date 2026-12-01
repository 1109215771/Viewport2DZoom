using UnrealBuildTool;

public class Viewport2DZoom : ModuleRules
{
    public Viewport2DZoom(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

        PrivateDependencyModuleNames.AddRange(new[]
        {
            "AssetRegistry",
            "CommonMenuExtensions",
            "DesktopPlatform",
            "EditorInteractiveToolsFramework",
            "Core",
            "CoreUObject",
            "Engine",
            "ImageCore",
            "InputCore",
            "InteractiveToolsFramework",
            "LevelEditor",
            "RenderCore",
            "Slate",
            "SlateCore",
            "ToolMenus",
            "UnrealEd",
        });
    }
}
