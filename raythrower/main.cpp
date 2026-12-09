/*************************************************************************
*   raythrower                                                           *
*                                                                        *
*   Command-line master for the distributed ray tracer. Loads a .ray     *
*   scene and traces it, either with threads on this machine or with     *
*   rayengine processes that connect over TCP.                           *
*                                                                        *
* Copyright (c) 1997, Jeffrey R. Naujok                                  *
*************************************************************************/
#include "Globals.h"
#include "Scene.h"
#include "ImageFile.h"
#include "ImageExport.h"
#include "Color.h"
#include "ThreadTaskMaster.h"
#include "SocketTaskMaster.h"
#include "WireProtocol.h"
#include "PixelSampler.h"
#include "RayCountMap.h"
#include "ProcessPriority.h"
#include "RayCounts.h"
#include "ColorModel.h"
#include "SceneJson.h"
#include "Cloth.h"

#include "Exceptions/Exception.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#if ! defined( _WIN32 )
#include <errno.h>
#include <spawn.h>
#include <sys/wait.h>
extern char **environ;
#endif

namespace
{
    struct SOptions
    {
        std::string strScene;
        std::string strOutput;
        std::string strPpm;
        std::string strPng;
        std::string strHdr;
        std::string strExr;             // --exr: OpenEXR, with albedo, normal and depth layers
        std::string strRayCount;        // --ray-count: a heat map of rays per pixel
        std::string strStatsJson;       // --stats-json: the ray counts as JSON
        std::string strCheckpoint;      // --checkpoint: finished tiles, to pick up from
        int         nStopAfter = 0;     // --stop-after: stop after this many tiles (testing)
        double      nTileLimit = -1;    // --tile-limit, seconds; -1: the default
        double      nHeartbeat = -1;    // --heartbeat, seconds; -1: the default
        std::string strEngine;
        std::string strSampler;         // Empty: what the scene says.
        std::string strColorModel;      // Empty: what the scene says.
        std::string strSave;
        std::string strSaveJson;
        std::string strSaveObject;          // --save-object: which object
        std::string strSaveObjectFile;
        bool        bSaveObjectJson = false;
        int         nTasks = 0;
        int         nEngineThreads = 1;     // --engine-threads: each spawned engine's tasks
        int         nNice = RayPriority::DEFAULT_NICE;  // --nice
        int         nPort = RAY_WIRE_DEFAULT_PORT;
        int         nTimeout = 60;
        int         nTile = 0;          // 0: the default tile size
        int         nWidth = 0;         // 0: the scene's size
        int         nHeight = 0;
        bool        bListen = false;
        bool        bSpawn = false;
        bool        bQuiet = false;
        bool        bStats = false;     // --stats: the ray counts even when quiet
    };

