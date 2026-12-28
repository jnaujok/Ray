#include "Globals.h"

#include "Scene.h"

#include <set>
#include "Farm.h"
#include "SocketTaskMaster.h"
#include "SystemMemory.h"
#include "WireProtocol.h"

#include "Exceptions/Exception.h"
#include "Sockets/ServerSocket.h"
#include "Sockets/Socket.h"
#include "Streams/SocketStream.h"
#include "Threading/Thread.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if ! defined( _WIN32 )
#include <fcntl.h>
#include <netinet/tcp.h>
#include <poll.h>
#endif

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

    // Standing engines: how long a connection may take, and an engine to
    // answer a greeting (it may wait for its last render's process to end).
#define DIAL_CONNECT_MS     5000
#define DIAL_ANSWER_MS      15000
    // How long until the next try: from the first of these, half as long
    // again each time, up to the second (a busy engine's) or the third.
#define DIAL_RETRY_MS       1000
#define DIAL_BUSY_MOST_MS   5000
#define DIAL_LOST_MOST_MS   30000
    // An engine lost this many times running within DIAL_QUICK_MS of
    // joining is left alone: something it is sent brings it down.
#define DIAL_QUICK_LOSSES   3
#define DIAL_QUICK_MS       5000
    // With no count of tasks asked for, how long engines have to answer
    // before the trace starts with those that have.
#define GATHER_MS           1000
    // How long a program that can render without the farm looks for engines
    // while there is none to wait for.
#define FARM_FIND_MS        2000
    // How often a master asks which engines there are: a few times at first,
    // as a question or its answer may be lost, then now and again.
#define SEEK_FIRST_MS       300
#define SEEK_FIRST_TIMES    3
#define SEEK_MS             3000
    // How often a name is looked up for the engines it has now, and how long
    // after it last gave an address that one is dialed no more. Some name
    // servers answer with a few of many addresses, others each time (AWS
    // Cloud Map: eight), so one that isn't in an answer may still be there.
#define RESOLVE_MS          3000
#define RESOLVED_GONE_MS    60000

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
        std::atomic<int>            m_nShare;       // how many of them may trace now (all, unless it says)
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
        std::atomic<bool>           m_bDone;    // the reader has ended: the connection is gone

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
            m_nShare( (int)RAY_WIRE_MAX_TASKS ),
            m_nSceneTrace( 0 ),
            m_pSocket( pSocket ),
            m_oOut( pSocket ),
            m_oIn( pSocket ),
            m_nLastSentMs( NowMs() ),
            m_nLastHeardMs( NowMs() ),
            m_bDropped( false ),
            m_bDone( false )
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
        int GetShare( void ) const { return m_nShare; }
        bool IsDone( void ) const { return m_bDone; }

            /// Reads the engine's hello, unless pstrHello is it. Call before
            /// Start().
        bool Handshake( const std::string *pstrHello )
        {
            uint8_t     nTag = MESSAGE_HELLO;
            std::string strPayload;
            uint32_t    nTasks = 1;

            if ( pstrHello )
                strPayload = *pstrHello;
            else if ( ! RayWire::ReceiveFrame( m_oIn, nTag, strPayload ) )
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
                    if ( nTag == MESSAGE_SHARE )
                    {
                        uint32_t nShare;

                        if ( ! RayWire::DecodeShare( strPayload, nShare ) )
                            break;
                        m_nShare = (int)nShare;
                        continue;
                    }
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
            m_bDone = true;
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

                m_oMaster.AddConnection( pSocket, nTasks, NULL, true );
            }
            return NULL;
        }
};

    // Keeps the master connected to one standing engine: dials it, greets
    // it, and dials it again when it was busy or is lost.
class CSocketTaskMaster::CDialer : public IASLib::CThread
{
    protected:
        CSocketTaskMaster          &m_oMaster;
        std::string                 m_strHost;
        int                         m_nPort;
        std::mutex                  m_mutex;        // everything below
        std::condition_variable     m_condStop;
        bool                        m_bStop;
        bool                        m_bAnswered;    // has joined, or been found wanting, at least once
        bool                        m_bGivenUp;
        std::string                 m_strProblem;   // why it isn't tracing; empty while it is
        IASLib::CSocket            *m_pGreeting;    // being greeted, for Stop to close
        std::atomic<long long>      m_nSeenMs;      // when a name last gave this address; -1: no name did

