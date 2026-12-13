using UnrealBuildTool;

public class RiverlightFieldGpu : ModuleRules
{
    public RiverlightFieldGpu(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.Add("Core");
        PrivateDependencyModuleNames.AddRange(new[] { "CoreUObject", "Engine", "Projects", "RenderCore", "RHI" });
    }
}
