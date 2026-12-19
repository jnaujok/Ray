#include "Globals.h"

#include <stdio.h>

#include "Scene.h"
#include "Bezier.h"
#include "Camera.h"
#include "Rays.h"
#include "TaskSlave.h"
#include "ThreadTaskMaster.h"
#include "Threading/Thread.h"
#include "SceneJson.h"
#include "JSON/ObjectNode.h"


namespace
{
        // What the master sends a worker.
    struct SInbox
    {
        CTaskSlave::EMessage                nKind = CTaskSlave::FROM_MASTER_STOP;
        std::shared_ptr<CScene>             pScene;     // FROM_MASTER_SCENE: the one copy every worker traces
        STile                               oTile;      // FROM_MASTER_TILE
        uint32_t                            nTrace = 0;
        FLT                                 nFrame = 0.0;   // FROM_MASTER_FRAME
        std::shared_ptr<CFrameGate>         pGate;
    };
}

class CThreadTaskMaster::CWorker : public IASLib::CThread, public CTaskSlave
{
    protected:
        int                 m_nIndex;
        CThreadTaskMaster  &m_oMaster;
        TWorkQueue<SInbox>  m_oInbox;

    public:
        CWorker( int nIndex, CThreadTaskMaster &oMaster ) :
            IASLib::CThread( "Ray tracing worker", true, false, true ),
            m_nIndex( nIndex ),
            m_oMaster( oMaster )
        {
            Resume();
        }

        void Send( SInbox oItem )
        {
            m_oInbox.Push( std::move( oItem ) );
        }

        virtual void *Run( void )
        {
                // RunEngine only returns early if something failed; then the
                // master hears that this task is gone.
            if ( ! RunEngine() )
            {
                CTaskMaster::SEvent oEvent;

                oEvent.nKind = CTaskMaster::SEvent::EVENT_LOST;
                oEvent.nTask = m_nIndex;
                m_oMaster.PostEvent( std::move( oEvent ) );
            }
            return NULL;
        }

        virtual EMessage FromMaster( std::shared_ptr<CScene> &pScene, STile &oTile, uint32_t &nTrace )
        {
            SInbox oItem = m_oInbox.Pop();

            if ( oItem.nKind == FROM_MASTER_SCENE )
            {
                pScene = oItem.pScene;
                if ( ! pScene )
                    return FROM_MASTER_ERROR;
            }
            else if ( oItem.nKind == FROM_MASTER_TILE )
            {
                oTile = oItem.oTile;
                nTrace = oItem.nTrace;
            }
            else if ( oItem.nKind == FROM_MASTER_FRAME )
            {
                m_nFrame = oItem.nFrame;
                m_pGate = oItem.pGate;
            }
            return oItem.nKind;
        }

        virtual BOOL RequestWork( void )
        {
            CTaskMaster::SEvent oEvent;

            oEvent.nKind = CTaskMaster::SEvent::EVENT_REQUEST;
            oEvent.nTask = m_nIndex;
            m_oMaster.PostEvent( std::move( oEvent ) );
            return TRUE;
        }

        virtual IRenderBackend *MakeBackend( void )
        {
            if ( m_nIndex < m_oMaster.m_nGpuTasks )
            {
                std::string     strError;
                IRenderBackend *pBackend = RayDevice::MakeCuda( strError );

                if ( pBackend )
                    return pBackend;
                fprintf( stderr, "No GPU for task %d: %s\n", m_nIndex, strError.c_str() );
            }
            return new CCpuBackend;
        }

        virtual BOOL PixelsToMaster( uint32_t nTrace, const STile &oTile, const CRayCounts &oCounts, const std::vector<double> &anColors )
        {
            CTaskMaster::SEvent oEvent;

            oEvent.nKind = CTaskMaster::SEvent::EVENT_PIXELS;
            oEvent.nTask = m_nIndex;
            oEvent.nTrace = nTrace;
            oEvent.oTile = oTile;
            oEvent.oCounts = oCounts;
            oEvent.anColors = anColors;
            m_oMaster.PostEvent( std::move( oEvent ) );
            return TRUE;
        }
};

CThreadTaskMaster::CThreadTaskMaster( void ) :
    m_nSceneTrace( 0 )
{
}

CThreadTaskMaster::~CThreadTaskMaster( void )
{
    EndTasks();
}

BOOL CThreadTaskMaster::SpawnTasks( int nTasksToSpawn )
{
    EndTasks();
    if ( nTasksToSpawn <= 0 )
        nTasksToSpawn = 1;

    for ( int nCount = 0; nCount < nTasksToSpawn; nCount++ )
    {
        m_apWorkers.push_back( new CWorker( nCount, *this ) );
        TaskStarted( nCount );
    }
    return TRUE;
}

