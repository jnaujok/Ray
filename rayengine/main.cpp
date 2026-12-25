/*************************************************************************
*   rayengine                                                            *
*                                                                        *
*   Tracing tasks for the distributed ray tracer. Connects to a          *
*   raythrower (or the scene editor) over TCP, receives the scene, and   *
*   traces the tiles it is sent until it is told to stop: with -N, on    *
*   that many threads (one a CPU by default), all tracing one copy of    *
*   the scene.                                                           *
*                                                                        *
*   With --serve it stays running instead, and masters connect to it     *
*   (Service.h).                                                         *
*                                                                        *
* Copyright (c) 1997, Jeffrey R. Naujok                                  *
*************************************************************************/
#include "Globals.h"
#include "Machine.h"
#include "Service.h"
#include "SocketTaskSlave.h"
#include "WindowsService.h"
#include "WireProtocol.h"
#include "Worker.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <filesystem>
#include <string>
#include <thread>

#include "ProcessPriority.h"

#if defined( _WIN32 )
#include <windows.h>
#else
#include <signal.h>
#endif

namespace
{
        // The priority a standing engine runs at unless told otherwise: only
        // when nothing else wants the CPU.
    const int SERVE_NICE = 19;
        // A log longer than this is put aside when the engine starts.
    const uintmax_t MOST_LOG = 1000000;

    struct SOptions
    {
        const char         *strHost = NULL;
        int                 nPort = RAY_WIRE_DEFAULT_PORT;
        bool                bHavePort = false;
        int                 nRetry = 0;
        int                 nThreads = 0;       // 0: one a CPU
        int                 nNice = -1;         // -1: the default
        bool                bServe = false;
        bool                bWorker = false;    // a standing engine's own process for a render
        bool                bService = false;   // started by Windows, as a service
        bool                bMakeKey = false;   // --make-key: only that
        std::string         strKey;             // the farm key's file; empty: this machine's or user's
        std::string         strLog;             // where a standing engine's log goes; empty: standard output
        const char         *strServeOnly = NULL;    // an option given that only --serve has
        SServiceOptions     oService;
        SWorkerOptions      oWorker;
    };

