/*************************************************************************
*   RayFarm                                                              *
*                                                                        *
*   How masters find the standing engines (rayengine --serve) on the     *
*   local network, with no list of hosts to keep.                        *
*                                                                        *
*   An engine says what it is in a small UDP message to the multicast    *
*   group 239.255.97.121, port 7998, and to each network's broadcast     *
*   address, for networks that drop multicast: every few seconds, and at *
*   once, to the asker alone, when a master asks. Neither passes a       *
*   router, and an engine answers nobody outside the networks it is on.  *
*   It is also a DNS-SD service, _rayengine._tcp (DnsSd.h), which other  *
*   programs can browse.                                                 *
*                                                                        *
*   An engine belongs to a farm, by name, and a master looks for the     *
*   engines of one, so two farms on one network stay apart. That keeps   *
*   them tidy, not safe: what a message says is only what someone on the *
*   network says.                                                        *
*                                                                        *
*   Messages are big-endian, like the wire's (WireProtocol.h), but have  *
*   a version of their own, so engines and masters of different releases *
*   can see each other and say so.                                       *
*                                                                        *
*************************************************************************/
#ifndef __FARM_H__
#define __FARM_H__

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <stdint.h>
#include <string>
#include <thread>
#include <vector>

#define RAY_FARM_PORT           7998
#define RAY_FARM_GROUP          "239.255.97.121"
#define RAY_FARM_DEFAULT        "default"
    // The most renders an engine may trace at once.
#define RAY_FARM_MOST_RENDERS   64
    // The longest farm name.
#define RAY_FARM_MAX_NAME       ((size_t)32)
    // The longest message, there or here: one packet on any network.
#define RAY_FARM_MAX_MESSAGE    ((size_t)1200)

namespace RayFarm
{
        /// A standing engine, as it describes itself.
    struct SEngine
    {
        std::string     strName;            // its machine's
        std::string     strFarm;
        std::string     strAddress;         // where it was heard from; not in the message
        int             nPort = 0;          // where it takes masters
        uint32_t        nVersion = 0;       // its RAY_WIRE_VERSION
        int             nThreads = 0;
        bool            bBusy = false;      // tracing for as many masters as it takes
        int             nRenders = 0;       // masters it traces for now
        int             nMostRenders = 1;   // and at most
        uint64_t        nMemory = 0;        // bytes the engine holds, its renders' processes with it
        uint64_t        nInstance = 0;      // a random number of its own, to know it by wherever it is heard
    };

        /// Whether strName can name a farm: 1 to 32 letters, digits, '-' and
        /// '_', the first not a '-' (which starts an option).
    bool        IsFarmName( const std::string &strName );

        /// A master's question, for the engines of a farm ("": of any).
    std::string EncodeQuery( const std::string &strFarm );
    bool        DecodeQuery( const std::string &strMessage, std::string &strFarm );
        /// An engine's description of itself. False for anything that isn't
        /// one, whole and in range.
    std::string EncodeEngine( const SEngine &oEngine );
    bool        DecodeEngine( const std::string &strMessage, SEngine &oEngine );

        /// One of this machine's IPv4 networks (addresses in host order).
    struct SNetwork
    {
        uint32_t        nAddress = 0;       // this machine's on it
        uint32_t        nMask = 0;
        bool            bLoopback = false;

        bool            Has( uint32_t nOther ) const { return ( nOther & nMask ) == ( nAddress & nMask ); }
        uint32_t        Broadcast( void ) const { return nAddress | ~nMask; }
    };
    std::vector<SNetwork> Networks( void );

        /// A UDP socket that shares its port with other programs' and sends
        /// to a group on each of this machine's networks.
    class CGroupSocket
    {
        protected:
            struct SHandle;
            std::unique_ptr<SHandle>    m_pHandle;
            uint32_t                    m_nGroup;
            int                         m_nPort;
            std::set<uint32_t>          m_anJoined;     // the networks (this machine's addresses) it listens to the group on

        public:
                        CGroupSocket( const char *strGroup, int nPort, int nHops );
                       ~CGroupSocket( void );
                /// Opens it on the group's port, to hear the group, or on any
                /// free one, to ask it things. False if it can't be.
            bool        Open( bool bOnGroupPort );
                /// Listens to the group on these networks too.
            void        Join( const std::vector<SNetwork> &aoNetworks );
                /// Sends to the group on each network, and to each one's
                /// broadcast address with bBroadcast.
            void        SendToGroup( const std::string &strMessage, const std::vector<SNetwork> &aoNetworks, bool bBroadcast );
            void        SendTo( const std::string &strMessage, uint32_t nAddress, int nPort );
                /// A message, if one comes within nWaitMs, and where from.
                /// False if none did, or it was over RAY_FARM_MAX_MESSAGE.
            bool        Receive( std::string &strMessage, uint32_t &nAddress, int &nPort, int nWaitMs );
    };

        /// Makes a standing engine known, from a thread of its own.
    class CAnnouncer
    {
        protected:
            std::function<SEngine( void )>  m_fnDescribe;
            uint32_t                        m_nOnly;        // the one address it serves on, or 0
            uint64_t                        m_nInstance;
            std::atomic<bool>               m_bStop;
            std::thread                     m_oThread;

            std::vector<SNetwork>           ServedNetworks( void ) const;
            void                            Run( void );

        public:
                /// fnDescribe says what the engine is now (its address and
                /// instance are filled in here); it is called from the
                /// announcer's thread. strBind is the one address the engine
                /// serves on, or empty.
                        CAnnouncer( const std::string &strBind, std::function<SEngine( void )> fnDescribe );
                       ~CAnnouncer( void ) { Stop(); }
            void        Start( void );
            void        Stop( void );
    };

        /// Looks for standing engines. Use it from one thread.
    class CFinder
    {
        protected:
            std::string                     m_strFarm;
            CGroupSocket                    m_oAsking;      // and what answers
            CGroupSocket                    m_oGroup;       // what engines say unasked
            CGroupSocket                    m_oDnsSd;
            bool                            m_bGroup;
            bool                            m_bDnsSd;
            std::set<uint64_t>              m_anHeard;

        public:
                /// For the engines of farm strFarm ("": of any).
            explicit    CFinder( const std::string &strFarm );
                /// False if this machine has no network to look on.
            bool        Open( void );
                /// Asks every engine to say what it is.
            void        Ask( void );
                /// An engine not heard before, if one is within nWaitMs.
            bool        Hear( SEngine &oEngine, int nWaitMs );
    };
}

#endif
