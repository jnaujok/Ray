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
*   Or the master connects to standing engines (rayengine --serve) at    *
*   addresses it is given (AddEngine), a thread for each: one that is    *
*   full of other renders is asked again until it has room, and one      *
*   that is lost is connected to again. The trace starts with those that *
*   answer first, and the others join it as they come. FindEngines has   *
*   it look for them on the local network too (Farm.h), all through the  *
*   trace. The two prove to each other that they hold the farm's key     *
*   (SetFarmKey, FarmKey.h) before a scene is sent.                      *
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
#include "FarmKey.h"
#include "SceneJson.h"
#include "WireProtocol.h"
#include "Threading/Mutex.h"

#include <atomic>
#include <mutex>
#include <string>
#include <vector>

namespace IASLib
{
    class CServerSocket;
    class CSocket;
}

    // What to render with on a farm, for a program that has it as a setting
    // (the editor, RayCore).
struct SFarmRequest
{
    std::string     strFarm;            // the farm's name; empty: RAY_FARM_DEFAULT
    std::string     strEngines;         // engines to ask besides those found on the network, as in RAY_ENGINES
    std::string     strKeyFile;         // the farm key's file; empty: this user's, or the machine's
    int             nPriority = 0;      // 1 to RAY_FARM_MOST_PRIORITY; 0: RAY_FARM_PRIORITY

    bool operator ==( const SFarmRequest &oOther ) const
    {
        return strFarm == oOther.strFarm && strEngines == oOther.strEngines && strKeyFile == oOther.strKeyFile &&
               nPriority == oOther.nPriority;
    }
};

class CSocketTaskMaster : public CTaskMaster
{
    public:
        class CConnection;
        class CAcceptor;
        class CHeartbeat;
        class CDialer;
        class CSeeker;
        class CResolver;

    protected:
        int                         m_nPort;
        int                         m_nAcceptTimeoutMs;
        IASLib::CServerSocket      *m_pServer;
        IASLib::CMutex              m_mutexConnections;
        std::vector<CConnection *>  m_apConnections;    // by task (an engine's tasks share one); only ever added to during a run
        CAcceptor                  *m_pAcceptor;
        CHeartbeat                 *m_pHeartbeat;
        std::mutex                  m_mutexDialers;     // m_apDialers, which the seeker adds to
        std::vector<CDialer *>      m_apDialers;        // one for each standing engine
            // A name whose every address is an engine's (AddName).
        struct SName
        {
            std::string     strHost;
            int             nPort;
            bool            bFound;     // it had an address when last looked up
        };
        std::vector<SName>          m_aoNames;          // fixed while tasks run, but for bFound (m_mutexDialers)
        CSeeker                    *m_pSeeker;
        CResolver                  *m_pResolver;
        bool                        m_bSeek;            // FindEngines was called
        std::string                 m_strFarm;          // whose engines to look for
        CFarmKey                    m_oKey;             // the standing engines' farm key
        std::string                 m_strKeyNote;       // why there is none, if there is more to say
        int                         m_nPriority;        // the render's, on standing engines
        int                         m_nFindMs;          // how long to look with nothing to wait for (0: the whole timeout)
        bool                        m_bSharedProcess;   // this process holds much besides the scene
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
            /// that), or -1 if it isn't a rayengine of this version. pstrHello
            /// is the hello if it has been read already; with bPost the
            /// tasks are posted as joined.
        int             AddConnection( IASLib::CSocket *pSocket, int &nTasks, const std::string *pstrHello = NULL,
                                       bool bPost = false );
            /// Adds a standing engine, unless it is there already; with
            /// bStart, connects to it at once. With bNamed, it is one a name
            /// gave, just now.
        void            AddDialer( const std::string &strHost, int nPort, bool bStart, bool bNamed = false );
            /// Whether engines can turn up that aren't known yet.
        bool            IsLooking( void ) const { return m_bSeek || ! m_aoNames.empty(); }
            /// Waits for standing engines: SpawnTasks when there are any.
        BOOL            GatherEngines( int nTasksWanted );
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
        virtual int     EngineShare( int nEngine ) const;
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

