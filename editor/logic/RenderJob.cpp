#include "Globals.h"
#include "RenderJob.h"
#include "ViewCamera.h"

#include "ImageFile.h"
#include "Light.h"
#include "Parallel.h"
#include "PixelSampler.h"
#include "Rays.h"
#include "Scene.h"
#include "SceneJson.h"
#include "ThreadTaskMaster.h"
#include "RenderBackend.h"

#include <algorithm>
#include <chrono>

namespace RayEditor
{
    namespace
    {
            // An image kept in memory that hands each pixel to the job (the
            // task master draws a coarse pass's blocks pixel by pixel).
        class CProgressImage : public CImageFile
        {
            protected:
                CRenderJob     &m_oJob;

            public:
                                CProgressImage( CRenderJob &oJob, int nWidth, int nHeight )
                                    : CImageFile( nWidth, nHeight ), m_oJob( oJob ) {}

                virtual BOOL    PutRGB( int nX, int nY, BYTE nRed, BYTE nGreen, BYTE nBlue )
                {
                    m_oJob.PutPixel( nX, nY, nRed, nGreen, nBlue );
                    return TRUE;
                }
        };

            // The coarsest pass's blocks: 16 pixels across.
        const int   PROGRESSIVE_BLOCK = 16;

            // How long an engine of the farm may take to answer.
        const int   FARM_WAIT_SECONDS = 15;

        IASLib::CArrayNode *Vector( const SVec3 &v )
        {
            IASLib::CArrayNode *pArray = new IASLib::CArrayNode;

            pArray->add( v.x )->add( v.y )->add( v.z );
            return pArray;
        }
    }

    CRenderJob::SRequest CRenderJob::ForView( const CViewCamera &oView, int nWidth, int nHeight )
    {
        SRequest oRequest;

        oRequest.oEye = oView.GetEye();
        oRequest.oTarget = oView.GetTarget();
        oRequest.oUp = oView.GetUp();
        oRequest.nFovY = oView.GetFovY();
        oRequest.nWidth = nWidth;
        oRequest.nHeight = nHeight;
        return oRequest;
    }

    CRenderJob::CRenderJob( void )
        : m_bStop( false ), m_bRunning( false ), m_bDone( false ), m_nPass( 0 ), m_nPasses( 1 ), m_nVersion( 0 ), m_pMaster( NULL )
    {
    }

    CRenderJob::~CRenderJob( void )
    {
        Stop();
    }

    std::string CRenderJob::GetError( void ) const
    {
        std::lock_guard<std::mutex> oLock( m_oPixelsLock );

        return m_strError;
    }

    std::string CRenderJob::GetDevice( void ) const
    {
        std::lock_guard<std::mutex> oLock( m_oPixelsLock );

        return m_strDevice;
    }

    void CRenderJob::SetDevice( const std::string &strDevice )
    {
        std::lock_guard<std::mutex> oLock( m_oPixelsLock );

        m_strDevice = strDevice;
    }

    void CRenderJob::CopyPixels( std::vector<unsigned char> &abOut ) const
    {
        std::lock_guard<std::mutex> oLock( m_oPixelsLock );

        abOut = m_abPixels;
    }

    void CRenderJob::PutPixel( int nX, int nY, unsigned char nR, unsigned char nG, unsigned char nB )
    {
        std::lock_guard<std::mutex> oLock( m_oPixelsLock );
        int                         nWidth = m_oRequest.nWidth, nHeight = m_oRequest.nHeight;

        if ( nX < 0 || nY < 0 || nX >= nWidth || nY >= nHeight )
            return;

        size_t nAt = ( ( (size_t)nY * (size_t)nWidth ) + (size_t)nX ) * 3;

        m_abPixels[ nAt ] = nR;
        m_abPixels[ nAt + 1 ] = nG;
        m_abPixels[ nAt + 2 ] = nB;
        m_nVersion++;
    }

    bool CRenderJob::Start( CScene &oScene, const SRequest &oRequest, std::string &strError )
    {
        Stop();
        if ( oRequest.nWidth <= 0 || oRequest.nHeight <= 0 )
        {
            strError = "the view has no pixels";
            return false;
        }
        m_strScene = oScene.ToJson( TRUE );
        m_oRequest = oRequest;
        {
            std::lock_guard<std::mutex> oLock( m_oPixelsLock );

            m_abPixels.assign( (size_t)oRequest.nWidth * (size_t)oRequest.nHeight * 3, 0 );
            m_strError.clear();
            m_strDevice.clear();
        }
        m_bStop = false;
        m_bDone = false;
        m_nPass = 0;
        m_nPasses = oRequest.bProgressive ? 5 : 1;      // 16, 8, 4, 2, 1
        m_nVersion++;
        m_bRunning = true;
        m_oThread = std::thread( &CRenderJob::Run, this );
        return true;
    }

