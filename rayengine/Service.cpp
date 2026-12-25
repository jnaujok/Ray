#include "Globals.h"
#include "Machine.h"
#include "MsgTag.h"
#include "Service.h"
#include "SystemMemory.h"

#include "Exceptions/Exception.h"
#include "Sockets/ServerSocket.h"
#include "Sockets/Socket.h"
#include "Streams/SocketStream.h"

#include <algorithm>
#include <chrono>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined( _WIN32 )
#include <fcntl.h>
#include <io.h>
#else
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;
#endif

namespace
{
        // How often the acceptor looks up to see if it should stop.
    const int ACCEPT_POLL_MS = 250;
        // How long a new connection has to say it is a master.
    const int GREETING_MS = 5000;
        // How long a master waits for a render's process to end before it is
        // told the engine has no room.
    const int SLOT_MS = 3000;
        // Connections looked at at once; more are closed unread.
    const size_t MOST_VISITS = 16 + RAY_FARM_MOST_RENDERS;
        // What a render may need for each byte its master holds, and what is
        // to be left over for the machine's other work.
    const double MEMORY_MARGIN = 1.5;
    const double MEMORY_LEFT = 256.0e6;
        // How far below the most the load must fall to go on, so the engine
        // doesn't stop and start on every sample.
    const double LOAD_MARGIN = 5.0;
}

    // A render's process, from its start until it has ended.
class CService::CWorkerProcess
{
    protected:
#if defined( _WIN32 )
        HANDLE      m_hProcess = NULL;
        HANDLE      m_hJob = NULL;
        SOCKET      m_hSocket = NULL_SOCKET;    // until the worker has opened its own copy
        HANDLE      m_hGive = NULL;     // its standard input
#else
        pid_t       m_nPid = 0;
        std::mutex  m_mutex;            // m_nPid and m_dSeconds, so Kill never hits another process
        double      m_dSeconds = 0.0;   // the CPU time it used, once it has ended
        int         m_nGive = -1;       // its standard input
#endif
        FILE       *m_pTells = NULL;

    public:
        CWorkerProcess( void ) {}

        ~CWorkerProcess( void )
        {
            if ( m_pTells )
                fclose( m_pTells );
#if defined( _WIN32 )
            IASLib::CSocket::CloseHandle( m_hSocket );
            if ( m_hGive )
                CloseHandle( m_hGive );
            if ( m_hProcess )
                CloseHandle( m_hProcess );
            if ( m_hJob )
                CloseHandle( m_hJob );      // kills it if it still runs
#else
            if ( m_nGive >= 0 )
                close( m_nGive );
#endif
        }

            /// Starts the process with a master's connection, which this
            /// copy gives up (it is the worker's now).
        bool Start( IASLib::CSocket *pSocket, const SServiceOptions &oOptions, int nShare, const std::string &strScratch,
                    std::string &strError );

            /// Tells it how many of its threads may trace.
        void Tell( int nShare );
            /// The CPU time it has used, in seconds.
        double Seconds( void );

            /// The next line it says. False once it has nothing more to say.
        bool Read( char *achLine, int nSize )
        {
            bool bRead = ( fgets( achLine, nSize, m_pTells ) != NULL );

#if defined( _WIN32 )
                // It speaks first when it has the connection. Held any longer,
                // this copy would keep the line open after the worker ended.
            IASLib::CSocket::CloseHandle( m_hSocket );
            m_hSocket = NULL_SOCKET;
#endif
            return bRead;
        }

            /// Waits for it to end. Empty if it ended well, else how it didn't.
        std::string Wait( void );

        void Kill( void );
};

#if defined( _WIN32 )