BOOL CThreadTaskMaster::EndTasks( void )
{
    SInbox oStop;

    oStop.nKind = CTaskSlave::FROM_MASTER_STOP;
    for ( size_t nCount = 0; nCount < m_apWorkers.size(); nCount++ )
        m_apWorkers[ nCount ]->Send( oStop );
    for ( size_t nCount = 0; nCount < m_apWorkers.size(); nCount++ )
    {
        m_apWorkers[ nCount ]->Join();
        delete m_apWorkers[ nCount ];
    }
    m_apWorkers.clear();
    m_pScene.reset();
    m_pGate.reset();
    m_nSceneTrace = 0;
    ForgetTasks();
    return TRUE;
}

BOOL CThreadTaskMaster::SceneToTask( int nTask, CScene &oScene )
{
    if ( ( nTask < 0 ) || ( nTask >= (int)m_apWorkers.size() ) )
        return FALSE;

        // The workers share one copy of the scene, made once a trace through
        // its JSON (with its large files beside it, not in base64), as an
        // engine gets it, and prepared to trace so that tracing only reads
        // it. It is a copy, so the master's own scene can be edited while the
        // workers trace. The copy is read from the JSON tree itself, not from
        // its text: the tree's numbers are the scene's own doubles, which the
        // text would only carry and read back exactly, so the copy is the same.
    if ( ! m_pScene || m_nSceneTrace != m_nTrace )
    {
        RayJson::SDataSet                       oData;
        std::unique_ptr<IASLib::CObjectNode>    pTree;

        {
            RayJson::CDataCollector oCollect( oData );
            RayJson::CEmbedData     oEmbed;

            pTree.reset( oScene.ToJsonTree() );
        }

        std::shared_ptr<CScene> pCopy = std::make_shared<CScene>();
        RayJson::CDataSource    oSource( oData );

        if ( pCopy->FromJsonTree( *pTree ) != 0 )
            pCopy.reset();
        else
            pCopy->PrepareToTrace();
        m_pScene = pCopy;
        m_pGate.reset();
        m_nSceneTrace = m_nTrace;
    }

    SInbox oItem;

    oItem.nKind = CTaskSlave::FROM_MASTER_SCENE;
    oItem.pScene = m_pScene;
    m_apWorkers[ (size_t)nTask ]->Send( oItem );
    return TRUE;
}

BOOL CThreadTaskMaster::TileHasPatches( const STile &oTile )
{
        // Only for a scene of this trace that the workers aren't stepping to
        // a frame: they only read it, so the master may too.
    if ( ! m_pScene || m_nSceneTrace != m_nTrace || m_pGate )
        return FALSE;
    if ( m_nProbeTrace != m_nTrace || m_abPatchBlocks.empty() )
    {
        CScene    &oScene = *m_pScene;
        CSettings &oSettings = oScene.GetSettings();
        int        nWidth = oSettings.GetImageWidth();
        int        nHeight = oSettings.GetImageHeight();

        m_nProbeTrace = m_nTrace;
        m_nProbeRays = 0;
        m_nProbeAcross = ( nWidth + PROBE_BLOCK - 1 ) / PROBE_BLOCK;
        m_nProbeDown = ( nHeight + PROBE_BLOCK - 1 ) / PROBE_BLOCK;
        if ( m_nProbeAcross <= 0 || m_nProbeDown <= 0 )
            return FALSE;

        std::vector<unsigned char> abHit( (size_t)m_nProbeAcross * (size_t)m_nProbeDown, 0 );
        CCamera                   &oCamera = oScene.GetCamera();
        CRayCounts                *pWas = CScene::ArmRayCounts( NULL );

            // The camera's aim alone (no lens): a lens's image is the same
            // picture, give or take its blur.
        CCamera::SetAimOnly( TRUE );
        for ( int nY = 0; nY < m_nProbeDown; nY++ )
        {
            for ( int nX = 0; nX < m_nProbeAcross; nX++ )
            {
                CRay    oRay;
                CVector oHit;
                FLT     nImageX = (FLT)( (std::min)( nX * PROBE_BLOCK + PROBE_BLOCK / 2, nWidth - 1 ) ) + 0.5;
                FLT     nImageY = (FLT)( (std::min)( nY * PROBE_BLOCK + PROBE_BLOCK / 2, nHeight - 1 ) ) + 0.5;

                oRay.CreateRayAt( oScene, nImageX, nImageY, -1, -1 );
                m_nProbeRays++;

                CObjects *pHit = oScene.ClosestHit( oRay, oHit, NULL );

                if ( pHit && dynamic_cast<CBezier *>( pHit ) )
                    abHit[ (size_t)nY * (size_t)m_nProbeAcross + (size_t)nX ] = 1;
            }
        }
        CCamera::SetAimOnly( FALSE );
        CScene::ArmRayCounts( pWas );
        (void)oCamera;

            // Each hit block and those around it.
        m_abPatchBlocks.assign( abHit.size(), 0 );
        for ( int nY = 0; nY < m_nProbeDown; nY++ )
        {
            for ( int nX = 0; nX < m_nProbeAcross; nX++ )
            {
                if ( ! abHit[ (size_t)nY * (size_t)m_nProbeAcross + (size_t)nX ] )
                    continue;
                for ( int nDY = -1; nDY <= 1; nDY++ )
                {
                    for ( int nDX = -1; nDX <= 1; nDX++ )
                    {
                        int nBX = nX + nDX;
                        int nBY = nY + nDY;

                        if ( nBX >= 0 && nBY >= 0 && nBX < m_nProbeAcross && nBY < m_nProbeDown )
                            m_abPatchBlocks[ (size_t)nBY * (size_t)m_nProbeAcross + (size_t)nBX ] = 1;
                    }
                }
            }
        }
    }

    int nX0 = oTile.nLeft / PROBE_BLOCK;
    int nY0 = oTile.nTop / PROBE_BLOCK;
    int nX1 = (std::min)( ( oTile.nLeft + oTile.nWidth - 1 ) / PROBE_BLOCK, m_nProbeAcross - 1 );
    int nY1 = (std::min)( ( oTile.nTop + oTile.nHeight - 1 ) / PROBE_BLOCK, m_nProbeDown - 1 );

    for ( int nY = nY0; nY <= nY1; nY++ )
    {
        for ( int nX = nX0; nX <= nX1; nX++ )
        {
            if ( m_abPatchBlocks[ (size_t)nY * (size_t)m_nProbeAcross + (size_t)nX ] )
                return TRUE;
        }
    }
    return FALSE;
}

