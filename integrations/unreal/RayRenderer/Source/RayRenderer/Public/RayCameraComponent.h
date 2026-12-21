// Copyright 2026 Jeffrey R. Naujok. Licensed under the Apache License, Version 2.0: https://www.apache.org/licenses/LICENSE-2.0
// Ray Path Tracer: Ray's own cameras on Unreal's.
//
// Added to a Cine Camera actor (or any camera the shot cuts to), this
// component has the Ray pass see through one of Ray's camera bodies, real
// lenses and films instead of an ideal pinhole into linear light: a body (the
// Apollo Hasselblads, the Mitchell BNC, the view cameras, the Polaroids, the
// studio television cameras), which brings its lens, format and medium; or a
// lens prescription of its own (the Zeiss Apollo lenses, the historic
// lenses), with an anamorphic or other attachment, its iris, coating, ghosts
// and flare; and a film stock, sensor or camera tube, with Wratten filters.
// The choices are filled from RayCore's own catalogs. Focus distance and
// aperture follow the Cine Camera, so Sequencer animates focus pulls. A real
// lens frames by its own focal length on the film, not by the Cine Camera's
// field of view. The film's look reaches MRQ's output with the Ray pass's
// Apply Ray Color Model on.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Dom/JsonObject.h"

#include "RayCameraComponent.generated.h"

/** What the picture is recorded on. */
UENUM(BlueprintType)
enum class ERayMedium : uint8
{
	/** The body's own medium, or with no body, plain sRGB. */
	Default UMETA(DisplayName = "Body's own (or sRGB)"),
	/** A film stock or plate, developed as Ray develops it (grain, halation, the stock's colors). */
	Film UMETA(DisplayName = "Film stock"),
	/** A digital camera's sensor (noise, blooming, the Bayer mosaic). */
	Sensor UMETA(DisplayName = "Sensor"),
	/** A television camera tube (its lag, halo and the line standard). */
	Tube UMETA(DisplayName = "Camera tube"),
};

/** What the lens's glass surfaces reflect. */
UENUM(BlueprintType)
enum class ERayCoating : uint8
{
	None UMETA(DisplayName = "None (an ideal lens)"),
	Uncoated UMETA(DisplayName = "Uncoated"),
	Single UMETA(DisplayName = "Single-coated"),
	Multi UMETA(DisplayName = "Multi-coated"),
};