            /// Has SpawnTasks connect to the standing engine (rayengine
            /// --serve) at strHost:nPort. Any number; call before SpawnTasks.
        void            AddEngine( const std::string &strHost, int nPort );
            /// Has SpawnTasks look the name strHost up, connect to the engine
            /// at port nPort of every address it has, and go on looking it up
            /// until EndTasks, for engines that come and go: a name that a
            /// cluster keeps (a headless Service of Kubernetes, AWS Cloud
            /// Map) for as many as there are. Call before SpawnTasks.
        void            AddName( const std::string &strHost, int nPort );
            /// AddEngine or AddName, as text has it: "host", "host:port",
            /// "dns:name" or "dns:name:port". False if it is none of them.
        bool            AddAddress( const std::string &strText );
            /// Has SpawnTasks look on the local network for the standing
            /// engines of farm strFarm, and go on looking until EndTasks.
            /// Call before SpawnTasks.
        void            FindEngines( const std::string &strFarm );
            /// The key standing engines ask for and prove they hold. Without
            /// one, only engines on this machine that have none either will
            /// do; strNote is added to what an engine that wants one is
            /// said to. Call before SpawnTasks.
        void            SetFarmKey( const CFarmKey &oKey, const std::string &strNote = std::string() )
                            { m_oKey = oKey; m_strKeyNote = strNote; }
            /// The render's priority on standing engines, 1 to
            /// RAY_FARM_MOST_PRIORITY (RAY_FARM_PRIORITY unless set): an
            /// engine with several renders shares its threads among them in
            /// these proportions. Call before SpawnTasks.
        void            SetPriority( int nPriority ) { m_nPriority = nPriority; }
            /// The memory an engine with other renders keeps free for this
            /// one is what this process holds, which is mostly the scene. In
            /// a process that holds much else (Unreal's editor), call this
            /// before SpawnTasks: the engine then asks only that some is free.
        void            SetSharedProcess( void ) { m_bSharedProcess = true; }
            /// Adds the standing engines a list names, each as AddAddress has
            /// it, with spaces or commas between. False, with why, if one isn't.
        bool            AddEngines( const std::string &strList, std::string &strError );
            /// Everything SpawnTasks( 0 ) needs to trace on a farm: its
            /// engines on the network, those oRequest and RAY_ENGINES name,
            /// the key and the priority. SpawnTasks then gives up within
            /// two seconds if there is no engine to wait for. FALSE if
            /// a setting is no good (GetLastError says which).
        BOOL            UseFarm( const SFarmRequest &oRequest );
            /// How many engines are tracing for this master, and how many
            /// threads they give it.
        void            CountEngines( int &nEngines, int &nThreads );
            /// How each standing engine that isn't tracing for this master
            /// stands: "host:port: why".
        std::vector<std::string> EngineProblems( void );
            /// Reads a "host", "host:port" or "[IPv6 address]:port"; the port
            /// is left as it is if there is none. False if it isn't one.
        static bool     ParseAddress( const std::string &strText, std::string &strHost, int &nPort );

            /// Waits for nTasksToSpawn engines to connect and say hello, then
            /// keeps accepting more in the background. With standing engines
            /// (AddEngine), 0 is as many as answer: it waits for each to
            /// answer or a second, whichever is sooner (the whole second
            /// with FindEngines or AddName), then for the first;
            /// and it listens for others only if Listen was called.
        virtual BOOL    SpawnTasks( int nTasksToSpawn );
        virtual BOOL    EndTasks( void );

    private:
                        CSocketTaskMaster( const CSocketTaskMaster & );
        CSocketTaskMaster &operator =( const CSocketTaskMaster & );
};

#endif
