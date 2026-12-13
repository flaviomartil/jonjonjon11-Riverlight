using UnrealBuildTool;

public class RiverlightUnrealEditorTarget : TargetRules
{
    public RiverlightUnrealEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.V7;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
        ExtraModuleNames.Add("RiverlightUnreal");
    }
}