UCLASS(ClassGroup = (Rendering), meta = (BlueprintSpawnableComponent, DisplayName = "Ray Camera"))
class RAYRENDERER_API URayCameraComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** A Ray camera body; it brings its lens, film format and medium unless they're given below. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray Camera", meta = (GetOptions = "GetBodyOptions"))
	FString Body;

	/** A Ray lens prescription; empty keeps the body's lens, or with no body the Cine Camera's ideal lens. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray Camera|Lens", meta = (GetOptions = "GetLensOptions"))
	FString Lens;

	/** An afocal attachment in front of the lens (an anamorphic, a wide-angle or tele adapter). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray Camera|Lens", meta = (GetOptions = "GetAttachmentOptions"))
	FString Attachment;

	/** Focus and aperture follow the Cine Camera's (its current focus distance and aperture), so Sequencer animates them. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray Camera|Lens")
	bool bFollowCineCamera = true;

	/** The aperture when not following the Cine Camera; 0 is wide open. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray Camera|Lens", meta = (EditCondition = "!bFollowCineCamera", ClampMin = "0"))
	float FNumber = 0.0f;

	/** The focus distance in centimeters when not following the Cine Camera; 0 focuses on what the camera looks at. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray Camera|Lens", meta = (EditCondition = "!bFollowCineCamera", ClampMin = "0"))
	float FocusDistance = 0.0f;

	/** The iris's blades (3 to 64; 0 a round opening), which shape out-of-focus highlights stopped down. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray Camera|Lens", meta = (ClampMin = "0", ClampMax = "64"))
	int32 Blades = 0;

	/** What the glass surfaces reflect, for ghosts and flare. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray Camera|Lens")
	ERayCoating Coating = ERayCoating::None;

	/** The share of camera rays traced as ghosts (0 to 0.5), bouncing between the lens's surfaces; needs a coating. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray Camera|Lens", meta = (ClampMin = "0", ClampMax = "0.5"))
	float Ghosts = 0.0f;

	/** Trace lens flare from the lights through the lens's glass; needs a coating. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray Camera|Lens")
	bool bFlare = false;

	/** What the picture is recorded on. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray Camera|Medium")
	ERayMedium Medium = ERayMedium::Default;

	/** The film stock or plate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray Camera|Medium", meta = (GetOptions = "GetFilmOptions", EditCondition = "Medium == ERayMedium::Film"))
	FString FilmStock = TEXT("ektachrome-ms");

	/** A color print's cyan dye (from the red record), as a share of the stock's own: below 1 warmer and redder, above 1 deeper cyans. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray Camera|Medium|Print Layers", meta = (DisplayName = "Cyan", ClampMin = "0", ClampMax = "4", UIMin = "0", UIMax = "2", EditCondition = "Medium == ERayMedium::Film"))
	float PrintCyan = 1.0f;

	/** A color print's magenta dye (from the green record), as a share of the stock's own. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray Camera|Medium|Print Layers", meta = (DisplayName = "Magenta", ClampMin = "0", ClampMax = "4", UIMin = "0", UIMax = "2", EditCondition = "Medium == ERayMedium::Film"))
	float PrintMagenta = 1.0f;

	/** A color print's yellow dye (from the blue record), as a share of the stock's own. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray Camera|Medium|Print Layers", meta = (DisplayName = "Yellow", ClampMin = "0", ClampMax = "4", UIMin = "0", UIMax = "2", EditCondition = "Medium == ERayMedium::Film"))
	float PrintYellow = 1.0f;

	/** A dye-transfer print's silver key (Technicolor's), as a share of the stock's own: 0 leaves it out, more deepens the shadows. No effect on stocks without a key. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray Camera|Medium|Print Layers", meta = (DisplayName = "Silver Key", ClampMin = "0", ClampMax = "4", UIMin = "0", UIMax = "3", EditCondition = "Medium == ERayMedium::Film"))
	float PrintKey = 1.0f;

	/** Pre-flashing: a faint even exposure before the picture, as a share of mid gray's (0.05 to 0.2 is usual), lifting the shadows and softening their contrast. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray Camera|Medium|Lab", meta = (DisplayName = "Pre-Flash", ClampMin = "0", ClampMax = "1", UIMin = "0", UIMax = "0.3", EditCondition = "Medium == ERayMedium::Film"))
	float LabFlash = 0.0f;

	/** Printer lights (print timing), in points: 25 is the lab's neutral, and each point up prints that color 0.025 log exposure denser (12 points a stop). Raise red for a cooler print, blue for a warmer one. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray Camera|Medium|Lab", meta = (DisplayName = "Printer Light Red", ClampMin = "0", ClampMax = "50", UIMin = "13", UIMax = "37", EditCondition = "Medium == ERayMedium::Film"))
	float PrinterRed = 25.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray Camera|Medium|Lab", meta = (DisplayName = "Printer Light Green", ClampMin = "0", ClampMax = "50", UIMin = "13", UIMax = "37", EditCondition = "Medium == ERayMedium::Film"))
	float PrinterGreen = 25.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray Camera|Medium|Lab", meta = (DisplayName = "Printer Light Blue", ClampMin = "0", ClampMax = "50", UIMin = "13", UIMax = "37", EditCondition = "Medium == ERayMedium::Film"))
	float PrinterBlue = 25.0f;

	/** Bleach bypass (skip bleach), 0 to 1: silver left beside the dyes, for dense blacks, more contrast and muted colors. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray Camera|Medium|Lab", meta = (DisplayName = "Bleach Bypass", ClampMin = "0", ClampMax = "1", EditCondition = "Medium == ERayMedium::Film"))
	float LabBleachBypass = 0.0f;

	/** ENR (Technicolor's partial bleach bypass), 0 to 1: silver kept mostly in the shadows, deepening them while the highlights keep their color. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray Camera|Medium|Lab", meta = (DisplayName = "ENR", ClampMin = "0", ClampMax = "1", EditCondition = "Medium == ERayMedium::Film"))
	float LabEnr = 0.0f;

	/** Cross-processing, 0 to 1: a slide film developed as a negative, steep and garish, its highlights yellow-green and its shadows blue. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray Camera|Medium|Lab", meta = (DisplayName = "Cross-Process", ClampMin = "0", ClampMax = "1", EditCondition = "Medium == ERayMedium::Film"))
	float LabCross = 0.0f;

	/** The sensor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray Camera|Medium", meta = (GetOptions = "GetSensorOptions", EditCondition = "Medium == ERayMedium::Sensor"))
	FString Sensor = TEXT("ccd");

	/** The camera tube. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray Camera|Medium", meta = (GetOptions = "GetTubeOptions", EditCondition = "Medium == ERayMedium::Tube"))
	FString Tube = TEXT("image-orthicon");

	/** Exposure for a film, sensor or tube, in stops more (or, negative, less) than its own (the shutter held open longer or shorter). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray Camera|Medium", meta = (UIMin = "-6", UIMax = "6"))
	float ExposureStops = 0.0f;

	/** Filters over the lens, in order (Kodak Wratten gelatins and the rest of Ray's table). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ray Camera|Medium", meta = (GetOptions = "GetFilterOptions"))
	TArray<FString> Filters;

	UFUNCTION() TArray<FString> GetBodyOptions() const;
	UFUNCTION() TArray<FString> GetLensOptions() const;
	UFUNCTION() TArray<FString> GetAttachmentOptions() const;
	UFUNCTION() TArray<FString> GetFilmOptions() const;
	UFUNCTION() TArray<FString> GetSensorOptions() const;
	UFUNCTION() TArray<FString> GetTubeOptions() const;
	UFUNCTION() TArray<FString> GetFilterOptions() const;

	/**
	 * Writes this camera into Ray's scene camera: its body, lens (with focus and aperture from the Cine Camera on the
	 * same actor, if any, in Ray's meters), medium and filters. Returns whether it set the color model.
	 */
	bool WriteRayCamera(const TSharedRef<FJsonObject>& InCamera, int32 InFrameWidth) const;
};
