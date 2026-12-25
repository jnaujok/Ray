// Copyright 2026 Jeffrey R. Naujok. Licensed under the Apache License, Version 2.0: https://www.apache.org/licenses/LICENSE-2.0
// Ray Path Tracer: Ray as a Movie Render Queue render pass.
//
// Added to a Movie Render Queue job's settings (Rendering: "Ray Path Tracer"),
// this pass renders each output frame of the shot with Ray, through RayCore's
// C interface, synchronously on the game thread once MRQ has evaluated the
// frame, and hands the pixels to MRQ's output builder, so MRQ's own image and
// video writers, file naming and burn-ins write them. Each frame's noise is
// seeded by its output frame number, so a shot renders the same every time.
//
// 0.36.2 renders a Ray scene file with its own camera; 0.36.3 builds the scene
// from the level as each frame is evaluated.

#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "MoviePipelineRenderPass.h"
#include "MovieRenderPipelineDataTypes.h"

#include "MoviePipelineRayRenderPass.generated.h"

struct RayRenderer;
class FRaySceneExtractor;

/** Which denoiser smooths a frame's grain. */
UENUM(BlueprintType)
enum class ERayDenoiser : uint8
{
	/** Intel's Open Image Denoise (a neural network), on the beauty with albedo and normal beside it; Ray's own where RayCore was built without it. */
	OpenImageDenoise UMETA(DisplayName = "Open Image Denoise"),
	/** Ray's own edge-avoiding wavelet filter, guided by albedo, normal and depth. */
	Ray UMETA(DisplayName = "Ray's own"),
	/** NVIDIA's OptiX AI denoiser on the GPU, with albedo and normal beside it; Open Image Denoise, else Ray's own, where RayCore was built without CUDA or has no GPU. */
	OptiX UMETA(DisplayName = "OptiX (NVIDIA GPU)"),
};

/** What traces the frames. */
UENUM(BlueprintType)
enum class ERayDevice : uint8
{
	/** The processor's threads. */
	CPU UMETA(DisplayName = "CPU"),
	/** An NVIDIA GPU, where RayCore was built with CUDA (Ray's own integrator, with Indirect Bounces since 0.39.2, or the path tracer); else the CPU, saying why in the log. */
	GPU UMETA(DisplayName = "GPU (NVIDIA)"),
	/** The GPU beside the processor's threads, each taking tiles from the frame; else the CPU, saying why in the log. */
	GPUAndCPU UMETA(DisplayName = "GPU and CPU"),
	/** Other machines running Ray's engine (rayengine --serve): every one on the local network with the same farm name and key; else the CPU, saying why in the log. */
	Farm UMETA(DisplayName = "Render Farm"),
};

/** What the Ray pass renders. */
UENUM(BlueprintType)
enum class ERaySceneSource : uint8
{
	/** The level, as each frame of the shot is evaluated: its meshes, instances and camera. */
	Level UMETA(DisplayName = "Level"),
	/** A Ray scene file, with its own camera. */
	RaySceneFile UMETA(DisplayName = "Ray Scene File"),
};

