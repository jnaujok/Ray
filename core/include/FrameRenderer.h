/*************************************************************************
*   CFrameRenderer                                                       *
*                                                                        *
*   Ray as a library: renders a scene into memory, one frame at a time,  *
*   blocking until the frame is done, for a program that drives Ray      *
*   itself (Unreal Engine's Movie Render Queue pass, 0.36). Its threads  *
*   start once and serve every frame. A frame comes back as linear,      *
*   unclipped RGBA floats (exposure and filters applied, before the      *
*   color model; alpha 1), the color model's own bytes, and, when asked, *
*   each pixel's albedo, world normal and depth (Passes.h): what         *
*   raythrower's OpenEXR file holds. The bytes are exactly what          *
*   raythrower writes for the same scene.                                *
*                                                                        *
*   SetSeed( frame, sample ) gives a frame noise of its own (the scene's *
*   noiseFrame and noiseSample settings): the same frame and sample      *
*   always render the same, and 0, 0 renders as a scene with no seed.    *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#ifndef __FRAMERENDERER_H__
#define __FRAMERENDERER_H__

#include "Globals.h"
#include "RayCounts.h"
#include "SocketTaskMaster.h"

#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <stdint.h>
#include <string>
#include <vector>

class CScene;

struct SFrameOutput
{
    int                 nWidth = 0;
    int                 nHeight = 0;
        // Rows from the top, left to right.
    std::vector<float>  anBeauty;       // red, green, blue, alpha: linear
    std::vector<BYTE>   abDisplay;      // red, green, blue: the color model's bytes
    std::vector<float>  anAlbedo;       // red, green, blue (empty unless asked for)
    std::vector<float>  anNormal;       // x, y, z in the scene's space (empty unless asked for)
    std::vector<float>  anDepth;        // distance along the camera ray; RayPasses::NO_DEPTH where nothing was met
    CRayCounts          oCounts;        // every ray the frame cast, by kind
    double              dSeconds = 0.0; // wall time
        // What traced it: "cpu", "cuda", "hybrid" or "farm" (RayDevice::Name), and,
        // when that isn't what was asked for, why (2026-alpha-0.38.5.4).
    std::string         strDevice;
    std::string         strDeviceWhy;
        // On a farm, the engines that had the frame at its end, and how many
        // threads they gave it (1.7.2).
    int                 nFarmEngines = 0;
    int                 nFarmThreads = 0;
};

struct SFrameSettings
{
        // The image's size; 0 keeps the scene's.
    int                 nWidth = 0;
    int                 nHeight = 0;
        // Also gather albedo, normal and depth.
    BOOL                bAovs = FALSE;
        // Overrides of the scene's own (0, or less than 0 for nDenoise,
        // keeps the scene's; an override stays on the scene for the frames
        // after): camera rays a pixel (a stratified grid, the square
        // nearest), the deepest a ray is traced (and, path tracing, the
        // bounces a path makes), and the denoiser's strength (0 off, up to 1).
    int                 nSamples = 0;
    int                 nMaxBounces = 0;
    double              nDenoise = -1.0;
        // With nDenoise: the denoiser, CDenoise::METHOD_WAVELET (Ray's own)
        // or METHOD_OIDN (Open Image Denoise, where the build has it;
        // otherwise Ray's own); -1 keeps the scene's.
    int                 nDenoiseMethod = -1;
        // Trace coarse to fine (CTaskMaster::SetProgressive's step: 16 is
        // usual; 0, the default, is top-down tiles), calling fnPass after
        // each pass with the picture so far (beauty and bytes; the step
        // that just finished, 1 last).
    int                 nProgressive = 0;
    std::function<void( const SFrameOutput &, int )> fnPass;
        // What traces the frame (2026-alpha-0.38.5.4): RayDevice's
        // DEVICE_CPU (the threads), DEVICE_CUDA (the GPU), DEVICE_HYBRID
        // (the GPU beside the threads) or DEVICE_AUTO; a GPU the build, the
        // machine or the scene can't use leaves the frame on the threads,
        // and the output says why. Or DEVICE_FARM (1.7.2): the standing
        // engines of oFarm, which keep the scene from frame to frame. With
        // no engine to be had, or if they are all lost, the threads trace
        // the frame, and the output says why; the farm is tried again
        // half a minute later.
    int                 nDevice = 0;
    SFarmRequest        oFarm;
};

class CFrameRenderer
{
    protected:
        std::unique_ptr<CTaskMaster>    m_pMaster;
        std::unique_ptr<CSocketTaskMaster> m_pFarm;     // while frames go to a farm
        SFarmRequest                    m_oFarm;        // which m_pFarm, or the last try, was for
        std::string                     m_strFarmWhy;   // why there is no farm (empty: not tried)
        std::chrono::steady_clock::time_point m_tFarmTried;
        std::mutex                      m_oMasterLock;
        CTaskMaster                    *m_pTracing;     // what the frame being rendered runs on
        int                             m_nThreads;
        int                             m_nMasterDevice;    // what the tasks were spawned for
        int                             m_nCpuTileSize;     // the threads' tile size
        int                             m_nSeedFrame;
        int                             m_nSeedSample;
        BOOL                            m_bSetFrame;    // SetFrame was called since the last frame
        FLT                             m_nFrame;
        const CScene                   *m_pLastScene;   // the last frame's scene, and its settings as JSON
        std::string                     m_strLastSettings;
        std::string                     m_strLastError;

            /// Has m_pFarm be a master with at least one engine of oFarm, or
            /// FALSE with why.
        BOOL                    JoinFarm( const SFarmRequest &oFarm, std::string &strWhy );
        void                    LeaveFarm( const std::string &strWhy );
        void                    SetTracing( CTaskMaster *pMaster );

    public:
            /// nThreads 0: one a processor.
        explicit                CFrameRenderer( int nThreads = 0 );
                               ~CFrameRenderer( void );

        int                     GetThreads( void ) const { return m_nThreads; }

            /// Call when the scene handed to RenderFrame was replaced or
            /// changed in any way other than SetFrame: the next frame sends
            /// the threads the whole scene.
        void                    SceneChanged( void ) { m_pLastScene = NULL; m_bSetFrame = FALSE; }

            /// The noise seed of the frames after this (see above);
            /// negative numbers are taken as 0 and frame numbers wrap at
            /// 2^31.
        void                    SetSeed( uint64_t nFrame, uint32_t nSample );

            /// Steps oScene to frame nFrame of its animation
            /// (CScene::SetFrame). The next frame then sends the threads
            /// only the step, not the whole scene, when nothing else about
            /// it changed.
        BOOL                    SetFrame( CScene &oScene, FLT nFrame );

            /// Renders oScene (its camera, at its frame) into oOutput, and
            /// returns when the frame is done. The image size, seed and AOVs
            /// are set on the scene's settings. FALSE if it failed or was
            /// stopped (GetLastError says why).
        BOOL                    RenderFrame( CScene &oScene, const SFrameSettings &oSettings, SFrameOutput &oOutput );

            /// From another thread: stops the frame being rendered, within
            /// a tile; RenderFrame then returns FALSE.
        void                    Stop( void );

        const char             *GetLastError( void ) const { return m_strLastError.c_str(); }
};

#endif // __FRAMERENDERER_H__
