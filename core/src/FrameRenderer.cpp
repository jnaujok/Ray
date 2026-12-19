#include "Globals.h"

#include "FrameRenderer.h"
#include "ImageFile.h"
#include "Passes.h"
#include "Scene.h"
#include "StratifiedSampler.h"

#include <math.h>
#include "ThreadTaskMaster.h"
#include "RenderBackend.h"

#include <algorithm>
#include <chrono>
#include <thread>

namespace
{
        // The thread task master, with a way to stop a trace from another
        // thread that leaves its tasks running.
    class CStoppableMaster : public CThreadTaskMaster
    {
        public:
            void            RequestStop( void )
            {
                SEvent oWake;

                m_bStop = true;
                oWake.nKind = SEvent::EVENT_WAKE;
                PostEvent( std::move( oWake ) );
            }
    };

        // Copies an image in memory into a frame: its bytes, and its linear
        // colors as RGBA (alpha 1).
    void CopyImage( CImageFile &oImage, SFrameOutput &oOutput )
    {
        const std::vector<float>   &anLinear = oImage.GetLinear();
        size_t                      nPixels = (size_t)oOutput.nWidth * (size_t)oOutput.nHeight;

        oOutput.abDisplay = oImage.GetMemory();
        oOutput.anBeauty.resize( nPixels * 4 );
        for ( size_t nPixel = 0; nPixel < nPixels; nPixel++ )
        {
            float *pOut = &oOutput.anBeauty[ nPixel * 4 ];

            if ( anLinear.size() >= ( nPixel + 1 ) * 3 )
            {
                pOut[ 0 ] = anLinear[ nPixel * 3 ];
                pOut[ 1 ] = anLinear[ nPixel * 3 + 1 ];
                pOut[ 2 ] = anLinear[ nPixel * 3 + 2 ];
            }
            else
                pOut[ 0 ] = pOut[ 1 ] = pOut[ 2 ] = 0.0f;
            pOut[ 3 ] = 1.0f;
        }
    }
}

CFrameRenderer::CFrameRenderer( int nThreads )
    : m_nThreads( nThreads ), m_nMasterDevice( RayDevice::DEVICE_CPU ), m_nSeedFrame( 0 ), m_nSeedSample( 0 ), m_bSetFrame( FALSE ), m_nFrame( 0.0 ), m_pLastScene( NULL )
{
    if ( m_nThreads <= 0 )
        m_nThreads = (int)std::thread::hardware_concurrency();
    if ( m_nThreads <= 0 )
        m_nThreads = 1;
    m_pMaster.reset( new CStoppableMaster );
    m_nCpuTileSize = m_pMaster->GetTileSize();
    m_pMaster->SpawnTasks( m_nThreads );
}

CFrameRenderer::~CFrameRenderer( void )
{
    if ( m_pMaster )
        m_pMaster->EndTasks();
}

void CFrameRenderer::SetSeed( uint64_t nFrame, uint32_t nSample )
{
    m_nSeedFrame = (int)( nFrame & 0x7FFFFFFFULL );
    m_nSeedSample = (int)( nSample & 0x7FFFFFFFU );
}

BOOL CFrameRenderer::SetFrame( CScene &oScene, FLT nFrame )
{
    if ( ! oScene.SetFrame( nFrame ) )
    {
        m_strLastError = oScene.GetLoadError();
        return FALSE;
    }
    m_bSetFrame = TRUE;
    m_nFrame = nFrame;
    return TRUE;
}

