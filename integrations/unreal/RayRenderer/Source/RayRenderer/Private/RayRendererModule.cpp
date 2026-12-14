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
		const FString Path = FPaths::Combine(Plugin->GetBaseDir(), TEXT("Binaries/Win64/RayCore.dll"));

		RayCoreHandle = FPlatformProcess::GetDllHandle(*Path);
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
	UE_LOG(LogRayRenderer, Log, TEXT("Ray %s (RayCore interface %d) is ready."), UTF8_TO_TCHAR(ray_version()), Version);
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
