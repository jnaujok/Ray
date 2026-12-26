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
        // How long an engine may take to answer, or all of them be lost,
        // before a frame goes to the threads; and how long until the farm
        // is tried again after that.
    const int FARM_WAIT_SECONDS = 15;
    const int FARM_RETRY_SECONDS = 30;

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
    : m_pTracing( NULL ), m_nThreads( nThreads ), m_nMasterDevice( RayDevice::DEVICE_CPU ), m_nSeedFrame( 0 ), m_nSeedSample( 0 ), m_bSetFrame( FALSE ), m_nFrame( 0.0 ), m_pLastScene( NULL )
{
    if ( m_nThreads <= 0 )
        m_nThreads = (int)std::thread::hardware_concurrency();
    if ( m_nThreads <= 0 )
        m_nThreads = 1;
    m_pMaster.reset( new CThreadTaskMaster );
    m_nCpuTileSize = m_pMaster->GetTileSize();
    m_pMaster->SpawnTasks( m_nThreads );
}

CFrameRenderer::~CFrameRenderer( void )
{
    LeaveFarm( std::string() );
    if ( m_pMaster )
        m_pMaster->EndTasks();
}

void CFrameRenderer::SetTracing( CTaskMaster *pMaster )
{
    std::lock_guard<std::mutex> oLock( m_oMasterLock );

    m_pTracing = pMaster;
}

void CFrameRenderer::LeaveFarm( const std::string &strWhy )
{
    SetTracing( NULL );
    if ( m_pFarm )
    {
        m_pFarm->EndTasks();
        m_pFarm.reset();
        m_pLastScene = NULL;
    }
    m_strFarmWhy = strWhy;
        // Its lines, one for each engine, as one.
    for ( size_t nAt; ( nAt = m_strFarmWhy.find( "\n  " ) ) != std::string::npos; )
        m_strFarmWhy.replace( nAt, 3, "; " );
    m_tFarmTried = std::chrono::steady_clock::now();
}

BOOL CFrameRenderer::JoinFarm( const SFarmRequest &oFarm, std::string &strWhy )
{
    if ( m_pFarm && m_oFarm == oFarm )
        return TRUE;
    if ( ! m_pFarm && ! m_strFarmWhy.empty() && m_oFarm == oFarm &&
         std::chrono::steady_clock::now() - m_tFarmTried < std::chrono::seconds( FARM_RETRY_SECONDS ) )
    {
        strWhy = m_strFarmWhy;
        return FALSE;
    }
    LeaveFarm( std::string() );
    m_oFarm = oFarm;
    m_pFarm.reset( new CSocketTaskMaster( RAY_WIRE_DEFAULT_PORT, FARM_WAIT_SECONDS ) );
    m_pFarm->SetSharedProcess();
    m_pLastScene = NULL;
    SetTracing( m_pFarm.get() );
    if ( m_pFarm->UseFarm( oFarm ) && m_pFarm->SpawnTasks( 0 ) )
        return TRUE;

    BOOL bStopped = m_pFarm->WasStopped();

    LeaveFarm( m_pFarm->GetLastError() );
    strWhy = m_strFarmWhy;
    if ( bStopped )
        m_strFarmWhy.clear();       // it wasn't the farm's fault
    m_strLastError = bStopped ? "the frame was stopped" : "";
    return FALSE;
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

    CTaskMaster *pMaster = m_pMaster.get();

    if ( oSettings.nDevice == RayDevice::DEVICE_FARM )
    {
        if ( JoinFarm( oSettings.oFarm, strWhy ) )
        {
            nDevice = RayDevice::DEVICE_FARM;
            pMaster = m_pFarm.get();
        }
        else if ( ! m_strLastError.empty() )
            return FALSE;       // stopped
    }
    else if ( m_pFarm )
        LeaveFarm( std::string() );
    if ( oSettings.nDevice != RayDevice::DEVICE_CPU && oSettings.nDevice != RayDevice::DEVICE_FARM )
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
    if ( nDevice != RayDevice::DEVICE_FARM && ( m_pMaster->GetTaskCount() <= 0 || nDevice != m_nMasterDevice ) )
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
    if ( m_bSetFrame && m_pLastScene == &oScene && strSettings == m_strLastSettings && ! oScene.HasMovingFur() )
        pMaster->SetFrameStep( m_nFrame );
    m_bSetFrame = FALSE;

    CImageFile oImage( nWidth, nHeight );

    oImage.KeepLinear();
    if ( oSettings.bAovs )
        oImage.KeepPasses();

    pMaster->SetProgressive( oSettings.nProgressive );
    if ( oSettings.nProgressive > 0 && oSettings.fnPass )
    {
        pMaster->SetPassDone( [ & ]( CTaskMaster &, int nStep )
        {
            SFrameOutput oSoFar;

            oSoFar.nWidth = nWidth;
            oSoFar.nHeight = nHeight;
            CopyImage( oImage, oSoFar );
            oSettings.fnPass( oSoFar, nStep );
        } );
    }
    else
        pMaster->SetPassDone( std::function<void( CTaskMaster &, int )>() );

    SetTracing( pMaster );

    BOOL bTraced = pMaster->TraceScene( oScene, oImage );

    SetTracing( NULL );

    pMaster->SetPassDone( std::function<void( CTaskMaster &, int )>() );
    m_pLastScene = &oScene;
    m_strLastSettings = strSettings;
    oOutput.oCounts = pMaster->GetRayCounts();
    if ( nDevice == RayDevice::DEVICE_FARM )
        m_pFarm->CountEngines( oOutput.nFarmEngines, oOutput.nFarmThreads );
    if ( ! bTraced && nDevice == RayDevice::DEVICE_FARM && ! pMaster->WasStopped() )
    {
            // The farm is gone, or can't trace this: the threads can.
        LeaveFarm( *pMaster->GetLastError() ? pMaster->GetLastError() : "it lost the frame" );
        return RenderFrame( oScene, oSettings, oOutput );
    }
    if ( ! bTraced )
    {
        m_strLastError = pMaster->GetLastError();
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

    if ( m_pTracing )
        m_pTracing->RequestStop();
}
