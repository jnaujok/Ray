#include "Globals.h"

#include "Scene.h"

#include <set>
#include "SocketTaskMaster.h"
#include "WireProtocol.h"

#include "Exceptions/Exception.h"
#include "Sockets/ServerSocket.h"
#include "Sockets/Socket.h"
#include "Streams/SocketStream.h"
#include "Threading/Thread.h"

#include <chrono>
#include <stdio.h>

namespace
{
    long long NowMs( void )
    {
        return (long long)std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now().time_since_epoch() ).count();
    }
}

    // How often the background acceptor looks up from waiting to see if it
    // should stop.
#define ACCEPT_POLL_MS      250

    // One connected rayengine, which runs one or more tasks (its hello
    // says how many): task numbers m_nFirstTask on. The master thread writes
    // to it; a reader thread takes what it sends back (requests and pixels,
    // each from one of its tasks) and posts it to the master. Each direction
    // is its own SJSON stream, so each has its own encoder or decoder, used
    // by one thread only.
class CSocketTaskMaster::CConnection : public IASLib::CThread
{
    protected:
        CSocketTaskMaster          &m_oMaster;
        int                         m_nFirstTask;
        int                         m_nTasks;
        uint32_t                    m_nSceneTrace;  // the trace whose scene it has (master's thread only)
        IASLib::CSocket            *m_pSocket;
        IASLib::CSocketStream       m_oOut;     // owns the socket
        IASLib::CSocketStream       m_oIn;      // shares it
        IASLib::CMutex              m_mutexSend;    // the master's thread and the heartbeat's both send
        std::atomic<long long>      m_nLastSentMs;
        std::atomic<long long>      m_nLastHeardMs;
        std::atomic<bool>           m_bDropped;
        std::set<std::string>       m_oSent;    // the keys of the files the engine has (master's thread only)
        std::string                 m_strName;  // its machine's name and address

        void Send( uint8_t nTag, const std::string &strPayload )
        {
            IASLib::CMutexLock oLock( m_mutexSend );

            RayWire::SendFrame( m_oOut, nTag, strPayload );
            m_nLastSentMs = NowMs();
        }

    public:
        CConnection( CSocketTaskMaster &oMaster, IASLib::CSocket *pSocket ) :
            IASLib::CThread( "rayengine connection", true, false, true ),
            m_oMaster( oMaster ),
            m_nFirstTask( -1 ),
            m_nTasks( 1 ),
            m_nSceneTrace( 0 ),
            m_pSocket( pSocket ),
            m_oOut( pSocket ),
            m_oIn( pSocket ),
            m_nLastSentMs( NowMs() ),
            m_nLastHeardMs( NowMs() ),
            m_bDropped( false )
        {
            m_oIn.SetNoDelete();
        }

        virtual ~CConnection( void ) {}

        void SetFirstTask( int nTask ) { m_nFirstTask = nTask; }
        const std::string &GetName( void ) const { return m_strName; }

            /// Steps the engine's scene, the last trace's, to nFrame for
            /// trace nTrace, once for all its tasks. FALSE if it doesn't
            /// have the last trace's scene.
        bool SendFrame( uint32_t nTrace, FLT nFrame )
        {
            if ( m_nSceneTrace == nTrace )
                return true;
            if ( m_nSceneTrace + 1 != nTrace )
                return false;
            Send( MESSAGE_FRAME, RayWire::EncodeFrame( nTrace, (double)nFrame ) );
            m_nSceneTrace = nTrace;
            return true;
        }
        int GetFirstTask( void ) const { return m_nFirstTask; }
        int GetTasks( void ) const { return m_nTasks; }