bool CService::CWorkerProcess::Start( IASLib::CSocket *pSocket, const SServiceOptions &oOptions, int nShare,
                                      const std::string &strScratch, std::string &strError )
{
    SECURITY_ATTRIBUTES stInherit = { sizeof( stInherit ), NULL, TRUE };
    HANDLE              hRead = NULL, hWrite = NULL;        // what it says
    HANDLE              hTake = NULL, hGive = NULL;         // the connection, to it
    HANDLE              hNothing = CreateFileA( "NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &stInherit,
                                                OPEN_EXISTING, 0, NULL );
    bool                bStarted = false;

    m_hSocket = pSocket->ReleaseHandle();
    if ( CreatePipe( &hRead, &hWrite, &stInherit, 0 ) && SetHandleInformation( hRead, HANDLE_FLAG_INHERIT, 0 ) &&
         CreatePipe( &hTake, &hGive, &stInherit, 0 ) && SetHandleInformation( hGive, HANDLE_FLAG_INHERIT, 0 ) )
    {
            // Only these handles go to it, not whatever else is open.
        HANDLE              ahInherit[ 3 ] = { hTake, hWrite, hNothing };
        SIZE_T              nSize = 0;
        STARTUPINFOEXA      stStartup;
        PROCESS_INFORMATION stProcess;
        std::string         strCommand = "\"" + Machine::OwnPath() + "\" --worker 0" +
                                         " --threads " + std::to_string( oOptions.nThreads ) + " --share " +
                                         std::to_string( nShare ) + ( oOptions.bLockMemory ? " --lock-memory" : "" ) +
                                         " --scratch \"" + strScratch + "\"";
        std::vector<char>   achCommand( strCommand.begin(), strCommand.end() );

        achCommand.push_back( '\0' );
        InitializeProcThreadAttributeList( NULL, 1, 0, &nSize );

        std::vector<char>   achAttributes( nSize );

        memset( &stStartup, 0, sizeof( stStartup ) );
        memset( &stProcess, 0, sizeof( stProcess ) );
        stStartup.StartupInfo.cb = sizeof( stStartup );
        stStartup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        stStartup.StartupInfo.hStdInput = hTake;
        stStartup.StartupInfo.hStdOutput = hWrite;
        stStartup.StartupInfo.hStdError = hNothing;
        stStartup.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)achAttributes.data();
        if ( InitializeProcThreadAttributeList( stStartup.lpAttributeList, 1, 0, &nSize ) )
        {
            if ( UpdateProcThreadAttribute( stStartup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, ahInherit,
                                            sizeof( ahInherit ), NULL, NULL ) )
                bStarted = CreateProcessA( NULL, achCommand.data(), NULL, NULL, TRUE,
                                           EXTENDED_STARTUPINFO_PRESENT | CREATE_SUSPENDED | CREATE_NO_WINDOW, NULL, NULL,
                                           &stStartup.StartupInfo, &stProcess ) != 0;
            if ( ! bStarted )
                strError = "error " + std::to_string( (unsigned long)GetLastError() );
            DeleteProcThreadAttributeList( stStartup.lpAttributeList );
        }
        if ( bStarted )
        {
                // The job ends it if the service does, however that ends.
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION stLimits;

            memset( &stLimits, 0, sizeof( stLimits ) );
            stLimits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
            m_hJob = CreateJobObjectA( NULL, NULL );
            if ( m_hJob )
            {
                SetInformationJobObject( m_hJob, JobObjectExtendedLimitInformation, &stLimits, sizeof( stLimits ) );
                AssignProcessToJobObject( m_hJob, stProcess.hProcess );
            }

                // A socket can't simply be inherited, as a file can: Winsock
                // makes a copy for the process, which opens it from this.
            WSAPROTOCOL_INFOA   stShared;
            DWORD               nGiven = 0;

            if ( WSADuplicateSocketA( m_hSocket, stProcess.dwProcessId, &stShared ) != 0 ||
                 ! WriteFile( hGive, &stShared, sizeof( stShared ), &nGiven, NULL ) || nGiven != sizeof( stShared ) )
            {
                strError = "it couldn't be given the connection";
                TerminateProcess( stProcess.hProcess, 1 );
                bStarted = false;
            }
            ResumeThread( stProcess.hThread );
            CloseHandle( stProcess.hThread );
            m_hProcess = stProcess.hProcess;
            m_pTells = _fdopen( _open_osfhandle( (intptr_t)hRead, _O_RDONLY ), "r" );
            hRead = NULL;       // m_pTells's
            m_hGive = hGive;
            hGive = NULL;
        }
    }
    else
        strError = "error " + std::to_string( (unsigned long)GetLastError() );
    if ( hRead )
        CloseHandle( hRead );
    if ( hWrite )
        CloseHandle( hWrite );
    if ( hTake )
        CloseHandle( hTake );
    if ( hGive )
        CloseHandle( hGive );
    if ( hNothing != INVALID_HANDLE_VALUE )
        CloseHandle( hNothing );
    return bStarted && m_pTells != NULL;
}

void CService::CWorkerProcess::Tell( int nShare )
{
    std::string strLine = "S " + std::to_string( nShare ) + "\n";
    DWORD       nGiven = 0;

        // If it has ended, its end is on its way here.
    if ( m_hGive )
        (void)WriteFile( m_hGive, strLine.data(), (DWORD)strLine.size(), &nGiven, NULL );
}

