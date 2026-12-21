// Copyright 2026 Jeffrey R. Naujok. Licensed under the Apache License, Version 2.0: https://www.apache.org/licenses/LICENSE-2.0
// Ray Path Tracer: builds a Ray scene from the level, as MRQ evaluates each frame.

#include "RaySceneExtractor.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/LocalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/SkinnedMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/SkinnedAssetCommon.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "SkeletalRenderPublic.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "StaticMeshResources.h"
#include "Math/SHMath.h"
#include "RayCameraComponent.h"
#include "RayMaterials.h"

namespace
{
	TArray<TSharedPtr<FJsonValue>> JsonVector(const FVector& InVector)
	{
		return { MakeShared<FJsonValueNumber>(InVector.X), MakeShared<FJsonValueNumber>(InVector.Y), MakeShared<FJsonValueNumber>(InVector.Z) };
	}

	void SetVector(const TSharedRef<FJsonObject>& InObject, const FString& InKey, const FVector& InVector)
	{
		InObject->SetArrayField(InKey, JsonVector(InVector));
	}

		// Until materials are translated (0.36.4): a light grey with a
		// faint sheen, lit a little from everywhere.
	TArray<TSharedPtr<FJsonValue>> DefaultMaterials()
	{
		TSharedRef<FJsonObject> Ambient = MakeShared<FJsonObject>();
		Ambient->SetStringField(TEXT("type"), TEXT("ambient"));
		Ambient->SetNumberField(TEXT("influence"), 1.0);
		SetVector(Ambient, TEXT("color"), FVector(0.06, 0.06, 0.06));

		TSharedRef<FJsonObject> Diffuse = MakeShared<FJsonObject>();
		Diffuse->SetStringField(TEXT("type"), TEXT("diffuse"));
		Diffuse->SetNumberField(TEXT("influence"), 0.8);
		SetVector(Diffuse, TEXT("color"), FVector(0.75, 0.75, 0.75));

		TSharedRef<FJsonObject> Specular = MakeShared<FJsonObject>();
		Specular->SetStringField(TEXT("type"), TEXT("specular"));
		Specular->SetNumberField(TEXT("influence"), 0.1);
		SetVector(Specular, TEXT("color"), FVector(1.0, 1.0, 1.0));
		Specular->SetNumberField(TEXT("power"), 30.0);

		return { MakeShared<FJsonValueObject>(Ambient), MakeShared<FJsonValueObject>(Diffuse), MakeShared<FJsonValueObject>(Specular) };
	}

	bool SamePlace(const FTransform& A, const FTransform& B)
	{
		return A.GetLocation().Equals(B.GetLocation(), 0.01) && A.GetRotation().Equals(B.GetRotation(), 1e-5)
			&& A.GetScale3D().Equals(B.GetScale3D(), 1e-5);
	}

	bool IsDrawn(const UPrimitiveComponent* InComponent)
	{
		const AActor* Owner = InComponent->GetOwner();

		return InComponent->IsRegistered() && InComponent->IsVisible() && !InComponent->bHiddenInGame && !InComponent->IsEditorOnly()
			&& !(Owner && Owner->IsHidden());
	}
}

FRaySceneExtractor::FRaySceneExtractor(const FString& InCacheDir)
	: CacheDir(InCacheDir)
{
	IFileManager::Get().DeleteDirectory(*CacheDir, false, true);
	IFileManager::Get().MakeDirectory(*CacheDir, true);
}

FRaySceneExtractor::~FRaySceneExtractor()
{
	IFileManager::Get().DeleteDirectory(*CacheDir, false, true);
}

FVector FRaySceneExtractor::ToRayRotation(const FQuat& InRotation)
{
		// Where Ray's x, y and z axes go (Unreal's y, z and x), as the
		// columns of Ray's matrix, then that matrix as Rz Ry Rx.
	const FVector Col0 = ToRayDirection(InRotation.GetAxisY());
	const FVector Col1 = ToRayDirection(InRotation.GetAxisZ());
	const FVector Col2 = ToRayDirection(InRotation.GetAxisX());
	const double Sy = FMath::Clamp(-Col0.Z, -1.0, 1.0);
	const double Y = FMath::Asin(Sy);
	double X, Z;

	if (FMath::Abs(Sy) < 0.999999)
	{
		X = FMath::Atan2(Col1.Z, Col2.Z);
		Z = FMath::Atan2(Col0.Y, Col0.X);
	}
	else
	{
		X = 0.0;
		Z = FMath::Atan2(-Col1.X, Col1.Y);
	}
	return FVector(FMath::RadiansToDegrees(X), FMath::RadiansToDegrees(Y), FMath::RadiansToDegrees(Z));
}

