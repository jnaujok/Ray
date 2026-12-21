// Copyright 2026 Jeffrey R. Naujok. Licensed under the Apache License, Version 2.0: https://www.apache.org/licenses/LICENSE-2.0
// Ray Path Tracer: Unreal's materials as Ray's.
//
// Each material is baked once a shot by Unreal's own material baker (the
// MaterialBaking module, as merging actors uses), which renders its graph
// over UV 0 into textures, so any graph comes over as far as UV 0 can carry
// it: base color, metallic, roughness, a tangent-space normal and emissive.
// A property the graph leaves the same everywhere bakes to one pixel and
// comes over as a constant. The textures go into the shot's folder as PPM
// files, and the material becomes a Ray `pbr` (glTF's metallic-roughness
// model, which Unreal's default lit shading also follows), with a `glow` for
// its emissive and a normal-map `bump`. Where the baker isn't there (a cooked
// game), a material instance's "BaseColor", "Color", "Metallic" and
// "Roughness" parameters are read instead, or a grey is used.

#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

class UMaterialInterface;

class FRayMaterials
{
public:
	FRayMaterials(const FString& InDir, int32 InBakeSize, bool bInBake);

	/**
	 * The Ray materials (and a bump, or null) for an Unreal material; InEmissiveScale turns Unreal's emissive
	 * (luminance) into Ray's glow at the scene's exposure; with InGlowSamples, the glow lights the scene too,
	 * with that many shadow rays aimed at it.
	 */
	void Translate(const UMaterialInterface* InMaterial, double InEmissiveScale, TArray<TSharedPtr<FJsonValue>>& OutMaterials,
		TSharedPtr<FJsonObject>& OutBump, int32 InGlowSamples = 0);

	/** Materials baked so far, and why any couldn't be. */
	int32 GetBakedCount() const { return Baked.Num(); }
	FString TakeProblems() { FString Taken = MoveTemp(Problems); Problems.Empty(); return Taken; }

private:
	struct FProperty
	{
		FString File;                 // a texture, or
		FLinearColor Constant = FLinearColor::Black;
		bool bSrgb = false;
		bool bUsed = false;
	};
	struct FBaked
	{
		FProperty BaseColor, Metallic, Roughness, Normal, Emissive;
		float EmissiveScale = 1.0f;
	};

	const FBaked& Bake(const UMaterialInterface* InMaterial);
	bool WritePpm(const FString& InPath, const TArray<FColor>& InPixels, FIntPoint InSize, bool bFlipGreen) const;

	FString Dir;
	int32 BakeSize;
	bool bBake;
	TMap<const UMaterialInterface*, FBaked> Baked;
	FString Problems;
};