    void ShowUsage( void )
    {
        printf( "Distributed Ray Tracer - Ray Thrower\n\n" );
        printf( "Usage: raythrower <FileToTrace> [options]\n\n" );
        printf( "  -N<count>, --tasks <count>  Number of tracing tasks (default: one per CPU)\n" );
        printf( "  -o, --output <file>         Image file to write (default: the one named in the scene)\n" );
        printf( "  --ppm <file>                Also write the image as a PPM file\n" );
        printf( "  --png <file>                Also write the image as a PNG file\n" );
        printf( "  --ray-count <file>          Also write a PNG heat map of the camera rays each pixel\n" );
        printf( "                              took (adaptive sampler; threads only), dark blue for few,\n" );
        printf( "                              through green and yellow to white for the most\n" );
        printf( "  --hdr <file>                Also write the linear, unclipped colors as a Radiance\n" );
        printf( "                              HDR (.hdr) file (with --color hdr, scaled by its exposure)\n" );
        printf( "  --exr <file>                Also write the linear colors as an OpenEXR (.exr) file,\n" );
        printf( "                              with albedo, normal and depth layers\n" );
        printf( "  --checkpoint <file>         Keep finished tiles in this file as they come in, and\n" );
        printf( "                              pick up from it if it is there (the same scene and\n" );
        printf( "                              size), so a long render survives a crash or a restart.\n" );
        printf( "                              Deleted once the image is written\n" );
        printf( "  --stop-after <tiles>        Stop the trace after this many tiles, as if it crashed\n" );
        printf( "                              (to test --checkpoint)\n" );
        printf( "  --listen [port]             Trace with rayengine processes that connect on\n" );
        printf( "                              this port (default %d; 0 for any free port)\n", RAY_WIRE_DEFAULT_PORT );
        printf( "                              instead of threads\n" );
        printf( "  --spawn                     With --listen, start the rayengines on this machine:\n" );
        printf( "                              enough for -N tasks, --engine-threads each\n" );
        printf( "  --engine-threads <count>    With --spawn, how many threads (tasks) each engine\n" );
        printf( "                              runs, sharing one copy of the scene (default 1)\n" );
        printf( "  --nice <0-19>               Trace at this priority, 0 (normal) to 19 (lowest), so the\n" );
        printf( "                              machine's other work comes first (default %d; spawned\n", RayPriority::DEFAULT_NICE );
        printf( "                              engines too)\n" );
        printf( "  --engine <path>             The rayengine to start (default: next to raythrower)\n" );
        printf( "  --timeout <seconds>         How long to wait for engines to connect (default 60)\n" );
        printf( "  --heartbeat <seconds>       With --listen, drop an engine silent this long (it hung, or\n" );
        printf( "                              its machine left the network) and give its tiles to the\n" );
        printf( "                              others (default %d; heartbeats go six times as often)\n", RAY_WIRE_DEFAULT_HEARTBEAT_MS / 1000 );
        printf( "  --tile-limit <seconds>      With --listen, give a tile not back in this long (or %d times\n", RAY_TILE_LIMIT_MULTIPLE );
        printf( "                              what the slowest so far took, if longer) to another\n" );
        printf( "                              engine (default %d; 0 for no limit)\n", RAY_DEFAULT_TILE_LIMIT_MS / 1000 );
        printf( "  --tile <pixels>             Size of the square tiles the tasks ask for (default %d)\n", RAY_DEFAULT_TILE_SIZE );
        printf( "  --size <width>x<height>     Image size, instead of the scene's\n" );
        printf( "  --aa <sampler>              How each pixel is sampled (anti-aliasing), instead\n" );
        printf( "                              of what the scene says. Settings follow a colon:\n" );
        printf( "                              --aa random:samples=9,seed=2\n" );

        int                             nTypes;
        const CPixelSampler::SType     *aoTypes = CPixelSampler::GetTypes( nTypes );
        for ( int nIndex = 0; nIndex < nTypes; nIndex++ )
            printf( "                                %-9s %s%s\n", aoTypes[ nIndex ].strName, aoTypes[ nIndex ].strDescription,
                    ( nIndex == 0 ) ? " (default)" : "" );

        printf( "  --color <model>             How pixel colors become bytes, instead of what the\n" );
        printf( "                              scene says, with settings as for --aa:\n" );

        const CColorModel::SType       *aoModels = CColorModel::GetTypes( nTypes );
        for ( int nIndex = 0; nIndex < nTypes; nIndex++ )
            printf( "                                %-9s %s%s\n", aoModels[ nIndex ].strName, aoModels[ nIndex ].strDescription,
                    ( nIndex == 0 ) ? " (default)" : "" );
        printf( "  --save <file>               Save the scene (with any --aa, --color or --size) as a\n" );
        printf( "                              scene archive, with its textures inside, and exit\n" );
        printf( "  --save-json <file>          Save it as plain JSON, for editing by hand, with the\n" );
        printf( "                              files it uses written beside it, and exit\n" );
        printf( "  --bake                      With --save or --save-json, write each cloth's\n" );
        printf( "                              worked-out shape into the scene, so it loads without\n" );
        printf( "                              being worked out again\n" );
        printf( "  --save-object <object> <file>\n" );
        printf( "                              Save one object (by its \"name\", or its number from 1)\n" );
        printf( "                              with its files as a scene archive, a prefab for an\n" );
        printf( "                              \"include\", and exit\n" );
        printf( "  --save-object-json <object> <file>\n" );
        printf( "                              The same as plain JSON, its files written beside it\n" );
        printf( "  -q, --quiet                 Print only errors\n" );
        printf( "  --stats                     Print the rays cast, by kind, even with --quiet (they are\n" );
        printf( "                              printed anyway without it)\n" );
        printf( "  --stats-json <file>         Also write the rays cast, by kind, as JSON\n" );
        printf( "  -h, --help                  Show this help\n" );
    }

        // A sampler or color model from "name" or "name:key=value,...", the
        // settings as the scene file would give them. NULL, with a message in
        // strError, if the name or a setting is not right.
        // The rays cast, by kind: a table on standard output.
    void PrintRayCounts( const CRayCounts &oCounts, long nPixels, double dSeconds, int nTasks )
    {
        uint64_t nTotal = oCounts.Total();

        printf( "Rays cast, by kind:\n" );
        printf( "  %-12s %16s %8s %12s\n", "kind", "rays", "share", "per pixel" );
        for ( int nKind = 0; nKind < CRayCounts::KINDS; nKind++ )
        {
            uint64_t n = oCounts.anCounts[ nKind ];

            printf( "  %-12s %16llu %7.2f%% %12.2f\n", CRayCounts::Name( nKind ), (unsigned long long)n,
                    nTotal ? 100.0 * (double)n / (double)nTotal : 0.0, nPixels ? (double)n / (double)nPixels : 0.0 );
        }
        printf( "  %-12s %16llu %7.2f%% %12.2f\n", "total", (unsigned long long)nTotal, nTotal ? 100.0 : 0.0,
                nPixels ? (double)nTotal / (double)nPixels : 0.0 );
        if ( dSeconds > 0.0 && nTasks > 0 )
            printf( "  %.0f rays a second; %.0f a second per task (%d tasks)\n", (double)nTotal / dSeconds,
                    (double)nTotal / dSeconds / (double)nTasks, nTasks );
    }

