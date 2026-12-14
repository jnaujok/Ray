// Ray Path Tracer: builds a Ray scene from the level, as MRQ evaluates each frame.

#include "RaySceneExtractor.h"

#include "Components/InstancedStaticMeshComponent.h"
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

FString FRaySceneExtractor::MeshFile(const UStaticMesh* InMesh, FString& OutError)
{
	if (const FString* Found = MeshFiles.Find(InMesh))
	{
		return *Found;
	}
	if (Unreadable.Contains(InMesh))
	{
		return FString();
	}

	const FStaticMeshRenderData* RenderData = InMesh->GetRenderData();
	const FStaticMeshLODResources* LOD = (RenderData && RenderData->LODResources.Num() > 0) ? &RenderData->LODResources[0] : nullptr;

	if (!LOD || !LOD->VertexBuffers.PositionVertexBuffer.GetVertexData() || LOD->IndexBuffer.GetIndexDataSize() == 0)
	{
		OutError += FString::Printf(TEXT("%s's vertices can't be read (turn on Allow CPU Access in a cooked build); it is left out. "),
			*InMesh->GetName());
		Unreadable.Add(InMesh);
		return FString();
	}

	const int32 Vertices = LOD->VertexBuffers.PositionVertexBuffer.GetNumVertices();
	TArray<FVector3f> Positions, Normals;
	TArray<FVector2f> UVs;
	TArray<uint32> Indices;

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

	const FString Path = FPaths::Combine(CacheDir, FString::Printf(TEXT("mesh%d.ply"), MeshFiles.Num()));

	if (!WritePly(Path, Positions, Normals, UVs, Indices))
	{
		OutError += FString::Printf(TEXT("couldn't write %s. "), *Path);
		Unreadable.Add(InMesh);
		return FString();
	}
	MeshFiles.Add(InMesh, Path);
	return Path;
}

FString FRaySceneExtractor::SkinnedFile(const USkinnedMeshComponent* InComponent, int32 InFrame, int32 InIndex)
{
	FSkeletalMeshRenderData* RenderData = InComponent->GetSkeletalMeshRenderData();

	if (!RenderData || RenderData->LODRenderData.Num() == 0)
	{
		return FString();
	}

	TArray<FFinalSkinVertex> Skinned;
	TArray<uint32> Indices;

	InComponent->GetCPUSkinnedVertices(Skinned, 0);
	RenderData->LODRenderData[0].MultiSizeIndexContainer.GetIndexBuffer(Indices);
	if (Skinned.Num() == 0 || Indices.Num() == 0)
	{
		return FString();
	}

	TArray<FVector3f> Positions, Normals;
	TArray<FVector2f> UVs;

	Positions.Reserve(Skinned.Num());
	Normals.Reserve(Skinned.Num());
	UVs.Reserve(Skinned.Num());
	for (const FFinalSkinVertex& Vertex : Skinned)
	{
		Positions.Add(Vertex.Position);
		Normals.Add(Vertex.TangentZ.ToFVector3f());
		UVs.Add(FVector2f(Vertex.U, Vertex.V));
	}

	const FString Path = FPaths::Combine(CacheDir, FString::Printf(TEXT("skinned%d_%d.ply"), InIndex, InFrame));

	return WritePly(Path, Positions, Normals, UVs, Indices) ? Path : FString();
}

void FRaySceneExtractor::CaptureOpen(UWorld* InWorld, const FMinimalViewInfo& InView)
{
	Open.Reset();
	Gather(InWorld, Open, nullptr, nullptr);
	OpenView = InView;
	bHaveOpen = true;
}

