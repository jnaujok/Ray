#include "Globals.h"

#include "Scene.h"
#include "SocketTaskSlave.h"
#include "WireProtocol.h"
#include "WorkQueue.h"

#include "Exceptions/Exception.h"
#include "Sockets/ClientSocket.h"
#include "Streams/SocketStream.h"
#include "Threading/Thread.h"

#include <chrono>
#include <errno.h>
#include <string.h>
#include <time.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

namespace
{
    long long NowMs( void )
    {
        return (long long)std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now().time_since_epoch() ).count();
    }
}

    // Sends heartbeats, and watches for a silent master.
class CSocketTaskSlave::CHeartbeat : public IASLib::CThread
{
    protected:
        CSocketTaskSlave   &m_oEngine;
        std::atomic<bool>   m_bStop;

    public:
        explicit CHeartbeat( CSocketTaskSlave &oEngine ) :
            IASLib::CThread( "rayengine heartbeat", true, false, true ),
            m_oEngine( oEngine ),
            m_bStop( false )
        {
        }

        void Stop( void ) { m_bStop = true; }

        virtual void *Run( void )
        {
            while ( ! m_bStop && m_oEngine.Beat() )
            {
                int nSleep = m_oEngine.m_nIntervalMs / 8;

                IASLib::CThread::Millisleep( ( nSleep < 10 ) ? 10 : ( nSleep > 250 ) ? 250 : nSleep );
            }
            return NULL;
        }
};

    // One of the engine's tasks: a thread tracing the tiles the master
    // gives it, from what the engine's reader hands it.
class CSocketTaskSlave::CWorker : public IASLib::CThread, public CTaskSlave
{
    public:
        struct SInbox
        {
            EMessage                    nKind = FROM_MASTER_STOP;
            std::shared_ptr<CScene>     pScene;     // FROM_MASTER_SCENE
            STile                       oTile;      // FROM_MASTER_TILE
            uint32_t                    nTrace = 0;
            FLT                         nFrame = 0.0;   // FROM_MASTER_FRAME
            std::shared_ptr<CFrameGate> pGate;
        };

    protected:
        CSocketTaskSlave   &m_oEngine;
        uint32_t            m_nTask;
        TWorkQueue<SInbox>  m_oInbox;
        bool                m_bTracing;

    public:
        std::atomic<bool>   m_bFailed;

        CWorker( CSocketTaskSlave &oEngine, uint32_t nTask ) :
            IASLib::CThread( "rayengine task", true, false, true ),
            m_oEngine( oEngine ),
            m_nTask( nTask ),
            m_bTracing( false ),
            m_bFailed( false )
        {
        }

        void Send( SInbox oItem )
        {
            m_oEngine.Handed( m_nTask );
            m_oInbox.Push( std::move( oItem ) );
        }

        virtual void *Run( void )
        {
            if ( ! RunEngine() )
            {
                    // Stops the reader too, by closing the line under it.
                m_bFailed = true;
                m_oEngine.Shutdown();
            }
            return NULL;
        }

        virtual EMessage FromMaster( std::shared_ptr<CScene> &pScene, STile &oTile, uint32_t &nTrace )
        {
            SInbox oItem = m_oInbox.Pop();

            m_oEngine.Taken( m_nTask, oItem.nKind == FROM_MASTER_TILE );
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
                m_bTracing = true;
                m_oEngine.m_nBusy++;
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
            return m_oEngine.RequestFor( m_nTask );
        }

        virtual BOOL PixelsToMaster( uint32_t nTrace, const STile &oTile, const CRayCounts &oCounts, const std::vector<double> &anColors )
        {
            BOOL bSent = m_oEngine.PixelsFor( m_nTask, nTrace, oTile, oCounts, anColors );

            if ( m_bTracing )
            {
                m_bTracing = false;
                m_oEngine.m_nBusy--;
            }
            return bSent;
        }
};