            /// Whether the name that gave this address hasn't for a while.
        bool IsGone( void ) const { return m_nSeenMs >= 0 && NowMs() - m_nSeenMs > RESOLVED_GONE_MS; }

            /// Waits while the engine is gone: nothing is there to dial, and
            /// a cluster may give the address to another engine later. True
            /// at once if it isn't; bWas gets whether it was. False if stopped.
        bool AwaitSeen( bool &bWas )
        {
            bWas = IsGone();
            if ( bWas )
                Problem( std::string(), true );     // nothing to report
            while ( IsGone() )
            {
                if ( Rest( 250 ) )
                    return false;
            }
            return true;
        }

            /// Leaves the engine alone, and says why. One a name gave is only
            /// left until it is gone, as what has its address after that is
            /// another. False if the dialer is done.
        bool GiveUp( const std::string &strWhy )
        {
            Problem( strWhy, true );
            if ( m_nSeenMs < 0 )
                return false;
            while ( ! IsGone() )
            {
                if ( Rest( 250 ) )
                    return false;
            }
            return true;
        }

            /// Waits nMs, or less if stopped: true if so.
        bool Rest( int nMs )
        {
            std::unique_lock<std::mutex> oLock( m_mutex );

            return m_condStop.wait_for( oLock, std::chrono::milliseconds( nMs ), [ this ] { return m_bStop; } );
        }

        void Problem( const std::string &strWhy, bool bGiveUp = false )
        {
            std::lock_guard<std::mutex> oLock( m_mutex );

            m_strProblem = strWhy;
            m_bAnswered = true;
            m_bGivenUp = bGiveUp;
        }

            /// Waits until hSocket, connecting without blocking, is
            /// connected. False if it failed, took too long or was stopped.
        bool AwaitConnect( SOCKET hSocket )
        {
            long long nEnd = NowMs() + DIAL_CONNECT_MS;

            while ( NowMs() < nEnd && ! Rest( 0 ) )
            {
#if defined( _WIN32 )
                    // WSAPoll didn't report failed connections before
                    // Windows 10 2004; select does.
                fd_set  setWrite, setFailed;
                timeval tvWait = { 0, 100000 };

                FD_ZERO( &setWrite );
                FD_ZERO( &setFailed );
                FD_SET( hSocket, &setWrite );
                FD_SET( hSocket, &setFailed );
                if ( select( 0, NULL, &setWrite, &setFailed, &tvWait ) <= 0 )
                    continue;
#else
                struct pollfd stPoll = { hSocket, POLLOUT, 0 };

                if ( poll( &stPoll, 1, 100 ) <= 0 )
                    continue;
#endif
                int       nError = 0;
                socklen_t nLength = (socklen_t)sizeof( nError );

                return getsockopt( hSocket, SOL_SOCKET, SO_ERROR, (char *)&nError, &nLength ) == 0 && nError == 0;
            }
            return false;
        }

            /// A connection to the engine, or NULL with why in strWhy. Its
            /// own, not CClientSocket's, whose wait for a machine that is
            /// off can be minutes and can't be stopped.
        IASLib::CSocket *Dial( std::string &strWhy )
        {
            struct addrinfo  stHints;
            struct addrinfo *pAddresses = NULL;
            char             achPort[ 16 ];
            SOCKET           hFound = NULL_SOCKET;

            memset( &stHints, 0, sizeof( stHints ) );
            stHints.ai_family = AF_UNSPEC;
            stHints.ai_socktype = SOCK_STREAM;
            snprintf( achPort, sizeof( achPort ), "%d", m_nPort );
            IASLib::CSocket::InitializeNetworking();
            if ( getaddrinfo( m_strHost.c_str(), achPort, &stHints, &pAddresses ) != 0 || pAddresses == NULL )
            {
                strWhy = "no machine of that name was found";
                return NULL;
            }
            strWhy = "no engine answered";
            for ( struct addrinfo *pTry = pAddresses; pTry && hFound == NULL_SOCKET && ! Rest( 0 ); pTry = pTry->ai_next )
            {
                SOCKET hSocket = socket( pTry->ai_family, pTry->ai_socktype, pTry->ai_protocol );

                if ( hSocket == NULL_SOCKET )
                    continue;
                IASLib::CSocket::PrepareHandle( hSocket );
                SetBlocking( hSocket, false );
                if ( connect( hSocket, pTry->ai_addr, (int)pTry->ai_addrlen ) == 0 || AwaitConnect( hSocket ) )
                    hFound = hSocket;
                else
                    IASLib::CSocket::CloseHandle( hSocket );
            }
            freeaddrinfo( pAddresses );
            if ( hFound == NULL_SOCKET )
                return NULL;
            SetBlocking( hFound, true );
            return new IASLib::CSocket( hFound, "rayengine" );
        }