bool FRaySceneExtractor::BuildFrame(UWorld* InWorld, const FMinimalViewInfo& InView, int32 InFrame, const FRaySceneOptions& InOptions,
	FString& OutJson, FString& OutError)
{
	TMap<TPair<const UPrimitiveComponent*, int32>, FPlacement> Close;
	TMap<TPair<const UPrimitiveComponent*, int32>, const UStaticMesh*> Meshes;
	TArray<const USkinnedMeshComponent*> Skinned;

	Gather(InWorld, Close, &Meshes, &Skinned);

	TSharedRef<FJsonObject> Scene = MakeShared<FJsonObject>();
	TArray<TSharedPtr<FJsonValue>> Prototypes, Objects, Lights;
	TMap<const UStaticMesh*, FString> Names;

	Scene->SetStringField(TEXT("format"), TEXT("Ray scene"));
	Scene->SetNumberField(TEXT("version"), 3);

	TSharedRef<FJsonObject> Settings = MakeShared<FJsonObject>();
	Settings->SetNumberField(TEXT("imageWidth"), InOptions.Width);
	Settings->SetNumberField(TEXT("imageHeight"), InOptions.Height);
	Settings->SetNumberField(TEXT("maximumDepth"), InOptions.MaxDepth);
	Settings->SetNumberField(TEXT("depthThreshold"), 0.01);
	Scene->SetObjectField(TEXT("settings"), Settings);

		// The camera: where it is when the shutter closes, moved there from
		// where it was when it opened. Unreal's field of view is across.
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
	Camera->SetStringField(TEXT("colorModel"), TEXT("srgb"));
	if (bHaveOpen && !InView.Location.Equals(OpenView.Location, 0.01))
	{
		SetVector(Camera, TEXT("move"), ToRayPoint(InView.Location) - Position);
	}
	Scene->SetObjectField(TEXT("camera"), Camera);

	LastInstanceCount = 0;
	for (const TPair<TPair<const UPrimitiveComponent*, int32>, const UStaticMesh*>& Entry : Meshes)
	{
		const FString File = MeshFile(Entry.Value, OutError);

		if (File.IsEmpty())
		{
			continue;
		}

		FString* Name = Names.Find(Entry.Value);

		if (!Name)
		{
			Name = &Names.Add(Entry.Value, FString::Printf(TEXT("ue_mesh_%d"), Names.Num()));

			TSharedRef<FJsonObject> Mesh = MakeShared<FJsonObject>();
			Mesh->SetStringField(TEXT("type"), TEXT("mesh"));
			Mesh->SetStringField(TEXT("name"), *Name);
			Mesh->SetStringField(TEXT("file"), File);
			Mesh->SetBoolField(TEXT("smooth"), true);
			Mesh->SetBoolField(TEXT("doubleSided"), true);
			Mesh->SetArrayField(TEXT("materials"), DefaultMaterials());
			Prototypes.Add(MakeShared<FJsonValueObject>(Mesh));
		}

		const FTransform& Now = Close[Entry.Key].Transform;
		const FPlacement* Then = Open.Find(Entry.Key);
		const FTransform& At = Then ? Then->Transform : Now;
		TSharedRef<FJsonObject> Instance = MakeShared<FJsonObject>();
		const FVector Scale = ToRayScale(At.GetScale3D().GetAbs());

		Instance->SetStringField(TEXT("type"), TEXT("instance"));
		Instance->SetStringField(TEXT("of"), *Name);
		SetVector(Instance, TEXT("scale"), FVector(FMath::Max(Scale.X, 1e-6), FMath::Max(Scale.Y, 1e-6), FMath::Max(Scale.Z, 1e-6)));
		SetVector(Instance, TEXT("rotation"), ToRayRotation(At.GetRotation()));
		SetVector(Instance, TEXT("position"), ToRayPoint(At.GetLocation()));
		LastInstanceCount++;

		if (Then && !SamePlace(At, Now))
		{
				// It moved while the shutter was open: Ray turns it about
				// where it was, then moves it, over the shutter.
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

		// Skinned meshes as they are posed now, placed where they are.
	for (int32 Index = 0; Index < Skinned.Num(); Index++)
	{
		const FString File = SkinnedFile(Skinned[Index], InFrame, Index);

		if (File.IsEmpty())
		{
			continue;
		}

		const FTransform Transform = Skinned[Index]->GetComponentTransform();
		const FString Name = FString::Printf(TEXT("ue_skinned_%d"), Index);
		TSharedRef<FJsonObject> Mesh = MakeShared<FJsonObject>();
		const FVector Scale = ToRayScale(Transform.GetScale3D().GetAbs());

		Mesh->SetStringField(TEXT("type"), TEXT("mesh"));
		Mesh->SetStringField(TEXT("name"), Name);
		Mesh->SetStringField(TEXT("file"), File);
		Mesh->SetBoolField(TEXT("smooth"), true);
		Mesh->SetBoolField(TEXT("doubleSided"), true);
		Mesh->SetArrayField(TEXT("materials"), DefaultMaterials());
		Prototypes.Add(MakeShared<FJsonValueObject>(Mesh));

		TSharedRef<FJsonObject> Instance = MakeShared<FJsonObject>();
		Instance->SetStringField(TEXT("type"), TEXT("instance"));
		Instance->SetStringField(TEXT("of"), Name);
		SetVector(Instance, TEXT("scale"), FVector(FMath::Max(Scale.X, 1e-6), FMath::Max(Scale.Y, 1e-6), FMath::Max(Scale.Z, 1e-6)));
		SetVector(Instance, TEXT("rotation"), ToRayRotation(Transform.GetRotation()));
		SetVector(Instance, TEXT("position"), ToRayPoint(Transform.GetLocation()));
		Objects.Add(MakeShared<FJsonValueObject>(Instance));
		LastInstanceCount++;
	}

	if (InOptions.bDefaultLighting)
	{
			// Until lights are translated (0.36.4): a sun from high on the
			// left behind the camera's usual side, and a pale sky.
		TSharedRef<FJsonObject> Sun = MakeShared<FJsonObject>();
		Sun->SetStringField(TEXT("type"), TEXT("directional"));
		SetVector(Sun, TEXT("direction"), ToRayDirection(FVector(-0.45, 0.35, -0.82)));
		SetVector(Sun, TEXT("color"), FVector(0.95, 0.92, 0.86));
		Lights.Add(MakeShared<FJsonValueObject>(Sun));
		Scene->SetArrayField(TEXT("background"), JsonVector(FVector(0.55, 0.65, 0.8)));
	}

	Scene->SetArrayField(TEXT("prototypes"), Prototypes);
	Scene->SetArrayField(TEXT("objects"), Objects);
	Scene->SetArrayField(TEXT("lights"), Lights);
	bHaveOpen = false;

	TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&OutJson);
	return FJsonSerializer::Serialize(Scene, Writer);
}
