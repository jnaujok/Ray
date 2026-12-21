// Copyright 2026 Jeffrey R. Naujok. Licensed under the Apache License, Version 2.0: https://www.apache.org/licenses/LICENSE-2.0
// Ray Path Tracer: Ray as a Movie Render Queue render pass.
//
// Links RayCore, the core as a shared library (its C interface,
// RayCoreApi.h), staged into Source/ThirdParty/RayCore by
// integrations/unreal/stage_raycore.sh (or .ps1 on Windows), or prebuilt in
// the release's ray-<tag>-unreal-plugin.zip: include/RayCoreApi.h and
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
			"CinematicCamera",
			"Json",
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

		string Platform = Target.Platform == UnrealTargetPlatform.Win64 ? "Win64" : Target.Platform == UnrealTargetPlatform.Mac ? "Mac" : "Linux";
		string LibDir = Path.Combine(RayCoreDir, "lib", Platform);

		if (Target.Platform == UnrealTargetPlatform.Win64)
		{
			PublicAdditionalLibraries.Add(Path.Combine(LibDir, "RayCore.lib"));
			PublicDelayLoadDLLs.Add("RayCore.dll");
		}
		else if (Target.Platform == UnrealTargetPlatform.Linux)
		{
			PublicAdditionalLibraries.Add(Path.Combine(LibDir, "libRayCore.so"));
		}
		else if (Target.Platform == UnrealTargetPlatform.Mac)
		{
			PublicAdditionalLibraries.Add(Path.Combine(LibDir, "libRayCore.dylib"));
		}
			// RayCore and what it loads (Open Image Denoise's libraries),
			// beside the plugin's binaries.
		if (Directory.Exists(LibDir))
		{
			foreach (string File in Directory.GetFiles(LibDir))
			{
				if (!File.EndsWith(".lib"))
				{
					RuntimeDependencies.Add("$(BinaryOutputDir)/" + Path.GetFileName(File), File);
				}
			}
		}
	}
}