        static void SetBlocking( SOCKET hSocket, bool bBlock )
        {
#if defined( _WIN32 )
            u_long nDontBlock = bBlock ? 0 : 1;

            ioctlsocket( hSocket, FIONBIO, &nDontBlock );
#else
            int nFlags = fcntl( hSocket, F_GETFL );

            if ( nFlags >= 0 )
                fcntl( hSocket, F_SETFL, bBlock ? ( nFlags & ~O_NONBLOCK ) : ( nFlags | O_NONBLOCK ) );
#endif
        }

            /// How a connection to an engine began.
        enum EGreeted
        {
            JOINED,         // strAnswer is its hello
            BUSY,
            FAILED,         // strWhy says why; it may do better later
            NEVER           // strWhy says why it never will
        };

            /// Greets the engine, and settles that each holds the farm's key
            /// or that neither needs one.
        EGreeted Settle( IASLib::CSocket *pSocket, std::string &strAnswer, std::string &strWhy )
        {
            const CFarmKey &oKey = m_oMaster.m_oKey;
            bool            bOwnMachine = CFarmKey::IsOwnMachine( *pSocket );
            bool            bWantsKey = false;
            std::string     strTheirs, strMine = CFarmKey::Nonce();
            uint8_t         nTag = 0;
            uint32_t        nVersion = 0, nWhy = 0;

            strWhy = "it didn't answer as a rayengine --serve does";
            if ( ! Say( pSocket, MESSAGE_GREETING, RayWire::EncodeGreeting( RayWire::MachineName() ) ) || ! Hear( pSocket, nTag, strAnswer ) )
                return FAILED;
            if ( nTag == MESSAGE_CHALLENGE )
            {
                if ( ! RayWire::DecodeChallenge( strAnswer, bWantsKey, strTheirs ) )
                    return FAILED;
                if ( bWantsKey && ! oKey.IsSet() )
                {
                    strWhy = "it wants its farm's key, and there is none here" +
                             ( m_oMaster.m_strKeyNote.empty() ? std::string() : " (" + m_oMaster.m_strKeyNote + ")" );
                    return NEVER;
                }
                    // An engine that asks for no key can't show it is one of
                    // the farm's, so none on another machine gets a scene.
                if ( ! bWantsKey && ! bOwnMachine )
                {
                    strWhy = "it has no farm key, so it isn't trusted with a scene";
                    return NEVER;
                }

                RayWire::STerms oTerms;
                std::string     strTerms;

                oTerms.nPriority = m_oMaster.m_nPriority;
                oTerms.nMemory = m_oMaster.m_bSharedProcess ? 0 : (uint64_t)SystemMemory::ResidentBytes();
                strTerms = RayWire::EncodeTerms( oTerms );
                if ( ! Say( pSocket, MESSAGE_ANSWER,
                            RayWire::EncodeAnswer( strMine, bWantsKey ? oKey.Prove( CFarmKey::MASTER, strTheirs, strMine, strTerms ) : std::string(),
                                                   strTerms ) ) ||
                     ! Hear( pSocket, nTag, strAnswer ) )
                    return FAILED;
                if ( bWantsKey && nTag != MESSAGE_REFUSED )
                {
                    if ( nTag != MESSAGE_PROOF || ! oKey.Check( strAnswer, CFarmKey::ENGINE, strTheirs, strMine ) )
                    {
                        strWhy = "it didn't prove it holds the farm's key, so it isn't trusted with a scene";
                        return NEVER;
                    }
                    if ( ! Hear( pSocket, nTag, strAnswer ) )
                        return FAILED;
                }
                if ( nTag == MESSAGE_HELLO )
                    return JOINED;
            }
            if ( nTag != MESSAGE_REFUSED || ! RayWire::DecodeRefusal( strAnswer, nVersion, nWhy ) )
                return FAILED;
            switch ( nWhy )
            {
                case RayWire::REFUSED_BUSY:
                    strWhy = "it is busy with as many renders as it takes";
                    return BUSY;
                case RayWire::REFUSED_MEMORY:
                    strWhy = "it hasn't the memory for this render beside its others";
                    return BUSY;
                case RayWire::REFUSED_KEY:
                    strWhy = "its farm key isn't the one here (" + oKey.GetFile() + ")";
                    return NEVER;
                case RayWire::REFUSED_NO_KEY:
                    strWhy = "it has no farm key, so it takes renders from its own machine only";
                    return NEVER;
                default:
                    strWhy = "it is of another version (its protocol is " + std::to_string( nVersion ) + ", this one's " +
                             std::to_string( RAY_WIRE_VERSION ) + ")";
                    return NEVER;
            }
        }