double CService::CWorkerProcess::Seconds( void )
{
        // Its handle knows, even once it has ended.
    return m_hProcess ? (std::max)( 0.0, Machine::ProcessSeconds( m_hProcess ) ) : 0.0;
}

std::string CService::CWorkerProcess::Wait( void )
{
    DWORD nCode = 1;

    WaitForSingleObject( m_hProcess, INFINITE );
    GetExitCodeProcess( m_hProcess, &nCode );
    return ( nCode == 0 ) ? std::string() : "it ended with code " + std::to_string( (unsigned long)nCode );
}

void CService::CWorkerProcess::Kill( void )
{
    if ( m_hProcess )
        TerminateProcess( m_hProcess, 1 );
}

#else

bool CService::CWorkerProcess::Start( IASLib::CSocket *pSocket, const SServiceOptions &oOptions, int nShare,
                                      const std::string &strScratch, std::string &strError )
{
    const int   WORKER_SOCKET = 3;
    SOCKET      hSocket = pSocket->ReleaseHandle();
        // Clear of the numbers they are to have in the worker.
    int         nSocket = fcntl( hSocket, F_DUPFD_CLOEXEC, 10 );
    int         anPipe[ 2 ] = { -1, -1 };   // what it says
    int         anGive[ 2 ] = { -1, -1 };   // what it is told
    int         nWrite = -1, nTake = -1;
    int         nError = 0;

    IASLib::CSocket::CloseHandle( hSocket );
    if ( nSocket >= 0 && pipe( anPipe ) == 0 )
    {
        fcntl( anPipe[ 0 ], F_SETFD, FD_CLOEXEC );
        nWrite = fcntl( anPipe[ 1 ], F_DUPFD_CLOEXEC, 10 );
        close( anPipe[ 1 ] );
    }
    if ( nWrite >= 0 && pipe( anGive ) == 0 )
    {
        fcntl( anGive[ 1 ], F_SETFD, FD_CLOEXEC );
        nTake = fcntl( anGive[ 0 ], F_DUPFD_CLOEXEC, 10 );
        close( anGive[ 0 ] );
    }
    if ( nSocket < 0 || nWrite < 0 || nTake < 0 )
        nError = errno;
    else
    {
        std::string strPath = Machine::OwnPath();
        std::vector<std::string> astrArgs = { "rayengine", "--worker", std::to_string( WORKER_SOCKET ),
                                              "--threads", std::to_string( oOptions.nThreads ),
                                              "--share", std::to_string( nShare ), "--scratch", strScratch };
        std::vector<char *>         apchArgs;
        posix_spawn_file_actions_t  stActions;
        posix_spawnattr_t           stAttributes;
        sigset_t                    stNone, stDefault;

        if ( oOptions.bLockMemory )
            astrArgs.push_back( "--lock-memory" );
        for ( std::string &strArg : astrArgs )
            apchArgs.push_back( &strArg[ 0 ] );
        apchArgs.push_back( NULL );

        posix_spawn_file_actions_init( &stActions );
        posix_spawn_file_actions_adddup2( &stActions, nTake, 0 );
        posix_spawn_file_actions_adddup2( &stActions, nWrite, 1 );
            // What it might say there may be about the scene. (A sanitizer's
            // report is about Ray, and wanted.)
#if ! defined( __SANITIZE_ADDRESS__ ) && ! defined( __SANITIZE_THREAD__ )
        posix_spawn_file_actions_addopen( &stActions, 2, "/dev/null", O_WRONLY, 0 );
#endif
        posix_spawn_file_actions_adddup2( &stActions, nSocket, WORKER_SOCKET );

            // The service waits for its signals with them blocked.
        posix_spawnattr_init( &stAttributes );
        sigemptyset( &stNone );
        sigemptyset( &stDefault );
        sigaddset( &stDefault, SIGTERM );
        sigaddset( &stDefault, SIGINT );
        sigaddset( &stDefault, SIGHUP );
        posix_spawnattr_setsigmask( &stAttributes, &stNone );
        posix_spawnattr_setsigdefault( &stAttributes, &stDefault );
        posix_spawnattr_setflags( &stAttributes, POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF );

        nError = posix_spawn( &m_nPid, strPath.c_str(), &stActions, &stAttributes, apchArgs.data(), environ );
        if ( nError != 0 )
            m_nPid = 0;
        posix_spawnattr_destroy( &stAttributes );
        posix_spawn_file_actions_destroy( &stActions );
    }
    if ( nSocket >= 0 )
        close( nSocket );
    if ( nWrite >= 0 )
        close( nWrite );
    if ( nTake >= 0 )
        close( nTake );
    if ( m_nPid > 0 )
        m_pTells = fdopen( anPipe[ 0 ], "r" );
    else if ( anPipe[ 0 ] >= 0 )
        close( anPipe[ 0 ] );
    m_nGive = anGive[ 1 ];
    if ( nError != 0 )
        strError = strerror( nError );
    return m_nPid > 0;
}

