#include "Globals.h"

#include "RayCoreApi.h"
#include "Denoise.h"
#include "FrameRenderer.h"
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
    oSettings.nSamples = oIn.samples;
    oSettings.nMaxBounces = oIn.max_bounces;
    oSettings.nDenoise = oIn.denoise;
    oSettings.nDenoiseMethod = ( oIn.denoiser == RAY_DENOISER_OIDN ) ? CDenoise::METHOD_OIDN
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
