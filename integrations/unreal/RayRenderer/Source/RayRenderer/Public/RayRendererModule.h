// Copyright 2026 Jeffrey R. Naujok. Licensed under the Apache License, Version 2.0: https://www.apache.org/licenses/LICENSE-2.0
// Ray Path Tracer: the module, which loads RayCore and checks its interface.

#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleInterface.h"

RAYRENDERER_API DECLARE_LOG_CATEGORY_EXTERN(LogRayRenderer, Log, All);

class FRayRendererModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

	/** Whether RayCore loaded and its C interface is the version the plugin was built against. */
	static RAYRENDERER_API bool IsRayCoreLoaded();

private:
	void* RayCoreHandle = nullptr;
	static bool bRayCoreLoaded;
};