void FRaySceneExtractor::Gather(UWorld* InWorld, TMap<TPair<const UPrimitiveComponent*, int32>, FPlacement>& OutPlacements,
	TMap<TPair<const UPrimitiveComponent*, int32>, const UStaticMesh*>* OutMeshes, TArray<const USkinnedMeshComponent*>* OutSkinned) const
{
	for (TActorIterator<AActor> It(InWorld); It; ++It)
	{
		TInlineComponentArray<UPrimitiveComponent*> Components;

		It->GetComponents(Components);
		for (const UPrimitiveComponent* Component : Components)
		{
			if (!Component || !IsDrawn(Component))
			{
				continue;
			}
			if (const UInstancedStaticMeshComponent* Instanced = Cast<UInstancedStaticMeshComponent>(Component))
			{
				if (!Instanced->GetStaticMesh())
				{
					continue;
				}
				for (int32 Index = 0; Index < Instanced->GetInstanceCount(); Index++)
				{
					FTransform Transform;

					if (Instanced->GetInstanceTransform(Index, Transform, true))
					{
						OutPlacements.Add({ Component, Index }, { Transform });
						if (OutMeshes)
						{
							OutMeshes->Add({ Component, Index }, Instanced->GetStaticMesh());
						}
					}
				}
			}
			else if (const UStaticMeshComponent* Static = Cast<UStaticMeshComponent>(Component))
			{
				if (Static->GetStaticMesh())
				{
					OutPlacements.Add({ Component, -1 }, { Static->GetComponentTransform() });
					if (OutMeshes)
					{
						OutMeshes->Add({ Component, -1 }, Static->GetStaticMesh());
					}
				}
			}
			else if (const USkinnedMeshComponent* Skinned = Cast<USkinnedMeshComponent>(Component))
			{
				if (Skinned->GetSkinnedAsset() && OutSkinned)
				{
					OutSkinned->Add(Skinned);
				}
			}
		}
	}
}

bool FRaySceneExtractor::WritePly(const FString& InPath, const TArray<FVector3f>& InPositions, const TArray<FVector3f>& InNormals,
	const TArray<FVector2f>& InUVs, const TArray<uint32>& InIndices)
{
	TUniquePtr<FArchive> File(IFileManager::Get().CreateFileWriter(*InPath));

	if (!File)
	{
		return false;
	}

	const int32 Faces = InIndices.Num() / 3;
	const FString HeaderText = FString::Printf(TEXT("ply\nformat binary_little_endian 1.0\ncomment written by Ray's Unreal pass\n"
		"element vertex %d\nproperty float x\nproperty float y\nproperty float z\nproperty float nx\nproperty float ny\nproperty float nz\n"
		"property float u\nproperty float v\nelement face %d\nproperty list uchar int vertex_indices\nend_header\n"),
		InPositions.Num(), Faces);
	FTCHARToUTF8 Header(*HeaderText);

	File->Serialize((void*)Header.Get(), Header.Length());

	TArray<float> Vertex;

	Vertex.SetNumUninitialized(8);
	for (int32 Index = 0; Index < InPositions.Num(); Index++)
	{
		const FVector3f& P = InPositions[Index];
		const FVector3f N = InNormals.IsValidIndex(Index) ? InNormals[Index] : FVector3f(0.0f, 0.0f, 1.0f);
		const FVector2f UV = InUVs.IsValidIndex(Index) ? InUVs[Index] : FVector2f(0.0f, 0.0f);

			// Ray's space (see the header); v counts up from the bottom.
		Vertex[0] = P.Y * 0.01f;
		Vertex[1] = P.Z * 0.01f;
		Vertex[2] = P.X * 0.01f;
		Vertex[3] = N.Y;
		Vertex[4] = N.Z;
		Vertex[5] = N.X;
		Vertex[6] = UV.X;
		Vertex[7] = 1.0f - UV.Y;
		File->Serialize(Vertex.GetData(), sizeof(float) * 8);
	}
	for (int32 Face = 0; Face < Faces; Face++)
	{
		uint8 Count = 3;
		int32 Corners[3] = { (int32)InIndices[Face * 3], (int32)InIndices[Face * 3 + 1], (int32)InIndices[Face * 3 + 2] };

		File->Serialize(&Count, 1);
		File->Serialize(Corners, sizeof(Corners));
	}
	return File->Close();
}

