#include "Globals.h"

#include "RayCoreApi.h"
#include "Camera.h"
#include "Denoise.h"
#include "FilmColorModel.h"
#include "Filters.h"
#include "Lens.h"
#include "SensorColorModel.h"
#include "TubeColorModel.h"
#include "FrameRenderer.h"
#include "RenderBackend.h"
#include "Scene.h"

#include <memory>
#include <new>
#include <string>

#ifndef RAY_RELEASE
    #define RAY_RELEASE "unknown"
#endif

struct RayRenderer
{
    std::unique_ptr<CFrameRenderer> pRenderer;
    std::unique_ptr<CScene>         pScene;
    SFrameOutput                    oOutput;
    RayFrame                        oFrame;
    std::string                     strError;
};

namespace
{
        // Points a RayFrame at a frame's buffers.
    void Describe( const SFrameOutput &oOutput, RayFrame &oFrame )
    {
        oFrame.width = oOutput.nWidth;
        oFrame.height = oOutput.nHeight;
        oFrame.beauty = oOutput.anBeauty.empty() ? NULL : oOutput.anBeauty.data();
        oFrame.display = oOutput.abDisplay.empty() ? NULL : oOutput.abDisplay.data();
        oFrame.albedo = oOutput.anAlbedo.empty() ? NULL : oOutput.anAlbedo.data();
        oFrame.normal = oOutput.anNormal.empty() ? NULL : oOutput.anNormal.data();
        oFrame.depth = oOutput.anDepth.empty() ? NULL : oOutput.anDepth.data();
        oFrame.rays = oOutput.oCounts.Total();
        oFrame.camera_rays = oOutput.oCounts.anCounts[ CRayCounts::CAMERA ];
        oFrame.seconds = oOutput.dSeconds;
        oFrame.device = oOutput.strDevice.c_str();
        oFrame.device_why = oOutput.strDeviceWhy.c_str();
        oFrame.farm_engines = oOutput.nFarmEngines;
        oFrame.farm_threads = oOutput.nFarmThreads;
    }

        // A catalog's entry: its name and description, or FALSE past the end.
    template <typename T>
    BOOL Entry( const T *pTable, int nCount, int nIndex, const char *&strName, const char *&strDescription )
    {
        if ( ! pTable || nIndex < 0 || nIndex >= nCount )
            return FALSE;
        strName = pTable[ nIndex ].strName;
        strDescription = pTable[ nIndex ].strDescription;
        return TRUE;
    }

    BOOL CatalogEntry( int nCatalog, int nIndex, int &nCount, const char *&strName, const char *&strDescription )
    {
        nCount = 0;
        strName = strDescription = NULL;
        switch ( nCatalog )
        {
            case RAY_CATALOG_BODIES:
            {
                const CCamera::SBody *pTable = CCamera::GetBodies( nCount );

                return Entry( pTable, nCount, nIndex, strName, strDescription );
            }
            case RAY_CATALOG_LENSES:
            {
                const CLens::SPrescription *pTable = CLens::GetPrescriptions( nCount );

                return Entry( pTable, nCount, nIndex, strName, strDescription );
            }
            case RAY_CATALOG_ATTACHMENTS:
            {
                const CLens::SAttachment *pTable = CLens::GetAttachments( nCount );

                return Entry( pTable, nCount, nIndex, strName, strDescription );
            }
            case RAY_CATALOG_FILM_STOCKS:
            {
                const CFilmColorModel::SStock *pTable = CFilmColorModel::GetStocks( nCount );

                return Entry( pTable, nCount, nIndex, strName, strDescription );
            }
            case RAY_CATALOG_SENSORS:
            {
                const CSensorColorModel::SSensor *pTable = CSensorColorModel::GetSensors( nCount );

                return Entry( pTable, nCount, nIndex, strName, strDescription );
            }
            case RAY_CATALOG_TUBES:
            {
                const CTubeColorModel::STube *pTable = CTubeColorModel::GetTubes( nCount );

                return Entry( pTable, nCount, nIndex, strName, strDescription );
            }
            case RAY_CATALOG_FILTERS:
            {
                const CFilters::SShape *pTable = CFilters::GetShapes( nCount );

                if ( ! pTable || nIndex < 0 || nIndex >= nCount )
                    return FALSE;
                strName = pTable[ nIndex ].strName;
                strDescription = pTable[ nIndex ].strNote;
                return TRUE;
            }
            default:
                return FALSE;
        }
    }