            /// Reads the engine's hello. Call before Start().
        bool Handshake( void )
        {
            uint8_t     nTag;
            std::string strPayload;
            uint32_t    nTasks = 1;

            if ( ! RayWire::ReceiveFrame( m_oIn, nTag, strPayload ) )
                return false;
            std::string strName;

            if ( nTag != MESSAGE_HELLO || ! RayWire::DecodeHello( strPayload, nTasks, strName ) )
                return false;
            m_nTasks = (int)nTasks;

            std::string strAddress;

            try
            {
                const char *strFrom = m_pSocket->GetAddressString( true, false );

                strAddress = strFrom ? strFrom : "";
            }
            catch ( IASLib::CException & )
            {
            }
            m_strName = strName.empty() ? strAddress : strAddress.empty() ? strName : strName + " (" + strAddress + ")";
            if ( m_strName.empty() )
                m_strName = "engine";
            return true;
        }

            /// Sends the files the scene of trace nTrace names that the
            /// engine hasn't had yet, then the scene, unless it has it: the
            /// engine reads it once for all its tasks.
        void SendScene( uint32_t nTrace, const std::string &strPacket, const RayJson::SDataSet &oData )
        {
            if ( m_nSceneTrace == nTrace )
                return;
            for ( const auto &oFile : oData )
            {
                if ( m_oSent.count( oFile.first ) == 0 )
                {
                    Send( MESSAGE_DATA, *oFile.second );
                    m_oSent.insert( oFile.first );
                }
            }
            Send( MESSAGE_SCENE, strPacket );
            m_nSceneTrace = nTrace;
        }

        void SendTile( int nTask, uint32_t nTrace, const STile &oTile )
        {
            Send( MESSAGE_TILE, RayWire::ForTask( (uint32_t)( nTask - m_nFirstTask ), RayWire::EncodeTile( nTrace, oTile ) ) );
        }

        void SendStop( void )
        {
            Send( MESSAGE_STOP, std::string() );
        }

            /// Sends a heartbeat if the line has been quiet for nIntervalMs,
            /// and drops the engine (closing the line) if it has said nothing
            /// for nTimeoutMs. TRUE if it was dropped just now.
        bool Beat( int nIntervalMs, int nTimeoutMs )
        {
            long long nNow = NowMs();

            if ( m_bDropped )
                return false;
            if ( nNow - m_nLastHeardMs > nTimeoutMs )
            {
                m_bDropped = true;
                Shutdown();
                return true;
            }
            if ( nNow - m_nLastSentMs >= nIntervalMs )
                SendHeartbeat( nIntervalMs );
            return false;
        }


        void SendHeartbeat( int nIntervalMs )
        {
            try
            {
                Send( MESSAGE_HEARTBEAT, RayWire::EncodeHeartbeat( (uint32_t)nIntervalMs ) );
            }
            catch ( IASLib::CException & )
            {
            }
        }

            /// Stops the reader by closing the connection under it.
        void Shutdown( void )
        {
            if ( m_pSocket )
                m_pSocket->Shutdown();
        }

        virtual void *Run( void )
        {
            uint8_t     nTag;
            std::string strPayload;

            try
            {
                while ( RayWire::ReceiveFrame( m_oIn, nTag, strPayload ) )
                {
                    CTaskMaster::SEvent oEvent;
                    uint32_t            nTask;

                    m_nLastHeardMs = NowMs();
                    if ( nTag == MESSAGE_HEARTBEAT )
                        continue;
                    if ( nTag != MESSAGE_REQUEST && nTag != MESSAGE_PIXELS )
                        continue;
                    if ( ! RayWire::TaskOf( strPayload, nTask ) || nTask >= (uint32_t)m_nTasks )
                        break;      // A damaged stream can't be followed.

                    oEvent.nTask = m_nFirstTask + (int)nTask;
                    if ( nTag == MESSAGE_REQUEST )
                        oEvent.nKind = CTaskMaster::SEvent::EVENT_REQUEST;
                    else if ( nTag == MESSAGE_PIXELS )
                    {

                        oEvent.nKind = CTaskMaster::SEvent::EVENT_PIXELS;
                        if ( ! RayWire::DecodePixels( strPayload, oEvent.nTrace, oEvent.oTile, oEvent.oCounts, oEvent.anColors ) )
                            break;      // A damaged stream can't be followed.
                    }
                    else
                        continue;
                    m_oMaster.PostEvent( std::move( oEvent ) );
                }
            }
            catch ( ... )
            {
            }

            if ( ! m_oMaster.m_bClosing )
                PostLost();
            return NULL;
        }

