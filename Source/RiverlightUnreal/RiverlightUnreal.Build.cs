using UnrealBuildTool;

public class RiverlightUnreal : ModuleRules
{
    public RiverlightUnreal(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        bUseUnity = false;
        PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "ProceduralMeshComponent" });
        PrivateDependencyModuleNames.AddRange(new[] { "AnimationCore", "Json", "IKRig", "HeadMountedDisplay", "RiverlightFieldGpu", "OnlineSubsystemUtils", "Sockets" });
    }
}