CSocketTaskSlave::CSocketTaskSlave( void ) :
    m_pStream( NULL ),
    m_pIn( NULL ),
    m_pSocket( NULL ),
    m_pHeartbeat( NULL ),
    m_nLastSentMs( 0 ),
    m_nLastHeardMs( 0 ),
    m_nIntervalMs( RAY_WIRE_DEFAULT_HEARTBEAT_MS / RAY_WIRE_HEARTBEATS_PER_TIMEOUT ),
    m_bWaiting( false ),
    m_nBusy( 0 ),
    m_nTasks( 1 ),
    m_nFromTask( 0 ),
    m_oDecoder( RAY_WIRE_ENGINE_ID, RAY_WIRE_MASTER_ID ),
    m_nLimit( (int)RAY_WIRE_MAX_TASKS ),
    m_nTurns( 0 ),
    m_bEnding( false ),
    m_bStopped( false ),
    m_nTilesSent( 0 ),
    m_nRaysSent( 0 )
{
}

CSocketTaskSlave::~CSocketTaskSlave( void )
{
    Disconnect();
}

void CSocketTaskSlave::StopHeartbeat( void )
{
    CHeartbeat *pHeartbeat = m_pHeartbeat.exchange( NULL );

    if ( pHeartbeat )
    {
        pHeartbeat->Stop();
        pHeartbeat->Join();
        delete pHeartbeat;
    }
}

void CSocketTaskSlave::Disconnect( void )
{
    StopHeartbeat();

    IASLib::CMutexLock oLock( m_mutexSend );

    delete m_pIn;
    m_pIn = NULL;
    delete m_pStream;       // closes and deletes the socket
    m_pStream = NULL;
    m_pSocket = NULL;
}

BOOL CSocketTaskSlave::Beat( void )
{
    long long nNow = NowMs();
    int       nInterval = m_nIntervalMs;

        // Only while it waits for work: not while it reads a scene (which
        // may take minutes) or traces.
    if ( m_bWaiting && m_nBusy == 0 && nNow - m_nLastHeardMs > (long long)nInterval * RAY_WIRE_HEARTBEATS_PER_TIMEOUT )
    {
            // The master has gone quiet: close the line under the read.
        IASLib::CMutexLock oLock( m_mutexSend );

        if ( m_pSocket )
            m_pSocket->Shutdown();
        return FALSE;
    }
    if ( nNow - m_nLastSentMs >= nInterval )
        return Send( MESSAGE_HEARTBEAT, std::string() );
    return TRUE;
}

BOOL CSocketTaskSlave::Connect( const char *strHost, int nPort, int nRetrySeconds )
{
    time_t  nGiveUp = time( NULL ) + nRetrySeconds;

    Disconnect();

    for ( ;; )
    {
        IASLib::CSocket *pSocket = NULL;

        try
        {
            pSocket = new IASLib::CClientSocket( strHost, nPort );
        }
        catch ( IASLib::CException &oException )
        {
            m_strLastError = oException.GetMessage();
            pSocket = NULL;
        }

        if ( pSocket && pSocket->IsConnected() )
        {
            return Attach( pSocket );
        }

        int nError = errno;

        delete pSocket;
        if ( time( NULL ) >= nGiveUp )
        {
            m_strLastError.Format( "Could not connect to %s:%d (%s)", strHost, nPort, strerror( nError ) );
            return FALSE;
        }
        IASLib::CThread::Millisleep( 250 );
    }
}

BOOL CSocketTaskSlave::Attach( IASLib::CSocket *pSocket )
{
    Disconnect();
    {
        IASLib::CMutexLock oLock( m_mutexSend );

            // Reading and sending go through streams of their own, since the
            // heartbeat thread sends while the engine reads.
        m_pStream = new IASLib::CSocketStream( pSocket );
        m_pIn = new IASLib::CSocketStream( pSocket );
        m_pIn->SetNoDelete();
        m_pSocket = pSocket;
    }
    return Hello();
}