TArray<FRaySceneExtractor::FMeshPart> FRaySceneExtractor::WriteParts(const FString& InStem, const TArray<FVector3f>& InPositions,
	const TArray<FVector3f>& InNormals, const TArray<FVector2f>& InUVs, const TArray<uint32>& InIndices, const TArray<FIntVector>& InSections,
	FString& OutError)
{
	TArray<FMeshPart> Parts;

		// Each section (first triangle, triangles, material slot) a file.
	for (int32 Section = 0; Section < InSections.Num(); Section++)
	{
		const int32 First = InSections[Section].X;
		const int32 Count = InSections[Section].Y;
		TArray<uint32> Indices;

		if (Count <= 0 || (First + Count) * 3 > InIndices.Num())
		{
			continue;
		}
		Indices.Append(&InIndices[First * 3], Count * 3);

		FMeshPart Part;

		Part.File = FPaths::Combine(CacheDir, FString::Printf(TEXT("%s_%d.ply"), *InStem, Section));
		Part.Name = FString::Printf(TEXT("%s_%d"), *InStem, Section);
		Part.MaterialIndex = InSections[Section].Z;
		if (!WritePly(Part.File, InPositions, InNormals, InUVs, Indices))
		{
			OutError += FString::Printf(TEXT("couldn't write %s. "), *Part.File);
			continue;
		}
		Parts.Add(Part);
	}
	return Parts;
}

const TArray<FRaySceneExtractor::FMeshPart>& FRaySceneExtractor::MeshFiles(const UStaticMesh* InMesh, FString& OutError)
{
	static const TArray<FMeshPart> None;

	if (const TArray<FMeshPart>* Found = MeshParts.Find(InMesh))
	{
		return *Found;
	}
	if (Unreadable.Contains(InMesh))
	{
		return None;
	}

	const FStaticMeshRenderData* RenderData = InMesh->GetRenderData();
	const FStaticMeshLODResources* LOD = (RenderData && RenderData->LODResources.Num() > 0) ? &RenderData->LODResources[0] : nullptr;

	if (!LOD || !LOD->VertexBuffers.PositionVertexBuffer.GetVertexData() || LOD->IndexBuffer.GetIndexDataSize() == 0)
	{
		OutError += FString::Printf(TEXT("%s's vertices can't be read (turn on Allow CPU Access in a cooked build); it is left out. "),
			*InMesh->GetName());
		Unreadable.Add(InMesh);
		return None;
	}

	const int32 Vertices = LOD->VertexBuffers.PositionVertexBuffer.GetNumVertices();
	TArray<FVector3f> Positions, Normals;
	TArray<FVector2f> UVs;
	TArray<uint32> Indices;
	TArray<FIntVector> Sections;

	Positions.SetNumUninitialized(Vertices);
	Normals.SetNumUninitialized(Vertices);
	UVs.SetNumUninitialized(Vertices);
	for (int32 Index = 0; Index < Vertices; Index++)
	{
		Positions[Index] = LOD->VertexBuffers.PositionVertexBuffer.VertexPosition(Index);
		Normals[Index] = FVector3f(LOD->VertexBuffers.StaticMeshVertexBuffer.VertexTangentZ(Index));
		UVs[Index] = LOD->VertexBuffers.StaticMeshVertexBuffer.GetNumTexCoords() > 0
			? LOD->VertexBuffers.StaticMeshVertexBuffer.GetVertexUV(Index, 0) : FVector2f(0.0f, 0.0f);
	}
	LOD->IndexBuffer.GetCopy(Indices);
	for (const FStaticMeshSection& Section : LOD->Sections)
	{
		Sections.Add(FIntVector((int32)Section.FirstIndex / 3, (int32)Section.NumTriangles, Section.MaterialIndex));
	}
	if (Sections.Num() == 0)
	{
		Sections.Add(FIntVector(0, Indices.Num() / 3, 0));
	}

	TArray<FMeshPart> Parts = WriteParts(FString::Printf(TEXT("mesh%d"), MeshParts.Num()), Positions, Normals, UVs, Indices, Sections, OutError);

	if (Parts.Num() == 0)
	{
		Unreadable.Add(InMesh);
		return None;
	}
	return MeshParts.Add(InMesh, MoveTemp(Parts));
}

