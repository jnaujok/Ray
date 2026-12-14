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
// written each frame. Where something moved between MRQ's first and last
// temporal sample of the frame, it goes in a Ray `moving` object, so Ray
// blurs it over the shutter; a moving camera gets the camera's `move`.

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
};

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
		FString& OutJson, FString& OutError);

	/** How many meshes and instances the last frame had. */
	int32 GetMeshCount() const { return MeshFiles.Num(); }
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

	/** Every visible mesh's placements in the world now, keyed by component and instance. */
	void Gather(UWorld* InWorld, TMap<TPair<const UPrimitiveComponent*, int32>, FPlacement>& OutPlacements,
		TMap<TPair<const UPrimitiveComponent*, int32>, const UStaticMesh*>* OutMeshes,
		TArray<const USkinnedMeshComponent*>* OutSkinned) const;

	/** The PLY file of a static mesh's LOD 0, written the first time; empty if it can't be read. */
	FString MeshFile(const UStaticMesh* InMesh, FString& OutError);
	/** A skinned mesh's vertices as they are now, written as this frame's PLY. */
	FString SkinnedFile(const USkinnedMeshComponent* InComponent, int32 InFrame, int32 InIndex);

	static bool WritePly(const FString& InPath, const TArray<FVector3f>& InPositions, const TArray<FVector3f>& InNormals,
		const TArray<FVector2f>& InUVs, const TArray<uint32>& InIndices);

	FString CacheDir;
	TMap<const UStaticMesh*, FString> MeshFiles;
	TSet<const UStaticMesh*> Unreadable;
	TMap<TPair<const UPrimitiveComponent*, int32>, FPlacement> Open;
	FMinimalViewInfo OpenView;
	bool bHaveOpen = false;
	int32 LastInstanceCount = 0;
};