    void CRenderJob::Stop( void )
    {
        m_bStop = true;
            // A trace resets its stop flag as it starts, so keep asking until
            // the thread has finished.
        while ( m_oThread.joinable() && m_bRunning )
        {
            {
                std::lock_guard<std::mutex> oLock( m_oMasterLock );

                if ( m_pMaster )
                    m_pMaster->RequestStop();
            }
            std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
        }
        if ( m_oThread.joinable() )
            m_oThread.join();
        m_bRunning = false;
    }

    bool CRenderJob::TraceScene( CScene &oScene, std::string &strError )
    {
        if ( oScene.FromJson( m_strScene ) != NO_SER_ERROR )
        {
            strError = oScene.GetLoadError();
            return false;
        }
        if ( ! m_oRequest.bSceneCamera )
        {
                // The editor's view replaces the camera's place and aim; its
                // sampler, color model and lens stay.
            std::unique_ptr<IASLib::CJsonNode>  pCamera( RayJson::Parse( oScene.PartToJson( "camera" ) ) );
            IASLib::CObjectNode                *pObject = ( pCamera && pCamera->isObject() ) ? static_cast<IASLib::CObjectNode *>( pCamera.get() ) : NULL;

            if ( ! pObject )
            {
                strError = "the scene's camera can't be read";
                return false;
            }
            pObject->set( "position", Vector( m_oRequest.oEye ) );
            pObject->set( "lookAt", Vector( m_oRequest.oTarget ) );
            pObject->set( "up", Vector( m_oRequest.oUp ) );
            pObject->put( "verticalAngle", m_oRequest.nFovY );
            pObject->remove( "horizontalAngle" );
            pObject->remove( "aspectRatio" );
            if ( oScene.EditPart( "camera", RayJson::Write( *pObject ), std::string() ) != NO_SER_ERROR )
            {
                strError = oScene.GetLoadError();
                return false;
            }
        }
        oScene.GetSettings().SetImageWidth( m_oRequest.nWidth );
        oScene.GetSettings().SetImageHeight( m_oRequest.nHeight );
        return true;
    }

    void CRenderJob::Run( void )
    {
        int         nThreads = ( m_oRequest.nThreads > 0 ) ? m_oRequest.nThreads : RayParallel::Cores();
        std::string strError;
        bool        bOK = true;
        CScene      oScene;
        bool        bScene = TraceScene( oScene, strError );

        if ( nThreads <= 0 )
            nThreads = 1;

        std::unique_ptr<CTaskMaster>    pMaster;
        CSocketTaskMaster              *pFarm = NULL;
        std::string                     strWhy;

        auto fnUse = [ & ]( CTaskMaster *pUse )
        {
            {
                std::lock_guard<std::mutex> oLock( m_oMasterLock );

                m_pMaster = pUse;
            }
            pMaster.reset( pUse );      // (which ends one before it)
        };

            // Which engines there are, and what they give this render: more
            // may join, and the others' renders come and go.
        auto fnFarm = [ & ]( void )
        {
            int nEngines = 0, nTheirs = 0;

            pFarm->CountEngines( nEngines, nTheirs );
            SetDevice( "the farm (" + std::to_string( nEngines ) + ( ( nEngines == 1 ) ? " engine, " : " engines, " ) +
                       std::to_string( nTheirs ) + ( ( nTheirs == 1 ) ? " thread)" : " threads)" ) );
        };

        if ( bScene && m_oRequest.nDevice == RayDevice::DEVICE_FARM )
        {
            SetDevice( "the farm (looking for engines)" );
            pFarm = new CSocketTaskMaster( RAY_WIRE_DEFAULT_PORT, FARM_WAIT_SECONDS );
            fnUse( pFarm );
            if ( pFarm->UseFarm( m_oRequest.oFarm ) && pFarm->SpawnTasks( 0 ) )
                fnFarm();
            else
            {
                strWhy = pFarm->GetLastError();
                for ( size_t nAt; ( nAt = strWhy.find( "\n  " ) ) != std::string::npos; )
                    strWhy.replace( nAt, 3, "; " );
                pFarm->EndTasks();
                pFarm = NULL;
            }
        }
        if ( ! pFarm )
        {
                // The device: what was asked for, if the build and the scene
                // allow it, else the CPU.
            int nDevice = RayDevice::DEVICE_CPU;

            if ( bScene && m_oRequest.nDevice != RayDevice::DEVICE_CPU && m_oRequest.nDevice != RayDevice::DEVICE_FARM )
            {
                nDevice = RayDevice::Choose( m_oRequest.nDevice, oScene, strWhy );
                if ( nDevice < 0 )
                    nDevice = RayDevice::DEVICE_CPU;
            }

            std::string strDevice = ( nDevice == RayDevice::DEVICE_CUDA ) ? "GPU" : ( nDevice == RayDevice::DEVICE_HYBRID ) ? "GPU and CPU" : "CPU";

            if ( nDevice == RayDevice::DEVICE_CPU && m_oRequest.nDevice != RayDevice::DEVICE_CPU && ! strWhy.empty() )
                strDevice += " (" + strWhy + ")";
            SetDevice( strDevice );

            CThreadTaskMaster *pThreads = new CThreadTaskMaster;

            fnUse( pThreads );
            if ( nDevice == RayDevice::DEVICE_CUDA )
            {
                    // The GPU is one task, given large tiles.
                pThreads->SetGpuTasks( 1 );
                pThreads->SpawnTasks( 1 );
                pThreads->SetTileSize( 512 );
            }
            else if ( nDevice == RayDevice::DEVICE_HYBRID )
            {
                pThreads->SetGpuTasks( 1 );
                pThreads->SpawnTasks( ( nThreads > 1 ) ? nThreads : 2 );
            }
            else
                pThreads->SpawnTasks( nThreads );
        }

        if ( m_oRequest.bProgressive )
        {
            pMaster->SetProgressive( PROGRESSIVE_BLOCK );
                // Each pass in: the next one is being traced.
            pMaster->SetPassDone( [ this ]( CTaskMaster &, int nStep )
            {
                int nPass = m_nPasses;

                while ( nPass > 1 && PassBlock( nPass, m_nPasses ) < nStep )
                    nPass--;
                m_nPass = (std::min)( nPass + 1, (int)m_nPasses );
            } );
        }
        m_nPass = 1;
        if ( pFarm )
            pMaster->SetStatus( 500, [ & ]( CTaskMaster & ) { fnFarm(); } );

        if ( ! bScene )
            bOK = false;
        else if ( ! m_bStop )
        {
            CProgressImage oImage( *this, m_oRequest.nWidth, m_oRequest.nHeight );

            if ( ! pMaster->TraceScene( oScene, oImage ) )
            {
                if ( ! m_bStop )
                    strError = pMaster->GetLastError();
                bOK = false;
            }
        }

        {
            std::lock_guard<std::mutex> oLock( m_oMasterLock );

            m_pMaster = NULL;
        }
        pMaster->EndTasks();
        pMaster.reset();
        if ( ! strError.empty() )
        {
            std::lock_guard<std::mutex> oLock( m_oPixelsLock );

            m_strError = strError;
        }
        m_bDone = bOK && ! m_bStop;
        m_bRunning = false;
    }

