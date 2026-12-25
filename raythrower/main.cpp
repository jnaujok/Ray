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
#include "RenderBackend.h"
#include "Denoise.h"
#include "Farm.h"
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

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "SimdLevel.h"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <memory>
#include <string>
#include <thread>
#include <tuple>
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
        std::string strProgressive;     // --progressive: trace coarse to fine, a preview PNG after each pass
        int         nStopAfter = 0;     // --stop-after: stop after this many tiles (testing)
        double      nTileLimit = -1;    // --tile-limit, seconds; -1: the default
        double      nHeartbeat = -1;    // --heartbeat, seconds; -1: the default
        std::string strEngine;
        std::string strSampler;         // Empty: what the scene says.
        int         nDenoiseMethod = -1;    // --denoise: CDenoise::EMethod, -2 off; -1: what the scene says
        double      nDenoiseStrength = -1.0;    // --denoise's strength; -1: the scene's, else 1
        std::string strColorModel;      // Empty: what the scene says.
        std::string strFilm;            // --film: changes to the film's settings
        std::string strIntegrator;      // Empty: what the scene says.
        std::string strSave;
        std::string strSaveJson;
        std::string strSaveObject;          // --save-object: which object
        std::string strSaveObjectFile;
        bool        bSaveObjectJson = false;
        int         nTasks = 0;
        bool        bTasksGiven = false;    // -N, rather than one a CPU
        std::string strEngines;             // --engines: a file of standing engines' addresses
        int         nPriority = 0;          // --priority; 0: the default
        std::string strFarmKey;             // --farm-key: its file; empty: this user's or machine's
        bool        bFarm = false;          // --farm: with the standing engines found on the network
        bool        bFarmList = false;      // --farm-list: only show them
        std::string strFarm;                // --farm's or --farm-list's name; empty: the default, or all of them
        int         nDevice = -1;           // --device (RayDevice::EDevice); -1: what the scene says
        int         nEngineThreads = 1;     // --engine-threads: each spawned engine's tasks
        int         nNice = RayPriority::DEFAULT_NICE;  // --nice
        int         nPort = RAY_WIRE_DEFAULT_PORT;
        int         nTimeout = 60;
        int         nTile = 0;          // 0: the default tile size
        int         nGpuTile = 0;       // --gpu-tile: the GPU's tiles beside CPU threads; 0: the default
        int         nWidth = 0;         // 0: the scene's size
        int         nHeight = 0;
        bool        bListen = false;
        bool        bSpawn = false;
        bool        bQuiet = false;
        bool        bFast = false;      // --fast: fewer rays a pixel and a denoiser, for speed (1.5.0)
        bool        bWarmUp = false;    // --warm-up: only compile the GPU's program
        bool        bStats = false;     // --stats: the ray counts even when quiet
        bool        bFrame = false;     // --frame: one frame of the animation
        FLT         nFrame = 0.0;
        bool        bFrames = false;    // --frames: a range of them
        FLT         nFirstFrame = 0.0;
        FLT         nLastFrame = 0.0;
        bool        bSkipDone = false;  // --skip-done: leave out frames already written
        int         nStatus = 0;        // --status: seconds between status lines (0: none)

        bool        Networked( void ) const { return bListen || Standing(); }
        bool        Standing( void ) const { return bFarm || ! strEngines.empty(); }
    };

    void ShowUsage( void )
    {
        printf( "Distributed Ray Tracer - Ray Thrower\n\n" );
        printf( "Usage: raythrower <FileToTrace> [options]\n" );
        printf( "       raythrower --farm-list [name]\n\n" );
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
        printf( "  --progressive <file>        Trace coarse to fine, as a window watching the render\n" );
        printf( "                              would: a pixel in every 16x16 block (drawn as the\n" );
        printf( "                              block), then 8x8, 4x4, 2x2 and every pixel, rewriting\n" );
        printf( "                              this PNG after each pass. The image is the same, byte\n" );
        printf( "                              for byte, as a top-down render's\n" );
        printf( "  --stop-after <tiles>        Stop the trace after this many tiles, as if it crashed\n" );
        printf( "                              (to test --checkpoint)\n" );
        printf( "  --listen [port]             Trace with rayengine processes that connect on\n" );
        printf( "                              this port (default %d; 0 for any free port)\n", RAY_WIRE_DEFAULT_PORT );
        printf( "                              instead of threads\n" );
        printf( "  --spawn                     With --listen, start the rayengines on this machine:\n" );
        printf( "                              enough for -N tasks, --engine-threads each\n" );
        printf( "  --engines <file>            Trace with the standing engines (rayengine --serve) at the\n" );
        printf( "                              addresses in this file, one host or host:port a line (#\n" );
        printf( "                              starts a comment). Starts with those that answer first;\n" );
        printf( "                              the rest join as they answer or come free. With -N, waits\n" );
        printf( "                              for that many tasks before it starts\n" );
        printf( "  --farm [name]               Trace with every standing engine found on the local\n" );
        printf( "                              network that belongs to this farm (default \"%s\"),\n", RAY_FARM_DEFAULT );
        printf( "                              and at the addresses in RAY_ENGINES (as in --engines,\n" );
        printf( "                              with spaces or commas between them). Looks for a second,\n" );
        printf( "                              starts with those there are, and goes on looking\n" );
        printf( "  --priority <1-%d>           With --farm or --engines, this render's share of each\n", RAY_FARM_MOST_PRIORITY );
        printf( "                              engine that has others too: one of %d gets twice the\n", RAY_FARM_MOST_PRIORITY );
        printf( "                              threads of one of %d (default %d)\n", RAY_FARM_MOST_PRIORITY / 2, RAY_FARM_PRIORITY );
        printf( "  --farm-key <file>           With --farm or --engines, the key those engines ask for\n" );
        printf( "                              (default: the file %s names, else\n", RAY_FARM_KEY_SETTING );
        printf( "                              %s, else\n", CFarmKey::UserFile().c_str() );
        printf( "                              %s;\n", CFarmKey::MachineFile().c_str() );
        printf( "                              rayengine --make-key makes one)\n" );
        printf( "  --farm-list [name]          List the standing engines on the local network, of this\n" );
        printf( "                              farm or of all, and end\n" );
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
        printf( "  --simd <level>              SIMD lanes for the lane kernels: off, sse2, avx2, avx512 or\n" );
        printf( "                              auto (default: the widest this CPU runs, up to avx2;\n" );
        printf( "                              RAY_SIMD too).\n" );
        printf( "                              Every level makes the same image, byte for byte\n" );
        printf( "  --device <device>           Where to trace: cpu, cuda (the GPU, in a build with\n" );
        printf( "                              -DRAY_CUDA=ON), hybrid (the GPU as one task beside\n" );
        printf( "                              CPU threads; tiles showing a patch surface go to the\n" );
        printf( "                              CPU first) or auto (the GPU when it can render the\n" );
        printf( "                              scene, else the CPU); default: the scene's \"device\", cpu\n" );
        printf( "  --warm-up                   Compile the GPU's program for the scene and end, tracing\n" );
        printf( "                              nothing, so the first render on the GPU needn't wait for it\n" );
        printf( "  --gpu-tile <pixels>         Size of the GPU's tiles with --device hybrid (default 128)\n" );
        printf( "  --denoise <method>[:<s>]    Denoise the image: wavelet (Ray's own), oidn (Open Image\n" );
        printf( "                              Denoise), optix (NVIDIA's, on the GPU, in a build with\n" );
        printf( "                              -DRAY_CUDA=ON) or off; s, the strength from 0 to 1 (default:\n" );
        printf( "                              the scene's, else 1). A method this build or machine hasn't\n" );
        printf( "                              falls back to oidn, then wavelet\n" );
        printf( "  --fast                      Trade an exact image for speed: about a quarter of the\n" );
        printf( "                              scene's rays a pixel (a stratified grid of half the side,\n" );
        printf( "                              an adaptive sampler's fewest and most quartered;\n" );
        printf( "                              four lights picked a point where the scene has more), and\n" );
        printf( "                              the image then denoised (as --denoise optix). --aa and\n" );
        printf( "                              --denoise, and a scene's own denoiser and light picks, are\n" );
        printf( "                              kept as given. Without it images are exactly as before\n" );
        printf( "  --aa <sampler>              How each pixel is sampled (anti-aliasing), instead\n" );
        printf( "                              of what the scene says. Settings follow a colon:\n" );
        printf( "                              --aa random:samples=9,seed=2\n" );

        int                             nTypes;
        const CPixelSampler::SType     *aoTypes = CPixelSampler::GetTypes( nTypes );
        for ( int nIndex = 0; nIndex < nTypes; nIndex++ )
            printf( "                                %-9s %s%s\n", aoTypes[ nIndex ].strName, aoTypes[ nIndex ].strDescription,
                    ( nIndex == 0 ) ? " (default)" : "" );

        printf( "  --integrator <method>       How light is gathered, instead of what the scene says:\n" );
        printf( "                                whitted   Ray's own: reflections and refraction followed, matte\n" );
        printf( "                                          surfaces lit by the lights and the scene's indirect gathering\n" );
        printf( "                                path      one random path a sample through every kind of surface, for\n" );
        printf( "                                          reference renders (settings: bounces, default 8; roulette, default 3)\n" );
        printf( "                              Use many samples a pixel with path, e.g. --aa stratified:grid=16\n" );
        printf( "  --color <model>             How pixel colors become bytes, instead of what the\n" );
        printf( "                              scene says, with settings as for --aa:\n" );

        const CColorModel::SType       *aoModels = CColorModel::GetTypes( nTypes );
        for ( int nIndex = 0; nIndex < nTypes; nIndex++ )
            printf( "                                %-9s %s%s\n", aoModels[ nIndex ].strName, aoModels[ nIndex ].strDescription,
                    ( nIndex == 0 ) ? " (default)" : "" );
        printf( "  --film <settings>           Change the scene's film (or --color film's) settings,\n" );
        printf( "                              as key=value pairs, such as a color print's layers:\n" );
        printf( "                              cyan, magenta, yellow and key (0 to 4, 1 the stock's own),\n" );
        printf( "                              e.g. --film cyan=1.2,key=0\n" );
        printf( "  --save <file>               Save the scene (with any --aa, --color, --film or --size) as a\n" );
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
        printf( "  --frame <n>                 Render frame n of the scene's animation (its keyframed\n" );
        printf( "                              camera and animated objects), into the files named\n" );
        printf( "  --frames <first>-<last>     Render these frames of the animation, each into files\n" );
        printf( "                              numbered by frame: a run of # in a name is replaced by\n" );
        printf( "                              the frame (ray_####.png), else _0001 goes before the\n" );
        printf( "                              extension. A scene with an \"animation\" renders its\n" );
        printf( "                              range so unless --frame or --frames is given (a range\n" );
        printf( "                              of one frame into the names given). Engines\n" );
        printf( "                              read the scene once and step it from frame to frame\n" );
        printf( "  --skip-done                 With frames, leave out those whose files are all there\n" );
        printf( "                              already (to pick up an animation that was stopped)\n" );
        printf( "  --status <seconds>          Print how far the trace is, and each engine's tiles and\n" );
        printf( "                              rays a second, this often while tracing\n" );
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

        // Each engine's speed: a table on standard output (bShort: a
        // line each, for the status).
    void PrintEngineStats( const std::vector<CTaskMaster::SEngineStats> &aoEngines, bool bShort )
    {
        if ( aoEngines.empty() )
            return;
        if ( ! bShort )
        {
            printf( "Engines:\n" );
            printf( "  %-32s %7s %8s %10s %14s %16s %6s\n", "engine", "tasks", "tiles", "tiles/s", "rays/s", "rays/s per task", "busy" );
        }
        for ( const CTaskMaster::SEngineStats &oEngine : aoEngines )
        {
            double      dRays = oEngine.RaysPerSecond();
            std::string strTasks = std::to_string( oEngine.nTasks );

                // Beside other renders it has only some of the engine's.
            if ( oEngine.bLive && oEngine.nShare < oEngine.nTasks )
                strTasks = std::to_string( oEngine.nShare ) + "/" + strTasks;

            printf( "  %-32.32s %7s %8lld %10.2f %14.0f %16.0f %5.1f%%%s\n", oEngine.strName.c_str(), strTasks.c_str(), oEngine.nTiles,
                    oEngine.TilesPerSecond(), dRays, ( oEngine.nTasks > 0 ) ? dRays / (double)oEngine.nTasks : 0.0,
                    100.0 * oEngine.Busy(), oEngine.bLive ? "" : " (gone)" );
        }
    }

        // The ray counts, and each engine's speed, as JSON.
    bool WriteRayCounts( const std::string &strFile, const CRayCounts &oCounts, long nPixels, double dSeconds, int nTasks,
                         const std::vector<CTaskMaster::SEngineStats> &aoEngines )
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
        fprintf( pFile, "  \"raysPerSecondPerTask\": %.1f,\n", ( dSeconds > 0.0 && nTasks > 0 ) ? (double)nTotal / dSeconds / nTasks : 0.0 );
        fprintf( pFile, "  \"engines\": [" );
        for ( size_t nEngine = 0; nEngine < aoEngines.size(); nEngine++ )
        {
            const CTaskMaster::SEngineStats &oEngine = aoEngines[ nEngine ];
            std::string                      strName;

            for ( char chName : oEngine.strName )
            {
                if ( chName == '"' || chName == '\\' )
                    strName += '\\';
                strName += chName;
            }
            fprintf( pFile, "%s\n    { \"name\": \"%s\", \"tasks\": %d, \"share\": %d, \"tiles\": %lld, \"pixels\": %lld, \"rays\": %llu, "
                     "\"activeSeconds\": %.3f, \"tilesPerSecond\": %.3f, \"raysPerSecond\": %.1f, \"busy\": %.4f }",
                     nEngine ? "," : "", strName.c_str(), oEngine.nTasks, oEngine.nShare, oEngine.nTiles, oEngine.nPixels, oEngine.nRays,
                     oEngine.dActiveSeconds, oEngine.TilesPerSecond(), oEngine.RaysPerSecond(), oEngine.Busy() );
        }
        fprintf( pFile, "%s]\n}\n", aoEngines.empty() ? "" : "\n  " );
        return fclose( pFile ) == 0;
    }

        // strName for frame nFrame: a run of # replaced by the frame, padded
        // to its length, else _0001 before the extension. Unchanged when
        // frames aren't numbered, or the name is empty.
    std::string FrameName( const std::string &strName, FLT nFrame, bool bNumbered )
    {
        if ( ! bNumbered || strName.empty() )
            return strName;

        size_t      nHash = strName.find( '#' );
        size_t      nRun = 4;
        char        achFrame[ 64 ];
        double      dFrame = (double)nFrame;
        std::string strFrame;

        if ( nHash != std::string::npos )
        {
            nRun = 0;
            while ( nHash + nRun < strName.size() && strName[ nHash + nRun ] == '#' )
                nRun++;
        }
        if ( dFrame == floor( dFrame ) && fabs( dFrame ) < 1.0e15 )
            snprintf( achFrame, sizeof( achFrame ), "%0*lld", (int)nRun + ( dFrame < 0.0 ? 1 : 0 ), (long long)dFrame );
        else
        {
                // A part frame: its whole part padded, then up to three places.
            snprintf( achFrame, sizeof( achFrame ), "%0*.3f", (int)nRun + 4 + ( dFrame < 0.0 ? 1 : 0 ), dFrame );
            strFrame = achFrame;
            while ( ! strFrame.empty() && strFrame.back() == '0' )
                strFrame.pop_back();
            snprintf( achFrame, sizeof( achFrame ), "%s", strFrame.c_str() );
        }
        strFrame = achFrame;
        if ( nHash != std::string::npos )
            return strName.substr( 0, nHash ) + strFrame + strName.substr( nHash + nRun );

        size_t nSlash = strName.find_last_of( "/\\" );
        size_t nDot = strName.find_last_of( '.' );

        if ( nDot == std::string::npos || ( nSlash != std::string::npos && nDot < nSlash ) )
            return strName + "_" + strFrame;
        return strName.substr( 0, nDot ) + "_" + strFrame + strName.substr( nDot );
    }

    bool Exists( const std::string &strFile )
    {
        FILE *pFile = fopen( strFile.c_str(), "rb" );

        if ( pFile == NULL )
            return false;
        fclose( pFile );
        return true;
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

        // Sets oSettings' integrator from "path:bounces=12,roulette=4" or
        // "whitted"; FALSE, with why, if it is bad.
    bool ApplyIntegrator( const std::string &strSpec, CSettings &oSettings, std::string &strError )
    {
        size_t              nColon = strSpec.find( ':' );
        IASLib::CObjectNode oNode;
        std::string         strRest = ( nColon == std::string::npos ) ? "" : strSpec.substr( nColon + 1 );

        oNode.put( "method", strSpec.substr( 0, nColon ).c_str() );
        while ( ! strRest.empty() )
        {
            size_t      nComma = strRest.find( ',' );
            std::string strPair = strRest.substr( 0, nComma );
            size_t      nEquals = strPair.find( '=' );
            char       *pEnd = NULL;

            strRest = ( nComma == std::string::npos ) ? "" : strRest.substr( nComma + 1 );
            if ( nEquals == std::string::npos || nEquals == 0 )
            {
                strError = "settings are given as key=value, not \"" + strPair + "\"";
                return false;
            }

            std::string strValue = strPair.substr( nEquals + 1 );
            long        nValue = strtol( strValue.c_str(), &pEnd, 10 );

            if ( strValue.empty() || *pEnd != '\0' )
            {
                strError = "\"" + strPair + "\" needs a whole number";
                return false;
            }
            oNode.put( strPair.substr( 0, nEquals ), (int)nValue );
        }
        if ( ! oSettings.IntegratorFromJson( oNode ) )
        {
            strError = RayJson::GetError();
            RayJson::ClearError();
            return false;
        }
        return true;
    }

        // Puts "key=value,key=value" into oSettings: true and false as
        // booleans, numbers as numbers, the rest as text; FALSE, with why,
        // if a pair is bad.
    bool ParseSettings( std::string strRest, IASLib::CObjectNode &oSettings, std::string &strError )
    {
        while ( ! strRest.empty() )
        {
            size_t      nComma = strRest.find( ',' );
            std::string strPair = strRest.substr( 0, nComma );
            size_t      nEquals = strPair.find( '=' );

            strRest = ( nComma == std::string::npos ) ? "" : strRest.substr( nComma + 1 );
            if ( nEquals == std::string::npos || nEquals == 0 )
            {
                strError = "settings are given as key=value, not \"" + strPair + "\"";
                return false;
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
        return true;
    }

        // Changes the film settings of a camera's color model (--film):
        // FALSE, with why, if it isn't film or a setting is bad.
    bool ApplyFilm( const std::string &strSpec, CCamera &oCamera, std::string &strError )
    {
        const CColorModel  &oModel = oCamera.GetColorModel();

        if ( strcmp( oModel.GetName(), "film" ) != 0 )
        {
            strError = "the camera doesn't use film (give the scene a film colorModel, or --color film:stock=...)";
            return false;
        }

        IASLib::CObjectNode             oSettings;
        std::unique_ptr<CColorModel>    pModel( oModel.Clone() );

        oModel.ToJson( oSettings );
        if ( ! ParseSettings( strSpec, oSettings, strError ) )
            return false;
        RayJson::ClearError();
        if ( ! pModel->FromJson( oSettings ) )
        {
            strError = RayJson::GetError();
            RayJson::ClearError();
            return false;
        }
        oCamera.SetColorModel( pModel.release() );
        return true;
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

        oSettings.put( "type", strName.c_str() );
        if ( ! ParseSettings( strSpec.substr( nColon + 1 ), oSettings, strError ) )
            return NULL;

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
            else if ( strArg == "--fast" )
                oOptions.bFast = true;
            else if ( strArg == "--warm-up" )
                oOptions.bWarmUp = true;
            else if ( strArg == "--stats" )
                oOptions.bStats = true;
            else if ( strArg == "--bake" )
                CCloth::SetSaveBaked( TRUE );
            else if ( strArg == "--spawn" )
                oOptions.bSpawn = true;
            else if ( strArg == "--skip-done" )
                oOptions.bSkipDone = true;
            else if ( strArg == "--frame" || strArg == "--frames" )
            {
                double  dFirst = 0.0, dLast = 0.0;
                char    chExtra;
                bool    bRange = ( strArg == "--frames" );
                bool    bOk = false;

                if ( strNext && bRange )
                {
                        // first-last, where first may be negative.
                    std::string strRange = strNext;
                    size_t      nDash = strRange.find( '-', 1 );

                    if ( nDash != std::string::npos &&
                         sscanf( strRange.substr( 0, nDash ).c_str(), "%lf%c", &dFirst, &chExtra ) == 1 &&
                         sscanf( strRange.substr( nDash + 1 ).c_str(), "%lf%c", &dLast, &chExtra ) == 1 && dLast >= dFirst )
                        bOk = true;
                    else if ( nDash == std::string::npos && sscanf( strNext, "%lf%c", &dFirst, &chExtra ) == 1 )
                    {
                        dLast = dFirst;
                        bOk = true;
                    }
                }
                else if ( strNext )
                    bOk = ( sscanf( strNext, "%lf%c", &dFirst, &chExtra ) == 1 );
                if ( ! bOk || ! isfinite( dFirst ) || ! isfinite( dLast ) )
                {
                    fprintf( stderr, "%s needs %s\n", strArg.c_str(), bRange ? "<first>-<last>, such as 1-48" : "a frame number" );
                    return false;
                }
                if ( bRange )
                {
                    oOptions.bFrames = true;
                    oOptions.nFirstFrame = (FLT)dFirst;
                    oOptions.nLastFrame = (FLT)dLast;
                }
                else
                {
                    oOptions.bFrame = true;
                    oOptions.nFrame = (FLT)dFirst;
                }
                nCount++;
            }
            else if ( strArg == "--denoise" )
            {
                std::string strValue( strNext ? strNext : "" );
                size_t      nColon = strValue.find( ':' );
                std::string strMethod = strValue.substr( 0, nColon );
                char       *pEnd = NULL;

                oOptions.nDenoiseMethod = ( strMethod == "wavelet" ) ? CDenoise::METHOD_WAVELET : ( strMethod == "oidn" ) ? CDenoise::METHOD_OIDN :
                                          ( strMethod == "optix" ) ? CDenoise::METHOD_OPTIX : ( strMethod == "off" ) ? -2 : -1;
                if ( nColon != std::string::npos )
                {
                    oOptions.nDenoiseStrength = strtod( strValue.c_str() + nColon + 1, &pEnd );
                    if ( pEnd == strValue.c_str() + nColon + 1 || *pEnd || ! ( oOptions.nDenoiseStrength >= 0.0 && oOptions.nDenoiseStrength <= 1.0 ) )
                        oOptions.nDenoiseMethod = -1;
                }
                if ( oOptions.nDenoiseMethod == -1 )
                {
                    fprintf( stderr, "--denoise needs wavelet, oidn, optix or off, and may give a strength from 0 to 1 (optix:0.8)\n" );
                    return false;
                }
                nCount++;
            }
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
            else if ( strArg == "--integrator" )
            {
                std::string strError;
                CSettings   oTry;

                if ( ! strNext || ! ApplyIntegrator( strNext, oTry, strError ) )
                {
                    fprintf( stderr, "%s needs whitted or path%s%s; see --help\n", strArg.c_str(),
                             strError.empty() ? "" : ": ", strError.c_str() );
                    return false;
                }
                oOptions.strIntegrator = strNext;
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
            else if ( strArg == "--film" )
            {
                IASLib::CObjectNode oTry;
                std::string         strError;

                if ( ! strNext || ! ParseSettings( strNext, oTry, strError ) )
                {
                    fprintf( stderr, "%s needs film settings, such as cyan=1.2,key=0.5%s%s; see --help\n", strArg.c_str(),
                             strError.empty() ? "" : ": ", strError.c_str() );
                    return false;
                }
                oOptions.strFilm = strNext;
                nCount++;
            }
            else if ( strArg == "--listen" )
            {
                oOptions.bListen = true;
                if ( strNext && strNext[ 0 ] != '-' && ParseInt( strNext, oOptions.nPort ) )
                    nCount++;
            }
            else if ( strArg == "--farm" || strArg == "--farm-list" )
            {
                ( ( strArg == "--farm" ) ? oOptions.bFarm : oOptions.bFarmList ) = true;
                    // A scene's name has a dot, which a farm's can't.
                if ( strNext && RayFarm::IsFarmName( strNext ) )
                {
                    oOptions.strFarm = strNext;
                    nCount++;
                }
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
            else if ( strArg == "--device" )
            {
                if ( strNext == NULL || ! RayDevice::Parse( strNext, oOptions.nDevice ) )
                {
                    fprintf( stderr, "--device needs cpu, cuda, hybrid or auto\n" );
                    return false;
                }
                nCount++;
            }
            else if ( strArg == "--simd" )
            {
                RaySimd::ELevel eLevel;

                if ( strNext == NULL || ! RaySimd::ParseLevel( strNext, eLevel ) )
                {
                    fprintf( stderr, "--simd needs off, sse2, avx2, avx512 or auto\n" );
                    return false;
                }
                if ( RaySimd::SetLevel( eLevel ) != eLevel )
                    fprintf( stderr, "This CPU runs SIMD lanes only up to %s; using that.\n", RaySimd::LevelName( RaySimd::Supported() ) );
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
                      strArg == "--engine-threads" || strArg == "--status" || strArg == "--gpu-tile" )
            {
                int &nTarget = ( strArg == "--tasks" ) ? oOptions.nTasks :
                               ( strArg == "--gpu-tile" ) ? oOptions.nGpuTile :
                               ( strArg == "--status" ) ? oOptions.nStatus :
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
            else if ( strArg == "--priority" )
            {
                if ( ! ParseInt( strNext, oOptions.nPriority ) || oOptions.nPriority < 1 || oOptions.nPriority > RAY_FARM_MOST_PRIORITY )
                {
                    fprintf( stderr, "--priority needs a number from 1 to %d\n", RAY_FARM_MOST_PRIORITY );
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
                      strArg == "--hdr" || strArg == "--exr" || strArg == "--ray-count" || strArg == "--engine" ||
                      strArg == "--engines" || strArg == "--farm-key" || strArg == "--save" ||
                      strArg == "--save-json" || strArg == "--stats-json" || strArg == "--checkpoint" ||
                      strArg == "--progressive" )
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
                                         ( strArg == "--progressive" ) ? oOptions.strProgressive :
                                         ( strArg == "--save" ) ? oOptions.strSave :
                                         ( strArg == "--save-json" ) ? oOptions.strSaveJson :
                                         ( strArg == "--engines" ) ? oOptions.strEngines :
                                         ( strArg == "--farm-key" ) ? oOptions.strFarmKey :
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

        if ( oOptions.bFrame && oOptions.bFrames )
        {
            fprintf( stderr, "Give --frame or --frames, not both\n" );
            return false;
        }
        oOptions.bTasksGiven = ( oOptions.nTasks > 0 );
        if ( oOptions.bSpawn && ! oOptions.bListen )
        {
                // Its own engines are told the port, so any will do: the
                // default one may be a standing engine's.
            oOptions.bListen = true;
            oOptions.nPort = 0;
        }
        if ( ! oOptions.strFarmKey.empty() && ! oOptions.Standing() )
        {
            fprintf( stderr, "--farm-key goes with --farm or --engines\n" );
            return false;
        }
        if ( oOptions.nPriority > 0 && ! oOptions.Standing() )
        {
            fprintf( stderr, "--priority goes with --farm or --engines\n" );
            return false;
        }
        if ( oOptions.Networked() && ! oOptions.strRayCount.empty() )
        {
            fprintf( stderr, "--ray-count works with threads only: networked engines don't send ray counts\n" );
            return false;
        }

        return oOptions.bFarmList || ! oOptions.strScene.empty();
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

        // Gives the master the key its standing engines ask for.
    bool ReadFarmKey( const std::string &strFile, CSocketTaskMaster &oMaster )
    {
        CFarmKey    oKey;
        std::string strNote, strError;

        if ( ! ( strFile.empty() ? oKey.Find( strNote, strError ) : oKey.Read( strFile, strError ) ) )
        {
            fprintf( stderr, "raythrower: %s\n", strError.c_str() );
            return false;
        }
        oMaster.SetFarmKey( oKey, strNote );
        return true;
    }

        // Adds the standing engines a --engines file lists.
    bool ReadEngines( const std::string &strFile, CSocketTaskMaster &oMaster )
    {
        std::ifstream   oFile( strFile );
        std::string     strLine;
        int             nLine = 0, nEngines = 0;

        if ( ! oFile )
        {
            fprintf( stderr, "Can't read %s\n", strFile.c_str() );
            return false;
        }
        while ( std::getline( oFile, strLine ) )
        {
            std::string strHost;
            int         nPort = RAY_WIRE_DEFAULT_PORT;
            size_t      nFirst;

            nLine++;
            strLine = strLine.substr( 0, strLine.find( '#' ) );
            nFirst = strLine.find_first_not_of( " \t\r" );
            if ( nFirst == std::string::npos )
                continue;
            strLine = strLine.substr( nFirst, strLine.find_last_not_of( " \t\r" ) + 1 - nFirst );
            if ( ! CSocketTaskMaster::ParseAddress( strLine, strHost, nPort ) )
            {
                fprintf( stderr, "%s, line %d: \"%s\" isn't a host, or a host:port\n", strFile.c_str(), nLine, strLine.c_str() );
                return false;
            }
            oMaster.AddEngine( strHost, nPort );
            nEngines++;
        }
        if ( nEngines == 0 )
            fprintf( stderr, "%s lists no engines\n", strFile.c_str() );
        return nEngines > 0;
    }

        // Adds the standing engines RAY_ENGINES names, for --farm.
    bool ReadEngineSetting( CSocketTaskMaster &oMaster )
    {
        const char *strSetting = getenv( "RAY_ENGINES" );
        std::string strLeft = strSetting ? strSetting : "";

        for ( size_t nFirst; ( nFirst = strLeft.find_first_not_of( " ,\t" ) ) != std::string::npos; )
        {
            size_t      nEnd = strLeft.find_first_of( " ,\t", nFirst );
            std::string strOne = strLeft.substr( nFirst, ( nEnd == std::string::npos ) ? nEnd : nEnd - nFirst );
            std::string strHost;
            int         nPort = RAY_WIRE_DEFAULT_PORT;

            if ( ! CSocketTaskMaster::ParseAddress( strOne, strHost, nPort ) )
            {
                fprintf( stderr, "RAY_ENGINES: \"%s\" isn't a host, or a host:port\n", strOne.c_str() );
                return false;
            }
            oMaster.AddEngine( strHost, nPort );
            strLeft = ( nEnd == std::string::npos ) ? std::string() : strLeft.substr( nEnd );
        }
        return true;
    }

        // --farm-list: what engines say of themselves. Returns the exit code:
        // 1 if there are none.
    int ListFarm( const std::string &strFarm )
    {
        RayFarm::CFinder                oFinder( strFarm );
        std::vector<RayFarm::SEngine>   aoEngines;

        if ( ! oFinder.Open() )
        {
            fprintf( stderr, "Couldn't look for engines: the network isn't there\n" );
            return 1;
        }
            // Asked more than once, as a question or an answer may be lost.
        for ( int nAsk = 0; nAsk < 3; nAsk++ )
        {
            auto tEnd = std::chrono::steady_clock::now() + std::chrono::milliseconds( 500 );

            oFinder.Ask();
            while ( std::chrono::steady_clock::now() < tEnd )
            {
                RayFarm::SEngine oEngine;

                if ( oFinder.Hear( oEngine, 50 ) )
                    aoEngines.push_back( oEngine );
            }
        }
        if ( aoEngines.empty() )
        {
            printf( "No engines answered\n" );
            return 1;
        }
        std::sort( aoEngines.begin(), aoEngines.end(), []( const RayFarm::SEngine &oOne, const RayFarm::SEngine &oOther )
        {
            return std::tie( oOne.strFarm, oOne.strName, oOne.nPort ) < std::tie( oOther.strFarm, oOther.strName, oOther.nPort );
        } );
        printf( "%-24s %-21s %-16s %7s %-7s %9s  %s\n", "Engine", "Address", "Farm", "Threads", "State", "Memory", "Protocol" );
        for ( const RayFarm::SEngine &oEngine : aoEngines )
        {
            std::string strState = oEngine.bBusy ? "busy" : ( oEngine.nRenders == 0 ) ? "free" :
                                   std::to_string( oEngine.nRenders ) + " of " + std::to_string( oEngine.nMostRenders );

            printf( "%-24s %-21s %-16s %7d %-7s %6llu MB  %u%s\n", oEngine.strName.c_str(),
                    ( oEngine.strAddress + ":" + std::to_string( oEngine.nPort ) ).c_str(), oEngine.strFarm.c_str(), oEngine.nThreads,
                    strState.c_str(), (unsigned long long)( oEngine.nMemory / 1000000 ), (unsigned)oEngine.nVersion,
                    ( oEngine.nVersion == RAY_WIRE_VERSION ) ? "" : " (not this one's: update one or the other)" );
        }
        return 0;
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

    if ( oOptions.bFarmList )
        return ListFarm( oOptions.strFarm );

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

    if ( oOptions.nDenoiseMethod != -1 )
    {
        CDenoise oDenoise( oScene.GetCamera().GetDenoise() );
        double   nStrength = ( oOptions.nDenoiseMethod == -2 ) ? 0.0 : ( oOptions.nDenoiseStrength >= 0.0 ) ? oOptions.nDenoiseStrength :
                             oDenoise.IsOn() ? (double)oDenoise.GetStrength() : 1.0;

        oDenoise.Set( (FLT)nStrength, oDenoise.GetLevels(), oDenoise.GetColor() );
        if ( oOptions.nDenoiseMethod >= 0 )
            oDenoise.SetMethod( oOptions.nDenoiseMethod );
        oScene.GetCamera().SetDenoise( oDenoise );
    }
    if ( ! oOptions.strSampler.empty() )
    {
        std::string strError;
        oScene.GetCamera().SetSampler( MakeModel<CPixelSampler>( oOptions.strSampler, strError ) );
    }
        // --fast (1.5.0): about a quarter of the rays a pixel, and a denoiser
        // to take out the noise that leaves, unless --aa or --denoise or the
        // scene's own denoiser already says how.
    if ( oOptions.bFast )
    {
        const int      FAST_LIGHT_PICKS = 4;
        CPixelSampler *pFewer = oOptions.strSampler.empty() ? oScene.GetCamera().GetSampler().Fewer() : NULL;
            // 1.5.1: with more than four lights, each point is lit by four picked
            // by what they add there (the scene's "lightSampling", weighted),
            // not by every one, unless the scene picks already.
        bool           bPicks = ( oScene.GetSettings().GetLightPicks() == 0 && oScene.GetLightCount() > FAST_LIGHT_PICKS );
            // The denoiser only where rays were saved (or --aa chose them):
            // a scene that keeps every ray has no more noise to take out, and
            // the denoiser's passes would only cost it time.
        bool           bDenoise = ( oOptions.nDenoiseMethod == -1 && ! oScene.GetCamera().GetDenoise().IsOn() &&
                                    ( pFewer || bPicks || ! oOptions.strSampler.empty() ) );

        if ( pFewer )
            oScene.GetCamera().SetSampler( pFewer );
        if ( bPicks )
            oScene.GetSettings().SetLightPicks( FAST_LIGHT_PICKS );
        if ( bDenoise )
        {
            CDenoise oDenoise( oScene.GetCamera().GetDenoise() );

            oDenoise.Set( (FLT)1.0, oDenoise.GetLevels(), oDenoise.GetColor() );
            oDenoise.SetMethod( CDenoise::METHOD_OPTIX );
            oScene.GetCamera().SetDenoise( oDenoise );
        }
        if ( ! oOptions.bQuiet )
            printf( "--fast: %s%s, %s\n", pFewer ? "about a quarter of the rays a pixel" : "the rays a pixel as they were",
                    bPicks ? ", four lights picked a point" : "",
                    bDenoise ? "and the image denoised" : "and the denoiser as it was" );
    }
    if ( ! oOptions.strIntegrator.empty() )
    {
        std::string strError;
        ApplyIntegrator( oOptions.strIntegrator, oScene.GetSettings(), strError );
    }
    if ( ! oOptions.strColorModel.empty() )
    {
        std::string strError;
        oScene.GetCamera().SetColorModel( MakeModel<CColorModel>( oOptions.strColorModel, strError ) );
    }
    if ( ! oOptions.strFilm.empty() )
    {
        std::string strError;

        if ( ! ApplyFilm( oOptions.strFilm, oScene.GetCamera(), strError ) )
        {
            fprintf( stderr, "--film: %s\n", strError.c_str() );
            return 1;
        }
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

    if ( oOptions.bWarmUp )
    {
        auto        tWarmUp = std::chrono::steady_clock::now();
        std::string strError;

        if ( ! RayDevice::WarmUp( oScene, strError ) )
        {
            fprintf( stderr, "Can't compile for the GPU: %s\n", strError.c_str() );
            return 1;
        }
        if ( ! oOptions.bQuiet )
            printf( "The GPU's program for this scene is ready (%.1f s)\n",
                    std::chrono::duration<double>( std::chrono::steady_clock::now() - tWarmUp ).count() );
        return 0;
    }

    CSettings      &oSettings = oScene.GetSettings();

        // The device: the CPU, or the GPU when asked for (or "auto" and it
        // can render this scene).
    int             nAskedDevice = ( oOptions.nDevice >= 0 ) ? oOptions.nDevice : oSettings.GetDevice();
    int             nDevice = RayDevice::DEVICE_CPU;

    if ( nAskedDevice != RayDevice::DEVICE_CPU )
    {
        std::string strWhy;

        if ( oOptions.Networked() )
            strWhy = "networked engines trace on their CPUs";
        else
            nDevice = RayDevice::Choose( nAskedDevice, oScene, strWhy );
        if ( oOptions.Networked() && ( nAskedDevice == RayDevice::DEVICE_CUDA ) )
            nDevice = -1;
        if ( nDevice < 0 )
        {
            fprintf( stderr, "Can't trace on the GPU: %s\n", strWhy.c_str() );
            return 1;
        }
        if ( ! oOptions.bQuiet )
            printf( "Device: %s (%s)\n", ( nDevice == RayDevice::DEVICE_CUDA ) ? "GPU" : ( nDevice == RayDevice::DEVICE_HYBRID ) ? "GPU and CPU" : "CPU",
                    strWhy.c_str() );
    }
    std::string     strImage = oOptions.strOutput.empty() ? std::string( oSettings.GetImageFileName() ) : oOptions.strOutput;

    if ( strImage.empty() )
        strImage = "ray.out";

        // Set up the tasks.
    std::unique_ptr<CTaskMaster>    pMaster;
    CEngineProcesses                oEngines;

    if ( oOptions.Networked() )
    {
        CSocketTaskMaster *pSockets = new CSocketTaskMaster( oOptions.nPort, oOptions.nTimeout );
            // With standing engines, as many tasks as answer will do.
        int                nWanted = ( ! oOptions.Standing() || oOptions.bTasksGiven ) ? oOptions.nTasks : 0;

        pMaster.reset( pSockets );
        if ( oOptions.nHeartbeat > 0.0 )
            pSockets->SetHeartbeat( (int)( oOptions.nHeartbeat * 1000.0 + 0.5 ) );
        if ( oOptions.nTileLimit >= 0.0 )
            pSockets->SetTileLimit( (int)( oOptions.nTileLimit * 1000.0 + 0.5 ) );
        if ( oOptions.nPriority > 0 )
            pSockets->SetPriority( oOptions.nPriority );
        if ( oOptions.Standing() && ! ReadFarmKey( oOptions.strFarmKey, *pSockets ) )
            return 1;
        if ( ! oOptions.strEngines.empty() && ! ReadEngines( oOptions.strEngines, *pSockets ) )
            return 1;
        if ( oOptions.bFarm )
        {
            if ( ! ReadEngineSetting( *pSockets ) )
                return 1;
            pSockets->FindEngines( oOptions.strFarm.empty() ? std::string( RAY_FARM_DEFAULT ) : oOptions.strFarm );
        }
        if ( oOptions.bListen && ! pSockets->Listen() )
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
        {
            if ( ! oOptions.Standing() )
                printf( "Waiting for rayengines with %d task(s) on port %d\n", oOptions.nTasks, pSockets->GetPort() );
            if ( ! oOptions.strEngines.empty() )
                printf( "Connecting to the engines in %s\n", oOptions.strEngines.c_str() );
            if ( oOptions.bFarm )
                printf( "Looking for the engines of farm %s\n", oOptions.strFarm.empty() ? RAY_FARM_DEFAULT : oOptions.strFarm.c_str() );
            if ( oOptions.Standing() && oOptions.bListen )
                printf( "Listening for others on port %d\n", pSockets->GetPort() );
            fflush( stdout );
        }

        if ( ! pSockets->SpawnTasks( nWanted ) )
        {
            fprintf( stderr, "Couldn't start the tasks: %s\n", pSockets->GetLastError() );
            pMaster.reset();
            oEngines.WaitAll();
            return 1;
        }
        if ( oOptions.Standing() && ! oOptions.bQuiet )
        {
            printf( "Starting with %d task(s)\n", pSockets->GetTaskCount() );
            for ( const std::string &strProblem : pSockets->EngineProblems() )
                printf( "  Without %s\n", strProblem.c_str() );
            fflush( stdout );
        }
    }
    else
    {
        CThreadTaskMaster *pThreads = new CThreadTaskMaster;

        pMaster.reset( pThreads );
        if ( nDevice == RayDevice::DEVICE_CUDA )
        {
                // The GPU is one task, given large tiles.
            pThreads->SetGpuTasks( 1 );
            pThreads->SpawnTasks( 1 );
            if ( oOptions.nTile <= 0 )
                pMaster->SetTileSize( 512 );
        }
        else if ( nDevice == RayDevice::DEVICE_HYBRID )
        {
                // The GPU is one task beside the CPU's threads (2026-alpha-
                // 0.38.5.1), the tasks in all as many as asked for.
            pThreads->SetGpuTasks( 1 );
            pThreads->SpawnTasks( ( oOptions.nTasks > 1 ) ? oOptions.nTasks : 2 );
            if ( oOptions.nGpuTile > 0 )
                pMaster->SetGpuTileSize( oOptions.nGpuTile );
        }
        else
            pThreads->SpawnTasks( oOptions.nTasks );
    }

    if ( oOptions.nTile > 0 )
        pMaster->SetTileSize( oOptions.nTile );
    pMaster->SetStopAfter( oOptions.nStopAfter );

        // The frames to render: those asked for, or the scene's animation
        // range, or (no animation) the scene as it is.
    const RayKeys::SAnimation  &oAnimation = oSettings.GetAnimation();
    std::vector<FLT>            anFrames;
    bool                        bNumbered = false;      // file names get frame numbers

    if ( oOptions.bFrame )
        anFrames.push_back( oOptions.nFrame );
    else if ( oOptions.bFrames || oAnimation.bOn )
    {
        RayKeys::SAnimation oRange = oAnimation;

        if ( oOptions.bFrames )
        {
            oRange.nStart = oOptions.nFirstFrame;
            oRange.nEnd = oOptions.nLastFrame;
        }
        for ( int nIndex = 0; nIndex < oRange.FrameCount(); nIndex++ )
            anFrames.push_back( oRange.FrameAt( nIndex ) );
            // A range of one frame renders into the names given.
        bNumbered = ( oOptions.bFrames || anFrames.size() > 1 );
    }
    if ( ! anFrames.empty() && ! oOptions.bQuiet && bNumbered )
        printf( "Rendering %d frame(s), %g to %g\n", (int)anFrames.size(), (double)anFrames.front(), (double)anFrames.back() );

    if ( oOptions.nStatus > 0 )
    {
        pMaster->SetStatus( oOptions.nStatus * 1000, []( CTaskMaster &oMaster )
        {
            printf( "Status: %d.%02d%% traced\n", oMaster.Status() / 100, oMaster.Status() % 100 );
            PrintEngineStats( oMaster.GetEngineStats(), true );
            fflush( stdout );
        } );
    }

        // Progressive: a preview after each pass, of the frame being traced
        // (written beside it, then moved over it, so a viewer never reads
        // half a file).
    CImageFile *pTracing = NULL;
    std::string strFrameProgressive;

    if ( ! oOptions.strProgressive.empty() )
    {
        pMaster->SetProgressive( 16 );
        pMaster->SetPassDone( [ & ]( CTaskMaster &oMaster, int nStep )
        {
            std::vector<BYTE>   abPixels;
            std::string         strPart = strFrameProgressive + ".part";

            (void)oMaster;
            if ( pTracing == NULL || ! pTracing->CopyRGB( abPixels ) ||
                 ! CImageExport::WritePng( strPart, (int)pTracing->GetWidth(), (int)pTracing->GetHeight(), abPixels ) ||
                 ( rename( strPart.c_str(), strFrameProgressive.c_str() ) != 0 &&
                   // Windows won't rename over a file.
                   ( remove( strFrameProgressive.c_str() ) != 0 || rename( strPart.c_str(), strFrameProgressive.c_str() ) != 0 ) ) )
            {
                fprintf( stderr, "Couldn't write the preview %s\n", strFrameProgressive.c_str() );
                return;
            }
            if ( ! oOptions.bQuiet )
            {
                if ( nStep > 1 )
                    printf( "Pass %dx%d in: %s\n", nStep, nStep, strFrameProgressive.c_str() );
                else
                    printf( "Last pass in: %s\n", strFrameProgressive.c_str() );
                fflush( stdout );
            }
        } );
    }

        // Trace.
    BOOL        bTraced = TRUE;
    bool        bFailed = false;
    bool        bAnyTraced = false;
    long long   nRays = 0;
    CRayCounts  oCounts;
    int         nTaskCount = 0;
    std::string strError;
    int         nFramesTraced = 0;
    auto        tStart = std::chrono::steady_clock::now();
    size_t      nFrameCount = anFrames.empty() ? 1 : anFrames.size();

    for ( size_t nFrameIndex = 0; nFrameIndex < nFrameCount && ! bFailed; nFrameIndex++ )
    {
        FLT         nFrame = anFrames.empty() ? 0.0 : anFrames[ nFrameIndex ];
        std::string strFrameImage = FrameName( strImage, nFrame, bNumbered );
        std::string strFramePng = FrameName( oOptions.strPng, nFrame, bNumbered );
        std::string strFramePpm = FrameName( oOptions.strPpm, nFrame, bNumbered );
        std::string strFrameHdr = FrameName( oOptions.strHdr, nFrame, bNumbered );
        std::string strFrameExr = FrameName( oOptions.strExr, nFrame, bNumbered );
        std::string strFrameCheckpoint = FrameName( oOptions.strCheckpoint, nFrame, bNumbered );

        strFrameProgressive = FrameName( oOptions.strProgressive, nFrame, bNumbered );

        if ( oOptions.bSkipDone && bNumbered && Exists( strFrameImage ) &&
             ( strFramePng.empty() || Exists( strFramePng ) ) && ( strFramePpm.empty() || Exists( strFramePpm ) ) &&
             ( strFrameHdr.empty() || Exists( strFrameHdr ) ) && ( strFrameExr.empty() || Exists( strFrameExr ) ) )
        {
            if ( ! oOptions.bQuiet )
                printf( "Frame %g: done already\n", (double)nFrame );
            continue;
        }
        if ( ! anFrames.empty() )
        {
            if ( ! oScene.SetFrame( nFrame ) )
            {
                fprintf( stderr, "Couldn't go to frame %g: %s\n", (double)nFrame, oScene.GetLoadError() );
                bFailed = true;
                break;
            }
                // The tasks step the scene they have, rather than being sent
                // it again.
            if ( bAnyTraced )
                pMaster->SetFrameStep( nFrame );
        }
        pMaster->SetCheckpoint( strFrameCheckpoint );

        bool bHdrFailed = false;
        auto tFrame = std::chrono::steady_clock::now();
        {
            CImageFile oImage( strFrameImage.c_str(), oSettings.GetImageWidth(), oSettings.GetImageHeight(), FALSE );

            if ( ! oImage.IsOpen() )
            {
                fprintf( stderr, "Couldn't create the image file %s\n", strFrameImage.c_str() );
                bFailed = true;
                break;
            }

            if ( ! oOptions.bQuiet && ! bAnyTraced && oScene.GetCamera().GetLens() )
                printf( "Lens: %s\n", oScene.GetCamera().GetLens()->Describe().c_str() );
            if ( ! oOptions.bQuiet && ! bAnyTraced && oScene.GetCamera().GetFilters().IsOn() )
                printf( "Filters:\n%s", oScene.GetCamera().GetFilters().Describe().c_str() );
            if ( ! oOptions.bQuiet )
            {
                if ( bNumbered )
                    printf( "Frame %g: ", (double)nFrame );
                printf( "Tracing %dx%d with %d task(s), sampling %s, color model %s, into %s\n",
                        oSettings.GetImageWidth(), oSettings.GetImageHeight(), pMaster->GetTaskCount(),
                        oScene.GetCamera().GetSampler().GetName(), oScene.GetCamera().GetColorModel().GetName(),
                        strFrameImage.c_str() );
            }

            if ( ! strFrameHdr.empty() || ! strFrameExr.empty() )
                oImage.KeepLinear();
            if ( ! strFrameExr.empty() )
            {
                    // The tasks gather the passes too.
                oSettings.SetPasses( TRUE );
                oImage.KeepPasses();
            }
            if ( ! oOptions.strRayCount.empty() )
                CRayCountMap::Enable( oSettings.GetImageWidth(), oSettings.GetImageHeight() );

            pTracing = &oImage;
            bTraced = pMaster->TraceScene( oScene, oImage );
            pTracing = NULL;
            bAnyTraced = true;
            if ( ! oOptions.bQuiet && pMaster->GetFlareReport().nSources > 0 )
            {
                const CLensFlare::SReport &oFlare = pMaster->GetFlareReport();

                printf( "Lens flare: %d light point(s), %d ghost(s), %lld rays through the lens, %.1f s\n", oFlare.nSources,
                        oFlare.nGhosts, oFlare.nRays, oFlare.dSeconds );
            }
            if ( ! oOptions.bQuiet && pMaster->GetTilesTimedOut() > 0 )
                printf( "%d tile(s) took too long and were traced by another engine\n", pMaster->GetTilesTimedOut() );
            if ( ! oOptions.bQuiet && pMaster->GetTilesTakenOver() > 0 )
                printf( "%d of the GPU's tile(s) were finished by the CPU's threads, which had nothing left\n", pMaster->GetTilesTakenOver() );
            if ( ! oOptions.bQuiet && pMaster->GetResumedPixels() > 0 )
                printf( "Picked up %lld pixels from the checkpoint %s\n", pMaster->GetResumedPixels(), strFrameCheckpoint.c_str() );

            if ( bTraced && ! strFrameHdr.empty() &&
                 ! CImageExport::WriteHdr( strFrameHdr, (int)oImage.GetWidth(), (int)oImage.GetHeight(), oImage.GetLinear() ) )
            {
                fprintf( stderr, "Couldn't write %s\n", strFrameHdr.c_str() );
                bHdrFailed = true;
            }
            if ( bTraced && ! strFrameExr.empty() &&
                 ! CImageExport::WriteExr( strFrameExr, (int)oImage.GetWidth(), (int)oImage.GetHeight(), oImage.GetLinear(),
                                           oImage.GetPasses() ) )
            {
                fprintf( stderr, "Couldn't write %s\n", strFrameExr.c_str() );
                bHdrFailed = true;
            }
        }
        double dFrameSeconds = std::chrono::duration<double>( std::chrono::steady_clock::now() - tFrame ).count();

        nRays += pMaster->GetRaysTraced();
        oCounts.Add( pMaster->GetRayCounts() );
        nTaskCount = pMaster->GetTaskCount();
        if ( ! bTraced )
        {
            strError = pMaster->GetLastError();
            bFailed = true;
            break;
        }
        nFramesTraced++;
        if ( ! strFramePpm.empty() && ! WritePpm( strFrameImage, strFramePpm ) )
        {
            fprintf( stderr, "Couldn't write %s\n", strFramePpm.c_str() );
            bHdrFailed = true;
        }
        if ( ! strFramePng.empty() )
        {
            int                 nWidth, nHeight;
            std::vector<BYTE>   anPixels;

            if ( ! CImageExport::ReadRaw( strFrameImage, nWidth, nHeight, anPixels ) ||
                 ! CImageExport::WritePng( strFramePng, nWidth, nHeight, anPixels ) )
            {
                fprintf( stderr, "Couldn't write %s\n", strFramePng.c_str() );
                bHdrFailed = true;
            }
        }
        if ( ! oOptions.strRayCount.empty() && ! WriteRayCount( FrameName( oOptions.strRayCount, nFrame, bNumbered ), oOptions.bQuiet ) )
        {
            fprintf( stderr, "Couldn't write %s\n", oOptions.strRayCount.c_str() );
            bHdrFailed = true;
        }
        if ( bHdrFailed )
        {
            bFailed = true;
            break;
        }
            // Every image is written: the checkpoint has done its job.
        if ( ! strFrameCheckpoint.empty() )
            remove( strFrameCheckpoint.c_str() );
        if ( ! oOptions.bQuiet && bNumbered )
            printf( "Frame %g traced in %.2f seconds\n", (double)nFrame, dFrameSeconds );
    }
    auto tEnd = std::chrono::steady_clock::now();

    std::vector<CTaskMaster::SEngineStats> aoEngines = pMaster->GetEngineStats();
    long long                              nProbeRays = 0;
    long long                              nPatchBlocks = 0;

    if ( CThreadTaskMaster *pThreads = dynamic_cast<CThreadTaskMaster *>( pMaster.get() ) )
    {
        nProbeRays = pThreads->GetProbeRays();
        nPatchBlocks = pThreads->GetPatchBlocks();
    }
    pMaster->EndTasks();
    pMaster.reset();
    oEngines.WaitAll();

    if ( ! bTraced )
    {
        fprintf( stderr, "The trace did not finish%s%s\n", strError.empty() ? "" : ": ", strError.c_str() );
        return 1;
    }
    if ( bFailed )
        return 1;

    double  dSeconds = std::chrono::duration<double>( tEnd - tStart ).count();
    long    nPixels = (long)oSettings.GetImageHeight() * (long)oSettings.GetImageWidth() * (long)nFramesTraced;

    if ( ! oOptions.bQuiet )
    {
        if ( bNumbered )
            printf( "Frames Traced: %d\n", nFramesTraced );
        printf( "Total Pixels Traced: %ld\n", nPixels );
        printf( "Rays Traced: %lld (%.2f per pixel)\n", nRays, nPixels ? (double)nRays / (double)nPixels : 0.0 );
        printf( "Time to trace: %.2f seconds\n", dSeconds );
        if ( nProbeRays > 0 )
            printf( "Patch probe: %lld rays, %lld blocks of 8x8 pixels show a patch surface (their tiles go to the CPU first)\n",
                    nProbeRays, nPatchBlocks );
        if ( dSeconds > 0.0 )
            printf( "Pixels per Second: %.0f\n", (double)nPixels / dSeconds );
    }
    if ( ! oOptions.bQuiet || oOptions.bStats )
    {
        PrintRayCounts( oCounts, nPixels, dSeconds, nTaskCount );
        PrintEngineStats( aoEngines, false );
    }
    if ( ! oOptions.strStatsJson.empty() && ! WriteRayCounts( oOptions.strStatsJson, oCounts, nPixels, dSeconds, nTaskCount, aoEngines ) )
    {
        fprintf( stderr, "Couldn't write %s\n", oOptions.strStatsJson.c_str() );
        return 1;
    }

    return 0;
}