    void ShowUsage( void )
    {
        printf( "Distributed Ray Tracer - Ray Engine\n\n" );
        printf( "Usage: rayengine <master-host> [port] [-N<threads>] [--retry <seconds>]\n" );
        printf( "                 [--nice <0-19>]\n" );
        printf( "       rayengine --serve [port] [-N<threads>] [--nice <0-19>]\n" );
        printf( "                 [--max-renders <count>] [--max-load <percent>]\n" );
        printf( "                 [--bind <address>]\n" );
        printf( "                 [--scratch <directory>] [--lock-memory]\n" );
        printf( "                 [--farm <name>] [--farm-key <file>] [--no-announce]\n" );
        printf( "                 [--log <file>]\n" );
        printf( "       rayengine --make-key [file]\n\n" );
        printf( "Connects to a raythrower started with --listen (default port %d)\n", RAY_WIRE_DEFAULT_PORT );
        printf( "and traces until the master says the image is done. -N (or\n" );
        printf( "--threads) traces on that many threads (default: one for each CPU),\n" );
        printf( "which share one copy of the scene; the master counts each as a task.\n" );
        printf( "--retry keeps trying to connect for that long if the master is not\n" );
        printf( "listening yet. --nice runs the engine at that priority, 0 (normal) to\n" );
        printf( "19 (lowest), default %d (%d with --serve), so the machine's other work\n", RayPriority::DEFAULT_NICE, SERVE_NICE );
        printf( "comes first.\n\n" );
        printf( "With --serve it stays running, and a raythrower --farm finds it on the\n" );
        printf( "local network, or a raythrower --engines connects to it by its address\n" );
        printf( "(default port %d; 0 for any free one). It traces for a few masters at\n", RAY_WIRE_DEFAULT_PORT );
        printf( "once, sharing its threads among them by their --priority, each render in\n" );
        printf( "a process of its own that ends with it, so nothing\n" );
        printf( "of a render stays in memory or on disk. It takes work only from masters\n" );
        printf( "that hold its farm key, a file with the same secret on every machine of\n" );
        printf( "the farm, and without a key only from its own machine. --make-key makes a\n" );
        printf( "new one, by default where this user's is looked for.\n\n" );
        printf( "  --farm-key <file>       The farm key (default: the file %s\n", RAY_FARM_KEY_SETTING );
        printf( "                          names, else %s,\n", CFarmKey::UserFile().c_str() );
        printf( "                          else %s)\n", CFarmKey::MachineFile().c_str() );
        printf( "  --farm <name>           The farm it belongs to (default \"%s\"): a\n", RAY_FARM_DEFAULT );
        printf( "                          raythrower --farm finds only its own farm's\n" );
        printf( "  --no-announce           Stay unseen on the network: only for --engines\n" );
        printf( "  --max-renders <count>   Trace for at most this many masters at once (default\n" );
        printf( "                          %d); others wait, as they do while the machine\n", SServiceOptions().nMostRenders );
        printf( "                          hasn't the memory for one more\n" );
        printf( "  --max-load <percent>    Take no more tiles while the machine's other work\n" );
        printf( "                          uses more than this much of its CPUs (default: take\n" );
        printf( "                          them whatever the load)\n" );
        printf( "  --bind <address>        Listen on this address only (default: every one);\n" );
        printf( "                          127.0.0.1 for masters on this machine alone\n" );
        printf( "  --scratch <directory>   Where a render's temporary files go, in a directory\n" );
        printf( "                          of its own that is removed with it (default: the\n" );
        printf( "                          system's temporary directory)\n" );
        printf( "  --log <file>            Add the log to this file, instead of printing it\n" );
        printf( "  --lock-memory           Keep a render's memory out of the swap file (Linux;\n" );
        printf( "                          needs an unlimited \"ulimit -l\")\n" );
#if defined( _WIN32 )
        printf( "  --service               Run as a Windows service (only Windows can start it so)\n" );
#endif
    }

    bool ParseNumber( const char *strValue, long nLeast, long nMost, int &nNumber )
    {
        char   *pEnd = NULL;
        long    nParsed;

        if ( strValue == NULL || *strValue == '\0' )
            return false;
        nParsed = strtol( strValue, &pEnd, 10 );
        if ( *pEnd != '\0' || nParsed < nLeast || nParsed > nMost )
            return false;
        nNumber = (int)nParsed;
        return true;
    }