UCLASS(BlueprintType, meta = (DisplayName = "Ray Path Tracer"))
class RAYRENDERER_API UMoviePipelineRayRenderPass : public UMoviePipelineRenderPass
{
	GENERATED_BODY()

public:
	UMoviePipelineRayRenderPass();

#if WITH_EDITOR
	virtual FText GetDisplayText() const override;
	virtual FText GetFooterText(UMoviePipelineExecutorJob* InJob) const override;
#endif
	virtual void ValidateStateImpl() override;

protected:
	virtual void SetupImpl(const MoviePipeline::FMoviePipelineRenderPassInitSettings& InPassInitSettings) override;
	virtual void TeardownImpl() override;
	virtual void GatherOutputPassesImpl(TArray<FMoviePipelinePassIdentifier>& ExpectedRenderPasses) override;
	virtual void RenderSample_GameThreadImpl(const FMoviePipelineRenderPassMetrics& InSampleState) override;

public:
	/** Render the level, as each frame is evaluated, or a Ray scene file. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray")
	ERaySceneSource SceneSource = ERaySceneSource::Level;

	/** The Ray scene to render (a .ray file), with its own camera; relative paths are from the project's folder. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray",
		meta = (FilePathFilter = "Ray scene (*.ray)|*.ray", EditCondition = "SceneSource == ERaySceneSource::RaySceneFile"))
	FFilePath SceneFile;

	/** Light the level with a sun and a pale sky of Ray's own when nothing in it gives light (or lights aren't translated). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray", meta = (EditCondition = "SceneSource == ERaySceneSource::Level"))
	bool bDefaultLighting = true;

	/** Bring over the level's directional, point, spot and rect lights and its sky light. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray|Level", meta = (EditCondition = "SceneSource == ERaySceneSource::Level"))
	bool bTranslateLights = true;

	/** Bring over the meshes' materials, baked by Unreal's material baker (base color, metallic, roughness, normal, emissive). Off: a plain grey. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray|Level", meta = (EditCondition = "SceneSource == ERaySceneSource::Level"))
	bool bTranslateMaterials = true;

	/** Shadow rays a point sends to each emissive mesh, so it lights the level as a lamp of its own shape (soft shadows); 0: it glows but lights nothing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray|Level", meta = (EditCondition = "SceneSource == ERaySceneSource::Level && bTranslateMaterials", ClampMin = "0", ClampMax = "256"))
	int32 EmissiveLightSamples = 0;

	/** Bounces of light between surfaces (Ray's indirect light: colors bleed from one surface onto another, shadows get fill light); 0 is off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray|Level", meta = (EditCondition = "SceneSource == ERaySceneSource::Level", ClampMin = "0", ClampMax = "8"))
	int32 IndirectBounces = 0;

	/**
	 * Trace the level with Ray's path tracer: light bounces everywhere (Max Bounces times, else 4), the lights and sky
	 * sampled along each path, in place of the light and sky samples and Indirect Bounces. The GPU traces either (Ray's own
	 * integrator's Indirect Bounces too, since 0.39.2).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray|Level", meta = (EditCondition = "SceneSource == ERaySceneSource::Level"))
	bool bPathTrace = false;

	/** Rays a point gathers bounced light with, from each of the nearby objects that fill the most of its view. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray|Level", meta = (EditCondition = "SceneSource == ERaySceneSource::Level && IndirectBounces > 0", ClampMin = "1", ClampMax = "256"))
	int32 IndirectSamples = 4;

	/** How many of the nearby objects a point gathers bounced light from (those that fill the most of its view). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray|Level", meta = (EditCondition = "SceneSource == ERaySceneSource::Level && IndirectBounces > 0", ClampMin = "1", ClampMax = "64"))
	int32 IndirectObjects = 4;

	/** How far away, in centimeters, an object still sends a point bounced light. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray|Level", meta = (EditCondition = "SceneSource == ERaySceneSource::Level && IndirectBounces > 0", ClampMin = "1.0"))
	float IndirectDistance = 500.0f;

	/** The size materials are baked at, in pixels a side. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray|Level", meta = (EditCondition = "SceneSource == ERaySceneSource::Level && bTranslateMaterials", ClampMin = "16", ClampMax = "4096"))
	int32 MaterialBakeSize = 256;

	/** Pick the exposure so a white surface square to the brightest light comes out about 0.7; off, use Exposure EV100. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray|Level", meta = (EditCondition = "SceneSource == ERaySceneSource::Level"))
	bool bAutoExposure = true;

	/** The exposure, as Unreal's manual exposure gives it: a pixel is luminance / (1.2 x 2^EV100). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray|Level", meta = (EditCondition = "SceneSource == ERaySceneSource::Level && !bAutoExposure"))
	float ExposureEV100 = 10.0f;

	/** Shadow rays a point sends to each area light (rect lights, lights with a source radius or angle). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray|Level", meta = (EditCondition = "SceneSource == ERaySceneSource::Level", ClampMin = "1", ClampMax = "256"))
	int32 LightSamples = 4;

	/** Shadow rays a point sends to the sky light's sky; 0 lights nothing with it (it is only seen). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray|Level", meta = (EditCondition = "SceneSource == ERaySceneSource::Level", ClampMin = "0", ClampMax = "256"))
	int32 SkySamples = 8;

	/** Camera rays a pixel, as a stratified grid (the nearest square); 0 keeps the scene's own sampler. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray", meta = (ClampMin = "0", UIMin = "0", UIMax = "1024"))
	int32 SamplesPerPixel = 16;

	/** The deepest a ray is traced (reflections, refraction; path bounces when the scene path traces); 0 keeps the scene's. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray", meta = (ClampMin = "0", UIMin = "0", UIMax = "64"))
	int32 MaxBounces = 0;

	/** What traces the frames: the CPU, an NVIDIA GPU, both, or a render farm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray")
	ERayDevice Device = ERayDevice::CPU;

	/** The farm to render on: the name its engines were given (rayengine --farm); "default" if they weren't. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray", meta = (EditCondition = "Device == ERayDevice::Farm"))
	FString FarmName = TEXT("default");

	/** This render's share of a machine that has other renders too, 1 to 10: one of 10 gets twice the threads of one of 5. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray", meta = (EditCondition = "Device == ERayDevice::Farm", ClampMin = "1", ClampMax = "10"))
	int32 FarmPriority = 5;

	/** Machines of the farm that aren't found by its name, such as those beyond a router: host or host:port, with spaces between. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray", meta = (EditCondition = "Device == ERayDevice::Farm"))
	FString FarmEngines;

	/** Smooth the grain of few rays a pixel, once the frame is traced (before Ray's color model). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray")
	bool bDenoise = false;

	/** Which denoiser. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray", meta = (EditCondition = "bDenoise"))
	ERayDenoiser Denoiser = ERayDenoiser::OpenImageDenoise;

	/** How strongly the denoiser's result replaces the traced image, 0 to 1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray", meta = (EditCondition = "bDenoise", ClampMin = "0", ClampMax = "1"))
	float DenoiseStrength = 1.0f;

	/**
	 * Write the picture through the Ray scene's own color model (its gamma, tone mapping, film or sensor), as raythrower
	 * would; an 8-bit output then gets raythrower's bytes exactly. Off, the pass writes linear scene light (before the color
	 * model), which Unreal's outputs encode as they do every pass: best for EXR and compositing.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray")
	bool bApplyRayColorModel = false;

	/** Also write each pixel's albedo, world normal and depth, each as a pass of its own (Ray_Albedo, Ray_Normal, Ray_Depth). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray")
	bool bExportAOVs = false;

	/** Threads Ray traces with; 0 is one a processor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray", AdvancedDisplay, meta = (ClampMin = "0", UIMin = "0", UIMax = "256"))
	int32 Threads = 0;

private:
	FString ResolvedScenePath() const;
	void SendPass(const FMoviePipelineRenderPassMetrics& InSampleState, const FMoviePipelinePassIdentifier& InPass, int32 InSortingOrder,
		const float* InValues, int32 InChannels, int32 InWidth, int32 InHeight, const uint8* InDisplay = nullptr);

	/** The camera MRQ is rendering from, at this sample. */
	struct FMinimalViewInfo CurrentView(const FMoviePipelineRenderPassMetrics& InSampleState) const;

	RayRenderer* Renderer = nullptr;
	TSharedPtr<FRaySceneExtractor> Extractor;
	FMoviePipelinePassIdentifier BeautyPass;
	FMoviePipelinePassIdentifier AlbedoPass;
	FMoviePipelinePassIdentifier NormalPass;
	FMoviePipelinePassIdentifier DepthPass;
};
