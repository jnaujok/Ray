/*************************************************************************
*   driver_test                                                          *
*                                                                        *
*   Ray's render driver (ray_render): what crosses the wire, how engines *
*   and masters find each other, the farm key, the choice of device, and *
*   tasks that share a picture, come and go, hang or fail. The scene     *
*   library's own checks are in format_test and shared_test.             *
*                                                                        *
*   driver_test <scenes directory>                                       *
*   driver_test --engines <scenes directory> <output directory>          *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#include "Globals.h"
#include "DnsSd.h"
#include "Farm.h"
#include "FarmKey.h"
#include "ImageFile.h"
#include "MsgTag.h"
#include "Passes.h"
#include "RenderBackend.h"
#include "Scene.h"
#include "SceneJson.h"
#include "SocketTaskMaster.h"
#include "SocketTaskSlave.h"
#include "ThreadTaskMaster.h"
#include "TileTracer.h"
#include "WireProtocol.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <atomic>
#include <chrono>
#include <random>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

#include "TestScenes.h"

static int g_nFailures = 0;

static void Check( bool bCondition, const char *strWhat )
{
    if ( ! bCondition )
    {
        fprintf( stderr, "FAILED: %s\n", strWhat );
        g_nFailures++;
    }
}

    // What engines and masters say to find each other (Farm.h, DnsSd.h).
static void FarmChecks( void )
{
    RayFarm::SEngine    oEngine, oRead;
    std::string         strFarm;
    bool                bUnicast = false;

    oEngine.strName = "render1";
    oEngine.strFarm = "shop-2";
    oEngine.nPort = 7997;
    oEngine.nVersion = RAY_WIRE_VERSION;
    oEngine.nThreads = 16;
    oEngine.bBusy = true;
    oEngine.nRenders = 3;
    oEngine.nMostRenders = 3;
    oEngine.nMemory = 5000000000ULL;
    oEngine.nInstance = 0x123456789ABCDEF0ULL;

    auto Same = [ & ]
    {
        return oRead.strName == oEngine.strName && oRead.strFarm == oEngine.strFarm && oRead.nPort == oEngine.nPort &&
               oRead.nVersion == oEngine.nVersion && oRead.nThreads == oEngine.nThreads && oRead.bBusy && oRead.nMemory == oEngine.nMemory &&
               oRead.nRenders == oEngine.nRenders && oRead.nMostRenders == oEngine.nMostRenders &&
               oRead.nInstance == oEngine.nInstance;
    };

    Check( RayFarm::IsFarmName( "Shop_2" ) && ! RayFarm::IsFarmName( "" ) && ! RayFarm::IsFarmName( "-q" ) &&
           ! RayFarm::IsFarmName( "scene.ray" ) && ! RayFarm::IsFarmName( std::string( 33, 'a' ) ), "farm names are told from others" );
    Check( RayFarm::DecodeQuery( RayFarm::EncodeQuery( "shop-2" ), strFarm ) && strFarm == "shop-2" &&
           RayFarm::DecodeQuery( RayFarm::EncodeQuery( "" ), strFarm ) && strFarm.empty(), "a question for engines reads back" );

    std::string strMessage = RayFarm::EncodeEngine( oEngine );
    std::string strPacket = RayDnsSd::EncodeEngine( oEngine, { 0x7F000001, 0x0A000001 }, NULL, false );
    std::string strAsked = RayDnsSd::EncodeQuery();
    std::string strAnswer = RayDnsSd::EncodeEngine( oEngine, { 0x7F000001 }, &strAsked, false );

    Check( RayFarm::DecodeEngine( strMessage, oRead ) && Same(), "an engine's description reads back" );
    Check( RayFarm::DecodeEngine( strMessage + "more", oRead ) && Same(), "a later release's longer one does too" );
    Check( RayDnsSd::DecodeEngine( strPacket, oRead ) && Same() && RayDnsSd::DecodeEngine( strAnswer, oRead ) && Same() &&
           strPacket.size() <= RAY_FARM_MAX_MESSAGE, "its DNS-SD records read back" );
    Check( RayDnsSd::IsForEngine( strAsked, oEngine, bUnicast ) && bUnicast && ! RayDnsSd::IsForEngine( strPacket, oEngine, bUnicast ),
           "a DNS-SD question is told from an answer" );
    Check( ! RayDnsSd::DecodeEngine( RayDnsSd::EncodeEngine( oEngine, {}, NULL, true ), oRead ), "an engine that is going isn't there" );

        // None of these is whole, or in range.
    bool        bRefused = true;
    std::string strLoop( "\0\0\x84\0\0\0\0\x01\0\0\0\0\xC0\x0C\0\x10\0\x01\0\0\0\x78\0\0", 24 );

        // (But for one cut just where an engine before 1.7.1 ends it.)
    for ( size_t nSize = 0; nSize < strMessage.size(); nSize++ )
        bRefused = bRefused && RayFarm::DecodeEngine( strMessage.substr( 0, nSize ), oRead ) == ( nSize == strMessage.size() - 8 );
    for ( size_t nSize = 0; nSize < strPacket.size(); nSize++ )
        (void)RayDnsSd::DecodeEngine( strPacket.substr( 0, nSize ), oRead );
    oEngine.nPort = 0;
    bRefused = bRefused && ! RayFarm::DecodeEngine( RayFarm::EncodeEngine( oEngine ), oRead );
    oEngine.nPort = 7997;
    oEngine.nThreads = 1000000;
    bRefused = bRefused && ! RayFarm::DecodeEngine( RayFarm::EncodeEngine( oEngine ), oRead );
    Check( bRefused && ! RayDnsSd::DecodeEngine( strLoop, oRead ), "a cut or impossible description is refused, and a name that goes round" );

        // Spoiled at random, for the sanitizers to watch.
    std::minstd_rand oRandom( 1 );

    for ( int nTry = 0; nTry < 20000; nTry++ )
    {
        std::string strSpoiled = ( nTry & 1 ) ? strPacket : strMessage;

        for ( int nByte = 0; nByte < 4; nByte++ )
            strSpoiled[ oRandom() % strSpoiled.size() ] = (char)oRandom();
        (void)RayDnsSd::DecodeEngine( strSpoiled, oRead );
        (void)RayDnsSd::IsForEngine( strSpoiled, oEngine, bUnicast );
        (void)RayFarm::DecodeEngine( strSpoiled, oRead );
    }
}

static void WireChecks( void )
{
    const double        adValues[] = { 0.0, 0.1, -3.141592653589793, 1e-300, 6.02214076e23, 2.0 / 3.0, 1e100, -7.25, NAN };
    const int           nValues = (int)( sizeof( adValues ) / sizeof( adValues[ 0 ] ) );
    STile               oTile = { 64, 96, 7, 5 };
    STile               oRead;
    uint32_t            nTrace = 0;
    CRayCounts          oCounts, oReadCounts;
    std::vector<double> anColors, anRead;

    for ( int nKind = 0; nKind < CRayCounts::KINDS; nKind++ )
        oCounts.anCounts[ nKind ] = 0x123456789ull * (uint64_t)( nKind + 1 );

    uint32_t nHelloTasks = 0;

    Check( RayWire::DecodeHello( RayWire::EncodeHello( 16 ), nHelloTasks ) && nHelloTasks == 16, "the hello reads back, with its tasks" );
    Check( ! RayWire::DecodeHello( RayWire::EncodeHello( 0 ), nHelloTasks ), "a hello with no tasks is refused" );

        // A master's greeting to a standing engine, and the engine's refusal.
    std::string strGreeting = RayWire::EncodeGreeting( std::string( "box\x1b[2J" ) + std::string( 200, 'x' ) );
    std::string strMaster;
    uint32_t    nVersion = 0, nWhy = 0;

    Check( RayWire::DecodeGreeting( strGreeting, nVersion, strMaster ) && nVersion == RAY_WIRE_VERSION &&
           strMaster.size() == RAY_WIRE_MAX_NAME && strMaster.compare( 0, 7, "box?[2J" ) == 0 && strGreeting.size() <= RAY_WIRE_MAX_GREETING,
           "a greeting reads back, its name cut to length and made printable" );
    Check( ! RayWire::DecodeGreeting( strGreeting.substr( 0, 7 ), nVersion, strMaster ) &&
           ! RayWire::DecodeGreeting( "GET / HTTP/1.0", nVersion, strMaster ), "what isn't a greeting isn't read as one" );
    Check( RayWire::DecodeRefusal( RayWire::EncodeRefusal( RayWire::REFUSED_BUSY ), nVersion, nWhy ) && nVersion == RAY_WIRE_VERSION &&
           nWhy == RayWire::REFUSED_BUSY && ! RayWire::DecodeRefusal( std::string( 11, '\0' ), nVersion, nWhy ),
           "a refusal reads back" );

        // The farm's key: HMAC-SHA-256 against RFC 4231's cases 1, 2 and 6,
        // the challenge and the answer, and proofs that only fit once.
    auto Hex = []( const std::string &strBytes )
    {
        std::string strHex;

        for ( unsigned char chByte : strBytes )
        {
            char achHex[ 3 ];

            snprintf( achHex, sizeof( achHex ), "%02x", (unsigned)chByte );
            strHex += achHex;
        }
        return strHex;
    };

    Check( Hex( CFarmKey::Hmac( std::string( 20, '\x0b' ), "Hi There" ) ) ==
               "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7" &&
           Hex( CFarmKey::Hmac( "Jefe", "what do ya want for nothing?" ) ) ==
               "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843" &&
           Hex( CFarmKey::Hmac( std::string( 131, '\xaa' ), "Test Using Larger Than Block-Size Key - Hash Key First" ) ) ==
               "60e431591ee0b67f0d8a26aacbf5b77f8e0bc6213728c5140546040f0ee37f54",
           "HMAC-SHA-256 gives RFC 4231's results" );

    std::string strKeyFile = "format_test_farm.key", strOtherFile = "format_test_other.key";
    std::string strWrong, strProof, strRead;
    std::string strEngineNonce = CFarmKey::Nonce(), strMasterNonce = CFarmKey::Nonce();
    CFarmKey    oKey, oSameKey, oOtherKey, oNoKey;
    bool        bWantsKey = false;

    remove( strKeyFile.c_str() );
    remove( strOtherFile.c_str() );
    Check( CFarmKey::Write( strKeyFile, strWrong ) && CFarmKey::Write( strOtherFile, strWrong ) &&
           oKey.Read( strKeyFile, strWrong ) && oSameKey.Read( strKeyFile, strWrong ) && oOtherKey.Read( strOtherFile, strWrong ),
           "farm keys are made and read" );
    Check( ! CFarmKey::Write( strKeyFile, strWrong ), "a farm key there already is left alone" );
    strProof = oKey.Prove( CFarmKey::MASTER, strEngineNonce, strMasterNonce, "more" );
    Check( oSameKey.Check( strProof, CFarmKey::MASTER, strEngineNonce, strMasterNonce, "more" ), "a farm key's proof is good to one that holds it" );
    Check( ! oOtherKey.Check( strProof, CFarmKey::MASTER, strEngineNonce, strMasterNonce, "more" ) &&
           ! oNoKey.Check( oNoKey.Prove( CFarmKey::MASTER, strEngineNonce, strMasterNonce ), CFarmKey::MASTER, strEngineNonce, strMasterNonce ) &&
           ! oSameKey.Check( strProof, CFarmKey::ENGINE, strEngineNonce, strMasterNonce, "more" ) &&
           ! oSameKey.Check( strProof, CFarmKey::MASTER, CFarmKey::Nonce(), strMasterNonce, "more" ) &&
           ! oSameKey.Check( strProof, CFarmKey::MASTER, strEngineNonce, strMasterNonce, "less" ) &&
           ! oSameKey.Check( strProof.substr( 1 ), CFarmKey::MASTER, strEngineNonce, strMasterNonce, "more" ) &&
           ! oSameKey.Check( std::string(), CFarmKey::MASTER, strEngineNonce, strMasterNonce, "more" ),
           "and to no other key, side, connection or message" );
    Check( RayWire::DecodeChallenge( RayWire::EncodeChallenge( true, strEngineNonce ), bWantsKey, strRead ) && bWantsKey &&
           strRead == strEngineNonce && ! RayWire::DecodeChallenge( std::string( 35, '\0' ), bWantsKey, strRead ),
           "an engine's challenge reads back" );

    RayWire::STerms oTerms, oReadTerms;
    std::string     strTerms, strReadTerms;
    uint32_t        nShare = 0;

    oTerms.nPriority = 7;
    oTerms.nMemory = 123456789012345ull;
    strTerms = RayWire::EncodeTerms( oTerms );
    Check( RayWire::DecodeAnswer( RayWire::EncodeAnswer( strMasterNonce, strProof, strTerms ), strRead, strWrong, strReadTerms ) &&
           strRead == strMasterNonce && strWrong == strProof && strReadTerms == strTerms &&
           RayWire::EncodeAnswer( strMasterNonce, "", "" ).size() == 64 &&
           ! RayWire::DecodeAnswer( std::string( 63, '\0' ), strRead, strWrong, strReadTerms ), "a master's answer reads back" );
    Check( RayWire::DecodeTerms( strTerms, oReadTerms ) && oReadTerms.nPriority == 7 && oReadTerms.nMemory == oTerms.nMemory &&
           ! RayWire::DecodeTerms( strTerms + "x", oReadTerms ) && ! RayWire::DecodeTerms( std::string( 12, '\0' ), oReadTerms ),
           "what a render asks of an engine reads back" );
    Check( RayWire::DecodeShare( RayWire::EncodeShare( 12 ), nShare ) && nShare == 12 && ! RayWire::DecodeShare( "abc", nShare ),
           "a share of an engine reads back" );
    if ( FILE *pShort = fopen( strOtherFile.c_str(), "w" ) )
    {
        fputs( "  swordfish  \n0123456789012345678901234567890123456789\n", pShort );
        fclose( pShort );
    }
    Check( ! oOtherKey.Read( strOtherFile, strWrong ) && ! oOtherKey.IsSet(), "too short a farm key is refused" );
    remove( strKeyFile.c_str() );
    remove( strOtherFile.c_str() );

    auto Address = []( const char *strText )
    {
        std::string strHost;
        int         nPort = 1;

        return CSocketTaskMaster::ParseAddress( strText, strHost, nPort ) ? strHost + "|" + std::to_string( nPort ) : std::string( "no" );
    };

    Check( Address( "box" ) == "box|1" && Address( "box.lan:80" ) == "box.lan|80" && Address( "[::1]:80" ) == "::1|80" &&
           Address( "fe80::2" ) == "fe80::2|1" && Address( "[fe80::2]" ) == "fe80::2|1", "engines' addresses are read" );
    Check( Address( "" ) == "no" && Address( ":80" ) == "no" && Address( "box:" ) == "no" && Address( "box:0" ) == "no" &&
           Address( "box:65536" ) == "no" && Address( "box:8o" ) == "no" && Address( "two boxes" ) == "no" && Address( "[::1" ) == "no" &&
           Address( "[::1]80" ) == "no", "what isn't an address is refused" );

        // A standing engine never opens a file a scene names.
    std::string strData, strPath, strError;

    RayJson::AllowDiskFiles( false );
    Check( ! RayJson::ReadSceneFile( __FILE__, strData, strPath, strError ) && strData.empty(), "a standing engine reads no files of its own" );
    RayJson::AllowDiskFiles( true );

    std::string strForTask = RayWire::ForTask( 7, "abc" );
    uint32_t    nForTask = 0;

    Check( RayWire::TaskOf( strForTask, nForTask ) && nForTask == 7 && strForTask == "abc", "a task's message reads back" );

    Check( RayWire::DecodeTile( RayWire::EncodeTile( 42, oTile ), nTrace, oRead ) && nTrace == 42 && oRead.nLeft == 64 &&
           oRead.nTop == 96 && oRead.nWidth == 7 && oRead.nHeight == 5, "a tile arrives exactly" );

    for ( int nIndex = 0; nIndex < 7 * 5 * 3; nIndex++ )
        anColors.push_back( adValues[ nIndex % nValues ] + nIndex * 1e-9 );
    Check( RayWire::DecodePixels( RayWire::EncodePixels( 43, oTile, oCounts, anColors ), nTrace, oRead, oReadCounts, anRead ) &&
           nTrace == 43 && oReadCounts == oCounts && oRead.nWidth == 7 && anRead.size() == anColors.size(),
           "a tile's pixels and its ray counts by kind decode" );

    bool bExact = anRead.size() == anColors.size();

    for ( size_t nIndex = 0; bExact && nIndex < anColors.size(); nIndex++ )
        bExact = ( memcmp( &anRead[ nIndex ], &anColors[ nIndex ], sizeof( double ) ) == 0 );
    Check( bExact, "every pixel arrives exactly, bit for bit" );

    std::string strReadable = RayWire::ToReadable( MESSAGE_PIXELS, RayWire::EncodePixels( 43, oTile, oCounts, anColors ) );
    Check( strReadable.find( "\"pixels\"" ) != std::string::npos && strReadable.find( "\"left\": 64" ) != std::string::npos &&
           strReadable.find( "\"shadowArea\"" ) != std::string::npos,
           "a pixels message can be read as JSON" );

    std::string strShort = RayWire::EncodePixels( 43, oTile, oCounts, anColors );
    strShort.resize( strShort.size() - 8 );
    Check( ! RayWire::DecodePixels( strShort, nTrace, oRead, oReadCounts, anRead ), "a short pixels message is refused" );
    STile oEmpty = { 0, 0, 0, 5 };
    Check( ! RayWire::DecodeTile( RayWire::EncodeTile( 1, oEmpty ), nTrace, oRead ), "an empty tile is refused" );

        // A progressive pass's sparse tiles: their pixels, counted and
        // listed alike, and across the wire with their step and skip.
    STile oCoarse = { 0, 0, 40, 20, 16, 0 };    // x 0, 16, 32 by y 0, 16
    STile oPass8 = { 0, 0, 40, 20, 8, 1 };      // the 8 grid less the 16 grid: 5x3 - 3x2
    STile oLast = { 3, 1, 6, 4, 1, 1 };         // every pixel less the even-even ones
    long long nListed = 0;

    oLast.ForEach( [ & ]( int nX, int nY ) { nListed += ( ( nX % 2 ) || ( nY % 2 ) ) ? 1 : 100; } );
    Check( oCoarse.Pixels() == 6 && oPass8.Pixels() == 9 && oLast.Pixels() == 18 && nListed == 18,
           "a sparse tile's pixels count and list alike" );
    Check( oPass8.Has( 8, 0 ) && ! oPass8.Has( 16, 0 ) && ! oPass8.Has( 4, 8 ) && oCoarse.Has( 32, 16 ) && ! oLast.Has( 4, 2 ),
           "a sparse tile has only its own pixels" );

    std::vector<double> anSparse( (size_t)oPass8.Pixels() * 3, 0.5 );

    Check( RayWire::DecodeTile( RayWire::EncodeTile( 9, oPass8 ), nTrace, oRead ) && oRead.Same( oPass8 ),
           "a sparse tile arrives with its step and skip" );
    Check( RayWire::DecodePixels( RayWire::EncodePixels( 9, oPass8, oCounts, anSparse ), nTrace, oRead, oReadCounts, anRead ) &&
           oRead.Same( oPass8 ) && anRead.size() == anSparse.size(),
           "a sparse tile's pixels decode, its own pixels only" );

    STile oOdd = { 0, 0, 8, 8, 3, 0 };

    Check( ! RayWire::DecodeTile( RayWire::EncodeTile( 1, oOdd ), nTrace, oRead ), "a step that isn't a power of two is refused" );
}

    // An engine that quits after its first tile, without sending it.
class CQuitter : public CSocketTaskSlave
{
    public:
        virtual BOOL PixelsFor( uint32_t nTask, uint32_t nTrace, const STile &oTile, const CRayCounts &oCounts, const std::vector<double> &anColors )
        {
            (void)nTask; (void)nTrace; (void)oTile; (void)oCounts; (void)anColors;
            Shutdown();             // drops the connection
            return FALSE;
        }
};

    // Stands in for a GPU that runs out of memory: every tile fails.
class CFailingBackend : public CCpuBackend
{
    public:
        static std::atomic<int> s_nFailed;

        virtual long long TraceTile( CScene &oScene, const STile &oTile, std::vector<double> &anColors, CRayCounts *pCounts )
        {
            (void)oScene; (void)pCounts;
            anColors.assign( (size_t)oTile.Pixels() * 3, 0.0 );
            s_nFailed++;
            return -1;
        }
};

std::atomic<int> CFailingBackend::s_nFailed( 0 );

static IRenderBackend *MakeFailingBackend( void )
{
    return new CFailingBackend;
}

static BOOL ProbeFailingBackend( std::string &strDevice )
{
    strDevice = "a GPU that fails every tile";
    return TRUE;
}

    // Stands in for a GPU that is slow at a tile: it holds each one until
    // it is let go (or ten seconds have passed), then traces it.
class CSlowBackend : public CCpuBackend
{
    public:
        static std::atomic<bool> s_bRelease;
        static std::atomic<int>  s_nHeld;

        virtual long long TraceTile( CScene &oScene, const STile &oTile, std::vector<double> &anColors, CRayCounts *pCounts )
        {
            s_nHeld++;
            for ( int nWait = 0; nWait < 1000 && ! s_bRelease; nWait++ )
                std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
            return CCpuBackend::TraceTile( oScene, oTile, anColors, pCounts );
        }
};

std::atomic<bool> CSlowBackend::s_bRelease( false );
std::atomic<int>  CSlowBackend::s_nHeld( 0 );

static IRenderBackend *MakeSlowBackend( void )
{
    return new CSlowBackend;
}

static BOOL ProbeSlowBackend( std::string &strDevice )
{
    strDevice = "a GPU that is slow at every tile";
    return TRUE;
}

static std::atomic<bool> g_bReleaseHangers( false );

    // An engine that hangs on its first tile without closing its connection:
    // still sending heartbeats (a tracer stuck in a loop), or silent (a
    // process stopped, or a machine gone from the network).
class CHanger : public CSocketTaskSlave
{
    protected:
        bool    m_bSilent;

    public:
        explicit CHanger( bool bSilent ) : m_bSilent( bSilent ) {}

        virtual BOOL PixelsFor( uint32_t nTask, uint32_t nTrace, const STile &oTile, const CRayCounts &oCounts, const std::vector<double> &anColors )
        {
            (void)nTask; (void)nTrace; (void)oTile; (void)oCounts; (void)anColors;
            if ( m_bSilent )
                StopHeartbeat();
            while ( ! g_bReleaseHangers )
                std::this_thread::sleep_for( std::chrono::milliseconds( 20 ) );
            return FALSE;
        }
};

    // Traces scan_test with a hung engine and a good one; the image must be
    // whole and exactly what threads make. Returns the master's tiles timed
    // out, and its tasks left, through the references.
static bool TraceWithHanger( CScene &oScene, const std::string &strImage, bool bSilent, int nHeartbeatMs, int nTileLimitMs,
                             int &nTimedOut, int &nTasksLeft )
{
    CSocketTaskMaster oMaster( 0, 30 );
    bool              bTraced;

    g_bReleaseHangers = false;
    Check( oMaster.Listen() == TRUE, "the master listens" );
    oMaster.SetHeartbeat( nHeartbeatMs );
    oMaster.SetTileLimit( nTileLimitMs );
    oMaster.SetTileSize( 16 );

    int         nPort = oMaster.GetPort();
    std::thread oHung( [ nPort, bSilent ]()
    {
        CHanger oHanger( bSilent );

        if ( oHanger.Connect( "127.0.0.1", nPort, 10 ) )
            oHanger.RunEngine();
    } );

    Check( oMaster.SpawnTasks( 1 ) == TRUE, "the hanging engine connects" );

    std::thread oGood( [ nPort ]()
    {
        CSocketTaskSlave oEngine;

        std::this_thread::sleep_for( std::chrono::milliseconds( 200 ) );
        if ( oEngine.Connect( "127.0.0.1", nPort, 10 ) )
            oEngine.RunEngine();
    } );

    {
        CImageFile oImage( strImage.c_str(), 96, 72, FALSE );

        bTraced = ( oMaster.TraceScene( oScene, oImage ) == TRUE );
    }
    nTimedOut = oMaster.GetTilesTimedOut();
    nTasksLeft = oMaster.GetTaskCount();
    g_bReleaseHangers = true;
    oMaster.EndTasks();
    oHung.join();
    oGood.join();
    return bTraced;
}

    // A tile the GPU fails is traced by the CPU's threads beside it, and fails
    // the trace if there are none; it is never left black. (Run last: it
    // registers a GPU that fails.)
static void FailedTileChecks( CScene &oScene, const std::string &strThreads, const char *strDir )
{
    std::string strImage = std::string( strDir ) + "/failed_tile.raw";

    RayDevice::RegisterCuda( MakeFailingBackend, ProbeFailingBackend );
    {
        CThreadTaskMaster   oMaster;
        CImageFile          oImage( strImage.c_str(), 96, 72, FALSE );

        oMaster.SetTileSize( 16 );
        oMaster.SetGpuTileSize( 32 );
        oMaster.SetGpuTasks( 1 );
        oMaster.SpawnTasks( 3 );
        Check( oMaster.TraceScene( oScene, oImage ) == TRUE, "the CPU's threads finish an image whose tiles the GPU fails" );
        oMaster.EndTasks();
    }
    Check( ReadFile( strImage ) == ReadFile( strThreads ), "the image is exactly what threads make, though the GPU failed a tile" );

    CFailingBackend::s_nFailed = 0;
    {
        CThreadTaskMaster   oMaster;
        CImageFile          oImage( strImage.c_str(), 96, 72, FALSE );

        oMaster.SetTileSize( 16 );
        oMaster.SetGpuTasks( 1 );
        oMaster.SpawnTasks( 1 );
        Check( oMaster.TraceScene( oScene, oImage ) == FALSE, "a trace on a GPU that fails a tile fails" );
        oMaster.EndTasks();
    }
    Check( CFailingBackend::s_nFailed == 1, "the GPU's task gives up at its first failed tile" );
    remove( strImage.c_str() );
}

    // The threads take over the tile the GPU is still at when they have
    // nothing left (1.2), so a trace never waits for the GPU's last tile; and
    // one task alone is given its tiles whole. (It registers a slow GPU.)
static void TakeOverChecks( CScene &oScene, const std::string &strThreads, const char *strDir )
{
    std::string strImage = std::string( strDir ) + "/take_over.raw";

    RayDevice::RegisterCuda( MakeSlowBackend, ProbeSlowBackend );
    CSlowBackend::s_bRelease = false;
    CSlowBackend::s_nHeld = 0;
    {
        CThreadTaskMaster   oMaster;
        CImageFile          oImage( strImage.c_str(), 96, 72, FALSE );
        BOOL                bTraced;

        oMaster.SetTileSize( 16 );
        oMaster.SetGpuTileSize( 32 );
        oMaster.SetGpuTasks( 1 );
        oMaster.SpawnTasks( 3 );
        bTraced = oMaster.TraceScene( oScene, oImage );
        Check( bTraced == TRUE && ! CSlowBackend::s_bRelease && CSlowBackend::s_nHeld == 1,
               "the trace finishes while the GPU is still at its first tile" );
        Check( oMaster.GetTilesTakenOver() == 1, "the threads took the GPU's tile over" );
        CSlowBackend::s_bRelease = true;
        oMaster.EndTasks();
    }
    Check( ReadFile( strImage ) == ReadFile( strThreads ), "the image is exactly what threads make, with the GPU's tile taken over" );

        // A GPU that keeps up is left its tiles.
    CSlowBackend::s_nHeld = 0;
    {
        CThreadTaskMaster   oMaster;
        CImageFile          oImage( strImage.c_str(), 96, 72, FALSE );

        oMaster.SetTileSize( 16 );
        oMaster.SetGpuTileSize( 32 );
        oMaster.SetGpuTasks( 1 );
        oMaster.SpawnTasks( 3 );
        Check( oMaster.TraceScene( oScene, oImage ) == TRUE && CSlowBackend::s_nHeld >= 1, "a GPU that keeps up traces beside the threads" );
        oMaster.EndTasks();
    }
    Check( ReadFile( strImage ) == ReadFile( strThreads ), "and the image is exactly what threads make" );

        // One task alone: nine tiles of 32 pixels, none cut smaller at the
        // end.
    {
        CThreadTaskMaster   oMaster;
        CImageFile          oImage( strImage.c_str(), 96, 72, FALSE );

        oMaster.SetTileSize( 32 );
        oMaster.SpawnTasks( 1 );
        Check( oMaster.TraceScene( oScene, oImage ) == TRUE, "one task traces the image" );

        std::vector<CTaskMaster::SEngineStats> aoEngines = oMaster.GetEngineStats();

        Check( aoEngines.size() == 1 && aoEngines[ 0 ].nTiles == 9, "one task alone is given its tiles whole" );
        oMaster.EndTasks();
    }
    Check( ReadFile( strImage ) == ReadFile( strThreads ), "and its image is exactly what threads make" );
    remove( strImage.c_str() );
}

    // Engines that hang without closing their connections: one gone silent
    // is dropped by the heartbeat, and the tile of one that still answers
    // goes to another engine when its time is up.
static void HangChecks( CScene &oScene, const std::string &strThreads, const char *strDir )
{
    std::string strImage = std::string( strDir ) + "/hang_engines.raw";
    int         nTimedOut, nTasksLeft;

        // No tile limit: only the heartbeat can free the silent engine's tile.
    Check( TraceWithHanger( oScene, strImage, true, 1000, 0, nTimedOut, nTasksLeft ),
           "the trace finishes though an engine went silent without disconnecting" );
    Check( nTasksLeft == 1 && nTimedOut == 0, "the silent engine was dropped for missing its heartbeats" );
    Check( ReadFile( strImage ) == ReadFile( strThreads ), "the image is exactly what threads make, with a silent engine dropped" );

        // A heartbeat of 1 s and a tile limit of 3 s: the stuck engine keeps
        // its heartbeats going, so it isn't dropped; its tile times out.
    Check( TraceWithHanger( oScene, strImage, false, 1000, 3000, nTimedOut, nTasksLeft ),
           "the trace finishes though an engine never sends its tile back" );
    Check( nTasksLeft == 2 && nTimedOut >= 1, "the stuck engine's heartbeats kept it, and its tile went to the other in time" );
    Check( ReadFile( strImage ) == ReadFile( strThreads ), "the image is exactly what threads make, with a tile timed out" );
    remove( strImage.c_str() );
}

    // Engines that come and go: the image must still be whole, and exactly
    // what threads make.
static void EngineChecks( const char *strScenes, const char *strDir )
{
    std::string strThreads = std::string( strDir ) + "/churn_threads.raw";
    std::string strEngines = std::string( strDir ) + "/churn_engines.raw";
    CScene      oScene;

    Check( oScene.Load( ( std::string( strScenes ) + "/scan_test.ray" ).c_str() ) == 0, "scan_test loads" );
    oScene.GetSettings().SetImageWidth( 96 );
    oScene.GetSettings().SetImageHeight( 72 );

    {
        CThreadTaskMaster   oThreads;
        CImageFile          oImage( strThreads.c_str(), 96, 72, FALSE );

        oThreads.SetTileSize( 16 );
        oThreads.SpawnTasks( 3 );
        Check( oThreads.TraceScene( oScene, oImage ) == TRUE, "threads trace the image" );
        oThreads.EndTasks();
    }

    CSocketTaskMaster oMaster( 0, 30 );

    Check( oMaster.Listen() == TRUE, "the master listens" );

    int         nPort = oMaster.GetPort();
    std::thread oFirst( [ nPort ]()
    {
        CQuitter oQuitter;

        if ( oQuitter.Connect( "127.0.0.1", nPort, 10 ) )
            oQuitter.RunEngine();
    } );

    oMaster.SetTileSize( 16 );
    Check( oMaster.SpawnTasks( 1 ) == TRUE, "the first engine connects" );

        // The second engine comes once the trace is under way.
    std::thread oSecond( [ nPort ]()
    {
        CSocketTaskSlave oEngine;

        std::this_thread::sleep_for( std::chrono::milliseconds( 300 ) );
        if ( oEngine.Connect( "127.0.0.1", nPort, 10 ) )
            oEngine.RunEngine();
    } );

    {
        CImageFile oImage( strEngines.c_str(), 96, 72, FALSE );

        Check( oMaster.TraceScene( oScene, oImage ) == TRUE, "the trace finishes though its first engine quit" );
    }
    oMaster.EndTasks();
    oFirst.join();
    oSecond.join();

    Check( ReadFile( strEngines ).size() == 4 + 96 * 72 * 3 && ReadFile( strEngines ) == ReadFile( strThreads ),
           "the image is exactly what threads make, with an engine lost and one joining late" );
    HangChecks( oScene, strThreads, strDir );
    TakeOverChecks( oScene, strThreads, strDir );
    FailedTileChecks( oScene, strThreads, strDir );
    remove( strThreads.c_str() );
    remove( strEngines.c_str() );
}

    // The wire's frame message, an engine's name in its hello, and threads
    // stepped through an animation.
static void FrameChecks( void )
{
    uint32_t    nTrace = 0, nTasks = 0;
    double      dFrame = 0.0;
    std::string strName;

    Check( RayWire::DecodeFrame( RayWire::EncodeFrame( 7, 12.5 ), nTrace, dFrame ) && nTrace == 7 && dFrame == 12.5,
           "a frame message reads back" );
    Check( RayWire::DecodeHello( RayWire::EncodeHello( 3, "eratosthenes" ), nTasks, strName ) && nTasks == 3 && strName == "eratosthenes",
           "a hello carries the engine's name" );

        // Threads stepped from frame to frame trace what a fresh trace of
        // each frame does.
    CScene oFrames;

    Check( oFrames.FromJson( s_strAnimated ) == 0, "the animated scene loads again" );
    oFrames.GetSettings().SetImageWidth( 32 );
    oFrames.GetSettings().SetImageHeight( 24 );

    CThreadTaskMaster   oMaster;
    std::string         strStepped0 = std::string( "animation_stepped.raw" );
    std::string         strFresh0 = std::string( "animation_fresh.raw" );

    oMaster.SpawnTasks( 3 );
    oMaster.SetTileSize( 8 );
    Check( oFrames.SetFrame( 0.0 ), "frame 0" );
    {
        CImageFile oImage( strStepped0.c_str(), 32, 24, FALSE );

        Check( oMaster.TraceScene( oFrames, oImage ), "frame 0 traces" );
    }
    Check( oFrames.SetFrame( 7.0 ), "frame 7" );
    oMaster.SetFrameStep( 7.0 );
    {
        CImageFile oImage( strStepped0.c_str(), 32, 24, FALSE );

        Check( oMaster.TraceScene( oFrames, oImage ), "frame 7 traces, stepped" );
    }

    std::vector<CTaskMaster::SEngineStats> aoEngines = oMaster.GetEngineStats();

    Check( aoEngines.size() == 1 && aoEngines[ 0 ].strName == "threads" && aoEngines[ 0 ].nTiles == 24 &&
           aoEngines[ 0 ].nRays > 0, "the master counts its engine's tiles and rays" );
    oMaster.EndTasks();

    CScene              oSeven;
    CThreadTaskMaster   oFreshMaster;
    std::string         strSaved7 = oFrames.ToJson();

    Check( oSeven.FromJson( strSaved7 ) == 0, "frame 7 reads" );
    oFreshMaster.SpawnTasks( 2 );
    {
        CImageFile oImage( strFresh0.c_str(), 32, 24, FALSE );

        Check( oFreshMaster.TraceScene( oSeven, oImage ), "frame 7 traces fresh" );
    }
    oFreshMaster.EndTasks();
    Check( ReadFile( strStepped0 ) == ReadFile( strFresh0 ) && ReadFile( strFresh0 ).size() > 32 * 24,
           "a stepped frame is the fresh one, byte for byte" );
    remove( strStepped0.c_str() );
    remove( strFresh0.c_str() );
}

    // A master whose CPU workers' first tiles wait for its GPU worker. The scene
    // of HybridChecks is so small that on a busy machine two workers could
    // trace all of it before the third had started. With no CUDA in the build
    // they wait until the GPU worker has traced a tile (it is given its
    // second), else until it is given one: it may find no GPU and be lost.
class CGpuFirstMaster : public CThreadTaskMaster
{
    protected:
        struct SHeld
        {
            int         nTask;
            uint32_t    nTrace;
            STile       oTile;
        };
        std::vector<SHeld>  m_aoHeld;
        int                 m_nGpuGiven = 0;

        virtual BOOL TileToTask( int nTask, uint32_t nTrace, const STile &oTile )
        {
            const int nNeeded = RayDevice::HasCuda() ? 1 : 2;

            if ( ! TaskOnGpu( nTask ) && m_nGpuTasks > 0 && m_nGpuGiven < nNeeded )
            {
                m_aoHeld.push_back( { nTask, nTrace, oTile } );
                return TRUE;
            }
            if ( TaskOnGpu( nTask ) && ++m_nGpuGiven == nNeeded )
            {
                for ( const SHeld &oHeld : m_aoHeld )
                    CThreadTaskMaster::TileToTask( oHeld.nTask, oHeld.nTrace, oHeld.oTile );
                m_aoHeld.clear();
            }
            return CThreadTaskMaster::TileToTask( nTask, nTrace, oTile );
        }
};

    // GPU and CPU tasks both (2026-alpha-0.38.5.1): the GPU task takes big
    // tiles without a patch surface, the CPU tasks split the rest to their
    // size and take a patch surface's tiles first. Without a GPU the "GPU"
    // task traces on the CPU, so the image must be the CPU's, byte for byte.
static void HybridChecks( void )
{
    std::string strScene = Minimal( "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 }",
                                    "{ \"type\": \"sphere\", \"center\": [2.5, 0, 0], \"radius\": 1 }" );
    size_t      nAt = strScene.find( "{ \"type\": \"sphere\"" );

    strScene.insert( nAt, PatchCube() + ", " );

    int         nDevice = -1;

    Check( RayDevice::Parse( "hybrid", nDevice ) && nDevice == RayDevice::DEVICE_HYBRID &&
           strcmp( RayDevice::Name( nDevice ), "hybrid" ) == 0, "\"hybrid\" is a device" );

    std::string astrFile[ 2 ] = { "hybrid_cpu.raw", "hybrid_mixed.raw" };
    long long   nProbe = 0;
    long long   nPatch = 0;
    std::vector<CTaskMaster::SEngineStats> aoEngines;

    for ( int nRun = 0; nRun < 2; nRun++ )
    {
        CScene              oScene;
        CGpuFirstMaster     oMaster;

        Check( oScene.FromJson( strScene ) == 0, "the hybrid scene loads" );
        oScene.GetSettings().SetImageWidth( 96 );
        oScene.GetSettings().SetImageHeight( 64 );
        if ( nRun == 1 )
        {
            oMaster.SetGpuTasks( 1 );
            oMaster.SetGpuTileSize( 32 );
        }
        oMaster.SpawnTasks( 3 );
        oMaster.SetTileSize( 8 );
        {
            CImageFile oImage( astrFile[ nRun ].c_str(), 96, 64, FALSE );

            Check( oMaster.TraceScene( oScene, oImage ), "the hybrid scene traces" );
        }
        if ( nRun == 1 )
        {
            nProbe = oMaster.GetProbeRays();
            nPatch = oMaster.GetPatchBlocks();
            aoEngines = oMaster.GetEngineStats();
        }
        oMaster.EndTasks();
    }
    Check( nProbe == 12 * 8 && nPatch > 0 && nPatch < 12 * 8, "the probe finds the blocks the patch cube shows" );
    Check( aoEngines.size() == 2 && aoEngines[ 0 ].strName == "gpu" && aoEngines[ 1 ].strName == "threads" &&
           aoEngines[ 1 ].nTiles > 0, "the GPU task and the threads are engines of their own" );
        // A CUDA build where no GPU can trace loses the GPU task, and the
        // threads trace it all; without CUDA the "GPU" task is a CPU one.
    if ( ! RayDevice::HasCuda() )
        Check( aoEngines.size() == 2 && aoEngines[ 0 ].nTiles > 0, "the GPU task traced tiles" );
    if ( ! RayDevice::HasCuda() )
        Check( ReadFile( astrFile[ 0 ] ) == ReadFile( astrFile[ 1 ] ) && ReadFile( astrFile[ 0 ] ).size() > 96 * 64,
               "the mixed tiles make the CPU's image, byte for byte" );
    remove( astrFile[ 0 ].c_str() );
    remove( astrFile[ 1 ].c_str() );
}

    // The passes a tile is traced with (Passes.h).
static void PassChecks( void )
{
        // A tile traced with passes: the sphere straight ahead is white, faces
        // the camera and is 9 away; the sky has none.
    CScene oScene;

    Check( oScene.FromJson( Minimal( "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 }",
                                     "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1, \"materials\": [ "
                                     "{ \"type\": \"diffuse\", \"influence\": 0.5, \"color\": [0.8, 0.6, 0.4] } ] }" ) ) == 0,
           "a scene for the passes loads" );
    oScene.GetSettings().SetImageWidth( 41 );
    oScene.GetSettings().SetImageHeight( 41 );
    oScene.GetSettings().SetPasses( TRUE );

    CTileTracer         oTracer;
    STile               oTile;
    std::vector<double> anColors;

    oTile.nLeft = 0;
    oTile.nTop = 0;
    oTile.nWidth = 41;
    oTile.nHeight = 41;
    oTracer.Trace( oScene, oTile, anColors );

    size_t          nPixels = 41 * 41;
    const double   *pMiddle = anColors.size() == nPixels * 10 ? &anColors[ ( nPixels * 3 ) + ( ( 20 * 41 + 20 ) * 7 ) ] : NULL;
    const double   *pCorner = anColors.size() == nPixels * 10 ? &anColors[ nPixels * 3 ] : NULL;

    Check( pMiddle && ABS( pMiddle[ 0 ] - 0.4 ) < 1e-9 && ABS( pMiddle[ 1 ] - 0.3 ) < 1e-9 && ABS( pMiddle[ 2 ] - 0.2 ) < 1e-9,
           "the albedo pass is the surface's color, by its influence" );
    Check( pMiddle && ABS( pMiddle[ 5 ] + 1.0 ) < 1e-6 && ABS( pMiddle[ 6 ] - 9.0 ) < 1e-6, "the normal faces the camera, 9 away" );
    Check( pCorner && pCorner[ 0 ] == 0.0 && pCorner[ 6 ] == RayPasses::NO_DEPTH, "where nothing is met, no albedo and no depth" );
}

    // A scene's large files, sent beside it (RayJson::SDataSet).
static void SceneDataChecks( const char *strScenes )
{
    RayJson::CBaseDirectory oBase( strScenes );
    CScene                  oBenchy;

    Check( oBenchy.Load( ( std::string( strScenes ) + "/benchy_test.ray" ).c_str() ) == 0, "Benchy loads" );

    std::string strInline = oBenchy.ToJson( TRUE );

        // Over the wire the model goes as a data message ahead of the scene.
    RayWire::CEncoder   oEncoder( RAY_WIRE_MASTER_ID );
    RayWire::CDecoder   oDecoder( RAY_WIRE_ENGINE_ID, RAY_WIRE_MASTER_ID );
    RayJson::SDataSet   oSent, oReceived;
    std::string         strPacket = oEncoder.Scene( oBenchy, oSent );
    CScene              oEngine;

    for ( const auto &oFile : oSent )
        oReceived[ RayJson::DataKey( *oFile.second ) ] = oFile.second;
    Check( oSent.size() == 1 && strPacket.size() < 100000 && oDecoder.Scene( strPacket, oEngine, oReceived ) &&
           oEngine.ToJson( TRUE ) == strInline, "an engine reads the scene with the files sent beside it" );
}

    // The devices by name, and asking for a GPU a build doesn't have.
static void DeviceChecks( const std::string &strScenes )
{
    int nDevice = -1;

    Check( RayDevice::Parse( "cuda", nDevice ) && nDevice == RayDevice::DEVICE_CUDA, "\"cuda\" is a device" );
    Check( ! RayDevice::Parse( "metal", nDevice ), "\"metal\" isn't" );

    CScene      oScene;
    std::string strWhy;

    Check( oScene.Load( ( strScenes + "/cornell_path.ray" ).c_str() ) == 0, "cornell_path loads again" );
    Check( RayDevice::Choose( RayDevice::DEVICE_CPU, oScene, strWhy ) == RayDevice::DEVICE_CPU, "cpu is the CPU" );
    if ( ! RayDevice::HasCuda() )
    {
        Check( RayDevice::Choose( RayDevice::DEVICE_CUDA, oScene, strWhy ) == -1 && ! strWhy.empty(),
               "cuda without the backend fails, saying why" );
        Check( RayDevice::Choose( RayDevice::DEVICE_AUTO, oScene, strWhy ) == RayDevice::DEVICE_CPU, "auto without it is the CPU" );
    }
}

int main( int argc, char **argv )
{
    if ( argc >= 4 && strcmp( argv[ 1 ], "--engines" ) == 0 )
        EngineChecks( argv[ 2 ], argv[ 3 ] );
    else if ( argc == 2 )
    {
        FarmChecks();
        WireChecks();
        FrameChecks();
        HybridChecks();
        PassChecks();
        SceneDataChecks( argv[ 1 ] );
        DeviceChecks( argv[ 1 ] );
    }
    else
    {
        printf( "driver_test <scenes directory>\n" );
        return 2;
    }

    if ( g_nFailures == 0 )
        printf( "All checks passed\n" );
    return ( g_nFailures == 0 ) ? 0 : 1;
}
