#include "Globals.h"

#include "Scene.h"
#include "SocketTaskSlave.h"
#include "WireProtocol.h"

#include "Exceptions/Exception.h"
#include "Sockets/ClientSocket.h"
#include "Streams/SocketStream.h"
#include "Threading/Thread.h"

#include <chrono>
#include <errno.h>
#include <string.h>
#include <time.h>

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
            IASLib::CThread( "rayengine heartbeat", true ),
            m_oEngine( oEngine ),
            m_bStop( false )
        {
            SetNoDelete( true );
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

CSocketTaskSlave::CSocketTaskSlave( void ) :
    m_pStream( NULL ),
    m_pIn( NULL ),
    m_pSocket( NULL ),
    m_pHeartbeat( NULL ),
    m_nLastSentMs( 0 ),
    m_nLastHeardMs( 0 ),
    m_nIntervalMs( RAY_WIRE_DEFAULT_HEARTBEAT_MS / RAY_WIRE_HEARTBEATS_PER_TIMEOUT ),
    m_bWaiting( false ),
    m_oDecoder( RAY_WIRE_ENGINE_ID, RAY_WIRE_MASTER_ID )
{
}

CSocketTaskSlave::~CSocketTaskSlave( void )
{
    Disconnect();
}

void CSocketTaskSlave::StopHeartbeat( void )
{
    if ( m_pHeartbeat )
    {
        m_pHeartbeat->Stop();
        m_pHeartbeat->Join();
        delete m_pHeartbeat;
        m_pHeartbeat = NULL;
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

    if ( m_bWaiting && nNow - m_nLastHeardMs > (long long)nInterval * RAY_WIRE_HEARTBEATS_PER_TIMEOUT )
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
            IASLib::CMutexLock oLock( m_mutexSend );

                // Reading and sending go through streams of their own, since
                // the heartbeat thread sends while the engine reads.
            m_pStream = new IASLib::CSocketStream( pSocket );
            m_pIn = new IASLib::CSocketStream( pSocket );
            m_pIn->SetNoDelete();
            m_pSocket = pSocket;
            break;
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

    if ( ! Send( MESSAGE_HELLO, RayWire::EncodeHello() ) )
        return FALSE;
    m_nLastHeardMs = NowMs();
    m_pHeartbeat = new CHeartbeat( *this );
    m_pHeartbeat->Start();
    return TRUE;
}

CTaskSlave::EMessage CSocketTaskSlave::FromMaster( std::unique_ptr<CScene> &pScene, STile &oTile, uint32_t &nTrace )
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
            bGot = RayWire::ReceiveFrame( *m_pIn, nTag, strPayload );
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
            return FROM_MASTER_SCENE;

        case MESSAGE_TILE:
            if ( ! RayWire::DecodeTile( strPayload, nTrace, oTile ) )
            {
                m_strLastError = "A tile from the master could not be read";
                return FROM_MASTER_ERROR;
            }
            return FROM_MASTER_TILE;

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
    return Send( MESSAGE_REQUEST, std::string() );
}

BOOL CSocketTaskSlave::PixelsToMaster( uint32_t nTrace, const STile &oTile, const CRayCounts &oCounts, const std::vector<double> &anColors )
{
    return Send( MESSAGE_PIXELS, RayWire::EncodePixels( nTrace, oTile, oCounts, anColors ) );
}