void CService::CWorkerProcess::Tell( int nShare )
{
    std::string strLine = "S " + std::to_string( nShare ) + "\n";

        // If it has ended, its end is on its way here.
    while ( m_nGive >= 0 && write( m_nGive, strLine.data(), strLine.size() ) < 0 && errno == EINTR )
        ;
}

double CService::CWorkerProcess::Seconds( void )
{
    std::lock_guard<std::mutex> oLock( m_mutex );

    return ( m_nPid > 0 ) ? (std::max)( 0.0, Machine::ProcessSeconds( (int)m_nPid ) ) : m_dSeconds;
}

std::string CService::CWorkerProcess::Wait( void )
{
    siginfo_t       stInfo;
    struct rusage   stUsage;
    int             nStatus = 0;

        // Left as it is until the lock is held, so its number can't be
        // another process's by the time Kill uses it.
    while ( waitid( P_PID, (id_t)m_nPid, &stInfo, WEXITED | WNOWAIT ) != 0 && errno == EINTR )
        ;

    std::lock_guard<std::mutex> oLock( m_mutex );

    memset( &stUsage, 0, sizeof( stUsage ) );
    while ( wait4( m_nPid, &nStatus, 0, &stUsage ) < 0 && errno == EINTR )
        ;
    m_nPid = 0;
    m_dSeconds = (double)( stUsage.ru_utime.tv_sec + stUsage.ru_stime.tv_sec ) +
                 (double)( stUsage.ru_utime.tv_usec + stUsage.ru_stime.tv_usec ) / 1.0e6;
    if ( WIFSIGNALED( nStatus ) )
        return std::string( "it was ended by signal " ) + std::to_string( WTERMSIG( nStatus ) );
    if ( WEXITSTATUS( nStatus ) != 0 )
        return "it ended with code " + std::to_string( WEXITSTATUS( nStatus ) );
    return std::string();
}

void CService::CWorkerProcess::Kill( void )
{
    std::lock_guard<std::mutex> oLock( m_mutex );

    if ( m_nPid > 0 )
        kill( m_nPid, SIGKILL );
}

#endif

CService::CService( const SServiceOptions &oOptions ) :
    m_oOptions( oOptions ),
    m_bStop( false ),
    m_nRenders( 0 ),
    m_bPaused( false ),
    m_dEndedSeconds( 0.0 )
{
}

CService::~CService( void )
{
    Stop();
}

void CService::Log( const char *strFormat, ... )
{
    static std::mutex           s_oLock;
    static const bool           s_bJournal = ( getenv( "JOURNAL_STREAM" ) != NULL );
    std::lock_guard<std::mutex> oLock( s_oLock );
    va_list                     vaArgs;

    if ( ! s_bJournal )
    {
        time_t    nNow = time( NULL );
        struct tm stNow;
        char      achTime[ 32 ];

#if defined( _WIN32 )
        localtime_s( &stNow, &nNow );
#else
        localtime_r( &nNow, &stNow );
#endif
        strftime( achTime, sizeof( achTime ), "%Y-%m-%d %H:%M:%S ", &stNow );
        fputs( achTime, stdout );
    }
    va_start( vaArgs, strFormat );
    vprintf( strFormat, vaArgs );
    va_end( vaArgs );
    fputc( '\n', stdout );
    fflush( stdout );
}

    // The engine's directory: only its owner's, and removed of what an engine
    // that crashed on this port left in it.