BOOL CFrameRenderer::RenderFrame( CScene &oScene, const SFrameSettings &oSettings, SFrameOutput &oOutput )
{
    CSettings  &oSceneSettings = oScene.GetSettings();
    auto        tStart = std::chrono::steady_clock::now();

    m_strLastError.clear();
    if ( oSettings.nWidth > 0 )
        oSceneSettings.SetImageWidth( oSettings.nWidth );
    if ( oSettings.nHeight > 0 )
        oSceneSettings.SetImageHeight( oSettings.nHeight );
    oSceneSettings.SetPasses( oSettings.bAovs );
    if ( oSettings.nSamples > 0 )
    {
        int nGrid = (int)floor( sqrt( (double)oSettings.nSamples ) + 0.5 );

        oScene.GetCamera().SetSampler( new CStratifiedSampler( (std::max)( nGrid, 1 ) ) );
    }
    if ( oSettings.nMaxBounces > 0 )
    {
        oSceneSettings.SetMaximumDepth( oSettings.nMaxBounces );
        if ( oSceneSettings.IsPathTracing() )
            oSceneSettings.SetIntegrator( CSettings::INTEGRATOR_PATH, oSettings.nMaxBounces,
                                          (std::min)( oSceneSettings.GetPathRoulette(), oSettings.nMaxBounces ) );
    }
    if ( oSettings.nDenoise >= 0.0 )
    {
        CDenoise oDenoise( oScene.GetCamera().GetDenoise() );

        oDenoise.Set( (FLT)(std::min)( oSettings.nDenoise, 1.0 ), oDenoise.GetLevels(), oDenoise.GetColor() );
        if ( oSettings.nDenoiseMethod >= 0 )
            oDenoise.SetMethod( oSettings.nDenoiseMethod );
        oScene.GetCamera().SetDenoise( oDenoise );
    }
    oSceneSettings.SetNoiseSeed( m_nSeedFrame, m_nSeedSample );

    int nWidth = oSceneSettings.GetImageWidth();
    int nHeight = oSceneSettings.GetImageHeight();

    oOutput = SFrameOutput();
    oOutput.nWidth = nWidth;
    oOutput.nHeight = nHeight;
    if ( nWidth <= 0 || nHeight <= 0 )
    {
        m_strLastError = "the image has no pixels";
        return FALSE;
    }

        // What the threads must have the same as last frame for a frame
        // step to do: the scene, and every setting this sets.
    std::string strSettings = std::to_string( nWidth ) + "x" + std::to_string( nHeight ) + ( oSettings.bAovs ? " aovs " : " " ) +
                              std::to_string( m_nSeedFrame ) + "/" + std::to_string( m_nSeedSample ) + " " +
                              std::to_string( oSettings.nSamples ) + " " + std::to_string( oSettings.nMaxBounces ) + " " +
                              std::to_string( oSettings.nDenoise ) + " " + std::to_string( oSettings.nDenoiseMethod );

        // The device: what was asked for, if the build, the machine and
        // the scene allow it, else the threads.
    int         nDevice = RayDevice::DEVICE_CPU;
    std::string strWhy;

    if ( oSettings.nDevice != RayDevice::DEVICE_CPU )
    {
        nDevice = RayDevice::Choose( oSettings.nDevice, oScene, strWhy );
        if ( nDevice < 0 || nDevice == RayDevice::DEVICE_AUTO )
            nDevice = RayDevice::DEVICE_CPU;
    }
    oOutput.strDevice = RayDevice::Name( nDevice );
    if ( nDevice != oSettings.nDevice && oSettings.nDevice != RayDevice::DEVICE_AUTO )
        oOutput.strDeviceWhy = strWhy;

        // Threads lost to an earlier frame (a scene they couldn't read)
        // are started again, and the tasks are started again for another
        // device.
    if ( m_pMaster->GetTaskCount() <= 0 || nDevice != m_nMasterDevice )
    {
        CThreadTaskMaster *pThreads = static_cast<CThreadTaskMaster *>( m_pMaster.get() );

        m_pMaster->EndTasks();
        if ( nDevice == RayDevice::DEVICE_CUDA )
        {
            pThreads->SetGpuTasks( 1 );
            m_pMaster->SpawnTasks( 1 );
            m_pMaster->SetTileSize( 512 );      // the GPU is one task, given large tiles
        }
        else if ( nDevice == RayDevice::DEVICE_HYBRID )
        {
            pThreads->SetGpuTasks( 1 );
            m_pMaster->SpawnTasks( (std::max)( m_nThreads, 2 ) );
        }
        else
        {
            pThreads->SetGpuTasks( 0 );
            m_pMaster->SpawnTasks( m_nThreads );
        }
        if ( nDevice != RayDevice::DEVICE_CUDA )
            m_pMaster->SetTileSize( m_nCpuTileSize );
        m_nMasterDevice = nDevice;
        m_pLastScene = NULL;
    }
    if ( m_bSetFrame && m_pLastScene == &oScene && strSettings == m_strLastSettings )
        m_pMaster->SetFrameStep( m_nFrame );
    m_bSetFrame = FALSE;

    CImageFile oImage( nWidth, nHeight );

    oImage.KeepLinear();
    if ( oSettings.bAovs )
        oImage.KeepPasses();

    m_pMaster->SetProgressive( oSettings.nProgressive );
    if ( oSettings.nProgressive > 0 && oSettings.fnPass )
    {
        m_pMaster->SetPassDone( [ & ]( CTaskMaster &, int nStep )
        {
            SFrameOutput oSoFar;

            oSoFar.nWidth = nWidth;
            oSoFar.nHeight = nHeight;
            CopyImage( oImage, oSoFar );
            oSettings.fnPass( oSoFar, nStep );
        } );
    }
    else
        m_pMaster->SetPassDone( std::function<void( CTaskMaster &, int )>() );

    BOOL bTraced = m_pMaster->TraceScene( oScene, oImage );

    m_pMaster->SetPassDone( std::function<void( CTaskMaster &, int )>() );
    m_pLastScene = &oScene;
    m_strLastSettings = strSettings;
    oOutput.oCounts = m_pMaster->GetRayCounts();
    if ( ! bTraced )
    {
        m_strLastError = m_pMaster->GetLastError();
        if ( m_strLastError.empty() )
            m_strLastError = "the frame was stopped";
            // The threads' copy of the scene may be part way anywhere.
        m_pLastScene = NULL;
        return FALSE;
    }

    CopyImage( oImage, oOutput );
    if ( oSettings.bAovs )
    {
        const std::vector<float>   &anPasses = oImage.GetPasses();
        size_t                      nPixels = (size_t)nWidth * (size_t)nHeight;

        oOutput.anAlbedo.resize( nPixels * 3 );
        oOutput.anNormal.resize( nPixels * 3 );
        oOutput.anDepth.resize( nPixels );
        for ( size_t nPixel = 0; nPixel < nPixels && anPasses.size() >= ( nPixel + 1 ) * RayPasses::VALUES; nPixel++ )
        {
            const float *pIn = &anPasses[ nPixel * RayPasses::VALUES ];

            for ( int nValue = 0; nValue < 3; nValue++ )
            {
                oOutput.anAlbedo[ nPixel * 3 + nValue ] = pIn[ nValue ];
                oOutput.anNormal[ nPixel * 3 + nValue ] = pIn[ 3 + nValue ];
            }
            oOutput.anDepth[ nPixel ] = pIn[ 6 ];
        }
    }
    oOutput.dSeconds = std::chrono::duration<double>( std::chrono::steady_clock::now() - tStart ).count();
    return TRUE;
}

void CFrameRenderer::Stop( void )
{
    std::lock_guard<std::mutex> oLock( m_oMasterLock );

    if ( m_pMaster )
        static_cast<CStoppableMaster *>( m_pMaster.get() )->RequestStop();
}
