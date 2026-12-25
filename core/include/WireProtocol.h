/*************************************************************************
*   Wire protocol                                                        *
*                                                                        *
*   How a task master and a networked rayengine talk. Every message is   *
*                                                                        *
*       tag      1 byte (MsgTag.h)                                       *
*       length   4 bytes, big-endian                                     *
*       payload  length bytes                                            *
*                                                                        *
*   A connection opens with MESSAGE_HELLO from the engine: RAY_WIRE_     *
*   MAGIC and RAY_WIRE_VERSION, so an engine of another version is       *
*   turned away, then how many tracing tasks (threads) it runs, 32-bit   *
*   each, then the engine's name (its machine's, up to 64 bytes, for the *
*   master's status). The master counts each of them as a task of its own. Every     *
*   request, tile and pixels message begins with the task it is for or   *
*   from (32-bit, from 0), and the rest of it is as below. The engine    *
*   pulls its work:                                                      *
*                                                                        *
*       MESSAGE_DATA    master: a file the scene names by its key       *
*                       (RayJson::DataKey), its bytes as they are; the   *
*                       engine works out the key itself and keeps the    *
*                       file for the connection's life. Before a scene,  *
*                       the master sends each large file it names that   *
*                       the engine hasn't had yet.                       *
*       MESSAGE_SCENE   master: the scene as an SJSON packet (IASLib's   *
*                       compact binary JSON) of the scene file's JSON,   *
*                       unrounded, each one starting the stream afresh   *
*                       (sequence 0), so the master encodes it once for  *
*                       every engine. Files of 4 KB or more go as data   *
*                       messages, not in it. The engine reads it once,   *
*                       and each of its tasks answers with a request.    *
*       MESSAGE_FRAME   master: the scene the engine has steps to another *
*                       frame of its animation (CScene::SetFrame): the  *
*                       trace number, 32-bit, then the frame, a double. *
*                       Sent instead of the scene when it differs from  *
*                       the last only in its frame; the engine steps    *
*                       its copy once none of its tasks traces it, and  *
*                       each task answers with a request.               *
*       MESSAGE_REQUEST engine: ready for a tile (no payload)            *
*       MESSAGE_TILE    master: a tile to trace: the trace number, then  *
*                       left, top, width, height, step and skip, 32-bit  *
*                       each (step 1, skip 0: every pixel in it; see     *
*                       STile for a progressive pass's sparse tiles)     *
*       MESSAGE_PIXELS  engine: the traced tile: the same seven numbers, *
*                       the rays the tile cast, one 64-bit count for     *
*                       each kind in CRayCounts (camera first), then     *
*                       red, green, blue for each of the tile's pixels,  *
*                       row by row, as                                   *
*                       IEEE-754 doubles; with the scene's "passes" on, *
*                       then albedo, normal and depth (seven doubles)    *
*                       for each pixel. A request follows.               *
*       MESSAGE_STOP    master: the engine stops (no payload)            *
*       MESSAGE_HEARTBEAT  both ways, when nothing else has gone for a   *
*                       while: the master's carries how often it sends   *
*                       them, in milliseconds (32-bit), and an engine    *
*                       sends its own as often (no payload), even while  *
*                       it traces. The master drops an engine it hears   *
*                       nothing from for its heartbeat time (six times   *
*                       that), and an engine waiting for work gives up   *
*                       on a master as silent as long.                   *
*                                                                        *
*   A standing engine (rayengine --serve) is connected to by the master   *
*   instead, which then speaks first:                                    *
*                                                                        *
*       MESSAGE_GREETING master: RAY_WIRE_MAGIC, RAY_WIRE_VERSION, then  *
*                       the master's machine's name (up to 64 bytes). At *
*                       most RAY_WIRE_MAX_GREETING bytes, so an engine   *
*                       reads nothing large from a stranger.             *
*       MESSAGE_REFUSED engine: RAY_WIRE_MAGIC, its RAY_WIRE_VERSION and *
*                       why (ERefusal), 32-bit each, and it closes the   *
*                       connection. These two keep their form in every   *
*                       later version, so versions can tell each other   *
*                       apart.                                           *
*       MESSAGE_CHALLENGE engine: whether it wants the farm's key         *
*                       (FarmKey.h), 32-bit, and a random number of 32   *
*                       bytes, new for each connection.                  *
*       MESSAGE_ANSWER  master: a random number of its own, then its      *
*                       proof that it holds the key (zeros if the engine *
*                       doesn't want it), 32 bytes each, then what its   *
*                       render asks of the engine (STerms), which the    *
*                       proof vouches for too: its priority, 32-bit, and *
*                       the memory its scene takes the master, 64-bit.   *
*       MESSAGE_PROOF   engine: its own proof, 32 bytes, if it has a key. *
*                       A master with a key sends a scene to no engine   *
*                       on another machine without one. The engine's     *
*                       hello follows, and all goes on as above, or a    *
*                       refusal if it has no room for another render.    *
*       MESSAGE_SHARE   engine: how many of the tasks in its hello may   *
*                       trace at once, 32-bit, now it has other renders  *
*                       (or none again). Those over it finish their      *
*                       tiles and ask for no more until it grows.        *
*                                                                        *
*   All numbers are big-endian. Pixels are doubles, carried exactly, so  *
*   networked engines give the same image as threads. When the master    *
*   has no tile for a request it leaves it unanswered until it has one   *
*   (a lost engine's tile) or a new scene comes. The trace number tells  *
*   a new trace's pixels from a stopped one's. ToReadable turns a tile   *
*   or pixels message into JSON for reading. The master sends SJSON as   *
*   sender 1, an engine as sender 2.                                     *
*                                                                        *
*************************************************************************/
#ifndef __WIREPROTOCOL_H__
#define __WIREPROTOCOL_H__