        // The same, as JSON.
    bool WriteRayCounts( const std::string &strFile, const CRayCounts &oCounts, long nPixels, double dSeconds, int nTasks )
    {
        FILE *pFile = fopen( strFile.c_str(), "w" );

        if ( pFile == NULL )
            return false;

        uint64_t nTotal = oCounts.Total();

        fprintf( pFile, "{\n  \"pixels\": %ld,\n  \"seconds\": %.3f,\n  \"tasks\": %d,\n  \"rays\": {\n", nPixels, dSeconds, nTasks );
        for ( int nKind = 0; nKind < CRayCounts::KINDS; nKind++ )
            fprintf( pFile, "    \"%s\": %llu,\n", CRayCounts::Name( nKind ), (unsigned long long)oCounts.anCounts[ nKind ] );
        fprintf( pFile, "    \"total\": %llu\n  },\n", (unsigned long long)nTotal );
        fprintf( pFile, "  \"raysPerPixel\": %.4f,\n", nPixels ? (double)nTotal / (double)nPixels : 0.0 );
        fprintf( pFile, "  \"raysPerSecond\": %.1f,\n", dSeconds > 0.0 ? (double)nTotal / dSeconds : 0.0 );
        fprintf( pFile, "  \"raysPerSecondPerTask\": %.1f\n}\n", ( dSeconds > 0.0 && nTasks > 0 ) ? (double)nTotal / dSeconds / nTasks : 0.0 );
        return fclose( pFile ) == 0;
    }

        // The rays per pixel CRayCountMap recorded, as a PNG heat map
        // (a log scale from the fewest to the most), and a summary.
    bool WriteRayCount( const std::string &strFile, bool bQuiet )
    {
        const std::vector<int> &anCounts = CRayCountMap::GetCounts();
        int                     nWidth = CRayCountMap::GetWidth();
        int                     nHeight = CRayCountMap::GetHeight();
        int                     nLeast = 0, nMost = 0;
        double                  dTotal = 0.0;
        long                    nCounted = 0;

        for ( int nCount : anCounts )
        {
            if ( nCount <= 0 )
                continue;
            if ( nCounted == 0 || nCount < nLeast )
                nLeast = nCount;
            if ( nCount > nMost )
                nMost = nCount;
            dTotal += nCount;
            nCounted++;
        }
        if ( nCounted == 0 )
        {
            fprintf( stderr, "--ray-count: the sampler recorded no ray counts (use --aa adaptive, with threads)\n" );
            CRayCountMap::Disable();
            return false;
        }

            // Dark blue, blue, green, yellow, white.
        static const double aadStops[ 5 ][ 3 ] = { { 0.05, 0.03, 0.25 }, { 0.10, 0.35, 0.80 }, { 0.15, 0.70, 0.35 },
                                                   { 0.95, 0.85, 0.15 }, { 1.0, 1.0, 1.0 } };
        std::vector<BYTE>   anPixels( (size_t)nWidth * (size_t)nHeight * 3, 0 );
        double              dSpan = ( nMost > nLeast ) ? log( (double)nMost / (double)nLeast ) : 1.0;

        for ( size_t nIndex = 0; nIndex < anCounts.size(); nIndex++ )
        {
            int nCount = anCounts[ nIndex ];

            if ( nCount <= 0 )
                continue;

            double  dPlace = ( nMost > nLeast ) ? log( (double)nCount / (double)nLeast ) / dSpan * 4.0 : 0.0;
            int     nStop = (std::min)( 3, (int)dPlace );
            double  dWithin = dPlace - nStop;

            for ( int nChannel = 0; nChannel < 3; nChannel++ )
            {
                double dValue = aadStops[ nStop ][ nChannel ] +
                                ( aadStops[ nStop + 1 ][ nChannel ] - aadStops[ nStop ][ nChannel ] ) * dWithin;

                anPixels[ nIndex * 3 + nChannel ] = (BYTE)(std::min)( 255.0, (std::max)( 0.0, dValue * 255.0 + 0.5 ) );
            }
        }

        bool bWritten = CImageExport::WritePng( strFile, nWidth, nHeight, anPixels ) ? true : false;

        if ( ! bQuiet )
            printf( "Rays per pixel: %d to %d, %.2f on average\n", nLeast, nMost, dTotal / (double)nCounted );
        CRayCountMap::Disable();
        return bWritten;
    }

    template <class T> T *MakeModel( const std::string &strSpec, std::string &strError )
    {
        size_t              nColon = strSpec.find( ':' );
        std::string         strName = strSpec.substr( 0, nColon );
        std::unique_ptr<T>  pModel( T::Create( strName.c_str() ) );

        if ( ! pModel )
        {
            strError = "there is none called \"" + strName + "\"";
            return NULL;
        }
        if ( nColon == std::string::npos )
            return pModel.release();

        IASLib::CObjectNode oSettings;
        std::string         strRest = strSpec.substr( nColon + 1 );

        oSettings.put( "type", strName.c_str() );
        while ( ! strRest.empty() )
        {
            size_t      nComma = strRest.find( ',' );
            std::string strPair = strRest.substr( 0, nComma );
            size_t      nEquals = strPair.find( '=' );

            strRest = ( nComma == std::string::npos ) ? "" : strRest.substr( nComma + 1 );
            if ( nEquals == std::string::npos || nEquals == 0 )
            {
                strError = "settings are given as key=value, not \"" + strPair + "\"";
                return NULL;
            }

            std::string strKey = strPair.substr( 0, nEquals );
            std::string strValue = strPair.substr( nEquals + 1 );
            char       *pEnd = NULL;
            double      dValue = strtod( strValue.c_str(), &pEnd );

            if ( strValue == "true" || strValue == "false" )
                oSettings.put( strKey, strValue == "true" );
            else if ( ! strValue.empty() && *pEnd == '\0' )
            {
                if ( dValue == (double)(long long)dValue && strValue.find_first_of( ".eE" ) == std::string::npos )
                    oSettings.put( strKey, (long long)dValue );
                else
                    oSettings.put( strKey, dValue );
            }
            else
                oSettings.put( strKey, strValue.c_str() );
        }

        RayJson::ClearError();
        if ( ! pModel->FromJson( oSettings ) )
        {
            strError = RayJson::GetError();
            RayJson::ClearError();
            return NULL;
        }
        return pModel.release();
    }

