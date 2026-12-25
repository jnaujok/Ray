// Copyright 2026 Jeffrey R. Naujok. Licensed under the Apache License, Version 2.0: https://www.apache.org/licenses/LICENSE-2.0
// Ray Path Tracer: Ray as a Movie Render Queue render pass.

#include "MoviePipelineRayRenderPass.h"

#include "Runtime/Launch/Resources/Version.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformProcess.h"
#include "ImagePixelData.h"
#include "RayCameraComponent.h"
#include "RaySceneExtractor.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "MoviePipeline.h"
#include "MoviePipelineOutputBuilder.h"
#include "RayCoreApi.h"
#include "RayRendererModule.h"

#define LOCTEXT_NAMESPACE "MoviePipelineRayRenderPass"

namespace
{
		// For each sRGB byte, a linear value that the Movie Render Queue's
		// 8-bit outputs turn back into that byte. They encode 32-bit
		// floats through a 4096-entry table, indexed by the value times
		// 4095 truncated (QuantizePixelDataTo8bpp, UE 5.5), so the exact
		// sRGB decoding of a byte can land a step off; this inverts their
		// table instead, taking the middle of each byte's run of entries.
	const float* LinearForSrgbBytes()
	{
		static float Table[256];
		static bool bMade = false;

		if (!bMade)
		{
			const int32 Entries = 4096;
			int32 First[256], Last[256];

			for (int32 Byte = 0; Byte < 256; Byte++)
			{
				First[Byte] = -1;
				Last[Byte] = -1;
			}
			for (int32 Index = 0; Index < Entries; Index++)
			{
				float Value = (float)Index / (Entries - 1);

				Value = (Value <= 0.0031308f) ? Value * 12.92f : FMath::Pow(Value, 1.0f / 2.4f) * 1.055f - 0.055f;

				const int32 Byte = FMath::Clamp((int32)(uint8)(Value * 255.f + 0.5f), 0, 255);

				if (First[Byte] < 0)
				{
					First[Byte] = Index;
				}
				Last[Byte] = Index;
			}
			for (int32 Byte = 0; Byte < 256; Byte++)
			{
				Table[Byte] = (First[Byte] >= 0)
					? ((float)(First[Byte] + Last[Byte]) * 0.5f + 0.25f) / (Entries - 1)
					: FLinearColor(FColor((uint8)Byte, 0, 0)).R;
			}
			bMade = true;
		}
		return Table;
	}
}

UMoviePipelineRayRenderPass::UMoviePipelineRayRenderPass()
	: BeautyPass(TEXT("Ray"))
	, AlbedoPass(TEXT("Ray_Albedo"))
	, NormalPass(TEXT("Ray_Normal"))
	, DepthPass(TEXT("Ray_Depth"))
{
}

#if WITH_EDITOR
FText UMoviePipelineRayRenderPass::GetDisplayText() const
{
	return LOCTEXT("DisplayText", "Ray Path Tracer");
}

FText UMoviePipelineRayRenderPass::GetFooterText(UMoviePipelineExecutorJob* InJob) const
{
	return LOCTEXT("FooterText",
		"Renders each frame with Ray, the distributed ray tracer, on the CPU, and hands it to the outputs below. "
		"It renders the level's meshes and instances from MRQ's camera, with its lights, sky light and baked materials, and "
		"motion blur from MRQ's temporal samples; or a Ray scene file with its own camera.");
}
#endif

FString UMoviePipelineRayRenderPass::ResolvedScenePath() const
{
	FString Path = SceneFile.FilePath;

	if (!Path.IsEmpty() && FPaths::IsRelative(Path))
	{
		Path = FPaths::Combine(FPaths::ProjectDir(), Path);
	}
	return FPaths::ConvertRelativePathToFull(Path);
}

void UMoviePipelineRayRenderPass::ValidateStateImpl()
{
	Super::ValidateStateImpl();

	if (!FRayRendererModule::IsRayCoreLoaded())
	{
		ValidationResults.Add(LOCTEXT("NoRayCore", "RayCore, Ray's library, could not be loaded (see the log)."));
		ValidationState = EMoviePipelineValidationState::Errors;
	}
	if (SceneSource != ERaySceneSource::RaySceneFile)
	{
		return;
	}
	if (SceneFile.FilePath.IsEmpty())
	{
		ValidationResults.Add(LOCTEXT("NoScene", "Choose a Ray scene (.ray) to render."));
		ValidationState = EMoviePipelineValidationState::Errors;
	}
	else if (!FPaths::FileExists(ResolvedScenePath()))
	{
		ValidationResults.Add(FText::Format(LOCTEXT("MissingScene", "The Ray scene {0} doesn't exist."), FText::FromString(ResolvedScenePath())));
		ValidationState = EMoviePipelineValidationState::Errors;
	}
}