TArray<FRaySceneExtractor::FMeshPart> FRaySceneExtractor::SkinnedFiles(const USkinnedMeshComponent* InComponent, int32 InFrame, int32 InIndex)
{
	FSkeletalMeshRenderData* RenderData = InComponent->GetSkeletalMeshRenderData();

	if (!RenderData || RenderData->LODRenderData.Num() == 0)
	{
		return {};
	}

	TArray<FFinalSkinVertex> Skinned;
	TArray<uint32> Indices;
	TArray<FIntVector> Sections;

	InComponent->GetCPUSkinnedVertices(Skinned, 0);
	RenderData->LODRenderData[0].MultiSizeIndexContainer.GetIndexBuffer(Indices);
	if (Skinned.Num() == 0 || Indices.Num() == 0)
	{
		return {};
	}
	for (const FSkelMeshRenderSection& Section : RenderData->LODRenderData[0].RenderSections)
	{
		Sections.Add(FIntVector((int32)Section.BaseIndex / 3, (int32)Section.NumTriangles, (int32)Section.MaterialIndex));
	}

	TArray<FVector3f> Positions, Normals;
	TArray<FVector2f> UVs;
	FString Error;

	Positions.Reserve(Skinned.Num());
	Normals.Reserve(Skinned.Num());
	UVs.Reserve(Skinned.Num());
	for (const FFinalSkinVertex& Vertex : Skinned)
	{
		Positions.Add(Vertex.Position);
		Normals.Add(Vertex.TangentZ.ToFVector3f());
		UVs.Add(FVector2f(Vertex.U, Vertex.V));
	}
	return WriteParts(FString::Printf(TEXT("skinned%d_f%d"), InIndex, InFrame), Positions, Normals, UVs, Indices, Sections, Error);
}

