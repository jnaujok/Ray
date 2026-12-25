/*************************************************************************
*   CTaskMaster                                                          *
*                                                                        *
*   Splits an image into tiles and hands them to tracing tasks as they   *
*   ask for work: each task gets the scene, asks for a tile, traces it   *
*   (camera rays, sampling and all), sends the pixels back and asks for  *
*   the next. Faster tasks simply do more tiles. A task that goes away   *
*   has its unfinished tiles handed to the others, and a task can join   *
*   in the middle of a trace. The tasks themselves (threads, or          *
*   networked rayengine processes) are provided by a subclass.           *
*                                                                        *
*   Everything here runs on the thread that calls TraceScene; the tasks  *
*   reach it through PostEvent.                                          *
*                                                                        *
*   With a checkpoint file (SetCheckpoint), every tile that comes in is  *
*   added to it, as the wire's pixels message (exact doubles), so a      *
*   long trace that is stopped, or crashes, picks up where it was: the   *
*   next trace of the same scene (its compact JSON, files and all, the   *
*   image's size and the passes included) reads the tiles back and       *
*   traces only the rest, and the image is the same, byte for byte, as   *
*   one traced in one go.                                                *
*                                                                        *
* Copyright (c) 1996, Jeffrey R. Naujok                                  *
*************************************************************************/

#ifndef __TASKMASTER_H__
#define __TASKMASTER_H__

#include "RayCounts.h"
#include "Globals.h"
#include "TileTracer.h"
#include "LensFlare.h"
#include "WorkQueue.h"

#include <atomic>
#include <functional>
#include <stdint.h>
#include <string>
#include <vector>

class CScene;
class CImageFile;

    // Tiles are this many pixels square, unless set otherwise.
#define RAY_DEFAULT_TILE_SIZE   32
    // The least time a tile is given before it goes to another task, where
    // tile limits are on (engines), and how many times what the slowest
    // tile so far took (per pixel) it is given at least.
#define RAY_DEFAULT_TILE_LIMIT_MS   60000
#define RAY_TILE_LIMIT_MULTIPLE     10

class CTaskMaster
{
    public:
            // What a task tells the master.
        struct SEvent
        {
            enum EKind
            {
                EVENT_REQUEST,      // ready for a tile
                EVENT_PIXELS,       // a traced tile
                EVENT_LOST,         // the task went away
                EVENT_JOINED,       // a new task is ready for the scene
                EVENT_WAKE          // nothing; makes the master look at m_bStop
            };

            EKind               nKind = EVENT_WAKE;
            int                 nTask = -1;
            uint32_t            nTrace = 0;
            STile               oTile;
            CRayCounts          oCounts;            // every ray the tile cast, by kind
            std::vector<double> anColors;
        };

            // How fast an engine has traced (CTaskMaster::GetEngineStats):
            // its tasks' tiles and rays, over every trace so far.
        struct SEngineStats
        {
            std::string         strName;
            int                 nTasks = 0;         // tasks it runs (or ran)
            int                 nShare = 0;         // how many of them may trace now, beside its other masters'
            BOOL                bLive = FALSE;      // still there
            long long           nTiles = 0;
            long long           nPixels = 0;
            unsigned long long  nRays = 0;          // every kind
            double              dBusySeconds = 0.0; // its tasks' tiles, from given to back, added up
            double              dActiveSeconds = 0.0;   // from its first tile to its last, each trace, added up
            long long           nTraceFirstMs = -1; // this trace's first tile given (-1: none yet)
            long long           nTraceLastMs = -1;  // and its last back

                /// Tiles and rays a second while it was at work.
            double              TilesPerSecond( void ) const { return ( dActiveSeconds > 0.0 ) ? (double)nTiles / dActiveSeconds : 0.0; }
            double              RaysPerSecond( void ) const { return ( dActiveSeconds > 0.0 ) ? (double)nRays / dActiveSeconds : 0.0; }
                /// The share of its tasks' time spent on tiles (0 to 1).
            double              Busy( void ) const
                                { return ( dActiveSeconds > 0.0 && nTasks > 0 ) ? dBusySeconds / ( dActiveSeconds * (double)nTasks ) : 0.0; }
        };

