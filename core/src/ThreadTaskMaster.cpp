#include "Globals.h"

#include <stdio.h>

#include "Scene.h"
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
