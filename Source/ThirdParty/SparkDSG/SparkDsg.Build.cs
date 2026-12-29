using System.IO;
using UnrealBuildTool;

public class SparkDsg : ModuleRules
{
    public SparkDsg(ReadOnlyTargetRules Target) : base(Target)
    {
        Type = ModuleType.External;

        string ThirdPartyPath = ModuleDirectory;
        PublicIncludePaths.Add(Path.Combine(ThirdPartyPath, "include"));

        if (Target.Platform == UnrealTargetPlatform.Win64)
        {
            PublicAdditionalLibraries.Add(Path.Combine(ThirdPartyPath, "lib", "Win64", "spark_dsg.lib"));
        }
        else if (Target.Platform == UnrealTargetPlatform.Linux)
        {
            PublicAdditionalLibraries.Add(Path.Combine(ThirdPartyPath, "lib", "Linux", "libspark_dsg.a"));
        }
    }
}