        bool Say( IASLib::CSocket *pSocket, uint8_t nTag, const std::string &strPayload )
        {
            try
            {
                IASLib::CSocketStream oOut( pSocket );

                oOut.SetNoDelete();
                RayWire::SendFrame( oOut, nTag, strPayload );
                return true;
            }
            catch ( IASLib::CException & )
            {
                return false;
            }
        }

        bool Hear( IASLib::CSocket *pSocket, uint8_t &nTag, std::string &strPayload )
        {
            return RayWire::ReceiveSmallFrame( *pSocket, nTag, strPayload, RAY_WIRE_MAX_GREETING, DIAL_ANSWER_MS );
        }

            /// Settle, which Stop can cut short.
        EGreeted Greet( IASLib::CSocket *pSocket, std::string &strAnswer, std::string &strWhy )
        {
            EGreeted eGreeted;

            {
                std::lock_guard<std::mutex> oLock( m_mutex );

                if ( m_bStop )
                    return FAILED;
                m_pGreeting = pSocket;
            }
            eGreeted = Settle( pSocket, strAnswer, strWhy );

            std::lock_guard<std::mutex> oLock( m_mutex );

            m_pGreeting = NULL;
            return eGreeted;
        }

    public:
        CDialer( CSocketTaskMaster &oMaster, const std::string &strHost, int nPort, bool bNamed ) :
            IASLib::CThread( "rayengine dialer", true, false, true ),
            m_oMaster( oMaster ),
            m_strHost( strHost ),
            m_nPort( nPort ),
            m_bStop( false ),
            m_bAnswered( false ),
            m_bGivenUp( false ),
            m_strProblem( "not connected" ),
            m_pGreeting( NULL ),
            m_nSeenMs( bNamed ? NowMs() : -1 )
        {
        }

        bool IsNamed( void ) const { return m_nSeenMs >= 0; }
            /// A name has given this address again.
        void Seen( void ) { m_nSeenMs = NowMs(); }

        const std::string &GetHost( void ) const { return m_strHost; }
        int GetPort( void ) const { return m_nPort; }

        void Stop( void )
        {
            std::lock_guard<std::mutex> oLock( m_mutex );

            m_bStop = true;
            if ( m_pGreeting )
                m_pGreeting->Shutdown();
            m_condStop.notify_all();
        }

        void State( bool &bAnswered, bool &bGivenUp, std::string &strProblem )
        {
            std::lock_guard<std::mutex> oLock( m_mutex );

            bAnswered = m_bAnswered;
            bGivenUp = m_bGivenUp;
            strProblem = m_strProblem;
        }