void UMoviePipelineRayRenderPass::SetupImpl(const MoviePipeline::FMoviePipelineRenderPassInitSettings& InPassInitSettings)
{
	Super::SetupImpl(InPassInitSettings);

	if (!FRayRendererModule::IsRayCoreLoaded())
	{
		UE_LOG(LogRayRenderer, Error, TEXT("RayCore isn't loaded; the Ray pass can't render."));
		GetPipeline()->Shutdown(true);
		return;
	}

	Renderer = ray_renderer_create(Threads);
	if (!Renderer)
	{
		UE_LOG(LogRayRenderer, Error, TEXT("Ray couldn't start its threads."));
		GetPipeline()->Shutdown(true);
		return;
	}

	if (SceneSource == ERaySceneSource::Level)
	{
			// Meshes go into files here once a shot; the level is read
			// each frame.
		const FString CacheDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("RayRenderer"),
			FString::Printf(TEXT("%u_%s"), FPlatformProcess::GetCurrentProcessId(), *FGuid::NewGuid().ToString()));

		Extractor = MakeShared<FRaySceneExtractor>(CacheDir);
		UE_LOG(LogRayRenderer, Log, TEXT("Ray %s renders the level (meshes cached in %s)"), UTF8_TO_TCHAR(ray_version()), *CacheDir);
		return;
	}

	const FString Path = ResolvedScenePath();

	if (!ray_renderer_load_scene_file(Renderer, TCHAR_TO_UTF8(*Path)))
	{
		UE_LOG(LogRayRenderer, Error, TEXT("Ray couldn't load %s: %s"), *Path, UTF8_TO_TCHAR(ray_renderer_last_error(Renderer)));
		GetPipeline()->Shutdown(true);
		return;
	}
	UE_LOG(LogRayRenderer, Log, TEXT("Ray %s loaded %s"), UTF8_TO_TCHAR(ray_version()), *Path);
}

void UMoviePipelineRayRenderPass::TeardownImpl()
{
	Extractor.Reset();
	if (Renderer)
	{
		ray_renderer_destroy(Renderer);
		Renderer = nullptr;
	}
	Super::TeardownImpl();
}

void UMoviePipelineRayRenderPass::GatherOutputPassesImpl(TArray<FMoviePipelinePassIdentifier>& ExpectedRenderPasses)
{
	Super::GatherOutputPassesImpl(ExpectedRenderPasses);

	ExpectedRenderPasses.Add(BeautyPass);
	if (bExportAOVs)
	{
		ExpectedRenderPasses.Add(AlbedoPass);
		ExpectedRenderPasses.Add(NormalPass);
		ExpectedRenderPasses.Add(DepthPass);
	}
}

