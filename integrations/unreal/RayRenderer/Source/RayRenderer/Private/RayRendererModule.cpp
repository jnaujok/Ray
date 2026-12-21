// Copyright 2026 Jeffrey R. Naujok. Licensed under the Apache License, Version 2.0: https://www.apache.org/licenses/LICENSE-2.0
// Ray Path Tracer: the module, which loads RayCore and checks its interface.

#include "RayRendererModule.h"

#include "HAL/PlatformProcess.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "RayCoreApi.h"

DEFINE_LOG_CATEGORY(LogRayRenderer);

bool FRayRendererModule::bRayCoreLoaded = false;

void FRayRendererModule::StartupModule()
{
#if PLATFORM_WINDOWS
		// RayCore.dll is delay-loaded from beside the plugin's own binaries.
	TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("RayRenderer"));
	if (Plugin.IsValid())
	{
		const FString Dir = FPaths::Combine(Plugin->GetBaseDir(), TEXT("Binaries/Win64"));

			// Open Image Denoise's DLLs are beside it.
		FPlatformProcess::PushDllDirectory(*Dir);
		RayCoreHandle = FPlatformProcess::GetDllHandle(*FPaths::Combine(Dir, TEXT("RayCore.dll")));
		FPlatformProcess::PopDllDirectory(*Dir);
	}
	if (!RayCoreHandle)
	{
		UE_LOG(LogRayRenderer, Error, TEXT("RayCore.dll couldn't be loaded from the plugin's Binaries/Win64."));
		return;
	}
#endif

	const int Version = ray_api_version();

	if (Version != RAYCORE_API_VERSION)
	{
		UE_LOG(LogRayRenderer, Error, TEXT("RayCore's interface is version %d; this plugin was built against %d. Stage the matching RayCore."),
			Version, RAYCORE_API_VERSION);
		return;
	}
	bRayCoreLoaded = true;
	UE_LOG(LogRayRenderer, Log, TEXT("Ray %s (RayCore interface %d) is ready%s%s%s."), UTF8_TO_TCHAR(ray_version()), Version,
		ray_has_oidn() ? TEXT(", with Open Image Denoise") : TEXT(""),
		ray_has_optix_denoiser() ? TEXT(", with the OptiX denoiser") : TEXT(""),
		ray_has_gpu() ? TEXT(", with an NVIDIA GPU to trace on") : TEXT(""));
}

void FRayRendererModule::ShutdownModule()
{
	bRayCoreLoaded = false;
	if (RayCoreHandle)
	{
		FPlatformProcess::FreeDllHandle(RayCoreHandle);
		RayCoreHandle = nullptr;
	}
}

bool FRayRendererModule::IsRayCoreLoaded()
{
	return bRayCoreLoaded;
}

IMPLEMENT_MODULE(FRayRendererModule, RayRenderer)
