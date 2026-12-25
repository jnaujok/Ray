// RayCore, the core as a shared library, through its C interface only (it
// includes nothing of Ray's but RayCoreApi.h, and links nothing but RayCore):
//
//   raycore_test <scene> <raythrower's PPM of it> <width> <height> <noisy scene> <animated scene>
//                <raythrower's PPM of it with a 2x2 stratified grid>
//   raycore_test --farm <scene> <animated scene> <engine's host:port> <farm> <key file>
//
// The second form renders on a standing engine (farm_clients_test.py starts
// it): the farm's frames must be the threads', byte for byte, stay on the
// farm from frame to frame, and go to the threads, saying why, when there is
// no engine or it goes away.
//
// The frame's bytes must be raythrower's, byte for byte; AOVs must leave
// them alone and come back sensible; the same frame twice, and a progressive
// frame, must match; seeds 0, 0 must be the scene's own noise, the same seed
// the same noise and another seed other noise; and a frame stepped to must
// be the frame loaded at; and 4 samples a pixel must be raythrower's 2x2
// stratified grid, and stay for the frames after.

#include "RayCoreApi.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <chrono>
#include <string>
#include <thread>
#include <vector>

namespace
{
    int g_nFailures = 0;

    void Check( bool bOK, const char *strWhat )
    {
        printf( "%s: %s\n", bOK ? "ok" : "FAILED", strWhat );
        if ( ! bOK )
            g_nFailures++;
    }

    bool ReadPpm( const char *strPath, int &nWidth, int &nHeight, std::vector<unsigned char> &abPixels )
    {
        FILE   *pFile = fopen( strPath, "rb" );
        int     nMax = 0;

        if ( ! pFile )
            return false;
        bool bOK = fscanf( pFile, "P6 %d %d %d", &nWidth, &nHeight, &nMax ) == 3 && nMax == 255 && fgetc( pFile ) != EOF;

        if ( bOK )
        {
            abPixels.resize( (size_t)nWidth * (size_t)nHeight * 3 );
            bOK = fread( abPixels.data(), 1, abPixels.size(), pFile ) == abPixels.size();
        }
        fclose( pFile );
        return bOK;
    }

    std::vector<unsigned char> Bytes( const RayFrame *pFrame )
    {
        if ( ! pFrame || ! pFrame->display )
            return std::vector<unsigned char>();
        return std::vector<unsigned char>( pFrame->display, pFrame->display + (size_t)pFrame->width * (size_t)pFrame->height * 3 );
    }

    std::vector<unsigned char> Render( RayRenderer *pRenderer, int nWidth, int nHeight, int bAovs = 0 )
    {
        RayFrameSettings oSettings;

        ray_frame_settings_init( &oSettings );
        oSettings.width = nWidth;
        oSettings.height = nHeight;
        oSettings.aovs = bAovs;

        const RayFrame *pFrame = ray_renderer_render_frame( pRenderer, &oSettings );

        if ( ! pFrame )
            printf( "  render failed: %s\n", ray_renderer_last_error( pRenderer ) );
        return Bytes( pFrame );
    }

    struct SPasses
    {
        int nCalls = 0;
        int nLastStep = 0;
    };

    void OnPass( void *pUser, const RayFrame *pFrame, int nStep )
    {
        SPasses *pPasses = static_cast<SPasses *>( pUser );

        if ( pFrame && pFrame->beauty && pFrame->display )
            pPasses->nCalls++;
        pPasses->nLastStep = nStep;
    }

    double Seconds( std::chrono::steady_clock::time_point tStart )
    {
        return std::chrono::duration<double>( std::chrono::steady_clock::now() - tStart ).count();
    }

