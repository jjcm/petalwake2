using UnrealBuildTool;
public class Petalwake : ModuleRules {
 public Petalwake(ReadOnlyTargetRules Target):base(Target){
 PCHUsage=PCHUsageMode.UseExplicitOrSharedPCHs;
 if (Target.Platform == UnrealTargetPlatform.Mac) PublicFrameworks.Add("Accelerate");
 PrivateDependencyModuleNames.AddRange(new[]{"RHI","RenderCore","ApplicationCore","Slate","SlateCore"});
 PublicDependencyModuleNames.AddRange(new[]{"Core","CoreUObject","Engine","InputCore","ProceduralMeshComponent","MeshDescription","StaticMeshDescription"});
 }
}