    protected:
        int                     m_nTasks;           // tasks started (some may be gone)
        int                     m_nTileSize;
        std::atomic<bool>       m_bTracing;
        std::atomic<bool>       m_bStop;
        std::atomic<int>        m_nStatus;          // fraction of the image traced, 0 to 10000
        long long               m_nRaysTraced;      // camera rays
        CRayCounts              m_oRayCounts;       // every ray, by kind
        uint32_t                m_nTrace;           // which trace this is, from 1
        std::string             m_strLastError;
        TWorkQueue<SEvent>      m_oEvents;
        std::vector<char>       m_abLive;           // by task
        std::vector<uint32_t>   m_anSceneTrace;     // the trace whose scene each task has
        std::string             m_strCheckpoint;    // empty: none
        int                     m_nStopAfter;       // stop after this many new tiles; 0: never
        long long               m_nResumedPixels;   // read back from the checkpoint by the last trace
        int                     m_nTileLimitMs;     // 0: tiles have no time limit
        int                     m_nTilesTimedOut;   // by the last trace
        int                     m_nTilesTakenOver = 0;  // the GPU's, by idle threads, in the last trace (1.2)
        CLensFlare::SReport     m_oFlareReport;     // the last trace's flare pass
        BOOL                    m_bFrameStep;       // the next trace's scene is the last one's at another frame
        FLT                     m_nFrame;
        std::vector<SEngineStats> m_aoEngines;      // by engine number (EngineOf)
        int                     m_nStatusMs;        // 0: no status
        std::function<void( CTaskMaster & )> m_fnStatus;
        int                     m_nProgressive;     // the coarsest pass's step; 0: top-down tiles
        std::function<void( CTaskMaster &, int )> m_fnPass;

            /// The engine running task nTask, numbered from 0 (all a
            /// thread master's threads are engine 0), and its name and
            /// how many tasks it runs.
        virtual int             EngineOf( int nTask ) const { (void)nTask; return 0; }
        virtual std::string     EngineName( int nEngine ) const { (void)nEngine; return "threads"; }
        virtual int             EngineTasks( int nEngine ) const { (void)nEngine; return m_nTasks; }
        virtual int             EngineShare( int nEngine ) const { return EngineTasks( nEngine ); }
        SEngineStats           &EngineFor( int nTask );
            /// Steps the scene a task has to frame nFrame, instead of sending
            /// the scene again (see SetFrameStep). FALSE if it can't; the
            /// scene is then sent.
        virtual BOOL            FrameToTask( int nTask, FLT nFrame ) { (void)nTask; (void)nFrame; return FALSE; }

            /// For the tasks' threads: tells the master something.
        void                    PostEvent( SEvent &&oEvent ) { m_oEvents.Push( std::move( oEvent ) ); }
            /// For subclasses, on the master's thread: task nTask is ready.
        void                    TaskStarted( int nTask );
            /// For subclasses' EndTasks: forgets every task and anything
            /// they sent.
        void                    ForgetTasks( void );

            /// Sends the scene to a task. FALSE if it can't be reached.
        virtual BOOL            SceneToTask( int nTask, CScene &oScene ) = 0;
            /// Sends a tile to a task. FALSE if it can't be reached.
        virtual BOOL            TileToTask( int nTask, uint32_t nTrace, const STile &oTile ) = 0;
            /// How long a trace with no tasks left waits for a new one to
            /// join before it fails; 0 (the default) fails at once.
        virtual int             JoinWaitMs( void ) const { return 0; }
            /// Whether task nTask traces on the GPU (2026-alpha-0.38.5.1):
            /// with GPU and CPU tasks both, the GPU takes big tiles
            /// (SetGpuTileSize) and the CPU tasks split them to the tile size.
        virtual BOOL            TaskOnGpu( int nTask ) const { (void)nTask; return FALSE; }
            /// Whether a tile shows a patch surface (a Bezier patch or a
            /// B-spline surface), the one shape the GPU is much slower at:
            /// such tiles go to CPU tasks first. FALSE if not known.
        virtual BOOL            TileHasPatches( const STile &oTile ) { (void)oTile; return FALSE; }
        int                     m_nGpuTileSize = 128;

    public:
                                CTaskMaster( void );
        virtual                ~CTaskMaster( void ) {}

        virtual BOOL            SpawnTasks( int nTasksToSpawn ) = 0;
        virtual BOOL            EndTasks( void ) = 0;

            /// Traces the whole scene into the image. Returns FALSE if the
            /// trace was stopped or every task was lost (GetLastError says).
        virtual BOOL            TraceScene( CScene &oScene, CImageFile &oImageFile );