    int TestFarm( char **argv )
    {
        const int           nW = 80, nH = 60;
        RayRenderer        *pRenderer = ray_renderer_create( 2 );
        RayFrameSettings    oFarm;

        ray_frame_settings_init( &oFarm );
        Check( oFarm.farm == NULL && oFarm.farm_engines == NULL && oFarm.farm_key == NULL && oFarm.farm_priority == 0, "a frame's farm is the default one" );
        oFarm.width = nW;
        oFarm.height = nH;
        oFarm.device = RAY_DEVICE_FARM;
        oFarm.farm = argv[ 5 ];
        oFarm.farm_engines = argv[ 4 ];
        oFarm.farm_key = argv[ 6 ];
        oFarm.farm_priority = 7;

        auto fnFarm = [ & ]( const char *strWhat, const std::vector<unsigned char> &abExpected, bool bOnFarm )
        {
            const RayFrame *pFrame = ray_renderer_render_frame( pRenderer, &oFarm );

            Check( ! abExpected.empty() && Bytes( pFrame ) == abExpected, strWhat );
            if ( ! pFrame )
            {
                printf( "  %s\n", ray_renderer_last_error( pRenderer ) );
                return;
            }
            printf( "  on %s, %d engines, %d threads%s%s\n", pFrame->device, pFrame->farm_engines, pFrame->farm_threads,
                    *pFrame->device_why ? ": " : "", pFrame->device_why );
            if ( bOnFarm )
                Check( ! strcmp( pFrame->device, "farm" ) && ! *pFrame->device_why && pFrame->farm_engines == 1 && pFrame->farm_threads > 0, "by the farm" );
            else
                Check( ! strcmp( pFrame->device, "cpu" ) && *pFrame->device_why && ! strchr( pFrame->device_why, '\n' ) &&
                       pFrame->farm_engines == 0 && pFrame->farm_threads == 0, "by the threads, saying why" );
        };

        Check( pRenderer && ray_renderer_load_scene_file( pRenderer, argv[ 2 ] ), "the scene loads" );

        std::vector<unsigned char> abScene = Render( pRenderer, nW, nH );

        fnFarm( "the farm's frame is the threads', byte for byte", abScene, true );
        fnFarm( "and again", abScene, true );
        Check( Render( pRenderer, nW, nH ) == abScene, "a frame on the threads after the farm's is the same" );

            // An animation: the farm keeps the scene, and steps it.
        Check( ray_renderer_load_scene_file( pRenderer, argv[ 3 ] ) != 0, "the animated scene loads" );

        std::vector<unsigned char> aabFrames[ 3 ];

        for ( int nFrame = 0; nFrame < 3; nFrame++ )
        {
            ray_renderer_set_frame( pRenderer, nFrame * 3.0 );
            aabFrames[ nFrame ] = Render( pRenderer, nW, nH );
        }
        for ( int nFrame = 0; nFrame < 3; nFrame++ )
        {
            ray_renderer_set_frame( pRenderer, nFrame * 3.0 );
            fnFarm( "a frame of the animation is the threads'", aabFrames[ nFrame ], true );
        }

            // The engine goes away between frames.
        printf( "stop the engine\n" );
        fflush( stdout );
        fgetc( stdin );
        fnFarm( "with the engine gone, the frame is the same", aabFrames[ 2 ], false );

            // No engine anywhere: found out within seconds, and not looked
            // for again at every frame.
        oFarm.farm = "nobody-is-in-this-farm";
        oFarm.farm_engines = NULL;

        auto tStart = std::chrono::steady_clock::now();

        fnFarm( "with no engine, the frame is the same", aabFrames[ 2 ], false );
        printf( "  %.1f seconds\n", Seconds( tStart ) );
        Check( Seconds( tStart ) >= 1.5, "after looking for one" );

        RayFrameSettings oOther = oFarm;

        oFarm.farm_engines = "not:a:host:port";
        fnFarm( "with a bad engine, the frame is the same", aabFrames[ 2 ], false );
        oFarm = oOther;

            // A stop while looking.
        std::thread oStop( [ & ]() { std::this_thread::sleep_for( std::chrono::milliseconds( 500 ) ); ray_renderer_stop( pRenderer ); } );

        tStart = std::chrono::steady_clock::now();
        Check( ray_renderer_render_frame( pRenderer, &oFarm ) == NULL && Seconds( tStart ) < 1.9, "a stop ends the looking" );
        oStop.join();
        ray_renderer_destroy( pRenderer );
        printf( "%s\n", g_nFailures ? "RayCore farm test FAILED" : "RayCore farm test passed" );
        return g_nFailures ? 1 : 0;
    }
}