    bool ParseInt( const char *strValue, int &nValue )
    {
        char   *pEnd = NULL;
        long    nParsed;

        if ( strValue == NULL || *strValue == '\0' )
            return false;
        nParsed = strtol( strValue, &pEnd, 10 );
        if ( *pEnd != '\0' || nParsed < 0 || nParsed > 1000000 )
            return false;
        nValue = (int)nParsed;
        return true;
    }

    bool ParseCommands( SOptions &oOptions, int nArgs, char **astrArgs )
    {
        for ( int nCount = 1; nCount < nArgs; nCount++ )
        {
            std::string strArg = astrArgs[ nCount ];
            const char *strNext = ( nCount + 1 < nArgs ) ? astrArgs[ nCount + 1 ] : NULL;

            if ( strArg == "-h" || strArg == "--help" )
                return false;
            else if ( strArg == "-q" || strArg == "--quiet" )
                oOptions.bQuiet = true;
            else if ( strArg == "--stats" )
                oOptions.bStats = true;
            else if ( strArg == "--bake" )
                CCloth::SetSaveBaked( TRUE );
            else if ( strArg == "--spawn" )
                oOptions.bSpawn = true;
            else if ( strArg == "--aa" || strArg == "--antialias" )
            {
                std::string                     strError;
                std::unique_ptr<CPixelSampler>  pSampler( strNext ? MakeModel<CPixelSampler>( strNext, strError ) : NULL );

                if ( ! pSampler )
                {
                    fprintf( stderr, "%s needs a sampler%s%s; see --help\n", strArg.c_str(),
                             strError.empty() ? "" : ": ", strError.c_str() );
                    return false;
                }
                oOptions.strSampler = strNext;
                nCount++;
            }
            else if ( strArg == "--color" )
            {
                std::string                     strError;
                std::unique_ptr<CColorModel>    pModel( strNext ? MakeModel<CColorModel>( strNext, strError ) : NULL );

                if ( ! pModel )
                {
                    fprintf( stderr, "%s needs a color model%s%s; see --help\n", strArg.c_str(),
                             strError.empty() ? "" : ": ", strError.c_str() );
                    return false;
                }
                oOptions.strColorModel = strNext;
                nCount++;
            }
            else if ( strArg == "--listen" )
            {
                oOptions.bListen = true;
                if ( strNext && strNext[ 0 ] != '-' && ParseInt( strNext, oOptions.nPort ) )
                    nCount++;
            }
            else if ( strArg == "--size" )
            {
                int nWidth = 0, nHeight = 0;
                char chExtra;

                if ( strNext == NULL || sscanf( strNext, "%dx%d%c", &nWidth, &nHeight, &chExtra ) != 2 ||
                     nWidth < 1 || nHeight < 1 || nWidth > 65535 || nHeight > 65535 )
                {
                    fprintf( stderr, "--size needs <width>x<height>, such as 640x480\n" );
                    return false;
                }
                oOptions.nWidth = nWidth;
                oOptions.nHeight = nHeight;
                nCount++;
            }
            else if ( strArg == "--tile-limit" || strArg == "--heartbeat" )
            {
                double &nTarget = ( strArg == "--tile-limit" ) ? oOptions.nTileLimit : oOptions.nHeartbeat;
                char   *pEnd = NULL;

                if ( strNext != NULL )
                    nTarget = strtod( strNext, &pEnd );
                if ( strNext == NULL || pEnd == strNext || *pEnd != '\0' || ! ( nTarget >= 0.0 && nTarget <= 1.0e6 ) ||
                     ( strArg == "--heartbeat" && ! ( nTarget > 0.0 ) ) )
                {
                    fprintf( stderr, "%s needs a number of seconds\n", strArg.c_str() );
                    return false;
                }
                nCount++;
            }
            else if ( strArg == "--tasks" || strArg == "--timeout" || strArg == "--tile" || strArg == "--stop-after" ||
                      strArg == "--engine-threads" )
            {
                int &nTarget = ( strArg == "--tasks" ) ? oOptions.nTasks :
                               ( strArg == "--engine-threads" ) ? oOptions.nEngineThreads :
                               ( strArg == "--stop-after" ) ? oOptions.nStopAfter :
                               ( strArg == "--timeout" ) ? oOptions.nTimeout : oOptions.nTile;
                if ( ! ParseInt( strNext, nTarget ) )
                {
                    fprintf( stderr, "%s needs a number\n", strArg.c_str() );
                    return false;
                }
                nCount++;
            }
            else if ( strArg == "--nice" )
            {
                if ( ! RayPriority::ParseNice( strNext, oOptions.nNice ) )
                {
                    fprintf( stderr, "--nice needs a number from 0 to 19\n" );
                    return false;
                }
                nCount++;
            }
            else if ( strArg == "--save-object" || strArg == "--save-object-json" )
            {
                if ( strNext == NULL || nCount + 2 >= nArgs )
                {
                    fprintf( stderr, "%s needs an object and a file\n", strArg.c_str() );
                    return false;
                }
                oOptions.strSaveObject = strNext;
                oOptions.strSaveObjectFile = astrArgs[ nCount + 2 ];
                oOptions.bSaveObjectJson = ( strArg == "--save-object-json" );
                nCount += 2;
            }
            else if ( strArg == "-o" || strArg == "--output" || strArg == "--ppm" || strArg == "--png" ||
                      strArg == "--hdr" || strArg == "--exr" || strArg == "--ray-count" || strArg == "--engine" || strArg == "--save" ||
                      strArg == "--save-json" || strArg == "--stats-json" || strArg == "--checkpoint" )
            {
                if ( strNext == NULL )
                {
                    fprintf( stderr, "%s needs a value\n", strArg.c_str() );
                    return false;
                }
                std::string &strTarget = ( strArg == "--ppm" ) ? oOptions.strPpm :
                                         ( strArg == "--png" ) ? oOptions.strPng :
                                         ( strArg == "--hdr" ) ? oOptions.strHdr :
                                         ( strArg == "--exr" ) ? oOptions.strExr :
                                         ( strArg == "--ray-count" ) ? oOptions.strRayCount :
                                         ( strArg == "--stats-json" ) ? oOptions.strStatsJson :
                                         ( strArg == "--checkpoint" ) ? oOptions.strCheckpoint :
                                         ( strArg == "--save" ) ? oOptions.strSave :
                                         ( strArg == "--save-json" ) ? oOptions.strSaveJson :
                                         ( strArg == "--engine" ) ? oOptions.strEngine : oOptions.strOutput;
                strTarget = strNext;
                nCount++;
            }
            else if ( strArg.size() > 2 && strArg[ 0 ] == '-' && ( strArg[ 1 ] == 'n' || strArg[ 1 ] == 'N' ) )
            {
                    // The original -Nxxx form.
                if ( ! ParseInt( strArg.c_str() + 2, oOptions.nTasks ) )
                {
                    fprintf( stderr, "Bad task count: %s\n", strArg.c_str() );
                    return false;
                }
            }
            else if ( strArg[ 0 ] == '-' )
            {
                fprintf( stderr, "Unknown option: %s\n", strArg.c_str() );
                return false;
            }
            else
                oOptions.strScene = strArg;
        }

        if ( oOptions.bSpawn && ! oOptions.bListen )
            oOptions.bListen = true;
        if ( oOptions.bListen && ! oOptions.strRayCount.empty() )
        {
            fprintf( stderr, "--ray-count works with threads only: networked engines don't send ray counts\n" );
            return false;
        }

        return ! oOptions.strScene.empty();
    }

