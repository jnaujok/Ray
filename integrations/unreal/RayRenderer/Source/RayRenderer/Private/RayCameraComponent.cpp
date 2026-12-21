// Copyright 2026 Jeffrey R. Naujok. Licensed under the Apache License, Version 2.0: https://www.apache.org/licenses/LICENSE-2.0
// Ray Path Tracer: Ray's own cameras on Unreal's.

#include "RayCameraComponent.h"

#include "CineCameraComponent.h"
#include "GameFramework/Actor.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "RayCoreApi.h"
#include "RayRendererModule.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
	TArray<FString> Catalog(int InCatalog, bool bWithNone)
	{
		TArray<FString> Names;

		if (bWithNone)
		{
			Names.Add(FString());
		}
		if (FRayRendererModule::IsRayCoreLoaded())
		{
			const int Count = ray_catalog_count(InCatalog);

			for (int Index = 0; Index < Count; Index++)
			{
				Names.Add(UTF8_TO_TCHAR(ray_catalog_name(InCatalog, Index)));
			}
		}
		return Names;
	}
}

TArray<FString> URayCameraComponent::GetBodyOptions() const { return Catalog(RAY_CATALOG_BODIES, true); }
TArray<FString> URayCameraComponent::GetLensOptions() const { return Catalog(RAY_CATALOG_LENSES, true); }
TArray<FString> URayCameraComponent::GetAttachmentOptions() const { return Catalog(RAY_CATALOG_ATTACHMENTS, true); }
TArray<FString> URayCameraComponent::GetFilmOptions() const { return Catalog(RAY_CATALOG_FILM_STOCKS, false); }
TArray<FString> URayCameraComponent::GetSensorOptions() const { return Catalog(RAY_CATALOG_SENSORS, false); }
TArray<FString> URayCameraComponent::GetTubeOptions() const { return Catalog(RAY_CATALOG_TUBES, false); }
TArray<FString> URayCameraComponent::GetFilterOptions() const { return Catalog(RAY_CATALOG_FILTERS, false); }

