/*************************************************************************
*   CService                                                             *
*                                                                        *
*   A standing engine (rayengine --serve): waits for masters to connect, *
*   and traces for a few at once, each render in a process of its own    *
*   (Worker.h), which the system clears away with everything in it. The  *
*   service itself reads only a master's greeting, never a scene.        *
*                                                                        *
*   Renders share the engine's threads in proportion to the priority     *
*   each master gives (Allot). Each process has every thread, and the    *
*   service tells it how many may trace as renders come, end, run out of *
*   work or find some. Another render is taken only if the machine has   *
*   the memory for it too (HasRoom).                                     *
*                                                                        *
*   A master must prove it holds the farm's key (FarmKey.h) before the   *
*   engine does anything for it; an engine without a key takes masters   *
*   on its own machine only.                                             *
*                                                                        *
*   One master too many is told so, and asks again. What a               *
*   render writes to disk goes into a directory made for it and removed  *
*   with it; directories an engine that crashed left are removed when    *
*   the next one starts on its port.                                     *
*                                                                        *
*************************************************************************/
#ifndef __RAYENGINE_SERVICE_H__
#define __RAYENGINE_SERVICE_H__

#include "Farm.h"
#include "FarmKey.h"
#include "WireProtocol.h"

#include <atomic>
#include <condition_variable>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace IASLib
{
    class CServerSocket;
    class CSocket;
}

struct SServiceOptions
{
    int             nPort = RAY_WIRE_DEFAULT_PORT;    // 0: any free one
    std::string     strFarm = RAY_FARM_DEFAULT;     // the farm it belongs to
    CFarmKey        oKey;                   // what masters must hold; none: only masters on this machine
    bool            bAnnounce = true;       // make it known on the local network
    std::string     strBind;                // the address to listen on; empty: every one
    int             nThreads = 1;
    int             nMostRenders = 4;       // that it traces at once
    int             nMaxLoad = 0;           // percent of the CPU others may use before it pauses; 0: any
    bool            bLockMemory = false;
    std::string     strScratch;             // where its directory goes; empty: the system's temporary directory
};

class CService
{
    public:
        class CWorkerProcess;

    protected:
            // A render, from its admission until its process has ended.
        struct SRender
        {
            std::string                     strMaster;
            RayWire::STerms                 oTerms;
            std::unique_ptr<CWorkerProcess> pWorker;            // once it has started
            long long                       nBytes = 0;         // the memory its process holds
            bool                            bWorking = true;    // or its master has nothing for it now
            int                             nShare = 0;         // the threads it may trace with
        };

        struct SVisit
        {
            std::thread         oThread;
            std::atomic<bool>   bDone{ false };
            IASLib::CSocket    *pSocket = NULL;     // while the greeting is read (m_mutex)
        };

        SServiceOptions                         m_oOptions;
        std::unique_ptr<IASLib::CServerSocket>  m_pServer;
        std::filesystem::path                   m_oScratch;     // this engine's own directory
        std::thread                             m_oAcceptor;
        std::unique_ptr<RayFarm::CAnnouncer>    m_pAnnouncer;
        std::vector<std::unique_ptr<SVisit>>    m_apVisits;     // the acceptor's thread only, until Stop
        std::atomic<bool>                       m_bStop;
        std::mutex                              m_mutex;        // what follows
        std::condition_variable                 m_condFree;     // a render has ended, or the service is to
        std::vector<std::shared_ptr<SRender>>   m_apRenders;
        int                                     m_nRenders;     // so far, to name their directories
        bool                                    m_bPaused;      // other work needs the machine (nMaxLoad)
        double                                  m_dEndedSeconds;    // CPU time of the renders that have ended
        std::thread                             m_oWatcher;     // of the load, with nMaxLoad

        void            Accept( void );
        void            Visit( SVisit &oVisit, IASLib::CSocket *pSocket );
            /// Whether a master that greeted the engine may use it: says why
            /// not, to it and in the log. oTerms gets what its render asks.
        bool            Admit( IASLib::CSocket *pSocket, const std::string &strMaster, RayWire::STerms &oTerms );
            /// Whether it can take one more render. Hold m_mutex.
        bool            HasRoom( const RayWire::STerms &oTerms, RayWire::ERefusal &eWhy ) const;
            /// Shares the threads out among the renders, and tells those
            /// whose share changed. Hold m_mutex.
        void            Allot( void );
        void            WatchLoad( void );
        void            Render( IASLib::CSocket *pSocket, SRender &oRender );
        void            Reap( bool bAll );
            /// What it says of itself on the network.
        RayFarm::SEngine Describe( void );
        bool            MakeScratch( std::string &strError );

    public:
        explicit        CService( const SServiceOptions &oOptions );
                       ~CService( void );

            /// Starts listening. False, with why, if it can't.
        bool            Start( std::string &strError );
            /// Stops a render that is going on, and removes its files.
        void            Stop( void );
        int             GetPort( void ) const { return m_oOptions.nPort; }

            /// A line in the log (standard output), with the time unless the
            /// system's journal adds its own.
        static void     Log( const char *strFormat, ... );

    private:
                        CService( const CService & );
        CService       &operator =( const CService & );
};

#endif