        // The rayengine next to this program, unless one was named.
    std::string EnginePath( const SOptions &oOptions, const char *strArgv0 )
    {
        if ( ! oOptions.strEngine.empty() )
            return oOptions.strEngine;

        std::string strSelf = strArgv0 ? strArgv0 : "";
        size_t      nSlash = strSelf.find_last_of( "/\\" );
        std::string strDir = ( nSlash == std::string::npos ) ? std::string() : strSelf.substr( 0, nSlash + 1 );

#if defined( _WIN32 )
        return strDir + "rayengine.exe";
#else
        return strDir.empty() ? std::string( "rayengine" ) : strDir + "rayengine";
#endif
    }

        // Local rayengine processes started by --spawn. They are started
        // directly (posix_spawn or CreateProcess), not through system():
        // macOS runs system() calls one at a time, so only one engine ran.
    class CEngineProcesses
    {
        protected:
#if defined( _WIN32 )
            std::vector<HANDLE> m_aProcesses;
#else
            std::vector<pid_t>  m_aProcesses;
#endif

        public:
            ~CEngineProcesses( void ) { WaitAll(); }

                /// Starts engines for nTasks tasks, nThreads each (the last
                /// one the rest).
            bool Start( const std::string &strEngine, int nPort, int nTasks, int nThreads, int nNice )
            {
                char achPort[ 16 ];
                char achNice[ 16 ];

                snprintf( achPort, sizeof( achPort ), "%d", nPort );
                snprintf( achNice, sizeof( achNice ), "%d", nNice );
                if ( nThreads < 1 )
                    nThreads = 1;

                for ( int nStarted = 0; nStarted < nTasks; nStarted += nThreads )
                {
                    char achThreads[ 24 ];

                    snprintf( achThreads, sizeof( achThreads ), "-N%d", ( nTasks - nStarted < nThreads ) ? nTasks - nStarted : nThreads );
#if defined( _WIN32 )
                    std::string         strCommand = "\"" + strEngine + "\" 127.0.0.1 " + achPort + " " + achThreads + " --retry 30 --nice " + achNice;
                    STARTUPINFOA        stStartup;
                    PROCESS_INFORMATION stProcess;

                    memset( &stStartup, 0, sizeof( stStartup ) );
                    stStartup.cb = sizeof( stStartup );
                    memset( &stProcess, 0, sizeof( stProcess ) );

                    std::vector<char> achCommand( strCommand.begin(), strCommand.end() );
                    achCommand.push_back( '\0' );

                    if ( ! CreateProcessA( NULL, achCommand.data(), NULL, NULL, FALSE, 0, NULL, NULL,
                                           &stStartup, &stProcess ) )
                    {
                        fprintf( stderr, "Couldn't start %s (error %lu)\n", strEngine.c_str(), (unsigned long)GetLastError() );
                        return false;
                    }
                    CloseHandle( stProcess.hThread );
                    m_aProcesses.push_back( stProcess.hProcess );
#else
                    std::string strHost = "127.0.0.1";
                    std::string strRetry = "--retry";
                    std::string strSeconds = "30";
                    std::string strNice = "--nice";
                    char       *astrArgs[] = { const_cast<char *>( strEngine.c_str() ), &strHost[ 0 ], achPort, achThreads,
                                               &strRetry[ 0 ], &strSeconds[ 0 ], &strNice[ 0 ], achNice, NULL };
                    pid_t       nPid;
                    int         nError;

                        // posix_spawnp searches PATH when the name has no '/'.
                    nError = posix_spawnp( &nPid, strEngine.c_str(), NULL, NULL, astrArgs, environ );
                    if ( nError != 0 )
                    {
                        fprintf( stderr, "Couldn't start %s: %s\n", strEngine.c_str(), strerror( nError ) );
                        return false;
                    }
                    m_aProcesses.push_back( nPid );
#endif
                }
                return true;
            }