    bool ParseCommands( SOptions &oOptions, int nArgs, char **astrArgs )
    {
        for ( int nCount = 1; nCount < nArgs; nCount++ )
        {
            std::string strArg = astrArgs[ nCount ];
            const char *strNext = ( nCount + 1 < nArgs ) ? astrArgs[ nCount + 1 ] : NULL;

            if ( strArg == "--serve" )
            {
                oOptions.bServe = true;
                if ( ParseNumber( strNext, 0, 65535, oOptions.oService.nPort ) )
                    nCount++;
            }
            else if ( strArg == "--lock-memory" )
            {
                oOptions.strServeOnly = "--lock-memory";
                oOptions.oService.bLockMemory = true;
            }
#if defined( _WIN32 )
            else if ( strArg == "--service" )
            {
                oOptions.strServeOnly = "--service";
                oOptions.bService = true;
            }
#endif
            else if ( strArg == "--make-key" )
            {
                oOptions.bMakeKey = true;
                if ( strNext && *strNext != '-' )
                {
                    oOptions.strKey = strNext;
                    nCount++;
                }
            }
            else if ( strArg == "--farm-key" )
            {
                if ( strNext == NULL || *strNext == '\0' )
                {
                    fprintf( stderr, "--farm-key needs a file\n" );
                    return false;
                }
                oOptions.strServeOnly = "--farm-key";
                oOptions.strKey = strNext;
                nCount++;
            }
            else if ( strArg == "--log" )
            {
                if ( strNext == NULL || *strNext == '\0' )
                {
                    fprintf( stderr, "--log needs a file\n" );
                    return false;
                }
                oOptions.strServeOnly = "--log";
                oOptions.strLog = strNext;
                nCount++;
            }
            else if ( strArg == "--no-announce" )
            {
                oOptions.strServeOnly = "--no-announce";
                oOptions.oService.bAnnounce = false;
            }
            else if ( strArg == "--farm" )
            {
                if ( strNext == NULL || ! RayFarm::IsFarmName( strNext ) )
                {
                    fprintf( stderr, "--farm needs a name: up to %d letters, digits, - and _\n", (int)RAY_FARM_MAX_NAME );
                    return false;
                }
                oOptions.strServeOnly = "--farm";
                oOptions.oService.strFarm = strNext;
                nCount++;
            }
            else if ( strArg == "--worker" && strNext )
            {
                oOptions.bWorker = true;
                oOptions.oWorker.nSocket = atoi( strNext );
                nCount++;
            }
            else if ( strArg == "--retry" || strArg == "--nice" || strArg == "--threads" || strArg == "--max-load" ||
                      strArg == "--max-renders" || strArg == "--share" )
            {
                bool bGood = ( strArg == "--retry" ) ? ParseNumber( strNext, 0, 1000000000, oOptions.nRetry ) :
                             ( strArg == "--nice" ) ? RayPriority::ParseNice( strNext, oOptions.nNice ) :
                             ( strArg == "--threads" ) ? ParseNumber( strNext, 1, (long)RAY_WIRE_MAX_TASKS, oOptions.nThreads ) :
                             ( strArg == "--share" ) ? ParseNumber( strNext, 0, (long)RAY_WIRE_MAX_TASKS, oOptions.oWorker.nShare ) :
                             ( strArg == "--max-renders" ) ? ParseNumber( strNext, 1, RAY_FARM_MOST_RENDERS, oOptions.oService.nMostRenders ) :
                                                         ParseNumber( strNext, 0, 100, oOptions.oService.nMaxLoad );

                if ( ! bGood )
                {
                    fprintf( stderr, "%s needs a number\n", strArg.c_str() );
                    return false;
                }
                if ( strArg == "--max-load" )
                    oOptions.strServeOnly = "--max-load";
                if ( strArg == "--max-renders" )
                    oOptions.strServeOnly = "--max-renders";
                nCount++;
            }
            else if ( strArg == "--bind" || strArg == "--scratch" )
            {
                if ( strNext == NULL || *strNext == '\0' )
                {
                    fprintf( stderr, "%s needs a value\n", strArg.c_str() );
                    return false;
                }
                oOptions.strServeOnly = ( strArg == "--bind" ) ? "--bind" : "--scratch";
                ( ( strArg == "--bind" ) ? oOptions.oService.strBind : oOptions.oService.strScratch ) = strNext;
                nCount++;
            }
            else if ( strArg.compare( 0, 2, "-N" ) == 0 && strArg.size() > 2 )
            {
                if ( ! ParseNumber( strArg.c_str() + 2, 1, (long)RAY_WIRE_MAX_TASKS, oOptions.nThreads ) )
                    return false;
            }
            else if ( strArg[ 0 ] == '-' )
            {
                fprintf( stderr, "Unknown option: %s\n", strArg.c_str() );
                return false;
            }
            else if ( oOptions.strHost == NULL )
                oOptions.strHost = astrArgs[ nCount ];
            else if ( ! oOptions.bHavePort && ParseNumber( strArg.c_str(), 1, 65535, oOptions.nPort ) )
                oOptions.bHavePort = true;
            else
                return false;
        }
        if ( oOptions.bWorker || oOptions.bMakeKey )
            return true;
        if ( oOptions.bServe && oOptions.strHost )
        {
            fprintf( stderr, "An engine that serves waits for masters: it takes no host (and a port follows --serve)\n" );
            return false;
        }
        if ( ! oOptions.bServe && oOptions.strServeOnly )
        {
            fprintf( stderr, "%s goes with --serve\n", oOptions.strServeOnly );
            return false;
        }
        return oOptions.bServe || oOptions.strHost != NULL;
    }

#if defined( _WIN32 )
    HANDLE  s_hEnd = NULL;