bool URayCameraComponent::WriteRayCamera(const TSharedRef<FJsonObject>& InCamera, int32 InFrameWidth) const
{
	const UCineCameraComponent* Cine = GetOwner() ? GetOwner()->FindComponentByClass<UCineCameraComponent>() : nullptr;
	const bool bLens = !Lens.IsEmpty() || !Body.IsEmpty();
	bool bColorModel = false;

	if (!Body.IsEmpty())
	{
		InCamera->SetStringField(TEXT("body"), Body);
	}
	if (bLens)
	{
			// A lens object: with no prescription it keeps the body's.
		TSharedRef<FJsonObject> Glass = MakeShared<FJsonObject>();
		const float Aperture = bFollowCineCamera ? (Cine ? Cine->CurrentAperture : 0.0f) : FNumber;
		const float Focus = bFollowCineCamera ? (Cine ? Cine->CurrentFocusDistance : 0.0f) : FocusDistance;

		if (!Lens.IsEmpty())
		{
			Glass->SetStringField(TEXT("prescription"), Lens);
		}
		if (!Attachment.IsEmpty())
		{
			Glass->SetStringField(TEXT("attachment"), Attachment);
		}
		if (Aperture > 0.0f)
		{
			Glass->SetNumberField(TEXT("fNumber"), Aperture);
		}
		if (Focus > 0.0f)
		{
			Glass->SetNumberField(TEXT("focusDistance"), Focus * 0.01);    // centimeters to Ray's meters
		}
		if (Body.IsEmpty() && Cine)
		{
				// The Cine Camera's filmback is the film's width.
			Glass->SetNumberField(TEXT("sensorWidth"), Cine->Filmback.SensorWidth);
		}
		Glass->SetNumberField(TEXT("millimetersPerUnit"), 1000.0);
		if (Blades > 0)
		{
			Glass->SetNumberField(TEXT("blades"), FMath::Clamp(Blades, 3, 64));
		}

		static const TCHAR* Coatings[] = { TEXT("none"), TEXT("uncoated"), TEXT("single"), TEXT("multi") };

		if (Coating != ERayCoating::None)
		{
			Glass->SetStringField(TEXT("coating"), Coatings[(int32)Coating]);
			if (Ghosts > 0.0f)
			{
				Glass->SetNumberField(TEXT("ghosts"), FMath::Clamp(Ghosts, 0.0f, 0.5f));
			}
			if (bFlare)
			{
				Glass->SetObjectField(TEXT("flare"), MakeShared<FJsonObject>());
			}
		}
		InCamera->SetObjectField(TEXT("lens"), Glass);
	}

	if (Medium != ERayMedium::Default)
	{
		TSharedRef<FJsonObject> Model = MakeShared<FJsonObject>();
		const double Stops = FMath::Pow(2.0, (double)ExposureStops);

		switch (Medium)
		{
			case ERayMedium::Film:
				Model->SetStringField(TEXT("type"), TEXT("film"));
				Model->SetStringField(TEXT("stock"), FilmStock);
				Model->SetNumberField(TEXT("shutter"), 0.004 * Stops);
				{
						// The print's layers, written only when changed, so a
						// black and white stock (which has none) stays valid.
					const TPair<const TCHAR*, float> Layers[] = { { TEXT("cyan"), PrintCyan }, { TEXT("magenta"), PrintMagenta },
					                                              { TEXT("yellow"), PrintYellow }, { TEXT("key"), PrintKey } };
					bool bRemixed = false;
					for (const TPair<const TCHAR*, float>& Layer : Layers)
					{
						if (Layer.Value != 1.0f)
						{
							Model->SetNumberField(Layer.Key, FMath::Clamp((double)Layer.Value, 0.0, 4.0));
							bRemixed = true;
						}
					}
						// The lab's processes, likewise only when on.
					struct FLab { const TCHAR* Name; float Value; float Off; float High; };
					const FLab Lab[] = { { TEXT("flash"), LabFlash, 0.0f, 1.0f }, { TEXT("printerRed"), PrinterRed, 25.0f, 50.0f },
					                     { TEXT("printerGreen"), PrinterGreen, 25.0f, 50.0f }, { TEXT("printerBlue"), PrinterBlue, 25.0f, 50.0f },
					                     { TEXT("bleachBypass"), LabBleachBypass, 0.0f, 1.0f }, { TEXT("enr"), LabEnr, 0.0f, 1.0f },
					                     { TEXT("cross"), LabCross, 0.0f, 1.0f } };
					for (const FLab& Process : Lab)
					{
						if (Process.Value != Process.Off)
						{
							Model->SetNumberField(Process.Name, FMath::Clamp((double)Process.Value, 0.0, (double)Process.High));
							bRemixed = true;
						}
					}
					if (bRemixed)
					{
							// Say what the film was given (test_mrq.sh checks it).
						FString Text;
						TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
							TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text);
						FJsonSerializer::Serialize(Model, Writer);
						UE_LOG(LogRayRenderer, Log, TEXT("Ray Camera film: %s"), *Text);
					}
				}
				break;
			case ERayMedium::Sensor:
				Model->SetStringField(TEXT("type"), TEXT("sensor"));
				Model->SetStringField(TEXT("sensor"), Sensor);
				Model->SetNumberField(TEXT("shutter"), 0.008 * Stops);
				break;
			default:
				Model->SetStringField(TEXT("type"), TEXT("tube"));
				Model->SetStringField(TEXT("tube"), Tube);
				Model->SetNumberField(TEXT("shutter"), (1.0 / 50.0) * Stops);
				break;
		}
			// The exposure stays the medium's own (its f-stop, not the lens's
			// aperture, which sets only the depth of field), so opening the
			// lens up doesn't wash the picture out; Exposure Stops moves it.
		InCamera->SetObjectField(TEXT("colorModel"), Model);
		bColorModel = true;
	}
	else if (!Body.IsEmpty())
	{
		bColorModel = true;    // the body's medium
	}

	if (Filters.Num() > 0)
	{
		TArray<TSharedPtr<FJsonValue>> List;

		for (const FString& Name : Filters)
		{
			if (!Name.IsEmpty())
			{
				TSharedRef<FJsonObject> Filter = MakeShared<FJsonObject>();
				Filter->SetStringField(TEXT("filter"), Name);
				List.Add(MakeShared<FJsonValueObject>(Filter));
			}
		}
		if (List.Num() > 0)
		{
			InCamera->SetArrayField(TEXT("filters"), List);
		}
	}
	return bColorModel;
}