                /// Waits for every engine to exit.
            void WaitAll( void )
            {
#if defined( _WIN32 )
                for ( HANDLE hProcess : m_aProcesses )
                {
                    WaitForSingleObject( hProcess, INFINITE );
                    CloseHandle( hProcess );
                }
#else
                for ( pid_t nPid : m_aProcesses )
                {
                    int nStatus;
                    while ( waitpid( nPid, &nStatus, 0 ) < 0 && errno == EINTR )
                        ;
                }
#endif
                m_aProcesses.clear();
            }
    };

    bool WritePpm( const std::string &strRaw, const std::string &strPpm )
    {
        FILE           *pIn = fopen( strRaw.c_str(), "rb" );
        FILE           *pOut = NULL;
        unsigned char   achHeader[ 4 ];
        bool            bOk = false;

        if ( pIn == NULL )
            return false;

        if ( fread( achHeader, 1, 4, pIn ) == 4 )
        {
            int nWidth = achHeader[ 0 ] * 256 + achHeader[ 1 ];
            int nHeight = achHeader[ 2 ] * 256 + achHeader[ 3 ];
            std::vector<unsigned char> aPixels( (size_t)nWidth * (size_t)nHeight * 3 );

            if ( fread( aPixels.data(), 1, aPixels.size(), pIn ) == aPixels.size() )
            {
                pOut = fopen( strPpm.c_str(), "wb" );
                if ( pOut )
                {
                    fprintf( pOut, "P6\n%d %d\n255\n", nWidth, nHeight );
                    bOk = fwrite( aPixels.data(), 1, aPixels.size(), pOut ) == aPixels.size();
                    bOk = ( fclose( pOut ) == 0 ) && bOk;
                }
            }
        }
        fclose( pIn );
        return bOk;
    }
}