            /// The tasks that are still there.
        int                     GetTaskCount( void ) const;
        void                    SetTileSize( int nPixels ) { if ( nPixels > 0 ) m_nTileSize = nPixels; }
        int                     GetTileSize( void ) const { return m_nTileSize; }
            /// The side of a GPU task's tiles beside CPU tasks (default 128).
        void                    SetGpuTileSize( int nPixels ) { if ( nPixels > 0 ) m_nGpuTileSize = nPixels; }
        int                     GetGpuTileSize( void ) const { return m_nGpuTileSize; }
            /// Keeps finished tiles in this file and picks up from it (see
            /// above); empty for none. The caller deletes it when it is done
            /// with the image. A file of another scene fails the trace.
        void                    SetCheckpoint( const std::string &strFile ) { m_strCheckpoint = strFile; }
            /// Stops the trace once this many tiles have come in (not
            /// counting ones read from the checkpoint), as if it crashed;
            /// for testing resumes. 0, the default, never does.
        void                    SetStopAfter( int nTiles ) { m_nStopAfter = ( nTiles > 0 ) ? nTiles : 0; }
            /// Gives each tile a time limit: the larger of this and
            /// RAY_TILE_LIMIT_MULTIPLE times what the slowest tile so far
            /// took for its size. A tile not back in time goes to another
            /// task (the first one's pixels still count if they come before
            /// the other's). 0, the default for threads, is no limit.
        void                    SetTileLimit( int nMilliseconds ) { m_nTileLimitMs = ( nMilliseconds > 0 ) ? nMilliseconds : 0; }
        int                     GetTileLimit( void ) const { return m_nTileLimitMs; }
            /// How many tiles the last trace gave to another task in time.
        int                     GetTilesTimedOut( void ) const { return m_nTilesTimedOut; }
            /// How many of the GPU's tiles idle threads traced again in the
            /// last trace, GPU and CPU together (1.2).
        int                     GetTilesTakenOver( void ) const { return m_nTilesTakenOver; }
            /// What the last trace's lens flare pass did (no sources: none).
        const CLensFlare::SReport &GetFlareReport( void ) const { return m_oFlareReport; }
            /// How many pixels the last trace read from its checkpoint.
        long long               GetResumedPixels( void ) const { return m_nResumedPixels; }
            /// The number of rays cast from the camera by the last trace.
        long long               GetRaysTraced( void ) const { return m_nRaysTraced; }
            /// Every ray the last trace cast, by kind, from the tiles that
            /// made the image (a tile traced again after a task was lost
            /// counts once).
        const CRayCounts       &GetRayCounts( void ) const { return m_oRayCounts; }
        const char             *GetLastError( void ) const { return m_strLastError.c_str(); }

            /// The next trace's scene is the last trace's, stepped to frame
            /// nFrame (CScene::SetFrame) and nothing else changed: tasks
            /// that have the last one step theirs (a frame message) rather
            /// than being sent the scene again. Only for the next trace.
        void                    SetFrameStep( FLT nFrame ) { m_bFrameStep = TRUE; m_nFrame = nFrame; }
            /// Every engine's speed so far, by engine (including the trace
            /// going on, when called from the status).
        std::vector<SEngineStats> GetEngineStats( void ) const;
        void                    ClearEngineStats( void ) { m_aoEngines.clear(); }
            /// Calls fnStatus every nMilliseconds while a trace goes on, on
            /// the thread tracing (0 for never).
        void                    SetStatus( int nMilliseconds, std::function<void( CTaskMaster & )> fnStatus )
                                { m_nStatusMs = ( nMilliseconds > 0 ) ? nMilliseconds : 0; m_fnStatus = fnStatus; }

            /// Traces coarse to fine (0 for top-down tiles, the default):
            /// first one pixel in every nCoarsest by nCoarsest block (a
            /// power of two, 2 to 64; 16 is usual), each drawn into the
            /// image as the whole block as it comes in, then the pixels
            /// of every block half as big not traced yet, and so on down to
            /// every pixel. Each pixel is traced once, with the camera's
            /// whole sampler, so the finished image is the same, byte for
            /// byte, as a top-down trace's. For a render someone watches
            /// (an editor's view, a game engine's viewport); headless
            /// renders keep top-down tiles.
        void                    SetProgressive( int nCoarsest );
        int                     GetProgressive( void ) const { return m_nProgressive; }
            /// Calls fnPass( master, step ) on the thread tracing as each
            /// pass of a progressive trace is in: the image file then holds
            /// the picture so far, every block at least that fine. The
            /// last (step 1) comes once the image is finished (denoise,
            /// bloom, the film and all).
        void                    SetPassDone( std::function<void( CTaskMaster &, int )> fnPass ) { m_fnPass = fnPass; }

        virtual int             Status( void ) { return m_nStatus; }
            /// From another thread: stops the trace going on, within a tile,
            /// or a farm's gathering, leaving the tasks running (EndTrace
            /// ends them). One not started yet isn't stopped.
        void                    RequestStop( void );
            /// Whether the last trace, or gathering, was stopped.
        BOOL                    WasStopped( void ) const { return m_bStop ? TRUE : FALSE; }
        virtual BOOL            IsTracing( void ) { return m_bTracing ? TRUE : FALSE; }
        virtual BOOL            EndTrace( void );
};

#endif