BOOL CSocketTaskSlave::Hello( void )
{
    {
        std::lock_guard<std::mutex> oLock( m_mutexTurns );

        m_bEnding = false;
    }
    if ( ! Send( MESSAGE_HELLO, RayWire::EncodeHello( (uint32_t)m_nTasks, RayWire::MachineName() ) ) )
        return FALSE;
    if ( m_nLimit < m_nTasks && ! Send( MESSAGE_SHARE, RayWire::EncodeShare( (uint32_t)m_nLimit ) ) )
        return FALSE;
    m_nLastHeardMs = NowMs();
    CHeartbeat *pHeartbeat = new CHeartbeat( *this );
    pHeartbeat->Start();
    m_pHeartbeat = pHeartbeat;
    return TRUE;
}

CTaskSlave::EMessage CSocketTaskSlave::FromMaster( std::shared_ptr<CScene> &pScene, STile &oTile, uint32_t &nTrace )
{
    uint8_t     nTag;
    std::string strPayload;

    if ( m_pIn == NULL )
        return FROM_MASTER_ERROR;

        // Heartbeats only say the master is there.
    m_nLastHeardMs = NowMs();
    m_bWaiting = true;
    for ( ;; )
    {
        uint32_t nInterval;
        bool     bGot = false;
        bool     bThrew = false;

        try
        {
            bGot = RayWire::ReceiveFrame( *m_pIn, nTag, strPayload, &m_nLastHeardMs );
        }
        catch ( IASLib::CException &oException )
        {
            m_strLastError = oException.GetMessage();
            bThrew = true;
        }
        if ( ! bGot )
        {
            m_bWaiting = false;
            if ( m_pHeartbeat && NowMs() - m_nLastHeardMs > (long long)m_nIntervalMs * RAY_WIRE_HEARTBEATS_PER_TIMEOUT )
                m_strLastError = "The master stopped answering";
            else if ( ! bThrew )
                m_strLastError = "The master closed the connection";
            return FROM_MASTER_ERROR;
        }
        m_nLastHeardMs = NowMs();
        if ( nTag == MESSAGE_DATA )
        {
                // A file a scene to come names; kept by its key, worked out
                // here from its bytes.
            std::string strKey = RayJson::DataKey( strPayload );

            m_oData[ strKey ] = std::make_shared<const std::string>( std::move( strPayload ) );
            strPayload.clear();
            continue;
        }
        if ( nTag != MESSAGE_HEARTBEAT )
            break;
        if ( RayWire::DecodeHeartbeat( strPayload, nInterval ) )
            m_nIntervalMs = (int)nInterval;
    }
    m_bWaiting = false;

    switch ( nTag )
    {
        case MESSAGE_SCENE:
            pScene.reset( new CScene );
            if ( ! m_oDecoder.Scene( strPayload, *pScene, m_oData ) )
            {
                m_strLastError.Format( "The scene from the master could not be read: %s", m_oDecoder.GetError().c_str() );
                pScene.reset();
                return FROM_MASTER_ERROR;
            }
            pScene->PrepareToTrace();
            return FROM_MASTER_SCENE;

        case MESSAGE_TILE:
            if ( ! RayWire::TaskOf( strPayload, m_nFromTask ) || m_nFromTask >= (uint32_t)m_nTasks ||
                 ! RayWire::DecodeTile( strPayload, nTrace, oTile ) )
            {
                m_strLastError = "A tile from the master could not be read";
                return FROM_MASTER_ERROR;
            }
            return FROM_MASTER_TILE;

        case MESSAGE_FRAME:
        {
            double dFrame = 0.0;

            if ( ! RayWire::DecodeFrame( strPayload, nTrace, dFrame ) )
            {
                m_strLastError = "A frame from the master could not be read";
                return FROM_MASTER_ERROR;
            }
            m_nFrame = (FLT)dFrame;
            return FROM_MASTER_FRAME;
        }

        case MESSAGE_STOP:
            return FROM_MASTER_STOP;

        default:
            m_strLastError.Format( "Unexpected message %d from the master", (int)nTag );
            return FROM_MASTER_ERROR;
    }
}