void FRaySceneExtractor::Lights(UWorld* InWorld, const FRaySceneOptions& InOptions, const FVector& InCameraAt,
	TArray<TSharedPtr<FJsonValue>>& OutLights, TSharedPtr<FJsonObject>& OutSky, double& OutScale)
{
	struct FLight
	{
		TSharedRef<FJsonObject> Json;
		FLinearColor Color;    // lux at 1 m (candelas) or lux
	};
	TArray<FLight> Found;
	const USkyLightComponent* Sky = nullptr;
	double Key = 0.0;

	for (TActorIterator<AActor> It(InWorld); It; ++It)
	{
		TInlineComponentArray<ULightComponentBase*> Components;

		It->GetComponents(Components);
		for (const ULightComponentBase* Base : Components)
		{
			if (!Base || !Base->IsRegistered() || !Base->IsVisible() || !Base->bAffectsWorld || (It->IsHidden()))
			{
				continue;
			}
			if (const USkyLightComponent* SkyLight = Cast<USkyLightComponent>(Base))
			{
				Sky = SkyLight;
				continue;
			}

			const ULightComponent* Light = Cast<ULightComponent>(Base);

			if (!Light)
			{
				continue;
			}

			FLinearColor Tint = FLinearColor(Light->LightColor);

			if (Light->bUseTemperature)
			{
				Tint *= FLinearColor::MakeFromColorTemperature(Light->Temperature);
			}

			TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
			const FVector Forward = Light->GetDirection();
			const FVector At = ToRayPoint(Light->GetComponentLocation());
			double Strength = 0.0;

			if (const UDirectionalLightComponent* Directional = Cast<UDirectionalLightComponent>(Light))
			{
					// Lux, the same everywhere.
				Strength = Directional->Intensity;
				Json->SetStringField(TEXT("type"), TEXT("directional"));
				SetVector(Json, TEXT("direction"), ToRayDirection(Forward));
				if (Directional->LightSourceAngle > 0.0f)
				{
					Json->SetNumberField(TEXT("angle"), FMath::Min(Directional->LightSourceAngle, 89.0f));
					Json->SetNumberField(TEXT("samples"), InOptions.LightSamples);
				}
				Key = FMath::Max(Key, Strength);
			}
			else if (const ULocalLightComponent* Local = Cast<ULocalLightComponent>(Light))
			{
				const USpotLightComponent* Spot = Cast<USpotLightComponent>(Light);
				const URectLightComponent* Rect = Cast<URectLightComponent>(Light);
				const UPointLightComponent* Point = Cast<UPointLightComponent>(Light);
				const float CosHalfCone = Spot ? FMath::Cos(FMath::DegreesToRadians(Spot->OuterConeAngle)) : -1.0f;

					// Candelas: lux at 1 m, falling off with the square of distance.
				Strength = Local->Intensity * ULocalLightComponent::GetUnitsConversionFactor(Local->IntensityUnits, ELightUnits::Candelas, CosHalfCone);
				Json->SetStringField(TEXT("attenuation"), TEXT("inverseSquare"));
				Json->SetNumberField(TEXT("distance"), 1.0);
				if (Rect)
				{
					const FQuat Turn = Rect->GetComponentQuat();

					Json->SetStringField(TEXT("type"), TEXT("rectangleLight"));
					SetVector(Json, TEXT("position"), At);
					SetVector(Json, TEXT("edge1"), ToRayDirection(Turn.GetAxisY() * Rect->SourceWidth * 0.01));
					SetVector(Json, TEXT("edge2"), ToRayDirection(Turn.GetAxisZ() * Rect->SourceHeight * 0.01));
					Json->SetNumberField(TEXT("samples"), InOptions.LightSamples);
				}
				else if (Spot)
				{
					Json->SetStringField(TEXT("type"), TEXT("spot"));
					SetVector(Json, TEXT("position"), At);
					SetVector(Json, TEXT("direction"), ToRayDirection(Forward));
					Json->SetNumberField(TEXT("angle"), FMath::Clamp(Spot->OuterConeAngle, 0.1f, 89.0f));
					Json->SetNumberField(TEXT("falloff"), FMath::Clamp(Spot->OuterConeAngle - Spot->InnerConeAngle, 0.0f, FMath::Clamp(Spot->OuterConeAngle, 0.1f, 89.0f)));
					if (Spot->SourceRadius > 0.0f)
					{
						Json->SetNumberField(TEXT("radius"), Spot->SourceRadius * 0.01);
						Json->SetNumberField(TEXT("samples"), InOptions.LightSamples);
					}
				}
				else if (Point && Point->SourceRadius > 0.0f)
				{
					Json->SetStringField(TEXT("type"), TEXT("sphereLight"));
					SetVector(Json, TEXT("position"), At);
					Json->SetNumberField(TEXT("radius"), Point->SourceRadius * 0.01);
					Json->SetNumberField(TEXT("samples"), InOptions.LightSamples);
				}
				else
				{
					Json->SetStringField(TEXT("type"), TEXT("point"));
					SetVector(Json, TEXT("position"), At);
				}

				const double Distance = FMath::Max(0.25, FVector::Dist(At, InCameraAt));

				Key = FMath::Max(Key, Strength / (Distance * Distance));
			}
			else
			{
				continue;
			}
			Found.Add({ Json, Tint * Strength });
		}
	}

		// Exposure: Unreal's, or one that puts the brightest light's white
		// at about 0.7.
	double EV100 = InOptions.ExposureEV100;

	if (InOptions.bAutoExposure)
	{
		EV100 = (Key > 0.0) ? FMath::Log2(Key / (UE_DOUBLE_PI * 0.7 * 1.2)) : 3.0;
	}
	LastEV100 = EV100;

	const double Exposure = 1.0 / (1.2 * FMath::Pow(2.0, EV100));

		// Luminance times the exposure is a pixel; a white diffuse surface's
		// luminance is its illuminance / pi, and Ray's lights are given as
		// what a surface square to them gets.
	OutScale = Exposure;
	for (FLight& Light : Found)
	{
		SetVector(Light.Json, TEXT("color"), FVector(Light.Color.R, Light.Color.G, Light.Color.B) * (Exposure / UE_DOUBLE_PI));
		OutLights.Add(MakeShared<FJsonValueObject>(Light.Json));
	}
	LastLightCount = Found.Num();

	if (Sky)
	{
			// The sky light's captured sky, read from its irradiance
			// harmonics overhead, at the horizon and underfoot.
		FSHVectorRGB3 Harmonics = const_cast<USkyLightComponent*>(Sky)->GetIrradianceEnvironmentMap();
		const FLinearColor Tint = FLinearColor(Sky->LightColor) * Sky->Intensity;
		auto At = [&](const FVector& InDirection)
		{
			const FLinearColor Value = Dot(Harmonics, FSHVector3::SHBasisFunction(InDirection)) * Tint;
			const double Scale = Exposure / UE_DOUBLE_PI * InOptions.SkyScale;

			return FVector(FMath::Max(0.0, Value.R * Scale), FMath::Max(0.0, Value.G * Scale), FMath::Max(0.0, Value.B * Scale));
		};

		OutSky = MakeShared<FJsonObject>();
		OutSky->SetStringField(TEXT("type"), TEXT("sky"));
		SetVector(OutSky.ToSharedRef(), TEXT("zenith"), At(FVector(0, 0, 1)));
		SetVector(OutSky.ToSharedRef(), TEXT("horizon"), At(FVector(1, 0, 0)));
		SetVector(OutSky.ToSharedRef(), TEXT("ground"), At(FVector(0, 0, -1)));
		OutSky->SetNumberField(TEXT("samples"), InOptions.SkySamples);
	}
}