bool CService::MakeScratch( std::string &strError )
{
    std::error_code         oError;
    std::filesystem::path   oBase = m_oOptions.strScratch.empty() ? std::filesystem::temp_directory_path( oError )
                                                                  : std::filesystem::path( m_oOptions.strScratch );
    std::string             strName = "rayengine-";

#if ! defined( _WIN32 )
    strName += std::to_string( (unsigned long)geteuid() ) + "-";
#endif
    strName += std::to_string( m_oOptions.nPort );
    if ( ! oError )
        oBase = std::filesystem::absolute( oBase, oError );
    if ( oError )
    {
        strError = "there is no temporary directory: " + oError.message();
        return false;
    }
    std::filesystem::create_directories( oBase, oError );
    m_oScratch = oBase / strName;

    std::string strPath = m_oScratch.string();

#if defined( _WIN32 )
    std::filesystem::create_directory( m_oScratch, oError );
    if ( ! std::filesystem::is_directory( std::filesystem::symlink_status( m_oScratch ) ) )
    {
        strError = "can't make " + strPath;
        m_oScratch.clear();
        return false;
    }
#else
    struct stat stIs;

        // Another user may have put something of that name in a shared /tmp.
    if ( ( mkdir( strPath.c_str(), 0700 ) != 0 && errno != EEXIST ) || lstat( strPath.c_str(), &stIs ) != 0 ||
         ! S_ISDIR( stIs.st_mode ) || stIs.st_uid != geteuid() || chmod( strPath.c_str(), 0700 ) != 0 )
    {
        strError = "can't make " + strPath + " (or it isn't this user's)";
        m_oScratch.clear();
        return false;
    }
#endif

    int                                 nLeft = 0;
    std::vector<std::filesystem::path>  aoLeft;

    for ( std::filesystem::directory_iterator itFile( m_oScratch, oError ), itEnd; ! oError && itFile != itEnd; itFile.increment( oError ) )
    {
        if ( itFile->path().filename().string().compare( 0, 7, "render-" ) == 0 )
            aoLeft.push_back( itFile->path() );
    }
    for ( const std::filesystem::path &oLeft : aoLeft )
    {
        std::filesystem::remove_all( oLeft, oError );
        nLeft++;
    }
    if ( nLeft > 0 )
        Log( "Removed what %d render(s) left when the last engine here ended", nLeft );
    return true;
}

bool CService::Start( std::string &strError )
{
    IASLib::CSocket::InitializeNetworking();
        // Leaves the settings a worker inherits without the key's place.
#if defined( _WIN32 )
    _putenv_s( RAY_FARM_KEY_SETTING, "" );
#else
    unsetenv( RAY_FARM_KEY_SETTING );
#endif
    try
    {
        m_pServer.reset( new IASLib::CServerSocket( IASLib::CSocketConfig(), m_oOptions.nPort,
                                                    m_oOptions.strBind.empty() ? NULL : m_oOptions.strBind.c_str() ) );
    }
    catch ( IASLib::CException &oException )
    {
        strError = "can't listen on port " + std::to_string( m_oOptions.nPort ) + ": " + (const char *)oException.GetMessage();
        return false;
    }
    m_oOptions.nPort = m_pServer->GetLocalPort();
        // Once the port is this engine's, so is the directory named for it.
    if ( ! MakeScratch( strError ) )
        return false;
    m_oAcceptor = std::thread( [ this ] { Accept(); } );
    if ( m_oOptions.nMaxLoad > 0 )
        m_oWatcher = std::thread( [ this ] { WatchLoad(); } );
    if ( m_oOptions.bAnnounce )
    {
        m_pAnnouncer.reset( new RayFarm::CAnnouncer( m_oOptions.strBind, [ this ] { return Describe(); } ) );
        m_pAnnouncer->Start();
    }
    return true;
}

RayFarm::SEngine CService::Describe( void )
{
    RayFarm::SEngine oEngine;

    oEngine.strName = RayWire::MachineName();
    oEngine.strFarm = m_oOptions.strFarm;
    oEngine.nPort = m_oOptions.nPort;
    oEngine.nVersion = RAY_WIRE_VERSION;
    oEngine.nThreads = m_oOptions.nThreads;
    oEngine.nMemory = (uint64_t)SystemMemory::ResidentBytes();
    oEngine.nMostRenders = m_oOptions.nMostRenders;
    {
        std::lock_guard<std::mutex> oLock( m_mutex );

        for ( const std::shared_ptr<SRender> &pRender : m_apRenders )
            oEngine.nMemory += (uint64_t)pRender->nBytes;
        oEngine.nRenders = (int)m_apRenders.size();
    }
    oEngine.bBusy = ( oEngine.nRenders >= oEngine.nMostRenders );
    return oEngine;
}

void CService::Stop( void )
{
        // Says it is going before it goes.
    m_pAnnouncer.reset();
    m_bStop = true;
    if ( m_oAcceptor.joinable() )
        m_oAcceptor.join();
    {
        std::lock_guard<std::mutex> oLock( m_mutex );

        for ( std::unique_ptr<SVisit> &pVisit : m_apVisits )
        {
            if ( pVisit->pSocket )
                pVisit->pSocket->Shutdown();
        }
        for ( std::shared_ptr<SRender> &pRender : m_apRenders )
        {
            if ( pRender->pWorker )
                pRender->pWorker->Kill();
        }
        m_condFree.notify_all();
    }
    if ( m_oWatcher.joinable() )
        m_oWatcher.join();
    Reap( true );
    m_pServer.reset();
    if ( ! m_oScratch.empty() )
    {
        std::error_code oError;

        std::filesystem::remove( m_oScratch, oError );      // empty by now
        m_oScratch.clear();
    }
}