BOOL CSocketTaskSlave::Send( uint8_t nTag, const std::string &strPayload )
{
    IASLib::CMutexLock oLock( m_mutexSend );

    if ( m_pStream == NULL )
        return FALSE;
    try
    {
        RayWire::SendFrame( *m_pStream, nTag, strPayload );
        m_nLastSentMs = NowMs();
    }
    catch ( IASLib::CException &oException )
    {
        m_strLastError = oException.GetMessage();
        return FALSE;
    }
    return TRUE;
}

BOOL CSocketTaskSlave::RequestWork( void )
{
    return RequestFor( 0 );
}

BOOL CSocketTaskSlave::PixelsToMaster( uint32_t nTrace, const STile &oTile, const CRayCounts &oCounts, const std::vector<double> &anColors )
{
    return PixelsFor( 0, nTrace, oTile, oCounts, anColors );
}

BOOL CSocketTaskSlave::RequestFor( uint32_t nTask )
{
    {
        std::unique_lock<std::mutex> oLock( m_mutexTurns );

        if ( nTask < m_abTurn.size() )
        {
                // Its last tile is done, so its turn is another's.
            if ( m_abTurn[ nTask ] )
            {
                m_abTurn[ nTask ] = 0;
                m_nTurns--;
                m_condTurns.notify_one();
            }
                // What the reader has handed it comes first: every task must
                // take a new scene, whether or not it has a turn, and it
                // asks again after that.
            m_condTurns.wait( oLock, [ this, nTask ] { return m_nTurns < m_nLimit || m_anInbox[ nTask ] > 0 || m_bEnding; } );
            if ( m_anInbox[ nTask ] > 0 || m_bEnding )
            {
                    // It may have been woken for the turn.
                m_condTurns.notify_one();
                return TRUE;
            }
            m_abTurn[ nTask ] = 1;
            m_nTurns++;
        }
    }
    return Send( MESSAGE_REQUEST, RayWire::ForTask( nTask, std::string() ) );
}

void CSocketTaskSlave::Handed( uint32_t nTask )
{
    {
        std::lock_guard<std::mutex> oLock( m_mutexTurns );

        m_anInbox[ nTask ]++;
    }
    m_condTurns.notify_all();
}

void CSocketTaskSlave::Taken( uint32_t nTask, bool bTile )
{
    std::lock_guard<std::mutex> oLock( m_mutexTurns );

    m_anInbox[ nTask ]--;
        // A tile the master owed it from before (a request the last trace
        // ended without answering) is traced without waiting for a turn.
    if ( bTile && ! m_abTurn[ nTask ] )
    {
        m_abTurn[ nTask ] = 1;
        m_nTurns++;
    }
}

void CSocketTaskSlave::SetLimit( int nLimit )
{
    nLimit = (std::max)( 0, (std::min)( nLimit, m_nTasks ) );
    {
        std::lock_guard<std::mutex> oLock( m_mutexTurns );

        if ( nLimit == m_nLimit )
            return;
        m_nLimit = nLimit;
    }
    m_condTurns.notify_all();
    Send( MESSAGE_SHARE, RayWire::EncodeShare( (uint32_t)nLimit ) );
}

bool CSocketTaskSlave::IsEnding( bool *pbStopped )
{
    std::lock_guard<std::mutex> oLock( m_mutexTurns );

    if ( pbStopped )
        *pbStopped = m_bStopped;
    return m_bEnding;
}