    BOOL WINAPI OnConsole( DWORD )
    {
        SetEvent( s_hEnd );
            // Windows ends the process once this returns for a closed window
            // or a shutdown, so leave the service time to stop.
        Sleep( 10000 );
        return TRUE;
    }
#endif

        // Sends what the engine prints to a file, after what is in it.
    bool OpenLog( const std::string &strFile )
    {
        std::error_code         oError;
        std::filesystem::path   oFile( strFile );

        if ( oFile.has_parent_path() )
            std::filesystem::create_directories( oFile.parent_path(), oError );

        uintmax_t nBytes = std::filesystem::file_size( oFile, oError );

        if ( ! oError && nBytes > MOST_LOG )
            std::filesystem::rename( oFile, strFile + ".old", oError );
        if ( freopen( strFile.c_str(), "a", stdout ) == NULL || freopen( strFile.c_str(), "a", stderr ) == NULL )
            return false;
        setvbuf( stderr, NULL, _IONBF, 0 );
        return true;
    }

        // --make-key. Returns the exit code.
    int MakeKey( const std::string &strFile )
    {
        std::string strError = "this user has no home directory: give it a file";

        if ( strFile.empty() || ! CFarmKey::Write( strFile, strError ) )
        {
            fprintf( stderr, "rayengine: %s\n", strError.c_str() );
            return 1;
        }
        printf( "Made a farm key: %s\n", strFile.c_str() );
        printf( "Copy it to every machine of the farm. Whoever has it can use the farm.\n" );
        return 0;
    }

        // Runs a standing engine until the system or the user ends it.
    int Serve( SServiceOptions oOptions, const std::string &strKey, int nNice, bool bService )
    {
        std::string strError, strNote;

#if defined( _WIN32 )
            // A service's was made before it, for the manager to set.
        if ( ! bService )
        {
            s_hEnd = CreateEventA( NULL, TRUE, FALSE, NULL );
            SetConsoleCtrlHandler( OnConsole, TRUE );
        }
#else
        (void)bService;

        sigset_t    stEnd;
        int         nSignal = 0;

            // Every thread is started with these held, and this one waits
            // for them.
        sigemptyset( &stEnd );
        sigaddset( &stEnd, SIGTERM );
        sigaddset( &stEnd, SIGINT );
        sigaddset( &stEnd, SIGHUP );
        pthread_sigmask( SIG_BLOCK, &stEnd, NULL );
        signal( SIGPIPE, SIG_IGN );
#endif

            // A key that is no good stops the engine, so nobody takes it for
            // one that is safe on a network.
        if ( ! ( strKey.empty() ? oOptions.oKey.Find( strNote, strError ) : oOptions.oKey.Read( strKey, strError ) ) )
        {
            fprintf( stderr, "rayengine: %s\n", strError.c_str() );
            return 1;
        }
        if ( oOptions.bLockMemory && ! Machine::LockMemory( strError ) )
        {
            fprintf( stderr, "rayengine: can't lock memory: %s\n", strError.c_str() );
            return 1;
        }

        CService    oService( oOptions );

        if ( ! oService.Start( strError ) )
        {
            fprintf( stderr, "rayengine: %s\n", strError.c_str() );
            return 1;
        }

        std::string strLoad;
        std::string strFarm = oOptions.bAnnounce ? ", farm " + oOptions.strFarm : ", not announced";

        if ( oOptions.nMaxLoad > 0 )
            strLoad = ", pausing while other work uses over " + std::to_string( oOptions.nMaxLoad ) + "% of the CPUs";
        CService::Log( "Serving on port %d with %d thread(s), nice %d%s%s", oService.GetPort(), oOptions.nThreads, nNice, strFarm.c_str(),
                        strLoad.c_str() );
        if ( oOptions.oKey.IsSet() )
            CService::Log( "It takes masters that hold the farm key in %s", oOptions.oKey.GetFile().c_str() );
        else
            CService::Log( "It has no farm key, so it takes masters on this machine only%s", strNote.empty() ? "" : ( ": " + strNote ).c_str() );

#if defined( _WIN32 )
        if ( bService )
            WindowsService::Running();
        WaitForSingleObject( s_hEnd, INFINITE );
#else
        while ( sigwait( &stEnd, &nSignal ) != 0 )
            ;
#endif
        oService.Stop();
        CService::Log( "Stopped" );
        return 0;
    }
}