void CService::Reap( bool bAll )
{
    for ( size_t nVisit = 0; nVisit < m_apVisits.size(); )
    {
        if ( bAll || m_apVisits[ nVisit ]->bDone )
        {
            m_apVisits[ nVisit ]->oThread.join();

            std::lock_guard<std::mutex> oLock( m_mutex );

            m_apVisits.erase( m_apVisits.begin() + (std::ptrdiff_t)nVisit );
        }
        else
            nVisit++;
    }
}

void CService::Accept( void )
{
    while ( ! m_bStop )
    {
        IASLib::CSocket *pSocket = m_pServer->Accept( ACCEPT_POLL_MS );

        Reap( false );
        if ( pSocket == NULL )
            continue;
        if ( m_apVisits.size() >= MOST_VISITS )
        {
            delete pSocket;
            continue;
        }

        std::unique_ptr<SVisit> pVisit( new SVisit );
        SVisit                 *pThis = pVisit.get();

        pThis->pSocket = pSocket;
        {
            std::lock_guard<std::mutex> oLock( m_mutex );

            m_apVisits.push_back( std::move( pVisit ) );
        }
        pThis->oThread = std::thread( [ this, pThis, pSocket ]
        {
            Visit( *pThis, pSocket );
            pThis->bDone = true;
        } );
    }
}

namespace
{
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
}

bool CService::Admit( IASLib::CSocket *pSocket, const std::string &strMaster, RayWire::STerms &oTerms )
{
    const CFarmKey &oKey = m_oOptions.oKey;
    std::string     strMine = CFarmKey::Nonce();
    std::string     strPayload, strTheirs, strProof, strTerms;
    uint8_t         nTag = 0;

    if ( ! oKey.IsSet() && ! CFarmKey::IsOwnMachine( *pSocket ) )
    {
        Log( "Turned away %s: without a farm key this engine takes masters on its own machine only", strMaster.c_str() );
        Say( pSocket, MESSAGE_REFUSED, RayWire::EncodeRefusal( RayWire::REFUSED_NO_KEY ) );
        return false;
    }
    if ( ! Say( pSocket, MESSAGE_CHALLENGE, RayWire::EncodeChallenge( oKey.IsSet(), strMine ) ) ||
         ! RayWire::ReceiveSmallFrame( *pSocket, nTag, strPayload, RAY_WIRE_MAX_GREETING, GREETING_MS ) || nTag != MESSAGE_ANSWER ||
         ! RayWire::DecodeAnswer( strPayload, strTheirs, strProof, strTerms ) || ! RayWire::DecodeTerms( strTerms, oTerms ) )
    {
        if ( ! m_bStop )
            Log( "Turned away %s: it didn't answer for the farm key", strMaster.c_str() );
        return false;
    }
    if ( ! oKey.IsSet() )
        return true;
    if ( ! oKey.Check( strProof, CFarmKey::MASTER, strMine, strTheirs, strTerms ) )
    {
        Log( "Turned away %s: it doesn't hold this engine's farm key", strMaster.c_str() );
        Say( pSocket, MESSAGE_REFUSED, RayWire::EncodeRefusal( RayWire::REFUSED_KEY ) );
        return false;
    }
    return Say( pSocket, MESSAGE_PROOF, oKey.Prove( CFarmKey::ENGINE, strMine, strTheirs ) );
}

