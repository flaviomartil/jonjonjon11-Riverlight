using UnrealBuildTool;

public class RiverlightUnrealTarget : TargetRules
{
    public RiverlightUnrealTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.V7;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
        ExtraModuleNames.Add("RiverlightUnreal");
    }
}