        virtual void *Run( void )
        {
            int nWait = DIAL_RETRY_MS;
            int nQuickLosses = 0;

            for ( ;; )
            {
                std::string      strWhy;
                std::string      strAnswer;
                int              nTasks = 0;
                int              nTask = -1;
                int              nMost = DIAL_LOST_MOST_MS;
                bool             bWasGone;
                IASLib::CSocket *pSocket;

                if ( Rest( 0 ) || ! AwaitSeen( bWasGone ) )
                    return NULL;
                if ( bWasGone )
                {
                    nWait = DIAL_RETRY_MS;
                    nQuickLosses = 0;
                }
                pSocket = Dial( strWhy );
                if ( pSocket )
                {
                    EGreeted eGreeted = Greet( pSocket, strAnswer, strWhy );

                    if ( eGreeted == NEVER )
                    {
                        delete pSocket;
                        if ( ! GiveUp( strWhy ) )
                            return NULL;
                        continue;
                    }
                    if ( eGreeted == BUSY )
                        nMost = DIAL_BUSY_MOST_MS;
                    else if ( eGreeted == JOINED )
                    {
                        nTask = m_oMaster.AddConnection( pSocket, nTasks, &strAnswer, true );
                        pSocket = NULL;     // the connection's, or gone
                        if ( nTask < 0 )
                            strWhy = "its hello could not be read";
                    }
                    delete pSocket;
                }

                if ( nTask >= 0 )
                {
                    CConnection *pConnection = m_oMaster.GetConnection( nTask );
                    long long    nJoined = NowMs();

                    Problem( std::string() );
                        // Connections live until EndTasks, which waits for
                        // this thread first.
                    while ( pConnection && ! pConnection->IsDone() )
                    {
                        if ( Rest( 250 ) )
                            return NULL;
                    }
                    nQuickLosses = ( NowMs() - nJoined < DIAL_QUICK_MS ) ? nQuickLosses + 1 : 0;
                    if ( nQuickLosses >= DIAL_QUICK_LOSSES )
                    {
                        if ( ! GiveUp( "it was lost " + std::to_string( nQuickLosses ) + " times soon after joining" ) )
                            return NULL;
                        continue;
                    }
                    strWhy = "it was lost";
                    nWait = DIAL_RETRY_MS;
                }
                Problem( strWhy );
                nWait = (std::min)( nWait, nMost );
                if ( Rest( nWait ) )
                    return NULL;
                nWait = nWait * 3 / 2;
            }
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

    // Looks for the standing engines of a farm while the master has tasks.
class CSocketTaskMaster::CSeeker : public IASLib::CThread
{
    protected:
        CSocketTaskMaster  &m_oMaster;
        std::string         m_strFarm;
        std::atomic<bool>   m_bStop;

    public:
        CSeeker( CSocketTaskMaster &oMaster, const std::string &strFarm ) :
            IASLib::CThread( "rayengine seeker", true, false, true ),
            m_oMaster( oMaster ),
            m_strFarm( strFarm ),
            m_bStop( false )
        {
        }

        void Stop( void ) { m_bStop = true; }

        virtual void *Run( void )
        {
            RayFarm::CFinder    oFinder( m_strFarm );
            long long           nNextMs = 0;
            int                 nAsked = 0;

            if ( ! oFinder.Open() )
                return NULL;
            while ( ! m_bStop )
            {
                RayFarm::SEngine oEngine;

                if ( NowMs() >= nNextMs )
                {
                    oFinder.Ask();
                    nNextMs = NowMs() + ( ( ++nAsked < SEEK_FIRST_TIMES ) ? SEEK_FIRST_MS : SEEK_MS );
                }
                    // One of another version is asked too, and says so.
                if ( oFinder.Hear( oEngine, 50 ) )
                    m_oMaster.AddDialer( oEngine.strAddress, oEngine.nPort, true );
            }
            return NULL;
        }
};

    // Looks names up while the master has tasks, for the engines each has now.
class CSocketTaskMaster::CResolver : public IASLib::CThread
{
    protected:
        CSocketTaskMaster  &m_oMaster;
        std::atomic<bool>   m_bStop;

            /// Every address of a name: the IPv4 ones if it has any, as an
            /// engine with one of each would be found twice.
        static std::vector<std::string> Addresses( const std::string &strHost )
        {
            std::vector<std::string>    astrFound;

            for ( int nFamily : { AF_INET, AF_INET6 } )
            {
                struct addrinfo  stHints;
                struct addrinfo *pAddresses = NULL;

                memset( &stHints, 0, sizeof( stHints ) );
                stHints.ai_family = nFamily;
                stHints.ai_socktype = SOCK_STREAM;
                if ( getaddrinfo( strHost.c_str(), NULL, &stHints, &pAddresses ) != 0 )
                    continue;
                for ( struct addrinfo *pNext = pAddresses; pNext; pNext = pNext->ai_next )
                {
                    char achAddress[ NI_MAXHOST ];

                    if ( getnameinfo( pNext->ai_addr, (socklen_t)pNext->ai_addrlen, achAddress, sizeof( achAddress ), NULL, 0, NI_NUMERICHOST ) == 0 )
                        astrFound.push_back( achAddress );
                }
                freeaddrinfo( pAddresses );
                if ( ! astrFound.empty() )
                    break;
            }
            return astrFound;
        }

    public:
        explicit CResolver( CSocketTaskMaster &oMaster ) :
            IASLib::CThread( "rayengine resolver", true, false, true ),
            m_oMaster( oMaster ),
            m_bStop( false )
        {
        }

        void Stop( void ) { m_bStop = true; }

        virtual void *Run( void )
        {
            long long nNextMs = 0;

            IASLib::CSocket::InitializeNetworking();
            while ( ! m_bStop )
            {
                if ( NowMs() < nNextMs )
                {
                    IASLib::CThread::Millisleep( 50 );
                    continue;
                }
                for ( SName &oName : m_oMaster.m_aoNames )
                {
                    std::vector<std::string> astrFound = Addresses( oName.strHost );

                    {
                        std::lock_guard<std::mutex> oLock( m_oMaster.m_mutexDialers );

                        oName.bFound = ! astrFound.empty();
                    }
                    for ( const std::string &strAddress : astrFound )
                        m_oMaster.AddDialer( strAddress, oName.nPort, true, true );
                }
                nNextMs = NowMs() + RESOLVE_MS;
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
    m_pSeeker( NULL ),
    m_pResolver( NULL ),
    m_bSeek( false ),
    m_nPriority( RAY_FARM_PRIORITY ),
    m_nFindMs( 0 ),
    m_bSharedProcess( false ),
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
    for ( CDialer *pDialer : m_apDialers )
        delete pDialer;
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

int CSocketTaskMaster::AddConnection( IASLib::CSocket *pSocket, int &nTasks, const std::string *pstrHello, bool bPost )
{
    CConnection *pConnection = new CConnection( *this, pSocket );
    bool         bAccepted = false;

    try
    {
        bAccepted = pConnection->Handshake( pstrHello );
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
        // Before its reader starts, so the engine is never lost before it joins.
    for ( int nIndex = 0; bPost && nIndex < nTasks; nIndex++ )
    {
        SEvent oJoined;

        oJoined.nKind = SEvent::EVENT_JOINED;
        oJoined.nTask = nTask + nIndex;
        PostEvent( std::move( oJoined ) );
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
    if ( ! m_apDialers.empty() || IsLooking() )
        return GatherEngines( nTasksToSpawn );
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

void CSocketTaskMaster::AddEngine( const std::string &strHost, int nPort )
{
    AddDialer( strHost, nPort, false );
}

void CSocketTaskMaster::AddName( const std::string &strHost, int nPort )
{
    for ( const SName &oName : m_aoNames )
    {
        if ( oName.strHost == strHost && oName.nPort == nPort )
            return;
    }
    m_aoNames.push_back( { strHost, nPort, false } );
}

bool CSocketTaskMaster::AddAddress( const std::string &strText )
{
    std::string strHost;
    int         nPort = RAY_WIRE_DEFAULT_PORT;
        // ("dns:7997" is a machine called dns.)
    bool        bName = strText.compare( 0, 4, "dns:" ) == 0 && strText.find_first_not_of( "0123456789", 4 ) != std::string::npos;

    if ( ! ParseAddress( bName ? strText.substr( 4 ) : strText, strHost, nPort ) )
        return false;
    if ( bName )
        AddName( strHost, nPort );
    else
        AddEngine( strHost, nPort );
    return true;
}

void CSocketTaskMaster::FindEngines( const std::string &strFarm )
{
    m_bSeek = true;
    m_strFarm = strFarm;
}

void CSocketTaskMaster::AddDialer( const std::string &strHost, int nPort, bool bStart, bool bNamed )
{
    std::lock_guard<std::mutex> oLock( m_mutexDialers );

        // One listed twice is one engine.
    for ( CDialer *pDialer : m_apDialers )
    {
        if ( pDialer->GetHost() == strHost && pDialer->GetPort() == nPort )
        {
            if ( bNamed && pDialer->IsNamed() )
                pDialer->Seen();
            return;
        }
    }
    m_apDialers.push_back( new CDialer( *this, strHost, nPort, bNamed ) );
    if ( bStart )
        m_apDialers.back()->Start();
}

std::vector<std::string> CSocketTaskMaster::EngineProblems( void )
{
    std::vector<std::string>    astrProblems;
    std::lock_guard<std::mutex> oLock( m_mutexDialers );

    for ( CDialer *pDialer : m_apDialers )
    {
        bool        bAnswered, bGivenUp;
        std::string strProblem;

        pDialer->State( bAnswered, bGivenUp, strProblem );
        if ( ! strProblem.empty() )
            astrProblems.push_back( pDialer->GetHost() + ":" + std::to_string( pDialer->GetPort() ) + ": " + strProblem );
    }
    for ( const SName &oName : m_aoNames )
    {
        if ( ! oName.bFound )
            astrProblems.push_back( "dns:" + oName.strHost + ": the name has no address" );
    }
    return astrProblems;
}

bool CSocketTaskMaster::ParseAddress( const std::string &strText, std::string &strHost, int &nPort )
{
    std::string strPort;
    size_t      nColon = strText.rfind( ':' );
    bool        bPort = false;

    if ( ! strText.empty() && strText[ 0 ] == '[' )
    {
        size_t nEnd = strText.find( ']' );

        if ( nEnd == std::string::npos )
            return false;
        strHost = strText.substr( 1, nEnd - 1 );
        bPort = ( nEnd + 1 < strText.size() );
        if ( bPort && strText[ nEnd + 1 ] != ':' )
            return false;
        if ( bPort )
            strPort = strText.substr( nEnd + 2 );
    }
    else if ( nColon != std::string::npos && strText.find( ':' ) == nColon )
    {
        strHost = strText.substr( 0, nColon );
        strPort = strText.substr( nColon + 1 );
        bPort = true;
    }
    else
        strHost = strText;      // a name, or an IPv6 address alone

    if ( strHost.empty() || strHost.find_first_of( " \t[]" ) != std::string::npos )
        return false;
    if ( ! bPort )
        return true;
    if ( strPort.empty() || strPort.size() > 5 || strPort.find_first_not_of( "0123456789" ) != std::string::npos )
        return false;

    int nParsed = std::stoi( strPort );

    if ( nParsed < 1 || nParsed > 65535 )
        return false;
    nPort = nParsed;
    return true;
}

BOOL CSocketTaskMaster::GatherEngines( int nTasksWanted )
{
    long long nStart = NowMs();

    m_bClosing = false;
    m_bStop = false;
    m_pHeartbeat = new CHeartbeat( *this );
    m_pHeartbeat->Start();
    if ( m_pServer )
    {
        m_pAcceptor = new CAcceptor( *this );
        m_pAcceptor->Start();
    }
        // A thread runs once, so each gathering has dialers of its own (the
        // seeker and resolver aren't running yet). Those a name gave are
        // found again, if they are still there.
    for ( size_t nDialer = m_apDialers.size(); nDialer-- > 0; )
    {
        if ( m_apDialers[ nDialer ]->IsNamed() )
        {
            delete m_apDialers[ nDialer ];
            m_apDialers.erase( m_apDialers.begin() + (ptrdiff_t)nDialer );
        }
    }
    for ( CDialer *&pDialer : m_apDialers )
    {
        CDialer *pFresh = new CDialer( *this, pDialer->GetHost(), pDialer->GetPort(), false );

        delete pDialer;
        pDialer = pFresh;
        pDialer->Start();
    }
    if ( m_bSeek )
    {
        m_pSeeker = new CSeeker( *this, m_strFarm );
        m_pSeeker->Start();
    }
    if ( ! m_aoNames.empty() )
    {
        m_pResolver = new CResolver( *this );
        m_pResolver->Start();
    }

    for ( ;; )
    {
        SEvent    oEvent;
            // While it looks for engines, there may be more.
        bool      bAllAnswered = ! IsLooking();
        bool      bAllGivenUp = ( m_pServer == NULL && ! IsLooking() );
        bool      bNoneLeft = true;
        long long nWaited = NowMs() - nStart;

        {
            std::lock_guard<std::mutex> oLock( m_mutexDialers );

            for ( CDialer *pDialer : m_apDialers )
            {
                bool        bAnswered, bGivenUp;
                std::string strProblem;

                pDialer->State( bAnswered, bGivenUp, strProblem );
                bAllAnswered = bAllAnswered && bAnswered;
                bAllGivenUp = bAllGivenUp && bGivenUp;
                bNoneLeft = bNoneLeft && bGivenUp;
            }
        }
            // An engine posts that it joined before it counts as answered.
        while ( m_oEvents.TryPop( oEvent ) )
        {
            if ( oEvent.nKind == SEvent::EVENT_JOINED )
                TaskStarted( oEvent.nTask );
            else if ( oEvent.nKind == SEvent::EVENT_LOST && oEvent.nTask >= 0 && (size_t)oEvent.nTask < m_abLive.size() )
                m_abLive[ (size_t)oEvent.nTask ] = 0;
        }

        int nCount = GetTaskCount();

        if ( nTasksWanted > 0 ? nCount >= nTasksWanted : ( nCount > 0 && ( bAllAnswered || nWaited >= GATHER_MS ) ) )
            return TRUE;
        if ( m_bStop )
        {
            m_strLastError = "The render was stopped";
            return FALSE;
        }
            // Nothing found, or nothing that will have this master.
        if ( m_nFindMs > 0 && nWaited >= m_nFindMs && bNoneLeft && m_pServer == NULL )
            bAllGivenUp = true;
        if ( nWaited >= m_nAcceptTimeoutMs || bAllGivenUp )
        {
            if ( nTasksWanted > 0 && nCount > 0 )
                m_strLastError = ( "Only " + std::to_string( nCount ) + " of " + std::to_string( nTasksWanted ) + " tasks joined" ).c_str();
            else
                m_strLastError = "No engine joined";
            if ( m_bSeek )
                m_strLastError += ( " (looked for farm \"" + m_strFarm + "\" on the local network)" ).c_str();
            for ( const std::string &strProblem : EngineProblems() )
                m_strLastError += ( "\n  " + strProblem ).c_str();
            return FALSE;
        }
        IASLib::CThread::Millisleep( 20 );
    }
}

BOOL CSocketTaskMaster::EndTasks( void )
{
    std::vector<CConnection *> apConnections;

    m_bClosing = true;
        // The seeker and resolver first, which start dialers; and those
        // before the connections, which they look at.
    if ( m_pSeeker )
    {
        m_pSeeker->Stop();
        m_pSeeker->Join();
        delete m_pSeeker;
        m_pSeeker = NULL;
    }
    if ( m_pResolver )
    {
        m_pResolver->Stop();
        m_pResolver->Join();
        delete m_pResolver;
        m_pResolver = NULL;
    }
    for ( CDialer *pDialer : m_apDialers )
        pDialer->Stop();
    for ( CDialer *pDialer : m_apDialers )
        pDialer->Join();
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

int CSocketTaskMaster::EngineShare( int nEngine ) const
{
    CConnection *pConnection = const_cast<CSocketTaskMaster *>( this )->GetConnection( nEngine );

    return pConnection ? pConnection->GetShare() : (int)RAY_WIRE_MAX_TASKS;
}

bool CSocketTaskMaster::AddEngines( const std::string &strList, std::string &strError )
{
    std::string strLeft = strList;

    for ( size_t nFirst; ( nFirst = strLeft.find_first_not_of( " ,\t\r\n" ) ) != std::string::npos; )
    {
        size_t      nEnd = strLeft.find_first_of( " ,\t\r\n", nFirst );
        std::string strOne = strLeft.substr( nFirst, ( nEnd == std::string::npos ) ? nEnd : nEnd - nFirst );

        if ( ! AddAddress( strOne ) )
        {
            strError = "\"" + strOne + "\" isn't a host, a host:port or a dns:name";
            return false;
        }
        strLeft = ( nEnd == std::string::npos ) ? std::string() : strLeft.substr( nEnd );
    }
    return true;
}

BOOL CSocketTaskMaster::UseFarm( const SFarmRequest &oRequest )
{
    const char *strSetting = getenv( "RAY_ENGINES" );
    std::string strFarm = oRequest.strFarm.empty() ? std::string( RAY_FARM_DEFAULT ) : oRequest.strFarm;
    std::string strNote, strError;
    CFarmKey    oKey;

    if ( ! RayFarm::IsFarmName( strFarm ) )
        strError = "\"" + strFarm + "\" isn't a farm's name";
    else if ( AddEngines( oRequest.strEngines, strError ) && ! AddEngines( strSetting ? strSetting : "", strError ) )
        strError = "RAY_ENGINES: " + strError;
    if ( strError.empty() && ! ( oRequest.strKeyFile.empty() ? oKey.Find( strNote, strError ) : oKey.Read( oRequest.strKeyFile, strError ) ) &&
         strError.empty() )
        strError = "the farm key can't be read";
    if ( ! strError.empty() )
    {
        m_strLastError = strError.c_str();
        return FALSE;
    }
    SetFarmKey( oKey, strNote );
    SetPriority( ( oRequest.nPriority > 0 ) ? (std::min)( oRequest.nPriority, RAY_FARM_MOST_PRIORITY ) : RAY_FARM_PRIORITY );
    FindEngines( strFarm );
    m_nFindMs = FARM_FIND_MS;
    return TRUE;
}

void CSocketTaskMaster::CountEngines( int &nEngines, int &nThreads )
{
    nEngines = nThreads = 0;
    for ( CConnection *pConnection : Connections() )
    {
        if ( pConnection->IsDone() )
            continue;
        nEngines++;
        nThreads += (std::min)( pConnection->GetTasks(), pConnection->GetShare() );
    }
}