int main( int argc, char **argv )
{
    SOptions        oOptions;
    CScene          oScene;

    if ( ! ParseCommands( oOptions, argc, argv ) )
    {
        ShowUsage();
        return 1;
    }

        // Before any thread starts (or engine is spawned), so every one runs at it.
    if ( ! RayPriority::SetNice( oOptions.nNice ) )
        fprintf( stderr, "Couldn't lower the priority to %d\n", oOptions.nNice );

    if ( oOptions.nTasks <= 0 )
    {
        oOptions.nTasks = (int)std::thread::hardware_concurrency();
        if ( oOptions.nTasks <= 0 )
            oOptions.nTasks = 1;
    }

        // Load the scene.
    DWORD nLoaded = oScene.Load( oOptions.strScene.c_str() );
    if ( nLoaded != 0 )
    {
        fprintf( stderr, "Can't read %s: %s\n", oOptions.strScene.c_str(), oScene.GetLoadError() );
        return 1;
    }

    if ( ! oOptions.bQuiet )
        printf( "Scene loaded from %s\n", oOptions.strScene.c_str() );

    if ( ! oOptions.strSampler.empty() )
    {
        std::string strError;
        oScene.GetCamera().SetSampler( MakeModel<CPixelSampler>( oOptions.strSampler, strError ) );
    }
    if ( ! oOptions.strColorModel.empty() )
    {
        std::string strError;
        oScene.GetCamera().SetColorModel( MakeModel<CColorModel>( oOptions.strColorModel, strError ) );
    }

    if ( oOptions.nWidth > 0 )
    {
        oScene.GetSettings().SetImageWidth( oOptions.nWidth );
        oScene.GetSettings().SetImageHeight( oOptions.nHeight );
    }

    if ( ! oOptions.strSaveObject.empty() )
    {
        int nObject = oScene.FindObject( oOptions.strSaveObject );

        if ( nObject < 0 )
        {
            fprintf( stderr, "The scene has no object \"%s\" (give its \"name\" or its number from 1)\n", oOptions.strSaveObject.c_str() );
            return 1;
        }
        if ( oScene.SaveObject( nObject, oOptions.strSaveObjectFile.c_str(), oOptions.bSaveObjectJson ? TRUE : FALSE ) != 0 )
        {
            fprintf( stderr, "Couldn't write %s: %s\n", oOptions.strSaveObjectFile.c_str(), oScene.GetLoadError() );
            return 1;
        }
        if ( ! oOptions.bQuiet )
            printf( "Object %d saved to %s\n", nObject + 1, oOptions.strSaveObjectFile.c_str() );
        if ( oOptions.strSave.empty() && oOptions.strSaveJson.empty() )
            return 0;
    }
    if ( ! oOptions.strSave.empty() || ! oOptions.strSaveJson.empty() )
    {
        if ( ! oOptions.strSave.empty() )
        {
            if ( oScene.Save( oOptions.strSave.c_str() ) != 0 )
            {
                fprintf( stderr, "Couldn't write %s: %s\n", oOptions.strSave.c_str(), oScene.GetLoadError() );
                return 1;
            }
            if ( ! oOptions.bQuiet )
                printf( "Scene saved to %s\n", oOptions.strSave.c_str() );
        }
        if ( ! oOptions.strSaveJson.empty() )
        {
            if ( oScene.SaveJson( oOptions.strSaveJson.c_str() ) != 0 )
            {
                fprintf( stderr, "Couldn't write %s: %s\n", oOptions.strSaveJson.c_str(), oScene.GetLoadError() );
                return 1;
            }
            if ( ! oOptions.bQuiet )
                printf( "Scene saved as JSON to %s\n", oOptions.strSaveJson.c_str() );
        }
        return 0;
    }

    CSettings      &oSettings = oScene.GetSettings();
    std::string     strImage = oOptions.strOutput.empty() ? std::string( oSettings.GetImageFileName() ) : oOptions.strOutput;

    if ( strImage.empty() )
        strImage = "ray.out";

        // Set up the tasks.
    std::unique_ptr<CTaskMaster>    pMaster;
    CEngineProcesses                oEngines;

    if ( oOptions.bListen )
    {
        CSocketTaskMaster *pSockets = new CSocketTaskMaster( oOptions.nPort, oOptions.nTimeout );

        pMaster.reset( pSockets );
        if ( oOptions.nHeartbeat > 0.0 )
            pSockets->SetHeartbeat( (int)( oOptions.nHeartbeat * 1000.0 + 0.5 ) );
        if ( oOptions.nTileLimit >= 0.0 )
            pSockets->SetTileLimit( (int)( oOptions.nTileLimit * 1000.0 + 0.5 ) );
        if ( ! pSockets->Listen() )
        {
            fprintf( stderr, "Couldn't listen on port %d: %s\n", pSockets->GetPort(), pSockets->GetLastError() );
            return 1;
        }

        if ( oOptions.bSpawn && ! oEngines.Start( EnginePath( oOptions, argv[ 0 ] ), pSockets->GetPort(), oOptions.nTasks,
                                                 oOptions.nEngineThreads, oOptions.nNice ) )
        {
            pMaster.reset();
            oEngines.WaitAll();
            return 1;
        }
        else if ( ! oOptions.bQuiet )
            printf( "Waiting for rayengines with %d task(s) on port %d\n", oOptions.nTasks, pSockets->GetPort() );

        if ( ! pSockets->SpawnTasks( oOptions.nTasks ) )
        {
            fprintf( stderr, "Couldn't start the tasks: %s\n", pSockets->GetLastError() );
            pMaster.reset();
            oEngines.WaitAll();
            return 1;
        }
    }
    else
    {
        pMaster.reset( new CThreadTaskMaster );
        pMaster->SpawnTasks( oOptions.nTasks );
    }

    if ( oOptions.nTile > 0 )
        pMaster->SetTileSize( oOptions.nTile );
    pMaster->SetCheckpoint( oOptions.strCheckpoint );
    pMaster->SetStopAfter( oOptions.nStopAfter );

        // Trace.
    BOOL bTraced;
    bool bHdrFailed = false;
    auto tStart = std::chrono::steady_clock::now();
    {
        CImageFile oImage( strImage.c_str(), oSettings.GetImageWidth(), oSettings.GetImageHeight(), FALSE );

        if ( ! oImage.IsOpen() )
        {
            fprintf( stderr, "Couldn't create the image file %s\n", strImage.c_str() );
            pMaster.reset();
            oEngines.WaitAll();
            return 1;
        }

        if ( ! oOptions.bQuiet && oScene.GetCamera().GetLens() )
            printf( "Lens: %s\n", oScene.GetCamera().GetLens()->Describe().c_str() );
        if ( ! oOptions.bQuiet && oScene.GetCamera().GetFilters().IsOn() )
            printf( "Filters:\n%s", oScene.GetCamera().GetFilters().Describe().c_str() );
        if ( ! oOptions.bQuiet )
            printf( "Tracing %dx%d with %d task(s), sampling %s, color model %s, into %s\n",
                    oSettings.GetImageWidth(), oSettings.GetImageHeight(), pMaster->GetTaskCount(),
                    oScene.GetCamera().GetSampler().GetName(), oScene.GetCamera().GetColorModel().GetName(),
                    strImage.c_str() );

        if ( ! oOptions.strHdr.empty() || ! oOptions.strExr.empty() )
            oImage.KeepLinear();
        if ( ! oOptions.strExr.empty() )
        {
                // The tasks gather the passes too.
            oSettings.SetPasses( TRUE );
            oImage.KeepPasses();
        }
        if ( ! oOptions.strRayCount.empty() )
            CRayCountMap::Enable( oSettings.GetImageWidth(), oSettings.GetImageHeight() );

        bTraced = pMaster->TraceScene( oScene, oImage );
        if ( ! oOptions.bQuiet && pMaster->GetTilesTimedOut() > 0 )
            printf( "%d tile(s) took too long and were traced by another engine\n", pMaster->GetTilesTimedOut() );
        if ( ! oOptions.bQuiet && pMaster->GetResumedPixels() > 0 )
            printf( "Picked up %lld pixels from the checkpoint %s\n", pMaster->GetResumedPixels(), oOptions.strCheckpoint.c_str() );

        if ( bTraced && ! oOptions.strHdr.empty() &&
             ! CImageExport::WriteHdr( oOptions.strHdr, (int)oImage.GetWidth(), (int)oImage.GetHeight(), oImage.GetLinear() ) )
        {
            fprintf( stderr, "Couldn't write %s\n", oOptions.strHdr.c_str() );
            bHdrFailed = true;
        }
        if ( bTraced && ! oOptions.strExr.empty() &&
             ! CImageExport::WriteExr( oOptions.strExr, (int)oImage.GetWidth(), (int)oImage.GetHeight(), oImage.GetLinear(),
                                       oImage.GetPasses() ) )
        {
            fprintf( stderr, "Couldn't write %s\n", oOptions.strExr.c_str() );
            bHdrFailed = true;
        }
    }
    auto tEnd = std::chrono::steady_clock::now();

    long long   nRays = pMaster->GetRaysTraced();
    CRayCounts  oCounts = pMaster->GetRayCounts();
    int         nTaskCount = pMaster->GetTaskCount();
    std::string strError = pMaster->GetLastError();

    pMaster->EndTasks();
    pMaster.reset();
    oEngines.WaitAll();

    if ( ! bTraced )
    {
        fprintf( stderr, "The trace did not finish%s%s\n", strError.empty() ? "" : ": ", strError.c_str() );
        return 1;
    }

    if ( ! oOptions.strPpm.empty() && ! WritePpm( strImage, oOptions.strPpm ) )
    {
        fprintf( stderr, "Couldn't write %s\n", oOptions.strPpm.c_str() );
        return 1;
    }

    if ( ! oOptions.strPng.empty() )
    {
        int                 nWidth, nHeight;
        std::vector<BYTE>   anPixels;

        if ( ! CImageExport::ReadRaw( strImage, nWidth, nHeight, anPixels ) ||
             ! CImageExport::WritePng( oOptions.strPng, nWidth, nHeight, anPixels ) )
        {
            fprintf( stderr, "Couldn't write %s\n", oOptions.strPng.c_str() );
            return 1;
        }
    }
    if ( ! oOptions.strRayCount.empty() && ! WriteRayCount( oOptions.strRayCount, oOptions.bQuiet ) )
    {
        fprintf( stderr, "Couldn't write %s\n", oOptions.strRayCount.c_str() );
        return 1;
    }
    if ( bHdrFailed )
        return 1;
        // Every image is written: the checkpoint has done its job.
    if ( ! oOptions.strCheckpoint.empty() )
        remove( oOptions.strCheckpoint.c_str() );

    double  dSeconds = std::chrono::duration<double>( tEnd - tStart ).count();
    long    nPixels = (long)oSettings.GetImageHeight() * (long)oSettings.GetImageWidth();

    if ( ! oOptions.bQuiet )
    {
        printf( "Total Pixels Traced: %ld\n", nPixels );
        printf( "Rays Traced: %lld (%.2f per pixel)\n", nRays, nPixels ? (double)nRays / (double)nPixels : 0.0 );
        printf( "Time to trace: %.2f seconds\n", dSeconds );
        if ( dSeconds > 0.0 )
            printf( "Pixels per Second: %.0f\n", (double)nPixels / dSeconds );
    }
    if ( ! oOptions.bQuiet || oOptions.bStats )
        PrintRayCounts( oCounts, nPixels, dSeconds, nTaskCount );
    if ( ! oOptions.strStatsJson.empty() && ! WriteRayCounts( oOptions.strStatsJson, oCounts, nPixels, dSeconds, nTaskCount ) )
    {
        fprintf( stderr, "Couldn't write %s\n", oOptions.strStatsJson.c_str() );
        return 1;
    }

    return 0;
}