long long CThreadTaskMaster::GetPatchBlocks( void ) const
{
    long long nBlocks = 0;

    for ( unsigned char bBlock : m_abPatchBlocks )
        nBlocks += bBlock;
    return nBlocks;
}

    // With GPU and CPU workers both, the GPU's are engine 0 and the CPU's
    // engine 1, so the trace's engine table shows each's share.
int CThreadTaskMaster::EngineOf( int nTask ) const
{
    if ( m_nGpuTasks <= 0 || m_nGpuTasks >= (int)m_apWorkers.size() )
        return 0;
    return ( nTask < m_nGpuTasks ) ? 0 : 1;
}

std::string CThreadTaskMaster::EngineName( int nEngine ) const
{
    if ( m_nGpuTasks <= 0 || m_nGpuTasks >= (int)m_apWorkers.size() )
        return ( m_nGpuTasks > 0 ) ? "gpu" : "threads";
    return ( nEngine == 0 ) ? "gpu" : "threads";
}

int CThreadTaskMaster::EngineTasks( int nEngine ) const
{
    if ( m_nGpuTasks <= 0 || m_nGpuTasks >= (int)m_apWorkers.size() )
        return (int)m_apWorkers.size();
    return ( nEngine == 0 ) ? m_nGpuTasks : (int)m_apWorkers.size() - m_nGpuTasks;
}

BOOL CThreadTaskMaster::TileToTask( int nTask, uint32_t nTrace, const STile &oTile )
{
    if ( ( nTask < 0 ) || ( nTask >= (int)m_apWorkers.size() ) )
        return FALSE;

    SInbox oItem;

    oItem.nKind = CTaskSlave::FROM_MASTER_TILE;
    oItem.oTile = oTile;
    oItem.nTrace = nTrace;
    m_apWorkers[ (size_t)nTask ]->Send( oItem );
    return TRUE;
}

BOOL CThreadTaskMaster::FrameToTask( int nTask, FLT nFrame )
{
    if ( ( nTask < 0 ) || ( nTask >= (int)m_apWorkers.size() ) || ! m_pScene )
        return FALSE;
        // The first task this trace makes the gate every live worker passes.
    if ( m_nSceneTrace + 1 == m_nTrace )
    {
        m_pGate = std::make_shared<CFrameGate>( GetTaskCount() );
        m_nSceneTrace = m_nTrace;
    }
    else if ( m_nSceneTrace != m_nTrace || ! m_pGate )
        return FALSE;

    SInbox oItem;

    oItem.nKind = CTaskSlave::FROM_MASTER_FRAME;
    oItem.nFrame = nFrame;
    oItem.pGate = m_pGate;
    m_apWorkers[ (size_t)nTask ]->Send( oItem );
    return TRUE;
}