int main( int argc, char **argv )
{
    SOptions    oOptions;

    for ( int nCount = 1; nCount < argc; nCount++ )
    {
        if ( strcmp( argv[ nCount ], "-h" ) == 0 || strcmp( argv[ nCount ], "--help" ) == 0 )
        {
            ShowUsage();
            return 0;
        }
    }
    if ( ! ParseCommands( oOptions, argc, argv ) )
    {
        ShowUsage();
        return 1;
    }

    if ( oOptions.bMakeKey )
        return MakeKey( oOptions.strKey.empty() ? CFarmKey::UserFile() : oOptions.strKey );

    if ( oOptions.nThreads <= 0 )
    {
        oOptions.nThreads = (int)std::thread::hardware_concurrency();
        if ( oOptions.nThreads <= 0 )
            oOptions.nThreads = 1;
    }

    if ( oOptions.bWorker )
    {
            // At the service's priority already.
        oOptions.oWorker.nThreads = oOptions.nThreads;
        oOptions.oWorker.bLockMemory = oOptions.oService.bLockMemory;
        oOptions.oWorker.strScratch = oOptions.oService.strScratch;
        return RunWorker( oOptions.oWorker );
    }

        // Before any thread starts, so every one runs at it.
    if ( oOptions.nNice < 0 )
        oOptions.nNice = oOptions.bServe ? SERVE_NICE : RayPriority::DEFAULT_NICE;
    if ( ! RayPriority::SetNice( oOptions.nNice ) )
        fprintf( stderr, "rayengine: couldn't lower the priority to %d\n", oOptions.nNice );

    if ( oOptions.bServe )
    {
        oOptions.oService.nThreads = oOptions.nThreads;
#if defined( _WIN32 )
        if ( oOptions.bService && oOptions.strLog.empty() )
        {
                // A service has nowhere to print.
            const char *strData = getenv( "ProgramData" );

            if ( strData )
                oOptions.strLog = std::string( strData ) + "\\Ray\\rayengine.log";
        }
        if ( oOptions.bService )
        {
            auto fnServe = [ &oOptions ]
            {
                    // It serves without a log sooner than not at all.
                if ( ! oOptions.strLog.empty() )
                    OpenLog( oOptions.strLog );
                return Serve( oOptions.oService, oOptions.strKey, oOptions.nNice, true );
            };

            s_hEnd = CreateEventA( NULL, TRUE, FALSE, NULL );
            if ( ! WindowsService::Run( fnServe, [] { SetEvent( s_hEnd ); } ) )
            {
                fprintf( stderr, "rayengine: --service is for Windows to start (rayengine/README.md)\n" );
                return 1;
            }
            return 0;
        }
#endif
        if ( ! oOptions.strLog.empty() && ! OpenLog( oOptions.strLog ) )
        {
            fprintf( stderr, "rayengine: can't write to %s\n", oOptions.strLog.c_str() );
            return 1;
        }
        return Serve( oOptions.oService, oOptions.strKey, oOptions.nNice, false );
    }

    CSocketTaskSlave oEngine;

    oEngine.SetTasks( oOptions.nThreads );
    if ( ! oEngine.Connect( oOptions.strHost, oOptions.nPort, oOptions.nRetry ) )
    {
        fprintf( stderr, "rayengine: %s\n", oEngine.GetLastError() );
        return 1;
    }

        // RunEngine is TRUE when the master told it to stop.
    if ( ! oEngine.RunEngine() )
    {
        fprintf( stderr, "rayengine: %s\n", oEngine.GetLastError() );
        return 1;
    }

#ifdef _DEBUG
    printf( "Tiles traced: %lld, rays traced: %lld\n", oEngine.GetTilesTraced(), oEngine.GetRaysTraced() );
#endif

    return 0;
}