    int PickObject( CScene &oScene, const CViewCamera &oView, double nX, double nY, int nWidth, int nHeight )
    {
        SVec3 oPoint;

        return PickObject( oScene, oView, nX, nY, nWidth, nHeight, oPoint );
    }

    int PickObject( CScene &oScene, const CViewCamera &oView, double nX, double nY, int nWidth, int nHeight, SVec3 &oPoint )
    {
        SVec3       oOrigin, oDirection;
        CRay        oRay;
        CVector     oIntersect;

        oView.PixelRay( nX, nY, nWidth, nHeight, oOrigin, oDirection );

            // The ray's length is how far it looks: as far as a sun.
        CVector     oO( oOrigin.x, oOrigin.y, oOrigin.z );
        CVector     oD( oDirection.x * RAY_FAR_AWAY, oDirection.y * RAY_FAR_AWAY, oDirection.z * RAY_FAR_AWAY );

        oRay.CreateRay( oD, oO, 1.0, 0, 0 );

        CObjects   *pHit = oScene.ClosestHit( oRay, oIntersect, NULL );

        if ( pHit == NULL )
            return -1;
        oPoint = SVec3( oIntersect.GetX(), oIntersect.GetY(), oIntersect.GetZ() );
        return oScene.IndexOfObject( pHit );
    }

    bool DragPoint( const CViewCamera &oView, double nX, double nY, int nWidth, int nHeight, const SVec3 &oAnchor,
                    bool bVertical, double nMaximum, SVec3 &oPoint )
    {
        SVec3 oOrigin, oDirection, oNormal;

        oView.PixelRay( nX, nY, nWidth, nHeight, oOrigin, oDirection );
        oDirection = oDirection.Normalized();
        if ( bVertical )
        {
                // Upright, facing the eye: its normal is the view's
                // direction laid level.
            SVec3 oForward, oRight, oTop;

            oView.Basis( oForward, oRight, oTop );
            oNormal = SVec3( oForward.x, 0.0, oForward.z );
            if ( oNormal.Length() < 1e-6 )
                oNormal = SVec3( oTop.x, 0.0, oTop.z );     // looking straight down or up
            oNormal = oNormal.Normalized();
        }
        else
            oNormal = SVec3( 0.0, 1.0, 0.0 );

        double nAcross = oDirection.Dot( oNormal );

            // Nearly along the plane: a tiny move of the mouse would throw
            // the object far away.
        if ( std::fabs( nAcross ) < 0.02 )
            return false;

        double nT = ( oAnchor - oOrigin ).Dot( oNormal ) / nAcross;

        if ( nT <= 0.0 || nT > nMaximum )
            return false;
        oPoint = oOrigin + oDirection * nT;
        if ( bVertical )
            oPoint = SVec3( oAnchor.x, oPoint.y, oAnchor.z );
        return true;
    }
}
