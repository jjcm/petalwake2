using UnrealBuildTool;
public class PetalwakeEditorTarget : TargetRules {
 public PetalwakeEditorTarget(TargetInfo Target) : base(Target){
 Type=TargetType.Editor;
 DefaultBuildSettings=BuildSettingsVersion.Latest;
 ExtraModuleNames.Add("Petalwake");
 }
}
