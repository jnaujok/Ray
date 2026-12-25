#include "Globals.h"
#include "Machine.h"
#include "SceneJson.h"
#include "SocketTaskSlave.h"
#include "SystemMemory.h"
#include "Worker.h"

#include "Exceptions/Exception.h"
#include "Sockets/Socket.h"

#if defined( _WIN32 )
#include <fcntl.h>
#include <io.h>
#else
#include <errno.h>
#include <unistd.h>
#endif
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace
{
        // How long tasks have to finish their tiles once nobody waits for
        // them, before the process ends under them.
    const int ENDING_MS = 2000;
        // How many tenths of a second it must have had nothing to do before
        // it says so: longer than from one tile, or frame, to the next.
    const int IDLE_TICKS = 10;

        // A line to the service. If it can't be written the service is gone.
    void Say( const char *strFormat, long long nFirst, long long nSecond, int nThird = 0 )
    {
        static std::mutex           s_oLock;
        std::lock_guard<std::mutex> oLock( s_oLock );

        if ( printf( strFormat, nFirst, nSecond, nThird ) < 0 || fflush( stdout ) != 0 )
            Machine::ExitNow( 1 );
    }

        // Tells the service the memory held and whether there is work, and
        // ends the process if it can't end itself.
    void Watch( CSocketTaskSlave &oEngine, std::atomic<bool> &bDone )
    {
        bool    bWorking = true;
        int     nIdle = 0;
        int     nEndingMs = 0;

        for ( int nTick = 1; ! bDone; nTick++ )
        {
            std::this_thread::sleep_for( std::chrono::milliseconds( 100 ) );

            bool bStopped = false;

            if ( oEngine.IsEnding( &bStopped ) )
            {
                nEndingMs += 100;
                if ( nEndingMs >= ENDING_MS && ! bDone )
                {
                    Say( "T %lld %lld %d\n", oEngine.GetTilesSent(), oEngine.GetRaysSent(), bStopped ? 1 : 0 );
                    Machine::ExitNow( 0 );
                }
                continue;
            }
            nIdle = oEngine.IsWorking() ? 0 : nIdle + 1;

            bool bNow = ( nIdle < IDLE_TICKS );

            if ( bNow != bWorking || nTick % 10 == 0 )
            {
                bWorking = bNow;
                Say( "M %lld %lld\n", SystemMemory::ResidentBytes(), bWorking ? 1 : 0 );
            }
        }
    }

    bool ReadInput( char *pInto, int nBytes )
    {
        while ( nBytes > 0 )
        {
#if defined( _WIN32 )
            int nRead = _read( 0, pInto, (unsigned)nBytes );
#else
            int nRead = (int)read( 0, pInto, (size_t)nBytes );

            if ( nRead < 0 && errno == EINTR )
                continue;
#endif
            if ( nRead <= 0 )
                return false;
            pInto += nRead;
            nBytes -= nRead;
        }
        return true;
    }

        // The engine, for the thread that hears the service, which outlives it.
    std::mutex          s_oListenLock;
    CSocketTaskSlave   *s_pListener = NULL;

        // Hears the service until it is gone, and ends the process then.
    void Listen( void )
    {
        std::string strLine;
        char        chRead;

        while ( ReadInput( &chRead, 1 ) )
        {
            int nShare;

            if ( chRead != '\n' )
            {
                strLine += chRead;
                continue;
            }
            if ( sscanf( strLine.c_str(), "S %d", &nShare ) == 1 )
            {
                std::lock_guard<std::mutex> oLock( s_oListenLock );

                if ( s_pListener )
                    s_pListener->SetLimit( nShare );
            }
            strLine.clear();
        }
        Machine::ExitNow( 1 );
    }

#if ! defined( _WIN32 )
        // Another render's connection or pipe, open in the service at the
        // moment this process was started, would be held open by it.
    void CloseOthers( int nLast )
    {
        std::error_code     oError;
        std::vector<int>    anOpen;

        for ( std::filesystem::directory_iterator itFile( "/dev/fd", oError ), itEnd; ! oError && itFile != itEnd; itFile.increment( oError ) )
            anOpen.push_back( atoi( itFile->path().filename().string().c_str() ) );
        for ( int nFile : anOpen )
        {
            if ( nFile > nLast )
                close( nFile );
        }
    }
#endif

        // The master's connection, as the service handed it over.
    SOCKET OpenConnection( const SWorkerOptions &oOptions )
    {
#if defined( _WIN32 )
        WSAPROTOCOL_INFOA stShared;

        (void)oOptions;
        _setmode( _fileno( stdin ), _O_BINARY );
        if ( ! ReadInput( (char *)&stShared, (int)sizeof( stShared ) ) )
            return INVALID_SOCKET;
        return WSASocketA( FROM_PROTOCOL_INFO, FROM_PROTOCOL_INFO, FROM_PROTOCOL_INFO, &stShared, 0, WSA_FLAG_OVERLAPPED );
#else
        return oOptions.nSocket;
#endif
    }
}

int RunWorker( const SWorkerOptions &oOptions )
{
    std::string     strError;
    std::error_code oError;

    Machine::ForbidDumps();
#if ! defined( _WIN32 )
    signal( SIGPIPE, SIG_IGN );
    CloseOthers( oOptions.nSocket );
        // Temporary files (an archive inside a scene is unpacked through
        // one) go into the render's directory, which goes with the render.
    if ( ! oOptions.strScratch.empty() )
        setenv( "TMPDIR", oOptions.strScratch.c_str(), 1 );
#else
    if ( ! oOptions.strScratch.empty() )
    {
        _putenv_s( "TMP", oOptions.strScratch.c_str() );
        _putenv_s( "TEMP", oOptions.strScratch.c_str() );
    }
#endif
    if ( ! oOptions.strScratch.empty() )
    {
        std::filesystem::current_path( oOptions.strScratch, oError );
        if ( oError )
            return 1;
    }
    if ( oOptions.bLockMemory && ! Machine::LockMemory( strError ) )
        return 1;
        // A scene from a master may not read this machine's files.
    RayJson::AllowDiskFiles( false );

    IASLib::CSocket::InitializeNetworking();

    SOCKET           hSocket = OpenConnection( oOptions );
    CSocketTaskSlave oEngine;
    BOOL             bStopped = FALSE;

    if ( hSocket == INVALID_SOCKET )
        return 1;
    Say( "M %lld %lld\n", SystemMemory::ResidentBytes(), 1 );

    oEngine.SetTasks( oOptions.nThreads );
    oEngine.SetLimit( oOptions.nShare );
    if ( oEngine.Attach( new IASLib::CSocket( hSocket, "master" ) ) )
    {
        std::atomic<bool> bDone( false );
        std::thread       oWatch( [ & ] { Watch( oEngine, bDone ); } );

        s_pListener = &oEngine;
        std::thread( Listen ).detach();
        bStopped = oEngine.RunEngine();
        {
            std::lock_guard<std::mutex> oLock( s_oListenLock );

            s_pListener = NULL;
        }
        bDone = true;
        oWatch.join();
    }
        // Why it was lost may quote the scene, so it isn't said.
    Say( "T %lld %lld %d\n", oEngine.GetTilesSent(), oEngine.GetRaysSent(), bStopped ? 1 : 0 );
    return 0;
}
