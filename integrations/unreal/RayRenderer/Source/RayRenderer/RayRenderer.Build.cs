// Ray Path Tracer: Ray as a Movie Render Queue render pass.
//
// Links RayCore, the core as a shared library (its C interface,
// RayCoreApi.h), staged into Source/ThirdParty/RayCore by
// integrations/unreal/stage_raycore.sh (or .ps1): include/RayCoreApi.h and
// lib/<Platform>/ (libRayCore.so, libRayCore.dylib, or RayCore.dll and
// RayCore.lib). The library goes beside the plugin's own binaries.

using System.IO;
using UnrealBuildTool;

public class RayRenderer : ModuleRules
{
	public RayRenderer(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"MovieRenderPipelineCore",
		});
		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"ImageWriteQueue",
			"Json",
			"Projects",
			"RenderCore",
		});

		if (Target.bBuildEditor)
		{
				// Unreal's material baker, for materials (editor builds).
			PrivateDependencyModuleNames.AddRange(new string[] { "MaterialBaking", "MeshDescription" });
		}

		string RayCoreDir = Path.GetFullPath(Path.Combine(ModuleDirectory, "..", "ThirdParty", "RayCore"));
		PublicIncludePaths.Add(Path.Combine(RayCoreDir, "include"));

		if (Target.Platform == UnrealTargetPlatform.Win64)
		{
			string LibDir = Path.Combine(RayCoreDir, "lib", "Win64");
			PublicAdditionalLibraries.Add(Path.Combine(LibDir, "RayCore.lib"));
			PublicDelayLoadDLLs.Add("RayCore.dll");
			RuntimeDependencies.Add("$(BinaryOutputDir)/RayCore.dll", Path.Combine(LibDir, "RayCore.dll"));
		}
		else if (Target.Platform == UnrealTargetPlatform.Linux)
		{
			string LibDir = Path.Combine(RayCoreDir, "lib", "Linux");
			PublicAdditionalLibraries.Add(Path.Combine(LibDir, "libRayCore.so"));
			RuntimeDependencies.Add("$(BinaryOutputDir)/libRayCore.so", Path.Combine(LibDir, "libRayCore.so"));
		}
		else if (Target.Platform == UnrealTargetPlatform.Mac)
		{
			string LibDir = Path.Combine(RayCoreDir, "lib", "Mac");
			PublicAdditionalLibraries.Add(Path.Combine(LibDir, "libRayCore.dylib"));
			RuntimeDependencies.Add("$(BinaryOutputDir)/libRayCore.dylib", Path.Combine(LibDir, "libRayCore.dylib"));
		}
	}
}
