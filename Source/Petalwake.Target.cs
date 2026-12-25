using UnrealBuildTool;
public class PetalwakeTarget : TargetRules {
 public PetalwakeTarget(TargetInfo Target) : base(Target){
 Type=TargetType.Game;
 DefaultBuildSettings=BuildSettingsVersion.Latest;
 ExtraModuleNames.Add("Petalwake");
 }
}