void FRaySceneExtractor::CaptureOpen(UWorld* InWorld, const FMinimalViewInfo& InView)
{
	Open.Reset();
	Gather(InWorld, Open, nullptr, nullptr);
	OpenView = InView;
	bHaveOpen = true;
}

bool FRaySceneExtractor::BuildFrame(UWorld* InWorld, const FMinimalViewInfo& InView, int32 InFrame, const FRaySceneOptions& InOptions,
	FString& OutJson, FString& OutError, const URayCameraComponent* InRayCamera)
{
	TMap<TPair<const UPrimitiveComponent*, int32>, FPlacement> Close;
	TMap<TPair<const UPrimitiveComponent*, int32>, const UStaticMesh*> Meshes;
	TArray<const USkinnedMeshComponent*> Skinned;

	Gather(InWorld, Close, &Meshes, &Skinned);
	if (InOptions.bMaterials && !Materials)
	{
		Materials = MakeShared<FRayMaterials>(CacheDir, InOptions.MaterialBakeSize, true);
	}

	TSharedRef<FJsonObject> Scene = MakeShared<FJsonObject>();
	TArray<TSharedPtr<FJsonValue>> Prototypes, Objects, LightList;
	TSet<FString> Declared;

	Scene->SetStringField(TEXT("format"), TEXT("Ray scene"));
	Scene->SetNumberField(TEXT("version"), 3);

	TSharedRef<FJsonObject> Settings = MakeShared<FJsonObject>();
	Settings->SetNumberField(TEXT("imageWidth"), InOptions.Width);
	Settings->SetNumberField(TEXT("imageHeight"), InOptions.Height);
	Settings->SetNumberField(TEXT("maximumDepth"), InOptions.MaxDepth);
	Settings->SetNumberField(TEXT("depthThreshold"), 0.01);
	if (InOptions.PathBounces > 0)
	{
			// Ray's path tracer: light bounces everywhere, the lights and
			// sky sampled along each path (the GPU traces only this).
		TSharedRef<FJsonObject> Integrator = MakeShared<FJsonObject>();
		Integrator->SetStringField(TEXT("method"), TEXT("path"));
		Integrator->SetNumberField(TEXT("bounces"), FMath::Clamp(InOptions.PathBounces, 1, 64));
		Integrator->SetNumberField(TEXT("roulette"), FMath::Clamp(InOptions.PathBounces, 1, 3));
		Settings->SetObjectField(TEXT("integrator"), Integrator);
	}
	else if (InOptions.IndirectBounces > 0)
	{
			// Light bounced between surfaces: each point gathers from the
			// nearby objects that fill the most of its view.
		TSharedRef<FJsonObject> Indirect = MakeShared<FJsonObject>();
		Indirect->SetNumberField(TEXT("bounces"), FMath::Clamp(InOptions.IndirectBounces, 1, 8));
		Indirect->SetNumberField(TEXT("samples"), FMath::Clamp(InOptions.IndirectSamples, 1, 256));
		Indirect->SetNumberField(TEXT("objects"), FMath::Clamp(InOptions.IndirectObjects, 1, 64));
		Indirect->SetNumberField(TEXT("distance"), FMath::Clamp(InOptions.IndirectDistance, 0.01, 1000000.0));
		Settings->SetObjectField(TEXT("indirect"), Indirect);
	}
	Scene->SetObjectField(TEXT("settings"), Settings);

		// The camera: where it is when the shutter opens, moved to where it
		// is when it closes. Unreal's field of view is across.
	const FMinimalViewInfo& Start = bHaveOpen ? OpenView : InView;
	const FVector Position = ToRayPoint(Start.Location);
	const FRotationMatrix Turn(Start.Rotation);
	const double Aspect = (double)InOptions.Width / FMath::Max(1, InOptions.Height);
	const double Vertical = FMath::RadiansToDegrees(2.0 * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(Start.FOV) * 0.5) / Aspect));
	TSharedRef<FJsonObject> Camera = MakeShared<FJsonObject>();

	SetVector(Camera, TEXT("position"), Position);
	SetVector(Camera, TEXT("lookAt"), Position + ToRayDirection(Turn.GetUnitAxis(EAxis::X)));
	SetVector(Camera, TEXT("up"), ToRayDirection(Turn.GetUnitAxis(EAxis::Z)));
	Camera->SetNumberField(TEXT("verticalAngle"), Vertical);
		// A Ray Camera on the camera: Ray's body, lens, medium and filters.
	if (!InRayCamera || !InRayCamera->WriteRayCamera(Camera, InOptions.Width))
	{
		Camera->SetStringField(TEXT("colorModel"), TEXT("srgb"));
	}
	if (bHaveOpen && !InView.Location.Equals(OpenView.Location, 0.01))
	{
		SetVector(Camera, TEXT("move"), ToRayPoint(InView.Location) - Position);
	}
	Scene->SetObjectField(TEXT("camera"), Camera);

		// Lights and the exposure everything is seen at.
	TSharedPtr<FJsonObject> Sky;
	double Exposure = 1.0;

	if (InOptions.bLights)
	{
		Lights(InWorld, InOptions, Position, LightList, Sky, Exposure);
	}
	else
	{
		LastLightCount = 0;
	}

		// What a part of a component wears.
	auto Dress = [&](const TSharedRef<FJsonObject>& InObject, const UPrimitiveComponent* InComponent, int32 InMaterialIndex)
	{
		if (!Materials)
		{
			InObject->SetArrayField(TEXT("materials"), DefaultMaterials());
			return;
		}

		TArray<TSharedPtr<FJsonValue>> Worn;
		TSharedPtr<FJsonObject> Bump;

		Materials->Translate(InComponent->GetMaterial(InMaterialIndex), Exposure, Worn, Bump, InOptions.EmissiveLightSamples);
		InObject->SetArrayField(TEXT("materials"), Worn);
		if (Bump)
		{
			InObject->SetObjectField(TEXT("bump"), Bump);
		}
	};
	auto Declare = [&](const FMeshPart& InPart)
	{
		if (Declared.Contains(InPart.Name))
		{
			return;
		}
		Declared.Add(InPart.Name);

		TSharedRef<FJsonObject> Mesh = MakeShared<FJsonObject>();
		Mesh->SetStringField(TEXT("type"), TEXT("mesh"));
		Mesh->SetStringField(TEXT("name"), InPart.Name);
		Mesh->SetStringField(TEXT("file"), InPart.File);
		Mesh->SetBoolField(TEXT("smooth"), true);
		Mesh->SetBoolField(TEXT("doubleSided"), true);
		Mesh->SetArrayField(TEXT("materials"), DefaultMaterials());
		Prototypes.Add(MakeShared<FJsonValueObject>(Mesh));
	};
	auto Place = [&](const FString& InName, const FTransform& InAt)
	{
		TSharedRef<FJsonObject> Instance = MakeShared<FJsonObject>();
		const FVector Scale = ToRayScale(InAt.GetScale3D().GetAbs());

		Instance->SetStringField(TEXT("type"), TEXT("instance"));
		Instance->SetStringField(TEXT("of"), InName);
		SetVector(Instance, TEXT("scale"), FVector(FMath::Max(Scale.X, 1e-6), FMath::Max(Scale.Y, 1e-6), FMath::Max(Scale.Z, 1e-6)));
		SetVector(Instance, TEXT("rotation"), ToRayRotation(InAt.GetRotation()));
		SetVector(Instance, TEXT("position"), ToRayPoint(InAt.GetLocation()));
		return Instance;
	};

	LastInstanceCount = 0;
	for (const TPair<TPair<const UPrimitiveComponent*, int32>, const UStaticMesh*>& Entry : Meshes)
	{
		const TArray<FMeshPart>& Parts = MeshFiles(Entry.Value, OutError);
		const FTransform& Now = Close[Entry.Key].Transform;
		const FPlacement* Then = Open.Find(Entry.Key);
		const FTransform& At = Then ? Then->Transform : Now;

		for (const FMeshPart& Part : Parts)
		{
			TSharedRef<FJsonObject> Instance = Place(Part.Name, At);

			Declare(Part);
			Dress(Instance, Entry.Key.Key, Part.MaterialIndex);
			LastInstanceCount++;
			if (Then && !SamePlace(At, Now))
			{
					// It moved while the shutter was open: Ray turns it
					// about where it was, then moves it, over the shutter.
				TSharedRef<FJsonObject> Moving = MakeShared<FJsonObject>();
				const FQuat Delta = Now.GetRotation() * At.GetRotation().Inverse();

				Moving->SetStringField(TEXT("type"), TEXT("moving"));
				SetVector(Moving, TEXT("move"), ToRayPoint(Now.GetLocation()) - ToRayPoint(At.GetLocation()));
				SetVector(Moving, TEXT("turn"), ToRayRotation(Delta));
				SetVector(Moving, TEXT("pivot"), ToRayPoint(At.GetLocation()));
				Moving->SetArrayField(TEXT("objects"), { MakeShared<FJsonValueObject>(Instance) });
				Objects.Add(MakeShared<FJsonValueObject>(Moving));
			}
			else
			{
				Objects.Add(MakeShared<FJsonValueObject>(Instance));
			}
		}
	}

		// Skinned meshes as they are posed now, placed where they are.
	for (int32 Index = 0; Index < Skinned.Num(); Index++)
	{
		for (const FMeshPart& Part : SkinnedFiles(Skinned[Index], InFrame, Index))
		{
			TSharedRef<FJsonObject> Instance = Place(Part.Name, Skinned[Index]->GetComponentTransform());

			Declare(Part);
			Dress(Instance, Skinned[Index], Part.MaterialIndex);
			Objects.Add(MakeShared<FJsonValueObject>(Instance));
			LastInstanceCount++;
		}
	}

	if (Sky)
	{
		Scene->SetObjectField(TEXT("environment"), Sky);
	}
	if (LightList.Num() == 0 && !Sky && InOptions.bDefaultLighting)
	{
			// Nothing in the level lights it: a sun from high on the left
			// and a pale sky of Ray's own.
		TSharedRef<FJsonObject> Sun = MakeShared<FJsonObject>();
		Sun->SetStringField(TEXT("type"), TEXT("directional"));
		SetVector(Sun, TEXT("direction"), ToRayDirection(FVector(-0.45, 0.35, -0.82)));
		SetVector(Sun, TEXT("color"), FVector(0.95, 0.92, 0.86));
		LightList.Add(MakeShared<FJsonValueObject>(Sun));
		Scene->SetArrayField(TEXT("background"), JsonVector(FVector(0.55, 0.65, 0.8)));
	}
	else
	{
		Scene->SetArrayField(TEXT("background"), JsonVector(FVector(0.0, 0.0, 0.0)));
	}
	if (Materials)
	{
		OutError += Materials->TakeProblems();
	}

	Scene->SetArrayField(TEXT("prototypes"), Prototypes);
	Scene->SetArrayField(TEXT("objects"), Objects);
	Scene->SetArrayField(TEXT("lights"), LightList);
	bHaveOpen = false;

	TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&OutJson);
	return FJsonSerializer::Serialize(Scene, Writer);
}
