/*************************************************************************
*   CSocketTaskSlave                                                     *
*                                                                        *
*   The engine end of the TCP protocol: connects to a CSocketTaskMaster, *
*   then traces what it is sent. Used by rayengine.                      *
*                                                                        *
*   A thread of its own sends the master a heartbeat whenever nothing    *
*   else has gone for the master's heartbeat interval, even while a      *
*   tile is being traced, so a busy engine is never taken for a lost     *
*   one; and while the engine waits for work, a master silent for six    *
*   intervals is given up on (the connection is closed, so the engine    *
*   stops instead of waiting forever).                                   *
*                                                                        *
*   An engine runs one or more tasks (SetTasks, before Connect): worker  *
*   threads that trace one copy of the scene, read once, each asking     *
*   for its own tiles over the one connection. The thread that calls     *
*   RunEngine reads what the master sends and hands it to them.          *
*                                                                        *
*   A standing engine (rayengine --serve) is given a connection a master *
*   made (Attach) rather than making one, and may be held to some of its *
*   tasks (SetLimit), or none: the others finish the tiles they have and *
*   ask for no more until there is room.                                 *
*                                                                        *
*************************************************************************/
#ifndef __SOCKETTASKSLAVE_H__
#define __SOCKETTASKSLAVE_H__

#include "TaskSlave.h"
#include "WireProtocol.h"

#include "Threading/Mutex.h"

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <stdint.h>
#include <string>
#include <vector>

namespace IASLib
{
    class CSocket;
    class CSocketStream;
}

class CSocketTaskSlave : public CTaskSlave
{
    public:
        class CHeartbeat;
        class CWorker;

    protected:
        IASLib::CSocketStream  *m_pStream;      // for sending; owns the socket
        IASLib::CSocketStream  *m_pIn;          // for reading, on the engine's thread; shares it
        IASLib::CSocket        *m_pSocket;      // the stream's, for closing under a blocked read
        IASLib::CMutex          m_mutexSend;    // m_pStream, for sending, and closing
        std::atomic<CHeartbeat *> m_pHeartbeat;   // a worker may stop it (a test's hang) while the reader looks
        std::atomic<long long>  m_nLastSentMs;
        std::atomic<long long>  m_nLastHeardMs;
        std::atomic<int>        m_nIntervalMs;  // the master's heartbeat interval
        std::atomic<bool>       m_bWaiting;     // the reader is waiting for a message (in FromMaster)
        std::atomic<int>        m_nBusy;        // tasks tracing a tile; with none, and the reader waiting, the engine waits for the master
        int                     m_nTasks;       // tracing tasks (threads)
        uint32_t                m_nFromTask;    // the task the last tile FromMaster read is for
        RayWire::CDecoder       m_oDecoder;     // the scene from the master
        RayJson::SDataSet       m_oData;        // the files the master has sent, by key, for its scenes
        IASLib::CString         m_strLastError;
        std::mutex              m_mutexTurns;   // what follows, to m_bStopped
        std::condition_variable m_condTurns;
        int                     m_nLimit;       // tasks that may have a turn at once
        int                     m_nTurns;       // tasks that have one: a tile, or a request for it
        std::vector<char>       m_abTurn;       // by task: whether it has one
        std::vector<int>        m_anInbox;      // by task: what the reader has handed it that it hasn't taken
        bool                    m_bEnding;      // the master has stopped the engine, or gone
        bool                    m_bStopped;     // which: it has stopped it
        std::atomic<long long>  m_nTilesSent;   // so far, while RunEngine runs
        std::atomic<long long>  m_nRaysSent;

    public:
                            CSocketTaskSlave( void );
        virtual            ~CSocketTaskSlave( void );

            /// Connects to the master and says hello. With nRetrySeconds,
            /// keeps trying that long for the master to start listening.
        BOOL                Connect( const char *strHost, int nPort, int nRetrySeconds = 0 );
            /// Says hello over a connection that is already open, and takes
            /// it over.
        BOOL                Attach( IASLib::CSocket *pSocket );
            /// Has at most nLimit tasks (0: none) trace or ask for tiles at
            /// once; the others finish the tiles they have and wait. Tells
            /// the master. Before Attach, or then from any thread.
        void                SetLimit( int nLimit );
            /// Whether it is doing anything: tracing a tile, or reading a
            /// scene. If not, the master has nothing for it.
        bool                IsWorking( void ) const { return m_nBusy > 0 || ! m_bWaiting; }
            /// The master has stopped the engine, or its connection is gone:
            /// only tiles nobody waits for are still being traced. pbStopped
            /// gets which: true if it was stopped.
        bool                IsEnding( bool *pbStopped = NULL );
            /// Tiles and rays whose pixels have gone to the master so far
            /// (GetTilesTraced and GetRaysTraced are known at the end only).
        long long           GetTilesSent( void ) const { return m_nTilesSent; }
        long long           GetRaysSent( void ) const { return m_nRaysSent; }
            /// How many tasks (threads) to trace with, 1 to RAY_WIRE_MAX_TASKS.
            /// Set before Connect, whose hello tells the master.
        void                SetTasks( int nTasks );
        int                 GetTasks( void ) const { return m_nTasks; }

            /// Starts the tasks, then reads what the master sends and hands
            /// it to them until told to stop. FALSE if something failed.
        virtual BOOL        RunEngine( void );

            // One message from the master; a tile is for task m_nFromTask.
            // Requests and pixels from the CTaskSlave interface are task 0's.
        virtual EMessage    FromMaster( std::shared_ptr<CScene> &pScene, STile &oTile, uint32_t &nTrace );
        virtual BOOL        RequestWork( void );
        virtual BOOL        PixelsToMaster( uint32_t nTrace, const STile &oTile, const CRayCounts &oCounts, const std::vector<double> &anColors );

        const char         *GetLastError( void ) const { return (const char *)m_strLastError; }

            /// Stops sending heartbeats, as a hung engine would (for tests).
        void                StopHeartbeat( void );
            /// Closes the connection.
        void                Disconnect( void );
            /// Shuts the connection down under a blocked read (the socket
            /// stays until Disconnect).
        void                Shutdown( void );

            /// For the heartbeat thread: sends one if the line has been quiet,
            /// and closes the connection if the master has been silent too
            /// long while this waits for it. FALSE once it should stop.
        BOOL                Beat( void );

            /// Asks for a tile, and sends one's pixels, for task nTask (from
            /// that task's thread).
        virtual BOOL        RequestFor( uint32_t nTask );
        virtual BOOL        PixelsFor( uint32_t nTask, uint32_t nTrace, const STile &oTile, const CRayCounts &oCounts,
                                       const std::vector<double> &anColors );

    private:
        BOOL                Send( uint8_t nTag, const std::string &strPayload );
        BOOL                Hello( void );
            /// The reader hands task nTask something; the task takes it.
        void                Handed( uint32_t nTask );
        void                Taken( uint32_t nTask, bool bTile );

                            CSocketTaskSlave( const CSocketTaskSlave & );
        CSocketTaskSlave   &operator =( const CSocketTaskSlave & );
};

#endif
