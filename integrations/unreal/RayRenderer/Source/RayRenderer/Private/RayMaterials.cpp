// Copyright 2026 Jeffrey R. Naujok. Licensed under the Apache License, Version 2.0: https://www.apache.org/licenses/LICENSE-2.0
// Ray Path Tracer: Unreal's materials as Ray's.

#include "RayMaterials.h"

#include "HAL/FileManager.h"
#include "Materials/MaterialInstance.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Paths.h"
#include "RayRendererModule.h"

#if WITH_EDITOR
#include "IMaterialBakingModule.h"
#include "MaterialBakingStructures.h"
#include "MaterialPropertyEx.h"
#include "Modules/ModuleManager.h"
#endif

namespace
{
	TArray<TSharedPtr<FJsonValue>> JsonColor(const FLinearColor& InColor)
	{
		return { MakeShared<FJsonValueNumber>(InColor.R), MakeShared<FJsonValueNumber>(InColor.G), MakeShared<FJsonValueNumber>(InColor.B) };
	}

	TSharedRef<FJsonObject> ImageTexture(const FString& InFile, bool bSrgb)
	{
		TSharedRef<FJsonObject> Image = MakeShared<FJsonObject>();
		Image->SetStringField(TEXT("type"), TEXT("image"));
		Image->SetStringField(TEXT("file"), InFile);
		Image->SetBoolField(TEXT("srgb"), bSrgb);
		return Image;
	}
}

FRayMaterials::FRayMaterials(const FString& InDir, int32 InBakeSize, bool bInBake)
	: Dir(InDir)
	, BakeSize(FMath::Clamp(InBakeSize, 16, 4096))
	, bBake(bInBake)
{
}

bool FRayMaterials::WritePpm(const FString& InPath, const TArray<FColor>& InPixels, FIntPoint InSize, bool bFlipGreen) const
{
	TUniquePtr<FArchive> File(IFileManager::Get().CreateFileWriter(*InPath));

	if (!File || InPixels.Num() != InSize.X * InSize.Y)
	{
		return false;
	}

	FTCHARToUTF8 Header(*FString::Printf(TEXT("P6\n%d %d\n255\n"), InSize.X, InSize.Y));
	TArray<uint8> Bytes;

	File->Serialize((void*)Header.Get(), Header.Length());
	Bytes.SetNumUninitialized(InPixels.Num() * 3);
	for (int32 Pixel = 0; Pixel < InPixels.Num(); Pixel++)
	{
		Bytes[Pixel * 3] = InPixels[Pixel].R;
			// Unreal's normal maps point green down the image (DirectX);
			// Ray's up it (OpenGL), and v is turned over on the way.
		Bytes[Pixel * 3 + 1] = bFlipGreen ? 255 - InPixels[Pixel].G : InPixels[Pixel].G;
		Bytes[Pixel * 3 + 2] = InPixels[Pixel].B;
	}
	File->Serialize(Bytes.GetData(), Bytes.Num());
	return File->Close();
}

const FRayMaterials::FBaked& FRayMaterials::Bake(const UMaterialInterface* InMaterial)
{
	if (const FBaked* Found = Baked.Find(InMaterial))
	{
		return *Found;
	}

	FBaked Result;

	Result.BaseColor.Constant = FLinearColor(0.5f, 0.5f, 0.5f);
	Result.BaseColor.bUsed = true;
	Result.Roughness.Constant = FLinearColor(0.5f, 0.5f, 0.5f);
	Result.Roughness.bUsed = true;
	Result.Metallic.bUsed = true;

	bool bDone = false;

#if WITH_EDITOR
	if (bBake && InMaterial)
	{
		IMaterialBakingModule& Baker = FModuleManager::LoadModuleChecked<IMaterialBakingModule>("MaterialBaking");
		FMaterialData Material;
		FMeshData Mesh;
		TArray<FBakeOutput> Output;
		const EMaterialProperty Properties[] = { MP_BaseColor, MP_Metallic, MP_Roughness, MP_Normal, MP_EmissiveColor };

		Baker.SetLinearBake(true);
		Baker.SetEmissiveHDR(false);
		Material.Material = const_cast<UMaterialInterface*>(InMaterial);
		for (EMaterialProperty Property : Properties)
		{
			Material.PropertySizes.Add(Property, FIntPoint(BakeSize, BakeSize));
		}
		Material.bPerformBorderSmear = true;
		Material.bPerformShrinking = true;
			// No mesh: the baker renders the material over a quad, UV 0
			// from 0 to 1.
		Mesh.TextureCoordinateBox = FBox2D(FVector2D(0.0, 0.0), FVector2D(1.0, 1.0));
		Baker.BakeMaterials({ &Material }, { &Mesh }, Output);

		if (Output.Num() == 1)
		{
			const int32 Index = Baked.Num();
			FProperty* Targets[] = { &Result.BaseColor, &Result.Metallic, &Result.Roughness, &Result.Normal, &Result.Emissive };
			const TCHAR* Names[] = { TEXT("color"), TEXT("metallic"), TEXT("roughness"), TEXT("normal"), TEXT("emissive") };

			for (int32 Which = 0; Which < UE_ARRAY_COUNT(Properties); Which++)
			{
				const TArray<FColor>* Pixels = Output[0].PropertyData.Find(Properties[Which]);
				const FIntPoint* Size = Output[0].PropertySizes.Find(Properties[Which]);
				FProperty& Target = *Targets[Which];

				if (!Pixels || !Size || Pixels->Num() == 0)
				{
					Target.bUsed = (Which < 3);
					continue;
				}
				Target.bUsed = true;
				Target.bSrgb = !Baker.IsLinearBake(FMaterialPropertyEx(Properties[Which]));
				if (Size->X * Size->Y == 1)
				{
					const FColor Pixel = (*Pixels)[0];

					Target.Constant = Target.bSrgb ? FLinearColor::FromSRGBColor(Pixel) : FLinearColor(Pixel.R / 255.0f, Pixel.G / 255.0f, Pixel.B / 255.0f);
					if (Properties[Which] == MP_Normal)
					{
						Target.bUsed = false;  // flat
					}
				}
				else
				{
					Target.File = FPaths::Combine(Dir, FString::Printf(TEXT("material%d_%s.ppm"), Index, Names[Which]));
					if (!WritePpm(Target.File, *Pixels, *Size, Properties[Which] == MP_Normal))
					{
						Problems += FString::Printf(TEXT("couldn't write %s. "), *Target.File);
						Target.File.Empty();
					}
				}
			}
			Result.EmissiveScale = Output[0].EmissiveScale;
			if (Result.Emissive.File.IsEmpty() && Result.Emissive.Constant.GetMax() <= 0.0f)
			{
				Result.Emissive.bUsed = false;
			}
			bDone = true;
		}
		else
		{
			Problems += FString::Printf(TEXT("Unreal couldn't bake %s; its parameters are read instead. "), *InMaterial->GetName());
		}
	}
#endif

	if (!bDone && InMaterial)
	{
			// A material instance's usual parameters, where there are any.
		FLinearColor Color;
		float Value;
		FHashedMaterialParameterInfo BaseColor(TEXT("BaseColor")), ColorName(TEXT("Color")), Metallic(TEXT("Metallic")), Roughness(TEXT("Roughness"));

		if (InMaterial->GetVectorParameterValue(BaseColor, Color) || InMaterial->GetVectorParameterValue(ColorName, Color))
		{
			Result.BaseColor.Constant = Color;
		}
		if (InMaterial->GetScalarParameterValue(Metallic, Value))
		{
			Result.Metallic.Constant = FLinearColor(Value, Value, Value);
		}
		if (InMaterial->GetScalarParameterValue(Roughness, Value))
		{
			Result.Roughness.Constant = FLinearColor(Value, Value, Value);
		}
	}
	return Baked.Add(InMaterial, Result);
}