BOOL CSocketTaskSlave::PixelsFor( uint32_t nTask, uint32_t nTrace, const STile &oTile, const CRayCounts &oCounts,
                                  const std::vector<double> &anColors )
{
    if ( ! Send( MESSAGE_PIXELS, RayWire::ForTask( nTask, RayWire::EncodePixels( nTrace, oTile, oCounts, anColors ) ) ) )
        return FALSE;
    m_nTilesSent++;
    m_nRaysSent += (long long)oCounts.Total();
    return TRUE;
}

void CSocketTaskSlave::SetTasks( int nTasks )
{
    m_nTasks = ( nTasks < 1 ) ? 1 : ( nTasks > (int)RAY_WIRE_MAX_TASKS ) ? (int)RAY_WIRE_MAX_TASKS : nTasks;
}

void CSocketTaskSlave::Shutdown( void )
{
    IASLib::CMutexLock oLock( m_mutexSend );

    if ( m_pSocket )
        m_pSocket->Shutdown();
}

BOOL CSocketTaskSlave::RunEngine( void )
{
    std::vector< std::unique_ptr<CWorker> > apWorkers;
    BOOL                                    bStopped = FALSE;

    {
        std::lock_guard<std::mutex> oLock( m_mutexTurns );

        m_nTurns = 0;
        m_abTurn.assign( (size_t)m_nTasks, 0 );
        m_anInbox.assign( (size_t)m_nTasks, 0 );
    }
    for ( int nTask = 0; nTask < m_nTasks; nTask++ )
    {
        apWorkers.emplace_back( new CWorker( *this, (uint32_t)nTask ) );
        apWorkers.back()->Start();
    }

        // The scene is read once, and every task traces that copy.
    for ( ;; )
    {
        std::shared_ptr<CScene> pScene;
        CWorker::SInbox         oItem;
        EMessage                nKind = FromMaster( pScene, oItem.oTile, oItem.nTrace );

        if ( nKind == FROM_MASTER_SCENE )
        {
            oItem.nKind = FROM_MASTER_SCENE;
            oItem.pScene = pScene;
            for ( std::unique_ptr<CWorker> &pWorker : apWorkers )
                pWorker->Send( oItem );
        }
        else if ( nKind == FROM_MASTER_TILE )
        {
            oItem.nKind = FROM_MASTER_TILE;
            apWorkers[ m_nFromTask ]->Send( oItem );
        }
        else if ( nKind == FROM_MASTER_FRAME )
        {
                // Every task steps the one copy, together (CFrameGate).
            oItem.nKind = FROM_MASTER_FRAME;
            oItem.nFrame = m_nFrame;
            oItem.pGate = std::make_shared<CFrameGate>( (int)apWorkers.size() );
            for ( std::unique_ptr<CWorker> &pWorker : apWorkers )
                pWorker->Send( oItem );
        }
        else
        {
            bStopped = ( nKind == FROM_MASTER_STOP ) ? TRUE : FALSE;
            break;
        }
    }

    CWorker::SInbox oStop;
    BOOL            bFailed = FALSE;

        // Tasks waiting for a turn go on to their stop.
    {
        std::lock_guard<std::mutex> oLock( m_mutexTurns );

        m_bEnding = true;
        m_bStopped = ( bStopped != FALSE );
    }
    m_condTurns.notify_all();
    oStop.nKind = FROM_MASTER_STOP;
    for ( std::unique_ptr<CWorker> &pWorker : apWorkers )
        pWorker->Send( oStop );
    for ( std::unique_ptr<CWorker> &pWorker : apWorkers )
    {
        pWorker->Join();
        if ( pWorker->m_bFailed )
            bFailed = TRUE;
        m_nTilesTraced += pWorker->GetTilesTraced();
        m_nRaysTraced += pWorker->GetRaysTraced();
    }
    if ( bFailed && m_strLastError.GetLength() == 0 )
        m_strLastError = "A task could not reach the master";
    return ( bStopped && ! bFailed ) ? TRUE : FALSE;
}
