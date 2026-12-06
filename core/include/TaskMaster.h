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
#include "WorkQueue.h"

#include <atomic>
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
            /// How many pixels the last trace read from its checkpoint.
        long long               GetResumedPixels( void ) const { return m_nResumedPixels; }
            /// The number of rays cast from the camera by the last trace.
        long long               GetRaysTraced( void ) const { return m_nRaysTraced; }
            /// Every ray the last trace cast, by kind, from the tiles that
            /// made the image (a tile traced again after a task was lost
            /// counts once).
        const CRayCounts       &GetRayCounts( void ) const { return m_oRayCounts; }
        const char             *GetLastError( void ) const { return m_strLastError.c_str(); }

        virtual int             Status( void ) { return m_nStatus; }
        virtual BOOL            IsTracing( void ) { return m_bTracing ? TRUE : FALSE; }
        virtual BOOL            EndTrace( void );
};

#endif