void UMoviePipelineRayRenderPass::RenderSample_GameThreadImpl(const FMoviePipelineRenderPassMetrics& InSampleState)
{
	Super::RenderSample_GameThreadImpl(InSampleState);

		// Ray traces the whole frame, with its own samples, once MRQ has
		// evaluated it: on the last of MRQ's samples (and tiles) for the
		// output frame, skipping warm-up frames.
	const bool bLastSample = InSampleState.SpatialSampleIndex == InSampleState.SpatialSampleCount - 1
		&& InSampleState.TemporalSampleIndex == InSampleState.TemporalSampleCount - 1
		&& InSampleState.TileIndexes == FIntPoint(InSampleState.TileCounts.X - 1, InSampleState.TileCounts.Y - 1);
	const bool bFirstSample = InSampleState.SpatialSampleIndex == 0 && InSampleState.TemporalSampleIndex == 0
		&& InSampleState.TileIndexes == FIntPoint(0, 0);
	// The frame with any overscan (5.6 deprecated EffectiveOutputResolution for
	// OverscannedResolution).
#if ENGINE_MAJOR_VERSION > 5 || (ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION >= 6)
	const FIntPoint Size = InSampleState.OverscannedResolution;
#else
	const FIntPoint Size = InSampleState.EffectiveOutputResolution;
#endif

	if (!Renderer)
	{
		return;
	}
	if (Extractor && bFirstSample)
	{
			// The shutter opens: where everything is now.
		Extractor->CaptureOpen(GetPipeline()->GetWorld(), CurrentView(InSampleState));
	}
	if (InSampleState.bDiscardResult || !bLastSample)
	{
		return;
	}
	if (Extractor)
	{
			// It closes: the frame's scene, everything moving from where
			// it was to where it is.
		FRaySceneOptions Options;
		FString Json, Problems;

		Options.Width = Size.X;
		Options.Height = Size.Y;
		Options.bDefaultLighting = bDefaultLighting;
		Options.bLights = bTranslateLights;
		Options.bMaterials = bTranslateMaterials;
		Options.MaterialBakeSize = MaterialBakeSize;
		Options.bAutoExposure = bAutoExposure;
		Options.ExposureEV100 = ExposureEV100;
		Options.LightSamples = LightSamples;
		Options.SkySamples = SkySamples;
		Options.EmissiveLightSamples = bTranslateMaterials ? EmissiveLightSamples : 0;
		Options.IndirectBounces = IndirectBounces;
		Options.IndirectSamples = IndirectSamples;
		Options.IndirectObjects = IndirectObjects;
		Options.IndirectDistance = IndirectDistance * 0.01;
		Options.PathBounces = bPathTrace ? ((MaxBounces > 0) ? MaxBounces : 4) : 0;
			// The camera the shot is cut to, and a Ray Camera on it.
		const URayCameraComponent* RayCamera = nullptr;
		APlayerController* Controller = GetPipeline()->GetWorld()->GetFirstPlayerController();

		if (Controller && Controller->PlayerCameraManager && Controller->PlayerCameraManager->GetViewTarget())
		{
			RayCamera = Controller->PlayerCameraManager->GetViewTarget()->FindComponentByClass<URayCameraComponent>();
		}
		if (!Extractor->BuildFrame(GetPipeline()->GetWorld(), CurrentView(InSampleState), InSampleState.OutputState.OutputFrameNumber,
			Options, Json, Problems, RayCamera))
		{
			UE_LOG(LogRayRenderer, Error, TEXT("Ray couldn't build frame %d's scene. %s"), InSampleState.OutputState.OutputFrameNumber, *Problems);
			GetPipeline()->Shutdown(true);
			return;
		}
		if (!Problems.IsEmpty())
		{
			UE_LOG(LogRayRenderer, Warning, TEXT("%s"), *Problems);
		}

			// The last frame's scene stays beside the meshes, to look at.
		FFileHelper::SaveStringToFile(Json, *FPaths::Combine(Extractor->GetCacheDir(), TEXT("frame.ray")));

		FTCHARToUTF8 Text(*Json);

		if (!ray_renderer_load_scene_json(Renderer, Text.Get(), Text.Length()))
		{
			UE_LOG(LogRayRenderer, Error, TEXT("Ray couldn't read frame %d's scene: %s"), InSampleState.OutputState.OutputFrameNumber,
				UTF8_TO_TCHAR(ray_renderer_last_error(Renderer)));
			GetPipeline()->Shutdown(true);
			return;
		}
		UE_LOG(LogRayRenderer, Log, TEXT("Frame %d: %d meshes, %d parts placed, %d lights, exposure EV100 %.2f"),
			InSampleState.OutputState.OutputFrameNumber, Extractor->GetMeshCount(), Extractor->GetInstanceCount(), Extractor->GetLightCount(),
			Extractor->GetExposureEV100());
	}
	RayFrameSettings Settings;

	ray_frame_settings_init(&Settings);
	Settings.width = Size.X;
	Settings.height = Size.Y;
	Settings.aovs = bExportAOVs ? 1 : 0;
	Settings.samples = SamplesPerPixel;
	Settings.max_bounces = MaxBounces;
	Settings.denoise = bDenoise ? FMath::Clamp(DenoiseStrength, 0.0f, 1.0f) : 0.0;
	Settings.denoiser = (Denoiser == ERayDenoiser::OpenImageDenoise) ? RAY_DENOISER_OIDN
		: (Denoiser == ERayDenoiser::OptiX) ? RAY_DENOISER_OPTIX : RAY_DENOISER_RAY;
	Settings.device = (Device == ERayDevice::GPU) ? RAY_DEVICE_GPU : (Device == ERayDevice::GPUAndCPU) ? RAY_DEVICE_HYBRID
		: (Device == ERayDevice::Farm) ? RAY_DEVICE_FARM : RAY_DEVICE_CPU;

	const FTCHARToUTF8 Farm(*FarmName.TrimStartAndEnd()), Engines(*FarmEngines);

	Settings.farm = Farm.Get();
	Settings.farm_engines = Engines.Get();
	Settings.farm_priority = FarmPriority;
	ray_renderer_set_seed(Renderer, (uint64_t)(uint32)InSampleState.OutputState.OutputFrameNumber, 0);

	const RayFrame* Frame = ray_renderer_render_frame(Renderer, &Settings);

	if (!Frame)
	{
		UE_LOG(LogRayRenderer, Error, TEXT("Ray couldn't render frame %d: %s"), InSampleState.OutputState.OutputFrameNumber,
			UTF8_TO_TCHAR(ray_renderer_last_error(Renderer)));
		GetPipeline()->Shutdown(true);
		return;
	}
	UE_LOG(LogRayRenderer, Log, TEXT("Ray rendered frame %d (%dx%d) on %s: %.2f s, %llu rays"), InSampleState.OutputState.OutputFrameNumber,
		Frame->width, Frame->height, UTF8_TO_TCHAR(Frame->device), Frame->seconds, (unsigned long long)Frame->rays);
	if (Frame->farm_engines > 0)
		UE_LOG(LogRayRenderer, Log, TEXT("Frame %d had %d threads on %d machine(s) of the farm"), InSampleState.OutputState.OutputFrameNumber,
			Frame->farm_threads, Frame->farm_engines);
	if (Frame->device_why && *Frame->device_why)
		UE_LOG(LogRayRenderer, Warning, TEXT("Ray rendered frame %d on the CPU: %s"), InSampleState.OutputState.OutputFrameNumber,
			UTF8_TO_TCHAR(Frame->device_why));

	SendPass(InSampleState, BeautyPass, 0, Frame->beauty, 4, Frame->width, Frame->height, bApplyRayColorModel ? Frame->display : nullptr);
	if (bExportAOVs)
	{
		SendPass(InSampleState, AlbedoPass, 1, Frame->albedo, 3, Frame->width, Frame->height);
		SendPass(InSampleState, NormalPass, 2, Frame->normal, 3, Frame->width, Frame->height);
		SendPass(InSampleState, DepthPass, 3, Frame->depth, 1, Frame->width, Frame->height);
	}
}