#include "RayCounts.h"
#include "Globals.h"
#include "MsgTag.h"
#include "Streams/Stream.h"

#include "SJSON/Sjson.h"
#include "SceneJson.h"

#include <stdint.h>
#include <atomic>
#include <string>

#define RAY_WIRE_MAGIC          ((uint32_t)0x52415931)     // "RAY1"
#define RAY_WIRE_VERSION        ((uint32_t)18)    // 2: JSON scene; 3: SJSON scene, binary batches; 4: tiles; 5: a scene starts a fresh stream; 6: ray counts by kind; 7: glow and haze shadow rays; 8: passes after a tile's pixels; 9: heartbeats; 10: large files beside the scene; 11: several tasks an engine; 12: frames, and the engine's name; 13: subsurface ray counts; 14: messages up to 2 GiB; 15: a tile's step and skip (progressive passes); 16: greetings and refusals (standing engines); 17: the farm key; 18: a render's priority and memory, and its share of an engine
    // The longest name an engine's hello may carry.
#define RAY_WIRE_MAX_NAME       ((size_t)64)
    // The most bytes a greeting or a refusal may be.
#define RAY_WIRE_MAX_GREETING   ((uint32_t)256)
    // The most tasks one engine may run.
#define RAY_WIRE_MAX_TASKS      ((uint32_t)4096)
#define RAY_WIRE_DEFAULT_PORT   7997
    // A render's priority on a standing engine: what it is unless it says,
    // and the most.
#define RAY_FARM_PRIORITY       5
#define RAY_FARM_MOST_PRIORITY  10
    // How long a peer may be silent before it is given up on, by default,
    // and how many heartbeats go in that time.
#define RAY_WIRE_DEFAULT_HEARTBEAT_MS   30000
#define RAY_WIRE_HEARTBEATS_PER_TIMEOUT 6
    // The largest message: a little under 2 GiB, so a frame's length still
    // fits an int. A model file goes whole in one data message (the bust of
    // Nefertiti's OBJ is 845 MB).
#define RAY_WIRE_MAX_PAYLOAD    ((uint32_t)( 0x7FFFFFFFu - 16u ))

    // SJSON sender ids.
#define RAY_WIRE_MASTER_ID      1u
#define RAY_WIRE_ENGINE_ID      2u

#include "TileTracer.h"

#include <vector>

class CScene;

namespace IASLib
{
    class CJsonNode;
    class CSocket;
}

namespace RayWire
{
        /// Writes one message and flushes the stream.
    void        SendFrame( IASLib::CStream &oStream, uint8_t nTag, const std::string &strPayload );
        /// Reads one message. Returns false if the connection closed cleanly
        /// before a message began. Throws IASLib::CStreamException if the
        /// message is cut short or its length is not believable.
        // pnHeard, if given, is set to the time (NowMs) whenever a part of the
        // message arrives, so a large one (a model file) that takes longer
        // than a heartbeat to cross keeps its line counted as alive.
    bool        ReceiveFrame( IASLib::CStream &oStream, uint8_t &nTag, std::string &strPayload,
                              std::atomic<long long> *pnHeard = NULL );
        /// Reads one message of at most nMaxPayload bytes, all of it within
        /// nTimeoutMs, taking nothing after it off the socket. For a peer
        /// not known yet: false if it is late, closes, or sends more.
    bool        ReceiveSmallFrame( IASLib::CSocket &oSocket, uint8_t &nTag, std::string &strPayload, uint32_t nMaxPayload,
                                   int nTimeoutMs );

        /// Why a serving engine turns a master away.
    enum ERefusal
    {
        REFUSED_BUSY = 1,       // tracing for as many masters as it takes; ask again later
        REFUSED_VERSION = 2,    // another version of the protocol
        REFUSED_KEY = 3,        // the master didn't prove it holds the engine's farm key
        REFUSED_NO_KEY = 4,     // the engine has no farm key, so takes masters on its own machine only
        REFUSED_MEMORY = 5      // it hasn't the memory for this render beside its others; ask again later
    };