            /// Tells the master every task of the engine is gone.
        void PostLost( void )
        {
            for ( int nTask = 0; nTask < m_nTasks; nTask++ )
            {
                CTaskMaster::SEvent oLost;

                oLost.nKind = CTaskMaster::SEvent::EVENT_LOST;
                oLost.nTask = m_nFirstTask + nTask;
                m_oMaster.PostEvent( std::move( oLost ) );
            }
        }
};

    // Accepts engines that connect after SpawnTasks, and tells the master.
class CSocketTaskMaster::CAcceptor : public IASLib::CThread
{
    protected:
        CSocketTaskMaster  &m_oMaster;

    public:
        explicit CAcceptor( CSocketTaskMaster &oMaster ) :
            IASLib::CThread( "rayengine acceptor", true, false, true ),
            m_oMaster( oMaster )
        {
        }

        virtual void *Run( void )
        {
            while ( ! m_oMaster.m_bClosing )
            {
                IASLib::CSocket *pSocket = m_oMaster.m_pServer->Accept( ACCEPT_POLL_MS );

                if ( pSocket == NULL )
                    continue;

                int nTasks = 0;
                int nTask = m_oMaster.AddConnection( pSocket, nTasks );

                for ( int nIndex = 0; nTask >= 0 && nIndex < nTasks; nIndex++ )
                {
                    CTaskMaster::SEvent oJoined;

                    oJoined.nKind = CTaskMaster::SEvent::EVENT_JOINED;
                    oJoined.nTask = nTask + nIndex;
                    m_oMaster.PostEvent( std::move( oJoined ) );
                }
            }
            return NULL;
        }
};

    // Sends heartbeats to the engines and drops silent ones.
class CSocketTaskMaster::CHeartbeat : public IASLib::CThread
{
    protected:
        CSocketTaskMaster  &m_oMaster;
        std::atomic<bool>   m_bStop;

    public:
        explicit CHeartbeat( CSocketTaskMaster &oMaster ) :
            IASLib::CThread( "rayengine heartbeat", true, false, true ),
            m_oMaster( oMaster ),
            m_bStop( false )
        {
        }

        void Stop( void ) { m_bStop = true; }

        virtual void *Run( void )
        {
            int nSleep = m_oMaster.m_nHeartbeatMs / ( RAY_WIRE_HEARTBEATS_PER_TIMEOUT * 4 );

            if ( nSleep < 10 )
                nSleep = 10;
            if ( nSleep > 250 )
                nSleep = 250;
            while ( ! m_bStop )
            {
                m_oMaster.Beat();
                IASLib::CThread::Millisleep( nSleep );
            }
            return NULL;
        }
};

void CSocketTaskMaster::Beat( void )
{
    std::vector<CConnection *> apConnections = Connections();
    int                        nInterval = m_nHeartbeatMs / RAY_WIRE_HEARTBEATS_PER_TIMEOUT;

    for ( CConnection *pConnection : apConnections )
    {
            // The master hears of a dropped engine at once, without waiting
            // for its reader to see the line close (on some systems a
            // shutdown doesn't wake a blocked read); a second word from the
            // reader changes nothing.
        if ( pConnection->Beat( ( nInterval > 0 ) ? nInterval : 1, m_nHeartbeatMs ) && ! m_bClosing )
            pConnection->PostLost();
    }
}

CSocketTaskMaster::CSocketTaskMaster( int nPort, int nAcceptTimeoutSeconds ) :
    m_nPort( ( nPort > 0 ) ? nPort : 0 ),
    m_nAcceptTimeoutMs( nAcceptTimeoutSeconds * 1000 ),
    m_pServer( NULL ),
    m_pAcceptor( NULL ),
    m_pHeartbeat( NULL ),
    m_nHeartbeatMs( RAY_WIRE_DEFAULT_HEARTBEAT_MS ),
    m_bClosing( false )
{
        // Engines are on other machines: a tile not back in time goes to
        // another (see CTaskMaster::SetTileLimit).
    SetTileLimit( RAY_DEFAULT_TILE_LIMIT_MS );
}

