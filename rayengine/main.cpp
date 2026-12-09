/*************************************************************************
*   rayengine                                                            *
*                                                                        *
*   Tracing tasks for the distributed ray tracer. Connects to a          *
*   raythrower (or the scene editor) over TCP, receives the scene, and   *
*   traces the tiles it is sent until it is told to stop: with -N, on    *
*   that many threads (one a CPU by default), all tracing one copy of    *
*   the scene.                                                           *
*                                                                        *
* Copyright (c) 1997, Jeffrey R. Naujok                                  *
*************************************************************************/
#include "Globals.h"
#include "SocketTaskSlave.h"
#include "WireProtocol.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <thread>

#include "ProcessPriority.h"

namespace
{
    void ShowUsage( void )
    {
        printf( "Distributed Ray Tracer - Ray Engine\n\n" );
        printf( "Usage: rayengine <master-host> [port] [-N<threads>] [--retry <seconds>]\n" );
        printf( "                 [--nice <0-19>]\n\n" );
        printf( "Connects to a raythrower started with --listen (default port %d)\n", RAY_WIRE_DEFAULT_PORT );
        printf( "and traces until the master says the image is done. -N traces on\n" );
        printf( "that many threads (default: one for each CPU), which share one copy\n" );
        printf( "of the scene; the master counts each as a task. --retry keeps\n" );
        printf( "trying to connect for that long if the master is not listening yet.\n" );
        printf( "--nice runs the engine at that priority, 0 (normal) to 19 (lowest),\n" );
        printf( "default %d, so the machine's other work comes first.\n", RayPriority::DEFAULT_NICE );
    }

    bool ParsePort( const char *strValue, int &nPort )
    {
        char   *pEnd = NULL;
        long    nParsed = strtol( strValue, &pEnd, 10 );

        if ( *pEnd != '\0' || nParsed < 1 || nParsed > 65535 )
            return false;
        nPort = (int)nParsed;
        return true;
    }
}

int main( int argc, char **argv )
{
    const char *strHost = NULL;
    int         nPort = RAY_WIRE_DEFAULT_PORT;
    int         nRetry = 0;
    int         nThreads = 0;
    int         nNice = RayPriority::DEFAULT_NICE;
    bool        bHavePort = false;

    for ( int nCount = 1; nCount < argc; nCount++ )
    {
        if ( strcmp( argv[ nCount ], "--retry" ) == 0 && nCount + 1 < argc )
            nRetry = atoi( argv[ ++nCount ] );
        else if ( strcmp( argv[ nCount ], "--nice" ) == 0 )
        {
            if ( nCount + 1 >= argc || ! RayPriority::ParseNice( argv[ ++nCount ], nNice ) )
            {
                ShowUsage();
                return 1;
            }
        }
        else if ( strncmp( argv[ nCount ], "-N", 2 ) == 0 && argv[ nCount ][ 2 ] != '\0' )
        {
            char *pEnd = NULL;
            long  nParsed = strtol( argv[ nCount ] + 2, &pEnd, 10 );

            if ( *pEnd != '\0' || nParsed < 1 || nParsed > (long)RAY_WIRE_MAX_TASKS )
            {
                ShowUsage();
                return 1;
            }
            nThreads = (int)nParsed;
        }
        else if ( strcmp( argv[ nCount ], "-h" ) == 0 || strcmp( argv[ nCount ], "--help" ) == 0 )
        {
            ShowUsage();
            return 0;
        }
        else if ( strHost == NULL )
            strHost = argv[ nCount ];
        else if ( ! bHavePort && ParsePort( argv[ nCount ], nPort ) )
            bHavePort = true;
        else
        {
            ShowUsage();
            return 1;
        }
    }

    if ( strHost == NULL )
    {
        ShowUsage();
        return 1;
    }

        // Before any thread starts, so every one runs at it.
    if ( ! RayPriority::SetNice( nNice ) )
        fprintf( stderr, "rayengine: couldn't lower the priority to %d\n", nNice );

    if ( nThreads <= 0 )
    {
        nThreads = (int)std::thread::hardware_concurrency();
        if ( nThreads <= 0 )
            nThreads = 1;
    }

    CSocketTaskSlave oEngine;

    oEngine.SetTasks( nThreads );
    if ( ! oEngine.Connect( strHost, nPort, nRetry ) )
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