void CService::Visit( SVisit &oVisit, IASLib::CSocket *pSocket )
{
    std::unique_ptr<IASLib::CSocket>    pOwned( pSocket );
    std::string                         strPayload;
    std::string                         strName;
    std::string                         strAddress;
    uint8_t                             nTag = 0;
    uint32_t                            nVersion = 0;
    bool                                bGreeted = RayWire::ReceiveSmallFrame( *pSocket, nTag, strPayload, RAY_WIRE_MAX_GREETING, GREETING_MS ) &&
                                                   nTag == MESSAGE_GREETING && RayWire::DecodeGreeting( strPayload, nVersion, strName );
    auto Release = [ & ]
    {
        std::lock_guard<std::mutex> oLock( m_mutex );

        oVisit.pSocket = NULL;
    };

    if ( ! bGreeted )
    {
        Release();
        return;     // Not a master: nothing to say to it.
    }

    const char *strFrom = pSocket->GetAddressString( true, false );

    strAddress = strFrom ? strFrom : "?";
    strName = strName.empty() ? strAddress : strName + " (" + strAddress + ")";

    if ( nVersion != RAY_WIRE_VERSION )
    {
        Log( "Turned away %s: its protocol is version %u, this engine's %u", strName.c_str(), (unsigned)nVersion, (unsigned)RAY_WIRE_VERSION );
        Release();
        Say( pSocket, MESSAGE_REFUSED, RayWire::EncodeRefusal( RayWire::REFUSED_VERSION ) );
        return;
    }

    std::shared_ptr<SRender>    pRender( new SRender );
    bool                        bAdmitted = Admit( pSocket, strName, pRender->oTerms );

    Release();
    if ( ! bAdmitted )
        return;
    pRender->strMaster = strName;
    {
        std::unique_lock<std::mutex>    oLock( m_mutex );
        RayWire::ERefusal               eWhy = RayWire::REFUSED_BUSY;

        if ( ! m_condFree.wait_for( oLock, std::chrono::milliseconds( SLOT_MS ),
                                    [ & ] { return m_bStop || HasRoom( pRender->oTerms, eWhy ); } ) || m_bStop )
        {
            oLock.unlock();
            Say( pSocket, MESSAGE_REFUSED, RayWire::EncodeRefusal( eWhy ) );
            return;
        }
        m_apRenders.push_back( pRender );
        Allot();
    }
    Render( pSocket, *pRender );
    {
        std::lock_guard<std::mutex> oLock( m_mutex );

        if ( pRender->pWorker )
            m_dEndedSeconds += pRender->pWorker->Seconds();
        m_apRenders.erase( std::find( m_apRenders.begin(), m_apRenders.end(), pRender ) );
        Allot();
    }
    m_condFree.notify_all();
}

bool CService::HasRoom( const RayWire::STerms &oTerms, RayWire::ERefusal &eWhy ) const
{
        // Alone, a render has the whole machine, as it always had.
    if ( m_apRenders.empty() )
        return true;
    if ( (int)m_apRenders.size() >= m_oOptions.nMostRenders )
    {
        eWhy = RayWire::REFUSED_BUSY;
        return false;
    }

    double dNeeded = (double)oTerms.nMemory * MEMORY_MARGIN + MEMORY_LEFT;
    double dAvailable = (double)SystemMemory::AvailableBytes();

        // What those there have still to take, too.
    for ( const std::shared_ptr<SRender> &pRender : m_apRenders )
        dNeeded += (std::max)( 0.0, (double)pRender->oTerms.nMemory * MEMORY_MARGIN - (double)pRender->nBytes );
    eWhy = RayWire::REFUSED_MEMORY;
    return dAvailable < 0.0 || dNeeded <= dAvailable;
}

void CService::Allot( void )
{
    std::vector<SRender *>  apWorking;
    std::vector<int>        anShare;
    int                     nPriorities = 0;
    int                     nLeft = m_oOptions.nThreads;

    for ( std::shared_ptr<SRender> &pRender : m_apRenders )
    {
        if ( pRender->bWorking )
        {
            apWorking.push_back( pRender.get() );
            nPriorities += pRender->oTerms.nPriority;
        }
    }
        // One each at least, then each thread to the one furthest short of
        // its part.
    anShare.assign( apWorking.size(), 1 );
    nLeft -= (int)apWorking.size();
    for ( ; nLeft > 0 && ! apWorking.empty(); nLeft-- )
    {
        size_t  nMost = 0;
        double  dMost = 0.0;

        for ( size_t nAt = 0; nAt < apWorking.size(); nAt++ )
        {
            double dShort = (double)m_oOptions.nThreads * apWorking[ nAt ]->oTerms.nPriority / nPriorities - anShare[ nAt ];

            if ( nAt == 0 || dShort > dMost )
            {
                nMost = nAt;
                dMost = dShort;
            }
        }
        anShare[ nMost ]++;
    }

    size_t nWorking = 0;

    for ( std::shared_ptr<SRender> &pRender : m_apRenders )
    {
            // One with no work has a thread to begin on when some comes, or
            // them all if there is no other.
        int nShare = pRender->bWorking ? anShare[ nWorking++ ] : apWorking.empty() ? m_oOptions.nThreads : 1;

        if ( m_bPaused )
            nShare = 0;
        if ( nShare != pRender->nShare )
        {
            pRender->nShare = nShare;
            if ( pRender->pWorker )
                pRender->pWorker->Tell( nShare );
        }
    }
}

    // Pauses every render while other work needs the machine.