CSocketTaskMaster::~CSocketTaskMaster( void )
{
    EndTasks();
    delete m_pServer;
}

BOOL CSocketTaskMaster::Listen( void )
{
    if ( m_pServer )
        return TRUE;

    try
    {
        m_pServer = new IASLib::CServerSocket( m_nPort );
        if ( m_nPort == 0 )
            m_nPort = m_pServer->GetLocalPort();
    }
    catch ( IASLib::CException &oException )
    {
        m_strLastError = (const char *)oException.GetMessage();
        delete m_pServer;
        m_pServer = NULL;
        return FALSE;
    }
    return TRUE;
}

std::vector<CSocketTaskMaster::CConnection *> CSocketTaskMaster::Connections( void )
{
    IASLib::CMutexLock          oLock( m_mutexConnections );
    std::vector<CConnection *>  apConnections;

        // m_apConnections lists a connection once for each of its tasks.
    for ( size_t nTask = 0; nTask < m_apConnections.size(); nTask++ )
    {
        if ( nTask == 0 || m_apConnections[ nTask ] != m_apConnections[ nTask - 1 ] )
            apConnections.push_back( m_apConnections[ nTask ] );
    }
    return apConnections;
}

int CSocketTaskMaster::AddConnection( IASLib::CSocket *pSocket, int &nTasks )
{
    CConnection *pConnection = new CConnection( *this, pSocket );
    bool         bAccepted = false;

    try
    {
        bAccepted = pConnection->Handshake();
    }
    catch ( IASLib::CException & )
    {
    }

    if ( ! bAccepted )
    {
            // Not a rayengine (or a different version of one): drop it.
        delete pConnection;
        return -1;
    }

    int nTask;

    nTasks = pConnection->GetTasks();
    {
        IASLib::CMutexLock oLock( m_mutexConnections );

        nTask = (int)m_apConnections.size();
        pConnection->SetFirstTask( nTask );
        m_apConnections.insert( m_apConnections.end(), (size_t)nTasks, pConnection );
    }
    pConnection->Start();
        // Tells it the interval at once.
    pConnection->SendHeartbeat( ( m_nHeartbeatMs / RAY_WIRE_HEARTBEATS_PER_TIMEOUT > 0 ) ? m_nHeartbeatMs / RAY_WIRE_HEARTBEATS_PER_TIMEOUT : 1 );
    return nTask;
}

CSocketTaskMaster::CConnection *CSocketTaskMaster::GetConnection( int nTask )
{
    IASLib::CMutexLock oLock( m_mutexConnections );

    if ( ( nTask < 0 ) || ( nTask >= (int)m_apConnections.size() ) )
        return NULL;
    return m_apConnections[ (size_t)nTask ];
}

BOOL CSocketTaskMaster::SpawnTasks( int nTasksToSpawn )
{
    EndTasks();
    if ( ! Listen() )
        return FALSE;

    m_bClosing = false;
    m_pHeartbeat = new CHeartbeat( *this );
    m_pHeartbeat->Start();
    while ( GetTaskCount() < nTasksToSpawn )
    {
        IASLib::CSocket *pSocket = NULL;

        try
        {
            pSocket = m_pServer->Accept( m_nAcceptTimeoutMs );
        }
        catch ( IASLib::CException &oException )
        {
            m_strLastError = (const char *)oException.GetMessage();
            return FALSE;
        }

        if ( pSocket == NULL )
        {
            char achMessage[ 128 ];

            snprintf( achMessage, sizeof( achMessage ), "Timed out waiting for engines: %d of %d tasks connected",
                      GetTaskCount(), nTasksToSpawn );
            m_strLastError = achMessage;
            return FALSE;
        }

        int nTasks = 0;
        int nTask = AddConnection( pSocket, nTasks );

        for ( int nIndex = 0; nTask >= 0 && nIndex < nTasks; nIndex++ )
            TaskStarted( nTask + nIndex );
    }

        // Engines that come later join as they connect.
    m_pAcceptor = new CAcceptor( *this );
    m_pAcceptor->Start();
    return TRUE;
}

