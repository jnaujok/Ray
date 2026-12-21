// Copyright 2026 Jeffrey R. Naujok. Licensed under the Apache License, Version 2.0: https://www.apache.org/licenses/LICENSE-2.0
// Ray Path Tracer: builds a Ray scene from the level, as MRQ evaluates each frame.
//
// Unreal is left-handed with z up, in centimeters; Ray is left-handed with y
// up, in whatever units the scene likes (here meters). A point goes over as
// Ray (x, y, z) = Unreal (y, z, x) / 100: a cyclic swap of the axes, which
// keeps handedness, so turns and faces' winding carry over unchanged.
//
// Static meshes (and each instance of an instanced static mesh) are written
// once a shot, from LOD 0, as binary PLY files in Ray's space, and placed as
// Ray instances each frame; skeletal meshes are skinned on the CPU and
// written each frame, one file for each of a mesh's sections, so each can
// wear its own material (RayMaterials.h). Where something moved between
// MRQ's first and last temporal sample of the frame, it goes in a Ray
// `moving` object, so Ray blurs it over the shutter; a moving camera gets
// the camera's `move`.
//
// Lights go over in photometric units: a directional light's lux, a point,
// spot or rect light's candelas (as a Ray light of that strength at 1 m,
// falling off with the square of distance), and the sky light's captured
// sky as Ray's sky. Ray has no exposure of its own, so every light, the sky
// and emissive surfaces are scaled by Unreal's: a pixel is luminance (cd/m2)
// times 1 / (1.2 x 2^EV100), and a white diffuse surface's luminance is its
// illuminance / pi. An emissive mesh can light the level too, as a Ray glow
// with shadow rays aimed at its faces (EmissiveLightSamples), and light can
// bounce between surfaces as Ray's indirect light (IndirectBounces), so
// colors bleed from one surface onto another.

#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraTypes.h"

class UWorld;
class UStaticMesh;
class UPrimitiveComponent;
class USkinnedMeshComponent;

struct FRaySceneOptions
{
	int32 Width = 0;
	int32 Height = 0;
	bool bDefaultLighting = true;
	int32 MaxDepth = 6;
	bool bLights = true;
	bool bMaterials = true;
	/** Exposure; with bAutoExposure, picked so a white surface square to the brightest light is about 0.7. */
	bool bAutoExposure = true;
	double ExposureEV100 = 10.0;
	int32 LightSamples = 4;
	int32 SkySamples = 8;
	double SkyScale = 1.0;
	int32 MaterialBakeSize = 256;
	/** Shadow rays to each emissive mesh (Ray's glow `samples`); 0: it glows but lights nothing. */
	int32 EmissiveLightSamples = 0;
	/** Ray's indirect light (settings.indirect, the "objects" method): bounces (0: off), rays, objects, reach in meters. */
	int32 IndirectBounces = 0;
	int32 IndirectSamples = 4;
	int32 IndirectObjects = 4;
	double IndirectDistance = 5.0;
	/** Ray's path tracer (settings.integrator "path") with this many bounces, in place of the above; 0: off. */
	int32 PathBounces = 0;
};

class FRayMaterials;
class URayCameraComponent;

class FRaySceneExtractor
{
public:
	/** Files go under InCacheDir, which is made (and emptied) here. */
	explicit FRaySceneExtractor(const FString& InCacheDir);
	~FRaySceneExtractor();

	/** Where everything is when the shutter opens (MRQ's first temporal sample of the frame). */
	void CaptureOpen(UWorld* InWorld, const FMinimalViewInfo& InView);

	/** Where everything is when it closes (the last), and the frame's scene as Ray JSON. */
	bool BuildFrame(UWorld* InWorld, const FMinimalViewInfo& InView, int32 InFrame, const FRaySceneOptions& InOptions,
		FString& OutJson, FString& OutError, const URayCameraComponent* InRayCamera = nullptr);

	/** How many meshes and instances the last frame had, its lights, and the exposure it used. */
	int32 GetMeshCount() const { return MeshParts.Num(); }
	int32 GetLightCount() const { return LastLightCount; }
	double GetExposureEV100() const { return LastEV100; }
	int32 GetInstanceCount() const { return LastInstanceCount; }
	const FString& GetCacheDir() const { return CacheDir; }

	/** Unreal to Ray: points (centimeters to meters) and directions. */
	static FVector ToRayPoint(const FVector& InPoint) { return FVector(InPoint.Y, InPoint.Z, InPoint.X) * 0.01; }
	static FVector ToRayDirection(const FVector& InDirection) { return FVector(InDirection.Y, InDirection.Z, InDirection.X); }
	/** A turn, as Ray's rotation: degrees about x, then y, then z. */
	static FVector ToRayRotation(const FQuat& InRotation);
	/** Scale along the mesh's own axes. */
	static FVector ToRayScale(const FVector& InScale) { return FVector(InScale.Y, InScale.Z, InScale.X); }

private:
	struct FPlacement
	{
		FTransform Transform;
	};
	struct FMeshPart
	{
		FString File;
		FString Name;
		int32 MaterialIndex = 0;
	};

	/** Every visible mesh's placements in the world now, keyed by component and instance. */
	void Gather(UWorld* InWorld, TMap<TPair<const UPrimitiveComponent*, int32>, FPlacement>& OutPlacements,
		TMap<TPair<const UPrimitiveComponent*, int32>, const UStaticMesh*>* OutMeshes,
		TArray<const USkinnedMeshComponent*>* OutSkinned) const;

	/** A static mesh's LOD 0, a PLY file for each section, written the first time; empty if it can't be read. */
	const TArray<FMeshPart>& MeshFiles(const UStaticMesh* InMesh, FString& OutError);
	/** A skinned mesh's vertices as they are now, a PLY for each section, written for this frame. */
	TArray<FMeshPart> SkinnedFiles(const USkinnedMeshComponent* InComponent, int32 InFrame, int32 InIndex);
	/** Writes one PLY a section (triangles InFirst[n] on, InCount[n] of them). */
	TArray<FMeshPart> WriteParts(const FString& InStem, const TArray<FVector3f>& InPositions, const TArray<FVector3f>& InNormals,
		const TArray<FVector2f>& InUVs, const TArray<uint32>& InIndices, const TArray<FIntVector>& InSections, FString& OutError);

	/** The level's lights as Ray's, and the sky; the exposure scale they need. */
	void Lights(UWorld* InWorld, const FRaySceneOptions& InOptions, const FVector& InCameraAt, TArray<TSharedPtr<FJsonValue>>& OutLights,
		TSharedPtr<FJsonObject>& OutSky, double& OutScale);

	static bool WritePly(const FString& InPath, const TArray<FVector3f>& InPositions, const TArray<FVector3f>& InNormals,
		const TArray<FVector2f>& InUVs, const TArray<uint32>& InIndices);

	FString CacheDir;
	TMap<const UStaticMesh*, TArray<FMeshPart>> MeshParts;
	TSharedPtr<FRayMaterials> Materials;
	int32 LastLightCount = 0;
	double LastEV100 = 0.0;
	TSet<const UStaticMesh*> Unreadable;
	TMap<TPair<const UPrimitiveComponent*, int32>, FPlacement> Open;
	FMinimalViewInfo OpenView;
	bool bHaveOpen = false;
	int32 LastInstanceCount = 0;
};