void CService::WatchLoad( void )
{
    Machine::CLoad                  oLoad;
    std::unique_lock<std::mutex>    oLock( m_mutex );

    while ( ! m_bStop )
    {
        double dRenders = m_dEndedSeconds;

        for ( const std::shared_ptr<SRender> &pRender : m_apRenders )
            dRenders += pRender->pWorker ? pRender->pWorker->Seconds() : 0.0;

        double dOthers = oLoad.Others( dRenders );
        double dMost = (double)m_oOptions.nMaxLoad;
        bool   bPause = m_bPaused ? ( dOthers > dMost - LOAD_MARGIN ) : ( dOthers > dMost );

        if ( bPause != m_bPaused )
        {
            m_bPaused = bPause;
            Allot();
        }
        m_condFree.wait_for( oLock, std::chrono::seconds( 1 ), [ this ] { return m_bStop.load(); } );
    }
}

void CService::Render( IASLib::CSocket *pSocket, SRender &oRender )
{
    std::error_code         oError;
    std::filesystem::path   oScratch;
    std::string             strError;
    const char             *strMaster = oRender.strMaster.c_str();
    CWorkerProcess         *pWorker = NULL;
    auto                    tStart = std::chrono::steady_clock::now();
    long long               nTiles = 0, nRays = 0, nMost = 0;
    int                     nStopped = -1;
    int                     nShare = 0, nOthers = 0;
    char                    achLine[ 128 ];

    {
        std::lock_guard<std::mutex> oLock( m_mutex );

        oScratch = m_oScratch / ( "render-" + std::to_string( ++m_nRenders ) );
    }
    std::filesystem::create_directory( oScratch, oError );
    if ( oError )
        strError = "can't make its directory: " + oError.message();
    else
    {
        std::lock_guard<std::mutex> oLock( m_mutex );

        if ( m_bStop )
            strError = "the engine is stopping";
        else
        {
            nShare = oRender.nShare;
            nOthers = (int)m_apRenders.size() - 1;
            oRender.pWorker.reset( new CWorkerProcess );
            if ( oRender.pWorker->Start( pSocket, m_oOptions, nShare, oScratch.string(), strError ) )
                pWorker = oRender.pWorker.get();
            else
                oRender.pWorker.reset();
        }
    }

    if ( pWorker == NULL )
        Log( "Couldn't start a render for %s: %s", strMaster, strError.c_str() );
    else
    {
        if ( nOthers > 0 )
            Log( "Tracing for %s, priority %d, beside %d other(s): %d of %d thread(s)", strMaster, oRender.oTerms.nPriority, nOthers, nShare,
                 m_oOptions.nThreads );
        else
            Log( "Tracing for %s", strMaster );
        while ( pWorker->Read( achLine, sizeof( achLine ) ) )
        {
            long long nBytes = 0;
            int       nWorking = 1;

            if ( sscanf( achLine, "M %lld %d", &nBytes, &nWorking ) == 2 )
            {
                std::lock_guard<std::mutex> oLock( m_mutex );

                nMost = (std::max)( nMost, nBytes );
                oRender.nBytes = nBytes;
                if ( oRender.bWorking != ( nWorking != 0 ) )
                {
                    oRender.bWorking = ( nWorking != 0 );
                    Allot();
                }
            }
            else
                (void)sscanf( achLine, "T %lld %lld %d", &nTiles, &nRays, &nStopped );
        }

        std::string strHow = pWorker->Wait();
        double      dSeconds = std::chrono::duration<double>( std::chrono::steady_clock::now() - tStart ).count();

        if ( ! strHow.empty() || nStopped < 0 )
            Log( "%s for %s after %.1f s: %s", m_bStop ? "Stopped tracing" : "Failed tracing", strMaster, dSeconds,
                 m_bStop ? "the engine is stopping" : strHow.empty() ? "it ended early" : strHow.c_str() );
        else
            Log( "%s %s: %lld tiles, %lld rays in %.1f s, %lld MB at most", nStopped ? "Done for" : "Lost", strMaster, nTiles,
                 nRays, dSeconds, nMost / 1000000 );
    }
    std::filesystem::remove_all( oScratch, oError );
    if ( oError )
        Log( "Couldn't remove %s: %s", oScratch.string().c_str(), oError.message().c_str() );
}