        /// A master's greeting to a serving engine. DecodeGreeting is false
        /// if it isn't one; nVersion may be another than this one's.
    std::string EncodeGreeting( const std::string &strName );
    bool        DecodeGreeting( const std::string &strPayload, uint32_t &nVersion, std::string &strName );
    std::string EncodeRefusal( ERefusal eWhy );
    bool        DecodeRefusal( const std::string &strPayload, uint32_t &nVersion, uint32_t &nWhy );
        /// A serving engine's challenge, and a master's answer. Each is false
        /// for anything but a whole one; the random numbers and the proof
        /// are RAY_FARM_NONCE_SIZE bytes (FarmKey.h).
    std::string EncodeChallenge( bool bWantsKey, const std::string &strNonce );
    bool        DecodeChallenge( const std::string &strPayload, bool &bWantsKey, std::string &strNonce );
    std::string EncodeAnswer( const std::string &strNonce, const std::string &strProof, const std::string &strTerms );
    bool        DecodeAnswer( const std::string &strPayload, std::string &strNonce, std::string &strProof, std::string &strTerms );

        /// What a render asks of a standing engine.
    struct STerms
    {
        int             nPriority = RAY_FARM_PRIORITY;  // its share of the engine, against others' (1 to RAY_FARM_MOST_PRIORITY)
        uint64_t        nMemory = 0;                    // bytes the master holds with the scene read
    };
    std::string EncodeTerms( const STerms &oTerms );
    bool        DecodeTerms( const std::string &strTerms, STerms &oTerms );
        /// How many of an engine's tasks may trace at once.
    std::string EncodeShare( uint32_t nShare );
    bool        DecodeShare( const std::string &strPayload, uint32_t &nShare );
        /// This machine's name, for a hello or a greeting; empty if unknown.
    std::string MachineName( void );

        /// strName says which engine it is (its machine's name), for the
        /// master's status; up to RAY_WIRE_MAX_NAME bytes.
    std::string EncodeHello( uint32_t nTasks = 1, const std::string &strName = std::string() );
        /// False if the hello isn't from an engine of this version; nTasks
        /// gets how many tasks it runs (1 to RAY_WIRE_MAX_TASKS).
    bool        DecodeHello( const std::string &strPayload, uint32_t &nTasks );
    bool        DecodeHello( const std::string &strPayload, uint32_t &nTasks, std::string &strName );
        /// A frame message: the trace it starts and the frame to step to.
    std::string EncodeFrame( uint32_t nTrace, double dFrame );
    bool        DecodeFrame( const std::string &strPayload, uint32_t &nTrace, double &dFrame );
        /// A request, tile or pixels message for one of an engine's tasks:
        /// the task, then strPayload.
    std::string ForTask( uint32_t nTask, const std::string &strPayload );
        /// Takes the task off the front of such a message. False if it is
        /// too short.
    bool        TaskOf( std::string &strPayload, uint32_t &nTask );
    std::string EncodeHeartbeat( uint32_t nIntervalMs );
        /// False if the payload isn't a master's heartbeat.
    bool        DecodeHeartbeat( const std::string &strPayload, uint32_t &nIntervalMs );
    std::string EncodeTile( uint32_t nTrace, const STile &oTile );
    bool        DecodeTile( const std::string &strPayload, uint32_t &nTrace, STile &oTile );
    std::string EncodePixels( uint32_t nTrace, const STile &oTile, const CRayCounts &oCounts, const std::vector<double> &anColors );
        /// False if the payload isn't a whole tile of pixels.
    bool        DecodePixels( const std::string &strPayload, uint32_t &nTrace, STile &oTile, CRayCounts &oCounts,
                              std::vector<double> &anColors );
        /// A tile or pixels message as indented JSON, for reading; empty if
        /// the payload isn't a valid one.
    std::string ToReadable( uint8_t nTag, const std::string &strPayload );

        /// One direction of a connection, sending. The scene is an SJSON
        /// stream packet, which depends on the packets before it on the same
        /// connection, so each encoder sends, in order, to one CDecoder.
    class CEncoder
    {
        public:
            explicit            CEncoder( unsigned nSenderId );

                /// The scene's packet; the large files it names go into
                /// oData, to be sent as MESSAGE_DATA before it.
            std::string         Scene( CScene &oScene, RayJson::SDataSet &oData );
                /// Any JSON document. Returns false if it can't be encoded.
            bool                Encode( const IASLib::CJsonNode &oDocument, std::string &strPacket );

        private:
            IASLib::CSjson      m_oSjson;

                                CEncoder( const CEncoder & );
            CEncoder           &operator =( const CEncoder & );
    };

        /// One direction of a connection, receiving. Each returns false if
        /// the packet can't be decoded or isn't the document expected.
    class CDecoder
    {
        public:
                                CDecoder( unsigned nOwnId, unsigned nPeerId );

                /// Reads a scene, taking the files it names from oData.
            bool                Scene( const std::string &strPacket, CScene &oScene, const RayJson::SDataSet &oData );
                /// Any SJSON packet as a JSON tree, which the caller owns; NULL
                /// on error. Readable with toPrettyString().
            IASLib::CJsonNode  *Decode( const std::string &strPacket );
                /// Why the last packet couldn't be read.
            const std::string  &GetError( void ) const { return m_strError; }

        private:
            IASLib::CSjson      m_oSjson;
            unsigned            m_nPeerId;
            std::string         m_strError;

                                CDecoder( const CDecoder & );
            CDecoder           &operator =( const CDecoder & );
    };
}

#endif // __WIREPROTOCOL_H__
