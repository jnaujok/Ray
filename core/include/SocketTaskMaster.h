/*************************************************************************
*   CSocketTaskMaster                                                    *
*                                                                        *
*   Traces with rayengine processes that connect over TCP, on this       *
*   machine or any other. This takes the place of the original PVM       *
*   master: instead of pvm_spawn, the engines are started separately     *
*   (raythrower --spawn starts local ones) and connect to the port.      *
*                                                                        *
*   An engine may run several tasks (rayengine -N, threads tracing one   *
*   copy of the scene); each counts as a task here, so tiles, time       *
*   limits and SpawnTasks' count go by task, and an engine that drops    *
*   out gives back every task's tiles.                                   *
*                                                                        *
*   SpawnTasks waits for the first engines; after that the master keeps  *
*   listening, and an engine that connects later gets the scene and      *
*   starts asking for tiles, even in the middle of a trace. An engine    *
*   that drops out has its unfinished tiles handed to the others.        *
*                                                                        *
*   An engine that hangs, or a machine that drops off the network,       *
*   without closing its connection is caught two ways. A heartbeat goes  *
*   to each engine whenever the line has been quiet for a sixth of the   *
*   heartbeat time (SetHeartbeat; 30 seconds unless set), and engines    *
*   send their own, even while tracing: an engine heard nothing from for *
*   the heartbeat time is dropped, and its tiles go to the others. And   *
*   each tile has a time limit (CTaskMaster::SetTileLimit; on here, 60   *
*   seconds at least): an engine that still answers but never sends a    *
*   tile back has it traced by another.                                  *
*                                                                        *
*************************************************************************/

#ifndef __SOCKETTASKMASTER_H__
#define __SOCKETTASKMASTER_H__

#include "TaskMaster.h"
#include "SceneJson.h"
#include "WireProtocol.h"
#include "Threading/Mutex.h"

#include <atomic>
#include <string>
#include <vector>

namespace IASLib
{
    class CServerSocket;
    class CSocket;
}

class CSocketTaskMaster : public CTaskMaster
{
    public:
        class CConnection;
        class CAcceptor;
        class CHeartbeat;

    protected:
        int                         m_nPort;
        int                         m_nAcceptTimeoutMs;
        IASLib::CServerSocket      *m_pServer;
        IASLib::CMutex              m_mutexConnections;
        std::vector<CConnection *>  m_apConnections;    // by task (an engine's tasks share one); only ever added to during a run
        CAcceptor                  *m_pAcceptor;
        CHeartbeat                 *m_pHeartbeat;
        int                         m_nHeartbeatMs;     // silence before an engine is dropped
        std::atomic<bool>           m_bClosing;
            // The scene as an SJSON packet, encoded once a trace from a
            // fresh stream (sequence 0, so a receiver starts afresh too) and
            // sent to every engine alike.
        std::string                 m_strScenePacket;
        RayJson::SDataSet           m_oSceneData;       // the large files it names, sent beside it
        uint32_t                    m_nScenePacketTrace = 0;

            /// Reads a new engine's hello and adds it. Returns its first
            /// task's number (nTasks gets how many it runs, numbered on from
            /// that), or -1 if it isn't a rayengine of this version.
        int             AddConnection( IASLib::CSocket *pSocket, int &nTasks );
            /// Every connection, once each.
        std::vector<CConnection *> Connections( void );
        CConnection    *GetConnection( int nTask );

        virtual BOOL    SceneToTask( int nTask, CScene &oScene );
        virtual BOOL    TileToTask( int nTask, uint32_t nTrace, const STile &oTile );
        virtual BOOL    FrameToTask( int nTask, FLT nFrame );
            /// An engine is numbered by its first task, and named by its
            /// hello (its machine) and address.
        virtual int     EngineOf( int nTask ) const;
        virtual std::string EngineName( int nEngine ) const;
        virtual int     EngineTasks( int nEngine ) const;
            /// Engines can join late, so a trace waits for one as long as
            /// SpawnTasks waits for each.
        virtual int     JoinWaitMs( void ) const { return m_nAcceptTimeoutMs; }

    public:
            /// nPort 0 picks any free port (GetPort() says which once
            /// listening). nAcceptTimeoutSeconds is how long SpawnTasks
            /// waits for each engine to connect.
                        CSocketTaskMaster( int nPort = RAY_WIRE_DEFAULT_PORT, int nAcceptTimeoutSeconds = 60 );
        virtual        ~CSocketTaskMaster( void );

            /// Opens the listening socket. SpawnTasks does this if needed;
            /// call it first to start engines only once the port is open.
        BOOL            Listen( void );
        int             GetPort( void ) const { return m_nPort; }
            /// How long an engine may be silent before it is dropped (its
            /// tiles going to the others); heartbeats go six times as
            /// often. Set before SpawnTasks.
        void            SetHeartbeat( int nMilliseconds ) { if ( nMilliseconds > 0 ) m_nHeartbeatMs = nMilliseconds; }
        int             GetHeartbeat( void ) const { return m_nHeartbeatMs; }
            /// For the heartbeat thread: beats and drops silent engines.
        void            Beat( void );

            /// Waits for nTasksToSpawn engines to connect and say hello, then
            /// keeps accepting more in the background.
        virtual BOOL    SpawnTasks( int nTasksToSpawn );
        virtual BOOL    EndTasks( void );

    private:
                        CSocketTaskMaster( const CSocketTaskMaster & );
        CSocketTaskMaster &operator =( const CSocketTaskMaster & );
};

#endif