int main( int argc, char **argv )
{
    if ( argc == 7 && ! strcmp( argv[ 1 ], "--farm" ) )
        return TestFarm( argv );
    if ( argc != 8 )
    {
        fprintf( stderr, "usage: raycore_test <scene> <ppm> <width> <height> <noisy scene> <animated scene> <aa ppm>\n" );
        return 2;
    }

    int nWidth = atoi( argv[ 3 ] );
    int nHeight = atoi( argv[ 4 ] );

    Check( ray_api_version() == RAYCORE_API_VERSION, "the library's interface is this header's" );

        // The catalogs: every one has entries, each named and described.
    {
        bool bCatalogs = true;

        for ( int nCatalog = RAY_CATALOG_BODIES; nCatalog <= RAY_CATALOG_FILTERS; nCatalog++ )
        {
            int nCount = ray_catalog_count( nCatalog );

            bCatalogs = bCatalogs && nCount > 0 && ray_catalog_name( nCatalog, nCount ) == NULL;
            for ( int nIndex = 0; nIndex < nCount; nIndex++ )
                bCatalogs = bCatalogs && ray_catalog_name( nCatalog, nIndex ) && *ray_catalog_name( nCatalog, nIndex ) &&
                            ray_catalog_description( nCatalog, nIndex );
            printf( "  catalog %d: %d entries, the first %s\n", nCatalog, nCount, nCount ? ray_catalog_name( nCatalog, 0 ) : "-" );
        }
        Check( bCatalogs && ray_catalog_count( 99 ) == 0, "Ray's catalogs of bodies, lenses, attachments, films, sensors, tubes and filters list" );
    }
    printf( "  Ray %s\n", ray_version() );

    RayRenderer *pRenderer = ray_renderer_create( 0 );

    Check( pRenderer != NULL, "a renderer starts" );
    if ( ! pRenderer )
        return 1;
    Check( ray_renderer_render_frame( pRenderer, NULL ) == NULL && strlen( ray_renderer_last_error( pRenderer ) ) > 0,
           "a frame with no scene fails, saying why" );
    Check( ! ray_renderer_load_scene_json( pRenderer, "{ \"version\": 3, \"nonsense\": 1 }", strlen( "{ \"version\": 3, \"nonsense\": 1 }" ) ), "a bad scene is refused" );

        // The scene, as raythrower renders it.
    Check( ray_renderer_load_scene_file( pRenderer, argv[ 1 ] ) != 0, "the scene loads" );

    std::vector<unsigned char>  abExpected;
    int                         nPpmWidth = 0, nPpmHeight = 0;

    Check( ReadPpm( argv[ 2 ], nPpmWidth, nPpmHeight, abExpected ) && nPpmWidth == nWidth && nPpmHeight == nHeight,
           "raythrower's image reads" );

    std::vector<unsigned char> abFrame = Render( pRenderer, nWidth, nHeight );

    Check( ! abFrame.empty() && abFrame == abExpected, "the frame's bytes are raythrower's, byte for byte" );
    Check( Render( pRenderer, nWidth, nHeight ) == abExpected, "the same frame again is the same" );

        // AOVs.
    {
        RayFrameSettings oSettings;

        ray_frame_settings_init( &oSettings );
        oSettings.width = nWidth;
        oSettings.height = nHeight;
        oSettings.aovs = 1;

        const RayFrame *pFrame = ray_renderer_render_frame( pRenderer, &oSettings );

        Check( pFrame && Bytes( pFrame ) == abExpected, "AOVs leave the image alone" );
        if ( pFrame )
        {
            size_t  nPixels = (size_t)pFrame->width * (size_t)pFrame->height;
            bool    bBuffers = pFrame->albedo && pFrame->normal && pFrame->depth && pFrame->beauty;
            size_t  nHits = 0;
            bool    bNormals = true, bAlpha = true, bFinite = true;

            for ( size_t nPixel = 0; bBuffers && nPixel < nPixels; nPixel++ )
            {
                for ( int nValue = 0; nValue < 4; nValue++ )
                    bFinite = bFinite && isfinite( pFrame->beauty[ nPixel * 4 + nValue ] );
                bAlpha = bAlpha && pFrame->beauty[ nPixel * 4 + 3 ] == 1.0f;
                if ( pFrame->depth[ nPixel ] < 1e9f )
                {
                    const float *pNormal = &pFrame->normal[ nPixel * 3 ];
                    double       nLength = sqrt( (double)pNormal[ 0 ] * pNormal[ 0 ] + (double)pNormal[ 1 ] * pNormal[ 1 ] +
                                                 (double)pNormal[ 2 ] * pNormal[ 2 ] );

                    nHits++;
                        // Averaged over a pixel's samples, an edge's normal can be shorter.
                    bNormals = bNormals && pFrame->depth[ nPixel ] > 0.0f && nLength <= 1.001;
                }
            }
            Check( bBuffers, "albedo, normal and depth come back" );
            Check( nHits > nPixels / 4, "most pixels have a depth" );
            Check( bNormals, "normals are at most unit length and depths positive" );
            Check( bAlpha && bFinite, "beauty is finite RGBA with alpha 1" );
            Check( pFrame->rays >= pFrame->camera_rays && pFrame->camera_rays >= (uint64_t)nPixels, "the rays are counted" );
        }
    }

        // Progressive.
    {
        RayFrameSettings    oSettings;
        SPasses             oPasses;

        ray_frame_settings_init( &oSettings );
        oSettings.width = nWidth;
        oSettings.height = nHeight;
        oSettings.progressive = 16;
        oSettings.on_pass = OnPass;
        oSettings.user = &oPasses;

        const RayFrame *pFrame = ray_renderer_render_frame( pRenderer, &oSettings );

        Check( pFrame && Bytes( pFrame ) == abExpected, "a progressive frame ends as the top-down one" );
        Check( oPasses.nCalls == 5 && oPasses.nLastStep == 1, "each of its five passes is shown, every pixel last" );
    }

        // Overrides: 4 samples a pixel is a 2x2 stratified grid, and stays.
    {
        std::vector<unsigned char>  abGrid;
        int                         nGridWidth = 0, nGridHeight = 0;
        RayFrameSettings            oSettings;

        Check( ReadPpm( argv[ 7 ], nGridWidth, nGridHeight, abGrid ), "raythrower's 2x2 grid image reads" );
        ray_frame_settings_init( &oSettings );
        Check( oSettings.samples == 0 && oSettings.max_bounces == 0 && oSettings.denoise < 0.0 && oSettings.denoiser == -1,
               "the defaults are the scene's" );
        oSettings.width = nWidth;
        oSettings.height = nHeight;
        oSettings.samples = 4;
        Check( Bytes( ray_renderer_render_frame( pRenderer, &oSettings ) ) == abGrid, "4 samples a pixel are raythrower's 2x2 grid" );
        Check( Render( pRenderer, nWidth, nHeight ) == abGrid, "and stay for the next frame" );
        oSettings.samples = 0;
        oSettings.max_bounces = 1;
        Check( Bytes( ray_renderer_render_frame( pRenderer, &oSettings ) ) != abGrid, "one bounce changes a scene of mirrors" );
        oSettings.max_bounces = 0;
        oSettings.denoise = 1.0;
        std::vector<unsigned char> abWavelet = Bytes( ray_renderer_render_frame( pRenderer, &oSettings ) );

        Check( ! abWavelet.empty() && abWavelet != abGrid, "the denoiser changes it" );
        oSettings.denoiser = RAY_DENOISER_OIDN;

        std::vector<unsigned char> abOidn = Bytes( ray_renderer_render_frame( pRenderer, &oSettings ) );

        printf( "  Open Image Denoise: %s\n", ray_has_oidn() ? "in this build" : "not in this build" );
        Check( ! abOidn.empty() && ( ray_has_oidn() ? abOidn != abWavelet : abOidn == abWavelet ),
               ray_has_oidn() ? "Open Image Denoise denoises its own way" : "without Open Image Denoise, Ray's own denoiser stands in" );
        oSettings.denoiser = RAY_DENOISER_OPTIX;

        std::vector<unsigned char> abOptix = Bytes( ray_renderer_render_frame( pRenderer, &oSettings ) );

            // Without the OptiX denoiser (no CUDA in this build) Open Image
            // Denoise stands in, or Ray's own; with it, a GPU may still be
            // missing, so only that a frame came out is sure.
        printf( "  OptiX denoiser: %s\n", ray_has_optix_denoiser() ? "in this build" : "not in this build" );
        Check( ! abOptix.empty() && ( ray_has_optix_denoiser() || abOptix == abOidn ),
               "without the OptiX denoiser, Open Image Denoise or Ray's own stands in" );
    }

        // Seeds.
    Check( ray_renderer_load_scene_file( pRenderer, argv[ 5 ] ) != 0, "the noisy scene loads" );
    {
        int nW = 48, nH = 36;
        std::vector<unsigned char> abOwn = Render( pRenderer, nW, nH );

        ray_renderer_set_seed( pRenderer, 0, 0 );
        Check( ! abOwn.empty() && Render( pRenderer, nW, nH ) == abOwn, "seed 0, 0 is the scene's own noise" );
        ray_renderer_set_seed( pRenderer, 5, 0 );

        std::vector<unsigned char> abFive = Render( pRenderer, nW, nH );

        Check( ! abFive.empty() && abFive != abOwn, "frame 5's noise is its own" );
        Check( Render( pRenderer, nW, nH ) == abFive, "frame 5 again is the same" );
        ray_renderer_set_seed( pRenderer, 5, 1 );
        Check( Render( pRenderer, nW, nH ) != abFive, "frame 5's second sample is another" );
        ray_renderer_set_seed( pRenderer, 0, 0 );
    }

        // Devices (2026-alpha-0.38.5.4): the path-traced scene on the GPU
        // and on the GPU beside the threads. With a GPU the frame comes from
        // it, as bright as the threads' (other random numbers) and with its
        // AOVs; without one the threads trace it, the same bytes, saying
        // why. Back on the CPU, the threads' frame again.
    {
        int                         nW = 48, nH = 36;
        RayFrameSettings            oSettings;

        ray_frame_settings_init( &oSettings );
        Check( oSettings.device == RAY_DEVICE_CPU, "frames are traced on the CPU unless asked" );
        oSettings.width = nW;
        oSettings.height = nH;
        oSettings.aovs = 1;

        const RayFrame             *pFrame = ray_renderer_render_frame( pRenderer, &oSettings );
        std::vector<unsigned char>  abCpu = Bytes( pFrame );

        Check( pFrame && strcmp( pFrame->device, "cpu" ) == 0 && *pFrame->device_why == 0, "the CPU's frame says so" );
        printf( "  GPU: %s\n", ray_has_gpu() ? "in this build, and there" : "not here" );
        for ( int nDevice : { RAY_DEVICE_GPU, RAY_DEVICE_HYBRID } )
        {
            oSettings.device = nDevice;
            pFrame = ray_renderer_render_frame( pRenderer, &oSettings );

            std::vector<unsigned char>  abGpu = Bytes( pFrame );

            Check( pFrame != NULL && ! abGpu.empty(), "a frame asked of the GPU comes out" );
            if ( ! pFrame )
                continue;
            printf( "  asked for %s: %s%s%s\n", ( nDevice == RAY_DEVICE_GPU ) ? "the GPU" : "the GPU and CPU", pFrame->device,
                    *pFrame->device_why ? ", " : "", pFrame->device_why );
            if ( ray_has_gpu() )
            {
                double nCpu = 0.0, nGpu = 0.0;

                for ( size_t nAt = 0; nAt < abGpu.size() && nAt < abCpu.size(); nAt++ )
                {
                    nCpu += abCpu[ nAt ];
                    nGpu += abGpu[ nAt ];
                }
                Check( strcmp( pFrame->device, ( nDevice == RAY_DEVICE_GPU ) ? "cuda" : "hybrid" ) == 0, "the GPU traced it" );
                Check( abGpu.size() == abCpu.size() && nGpu > 0.95 * nCpu && nGpu < 1.05 * nCpu, "as bright as the CPU's frame" );
                Check( pFrame->albedo && pFrame->normal && pFrame->depth, "with its AOVs" );
            }
            else
                Check( strcmp( pFrame->device, "cpu" ) == 0 && *pFrame->device_why && abGpu == abCpu,
                       "without a GPU the threads trace it, saying why" );
        }
        oSettings.device = RAY_DEVICE_CPU;
        Check( Bytes( ray_renderer_render_frame( pRenderer, &oSettings ) ) == abCpu, "back on the CPU, the threads' frame again" );
    }

        // Frames.
    {
        int nW = 64, nH = 48;

        Check( ray_renderer_load_scene_file( pRenderer, argv[ 6 ] ) != 0, "the animated scene loads" );
        Check( ray_renderer_set_frame( pRenderer, 0.0 ) != 0, "it goes to frame 0" );

        std::vector<unsigned char> abFirst = Render( pRenderer, nW, nH );

        Check( ray_renderer_set_frame( pRenderer, 6.0 ) != 0, "it steps to frame 6" );

        std::vector<unsigned char> abStepped = Render( pRenderer, nW, nH );
        RayRenderer *pFresh = ray_renderer_create( 2 );

        Check( pFresh && ray_renderer_load_scene_file( pFresh, argv[ 6 ] ) && ray_renderer_set_frame( pFresh, 6.0 ),
               "another renderer loads it at frame 6" );

        std::vector<unsigned char> abLoaded = pFresh ? Render( pFresh, nW, nH ) : std::vector<unsigned char>();

        Check( ! abStepped.empty() && abStepped == abLoaded, "a stepped frame is the frame loaded at" );
        Check( abFirst != abStepped, "and frame 6 is not frame 0" );
        ray_renderer_destroy( pFresh );
    }

    ray_renderer_destroy( pRenderer );
    printf( "%s\n", g_nFailures ? "RayCore test FAILED" : "RayCore test passed" );
    return g_nFailures ? 1 : 0;
}