void FRayMaterials::Translate(const UMaterialInterface* InMaterial, double InEmissiveScale, TArray<TSharedPtr<FJsonValue>>& OutMaterials,
	TSharedPtr<FJsonObject>& OutBump, int32 InGlowSamples)
{
	const FBaked& Material = Bake(InMaterial);
	TSharedRef<FJsonObject> Pbr = MakeShared<FJsonObject>();

	OutMaterials.Reset();
	OutBump.Reset();
	Pbr->SetStringField(TEXT("type"), TEXT("pbr"));
	if (!Material.BaseColor.File.IsEmpty())
	{
		Pbr->SetObjectField(TEXT("color"), ImageTexture(Material.BaseColor.File, Material.BaseColor.bSrgb));
	}
	else
	{
		Pbr->SetArrayField(TEXT("color"), JsonColor(Material.BaseColor.Constant));
	}

		// A number from a texture: its red, as glTF's channels are read.
	auto Scalar = [&Pbr](const TCHAR* InKey, const FProperty& InProperty)
	{
		if (!InProperty.File.IsEmpty())
		{
			TSharedRef<FJsonObject> Map = MakeShared<FJsonObject>();
			Map->SetObjectField(TEXT("texture"), ImageTexture(InProperty.File, InProperty.bSrgb));
			Map->SetStringField(TEXT("channel"), TEXT("red"));
			Pbr->SetObjectField(InKey, Map);
		}
		else
		{
			Pbr->SetNumberField(InKey, FMath::Clamp(InProperty.Constant.R, 0.0f, 1.0f));
		}
	};
	Scalar(TEXT("metallic"), Material.Metallic);
	Scalar(TEXT("roughness"), Material.Roughness);
	OutMaterials.Add(MakeShared<FJsonValueObject>(Pbr));

	if (Material.Emissive.bUsed && InEmissiveScale > 0.0)
	{
		TSharedRef<FJsonObject> Glow = MakeShared<FJsonObject>();
		Glow->SetStringField(TEXT("type"), TEXT("glow"));
		if (!Material.Emissive.File.IsEmpty())
		{
			Glow->SetObjectField(TEXT("color"), ImageTexture(Material.Emissive.File, Material.Emissive.bSrgb));
		}
		else
		{
			Glow->SetArrayField(TEXT("color"), JsonColor(Material.Emissive.Constant));
		}
		Glow->SetNumberField(TEXT("intensity"), FMath::Clamp(Material.EmissiveScale * InEmissiveScale, 0.0, 1000000.0));
		if (InGlowSamples > 0)
		{
				// A lamp of its own shape: shadow rays aimed at its faces.
			Glow->SetNumberField(TEXT("samples"), FMath::Min(InGlowSamples, 256));
		}
		OutMaterials.Add(MakeShared<FJsonValueObject>(Glow));
	}
	if (!Material.Normal.File.IsEmpty())
	{
		OutBump = MakeShared<FJsonObject>();
		OutBump->SetObjectField(TEXT("texture"), ImageTexture(Material.Normal.File, false));
		OutBump->SetStringField(TEXT("mode"), TEXT("normal"));
	}
}