FMinimalViewInfo UMoviePipelineRayRenderPass::CurrentView(const FMoviePipelineRenderPassMetrics& InSampleState) const
{
	FMinimalViewInfo View;
	APlayerController* Controller = GetPipeline()->GetWorld()->GetFirstPlayerController();

	if (Controller && Controller->PlayerCameraManager)
	{
		View = Controller->PlayerCameraManager->GetCameraCacheView();
	}
		// Where MRQ puts the camera for this sample, as its own passes do.
	View.Location = InSampleState.FrameInfo.CurrViewLocation;
	View.Rotation = InSampleState.FrameInfo.CurrViewRotation;
	return View;
}

void UMoviePipelineRayRenderPass::SendPass(const FMoviePipelineRenderPassMetrics& InSampleState, const FMoviePipelinePassIdentifier& InPass,
	int32 InSortingOrder, const float* InValues, int32 InChannels, int32 InWidth, int32 InHeight, const uint8* InDisplay)
{
	TSharedRef<FImagePixelDataPayload, ESPMode::ThreadSafe> Payload = MakeShared<FImagePixelDataPayload, ESPMode::ThreadSafe>();

	Payload->PassIdentifier = InPass;
	Payload->SampleState = InSampleState;
		// One whole frame, not tiles.
	Payload->SampleState.TileSize = FIntPoint(InWidth, InHeight);
	Payload->SampleState.TileCounts = FIntPoint(1, 1);
	Payload->SampleState.TileIndexes = FIntPoint(0, 0);
	Payload->SortingOrder = InSortingOrder;

	const int64 Pixels = (int64)InWidth * (int64)InHeight;
	TArray64<FLinearColor> Colors;

	Colors.SetNumUninitialized(Pixels);
	for (int64 Pixel = 0; Pixel < Pixels; Pixel++)
	{
		if (InDisplay)
		{
				// The color model's sRGB bytes, as the linear light Unreal's
				// outputs encode back into the same bytes.
			const uint8* Bytes = &InDisplay[Pixel * 3];
			const float* Linear = LinearForSrgbBytes();

			Colors[Pixel] = FLinearColor(Linear[Bytes[0]], Linear[Bytes[1]], Linear[Bytes[2]], 1.0f);
		}
		else if (!InValues)
		{
			Colors[Pixel] = FLinearColor::Black;
		}
		else if (InChannels == 1)
		{
			const float Value = InValues[Pixel];

			Colors[Pixel] = FLinearColor(Value, Value, Value, 1.0f);
		}
		else
		{
			const float* Value = &InValues[Pixel * InChannels];

			Colors[Pixel] = FLinearColor(Value[0], Value[1], Value[2], InChannels == 4 ? Value[3] : 1.0f);
		}
	}

	TUniquePtr<FImagePixelData> Data = MakeUnique<TImagePixelData<FLinearColor>>(FIntPoint(InWidth, InHeight), MoveTemp(Colors), Payload);

	GetPipeline()->OutputBuilder->OnCompleteRenderPassDataAvailable_AnyThread(MoveTemp(Data));
}

#undef LOCTEXT_NAMESPACE
