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

	/**
	 * Light the level with a sun and a pale sky of Ray's own. Until Unreal's lights are translated (0.36.4), the level
	 * has no other light in Ray, and its meshes wear a plain grey.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray", meta = (EditCondition = "SceneSource == ERaySceneSource::Level"))
	bool bDefaultLighting = true;

	/** Camera rays a pixel, as a stratified grid (the nearest square); 0 keeps the scene's own sampler. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray", meta = (ClampMin = "0", UIMin = "0", UIMax = "1024"))
	int32 SamplesPerPixel = 16;

	/** The deepest a ray is traced (reflections, refraction; path bounces when the scene path traces); 0 keeps the scene's. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray", meta = (ClampMin = "0", UIMin = "0", UIMax = "64"))
	int32 MaxBounces = 0;

	/** Smooth the grain of few rays a pixel with Ray's own denoiser, guided by albedo, normal and depth. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray")
	bool bDenoise = false;

	/** How strongly the denoiser's result replaces the traced image, 0 to 1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray", meta = (EditCondition = "bDenoise", ClampMin = "0", ClampMax = "1"))
	float DenoiseStrength = 0.5f;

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
