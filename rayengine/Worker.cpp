#include "Globals.h"
#include "Machine.h"
#include "SceneJson.h"
#include "SocketTaskSlave.h"
#include "Worker.h"

#include "Exceptions/Exception.h"
#include "Sockets/Socket.h"

#if defined( _WIN32 )
#include <fcntl.h>
#include <io.h>
#endif
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <mutex>
#include <thread>

namespace
{
        // How long tasks have to finish their tiles once nobody waits for
        // them, before the process ends under them.
    const int ENDING_MS = 2000;
        // How far below the most the load must fall to go on, so the engine
        // doesn't stop and start on every sample.
    const double LOAD_MARGIN = 5.0;

        // A line to the service. If it can't be written the service is gone.
    void Tell( const char *strFormat, long long nFirst, long long nSecond = 0, int nThird = 0 )
    {
        static std::mutex           s_oLock;
        std::lock_guard<std::mutex> oLock( s_oLock );

        if ( printf( strFormat, nFirst, nSecond, nThird ) < 0 || fflush( stdout ) != 0 )
            Machine::ExitNow( 1 );
    }

        // Tells the service the memory held, pauses the engine while others
        // need the machine, and ends the process if it can't end itself.
    void Watch( CSocketTaskSlave &oEngine, int nMaxLoad, std::atomic<bool> &bDone )
    {
        Machine::CLoad  oLoad;
        bool            bPaused = false;
        int             nEndingMs = 0;

        oLoad.Others();
        for ( int nTick = 1; ! bDone; nTick++ )
        {
            std::this_thread::sleep_for( std::chrono::milliseconds( 100 ) );

            bool bStopped = false;

            if ( oEngine.IsEnding( &bStopped ) )
            {
                nEndingMs += 100;
                if ( nEndingMs >= ENDING_MS && ! bDone )
                {
                    Tell( "T %lld %lld %d\n", oEngine.GetTilesSent(), oEngine.GetRaysSent(), bStopped ? 1 : 0 );
                    Machine::ExitNow( 0 );
                }
                continue;
            }
            if ( nTick % 10 != 0 )
                continue;
            Tell( "M %lld\n", Machine::ResidentBytes() );
            if ( nMaxLoad > 0 )
            {
                double dOthers = oLoad.Others();
                bool   bPause = bPaused ? ( dOthers > (double)nMaxLoad - LOAD_MARGIN ) : ( dOthers > (double)nMaxLoad );

                if ( bPause != bPaused )
                {
                    bPaused = bPause;
                    oEngine.Pause( bPaused );
                }
            }
        }
    }

        // The master's connection, as the service handed it over.
    SOCKET OpenConnection( const SWorkerOptions &oOptions )
    {
#if defined( _WIN32 )
        WSAPROTOCOL_INFOA stShared;

        (void)oOptions;
        _setmode( _fileno( stdin ), _O_BINARY );
        if ( fread( &stShared, sizeof( stShared ), 1, stdin ) != 1 )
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
    Tell( "M %lld\n", Machine::ResidentBytes() );

    oEngine.SetTasks( oOptions.nThreads );
    if ( oEngine.Attach( new IASLib::CSocket( hSocket, "master" ) ) )
    {
        std::atomic<bool> bDone( false );
        std::thread       oWatch( [ & ] { Watch( oEngine, oOptions.nMaxLoad, bDone ); } );

        bStopped = oEngine.RunEngine();
        bDone = true;
        oWatch.join();
    }
        // Why it was lost may quote the scene, so it isn't said.
    Tell( "T %lld %lld %d\n", oEngine.GetTilesSent(), oEngine.GetRaysSent(), bStopped ? 1 : 0 );
    return 0;
}