    BOOL HasScene( RayRenderer *pRenderer )
    {
        if ( pRenderer->pScene )
            return TRUE;
        pRenderer->strError = "no scene is loaded";
        return FALSE;
    }
}

extern "C"
{

RAYCORE_API int ray_api_version( void )
{
    return RAYCORE_API_VERSION;
}

RAYCORE_API const char *ray_version( void )
{
    return RAY_RELEASE;
}

RAYCORE_API int ray_has_oidn( void )
{
    return CDenoise::HasOidn() ? 1 : 0;
}

RAYCORE_API int ray_has_optix_denoiser( void )
{
    return CDenoise::HasOptix() ? 1 : 0;
}

RAYCORE_API int ray_has_gpu( void )
{
    std::string strDevice;

    return ( RayDevice::HasCuda() && RayDevice::ProbeCuda( strDevice ) ) ? 1 : 0;
}

RAYCORE_API int ray_catalog_count( int nCatalog )
{
    int         nCount = 0;
    const char *strName, *strDescription;

    CatalogEntry( nCatalog, 0, nCount, strName, strDescription );
    return nCount;
}

RAYCORE_API const char *ray_catalog_name( int nCatalog, int nIndex )
{
    int         nCount = 0;
    const char *strName = NULL, *strDescription = NULL;

    return CatalogEntry( nCatalog, nIndex, nCount, strName, strDescription ) ? strName : NULL;
}

RAYCORE_API const char *ray_catalog_description( int nCatalog, int nIndex )
{
    int         nCount = 0;
    const char *strName = NULL, *strDescription = NULL;

    return CatalogEntry( nCatalog, nIndex, nCount, strName, strDescription ) ? strDescription : NULL;
}

RAYCORE_API void ray_frame_settings_init( RayFrameSettings *pSettings )
{
    if ( pSettings )
    {
        *pSettings = RayFrameSettings();
        pSettings->denoise = -1.0;
        pSettings->denoiser = -1;
    }
}

RAYCORE_API RayRenderer *ray_renderer_create( int nThreads )
{
    try
    {
        std::unique_ptr<RayRenderer> pRenderer( new RayRenderer() );

        pRenderer->pRenderer.reset( new CFrameRenderer( nThreads ) );
        pRenderer->oFrame = RayFrame();
        return pRenderer.release();
    }
    catch ( ... )
    {
        return NULL;
    }
}

RAYCORE_API void ray_renderer_destroy( RayRenderer *pRenderer )
{
    delete pRenderer;
}

RAYCORE_API int ray_renderer_load_scene_file( RayRenderer *pRenderer, const char *strPath )
{
    if ( ! pRenderer || ! strPath )
        return 0;

    std::unique_ptr<CScene> pScene( new CScene );

    if ( pScene->Load( strPath ) != NO_SER_ERROR )
    {
        pRenderer->strError = pScene->GetLoadError();
        return 0;
    }
    pRenderer->pRenderer->SceneChanged();
    pRenderer->pScene = std::move( pScene );
    return 1;
}

RAYCORE_API int ray_renderer_load_scene_json( RayRenderer *pRenderer, const char *strJson, size_t nLength )
{
    if ( ! pRenderer || ! strJson )
        return 0;

    std::unique_ptr<CScene> pScene( new CScene );

    if ( pScene->FromJson( std::string( strJson, nLength ) ) != NO_SER_ERROR )
    {
        pRenderer->strError = pScene->GetLoadError();
        return 0;
    }
    pRenderer->pRenderer->SceneChanged();
    pRenderer->pScene = std::move( pScene );
    return 1;
}

RAYCORE_API int ray_renderer_set_frame( RayRenderer *pRenderer, double nFrame )
{
    if ( ! pRenderer || ! HasScene( pRenderer ) )
        return 0;
    if ( ! pRenderer->pRenderer->SetFrame( *pRenderer->pScene, (FLT)nFrame ) )
    {
        pRenderer->strError = pRenderer->pRenderer->GetLastError();
        return 0;
    }
    return 1;
}

RAYCORE_API void ray_renderer_set_seed( RayRenderer *pRenderer, uint64_t nFrame, uint32_t nSample )
{
    if ( pRenderer )
        pRenderer->pRenderer->SetSeed( nFrame, nSample );
}

RAYCORE_API const RayFrame *ray_renderer_render_frame( RayRenderer *pRenderer, const RayFrameSettings *pSettings )
{
    if ( ! pRenderer || ! HasScene( pRenderer ) )
        return NULL;

    RayFrameSettings    oIn;
    SFrameSettings      oSettings;

    ray_frame_settings_init( &oIn );
    if ( pSettings )
        oIn = *pSettings;
    oSettings.nWidth = oIn.width;
    oSettings.nHeight = oIn.height;
    oSettings.bAovs = oIn.aovs ? TRUE : FALSE;
    oSettings.nProgressive = oIn.progressive;
    oSettings.nDevice = ( oIn.device == RAY_DEVICE_GPU ) ? RayDevice::DEVICE_CUDA
                      : ( oIn.device == RAY_DEVICE_AUTO ) ? RayDevice::DEVICE_AUTO
                      : ( oIn.device == RAY_DEVICE_HYBRID ) ? RayDevice::DEVICE_HYBRID
                      : ( oIn.device == RAY_DEVICE_FARM ) ? RayDevice::DEVICE_FARM : RayDevice::DEVICE_CPU;
    oSettings.oFarm.strFarm = oIn.farm ? oIn.farm : "";
    oSettings.oFarm.strEngines = oIn.farm_engines ? oIn.farm_engines : "";
    oSettings.oFarm.strKeyFile = oIn.farm_key ? oIn.farm_key : "";
    oSettings.oFarm.nPriority = oIn.farm_priority;
    oSettings.nSamples = oIn.samples;
    oSettings.nMaxBounces = oIn.max_bounces;
    oSettings.nDenoise = oIn.denoise;
    oSettings.nDenoiseMethod = ( oIn.denoiser == RAY_DENOISER_OPTIX ) ? CDenoise::METHOD_OPTIX
                             : ( oIn.denoiser == RAY_DENOISER_OIDN ) ? CDenoise::METHOD_OIDN
                             : ( oIn.denoiser == RAY_DENOISER_RAY ) ? CDenoise::METHOD_WAVELET : -1;
    if ( oIn.on_pass )
    {
        RayPassCallback fnPass = oIn.on_pass;
        void           *pUser = oIn.user;

        oSettings.fnPass = [ fnPass, pUser ]( const SFrameOutput &oSoFar, int nStep )
        {
            RayFrame oFrame = RayFrame();

            Describe( oSoFar, oFrame );
            fnPass( pUser, &oFrame, nStep );
        };
    }

    pRenderer->oFrame = RayFrame();
    try
    {
        if ( ! pRenderer->pRenderer->RenderFrame( *pRenderer->pScene, oSettings, pRenderer->oOutput ) )
        {
            pRenderer->strError = pRenderer->pRenderer->GetLastError();
            return NULL;
        }
    }
    catch ( const std::bad_alloc & )
    {
        pRenderer->strError = "out of memory";
        return NULL;
    }
    Describe( pRenderer->oOutput, pRenderer->oFrame );
    return &pRenderer->oFrame;
}

RAYCORE_API void ray_renderer_stop( RayRenderer *pRenderer )
{
    if ( pRenderer )
        pRenderer->pRenderer->Stop();
}

RAYCORE_API const char *ray_renderer_last_error( const RayRenderer *pRenderer )
{
    return pRenderer ? pRenderer->strError.c_str() : "no renderer";
}

}