BOOL CSocketTaskMaster::EndTasks( void )
{
    std::vector<CConnection *> apConnections;

    m_bClosing = true;
    if ( m_pAcceptor )
    {
        m_pAcceptor->Join();
        delete m_pAcceptor;
        m_pAcceptor = NULL;
    }
    if ( m_pHeartbeat )
    {
        m_pHeartbeat->Stop();
        m_pHeartbeat->Join();
        delete m_pHeartbeat;
        m_pHeartbeat = NULL;
    }

    apConnections = Connections();
    {
        IASLib::CMutexLock oLock( m_mutexConnections );

        m_apConnections.clear();
    }
    for ( size_t nCount = 0; nCount < apConnections.size(); nCount++ )
    {
        try
        {
            apConnections[ nCount ]->SendStop();
        }
        catch ( IASLib::CException & )
        {
        }
        apConnections[ nCount ]->Shutdown();
    }
    for ( size_t nCount = 0; nCount < apConnections.size(); nCount++ )
    {
        apConnections[ nCount ]->Join();
        delete apConnections[ nCount ];
    }
    ForgetTasks();
    return TRUE;
}

BOOL CSocketTaskMaster::SceneToTask( int nTask, CScene &oScene )
{
    CConnection *pConnection = GetConnection( nTask );

    if ( pConnection == NULL )
        return FALSE;
    try
    {
            // Each connection is its own SJSON stream, but a scene starts its
            // stream afresh (a new encoder's first packet, sequence 0), so the
            // packet depends only on the scene: encoded once a trace, it goes
            // to every engine. Tiles and pixels aren't SJSON, so nothing
            // else on the stream depends on it.
        if ( m_nScenePacketTrace != m_nTrace || m_strScenePacket.empty() )
        {
            RayWire::CEncoder oEncoder( RAY_WIRE_MASTER_ID );

            m_oSceneData.clear();
            m_strScenePacket = oEncoder.Scene( oScene, m_oSceneData );
            m_nScenePacketTrace = m_nTrace;
        }
        pConnection->SendScene( m_nTrace, m_strScenePacket, m_oSceneData );
    }
    catch ( IASLib::CException &oException )
    {
        m_strLastError = (const char *)oException.GetMessage();
        return FALSE;
    }
    return TRUE;
}

BOOL CSocketTaskMaster::TileToTask( int nTask, uint32_t nTrace, const STile &oTile )
{
    CConnection *pConnection = GetConnection( nTask );

    if ( pConnection == NULL )
        return FALSE;
    try
    {
        pConnection->SendTile( nTask, nTrace, oTile );
    }
    catch ( IASLib::CException &oException )
    {
        m_strLastError = (const char *)oException.GetMessage();
        return FALSE;
    }
    return TRUE;
}

BOOL CSocketTaskMaster::FrameToTask( int nTask, FLT nFrame )
{
    CConnection *pConnection = GetConnection( nTask );

    if ( pConnection == NULL )
        return FALSE;
    try
    {
        return pConnection->SendFrame( m_nTrace, nFrame ) ? TRUE : FALSE;
    }
    catch ( IASLib::CException &oException )
    {
        m_strLastError = (const char *)oException.GetMessage();
    }
    return FALSE;
}

int CSocketTaskMaster::EngineOf( int nTask ) const
{
    CConnection *pConnection = const_cast<CSocketTaskMaster *>( this )->GetConnection( nTask );

    return pConnection ? pConnection->GetFirstTask() : 0;
}

std::string CSocketTaskMaster::EngineName( int nEngine ) const
{
    CConnection *pConnection = const_cast<CSocketTaskMaster *>( this )->GetConnection( nEngine );

    return pConnection ? pConnection->GetName() : std::string( "engine" );
}

int CSocketTaskMaster::EngineTasks( int nEngine ) const
{
    CConnection *pConnection = const_cast<CSocketTaskMaster *>( this )->GetConnection( nEngine );

    return pConnection ? pConnection->GetTasks() : 1;
}
