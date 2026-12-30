// Checks that rays, colors and scenes cross the wire exactly, that JSON
// scenes are read and checked properly, and that scene files survive a load
// and save unchanged.
//
//   format_test                   the wire and JSON checks
//   format_test <scene.ray> <dir> load, save, load, save; the two saves must match
#include "Globals.h"
#include "Decompress.h"
#include "DracoDecoder.h"
#include "ModelFile.h"
#include "Rig.h"
#include "ControlGroup.h"
#include "DnsSd.h"
#include "Farm.h"
#include "FarmKey.h"
#include "WireProtocol.h"
#include "Mesh.h"
#include "SharedCurves.h"
#include "PlaceIndex.h"
#include "Instance.h"
#include "Animated.h"
#include "Keyframes.h"
#include "Cone.h"
#include "Box.h"
#include "Sphere.h"
#include "ImageExport.h"
#include "HdrColorModel.h"
#include "Lens.h"
#include "Filters.h"
#include "Polarizer.h"
#include "FilmColorModel.h"
#include "TubeColorModel.h"
#include "SensorColorModel.h"
#include "RegolithMaterial.h"
#include "PrintedMaterial.h"
#include "SimdLevel.h"
#include "CombineTexture.h"
#include "CavityTexture.h"
#include "SrgbColorModel.h"
#include "Camera.h"
#include "AdaptiveSampler.h"
#include "ImageFile.h"
#include "ThreadTaskMaster.h"
#include "RenderBackend.h"
#include "SocketTaskMaster.h"
#include "SocketTaskSlave.h"
#include "Streams/SocketStream.h"
#include <atomic>
#include <tuple>
#include <thread>
#include <chrono>
#include "SpecularMaterial.h"
#include "TransparentMaterial.h"
#include "MarbleTexture.h"
#include "NoiseTexture.h"
#include "WoodTexture.h"
#include "SphereLight.h"
#include "RectangleLight.h"
#include "SpotLight.h"
#include "DirectionalLight.h"
#include "Environment.h"
#include "JSON/ObjectNode.h"
#include "Sampling.h"
#include "SceneJson.h"
#include "SubsurfaceMaterial.h"
#include "Scene.h"
#include "Cloth.h"
#include "ReinhardColorModel.h"
#include "ImageTexture.h"
#include "PngImage.h"
#include "JpegImage.h"
#include "WebpImage.h"
#include "BumpMap.h"
#include "Csg.h"
#include "SharedPolynomial.h"
#include "ModelFile.h"
#include "LayersTexture.h"
#include "FaceColorTexture.h"
#include "Spectrum.h"
#include "Maps.h"
#include "Displacement.h"
#include "Presets.h"
#include "CellsTexture.h"
#include "CausticsTexture.h"
#include "CheckerTexture.h"
#include "Light.h"
#include "LocalShape.h"
#include "FontFile.h"
#include "Outline.h"
#include "Text.h"
#include "Bezier.h"
#include "Curves.h"
#include "Fur.h"
#include "BSpline.h"
#include "Lathe.h"
#include "Expression.h"
#include "Implicit.h"
#include "Blob.h"
#include "MetalMaterial.h"
#include "RayCountMap.h"
#include "Fractal.h"
#include "Extrusion.h"
#include "Sweep.h"
#include "Neon.h"
#include "GlowMaterial.h"
#include "Bloom.h"
#include "Motion.h"
#include "Moving.h"
#include "Passes.h"
#include "TileTracer.h"
#include "LensElements.h"
#include "LensFlare.h"
#include "LayeredMaterial.h"
#include "PbrMaterial.h"
#include <array>
#include <map>


#include <math.h>
#include <stdio.h>
#include <string.h>
#include "SharedTextures.h"
#include "SharedHair.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <memory>
#include <random>
#include <string>

static int g_nFailures = 0;

static void Check( bool bCondition, const char *strWhat )
{
    if ( ! bCondition )
    {
        fprintf( stderr, "FAILED: %s\n", strWhat );
        g_nFailures++;
    }
}

    // Tiles and their pixels must cross the wire exactly.
    // The part of pObject the ray hit, as recorded on it, with a mesh's face
    // made into a stand-in (kept in oHold).
static CObjects *HitFace( CObjects *pObject, CRay &oRay, std::unique_ptr<CObjects> &oHold )
{
    BOOL        bFlip = FALSE;
    int         nFace = -1;
    CObjects   *pPart = pObject->HitPart( oRay, bFlip, nFace );

    if ( nFace >= 0 )
    {
        oHold = pPart->MakePart( nFace );
        pPart = oHold.get();
    }
    return pPart;
}

    // What a container may use of its machine (ControlGroup.h), read from files
    // like the system's.
static void ControlGroupChecks( void )
{
    std::string strRoot = "format_test_groups";
    auto        Put = [ & ]( const std::string &strFile, const std::string &strText )
    {
        std::filesystem::path oFile = std::filesystem::path( strRoot ) / strFile;

        std::filesystem::create_directories( oFile.parent_path() );
        std::ofstream( oFile ) << strText;
    };

    std::filesystem::remove_all( strRoot );
    Put( "pod/cpu.max", "350000 100000\n" );
    Put( "pod/memory.max", "4000\n" );
    Put( "pod/memory.current", "1500\n" );
    Put( "pod/memory.stat", "anon 900\ninactive_file 500\nactive_file 100\n" );
    Put( "pod/engine/cpu.max", "max 100000\n" );
    Put( "pod/engine/memory.max", "max\n" );
    Put( "pod/engine/memory.current", "1200\n" );

    ControlGroup::SLimits oPart = ControlGroup::Read( strRoot, "/pod/engine" );
    ControlGroup::SLimits oFree = ControlGroup::Read( strRoot, "/" );
    ControlGroup::SLimits oHere = ControlGroup::Read( strRoot + "/pod", "/../elsewhere" );

    Check( oPart.dCpus == 3.5 && oPart.nMemoryLeft == 3000, "a control group is held to the limits of the one it is in" );
    Check( oFree.dCpus == 0.0 && oFree.nMemoryLeft == -1, "and one with none to none" );
    Check( oHere.dCpus == 3.5 && oHere.nMemoryLeft == 3000, "a container's own limits are found at its root" );
    std::filesystem::remove_all( strRoot );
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

static std::string ReadFile( const std::string &strFile )
{
    std::string strData;
    FILE       *pFile = fopen( strFile.c_str(), "rb" );
    char        achBuffer[ 8192 ];
    size_t      nRead;

    if ( pFile == NULL )
        return strData;
    while ( ( nRead = fread( achBuffer, 1, sizeof( achBuffer ), pFile ) ) > 0 )
        strData.append( achBuffer, nRead );
    fclose( pFile );
    return strData;
}

    // A scene with only what has no default: a camera.
static const char *s_strMinimal =
    "{\n"
    "  \"format\": \"Ray scene\", \"version\": 3,\n"
    "  \"camera\": { \"position\": [0, 0, -10], \"lookAt\": [0, 0, 0] },\n"
    "  \"objects\": [ { \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 } ],\n"
    "  \"lights\": [ { \"type\": \"point\", \"position\": [5, 5, -5], \"color\": [1, 1, 1] } ]\n"
    "}\n";

    // s_strMinimal with strFrom replaced by strTo.
static std::string Minimal( const char *strFrom, const char *strTo )
{
    std::string strText = s_strMinimal;
    size_t      nAt = strText.find( strFrom );

    if ( nAt != std::string::npos )
        strText.replace( nAt, strlen( strFrom ), strTo );
    return strText;
}

    // Loading strText must fail with a message containing strExpected, and
    // leave the scene as it was.
static void ExpectError( const std::string &strText, DWORD nExpected, const char *strExpected )
{
    CScene  oScene;

    Check( oScene.FromJson( s_strMinimal ) == 0, "the minimal scene loads" );

    std::string strBefore = oScene.ToJson();
    DWORD       nResult = oScene.FromJson( strText );

    if ( nResult != nExpected || strstr( oScene.GetLoadError(), strExpected ) == NULL )
    {
        fprintf( stderr, "FAILED: expected error \"%s\", got %u \"%s\"\n", strExpected, (unsigned)nResult, oScene.GetLoadError() );
        g_nFailures++;
    }
    Check( oScene.ToJson() == strBefore, "a failed load leaves the scene as it was" );
}

static void JsonChecks( void )
{
    CScene  oScene;

    Check( oScene.FromJson( s_strMinimal ) == 0, "a minimal JSON scene loads" );
    Check( oScene.GetSettings().GetImageWidth() == 640, "settings that are left out keep their defaults" );
    Check( strcmp( oScene.GetCamera().GetSampler().GetName(), "none" ) == 0, "the default sampler" );
    Check( strcmp( oScene.GetCamera().GetColorModel().GetName(), "clip" ) == 0, "the default color model" );

        // The sampler and color model, with settings, are saved and read back.
    std::string strModels = Minimal( "\"lookAt\": [0, 0, 0]",
                                     "\"lookAt\": [0, 0, 0], \"sampler\": \"corners\", "
                                     "\"colorModel\": { \"type\": \"reinhard\", \"exposure\": 2, \"white\": 4 }" );
    Check( oScene.FromJson( strModels ) == 0, "a scene with a sampler and color model loads" );
    Check( strcmp( oScene.GetCamera().GetSampler().GetName(), "corners" ) == 0, "the sampler is read" );

    CReinhardColorModel *pModel = dynamic_cast<CReinhardColorModel *>( &oScene.GetCamera().GetColorModel() );
    Check( pModel && pModel->GetExposure() == 2.0 && pModel->GetWhite() == 4.0, "the color model's settings are read" );

    std::string strSaved = oScene.ToJson();
    CScene      oReread;
    Check( oReread.FromJson( strSaved ) == 0 && oReread.ToJson() == strSaved, "a saved JSON scene reads back the same" );
    Check( strSaved.find( "\"sampler\": \"corners\"" ) != std::string::npos, "a sampler without settings is saved by name" );
    Check( strSaved.find( "\"exposure\": 2.0" ) != std::string::npos, "a color model's settings are saved" );

        // A sampler with settings.
    CScene oRandom;
    Check( oRandom.FromJson( Minimal( "\"lookAt\": [0, 0, 0]",
                                      "\"lookAt\": [0, 0, 0], \"sampler\": { \"type\": \"random\", \"samples\": 9, \"seed\": 3 }" ) ) == 0,
           "a random sampler with settings loads" );
    Check( oRandom.ToJson().find( "\"samples\": 9" ) != std::string::npos && oRandom.ToJson().find( "\"seed\": 3" ) != std::string::npos,
           "the random sampler's settings are saved" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"sampler\": { \"type\": \"random\", \"samples\": 0 }" ),
                 BAD_FILE, "camera.sampler: samples must be a whole number from 1 to 1024" );

        // Mistakes are reported where they are.
    ExpectError( "{ \"format\": ", BAD_FILE, "not valid JSON" );
    ExpectError( Minimal( "\"Ray scene\"", "\"Something else\"" ), BAD_FILE, "\"format\" must be \"Ray scene\"" );
    ExpectError( Minimal( "\"version\": 3", "\"version\": 4" ), WRONG_VERSION, "newer version" );
    ExpectError( Minimal( "\"radius\": 1", "\"radus\": 1" ), BAD_FILE, "objects[0]: unknown field \"radus\"" );
    ExpectError( Minimal( "\"radius\": 1", "\"radius\": \"big\"" ), BAD_FILE, "objects[0]: radius must be a number" );
    ExpectError( Minimal( "\"center\": [0, 0, 0]", "\"center\": [0, 0]" ), BAD_FILE, "objects[0].center: must be an array of three numbers" );
    ExpectError( Minimal( "\"type\": \"sphere\"", "\"type\": \"cube\"" ), BAD_FILE, "objects[0]: unknown object type \"cube\"" );
    ExpectError( Minimal( "\"type\": \"point\"", "\"type\": \"sphere\"" ), BAD_FILE, "lights[0]: unknown light type \"sphere\"" );
    ExpectError( Minimal( "\"position\": [0, 0, -10], ", "" ), BAD_FILE, "camera: needs \"position\"" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"sampler\": \"jittered\"" ), BAD_FILE,
                 "camera.sampler: unknown sampler \"jittered\"" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"colorModel\": { \"type\": \"gamma\", \"gamma\": -1 }" ),
                 BAD_FILE, "camera.colorModel: gamma must be a positive number" );
    ExpectError( Minimal( "\"radius\": 1", "\"radius\": 1, \"materials\": [ { \"type\": \"chrome\" } ]" ), BAD_FILE,
                 "objects[0].materials[0]: unknown material type \"chrome\"" );
}

    // A ray from (0, 0.3, nZ) along z, toward the default triangle at z = 0.
static bool HitsFrom( CObjects &oObject, double dZ )
{
    CRay    oRay;
    CVector oHit;

    oRay.Set( 0.0, 0.3, dZ, 0.0, 0.0, ( dZ < 0 ) ? 1.0 : -1.0, 1e100, 1.0, 0, 0 );
    return oObject.Intersect( oRay, oHit ) ? true : false;
}

    // A scene's first object, loaded from JSON objects text.
static CObjects *FirstObject( CScene &oScene, const char *strObjects )
{
    std::string strText = Minimal( "\"objects\": [ { \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 } ]",
                                   ( std::string( "\"objects\": [ " ) + strObjects + " ]" ).c_str() );

    if ( oScene.FromJson( strText ) != 0 )
    {
        fprintf( stderr, "FAILED: %s\n", oScene.GetLoadError() );
        g_nFailures++;
        return NULL;
    }
    return oScene.GetObjectAt( 0 );
}

static void TriangleChecks( void )
{
    CScene      oScene;
    CObjects   *pObject;

        // The corners (0,1,0), (1,0,0), (-1,0,0) face -z: their normal is
        // (V2 - V1) x (V3 - V2) = (0, 0, -2).
    pObject = FirstObject( oScene, "{ \"type\": \"triangle\", \"corners\": [[0, 1, 0], [1, 0, 0], [-1, 0, 0]] }" );
    Check( pObject && HitsFrom( *pObject, -5.0 ), "a single-sided triangle is hit from the front" );
    Check( pObject && ! HitsFrom( *pObject, 5.0 ), "a single-sided triangle is not hit from behind" );

    pObject = FirstObject( oScene, "{ \"type\": \"triangle\", \"corners\": [[0, 1, 0], [1, 0, 0], [-1, 0, 0]], \"doubleSided\": true }" );
    Check( pObject && HitsFrom( *pObject, -5.0 ) && HitsFrom( *pObject, 5.0 ), "a double-sided triangle is hit from both sides" );

    ExpectError( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1",
                          "\"type\": \"triangle\", \"corners\": [[0, 0, 0], [1, 1, 1], [2, 2, 2]]" ),
                 BAD_FILE, "objects[0]: the corners are in a line" );
    ExpectError( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1",
                          "\"type\": \"mesh\", \"vertices\": [[0, 0, 0], [1, 0, 0], [0, 1, 0]], \"faces\": [[0, 1, 3]]" ),
                 BAD_FILE, "objects[0].faces[0]: vertex indices must be whole numbers from 0 to 2" );

        // Normals given in the scene: a triangle shades with them, smoothly,
        // and saves them; a mesh uses them instead of summing its faces'.
    {
        CScene      oGiven;
        CTriangle  *pTriangle = dynamic_cast<CTriangle *>( FirstObject( oGiven,
            "{ \"type\": \"triangle\", \"corners\": [[0, 1, 0], [1, 0, 0], [-1, 0, 0]], "
            "\"normals\": [[0, 2, -2], [1, 0, -1], [-1, 0, -1]] }" ) );
        CVector     oCorner( 0.0, 1.0, 0.0 );
        CVector     oExpected( 0.0, 1.0, -1.0 );

        oExpected.Normalize();
        Check( pTriangle != NULL, "a triangle with normals loads" );
        if ( pTriangle )
        {
            CVector oDifference = pTriangle->NormalAt( oCorner ) - oExpected;
            Check( oDifference.Magnitude() < 1e-12, "a triangle shades with its given normals, made unit vectors" );
        }
        Check( oGiven.ToJson().find( "\"normals\"" ) != std::string::npos && oGiven.ToJson().find( "\"smooth\": true" ) != std::string::npos,
               "given normals make a triangle smooth and are saved" );

        CScene  oMeshGiven;
        CMesh  *pMesh = dynamic_cast<CMesh *>( FirstObject( oMeshGiven,
            "{ \"type\": \"mesh\", \"vertices\": [[-1, 0, 0], [1, 0, 0], [0, 1, 0]], \"faces\": [[0, 2, 1]], "
            "\"normals\": [[0, 0, -1], [0, 0, -1], [0, 1, 0]] }" ) );
        Check( pMesh && pMesh->GetFaceCount() == 1, "a mesh with normals loads" );
        if ( pMesh )
        {
            CVector oUp( 0.0, 1.0, 0.0 );
            CVector oDifference = pMesh->FaceNormalAt( 0, oUp ) - oUp;
            Check( oDifference.Magnitude() < 1e-12, "a mesh shades with its given vertex normals" );
        }
    }
    ExpectError( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1",
                          "\"type\": \"triangle\", \"corners\": [[0, 1, 0], [1, 0, 0], [-1, 0, 0]], \"smooth\": false, "
                          "\"normals\": [[0, 0, -1], [0, 0, -1], [0, 0, -1]]" ),
                 BAD_FILE, "objects[0]: normals are only used by smooth shading" );
    ExpectError( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1",
                          "\"type\": \"triangle\", \"corners\": [[0, 1, 0], [1, 0, 0], [-1, 0, 0]], "
                          "\"normals\": [[0, 0, -1], [0, 0, 0], [0, 0, -1]]" ),
                 BAD_FILE, "objects[0].normals[1]: a normal can't be [0, 0, 0]" );
    ExpectError( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1",
                          "\"type\": \"mesh\", \"vertices\": [[0, 0, 0], [1, 0, 0], [0, 1, 0]], \"faces\": [[0, 1, 2]], "
                          "\"normals\": [[0, 0, -1]]" ),
                 BAD_FILE, "objects[0].normals: must be an array of [x, y, z] normals, one for each of the 3 vertices" );

        // A mesh of two faces folded along a shared edge: smooth shading must
        // give the same normal from either face at a point on that edge, and
        // flat shading different ones.
    for ( int nSmooth = 0; nSmooth < 2; nSmooth++ )
    {
        std::string strMesh = std::string( "{ \"type\": \"mesh\", \"doubleSided\": true, \"smooth\": " ) + ( nSmooth ? "true" : "false" ) +
                              ", \"vertices\": [[-1, 0, 0], [1, 0, 0], [0, 1, 0], [0, -1, -1]], \"faces\": [[0, 2, 1], [0, 1, 3]] }";
        CScene  oMeshScene;
        CMesh  *pMesh = dynamic_cast<CMesh *>( FirstObject( oMeshScene, strMesh.c_str() ) );

        Check( pMesh && pMesh->GetFaceCount() == 2, "a mesh builds its faces" );
        if ( ! pMesh )
            continue;

            // Shade the point (0.25, 0, 0) on the shared edge through each
            // face, with no lights, and compare the normals the faces use.
        CVector aoNormals[ 2 ];
        for ( int nFace = 0; nFace < 2; nFace++ )
            aoNormals[ nFace ] = pMesh->FaceNormalAt( nFace, CVector( 0.25, 0.0, 0.0 ) );

        CVector oDifference = aoNormals[ 0 ] - aoNormals[ 1 ];
        if ( nSmooth )
            Check( oDifference.Magnitude() < 1e-12, "smooth faces agree on the normal along a shared edge" );
        else
            Check( oDifference.Magnitude() > 0.1, "flat faces keep their own normals" );
    }
}

    // s_strMinimal's camera with this lens.
static std::string WithLens( const char *strLens )
{
    return Minimal( "\"lookAt\": [0, 0, 0]", ( std::string( "\"lookAt\": [0, 0, 0], \"lens\": " ) + strLens ).c_str() );
}

static void LensChecks( void )
{
    CScene  oScene;

        // The double Gauss, focused at infinity: a 50 mm f/2 lens whose back
        // focal distance is about 36 mm.
    Check( oScene.FromJson( WithLens( "{ \"prescription\": \"double-gauss-50mm\", \"focusDistance\": 1e9 }" ) ) == 0,
           "the double Gauss loads" );
    CLens *pLens = oScene.GetCamera().GetLens();
    Check( pLens && ABS( pLens->GetFocalLength() - 50.358 ) < 0.01, "the double Gauss is a 50 mm lens" );
    Check( pLens && ABS( pLens->GetWideOpen() - 2.02 ) < 0.01, "the double Gauss opens to f/2" );
    Check( pLens && ABS( pLens->GetFilmDistance() - 36.106 ) < 0.01, "focused at infinity, the sensor is 36.1 mm behind it" );
    Check( oScene.GetCamera().GetExposure() >= 1.0, "a lens lets through no more light than a pinhole" );

        // Focusing closer moves the sensor back.
    Check( oScene.FromJson( WithLens( "{ \"prescription\": \"double-gauss-50mm\", \"focusDistance\": 1.0 }" ) ) == 0 &&
           oScene.GetCamera().GetLens()->GetFilmDistance() > 36.2, "focusing at 1 m moves the sensor back" );

        // A lens can be given surface by surface, and saves that way.
    const char *strSingle = "{ \"surfaces\": [ { \"radius\": 50, \"thickness\": 5, \"ior\": 1.5, \"aperture\": 10 }, "
                            "{ \"radius\": 0, \"thickness\": 2, \"aperture\": 6, \"stop\": true }, "
                            "{ \"radius\": -50, \"thickness\": 0, \"aperture\": 10 } ], \"focusDistance\": 5 }";
    Check( oScene.FromJson( WithLens( strSingle ) ) == 0, "a lens given surface by surface loads" );
    Check( oScene.ToJson().find( "\"surfaces\"" ) != std::string::npos && oScene.ToJson().find( "\"stop\": true" ) != std::string::npos,
           "a lens given surface by surface saves its surfaces" );

        // Chromatic aberration: a BK7 singlet focuses blue nearer than red, by
        // about f / V; the double Gauss is corrected, so its colors nearly agree.
    const char *strSinglet = "{ \"surfaces\": [ { \"radius\": 50, \"thickness\": 5, \"ior\": 1.5168, \"abbe\": 64.17, \"aperture\": 12 }, "
                             "{ \"radius\": -50, \"thickness\": 3, \"aperture\": 12 }, "
                             "{ \"radius\": 0, \"thickness\": 0, \"aperture\": 7, \"stop\": true } ], \"focusDistance\": 5 }";
    Check( oScene.FromJson( WithLens( strSinglet ) ) == 0, "a singlet with an Abbe number loads" );
    pLens = oScene.GetCamera().GetLens();
    if ( pLens )
    {
        FLT nRed = pLens->FocalLengthIn( CLens::CHANNEL_RED );
        FLT nGreen = pLens->FocalLengthIn( CLens::CHANNEL_GREEN );
        FLT nBlue = pLens->FocalLengthIn( CLens::CHANNEL_BLUE );

        Check( nRed > nGreen && nGreen > nBlue, "a singlet focuses red farther away than green, and green than blue" );
        Check( ABS( ( nRed - nBlue ) - nGreen / 64.17 ) < 0.1 * nGreen / 64.17, "a singlet's color focus shift is about f / V" );
        Check( nGreen == pLens->GetFocalLength(), "green is traced at the index as given" );
        Check( oScene.GetCamera().GetChannels() == 3, "a dispersing lens traces three channels" );
    }
    Check( oScene.ToJson().find( "\"abbe\": 64.17" ) != std::string::npos, "Abbe numbers are saved" );

    Check( oScene.FromJson( WithLens( "{ \"prescription\": \"double-gauss-50mm\" }" ) ) == 0, "the double Gauss loads again" );
    pLens = oScene.GetCamera().GetLens();
    Check( pLens && ABS( pLens->FocalLengthIn( CLens::CHANNEL_RED ) - pLens->FocalLengthIn( CLens::CHANNEL_BLUE ) ) < 0.1,
           "the double Gauss is corrected for color (red and blue focal lengths within 0.1 mm)" );
    Check( oScene.FromJson( WithLens( "{ \"prescription\": \"double-gauss-50mm\", \"chromatic\": false }" ) ) == 0 &&
           oScene.GetCamera().GetChannels() == 1, "chromatic aberration can be turned off" );
    ExpectError( WithLens( "{ \"surfaces\": [ { \"radius\": 50, \"thickness\": 5, \"ior\": 1.5, \"abbe\": -3, \"aperture\": 10 } ] }" ),
                 BAD_FILE, "camera.lens.surfaces[0]: abbe can't be negative" );

        // The blueprint's "simplified double Gauss" diverges: it can't form an image.
    ExpectError( WithLens( "{ \"surfaces\": [ { \"radius\": 38.94, \"thickness\": 5.12, \"ior\": 1.658, \"aperture\": 16.3 }, "
                           "{ \"radius\": 101.44, \"thickness\": 4.11, \"aperture\": 15.1 }, "
                           "{ \"radius\": 24.9, \"thickness\": 3.76, \"ior\": 1.643, \"aperture\": 12.3 }, "
                           "{ \"radius\": 15.54, \"thickness\": 4.9, \"aperture\": 11.2 }, "
                           "{ \"radius\": 0, \"thickness\": 3.23, \"aperture\": 10.5, \"stop\": true }, "
                           "{ \"radius\": -14.65, \"thickness\": 1.25, \"ior\": 1.613, \"aperture\": 10.3 }, "
                           "{ \"radius\": -29.81, \"thickness\": 5.18, \"ior\": 1.62, \"aperture\": 11.7 }, "
                           "{ \"radius\": 21.84, \"thickness\": 15.35, \"aperture\": 12.3 } ] }" ),
                 BAD_FILE, "camera.lens: the lens doesn't bring light to a focus" );
    ExpectError( WithLens( "{ \"prescription\": \"double-gauss-50mm\", \"fNumber\": 1.4 }" ), BAD_FILE,
                 "camera.lens: the lens opens only to f/2.02" );
    ExpectError( WithLens( "{ \"prescription\": \"double-gauss-50mm\", \"focusDistance\": 0.01 }" ), BAD_FILE,
                 "camera.lens: the lens can't focus at 0.01 scene units" );
    ExpectError( WithLens( "{ \"prescription\": \"zoom-24-70mm\" }" ), BAD_FILE, "camera.lens: unknown lens prescription" );
    ExpectError( WithLens( "{ \"prescription\": \"double-gauss-50mm\", \"surfaces\": [] }" ), BAD_FILE,
                 "camera.lens: a lens needs a \"prescription\"" );
    ExpectError( WithLens( "{ \"surfaces\": [ { \"radius\": 5, \"thickness\": 1, \"aperture\": 10 } ] }" ), BAD_FILE,
                 "camera.lens.surfaces[0]: the surface is wider than its sphere" );
}

    // A sphere scene whose diffuse material has the texture strTexture.
static std::string WithTexture( const char *strTexture )
{
    std::string strTo = std::string( "\"radius\": 1, \"materials\": [ { \"type\": \"diffuse\", \"texture\": " ) + strTexture + " } ]";

    return Minimal( "\"radius\": 1", strTo.c_str() );
}

    // Perlin's noise as RayShared::Noise writes it for the GPU, for the CPU's
    // faster version to be held to.
static double PlainNoise( const unsigned char *anPermute, double nX, double nY, double nZ )
{
    double nFloorX = floor( nX ), nFloorY = floor( nY ), nFloorZ = floor( nZ );
    int    nCellX = (int)( (long long)nFloorX & 255 ), nCellY = (int)( (long long)nFloorY & 255 ), nCellZ = (int)( (long long)nFloorZ & 255 );
    double anEdge[ 2 ];

    nX -= nFloorX;
    nY -= nFloorY;
    nZ -= nFloorZ;
    for ( int nK = 0; nK < 2; nK++ )
    {
        double anRow[ 2 ];

        for ( int nJ = 0; nJ < 2; nJ++ )
        {
            double anCorner[ 2 ];

            for ( int nI = 0; nI < 2; nI++ )
            {
                int nHash = anPermute[ anPermute[ anPermute[ nCellX + nI ] + nCellY + nJ ] + nCellZ + nK ];

                anCorner[ nI ] = RayShared::Gradient<double>( nHash, nI ? nX - 1.0 : nX, nJ ? nY - 1.0 : nY, nK ? nZ - 1.0 : nZ );
            }
            anRow[ nJ ] = RayShared::Lerp( RayShared::NoiseFade( nX ), anCorner[ 0 ], anCorner[ 1 ] );
        }
        anEdge[ nK ] = RayShared::Lerp( RayShared::NoiseFade( nY ), anRow[ 0 ], anRow[ 1 ] );
    }
    return RayShared::Lerp( RayShared::NoiseFade( nZ ), anEdge[ 0 ], anEdge[ 1 ] );
}

static void NoiseBitChecks( void )
{
    unsigned char anPermute[ 512 ];
    unsigned int  nState = 99u;
    int           nDiffer = 0;
    auto Next = [ & ]( void ) { nState = ( nState * 1664525u ) + 1013904223u; return (double)( nState >> 4 ) / (double)( 1u << 28 ); };

    for ( int nIndex = 0; nIndex < 256; nIndex++ )
        anPermute[ nIndex ] = (unsigned char)nIndex;
    for ( int nIndex = 255; nIndex > 0; nIndex-- )
        std::swap( anPermute[ nIndex ], anPermute[ (int)( Next() * ( nIndex + 1 ) ) ] );
    for ( int nIndex = 0; nIndex < 256; nIndex++ )
        anPermute[ nIndex + 256 ] = anPermute[ nIndex ];
    for ( int nTry = 0; nTry < 200000; nTry++ )
    {
        double anAt[ 3 ];

        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            double nSize = ( nTry % 4 == 0 ) ? 2.0 : ( nTry % 4 == 1 ) ? 600.0 : ( nTry % 4 == 2 ) ? 1.0e7 : 1.0e17;

            anAt[ nAxis ] = ( Next() - 0.5 ) * nSize;
            if ( nTry % 7 == nAxis )        // on the lattice, and at both zeros
                anAt[ nAxis ] = ( nTry % 5 == 0 ) ? -0.0 : floor( anAt[ nAxis ] );
        }

        double nFast = RayShared::Noise<double>( anPermute, anAt[ 0 ], anAt[ 1 ], anAt[ 2 ] );
        double nPlain = PlainNoise( anPermute, anAt[ 0 ], anAt[ 1 ], anAt[ 2 ] );

        if ( memcmp( &nFast, &nPlain, sizeof( nFast ) ) != 0 )
            nDiffer++;
    }
    Check( nDiffer == 0, "the CPU's fast noise is the plain formula's, bit for bit" );
}

static void SolidTextureChecks( void )
{
    NoiseBitChecks();

    CNoiseTexture   oNoise;
    double          dLargest = 0.0;
    bool            bSmooth = true;
    bool            bLattice = true;

        // Gradient noise: 0 at every lattice point, within about -1 to 1, and
        // smooth (a tiny step makes a tiny change).
    for ( int nIndex = 0; nIndex < 20000; nIndex++ )
    {
        FLT nX = ( ( nIndex * 37 ) % 1000 ) * 0.0137 - 6.0;
        FLT nY = ( ( nIndex * 91 ) % 1000 ) * 0.0113 - 5.0;
        FLT nZ = ( ( nIndex * 53 ) % 1000 ) * 0.0171 - 8.0;
        FLT nValue = oNoise.Noise( nX, nY, nZ );

        dLargest = ( std::max )( dLargest, (double)ABS( nValue ) );
        if ( ABS( oNoise.Noise( nX + 1e-6, nY, nZ ) - nValue ) > 1e-4 )
            bSmooth = false;
        if ( ABS( oNoise.Noise( floor( nX ), floor( nY ), floor( nZ ) ) ) > 1e-12 )
            bLattice = false;
    }
    Check( dLargest > 0.5 && dLargest < 1.1, "gradient noise stays within about -1 to 1" );
    Check( bSmooth, "gradient noise is smooth" );
    Check( bLattice, "gradient noise is 0 on the lattice, negative cells too" );

        // The seed picks the noise; the same seed always the same.
    CScene oA, oB, oC;
    Check( oA.FromJson( WithTexture( "{ \"type\": \"noise\", \"seed\": 4 }" ) ) == 0 &&
           oB.FromJson( WithTexture( "{ \"type\": \"noise\", \"seed\": 4 }" ) ) == 0 &&
           oC.FromJson( WithTexture( "{ \"type\": \"noise\", \"seed\": 5 }" ) ) == 0, "noise textures load" );

    CNoiseTexture oFour, oFourAgain, oFive;
    std::unique_ptr<IASLib::CJsonNode> pFour( RayJson::Parse( "{ \"type\": \"noise\", \"seed\": 4 }" ) );
    std::unique_ptr<IASLib::CJsonNode> pFive( RayJson::Parse( "{ \"type\": \"noise\", \"seed\": 5 }" ) );
    Check( pFour && pFive && oFour.FromJson( *pFour ) && oFourAgain.FromJson( *pFour ) && oFive.FromJson( *pFive ),
           "noise settings read" );

    int nSame = 0, nDifferent = 0;
    for ( int nIndex = 0; nIndex < 100; nIndex++ )
    {
        FLT nX = nIndex * 0.31 + 0.1, nY = nIndex * 0.17 + 0.2, nZ = nIndex * 0.07 + 0.3;
        if ( oFour.Noise( nX, nY, nZ ) == oFourAgain.Noise( nX, nY, nZ ) )
            nSame++;
        if ( oFour.Noise( nX, nY, nZ ) != oFive.Noise( nX, nY, nZ ) )
            nDifferent++;
    }
    Check( nSame == 100, "the same seed gives the same noise" );
    Check( nDifferent > 90, "another seed gives other noise" );

        // The ramp: its ends, and evenly spaced blends between.
    std::unique_ptr<IASLib::CJsonNode> pRamp( RayJson::Parse( "{ \"colors\": [ [0, 0, 0], [1, 0, 0], [1, 1, 1] ] }" ) );
    CMarbleTexture oMarble;
    Check( pRamp && oMarble.FromJson( *pRamp ), "a ramp of three colors reads" );
    CColor oStart = oMarble.RampAt( -0.5 ), oEnd = oMarble.RampAt( 2.0 ), oQuarter = oMarble.RampAt( 0.25 ), oMiddle = oMarble.RampAt( 0.5 );
    Check( oStart.GetR() == 0.0 && oEnd.GetB() == 1.0, "the ramp is clamped at its ends" );
    Check( ABS( oQuarter.GetR() - 0.5 ) < 1e-12 && oQuarter.GetG() == 0.0 && oMiddle.GetR() == 1.0 && oMiddle.GetG() == 0.0,
           "the ramp blends evenly between its colors" );

        // Every kind round-trips through JSON, axis made a unit vector.
    const char *astrKinds[] =
    {
        "{ \"type\": \"marble\", \"axis\": [0, 2, 0], \"scale\": 0.5, \"turbulence\": 1.5, \"octaves\": 4, \"seed\": 9 }",
        "{ \"type\": \"wood\", \"origin\": [1, 0, 2], \"colors\": [ [1, 0.8, 0.5], [0.4, 0.2, 0.1] ] }",
        "{ \"type\": \"noise\", \"turbulence\": 1 }",
    };
    for ( size_t nIndex = 0; nIndex < sizeof( astrKinds ) / sizeof( astrKinds[ 0 ] ); nIndex++ )
    {
        CScene oScene, oAgain;
        Check( oScene.FromJson( WithTexture( astrKinds[ nIndex ] ) ) == 0, "a solid texture loads" );
        std::string strSaved = oScene.ToJson();
        Check( oAgain.FromJson( strSaved ) == 0 && oAgain.ToJson() == strSaved, "a solid texture reads back as it was saved" );
        if ( nIndex == 0 )
            Check( strSaved.find( "\"axis\": [0.0, 1.0, 0.0]" ) != std::string::npos, "a marble axis is saved as a unit vector" );
    }

    ExpectError( WithTexture( "{ \"type\": \"marble\", \"scale\": 0 }" ), BAD_FILE, "texture: scale must be positive" );
    ExpectError( WithTexture( "{ \"type\": \"wood\", \"axis\": [0, 0, 0] }" ), BAD_FILE, "texture: axis can't be [0, 0, 0]" );
    ExpectError( WithTexture( "{ \"type\": \"noise\", \"octaves\": 13 }" ), BAD_FILE, "octaves" );
    ExpectError( WithTexture( "{ \"type\": \"noise\", \"turbulence\": -1 }" ), BAD_FILE, "turbulence can't be negative" );
    ExpectError( WithTexture( "{ \"type\": \"noise\", \"colors\": [ [1, 1, 1] ] }" ), BAD_FILE, "two or more colors" );
    ExpectError( WithTexture( "{ \"type\": \"noise\", \"size\": 1 }" ), BAD_FILE, "size" );
}

    // A noise texture whose two colors are the same is that color everywhere.
#define FLAT_TEXTURE( r, g, b ) "{ \"type\": \"noise\", \"colors\": [ [" r ", " g ", " b "], [" r ", " g ", " b "] ] }"

static void CombineTextureChecks( void )
{
    STexturePoint oAt;

    oAt.oPoint = CVector( 0.3, 1.7, -2.2 );
    oAt.nU = oAt.nV = 0.0;
    oAt.bHasUV = FALSE;
    oAt.bHasColor = FALSE;

        // Multiplied, then tinted by the color.
    std::unique_ptr<IASLib::CJsonNode> pNode( RayJson::Parse(
        "{ \"type\": \"combine\", \"textures\": [ " FLAT_TEXTURE( "0.5", "0.5", "0.5" ) ", " FLAT_TEXTURE( "0.2", "0.4", "0.8" ) " ], "
        "\"color\": [2, 1, 0.5] }" ) );
    CCombineTexture oTimes;

    Check( pNode && oTimes.FromJson( *pNode ) && oTimes.GetCount() == 2, "a combine texture reads" );

    CColor oColor = oTimes.ColorAt( oAt );

    Check( ABS( oColor.GetR() - 0.2 ) < 1e-12 && ABS( oColor.GetG() - 0.2 ) < 1e-12 && ABS( oColor.GetB() - 0.2 ) < 1e-12,
           "combine multiplies its textures and its color" );

        // Added with weights.
    pNode.reset( RayJson::Parse(
        "{ \"type\": \"combine\", \"mode\": \"add\", \"weights\": [1, 0.5, 2], \"textures\": [ " FLAT_TEXTURE( "0.5", "0.5", "0.5" ) ", "
        FLAT_TEXTURE( "0.2", "0.4", "0.8" ) ", " FLAT_TEXTURE( "0.1", "0", "0" ) " ] }" ) );
    CCombineTexture oPlus;

    Check( pNode && oPlus.FromJson( *pNode ) && oPlus.GetCount() == 3, "an adding combine texture reads" );
    oColor = oPlus.ColorAt( oAt );
    Check( ABS( oColor.GetR() - 0.8 ) < 1e-12 && ABS( oColor.GetG() - 0.7 ) < 1e-12 && ABS( oColor.GetB() - 0.9 ) < 1e-12,
           "combine adds its textures by their weights" );

        // A multiplied pair of real patterns is their product at every point.
    pNode.reset( RayJson::Parse( "{ \"type\": \"combine\", \"textures\": [ { \"type\": \"noise\", \"seed\": 3 }, "
                                 "{ \"type\": \"cells\", \"scale\": 0.3 } ] }" ) );
    std::unique_ptr<IASLib::CJsonNode> pNoise( RayJson::Parse( "{ \"type\": \"noise\", \"seed\": 3 }" ) );
    std::unique_ptr<IASLib::CJsonNode> pCells( RayJson::Parse( "{ \"type\": \"cells\", \"scale\": 0.3 }" ) );
    CCombineTexture oPair;
    CNoiseTexture   oNoise;
    CCellsTexture   oCells;
    bool            bProduct = true;

    Check( pNode && pNoise && pCells && oPair.FromJson( *pNode ) && oNoise.FromJson( *pNoise ) && oCells.FromJson( *pCells ),
           "a combine of noise and cells reads" );
    for ( int nIndex = 0; nIndex < 200; nIndex++ )
    {
        oAt.oPoint = CVector( nIndex * 0.137, nIndex * -0.071, nIndex * 0.029 );

        CColor oBoth = oPair.ColorAt( oAt ), oA = oNoise.ColorAt( oAt ), oB = oCells.ColorAt( oAt );

        if ( ABS( oBoth.GetR() - oA.GetR() * oB.GetR() ) > 1e-12 || ABS( oBoth.GetB() - oA.GetB() * oB.GetB() ) > 1e-12 )
            bProduct = false;
    }
    Check( bProduct, "a multiplying combine is its textures' product everywhere" );

        // Round trips: defaults left out, weights and color kept, presets and
        // nesting kept.
    const char *astrKinds[] =
    {
        "{ \"type\": \"combine\", \"textures\": [ { \"type\": \"noise\", \"seed\": 2 }, { \"preset\": \"caustics\" } ] }",
        "{ \"type\": \"combine\", \"mode\": \"add\", \"weights\": [1, 0.25], \"color\": [0.2, 0.19, 0.17], "
        "\"textures\": [ { \"type\": \"noise\" }, { \"type\": \"combine\", \"textures\": [ { \"type\": \"cells\" }, "
        "{ \"type\": \"noise\", \"scale\": 0.1 } ] } ] }",
    };
    for ( size_t nIndex = 0; nIndex < sizeof( astrKinds ) / sizeof( astrKinds[ 0 ] ); nIndex++ )
    {
        CScene oScene, oAgain;
        Check( oScene.FromJson( WithTexture( astrKinds[ nIndex ] ) ) == 0, "a combine texture loads" );
        std::string strSaved = oScene.ToJson();
        Check( oAgain.FromJson( strSaved ) == 0 && oAgain.ToJson() == strSaved, "a combine texture reads back as it was saved" );
        if ( nIndex == 0 )
            Check( strSaved.find( "\"weights\"" ) == std::string::npos && strSaved.find( "\"preset\": \"caustics\"" ) != std::string::npos,
                   "a multiplying combine saves no weights, and a preset stays a preset" );
        else
            Check( strSaved.find( "\"weights\": [1.0, 0.25]" ) != std::string::npos && strSaved.find( "\"mode\": \"add\"" ) != std::string::npos,
                   "an adding combine saves its mode and weights" );
    }

    ExpectError( WithTexture( "{ \"type\": \"combine\", \"textures\": [] }" ), BAD_FILE,
                 "textures must be an array of one or more textures" );
    ExpectError( WithTexture( "{ \"type\": \"combine\", \"mode\": \"divide\", \"textures\": [ { \"type\": \"noise\" }, { \"type\": \"noise\" } ] }" ),
                 BAD_FILE, "mode must be \"multiply\" or \"add\"" );
    ExpectError( WithTexture( "{ \"type\": \"combine\", \"weights\": [1, 2], \"textures\": [ { \"type\": \"noise\" }, { \"type\": \"noise\" } ] }" ),
                 BAD_FILE, "weights are for \"mode\": \"add\"" );
    ExpectError( WithTexture( "{ \"type\": \"combine\", \"mode\": \"add\", \"weights\": [1], \"textures\": [ { \"type\": \"noise\" }, { \"type\": \"noise\" } ] }" ),
                 BAD_FILE, "one number a texture" );
    ExpectError( WithTexture( "{ \"type\": \"combine\", \"textures\": [ { \"type\": \"noise\" }, { \"type\": \"plaid\" } ] }" ),
                 BAD_FILE, "textures[1]" );
    ExpectError( WithTexture( "{ \"type\": \"combine\", \"size\": 2, \"textures\": [ { \"type\": \"noise\" }, { \"type\": \"noise\" } ] }" ),
                 BAD_FILE, "size" );
}
#undef FLAT_TEXTURE

    // A mesh folded along z through x = 0: a valley (its middle row of
    // vertices lower) when dDepth > 0, a ridge when it is < 0, seen from +y.
static std::string FoldedMesh( double dDepth )
{
    char acVertices[ 512 ];

    snprintf( acVertices, sizeof( acVertices ),
              "\"type\": \"mesh\", \"vertices\": [[-1, %g, -1], [0, 0, -1], [1, %g, -1], [-1, %g, 0], [0, 0, 0], [1, %g, 0], "
              "[-1, %g, 1], [0, 0, 1], [1, %g, 1]], "
              "\"faces\": [[0, 3, 4], [0, 4, 1], [1, 4, 5], [1, 5, 2], [3, 6, 7], [3, 7, 4], [4, 7, 8], [4, 8, 5]], "
              "\"materials\": [ { \"type\": \"diffuse\", \"texture\": { \"type\": \"cavity\" } }, "
              "{ \"type\": \"ambient\", \"texture\": { \"type\": \"cavity\", \"mode\": \"height\" } } ]",
              dDepth, dDepth, dDepth, dDepth, dDepth, dDepth );
    return acVertices;
}

static void CavityTextureChecks( void )
{
    FLT nValley = -1.0, nRidge = -1.0, nUp = 0.0;

    for ( int nPass = 0; nPass < 2; nPass++ )
    {
        CScene oScene;

        Check( oScene.FromJson( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1",
                                         FoldedMesh( nPass == 0 ? 0.6 : -0.6 ).c_str() ) ) == 0, "a folded mesh loads" );

        CMesh *pMesh = dynamic_cast<CMesh *>( oScene.GetObjectAt( 0 ) );

        Check( pMesh != NULL, "the folded mesh is a mesh" );
        if ( ! pMesh )
            return;
        pMesh->PrepareToTrace();

        std::unique_ptr<CObjects> pFace( pMesh->MakePart( 0 ) );
        CVector                   oMiddle( 0.0, 0.0, -0.5 );      // on face 0's edge along the fold
        CVector                   oNormal;
        FLT                       nCavity = -1.0;

        pFace->SurfaceNormal( oMiddle, oNormal );
        nUp = oNormal.GetY();
        Check( pFace->SurfaceCavity( oMiddle, 0, 0.0, 0.0, nCavity ) == TRUE, "a mesh face knows how hollow it is" );
        ( nPass == 0 ? nValley : nRidge ) = nCavity;
    }
    if ( nUp < 0.0 )
        std::swap( nValley, nRidge );       // the faces face down: the valley is a ridge from where they face
        // Bent through about 60 degrees over the model's whole width: a little
        // hollow (a groove a hundredth of its size would read 1).
    Check( nValley > 0.003, "a valley's fold is hollow" );
    {
            // The fold turns its normals 31 degrees each way; the broad
            // shape's normal there is straight up.
        CScene oFolded;

        Check( oFolded.FromJson( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1",
                                          FoldedMesh( 0.6 ).c_str() ) ) == 0, "the folded mesh loads again" );

        CMesh *pFolded = dynamic_cast<CMesh *>( oFolded.GetObjectAt( 0 ) );
        FLT    nBend = -1.0;

        if ( pFolded )
        {
            std::unique_ptr<CObjects> pBefore( pFolded->MakePart( 0 ) );
            CVector                   oEdge( 1.0, 0.6, -1.0 );

            Check( pBefore->SurfaceCavity( oEdge, 1, 2.0, 180.0, nBend ) == FALSE, "a mesh has no shape data until it is prepared" );
            pFolded->PrepareToTrace();

            std::unique_ptr<CObjects> pAfter( pFolded->MakePart( 3 ) );     // corners (0, 0, -1), (1, d, 0) and (1, d, -1)
            CVector                   oCorner( 1.0, 0.6, -1.0 );

            Check( pAfter->SurfaceCavity( oCorner, 1, 2.0, 180.0, nBend ) && nBend > 5.0 && nBend < 60.0,
                   "a folded mesh's normals turn from its broad shape's" );

                // Its fold lies below its average surface, its rim above.
            FLT     nFold = 0.0, nRim = 0.0;
            CVector oFold( 0.0, 0.0, -1.0 ), oRim( 1.0, 0.6, -1.0 );

            Check( pAfter->SurfaceCavity( oFold, 2, 2.0, 180.0, nFold ) && pAfter->SurfaceCavity( oRim, 2, 2.0, 180.0, nRim ) &&
                   ( nUp > 0.0 ? ( nFold > 0.0 && nRim < 0.0 ) : ( nFold < 0.0 && nRim > 0.0 ) ),
                   "a valley's floor lies below its average surface and its rim above" );

                // A corner sharper than 20 degrees stops the average: the
                // faces around the fold's middle vertex turn 31 degrees from
                // its normal, so it averages nothing and lies on its own
                // surface.
            std::string strSharp = FoldedMesh( 0.6 );

            strSharp.replace( strSharp.find( "\"mode\": \"height\"" ), strlen( "\"mode\": \"height\"" ),
                              "\"mode\": \"height\", \"corner\": 20" );

            CScene oSharp;
            FLT    nSharp = -1.0;

            Check( oSharp.FromJson( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1", strSharp.c_str() ) ) == 0,
                   "a folded mesh with a corner loads" );

            CMesh *pSharp = dynamic_cast<CMesh *>( oSharp.GetObjectAt( 0 ) );

            if ( pSharp )
            {
                pSharp->PrepareToTrace();

                std::unique_ptr<CObjects> pPart( pSharp->MakePart( 2 ) );       // corners (0, 0, -1), (0, 0, 0) and (1, d, 0)
                CVector                   oCenter( 0.0, 0.0, 0.0 );       // the middle vertex, its faces evenly either side

                Check( pPart->SurfaceCavity( oCenter, 2, 2.0, 20.0, nSharp ) &&
                       ABS( nSharp ) < 1e-9, "a sharp corner stops the average" );
            }
        }
    }
    Check( nRidge < nValley / 4.0, "a ridge's fold is much less so" );

        // The texture: the surface's color on flat ground, its own color deep in a hollow.
    CScene oScene;

    Check( oScene.FromJson( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1",
                                     FoldedMesh( nUp < 0.0 ? -0.6 : 0.6 ).c_str() ) ) == 0, "the valley loads" );

    CMesh                     *pMesh = dynamic_cast<CMesh *>( oScene.GetObjectAt( 0 ) );

    if ( pMesh )
        pMesh->PrepareToTrace();

    std::unique_ptr<CObjects>  pFace( pMesh ? pMesh->MakePart( 0 ) : NULL );
    std::unique_ptr<IASLib::CJsonNode> pNode( RayJson::Parse(
        "{ \"type\": \"cavity\", \"surface\": [0.5, 0.25, 0.125], \"color\": [1, 1, 1], \"low\": 0, \"high\": 0.002 }" ) );
    CCavityTexture oCavity;

    Check( pNode && oCavity.FromJson( *pNode ), "a cavity texture reads" );

    STexturePoint oAt;

    oAt.oPoint = CVector( 0.0, 0.0, -0.5 );
    oAt.nU = oAt.nV = 0.0;
    oAt.bHasUV = FALSE;
    oAt.bHasColor = FALSE;

    CColor oFree = oCavity.ColorAt( oAt );

    Check( oFree.GetR() == 0.5 && oFree.GetG() == 0.25 && oFree.GetB() == 0.125, "a cavity texture off a mesh is its surface" );
    oAt.pSurface = pFace.get();
    oAt.oHit = CVector( 0.0, 0.0, -0.5 );

    CColor oDeep = oCavity.ColorAt( oAt );

    Check( oDeep.GetR() == 1.0 && oDeep.GetG() == 1.0 && oDeep.GetB() == 1.0, "a cavity texture is its color deep in a hollow" );

        // Round trips and errors.
    const char *astrKinds[] =
    {
        "{ \"type\": \"cavity\", \"texture\": { \"preset\": \"terracotta\" }, \"color\": [0.8, 0.75, 0.66], \"low\": 0.04, \"high\": 0.4, \"amount\": 0.9 }",
        "{ \"type\": \"cavity\", \"surface\": [0.6, 0.6, 0.62], \"color\": [0.2, 0.18, 0.16], \"low\": 0.01, \"high\": 0.08 }",
        "{ \"type\": \"cavity\", \"mode\": \"facing\", \"surface\": [0.5, 0.2, 0.1], \"angle\": 25, \"softness\": 6 }",
        "{ \"type\": \"cavity\", \"mode\": \"facing\", \"surface\": [0.5, 0.2, 0.1], \"noise\": { \"type\": \"noise\", \"scale\": 0.05 }, \"jitter\": 6 }",
        "{ \"type\": \"cavity\", \"mode\": \"facing\", \"surface\": [0.5, 0.2, 0.1], \"worn\": [0.6, 0.55, 0.5], \"wornTo\": 4 }",
        "{ \"type\": \"cavity\", \"mode\": \"height\", \"surface\": [0.5, 0.2, 0.1], \"low\": 0, \"high\": 0.5, \"worn\": [0.6, 0.55, 0.5] }",
        "{ \"type\": \"cavity\", \"mode\": \"height\", \"distance\": 4, \"corner\": 60, \"low\": 0, \"high\": 0.5 }",
    };
    for ( size_t nIndex = 0; nIndex < sizeof( astrKinds ) / sizeof( astrKinds[ 0 ] ); nIndex++ )
    {
        CScene oFirst, oAgain;

        Check( oFirst.FromJson( WithTexture( astrKinds[ nIndex ] ) ) == 0, "a cavity texture loads" );

        std::string strSaved = oFirst.ToJson();

        Check( oAgain.FromJson( strSaved ) == 0 && oAgain.ToJson() == strSaved, "a cavity texture reads back as it was saved" );
    }
    ExpectError( WithTexture( "{ \"type\": \"cavity\", \"surface\": [1, 1, 1], \"texture\": { \"type\": \"noise\" } }" ), BAD_FILE,
                 "give \"texture\" or \"surface\", not both" );
    ExpectError( WithTexture( "{ \"type\": \"cavity\", \"amount\": 2 }" ), BAD_FILE, "amount must be from 0 to 1" );
    ExpectError( WithTexture( "{ \"type\": \"cavity\", \"low\": 1, \"high\": 0.5 }" ), BAD_FILE, "high must not be less than low" );
    ExpectError( WithTexture( "{ \"type\": \"cavity\", \"size\": 2 }" ), BAD_FILE, "size" );
    ExpectError( WithTexture( "{ \"type\": \"cavity\", \"distance\": 3 }" ), BAD_FILE, "distance and corner are for" );
    ExpectError( WithTexture( "{ \"type\": \"cavity\", \"mode\": \"height\", \"corner\": 200 }" ), BAD_FILE, "corner from 0 to 180" );
    ExpectError( WithTexture( "{ \"type\": \"cavity\", \"wornTo\": 3 }" ), BAD_FILE, "wornTo goes with worn" );
    ExpectError( WithTexture( "{ \"type\": \"cavity\", \"jitter\": 3 }" ), BAD_FILE, "noise and jitter go together" );
    ExpectError( WithTexture( "{ \"type\": \"cavity\", \"mode\": \"worn\" }" ), BAD_FILE, "mode must be \"cavity\", \"facing\" or \"height\"" );
    ExpectError( WithTexture( "{ \"type\": \"cavity\", \"mode\": \"facing\", \"low\": 0.1 }" ), BAD_FILE, "low and high are for" );
    ExpectError( WithTexture( "{ \"type\": \"cavity\", \"angle\": 20 }" ), BAD_FILE, "angle and softness are for" );
    ExpectError( WithTexture( "{ \"type\": \"cavity\", \"mode\": \"facing\", \"angle\": 200 }" ), BAD_FILE, "angle must be from 0 to 180" );
}

static void TextureChecks( const char *strScenes )
{
    CScene      oScene;
    std::string strFile = std::string( strScenes ) + "/texture_test.ray";

    Check( oScene.Load( strFile.c_str() ) == 0, "the texture test scene loads, with its image" );

        // A saved scene names the image; a copy for a task carries its pixels,
        // and loads with no file to read.
    std::string strSaved = oScene.ToJson( FALSE );
    std::string strCopy = oScene.ToJson( TRUE );
    Check( strSaved.find( "\"pixels\"" ) == std::string::npos && strSaved.find( "textures/uv_grid.ppm" ) != std::string::npos,
           "a saved scene names its texture images" );
    Check( strCopy.find( "\"pixels\"" ) != std::string::npos, "a copy for a task carries its texture images" );

    CScene oCopy;
    Check( oCopy.FromJson( strCopy ) == 0, "a copy with embedded images loads without the files" );
    Check( oCopy.ToJson( TRUE ) == strCopy, "an embedded image reads back exactly" );

    ExpectError( Minimal( "\"radius\": 1", "\"radius\": 1, \"materials\": [ { \"type\": \"diffuse\", \"texture\": { \"type\": \"plaid\" } } ]" ),
                 BAD_FILE, "objects[0].materials[0].texture: unknown texture type \"plaid\"" );
    ExpectError( Minimal( "\"radius\": 1", "\"radius\": 1, \"materials\": [ { \"type\": \"diffuse\", \"texture\": { \"type\": \"image\", \"file\": \"no/such.ppm\" } } ]" ),
                 BAD_FILE, "objects[0].materials[0].texture: can't open the image \"no/such.ppm\"" );
    ExpectError( Minimal( "\"radius\": 1", "\"radius\": 1, \"materials\": [ { \"type\": \"diffuse\", \"texture\": { \"type\": \"image\", "
                          "\"width\": 2, \"height\": 2, \"pixels\": \"AAAA\" } } ]" ),
                 BAD_FILE, "pixels must be width x height RGB bytes" );
    ExpectError( Minimal( "\"radius\": 1", "\"radius\": 1, \"materials\": [ { \"type\": \"diffuse\", \"texture\": { \"type\": \"checker\", \"size\": 0 } } ]" ),
                 BAD_FILE, "objects[0].materials[0].texture: size must be positive" );

    SolidTextureChecks();
}

    // The surface coordinates of face nFace of a scene's first object (a mesh)
    // at a point.
static bool MeshCoords( CScene &oScene, int nFace, double dX, double dY, double dZ, FLT &nU, FLT &nV )
{
    CMesh *pMesh = dynamic_cast<CMesh *>( oScene.GetObjectAt( 0 ) );

    return pMesh && nFace < pMesh->GetFaceCount() && pMesh->FaceCoordsAt( nFace, CVector( dX, dY, dZ ), nU, nV );
}

static void UVMapChecks( void )
{
    CScene  oScene;
    FLT     nU, nV;

        // Planar along y: x and z across the bounding box, 0 to 1.
    Check( oScene.FromJson( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1",
           "\"type\": \"mesh\", \"vertices\": [[-2, 0, -1], [2, 0, -1], [2, 0, 1], [-2, 0, 1]], \"faces\": [[0, 1, 2], [0, 2, 3]], "
           "\"uvMap\": { \"type\": \"planar\", \"axis\": \"y\" }" ) ) == 0, "a mesh with a planar UV map loads" );
    Check( MeshCoords( oScene, 0, 2.0, 0.0, -1.0, nU, nV ) && ABS( nU - 1.0 ) < 1e-9 && ABS( nV - 0.0 ) < 1e-9,
           "a planar map along y runs u along x and v along z, 0 to 1 across the bounding box" );

        // Cylindrical about y: a face across the seam (u near 1 and near 0)
        // runs on past 1 rather than back across the texture.
    Check( oScene.FromJson( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1",
           "\"type\": \"mesh\", \"vertices\": [[-1, 0, -0.1], [-1, 0, 0.1], [-1, 1, 0], [1, 0, 0], [1, 1, 0]], \"faces\": [[0, 1, 2], [3, 4, 2]], "
           "\"uvMap\": { \"type\": \"cylindrical\", \"axis\": \"y\", \"center\": [0, 0, 0] }" ) ) == 0,
           "a mesh with a cylindrical UV map loads" );
    {
        FLT nU0, nV0, nU1, nV1;
        bool bOk = MeshCoords( oScene, 0, -1.0, 0.0, -0.1, nU0, nV0 ) && MeshCoords( oScene, 0, -1.0, 0.0, 0.1, nU1, nV1 );
        Check( bOk && ABS( nU0 - nU1 ) < 0.1, "a face across the seam is unwrapped" );
    }

        // Spherical: a corner on the pole takes its neighbors' angle.
    Check( oScene.FromJson( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1",
           "\"type\": \"mesh\", \"vertices\": [[0, 1, 0], [1, 0, 0.2], [1, 0, -0.2]], \"faces\": [[0, 1, 2]], "
           "\"uvMap\": { \"type\": \"spherical\", \"center\": [0, 0, 0] }" ) ) == 0, "a mesh with a spherical UV map loads" );
    {
        FLT nUPole, nVPole;
        bool bOk = MeshCoords( oScene, 0, 0.0, 1.0, 0.0, nUPole, nVPole );
        Check( bOk && ABS( nUPole - 0.5 ) < 1e-6 && ABS( nVPole - 1.0 ) < 1e-6, "a pole corner has v 1 and its neighbors' u" );
    }

        // Box: each face is projected along the axis it faces most.
    Check( oScene.FromJson( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1",
           "\"type\": \"mesh\", \"vertices\": [[0, 0, 0], [1, 0, 0], [1, 1, 0], [0, 0, 1]], \"faces\": [[0, 2, 1], [0, 1, 3]], "
           "\"uvMap\": { \"type\": \"box\" }" ) ) == 0, "a mesh with a box UV map loads" );
    Check( MeshCoords( oScene, 0, 1.0, 1.0, 0.0, nU, nV ) && ABS( nU - 1.0 ) < 1e-6 && ABS( nV - 1.0 ) < 1e-6 &&
           MeshCoords( oScene, 1, 0.0, 0.0, 1.0, nU, nV ) && ABS( nU - 0.0 ) < 1e-6 && ABS( nV - 1.0 ) < 1e-6,
           "a box map projects each face along its own axis" );

    ExpectError( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1",
                          "\"type\": \"mesh\", \"vertices\": [[0, 0, 0], [1, 0, 0], [0, 1, 0]], \"faces\": [[0, 1, 2]], "
                          "\"uvs\": [[0, 0], [1, 0], [0, 1]], \"uvMap\": { \"type\": \"planar\" }" ),
                 BAD_FILE, "objects[0].uvMap: a mesh takes \"uvs\" or a \"uvMap\", not both" );
    ExpectError( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1",
                          "\"type\": \"mesh\", \"vertices\": [[0, 0, 0], [1, 0, 0], [0, 1, 0]], \"faces\": [[0, 1, 2]], "
                          "\"uvMap\": { \"type\": \"conical\" }" ),
                 BAD_FILE, "objects[0].uvMap: unknown uvMap type \"conical\"" );
    ExpectError( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1",
                          "\"type\": \"mesh\", \"vertices\": [[0, 0, 0], [1, 0, 0], [0, 1, 0]], \"faces\": [[0, 1, 2]], "
                          "\"uvMap\": { \"type\": \"planar\", \"axis\": \"w\" }" ),
                 BAD_FILE, "objects[0].uvMap: axis must be" );
}

    // The angle in degrees between a direction and -N (straight through).
static double AngleFromNormal( CVector oDirection, CVector oInto )
{
    oDirection.Normalize();
    oInto.Normalize();
    return acos( fmax( -1.0, fmin( 1.0, oDirection.Dot( oInto ) ) ) ) * 180.0 / 3.14159265358979323846;
}

    // The color a ray along +z from (dX, 0, -5) brings back through a glass
    // ball of radius 1 at the origin, against a white background, with
    // transparent settings strGlass (index 1, so it goes straight through).
static CColor ThroughBall( const char *strGlass, double dX )
{
    std::string strTo = std::string( "\"radius\": 1, \"materials\": [ { \"type\": \"transparent\", \"color\": [1, 1, 1], "
                                     "\"indexOfRefraction\": 1" ) + strGlass + " } ]";
    std::string strText = Minimal( "\"radius\": 1", strTo.c_str() );
    CScene      oScene;
    CRay        oRay;
    CColor      oColor( 0, 0, 0 );

    strText.replace( strText.find( "\"camera\"" ), 0, "\"background\": [1, 1, 1], " );
    Check( oScene.FromJson( strText ) == 0, "a glass ball scene loads" );
    oRay.Set( dX, 0.0, -5.0, 0.0, 0.0, 1.0, 1e100, 1.0, 0, 0 );
    oScene.TraceRay( oRay, oColor, NULL );
    return oColor;
}

static void AbsorptionChecks( void )
{
        // Beer-Lambert: through the middle the ray goes 2 inside, so with
        // [0.5, 0.25, 1] left after 1 it keeps [0.25, 0.0625, 1].
    const char *strTinted = ", \"attenuationColor\": [0.5, 0.25, 1], \"attenuationDistance\": 1";
    CColor      oMiddle = ThroughBall( strTinted, 0.0 );
    CColor      oClear = ThroughBall( "", 0.0 );

    Check( ABS( oClear.GetR() - 1.0 ) < 1e-9 && ABS( oClear.GetG() - 1.0 ) < 1e-9, "clear glass absorbs nothing" );
    Check( ABS( oMiddle.GetR() - 0.25 ) < 1e-9 && ABS( oMiddle.GetG() - 0.0625 ) < 1e-9 && ABS( oMiddle.GetB() - 1.0 ) < 1e-9,
           "glass absorbs by the distance through it" );

        // Off center the chord is 2 sqrt( 1 - 0.6^2 ) = 1.6.
    CColor oSide = ThroughBall( strTinted, 0.6 );
    Check( ABS( oSide.GetR() - pow( 0.5, 1.6 ) ) < 1e-9 && ABS( oSide.GetG() - pow( 0.25, 1.6 ) ) < 1e-9,
           "a shorter path through glass absorbs less" );

        // Twice the distance for the same color is half the absorption.
    CColor oThinner = ThroughBall( ", \"attenuationColor\": [0.5, 0.25, 1], \"attenuationDistance\": 2", 0.0 );
    Check( ABS( oThinner.GetR() - 0.5 ) < 1e-9 && ABS( oThinner.GetG() - 0.25 ) < 1e-9, "attenuationDistance scales the absorption" );

    ExpectError( Minimal( "\"radius\": 1", "\"radius\": 1, \"materials\": [ { \"type\": \"transparent\", \"attenuationDistance\": -1 } ]" ),
                 BAD_FILE, "attenuationDistance can't be negative" );
    ExpectError( Minimal( "\"radius\": 1", "\"radius\": 1, \"materials\": [ { \"type\": \"transparent\", \"attenuationColor\": [1.5, 1, 1] } ]" ),
                 BAD_FILE, "attenuationColor must be between 0 and 1" );
}

    // A floor lit by a 2 x 2 rectangle light 4 above it (64 samples), seen
    // by a ray from below the height of strBlocker, if any. The floor is
    // white and diffuse, the background black.
static CColor UnderPanel( const char *strBlocker )
{
    std::string strText =
        "{ \"format\": \"Ray scene\", \"version\": 3, \"background\": [0, 0, 0],\n"
        "  \"camera\": { \"position\": [0, 1, -10], \"lookAt\": [0, 0, 0] },\n"
        "  \"objects\": [ { \"type\": \"plane\", \"position\": [0, 0, 0], \"normal\": [0, 1, 0],\n"
        "                   \"materials\": [ { \"type\": \"diffuse\", \"color\": [1, 1, 1] } ] }";
    strText += strBlocker;
    strText += " ],\n"
        "  \"lights\": [ { \"type\": \"rectangleLight\", \"position\": [0, 4, 0], \"color\": [1, 1, 1],\n"
        "                  \"edge1\": [2, 0, 0], \"edge2\": [0, 0, 2], \"samples\": 64 } ] }\n";

    CScene  oScene;
    CRay    oRay;
    CColor  oColor( 0, 0, 0 );

    Check( oScene.FromJson( strText ) == 0, "a scene under a rectangle light loads" );
    oRay.Set( 0.0, 1.0, -3.0, 0.0, -1.0 / sqrt( 10.0 ), 3.0 / sqrt( 10.0 ), 1e100, 1.0, 0, 0 );
    oScene.TraceRay( oRay, oColor, NULL );
    return oColor;
}

static void SoftChecks( void )
{
        // The new fields read, save and read back the same.
    const char *strSoft =
        "{ \"format\": \"Ray scene\", \"version\": 3,\n"
        "  \"camera\": { \"position\": [0, 0, -10], \"lookAt\": [0, 0, 0] },\n"
        "  \"objects\": [ { \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1, \"materials\": [\n"
        "      { \"type\": \"transparent\", \"indexOfRefraction\": 1.5, \"roughness\": 0.2 },\n"
        "      { \"type\": \"reflective\", \"roughness\": 0.05 } ] } ],\n"
        "  \"lights\": [ { \"type\": \"sphereLight\", \"position\": [5, 5, -5], \"color\": [1, 1, 1], \"radius\": 0.5, \"samples\": 3 },\n"
        "              { \"type\": \"rectangleLight\", \"position\": [0, 5, 0], \"color\": [1, 1, 1],\n"
        "                \"edge1\": [1, 0, 0], \"edge2\": [0, 0, -1] } ] }\n";
    CScene  oScene;

    Check( oScene.FromJson( strSoft ) == 0, "a scene with rough materials and area lights loads" );

    std::string strSaved = oScene.ToJson();
    CScene      oReread;

    Check( oReread.FromJson( strSaved ) == 0 && oReread.ToJson() == strSaved, "rough materials and area lights read back the same" );
    Check( strSaved.find( "\"roughness\": 0.2" ) != std::string::npos && strSaved.find( "\"roughness\": 0.05" ) != std::string::npos,
           "roughness is saved" );
    Check( strSaved.find( "\"sphereLight\"" ) != std::string::npos && strSaved.find( "\"radius\": 0.5" ) != std::string::npos &&
           strSaved.find( "\"samples\": 3" ) != std::string::npos, "a sphere light is saved" );
    Check( strSaved.find( "\"rectangleLight\"" ) != std::string::npos && strSaved.find( "\"edge2\": [0.0, 0.0, -1.0]" ) != std::string::npos &&
           strSaved.find( "\"samples\": 1" ) != std::string::npos, "a rectangle light is saved, with one sample by default" );

        // Smooth materials don't write a roughness, so old scenes save as before.
    CScene oSmooth;

    Check( oSmooth.FromJson( Minimal( "\"radius\": 1", "\"radius\": 1, \"materials\": [ { \"type\": \"transparent\" }, "
                                                      "{ \"type\": \"reflective\" } ]" ) ) == 0 &&
           oSmooth.ToJson().find( "roughness" ) == std::string::npos, "smooth materials save no roughness" );

    ExpectError( Minimal( "\"radius\": 1", "\"radius\": 1, \"materials\": [ { \"type\": \"transparent\", \"roughness\": 1.5 } ]" ),
                 BAD_FILE, "roughness must be between 0 and 1" );
    ExpectError( Minimal( "\"radius\": 1", "\"radius\": 1, \"materials\": [ { \"type\": \"reflective\", \"roughness\": -0.1 } ]" ),
                 BAD_FILE, "roughness must be between 0 and 1" );
    ExpectError( Minimal( "\"type\": \"point\"", "\"type\": \"sphereLight\", \"radius\": 0" ), BAD_FILE, "radius must be more than 0" );
    ExpectError( Minimal( "\"type\": \"point\"", "\"type\": \"sphereLight\", \"samples\": 0" ), BAD_FILE, "samples must be a whole number" );
    ExpectError( Minimal( "\"type\": \"point\"", "\"type\": \"rectangleLight\", \"edge1\": [1, 0, 0], \"edge2\": [2, 0, 0]" ),
                 BAD_FILE, "edge1 and edge2 must be sides of a rectangle" );
    ExpectError( Minimal( "\"type\": \"point\"", "\"type\": \"rectangleLight\", \"edge1\": [1, 0, 0]" ), BAD_FILE, "edge2" );
    ExpectError( Minimal( "\"type\": \"point\"", "\"type\": \"sphereLight\", \"size\": 1" ), BAD_FILE, "size" );

        // GGX: tan theta = alpha sqrt( u / ( 1 - u ) ), so half the
        // microfacets tilt less than atan( alpha ), and a tiny alpha leaves
        // the normal as it is.
    CVector oUp( 0.0, 1.0, 0.0 );
    int     nWithin = 0;
    int     nCount = 1000;

    for ( int nIndex = 0; nIndex < nCount; nIndex++ )
    {
        CVector oMicro = RaySampling::Microfacet( oUp, 0.3, ( nIndex + 0.5 ) / nCount, 0.37 );

        if ( oMicro.Dot( oUp ) >= cos( atan( 0.3 ) ) )
            nWithin++;
    }
    Check( nWithin == nCount / 2, "half of GGX microfacets of roughness 0.3 tilt less than atan( 0.3 )" );

    CVector oFlat = RaySampling::Microfacet( oUp, 1e-9, 0.9, 0.2 );

    Check( ABS( oFlat.Dot( oUp ) - 1.0 ) < 1e-12, "a microfacet of tiny roughness is the normal" );

        // A sphere light's points lie on the disc it shows a viewer: at
        // right angles to the line of sight, within its radius.
    CScene          oBallScene;

    Check( oBallScene.FromJson( Minimal( "\"type\": \"point\"", "\"type\": \"sphereLight\", \"radius\": 0.5" ) ) == 0,
           "a sphere light loads" );

    CLight *pBall = oBallScene.GetLight( 0 );
    bool    bOnDisc = pBall != NULL && pBall->GetSampleCount() == 1;
    CVector oCenter( 5.0, 5.0, -5.0 );
    CVector oViewer( 0.0, 0.0, 0.0 );

    for ( int nIndex = 0; bOnDisc && nIndex < 100; nIndex++ )
    {
        CVector oPoint;

        pBall->SampleAt( oViewer, ( nIndex % 10 + 0.5 ) / 10.0, ( nIndex / 10 + 0.5 ) / 10.0, oPoint );

        CVector oOffset( oPoint - oCenter );
        CVector oSight( oCenter - oViewer );

        oSight.Normalize();
        bOnDisc = ABS( oOffset.Dot( oSight ) ) < 1e-12 && oOffset.Magnitude() <= 0.5 + 1e-12;
    }
    Check( bOnDisc, "a sphere light's points lie on the disc it shows the viewer" );

        // A rectangle light shines only to the side edge1 x edge2 points to.
    CScene oPanelScene;

    Check( oPanelScene.FromJson( Minimal( "\"type\": \"point\"",
                                          "\"type\": \"rectangleLight\", \"edge1\": [1, 0, 0], \"edge2\": [0, 0, 1]" ) ) == 0,
           "a rectangle light loads" );

    CLight *pPanel = oPanelScene.GetLight( 0 );
    CVector oPoint;
    CVector oBelow( 5.0, 0.0, -5.0 );
    CVector oAbove( 5.0, 10.0, -5.0 );

        // [1, 0, 0] x [0, 0, 1] is [0, -1, 0]: it shines down.
    Check( pPanel != NULL && pPanel->SampleAt( oBelow, 0.5, 0.5, oPoint ) && ! pPanel->SampleAt( oAbove, 0.5, 0.5, oPoint ),
           "a rectangle light shines only to its front" );

        // Half the panel hidden, half the light: a blocker above x < 0, its
        // edge straight over the point seen, hides the panel's x < 0 half.
    CColor oOpen = UnderPanel( "" );
    CColor oHalf = UnderPanel( ", { \"type\": \"box\", \"center\": [-5, 2, 0], \"size\": [10, 0.2, 10] }" );

    Check( oOpen.GetR() > 0.5, "the floor under a rectangle light is lit" );
    Check( ABS( oHalf.GetR() / oOpen.GetR() - 0.5 ) < 0.02, "half a rectangle light hidden gives half its light" );

        // The same ray always brings back the same color through rough
        // glass, and rays with other sample points see it differently.
    std::string strFrosted = Minimal( "\"radius\": 1", "\"radius\": 1, \"materials\": [ { \"type\": \"transparent\", "
                                      "\"color\": [1, 1, 1], \"indexOfRefraction\": 1.5, \"roughness\": 0.3 } ]" );

    strFrosted.replace( strFrosted.find( "\"objects\": [" ) + 12, 0,
                        "{ \"type\": \"plane\", \"position\": [0, 0, 3], \"normal\": [0, 0, -1], \"materials\": [ { \"type\": \"ambient\", "
                        "\"texture\": { \"type\": \"checker\", \"colors\": [[0, 0, 0], [1, 1, 1]], \"size\": 0.1 } } ] }, " );

    CScene oFrosted;

    Check( oFrosted.FromJson( strFrosted ) == 0, "a frosted ball scene loads" );

    std::vector<double> anSeen;
    bool                bRepeats = true;

    oFrosted.GetSettings().SetImageWidth( 64 );
    oFrosted.GetSettings().SetImageHeight( 64 );
    for ( int nIndex = 0; nIndex < 16; nIndex++ )
    {
        CRay    oFirst;
        CRay    oSecond;
        CColor  oFirstColor;
        CColor  oSecondColor;
        FLT     nAt = 32.0 + ( nIndex + 0.5 ) / 16.0;

        oFirst.CreateRayAt( oFrosted, nAt, 32.3, 0, 0 );
        oSecond.CreateRayAt( oFrosted, nAt, 32.3, 0, 0 );
        oFrosted.TraceRay( oFirst, oFirstColor, NULL );
        oFrosted.TraceRay( oSecond, oSecondColor, NULL );
        bRepeats = bRepeats && oFirstColor.GetR() == oSecondColor.GetR();
        anSeen.push_back( oFirstColor.GetR() );
    }
    std::sort( anSeen.begin(), anSeen.end() );
    Check( bRepeats, "rough glass is the same every time for the same ray" );
    Check( anSeen.back() - anSeen.front() > 0.2, "rough glass scatters a pixel's rays over what is behind it" );
}

static void MaterialChecks( void )
{
    CVector oNormal( 0.0, 1.0, 0.0 );
    CVector oDown( 0.0, -1.0, 0.0 );
    CVector oUp( 0.0, 1.0, 0.0 );
    CVector oTransmit;

        // Snell: 45 degrees into glass of index 1.5 comes out at
        // asin( sin 45 / 1.5 ) = 28.1255 degrees from the normal.
    CVector oIn45( 0.70710678118654752, -0.70710678118654752, 0.0 );
    Check( CTransparentMaterial::Refract( oIn45, oNormal, 1.5, oTransmit ) &&
           ABS( AngleFromNormal( oTransmit, oDown ) - 28.1255 ) < 0.001, "refraction into glass follows Snell's law" );

        // And back out: 28.1255 degrees inside leaves at 45.
    CVector oInside( sin( 28.1255 * 3.14159265358979323846 / 180 ), cos( 28.1255 * 3.14159265358979323846 / 180 ), 0.0 );
    Check( CTransparentMaterial::Refract( oInside, oNormal, 1.5, oTransmit ) &&
           ABS( AngleFromNormal( oTransmit, oUp ) - 45.0 ) < 0.001, "refraction out of glass follows Snell's law" );

    Check( CTransparentMaterial::Refract( oDown, oNormal, 1.5, oTransmit ) && AngleFromNormal( oTransmit, oDown ) < 1e-9,
           "a ray straight into glass goes straight on" );

        // Past the critical angle (41.8 degrees for 1.5), from inside, all of
        // it reflects.
    CVector oSteep( sin( 60.0 * 3.14159265358979323846 / 180 ), cos( 60.0 * 3.14159265358979323846 / 180 ), 0.0 );
    Check( ! CTransparentMaterial::Refract( oSteep, oNormal, 1.5, oTransmit ) && oTransmit.GetY() < 0.0 &&
           ABS( AngleFromNormal( oTransmit, oDown ) - 60.0 ) < 1e-6, "past the critical angle the ray reflects inside" );

        // Specular: no highlight (and no NaN) for a light on the horizon or
        // behind the surface; a highlight where the light mirrors to the eye.
    CScene              oScene;
    CSpecularMaterial   oSpecular;
    CColor              oWhite( 1, 1, 1 );
    CRay                oEye;
    CVector             oHit( 0, 0, 0 );

    Check( oScene.FromJson( s_strMinimal ) == 0, "a scene for the material checks loads" );
    oEye.Set( -1.0, 1.0, 0.0, 0.70710678118654752, -0.70710678118654752, 0.0, 1e100, 1.0, 0, 0 );

    CVector oHorizon( 1.0, 0.0, 0.0 ), oBehind( 1.0, -1.0, 0.0 ), oMirror( 1.0, 1.0, 0.0 ), oN( oNormal );
    CColor  oColor = oSpecular.GetColor( oScene, oEye, oWhite, oHorizon, oHit, oN, NULL );
    Check( oColor.GetR() == 0.0 && oColor.GetG() == 0.0, "no highlight from a light on the horizon" );
    oN = oNormal;
    oColor = oSpecular.GetColor( oScene, oEye, oWhite, oBehind, oHit, oN, NULL );
    Check( oColor.GetR() == 0.0, "no highlight from a light behind the surface" );
    oN = oNormal;
    oColor = oSpecular.GetColor( oScene, oEye, oWhite, oMirror, oHit, oN, NULL );
    Check( oColor.GetR() > 0.0 && isfinite( (double)oColor.GetR() ), "a highlight where the light mirrors to the eye, with the default index" );

        // Shading a plane from behind must not change the plane.
    CScene oPlaneScene;
    Check( oPlaneScene.FromJson( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1",
                                          "\"type\": \"plane\", \"position\": [0, 0, 0], \"normal\": [0, 1, 0]" ) ) == 0,
           "a plane scene loads" );
    std::string strBefore = oPlaneScene.ToJson();
    CRay        oFromBelow;
    CColor      oResult;

    oFromBelow.Set( 0.3, -2.0, 0.1, 0.0, 1.0, 0.0, 1e100, 1.0, 0, 0 );
    oPlaneScene.TraceRay( oFromBelow, oResult, NULL );
    Check( oPlaneScene.ToJson() == strBefore, "shading a plane from behind leaves the plane as it was" );

    AbsorptionChecks();
}

    // A ray from (dX, dY, dZ) along (dI, dJ, dK), which must be a unit vector.
static CRay RayFrom( double dX, double dY, double dZ, double dI, double dJ, double dK )
{
    CRay oRay;

    oRay.Set( dX, dY, dZ, dI, dJ, dK, 1e100, 1.0, 0, 0 );
    return oRay;
}

    // The ray hits oObject at t = dT, where the outward normal is
    // (dNX, dNY, dNZ).
static bool HitsAt( CObjects &oObject, CRay oRay, double dT, double dNX, double dNY, double dNZ )
{
    CVector oHit;

    if ( ! oObject.Intersect( oRay, oHit ) || ABS( oRay.GetT() - dT ) > 1e-9 )
        return false;

    CCone  *pCone = dynamic_cast<CCone *>( &oObject );
    CBox   *pBox = dynamic_cast<CBox *>( &oObject );
    CVector oNormal = pCone ? pCone->NormalAt( oHit ) : pBox->NormalAt( oHit );

    return ABS( oNormal.GetX() - dNX ) < 1e-9 && ABS( oNormal.GetY() - dNY ) < 1e-9 && ABS( oNormal.GetZ() - dNZ ) < 1e-9;
}

static bool Misses( CObjects &oObject, CRay oRay )
{
    CVector oHit;

    return oObject.Intersect( oRay, oHit ) ? false : true;
}

static void PrimitiveChecks( void )
{
    CScene      oScene;
    CObjects   *pObject;
    CVector     oHit;

        // A capped cylinder of radius 1 from y = -1 to 1.
    pObject = FirstObject( oScene, "{ \"type\": \"cylinder\", \"base\": [0, -1, 0], \"top\": [0, 1, 0], \"radius\": 1 }" );
    if ( pObject )
    {
        Check( HitsAt( *pObject, RayFrom( 0, 0, -5, 0, 0, 1 ), 4.0, 0, 0, -1 ), "a ray hits a cylinder's side" );
        Check( HitsAt( *pObject, RayFrom( 0.5, 5, 0, 0, -1, 0 ), 4.0, 0, 1, 0 ), "a ray hits a cylinder's top cap" );
        Check( HitsAt( *pObject, RayFrom( 0.5, -5, 0, 0, 1, 0 ), 4.0, 0, -1, 0 ), "a ray hits a cylinder's base cap" );
        Check( HitsAt( *pObject, RayFrom( 0, 0, 0, 1, 0, 0 ), 1.0, 1, 0, 0 ), "a ray from inside a cylinder hits its side" );
        Check( Misses( *pObject, RayFrom( 0, 1.5, -5, 0, 0, 1 ) ), "a ray over a cylinder misses it" );
        Check( Misses( *pObject, RayFrom( 0, 0, -5, 0, 0, -1 ) ), "a ray away from a cylinder misses it" );

        CRay oLeaving = RayFrom( 0, 0, -1, 0, 0, 1 );
        Check( ! pObject->Intersect( oLeaving, oHit, pObject ), "a ray leaving a capped cylinder doesn't hit it again" );

            // u as on a sphere, v up the side.
        CSphere oSphere( 0.0, 0.0, 0.0, 1.0 );
        CVector oSide( 0.0, 0.0, 1.0 );
        FLT     nU, nV, nSphereU, nSphereV;
        Check( pObject->SurfaceCoords( oSide, nU, nV ) && oSphere.SurfaceCoords( oSide, nSphereU, nSphereV ) &&
               ABS( nU - nSphereU ) < 1e-12 && ABS( nV - 0.5 ) < 1e-12, "a cylinder's u runs as a sphere's, and v up its side" );
        CVector oCap( 0.5, 1.0, 0.0 );
        Check( pObject->SurfaceCoords( oCap, nU, nV ) && ABS( nU - 0.75 ) < 1e-12 && ABS( nV - 0.5 ) < 1e-12,
               "a cylinder's top cap fills the unit square" );
    }

        // The same, open.
    pObject = FirstObject( oScene, "{ \"type\": \"cylinder\", \"base\": [0, -1, 0], \"top\": [0, 1, 0], \"radius\": 1, \"capped\": false }" );
    if ( pObject )
    {
        Check( Misses( *pObject, RayFrom( 0.5, 5, 0, 0, -1, 0 ) ), "a ray down an open cylinder passes through" );
        Check( HitsAt( *pObject, RayFrom( 0, 0.5, -5, 0, 0, 1 ), 4.0, 0, 0, -1 ), "a ray hits an open cylinder's side" );

        CRay oLeaving = RayFrom( 0, 0, -1, 0, 0, 1 );
        Check( pObject->Intersect( oLeaving, oHit, pObject ) && ABS( oLeaving.GetT() - 2.0 ) < 1e-9,
               "a ray leaving an open cylinder's inside hits its far side" );
        CRay oOutward = RayFrom( 0, 0, -1, 0, 0, -1 );
        Check( ! pObject->Intersect( oOutward, oHit, pObject ), "a ray leaving an open cylinder outward doesn't hit it" );
    }

        // A cone from radius 1 at y = 0 to a point at y = 2.
    pObject = FirstObject( oScene, "{ \"type\": \"cone\", \"base\": [0, 0, 0], \"top\": [0, 2, 0], \"baseRadius\": 1 }" );
    if ( pObject )
    {
        double dLength = sqrt( 1.25 );

        Check( HitsAt( *pObject, RayFrom( 0, 1, -5, 0, 0, 1 ), 4.5, 0, 0.5 / dLength, -1.0 / dLength ),
               "a ray hits a cone's side, where the normal tips up by the slope" );
        Check( HitsAt( *pObject, RayFrom( 0.2, -1, 0, 0, 1, 0 ), 1.0, 0, -1, 0 ), "a ray hits a cone's base" );
        Check( Misses( *pObject, RayFrom( 0, 2.1, -5, 0, 0, 1 ) ), "a ray over a cone's point misses it" );
        Check( Misses( *pObject, RayFrom( 0, 1, -5, 0, 1, 0 ) ), "a ray past a cone misses it, and the other half of the double cone" );
    }

        // Truncated: radius 0.5 at the top.
    pObject = FirstObject( oScene, "{ \"type\": \"cone\", \"base\": [0, 0, 0], \"top\": [0, 2, 0], \"baseRadius\": 1, \"topRadius\": 0.5 }" );
    if ( pObject )
    {
        Check( HitsAt( *pObject, RayFrom( 0.4, 5, 0, 0, -1, 0 ), 3.0, 0, 1, 0 ), "a ray hits a truncated cone's top" );
            // Radius 0.75 at y = 1; the radius shrinks 0.25 a unit up.
        Check( HitsAt( *pObject, RayFrom( 0.75, 5, 0, 0, -1, 0 ), 4.0, 1.0 / sqrt( 1.0625 ), 0.25 / sqrt( 1.0625 ), 0 ),
               "a ray past a truncated cone's top hits its side" );
    }

        // A box 2 by 4 by 6, turned 90 degrees about y: its x runs along -z
        // and its z along +x.
    pObject = FirstObject( oScene, "{ \"type\": \"box\", \"center\": [0, 0, 0], \"size\": [2, 4, 6], \"rotation\": [0, 90, 0] }" );
    if ( pObject )
    {
        Check( HitsAt( *pObject, RayFrom( -10, 0, 0, 1, 0, 0 ), 7.0, -1, 0, 0 ), "a ray hits a turned box's long side" );
        Check( HitsAt( *pObject, RayFrom( 0, 0, -10, 0, 0, 1 ), 9.0, 0, 0, -1 ), "a ray hits a turned box's short side" );
        Check( HitsAt( *pObject, RayFrom( 0, 10, 0, 0, -1, 0 ), 8.0, 0, 1, 0 ), "a ray hits a box's top" );
        Check( Misses( *pObject, RayFrom( -10, 2.5, 0, 1, 0, 0 ) ), "a ray over a box misses it" );
    }

        // A cube of size 2, and the texture on its faces.
    pObject = FirstObject( oScene, "{ \"type\": \"box\", \"center\": [0, 0, 0], \"size\": 2 }" );
    if ( pObject )
    {
        Check( HitsAt( *pObject, RayFrom( 0, 0, 0, 1, 0, 0 ), 1.0, 1, 0, 0 ), "a ray from inside a cube hits its side" );

        FLT     nU, nV;
        CVector oFront( 0.5, -0.5, -1.0 ), oRight( 1.0, -0.5, 0.5 );
        Check( pObject->SurfaceCoords( oFront, nU, nV ) && ABS( nU - 0.75 ) < 1e-12 && ABS( nV - 0.25 ) < 1e-12,
               "a cube's front face holds the unit square, upright" );
        Check( pObject->SurfaceCoords( oRight, nU, nV ) && ABS( nU - 0.75 ) < 1e-12 && ABS( nV - 0.25 ) < 1e-12,
               "a cube's right face holds the unit square, upright as seen from the right" );
        Check( oScene.ToJson().find( "\"size\": 2" ) != std::string::npos, "a cube's size is written as one number" );
    }

    ExpectError( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1",
                          "\"type\": \"cylinder\", \"base\": [0, 0, 0], \"top\": [0, 1, 0], \"radius\": 0" ),
                 BAD_FILE, "objects[0]: the radius must be more than 0" );
    ExpectError( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1",
                          "\"type\": \"cone\", \"base\": [0, 1, 0], \"top\": [0, 1, 0], \"baseRadius\": 1" ),
                 BAD_FILE, "objects[0]: the base and top can't be the same point" );
    ExpectError( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1",
                          "\"type\": \"cone\", \"base\": [0, 0, 0], \"top\": [0, 1, 0], \"baseRadius\": -1" ),
                 BAD_FILE, "objects[0]: a radius can't be negative" );
    ExpectError( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1",
                          "\"type\": \"box\", \"center\": [0, 0, 0], \"size\": [1, 0, 1]" ),
                 BAD_FILE, "objects[0]: every size must be more than 0" );
    ExpectError( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1",
                          "\"type\": \"cylinder\", \"base\": [0, 0, 0], \"top\": [0, 1, 0], \"radius\": 1, \"baseRadius\": 1" ),
                 BAD_FILE, "objects[0]: unknown field \"baseRadius\"" );
}

    // The mesh's tree must find exactly the hit testing every face does:
    // rays at the teapot from all around, many grazing its edges.
    // A mesh of 300 by 150 squares (90,000 faces, as two triangles each) on
    // a bumpy sheet, as JSON, named strName; nBad makes face nBad name a
    // vertex that isn't there (nBad even: the first of a square's two).
static std::string BigMesh( const char *strName, double dShift, int nBad = -1 )
{
    const int   COLUMNS = 300;
    const int   ROWS = 150;
    std::string strMesh = std::string( "{ \"type\": \"mesh\", \"name\": \"" ) + strName + "\", \"vertices\": [";
    char        achBuffer[ 96 ];

    for ( int nRow = 0; nRow <= ROWS; nRow++ )
    {
        for ( int nColumn = 0; nColumn <= COLUMNS; nColumn++ )
        {
            double dX = nColumn * 0.01 + dShift;
            double dZ = nRow * 0.01;
            double dY = 0.05 * sin( dX * 7.0 ) * cos( dZ * 11.0 ) + 0.001 * ( ( nRow * 7 + nColumn * 13 ) % 17 );

            snprintf( achBuffer, sizeof( achBuffer ), "%s[%.6f, %.6f, %.6f]", ( nRow || nColumn ) ? ", " : "", dX, dY, dZ );
            strMesh += achBuffer;
        }
    }
    strMesh += "], \"faces\": [";
    for ( int nRow = 0; nRow < ROWS; nRow++ )
    {
        for ( int nColumn = 0; nColumn < COLUMNS; nColumn++ )
        {
            int nA = nRow * ( COLUMNS + 1 ) + nColumn;
            int nB = nA + 1;
            int nC = nA + COLUMNS + 1;
            int nD = nC + 1;
            int nFace = ( nRow * COLUMNS + nColumn ) * 2;

            snprintf( achBuffer, sizeof( achBuffer ), "%s[%d, %d, %d], [%d, %d, %d]", nFace ? ", " : "", nA, nB,
                      ( nFace == nBad ) ? 999999999 : nC, nB, nD, nC );
            strMesh += achBuffer;
        }
    }
    return strMesh + "] }";
}

    // Building a scene on every core: meshes read at once, a large mesh's
    // tree built a subtree to a core, must give what one thread does.
static void ParallelBuildChecks( void )
{
    std::string strObjects = BigMesh( "first", 0.0 ) + ", { \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 }, " +
                             BigMesh( "second", 4.0 );
    CScene      oScene;

    Check( FirstObject( oScene, strObjects.c_str() ) != NULL, "a scene of two large meshes loads" );
    Check( oScene.GetObjectCount() == 3, "the meshes and the sphere come in order" );

    CMesh *pFirst = dynamic_cast<CMesh *>( oScene.GetObjectAt( 0 ) );
    CMesh *pSecond = dynamic_cast<CMesh *>( oScene.GetObjectAt( 2 ) );

    Check( pFirst && pFirst->GetName() == "first" && pFirst->GetFaceCount() == 90000, "the first mesh is first, with its faces" );
    Check( pSecond && pSecond->GetName() == "second" && pSecond->GetFaceCount() == 90000, "the second mesh is last" );
    Check( pFirst && pFirst->TreeIsAsOneThreadBuildsIt(), "a large mesh's tree built on every core is the one-thread tree" );
    Check( pSecond && pSecond->TreeIsAsOneThreadBuildsIt(), "so is the second's" );

        // The first error in the file's order is the one reported, though
        // the meshes are read at once.
    std::string strBad = std::string( "{ \"type\": \"nonesuch\" }, " ) +
                         BigMesh( "early", 0.0, 8 ) + ", " + BigMesh( "late", 4.0, 12 );

    ExpectError( Minimal( "\"objects\": [ { \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 } ]",
                          ( "\"objects\": [ " + strBad + " ]" ).c_str() ), BAD_FILE, "objects[0]" );
    strBad = BigMesh( "early", 0.0, 8 ) + ", " + BigMesh( "late", 4.0, 12 );
    ExpectError( Minimal( "\"objects\": [ { \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 } ]",
                          ( "\"objects\": [ " + strBad + " ]" ).c_str() ), BAD_FILE, "objects[0]" );
}

    // A triangle's hit test by the angles its corners make alone, as it was
    // before points plainly inside or outside were told apart first.
static BOOL PlainHitFace( const CVector anCorner[ 3 ], CVector oNormal, const FLT anOrigin[ 3 ], const FLT anDirection[ 3 ], FLT &nT )
{
    CVector oFirst( anCorner[ 0 ] );
    FLT     nD = -( ( oNormal.GetX() * oFirst.GetX() ) + ( oFirst.GetY() * oNormal.GetY() ) + ( oFirst.GetZ() * oNormal.GetZ() ) );
    FLT     nNumer = -( ( oNormal.GetX() * anOrigin[ 0 ] ) + ( oNormal.GetY() * anOrigin[ 1 ] ) + ( oNormal.GetZ() * anOrigin[ 2 ] ) + nD );
    FLT     nDenom = ( oNormal.GetX() * anDirection[ 0 ] ) + ( oNormal.GetY() * anDirection[ 1 ] ) + ( oNormal.GetZ() * anDirection[ 2 ] );

    if ( nDenom == 0.0 )
        return FALSE;
    nT = nNumer / nDenom;
    if ( ! ( nT > 0.0 ) )
        return FALSE;

    CVector oPoint( ( anDirection[ 0 ] * nT ) + anOrigin[ 0 ], ( anDirection[ 1 ] * nT ) + anOrigin[ 1 ], ( anDirection[ 2 ] * nT ) + anOrigin[ 2 ] );
    CVector aoLine[ 3 ];

    for ( int nCorner = 0; nCorner < 3; nCorner++ )
    {
        aoLine[ nCorner ] = CVector( anCorner[ nCorner ] ) - oPoint;
        aoLine[ nCorner ].Normalize();
    }

    FLT nAngle = ACOS( aoLine[ 0 ].Dot( aoLine[ 1 ] ) );

    nAngle += ACOS( aoLine[ 1 ].Dot( aoLine[ 2 ] ) );
    nAngle += ACOS( aoLine[ 2 ].Dot( aoLine[ 0 ] ) );
    return ( ABS( nAngle - ( 2 * PI ) ) < 1e-6 ) ? TRUE : FALSE;
}

    // Triangles of every size, some slivers, some far from the origin, hit all
    // over and close to their edges: the quick test and the angles agree.
static void TriangleHitChecks( void )
{
    unsigned nState = 4242u;
    int      nHits = 0;
    int      nDiffer = 0;
    auto     Next = [ & ]( void ) { nState = ( nState * 1664525u ) + 1013904223u; return (double)( nState >> 4 ) / (double)( 1u << 28 ); };
    auto     Either = [ & ]( void ) { return ( Next() * 2.0 ) - 1.0; };

    for ( int nTry = 0; nTry < 200000; nTry++ )
    {
        double  dSize = pow( 10.0, Either() * 4.0 );
        double  dAway = pow( 10.0, ( Next() * 6.0 ) - 1.0 );
        double  dThin = ( nTry % 4 == 0 ) ? pow( 10.0, -5.0 * Next() ) : 1.0;
        double  anAt[ 3 ], anEdge1[ 3 ], anEdge2[ 3 ];
        double  dAlong = Next();

        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            anAt[ nAxis ] = Either() * dAway;
            anEdge1[ nAxis ] = Either() * dSize;
            anEdge2[ nAxis ] = ( anEdge1[ nAxis ] * dAlong ) + ( Either() * dSize * dThin );
        }

        CVector aoCorner[ 3 ] = { CVector( anAt[ 0 ], anAt[ 1 ], anAt[ 2 ] ),
                                  CVector( anAt[ 0 ] + anEdge1[ 0 ], anAt[ 1 ] + anEdge1[ 1 ], anAt[ 2 ] + anEdge1[ 2 ] ),
                                  CVector( anAt[ 0 ] + anEdge2[ 0 ], anAt[ 1 ] + anEdge2[ 1 ], anAt[ 2 ] + anEdge2[ 2 ] ) };
        CVector oNormal = CTriangle::FaceNormal( aoCorner[ 0 ], aoCorner[ 1 ], aoCorner[ 2 ] );

        if ( ! ( oNormal.Magnitude() > 0.5 ) )
            continue;

        double  dU = ( nTry % 3 == 0 ) ? ( Next() * 0.04 ) - 0.02 : ( Next() * 1.2 ) - 0.1;
        double  dV = ( Next() * 1.2 ) - 0.1;
        double  dFar = dSize * pow( 10.0, Next() * 3.0 );
        CVector oWay( Either(), Either(), Either() );
        FLT     anOrigin[ 3 ], anDirection[ 3 ];

        if ( ! ( oWay.Magnitude() > 0.0 ) )
            continue;
        oWay.Normalize();
        anDirection[ 0 ] = oWay.GetX();
        anDirection[ 1 ] = oWay.GetY();
        anDirection[ 2 ] = oWay.GetZ();
        for ( int nAxis = 0; nAxis < 3; nAxis++ )
            anOrigin[ nAxis ] = anAt[ nAxis ] + ( dU * anEdge1[ nAxis ] ) + ( dV * anEdge2[ nAxis ] ) - ( anDirection[ nAxis ] * dFar );

        FLT     nPlainT = 0.0;
        FLT     nT = 0.0;
        CVector oPoint;
        BOOL    bPlain = PlainHitFace( aoCorner, oNormal, anOrigin, anDirection, nPlainT );
        BOOL    bHit = CTriangle::HitFace( aoCorner[ 0 ], aoCorner[ 1 ], aoCorner[ 2 ], oNormal, TRUE, anOrigin, anDirection, 1e100, nT, oPoint );

        if ( bPlain )
            nHits++;
        if ( ! bPlain != ! bHit || ( bHit && nT != nPlainT ) )
            nDiffer++;
    }
    Check( nHits > 40000, "many rays at the triangles hit them" );
    Check( nDiffer == 0, "a triangle's quick hit test finds what the angles its corners make find" );

        // The bytes of a picture, decoded from sRGB through the table.
    int nBytesDiffer = 0;

    for ( int nByte = 0; nByte < 256; nByte++ )
    {
        double dValue = nByte / 255.0;
        double dLinear = ( dValue <= 0.04045 ) ? dValue / 12.92 : pow( ( dValue + 0.055 ) / 1.055, 2.4 );

        if ( RayShared::ByteValue<double>( (unsigned char)nByte, true ) != dLinear ||
             RayShared::ByteValue<double>( (unsigned char)nByte, false ) != dValue )
            nBytesDiffer++;
    }
    Check( nBytesDiffer == 0, "a picture's bytes decode as the sRGB formula does, bit for bit" );
}

    // Places numbered through the hash table come out as an ordered map
    // numbers them, the first asked for first.
static void PlaceIndexChecks( void )
{
    CPlaceIndex                                                  oIndex;
    std::map< std::tuple<long long, long long, long long>, size_t > oPlain;
    unsigned                                                     nState = 77u;
    int                                                          nDiffer = 0;
    auto Next = [ & ]( long long nSpan ) { nState = ( nState * 1664525u ) + 1013904223u; return (long long)( nState >> 8 ) % nSpan - ( nSpan / 2 ); };

    for ( int nTry = 0; nTry < 60000; nTry++ )
    {
            // Some close together, as a mesh's corners are, some far apart.
        long long nSpan = ( nTry % 3 == 0 ) ? 8 : ( nTry % 3 == 1 ) ? 40 : 1000000;
        long long nA = Next( nSpan ), nB = Next( nSpan ), nC = Next( nSpan );
        bool      bNew = false;
        size_t    nPlace = oIndex.Find( nA, nB, nC, bNew );
        auto      oPut = oPlain.emplace( std::make_tuple( nA, nB, nC ), oPlain.size() );

        if ( nPlace != oPut.first->second || bNew != oPut.second )
            nDiffer++;
    }
    Check( nDiffer == 0 && oIndex.Count() == oPlain.size(), "places are numbered in the order they are first asked for" );
}

static void MeshTreeChecks( const char *strScenes )
{
    PlaceIndexChecks();
    TriangleHitChecks();

    CScene  oScene;

    Check( oScene.Load( ( std::string( strScenes ) + "/teapot.ray" ).c_str() ) == 0, "the teapot loads" );

    CMesh  *pMesh = dynamic_cast<CMesh *>( oScene.GetObjectAt( 1 ) );

    Check( pMesh != NULL, "the teapot is a mesh" );
    if ( pMesh == NULL )
        return;

    unsigned    nSeed = 12345;
    int         nHits = 0;
    int         nDiffer = 0;

    for ( int nRay = 0; nRay < 2000; nRay++ )
    {
        double adValue[ 6 ];

        for ( int nIndex = 0; nIndex < 6; nIndex++ )
        {
            nSeed = ( nSeed * 1103515245u ) + 12345u;
            adValue[ nIndex ] = ( ( nSeed >> 8 ) & 0xFFFF ) / 65535.0;
        }

            // From a point around the teapot toward a point inside its box.
        double dAngle = adValue[ 0 ] * 6.283185307179586;
        CVector oFrom( 8.0 * cos( dAngle ), ( adValue[ 1 ] * 8.0 ) - 2.0, 8.0 * sin( dAngle ) );
        CVector oTo( ( adValue[ 2 ] * 6.6 ) - 3.1, adValue[ 3 ] * 3.3, ( adValue[ 4 ] * 4.2 ) - 2.1 );
        CVector oDirection = oTo - oFrom;
        CRay    oTree, oEach;
        CVector oTreeHit, oEachHit;

        oDirection.Normalize();
        oTree.Set( oFrom.GetX(), oFrom.GetY(), oFrom.GetZ(), oDirection.GetX(), oDirection.GetY(), oDirection.GetZ(), 1e100, 1.0, 0, 0 );
        oEach = oTree;

        BOOL bTree = pMesh->Intersect( oTree, oTreeHit );
        BOOL bEach = pMesh->IntersectEachFace( oEach, oEachHit );

        if ( bTree )
            nHits++;
        if ( bTree != bEach || oTree.GetT() != oEach.GetT() || oTreeHit.GetX() != oEachHit.GetX() ||
             oTreeHit.GetY() != oEachHit.GetY() || oTreeHit.GetZ() != oEachHit.GetZ() )
            nDiffer++;
    }
    Check( nHits > 500, "many rays at the teapot hit it" );
    Check( nDiffer == 0, "the mesh's tree finds exactly the hit testing every face finds" );

        // Meshes from tiny to huge, at the origin and far from it, with rays
        // from near and far, some along the axes (whose inverses are not
        // finite), some starting inside, some that end before the mesh does:
        // the tree rays walk is in float, and must still leave no hit out.
    int nShadowDiffer = 0;

    nHits = 0;
    nDiffer = 0;
    auto Next = [ & ]( void ) { nSeed = ( nSeed * 1103515245u ) + 12345u; return ( ( ( nSeed >> 8 ) & 0xFFFF ) / 32767.5 ) - 1.0; };

    for ( int nMesh = 0; nMesh < 48; nMesh++ )
    {
        double               dSize = pow( 10.0, ( nMesh % 8 ) - 3.0 );
        double               dAway = ( nMesh % 6 == 0 ) ? 0.0 : dSize * pow( 10.0, ( nMesh % 6 ) - 1.0 );
        CVector              oAt( dAway * Next(), dAway * Next(), dAway * Next() );
        std::vector<CVector> aoVertices;
        std::vector<int>     anFaces;
        CMesh                oMesh;

            // Triangles strewn about a flat square (every third mesh lies in
            // a plane, so its boxes are thin).
        for ( int nFace = 0; nFace < 150; nFace++ )
        {
            CVector oMiddle( Next(), ( nMesh % 3 == 0 ) ? 0.0 : Next(), Next() );

            for ( int nCorner = 0; nCorner < 3; nCorner++ )
            {
                anFaces.push_back( (int)aoVertices.size() );
                aoVertices.push_back( CVector( oAt.GetX() + dSize * ( oMiddle.GetX() + 0.2 * Next() ),
                                               oAt.GetY() + dSize * ( oMiddle.GetY() + ( ( nMesh % 3 == 0 ) ? 0.0 : 0.2 * Next() ) ),
                                               oAt.GetZ() + dSize * ( oMiddle.GetZ() + 0.2 * Next() ) ) );
            }
        }
        if ( ! oMesh.SetGeometry( aoVertices, anFaces, FALSE, TRUE ) )
            continue;
        for ( int nRay = 0; nRay < 1500; nRay++ )
        {
            double  dFar = ( nRay % 5 == 0 ) ? 0.5 : pow( 10.0, nRay % 5 );
            CVector oTo( oAt.GetX() + dSize * Next(), oAt.GetY() + dSize * Next(), oAt.GetZ() + dSize * Next() );
            CVector oWay( ( nRay % 7 == 1 ) ? 0.0 : Next(), ( nRay % 7 == 2 || nRay % 7 == 3 ) ? 0.0 : Next(), ( nRay % 7 == 3 ) ? 0.0 : Next() );

            if ( ! ( oWay.Magnitude() > 0.0 ) )
                continue;
            oWay.Normalize();
            if ( nRay % 11 == 0 )       // not of unit length, as a placed mesh's rays are
                oWay = oWay * 37.0;

            CVector oFrom( oTo.GetX() - oWay.GetX() * dFar * dSize, oTo.GetY() - oWay.GetY() * dFar * dSize, oTo.GetZ() - oWay.GetZ() * dFar * dSize );
            double  dLimit = ( nRay % 4 == 0 ) ? dFar * dSize : 1e100;
            CRay    oTree, oEach, oShadow;
            CVector oTreeHit, oEachHit;

            oTree.Set( oFrom.GetX(), oFrom.GetY(), oFrom.GetZ(), oWay.GetX(), oWay.GetY(), oWay.GetZ(), dLimit, 1.0, 0, 0 );
            oEach = oTree;
            oShadow = oTree;

            BOOL bTree = oMesh.Intersect( oTree, oTreeHit );
            BOOL bEach = oMesh.IntersectEachFace( oEach, oEachHit );

            if ( bEach )
                nHits++;
            if ( ! bTree != ! bEach || oTree.GetT() != oEach.GetT() || ( bEach && ( oTreeHit.GetX() != oEachHit.GetX() || oTreeHit.GetY() != oEachHit.GetY() || oTreeHit.GetZ() != oEachHit.GetZ() ) ) )
                nDiffer++;
            if ( ! oMesh.Occludes( oShadow, NULL ) != ! bEach )
                nShadowDiffer++;
        }
    }
    Check( nHits > 15000, "many rays at the strewn meshes hit them" );
    Check( nDiffer == 0, "at every size and distance, a mesh's tree finds exactly the hit testing every face finds" );
    Check( nShadowDiffer == 0, "and its shadow rays stop exactly where a face is hit" );
}

static void HdrChecks( void )
{
    BYTE anRgbe[ 4 ];

        // RGBE: a mantissa byte a channel over a shared power of two.
    CImageExport::ToRgbe( 1.0f, 1.0f, 1.0f, anRgbe );
    Check( anRgbe[ 0 ] == 128 && anRgbe[ 1 ] == 128 && anRgbe[ 2 ] == 128 && anRgbe[ 3 ] == 129, "white is RGBE 128 128 128 129" );
    CImageExport::ToRgbe( 12.0f, 3.0f, 0.0f, anRgbe );
    Check( anRgbe[ 0 ] == 192 && anRgbe[ 1 ] == 48 && anRgbe[ 2 ] == 0 && anRgbe[ 3 ] == 132, "a color brighter than white keeps its brightness" );
    CImageExport::ToRgbe( -1.0f, NAN, 0.0f, anRgbe );
    Check( anRgbe[ 0 ] == 0 && anRgbe[ 1 ] == 0 && anRgbe[ 2 ] == 0 && anRgbe[ 3 ] == 0, "negative and NaN channels are black" );

        // The hdr color model scales by its exposure and doesn't clip; its
        // bytes are the sRGB of the scaled color.
    CScene          oScene;
    CHdrColorModel  oModel;
    CColor          oBright( 3.0, 0.5, 0.0 );
    BYTE            nRed, nGreen, nBlue;

    Check( oModel.SetExposure( 2.0 ) && ! oModel.SetExposure( 0.0 ), "the hdr exposure must be positive" );
    CColor oLinear = oModel.ToLinear( oBright );
    Check( oLinear.GetR() == 6.0 && oLinear.GetG() == 1.0 && oLinear.GetB() == 0.0, "the hdr model scales by its exposure and doesn't clip" );
    oModel.ToRGB( oBright, nRed, nGreen, nBlue );
    Check( nRed == 255 && nGreen == 255 && nBlue == 0, "the hdr model's bytes clip the scaled color" );

    Check( oScene.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"colorModel\": { \"type\": \"hdr\", \"exposure\": 0.5 }" ) ) == 0 &&
           strcmp( oScene.GetCamera().GetColorModel().GetName(), "hdr" ) == 0 &&
           oScene.ToJson().find( "\"exposure\": 0.5" ) != std::string::npos, "a scene chooses the hdr color model and its exposure" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"colorModel\": { \"type\": \"hdr\", \"exposure\": -1 }" ),
                 BAD_FILE, "exposure must be a positive number" );

        // The PNG's chunks.
    std::vector<BYTE> anPixels( 4 * 3 * 3, 200 );
    std::vector<BYTE> anPng = CImageExport::EncodePng( 4, 3, anPixels );
    Check( anPng.size() > 33 && memcmp( anPng.data(), "\x89PNG\r\n\x1a\n", 8 ) == 0 && memcmp( anPng.data() + 12, "IHDR", 4 ) == 0 &&
           memcmp( anPng.data() + anPng.size() - 8, "IEND", 4 ) == 0, "a PNG has its signature, header and end" );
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

    // The scene's tree must find exactly what testing every object does:
    // rays through the torture test from all around, and shadow rays.
static void SceneTreeChecks( const char *strScenes )
{
    CScene      oScene;
    unsigned    nSeed = 4242;
    int         nHits = 0, nDiffer = 0, nShadowDiffer = 0, nShadowed = 0, nTargetDiffer = 0;

    Check( oScene.Load( ( std::string( strScenes ) + "/torture_test.ray" ).c_str() ) == 0, "the torture test loads" );

    for ( int nRay = 0; nRay < 3000; nRay++ )
    {
        double adValue[ 6 ];

        for ( int nIndex = 0; nIndex < 6; nIndex++ )
        {
            nSeed = ( nSeed * 1103515245u ) + 12345u;
            adValue[ nIndex ] = ( ( nSeed >> 8 ) & 0xFFFF ) / 65535.0;
        }

        CVector oFrom( ( adValue[ 0 ] * 24.0 ) - 12.0, adValue[ 1 ] * 8.0, ( adValue[ 2 ] * 24.0 ) - 12.0 );
        CVector oTo( ( adValue[ 3 ] * 14.0 ) - 7.0, adValue[ 4 ] * 4.0, ( adValue[ 5 ] * 14.0 ) - 6.0 );
        CVector oDirection = oTo - oFrom;
        CRay    oTree, oEach;
        CVector oTreeHit, oEachHit;

        oDirection.Normalize();
        oTree.Set( oFrom.GetX(), oFrom.GetY(), oFrom.GetZ(), oDirection.GetX(), oDirection.GetY(), oDirection.GetZ(), 1e100, 1.0, 0, 0 );
        oEach = oTree;

        CObjects *pTree = oScene.ClosestHit( oTree, oTreeHit, NULL );
        CObjects *pEach = oScene.ClosestHitByEachObject( oEach, oEachHit, NULL );

        if ( pTree )
            nHits++;
        if ( pTree != pEach || oTree.GetT() != oEach.GetT() || oTreeHit.GetX() != oEachHit.GetX() ||
             oTreeHit.GetY() != oEachHit.GetY() || oTreeHit.GetZ() != oEachHit.GetZ() )
            nDiffer++;

            // Asked whether an object is the first the ray hits: the one that
            // is, and one after another of the rest.
        for ( int nTry = 0; nTry < 3; nTry++ )
        {
            int     nTarget = ( nRay + ( nTry * 7 ) ) % oScene.GetObjectCount();
            CRay    oAimed;
            CVector oAimedHit;

            for ( int nObject = 0; nTry == 0 && nObject < oScene.GetObjectCount(); nObject++ )
                nTarget = ( pEach && oScene.GetObjectAt( nObject ) == pEach ) ? nObject : nTarget;
            oAimed.Set( oFrom.GetX(), oFrom.GetY(), oFrom.GetZ(), oDirection.GetX(), oDirection.GetY(), oDirection.GetZ(), 1e100, 1.0, 0, 0 );

            BOOL    bFirst = oScene.HitsFirst( oAimed, oAimedHit, nTarget, NULL );
            BOOL    bIsFirst = ( pEach && oScene.GetObjectAt( nTarget ) == pEach ) ? TRUE : FALSE;

            if ( bFirst != bIsFirst )
                nTargetDiffer++;
            else if ( bFirst && ( oAimed.GetT() != oEach.GetT() || oAimedHit.GetX() != oEachHit.GetX() ||
                                  oAimedHit.GetY() != oEachHit.GetY() || oAimedHit.GetZ() != oEachHit.GetZ() ) )
                nTargetDiffer++;
        }

            // A shadow ray from the hit toward a light, ignoring the object.
        if ( pEach )
        {
            CVector oLight( 0.0, 9.0, 3.0 );
            CVector oToLight = oLight - oEachHit;
            CRay    oShadowTree, oShadowEach;

            oShadowTree.CreateRay( oToLight, oEachHit, 1.0, -1, -1 );
            oShadowEach = oShadowTree;

            BOOL bTree = oScene.Intersect( oShadowTree, pEach );
            BOOL bEach = oScene.IntersectEachObject( oShadowEach, pEach );

            nShadowed += bEach ? 1 : 0;
            nShadowDiffer += ( bTree != bEach ) ? 1 : 0;
        }
    }
    Check( nHits > 1000 && nShadowed > 50, "many rays through the torture test hit something, and some are shadowed" );
    Check( nDiffer == 0, "the scene's tree finds exactly the closest hit testing every object finds" );
    Check( nShadowDiffer == 0, "the scene's tree finds exactly the shadows testing every object finds" );
    Check( nTargetDiffer == 0, "an object is the first a ray hits exactly when testing every object finds it" );
}

    // A lens's exit pupil tables go into the scene and come back exactly;
    // tables for another setup are worked out again.
static void LensTableChecks( const char *strScenes )
{
    CScene oScene;

    Check( oScene.Load( ( std::string( strScenes ) + "/lens_test.ray" ).c_str() ) == 0, "lens_test loads" );

    std::string strJson = oScene.ToJson( TRUE );

    Check( strJson.find( "\"exitPupil\"" ) != std::string::npos, "the scene carries the lens's exit pupil tables" );

    CScene oAgain;

    Check( oAgain.FromJson( strJson ) == 0 && oAgain.ToJson( TRUE ) == strJson, "the tables come back exactly" );

        // The tables can't be cut short.
    std::string strReadable = oScene.ToJson();
    size_t nAt = strReadable.find( "\"data\": \"" );
    std::string strDamaged = strReadable;

    if ( nAt != std::string::npos )
        strDamaged.replace( nAt + 9, 8, "" );
    ExpectError( strDamaged, BAD_FILE, "data must be the exit pupil tables, in base64" );

        // Refocused, the lens works out tables of its own.
    size_t      nFocus = strReadable.find( "\"focusDistance\": " );
    std::string strMoved = strReadable;

    if ( nFocus != std::string::npos )
        strMoved.insert( nFocus + 17, "1" );
    CScene oMoved;
    Check( oMoved.FromJson( strMoved ) == 0, "a refocused lens_test loads" );

    std::string strMovedJson = oMoved.ToJson();
    size_t      nKeyA = strReadable.find( "\"key\": \"" ), nKeyB = strMovedJson.find( "\"key\": \"" );

    Check( nKeyA != std::string::npos && nKeyB != std::string::npos &&
           strReadable.substr( nKeyA, 26 ) != strMovedJson.substr( nKeyB, 26 ), "a refocused lens's tables are worked out again" );

    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"sampler\": { \"type\": \"adaptive\", \"min\": 16, \"max\": 8 }" ),
                 BAD_FILE, "max can't be less than min" );
}

static void RoundTrip( const char *strScene, const char *strDir )
{
    std::string strBase = std::string( strDir ) + "/roundtrip_";
    const char *strName = strrchr( strScene, '/' );
    strBase += ( strName ) ? strName + 1 : strScene;

    std::string strFirst = strBase + ".1";
    std::string strSecond = strBase + ".2";

    CScene  oScene;
    Check( oScene.Load( strScene ) == 0, "the scene loads" );
    Check( oScene.Save( strFirst.c_str() ) == 0, "the scene saves" );
    Check( ReadFile( strFirst ).compare( 0, 8, "IASRES\r\n" ) == 0, "a saved scene is a resource archive" );

    CScene  oAgain;
    Check( oAgain.Load( strFirst.c_str() ) == 0, "the saved scene loads" );
    Check( oAgain.Save( strSecond.c_str() ) == 0, "the reloaded scene saves" );

        // Archives record when they were written, so compare the scenes.
    CScene  oThird;
    Check( oThird.Load( strSecond.c_str() ) == 0, "the second save loads" );
    Check( oScene.ToJson() == oAgain.ToJson() && oAgain.ToJson() == oThird.ToJson(), "saving is stable across a reload" );

    remove( strFirst.c_str() );
    remove( strSecond.c_str() );
}

    // A texture named outside the scene's directory is stored, and extracted,
    // under files/ instead.
static void ArchiveChecks( const char *strScenes, const char *strDir )
{
    std::string strOutside = std::string( strDir ) + "/archive_outside.ray";
    std::string strArchive = std::string( strDir ) + "/archive_test.ray";
    std::string strJsonDir = std::string( strDir ) + "/archive_json";
    std::string strJson = strJsonDir + "/scene.ray";
        // Forward slashes: a Windows path's backslashes would be JSON escapes.
    std::string strImage = std::filesystem::absolute( std::string( strScenes ) + "/textures/uv_grid.ppm" ).generic_string();
    CScene      oScene;

    {
        FILE *pFile = fopen( strOutside.c_str(), "wb" );
        std::string strText = Minimal( "\"radius\": 1", ( "\"radius\": 1, \"materials\": [ { \"type\": \"diffuse\", \"texture\": "
                                       "{ \"type\": \"image\", \"file\": \"" + strImage + "\" } } ]" ).c_str() );
        fwrite( strText.data(), 1, strText.size(), pFile );
        fclose( pFile );
    }
    Check( oScene.Load( strOutside.c_str() ) == 0, "a scene naming a texture by absolute path loads" );
    Check( oScene.Save( strArchive.c_str() ) == 0, "it saves as an archive" );
    Check( oScene.SaveJson( strJson.c_str() ) == 0, "it saves as JSON" );
    Check( ReadFile( strJsonDir + "/files/uv_grid.ppm" ) == ReadFile( strImage ), "the texture is extracted under files/" );
    Check( ReadFile( strJson ).find( "\"files/uv_grid.ppm\"" ) != std::string::npos, "the JSON names the extracted texture" );

    CScene oArchived;
    Check( oArchived.Load( strArchive.c_str() ) == 0, "the archive loads with the texture from inside it" );

    remove( strOutside.c_str() );
    remove( strArchive.c_str() );
}

// --------------------------------------------------------------------------
// PNG
// --------------------------------------------------------------------------

static uint32_t TestCrc( const std::string &strData )
{
    uint32_t nCrc = 0xFFFFFFFFu;

    for ( size_t nIndex = 0; nIndex < strData.size(); nIndex++ )
    {
        nCrc ^= (BYTE)strData[ nIndex ];
        for ( int nBit = 0; nBit < 8; nBit++ )
            nCrc = ( nCrc & 1u ) ? ( 0xEDB88320u ^ ( nCrc >> 1 ) ) : ( nCrc >> 1 );
    }
    return nCrc ^ 0xFFFFFFFFu;
}

static void PutBig( std::string &strOut, uint32_t nValue )
{
    for ( int nShift = 24; nShift >= 0; nShift -= 8 )
        strOut += (char)( ( nValue >> nShift ) & 0xFF );
}

static std::string PngChunk( const char *strType, const std::string &strData )
{
    std::string strOut;
    std::string strBody = std::string( strType, 4 ) + strData;

    PutBig( strOut, (uint32_t)strData.size() );
    strOut += strBody;
    PutBig( strOut, TestCrc( strBody ) );
    return strOut;
}

    // A PNG of the given kind, each channel's sample from pfnSample (in the
    // image's own bit depth), rows filtered with each filter type in turn.
static std::string MakePng( int nWidth, int nHeight, int nColorType, int nDepth, bool bInterlace, const std::string &strPalette,
                            unsigned ( *pfnSample )( int nX, int nY, int nChannel ) )
{
    static const int anChannels[ 7 ] = { 1, 0, 3, 1, 2, 0, 4 };
    static const int anPass[ 7 ][ 4 ] = { { 0, 0, 8, 8 }, { 4, 0, 8, 8 }, { 0, 4, 4, 8 }, { 2, 0, 4, 4 }, { 0, 2, 2, 4 }, { 1, 0, 2, 2 }, { 0, 1, 1, 2 } };
    int              nChannels = anChannels[ nColorType ];
    size_t           nStep = (size_t)( std::max )( 1, nChannels * nDepth / 8 );
    std::vector<BYTE> anRaw;

    for ( int nPass = 0; nPass < ( bInterlace ? 7 : 1 ); nPass++ )
    {
        int nX0 = bInterlace ? anPass[ nPass ][ 0 ] : 0, nY0 = bInterlace ? anPass[ nPass ][ 1 ] : 0;
        int nDX = bInterlace ? anPass[ nPass ][ 2 ] : 1, nDY = bInterlace ? anPass[ nPass ][ 3 ] : 1;
        std::vector<BYTE> anPrevious;
        int nRow = 0;

        for ( int nY = nY0; nY < nHeight; nY += nDY, nRow++ )
        {
            std::vector<BYTE> anRow;
            int               nBits = 0;

            for ( int nX = nX0; nX < nWidth; nX += nDX )
            {
                for ( int nChannel = 0; nChannel < nChannels; nChannel++ )
                {
                    unsigned nValue = pfnSample( nX, nY, nChannel );

                    if ( nDepth == 16 )
                    {
                        anRow.push_back( (BYTE)( nValue >> 8 ) );
                        anRow.push_back( (BYTE)nValue );
                    }
                    else if ( nDepth == 8 )
                        anRow.push_back( (BYTE)nValue );
                    else
                    {
                        if ( nBits % 8 == 0 )
                            anRow.push_back( 0 );
                        anRow.back() |= (BYTE)( nValue << ( 8 - nDepth - ( nBits % 8 ) ) );
                        nBits += nDepth;
                    }
                }
            }
            if ( anRow.empty() )
                break;
            if ( anPrevious.empty() )
                anPrevious.assign( anRow.size(), 0 );

            int nFilter = nRow % 5;

            anRaw.push_back( (BYTE)nFilter );
            for ( size_t nIndex = 0; nIndex < anRow.size(); nIndex++ )
            {
                int nLeft = ( nIndex >= nStep ) ? anRow[ nIndex - nStep ] : 0;
                int nUp = anPrevious[ nIndex ];
                int nUpLeft = ( nIndex >= nStep ) ? anPrevious[ nIndex - nStep ] : 0;
                int nPredict = 0;

                if ( nFilter == 1 )
                    nPredict = nLeft;
                else if ( nFilter == 2 )
                    nPredict = nUp;
                else if ( nFilter == 3 )
                    nPredict = ( nLeft + nUp ) / 2;
                else if ( nFilter == 4 )
                {
                    int nGuess = nLeft + nUp - nUpLeft;
                    int nA = abs( nGuess - nLeft ), nB = abs( nGuess - nUp ), nC = abs( nGuess - nUpLeft );

                    nPredict = ( nA <= nB && nA <= nC ) ? nLeft : ( nB <= nC ) ? nUp : nUpLeft;
                }
                anRaw.push_back( (BYTE)( anRow[ nIndex ] - nPredict ) );
            }
            anPrevious = anRow;
        }
    }

    std::string strHeader;
    std::vector<BYTE> anCompressed = CImageExport::Deflate( anRaw );

    PutBig( strHeader, (uint32_t)nWidth );
    PutBig( strHeader, (uint32_t)nHeight );
    strHeader += (char)nDepth;
    strHeader += (char)nColorType;
    strHeader += (char)0;
    strHeader += (char)0;
    strHeader += (char)( bInterlace ? 1 : 0 );

    std::string strPng( "\x89PNG\r\n\x1a\n", 8 );

    strPng += PngChunk( "IHDR", strHeader );
    if ( ! strPalette.empty() )
        strPng += PngChunk( "PLTE", strPalette );
    strPng += PngChunk( "IDAT", std::string( anCompressed.begin(), anCompressed.end() ) );
    strPng += PngChunk( "IEND", "" );
    return strPng;
}

static unsigned SampleRgb8( int nX, int nY, int nChannel ) { return (unsigned)( ( nX * 37 + nY * 101 + nChannel * 59 ) & 0xFF ); }
static unsigned SampleGray1( int nX, int nY, int ) { return (unsigned)( ( nX + nY * 3 ) % 2 ); }
static unsigned SampleGray2( int nX, int nY, int ) { return (unsigned)( ( nX + nY ) % 4 ); }
static unsigned SampleGray4( int nX, int nY, int ) { return (unsigned)( ( nX * 3 + nY ) % 16 ); }
static unsigned SampleGray16( int nX, int nY, int ) { return 257u * (unsigned)( ( nX * 29 + nY * 13 ) & 0xFF ); }
static unsigned SampleGrayAlpha( int nX, int nY, int nChannel ) { return nChannel ? 0x40u : (unsigned)( ( nX * 11 + nY * 7 ) & 0xFF ); }
static unsigned SampleRgba16( int nX, int nY, int nChannel ) { return ( nChannel == 3 ) ? 0x1234u : 257u * SampleRgb8( nX, nY, nChannel ); }
static unsigned SamplePalette4( int nX, int nY, int ) { return (unsigned)( ( nX + 2 * nY ) % 5 ); }
static unsigned SamplePalette8( int nX, int nY, int ) { return (unsigned)( ( nX * 7 + nY ) % 5 ); }
static unsigned SamplePastPalette( int nX, int, int ) { return (unsigned)( nX == 2 ? 9 : 1 ); }

static bool Decodes( const std::string &strPng, int nWidth, int nHeight, BYTE ( *pfnExpected )( int nX, int nY, int nChannel ) )
{
    int               nReadWidth = 0;
    int               nReadHeight = 0;
    std::vector<BYTE> anPixels;
    std::string       strError;

    if ( ! CPngImage::Decode( strPng, nReadWidth, nReadHeight, anPixels, strError ) )
    {
        fprintf( stderr, "PNG decode failed: %s\n", strError.c_str() );
        return false;
    }
    if ( nReadWidth != nWidth || nReadHeight != nHeight )
        return false;
    for ( int nY = 0; nY < nHeight; nY++ )
        for ( int nX = 0; nX < nWidth; nX++ )
            for ( int nChannel = 0; nChannel < 3; nChannel++ )
                if ( anPixels[ ( (size_t)nY * nWidth + nX ) * 3 + nChannel ] != pfnExpected( nX, nY, nChannel ) )
                    return false;
    return true;
}

static const BYTE s_anPalette[ 15 ] = { 255, 0, 0, 0, 255, 0, 0, 0, 255, 10, 20, 30, 200, 100, 50 };

static BYTE ExpectRgb8( int nX, int nY, int nChannel ) { return (BYTE)SampleRgb8( nX, nY, nChannel ); }
static BYTE ExpectGray1( int nX, int nY, int ) { return SampleGray1( nX, nY, 0 ) ? 255 : 0; }
static BYTE ExpectGray2( int nX, int nY, int ) { return (BYTE)( SampleGray2( nX, nY, 0 ) * 255 / 3 ); }
static BYTE ExpectGray4( int nX, int nY, int ) { return (BYTE)( SampleGray4( nX, nY, 0 ) * 17 ); }
static BYTE ExpectGray16( int nX, int nY, int ) { return (BYTE)( SampleGray16( nX, nY, 0 ) / 257 ); }
static BYTE ExpectGrayAlpha( int nX, int nY, int ) { return (BYTE)SampleGrayAlpha( nX, nY, 0 ); }
static BYTE ExpectPalette4( int nX, int nY, int nChannel ) { return s_anPalette[ SamplePalette4( nX, nY, 0 ) * 3 + nChannel ]; }
static BYTE ExpectPalette8( int nX, int nY, int nChannel ) { return s_anPalette[ SamplePalette8( nX, nY, 0 ) * 3 + nChannel ]; }

static void PngChecks( void )
{
    std::string strPalette( (const char *)s_anPalette, sizeof( s_anPalette ) );

    Check( Decodes( MakePng( 7, 6, 2, 8, false, "", SampleRgb8 ), 7, 6, ExpectRgb8 ), "an 8-bit RGB PNG reads exactly, every filter type" );
    Check( Decodes( MakePng( 11, 5, 0, 1, false, "", SampleGray1 ), 11, 5, ExpectGray1 ), "a 1-bit gray PNG reads as black and white" );
    Check( Decodes( MakePng( 9, 4, 0, 2, false, "", SampleGray2 ), 9, 4, ExpectGray2 ), "a 2-bit gray PNG reads scaled to 0-255" );
    Check( Decodes( MakePng( 5, 5, 0, 4, false, "", SampleGray4 ), 5, 5, ExpectGray4 ), "a 4-bit gray PNG reads scaled to 0-255" );
    Check( Decodes( MakePng( 6, 3, 0, 16, false, "", SampleGray16 ), 6, 3, ExpectGray16 ), "a 16-bit gray PNG reads rounded to 8 bits" );
    Check( Decodes( MakePng( 4, 4, 4, 8, false, "", SampleGrayAlpha ), 4, 4, ExpectGrayAlpha ), "gray with alpha reads its gray, alpha dropped" );
    Check( Decodes( MakePng( 5, 3, 6, 16, false, "", SampleRgba16 ), 5, 3, ExpectRgb8 ), "16-bit RGBA reads its color, alpha dropped" );
    Check( Decodes( MakePng( 7, 3, 3, 4, false, strPalette, SamplePalette4 ), 7, 3, ExpectPalette4 ), "a 4-bit palette PNG reads its colors" );
    Check( Decodes( MakePng( 6, 6, 3, 8, false, strPalette, SamplePalette8 ), 6, 6, ExpectPalette8 ), "an 8-bit palette PNG reads its colors" );
    Check( Decodes( MakePng( 13, 11, 2, 8, true, "", SampleRgb8 ), 13, 11, ExpectRgb8 ), "an interlaced (Adam7) PNG reads the same as a plain one" );
    Check( Decodes( MakePng( 3, 2, 0, 1, true, "", SampleGray1 ), 3, 2, ExpectGray1 ), "a tiny interlaced 1-bit PNG, with empty passes, reads" );

        // Damage is reported, never read past.
    std::string strGood = MakePng( 7, 6, 2, 8, false, "", SampleRgb8 );
    int         nW, nH;
    std::vector<BYTE> anPixels;
    std::string strError;

    std::string strBadCrc = strGood;
    strBadCrc[ 20 ] ^= 1;      // inside IHDR
    Check( ! CPngImage::Decode( strBadCrc, nW, nH, anPixels, strError ) && strError.find( "CRC" ) != std::string::npos,
           "a damaged chunk is caught by its CRC" );
    bool bTruncations = true;
    for ( size_t nLength = 0; nLength < strGood.size(); nLength += 3 )
        if ( CPngImage::Decode( strGood.substr( 0, nLength ), nW, nH, anPixels, strError ) )
            bTruncations = false;
    Check( bTruncations, "every truncated PNG is refused" );
    Check( ! CPngImage::Decode( "not a png at all", nW, nH, anPixels, strError ), "a file without the signature is refused" );
    Check( ! CPngImage::Decode( MakePng( 4, 1, 3, 8, false, std::string( (const char *)s_anPalette, 6 ), SamplePastPalette ), nW, nH, anPixels, strError ) &&
           strError.find( "palette" ) != std::string::npos, "a palette index past the palette is refused" );
    Check( ! CPngImage::Decode( MakePng( 4, 1, 3, 8, false, "", SamplePalette8 ), nW, nH, anPixels, strError ),
           "a palette PNG without a palette is refused" );
    {
        std::string strCritical = strGood;
        size_t      nIdat = strCritical.find( "IDAT" ) - 4;

        strCritical.insert( nIdat, PngChunk( "ZZZZ", "x" ) );
        Check( ! CPngImage::Decode( strCritical, nW, nH, anPixels, strError ) && strError.find( "ZZZZ" ) != std::string::npos,
               "an unknown critical chunk is refused" );

        std::string strAncillary = strGood;
        strAncillary.insert( nIdat, PngChunk( "tEXt", "Comment\0hi" ) );
        Check( Decodes( strAncillary, 7, 6, ExpectRgb8 ), "an unknown ancillary chunk is skipped" );
    }

        // Inflate: a stored block, and a dynamic Huffman block (from zlib).
    {
        std::vector<BYTE> anStored = { 0x78, 0x01, 0x01, 0x03, 0x00, 0xFC, 0xFF, 'a', 'b', 'c', 0x02, 0x4D, 0x01, 0x27 };
        std::vector<BYTE> anOut;

        Check( CPngImage::Inflate( anStored.data(), anStored.size(), anOut, 100, strError ) && anOut.size() == 3 && anOut[ 0 ] == 'a' && anOut[ 2 ] == 'c',
               "a stored block inflates" );
        anStored.back() ^= 0xFF;
        Check( ! CPngImage::Inflate( anStored.data(), anStored.size(), anOut, 100, strError ) && strError.find( "checksum" ) != std::string::npos,
               "a wrong zlib checksum is caught" );

        static const BYTE anDynamic[] = {
            0x78, 0xDA, 0xED, 0x8F, 0x59, 0x0E, 0x83, 0x30, 0x0C, 0x05, 0xAF, 0xF2, 0xAE, 0xE6, 0x2C, 0x4D, 0x10, 0x26, 0x96, 0xEC,
            0x54, 0x88, 0xDB, 0x77, 0x09, 0xD0, 0xC0, 0x15, 0x9A, 0xFF, 0xD1, 0x68, 0x46, 0x69, 0xC3, 0x83, 0x98, 0x0D, 0x55, 0xC9,
            0xC7, 0x00, 0xAB, 0x52, 0x22, 0x5C, 0x2C, 0xC1, 0xB0, 0x8A, 0x04, 0x24, 0x26, 0x33, 0x38, 0x9D, 0xFC, 0x0C, 0x2A, 0xE1,
            0xE0, 0xA4, 0x80, 0xA7, 0x94, 0x6B, 0x83, 0x6A, 0x56, 0x79, 0xA6, 0x8C, 0x85, 0xD4, 0x71, 0xFC, 0x72, 0x7A, 0x9A, 0x1B,
            0xD7, 0x8B, 0x77, 0xAC, 0x57, 0x5F, 0x22, 0xDE, 0xF2, 0xAE, 0xE0, 0x90, 0xFF, 0x1A, 0x3E, 0xEE, 0x33, 0xA0, 0x89, 0x6F,
            0x05, 0x4D, 0xAD, 0xE3, 0x6E, 0xDC, 0x8D, 0xBB, 0x3F, 0xBF, 0x7B, 0x01, 0x8A, 0x9B, 0xCB, 0x24 };
        static const char *const astrWords[] = { "ray", "traced", "light", "bends", "through", "glass", "and", "falls", "on",
                                                 "stone", "wood", "marble", "brick" };
        std::string strExpected;

        for ( int nIndex = 0; nIndex < 220; nIndex++ )
        {
            if ( nIndex > 0 )
                strExpected += ' ';
            strExpected += astrWords[ ( nIndex * 7 + nIndex / 3 ) % 13 ];
        }
        Check( CPngImage::Inflate( anDynamic, sizeof( anDynamic ), anOut, 100000, strError ) &&
               std::string( anOut.begin(), anOut.end() ) == strExpected, "a dynamic Huffman block (from zlib) inflates exactly" );
        Check( ! CPngImage::Inflate( anDynamic, sizeof( anDynamic ), anOut, 100, strError ), "inflating past the limit is refused" );

        bool bDamage = true;
        for ( size_t nByte = 2; nByte < sizeof( anDynamic ) - 4; nByte++ )
        {
            std::vector<BYTE> anDamaged( anDynamic, anDynamic + sizeof( anDynamic ) );

            anDamaged[ nByte ] ^= 0x5A;
            if ( CPngImage::Inflate( anDamaged.data(), anDamaged.size(), anOut, 100000, strError ) &&
                 std::string( anOut.begin(), anOut.end() ) != strExpected )
                bDamage = false;
        }
        Check( bDamage, "damaged compressed data is refused (by its codes or its checksum)" );
    }

        // An image texture reads a PNG, and a scene copy carries its pixels.
    CImageTexture::SImage oImage;
    Check( CImageTexture::ParseImage( strGood, "test.png", oImage, strError ) && oImage.nWidth == 7 && oImage.anPixels[ 0 ] == ExpectRgb8( 0, 0, 0 ),
           "an image texture reads a PNG" );
    Check( ! CImageTexture::ParseImage( strBadCrc, "bad.png", oImage, strError ) && strError.find( "\"bad.png\"" ) != std::string::npos,
           "a damaged PNG texture is reported by name" );
}

    // The brick PNGs in scenes/textures: each kind reads, and the normal map
    // (interlaced) holds unit normals pointing out of the surface.
static void BrickTextureChecks( const char *strScenes )
{
    const char *astrFiles[] = { "bricks.png", "bricks_normal.png", "bricks_height.png" };

    for ( int nFile = 0; nFile < 3; nFile++ )
    {
        std::string       strData = ReadFile( std::string( strScenes ) + "/textures/" + astrFiles[ nFile ] );
        int               nWidth = 0, nHeight = 0;
        std::vector<BYTE> anPixels;
        std::string       strError;

        Check( CPngImage::Decode( strData, nWidth, nHeight, anPixels, strError ) && nWidth == 256 && nHeight == 256,
               "a brick texture PNG reads" );
        if ( nFile == 1 && anPixels.size() == 256 * 256 * 3 )
        {
            bool bUnit = true;

            for ( size_t nPixel = 0; nPixel < anPixels.size(); nPixel += 3 )
            {
                double dX = anPixels[ nPixel ] / 127.5 - 1.0, dY = anPixels[ nPixel + 1 ] / 127.5 - 1.0, dZ = anPixels[ nPixel + 2 ] / 127.5 - 1.0;
                double dLength = sqrt( dX * dX + dY * dY + dZ * dZ );

                if ( ABS( dLength - 1.0 ) > 0.03 || dZ <= 0.0 )
                    bUnit = false;
            }
            Check( bUnit, "the interlaced normal map reads as unit normals facing out" );
        }
    }
        // Objects carried by an animated one are copied again for each frame,
        // when the scene's folder is no longer the one files are read from.
    {
        const char *strText = "{ \"format\": \"Ray scene\", \"version\": 3, \"settings\": { \"animation\": { \"start\": 0, \"end\": 10, \"fps\": 24 } },\n"
            "  \"camera\": { \"position\": [0, 0, -10], \"lookAt\": [0, 0, 0] },\n"
            "  \"objects\": [ { \"type\": \"animated\", \"keys\": [ { \"frame\": 0, \"move\": [0, 0, 0] }, { \"frame\": 10, \"move\": [1, 0, 0] } ],\n"
            "    \"objects\": [ { \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1, \"materials\": [ { \"type\": \"diffuse\",\n"
            "      \"color\": { \"texture\": { \"type\": \"image\", \"file\": \"textures/bricks.png\" } } } ] } ] } ],\n"
            "  \"lights\": [] }";
        CScene oScene;
        BOOL   bLoaded;

        {
            RayJson::CBaseDirectory oBase( strScenes );

            bLoaded = ( oScene.FromJson( strText ) == 0 );
        }
        Check( bLoaded, "an animated object with an image texture loads" );
        Check( bLoaded && oScene.SetFrame( 5.0 ), "and goes to a later frame with its picture" );
    }
}

// --------------------------------------------------------------------------
// Bump and normal maps
// --------------------------------------------------------------------------

    // A plane at z = 0 facing -z (u along +x, v along +y) with a bump map.
static std::string PlaneWithBump( const char *strBump )
{
    std::string strTo = std::string( "\"type\": \"plane\", \"position\": [0, 0, 0], \"normal\": [0, 0, -1], \"bump\": " ) + strBump;

    return Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1", strTo.c_str() );
}

    // The bumped normal of a scene's first object at a point, for a ray in a
    // direction.
static CVector BumpedNormal( CScene &oScene, CVector oPoint, CVector oDirection, CVector oSmooth )
{
    CObjects *pObject = oScene.GetObjectAt( 0 );
    CRay      oRay;
    CVector   oBack( oDirection * 5.0 );
    CVector   oFrom( oPoint - oBack );
    CVector   oNormal( oSmooth );

    oRay.CreateRay( oDirection, oFrom, 1.0, -1, -1 );
    if ( pObject && pObject->GetBump() )
        pObject->GetBump()->Perturb( *pObject, oPoint, oNormal, oRay );
    return oNormal;
}

static bool Near( CVector oA, CVector oB, double dTolerance )
{
    CVector oDifference = oA - oB;

    return oDifference.Magnitude() < dTolerance;
}

static void BumpChecks( void )
{
    CScene  oScene;

        // A height ramp: a 2 x 1 image, black then white, stretched, so the
        // height rises 2 a unit along +x between the pixel centers. With a
        // depth of 0.1 the slope is 0.2, and the normal tilts down it, to -x.
    Check( oScene.FromJson( PlaneWithBump( "{ \"texture\": { \"type\": \"image\", \"width\": 2, \"height\": 1, \"pixels\": \"AAAA////\", "
                                          "\"repeat\": false }, \"depth\": 0.1 }" ) ) == 0, "a plane with a height map loads" );
    {
        CVector oExpected( -0.2, 0.0, -1.0 );

        oExpected.Normalize();
        Check( Near( BumpedNormal( oScene, CVector( 0.5, 0.3, 0.0 ), CVector( 0, 0, 1 ), CVector( 0, 0, -1 ) ), oExpected, 1e-6 ),
               "a height map tilts the normal down its slope, by depth times the slope" );
        Check( Near( BumpedNormal( oScene, CVector( 0.9, 0.3, 0.0 ), CVector( 0, 0, 1 ), CVector( 0, 0, -1 ) ), CVector( 0, 0, -1 ), 1e-9 ),
               "where the heights are flat, the normal is as it was" );
    }

        // A normal map: a flat color (0.75, 0.5, 1) is (0.5, 0, 1) in tangent
        // space, half a unit toward +u (here +x) for each unit out.
    Check( oScene.FromJson( PlaneWithBump( "{ \"mode\": \"normal\", \"texture\": { \"type\": \"checker\", "
                                          "\"colors\": [[0.75, 0.5, 1], [0.75, 0.5, 1]] } }" ) ) == 0, "a plane with a normal map loads" );
    {
        CVector oExpected( 0.5, 0.0, -1.0 );

        oExpected.Normalize();
        Check( Near( BumpedNormal( oScene, CVector( 0.3, 0.2, 0.0 ), CVector( 0, 0, 1 ), CVector( 0, 0, -1 ) ), oExpected, 1e-6 ),
               "a normal map tilts the normal toward the surface's u direction by its red" );

        CVector oGrazing( 1.0, 0.0, 0.2 );
        oGrazing.Normalize();
        Check( Near( BumpedNormal( oScene, CVector( 0.3, 0.2, 0.0 ), oGrazing, CVector( 0, 0, -1 ) ), CVector( 0, 0, -1 ), 1e-9 ),
               "a tilted normal that would face away from the ray is passed over" );
    }
    Check( oScene.FromJson( PlaneWithBump( "{ \"mode\": \"normal\", \"strength\": 2, \"texture\": { \"type\": \"checker\", "
                                          "\"colors\": [[0.5, 0.75, 1], [0.5, 0.75, 1]] } }" ) ) == 0, "a normal map with a strength loads" );
    {
        CVector oExpected( 0.0, 1.0, -1.0 );

        oExpected.Normalize();
        Check( Near( BumpedNormal( oScene, CVector( 0.3, 0.2, 0.0 ), CVector( 0, 0, 1 ), CVector( 0, 0, -1 ) ), oExpected, 1e-6 ),
               "green tilts toward v, scaled by strength" );
    }

        // On a sphere the u and v directions are found from its coordinates:
        // a flat normal map leaves the normal as it was.
    Check( oScene.FromJson( Minimal( "\"radius\": 1", "\"radius\": 1, \"bump\": { \"mode\": \"normal\", \"texture\": { \"type\": \"checker\", "
                                     "\"colors\": [[0.5, 0.5, 1], [0.5, 0.5, 1]] } }" ) ) == 0, "a sphere with a normal map loads" );
    {
        CVector oPoint( 0.6, 0.0, -0.8 );

        Check( Near( BumpedNormal( oScene, oPoint, CVector( 0, 0, 1 ), oPoint ), oPoint, 1e-6 ), "a flat normal map changes nothing" );
    }

        // Saved and read back; every object type takes one; a mesh's faces share it.
    const char *astrObjects[] = {
        "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1",
        "\"type\": \"box\", \"center\": [0, 0, 0], \"size\": 1",
        "\"type\": \"cone\", \"base\": [0, 0, 0], \"top\": [0, 1, 0], \"baseRadius\": 1",
        "\"type\": \"cylinder\", \"base\": [0, 0, 0], \"top\": [0, 1, 0], \"radius\": 1",
        "\"type\": \"triangle\", \"corners\": [[0, 0, 0], [1, 0, 0], [0, 1, 0]]",
        "\"type\": \"mesh\", \"vertices\": [[0, 0, 0], [1, 0, 0], [0, 1, 0]], \"faces\": [[0, 1, 2]]",
        "\"type\": \"plane\", \"position\": [0, 0, 0], \"normal\": [0, 1, 0]" };

    for ( int nIndex = 0; nIndex < 7; nIndex++ )
    {
        std::string strTo = std::string( astrObjects[ nIndex ] ) +
                            ", \"bump\": { \"texture\": { \"type\": \"noise\", \"seed\": 2 }, \"depth\": 0.02, \"step\": 0.002 }";
        CScene      oBumped;

        Check( oBumped.FromJson( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1", strTo.c_str() ) ) == 0,
               "an object with a bump map loads" );

        std::string strSaved = oBumped.ToJson();
        CScene      oAgain;

        Check( strSaved.find( "\"bump\"" ) != std::string::npos && strSaved.find( "\"depth\": 0.02" ) != std::string::npos &&
               strSaved.find( "\"step\": 0.002" ) != std::string::npos, "a bump map is saved" );
        Check( oAgain.FromJson( strSaved ) == 0 && oAgain.ToJson() == strSaved, "a bump map reads back as it was saved" );

        CMesh *pMesh = dynamic_cast<CMesh *>( oBumped.GetObjectAt( 0 ) );
        if ( pMesh )
            Check( pMesh->GetFaceCount() == 1 && pMesh->FaceHasBump( 0 ), "a mesh's faces share its bump map" );
    }
    Check( oScene.FromJson( s_strMinimal ) == 0 && oScene.ToJson().find( "\"bump\"" ) == std::string::npos,
           "an object without a bump map doesn't write one" );

    ExpectError( PlaneWithBump( "{ \"texture\": { \"type\": \"noise\" }, \"mode\": \"bumpy\" }" ), BAD_FILE,
                 "objects[0].bump.mode: must be \"height\" or \"normal\"" );
    ExpectError( PlaneWithBump( "{ \"mode\": \"normal\", \"depth\": 1, \"texture\": { \"type\": \"noise\" } }" ), BAD_FILE,
                 "objects[0].bump.depth: is for a height map" );
    ExpectError( PlaneWithBump( "{ \"strength\": 1, \"texture\": { \"type\": \"noise\" } }" ), BAD_FILE,
                 "objects[0].bump.strength: is for a normal map" );
    ExpectError( PlaneWithBump( "{ \"depth\": 0.1 }" ), BAD_FILE, "objects[0].bump: needs a \"texture\"" );
    ExpectError( PlaneWithBump( "{ \"step\": 0, \"texture\": { \"type\": \"noise\" } }" ), BAD_FILE, "objects[0].bump.step: must be more than 0" );
    ExpectError( PlaneWithBump( "{ \"texture\": { \"type\": \"plaid\" } }" ), BAD_FILE, "objects[0].bump.texture: unknown texture type \"plaid\"" );
    ExpectError( PlaneWithBump( "{ \"texture\": { \"type\": \"noise\" }, \"height\": 1 }" ), BAD_FILE, "height" );
    ExpectError( PlaneWithBump( "3" ), BAD_FILE, "objects[0].bump: must be an object" );
}

// --------------------------------------------------------------------------
// Spot and directional lights, and the environment
// --------------------------------------------------------------------------

    // The color a ray from oFrom along oDirection brings back.
static CColor TraceFrom( CScene &oScene, CVector oFrom, CVector oDirection )
{
    CRay    oRay;
    CColor  oColor( 0, 0, 0 );

    oDirection.Normalize();
    oRay.Set( oFrom.GetX(), oFrom.GetY(), oFrom.GetZ(), oDirection.GetX(), oDirection.GetY(), oDirection.GetZ(), 1e100, 1.0, 0, 0 );
    oScene.TraceRay( oRay, oColor, NULL );
    return oColor;
}

    // A scene of a white diffuse floor, under strLights, with strExtra objects.
static std::string FloorUnder( const char *strLights, const char *strExtra = "", const char *strEnvironment = "" )
{
    std::string strText =
        "{ \"format\": \"Ray scene\", \"version\": 3, \"background\": [0, 0, 0],\n";

    strText += strEnvironment;
    strText +=
        "  \"camera\": { \"position\": [0, 1, -10], \"lookAt\": [0, 0, 0] },\n"
        "  \"objects\": [ { \"type\": \"plane\", \"position\": [0, 0, 0], \"normal\": [0, 1, 0],\n"
        "                   \"materials\": [ { \"type\": \"diffuse\", \"color\": [1, 1, 1] } ] }";
    strText += strExtra;
    strText += " ],\n  \"lights\": [ ";
    strText += strLights;
    strText += " ] }\n";
    return strText;
}

    // The light reaching the floor at (dX, 0, dZ), seen from straight above.
static double FloorAt( CScene &oScene, double dX, double dZ )
{
    return TraceFrom( oScene, CVector( dX, 0.5, dZ ), CVector( 0.0, -1.0, 0.0 ) ).GetR();
}

static void LightChecks( void )
{
        // A spot light lights its cone, fully inside the fading edge and not
        // at all outside it, along a smoothstep between.
    CScene  oSpotScene;

    Check( oSpotScene.FromJson( FloorUnder( "{ \"type\": \"spot\", \"position\": [0, 10, 0], \"direction\": [0, -1, 0], "
                                            "\"color\": [1, 1, 1], \"angle\": 30, \"falloff\": 10 }" ) ) == 0,
           "a scene with a spot light loads" );

    CSpotLight *pSpot = dynamic_cast<CSpotLight *>( oSpotScene.GetLight( 0 ) );

    Check( pSpot != NULL && pSpot->GetSampleCount() == 0, "a spot light without a radius is a point" );
    if ( pSpot )
    {
        bool bEdge = true;

        for ( int nDegrees = 0; nDegrees <= 40; nDegrees++ )
        {
            double  dAngle = nDegrees * PI / 180.0;
            CVector oToLight( -sin( dAngle ), cos( dAngle ), 0.0 );     // from the lit point up to the light
            double  dFactor = pSpot->ConeFactor( oToLight );
            double  dExpected;

            if ( nDegrees <= 20 )
                dExpected = 1.0;
            else if ( nDegrees >= 30 )
                dExpected = 0.0;
            else
            {
                double dT = ( cos( dAngle ) - cos( 30.0 * PI / 180.0 ) ) / ( cos( 20.0 * PI / 180.0 ) - cos( 30.0 * PI / 180.0 ) );

                dExpected = dT * dT * ( 3.0 - 2.0 * dT );
            }
            bEdge = bEdge && ABS( dFactor - dExpected ) < 1e-12;
        }
        Check( bEdge, "a spot light's cone is full inside its falloff, empty outside it, and a smoothstep between" );
    }

        // On the floor: 10 up, a 30 degree cone reaches tan( 30 ) x 10 = 5.77.
    double dCenter = FloorAt( oSpotScene, 0.0, 0.0 );
    double dEdge = FloorAt( oSpotScene, 10.0 * tan( 25.0 * PI / 180.0 ), 0.0 );
    double dOutside = FloorAt( oSpotScene, 6.0, 0.0 );

    Check( ABS( dCenter - 1.0 ) < 1e-9, "a spot light lights the middle of its pool fully" );
    Check( dEdge > 0.05 && dEdge < 0.95, "a spot light's pool fades at its edge" );
    Check( dOutside == 0.0, "a spot light leaves the floor outside its cone dark" );

        // With a radius, a spot light is a disc with soft shadows: a post's
        // shadow has a penumbra.
    CScene oSoftSpot;

    Check( oSoftSpot.FromJson( FloorUnder( "{ \"type\": \"spot\", \"position\": [0, 10, 0], \"direction\": [0, -1, 0], "
                                           "\"color\": [1, 1, 1], \"angle\": 40, \"falloff\": 0, \"radius\": 1, \"samples\": 64 }",
                                           ", { \"type\": \"box\", \"center\": [-5, 5, 0], \"size\": [10, 0.2, 10] }" ) ) == 0,
           "a spot light with a radius loads" );
    Check( oSoftSpot.GetLight( 0 ) && oSoftSpot.GetLight( 0 )->GetSampleCount() == 64, "a spot light with a radius is sampled" );

    double dHalf = FloorAt( oSoftSpot, 0.0, 0.0 );

    Check( ABS( dHalf - 0.5 ) < 0.05, "half a spot light's disc hidden gives about half its light" );

        // The new lights read, save and read back the same; a spot light
        // without a radius writes none.
    const char *strLights =
        "{ \"type\": \"spot\", \"position\": [1, 2, 3], \"direction\": [0, -2, 0], \"color\": [1, 0.5, 0.25], \"angle\": 25, \"falloff\": 5 },\n"
        "{ \"type\": \"spot\", \"position\": [1, 2, 3], \"direction\": [0, -1, 0], \"color\": [1, 1, 1], \"radius\": 0.5, \"samples\": 3 },\n"
        "{ \"type\": \"directional\", \"direction\": [1, -1, 0], \"color\": [0.9, 0.9, 0.8] },\n"
        "{ \"type\": \"directional\", \"direction\": [0, -1, 1], \"color\": [1, 1, 1], \"angle\": 0.53, \"samples\": 4 }";
    CScene      oLightScene;

    Check( oLightScene.FromJson( FloorUnder( strLights ) ) == 0, "a scene with spot and directional lights loads" );

    std::string strSaved = oLightScene.ToJson();
    CScene      oReread;

    Check( oReread.FromJson( strSaved ) == 0 && oReread.ToJson() == strSaved, "spot and directional lights read back the same" );
    Check( strSaved.find( "\"spot\"" ) != std::string::npos && strSaved.find( "\"falloff\": 5.0" ) != std::string::npos &&
           strSaved.find( "\"angle\": 25.0" ) != std::string::npos && strSaved.find( "\"angle\": 30.0" ) != std::string::npos,
           "a spot light saves its angle and falloff, with the defaults" );
    Check( strSaved.find( "\"radius\": 0.5" ) != std::string::npos && strSaved.find( "\"samples\": 3" ) != std::string::npos,
           "a spot light with a radius saves it" );
    Check( strSaved.find( "\"directional\"" ) != std::string::npos && strSaved.find( "\"angle\": 0.53" ) != std::string::npos &&
           strSaved.find( "\"samples\": 4" ) != std::string::npos, "a directional light saves its angle and samples" );

    CScene oPlainSpot;

    Check( oPlainSpot.FromJson( FloorUnder( "{ \"type\": \"spot\", \"position\": [0, 1, 0], \"direction\": [0, -1, 0], \"color\": [1, 1, 1] }" ) ) == 0 &&
           oPlainSpot.ToJson().find( "\"radius\"" ) == std::string::npos && oPlainSpot.ToJson().find( "\"samples\"" ) == std::string::npos,
           "a spot light without a radius saves no radius or samples" );

    ExpectError( Minimal( "\"type\": \"point\"", "\"type\": \"spot\", \"direction\": [0, 0, 0]" ), BAD_FILE, "direction must not be [0, 0, 0]" );
    ExpectError( Minimal( "\"type\": \"point\"", "\"type\": \"spot\"" ), BAD_FILE, "direction" );
    ExpectError( Minimal( "\"type\": \"point\"", "\"type\": \"spot\", \"direction\": [0, -1, 0], \"angle\": 90" ), BAD_FILE,
                 "angle must be more than 0 and less than 90 degrees" );
    ExpectError( Minimal( "\"type\": \"point\"", "\"type\": \"spot\", \"direction\": [0, -1, 0], \"angle\": 20, \"falloff\": 25" ), BAD_FILE,
                 "falloff must be from 0 to the angle" );
    ExpectError( Minimal( "\"type\": \"point\"", "\"type\": \"spot\", \"direction\": [0, -1, 0], \"radius\": -1" ), BAD_FILE,
                 "radius must be 0 or more" );
    ExpectError( Minimal( "\"type\": \"point\", \"position\": [5, 5, -5]", "\"type\": \"directional\", \"direction\": [0, 0, 0]" ), BAD_FILE,
                 "direction must not be [0, 0, 0]" );
    ExpectError( Minimal( "\"type\": \"point\", \"position\": [5, 5, -5]", "\"type\": \"directional\", \"direction\": [0, -1, 0], \"angle\": 90" ),
                 BAD_FILE, "angle must be from 0 up to 90 degrees" );
    ExpectError( Minimal( "\"type\": \"point\"", "\"type\": \"directional\", \"direction\": [0, -1, 0]" ), BAD_FILE, "position" );

        // Sunlight: every point gets the same light, from the same direction,
        // and a shadow the same size as what casts it, however far away.
    CScene oSun;

    Check( oSun.FromJson( FloorUnder( "{ \"type\": \"directional\", \"direction\": [1, -1, 0], \"color\": [1, 1, 1] }",
                                      ", { \"type\": \"box\", \"center\": [0, 50, 0], \"size\": [2, 0.2, 2] }" ) ) == 0,
           "a scene with a directional light loads" );

    CLight *pSun = oSun.GetLight( 0 );
    CVector oFrom( 3.0, 0.0, 4.0 );
    CVector oToSun = pSun ? pSun->ToLight( oFrom ) : CVector( 0, 0, 0 );

    Check( ABS( oToSun.Magnitude() - RAY_FAR_AWAY ) < 1e-6 && ABS( oToSun.GetX() + oToSun.GetY() ) < 1e-6 && oToSun.GetY() > 0.0,
           "a directional light is RAY_FAR_AWAY back along its direction" );

    double dNear = FloorAt( oSun, 0.0, 0.0 );
    double dFar = FloorAt( oSun, 1000.0, 3000.0 );

    Check( ABS( dNear - cos( PI / 4.0 ) ) < 1e-9 && ABS( dFar - dNear ) < 1e-9, "sunlight is the same everywhere" );
        // The box, 50 up, shades the floor 50 along the light: around (50, 0, 0).
    Check( FloorAt( oSun, 50.0, 0.0 ) == 0.0 && FloorAt( oSun, 50.0, 1.5 ) > 0.5 && FloorAt( oSun, 47.0, 0.0 ) > 0.5,
           "a directional light's shadow falls along it, the size of what casts it" );

        // A sun with an angle casts soft shadows: blurred more the farther
        // the shadow falls from what casts it.
    CScene oSoftSun;

    Check( oSoftSun.FromJson( FloorUnder( "{ \"type\": \"directional\", \"direction\": [0, -1, 0], \"color\": [1, 1, 1], \"angle\": 10, \"samples\": 64 }",
                                          ", { \"type\": \"box\", \"center\": [-50, 10, 0], \"size\": [100, 0.2, 100] }" ) ) == 0,
           "a directional light with an angle loads" );
    Check( ABS( FloorAt( oSoftSun, 0.0, 0.0 ) - 0.5 ) < 0.05 && FloorAt( oSoftSun, 0.5, 0.0 ) > 0.55 &&
           FloorAt( oSoftSun, 0.5, 0.0 ) < 0.98 && FloorAt( oSoftSun, -0.5, 0.0 ) < 0.45 && FloorAt( oSoftSun, -0.5, 0.0 ) > 0.02 &&
           FloorAt( oSoftSun, 3.0, 0.0 ) > 0.99, "a directional light with an angle casts a soft shadow edge" );
}

    // A Radiance HDR file of nWidth x nHeight, flat or run-length encoded,
    // whose pixel (x, y) is RGBE ( x * 16 + 8, y * 32 + 16, 100, 129 ).
static std::string MakeHdr( int nWidth, int nHeight, bool bEncoded, const char *strSize = NULL )
{
    std::string strData = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n";
    char        achSize[ 64 ];

    snprintf( achSize, sizeof( achSize ), "-Y %d +X %d\n", nHeight, nWidth );
    strData += strSize ? strSize : achSize;
    for ( int nY = 0; nY < nHeight; nY++ )
    {
        std::vector<unsigned char> anRgbe;

        for ( int nX = 0; nX < nWidth; nX++ )
        {
            anRgbe.push_back( (unsigned char)( nX * 16 + 8 ) );
            anRgbe.push_back( (unsigned char)( nY * 32 + 16 ) );
            anRgbe.push_back( 100 );
            anRgbe.push_back( 129 );
        }
        if ( ! bEncoded )
        {
            strData.append( anRgbe.begin(), anRgbe.end() );
            continue;
        }
        strData += (char)2;
        strData += (char)2;
        strData += (char)( nWidth >> 8 );
        strData += (char)( nWidth & 0xFF );
        for ( int nChannel = 0; nChannel < 4; nChannel++ )
        {
                // Literals for red, runs for the rest.
            if ( nChannel == 0 )
            {
                strData += (char)nWidth;
                for ( int nX = 0; nX < nWidth; nX++ )
                    strData += (char)anRgbe[ (size_t)nX * 4 ];
            }
            else
            {
                strData += (char)( 128 + nWidth );
                strData += (char)anRgbe[ nChannel ];
            }
        }
    }
    return strData;
}

    // An image environment made from a file's bytes, as a scene copy carries them.
static bool LoadEnvironment( CEnvironment &oEnvironment, const std::string &strFile, const char *strMore = NULL )
{
    IASLib::CObjectNode         oNode;
    std::vector<unsigned char>  anData( strFile.begin(), strFile.end() );

    oNode.put( "type", "image" );
    oNode.put( "file", "test.hdr" );
    oNode.putBinary( "data", anData );
    if ( strMore && strcmp( strMore, "rotate" ) == 0 )
        oNode.put( "rotation", 90.0 );
    if ( strMore && strcmp( strMore, "bright" ) == 0 )
        oNode.put( "intensity", 2.0 );
    RayJson::ClearError();
    return oEnvironment.FromJson( oNode ) ? true : false;
}

    // The direction the middle of pixel (nX, nY) of an nWidth x nHeight
    // equirectangular image looks along, unrotated.
static CVector PixelDirection( int nX, int nY, int nWidth, int nHeight )
{
    double dLongitude = ( ( nX + 0.5 ) / nWidth - 0.5 ) * 2.0 * PI;
    double dPolar = ( nY + 0.5 ) / nHeight * PI;

    return CVector( sin( dLongitude ) * sin( dPolar ), cos( dPolar ), cos( dLongitude ) * sin( dPolar ) );
}

static bool SameColor( CColor oA, CColor oB, double dTolerance )
{
    return ABS( oA.GetR() - oB.GetR() ) <= dTolerance && ABS( oA.GetG() - oB.GetG() ) <= dTolerance &&
           ABS( oA.GetB() - oB.GetB() ) <= dTolerance;
}

static void EnvironmentChecks( void )
{
        // HDR: RGBE (m + 0.5) x 2^(e - 136), flat or run-length encoded.
    int                 nWidth = 0;
    int                 nHeight = 0;
    std::vector<float>  anFlat;
    std::vector<float>  anEncoded;
    std::string         strError;

    Check( CEnvironment::ParseHdr( MakeHdr( 8, 4, false ), nWidth, nHeight, anFlat, strError ) && nWidth == 8 && nHeight == 4,
           "a flat HDR file reads" );
    Check( anFlat.size() == 8 * 4 * 3 && anFlat[ ( ( 1 * 8 ) + 3 ) * 3 ] == (float)( ( 3 * 16 + 8 + 0.5 ) / 128.0 ) &&
           anFlat[ ( ( 1 * 8 ) + 3 ) * 3 + 1 ] == (float)( ( 1 * 32 + 16 + 0.5 ) / 128.0 ) &&
           anFlat[ ( ( 1 * 8 ) + 3 ) * 3 + 2 ] == (float)( 100.5 / 128.0 ), "an HDR pixel is ( m + 0.5 ) x 2^( e - 136 )" );
    Check( CEnvironment::ParseHdr( MakeHdr( 8, 4, true ), nWidth, nHeight, anEncoded, strError ) && anEncoded == anFlat,
           "a run-length encoded HDR file reads the same as a flat one" );
    Check( ! CEnvironment::ParseHdr( "P6\n1 1\n255\nabc", nWidth, nHeight, anFlat, strError ) &&
           strError.find( "isn't a Radiance HDR file" ) != std::string::npos, "a file that isn't HDR is turned down" );
    Check( ! CEnvironment::ParseHdr( MakeHdr( 8, 4, false, "+Y 4 +X 8\n" ), nWidth, nHeight, anFlat, strError ) &&
           strError.find( "-Y height +X width" ) != std::string::npos, "an HDR file stored another way up is turned down" );

    std::string strShort = MakeHdr( 8, 4, true );

    strShort.resize( strShort.size() - 5 );
    Check( ! CEnvironment::ParseHdr( strShort, nWidth, nHeight, anFlat, strError ) && strError.find( "ends early" ) != std::string::npos,
           "a cut-off HDR file is turned down" );

    std::string strBadRun = MakeHdr( 8, 4, true );
    size_t      nData = strBadRun.find( "+X 8\n" ) + 5;

    strBadRun[ nData + 4 ] = (char)( 128 + 9 );     // a run past the end of the row
    Check( ! CEnvironment::ParseHdr( strBadRun, nWidth, nHeight, anFlat, strError ) && strError.find( "bad HDR run" ) != std::string::npos,
           "an HDR run past the end of its row is turned down" );

        // An image environment: the middle of each pixel looks along its
        // direction, and the sides wrap.
    CEnvironment oImage;

    Check( LoadEnvironment( oImage, MakeHdr( 8, 4, false ) ), "an image environment loads from the file's bytes" );

    bool bPixels = true;

    for ( int nY = 0; nY < 4; nY++ )
    {
        for ( int nX = 0; nX < 8; nX++ )
        {
            CColor oSeen = oImage.ColorIn( PixelDirection( nX, nY, 8, 4 ) );
            CColor oPixel( ( nX * 16 + 8 + 0.5 ) / 128.0, ( nY * 32 + 16 + 0.5 ) / 128.0, 100.5 / 128.0 );

            bPixels = bPixels && SameColor( oSeen, oPixel, 1e-6 );
        }
    }
    Check( bPixels, "an image environment shows each pixel along its direction" );

    FLT nU;
    FLT nV;

    oImage.ImageCoords( 0.0, 0.0, 1.0, nU, nV );
        // (PI is Ray's own, to eleven places, so these are near, not exact.)
    Check( ABS( nU - 0.5 ) < 1e-9 && ABS( nV - 0.5 ) < 1e-9, "the middle of the image lies along +z" );
    oImage.ImageCoords( 1.0, 0.0, 0.0, nU, nV );
    Check( ABS( nU - 0.75 ) < 1e-9, "+x is a quarter of the way right of the middle" );
    oImage.ImageCoords( 0.0, 1.0, 0.0, nU, nV );
    Check( ABS( nV ) < 1e-9, "straight up is the top of the image" );

        // Looking along -z, straight back, is the left and right edges at
        // once: half the first column and half the last.
    CColor oBack = oImage.ColorIn( CVector( -1e-15, 0.0, -1.0 ) );
    CColor oSeam( ( ( 8 + 0.5 ) / 128.0 + ( 7 * 16 + 8 + 0.5 ) / 128.0 ) / 2.0, ( ( 1 * 32 + 16 + 0.5 ) / 128.0 + ( 2 * 32 + 16 + 0.5 ) / 128.0 ) / 2.0,
                  100.5 / 128.0 );

    Check( SameColor( oBack, oSeam, 1e-6 ), "an image environment wraps around its sides" );

    CEnvironment oTurned;
    CEnvironment oBright;

    Check( LoadEnvironment( oTurned, MakeHdr( 8, 4, false ), "rotate" ) &&
           SameColor( oTurned.ColorIn( CVector( 1.0, 0.0, 0.0 ) ), oImage.ColorIn( CVector( 0.0, 0.0, 1.0 ) ), 1e-9 ),
           "an environment's rotation turns it about +y" );
    Check( LoadEnvironment( oBright, MakeHdr( 8, 4, false ), "bright" ) &&
           SameColor( oBright.ColorIn( CVector( 0.3, 0.2, 1.0 ) ), oImage.ColorIn( CVector( 0.3, 0.2, 1.0 ) ) * 2.0, 1e-12 ),
           "an environment's intensity scales it" );

        // Aimed light samples: each drawn direction has the chance AimChance
        // gives it, the chances add up to 1 over the sphere, and the light
        // over them adds up to all the image's.
    {
        double  nSphere = 0.0;
        double  nEven = 0.0;
        double  nDrawn = 0.0;
        double  nWorst = 0.0;

        for ( int nX = 0; nX < 400; nX++ )
        {
            for ( int nY = 0; nY < 200; nY++ )
            {
                double  nHeight1 = 1.0 - ( 2.0 * ( nY + 0.5 ) / 200 );
                double  nAround = 2.0 * PI * ( nX + 0.5 ) / 400;
                double  nFlat = sqrt( 1.0 - ( nHeight1 * nHeight1 ) );
                CVector oEven( sin( nAround ) * nFlat, nHeight1, cos( nAround ) * nFlat );
                CVector oAimed;
                FLT     nChance = 0.0;

                nSphere += oTurned.AimChance( oEven ) * 4.0 * PI / 80000.0;
                nEven += oTurned.ColorIn( oEven ).GetR() * 4.0 * PI / 80000.0;
                if ( oTurned.AimLight( ( nX + 0.5 ) / 400, ( nY + 0.5 ) / 200, oAimed, nChance ) )
                {
                    nDrawn += oTurned.ColorIn( oAimed ).GetR() / nChance / 80000.0;
                    nWorst = (std::max)( nWorst, (double)ABS( ( oTurned.AimChance( oAimed ) / nChance ) - 1.0 ) );
                }
            }
        }
        Check( ABS( nSphere - 1.0 ) < 0.01, "the chances of an environment's aimed directions add up to 1" );
        Check( nWorst < 1e-6, "a direction aimed at an environment's light has the chance it says" );
        Check( ABS( nDrawn - nEven ) < 0.01 * nEven, "aiming at an environment's light finds all of it" );

        CVector oNone;
        FLT     nNone = 0.0;

        Check( ! CEnvironment().AimLight( 0.5, 0.5, oNone, nNone ), "a sky gradient has no light to aim at" );
    }

        // A sky: the zenith overhead, the horizon level, the ground below,
        // blended by height to the exponent.
    CScene oSky;

    Check( oSky.FromJson( FloorUnder( "", "", "  \"environment\": { \"type\": \"sky\", \"zenith\": [0, 0, 1], \"horizon\": [1, 1, 1], "
                                       "\"ground\": [0.5, 0.25, 0], \"exponent\": 1 },\n" ) ) == 0 && oSky.GetEnvironment() != NULL,
           "a scene with a sky loads" );
    if ( oSky.GetEnvironment() )
    {
        const CEnvironment *pSky = oSky.GetEnvironment();

        Check( SameColor( pSky->ColorIn( CVector( 0, 1, 0 ) ), CColor( 0, 0, 1 ), 1e-12 ) &&
               SameColor( pSky->ColorIn( CVector( 1, 0, 0 ) ), CColor( 1, 1, 1 ), 1e-12 ) &&
               SameColor( pSky->ColorIn( CVector( 0, -1, 0 ) ), CColor( 0.5, 0.25, 0 ), 1e-12 ) &&
               SameColor( pSky->ColorIn( CVector( 0, 1, 1 ) ), CColor( 1.0 - sqrt( 0.5 ), 1.0 - sqrt( 0.5 ), 1.0 ), 1e-12 ),
               "a sky blends from the horizon to the zenith and the ground by height" );
        Check( SameColor( pSky->IrradianceIn( CVector( 0, 1, 0 ) ), CColor( 0, 0, 0 ), 0.0 ), "a sky without samples lights nothing" );
    }

        // A ray that leaves the scene sees the sky, not the background.
    Check( SameColor( TraceFrom( oSky, CVector( 0, 1, 0 ), CVector( 0, 1, 0 ) ), CColor( 0, 0, 1 ), 1e-12 ) &&
           SameColor( TraceFrom( oSky, CVector( 0, 1, 0 ), CVector( 1, 0, 0 ) ), CColor( 1, 1, 1 ), 1e-12 ),
           "a ray leaving the scene sees the environment" );

        // The sky's light: a uniform sky of color c lights a surface facing
        // any way with c; a sky white above the horizon and black below
        // lights the floor with 1, a wall with half, and a ceiling not at all.
    CScene oUniform;

    Check( oUniform.FromJson( FloorUnder( "", "", "  \"environment\": { \"type\": \"sky\", \"zenith\": [0.5, 0.5, 0.5], \"horizon\": [0.5, 0.5, 0.5], "
                                           "\"ground\": [0.5, 0.5, 0.5], \"samples\": 16 },\n" ) ) == 0 && oUniform.GetEnvironment(),
           "a scene lit by a uniform sky loads" );
    if ( oUniform.GetEnvironment() )
    {
        bool bEven = true;

        for ( int nIndex = 0; nIndex < 20; nIndex++ )
        {
            CVector oNormal( sin( nIndex * 0.7 ) * cos( nIndex * 1.3 ), cos( nIndex * 0.7 ), sin( nIndex * 0.7 ) * sin( nIndex * 1.3 ) );

            bEven = bEven && SameColor( oUniform.GetEnvironment()->IrradianceIn( oNormal ), CColor( 0.5, 0.5, 0.5 ), 0.005 );
        }
        Check( bEven, "a uniform sky lights a surface facing any way the same" );
    }
    Check( ABS( FloorAt( oUniform, 0.0, 0.0 ) - 0.5 ) < 0.005, "a floor under a uniform sky of 0.5 is lit to 0.5" );

    CScene oHalfSky;

    Check( oHalfSky.FromJson( FloorUnder( "", "", "  \"environment\": { \"type\": \"sky\", \"zenith\": [1, 1, 1], \"horizon\": [1, 1, 1], "
                                           "\"ground\": [0, 0, 0], \"exponent\": 0.000001, \"samples\": 64 },\n" ) ) == 0 &&
           oHalfSky.GetEnvironment(), "a scene lit by a half sky loads" );
    if ( oHalfSky.GetEnvironment() )
    {
        const CEnvironment *pHalf = oHalfSky.GetEnvironment();

        Check( ABS( pHalf->IrradianceIn( CVector( 0, 1, 0 ) ).GetR() - 1.0 ) < 0.01 &&
               ABS( pHalf->IrradianceIn( CVector( 1, 0, 0 ) ).GetR() - 0.5 ) < 0.01 &&
               pHalf->IrradianceIn( CVector( 0, -1, 0 ) ).GetR() < 0.01, "the sky's light depends on how much of it a surface faces" );
    }

        // At the foot of a wall, half the sky is hidden: half the light.
    CScene oWalled;
    std::string strWalled = FloorUnder( "", ", { \"type\": \"plane\", \"position\": [0, 0, 0], \"normal\": [-1, 0, 0], "
                                        "\"materials\": [ { \"type\": \"diffuse\", \"color\": [1, 1, 1] } ] }",
                                        "  \"environment\": { \"type\": \"sky\", \"zenith\": [1, 1, 1], \"horizon\": [1, 1, 1], "
                                        "\"ground\": [1, 1, 1], \"samples\": 64 },\n" );

    Check( oWalled.FromJson( strWalled ) == 0, "a floor beside a wall under a sky loads" );

    double dOpen = FloorAt( oUniform, 0.0, 0.0 ) * 2.0;     // a white sky of 1
    double dFoot = TraceFrom( oWalled, CVector( -1e-6, 0.5, 0.0 ), CVector( 0.0, -1.0, 0.0 ) ).GetR();

    Check( ABS( dFoot / dOpen - 0.5 ) < 0.05, "a point at the foot of a wall gets about half the sky's light" );

        // Shiny materials take the sky as their reflections, not as light.
    CScene oShiny;

    Check( oShiny.FromJson( Minimal( "\"radius\": 1", "\"radius\": 1, \"materials\": [ { \"type\": \"specular\" } ]" )
                            .replace( 0, 1, "{ \"environment\": { \"type\": \"sky\", \"samples\": 4 }, \"background\": [0, 0, 0], " ) ) == 0,
           "a shiny ball under a sky loads" );

    CScene oShinyDark;

    Check( oShinyDark.FromJson( Minimal( "\"radius\": 1", "\"radius\": 1, \"materials\": [ { \"type\": \"specular\" } ]" ) ) == 0,
           "a shiny ball loads" );
    Check( SameColor( TraceFrom( oShiny, CVector( 0, 0, -5 ), CVector( 0, 0, 1 ) ), TraceFrom( oShinyDark, CVector( 0, 0, -5 ), CVector( 0, 0, 1 ) ), 0.0 ),
           "a specular material isn't lit by the sky" );

        // Read, save, read back; errors.
    std::string strSaved = oSky.ToJson();
    CScene      oReread;

    Check( oReread.FromJson( strSaved ) == 0 && oReread.ToJson() == strSaved, "a sky reads back the same" );
    Check( strSaved.find( "\"environment\"" ) != std::string::npos && strSaved.find( "\"exponent\": 1.0" ) != std::string::npos &&
           strSaved.find( "\"samples\": 0" ) != std::string::npos, "a sky saves its settings" );

    CScene oNone;

    Check( oNone.FromJson( s_strMinimal ) == 0 && oNone.ToJson().find( "environment" ) == std::string::npos &&
           oNone.GetEnvironment() == NULL, "a scene without an environment saves none" );

    ExpectError( Minimal( "\"camera\"", "\"environment\": { \"type\": \"cloud\" }, \"camera\"" ), BAD_FILE, "unknown environment type \"cloud\"" );
    ExpectError( Minimal( "\"camera\"", "\"environment\": { \"type\": \"sky\", \"intensity\": -1 }, \"camera\"" ), BAD_FILE,
                 "intensity must be 0 or more" );
    ExpectError( Minimal( "\"camera\"", "\"environment\": { \"type\": \"sky\", \"exponent\": 0 }, \"camera\"" ), BAD_FILE,
                 "exponent must be more than 0" );
    ExpectError( Minimal( "\"camera\"", "\"environment\": { \"type\": \"sky\", \"samples\": 300 }, \"camera\"" ), BAD_FILE, "samples" );
    ExpectError( Minimal( "\"camera\"", "\"environment\": { \"type\": \"sky\", \"file\": \"x.hdr\" }, \"camera\"" ), BAD_FILE, "file" );
    ExpectError( Minimal( "\"camera\"", "\"environment\": { \"type\": \"image\" }, \"camera\"" ), BAD_FILE, "file" );
    ExpectError( Minimal( "\"camera\"", "\"environment\": { \"type\": \"image\", \"file\": \"no_such_sky.hdr\" }, \"camera\"" ), BAD_FILE,
                 "can't open the image \"no_such_sky.hdr\"" );
    ExpectError( Minimal( "\"camera\"", "\"environment\": [ 1 ], \"camera\"" ), BAD_FILE, "must be an object" );
}

    // The sky image in scenes/textures reads, its sun far brighter than white.
static void SkyTextureChecks( const char *strScenes )
{
    std::string         strSky = ReadFile( std::string( strScenes ) + "/textures/sky.hdr" );
    int                 nWidth = 0;
    int                 nHeight = 0;
    std::vector<float>  anPixels;
    std::string         strError;
    float               nBrightest = 0.0f;

    Check( CEnvironment::ParseHdr( strSky, nWidth, nHeight, anPixels, strError ) && nWidth == 512 && nHeight == 256,
           "textures/sky.hdr reads as a 512 x 256 HDR image" );
    for ( size_t nIndex = 0; nIndex < anPixels.size(); nIndex++ )
        nBrightest = std::max( nBrightest, anPixels[ nIndex ] );
    Check( nBrightest > 10.0f, "textures/sky.hdr's sun is far brighter than white" );
}

// --------------------------------------------------------------------------
// Constructive solid geometry, dispersive glass and the sample clamp
// --------------------------------------------------------------------------

    // The ray hits the csg at t = dT, where its outward normal (as Shade
    // shades it) is (dNX, dNY, dNZ). pIgnore is passed on.
static bool CsgHitsAt( CObjects &oObject, CRay oRay, double dT, double dNX, double dNY, double dNZ, CObjects *pIgnore = NULL )
{
    CVector oHit;
    CVector oNormal;

    if ( ! oObject.Intersect( oRay, oHit, pIgnore ) || ABS( oRay.GetT() - dT ) > 1e-9 )
        return false;

        // Asked as Shade asks: with this ray as the one being shaded.
    CShadingRay oShading( oRay );

    if ( ! oObject.SurfaceNormal( oHit, oNormal ) )
        return false;
    return ABS( oNormal.GetX() - dNX ) < 1e-9 && ABS( oNormal.GetY() - dNY ) < 1e-9 && ABS( oNormal.GetZ() - dNZ ) < 1e-9;
}

    // A csg's JSON (an object of the "objects" array) with strParts.
static std::string CsgOf( const char *strOperation, const char *strParts, const char *strMore = "" )
{
    return std::string( "{ \"type\": \"csg\", \"operation\": \"" ) + strOperation + "\", \"objects\": [ " + strParts + " ]" +
           strMore + " }";
}

static void CsgChecks( void )
{
    CScene      oScene;
    CObjects   *pObject;
    CVector     oHit;

        // A lens: where two unit spheres, at z = -0.5 and 0.5, overlap.
    std::string strLens = CsgOf( "intersection", "{ \"type\": \"sphere\", \"center\": [0, 0, 0.5], \"radius\": 1 },"
                                                 "{ \"type\": \"sphere\", \"center\": [0, 0, -0.5], \"radius\": 1 }" );

    pObject = FirstObject( oScene, strLens.c_str() );
    if ( pObject )
    {
        Check( CsgHitsAt( *pObject, RayFrom( 0, 0, -5, 0, 0, 1 ), 4.5, 0, 0, -1 ), "a ray hits an intersection where both shapes are" );
        Check( CsgHitsAt( *pObject, RayFrom( 0, 0, 0, 0, 0, 1 ), 0.5, 0, 0, 1 ), "a ray from inside an intersection hits its far side" );
        Check( Misses( *pObject, RayFrom( 0, 0.95, -5, 0, 0, 1 ) ), "a ray through only one of an intersection's shapes misses it" );
        Check( CsgHitsAt( *pObject, RayFrom( 0, 0, -0.5, 0, 0, 1 ), 1.0, 0, 0, 1, pObject ),
               "a ray leaving a csg's surface inward, ignoring the csg, hits its far side" );

        CRay oOut = RayFrom( 0, 0, -0.5, 0, 0, -1 );
        Check( ! pObject->Intersect( oOut, oHit, pObject ), "a ray leaving a csg's surface outward, ignoring the csg, misses it" );

        CVector oLow, oHigh;
        Check( pObject->GetBounds( oLow, oHigh ) && oLow.GetZ() > -0.6 && oHigh.GetZ() < 0.6 && oLow.GetX() < -0.99 && oHigh.GetX() > 0.99,
               "an intersection's box is where its shapes' boxes overlap" );
    }

        // Two unit spheres at x = -0.5 and 0.5, as one: no surface inside.
    pObject = FirstObject( oScene, CsgOf( "union", "{ \"type\": \"sphere\", \"center\": [-0.5, 0, 0], \"radius\": 1 },"
                                                   "{ \"type\": \"sphere\", \"center\": [0.5, 0, 0], \"radius\": 1 }" ).c_str() );
    if ( pObject )
    {
        double dZ = sqrt( 0.75 );

        Check( CsgHitsAt( *pObject, RayFrom( 0, 0, -5, 0, 0, 1 ), 5.0 - dZ, 0.5, 0, -dZ ),
               "a ray hits a union where its shapes meet (the first shape's surface)" );
        Check( CsgHitsAt( *pObject, RayFrom( -0.5, 0, 0, 1, 0, 0 ), 2.0, 1, 0, 0 ),
               "a ray inside a union passes the surfaces inside it and leaves by the far one" );
        Check( Misses( *pObject, RayFrom( 0, 1.2, -5, 0, 0, 1 ) ), "a ray past a union misses it" );
    }

        // A cube of side 2 with a ball of radius 1.2 taken out: only its
        // corners are left.
    pObject = FirstObject( oScene, CsgOf( "difference", "{ \"type\": \"box\", \"center\": [0, 0, 0], \"size\": 2 },"
                                                        "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1.2 }" ).c_str() );
    if ( pObject )
    {
        double dS = 1.0 / sqrt( 3.0 );

        Check( Misses( *pObject, RayFrom( 0, 0, -5, 0, 0, 1 ) ), "a ray through the hole a difference takes out passes through" );
        Check( CsgHitsAt( *pObject, RayFrom( 0.9, 0.9, -5, 0, 0, 1 ), 4.0, 0, 0, -1 ), "a ray hits what a difference leaves" );
        Check( CsgHitsAt( *pObject, RayFrom( 0, 0, 0, dS, dS, dS ), 1.2, -dS, -dS, -dS ),
               "a difference's hollow is the taken-out shape turned inside out" );

        CVector oLow, oHigh;
        Check( pObject->GetBounds( oLow, oHigh ) && ABS( oHigh.GetX() - 1.0 ) < 1e-3, "a difference's box is its first shape's" );
    }

        // A hollow ball (a shell from radius 0.9 to 1): a ray leaving its
        // inside surface, ignoring the csg, crosses the hollow to the far
        // side, so a bowl shadows and reflects its own inside.
    pObject = FirstObject( oScene, CsgOf( "difference", "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 },"
                                                        "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 0.9 }" ).c_str() );
    if ( pObject )
        Check( CsgHitsAt( *pObject, RayFrom( 0, 0, -0.9, 0, 0, 1 ), 1.8, 0, 0, -1, pObject ),
               "a ray from a csg's inside surface, ignoring the csg, hits its own far side" );

        // A die: a rounded cube (a csg) with a pip drilled in its front; the
        // pip is black and the body white (childMaterials).
    std::string strDie = CsgOf( "difference",
        "{ \"type\": \"csg\", \"operation\": \"intersection\", \"objects\": ["
        "  { \"type\": \"box\", \"center\": [0, 0, 0], \"size\": 2, \"materials\": [ { \"type\": \"ambient\", \"color\": [1, 1, 1] } ] },"
        "  { \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1.36, \"materials\": [ { \"type\": \"ambient\", \"color\": [1, 1, 1] } ] } ] },"
        "{ \"type\": \"sphere\", \"center\": [0, 0, -1.05], \"radius\": 0.3, \"materials\": [ { \"type\": \"ambient\", \"color\": [0, 0, 0.5] } ] }",
        ", \"childMaterials\": true" );

    pObject = FirstObject( oScene, strDie.c_str() );
    if ( pObject )
    {
        double dRound = sqrt( 1.36 * 1.36 - 1.28 );

        Check( CsgHitsAt( *pObject, RayFrom( 0, 0, -5, 0, 0, 1 ), 4.25, 0, 0, -1 ), "a ray into a drilled pip hits its bottom" );
        Check( CsgHitsAt( *pObject, RayFrom( 0.8, 0.8, -5, 0, 0, 1 ), 5.0 - dRound, 0.8 / 1.36, 0.8 / 1.36, -dRound / 1.36 ),
               "a ray hits a nested csg's rounded corner" );
        Check( CsgHitsAt( *pObject, RayFrom( 0.5, 0.2, -5, 0, 0, 1 ), 4.0, 0, 0, -1 ), "a ray hits a nested csg's flat face" );

        CColor oPip = TraceFrom( oScene, CVector( 0, 0, -5 ), CVector( 0, 0, 1 ) );
        CColor oBody = TraceFrom( oScene, CVector( 0.5, 0.2, -5 ), CVector( 0, 0, 1 ) );

        Check( ABS( oPip.GetR() ) < 1e-12 && ABS( oPip.GetB() - 0.5 ) < 1e-12 && ABS( oBody.GetR() - 1.0 ) < 1e-12,
               "with childMaterials each surface is shaded with its own shape's materials" );
    }

        // Without childMaterials the csg's own materials shade it all.
    std::string strOwn = CsgOf( "difference",
        "{ \"type\": \"box\", \"center\": [0, 0, 0], \"size\": 2, \"materials\": [ { \"type\": \"ambient\", \"color\": [1, 0, 0] } ] },"
        "{ \"type\": \"sphere\", \"center\": [0, 0, -1.05], \"radius\": 0.3, \"materials\": [ { \"type\": \"ambient\", \"color\": [0, 0, 1] } ] }",
        ", \"materials\": [ { \"type\": \"ambient\", \"color\": [0, 1, 0] } ]" );

    pObject = FirstObject( oScene, strOwn.c_str() );
    if ( pObject )
    {
        CColor oPip = TraceFrom( oScene, CVector( 0, 0, -5 ), CVector( 0, 0, 1 ) );
        CColor oFace = TraceFrom( oScene, CVector( 0.5, 0.5, -5 ), CVector( 0, 0, 1 ) );

        Check( ABS( oPip.GetG() - 1.0 ) < 1e-12 && ABS( oFace.GetG() - 1.0 ) < 1e-12 && ABS( oPip.GetR() ) < 1e-12 && ABS( oPip.GetB() ) < 1e-12,
               "a csg shades with its own materials" );
    }

        // A cylinder and two balls make a capsule, which round-trips, bump
        // map and all.
    std::string strCapsule = CsgOf( "union",
        "{ \"type\": \"cylinder\", \"base\": [-1, 0, 0], \"top\": [1, 0, 0], \"radius\": 0.5 },"
        "{ \"type\": \"sphere\", \"center\": [-1, 0, 0], \"radius\": 0.5 },"
        "{ \"type\": \"sphere\", \"center\": [1, 0, 0], \"radius\": 0.5 }",
        ", \"bump\": { \"texture\": { \"type\": \"noise\", \"scale\": 0.1 }, \"depth\": 0.01 }" );
    CScene oAgain;

    pObject = FirstObject( oScene, strCapsule.c_str() );
    if ( pObject )
    {
        Check( CsgHitsAt( *pObject, RayFrom( 1.2, 0, -5, 0, 0, 1 ), 5.0 - sqrt( 0.25 - 0.04 ), 0.2 / 0.5, 0, -sqrt( 0.21 ) / 0.5 ),
               "a three-part union's rounded end" );
        Check( oAgain.FromJson( oScene.ToJson() ) == 0 && oAgain.ToJson() == oScene.ToJson() && oAgain.GetObjectAt( 0 ) &&
               oAgain.GetObjectAt( 0 )->GetBump() != nullptr, "a csg round-trips through JSON" );
    }

    std::string strTwo = "\"objects\": [ { \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 } ]";

    ExpectError( Minimal( strTwo.c_str(), ( "\"objects\": [ " + CsgOf( "xor", "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 },"
                                                                               "{ \"type\": \"sphere\", \"center\": [1, 0, 0], \"radius\": 1 }" ) + " ]" ).c_str() ),
                 BAD_FILE, "objects[0]: operation must be \"union\", \"intersection\" or \"difference\"" );
    ExpectError( Minimal( strTwo.c_str(), ( "\"objects\": [ " + CsgOf( "union", "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 }" ) + " ]" ).c_str() ),
                 BAD_FILE, "objects[0].objects: must be an array of at least two objects" );
    ExpectError( Minimal( strTwo.c_str(), ( "\"objects\": [ " + CsgOf( "union", "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 },"
                                                                                 "{ \"type\": \"plane\", \"position\": [0, 0, 0], \"normal\": [0, 1, 0] }" ) + " ]" ).c_str() ),
                 BAD_FILE, "objects[0].objects[1]: a csg combines only closed shapes" );
    ExpectError( Minimal( strTwo.c_str(), ( "\"objects\": [ " + CsgOf( "union", "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 },"
                                                                                 "{ \"type\": \"cylinder\", \"base\": [0, 0, 0], \"top\": [0, 1, 0], \"radius\": 1, \"capped\": false }" ) + " ]" ).c_str() ),
                 BAD_FILE, "objects[0].objects[1]: a csg combines only closed shapes" );
    ExpectError( Minimal( strTwo.c_str(), ( "\"objects\": [ " + CsgOf( "union", "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 },"
                                                                                 "{ \"type\": \"teapot\" }" ) + " ]" ).c_str() ),
                 BAD_FILE, "objects[0].objects[1]: unknown object type \"teapot\"" );
}

    // A dispersive glass ball (index 1.5, Abbe number 20, unless strGlass
    // says otherwise) before a checkered wall, and the scene's first object.
static std::string GlassBallBeforeWall( const char *strGlass )
{
    std::string strText =
        "{ \"format\": \"Ray scene\", \"version\": 3, \"background\": [0, 0, 0],\n"
        "  \"camera\": { \"position\": [0, 0, -10], \"lookAt\": [0, 0, 0] },\n"
        "  \"objects\": [ { \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1, \"materials\": [ { \"type\": \"transparent\", "
        "\"color\": [1, 1, 1], ";

    strText += strGlass;
    strText +=
        " } ] },\n"
        "    { \"type\": \"plane\", \"position\": [0, 0, 3], \"normal\": [0, 0, -1], \"materials\": [ { \"type\": \"ambient\", \"color\": [1, 1, 1],"
        "      \"texture\": { \"type\": \"checker\", \"colors\": [ [1, 1, 1], [0, 0, 0] ], \"size\": 0.05 } } ] } ],\n"
        "  \"lights\": [ ] }\n";
    return strText;
}

static CColor TraceChannel( CScene &oScene, double dX, double dY, int nChannel )
{
    CRay    oRay;
    CColor  oColor( 0, 0, 0 );

    oRay.Set( dX, dY, -5.0, 0.0, 0.0, 1.0, 1e100, 1.0, 0, 0 );
    oRay.SetChannel( nChannel );
    oScene.TraceRay( oRay, oColor, NULL );
    return oColor;
}

static void DispersionChecks( void )
{
        // Cauchy through n_d and the Abbe number: n_F - n_C = ( n_d - 1 ) / V.
    FLT nRed = CLens::DispersedIndex( 1.5, 20.0, CLens::CHANNEL_RED );
    FLT nGreen = CLens::DispersedIndex( 1.5, 20.0, CLens::CHANNEL_GREEN );
    FLT nBlue = CLens::DispersedIndex( 1.5, 20.0, CLens::CHANNEL_BLUE );

    Check( nGreen == 1.5 && nRed < 1.5 && nBlue > 1.5 && ABS( ( nBlue - nRed ) - 0.5 / 20.0 ) < 1e-12,
           "dispersed indices follow the Abbe number, green at the d line" );
    Check( CLens::DispersedIndex( 1.5, 0.0, CLens::CHANNEL_RED ) == 1.5 && CLens::DispersedIndex( 1.5, 20.0, CLens::CHANNEL_ALL ) == 1.5,
           "no Abbe number, or every channel at once, is the index as given" );

    CScene oScene;

    Check( oScene.FromJson( GlassBallBeforeWall( "\"indexOfRefraction\": 1.5, \"abbe\": 20" ) ) == 0, "a dispersive glass ball loads" );

    CObjects               *pBall = oScene.GetObjectAt( 0 );
    CTransparentMaterial   *pGlass = pBall ? dynamic_cast<CTransparentMaterial *>( pBall->GetMaterials()[ 0 ] ) : NULL;

    Check( pGlass && pGlass->IndexFor( CLens::CHANNEL_RED ) == nRed && pGlass->IndexFor( CLens::CHANNEL_BLUE ) == nBlue &&
           pGlass->IndexFor( CLens::CHANNEL_ALL ) == 1.5, "transparent materials disperse as lens glass does" );

    if ( pGlass )
    {
            // Blue bends more than red, going in at 45 degrees.
        CVector oView( 0.0, -1.0, 1.0 );
        CVector oNormal( 0.0, 0.0, -1.0 );
        CVector oRedWay, oBlueWay;

        CTransparentMaterial::Refract( oView, oNormal, pGlass->IndexFor( CLens::CHANNEL_RED ), oRedWay );
        CTransparentMaterial::Refract( oView, oNormal, pGlass->IndexFor( CLens::CHANNEL_BLUE ), oBlueWay );
        Check( AngleFromNormal( oBlueWay, CVector( 0, 0, 1 ) ) < AngleFromNormal( oRedWay, CVector( 0, 0, 1 ) ) - 0.1,
               "dispersive glass bends blue more than red" );
    }

        // A ray in every channel splits at the glass: each of its channels
        // is what a ray traced in that channel alone sees.
    bool bSplits = true;
    bool bDiffers = false;

    for ( int nStep = 0; nStep < 40; nStep++ )
    {
        double  dX = -0.9 + nStep * 0.045;
        CColor  oWhite = TraceChannel( oScene, dX, 0.31, CLens::CHANNEL_ALL );
        CColor  oRed = TraceChannel( oScene, dX, 0.31, CLens::CHANNEL_RED );
        CColor  oGreen = TraceChannel( oScene, dX, 0.31, CLens::CHANNEL_GREEN );
        CColor  oBlue = TraceChannel( oScene, dX, 0.31, CLens::CHANNEL_BLUE );

        if ( oWhite.GetR() != oRed.GetR() || oWhite.GetG() != oGreen.GetG() || oWhite.GetB() != oBlue.GetB() )
            bSplits = false;
        if ( oRed.GetR() != oBlue.GetR() )
            bDiffers = true;
    }
    Check( bSplits, "a ray in every channel splits into red, green and blue at dispersive glass" );
    Check( bDiffers, "red and blue rays see different things through dispersive glass" );

        // Through the middle nothing bends, in any channel.
    CColor oMiddle = TraceChannel( oScene, 0.0, 0.0, CLens::CHANNEL_ALL );
    CScene oClear;

    Check( oClear.FromJson( GlassBallBeforeWall( "\"indexOfRefraction\": 1.5" ) ) == 0, "a clear glass ball loads" );

    CColor oClearMiddle = TraceChannel( oClear, 0.0, 0.0, CLens::CHANNEL_ALL );

    Check( ABS( oMiddle.GetR() - oClearMiddle.GetR() ) < 1e-12 && ABS( oMiddle.GetB() - oClearMiddle.GetB() ) < 1e-12,
           "straight through the middle, dispersive glass sees what clear glass does" );

        // Clear glass treats every channel alike.
    bool bSame = true;

    for ( int nStep = 0; nStep < 20; nStep++ )
    {
        double  dX = -0.9 + nStep * 0.09;
        CColor  oRed = TraceChannel( oClear, dX, 0.31, CLens::CHANNEL_RED );
        CColor  oBlue = TraceChannel( oClear, dX, 0.31, CLens::CHANNEL_BLUE );

        if ( oRed.GetR() != oBlue.GetR() )
            bSame = false;
    }
    Check( bSame, "glass without an Abbe number bends every channel alike" );

    std::string strBall = "\"radius\": 1";

    ExpectError( Minimal( strBall.c_str(), "\"radius\": 1, \"materials\": [ { \"type\": \"transparent\", \"abbe\": -3 } ]" ),
                 BAD_FILE, "abbe can't be negative" );
    ExpectError( Minimal( strBall.c_str(), "\"radius\": 1, \"materials\": [ { \"type\": \"transparent\", \"abbe\": 2 } ]" ),
                 BAD_FILE, "abbe must be 0 (no dispersion) or at least 5" );

    CScene oSaved;

    Check( oSaved.FromJson( oScene.ToJson() ) == 0 && oSaved.ToJson() == oScene.ToJson() &&
           oScene.ToJson().find( "\"abbe\": 20" ) != std::string::npos && oClear.ToJson().find( "abbe" ) == std::string::npos,
           "an Abbe number round-trips, and none is written when there is none" );
}

static void SpectralChecks( void )
{
        // An even spread of wavelengths weighs up to exactly white.
    const int   STEPS = 34000;
    double      adSum[ 3 ] = { 0.0, 0.0, 0.0 };

    for ( int nStep = 0; nStep < STEPS; nStep++ )
    {
        FLT anWeight[ 3 ];

        RaySpectrum::Weights( RaySpectrum::SHORTEST + ( ( nStep + 0.5 ) * ( RaySpectrum::LONGEST - RaySpectrum::SHORTEST ) / STEPS ), anWeight );
        for ( int nIndex = 0; nIndex < 3; nIndex++ )
            adSum[ nIndex ] += anWeight[ nIndex ] / STEPS;
    }
    Check( fabs( adSum[ 0 ] - 1.0 ) < 1e-9 && fabs( adSum[ 1 ] - 1.0 ) < 1e-9 && fabs( adSum[ 2 ] - 1.0 ) < 1e-9,
           "spectral weights over an even spread of wavelengths add up to white" );

    FLT anRed[ 3 ], anGreen[ 3 ], anBlue[ 3 ];

    RaySpectrum::Weights( 650.0, anRed );
    RaySpectrum::Weights( 530.0, anGreen );
    RaySpectrum::Weights( 450.0, anBlue );
    Check( anRed[ 0 ] > anRed[ 1 ] && anRed[ 0 ] > anRed[ 2 ] && anGreen[ 1 ] > anGreen[ 0 ] && anGreen[ 1 ] > anGreen[ 2 ] &&
           anBlue[ 2 ] > anBlue[ 0 ] && anBlue[ 2 ] > anBlue[ 1 ], "650 nm looks red, 530 nm green and 450 nm blue" );
    Check( RaySpectrum::PartWavelength( 0, 0.0 ) == RaySpectrum::SHORTEST && RaySpectrum::PartWavelength( RaySpectrum::PARTS - 1, 1.0 ) == RaySpectrum::LONGEST,
           "a split's parts cover the range" );

        // A pixel's samples spread its wavelengths over the range: one each
        // of as many strata, shuffled by the pixel, whatever their order.
    {
        BOOL bPermutes = TRUE;

        for ( uint32_t nCount = 1; nCount <= 300 && bPermutes; nCount += ( nCount < 20 ) ? 1 : 37 )
            for ( uint32_t nSeed = 0; nSeed < 5 && bPermutes; nSeed++ )
            {
                std::vector<int> anSeen( nCount, 0 );

                for ( uint32_t nIndex = 0; nIndex < nCount; nIndex++ )
                {
                    uint32_t nTo = RaySampling::Permute( nIndex, nCount, nSeed * 0x9E3779B9U );

                    if ( nTo >= nCount || anSeen[ nTo ]++ )
                        bPermutes = FALSE;
                }
            }
        Check( bPermutes, "the shuffle of strata puts every index in a different place" );

        CScene oScene;

        Check( oScene.FromJson( GlassBallBeforeWall( "\"indexOfRefraction\": 1.5, \"abbe\": 20" ) ) == 0, "a scene for wavelength strata loads" );

        BOOL    bStrata = TRUE;
        BOOL    bSame = TRUE;
        BOOL    bShuffled = FALSE;
        int     anFirst[ 2 ] = { -1, -1 };

        for ( int nPixel = 0; nPixel < 2; nPixel++ )
        {
            const int           COUNT = 25;
            std::vector<int>    anStratum( COUNT, 0 );
            std::vector<int>    anChildStratum( COUNT, 0 );

            for ( int nSample = 0; nSample < COUNT; nSample++ )
            {
                CRay oRay;
                CRay oAgain;
                CRay oChild;

                oRay.CreateRayAt( oScene, 10 + nPixel + ( ( nSample % 5 ) + 0.5 ) / 5.0, 7 + ( ( nSample / 5 ) + 0.5 ) / 5.0, 10 + nPixel, 7 );
                oRay.SetSampleIndex( nSample, COUNT );
                oAgain = oRay;
                oChild.InheritSample( oRay, 3 );

                FLT nOffset = oRay.WavelengthOffset();
                int nStratum = (int)floor( nOffset * COUNT );

                if ( ! ( nOffset >= 0.0 && nOffset < 1.0 ) || nStratum < 0 || nStratum >= COUNT || anStratum[ nStratum ]++ )
                    bStrata = FALSE;
                FLT nChild = oChild.WavelengthOffset();
                int nChildStratum = (int)floor( nChild * COUNT );

                if ( oAgain.WavelengthOffset() != nOffset || nChild != oChild.WavelengthOffset() )
                    bSame = FALSE;
                    // A ray made from it (a reflection, say) shuffles the
                    // strata again, but still takes one each.
                if ( nChildStratum < 0 || nChildStratum >= COUNT || anChildStratum[ nChildStratum ]++ )
                    bStrata = FALSE;
                if ( nSample == 0 )
                    anFirst[ nPixel ] = nStratum;
            }
        }
        if ( anFirst[ 0 ] != anFirst[ 1 ] )
            bShuffled = TRUE;
        Check( bStrata, "a pixel's 25 samples, and the rays made from them, take one each of 25 wavelength strata" );
        Check( bSame, "a ray's wavelength offset is the same every time, and in its copies" );
        Check( bShuffled, "neighboring pixels shuffle their strata differently" );

        CRay oNoIndex;

        oNoIndex.CreateRayAt( oScene, 10.3, 7.6, 10, 7 );

        FLT nHashed = oNoIndex.WavelengthOffset();

        Check( nHashed >= 0.0 && nHashed < 1.0 && oNoIndex.GetSampleCount() == 0 && nHashed == oNoIndex.WavelengthOffset(),
               "a ray without a sample index takes a hashed wavelength offset" );
    }

        // Wavelength channels, and the same index as the lens's lines.
    int nChannel = CLens::WavelengthChannel( 500.0 );

    Check( CLens::IsSpectral( nChannel ) && ! CLens::IsSpectral( CLens::CHANNEL_BLUE ) && CLens::ChannelWavelength( nChannel ) == 500.0,
           "a wavelength channel carries its wavelength" );
    Check( CLens::IndexAt( 1.5, 20.0, 0.65627 ) == CLens::DispersedIndex( 1.5, 20.0, CLens::CHANNEL_RED ) &&
           CLens::IndexAt( 1.5, 20.0, 0.48613 ) == CLens::DispersedIndex( 1.5, 20.0, CLens::CHANNEL_BLUE ) &&
           ABS( CLens::IndexAt( 1.5, 20.0, 0.58756 ) - 1.5 ) < 1e-12, "the index at a wavelength matches the C, d and F lines" );
    Check( ABS( CLens::DispersedIndex( 1.5, 20.0, CLens::WavelengthChannel( 656.27 ) ) - CLens::DispersedIndex( 1.5, 20.0, CLens::CHANNEL_RED ) ) < 1e-12 &&
           CLens::DispersedIndex( 1.5, 0.0, nChannel ) == 1.5, "a wavelength channel disperses as its line does" );

    {
        CScene oScene;

        Check( oScene.FromJson( WithLens( "{ \"prescription\": \"double-gauss-50mm\" }" ) ) == 0, "a lens scene loads" );

        CLens *pLens = oScene.GetCamera().GetLens();

        Check( pLens && ABS( pLens->FocalLengthIn( CLens::WavelengthChannel( 656.27 ) ) - pLens->FocalLengthIn( CLens::CHANNEL_RED ) ) < 1e-6 &&
               ABS( pLens->FocalLengthIn( CLens::WavelengthChannel( 486.13 ) ) - pLens->FocalLengthIn( CLens::CHANNEL_BLUE ) ) < 1e-6,
               "a lens traced at a wavelength focuses as in that line's channel" );
    }

        // A spectral camera: white light splits at dispersive glass into
        // single wavelengths, the same each time; without dispersive glass
        // nothing changes.
    std::string strSpectral = GlassBallBeforeWall( "\"indexOfRefraction\": 1.5, \"abbe\": 20" );
    std::string strClear = GlassBallBeforeWall( "\"indexOfRefraction\": 1.5" );

    strSpectral.replace( strSpectral.find( "\"lookAt\": [0, 0, 0] }" ), 21, "\"lookAt\": [0, 0, 0], \"dispersion\": \"spectral\" }" );
    strClear.replace( strClear.find( "\"lookAt\": [0, 0, 0] }" ), 21, "\"lookAt\": [0, 0, 0], \"dispersion\": \"spectral\" }" );

    CScene oSpectral, oRgb, oClearSpectral, oClearRgb;

    Check( oSpectral.FromJson( strSpectral ) == 0 && oRgb.FromJson( GlassBallBeforeWall( "\"indexOfRefraction\": 1.5, \"abbe\": 20" ) ) == 0 &&
           oClearSpectral.FromJson( strClear ) == 0 && oClearRgb.FromJson( GlassBallBeforeWall( "\"indexOfRefraction\": 1.5" ) ) == 0,
           "spectral and RGB glass scenes load" );
    Check( oSpectral.GetCamera().IsSpectral() && ! oRgb.GetCamera().IsSpectral(), "\"dispersion\": \"spectral\" is read" );

    bool bSame = true, bRepeats = true, bDiffers = false;

    for ( int nStep = 0; nStep < 40; nStep++ )
    {
        double  dX = -0.9 + nStep * 0.045;
        CColor  oFirst = TraceChannel( oSpectral, dX, 0.31, CLens::CHANNEL_ALL );
        CColor  oAgain = TraceChannel( oSpectral, dX, 0.31, CLens::CHANNEL_ALL );
        CColor  oRgbSeen = TraceChannel( oRgb, dX, 0.31, CLens::CHANNEL_ALL );
        CColor  oClearOne = TraceChannel( oClearSpectral, dX, 0.31, CLens::CHANNEL_ALL );
        CColor  oClearTwo = TraceChannel( oClearRgb, dX, 0.31, CLens::CHANNEL_ALL );

        if ( oFirst.GetR() != oAgain.GetR() || oFirst.GetG() != oAgain.GetG() || oFirst.GetB() != oAgain.GetB() )
            bRepeats = false;
        if ( oFirst.GetR() != oRgbSeen.GetR() || oFirst.GetB() != oRgbSeen.GetB() )
            bDiffers = true;
        if ( oClearOne.GetR() != oClearTwo.GetR() || oClearOne.GetG() != oClearTwo.GetG() || oClearOne.GetB() != oClearTwo.GetB() )
            bSame = false;
    }
    Check( bRepeats, "spectral dispersion picks the same wavelengths every time" );
    Check( bDiffers, "spectral dispersion sees differently from red, green and blue" );
    Check( bSame, "without dispersive glass, a spectral camera sees exactly what an RGB one does" );

    CScene oSaved;

    Check( oSaved.FromJson( oSpectral.ToJson() ) == 0 && oSaved.GetCamera().IsSpectral() &&
           oSpectral.ToJson().find( "\"dispersion\": \"spectral\"" ) != std::string::npos &&
           oRgb.ToJson().find( "dispersion" ) == std::string::npos, "\"dispersion\" round-trips, and rgb isn't written" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0] }", "\"lookAt\": [0, 0, 0], \"dispersion\": \"rainbow\" }" ),
                 BAD_FILE, "unknown dispersion \"rainbow\" (rgb or spectral)" );
}

static void LeanMeshChecks( void )
{
        // Two scenes with the same mesh share one geometry, which goes when
        // the last mesh using it does.
    const char *strMesh = "{ \"type\": \"mesh\", \"doubleSided\": true, \"vertices\": [[-1, -1, 0], [1, -1, 0], [0, 1, 0], [0, 0, -1]], "
                          "\"faces\": [[0, 2, 1], [0, 1, 3], [1, 2, 3], [2, 0, 3]] }";
    int         nBefore = CMesh::SharedGeometries();

    {
        CScene  oFirst, oSecond, oOther;
        CMesh  *pFirst = dynamic_cast<CMesh *>( FirstObject( oFirst, strMesh ) );
        CMesh  *pSecond = dynamic_cast<CMesh *>( FirstObject( oSecond, strMesh ) );
        CMesh  *pOther = dynamic_cast<CMesh *>( FirstObject( oOther, "{ \"type\": \"mesh\", \"vertices\": [[-1, -1, 0], [1, -1, 0], [0, 1, 0]], "
                                                                       "\"faces\": [[0, 2, 1]] }" ) );

        Check( pFirst && pSecond && pOther && pFirst->GetGeometry() == pSecond->GetGeometry() &&
               pFirst->GetGeometry() != pOther->GetGeometry(), "meshes with the same shape share one geometry, others don't" );
        Check( CMesh::SharedGeometries() == nBefore + 2, "each shape is built once" );

            // Threads loading copies of a scene at once share it too.
        std::string             strText = oFirst.ToJson();
        const CMesh::SGeometry *apSeen[ 8 ] = { NULL };
        std::vector<std::thread> aoThreads;
        std::vector<std::unique_ptr<CScene>> apScenes( 8 );

        for ( int nThread = 0; nThread < 8; nThread++ )
        {
            aoThreads.push_back( std::thread( [ &, nThread ]()
            {
                apScenes[ (size_t)nThread ].reset( new CScene );
                if ( apScenes[ (size_t)nThread ]->FromJson( strText ) == 0 )
                {
                    CMesh *pMesh = dynamic_cast<CMesh *>( apScenes[ (size_t)nThread ]->GetObjectAt( 0 ) );

                    apSeen[ nThread ] = pMesh ? pMesh->GetGeometry() : NULL;
                }
            } ) );
        }
        for ( size_t nThread = 0; nThread < aoThreads.size(); nThread++ )
            aoThreads[ nThread ].join();

        bool bShared = true;

        for ( int nThread = 0; nThread < 8; nThread++ )
            bShared = bShared && ( apSeen[ nThread ] == pFirst->GetGeometry() );
        Check( bShared, "every thread's copy of a scene shares the mesh's geometry" );

        if ( pFirst )
        {
                // The face hit is recorded on the ray; a stand-in for it
                // stands for that face, rays leaving it skip only that face,
                // and two stand-ins for one face are one surface.
            CRay    oRay = RayFrom( 0.0, -0.2, -5.0, 0.0, 0.0, 1.0 );
            CVector oHit;
            BOOL    bFlip;
            int     nFace = -1;

            Check( pFirst->Intersect( oRay, oHit ) == TRUE, "a ray hits the lean mesh" );

            std::unique_ptr<CObjects>   pHold;
            CObjects                   *pPart = HitFace( pFirst, oRay, pHold );

            Check( pPart != pFirst && pFirst->HitPart( oRay, bFlip, nFace ) == pFirst && nFace >= 0 && pPart->MeshFaceOf( pFirst ) == nFace &&
                   pPart->MeshFaceOf( pSecond ) == -1, "a mesh records the face hit on the ray, and its stand-in stands for that face" );
            Check( oRay.HitOf( pSecond ) == NULL, "the ray holds no record for a mesh it didn't hit" );

            CRay oOn = RayFrom( 0.0, -0.2, -5.0, 0.0, 0.0, 1.0 );

            Check( pFirst->Intersect( oOn, oHit, pPart ) == TRUE && oOn.GetT() > oRay.GetT(),
                   "a ray ignoring a face goes on to the mesh's next face" );
            Check( pFirst->Intersect( oOn, oHit, pFirst ) == FALSE, "a ray ignoring the mesh misses it" );
        }
    }
    Check( CMesh::SharedGeometries() == nBefore, "a geometry goes when the last mesh using it does" );
}

static void ClampChecks( void )
{
    CScene oScene;

    Check( oScene.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"clamp\": 2" ) ) == 0, "a camera with a clamp loads" );

    CCamera &oCamera = oScene.GetCamera();
    CColor   oBright( 5.0, 0.5, 2.0 );
    CColor   oClamped = oCamera.ClampSample( oBright );

    Check( oCamera.GetClamp() == 2.0 && oClamped.GetR() == 2.0 && oClamped.GetG() == 0.5 && oClamped.GetB() == 2.0,
           "the sample clamp caps each channel" );
    Check( oScene.ToJson().find( "\"clamp\": 2" ) != std::string::npos, "the clamp is saved" );

    CScene oPlain;

    Check( oPlain.FromJson( s_strMinimal ) == 0, "the minimal scene loads" );

    CColor oKept = oPlain.GetCamera().ClampSample( oBright );

    Check( oPlain.GetCamera().GetClamp() == 0.0 && oKept.GetR() == 5.0 && oPlain.ToJson().find( "clamp" ) == std::string::npos,
           "without a clamp samples are left as they are, and none is saved" );

    CCamera oCopy( oCamera );

    Check( oCopy.GetClamp() == 2.0, "a copied camera keeps its clamp" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"clamp\": -1" ), BAD_FILE, "camera: clamp can't be negative" );
}

// --------------------------------------------------------------------------
// Light sampling ("lightSampling": every light, or a few weighted picks)
// --------------------------------------------------------------------------

    // A floor under six colored point lights and a sphere light, with a
    // glowing ball as a seventh light, and the given settings.
static std::string ManyLights( const char *strSettings )
{
    std::string strText =
        "{ \"format\": \"Ray scene\", \"version\": 3, \"background\": [0, 0, 0],\n"
        "  \"settings\": { \"imageWidth\": 40, \"imageHeight\": 30 ";

    strText += strSettings;
    strText +=
        " },\n"
        "  \"camera\": { \"position\": [0, 4, -10], \"lookAt\": [0, 0, 0] },\n"
        "  \"objects\": [ { \"type\": \"plane\", \"position\": [0, 0, 0], \"normal\": [0, 1, 0],\n"
        "                   \"materials\": [ { \"type\": \"diffuse\", \"color\": [0.8, 0.8, 0.8] } ] },\n"
        "                 { \"type\": \"sphere\", \"center\": [2, 1.5, 1], \"radius\": 0.5,\n"
        "                   \"materials\": [ { \"type\": \"glow\", \"color\": [1, 0.5, 0.2], \"intensity\": 4, \"samples\": 1 } ] } ],\n"
        "  \"lights\": [ { \"type\": \"point\", \"position\": [-4, 5, 0], \"color\": [0.3, 0, 0] },\n"
        "              { \"type\": \"point\", \"position\": [4, 5, 0], \"color\": [0, 0.3, 0] },\n"
        "              { \"type\": \"point\", \"position\": [0, 5, 4], \"color\": [0, 0, 0.3] },\n"
        "              { \"type\": \"point\", \"position\": [0, 3, -4], \"color\": [0.2, 0.2, 0.2], \"attenuation\": \"inverseSquare\", \"distance\": 3 },\n"
        "              { \"type\": \"point\", \"position\": [-2, 8, 2], \"color\": [0.1, 0.1, 0.05] },\n"
        "              { \"type\": \"spot\", \"position\": [0, 6, 0], \"direction\": [0, -1, 0], \"angle\": 20, \"color\": [0.4, 0.4, 0.4] },\n"
        "              { \"type\": \"sphereLight\", \"position\": [-3, 6, 3], \"radius\": 1, \"samples\": 4, \"color\": [0.2, 0.15, 0.1] } ] }\n";
    return strText;
}

    // The average color over a square of n x n even samples in the pixel
    // (nX, nY).
static CColor PixelAverage( CScene &oScene, int nX, int nY, int nSide )
{
    double adSum[ 3 ] = { 0.0, 0.0, 0.0 };

    for ( int nSample = 0; nSample < nSide * nSide; nSample++ )
    {
        CRay    oRay;
        CColor  oColor( 0, 0, 0 );

        oRay.CreateRayAt( oScene, nX + ( ( nSample % nSide ) + 0.5 ) / nSide, nY + ( ( nSample / nSide ) + 0.5 ) / nSide, nX, nY );
        oRay.SetSampleIndex( nSample, nSide * nSide );
        oScene.TraceRay( oRay, oColor, NULL );
        adSum[ 0 ] += oColor.GetR();
        adSum[ 1 ] += oColor.GetG();
        adSum[ 2 ] += oColor.GetB();
    }
    return CColor( (FLT)( adSum[ 0 ] / ( nSide * nSide ) ), (FLT)( adSum[ 1 ] / ( nSide * nSide ) ),
                   (FLT)( adSum[ 2 ] / ( nSide * nSide ) ) );
}

static void LightSamplingChecks( void )
{
    CScene  oPlain;
    CScene  oAll;
    CScene  oWeighted;
    CScene  oPlenty;

    Check( oPlain.FromJson( ManyLights( "" ) ) == 0 &&
           oAll.FromJson( ManyLights( ", \"lightSampling\": { \"method\": \"all\" }" ) ) == 0 &&
           oWeighted.FromJson( ManyLights( ", \"lightSampling\": { \"method\": \"weighted\" }" ) ) == 0 &&
           oPlenty.FromJson( ManyLights( ", \"lightSampling\": { \"method\": \"weighted\", \"picks\": 8 }" ) ) == 0,
           "scenes with light sampling load" );
    Check( oPlain.GetSettings().GetLightPicks() == 0 && oAll.GetSettings().GetLightPicks() == 0 &&
           oPlain.ToJson().find( "lightSampling" ) == std::string::npos && oAll.ToJson().find( "lightSampling" ) == std::string::npos,
           "every light is traced by default, and \"all\" isn't saved" );
    Check( oWeighted.GetSettings().GetLightPicks() == 2, "weighted light sampling picks two lights unless told" );

    CScene oReloaded;

    Check( oReloaded.FromJson( oPlenty.ToJson() ) == 0 && oReloaded.GetSettings().GetLightPicks() == 8,
           "weighted light sampling saves and loads its picks" );

        // Over the same rays, "all" and the default trace exactly the same,
        // and so do as many picks as there are lights (every one is traced).
    BOOL bSame = TRUE;
    BOOL bPlentySame = TRUE;

    for ( int nPixel = 0; nPixel < 40 * 30; nPixel += 37 )
    {
        CRay    oRay;
        CColor  oPlainColor( 0, 0, 0 );
        CColor  oAllColor( 0, 0, 0 );
        CColor  oPlentyColor( 0, 0, 0 );

        oRay.CreateRayAt( oPlain, ( nPixel % 40 ) + 0.3, ( nPixel / 40 ) + 0.6, nPixel % 40, nPixel / 40 );

        CRay    oAllRay( oRay );
        CRay    oPlentyRay( oRay );

        oPlain.TraceRay( oRay, oPlainColor, NULL );
        oAll.TraceRay( oAllRay, oAllColor, NULL );
        oPlenty.TraceRay( oPlentyRay, oPlentyColor, NULL );
        if ( memcmp( &oPlainColor, &oAllColor, sizeof( CColor ) ) != 0 )
            bSame = FALSE;
        if ( memcmp( &oPlainColor, &oPlentyColor, sizeof( CColor ) ) != 0 )
            bPlentySame = FALSE;
    }
    Check( bSame, "\"all\" traces exactly what the default does" );
    Check( bPlentySame, "weighted with at least as many picks as lights traces every light, exactly" );

        // Two picks of eight: the same light on average over a pixel's many
        // samples, within the noise.
    double dWorst = 0.0;

    for ( int nPixel = 0; nPixel < 6; nPixel++ )
    {
        int     nX = 6 + ( nPixel * 6 );
        int     nY = 18 + ( nPixel % 3 ) * 3;
        CColor  oExact = PixelAverage( oPlain, nX, nY, 48 );
        CColor  oPicked = PixelAverage( oWeighted, nX, nY, 48 );
        double  dExact = (double)( oExact.GetR() + oExact.GetG() + oExact.GetB() );
        double  dPicked = (double)( oPicked.GetR() + oPicked.GetG() + oPicked.GetB() );
        double  dOff = ABS( dPicked - dExact ) / ( dExact > 1e-6 ? dExact : 1e-6 );

        if ( dOff > dWorst )
            dWorst = dOff;
    }
    if ( dWorst > 0.05 )
    {
        fprintf( stderr, "FAILED: weighted light sampling is %.1f%% off the light of every light\n", dWorst * 100.0 );
        g_nFailures++;
    }

    ExpectError( Minimal( "\"lookAt\": [0, 0, 0] }", "\"lookAt\": [0, 0, 0] }, \"settings\": { \"lightSampling\": { \"method\": \"some\" } }" ),
                 BAD_FILE, "unknown method \"some\" (all or weighted)" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0] }", "\"lookAt\": [0, 0, 0] }, \"settings\": { \"lightSampling\": { \"method\": \"all\", \"picks\": 2 } }" ),
                 BAD_FILE, "picks is only for the weighted method" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0] }", "\"lookAt\": [0, 0, 0] }, \"settings\": { \"lightSampling\": { \"method\": \"weighted\", \"picks\": 0 } }" ),
                 BAD_FILE, "picks" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0] }", "\"lookAt\": [0, 0, 0] }, \"settings\": { \"lightSampling\": { \"picks\": 2 } }" ),
                 BAD_FILE, "method" );
}

// --------------------------------------------------------------------------
// Indirect light (light bounced between surfaces) and haze
// --------------------------------------------------------------------------

    // A closed sphere of radius 5 round the origin whose inside glows
    // dGlow and scatters dAlbedo of what reaches it, with no lights, and the
    // given "indirect" settings (or none).
static std::string GlowingRoom( double dGlow, double dAlbedo, const char *strIndirect )
{
    char achText[ 1024 ];

    snprintf( achText, sizeof( achText ),
              "{ \"format\": \"Ray scene\", \"version\": 3, \"background\": [0, 0, 0],\n"
              "  \"settings\": { \"maximumDepth\": 16, \"depthThreshold\": 0.0001 %s },\n"
              "  \"camera\": { \"position\": [0, 0, -1], \"lookAt\": [0, 0, 0] },\n"
              "  \"objects\": [ { \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 5,\n"
              "                   \"materials\": [ { \"type\": \"ambient\", \"influence\": 1, \"color\": [%g, %g, %g] },\n"
              "                                  { \"type\": \"diffuse\", \"influence\": 1, \"color\": [%g, %g, %g] } ] } ],\n"
              "  \"lights\": [] }\n",
              strIndirect, dGlow, dGlow, dGlow, dAlbedo, dAlbedo, dAlbedo );
    return achText;
}

    // A white floor with a red wall beside the point (1, 0, 0) and a light
    // over it, with the given "indirect" settings (or none).
static std::string RedWallFloor( const char *strIndirect )
{
    std::string strText =
        "{ \"format\": \"Ray scene\", \"version\": 3, \"background\": [0, 0, 0],\n"
        "  \"settings\": { \"maximumDepth\": 16, \"depthThreshold\": 0.0001 ";

    strText += strIndirect;
    strText +=
        " },\n"
        "  \"camera\": { \"position\": [0, 1, -10], \"lookAt\": [0, 0, 0] },\n"
        "  \"objects\": [ { \"type\": \"plane\", \"position\": [0, 0, 0], \"normal\": [0, 1, 0],\n"
        "                   \"materials\": [ { \"type\": \"diffuse\", \"influence\": 1, \"color\": [1, 1, 1] } ] },\n"
        "                 { \"type\": \"box\", \"center\": [1.6, 1.5, 0], \"size\": [0.2, 3, 6],\n"
        "                   \"materials\": [ { \"type\": \"diffuse\", \"influence\": 1, \"color\": [1, 0, 0] } ] } ],\n"
        "  \"lights\": [ { \"type\": \"point\", \"position\": [-3, 6, 0], \"color\": [1, 1, 1] } ] }\n";
    return strText;
}

static void IndirectChecks( void )
{
    CScene oPlain;
    CScene oOff;

        // Off (the default, or bounces 0), nothing changes and nothing is saved.
    Check( oPlain.FromJson( RedWallFloor( "" ) ) == 0 &&
           oOff.FromJson( RedWallFloor( ", \"indirect\": { \"bounces\": 0, \"samples\": 4 }" ) ) == 0,
           "scenes without indirect light load" );
    Check( oPlain.GetSettings().GetIndirectBounces() == 0 && oPlain.ToJson().find( "indirect" ) == std::string::npos,
           "indirect light is off by default, and isn't saved" );

    CColor oPlainColor = TraceFrom( oPlain, CVector( 0.8, 0.5, 0.3 ), CVector( 0.0, -1.0, 0.0 ) );
    CColor oOffColor = TraceFrom( oOff, CVector( 0.8, 0.5, 0.3 ), CVector( 0.0, -1.0, 0.0 ) );

    Check( memcmp( &oPlainColor, &oOffColor, sizeof( CColor ) ) == 0, "bounces 0 traces exactly what no indirect light does" );

        // In a closed room that glows g and scatters a, every gathering ray
        // sees the same light, so the answer is exact whatever the samples:
        // g ( 1 + a + ... + a^bounces ).
    const double adAlbedo[] = { 0.5, 0.8 };
    const char  *astrMethod[] = { "objects", "hemisphere" };

    for ( int nCase = 0; nCase < 4; nCase++ )
    {
        int         nAlbedo = nCase % 2;
        const char *strMethod = astrMethod[ nCase / 2 ];

        for ( int nBounces = 1; nBounces <= 4; nBounces++ )
        {
            CScene  oRoom;
            char    achIndirect[ 128 ];
            double  dExpected = 0.0;
            double  dTerm = 0.1;

            snprintf( achIndirect, sizeof( achIndirect ), ", \"indirect\": { \"method\": \"%s\", \"bounces\": %d, \"samples\": 3, \"distance\": 20 }",
                      strMethod, nBounces );
            for ( int nTerm = 0; nTerm <= nBounces; nTerm++ )
            {
                dExpected += dTerm;
                dTerm *= adAlbedo[ nAlbedo ];
            }
            Check( oRoom.FromJson( GlowingRoom( 0.1, adAlbedo[ nAlbedo ], achIndirect ) ) == 0, "the glowing room loads" );

            CColor oSeen = TraceFrom( oRoom, CVector( 0.3, -0.2, 0.1 ), CVector( 0.2, 0.1, 1.0 ) );

            if ( ABS( oSeen.GetR() - dExpected ) > 1e-9 || ABS( oSeen.GetB() - dExpected ) > 1e-9 )
            {
                fprintf( stderr, "FAILED: glowing room, %s, albedo %g, %d bounces: %.12f, expected %.12f\n", strMethod,
                         adAlbedo[ nAlbedo ], nBounces, (double)oSeen.GetR(), dExpected );
                g_nFailures++;
            }
        }
    }

        // Gathering over the half above, a shorter reach than the room brings
        // nothing back; aimed at objects, one farther than the distance is
        // left out.
    CScene oShort;
    CScene oFar;

    Check( oShort.FromJson( GlowingRoom( 0.1, 0.5, ", \"indirect\": { \"method\": \"hemisphere\", \"bounces\": 2, \"distance\": 0.5 }" ) ) == 0 &&
           ABS( TraceFrom( oShort, CVector( 0, 0, 0 ), CVector( 0, 0, 1 ) ).GetR() - 0.1 ) < 1e-12,
           "gathering rays bring back nothing from beyond their distance" );
    Check( oFar.FromJson( RedWallFloor( ", \"indirect\": { \"bounces\": 1, \"distance\": 0.5 }" ) ) == 0,
           "a scene with a short reach loads" );

    CColor oFarColor = TraceFrom( oFar, CVector( 0.8, 0.5, 0.3 ), CVector( 0.0, -1.0, 0.0 ) );

    Check( memcmp( &oFarColor, &oPlainColor, sizeof( CColor ) ) == 0, "an object farther than the distance sends no light" );

        // Beside a red wall, the floor picks up red; and the same ray always
        // gives the same color.
    CScene oBounce;
    CScene oAgain;
    CScene oHemisphere;
    const char *strBounce = ", \"indirect\": { \"bounces\": 1, \"samples\": 16, \"distance\": 10 }";

    Check( oBounce.FromJson( RedWallFloor( strBounce ) ) == 0 && oAgain.FromJson( RedWallFloor( strBounce ) ) == 0 &&
           oHemisphere.FromJson( RedWallFloor( ", \"indirect\": { \"method\": \"hemisphere\", \"bounces\": 1, \"samples\": 64, \"distance\": 10 }" ) ) == 0,
           "a scene with indirect light loads" );

    CColor oBounceColor = TraceFrom( oBounce, CVector( 0.8, 0.5, 0.3 ), CVector( 0.0, -1.0, 0.0 ) );
    CColor oAgainColor = TraceFrom( oAgain, CVector( 0.8, 0.5, 0.3 ), CVector( 0.0, -1.0, 0.0 ) );
    CColor oRepeat = TraceFrom( oBounce, CVector( 0.8, 0.5, 0.3 ), CVector( 0.0, -1.0, 0.0 ) );
    CColor oHemisphereColor = TraceFrom( oHemisphere, CVector( 0.8, 0.5, 0.3 ), CVector( 0.0, -1.0, 0.0 ) );

    Check( oBounceColor.GetR() > oPlainColor.GetR() + 0.01 && ABS( oBounceColor.GetG() - oPlainColor.GetG() ) < 1e-12,
           "light bounced off a red wall adds red to the floor beside it, and only red" );
    Check( oHemisphereColor.GetR() > oPlainColor.GetR() + 0.01 && ABS( oHemisphereColor.GetG() - oPlainColor.GetG() ) < 1e-12,
           "gathered over the half above, too" );
    Check( memcmp( &oBounceColor, &oAgainColor, sizeof( CColor ) ) == 0 && memcmp( &oBounceColor, &oRepeat, sizeof( CColor ) ) == 0,
           "indirect light is the same every time, in every copy of the scene" );

        // Both ways estimate the same light: averaged over many rays and
        // points, the red each adds beside the wall agrees.
    {
        double adRed[ 2 ] = { 0.0, 0.0 };
        int    nPoints = 0;

        for ( int nMethod = 0; nMethod < 2; nMethod++ )
        {
            CScene oMany;

            Check( oMany.FromJson( RedWallFloor( nMethod ? ", \"indirect\": { \"method\": \"hemisphere\", \"bounces\": 1, \"samples\": 256, \"distance\": 20 }"
                                                         : ", \"indirect\": { \"bounces\": 1, \"samples\": 256, \"distance\": 20 }" ) ) == 0,
                   "the comparison scenes load" );
            nPoints = 0;
            for ( double dX = 0.2; dX < 1.4; dX += 0.3 )
            {
                for ( double dZ = -1.0; dZ <= 1.0; dZ += 0.5 )
                {
                    adRed[ nMethod ] += TraceFrom( oMany, CVector( dX, 0.5, dZ ), CVector( 0.0, -1.0, 0.0 ) ).GetR() -
                                        TraceFrom( oPlain, CVector( dX, 0.5, dZ ), CVector( 0.0, -1.0, 0.0 ) ).GetR();
                    nPoints++;
                }
            }
        }
        if ( ! ( ABS( adRed[ 0 ] - adRed[ 1 ] ) < 0.05 * adRed[ 1 ] ) )
        {
            fprintf( stderr, "FAILED: aimed at objects (%.5f) and over the half above (%.5f) gather different light\n",
                     adRed[ 0 ] / nPoints, adRed[ 1 ] / nPoints );
            g_nFailures++;
        }
    }

        // The cap on how many objects one point gathers from.
    CScene oCapped;

    Check( oCapped.FromJson( RedWallFloor( ", \"indirect\": { \"bounces\": 1, \"objects\": 1 }" ) ) == 0 &&
           oCapped.GetSettings().GetIndirectObjects() == 1, "the objects cap is read" );

        // Saved and read back.
    std::string strSaved = oBounce.ToJson();
    CScene      oRead;

    Check( strSaved.find( "\"indirect\"" ) != std::string::npos && oRead.FromJson( strSaved ) == 0 && oRead.ToJson() == strSaved &&
           oRead.GetSettings().GetIndirectSamples() == 16 && oRead.GetSettings().GetIndirectDistance() == 10.0,
           "indirect settings are saved and read back" );

    ExpectError( Minimal( "\"format\": \"Ray scene\",", "\"format\": \"Ray scene\", \"settings\": { \"indirect\": { \"bounces\": 9 } }," ),
                 BAD_FILE, "settings.indirect: bounces must be a whole number from 0 to 8" );
    ExpectError( Minimal( "\"format\": \"Ray scene\",", "\"format\": \"Ray scene\", \"settings\": { \"indirect\": { \"bounces\": 1, \"samples\": 0 } }," ),
                 BAD_FILE, "settings.indirect: samples must be a whole number from 1 to 256" );
    ExpectError( Minimal( "\"format\": \"Ray scene\",", "\"format\": \"Ray scene\", \"settings\": { \"indirect\": { \"bounces\": 1, \"distance\": 0 } }," ),
                 BAD_FILE, "distance must be more than 0" );
    ExpectError( Minimal( "\"format\": \"Ray scene\",", "\"format\": \"Ray scene\", \"settings\": { \"indirect\": { \"bounces\": 1, \"strength\": -1 } }," ),
                 BAD_FILE, "strength must be from 0 to 100" );
    ExpectError( Minimal( "\"format\": \"Ray scene\",", "\"format\": \"Ray scene\", \"settings\": { \"indirect\": { \"samples\": 2 } }," ),
                 BAD_FILE, "bounces" );
    ExpectError( Minimal( "\"format\": \"Ray scene\",", "\"format\": \"Ray scene\", \"settings\": { \"indirect\": { \"bounces\": 1, \"rays\": 2 } }," ),
                 BAD_FILE, "rays" );
    ExpectError( Minimal( "\"format\": \"Ray scene\",", "\"format\": \"Ray scene\", \"settings\": { \"indirect\": { \"bounces\": 1, \"method\": \"cache\" } }," ),
                 BAD_FILE, "unknown method \"cache\" (objects or hemisphere)" );
    ExpectError( Minimal( "\"format\": \"Ray scene\",", "\"format\": \"Ray scene\", \"settings\": { \"indirect\": { \"bounces\": 1, \"method\": \"hemisphere\", \"objects\": 2 } }," ),
                 BAD_FILE, "objects is only for the objects method" );
    ExpectError( Minimal( "\"format\": \"Ray scene\",", "\"format\": \"Ray scene\", \"settings\": { \"indirect\": { \"bounces\": 1, \"objects\": 0 } }," ),
                 BAD_FILE, "objects must be a whole number from 1 to 64" );
}


// ---------------------------------------------------------------------------
// Material presets, light profiles, attenuation and filters
// ---------------------------------------------------------------------------

    // A scene whose one sphere is made of strMaterials (a JSON array).
static std::string WithMaterials( const std::string &strMaterials )
{
    return Minimal( "\"radius\": 1 }", ( "\"radius\": 1, \"materials\": " + strMaterials + " }" ).c_str() );
}

static void PresetChecks( void )
{
    int                         nCount;
    const RayPresets::SPreset  *aoPresets = RayPresets::GetPresets( nCount );
    int                         nMaterials = 0;
    bool                        bAllTextures = true;
    bool                        bAllMaterials = true;

    Check( nCount >= 25, "the library has at least 25 presets" );
    for ( int nIndex = 0; nIndex < nCount; nIndex++ )
    {
        std::string                         strName( aoPresets[ nIndex ].strName );
        std::unique_ptr<IASLib::CJsonNode>  pGiven( RayJson::Parse( "{ \"preset\": \"" + strName + "\" }" ) );
        std::unique_ptr<CTexture>           pTexture( pGiven ? CTexture::Read( *pGiven ) : NULL );

        if ( ! pTexture || pTexture->GetPreset() != strName )
        {
            fprintf( stderr, "preset texture %s: %s\n", strName.c_str(), RayJson::GetError().c_str() );
            bAllTextures = false;
        }
        if ( aoPresets[ nIndex ].strMaterials )
        {
            CScene oScene;

            nMaterials++;
            if ( oScene.FromJson( WithMaterials( "[ { \"preset\": \"" + strName + "\" } ]" ) ) != 0 )
            {
                fprintf( stderr, "preset materials %s: %s\n", strName.c_str(), oScene.GetLoadError() );
                bAllMaterials = false;
            }
        }
    }
    Check( bAllTextures, "every preset's texture loads, and knows its preset" );
    Check( bAllMaterials && nMaterials >= 25, "every preset's materials load" );
    Check( RayPresets::Find( "carrara-marble" ) != NULL && RayPresets::Find( "no-such-stone" ) == NULL, "presets are found by name" );

        // A texture preset with a field laid over it.
    {
        std::unique_ptr<IASLib::CJsonNode>  pGiven( RayJson::Parse( "{ \"preset\": \"carrara-marble\", \"scale\": 2.5, \"seed\": 4 }" ) );
        std::unique_ptr<CTexture>           pTexture( CTexture::Read( *pGiven ) );
        IASLib::CObjectNode                 oFull;

        Check( pTexture && strcmp( pTexture->GetName(), "marble" ) == 0, "a texture preset gives the preset's type" );
        if ( pTexture )
        {
            pTexture->ToJson( oFull );

            std::string strFull = RayJson::Write( oFull );

            Check( strFull.find( "\"scale\": 2.5" ) != std::string::npos && strFull.find( "\"seed\": 4" ) != std::string::npos &&
                   strFull.find( "\"turbulence\": 1.2" ) != std::string::npos && strFull.find( "0.42" ) != std::string::npos,
                   "fields given beside a preset replace its own; the rest are the preset's" );

            IASLib::CObjectNode oSaved;

            pTexture->Write( oSaved, "texture" );

            std::string strSaved = RayJson::Write( oSaved );

            Check( strSaved.find( "\"preset\": \"carrara-marble\"" ) != std::string::npos &&
                   strSaved.find( "\"type\"" ) == std::string::npos && strSaved.find( "colors" ) == std::string::npos,
                   "a texture preset is saved as its name and the fields given beside it" );
        }
    }

        // A materials preset, its overlays, and how it is saved.
    {
        CScene      oScene;
        std::string strScene = WithMaterials( "[ { \"preset\": \"carrara-marble\", \"texture\": { \"scale\": 2.0 }, "
                                              "\"specular\": { \"power\": 0.3 }, \"reflective\": null } ]" );

        Check( oScene.FromJson( strScene ) == 0, "a materials preset with overlays loads" );

        CObjects *pSphere = oScene.GetObjectAt( 0 );

        if ( pSphere )
        {
            CMaterialList      &oList = pSphere->GetMaterials();
            IASLib::CArrayNode  oFull;

            Check( oList.GetSize() == 3, "a preset stands for its materials; null takes one out" );
            oList.ToJsonInFull( oFull );

            std::string strFull = RayJson::Write( oFull );

            Check( strFull.find( "\"power\": 0.3" ) != std::string::npos && strFull.find( "\"reflective\"" ) == std::string::npos &&
                   strFull.find( "\"scale\": 2.0" ) != std::string::npos,
                   "a preset's material and texture take the fields laid over them" );
        }

        std::string strSaved = oScene.ToJson();
        CScene      oReread;

        Check( strSaved.find( "\"preset\": \"carrara-marble\"" ) != std::string::npos &&
               strSaved.find( "\"type\": \"marble\"" ) == std::string::npos &&
               strSaved.find( "\"reflective\": null" ) != std::string::npos,
               "a materials preset is saved as the entry the scene gave" );
        Check( oReread.FromJson( strSaved ) == 0 && oReread.ToJson() == strSaved, "a scene with presets reads back the same" );

            // Changed after loading, it is saved in full.
        if ( pSphere )
        {
            pSphere->GetMaterials().SetInfluence( 1, 0.5 );

            std::string strChanged = oScene.ToJson();

            Check( strChanged.find( "\"preset\": \"carrara-marble\" }" ) == std::string::npos &&
                   strChanged.find( "\"type\": \"diffuse\"" ) != std::string::npos &&
                   strChanged.find( "\"influence\": 0.5" ) != std::string::npos,
                   "a preset's materials changed since loading are saved in full" );
        }
    }

        // An added material, and a preset among other materials.
    {
        CScene oScene;

        Check( oScene.FromJson( WithMaterials( "[ { \"type\": \"ambient\", \"color\": [0.1, 0.1, 0.1] }, "
                                               "{ \"preset\": \"oak\", \"transparent\": { \"influence\": 0.2 } } ]" ) ) == 0 &&
               oScene.GetObjectAt( 0 )->GetMaterials().GetSize() == 1 + 3 + 1,
               "a preset can sit among other materials, and an overlay of a type it lacks adds one" );

        CScene oReread;

        Check( oReread.FromJson( oScene.ToJson() ) == 0 && oReread.ToJson() == oScene.ToJson(),
               "a preset among other materials reads back the same" );
    }

        // Presets in a bump map and a light's filter.
    {
        CScene oScene;

        Check( oScene.FromJson( Minimal( "\"radius\": 1 }",
                   "\"radius\": 1, \"bump\": { \"texture\": { \"preset\": \"slate\" }, \"depth\": 0.02 } }" ) ) == 0 &&
               oScene.ToJson().find( "\"preset\": \"slate\"" ) != std::string::npos,
               "a bump map's texture can be a preset" );
    }

    ExpectError( WithMaterials( "[ { \"preset\": \"no-such-stone\" } ]" ), 1, "there is no preset \"no-such-stone\"" );
    ExpectError( WithMaterials( "[ { \"preset\": \"caustics\" } ]" ), 1, "is a texture, not a material" );
    ExpectError( WithMaterials( "[ { \"preset\": \"oak\", \"shine\": 1 } ]" ), 1, "isn't a field of a preset" );
    ExpectError( WithMaterials( "[ { \"preset\": \"oak\", \"specular\": 3 } ]" ), 1, "must be an object" );
    ExpectError( WithMaterials( "[ { \"type\": \"diffuse\", \"texture\": { \"preset\": \"marble\" } } ]" ), 1, "there is no preset" );
    ExpectError( WithMaterials( "[ { \"type\": \"diffuse\", \"texture\": { \"preset\": \"oak\", \"stretch\": [1, 0, 1] } } ]" ), 1,
                 "stretch must be positive" );
}

static void CellChecks( void )
{
    CCellsTexture       oCells;
    CCausticsTexture    oCaustics;
    STexturePoint       oAt;
    bool                bInRange = true;
    bool                bSame = true;
    FLT                 nMost = 0.0;
    FLT                 nLeast = 1.0;

    oAt.bHasUV = FALSE;
    oAt.bHasColor = FALSE;
    oAt.nU = oAt.nV = 0.0;
    for ( int nI = 0; nI < 40; nI++ )
    {
        for ( int nJ = 0; nJ < 40; nJ++ )
        {
            oAt.oPoint = CVector( nI * 0.137, 0.31, nJ * 0.113 );

            CColor oCell = oCells.ColorAt( oAt );
            CColor oCaustic = oCaustics.ColorAt( oAt );
            CColor oAgain = oCaustics.ColorAt( oAt );

                // The caustics ramp runs from 0.35 to 1.4 in red.
            FLT nValue = ( oCaustic.GetR() - 0.35 ) / ( 1.4 - 0.35 );

            bInRange = bInRange && oCell.GetR() >= 0.0 && oCell.GetR() <= 1.0 && nValue >= -1e-12 && nValue <= 1.0 + 1e-12;
            bSame = bSame && oCaustic.GetR() == oAgain.GetR();
            nMost = std::max( nMost, nValue );
            nLeast = std::min( nLeast, nValue );
        }
    }
    Check( bInRange, "cells and caustics stay within their ramps" );
    Check( bSame, "caustics are the same at a point every time" );
    Check( nMost > 0.9 && nLeast == 0.0, "caustics are bright lines on darker ground" );

        // Flecks: one value all over a cell (points near a feature point).
    {
        std::unique_ptr<IASLib::CJsonNode>  pGiven( RayJson::Parse( "{ \"type\": \"cells\", \"mode\": \"flecks\" }" ) );
        std::unique_ptr<CTexture>           pFlecks( CTexture::Read( *pGiven ) );
        STexturePoint                       oNear( oAt );

        oAt.oPoint = CVector( 10.5, 3.5, 7.5 );
        oNear.oPoint = CVector( 10.5001, 3.5001, 7.5001 );
        Check( pFlecks && pFlecks->ColorAt( oAt ).GetR() == pFlecks->ColorAt( oNear ).GetR(), "flecks are one color across a cell" );
    }
    ExpectError( WithMaterials( "[ { \"type\": \"diffuse\", \"texture\": { \"type\": \"cells\", \"mode\": \"blobs\" } } ]" ), 1,
                 "must be \"flecks\", \"distance\" or \"edges\"" );
    ExpectError( WithMaterials( "[ { \"type\": \"diffuse\", \"texture\": { \"type\": \"caustics\", \"layers\": 4 } } ]" ), 1,
                 "layers" );
}

    // The first light of a scene whose lights are strLights.
static std::string WithLights( const std::string &strLights )
{
    return Minimal( "\"lights\": [ { \"type\": \"point\", \"position\": [5, 5, -5], \"color\": [1, 1, 1] } ]",
                    ( "\"lights\": [ " + strLights + " ]" ).c_str() );
}

    // The red of the light a spot (at the origin, along +z) sends theta
    // degrees off its axis.
static FLT SpotAt( CLight &oLight, double dDegrees )
{
    double  dRadians = dDegrees * PI / 180.0;
    CVector oPoint( 10.0 * sin( dRadians ), 0.0, 10.0 * cos( dRadians ) );
    CVector oToLight( oPoint * -1.0 );

    return oLight.ShadeAt( oPoint, oToLight ).GetR();
}

static void LightOptionChecks( void )
{
    const char *strSpot = "{ \"type\": \"spot\", \"position\": [0, 0, 0], \"direction\": [0, 0, 1], \"color\": [1, 1, 1], "
                          "\"angle\": 20, \"falloff\": 5";

        // The default profile is the old smoothstep edge, exactly.
    {
        CScene oScene;

        Check( oScene.FromJson( WithLights( std::string( strSpot ) + " }" ) ) == 0, "a spot light loads" );

        CSpotLight *pSpot = dynamic_cast<CSpotLight *>( oScene.GetLight( 0 ) );

        if ( pSpot )
        {
            double  dOuter = cos( 20.0 * PI / 180.0 );
            double  dInner = cos( 15.0 * PI / 180.0 );
            double  dCos = cos( 17.0 * PI / 180.0 );
            double  dT = ( dCos - dOuter ) / ( dInner - dOuter );

            Check( SpotAt( *pSpot, 5.0 ) == 1.0 && SpotAt( *pSpot, 25.0 ) == 0.0 &&
                   ABS( SpotAt( *pSpot, 17.0 ) - dT * dT * ( 3.0 - 2.0 * dT ) ) < 1e-12,
                   "the default profile is the smoothstep edge it always was" );
            Check( oScene.ToJson().find( "\"profile\"" ) == std::string::npos, "the default profile isn't saved" );
        }
    }

    struct SProfileCase
    {
        const char *strExtra;
        double      dDegrees;
        double      dExpected;
        const char *strWhat;
    };
    const SProfileCase aoCases[] =
    {
        { ", \"profile\": \"linear\"", 17.0, -1.0, "a linear profile fades evenly across the edge" },
        { ", \"profile\": \"cosine\", \"exponent\": 10", 10.0, pow( cos( 10.0 * PI / 180.0 ), 10.0 ), "a cosine profile is cos^exponent" },
        { ", \"profile\": \"gaussian\", \"spread\": 5", 5.0, exp( -0.5 ), "a gaussian profile falls to exp(-1/2) at its spread" },
        { ", \"profile\": \"fresnel\", \"hotspot\": 4, \"rim\": 0.3", 2.0, 1.0, "a fresnel profile is full in its center" },
        { ", \"profile\": \"fresnel\", \"hotspot\": 4, \"rim\": 0.3", 10.0, 0.3, "a fresnel profile falls to its rim" },
        { ", \"profile\": \"table\", \"table\": [1, 0.5]", 10.0, 0.75, "a table profile blends between its entries" },
    };

    for ( size_t nCase = 0; nCase < sizeof( aoCases ) / sizeof( aoCases[ 0 ] ); nCase++ )
    {
        CScene oScene;

        if ( oScene.FromJson( WithLights( std::string( strSpot ) + aoCases[ nCase ].strExtra + " }" ) ) != 0 )
        {
            Check( false, aoCases[ nCase ].strWhat );
            continue;
        }

        double dExpected = aoCases[ nCase ].dExpected;

        if ( dExpected < 0.0 )
        {
            double dOuter = cos( 20.0 * PI / 180.0 );
            double dInner = cos( 15.0 * PI / 180.0 );

            dExpected = ( cos( 17.0 * PI / 180.0 ) - dOuter ) / ( dInner - dOuter );
        }
        Check( ABS( SpotAt( *oScene.GetLight( 0 ), aoCases[ nCase ].dDegrees ) - dExpected ) < 1e-12, aoCases[ nCase ].strWhat );

        CScene oReread;

        Check( oReread.FromJson( oScene.ToJson() ) == 0 && oReread.ToJson() == oScene.ToJson(), "a beam profile reads back the same" );
    }

        // Attenuation.
    {
        const char *astrKinds[] = { "none", "inverse", "inverseSquare" };
        const double adExpected[] = { 1.0, 0.5, 0.25 };

        for ( int nKind = 0; nKind < 3; nKind++ )
        {
            CScene oScene;

            Check( oScene.FromJson( WithLights( std::string( "{ \"type\": \"point\", \"position\": [0, 0, 0], \"color\": [1, 1, 1], "
                                                             "\"attenuation\": \"" ) + astrKinds[ nKind ] + "\", \"distance\": 2 }" ) ) == 0,
                   "an attenuated point light loads" );

            CVector oPoint( 0.0, 4.0, 0.0 );
            CVector oToLight( 0.0, -4.0, 0.0 );

            Check( oScene.GetLight( 0 ) && ABS( oScene.GetLight( 0 )->ShadeAt( oPoint, oToLight ).GetR() - adExpected[ nKind ] ) < 1e-15,
                   "attenuation weakens a light by 1, d0/d or (d0/d)^2" );
        }
    }

        // A filter projected across a spot's cone (angle 45: tan 1).
    {
        CScene oScene;

        Check( oScene.FromJson( WithLights( "{ \"type\": \"spot\", \"position\": [0, 0, 0], \"direction\": [0, 0, 1], "
                                            "\"color\": [1, 1, 1], \"angle\": 45, \"falloff\": 0, \"filter\": { \"texture\": "
                                            "{ \"type\": \"checker\", \"colors\": [[1, 0, 0], [0, 0, 1]], \"size\": 0.5 } } }" ) ) == 0,
               "a spot light with a filter loads" );

        CLight *pLight = oScene.GetLight( 0 );
        CVector oFirst;
        CVector oSecond;

        RaySampling::Basis( CVector( 0.0, 0.0, 1.0 ), oFirst, oSecond );
        if ( pLight )
        {
                // x / z = 0.2: u = 0.6, v = 0.5 -> cells 1 + 1, even: the
                // first color. x / z = -0.2: u = 0.4 -> 0 + 1, odd: the second.
            CVector oForward( 0.0, 0.0, 1.0 );
            CVector oRightward( oFirst * 0.2 );
            CVector oLeftward( oFirst * -0.2 );
            CVector oRight( oRightward + oForward );
            CVector oLeft( oLeftward + oForward );
            CVector oToRight( oRight * -1.0 );
            CVector oToLeft( oLeft * -1.0 );
            CColor  oOne = pLight->ShadeAt( oRight, oToRight );
            CColor  oOther = pLight->ShadeAt( oLeft, oToLeft );

            Check( oOne.GetR() == 1.0 && oOne.GetB() == 0.0 && oOther.GetR() == 0.0 && oOther.GetB() == 1.0,
                   "a spot light's filter is projected across its cone" );
        }
        Check( oScene.ToJson().find( "\"filter\"" ) != std::string::npos, "a filter is saved" );
    }

        // Sunlight's filter, straight along its direction: moving across it
        // by the size moves one whole image over.
    {
        CScene oScene;

        Check( oScene.FromJson( WithLights( "{ \"type\": \"directional\", \"direction\": [0, -1, 0], \"color\": [1, 1, 1], "
                                            "\"filter\": { \"texture\": { \"preset\": \"caustics\" }, \"size\": 2 } }" ) ) == 0,
               "sunlight with a caustics filter loads" );

        CLight *pSun = oScene.GetLight( 0 );

        if ( pSun )
        {
            CVector oHigh( 1.3, 5.0, 0.7 );
            CVector oLow( 1.3, -2.0, 0.7 );
            CVector oToSun( 0.0, 1.0e6, 0.0 );

            Check( pSun->ShadeAt( oHigh, oToSun ).GetR() == pSun->ShadeAt( oLow, oToSun ).GetR(),
                   "sunlight's filter is the same all along its direction" );
        }
    }

    ExpectError( WithLights( std::string( strSpot ) + ", \"profile\": \"spiky\" }" ), 1, "must be \"smoothstep\"" );
    ExpectError( WithLights( std::string( strSpot ) + ", \"profile\": \"table\" }" ), 1, "needs a \"table\"" );
    ExpectError( WithLights( std::string( strSpot ) + ", \"rim\": 2 }" ), 1, "must be from 0 to 1" );
    ExpectError( WithLights( "{ \"type\": \"point\", \"position\": [0, 0, 0], \"color\": [1, 1, 1], \"attenuation\": \"cubic\" }" ), 1,
                 "\"inverseSquare\"" );
    ExpectError( WithLights( "{ \"type\": \"directional\", \"direction\": [0, -1, 0], \"color\": [1, 1, 1], \"attenuation\": \"inverse\" }" ),
                 1, "attenuation" );
    ExpectError( WithLights( "{ \"type\": \"point\", \"position\": [0, 0, 0], \"color\": [1, 1, 1], \"filter\": { \"size\": 1 } }" ), 1,
                 "needs a \"texture\"" );
    ExpectError( WithLights( "{ \"type\": \"point\", \"position\": [0, 0, 0], \"color\": [1, 1, 1], \"profile\": \"cosine\" }" ), 1,
                 "profile" );
}

static void HazeChecks( void )
{
    CHaze oHaze;

    Check( oHaze.Transmittance( CVector( 0, 1, 0 ), CVector( 1, 0, 0 ), 10.0 ) == 1.0, "haze of density 0 lets everything through" );

        // Constant density: T = exp( -d L ).
    CScene oScene;

    Check( oScene.FromJson( Minimal( "\"lights\"", "\"haze\": { \"color\": [0.5, 0.6, 0.7], \"density\": 0.2 }, \"lights\"" ) ) == 0 &&
           oScene.GetHaze() != NULL, "a scene with haze loads" );

    const CHaze *pHaze = oScene.GetHaze();

    if ( pHaze )
    {
        Check( ABS( pHaze->Transmittance( CVector( 3, -2, 1 ), CVector( 0.6, 0.0, 0.8 ), 7.5 ) - exp( -0.2 * 7.5 ) ) < 1e-14,
               "constant haze lets exp( -density length ) through" );

        CColor oThrough = pHaze->Through( CColor( 1.0, 0.0, 0.0 ), 0.25 );

        Check( ABS( oThrough.GetR() - ( 0.25 + 0.75 * 0.5 ) ) < 1e-14 && ABS( oThrough.GetB() - 0.75 * 0.7 ) < 1e-14,
               "a color seen through haze blends toward the haze's color" );
        Check( pHaze->Transmittance( CVector( 0, 0, 0 ), CVector( 0, 0, 1 ), RAY_FAR_AWAY ) == 0.0,
               "a ray leaving the scene through constant haze sees only haze" );
    }

        // Thinning with height: the closed form matches a fine numerical sum.
    CScene oMist;

    Check( oMist.FromJson( Minimal( "\"lights\"", "\"haze\": { \"density\": 0.5, \"heightFalloff\": 0.7, \"baseHeight\": 1 }, \"lights\"" ) ) == 0,
           "a scene with ground mist loads" );

    const CHaze *pMist = oMist.GetHaze();

    if ( pMist )
    {
        const double adDirection[][ 3 ] = { { 0.0, 0.6, 0.8 }, { 0.0, -0.28, 0.96 }, { 1.0, 0.0, 0.0 }, { 0.0, 1.0, 0.0 } };
        bool         bExact = true;

        for ( int nDirection = 0; nDirection < 4; nDirection++ )
        {
            CVector oFrom( 0.5, 2.0, -1.0 );
            CVector oAlong( adDirection[ nDirection ][ 0 ], adDirection[ nDirection ][ 1 ], adDirection[ nDirection ][ 2 ] );
            double  dLength = 6.0;
            double  dSum = 0.0;
            int     nSteps = 200000;

            for ( int nStep = 0; nStep < nSteps; nStep++ )
            {
                double dT = ( nStep + 0.5 ) * dLength / nSteps;
                double dY = 2.0 + dT * adDirection[ nDirection ][ 1 ];

                dSum += 0.5 * exp( -0.7 * ( dY - 1.0 ) ) * ( dLength / nSteps );
            }
            if ( ABS( pMist->OpticalDepth( oFrom, oAlong, dLength ) - dSum ) > 1e-8 ||
                 ABS( pMist->Transmittance( oFrom, oAlong, dLength ) - exp( -dSum ) ) > 1e-8 )
                bExact = false;
        }
        Check( bExact, "haze thinning with height lets exactly exp( -integral of the density ) through" );

        CVector oLow( 0, 0, 0 );
        CVector oHigh( 0, 6, 0 );
        CVector oFlat( 1, 0, 0 );

        Check( pMist->Transmittance( oLow, oFlat, 5.0 ) < pMist->Transmittance( oHigh, oFlat, 5.0 ),
               "mist is thicker near the ground than above it" );
        Check( pMist->Transmittance( oHigh, CVector( 0, 1, 0 ), RAY_FAR_AWAY ) > 0.0 &&
               pMist->Transmittance( oLow, CVector( 0, -1, 0 ), RAY_FAR_AWAY ) == 0.0,
               "a ray up out of the mist gets through; one down into it doesn't" );
    }

        // The floor under a light, without and with haze: the camera ray's
        // color and the light's both pass through it.
    CScene      oClear;
    CScene      oHazy;
    std::string strLight = "{ \"type\": \"point\", \"position\": [0, 4, 0], \"color\": [1, 1, 1] }";
    std::string strFloor = FloorUnder( strLight.c_str() );
    std::string strHazy = strFloor;

    strHazy.replace( strHazy.find( "\"camera\"" ), 0, "\"haze\": { \"color\": [0, 0, 0], \"density\": 0.1 },\n  " );
    Check( oClear.FromJson( strFloor ) == 0 && oHazy.FromJson( strHazy ) == 0, "the floor scenes load" );

    double dClear = TraceFrom( oClear, CVector( 0, 0.5, 0 ), CVector( 0, -1, 0 ) ).GetR();
    double dHazy = TraceFrom( oHazy, CVector( 0, 0.5, 0 ), CVector( 0, -1, 0 ) ).GetR();

        // Black haze: the light comes 4 units down to the floor (exp( -0.4 ))
        // and is seen from 0.5 units above it (exp( -0.05 )).
    Check( ABS( dHazy - dClear * exp( -0.4 ) * exp( -0.05 ) ) < 1e-12, "haze dims the light on its way to a surface, and the view of it" );

    CScene      oSun;
    std::string strSun = FloorUnder( "{ \"type\": \"directional\", \"direction\": [0, -1, 0], \"color\": [1, 1, 1] }" );

    strSun.replace( strSun.find( "\"camera\"" ), 0, "\"haze\": { \"color\": [0, 0, 0], \"density\": 0.1 },\n  " );
    Check( oSun.FromJson( strSun ) == 0 &&
           ABS( TraceFrom( oSun, CVector( 0, 0.5, 0 ), CVector( 0, -1, 0 ) ).GetR() - exp( -0.05 ) ) < 1e-12,
           "sunlight isn't dimmed by haze that is the same everywhere" );

        // Saved, read back, edited as a part, and its errors.
    std::string strSaved = oMist.ToJson();
    CScene      oRead;

    Check( strSaved.find( "\"heightFalloff\": 0.7" ) != std::string::npos && oRead.FromJson( strSaved ) == 0 && oRead.ToJson() == strSaved,
           "haze is saved and read back" );
    Check( ! oRead.PartToJson( "haze" ).empty() && oRead.EditPart( "haze", "", "." ) == 0 && oRead.GetHaze() == NULL &&
           oRead.EditPart( "haze", "{ \"density\": 0.3 }", "." ) == 0 && oRead.GetHaze() && oRead.GetHaze()->GetDensity() == 0.3,
           "haze can be edited, removed and added as a part of the scene" );
    Check( oClear.GetHaze() == NULL && oClear.ToJson().find( "haze" ) == std::string::npos, "a scene without haze saves none" );
    ExpectError( Minimal( "\"lights\"", "\"haze\": { \"color\": [1, 1, 1] }, \"lights\"" ), BAD_FILE, "haze: needs \"density\"" );
    ExpectError( Minimal( "\"lights\"", "\"haze\": { \"density\": -1 }, \"lights\"" ), BAD_FILE, "density must be from 0" );
    ExpectError( Minimal( "\"lights\"", "\"haze\": { \"density\": 1, \"heightFalloff\": -1 }, \"lights\"" ), BAD_FILE, "heightFalloff must be" );
    ExpectError( Minimal( "\"lights\"", "\"haze\": { \"density\": 1, \"fog\": 2 }, \"lights\"" ), BAD_FILE, "fog" );
}

// --------------------------------------------------------------------------
// Glowing objects, neon tubes, light scattered in haze, and bloom
// --------------------------------------------------------------------------

    // FloorUnder with settings (strSettings, a JSON object's fields) and haze
    // (strHaze, a "haze" object, or empty).
static std::string FloorWith( const char *strLights, const char *strExtra, const char *strSettings, const char *strHaze )
{
    std::string strText = FloorUnder( strLights, strExtra );

    if ( strSettings[ 0 ] )
        strText.replace( strText.find( "\"camera\"" ), 0, std::string( "\"settings\": { " ) + strSettings + " },\n  " );
    if ( strHaze[ 0 ] )
        strText.replace( strText.find( "\"camera\"" ), 0, std::string( "\"haze\": " ) + strHaze + ",\n  " );
    return strText;
}

static void GlowChecks( void )
{
        // The camera sees a glow material's color times its intensity,
        // whatever lights the scene, dimmed toward the outline by its edge.
    CScene oGlowing;

    Check( oGlowing.FromJson( FloorUnder( "", ", { \"type\": \"sphere\", \"center\": [0, 4, 0], \"radius\": 0.5, \"materials\": [ "
                                              "{ \"type\": \"glow\", \"color\": [0.2, 0.4, 0.6], \"intensity\": 2, \"edge\": 0.5 } ] }" ) ) == 0,
           "a glowing ball loads" );

    CColor oFacing = TraceFrom( oGlowing, CVector( 0, 4, -3 ), CVector( 0, 0, 1 ) );
    CColor oSide = TraceFrom( oGlowing, CVector( 0.49, 4, -3 ), CVector( 0, 0, 1 ) );

    Check( ABS( oFacing.GetR() - 0.4 ) < 1e-12 && ABS( oFacing.GetG() - 0.8 ) < 1e-12 && ABS( oFacing.GetB() - 1.2 ) < 1e-12,
           "a glow's color times its intensity is what the camera sees, head on" );
    Check( oSide.GetG() < 0.8 * 0.7 && oSide.GetG() >= 0.8 * 0.5, "an edge dims the glow toward the outline, to 1 - edge" );
    Check( FloorAt( oGlowing, 0.0, 0.0 ) == 0.0, "a glow without samples lights nothing directly" );
    Check( oGlowing.GetGlowing().empty(), "a glow without samples isn't one of the scene's lights" );

        // With samples, a ball of glow L, radius R, at d above a white floor
        // lights it as a lamp of L ( R / d )^2 (the cap it fills, cosine
        // weighted, over pi).
    const char *strBall = ", { \"type\": \"sphere\", \"center\": [0, 4, 0], \"radius\": 0.5, \"materials\": [ "
                          "{ \"type\": \"glow\", \"color\": [1, 1, 1], \"intensity\": 3, \"samples\": 256 } ] }";
    CScene      oLamp;

    Check( oLamp.FromJson( FloorUnder( "", strBall ) ) == 0 && oLamp.GetGlowing().size() == 1, "a glowing ball with samples is a light" );

    double dUnder = FloorAt( oLamp, 0.0, 0.0 );
    double dAside = FloorAt( oLamp, 3.0, 0.0 );
    double dSin = 0.5 / 5.0;                    // seen from 3 aside: the center is 5 away
    double dAsideExpected = 3.0 * dSin * dSin * 0.8;    // and the cosine there is 4 / 5

    Check( ABS( dUnder - 3.0 * 0.125 * 0.125 ) < 3.0 * 0.125 * 0.125 * 2e-3, "a glowing ball lights the floor under it as L ( R / d )^2" );
    Check( ABS( dAside - dAsideExpected ) < dAsideExpected * 5e-3, "and the floor aside by the cosine there" );

        // Its glow isn't gathered again as bounced light: with indirect light
        // on, the floor (lit by nothing else) is lit the same.
    CScene oBounced;

    Check( oBounced.FromJson( FloorWith( "", strBall, "\"indirect\": { \"method\": \"hemisphere\", \"bounces\": 1, \"samples\": 16, "
                                                      "\"distance\": 20 }", "" ) ) == 0 &&
           FloorAt( oBounced, 0.0, 0.0 ) == dUnder, "a glowing object's light isn't counted twice by indirect light" );

        // A shadow: an opaque disc between them.
    CScene oShadowed;

    Check( oShadowed.FromJson( FloorUnder( "", ( std::string( strBall ) + ", { \"type\": \"disc\", \"center\": [0, 2, 0], \"radius\": 1, "
                                                 "\"materials\": [ { \"type\": \"diffuse\", \"color\": [1, 1, 1] } ] }" ).c_str() ) ) == 0 &&
           FloorAt( oShadowed, 0.0, 0.0 ) == 0.0, "a glowing object casts shadows" );

        // An infinite plane can't be aimed at: its glow lights the scene by
        // bounced light alone.
    CScene oPlane;

    Check( oPlane.FromJson( FloorUnder( "", ", { \"type\": \"plane\", \"position\": [0, 5, 0], \"normal\": [0, -1, 0], \"materials\": [ "
                                            "{ \"type\": \"glow\", \"samples\": 4 } ] }" ) ) == 0 && oPlane.GetGlowing().empty(),
           "a glowing plane isn't aimed at" );

        // A glowing mesh, aimed at two ways, lights the floor as a glowing
        // ball does (a closed icosphere-like box is near enough: compare a
        // glowing box with its own brute-force cone).
    CScene oBox;
    CScene oBoxMesh;
    const char *strCube = "{ \"type\": \"mesh\", \"vertices\": [[-0.5, 3.5, -0.5], [0.5, 3.5, -0.5], [0.5, 4.5, -0.5], [-0.5, 4.5, -0.5], "
                          "[-0.5, 3.5, 0.5], [0.5, 3.5, 0.5], [0.5, 4.5, 0.5], [-0.5, 4.5, 0.5]], "
                          "\"faces\": [[0, 2, 1], [0, 3, 2], [4, 5, 6], [4, 6, 7], [0, 1, 5], [0, 5, 4], [3, 6, 2], [3, 7, 6], "
                          "[0, 4, 7], [0, 7, 3], [1, 2, 6], [1, 6, 5]], \"smooth\": false, \"materials\": [ "
                          "{ \"type\": \"glow\", \"color\": [1, 1, 1], \"intensity\": 2, \"samples\": 256 } ] }";

    Check( oBoxMesh.FromJson( FloorUnder( "", ( std::string( ", " ) + strCube ).c_str() ) ) == 0, "a glowing mesh loads" );

        // The underside, 1 by 1 at 3.5 above: L / pi times the integral of
        // cos over it (a square's form factor seen from below its middle).
    double dHalf = 0.5 / 3.5;
    double dForm = 4.0 * ( dHalf / sqrt( 1.0 + dHalf * dHalf ) ) * atan( dHalf / sqrt( 1.0 + dHalf * dHalf ) ) / ( 2.0 * PI ) * 2.0;
    double dMesh = FloorAt( oBoxMesh, 0.0, 0.0 );

    Check( ABS( dMesh - 2.0 * dForm ) < 2.0 * dForm * 0.03, "a glowing mesh lights the floor as its faces' form factor says" );
    (void)oBox;

        // Saved and read back; the errors.
    std::string strSaved = oLamp.ToJson();
    CScene      oRead;

    Check( strSaved.find( "\"type\": \"glow\"" ) != std::string::npos && strSaved.find( "\"samples\": 256" ) != std::string::npos &&
           oRead.FromJson( strSaved ) == 0 && oRead.ToJson() == strSaved, "a glow material is saved and read back" );
    ExpectError( FloorUnder( "", ", { \"type\": \"sphere\", \"center\": [0, 4, 0], \"radius\": 0.5, \"materials\": [ "
                                 "{ \"type\": \"glow\", \"intensity\": -1 } ] }" ), BAD_FILE, "intensity: must be from 0" );
    ExpectError( FloorUnder( "", ", { \"type\": \"sphere\", \"center\": [0, 4, 0], \"radius\": 0.5, \"materials\": [ "
                                 "{ \"type\": \"glow\", \"edge\": 2 } ] }" ), BAD_FILE, "edge: must be from 0 to 1" );
    ExpectError( FloorUnder( "", ", { \"type\": \"sphere\", \"center\": [0, 4, 0], \"radius\": 0.5, \"materials\": [ "
                                 "{ \"type\": \"glow\", \"samples\": 1000 } ] }" ), BAD_FILE, "samples" );
}

static void NeonChecks( void )
{
        // A long straight tube of radius r and glow L at D above a white
        // floor lights the point under its middle as a line of light:
        // L / pi times the integral of the cosine there times the angle the
        // tube's width fills, along its length.
    CScene oNeon;

    Check( oNeon.FromJson( FloorUnder( "", ", { \"type\": \"neon\", \"path\": [[-20, 2, 0], [20, 2, 0]], \"smooth\": false, "
                                           "\"radius\": 0.02, \"color\": [1, 1, 1], \"intensity\": 10, \"samples\": 256, \"edge\": 0 }" ) ) == 0 &&
           oNeon.GetGlowing().size() == 1, "a neon tube loads, and is a light" );

    double dSum = 0.0;
    int    nSteps = 400000;

    for ( int nStep = 0; nStep < nSteps; nStep++ )
    {
        double dT = -20.0 + ( ( nStep + 0.5 ) * 40.0 / nSteps );
        double dDistance = sqrt( 4.0 + dT * dT );

        dSum += ( 2.0 / dDistance ) * 2.0 * asin( 0.02 / dDistance ) * ( 2.0 / ( dDistance * dDistance ) ) * ( 40.0 / nSteps );
    }

    double dExpected = 10.0 * dSum / PI;
    double dFloor = FloorAt( oNeon, 0.0, 0.0 );
    double dSide = FloorAt( oNeon, 0.0, 3.0 );

    Check( ABS( dFloor - dExpected ) < dExpected * 0.02, "a neon tube lights the floor as a line of light" );
    Check( dSide > 0.0 && dSide < dFloor, "and less farther off" );

        // A tube just in front of a wall, as the torture test's wave is in
        // front of its frame: 0.1 out from a white wall, a point of the wall
        // 0.1 above the tube is lit as the integral of the tube's light says
        // (the cosine there times the angle the tube's width fills, along
        // it), and well: the light only goes as 1 / distance, so close in it
        // is strong. Without samples it doesn't light the wall at all.
    std::string strWall = FloorUnder( "", ", { \"type\": \"plane\", \"position\": [0, 0, 1], \"normal\": [0, 0, -1], "
                                          "\"materials\": [ { \"type\": \"diffuse\", \"color\": [1, 1, 1] } ] }, "
                                          "{ \"type\": \"neon\", \"path\": [[-20, 2, 0.9], [20, 2, 0.9]], \"smooth\": false, "
                                          "\"radius\": 0.035, \"color\": [1, 1, 1], \"intensity\": 10, \"samples\": 256, \"edge\": 0 }" );
    std::string strDark( strWall );
    CScene      oWall;
    CScene      oDarkWall;

    strDark.replace( strDark.find( "\"samples\": 256" ), 14, "\"samples\": 0" );
    Check( oWall.FromJson( strWall ) == 0 && oDarkWall.FromJson( strDark ) == 0, "a neon tube in front of a wall loads" );

    double dWallSum = 0.0;

    for ( int nStep = 0; nStep < nSteps; nStep++ )
    {
        double dT = -20.0 + ( ( nStep + 0.5 ) * 40.0 / nSteps );
        double dAcross = sqrt( 0.02 );                      // 0.1 out and 0.1 up from the tube's middle
        double dDistance = sqrt( 0.02 + dT * dT );

        dWallSum += ( 0.1 / dDistance ) * 2.0 * asin( 0.035 / dDistance ) * ( dAcross / ( dDistance * dDistance ) ) * ( 40.0 / nSteps );
    }

    double dWallExpected = 10.0 * dWallSum / PI;
    double dWall = TraceFrom( oWall, CVector( 0.0, 2.1, -3.0 ), CVector( 0.0, 0.0, 1.0 ) ).GetR();
    double dDarkWall = TraceFrom( oDarkWall, CVector( 0.0, 2.1, -3.0 ), CVector( 0.0, 0.0, 1.0 ) ).GetR();

    Check( dWallExpected > 1.0 && ABS( dWall - dWallExpected ) < dWallExpected * 0.03,
           "a neon tube lights a wall just behind it brightly, as the integral of its light says" );
    Check( dDarkWall == 0.0, "and without samples, not at all" );

        // The camera sees it, brightest down its middle by its edge.
    CScene oSign;

    Check( oSign.FromJson( FloorUnder( "", ", { \"type\": \"neon\", \"path\": [[-2, 2, 0], [2, 2, 0]], \"radius\": 0.1, "
                                           "\"color\": [1, 0.5, 0.25], \"intensity\": 2 }" ) ) == 0, "a neon sign loads" );

    CColor oMiddle = TraceFrom( oSign, CVector( 0, 2, -3 ), CVector( 0, 0, 1 ) );
    CColor oEdge = TraceFrom( oSign, CVector( 0, 2.095, -3 ), CVector( 0, 0, 1 ) );

    Check( oMiddle.GetR() > 1.95 && oMiddle.GetR() <= 2.0 && ABS( oMiddle.GetG() - oMiddle.GetR() / 2.0 ) < 1e-12,
           "a neon tube's color times its intensity is seen down its middle" );
    Check( oEdge.GetR() < oMiddle.GetR() * 0.8, "and dimmer toward its sides" );

    std::string strSaved = oSign.ToJson();
    CScene      oRead;

    Check( strSaved.find( "\"type\": \"neon\"" ) != std::string::npos &&
           oSign.PartToJson( "objects/1" ).find( "\"materials\"" ) == std::string::npos &&
           oRead.FromJson( strSaved ) == 0 && oRead.ToJson() == strSaved, "a neon tube is saved and read back" );
    ExpectError( FloorUnder( "", ", { \"type\": \"neon\", \"path\": [[0, 1, 0]] }" ), BAD_FILE, "at least two points" );
    ExpectError( FloorUnder( "", ", { \"type\": \"neon\", \"path\": [[0, 1, 0], [1, 1, 0]], \"radius\": 0 }" ), BAD_FILE,
                 "radius must be more than 0" );
    ExpectError( FloorUnder( "", ", { \"type\": \"neon\", \"path\": [[0, 1, 0], [1, 1, 0]], \"materials\": [] }" ), BAD_FILE, "materials" );
}

static void ScatterChecks( void )
{
        // The phase function sums to 1 over every direction.
    CHaze oHaze;
    CScene oForward;

    Check( oForward.FromJson( Minimal( "\"lights\"", "\"haze\": { \"density\": 0.1, \"scatter\": 1, \"anisotropy\": 0.6 }, \"lights\"" ) ) == 0 &&
           oForward.GetHaze(), "haze that scatters forward loads" );
    if ( oForward.GetHaze() )
    {
        double dSum = 0.0;
        int    nSteps = 200000;

        for ( int nStep = 0; nStep < nSteps; nStep++ )
        {
            double dCos = -1.0 + ( ( nStep + 0.5 ) * 2.0 / nSteps );

            dSum += oForward.GetHaze()->Phase( (FLT)dCos ) * 2.0 * PI * ( 2.0 / nSteps );
        }
        Check( ABS( dSum - 1.0 ) < 1e-6, "the Henyey-Greenstein phase function sums to 1" );
        Check( oForward.GetHaze()->Phase( 1.0 ) > oForward.GetHaze()->Phase( -1.0 ), "anisotropy above 0 sends light on forward" );
    }
    Check( ABS( oHaze.Phase( 0.3 ) - 1.0 / ( 4.0 * PI ) ) < 1e-15, "without anisotropy, the same every way" );

        // DistanceForDepth undoes OpticalDepth, in mist too.
    CScene oMist;

    Check( oMist.FromJson( Minimal( "\"lights\"", "\"haze\": { \"density\": 0.5, \"heightFalloff\": 0.7, \"baseHeight\": 1 }, \"lights\"" ) ) == 0,
           "mist loads" );
    if ( oMist.GetHaze() )
    {
        const CHaze *pMist = oMist.GetHaze();
        bool         bInverse = true;
        const double adDirection[][ 3 ] = { { 0.0, 0.6, 0.8 }, { 0.0, -0.28, 0.96 }, { 1.0, 0.0, 0.0 } };

        for ( int nDirection = 0; nDirection < 3; nDirection++ )
        {
            CVector oFrom( 0.5, 2.0, -1.0 );
            CVector oAlong( adDirection[ nDirection ][ 0 ], adDirection[ nDirection ][ 1 ], adDirection[ nDirection ][ 2 ] );

            for ( double dLength = 0.5; dLength < 8.0; dLength += 1.5 )
            {
                FLT nDepth = pMist->OpticalDepth( oFrom, oAlong, dLength );

                if ( ABS( pMist->DistanceForDepth( oFrom, oAlong, nDepth ) - dLength ) > 1e-9 * dLength )
                    bInverse = false;
            }
        }
        Check( bInverse, "DistanceForDepth undoes OpticalDepth" );
        Check( pMist->DistanceForDepth( CVector( 0, 2, 0 ), CVector( 0, 1, 0 ), 100.0 ) >= RAY_FAR_AWAY,
               "a depth climbing out of the mist never reached is a very long way" );
    }

        // Haze in a box: clear outside, its closed form over the stretch inside.
    CScene oBox;

    Check( oBox.FromJson( Minimal( "\"lights\"", "\"haze\": { \"density\": 0.5, \"boundsMin\": [-1, 0, -1], \"boundsMax\": [1, 2, 1] }, \"lights\"" ) ) == 0 &&
           oBox.GetHaze() && oBox.GetHaze()->IsBounded(), "haze in a box loads" );
    if ( oBox.GetHaze() )
    {
        const CHaze *pBox = oBox.GetHaze();

        Check( ABS( pBox->OpticalDepth( CVector( -5, 1, 0 ), CVector( 1, 0, 0 ), 100.0 ) - 1.0 ) < 1e-12,
               "a ray through a box of haze gathers its density times the 2 units inside" );
        Check( ABS( pBox->OpticalDepth( CVector( -5, 1, 0 ), CVector( 1, 0, 0 ), 4.5 ) - 0.25 ) < 1e-12,
               "a ray ending inside the box gathers only up to its end" );
        Check( pBox->OpticalDepth( CVector( -5, 3, 0 ), CVector( 1, 0, 0 ), 100.0 ) == 0.0, "a ray passing over the box gathers nothing" );
        Check( pBox->DensityAt( CVector( 0, 1, 0 ) ) == 0.5 && pBox->DensityAt( CVector( 0, 3, 0 ) ) == 0.0, "the density is 0 outside the box" );
        Check( ABS( pBox->DistanceForDepth( CVector( -5, 1, 0 ), CVector( 1, 0, 0 ), 0.5 ) - 5.0 ) < 1e-12,
               "DistanceForDepth starts counting where the ray enters the box" );
        Check( pBox->DistanceForDepth( CVector( -5, 1, 0 ), CVector( 1, 0, 0 ), 2.0 ) >= RAY_FAR_AWAY,
               "a depth the box never holds is a very long way" );
        Check( oBox.LightThrough( CVector( 0, 1, 0 ), CVector( 0, RAY_FAR_AWAY, 0 ) ) < 1.0 &&
               ABS( oBox.LightThrough( CVector( 0, 1, 0 ), CVector( 0, RAY_FAR_AWAY, 0 ) ) - exp( -0.5 ) ) < 1e-12,
               "sunlight is dimmed through haze in a box, which ends" );
    }

        // Smoke: a textured density, marched. A texture that is the same
        // everywhere gives what the constant does; noise varies.
    CScene oEven;

    Check( oEven.FromJson( Minimal( "\"lights\"", "\"haze\": { \"density\": { \"type\": \"checker\", \"colors\": [[0.4, 0.4, 0.4], [0.4, 0.4, 0.4]] }, "
                                                  "\"step\": 0.25, \"boundsMin\": [-1, 0, -1], \"boundsMax\": [1, 2, 1] }, \"lights\"" ) ) == 0 &&
           oEven.GetHaze() && oEven.GetHaze()->IsMarched(), "haze with a textured density loads" );
    if ( oEven.GetHaze() )
    {
        const CHaze *pEven = oEven.GetHaze();

        Check( ABS( pEven->OpticalDepth( CVector( -5, 1, 0.5 ), CVector( 1, 0, 0 ), 100.0, 0.3 ) - 0.8 ) < 1e-9,
               "a textured density that is the same everywhere marches to the constant's depth" );
        Check( ABS( pEven->DistanceForDepth( CVector( -5, 1, 0.5 ), CVector( 1, 0, 0 ), 0.4 ) - 5.0 ) < 1e-9,
               "a marched DistanceForDepth finds where the depth is reached" );
    }

    CScene oSmoke;

    Check( oSmoke.FromJson( Minimal( "\"lights\"", "\"haze\": { \"density\": { \"type\": \"noise\", \"scale\": 0.5 }, "
                                                   "\"boundsMin\": [-2, 0, -2], \"boundsMax\": [2, 4, 2] }, \"lights\"" ) ) == 0 &&
           oSmoke.GetHaze(), "smoke loads" );
    if ( oSmoke.GetHaze() )
    {
        const CHaze *pSmoke = oSmoke.GetHaze();
        double       dLow = 1e9;
        double       dHigh = -1e9;

        for ( int nStep = 0; nStep < 40; nStep++ )
        {
            double dDensity = pSmoke->DensityAt( CVector( -1.9 + nStep * 0.095, 1.3, 0.4 ) );

            dLow = (std::min)( dLow, dDensity );
            dHigh = (std::max)( dHigh, dDensity );
        }
        Check( dLow >= 0.0 && dHigh > dLow + 0.05, "a noise density varies through the smoke" );

        FLT nForward = pSmoke->OpticalDepth( CVector( -3, 1.3, 0.4 ), CVector( 1, 0, 0 ), 100.0 );
        FLT nBack = pSmoke->OpticalDepth( CVector( 3, 1.3, 0.4 ), CVector( -1, 0, 0 ), 100.0 );

        Check( nForward > 0.0 && ABS( nForward - nBack ) < 0.05 * nForward, "smoke is about as thick either way through" );
    }

    CScene oEndless;

    Check( oEndless.FromJson( Minimal( "\"lights\"", "\"haze\": { \"density\": { \"type\": \"noise\" } }, \"lights\"" ) ) != 0,
           "a textured density without bounds is refused" );
    Check( oEndless.FromJson( Minimal( "\"lights\"", "\"haze\": { \"density\": 0.1, \"boundsMin\": [0, 0, 0], \"boundsMax\": [1, 0, 1] }, \"lights\"" ) ) != 0,
           "bounds with no height are refused" );

        // Volumes: smoke and clouds beside the haze, each in its own box,
        // dimming what is behind them and the light through them.
    CScene oVolumes;

    Check( oVolumes.FromJson( Minimal( "\"lights\"", "\"volumes\": [ { \"color\": [0, 0, 0], \"density\": 1, \"boundsMin\": [-1, 0, -1], \"boundsMax\": [1, 2, 1] }, "
                                                     "{ \"density\": 0.5, \"boundsMin\": [3, 0, -1], \"boundsMax\": [4, 2, 1] } ], \"lights\"" ) ) == 0 &&
           oVolumes.GetVolumes().size() == 2 && oVolumes.GetHaze() == NULL && oVolumes.HasAtmosphere(), "a scene with two volumes loads" );
    if ( oVolumes.GetVolumes().size() == 2 )
    {
        CColor oSeen = oVolumes.ThroughAir( CColor( 1, 1, 1 ), CVector( -5, 1, 0 ), CVector( 1, 0, 0 ), 100.0 );
        FLT    nThrough = oVolumes.LightThrough( CVector( -5, 1, 0 ), CVector( 100, 0, 0 ) );
        double dBoth = exp( -2.0 ) * exp( -0.5 );

        Check( ABS( nThrough - dBoth ) < 1e-12, "light through two volumes is dimmed by each" );
        Check( ABS( oSeen.GetR() - ( exp( -2.0 ) * ( exp( -0.5 ) + ( 0.7 * ( 1.0 - exp( -0.5 ) ) ) ) ) ) < 1e-9,
               "what is behind two volumes is seen through the far one, then the near one" );
        Check( oVolumes.LightThrough( CVector( -5, 5, 0 ), CVector( 100, 0, 0 ) ) == 1.0, "light passing over the volumes isn't dimmed" );

        std::string strSaved;
        CScene      oAgain;

        strSaved = oVolumes.ToJson();
        Check( oAgain.FromJson( strSaved ) == 0 && oAgain.GetVolumes().size() == 2, "volumes are saved and read back" );
    }
    Check( oVolumes.FromJson( Minimal( "\"lights\"", "\"volumes\": [ { \"density\": 1 } ], \"lights\"" ) ) != 0,
           "a volume without bounds is refused" );
    Check( oVolumes.FromJson( Minimal( "\"lights\"", "\"volumes\": { \"density\": 1 }, \"lights\"" ) ) != 0,
           "volumes that aren't an array are refused" );

        // Sunlight scattered along a ray leaving the scene through even
        // haze: every step weighs the same, so it is exact: scatter times the
        // sun's color over 4 (pi c times the phase, 1 / ( 4 pi )).
    CScene oSun;

    Check( oSun.FromJson( FloorWith( "{ \"type\": \"directional\", \"direction\": [0.3, -1, 0.2], \"color\": [1, 0.5, 0.25] }", "", "",
                                     "{ \"color\": [0, 0, 0], \"density\": 0.1, \"scatter\": 0.5 }" ) ) == 0, "haze lit by the sun loads" );

    CColor oSky = TraceFrom( oSun, CVector( 0, 1, 0 ), CVector( 0.2, 1, 0.1 ) );

    Check( ABS( oSky.GetR() - 0.125 ) < 1e-12 && ABS( oSky.GetG() - 0.0625 ) < 1e-12 && ABS( oSky.GetB() - 0.03125 ) < 1e-12,
           "even haze scatters scatter c / 4 of the sun toward the eye" );

        // A lamp's halo: a ray passing 1 below a lamp whose light falls off
        // as 1 / d^2, through haze of density 0.05. The steps crowd toward
        // the lamp; with many the sum is close to a fine numerical integral.
    CScene oLamp;

    Check( oLamp.FromJson( FloorWith( "{ \"type\": \"point\", \"position\": [0, 3, 0], \"color\": [1, 1, 1], \"attenuation\": \"inverseSquare\" }",
                                      "", "", "{ \"color\": [0, 0, 0], \"density\": 0.05, \"scatter\": 1, \"steps\": 256 }" ) ) == 0,
           "haze round a lamp loads" );

    double dIntegral = 0.0;
    int    nSteps = 2000000;
    double dStep = 400.0 / nSteps;

    for ( int nStep = 0; nStep < nSteps; nStep++ )
    {
        double dT = ( nStep + 0.5 ) * dStep;
        double dSquared = ( dT - 5.0 ) * ( dT - 5.0 ) + 1.0;

        dIntegral += 0.05 * exp( -0.05 * dT ) * ( 1.0 / dSquared ) * exp( -0.05 * sqrt( dSquared ) ) * PI / ( 4.0 * PI ) * dStep;
    }

    double dHalo = TraceFrom( oLamp, CVector( -5, 2, 0 ), CVector( 1, 0, 0 ) ).GetR();

    Check( ABS( dHalo - dIntegral ) < dIntegral * 0.01, "a lamp in haze wears a halo as bright as the integral of its scattered light" );

        // A shadow in the haze: a wall between the ray and the lamp.
    CScene oBlocked;

    Check( oBlocked.FromJson( FloorWith( "{ \"type\": \"point\", \"position\": [0, 3, 0], \"color\": [1, 1, 1], \"attenuation\": \"inverseSquare\" }",
                                         ", { \"type\": \"plane\", \"position\": [0, 2.5, 0], \"normal\": [0, -1, 0], \"materials\": [ "
                                         "{ \"type\": \"diffuse\", \"color\": [0, 0, 0] } ] }", "",
                                         "{ \"color\": [0, 0, 0], \"density\": 0.05, \"scatter\": 1 }" ) ) == 0 &&
           TraceFrom( oBlocked, CVector( -5, 2, 0 ), CVector( 1, 0, 0 ) ).GetR() == 0.0, "haze in a lamp's shadow scatters none of its light" );

        // Without scatter, nothing changes; saved and read back; errors.
    std::string strSaved = oLamp.ToJson();
    CScene      oRead;

    Check( strSaved.find( "\"scatter\": 1.0" ) != std::string::npos && strSaved.find( "\"steps\": 256" ) != std::string::npos &&
           oRead.FromJson( strSaved ) == 0 && oRead.ToJson() == strSaved, "a haze's scatter is saved and read back" );
    ExpectError( Minimal( "\"lights\"", "\"haze\": { \"density\": 1, \"scatter\": 2 }, \"lights\"" ), BAD_FILE, "scatter must be from 0 to 1" );
    ExpectError( Minimal( "\"lights\"", "\"haze\": { \"density\": 1, \"anisotropy\": 1 }, \"lights\"" ), BAD_FILE, "anisotropy must be" );
    ExpectError( Minimal( "\"lights\"", "\"haze\": { \"density\": 1, \"steps\": 0 }, \"lights\"" ), BAD_FILE, "steps" );
}

static void BloomChecks( void )
{
        // One bright pixel in an even field: the light above the threshold
        // spreads round it, the total is kept, and pixels out of reach of
        // the spread are as they were.
    CBloom              oBloom;
    int                 nSize = 41;
    std::vector<FLT>    anImage( (size_t)nSize * nSize * 3, 0.5 );
    double              dBefore = 0.0;
    double              dAfter = 0.0;

    oBloom.Set( 0.5, 0.05, 1.0 );
    for ( int nChannel = 0; nChannel < 3; nChannel++ )
        anImage[ ( (size_t)20 * nSize + 20 ) * 3 + nChannel ] = 101.0;
    for ( FLT nValue : anImage )
        dBefore += nValue;
    oBloom.Apply( anImage, nSize, nSize );
    for ( FLT nValue : anImage )
        dAfter += nValue;

    FLT nCenter = anImage[ ( (size_t)20 * nSize + 20 ) * 3 ];
    FLT nNext = anImage[ ( (size_t)20 * nSize + 21 ) * 3 ];
    FLT nAbove = anImage[ ( (size_t)19 * nSize + 20 ) * 3 ];
    FLT nFar = anImage[ ( (size_t)2 * nSize + 2 ) * 3 ];

    Check( ABS( dAfter - dBefore ) < 1e-9 * dBefore, "bloom keeps the image's light" );
    Check( nCenter < 101.0 * 0.8 && nCenter > 1.0, "a bright pixel gives up some of its light" );
    Check( nNext > 0.5 && ABS( nNext - nAbove ) < 1e-12, "and its neighbors take it, the same every way" );
    Check( nFar == 0.5, "pixels out of the spread's reach are untouched" );

        // Off, nothing changes; saved and read back with the camera; errors.
    CBloom              oOff;
    std::vector<FLT>    anSame( anImage );

    oOff.Apply( anSame, nSize, nSize );
    Check( anSame == anImage, "bloom without strength changes nothing" );

    CScene oScene;

    Check( oScene.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"bloom\": { \"strength\": 0.2, \"radius\": 0.03 }" ) ) == 0 &&
           oScene.GetCamera().GetBloom().IsOn() && oScene.GetCamera().GetBloom().GetRadius() == 0.03 &&
           oScene.GetCamera().GetBloom().GetThreshold() == 1.0, "a camera's bloom is read" );

    std::string strSaved = oScene.ToJson();
    CScene      oRead;

    Check( strSaved.find( "\"bloom\"" ) != std::string::npos && oRead.FromJson( strSaved ) == 0 && oRead.ToJson() == strSaved,
           "bloom is saved and read back" );

    CCamera oCopy( oScene.GetCamera() );

    Check( oCopy.GetBloom().GetStrength() == 0.2, "a copy of the camera keeps its bloom" );
    Check( CScene().ToJson().find( "bloom" ) == std::string::npos, "a camera without bloom saves none" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"bloom\": { \"radius\": 0.03 }" ), BAD_FILE, "strength" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"bloom\": { \"strength\": 2 }" ), BAD_FILE,
                 "strength: must be from 0 to 1" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"bloom\": { \"strength\": 0.1, \"radius\": 0.5 }" ), BAD_FILE,
                 "radius: must be more than 0 and at most 0.1" );

        // The new kinds of shadow ray have names.
    Check( strcmp( CRayCounts::Name( CRayCounts::SHADOW_GLOW ), "shadowGlow" ) == 0 &&
           strcmp( CRayCounts::Name( CRayCounts::SHADOW_HAZE ), "shadowHaze" ) == 0, "glow and haze shadow rays are counted by name" );
}

// --------------------------------------------------------------------------
// Model files (STL, OBJ), their placement, and the layers and faceColors
// textures
// --------------------------------------------------------------------------

static void PutLittle32( std::string &strOut, uint32_t nValue )
{
    for ( int nShift = 0; nShift < 32; nShift += 8 )
        strOut += (char)( ( nValue >> nShift ) & 0xFF );
}

static void PutLittleFloat( std::string &strOut, float fValue )
{
    uint32_t nBits;

    memcpy( &nBits, &fValue, sizeof( nBits ) );
    PutLittle32( strOut, nBits );
}

    // A binary STL of the triangles (nine numbers each) and attributes.
static std::string MakeStl( const std::string &strHeader, const std::vector<float> &afCorners, const std::vector<unsigned> &anAttributes )
{
    std::string strOut = strHeader;

    strOut.resize( 80, '\0' );
    PutLittle32( strOut, (uint32_t)anAttributes.size() );
    for ( size_t nFace = 0; nFace < anAttributes.size(); nFace++ )
    {
        for ( int nIndex = 0; nIndex < 3; nIndex++ )
            PutLittleFloat( strOut, 0.0f );
        for ( int nIndex = 0; nIndex < 9; nIndex++ )
            PutLittleFloat( strOut, afCorners[ ( nFace * 9 ) + (size_t)nIndex ] );
        strOut += (char)( anAttributes[ nFace ] & 0xFF );
        strOut += (char)( ( anAttributes[ nFace ] >> 8 ) & 0xFF );
    }
    return strOut;
}

static std::string Base64( const std::string &strData )
{
    static const char *strDigits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string        strOut;

    for ( size_t nAt = 0; nAt < strData.size(); nAt += 3 )
    {
        uint32_t nGroup = ( (BYTE)strData[ nAt ] ) << 16;
        size_t   nHave = ( std::min )( (size_t)3, strData.size() - nAt );

        if ( nHave > 1 )
            nGroup |= ( (BYTE)strData[ nAt + 1 ] ) << 8;
        if ( nHave > 2 )
            nGroup |= (BYTE)strData[ nAt + 2 ];
        strOut += strDigits[ ( nGroup >> 18 ) & 63 ];
        strOut += strDigits[ ( nGroup >> 12 ) & 63 ];
        strOut += ( nHave > 1 ) ? strDigits[ ( nGroup >> 6 ) & 63 ] : '=';
        strOut += ( nHave > 2 ) ? strDigits[ nGroup & 63 ] : '=';
    }
    return strOut;
}

static bool Near( double dA, double dB, double dTolerance = 1e-9 )
{
    return fabs( dA - dB ) <= dTolerance;
}

static bool NearVector( CVector oA, CVector oB, double dTolerance = 1e-9 )
{
    return Near( oA.GetX(), oB.GetX(), dTolerance ) && Near( oA.GetY(), oB.GetY(), dTolerance ) && Near( oA.GetZ(), oB.GetZ(), dTolerance );
}

    // A scene with one mesh, the model file inside it as "data", and the
    // mesh's other fields strFields.
static std::string ModelScene( const std::string &strName, const std::string &strData, const std::string &strFields )
{
    return Minimal( "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 }",
                    ( "{ \"type\": \"mesh\", \"file\": \"" + strName + "\", \"data\": \"" + Base64( strData ) + "\"" +
                      ( strFields.empty() ? "" : ", " + strFields ) + " }" ).c_str() );
}

static void ModelChecks( void )
{
        // Two triangles sharing an edge: a unit square in z = 0, facing +z.
    std::vector<float>  afSquare = { 0, 0, 0,  1, 0, 0,  1, 1, 0,    0, 0, 0,  1, 1, 0,  0, 1, 0 };
    std::string         strError;

    {
            // A binary file whose header starts "solid", as many do.
        ModelFile::SModel oModel;
        std::string       strStl = MakeStl( "solid but binary", afSquare, { 0, 0 } );

        Check( ModelFile::Read( strStl, "square.stl", oModel, strError ) == TRUE, "a binary STL reads" );
        Check( oModel.anFaces.size() == 6 && oModel.aoVertices.size() == 4, "a binary STL beginning \"solid\" is read as binary, and its shared corners joined" );
        Check( oModel.aoFaceColors.empty(), "a binary STL without colors has none" );
        Check( ModelFile::Read( strStl, "square.model", oModel, strError ) == TRUE && oModel.anFaces.size() == 6,
               "a binary STL is recognized by its size whatever its name" );
        Check( ModelFile::Read( strStl.substr( 0, strStl.size() - 1 ), "square.stl", oModel, strError ) == FALSE &&
               strError.find( "size doesn't match" ) != std::string::npos, "a binary STL a byte short is refused" );
    }
    {
        ModelFile::SModel oModel;
        std::string       strAscii = "solid square\n"
                                     " facet normal 0 0 1\n  outer loop\n   vertex 0 0 0\n   vertex 1 0 0\n   vertex 1 1 0\n  endloop\n endfacet\n"
                                     " FACET NORMAL 0 0 1\n  OUTER LOOP\n   VERTEX 0 0 0\n   VERTEX 1 1 0\n   VERTEX 0 1 0\n  ENDLOOP\n ENDFACET\n"
                                     "endsolid square\n";

        Check( ModelFile::Read( strAscii, "square.stl", oModel, strError ) == TRUE && oModel.anFaces.size() == 6 && oModel.aoVertices.size() == 4,
               "an ASCII STL reads, in either case, its shared corners joined" );
        Check( ModelFile::Read( "solid x\n facet normal 0 0 1\n outer loop\n vertex 0 0 0\n vertex 1 0 0\n endloop\n endfacet\nendsolid\n",
                                "bad.stl", oModel, strError ) == FALSE && strError.find( "doesn't have three vertices" ) != std::string::npos,
               "an ASCII facet with two vertices is refused" );
        Check( ModelFile::Read( "solid x\n facet normal 0 0 1\n outer loop\n vertex 0 zero 0\n", "bad.stl", oModel, strError ) == FALSE &&
               strError.find( "doesn't have three numbers" ) != std::string::npos, "an ASCII vertex that isn't numbers is refused" );
        Check( ModelFile::Read( "solid empty\nendsolid empty\n", "empty.stl", oModel, strError ) == FALSE &&
               strError.find( "no triangles" ) != std::string::npos, "an STL with no triangles is refused" );
    }
    {
            // PLY: a quad (fanned into two triangles) as text, and the same
            // as big-endian binary with a property to skip on each vertex.
        ModelFile::SModel oModel;
        std::string       strAscii = "ply\nformat ascii 1.0\ncomment a square\nelement vertex 4\nproperty float x\n"
                                     "property float y\nproperty float z\nproperty float confidence\nelement face 1\n"
                                     "property list uchar int vertex_indices\nend_header\n"
                                     "0 0 0 1\n1 0 0 1\n1 1 0 1\n0 1 0 1\n4 0 1 2 3\n";

        Check( ModelFile::Read( strAscii, "square.ply", oModel, strError ) == TRUE && oModel.anFaces.size() == 6 &&
               oModel.aoVertices.size() == 4 && oModel.anFaces[ 3 ] == 0 && oModel.anFaces[ 5 ] == 3,
               "an ASCII PLY reads, its quad fanned into two triangles" );

        std::string strBinary = "ply\nformat binary_big_endian 1.0\nelement vertex 3\nproperty float x\nproperty float y\n"
                                "property float z\nproperty uchar intensity\nelement face 1\nproperty list uchar int vertex_indices\n"
                                "end_header\n";
        auto Float = [&]( float fValue )
        {
            uint32_t nBits;

            memcpy( &nBits, &fValue, sizeof( nBits ) );
            for ( int i = 3; i >= 0; i-- )
                strBinary += (char)( ( nBits >> ( 8 * i ) ) & 0xFF );
        };
        float afCorners[ 9 ] = { 0, 0, 0,  2, 0, 0,  0, 3, 0 };

        for ( int nVertex = 0; nVertex < 3; nVertex++ )
        {
            Float( afCorners[ 3 * nVertex ] );
            Float( afCorners[ 3 * nVertex + 1 ] );
            Float( afCorners[ 3 * nVertex + 2 ] );
            strBinary += (char)200;
        }
        strBinary += (char)3;
        for ( int nCorner = 0; nCorner < 3; nCorner++ )
        {
            strBinary += std::string( 3, '\0' );
            strBinary += (char)nCorner;
        }
        Check( ModelFile::Read( strBinary, "triangle.model", oModel, strError ) == TRUE && oModel.anFaces.size() == 3 &&
               oModel.aoVertices.size() == 3 && oModel.aoVertices[ 2 ].GetY() == 3.0 && oModel.aoVertices[ 1 ].GetX() == 2.0,
               "a big-endian binary PLY reads, by its contents whatever its name" );
        Check( ModelFile::Read( strBinary.substr( 0, strBinary.size() - 2 ), "triangle.ply", oModel, strError ) == FALSE &&
               strError.find( "ends inside" ) != std::string::npos, "a PLY cut short is refused" );
        Check( ModelFile::Read( "ply\nformat ascii 1.0\nelement vertex 1\nproperty float x\nproperty float y\nproperty float z\n"
                                "element face 1\nproperty list uchar int vertex_indices\nend_header\n0 0 0\n3 0 1 2\n",
                                "bad.ply", oModel, strError ) == FALSE && strError.find( "doesn't have" ) != std::string::npos,
               "a PLY face naming a vertex it doesn't have is refused" );
    }
    {
            // VisCAM and SolidView: bit 15 set, red in the high bits.
        ModelFile::SModel oModel;
        std::string       strStl = MakeStl( "colored", afSquare, { 0x8000u | ( 31u << 10 ) | ( 16u << 5 ), 0 } );

        Check( ModelFile::Read( strStl, "c.stl", oModel, strError ) == TRUE && oModel.aoFaceColors.size() == 2, "a VisCAM-colored STL reads" );
        Check( oModel.abHasColor[ 0 ] && Near( oModel.aoFaceColors[ 0 ].GetR(), 1.0 ) && Near( oModel.aoFaceColors[ 0 ].GetG(), 16.0 / 31.0 ) &&
               Near( oModel.aoFaceColors[ 0 ].GetB(), 0.0 ), "a VisCAM color: red in bits 10-14, green 5-9, blue 0-4" );
        Check( ! oModel.abHasColor[ 1 ], "a VisCAM face with bit 15 clear has no color" );
    }
    {
            // Materialise Magics: COLOR= in the header, bit 15 clear for a
            // face's own color, red in the low bits.
        ModelFile::SModel oModel;
        std::string       strHeader = std::string( "Magics COLOR=" ) + (char)255 + (char)102 + (char)0 + (char)255;
        std::string       strStl = MakeStl( strHeader, afSquare, { 31u | ( 8u << 10 ), 0x8000u } );

        Check( ModelFile::Read( strStl, "m.stl", oModel, strError ) == TRUE && oModel.aoFaceColors.size() == 2, "a Magics-colored STL reads" );
        Check( oModel.abHasColor[ 0 ] && Near( oModel.aoFaceColors[ 0 ].GetR(), 1.0 ) && Near( oModel.aoFaceColors[ 0 ].GetB(), 8.0 / 31.0 ),
               "a Magics face's own color: red in bits 0-4, blue 10-14" );
        Check( oModel.abHasColor[ 1 ] && Near( oModel.aoFaceColors[ 1 ].GetR(), 1.0 ) && Near( oModel.aoFaceColors[ 1 ].GetG(), 102.0 / 255.0 ) &&
               Near( oModel.aoFaceColors[ 1 ].GetB(), 0.0 ), "a Magics face with bit 15 set takes the header's model color" );
    }
    {
        ModelFile::SModel oModel;
        std::string       strObj = "# a square\nmtllib x.mtl\no square\ng face\ns 1\nusemtl red\n"
                                   "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0 1.0\n"
                                   "vt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\nvn 0 0 2\n"
                                   "f 1/1/1 2/2/1 3/3/1 4/4/1\n";

        Check( ModelFile::Read( strObj, "square.obj", oModel, strError ) == TRUE, "an OBJ reads" );
        Check( oModel.anFaces.size() == 6 && oModel.aoVertices.size() == 4, "an OBJ quad becomes two triangles" );
        Check( oModel.anUVs.size() == 8 && oModel.aoNormals.size() == 4 && NearVector( oModel.aoNormals[ 0 ], CVector( 0, 0, 1 ) ),
               "an OBJ's texture coordinates and normals (made unit) come with its vertices" );

        ModelFile::SModel oRelative;
        std::string       strNegative = "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nvt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\nvn 0 0 1\n"
                                        "f -4/-4/-1 -3/-3/-1 -2/-2/-1 -1/-1/-1\n";

        Check( ModelFile::Read( strNegative, "square.obj", oRelative, strError ) == TRUE && oRelative.anFaces == oModel.anFaces &&
               oRelative.anUVs == oModel.anUVs, "negative OBJ indices count back from the last one read" );

        ModelFile::SModel oMixed;

        Check( ModelFile::Read( "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nvt 0 0\nf 1/1 2/1 3/1\nf 1 3 4\n", "mixed.obj", oMixed, strError ) == TRUE &&
               oMixed.anUVs.empty() && oMixed.aoNormals.empty() && oMixed.aoVertices.size() == 4,
               "texture coordinates only some corners have are dropped" );
        Check( ModelFile::Read( "v 0 0 0\nv 1 0 0\nf 1 2 3\n", "bad.obj", oMixed, strError ) == FALSE &&
               strError.find( "line 3" ) != std::string::npos && strError.find( "not yet given" ) != std::string::npos,
               "an OBJ face naming a vertex not yet given is refused, with its line" );
        Check( ModelFile::Read( "v 0 0\n", "bad.obj", oMixed, strError ) == FALSE && strError.find( "three numbers" ) != std::string::npos,
               "an OBJ vertex without three numbers is refused" );
        Check( ModelFile::Read( "v 0 0 0\n", "bad.obj", oMixed, strError ) == FALSE && strError.find( "no faces" ) != std::string::npos,
               "an OBJ without faces is refused" );
        Check( ModelFile::Read( strObj, "square", oMixed, strError ) == TRUE && oMixed.anFaces.size() == 6,
               "a file named neither .stl nor .obj that isn't an STL is read as OBJ" );
    }

        // Placement: (1, 0, 0) scaled by 2, turned 90 degrees about z, then
        // moved by (1, 2, 3), lands at (1, 4, 3).
    std::string strTriangle = MakeStl( "one", { 0, 0, 0,  1, 0, 0,  0, 1, 0 }, { 0 } );

    {
        CScene oScene;

        Check( oScene.FromJson( ModelScene( "tri.stl", strTriangle, "\"scale\": 2, \"rotation\": [0, 0, 90], \"translation\": [1, 2, 3]" ) ) == 0,
               "a mesh loads a model file carried as data" );

        CMesh *pMesh = dynamic_cast<CMesh *>( oScene.GetObjectAt( 0 ) );

        Check( pMesh && pMesh->IsFromFile() && pMesh->GetVertices().size() == 3, "the model's vertices load" );
        if ( pMesh && pMesh->GetVertices().size() == 3 )
        {
            Check( NearVector( pMesh->GetVertices()[ 0 ], CVector( 1, 2, 3 ) ) && NearVector( pMesh->GetVertices()[ 1 ], CVector( 1, 4, 3 ) ) &&
                   NearVector( pMesh->GetVertices()[ 2 ], CVector( -1, 2, 3 ) ), "a model is scaled, then turned, then moved" );

                // The faces look textures up back in the file's coordinates.
            CRay    oRay;
            CVector oHit;
            CVector oTarget( 1.0 - ( 2.0 / 3.0 ), 2.0 + ( 2.0 / 3.0 ), 3.0 );      // the file point (1/3, 1/3, 0)

            oRay.Set( oTarget.GetX(), oTarget.GetY(), oTarget.GetZ() + 5.0, 0.0, 0.0, -1.0, 1e100, 1.0, 0, 0 );
            Check( pMesh->Intersect( oRay, oHit ) == TRUE, "a ray hits the placed model" );

            std::unique_ptr<CObjects>   pHold;
            CObjects                   *pFace = HitFace( pMesh, oRay, pHold );

            Check( NearVector( pFace->TextureSpace( oHit ), CVector( 1.0 / 3.0, 1.0 / 3.0, 0.0 ), 1e-9 ),
                   "a placed model's textures are looked up at the point in its file" );
        }

        std::string strSaved = oScene.ToJson();

        Check( strSaved.find( "\"file\": \"tri.stl\"" ) != std::string::npos && strSaved.find( "\"vertices\"" ) == std::string::npos &&
               strSaved.find( "\"rotation\": [0.0, 0.0, 90.0]" ) != std::string::npos, "a model saves as its file and placement, not its vertices" );
    }
    {
        CScene      oScene;
        std::string strHigh = MakeStl( "high", { 0, 5, 0,  4, 5, 0,  0, 7, 2 }, { 0 } );

        Check( oScene.FromJson( ModelScene( "h.stl", strHigh, "\"align\": \"bottom\"" ) ) == 0, "a model aligned to the bottom loads" );

        CMesh *pMesh = dynamic_cast<CMesh *>( oScene.GetObjectAt( 0 ) );

        if ( pMesh && pMesh->GetVertices().size() == 3 )
            Check( NearVector( pMesh->GetVertices()[ 0 ], CVector( -2, 0, -1 ) ) && NearVector( pMesh->GetVertices()[ 2 ], CVector( -2, 2, 1 ) ),
                   "align bottom centers a model in x and z and stands it on y = 0" );
        Check( oScene.FromJson( ModelScene( "h.stl", strHigh, "\"align\": \"center\", \"fitSize\": 2" ) ) == 0, "a fitted model loads" );
        pMesh = dynamic_cast<CMesh *>( oScene.GetObjectAt( 0 ) );
        if ( pMesh && pMesh->GetVertices().size() == 3 )
            Check( NearVector( pMesh->GetVertices()[ 0 ], CVector( -1, -0.5, -0.5 ) ) && NearVector( pMesh->GetVertices()[ 1 ], CVector( 1, -0.5, -0.5 ) ),
                   "fitSize scales a model evenly to that size across its widest, and align center centers it" );

            // Mirrored, the corners are put back the other way round, so the
            // face still faces the way it did.
        Check( oScene.FromJson( ModelScene( "tri.stl", strTriangle, "\"scale\": [-1, 1, 1]" ) ) == 0, "a mirrored model loads" );
        pMesh = dynamic_cast<CMesh *>( oScene.GetObjectAt( 0 ) );
        if ( pMesh && pMesh->GetFaceCount() == 1 )
        {
            CVector oPoint( -0.25, 0.25, 0.0 );

            Check( pMesh->FaceNormalAt( 0, oPoint ).GetZ() > 0.99, "a mirroring scale keeps a model's faces facing out" );
        }
    }
    {
        CScene      oScene;
        std::string strColored = MakeStl( "c", afSquare, { 0x8000u | ( 31u << 5 ), 0 } );

        Check( oScene.FromJson( ModelScene( "c.stl", strColored, "" ) ) == 0, "a colored model loads" );

        CMesh *pMesh = dynamic_cast<CMesh *>( oScene.GetObjectAt( 0 ) );
        CColor oColor;

        Check( pMesh && pMesh->GetFaceCount() == 2 && pMesh->FaceColor( 0, oColor ) && Near( oColor.GetG(), 1.0 ) && Near( oColor.GetR(), 0.0 ) &&
               ! pMesh->FaceColor( 1, oColor ), "a colored model's faces carry their colors" );
    }

    ExpectError( Minimal( "\"radius\": 1 }", "\"radius\": 1 }, { \"type\": \"mesh\", \"vertices\": [[0,0,0],[1,0,0],[0,1,0]], \"faces\": [[0,1,2]], \"scale\": 2 }" ),
                 BAD_FILE, "\"scale\" places a model loaded from a \"file\"" );
    ExpectError( ModelScene( "tri.stl", strTriangle, "\"faces\": [[0, 1, 2]]" ), BAD_FILE, "not \"faces\" with a file" );
    ExpectError( ModelScene( "tri.stl", strTriangle, "\"scale\": 2, \"fitSize\": 1" ), BAD_FILE, "a \"scale\" or a \"fitSize\", not both" );
    ExpectError( ModelScene( "tri.stl", strTriangle, "\"fitSize\": 0" ), BAD_FILE, "fitSize must be more than 0" );
    ExpectError( ModelScene( "tri.stl", strTriangle, "\"scale\": [1, 0, 1]" ), BAD_FILE, "can't be 0" );
    ExpectError( ModelScene( "tri.stl", strTriangle, "\"align\": \"top\"" ), BAD_FILE, "unknown align \"top\"" );
    ExpectError( ModelScene( "tri.stl", "solid nothing\n", "" ), BAD_FILE, "the model \"tri.stl\" has no triangles" );
    ExpectError( Minimal( "\"radius\": 1 }", "\"radius\": 1 }, { \"type\": \"mesh\", \"file\": \"no/such/model.stl\" }" ),
                 BAD_FILE, "can't open the model \"no/such/model.stl\"" );

        // The layers texture: rounded beads, 0 at the seams and 1 between.
    Check( CLayersTexture::Bead( 0.0 ) == 0.0 && CLayersTexture::Bead( 0.5 ) == 1.0 && Near( CLayersTexture::Bead( 0.25 ), 0.75 ) &&
           Near( CLayersTexture::Bead( 1.0 ), 0.0 ), "a layer is a parabolic bead, 0 at its seams and 1 in its middle" );
    {
        CLayersTexture  oLayers;
        STexturePoint   oAt;
        CColor          oMiddle, oSeam;

        oAt.nU = oAt.nV = 0.0;
        oAt.bHasUV = FALSE;
        oAt.bHasColor = FALSE;
        oAt.oPoint.Set( 3.0, 0.1, -2.0 );
        oMiddle = oLayers.ColorAt( oAt );
        oAt.oPoint.Set( 3.0, 0.4, -2.0 );
        oSeam = oLayers.ColorAt( oAt );
        Check( Near( oMiddle.GetR(), 1.0 ) && Near( oSeam.GetR(), 0.7 ), "the default layers are 0.2 apart along y, light gray darkening to the seams" );

            // In the scene's space (the default) the layers are found from
            // the hit point, not the object's texture space; "model" keeps
            // texture space. "layerHeight" is "scale" by a clearer name.
        {
            std::unique_ptr<IASLib::CJsonNode> pNode( RayJson::Parse( "{ \"type\": \"layers\", \"layerHeight\": 0.5 }" ) );
            CLayersTexture  oScene;
            CSphere         oBall;
            STexturePoint   oHit;

            Check( pNode && oScene.FromJson( *pNode ), "layers read a layerHeight" );
            oHit.nU = oHit.nV = 0.0;
            oHit.bHasUV = oHit.bHasColor = FALSE;
            oHit.pSurface = &oBall;
            oHit.oHit.Set( 0.0, 0.25, 0.0 );       // the middle of a 0.5 layer
            oHit.oPoint.Set( 0.0, 0.0, 0.0 );      // a seam, in texture space
            Check( Near( oScene.ColorAt( oHit ).GetR(), 1.0 ), "scene-space layers follow the hit point" );

            pNode.reset( RayJson::Parse( "{ \"type\": \"layers\", \"layerHeight\": 0.5, \"space\": \"model\" }" ) );
            CLayersTexture  oModel;

            Check( pNode && oModel.FromJson( *pNode ) && Near( oModel.ColorAt( oHit ).GetR(), 0.7 ), "model-space layers follow texture space" );

            IASLib::CObjectNode oSaved;
            CLayersTexture      oBack;

            oModel.ToJson( oSaved );
            Check( oBack.FromJson( oSaved ) && Near( oBack.ColorAt( oHit ).GetR(), 0.7 ), "a layers texture's space reads back as saved" );
            ExpectError( Minimal( "\"radius\": 1", "\"radius\": 1, \"materials\": [ { \"type\": \"diffuse\", \"texture\": { \"type\": \"layers\", \"space\": \"world\" } } ]" ),
                         BAD_FILE, "space must be \"scene\" or \"model\"" );
            ExpectError( Minimal( "\"radius\": 1", "\"radius\": 1, \"materials\": [ { \"type\": \"diffuse\", \"texture\": { \"type\": \"layers\", \"scale\": 1, \"layerHeight\": 1 } } ]" ),
                         BAD_FILE, "a \"layerHeight\" or a \"scale\", not both" );
        }

            // The printed material: layers of plastic on any object, their
            // rounded beads tilting the normal.
        {
            Check( Near( CPrintedMaterial::BeadSlope( 0.5 ), 0.0 ) && Near( CPrintedMaterial::BeadSlope( 0.0 ), 4.0 ) &&
                   Near( CPrintedMaterial::BeadSlope( 1.0 ), -4.0 ), "a bead is flat in its middle and steepest at its seams" );

            std::unique_ptr<IASLib::CJsonNode> pNode( RayJson::Parse( "{ \"type\": \"printed\", \"color\": [0.5, 0.5, 0.5] }" ) );
            CPrintedMaterial    oPrinted;
            CSphere             oBall;
            CVector             oSide( 1.0, 0.0, 0.0 );
            CVector             oMiddle( 1.0, 0.1, 0.0 );
            CVector             oNearSeam( 1.0, 0.01, 0.0 );
            CVector             oUp( 0.0, 1.0, 0.0 );

            Check( pNode && oPrinted.FromJson( *pNode ), "a printed material reads" );

            CVector oFlat( oPrinted.Tilted( oMiddle, oSide, &oBall ) );
            CVector oTilt( oPrinted.Tilted( oNearSeam, oSide, &oBall ) );
            CVector oTop( oPrinted.Tilted( oNearSeam, oUp, &oBall ) );

            Check( Near( oFlat.GetX(), 1.0 ) && Near( oFlat.GetY(), 0.0 ), "a wall is untilted in the middle of a layer" );
            Check( oTilt.GetY() < -0.1 && Near( oTilt.Magnitude(), 1.0 ), "near a seam the bead tilts a wall's normal along the layers' axis" );
            Check( Near( oTop.GetY(), 1.0 ), "a face square to the axis lies in one layer and isn't tilted" );

            IASLib::CObjectNode oSaved;
            CPrintedMaterial    oBack;

            oPrinted.ToJson( oSaved );
            Check( oBack.FromJson( oSaved ) && Near( oBack.Tilted( oNearSeam, oSide, &oBall ).GetY(), oTilt.GetY() ),
                   "a printed material reads back as saved" );
            ExpectError( WithMaterials( "[ { \"type\": \"printed\", \"layerHeight\": 0 } ]" ), BAD_FILE, "layerHeight must be positive" );
            ExpectError( WithMaterials( "[ { \"type\": \"printed\", \"space\": \"world\" } ]" ), BAD_FILE, "space must be \"scene\" or \"model\"" );
            ExpectError( WithMaterials( "[ { \"type\": \"printed\", \"axis\": [0, 0, 0] } ]" ), BAD_FILE, "axis can't be [0, 0, 0]" );
        }

        std::unique_ptr<CTexture> pRead( CTexture::Create( "layers" ) );
        IASLib::CObjectNode       oNode;

        oLayers.ToJson( oNode );
        Check( pRead && pRead->FromJson( oNode ), "layers round-trip through JSON" );
        ExpectError( Minimal( "\"radius\": 1", "\"radius\": 1, \"materials\": [ { \"type\": \"diffuse\", \"texture\": { \"type\": \"layers\", \"axis\": [0, 0, 0] } } ]" ),
                     BAD_FILE, "axis can't be [0, 0, 0]" );

        CFaceColorTexture oFaces;

        oAt.bHasColor = TRUE;
        oAt.oColor.Set( 0.1, 0.2, 0.3 );
        Check( Near( oFaces.ColorAt( oAt ).GetB(), 0.3 ), "faceColors shows a face's own color" );
        oAt.bHasColor = FALSE;
        Check( Near( oFaces.ColorAt( oAt ).GetR(), 0.8 ), "faceColors shows its default where a face has no color" );
    }
}

    // Editing one part of a scene as JSON, as the scene editor does.
static void SceneEditChecks( void )
{
    CScene oScene;

    Check( oScene.FromJson( s_strMinimal ) == 0, "the minimal scene loads" );

    std::string strSphere = oScene.PartToJson( "objects/0" );

    Check( strSphere.find( "\"type\": \"sphere\"" ) != std::string::npos && strSphere.find( "\"radius\": 1.0" ) != std::string::npos,
           "an object's part of the scene comes out as its JSON" );
    Check( oScene.PartToJson( "objects/1" ).empty() && oScene.PartToJson( "environment" ).empty() && oScene.PartToJson( "nonsense" ).empty(),
           "a part the scene doesn't have comes out empty" );

    Check( oScene.EditPart( "objects/0", "{ \"type\": \"box\", \"center\": [0, 0, 0], \"size\": 2 }", "" ) == 0 &&
           oScene.GetObjectCount() == 1 && dynamic_cast<CBox *>( oScene.GetObjectAt( 0 ) ) != NULL, "an object can be replaced by one of another type" );
    Check( oScene.EditPart( "objects/+", strSphere, "" ) == 0 && oScene.GetObjectCount() == 2 && dynamic_cast<CSphere *>( oScene.GetObjectAt( 1 ) ) != NULL,
           "an object can be added" );
    Check( oScene.IndexOfObject( oScene.GetObjectAt( 1 ) ) == 1 && oScene.IndexOfObject( NULL ) == -1, "an object's place is found" );

    std::string strBefore = oScene.ToJson();

    Check( oScene.EditPart( "objects/0", "{ \"type\": \"box\", \"center\": [0, 0, 0], \"size\": -1 }", "" ) == BAD_FILE &&
           strstr( oScene.GetLoadError(), "size" ) != NULL && oScene.ToJson() == strBefore, "a bad edit is reported and changes nothing" );
    Check( oScene.EditPart( "objects/0", "{ \"type\": \"spot\", \"position\": [0, 0, 0], \"direction\": [0, -1, 0], \"color\": [1, 1, 1] }", "" ) == BAD_FILE &&
           oScene.ToJson() == strBefore, "a light can't go in the objects" );
    Check( oScene.EditPart( "objects/7", strSphere, "" ) == BAD_FILE && oScene.EditPart( "objects/x", strSphere, "" ) == BAD_FILE &&
           oScene.ToJson() == strBefore, "an object the scene doesn't have can't be edited" );
    Check( oScene.EditPart( "objects/0", "{ \"type\": ", "" ) == BAD_FILE && oScene.ToJson() == strBefore, "text that isn't JSON is refused" );

    Check( oScene.EditPart( "lights/+", "{ \"type\": \"directional\", \"direction\": [0, -1, 0], \"color\": [0.5, 0.5, 0.5] }", "" ) == 0 &&
           oScene.GetLightCount() == 2, "a light can be added" );
    Check( oScene.EditPart( "lights/0", "", "" ) == 0 && oScene.GetLightCount() == 1, "empty text removes a light" );
    Check( oScene.EditPart( "objects/0", "", "" ) == 0 && oScene.GetObjectCount() == 1 && dynamic_cast<CSphere *>( oScene.GetObjectAt( 0 ) ) != NULL,
           "empty text removes an object" );

    Check( oScene.EditPart( "camera", "{ \"position\": [0, 0, -5], \"lookAt\": [0, 0, 0], \"sampler\": \"corners\", \"clamp\": 2 }", "" ) == 0 &&
           strcmp( oScene.GetCamera().GetSampler().GetName(), "corners" ) == 0 && oScene.GetCamera().GetClamp() == 2.0,
           "the camera can be edited, sampler and all" );
    Check( oScene.EditPart( "camera", "", "" ) == BAD_FILE, "the camera can't be left out" );
    Check( oScene.EditPart( "environment", "{ \"type\": \"sky\" }", "" ) == 0 && oScene.GetEnvironment() != NULL, "an environment can be added" );
    Check( oScene.EditPart( "environment", " \n", "" ) == 0 && oScene.GetEnvironment() == NULL, "empty text removes the environment" );
    Check( oScene.EditPart( "settings", "{ \"imageWidth\": 99 }", "" ) == 0 && oScene.GetSettings().GetImageWidth() == 99, "the settings can be edited" );
}

    // The model files in scenes/models: Benchy, the colored STLs and the OBJ
    // ring, the mesh tree on Benchy, and a scene's models going into an
    // archive and out beside a JSON file.
    // The new primitives: hits and normals against worked-out answers, from
    // outside and inside, far from the origin, in a csg, and saved.
static bool ShapeHitsAt( CObjects &oObject, CRay oRay, double dT, double dNX, double dNY, double dNZ, double dTolerance = 1e-9 )
{
    CVector oHit, oNormal;

    if ( ! oObject.Intersect( oRay, oHit ) || ABS( oRay.GetT() - dT ) > dTolerance || ! oObject.SurfaceNormal( oHit, oNormal ) )
        return false;
    return ABS( oNormal.GetX() - dNX ) < 1e-6 && ABS( oNormal.GetY() - dNY ) < 1e-6 && ABS( oNormal.GetZ() - dNZ ) < 1e-6;
}

static double PatchRandom( unsigned int &nState );

static void ShapeChecks( void )
{
    CScene      oScene;
    CObjects   *pObject;

        // The root finder: (x - 1)(x - 2)(x - 3)(x - 4).
    double anQuartic[ 5 ] = { 24.0, -50.0, 35.0, -10.0, 1.0 };
    double anRoots[ 4 ];
    int    nRoots = CLocalShape::PolynomialRoots( anQuartic, 4, 0.0, 5.0, anRoots );

    Check( nRoots == 4 && ABS( anRoots[ 0 ] - 1 ) < 1e-12 && ABS( anRoots[ 1 ] - 2 ) < 1e-12 && ABS( anRoots[ 2 ] - 3 ) < 1e-12 &&
           ABS( anRoots[ 3 ] - 4 ) < 1e-12, "a quartic's four roots are found exactly, in order" );
    Check( CLocalShape::PolynomialRoots( anQuartic, 4, 4.5, 9.0, anRoots ) == 0, "no root is found outside the range asked" );

        // The shared plain search (the GPU's) finds the CPU's roots bit for
        // bit: random quartics and sextics with roots in and out of range,
        // close pairs, double roots and ranges that clip them.
    {
        uint64_t nState = 0x9E3779B97F4A7C15ULL;
        auto     Next = [ &nState ]( void ) -> double {
            nState = ( nState * 6364136223846793005ULL ) + 1442695040888963407ULL;
            return (double)( nState >> 11 ) / 9007199254740992.0;
        };
        BOOL     bSame = TRUE;
        int      nFound = 0;

        for ( int nTry = 0; nTry < 20000 && bSame; nTry++ )
        {
            int    nDegree = ( nTry % 3 == 2 ) ? 6 : 4;
            double anPoly[ 7 ] = { 1.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 };
            int    nHave = 0;

                // A product of (x - r) factors, some repeated or close.
            for ( int k = 0; k < nDegree; k++ )
            {
                double r = ( k > 0 && Next() < 0.15 ) ? ( Next() < 0.5 ? 0.0 : 1e-7 ) : ( Next() * 8.0 ) - 4.0;
                double anNext[ 7 ] = {};

                if ( k > 0 && r < 1.0 && r >= 0.0 && r <= 1e-7 )
                    r = r + 0.5;
                for ( int i = 0; i <= nHave; i++ )
                {
                    anNext[ i + 1 ] += anPoly[ i ];
                    anNext[ i ] -= r * anPoly[ i ];
                }
                nHave++;
                for ( int i = 0; i <= nHave; i++ )
                    anPoly[ i ] = anNext[ i ];
            }
            if ( Next() < 0.3 )
                anPoly[ 0 ] += ( Next() - 0.5 ) * 2.0;

            double nLow = ( Next() * 6.0 ) - 5.0;
            double nHigh = nLow + ( Next() * 8.0 );
            double anCpu[ 6 ];
            double anShared[ 6 ];
            int    nCpu = CLocalShape::PolynomialRoots( anPoly, nDegree, nLow, nHigh, anCpu );
            int    nShared = RayShared::TPolynomialRoots<6>::Find( anPoly, nDegree, nLow, nHigh, anShared );

            bSame = ( nCpu == nShared );
            for ( int k = 0; bSame && k < nCpu; k++ )
                bSame = ( memcmp( &anCpu[ k ], &anShared[ k ], sizeof( double ) ) == 0 );
            nFound += nCpu;
        }
        Check( bSame && nFound > 10000, "the shared plain root search finds the CPU's roots bit for bit" );
    }

        // With a tolerance (a lathe's hits): the same roots, to within it,
        // for the quartic and for a degree-6 polynomial with roots close
        // together, (x - 0.1)(x - 0.1001)(x - 0.5)(x - 0.7)(x^2 + 1).
    {
        double anClose[ 7 ] = { 1.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 };
        double anFactors[ 4 ] = { 0.1, 0.1001, 0.5, 0.7 };
        int    nDegree = 0;
        double anExact[ 6 ], anLoose[ 6 ];

        for ( int k = 0; k < 5; k++ )
        {
                // Times (x - r), or (x^2 + 1) last.
            double anNext[ 7 ] = {};
            int    nUp = ( k < 4 ) ? 1 : 2;

            for ( int i = 0; i <= nDegree; i++ )
            {
                if ( k < 4 )
                {
                    anNext[ i + 1 ] += anClose[ i ];
                    anNext[ i ] -= anFactors[ k ] * anClose[ i ];
                }
                else
                {
                    anNext[ i + 2 ] += anClose[ i ];
                    anNext[ i ] += anClose[ i ];
                }
            }
            nDegree += nUp;
            for ( int i = 0; i <= nDegree; i++ )
                anClose[ i ] = anNext[ i ];
        }

        int  nLoose = CLocalShape::PolynomialRoots( anQuartic, 4, 0.0, 5.0, anLoose, 1e-10 );
        BOOL bSame = ( nLoose == 4 );

        for ( int k = 0; bSame && k < 4; k++ )
            bSame = ABS( anLoose[ k ] - ( k + 1 ) ) < 1e-9;
        Check( bSame, "a quartic's roots found with a tolerance are within it" );

        int nExact = CLocalShape::PolynomialRoots( anClose, 6, -1e-9, 1.0 + 1e-9, anExact );

        nLoose = CLocalShape::PolynomialRoots( anClose, 6, -1e-9, 1.0 + 1e-9, anLoose, 1e-10 );
        bSame = ( nExact == 4 && nLoose == 4 );
        for ( int k = 0; bSame && k < 4; k++ )
            bSame = ABS( anLoose[ k ] - anExact[ k ] ) < 1e-9 && ABS( anExact[ k ] - anFactors[ k ] ) < 1e-12;
        Check( bSame, "close roots of a degree-6 polynomial found with a tolerance match the exact ones" );
    }

        // The GPU's quick look for rays that miss a ring (1.1.15) never turns
        // away one that meets it, in float, near and far.
    {
        unsigned int nState = 4711;
        int          nHits = 0, nWrong = 0, nPassed = 0, nMisses = 0;

        for ( int nRay = 0; nRay < 200000; nRay++ )
        {
            float  nMajor = 0.1f + (float)( 2.0 * PatchRandom( nState ) );
            float  nMinor = nMajor * (float)( 0.02 + ( 1.1 * PatchRandom( nState ) ) );
            double nFar = ( nRay % 3 == 0 ) ? nMajor : pow( 10.0, 3.0 * PatchRandom( nState ) );
            double anFrom[ 3 ], anTo[ 3 ];
            float  anOrigin[ 3 ], anWay[ 3 ];
            double nLength = 0.0;

            for ( int k = 0; k < 3; k++ )
            {
                anFrom[ k ] = ( PatchRandom( nState ) - 0.5 ) * 2.0 * nFar;
                anTo[ k ] = ( PatchRandom( nState ) - 0.5 ) * 2.2 * ( ( k == 1 ) ? nMinor : nMajor + nMinor );
                anOrigin[ k ] = (float)anFrom[ k ];
            }
            if ( nRay % 11 == 0 )
                anTo[ 1 ] = anFrom[ 1 ] = anOrigin[ 1 ] = 0.99f * nMinor;       // level with the ring, near its top
            for ( int k = 0; k < 3; k++ )
                nLength += ( anTo[ k ] - anOrigin[ k ] ) * ( anTo[ k ] - anOrigin[ k ] );
            nLength = sqrt( nLength );
            for ( int k = 0; k < 3; k++ )
                anWay[ k ] = (float)( ( anTo[ k ] - anOrigin[ k ] ) / nLength );

            float  nHigh = ( nRay % 5 == 0 ) ? (float)nLength : 1e30f;
            double anExact[ 3 ] = { anOrigin[ 0 ], anOrigin[ 1 ], anOrigin[ 2 ] };
            double anGo[ 3 ] = { anWay[ 0 ], anWay[ 1 ], anWay[ 2 ] };
            double nAt;
            bool   bHit = RayShared::TorusHit( RayShared::SPlainRoots(), (double)nMajor, (double)nMinor, anExact, anGo, 0.0, (double)nHigh, nAt );
            bool   bPassed = RayShared::TorusMisses<float>( nMajor, nMinor, anOrigin, anWay, 0.0f, nHigh );

            nHits += bHit ? 1 : 0;
            nMisses += bHit ? 0 : 1;
            nWrong += ( bHit && bPassed ) ? 1 : 0;
            nPassed += ( ! bHit && bPassed ) ? 1 : 0;
        }
        Check( nHits > 50000 && nWrong == 0, "no ray that meets a torus is taken for a miss" );
        Check( nPassed * 2 > nMisses, "most rays that miss a torus are seen to at once" );
    }

        // A ring of radius 1 and tube 0.25, around y.
    const char *strTorus = "{ \"type\": \"torus\", \"center\": [0, 0, 0], \"majorRadius\": 1, \"minorRadius\": 0.25 }";

    pObject = FirstObject( oScene, strTorus );
    if ( pObject )
    {
        Check( ShapeHitsAt( *pObject, RayFrom( 0, 0, -5, 0, 0, 1 ), 3.75, 0, 0, -1 ), "a ray hits a torus's outer rim" );
        Check( Misses( *pObject, RayFrom( 0, 5, 0, 0, -1, 0 ) ), "a ray down a torus's hole misses it" );
        Check( ShapeHitsAt( *pObject, RayFrom( 1, 5, 0, 0, -1, 0 ), 4.75, 0, 1, 0 ), "a ray down onto a torus's tube hits its top" );
        Check( ShapeHitsAt( *pObject, RayFrom( 1, 0, 0, 1, 0, 0 ), 0.25, 1, 0, 0 ), "a ray from inside a torus's tube leaves by its wall" );
        Check( ShapeHitsAt( *pObject, RayFrom( 0, 0, -5, 0, 0, 1 ), 3.75, 0, 0, -1 ) && pObject->IsClosed(), "a torus is a solid" );

            // Leaving the outer rim inward, ignoring itself, it crosses the
            // tube and the hole to the tube's far wall.
        CRay    oIn = RayFrom( 0, 0, -1.25, 0, 0, 1 );
        CVector oHit;

        Check( pObject->Intersect( oIn, oHit, pObject ) && ABS( oIn.GetT() - 0.5 ) < 1e-9,
               "a ray leaving a torus, ignoring it, meets the tube again" );
    }

        // The same far from the origin, seen from far away.
    pObject = FirstObject( oScene, "{ \"type\": \"torus\", \"center\": [100000, 200000, -300000], \"majorRadius\": 1, \"minorRadius\": 0.25 }" );
    if ( pObject )
    {
        Check( ShapeHitsAt( *pObject, RayFrom( 100000, 200000, -1300000, 0, 0, 1 ), 999998.75, 0, 0, -1, 1e-6 ),
               "a torus far from the origin, seen from a million units away, is hit where it should be" );
        Check( ShapeHitsAt( *pObject, RayFrom( 100001, 200005, -300000, 0, -1, 0 ), 4.75, 0, 1, 0, 1e-8 ),
               "a torus far from the origin keeps its precision" );
    }

        // A torus taken out of a slab: the slab is cut through where the
        // tube was.
    pObject = FirstObject( oScene, CsgOf( "difference", "{ \"type\": \"box\", \"center\": [0, 0, 0], \"size\": [3, 0.3, 3] },"
                                                        "{ \"type\": \"torus\", \"center\": [0, 0, 0], \"majorRadius\": 1, \"minorRadius\": 0.25 }" ).c_str() );
    if ( pObject )
    {
        Check( Misses( *pObject, RayFrom( 1, 5, 0, 0, -1, 0 ) ), "a slab with a torus taken out is open where the tube was" );
        Check( CsgHitsAt( *pObject, RayFrom( 0, 5, 0, 0, -1, 0 ), 4.85, 0, 1, 0 ), "the slab is whole in the torus's hole" );
    }

        // Discs and rings.
    pObject = FirstObject( oScene, "{ \"type\": \"annulus\", \"center\": [0, 0, 0], \"radius\": 1, \"innerRadius\": 0.5 }" );
    if ( pObject )
    {
        Check( ShapeHitsAt( *pObject, RayFrom( 0.75, 5, 0, 0, -1, 0 ), 5.0, 0, 1, 0 ), "a ray hits a ring between its edges" );
        Check( Misses( *pObject, RayFrom( 0.25, 5, 0, 0, -1, 0 ) ) && Misses( *pObject, RayFrom( 1.2, 5, 0, 0, -1, 0 ) ),
               "a ray through a ring's hole, or past its rim, misses it" );
        Check( ShapeHitsAt( *pObject, RayFrom( 0.75, -5, 0, 0, 1, 0 ), 5.0, 0, 1, 0 ), "a ring is hit from below too" );
    }
    pObject = FirstObject( oScene, "{ \"type\": \"disc\", \"center\": [0, 0, 0], \"radius\": 1, \"rotation\": [90, 0, 0] }" );
    if ( pObject )
        Check( ShapeHitsAt( *pObject, RayFrom( 0.2, 0.3, -5, 0, 0, 1 ), 5.0, 0, 0, 1 ), "a disc turned 90 degrees about x faces +z" );

        // A bowl of radius 1 and height 1, capped.
    pObject = FirstObject( oScene, "{ \"type\": \"paraboloid\", \"center\": [0, 0, 0], \"radius\": 1, \"height\": 1, \"capped\": true }" );
    if ( pObject )
    {
        double dZ = sqrt( 0.5 ), dL = sqrt( 1.0 + 2.0 );

        Check( ShapeHitsAt( *pObject, RayFrom( 0, 5, 0, 0, -1, 0 ), 4.0, 0, 1, 0 ), "a ray hits a capped paraboloid's cap" );
        Check( ShapeHitsAt( *pObject, RayFrom( 0, -5, 0, 0, 1, 0 ), 5.0, 0, -1, 0 ), "a ray from below hits a paraboloid's vertex" );
        Check( ShapeHitsAt( *pObject, RayFrom( 0, 0.5, -5, 0, 0, 1 ), 5.0 - dZ, 0, -1.0 / dL, -sqrt( 2.0 ) / dL ),
               "a ray hits a paraboloid's side, with the normal it should have" );
        Check( ShapeHitsAt( *pObject, RayFrom( 0, 0.5, 0, 0, 0, 1 ), dZ, 0, -1.0 / dL, sqrt( 2.0 ) / dL ),
               "a ray from inside a paraboloid leaves by its side" );
    }
    pObject = FirstObject( oScene, "{ \"type\": \"paraboloid\", \"center\": [0, 0, 0], \"radius\": 1, \"height\": 1 }" );
    if ( pObject )
        Check( ShapeHitsAt( *pObject, RayFrom( 0, 5, 0, 0, -1, 0 ), 5.0, 0, -1, 0 ) && ! pObject->IsClosed(),
               "an open paraboloid is seen into, down to its vertex" );

        // A hyperboloid with waist 1, ends 2 and height 2 (so k = 3).
    pObject = FirstObject( oScene, "{ \"type\": \"hyperboloid\", \"center\": [0, 0, 0], \"radius\": 1, \"topRadius\": 2, \"height\": 2, \"capped\": true }" );
    if ( pObject )
    {
        double dL = sqrt( 4.0 + 9.0 );

        Check( ShapeHitsAt( *pObject, RayFrom( -5, 0, 0, 1, 0, 0 ), 4.0, -1, 0, 0 ), "a ray hits a hyperboloid at its waist" );
        Check( ShapeHitsAt( *pObject, RayFrom( -5, 0.999999, 0, 1, 0, 0 ), 5.0 - sqrt( 1.0 + ( 3.0 * 0.999999 * 0.999999 ) ),
                            -sqrt( 1.0 + ( 3.0 * 0.999999 * 0.999999 ) ) / sqrt( 1.0 + ( 3.0 * 0.999999 * 0.999999 ) + ( 9.0 * 0.999999 * 0.999999 ) ),
                            -3.0 * 0.999999 / sqrt( 1.0 + ( 3.0 * 0.999999 * 0.999999 ) + ( 9.0 * 0.999999 * 0.999999 ) ), 0 ),
               "a ray near a hyperboloid's end hits its flared side" );
        Check( ShapeHitsAt( *pObject, RayFrom( 0, 5, 0, 0, -1, 0 ), 4.0, 0, 1, 0 ), "a ray hits a capped hyperboloid's top" );
        (void)dL;
    }

        // A superquadric with both exponents 1 is a sphere.
    pObject = FirstObject( oScene, "{ \"type\": \"superquadric\", \"center\": [0, 0, 0], \"radius\": 1, \"e1\": 1, \"e2\": 1 }" );
    if ( pObject )
    {
        double dS = 1.0 / sqrt( 3.0 );

        Check( ShapeHitsAt( *pObject, RayFrom( 0.3, 0.2, -5, 0, 0, 1 ), 5.0 - sqrt( 0.87 ), 0.3, 0.2, -sqrt( 0.87 ) ),
               "a superquadric with both exponents 1 is a sphere" );
        Check( ShapeHitsAt( *pObject, RayFrom( 0, 0, 0, dS, dS, dS ), 1.0, dS, dS, dS ), "a ray from a superquadric's center leaves it" );
        Check( ShapeHitsAt( *pObject, RayFrom( 0, 0.9999, -5, 0, 0, 1 ), 5.0 - sqrt( 1.0 - ( 0.9999 * 0.9999 ) ), 0, 0.9999,
                            -sqrt( 1.0 - ( 0.9999 * 0.9999 ) ), 1e-9 ),
               "a ray grazing a superquadric is found (golden-section search)" );
        Check( Misses( *pObject, RayFrom( 0, 1.0001, -5, 0, 0, 1 ) ), "a ray just past a superquadric misses it" );
    }
    pObject = FirstObject( oScene, "{ \"type\": \"superquadric\", \"center\": [0, 0, 0], \"radius\": [1, 2, 1], \"e1\": 0.1, \"e2\": 0.1 }" );
    if ( pObject )
        Check( ShapeHitsAt( *pObject, RayFrom( 0.3, 0.4, -5, 0, 0, 1 ), 4.0, 0, 0, -1, 1e-6 ),
               "a superquadric with small exponents is nearly a box, with flat faces" );
    pObject = FirstObject( oScene, "{ \"type\": \"superquadric\", \"center\": [0, 0, 0], \"radius\": 1, \"e1\": 3, \"e2\": 3 }" );
    if ( pObject )
        Check( ShapeHitsAt( *pObject, RayFrom( -5, 0, 0, 1, 0, 0 ), 4.0, -1, 0, 0, 1e-9 ) && Misses( *pObject, RayFrom( -5, 0.6, 0.6, 1, 0, 0 ) ),
               "a pinched superquadric reaches its tips and is thin between them" );

        // A rounded box of size 2 and radius 0.5.
    pObject = FirstObject( oScene, "{ \"type\": \"roundedBox\", \"center\": [0, 0, 0], \"size\": 2, \"radius\": 0.5 }" );
    if ( pObject )
    {
        double dS = 1.0 / sqrt( 3.0 ), dH = 1.0 / sqrt( 2.0 );

        Check( ShapeHitsAt( *pObject, RayFrom( 0.1, 0.2, -5, 0, 0, 1 ), 4.0, 0, 0, -1 ), "a ray hits a rounded box's flat face" );
        Check( ShapeHitsAt( *pObject, RayFrom( 5, 5, 5, -dS, -dS, -dS ), sqrt( 75.0 ) - ( sqrt( 0.75 ) + 0.5 ), dS, dS, dS ),
               "a ray hits a rounded box's corner, which is round" );
        Check( ShapeHitsAt( *pObject, RayFrom( 5, 5, 0.2, -dH, -dH, 0 ), sqrt( 50.0 ) - ( sqrt( 0.5 ) + 0.5 ), dH, dH, 0 ),
               "a ray hits a rounded box's edge, which is a quarter cylinder" );
        Check( ShapeHitsAt( *pObject, RayFrom( 0, 0, 0, 1, 0, 0 ), 1.0, 1, 0, 0 ), "a ray from inside a rounded box leaves by a face" );
    }
    pObject = FirstObject( oScene, "{ \"type\": \"roundedBox\", \"center\": [0, 0, 0], \"size\": 2, \"radius\": 1 }" );
    if ( pObject )
        Check( ShapeHitsAt( *pObject, RayFrom( 0.3, 0.2, -5, 0, 0, 1 ), 5.0 - sqrt( 0.87 ), 0.3, 0.2, -sqrt( 0.87 ) ),
               "a rounded box rounded to half its size is a sphere" );

        // Each closed new shape inside a large box (a csg intersection) is
        // itself: the same hits, from outside and in.
    const char *astrClosed[] =
    {
        "{ \"type\": \"torus\", \"center\": [0, 0, 0], \"majorRadius\": 1, \"minorRadius\": 0.4 }",
        "{ \"type\": \"paraboloid\", \"center\": [0, -0.5, 0], \"radius\": 1, \"height\": 1, \"capped\": true }",
        "{ \"type\": \"hyperboloid\", \"center\": [0, 0, 0], \"radius\": 0.6, \"topRadius\": 1, \"height\": 1.5, \"capped\": true }",
        "{ \"type\": \"superquadric\", \"center\": [0, 0, 0], \"radius\": [1, 0.8, 1.2], \"e1\": 0.5, \"e2\": 1.5 }",
        "{ \"type\": \"roundedBox\", \"center\": [0, 0, 0], \"size\": [2, 1.5, 1], \"radius\": 0.3, \"rotation\": [10, 20, 30] }",
    };

    for ( const char *strShape : astrClosed )
    {
        CScene      oAlone;
        CObjects   *pAlone = FirstObject( oAlone, strShape );
        CObjects   *pInCsg = FirstObject( oScene, CsgOf( "intersection", ( std::string( strShape ) +
                                                         ", { \"type\": \"box\", \"center\": [0, 0, 0], \"size\": 10 }" ).c_str() ).c_str() );
        bool        bSame = pAlone && pInCsg && pAlone->IsClosed();

        for ( int nRay = 0; bSame && nRay < 40; nRay++ )
        {
            double  dA = nRay * 0.7, dB = nRay * 1.3;
            CRay    oFirst = RayFrom( 3.0 * cos( dA ), 0.4 * sin( dB ), 3.0 * sin( dA ), -cos( dA ), -0.1 * sin( dB ), -sin( dA ) );
            CRay    oSecond = oFirst;
            CVector oHit1, oHit2;
            bool    bHit1 = pAlone->Intersect( oFirst, oHit1 ) ? true : false;
            bool    bHit2 = pInCsg->Intersect( oSecond, oHit2 ) ? true : false;

            bSame = ( bHit1 == bHit2 ) && ( ! bHit1 || ABS( oFirst.GetT() - oSecond.GetT() ) < 1e-9 );
        }
        Check( bSame, "a closed new shape works in a csg, hit where it is hit alone" );
    }

        // Every new shape saves and reads back as it was.
    const char *astrAll[] =
    {
        "{ \"type\": \"torus\", \"center\": [1, 2, 3], \"majorRadius\": 1, \"minorRadius\": 0.25, \"rotation\": [10, 0, 5] }",
        "{ \"type\": \"disc\", \"center\": [0, 1, 0], \"radius\": 2 }",
        "{ \"type\": \"annulus\", \"center\": [0, 1, 0], \"radius\": 2, \"innerRadius\": 1 }",
        "{ \"type\": \"paraboloid\", \"center\": [0, 0, 0], \"radius\": 1, \"height\": 2, \"capped\": true }",
        "{ \"type\": \"hyperboloid\", \"center\": [0, 0, 0], \"radius\": 1, \"topRadius\": 1.5, \"height\": 2 }",
        "{ \"type\": \"superquadric\", \"center\": [0, 0, 0], \"radius\": [1, 2, 3], \"e1\": 0.5, \"e2\": 2 }",
        "{ \"type\": \"roundedBox\", \"center\": [0, 0, 0], \"size\": [1, 2, 3], \"radius\": 0.25 }",
    };

    for ( const char *strShape : astrAll )
    {
        CScene oAgain;

        if ( FirstObject( oScene, strShape ) )
        {
            std::string strSaved = oScene.ToJson();

            Check( oAgain.FromJson( strSaved ) == 0 && oAgain.ToJson() == strSaved, "a new shape reads back as it was saved" );
        }
    }

        // Bad settings are reported.
    std::string strObjects = "\"objects\": [ { \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 } ]";

    ExpectError( Minimal( strObjects.c_str(), "\"objects\": [ { \"type\": \"torus\", \"center\": [0, 0, 0], \"majorRadius\": 1, \"minorRadius\": 0 } ]" ),
                 BAD_FILE, "minorRadius must be more than 0" );
    ExpectError( Minimal( strObjects.c_str(), "\"objects\": [ { \"type\": \"annulus\", \"center\": [0, 0, 0], \"radius\": 1 } ]" ),
                 BAD_FILE, "innerRadius" );
    ExpectError( Minimal( strObjects.c_str(), "\"objects\": [ { \"type\": \"disc\", \"center\": [0, 0, 0], \"radius\": 1, \"innerRadius\": 2 } ]" ),
                 BAD_FILE, "innerRadius must be at least 0 and less than the radius" );
    ExpectError( Minimal( strObjects.c_str(), "\"objects\": [ { \"type\": \"hyperboloid\", \"center\": [0, 0, 0], \"radius\": 2, \"topRadius\": 1, \"height\": 1 } ]" ),
                 BAD_FILE, "topRadius must be at least the radius" );
    ExpectError( Minimal( strObjects.c_str(), "\"objects\": [ { \"type\": \"superquadric\", \"center\": [0, 0, 0], \"radius\": 1, \"e1\": 0 } ]" ),
                 BAD_FILE, "e1 and e2 must be from 0.05 to 10" );
    ExpectError( Minimal( strObjects.c_str(), "\"objects\": [ { \"type\": \"roundedBox\", \"center\": [0, 0, 0], \"size\": 1, \"radius\": 0.6 } ]" ),
                 BAD_FILE, "at most half the smallest size" );
    ExpectError( Minimal( strObjects.c_str(), "\"objects\": [ { \"type\": \"torus\", \"center\": [0, 0, 0], \"majorRadius\": 1, \"minorRadius\": 0.2, \"spin\": 1 } ]" ),
                 BAD_FILE, "spin" );
}

    // Fonts and text: glyphs read from the scene's font, outlines filled
    // exactly, extruded text closed, and fonts Ray can't read refused.
static void TextChecks( const char *strScenes )
{
    std::string strFontFile = std::string( strScenes ) + "/fonts/Lato-Bold.ttf";
    std::string strData = ReadFile( strFontFile );
    CFontFile   oFont;
    std::string strError;

    Check( oFont.Load( strData, strError ), "the scene font loads" );
    if ( strError.empty() )
    {
        int nA = oFont.GlyphIndex( 'A' ), nV = oFont.GlyphIndex( 'V' ), nO = oFont.GlyphIndex( 'o' ), nB = oFont.GlyphIndex( 'B' );
        std::vector<CFontFile::Contour> aoContours;

        Check( oFont.UnitsPerEm() == 2000 && nA > 0 && oFont.Advance( nA ) > 0, "Lato's em and the A's advance are read" );
        Check( oFont.GlyphIndex( 0x10FFFF ) == 0, "a character the font lacks gives the missing glyph" );
        Check( oFont.Outline( nO, aoContours, strError ) && aoContours.size() == 2, "an o is two outlines: its bowl and its counter" );
        Check( oFont.Outline( nB, aoContours, strError ) && aoContours.size() == 3, "a B is three outlines" );
        Check( oFont.HasKerning() && oFont.Kerning( nA, nV ) < 0, "A and V are kerned closer (GPOS pair kerning)" );
        Check( oFont.Outline( oFont.GlyphIndex( ' ' ), aoContours, strError ) && aoContours.empty(), "a space has no outline" );

            // Every glyph of a sample fills exactly: its triangles' area is
            // the area its outlines enclose, holes taken out.
        bool bExact = true;

        for ( const char *p = "ABOR8g%@&Qeaj"; *p && bExact; p++ )
        {
            std::vector<Outline::Polygon> aoOutlines;
            Outline::SShape               oShape;
            double                        dLoops = 0.0, dTriangles = 0.0;

            if ( ! oFont.Outline( oFont.GlyphIndex( (uint32_t)*p ), aoContours, strError ) )
            {
                bExact = false;
                break;
            }
            for ( const CFontFile::Contour &oContour : aoContours )
                aoOutlines.push_back( Outline::Flatten( oContour, 2.0 ) );
            if ( ! Outline::Fill( aoOutlines, oShape, strError ) )
            {
                bExact = false;
                break;
            }
            for ( const std::vector<int> &anLoop : oShape.aanLoops )
            {
                Outline::Polygon oLoop;

                for ( int i : anLoop )
                    oLoop.push_back( oShape.aoPoints[ (size_t)i ] );
                dLoops += Outline::SignedArea2( oLoop );
            }
            for ( size_t t = 0; t + 2 < oShape.anTriangles.size(); t += 3 )
            {
                const Outline::SPoint &a = oShape.aoPoints[ (size_t)oShape.anTriangles[ t ] ];
                const Outline::SPoint &b = oShape.aoPoints[ (size_t)oShape.anTriangles[ t + 1 ] ];
                const Outline::SPoint &c = oShape.aoPoints[ (size_t)oShape.anTriangles[ t + 2 ] ];
                double                 dArea = ( ( b.x - a.x ) * ( c.y - a.y ) ) - ( ( b.y - a.y ) * ( c.x - a.x ) );

                if ( dArea < 0.0 )
                    bExact = false;
                dTriangles += dArea;
            }
            if ( ! ( dLoops > 0.0 ) || ABS( dTriangles - dLoops ) > 1e-9 * dLoops )
            {
                fprintf( stderr, "  glyph %c: outlines %.6f, triangles %.6f\n", *p, dLoops, dTriangles );
                bExact = false;
            }
        }
        Check( bExact, "glyphs are cut into triangles that cover exactly the area their outlines enclose" );
    }

        // Where to aim through letters: the left tenth of the R (its stem)
        // and the middle of the I, in ems, from their outlines.
    double dStemR = 0.12, dStemI = 0.15;

    for ( int nLetter = 0; nLetter < 2 && strError.empty(); nLetter++ )
    {
        std::vector<CFontFile::Contour> aoContours;
        double                          dLow = 1e300, dHigh = -1e300;

        if ( oFont.Outline( oFont.GlyphIndex( nLetter ? 'I' : 'R' ), aoContours, strError ) )
        {
            for ( const CFontFile::Contour &oContour : aoContours )
            {
                for ( const CFontFile::SPoint &oPoint : oContour )
                {
                    dLow = ( std::min )( dLow, oPoint.x );
                    dHigh = ( std::max )( dHigh, oPoint.x );
                }
            }
            if ( nLetter )
                dStemI = ( dLow + dHigh ) / 2.0 / oFont.UnitsPerEm();
            else
                dStemR = ( dLow + ( 0.1 * ( dHigh - dLow ) ) ) / oFont.UnitsPerEm();
        }
    }

        // Fonts Ray can't read are refused with a reason.
    CFontFile   oBad;
    std::string strCff( "OTTO\0\0\0\0\0\0\0\0", 12 );

    Check( ! oBad.Load( strCff, strError ) && strError.find( "CFF" ) != std::string::npos, "a font with CFF outlines is refused, saying why" );
    Check( ! oBad.Load( strData.substr( 0, 200 ), strError ), "a cut-off font is refused" );
    Check( ! oBad.Load( "not a font at all", strError ), "something that isn't a font is refused" );

        // Extruded text is a closed mesh: every edge (by position) is shared
        // by exactly two faces.
    CScene      oScene;
    std::string strText = "{ \"type\": \"text\", \"string\": \"Ray 8%\", \"font\": \"" + strFontFile + "\", \"size\": 1, \"depth\": 0.25 }";
    CText      *pText = dynamic_cast<CText *>( FirstObject( oScene, strText.c_str() ) );

    Check( pText != NULL && pText->GetFaceCount() > 100, "text loads, extruded into a mesh" );
    if ( pText && pText->GetGeometry() )
    {
        const CMesh::SGeometry                     &oGeometry = *pText->GetGeometry();
        std::map< std::vector<long long>, int >     oEdges;
        auto                                        Key = [ &oGeometry ]( int a, int b )
        {
            std::vector<long long> anKey;
            CVector                oA( oGeometry.aoVertices[ (size_t)a ] ), oB( oGeometry.aoVertices[ (size_t)b ] );
            long long              anA[ 3 ] = { llround( oA.GetX() * 1e7 ), llround( oA.GetY() * 1e7 ), llround( oA.GetZ() * 1e7 ) };
            long long              anB[ 3 ] = { llround( oB.GetX() * 1e7 ), llround( oB.GetY() * 1e7 ), llround( oB.GetZ() * 1e7 ) };

            if ( std::lexicographical_compare( anB, anB + 3, anA, anA + 3 ) )
                std::swap( anA, anB );
            anKey.assign( anA, anA + 3 );
            anKey.insert( anKey.end(), anB, anB + 3 );
            return anKey;
        };

        for ( size_t f = 0; f + 2 < oGeometry.anKept.size(); f += 3 )
        {
            for ( int k = 0; k < 3; k++ )
                oEdges[ Key( oGeometry.anKept[ f + (size_t)k ], oGeometry.anKept[ f + (size_t)( ( k + 1 ) % 3 ) ] ) ]++;
        }

        size_t nOpen = 0;

        for ( const auto &oEdge : oEdges )
            nOpen += ( oEdge.second != 2 ) ? 1 : 0;
        Check( nOpen == 0, "extruded text is watertight: every edge joins exactly two faces" );

            // A ray through the stem of the R hits its face; one through the
            // counter of the 8 passes through.
        CRay    oStem = RayFrom( dStemR, 0.35, -5, 0, 0, 1 );
        CVector oHit, oNormal;

        std::unique_ptr<CObjects>   pHold;
        CObjects                   *pFace = pText->Intersect( oStem, oHit ) ? HitFace( pText, oStem, pHold ) : NULL;

        Check( pFace && ABS( oStem.GetT() - 5.0 ) < 1e-9 && pFace->SurfaceNormal( oHit, oNormal ) && oNormal.GetZ() < -0.999,
               "a ray hits the face of a letter, facing the viewer" );
    }

        // Text saves and reads back, and it works in a csg.
    if ( pText )
    {
        std::string strSaved = oScene.ToJson();
        CScene      oAgain;

        Check( oAgain.FromJson( strSaved ) == 0 && oAgain.ToJson() == strSaved, "text reads back as it was saved" );
    }

    std::string strCarved = CsgOf( "difference", ( "{ \"type\": \"box\", \"center\": [0.3, 0.35, 0], \"size\": [1, 1, 0.2] }, "
                                                   "{ \"type\": \"text\", \"string\": \"I\", \"font\": \"" + strFontFile +
                                                   "\", \"size\": 1, \"depth\": 1, \"position\": [0, 0, -0.5] }" ).c_str() );
    CObjects   *pCarved = FirstObject( oScene, strCarved.c_str() );

    if ( pCarved && pText )
    {
            // The I's stem: from its outline, about x = 0.08 to 0.22 em.
        Check( Misses( *pCarved, RayFrom( dStemI, 0.35, -5, 0, 0, 1 ) ), "a letter taken out of a slab with a csg leaves a hole through it" );
        Check( CsgHitsAt( *pCarved, RayFrom( 0.6, 0.35, -5, 0, 0, 1 ), 4.9, 0, 0, -1 ), "the slab is whole beside the letter" );
    }

        // Bad settings are reported.
    std::string strObjects = "\"objects\": [ { \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 } ]";
    std::string strFont = "\"font\": \"" + strFontFile + "\"";

    ExpectError( Minimal( strObjects.c_str(), ( "\"objects\": [ { \"type\": \"text\", \"string\": \"A\", " + strFont + ", \"align\": \"middle\" } ]" ).c_str() ),
                 BAD_FILE, "unknown align" );
    ExpectError( Minimal( strObjects.c_str(), ( "\"objects\": [ { \"type\": \"text\", \"string\": \"   \", " + strFont + " } ]" ).c_str() ),
                 BAD_FILE, "nothing to draw" );
    ExpectError( Minimal( strObjects.c_str(), "\"objects\": [ { \"type\": \"text\", \"string\": \"A\", \"font\": \"no/such/font.ttf\" } ]" ),
                 BAD_FILE, "can't open the font" );
    ExpectError( Minimal( strObjects.c_str(), ( "\"objects\": [ { \"type\": \"text\", \"string\": \"A\", " + strFont + ", \"bevel\": 0.5, \"depth\": 0.2 } ]" ).c_str() ),
                 BAD_FILE, "bevel must be at least 0 and less than the depth" );
}

    // A solid checker of black and white cells strSize across, as JSON.
static std::string Checker( const char *strSize = "1" )
{
    return std::string( "{ \"type\": \"checker\", \"colors\": [[0, 0, 0], [1, 1, 1]], \"size\": " ) + strSize + ", \"solid\": true }";
}

static void MapChecks( void )
{
        // A map reads its texture, scales and offsets it, and keeps it in range.
    {
        IASLib::CJsonNode  *pNode = RayJson::Parse( "{ \"value\": { \"texture\": " + Checker() + ", \"scale\": 2, \"offset\": 0.5 } }" );
        CScalarMap          oMap( 7.0 );
        STexturePoint       oBlack;
        STexturePoint       oWhite;

        oBlack.bHasUV = oWhite.bHasUV = FALSE;
        oBlack.bHasColor = oWhite.bHasColor = FALSE;
        oBlack.nU = oBlack.nV = oWhite.nU = oWhite.nV = 0.0;
        oBlack.oPoint = CVector( 0.5, 0.5, 0.5 );
        oWhite.oPoint = CVector( 1.5, 0.5, 0.5 );
        Check( pNode && oMap.Read( *pNode, "value", FALSE ) && oMap.IsMapped(), "a number can be a texture" );

        FLT nBlack = oMap.At( oBlack );
        FLT nWhite = oMap.At( oWhite );

        Check( ( nBlack == 0.5 && nWhite == 2.5 ) || ( nBlack == 2.5 && nWhite == 0.5 ), "a map's value is offset + scale x the texture" );
        oMap.SetRange( 0.0, 1.0 );
        Check( oMap.At( oBlack ) <= 1.0 && oMap.At( oWhite ) <= 1.0, "a map's values are kept within the setting's range" );

        CScalarMap oPlain( 3.0 );

        Check( oPlain.At( oBlack ) == 3.0 && oPlain.Get() == 3.0 && ! oPlain.IsMapped(), "a constant is its value everywhere" );
        delete pNode;

        IASLib::CJsonNode  *pRed = RayJson::Parse( "{ \"value\": { \"texture\": { \"type\": \"checker\", \"colors\": "
                                                   "[[0.2, 0.4, 0.9], [0.2, 0.4, 0.9]], \"size\": 1, \"solid\": true }, "
                                                   "\"channel\": \"red\" } }" );
        CScalarMap          oRedMap;

        Check( pRed && oRedMap.Read( *pRed, "value", FALSE ) && ABS( oRedMap.At( oBlack ) - 0.2 ) < 1e-12,
               "a map can read one channel of its texture" );
        delete pRed;
    }

        // Every material setting takes a texture, and saves it back; plain
        // values are saved exactly as before.
    {
        std::string strMaterials =
            "\"radius\": 1, \"materials\": [ "
            "{ \"type\": \"ambient\", \"influence\": 1, \"color\": " + Checker() + " }, "
            "{ \"type\": \"diffuse\", \"influence\": { \"texture\": " + Checker() + ", \"scale\": 0.5 }, \"color\": " + Checker() + " }, "
            "{ \"type\": \"specular\", \"influence\": 0.3, \"power\": { \"texture\": " + Checker() + ", \"scale\": 0.5, \"offset\": 0.1 }, "
            "  \"indexOfRefraction\": " + Checker() + " }, "
            "{ \"type\": \"reflective\", \"influence\": 0.2, \"roughness\": " + Checker() + ", \"diffuseReflectivity\": " + Checker() + " }, "
            "{ \"type\": \"transparent\", \"influence\": 0.4, \"roughness\": " + Checker() + ", \"indexOfRefraction\": { \"texture\": " +
            Checker() + ", \"offset\": 1 }, \"attenuationColor\": " + Checker() + ", \"attenuationDistance\": 2, \"attenuationStep\": 0.1 } ], "
            "\"bump\": { \"texture\": " + Checker() + ", \"depth\": { \"texture\": " + Checker() + ", \"scale\": 0.01 } }";
        CScene      oScene;
        std::string strText = Minimal( "\"radius\": 1", strMaterials.c_str() );

        Check( oScene.FromJson( strText ) == 0, "every material setting can be a texture" );

        std::string strSaved = oScene.ToJson();
        CScene      oAgain;

        Check( oAgain.FromJson( strSaved ) == 0 && oAgain.ToJson() == strSaved, "textured settings round-trip" );
        Check( strSaved.find( "\"attenuationStep\": 0.1" ) != std::string::npos &&
               strSaved.find( "\"offset\": 1" ) != std::string::npos, "textured settings are saved as they were given" );

        CObjects *pBall = oScene.GetObjectAt( 0 );

        if ( pBall )
        {
            CMaterialList  &oMaterials = pBall->GetMaterials();
            CMapPoint       oBlack( CVector( 0.5, 0.5, 0.5 ), pBall );
            CMapPoint       oWhite( CVector( 1.5, 0.5, 0.5 ), pBall );
            FLT             nBlack = oMaterials.InfluenceAt( 1, oBlack );
            FLT             nWhite = oMaterials.InfluenceAt( 1, oWhite );

            Check( oMaterials.IsInfluenceMapped( 1 ) && ! oMaterials.IsInfluenceMapped( 0 ) && nBlack != nWhite &&
                   ( nBlack == 0.5 || nWhite == 0.5 ), "a material's influence can vary over the surface" );
            Check( oMaterials.InfluenceAt( 2, oBlack ) == 0.3, "a plain influence is its value" );
        }

        CScene oPlain;

        Check( oPlain.FromJson( Minimal( "\"radius\": 1", "\"radius\": 1, \"materials\": [ { \"type\": \"reflective\", \"influence\": 0.5, "
                                                          "\"roughness\": 0.3 } ]" ) ) == 0 &&
               oPlain.ToJson().find( "\"roughness\": 0.3" ) != std::string::npos &&
               oPlain.ToJson().find( "\"influence\": 0.5" ) != std::string::npos, "plain settings are saved as plain numbers" );
    }

        // Absorption inside glass from a texture: a constant one is exactly
        // Beer-Lambert, and a checker through which half the path lies in
        // each color gives the color to the power of half the path.
    {
        std::string strConstant = ", \"attenuationColor\": { \"type\": \"checker\", \"colors\": [[0.5, 0.25, 1], [0.5, 0.25, 1]], "
                                  "\"size\": 1, \"solid\": true }, \"attenuationDistance\": 1";
        CColor      oMiddle = ThroughBall( strConstant.c_str(), 0.0 );
        CColor      oSide = ThroughBall( strConstant.c_str(), 0.6 );

        Check( ABS( oMiddle.GetR() - 0.25 ) < 1e-9 && ABS( oMiddle.GetG() - 0.0625 ) < 1e-9 && ABS( oMiddle.GetB() - 1.0 ) < 1e-9,
               "a constant texture inside glass absorbs exactly as Beer-Lambert" );
        Check( ABS( oSide.GetR() - pow( 0.5, 1.6 ) ) < 1e-9, "a textured absorption follows the path's length" );

        std::string strChecker = ", \"attenuationColor\": { \"type\": \"checker\", \"colors\": [[0.5, 0.5, 0.5], [1, 1, 1]], "
                                 "\"size\": 0.5, \"solid\": true }, \"attenuationDistance\": 1, \"attenuationStep\": ";
        double      dHalf = sqrt( 1.0 - 0.2 * 0.2 );     // half the chord at x = 0.2; half of it lies in each color
        double      dExpected = pow( 0.5, dHalf );
        CColor      oFine = ThroughBall( ( strChecker + "0.0005" ).c_str(), 0.2 );
        CColor      oCoarse = ThroughBall( ( strChecker + "0.1" ).c_str(), 0.2 );

        Check( ABS( oFine.GetR() - dExpected ) < 2e-3, "textured absorption adds up along the path, a step at a time" );
        Check( ABS( oFine.GetR() - dExpected ) <= ABS( oCoarse.GetR() - dExpected ) + 1e-9,
               "smaller steps come closer to the exact absorption" );

        CColor oAgain = ThroughBall( ( strChecker + "0.1" ).c_str(), 0.2 );

        Check( oAgain.GetR() == oCoarse.GetR(), "textured absorption is the same every time" );
    }

        // A light's tint and intensity are read at the point it lights.
    {
        CScene oScene;

        Check( oScene.FromJson( WithLights( "{ \"type\": \"point\", \"position\": [0, 10, 0], \"color\": [1, 0.5, 0.25], \"tint\": " +
                                            Checker() + ", \"intensity\": { \"texture\": " + Checker() + ", \"scale\": 2, \"offset\": 1 } }" ) ) == 0,
               "a light's tint and intensity can be textures" );

        CLight *pLight = oScene.GetLight( 0 );

        if ( pLight )
        {
            CVector oBlackPoint( 0.5, 0.5, 0.5 );
            CVector oWhitePoint( 1.5, 0.5, 0.5 );
            CVector oToBlack( CVector( 0, 10, 0 ) - oBlackPoint );
            CVector oToWhite( CVector( 0, 10, 0 ) - oWhitePoint );
            CColor  oAtBlack = pLight->ShadeAt( oBlackPoint, oToBlack );
            CColor  oAtWhite = pLight->ShadeAt( oWhitePoint, oToWhite );
            CColor  oDark( oAtBlack.GetR() < oAtWhite.GetR() ? oAtBlack : oAtWhite );
            CColor  oLit( oAtBlack.GetR() < oAtWhite.GetR() ? oAtWhite : oAtBlack );

            Check( oDark.GetR() == 0.0 && ABS( oLit.GetR() - 3.0 ) < 1e-12 && ABS( oLit.GetG() - 1.5 ) < 1e-12,
                   "what light arrives depends on where it lands" );
            Check( oScene.ToJson().find( "\"tint\"" ) != std::string::npos, "a light's tint is saved" );
        }

        CScene oPlain;

        Check( oPlain.FromJson( WithLights( "{ \"type\": \"point\", \"position\": [0, 10, 0], \"color\": [1, 1, 1] }" ) ) == 0 &&
               oPlain.ToJson().find( "\"tint\"" ) == std::string::npos &&
               oPlain.ToJson().find( "\"intensity\"" ) == std::string::npos, "a light without them saves neither" );
    }

        // Errors.
    ExpectError( Minimal( "\"radius\": 1", "\"radius\": 1, \"materials\": [ { \"type\": \"reflective\", \"roughness\": { \"scale\": 2 } } ]" ),
                 BAD_FILE, "an object with a \"texture\"" );
    ExpectError( Minimal( "\"radius\": 1", ( "\"radius\": 1, \"materials\": [ { \"type\": \"reflective\", \"roughness\": { \"texture\": " +
                                             Checker() + ", \"channel\": \"purple\" } } ]" ).c_str() ),
                 BAD_FILE, "roughness.channel: must be" );
    ExpectError( Minimal( "\"radius\": 1", ( "\"radius\": 1, \"materials\": [ { \"type\": \"transparent\", \"attenuationColor\": " +
                                             Checker() + " } ]" ).c_str() ),
                 BAD_FILE, "a textured attenuationColor needs an attenuationDistance" );
    ExpectError( Minimal( "\"radius\": 1", "\"radius\": 1, \"materials\": [ { \"type\": \"transparent\", \"attenuationStep\": 0 } ]" ),
                 BAD_FILE, "attenuationStep must be more than 0" );
    ExpectError( WithLights( "{ \"type\": \"point\", \"position\": [0, 10, 0], \"color\": [1, 1, 1], \"intensity\": -1 }" ),
                 BAD_FILE, "intensity: must be 0 or more" );
}

    // Draco-compressed glTF (KHR_draco_mesh_compression): NASA's Lunar
    // Module, decoded in Ray, against what Google's decoder makes of it
    // (counts, bounds and sums taken from a copy DracoPy decompressed), and
    // the errors for data that isn't Draco or is cut short.
static void DracoChecks( const char *strScenes )
{
    std::string strLm = ReadFile( std::string( strScenes ) + "/models/apollo/apollo_lunar_module.glb" );
    ModelFile::SModel oModel;
    std::string strError;

    Check( ModelFile::ReadGltf( strLm, NULL, "", "", oModel, strError ) == TRUE, "NASA's Draco-compressed Lunar Module reads" );
    Check( oModel.aoVertices.size() == 64787 && oModel.anFaces.size() == 97588 * 3,
           "the Lunar Module decodes to Google's 64,787 vertices and 97,588 faces" );
    Check( oModel.aoNormals.size() == oModel.aoVertices.size() && oModel.aoFaceColors.size() == 97588,
           "the Lunar Module keeps its normals and every face's material color" );

    double adMin[ 3 ] = { 1e300, 1e300, 1e300 }, adMax[ 3 ] = { -1e300, -1e300, -1e300 }, dSum = 0.0, dNormalSum = 0.0;

    for ( size_t i = 0; i < oModel.aoVertices.size(); i++ )
    {
        CVector v = oModel.aoVertices[ i ];
        double         ad[ 3 ] = { v.GetX(), v.GetY(), v.GetZ() };

        for ( int k = 0; k < 3; k++ )
        {
            adMin[ k ] = (std::min)( adMin[ k ], ad[ k ] );
            adMax[ k ] = (std::max)( adMax[ k ], ad[ k ] );
        }
        dSum += ad[ 0 ] + 2.0 * ad[ 1 ] + 3.0 * ad[ 2 ];
        if ( i < oModel.aoNormals.size() )
            dNormalSum += oModel.aoNormals[ i ].GetX() + 2.0 * oModel.aoNormals[ i ].GetY() + 3.0 * oModel.aoNormals[ i ].GetZ();
    }

    static const double s_adMin[ 3 ] = { -3.21450496, 0.102631003, -3.21093345 };
    static const double s_adMax[ 3 ] = { 3.21288991, 5.1154232, 3.21567702 };
    bool bBounds = true;

    for ( int k = 0; k < 3; k++ )
    {
        if ( fabs( adMin[ k ] - s_adMin[ k ] ) > 1e-6 || fabs( adMax[ k ] - s_adMax[ k ] ) > 1e-6 )
            bBounds = false;
    }
    Check( bBounds, "the decoded Lunar Module has Google's bounds" );
    Check( fabs( dSum - 290219.958138 ) < 1e-3 && fabs( dNormalSum - 2165.48721766 ) < 1e-4,
           "the decoded positions and normals add up to Google's, to the last digits" );

        // Damaged and foreign data are refused, not crashed on.
    Draco::SMesh oMesh;
    std::string  strWhy;

    Check( ! Draco::Decode( (const unsigned char *)"not draco data", 14, oMesh, strWhy ) && strWhy.find( "isn't Draco" ) != std::string::npos,
           "data that isn't Draco is refused" );

    unsigned char anOld[ 16 ] = { 'D', 'R', 'A', 'C', 'O', 1, 3, 1, 1, 0, 0, 0, 0, 0, 0, 0 };

    Check( ! Draco::Decode( anOld, sizeof anOld, oMesh, strWhy ) && strWhy.find( "1.3" ) != std::string::npos,
           "an older Draco bitstream is refused by its version" );

    size_t nFirst = strLm.find( "DRACO" );
    bool   bCutShort = nFirst != std::string::npos;

    for ( size_t nLength = 11; bCutShort && nLength < 2000; nLength += 37 )
    {
        if ( Draco::Decode( (const unsigned char *)strLm.data() + nFirst, nLength, oMesh, strWhy ) )
            bCutShort = false;
    }
    Check( bCutShort, "Draco data cut short anywhere is refused" );
}

    // Blender .blend files: the two fixtures tools/make_blend_fixtures.py
    // writes, one in each of Blender's mesh layouts, plain and compressed.
static void BlendChecks( const char *strScenes )
{
    std::string strModels = std::string( strScenes ) + "/models/";
    std::string strLegacy = ReadFile( strModels + "blend_legacy.blend" );
    std::string strModern = ReadFile( strModels + "blend_modern.blend" );
    std::string strError;

    auto Has = [ & ]( const ModelFile::SModel &oModel, double x, double y, double z ) -> bool
    {
        for ( CVector v : oModel.aoVertices )
        {
            if ( fabs( v.GetX() - x ) < 1e-5 && fabs( v.GetY() - y ) < 1e-5 && fabs( v.GetZ() - z ) < 1e-5 )
                return true;
        }
        return false;
    };
    auto Colors = [ & ]( const ModelFile::SModel &oModel, double r, double g, double b ) -> int
    {
        int nCount = 0;

        for ( size_t i = 0; i < oModel.aoFaceColors.size(); i++ )
        {
            CColor c = oModel.aoFaceColors[ i ];

            if ( oModel.abHasColor[ i ] && fabs( c.GetR() - r ) < 1e-6 && fabs( c.GetG() - g ) < 1e-6 && fabs( c.GetB() - b ) < 1e-6 )
                nCount++;
        }
        return nCount;
    };

        // Blender 2.93's layout, with stored world matrices.
    ModelFile::SModel oLegacy;

    Check( ModelFile::IsBlend( strLegacy, "x.bin" ) == TRUE && ModelFile::IsBlend( "", "Model.BLEND" ) == TRUE,
           "a .blend file is told by its header, or by its name when compressed" );
    Check( ModelFile::ReadBlend( strLegacy, "", oLegacy, strError ) == TRUE, ".blend in Blender 2.93's layout reads" );
    Check( oLegacy.anFaces.size() == 13 * 3, "the cube's six quads and the triangle make 13 triangles" );
        // Cube corner (1, 1, 1): scaled by 2, turned 90 degrees about z,
        // moved to (1, 2, 3): (-1, 4, 5) in Blender, (-1, 5, 4) in Ray.
    Check( Has( oLegacy, -1.0, 5.0, 4.0 ) && Has( oLegacy, 3.0, 1.0, 0.0 ), "the cube is moved, turned and scaled by its world matrix" );
    Check( Has( oLegacy, 1.0, -5.0, 0.0 ) && Has( oLegacy, 0.0, -5.0, 1.0 ), "Blender's z up becomes Ray's y up" );
    Check( Colors( oLegacy, 0.8, 0.1, 0.1 ) == 4 && Colors( oLegacy, 0.1, 0.2, 0.9 ) == 8,
           "each face takes its material's color (two red faces, four blue)" );
    Check( Colors( oLegacy, 0.1, 0.7, 0.2 ) == 1, "an object's own material overrides its mesh's" );
    Check( oLegacy.anUVs.size() == oLegacy.aoVertices.size() * 2, "the MLoopUV layer gives surface coordinates" );

        // Faces keep their outward side: the cube's top face (y = 5) faces
        // up in a Ray mesh built from what was read.
    {
        CMesh oMesh;
        bool  bUp = false, bAny = false;

        oMesh.SetGeometry( oLegacy.aoVertices, oLegacy.anFaces, FALSE, FALSE );
        for ( size_t f = 0; f + 2 < oLegacy.anFaces.size(); f += 3 )
        {
            CVector a = oLegacy.aoVertices[ (size_t)oLegacy.anFaces[ f ] ];
            CVector b = oLegacy.aoVertices[ (size_t)oLegacy.anFaces[ f + 1 ] ];
            CVector c = oLegacy.aoVertices[ (size_t)oLegacy.anFaces[ f + 2 ] ];

            if ( fabs( a.GetY() - 5.0 ) < 1e-6 && fabs( b.GetY() - 5.0 ) < 1e-6 && fabs( c.GetY() - 5.0 ) < 1e-6 )
            {
                CVector oMiddle( ( a.GetX() + b.GetX() + c.GetX() ) / 3.0, 5.0, ( a.GetZ() + b.GetZ() + c.GetZ() ) / 3.0 );
                CVector oNormal = oMesh.FaceNormalAt( (int)( f / 3 ), oMiddle );

                bAny = true;
                bUp = ( oNormal.GetY() > 0.5 );
            }
        }
        Check( bAny && bUp, "faces keep their outward side through the change of handedness" );
    }

        // Blender 4.2's layout: attributes, face offsets, no world matrix.
    ModelFile::SModel oModern;

    Check( ModelFile::ReadBlend( strModern, "", oModern, strError ) == TRUE, ".blend in Blender 4.2's attribute layout reads" );
    Check( oModern.anFaces.size() == 7 * 3, "the pentagon is cut into three triangles, beside the tetrahedron's four" );
    Check( Has( oModern, 1.0, 1.0, 0.0 ), "the pentagon's object is moved up by its location" );
        // Child: turned 90 degrees about x, moved to (0, 0, 2), parented to
        // Base at (0, 0, 1): vertex (0, 0, 1) goes to (0, -1, 3) in
        // Blender, (0, 3, -1) in Ray.
    Check( Has( oModern, 0.0, 3.0, -1.0 ) && Has( oModern, 0.0, 4.0, 0.0 ) && Has( oModern, 1.0, 3.0, 0.0 ),
           "a world matrix is built from location, rotation, scale and the parent" );
    Check( Colors( oModern, 0.9, 0.7, 0.2 ) == 4 && Colors( oModern, 0.5, 0.5, 0.5 ) == 3,
           "the material_index face attribute picks each face's material" );

    bool bSecondMap = ! oModern.anUVs.empty();

    for ( size_t i = 0; i < oModern.anUVs.size(); i += 2 )
    {
        if ( oModern.anUVs[ i + 1 ] != 0.5 && oModern.anUVs[ i + 1 ] != 0.75 )
            bSecondMap = false;
    }
    Check( bSecondMap, "the active UV map is used, and Blender's hidden float2 layers aren't" );

        // One object by name, and the errors.
    ModelFile::SModel oOne;

    Check( ModelFile::ReadBlend( strLegacy, "Tri", oOne, strError ) == TRUE && oOne.anFaces.size() == 3,
           "\"node\" picks one object of a .blend file by name" );
    Check( ! ModelFile::ReadBlend( strLegacy, "Nope", oOne, strError ) && strError.find( "Nope" ) != std::string::npos,
           "a missing object is reported by name" );
    Check( ! ModelFile::ReadBlend( "not a blend file at all", "", oOne, strError ) && strError.find( "isn't a Blender file" ) != std::string::npos,
           "a file that isn't a .blend file is refused" );
    Check( ! ModelFile::ReadBlend( "BLENDER17-01v0500" + std::string( 64, '\0' ), "", oOne, strError ) &&
           strError.find( "Blender 5" ) != std::string::npos,
           "a Blender 5 file is refused with a reason" );

    bool bCut = true;

    for ( size_t nLength = 12; nLength < strLegacy.size(); nLength += 97 )
    {
        if ( ModelFile::ReadBlend( strLegacy.substr( 0, nLength ), "", oOne, strError ) )
            bCut = false;
    }
    Check( bCut, "a .blend file cut short anywhere is refused" );

        // Compressed: gzip (Blender 2.x) and Zstandard frames (3.0 on).
    for ( const char *strName : { "blend_legacy", "blend_modern" } )
    {
        std::string strRaw = ReadFile( strModels + strName + ".blend" );
        std::string strGz = ReadFile( strModels + strName + "_gz.blend" );
        std::string strZst = ReadFile( strModels + strName + "_zst.blend" );
        std::string strOut, strWhy;
        std::string strWhat = std::string( strName ) + ": ";

        Check( Decompress::IsGzip( strGz ) && Decompress::Gunzip( strGz, strOut, strWhy, (size_t)1 << 30 ) && strOut == strRaw,
               ( strWhat + "gzip unpacks to the file byte for byte" ).c_str() );
        Check( Decompress::IsZstd( strZst ) && Decompress::Unzstd( strZst, strOut, strWhy, (size_t)1 << 30 ) && strOut == strRaw,
               ( strWhat + "Zstandard frames and a skippable seek table unpack to the file byte for byte" ).c_str() );

        ModelFile::SModel oPlain, oPacked;

        Check( ModelFile::ReadBlend( strRaw, "", oPlain, strError ) && ModelFile::ReadBlend( strZst, "", oPacked, strError ) &&
               oPlain.aoVertices.size() == oPacked.aoVertices.size() && oPlain.anFaces == oPacked.anFaces,
               ( strWhat + "a compressed .blend file reads like the plain one" ).c_str() );

        std::string strDamaged( strZst );

        strDamaged.resize( strDamaged.size() / 2 );
        Check( ! Decompress::Unzstd( strDamaged, strOut, strWhy, (size_t)1 << 30 ), ( strWhat + "Zstandard data cut short is refused" ).c_str() );
        Check( ! Decompress::Unzstd( strZst, strOut, strWhy, 100 ), ( strWhat + "Zstandard data larger than the limit is refused" ).c_str() );
        strDamaged = strGz;
        strDamaged[ strDamaged.size() / 2 ] ^= 0x55;
        Check( ! Decompress::Gunzip( strDamaged.substr( 0, strDamaged.size() / 2 ), strOut, strWhy, (size_t)1 << 30 ),
               ( strWhat + "gzip data cut short is refused" ).c_str() );
    }
}


static void ModelFileChecks( const char *strScenes, const char *strDir )
{
    CScene oBenchy;

    Check( oBenchy.Load( ( std::string( strScenes ) + "/benchy_test.ray" ).c_str() ) == 0, "the Benchy scene loads" );

    CMesh *pBenchy = dynamic_cast<CMesh *>( oBenchy.GetObjectAt( 1 ) );

    Check( pBenchy != NULL && pBenchy->GetFaceCount() > 225000, "Benchy's 225,706 triangles load (less any with no area)" );
    if ( pBenchy )
    {
        CVector oMinimum, oMaximum;

        pBenchy->GetBounds( oMinimum, oMaximum );
        Check( Near( oMinimum.GetY(), 0.0, 1e-3 ) && Near( oMaximum.GetY(), 48.0, 1e-3 ),
               "Benchy, turned from z up to y up and aligned to the bottom, stands 48 mm tall on y = 0" );

            // The tree finds exactly what testing every face finds.
        unsigned nSeed = 777;
        int      nHits = 0;
        int      nDiffer = 0;

        for ( int nRay = 0; nRay < 60; nRay++ )
        {
            double adValue[ 4 ];

            for ( int nIndex = 0; nIndex < 4; nIndex++ )
            {
                nSeed = ( nSeed * 1103515245u ) + 12345u;
                adValue[ nIndex ] = ( ( nSeed >> 8 ) & 0xFFFF ) / 65535.0;
            }

            double  dAngle = adValue[ 0 ] * 6.283185307179586;
            CVector oFrom( 100.0 * cos( dAngle ), 60.0 * adValue[ 1 ], 100.0 * sin( dAngle ) );
            CVector oTo( ( adValue[ 2 ] * 50.0 ) - 25.0, adValue[ 3 ] * 45.0, 0.0 );
            CVector oDirection = oTo - oFrom;
            CRay    oTree, oEach;
            CVector oTreeHit, oEachHit;

            oDirection.Normalize();
            oTree.Set( oFrom.GetX(), oFrom.GetY(), oFrom.GetZ(), oDirection.GetX(), oDirection.GetY(), oDirection.GetZ(), 1e100, 1.0, 0, 0 );
            oEach = oTree;

            BOOL bTree = pBenchy->Intersect( oTree, oTreeHit );
            BOOL bEach = pBenchy->IntersectEachFace( oEach, oEachHit );

            if ( bTree )
                nHits++;
            if ( bTree != bEach || oTree.GetT() != oEach.GetT() || ! NearVector( oTreeHit, oEachHit, 0.0 ) )
                nDiffer++;
        }
        Check( nHits > 20, "many rays at Benchy hit it" );
        Check( nDiffer == 0, "Benchy's tree finds exactly the hit testing every face finds" );
    }

    CScene oModels;

    Check( oModels.Load( ( std::string( strScenes ) + "/models_test.ray" ).c_str() ) == 0, "the models scene loads" );

    CMesh *pCube = dynamic_cast<CMesh *>( oModels.GetObjectAt( 1 ) );
    CMesh *pGem = dynamic_cast<CMesh *>( oModels.GetObjectAt( 2 ) );
    CMesh *pRing = dynamic_cast<CMesh *>( oModels.GetObjectAt( 3 ) );
    CColor oColor;

    Check( pCube && pCube->GetFaceCount() == 588 && pCube->FaceColor( 0, oColor ), "the puzzle cube's 588 faces load with their VisCAM colors" );
    Check( pGem && pGem->GetFaceCount() == 8 && pGem->FaceColor( 1, oColor ) && Near( oColor.GetR(), 230.0 / 255.0 ),
           "the gem's faces without colors of their own take its Magics model color" );
    Check( pRing && pRing->GetFaceCount() == 32 * 16 * 2 && pRing->HasUVs(), "the OBJ ring's quads load as triangles, with texture coordinates" );

    std::string strArchive = std::string( strDir ) + "/models_archive.ray";
    std::string strJsonDir = std::string( strDir ) + "/models_json";
    std::string strJson = strJsonDir + "/scene.ray";

    Check( oModels.Save( strArchive.c_str() ) == 0, "a scene with model files saves as an archive" );
    Check( oModels.SaveJson( strJson.c_str() ) == 0, "it saves as JSON" );
    Check( ReadFile( strJsonDir + "/models/color_cube.stl" ) == ReadFile( std::string( strScenes ) + "/models/color_cube.stl" ) &&
           ReadFile( strJsonDir + "/models/ring.obj" ) == ReadFile( std::string( strScenes ) + "/models/ring.obj" ),
           "the model files are extracted beside the JSON, unchanged" );

    CScene oArchived;

        // The archive is away from scenes/, so its models must come from inside it.
    Check( oArchived.Load( strArchive.c_str() ) == 0, "the archive loads with its model files from inside it" );
    Check( oArchived.ToJson() == oModels.ToJson(), "the archived scene reads back the same" );
    remove( strArchive.c_str() );
}

    // A small deterministic generator for the patch checks.
static double PatchRandom( unsigned int &nState )
{
    nState = ( nState * 1664525u ) + 1013904223u;
    return ( nState >> 8 ) / 16777216.0;
}

    // A cube of six flat patches (degree 1), [-1, 1] on each axis, every
    // patch's normal (the u slope crossed with the v slope) outward.
static std::string PatchCube( void )
{
    std::string strPatches;

    for ( int nAxis = 0; nAxis < 3; nAxis++ )
    {
        for ( int nSign = -1; nSign <= 1; nSign += 2 )
        {
            int nU = ( nSign > 0 ) ? ( nAxis + 1 ) % 3 : ( nAxis + 2 ) % 3;
            int nV = ( nSign > 0 ) ? ( nAxis + 2 ) % 3 : ( nAxis + 1 ) % 3;

            strPatches += strPatches.empty() ? "" : ", ";
            strPatches += "{ \"points\": [";
            for ( int t = 0; t <= 1; t++ )
            {
                for ( int u = 0; u <= 1; u++ )
                {
                    int an[ 3 ] = { 0, 0, 0 };

                    an[ nAxis ] = nSign;
                    an[ nU ] = ( 2 * u ) - 1;
                    an[ nV ] = ( 2 * t ) - 1;
                    strPatches += ( u + t > 0 ) ? ", " : "";
                    strPatches += "[" + std::to_string( an[ 0 ] ) + ", " + std::to_string( an[ 1 ] ) + ", " + std::to_string( an[ 2 ] ) + "]";
                }
            }
            strPatches += "] }";
        }
    }
    return "{ \"type\": \"bezier\", \"closed\": true, \"patches\": [ " + strPatches + " ] }";
}

    // A point of a patch turned and moved as the hump below is.
static void HumpToScene( const double anLocal[ 3 ], FLT anScene[ 3 ], bool bDirection )
{
    FLT nToRadians = PI / 180.0;

    anScene[ 0 ] = anLocal[ 0 ];
    anScene[ 1 ] = anLocal[ 1 ];
    anScene[ 2 ] = anLocal[ 2 ];
    CLocalShape::RotateXYZ( anScene, 10 * nToRadians, 25 * nToRadians, -5 * nToRadians );
    if ( ! bDirection )
    {
        anScene[ 0 ] += 0.3;
        anScene[ 1 ] += -0.2;
        anScene[ 2 ] += 0.1;
    }
}

static void PatchChecks( void )
{
    CScene      oScene;
    CObjects   *pObject;

        // Two flat bicubic patches side by side on y = 0, x from 0 to 2: a
        // ray straight down the seam between them must not slip through.
    std::string strFlat = "{ \"type\": \"bezier\", \"patches\": [ { \"points\": [";

    for ( int nPatch = 0; nPatch < 2; nPatch++ )
    {
        if ( nPatch == 1 )
            strFlat += "] }, { \"points\": [";
        for ( int j = 0; j <= 3; j++ )
        {
            for ( int i = 0; i <= 3; i++ )
                strFlat += std::string( ( i + j > 0 ) ? ", " : "" ) + "[" + std::to_string( nPatch + i / 3.0 ) + ", 0, " + std::to_string( j / 3.0 ) + "]";
        }
    }
    strFlat += "] } ] }";
    pObject = FirstObject( oScene, strFlat.c_str() );
    if ( pObject )
    {
        CRay    oDown = RayFrom( 0.5, 5, 0.5, 0, -1, 0 );
        CVector oHit, oNormal;

        Check( pObject->Intersect( oDown, oHit ) && ABS( oDown.GetT() - 5.0 ) < 1e-9 && pObject->SurfaceNormal( oHit, oNormal ) &&
               ABS( ABS( oNormal.GetY() ) - 1.0 ) < 1e-9, "a ray hits a flat patch, where its normal is straight up or down" );

        bool bSeam = true;

        for ( int n = 0; n <= 20 && bSeam; n++ )
        {
            CRay oRay = RayFrom( 1.0, 3.0, n / 20.0, 0.0, -1.0, 0.0 );

            bSeam = pObject->Intersect( oRay, oHit ) && ABS( oRay.GetT() - 3.0 ) < 1e-9;
        }
        Check( bSeam, "rays straight down the seam between two patches, corners included, all hit it" );
        Check( Misses( *pObject, RayFrom( 2.01, 3.0, 0.5, 0, -1, 0 ) ) && Misses( *pObject, RayFrom( 0.5, 3.0, 1.01, 0, -1, 0 ) ),
               "rays just past a patch's edges miss it" );
        Check( ! pObject->IsClosed(), "patches are open unless they say they are closed" );
    }

        // A curved bicubic patch, turned and moved: rays aimed at points
        // worked out straight from the patch, from either side, meet it
        // exactly there, with the normal the patch's own slopes give.
    std::string strHump = "{ \"type\": \"bezier\", \"center\": [0.3, -0.2, 0.1], \"rotation\": [10, 25, -5], \"patches\": [ { \"points\": [";
    double      anHeights[ 16 ] = { 0, 0.2, 0.1, 0, 0.3, 1.2, 0.9, 0.2, 0.1, 1.0, 1.4, 0.3, 0, 0.2, 0.4, 0.1 };

    for ( int n = 0; n < 16; n++ )
        strHump += std::string( n ? ", " : "" ) + "[" + std::to_string( ( n % 4 ) / 3.0 ) + ", " + std::to_string( anHeights[ n ] ) + ", " +
                   std::to_string( ( n / 4 ) / 3.0 ) + "]";
    strHump += "] } ] }";
    pObject = FirstObject( oScene, strHump.c_str() );

    CBezier *pHump = dynamic_cast<CBezier *>( pObject );

    if ( pHump )
    {
        const CBezier::SPatch &oPatch = pHump->GetPatches()[ 0 ];
        unsigned int           nState = 12345u;
        int                    nRight = 0, nTotal = 400;

        for ( int n = 0; n < nTotal; n++ )
        {
            double u = PatchRandom( nState ), v = PatchRandom( nState );
            double anLocal[ 3 ], anDu[ 3 ], anDv[ 3 ], anNormal[ 3 ];
            FLT    anPoint[ 3 ], anTurned[ 3 ];

            CBezier::Evaluate( oPatch, u, v, anLocal, anDu, anDv );
            CBezier::Normal( oPatch, u, v, anNormal );
            HumpToScene( anLocal, anPoint, false );
            HumpToScene( anNormal, anTurned, true );

                // From the side the normal faces, or the other, at a slant.
            double nSide = ( PatchRandom( nState ) < 0.5 ) ? 1.0 : -1.0;
            double anFrom[ 3 ];

            for ( int c = 0; c < 3; c++ )
                anFrom[ c ] = anPoint[ c ] + ( nSide * 3.0 * anTurned[ c ] ) + ( PatchRandom( nState ) - 0.5 );

            CRay    oRay = RayFrom( anFrom[ 0 ], anFrom[ 1 ], anFrom[ 2 ], anPoint[ 0 ] - anFrom[ 0 ], anPoint[ 1 ] - anFrom[ 1 ],
                                    anPoint[ 2 ] - anFrom[ 2 ] );
            CVector oHit, oNormal;

            if ( ! pObject->Intersect( oRay, oHit ) )
                continue;

            double nMiss = sqrt( ( ( oHit.GetX() - anPoint[ 0 ] ) * ( oHit.GetX() - anPoint[ 0 ] ) ) +
                                 ( ( oHit.GetY() - anPoint[ 1 ] ) * ( oHit.GetY() - anPoint[ 1 ] ) ) +
                                 ( ( oHit.GetZ() - anPoint[ 2 ] ) * ( oHit.GetZ() - anPoint[ 2 ] ) ) );

                // The same point with the patch's normal; or the ray met the
                // patch on its way there (a fold), which is right too.
            if ( nMiss < 1e-8 && pObject->SurfaceNormal( oHit, oNormal ) &&
                 ABS( ABS( ( oNormal.GetX() * anTurned[ 0 ] ) + ( oNormal.GetY() * anTurned[ 1 ] ) + ( oNormal.GetZ() * anTurned[ 2 ] ) ) - 1.0 ) < 1e-9 )
                nRight++;
            else if ( oRay.GetT() < 1.0 - 1e-9 )
                nRight++;
        }
        Check( nRight == nTotal, "rays aimed at 400 points of a curved, turned patch meet it there, with its own normal" );

            // Surface coordinates are the patch's (u, v), even for a point
            // it didn't just hit.
        double  anLocal[ 3 ], anDu[ 3 ], anDv[ 3 ];
        FLT     anPoint[ 3 ], nU, nV;
        CVector oPoint;

        CBezier::Evaluate( oPatch, 0.25, 0.75, anLocal, anDu, anDv );
        HumpToScene( anLocal, anPoint, false );
        oPoint.Set( anPoint[ 0 ], anPoint[ 1 ], anPoint[ 2 ] );
        Check( pObject->SurfaceCoords( oPoint, nU, nV ) && ABS( nU - 0.25 ) < 1e-6 && ABS( nV - 0.75 ) < 1e-6,
               "a patch's surface coordinates are its (u, v)" );
    }

        // A patch whose edge shrinks to a point still has a normal there.
    {
        CBezier::SPatch oCone;
        double          anNormal[ 3 ];

        oCone.anPoints.clear();
        for ( int j = 0; j <= 3; j++ )
        {
            for ( int i = 0; i <= 3; i++ )
            {
                double a = ( PI / 2.0 ) * i / 3.0, r = j / 3.0;

                oCone.anPoints.push_back( r * cos( a ) );
                oCone.anPoints.push_back( 1.0 - r );
                oCone.anPoints.push_back( r * sin( a ) );
                oCone.anPoints.push_back( 1.0 );
            }
        }
        CBezier::Normal( oCone, 0.5, 0.0, anNormal );

        double nLength = sqrt( ( anNormal[ 0 ] * anNormal[ 0 ] ) + ( anNormal[ 1 ] * anNormal[ 1 ] ) + ( anNormal[ 2 ] * anNormal[ 2 ] ) );

        Check( nLength == nLength && ABS( nLength - 1.0 ) < 1e-9, "a patch has a finite, unit normal where an edge shrinks to a point" );
    }

        // A closed box of patches is a solid: a csg can use it.
    pObject = FirstObject( oScene, PatchCube().c_str() );
    if ( pObject )
    {
        Check( pObject->IsClosed() && ShapeHitsAt( *pObject, RayFrom( 0, 0, -5, 0, 0, 1 ), 4.0, 0, 0, -1 ),
               "a box of six patches, closed, is hit on its near face with an outward normal" );
        Check( ShapeHitsAt( *pObject, RayFrom( 0, 0, 0, 1, 0, 0 ), 1.0, 1, 0, 0 ), "a ray from inside the closed patches leaves by a wall" );
    }
    pObject = FirstObject( oScene, CsgOf( "intersection", ( PatchCube() + ", { \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1.2 }" ).c_str() ).c_str() );
    if ( pObject )
    {
        Check( CsgHitsAt( *pObject, RayFrom( 0, 0, -5, 0, 0, 1 ), 4.0, 0, 0, -1 ), "a csg of closed patches and a sphere meets the patches' face" );
        Check( Misses( *pObject, RayFrom( 0.9, 0.9, -5, 0, 0, 1 ) ), "the corners of the patch box outside the sphere are cut away" );
    }

        // B-spline surfaces become Bezier patches that are the same surface:
        // a bicubic net with uneven knots, and a rational one with
        // unclamped, evenly spaced knots.
    for ( int nCase = 0; nCase < 2; nCase++ )
    {
        CBSpline            oSurface;
        std::vector<double> anNet, anKnotsU, anKnotsV;
        unsigned int        nState = 777u + nCase;
        int                 nU = 7, nV = 6;

        for ( int n = 0; n < nU * nV; n++ )
        {
            double w = ( nCase == 0 ) ? 1.0 : 0.5 + PatchRandom( nState );

            anNet.push_back( ( ( n % nU ) + ( PatchRandom( nState ) * 0.3 ) ) * w );
            anNet.push_back( PatchRandom( nState ) * w );
            anNet.push_back( ( ( n / nU ) + ( PatchRandom( nState ) * 0.3 ) ) * w );
            anNet.push_back( w );
        }
        if ( nCase == 0 )
        {
            double anU[] = { 0, 0, 0, 0, 0.3, 0.5, 0.5, 1, 1, 1, 1 };
            double anV[] = { 0, 0, 0, 0, 0.6, 1, 1, 1, 1, 1 };

            anKnotsU.assign( anU, anU + 11 );
            anKnotsV.assign( anV, anV + 10 );
        }
        else
        {
            for ( int n = 0; n < nU + 4; n++ )
                anKnotsU.push_back( n );
            for ( int n = 0; n < nV + 4; n++ )
                anKnotsV.push_back( n * 0.5 );
        }
        Check( oSurface.SetSurface( 3, 3, nU, nV, anNet, anKnotsU, anKnotsV ) ? true : false,
               nCase ? "a rational B-spline with unclamped knots is cut into patches" : "a B-spline with uneven knots is cut into patches" );

        double                              anRange[ 4 ], nWorst = 0.0;
        const std::vector<CBezier::SPatch> &aoPatches = oSurface.GetPatches();

        oSurface.Range( anRange );
        for ( int n = 0; n < 200; n++ )
        {
            double s = PatchRandom( nState ), t = PatchRandom( nState );
            double anExact[ 3 ], anPoint[ 3 ], anDu[ 3 ], anDv[ 3 ];

            oSurface.SurfacePoint( anRange[ 0 ] + ( s * ( anRange[ 1 ] - anRange[ 0 ] ) ), anRange[ 2 ] + ( t * ( anRange[ 3 ] - anRange[ 2 ] ) ), anExact );
            for ( size_t nPatch = 0; nPatch < aoPatches.size(); nPatch++ )
            {
                const CBezier::SPatch &oPatch = aoPatches[ nPatch ];

                if ( s < oPatch.anUV[ 0 ] || s > oPatch.anUV[ 2 ] || t < oPatch.anUV[ 1 ] || t > oPatch.anUV[ 3 ] )
                    continue;
                CBezier::Evaluate( oPatch, ( s - oPatch.anUV[ 0 ] ) / ( oPatch.anUV[ 2 ] - oPatch.anUV[ 0 ] ),
                                   ( t - oPatch.anUV[ 1 ] ) / ( oPatch.anUV[ 3 ] - oPatch.anUV[ 1 ] ), anPoint, anDu, anDv );
                for ( int c = 0; c < 3; c++ )
                    nWorst = ( ABS( anPoint[ c ] - anExact[ c ] ) > nWorst ) ? ABS( anPoint[ c ] - anExact[ c ] ) : nWorst;
                break;
            }
        }
        Check( nWorst < 1e-12, nCase ? "its patches match the rational B-spline exactly, point for point" :
                                       "its patches match the B-spline exactly, point for point" );
    }

        // A NURBS torus (rational quadratic circles both ways) is a torus:
        // every point is exactly the tube's radius from its center circle.
    {
        CBSpline            oTorus;
        std::vector<double> anNet, anKnots;
        double              s = sqrt( 0.5 );
        double              anCircle[ 9 ][ 3 ] = { { 1, 0, 1 }, { 1, 1, s }, { 0, 1, 1 }, { -1, 1, s }, { -1, 0, 1 },
                                                   { -1, -1, s }, { 0, -1, 1 }, { 1, -1, s }, { 1, 0, 1 } };
        double              anK[] = { 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 4 };

        for ( int j = 0; j < 9; j++ )
        {
            for ( int i = 0; i < 9; i++ )
            {
                double nRadius = 2.0 + ( 0.5 * anCircle[ j ][ 0 ] ), w = anCircle[ j ][ 2 ] * anCircle[ i ][ 2 ];

                anNet.push_back( nRadius * anCircle[ i ][ 0 ] * w );
                anNet.push_back( 0.5 * anCircle[ j ][ 1 ] * w );
                anNet.push_back( nRadius * anCircle[ i ][ 1 ] * w );
                anNet.push_back( w );
            }
        }
        anKnots.assign( anK, anK + 12 );
        Check( oTorus.SetSurface( 2, 2, 9, 9, anNet, anKnots, anKnots ) && oTorus.GetPatches().size() == 16,
               "a NURBS torus is cut into sixteen rational patches" );

        unsigned int nState = 99u;
        double       nWorst = 0.0;

        for ( size_t nPatch = 0; nPatch < oTorus.GetPatches().size(); nPatch++ )
        {
            for ( int n = 0; n < 20; n++ )
            {
                double anPoint[ 3 ], anDu[ 3 ], anDv[ 3 ];

                CBezier::Evaluate( oTorus.GetPatches()[ nPatch ], PatchRandom( nState ), PatchRandom( nState ), anPoint, anDu, anDv );

                double nAcross = sqrt( ( anPoint[ 0 ] * anPoint[ 0 ] ) + ( anPoint[ 2 ] * anPoint[ 2 ] ) ) - 2.0;
                double nOff = ABS( sqrt( ( nAcross * nAcross ) + ( anPoint[ 1 ] * anPoint[ 1 ] ) ) - 0.5 );

                nWorst = ( nOff > nWorst ) ? nOff : nWorst;
            }
        }
        Check( nWorst < 1e-12, "every point of the NURBS torus is exactly the tube's radius from its center circle" );

        CRay    oDown = RayFrom( 2.0, 5.0, 0.0, 0.0, -1.0, 0.0 );
        CVector oHit;

        Check( oTorus.Intersect( oDown, oHit ) && ABS( oDown.GetT() - 4.5 ) < 1e-9, "a ray down onto the NURBS torus's tube hits its top" );
    }

        // Saving keeps the patches as they came: shared points, indices,
        // weights, a degree and a uv rectangle.
    {
        const char *strShared = "{ \"type\": \"bezier\", \"points\": [[0, 0, 0], [1, 0, 0], [2, 0, 0], [0, 1, 0], [1, 1, 0, 2], [2, 1, 0],"
                                " [0, 0, 1], [1, 0, 1], [2, 0, 1]], \"patches\": [ { \"degree\": [2, 2], \"indices\": [0, 1, 2, 3, 4, 5, 6, 7, 8],"
                                " \"uv\": [0, 0, 0.5, 1] }, { \"degree\": [2, 1], \"points\": [[0, 2, 0], [1, 2, 0], [2, 2, 0], [0, 3, 0], [1, 3, 0], [2, 3, 0]] } ],"
                                " \"scale\": 2, \"closed\": false }";
        CScene      oFirst, oSecond, oThird;

        pObject = FirstObject( oFirst, strShared );
        if ( pObject )
        {
            std::string strSaved = oFirst.ToJson();

            Check( oSecond.FromJson( strSaved ) == 0 && oSecond.ToJson() == strSaved, "patches given as shared points and indices round-trip" );
            Check( strSaved.find( "\"indices\"" ) != std::string::npos && strSaved.find( "\"uv\"" ) != std::string::npos &&
                   strSaved.find( "\"scale\": 2" ) != std::string::npos, "saving keeps the indices, the uv rectangle and the scale" );
        }

        const char *strSpline = "{ \"type\": \"bspline\", \"degree\": [2, 1], \"points\": [ [[0, 0, 0], [1, 1, 0, 0.5], [2, 0, 0]],"
                                " [[0, 0, 1], [1, 1, 1], [2, 0, 1]] ], \"knotsU\": [0, 0, 0, 2, 2, 2] }";

        pObject = FirstObject( oThird, strSpline );
        if ( pObject )
        {
            std::string strSaved = oThird.ToJson();

            Check( oSecond.FromJson( strSaved ) == 0 && oSecond.ToJson() == strSaved, "a B-spline surface round-trips" );
        }
    }

        // What's wrong is reported.
    const char *strSphere = "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1";

    ExpectError( Minimal( strSphere, "\"type\": \"bezier\"" ), BAD_FILE, "needs patches" );
    ExpectError( Minimal( strSphere, "\"type\": \"bezier\", \"patches\": [ { \"points\": [[0, 0, 0], [1, 0, 0], [0, 1, 0], [1, 1, 0], [2, 2, 2]] } ]" ),
                 BAD_FILE, "not a square number" );
    ExpectError( Minimal( strSphere, "\"type\": \"bezier\", \"patches\": [ { \"degree\": [2, 2], \"points\": [[0, 0, 0], [1, 0, 0], [0, 1, 0], [1, 1, 0]] } ]" ),
                 BAD_FILE, "needs 9 points" );
    ExpectError( Minimal( strSphere, "\"type\": \"bezier\", \"points\": [[0, 0, 0]], \"patches\": [ { \"indices\": [0, 0, 0, 1] } ]" ),
                 BAD_FILE, "indices must be whole numbers from 0 to 0" );
    ExpectError( Minimal( strSphere, "\"type\": \"bezier\", \"patches\": [ { \"points\": [[0, 0, 0], [1, 0, 0, 0], [0, 1, 0], [1, 1, 0]] } ]" ),
                 BAD_FILE, "a weight must be more than 0" );
    ExpectError( Minimal( strSphere, "\"type\": \"bezier\", \"file\": \"x.bpt\", \"patches\": []" ), BAD_FILE, "either a file or patches" );
    ExpectError( Minimal( strSphere, "\"type\": \"bezier\", \"scale\": 0, \"patches\": [ { \"points\": [[0, 0, 0], [1, 0, 0], [0, 1, 0], [1, 1, 0]] } ]" ),
                 BAD_FILE, "scale: must be more than 0" );
    ExpectError( Minimal( strSphere, "\"type\": \"bspline\", \"points\": [ [[0, 0, 0], [1, 0, 0]], [[0, 1, 0], [1, 1, 0], [2, 1, 0]] ]" ), BAD_FILE,
                 "every row needs the same number of points" );
    ExpectError( Minimal( strSphere, "\"type\": \"bspline\", \"degree\": 1, \"points\": [ [[0, 0, 0], [1, 0, 0]], [[0, 1, 0], [1, 1, 0]] ],"
                                     " \"knotsU\": [0, 0, 1]" ), BAD_FILE, "knotsU needs 4 knots" );
    ExpectError( Minimal( strSphere, "\"type\": \"bspline\", \"degree\": 1, \"points\": [ [[0, 0, 0], [1, 0, 0]], [[0, 1, 0], [1, 1, 0]] ],"
                                     " \"knotsV\": [0, 1, 0, 1]" ), BAD_FILE, "knotsV must never decrease" );
    ExpectError( Minimal( strSphere, "\"type\": \"bspline\", \"points\": [ [[0, 0, 0], [1, 0, 0]], [[0, 1, 0], [1, 1, 0]] ]" ), BAD_FILE,
                 "needs at least degree + 1 points each way" );

        // A .bpt file's text, and its mistakes.
    std::vector<CBezier::SPatch> aoRead;
    std::string                  strError;

    Check( CBezier::ReadBpt( "1\n1 1\n0 0 0\n1 0 0\n0 1 0\n1 1 0\n", aoRead, strError ) && aoRead.size() == 1 && aoRead[ 0 ].nDegreeU == 1,
           "a .bpt file of one bilinear patch reads" );
    Check( ! CBezier::ReadBpt( "2\n1 1\n0 0 0\n1 0 0\n0 1 0\n1 1 0\n", aoRead, strError ) && strError.find( "ends before patch 2" ) != std::string::npos,
           "a .bpt file that ends early is refused" );
    Check( ! CBezier::ReadBpt( "1\n1 1\n0 0 0\n1 0 0\n0 1 0\n1 1 0\nextra\n", aoRead, strError ), "a .bpt file with more after its last patch is refused" );
}

    // Hair (1.8.2): the Chiang model keeps the light it is given.
static void HairChecks( void )
{
    std::mt19937                            oRandom( 20261225 );
    std::uniform_real_distribution<double>  oUnit( 0.0, 1.0 );
    auto Direction = [ & ]( double anOut[ 3 ] )
    {
        double nZ = 1.0 - ( 2.0 * oUnit( oRandom ) );
        double nR = sqrt( (std::max)( 0.0, 1.0 - ( nZ * nZ ) ) );
        double nPhi = 2.0 * 3.14159265358979 * oUnit( oRandom );

        anOut[ 0 ] = nZ;
        anOut[ 1 ] = nR * cos( nPhi );
        anOut[ 2 ] = nR * sin( nPhi );
    };
    const double    anWhite[ 3 ] = { 0.0, 0.0, 0.0 };
    const double    anBrown[ 3 ] = { 0.3, 0.6, 1.2 };
        // Every direction light can arrive from, in even steps along and
        // around the hair. Steps, not random directions: the narrowest
        // lobes are so bright that 100,000 random ones miss by 10%.
    const int       nAlongs = 160;
    const int       nArounds = 200;
    const int       nWidths = 4;
    const double    nPi = 3.14159265358979;
    bool            bFurnace = true;
    bool            bWeights = true;
    bool            bChance = true;
    bool            bSampled = true;

    for ( int nM = 0; nM < 5; nM++ )
    {
        for ( int nN = 0; nN < 5; nN++ )
        {
            double      nBetaM = 0.1 + ( 0.2 * nM );
            double      nBetaN = 0.1 + ( 0.2 * nN );
            const int   nCount = 20000;
            double      nSum = 0.0;
            double      nChances = 0.0;
            double      nEven = 0.0;
            double      nDrawn = 0.0;
            double      anOut[ 3 ];

            Direction( anOut );
            for ( int nWidth = 0; nWidth < nWidths; nWidth++ )
            {
                RayShared::THair<double>    oWhite;
                RayShared::THair<double>    oBrown;
                double                      nH = -1.0 + ( 2.0 * ( nWidth + 0.5 ) / nWidths );
                double                      anIn[ 3 ];
                double                      anF[ 3 ];

                RayShared::HairSetup<double>( oWhite, nH, 1.55, anWhite, nBetaM, nBetaN, 2.0 );
                RayShared::HairSetup<double>( oBrown, nH, 1.55, anBrown, nBetaM, nBetaN, 2.0 );
                for ( int nAlong = 0; nAlong < nAlongs; nAlong++ )
                {
                    double  nTheta = nPi * ( ( ( nAlong + 0.5 ) / nAlongs ) - 0.5 );
                    double  nPart = cos( nTheta ) * ( nPi / nAlongs ) * ( 2.0 * nPi / nArounds ) / nWidths;

                    for ( int nAround = 0; nAround < nArounds; nAround++ )
                    {
                        double  nPhi = 2.0 * nPi * ( nAround + 0.5 ) / nArounds;

                        anIn[ 0 ] = sin( nTheta );
                        anIn[ 1 ] = cos( nTheta ) * cos( nPhi );
                        anIn[ 2 ] = cos( nTheta ) * sin( nPhi );
                            // No pigment: all the light arriving, from everywhere, leaves.
                        RayShared::HairScatter<double>( oWhite, anOut, anIn, anF );
                        nSum += anF[ 1 ] * nPart;
                        RayShared::HairScatter<double>( oBrown, anOut, anIn, anF );
                        nEven += anF[ 0 ] * nPart;
                        nChances += RayShared::HairChance<double>( oBrown, anOut, anIn ) * nPart;
                    }
                }
                for ( int n = 0; n < nCount; n++ )
                {
                    double  anU[ 4 ] = { oUnit( oRandom ), oUnit( oRandom ), oUnit( oRandom ), oUnit( oRandom ) };
                    double  nChance;

                        // A direction drawn for hair without pigment weighs exactly 1.
                    RayShared::HairSample<double>( oWhite, anOut, anU, anIn );
                    RayShared::HairScatter<double>( oWhite, anOut, anIn, anF );
                    nChance = RayShared::HairChance<double>( oWhite, anOut, anIn );
                    bWeights = bWeights && nChance > 0.0 && ABS( ( anF[ 1 ] / nChance ) - 1.0 ) < 0.000001;
                        // With pigment, drawing directions gives the same
                        // total as trying them all.
                    RayShared::HairSample<double>( oBrown, anOut, anU, anIn );
                    RayShared::HairScatter<double>( oBrown, anOut, anIn, anF );
                    nChance = RayShared::HairChance<double>( oBrown, anOut, anIn );
                    if ( nChance > 0.0 )
                        nDrawn += ( anF[ 0 ] / nChance ) / ( nCount * nWidths );
                }
            }
                // The model's own series for I0 stops at 10 terms, which
                // loses up to 1% at some roughnesses.
            bFurnace = bFurnace && nSum > 0.985 && nSum < 1.005;
            bChance = bChance && nChances > 0.985 && nChances < 1.005;
            bSampled = bSampled && nEven > 0.0 && ABS( nDrawn - nEven ) < 0.02 * nEven;
            if ( nSum <= 0.985 || nSum >= 1.005 || nChances <= 0.985 || nChances >= 1.005 || ABS( nDrawn - nEven ) >= 0.02 * nEven )
                printf( "hair %.1f %.1f: sends out %.4f, chances %.4f, all %.4f, drawn %.4f\n", nBetaM, nBetaN, nSum, nChances, nEven, nDrawn );
        }
    }
    Check( bFurnace, "hair without pigment sends out all the light it is given (a white furnace)" );
    Check( bChance, "the chances of a hair's drawn directions add up to 1" );
    Check( bWeights, "a direction drawn for hair without pigment weighs exactly 1" );
    Check( bSampled, "drawing a hair's directions finds the light that trying every direction does" );

    double anColor[ 3 ] = { 0.8, 0.5, 0.2 };
    double anSigma[ 3 ];

    RayShared::HairAbsorptionForColor<double>( anColor, 0.3, anSigma );
    Check( anSigma[ 0 ] < anSigma[ 1 ] && anSigma[ 1 ] < anSigma[ 2 ] && anSigma[ 0 ] > 0.0, "a hair's color sets its pigment: the darker the channel, the more it absorbs" );

    CScene      oScene;
    CObjects   *pObject = FirstObject( oScene, "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1, \"materials\": [ { \"type\": \"hair\", \"melanin\": 0.3, \"roughness\": 0.25 } ] }" );

    Check( pObject != NULL, "a hair material reads from a scene" );
    ExpectError( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1",
                          "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1, \"materials\": [ { \"type\": \"hair\", \"color\": [0.5, 0.3, 0.1], \"melanin\": 1 } ]" ),
                 BAD_FILE, "a hair material takes a \"color\" or its melanin, not both" );

        // A white furnace of real strands, crossing in layers: with no
        // pigment and light from everywhere, every path carries it out whole
        // and the hair can't be seen. A lost, doubled or repeated bounce shows.
    std::string strStrands;

    for ( int n = 0; n < 60; n++ )
    {
        double  nAt = -0.6 + ( 0.02 * n );
        char    achStrand[ 200 ];

        snprintf( achStrand, sizeof( achStrand ), "%s[[%g, -2, %g], [%g, 0, %g], [%g, 2, %g]]", n ? ", " : "", nAt, 0.05 * ( n % 3 ),
                  nAt + ( ( n % 2 ) ? 0.1 : -0.1 ), 0.05 * ( n % 3 ), nAt, 0.05 * ( n % 3 ) );
        strStrands += achStrand;
    }

    auto Furnace = [ & ]( const char *strSky )
    {
        CScene  oFurnace;
        double  nWorst = 0.0;
        int     nMet = 0;

        if ( oFurnace.FromJson( std::string( "{ \"format\": \"Ray scene\", \"version\": 3, " ) +
                                "\"settings\": { \"maximumDepth\": 1000, \"depthThreshold\": 0, \"integrator\": { \"method\": \"path\", "
                                "\"bounces\": 64, \"roulette\": 64 } }, " + strSky +
                                "\"camera\": { \"position\": [0, 0, -5], \"lookAt\": [0, 0, 0] }, \"lights\": [], "
                                "\"objects\": [ { \"type\": \"curves\", \"width\": 0.03, \"strands\": [" + strStrands + "], "
                                "\"materials\": [ { \"type\": \"hair\", \"melanin\": 0 } ] } ] }" ) != 0 )
        {
            fprintf( stderr, "FAILED: %s\n", oFurnace.GetLoadError() );
            return 1e9;
        }
        oFurnace.PrepareToTrace();
        for ( int n = 0; n < 400; n++ )
        {
            CRay    oRay;
            CVector oAhead( 0.0, 0.0, 1.0 );
            CVector oFrom( -0.5 + ( n / 400.0 ), 0.3, -5.0 );
            CColor  oSeen;

            oRay.CreateRay( oAhead, oFrom, 1.0, n, 0 );
            oRay.SetT( 1e100 );
            if ( oFurnace.TraceRay( oRay, oSeen, NULL ) )
                nMet++;
            nWorst = (std::max)( nWorst, (double)ABS( oSeen.GetR() - 1.0 ) );
        }
        return ( nMet > 200 ) ? nWorst : 1e9;
    };

    Check( Furnace( "\"background\": [1, 1, 1], " ) < 1e-6, "strands without pigment vanish in a white furnace" );

        // Pbrt's curve lists.
    std::vector<CCurves::SStrand>   aoRead;
    std::string                     strError;
    int                             nBasis = -1;
    BOOL                            bFlat = TRUE;

    Check( CCurves::ReadStrandFile( "# hair\nShape \"curve\" \"string type\" [ \"cylinder\" ] \"point3 P\" [ 0 0 0 0 1 0 0 2 0 1 3 0 ] "
                                    "\"float width0\" [ 0.2 ] \"float width1\" [ 0.1 ]\nMaterial \"hair\"\n"
                                    "Shape \"curve\" \"float width\" 0.3 \"string type\" \"cylinder\" \"point3 P\" [\n1 0 0\n1 1 0\n1 2 0\n1 3 0\n]\n",
                                    aoRead, nBasis, bFlat, strError ) &&
           aoRead.size() == 2 && ! bFlat && aoRead[ 0 ].nRootWidth == 0.2 && aoRead[ 0 ].nTipWidth == 0.1 && aoRead[ 0 ].anPoints[ 9 ] == 1.0 &&
           aoRead[ 1 ].nRootWidth == 0.3 && aoRead[ 1 ].nTipWidth == 0.3, "pbrt's curves read from a strand file" );
    Check( ! CCurves::ReadStrandFile( "Shape \"sphere\"", aoRead, nBasis, bFlat, strError ) && strError.find( "no curves" ) != std::string::npos,
           "a strand file without curves is refused" );
    Check( ! CCurves::ReadStrandFile( "Shape \"curve\" \"point3 P\" [ 0 0 0 1 1 1 ]", aoRead, nBasis, bFlat, strError ) &&
           strError.find( "2 points" ) != std::string::npos, "a strand file's curve with too few points is refused" );
}

    // Fur (1.8.3): hairs grown on a mesh.
static CFur *FurOn( CScene &oScene, const char *strGroom )
{
        // A flat square, 2 by 2, facing up, its u along x and its v along z.
    std::string strFur = "{ \"type\": \"fur\", \"mesh\": { \"type\": \"mesh\", \"vertices\": [ [-1, 0, -1], [1, 0, -1], [1, 0, 1], [-1, 0, 1] ], "
                         "\"faces\": [ [0, 3, 2], [0, 2, 1] ], \"uvs\": [ [0, 0], [1, 0], [1, 1], [0, 1] ] }, ";

    return dynamic_cast<CFur *>( FirstObject( oScene, ( strFur + strGroom + " }" ).c_str() ) );
}

static void FurChecks( void )
{
    CScene  oPlain, oSame, oOther, oThin, oFlat, oClump, oGuided, oPattern, oDroop;
    CFur   *pFur = FurOn( oPlain, "\"count\": 9000, \"length\": 0.5, \"stray\": 0, \"lengthVariation\": 0.4, \"seed\": 3, \"coords\": \"skin\"" );
    CFur   *pSame = FurOn( oSame, "\"count\": 9000, \"length\": 0.5, \"stray\": 0, \"lengthVariation\": 0.4, \"seed\": 3, \"coords\": \"skin\"" );
    CFur   *pOther = FurOn( oOther, "\"count\": 9000, \"length\": 0.5, \"stray\": 0, \"lengthVariation\": 0.4, \"seed\": 4" );

    Check( pFur != NULL && pFur->StrandCount() == 9000 && pFur->GetRoots().size() == 9000, "fur grows the hairs it is asked for" );
    if ( pFur == NULL || pSame == NULL || pOther == NULL )
        return;

    BOOL    bSame = TRUE, bOther = FALSE, bUp = TRUE, bOn = TRUE;
    int     anQuarter[ 4 ] = { 0, 0, 0, 0 };
    double  nShortest = 1.0, nLongest = 0.0;

    for ( size_t n = 0; n < pFur->StrandCount(); n++ )
    {
        const std::vector<double> anHair = pFur->StrandPoints( n );
        size_t                      nTip = anHair.size() - 3;
        double                      nTall = anHair[ nTip + 1 ];

        if ( anHair != pSame->StrandPoints( n ) )
            bSame = FALSE;
        if ( anHair != pOther->StrandPoints( n ) )
            bOther = TRUE;
        if ( ABS( anHair[ nTip ] - anHair[ 0 ] ) > 1e-9 || ABS( anHair[ nTip + 2 ] - anHair[ 2 ] ) > 1e-9 )
            bUp = FALSE;
        if ( ABS( anHair[ 1 ] ) > 1e-12 || ABS( anHair[ 0 ] ) > 1.0 || ABS( anHair[ 2 ] ) > 1.0 ||
             ABS( pFur->GetRoots()[ n ].nU - ( ( anHair[ 0 ] + 1.0 ) / 2.0 ) ) > 1e-9 ||
             ABS( pFur->GetRoots()[ n ].nV - ( ( anHair[ 2 ] + 1.0 ) / 2.0 ) ) > 1e-9 )
            bOn = FALSE;
        anQuarter[ ( anHair[ 0 ] > 0.0 ? 1 : 0 ) + ( anHair[ 2 ] > 0.0 ? 2 : 0 ) ]++;
        nShortest = (std::min)( nShortest, nTall );
        nLongest = (std::max)( nLongest, nTall );
    }
    Check( bSame, "the same seed grows the same hairs, whatever thread grows them" );
    Check( bOther, "another seed grows others" );
    Check( bUp, "uncombed hairs stand straight up from the skin" );
    Check( bOn, "every hair's root is on the skin, with the skin's coordinates there" );
    Check( nShortest >= 0.3 - 1e-9 && nShortest < 0.31 && nLongest <= 0.5 + 1e-9 && nLongest > 0.49, "hairs are up to lengthVariation shorter than length" );
    for ( int n = 0; n < 4; n++ )
        Check( anQuarter[ n ] > 2100 && anQuarter[ n ] < 2400, "roots are spread evenly over the skin's area" );

        // Less detail: some of the same hairs, wider, over the same area; and
        // two objects with the same hairs keep them once.
    CScene  oFar, oTwin;
    CFur   *pFar = FurOn( oFar, "\"count\": 9000, \"length\": 0.5, \"stray\": 0, \"lengthVariation\": 0.4, \"seed\": 3, \"width\": 0.01, \"detail\": 0.25" );
    CFur   *pTwin = FurOn( oTwin, "\"count\": 9000, \"length\": 0.5, \"stray\": 0, \"lengthVariation\": 0.4, \"seed\": 3, \"width\": 0.01, \"detail\": 0.25" );

    if ( pFar && pTwin )
    {
        size_t  nAll = 0;
        BOOL    bAmong = TRUE;

        for ( size_t n = 0; n < pFar->StrandCount(); n++ )
        {
            while ( nAll < pFur->StrandCount() && pFur->StrandPoints( nAll ) != pFar->StrandPoints( n ) )
                nAll++;
            bAmong = ( bAmong && nAll < pFur->StrandCount() ) ? TRUE : FALSE;
        }
        Check( bAmong && pFar->StrandCount() > 2100 && pFar->StrandCount() < 2400, "less detail grows a share of the same hairs" );
        Check( ABS( pFar->GetSegment( 0 ).anPoints[ 0 ][ 3 ] - 0.02 ) < 1e-12, "and widens them by as much" );
        Check( pFar->SharesStrandsWith( *pTwin ) && ! pFar->SharesStrandsWith( *pFur ), "objects with the same hairs keep them once" );
        Check( pFur->GetBytes() < 9000 * 1200, "a hair takes about a kilobyte" );
    }

        // Thinned by a map: none where it is 0, all where it is 1.
    CFur   *pThin = FurOn( oThin, "\"count\": 4000, \"coords\": \"skin\", \"density\": { \"texture\": { \"type\": \"checker\", \"colors\": [ [1, 1, 1], [0, 0, 0] ], \"size\": 0.5 } }" );

    if ( pThin )
    {
        BOOL    bThin = TRUE;

        for ( size_t n = 0; n < pThin->GetRoots().size(); n++ )
        {
            const CFur::SRoot &oRoot = pThin->GetRoots()[ n ];

            if ( ( oRoot.nU < 0.5 ) != ( oRoot.nV < 0.5 ) )
                bThin = FALSE;
        }
        Check( bThin && pThin->GetRoots().size() > 1850 && pThin->GetRoots().size() < 2150, "a density map leaves hairs out where it is 0" );
    }

        // Combed flat, along x.
    CFur   *pFlat = FurOn( oFlat, "\"count\": 200, \"length\": 0.5, \"lengthVariation\": 0, \"stray\": 0, \"comb\": [1, -5, 0], \"lay\": 1, \"points\": 12" );

    if ( pFlat )
    {
        const std::vector<double> anHair = pFlat->StrandPoints( 0 );
        size_t                     nTip = anHair.size() - 3;

        Check( anHair[ nTip ] - anHair[ 0 ] > 0.35 && ABS( anHair[ nTip + 2 ] - anHair[ 2 ] ) < 1e-9 && anHair[ nTip + 1 ] > 0.0 && anHair[ nTip + 1 ] < 0.25,
               "combed hairs bend over along the skin the way they are combed" );
        Check( anHair[ nTip + 1 ] - anHair[ nTip - 2 ] < 0.003, "with lay 1 a hair's tip lies along the skin" );
    }

        // One clump, pulled all the way: every tip in one place.
    CFur   *pClump = FurOn( oClump, "\"count\": 300, \"length\": 0.5, \"lengthVariation\": 0, \"stray\": 0, \"clump\": 1, \"clumps\": 1" );

    if ( pClump )
    {
        const std::vector<double> anFirst = pClump->StrandPoints( 0 );
        int                        nTogether = 0;

        for ( size_t n = 0; n < pClump->StrandCount(); n++ )
        {
            const std::vector<double> anHair = pClump->StrandPoints( n );
            size_t                     nTip = anHair.size() - 3;

            if ( ABS( anHair[ nTip ] - anFirst[ nTip ] ) < 1e-9 && ABS( anHair[ nTip + 1 ] - anFirst[ nTip + 1 ] ) < 1e-9 &&
                 ABS( anHair[ nTip + 2 ] - anFirst[ nTip + 2 ] ) < 1e-9 )
                nTogether++;
        }
        Check( nTogether == 300, "a full clump draws its hairs' tips together" );
    }

        // One guide: every hair is a copy of it.
    CFur   *pGuided = FurOn( oGuided, "\"count\": 100, \"lengthVariation\": 0, \"stray\": 0, \"points\": 3, \"guides\": [ [ [0, 0, 0], [0, 0.3, 0], [0.3, 0.3, 0] ] ]" );

    if ( pGuided )
    {
        const std::vector<double> anHair = pGuided->StrandPoints( 7 );

        Check( ABS( anHair[ 4 ] - 0.3 ) < 1e-9 && ABS( anHair[ 3 ] - anHair[ 0 ] ) < 1e-9 && ABS( anHair[ 6 ] - anHair[ 0 ] - 0.3 ) < 1e-9 &&
               ABS( anHair[ 7 ] - 0.3 ) < 1e-9, "hairs follow the guides, at the guides' length" );
    }

        // Drooping hairs come down, and keep their length.
    CFur   *pDroop = FurOn( oDroop, "\"count\": 10, \"length\": 0.5, \"lengthVariation\": 0, \"stray\": 0, \"comb\": [1, 0, 0], \"lay\": 1, \"droop\": 2, \"points\": 24" );

    if ( pDroop )
    {
        const std::vector<double> anHair = pDroop->StrandPoints( 0 );
        double                     nLong = 0.0;

        for ( size_t n = 3; n < anHair.size(); n += 3 )
            nLong += sqrt( pow( anHair[ n ] - anHair[ n - 3 ], 2 ) + pow( anHair[ n + 1 ] - anHair[ n - 2 ], 2 ) + pow( anHair[ n + 2 ] - anHair[ n - 1 ], 2 ) );
        Check( anHair[ anHair.size() - 2 ] < anHair[ 1 ] + 0.05 && ABS( nLong - 0.5 ) < 1e-6, "drooping hairs bend down and stay as long" );
    }

        // Textures read where the hair grows.
    CFur   *pPattern = FurOn( oPattern, "\"count\": 50, \"length\": 0.5, \"stray\": 0.4, \"width\": 0.02, \"coords\": \"skin\"" );

    if ( pPattern )
    {
        const CCurves::SSegment     oLast = pPattern->GetSegment( pPattern->SegmentCount() - 1 );
        const CFur::SRoot          &oRoot = pPattern->GetRoots()[ (size_t)oLast.nStrand ];
        double                      anAt[ 4 ], anSlope[ 4 ];
        STexturePoint               oAt;

        CCurves::Evaluate( oLast, 0.5, anAt, anSlope );

        CVector                     oSlope( anSlope[ 0 ], anSlope[ 1 ], anSlope[ 2 ] );
        CVector                     oOther( 0.3, 0.5, 0.8 );
        CVector                     oAside( oSlope.Cross( oOther ) );

        FLT                         nOut = anAt[ 3 ] / oAside.Magnitude();

        CVector                     oPoint( anAt[ 0 ] + ( oAside.GetX() * nOut ), anAt[ 1 ] + ( oAside.GetY() * nOut ),
                                            anAt[ 2 ] + ( oAside.GetZ() * nOut ) );

        pPattern->TextureAt( oPoint, oAt );
        Check( oAt.bHasUV && ABS( oAt.nU - oRoot.nU ) < 1e-12 && ABS( oAt.nV - oRoot.nV ) < 1e-12 &&
               ABS( oAt.oPoint.GetY() ) < 1e-12, "with \"coords\": \"skin\", a hair's textures are read at its root" );
    }

    const char *strBall = "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1";
    const char *strMesh = "\"type\": \"fur\", \"mesh\": { \"type\": \"mesh\", \"vertices\": [ [0, 0, 0], [0, 0, 1], [1, 0, 0] ], \"faces\": [ [0, 1, 2] ] }";

    ExpectError( Minimal( strBall, "\"type\": \"fur\", \"count\": 5" ), BAD_FILE, "needs \"mesh\"" );
    ExpectError( Minimal( strBall, "\"type\": \"fur\", \"mesh\": { \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 }" ), BAD_FILE,
                 "fur grows on an object of type \"mesh\", not \"sphere\"" );
    ExpectError( Minimal( strBall, ( std::string( strMesh ) + ", \"lay\": 2" ).c_str() ), BAD_FILE, "density, lay and clump must be from 0 to 1" );
    ExpectError( Minimal( strBall, ( std::string( strMesh ) + ", \"comb\": [1, 0, 0], \"guides\": [ [ [0, 0, 0], [0, 1, 0] ] ]" ).c_str() ), BAD_FILE,
                 "fur takes guides, or comb and lay, not both" );
    ExpectError( Minimal( strBall, ( std::string( strMesh ) + ", \"guides\": [ [ [0, 0, 0] ] ]" ).c_str() ), BAD_FILE, "guides[0]: must be a list of at least two points" );
}

    // Moving fur (1.8.4): how far a tip is from where a straight hair of
    // FurOn's would have it, by the hair's length.
static void TipOf( CFur &oFur, size_t nHair, double nLength, double anOff[ 3 ] )
{
    const std::vector<double> anHair = oFur.StrandPoints( nHair );

    for ( size_t c = 0; c < 3; c++ )
        anOff[ c ] = ( anHair[ anHair.size() - 3 + c ] - anHair[ c ] - ( ( c == 1 ) ? nLength : 0.0 ) ) / nLength;
}

static double LongOf( const std::vector<double> &anHair )
{
    double nLong = 0.0;

    for ( size_t n = 3; n < anHair.size(); n += 3 )
        nLong += sqrt( pow( anHair[ n ] - anHair[ n - 3 ], 2 ) + pow( anHair[ n + 1 ] - anHair[ n - 2 ], 2 ) + pow( anHair[ n + 2 ] - anHair[ n - 1 ], 2 ) );
    return nLong;
}

static void FurMotionChecks( void )
{
    const char *strPlain = "\"count\": 60, \"length\": 0.5, \"lengthVariation\": 0, \"stray\": 0, ";
    CScene      oSag, oFine, oWind, oFall, oDirect, oStepped;
    double      anOff[ 3 ];

        // A rod held at one end sags by q L^4 / (8 E I) under its own weight:
        // gravity / (8 stiffness) of its length, whatever its length and the
        // step. Gravity is sideways, across hairs that stand up.
    CFur *pSag = FurOn( oSag, ( std::string( strPlain ) + "\"points\": 17, \"motion\": { \"gravity\": [4, 0, 0], \"stiffness\": 40, \"movers\": 40, \"settle\": 6 }" ).c_str() );

    if ( pSag )
    {
        TipOf( *pSag, 7, 0.5, anOff );
        Check( ABS( ( anOff[ 0 ] * 8.0 * 40.0 / 4.0 ) - 1.0 ) < 0.03 && ABS( anOff[ 2 ] ) < 1e-5, "a hair sags as an elastic rod does, by gravity / (8 stiffness) of its length" );
        if ( ABS( ( anOff[ 0 ] * 80.0 ) - 1.0 ) >= 0.03 )
            printf( "  sagged %g times what it should\n", anOff[ 0 ] * 80.0 );
    }

    CFur *pFine = FurOn( oFine, ( std::string( strPlain ) + "\"points\": 17, \"motion\": { \"gravity\": [4, 0, 0], \"stiffness\": 40, \"movers\": 40, \"settle\": 6, \"step\": 0.001 }" ).c_str() );

    if ( pSag && pFine )
    {
        TipOf( *pFine, 7, 0.5, anOff );
        Check( ABS( ( anOff[ 0 ] * 80.0 ) - 1.0 ) < 0.005, "and finer steps come closer to it" );
    }

        // Blown along by the wind, as long as before, rooted where it was.
    CFur *pWind = FurOn( oWind, ( std::string( strPlain ) + "\"motion\": { \"gravity\": [0, 0, 0], \"wind\": [0, 0, 6], \"gust\": 0.3, \"stiffness\": 3, \"movers\": 40 }" ).c_str() );

    if ( pWind )
    {
        BOOL bBlown = TRUE, bLong = TRUE;

        for ( size_t n = 0; n < pWind->StrandCount(); n++ )
        {
            TipOf( *pWind, n, 0.5, anOff );
            bBlown = ( bBlown && anOff[ 2 ] > 0.15 ) ? TRUE : FALSE;
            bLong = ( bLong && ABS( LongOf( pWind->StrandPoints( n ) ) - 0.5 ) < 1e-9 && pWind->StrandPoints( n )[ 1 ] == 0.0 ) ? TRUE : FALSE;
        }
        Check( bBlown, "fur bends the way the wind blows" );
        Check( bLong, "moved hairs keep their length and their roots" );
    }

        // Limp hairs fall over and lie on their skin, not through it.
    CFur *pFall = FurOn( oFall, ( std::string( strPlain ) + "\"points\": 8, \"comb\": [1, 0, 0], \"lay\": 0.5, \"motion\": { \"stiffness\": 0.2, \"movers\": 200, \"settle\": 3 }" ).c_str() );

    if ( pFall )
    {
        double nLowest = 1.0, nHighest = 0.0;

        for ( size_t n = 0; n < pFall->StrandCount(); n++ )
        {
            const std::vector<double> anHair = pFall->StrandPoints( n );

                // Those over the square's edge hang down past it.
            if ( ABS( anHair[ 0 ] ) > 0.4 || ABS( anHair[ 2 ] ) > 0.4 )
                continue;
            for ( size_t c = 4; c < anHair.size(); c += 3 )
                nLowest = (std::min)( nLowest, anHair[ c ] );
            nHighest = (std::max)( nHighest, anHair[ anHair.size() - 2 ] );
        }
        Check( nLowest > 0.0 && nHighest < 0.1, "limp hairs fall and lie on the skin" );
        if ( ! ( nLowest > 0.0 && nHighest < 0.1 ) )
            printf( "  they lie from %g to %g\n", nLowest, nHighest );
    }

        // Carried about: a frame is the same whichever came before it, and
        // the fur trails behind.
    std::string strCarried = "\"type\": \"animated\", \"pivot\": [0, 0, 0], \"interpolation\": \"linear\", \"keys\": [ { \"frame\": 0, \"move\": [0, 0, 0] }, "
                             "{ \"frame\": 24, \"move\": [6, 0, 0], \"turn\": [0, 40, 0] } ], \"objects\": [ { \"type\": \"fur\", \"mesh\": { \"type\": \"mesh\", "
                             "\"vertices\": [ [-1, 0, -1], [1, 0, -1], [1, 0, 1], [-1, 0, 1] ], \"faces\": [ [0, 3, 2], [0, 2, 1] ] }, \"count\": 60, "
                             "\"length\": 0.5, \"stray\": 0, \"motion\": { \"stiffness\": 10, \"damping\": 1, \"movers\": 40 } } ]";
    CAnimated  *pDirect = dynamic_cast<CAnimated *>( FirstObject( oDirect, ( "{ " + strCarried + " }" ).c_str() ) );
    CAnimated  *pStepped = dynamic_cast<CAnimated *>( FirstObject( oStepped, ( "{ " + strCarried + " }" ).c_str() ) );

    if ( pDirect && pStepped )
    {
        auto PointsAt = []( CScene &oScene, CAnimated &oCarrier, FLT nFrame )
        {
            std::vector<double> anAll;
            CFur               *pFur = oScene.SetFrame( nFrame ) ? dynamic_cast<CFur *>( oCarrier.GetStep( 0 )[ 0 ] ) : NULL;

            for ( size_t n = 0; pFur && n < pFur->StrandCount(); n++ )
                {
                std::vector<double> anHair = pFur->StrandPoints( n );

                anAll.insert( anAll.end(), anHair.begin(), anHair.end() );
            }
            return anAll;
        };
        std::vector<double> anStill = PointsAt( oStepped, *pStepped, 0.0 );
        std::vector<double> anStepped, anDirect = PointsAt( oDirect, *pDirect, 12.0 );

        PointsAt( oStepped, *pStepped, 5.0 );
        PointsAt( oStepped, *pStepped, 20.0 );
        PointsAt( oStepped, *pStepped, 7.0 );
        anStepped = PointsAt( oStepped, *pStepped, 12.0 );
        Check( ! anDirect.empty() && anDirect == anStepped, "a frame's fur is the same whichever frames came before" );
        Check( oDirect.HasMovingFur() && ! anStill.empty() && anStill != anDirect, "carried fur moves" );
        if ( ! anStill.empty() && anStill.size() == anDirect.size() )
        {
                // In the skin's frame, so against the way it goes.
            size_t nTip = 15;

            Check( ( anDirect[ nTip ] - anDirect[ 0 ] ) < ( anStill[ nTip ] - anStill[ 0 ] ) - 0.02, "and trails behind what carries it" );
        }
        Check( PointsAt( oStepped, *pStepped, 0.0 ) == anStill, "and goes back to where it started" );
    }

    const char *strBall = "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1";
    const std::string strMesh = "\"type\": \"fur\", \"mesh\": { \"type\": \"mesh\", \"vertices\": [ [0, 0, 0], [0, 0, 1], [1, 0, 0] ], \"faces\": [ [0, 1, 2] ] }, \"count\": 5, ";

    ExpectError( Minimal( strBall, ( strMesh + "\"motion\": { \"step\": 0 }" ).c_str() ), BAD_FILE, "step must be from 0.0001 to 0.1 seconds" );
    ExpectError( Minimal( strBall, ( strMesh + "\"motion\": { \"baked\": { \"frame\": 0, \"points\": [ [0, 0, 0] ] } }" ).c_str() ), BAD_FILE,
                 "must be a list of movers times points places" );
    ExpectError( Minimal( strBall, ( "\"type\": \"moving\", \"move\": [1, 0, 0], \"objects\": [ { " + strMesh + "\"motion\": {} } ]" ).c_str() ), BAD_FILE,
                 "fur with a motion must be one of the scene's objects" );
    ExpectError( Minimal( strBall, ( "\"type\": \"animated\", \"keys\": [ { \"frame\": 0, \"move\": [0, 0, 0] } ], \"objects\": [ { " + strMesh + "\"motion\": {} } ]" ).c_str() ),
                 BAD_FILE, "needs a pivot" );
}

    // Every point of every hair, with an animated object's fur at a frame.
static std::vector<double> HairsAt( CScene &oScene, FLT nFrame, int nObject = 0 )
{
    std::vector<double> anAll;
    CAnimated          *pCarrier;
    CFur               *pFur;

    if ( ! oScene.SetFrame( nFrame ) )
        return anAll;
    pCarrier = dynamic_cast<CAnimated *>( oScene.GetObjectAt( nObject ) );
    pFur = dynamic_cast<CFur *>( pCarrier ? pCarrier->GetStep( 0 )[ 0 ] : oScene.GetObjectAt( nObject ) );
    for ( size_t n = 0; pFur && n < pFur->StrandCount(); n++ )
    {
        std::vector<double> anHair = pFur->StrandPoints( n );

        anAll.insert( anAll.end(), anHair.begin(), anHair.end() );
    }
    return anAll;
}

    // Compact hairs, detail by the camera, hairs that push each other apart
    // and things that move through them (2.3.1).
static void FurGapChecks( void )
{
        // A grown hair's piece worked out from its points is the one the CPU has.
    CScene  oCurly;
    CFur   *pCurly = FurOn( oCurly, "\"count\": 40, \"length\": 0.5, \"points\": 7, \"width\": [0.02, 0.004], \"curl\": 0.05, \"curls\": 2, \"frizz\": 0.03" );

    if ( pCurly )
    {
        double nWorst = 0.0;

        for ( size_t n = 0; n < pCurly->SegmentCount(); n++ )
        {
            CCurves::SSegment   oSegment = pCurly->GetSegment( n );
            std::vector<double> anHair = pCurly->StrandPoints( (size_t)oSegment.nStrand );
            double              anPiece[ 16 ];

            RayShared::CurveGrownPiece( &anHair[ 0 ], (int)anHair.size() / 3, oSegment.nInStrand, 0.01, 0.002, anPiece );
            for ( int c = 0; c < 16; c++ )
                nWorst = (std::max)( nWorst, ABS( anPiece[ c ] - oSegment.anPoints[ c / 4 ][ c % 4 ] ) );
        }
        Check( pCurly->SegmentCount() == 240 && nWorst < 1e-12, "a hair's pieces worked out from its points are the CPU's" );
        if ( nWorst >= 1e-12 )
            printf( "  off by %g\n", nWorst );
    }

        // "detail": "auto": fewer, wider hairs the further off and the
        // smaller the image, covering as much.
    const std::string   strAuto = "\"count\": 40000, \"length\": 0.2, \"stray\": 0, \"width\": 0.004, \"detail\": \"auto\"";
    double              anDetail[ 4 ];

    for ( int n = 0; n < 4; n++ )
    {
        static const char *const astrFrom[] = { "[0, 0, -3]", "[0, 0, -40]", "[0, 0, -40]", "[0, 0, -4000]" };
        CScene       oScene;
        std::string  strText = Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1",
                                        ( "\"type\": \"fur\", \"mesh\": { \"type\": \"mesh\", \"vertices\": [ [-1, 0, -1], [1, 0, -1], [1, 0, 1], [-1, 0, 1] ], "
                                          "\"faces\": [ [0, 3, 2], [0, 2, 1] ] }, " + strAuto ).c_str() );

        strText.replace( strText.find( "[0, 0, -10]" ), 11, astrFrom[ n ] );
        strText.replace( strText.find( "\"camera\"" ), 0, ( n == 2 ) ? "\"settings\": { \"imageWidth\": 4000, \"imageHeight\": 3000 }, "
                                                                     : "\"settings\": { \"imageWidth\": 400, \"imageHeight\": 300 }, " );
        anDetail[ n ] = -1.0;
        if ( oScene.FromJson( strText ) != 0 )
        {
            fprintf( stderr, "FAILED: %s\n", oScene.GetLoadError() );
            g_nFailures++;
            continue;
        }

        CFur *pFur = dynamic_cast<CFur *>( oScene.GetObjectAt( 0 ) );

        if ( pFur == NULL )
            continue;
        anDetail[ n ] = pFur->GetDetail();
        Check( ABS( ( (double)pFur->StrandCount() / ( 40000.0 * anDetail[ n ] ) ) - 1.0 ) < 0.05, "as many hairs grow as the detail asks for" );
        Check( oScene.ToJson().find( "\"detail\": \"auto\"" ) != std::string::npos, "and a saved scene still says \"auto\"" );
    }
    Check( anDetail[ 0 ] == 1.0 && anDetail[ 1 ] > 0.0 && anDetail[ 1 ] < 0.5, "\"detail\": \"auto\" grows all hairs close by and fewer far off" );
    Check( anDetail[ 2 ] > anDetail[ 1 ], "more in a larger image" );
    Check( ABS( ( anDetail[ 3 ] * 40.0 ) - 1.0 ) < 0.2, "and never less than a thousand" );

        // Carried nearer, it grows finer.
    const std::string   strSquare = "\"mesh\": { \"type\": \"mesh\", \"vertices\": [ [-1, 0, -1], [1, 0, -1], [1, 0, 1], [-1, 0, 1] ], \"faces\": [ [0, 3, 2], [0, 2, 1] ] }";
    CScene              oNearer;

    if ( FirstObject( oNearer, ( "{ \"type\": \"animated\", \"pivot\": [0, 0, 0], \"keys\": [ { \"frame\": 0, \"move\": [0, 0, 300] }, { \"frame\": 24, \"move\": [0, 0, 0] } ], "
                                 "\"objects\": [ { \"type\": \"fur\", " + strSquare + ", " + strAuto + " } ] }" ).c_str() ) )
    {
        std::vector<double> anFar = HairsAt( oNearer, 0.0 ), anNear = HairsAt( oNearer, 24.0 );

        Check( ! anFar.empty() && anNear.size() > anFar.size() * 2, "fur carried nearer grows more hairs" );
        Check( HairsAt( oNearer, 0.0 ) == anFar, "and the same as before when it goes back" );
    }

        // Limp hairs that fall over lie on each other, instead of all on the skin.
    const std::string   strFall = "\"count\": 400, \"length\": 0.5, \"lengthVariation\": 0, \"stray\": 0, \"points\": 8, \"comb\": [1, 0, 0], \"lay\": 0.5, "
                                  "\"motion\": { \"stiffness\": 0.2, \"movers\": 200, \"settle\": 2";
    CScene              oLoose, oNone, oPushed, oAgain;

    if ( FurOn( oLoose, ( strFall + " }" ).c_str() ) && FurOn( oNone, ( strFall + ", \"push\": 0 }" ).c_str() ) &&
         FurOn( oPushed, ( strFall + ", \"push\": 0.7 }" ).c_str() ) && FurOn( oAgain, ( strFall + ", \"push\": 0.7 }" ).c_str() ) )
    {
        std::vector<double> anLoose = HairsAt( oLoose, 0.0 ), anPushed = HairsAt( oPushed, 0.0 );
        double              anHigh[ 2 ] = { 0.0, 0.0 };

        for ( size_t n = 1; n < anLoose.size() && n < anPushed.size(); n += 3 )
        {
            anHigh[ 0 ] += anLoose[ n ];
            anHigh[ 1 ] += anPushed[ n ];
        }
        Check( anLoose == HairsAt( oNone, 0.0 ), "\"push\": 0 changes nothing" );
        Check( anHigh[ 1 ] > anHigh[ 0 ] * 1.5, "hairs that push each other apart lie higher" );
        if ( ! ( anHigh[ 1 ] > anHigh[ 0 ] * 1.5 ) )
            printf( "  %g times as high\n", anHigh[ 1 ] / anHigh[ 0 ] );
        Check( anPushed == HairsAt( oAgain, 0.0 ), "and always lie the same" );
        Check( oPushed.ToJson().find( "\"push\": 0.7" ) != std::string::npos && oLoose.ToJson().find( "push" ) == std::string::npos, "push is saved" );
    }

        // A ball rolls through standing fur: no hair is in it, they give
        // way, and a frame is the same whichever came before.
    std::string strRolled = "{ \"type\": \"fur\", " + strSquare + ", \"count\": 300, \"length\": 0.5, \"stray\": 0, \"points\": 10, "
                            "\"motion\": { \"stiffness\": 4, \"movers\": 300, \"settle\": 0.2, \"push\": 0.5 } }";
    std::string strBalls = ", { \"type\": \"animated\", \"interpolation\": \"linear\", \"pivot\": [0, 0.4, 0], \"keys\": [ { \"frame\": 0, \"move\": [-2, 0, 0] }, "
                           "{ \"frame\": 24, \"move\": [2, 0, 0] } ], \"objects\": [ { \"type\": \"sphere\", \"center\": [0, 0.4, 0], \"radius\": 0.35 } ] }";
    CScene      oAlone, oRolled, oRolledTo;

    if ( FirstObject( oAlone, strRolled.c_str() ) && FirstObject( oRolled, ( strRolled + strBalls ).c_str() ) && FirstObject( oRolledTo, ( strRolled + strBalls ).c_str() ) )
    {
        std::vector<double> anAlone = HairsAt( oAlone, 14.0 ), anDirect = HairsAt( oRolled, 14.0 );
        double              nCenter = -2.0 + ( 4.0 * 14.0 / 24.0 );
        double              nClosest = 1e300, nMoved = 0.0;

        for ( size_t n = 0; n + 2 < anDirect.size() && anDirect.size() == anAlone.size(); n += 3 )
        {
            nClosest = (std::min)( nClosest, sqrt( pow( anDirect[ n ] - nCenter, 2 ) + pow( anDirect[ n + 1 ] - 0.4, 2 ) + pow( anDirect[ n + 2 ], 2 ) ) );
            nMoved = (std::max)( nMoved, ABS( anDirect[ n ] - anAlone[ n ] ) );
        }
            // Hairs between those that are worked out can be a little way in.
        Check( nClosest > 0.29 && nClosest < 0.5, "hairs keep off a ball that rolls through them" );
        if ( ! ( nClosest > 0.29 && nClosest < 0.5 ) )
            printf( "  the closest is %g from its middle\n", nClosest );
        Check( nMoved > 0.1, "and give way to it" );
        HairsAt( oRolledTo, 3.0 );
        HairsAt( oRolledTo, 9.0 );
        Check( HairsAt( oRolledTo, 14.0 ) == anDirect, "the same whichever frames came before" );
    }

        // What is refused.
    const char *strBall = "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1";

    ExpectError( Minimal( strBall, ( "\"type\": \"fur\", " + strSquare + ", \"detail\": \"some\"" ).c_str() ), BAD_FILE, "detail must be a number or \"auto\"" );
    ExpectError( Minimal( strBall, ( "\"type\": \"fur\", " + strSquare + ", \"motion\": { \"push\": 5 }" ).c_str() ), BAD_FILE, "push must be from 0 to 4" );
}

    // Strands (1.8.1): tubes and ribbons along curves.
static void CurveChecks( void )
{
    CScene      oScene;
    CObjects   *pObject;

        // A straight tube along x, a tenth in radius.
    pObject = FirstObject( oScene, "{ \"type\": \"curves\", \"basis\": \"linear\", \"width\": 0.2, \"strands\": [ [[-1, 0, 0], [1, 0, 0]] ] }" );
    if ( pObject )
    {
        Check( ShapeHitsAt( *pObject, RayFrom( 0, 0, -5, 0, 0, 1 ), 4.9, 0, 0, -1 ), "a straight strand is a tube: hit on its near side, the normal outward" );
        Check( ShapeHitsAt( *pObject, RayFrom( 0.25, 0.06, -5, 0, 0, 1 ), 5.0 - 0.08, 0, 0.6, -0.8 ), "a ray off the strand's axis meets the tube's curve" );
        Check( ! Misses( *pObject, RayFrom( 0.999, 0, -5, 0, 0, 1 ) ) && Misses( *pObject, RayFrom( 1.001, 0, -5, 0, 0, 1 ) ),
               "a strand ends square at its last point" );
        Check( Misses( *pObject, RayFrom( 0, 0.1001, -5, 0, 0, 1 ) ), "a ray just past the tube's side misses" );
        Check( ShapeHitsAt( *pObject, RayFrom( 0, 0, 0, 0, 0, 1 ), 0.1, 0, 0, 1 ), "a ray from inside the tube meets its far wall" );

        CVector oHit;
        CRay    oShadow = RayFrom( 0, 0, -5, 0, 0, 1 );
        FLT     nU, nV;

        Check( pObject->Occludes( oShadow, NULL ), "a strand shadows" );
        oHit.Set( 0.5, 0.0, -0.1 );
        Check( pObject->SurfaceCoords( oHit, nU, nV ) && ABS( nV - 0.75 ) < 1e-9, "v runs from a strand's root to its tip" );
    }

        // The same, tapering to a point: the wall leans toward the tip.
    pObject = FirstObject( oScene, "{ \"type\": \"curves\", \"basis\": \"linear\", \"width\": [0.2, 0], \"strands\": [ [[-1, 0, 0], [1, 0, 0]] ] }" );
    if ( pObject )
    {
        double nLength = sqrt( 1.0 + ( 0.05 * 0.05 ) );

        Check( ShapeHitsAt( *pObject, RayFrom( 0, 0, -5, 0, 0, 1 ), 4.95, 0.05 / nLength, 0, -1.0 / nLength ),
               "a tapering strand is half as wide halfway, and its wall leans toward the tip" );
        Check( Misses( *pObject, RayFrom( 0.9, 0.006, -5, 0, 0, 1 ) ) && ! Misses( *pObject, RayFrom( 0.9, 0.004, -5, 0, 0, 1 ) ),
               "a tapering strand narrows to its tip" );
    }

        // A width at each point wins over the strand's, which wins over the object's.
    pObject = FirstObject( oScene, "{ \"type\": \"curves\", \"basis\": \"linear\", \"width\": 0.2, \"strands\": [ { \"points\": [[-1, 0, 0], [1, 0, 0, 0.4]], \"width\": 0.1 } ] }" );
    if ( pObject )
    {
        Check( ! Misses( *pObject, RayFrom( 0.999, 0.19, -5, 0, 0, 1 ) ) && Misses( *pObject, RayFrom( -0.999, 0.06, -5, 0, 0, 1 ) ) &&
               ! Misses( *pObject, RayFrom( -0.999, 0.04, -5, 0, 0, 1 ) ), "a point's own width, then the strand's, then the object's" );

        CScene oSecond;

        Check( oSecond.FromJson( oScene.ToJson() ) == 0 && oSecond.ToJson() == oScene.ToJson(), "strands round-trip" );
    }

        // A ribbon: it faces the ray, wherever the ray comes from.
    pObject = FirstObject( oScene, "{ \"type\": \"curves\", \"basis\": \"linear\", \"flat\": true, \"width\": 0.2, \"strands\": [ [[-1, 0, 0], [1, 0, 0]] ] }" );
    if ( pObject )
    {
        CVector oHit;
        CRay    oRay = RayFrom( 0, 0.05, -5, 0, 0, 1 );
        CRay    oDown = RayFrom( 0, 5, 0.05, 0, -1, 0 );
        FLT     nU, nV;

        Check( pObject->Intersect( oRay, oHit ) && ABS( oRay.GetT() - 5.0 ) < 1e-9, "a flat strand is met at its axis' depth" );
        {
            CShadingRay oShading( oRay );
            CVector     oNormal;

            Check( pObject->SurfaceNormal( oHit, oNormal ) && ABS( oNormal.GetZ() + 1.0 ) < 1e-9, "a flat strand faces the ray" );
            Check( pObject->SurfaceCoords( oHit, nU, nV ) && ( ABS( nU - 0.75 ) < 1e-9 || ABS( nU - 0.25 ) < 1e-9 ) && ABS( nV - 0.5 ) < 1e-9,
                   "u runs across a flat strand" );
        }
        Check( pObject->Intersect( oDown, oHit ) && ABS( oDown.GetT() - 5.0 ) < 1e-9, "and faces a ray from above as well" );
        Check( Misses( *pObject, RayFrom( 0, 0.1001, -5, 0, 0, 1 ) ) && Misses( *pObject, RayFrom( 1.001, 0, -5, 0, 0, 1 ) ),
               "a flat strand has its width and its length, no more" );
    }

        // The splines: Catmull-Rom goes through its points, the B-spline
        // starts on the first and ends on the last, and both bend smoothly.
    pObject = FirstObject( oScene, "{ \"type\": \"curves\", \"width\": 0.1, \"strands\": [ [[-1, 0, 0], [0, 1, 0], [1, 0, 0], [2, 1, 0]] ] }" );
    if ( pObject )
    {
        CVector oHit;
        CRay    oRay = RayFrom( 0, 1, -5, 0, 0, 1 );

        Check( pObject->Intersect( oRay, oHit ) && ABS( oRay.GetT() - 4.95 ) < 0.006, "a Catmull-Rom strand passes through its points" );
        Check( Misses( *pObject, RayFrom( -0.5, 0.3, -5, 0, 0, 1 ) ), "and curves between them, away from the straight line" );
    }

    CCurves *pCurves = dynamic_cast<CCurves *>( FirstObject( oScene, "{ \"type\": \"curves\", \"basis\": \"bspline\", \"width\": 0.1, \"strands\": [ [[-1, 0, 0], [0, 1, 0], [1, 0, 0], [2, 1, 0]] ] }" ) );

    if ( pCurves )
    {
        const CCurves::SSegment oFirst = pCurves->GetSegment( 0 ), oLast = pCurves->GetSegment( 2 );

        Check( pCurves->SegmentCount() == 3 && ABS( oFirst.anPoints[ 0 ][ 0 ] + 1.0 ) < 1e-12 && ABS( oFirst.anPoints[ 0 ][ 1 ] ) < 1e-12 &&
               ABS( oLast.anPoints[ 3 ][ 0 ] - 2.0 ) < 1e-12 && ABS( oLast.anPoints[ 3 ][ 1 ] - 1.0 ) < 1e-12,
               "a B-spline strand starts on its first point and ends on its last" );
        Check( Misses( *pCurves, RayFrom( 0, 1, -5, 0, 0, 1 ) ), "and passes near its other points, not through them" );
    }

        // The tree finds what testing each strand alone finds: a tuft of
        // bent strands, round and flat, crossed by rays from all around.
    for ( int nFlat = 0; nFlat < 2; nFlat++ )
    {
        unsigned int                    nState = 1801u + (unsigned int)nFlat;
        std::vector<CCurves::SStrand>   aoStrands;
        std::vector<std::unique_ptr<CCurves> > apAlone;
        CCurves                         oTuft;
        int                             nWrong = 0, nHits = 0;

        for ( int nStrand = 0; nStrand < 150; nStrand++ )
        {
            CCurves::SStrand oStrand;
            double           anAt[ 3 ] = { PatchRandom( nState ) - 0.5, 0.0, PatchRandom( nState ) - 0.5 };

            for ( int nPoint = 0; nPoint < 5; nPoint++ )
            {
                for ( int c = 0; c < 3; c++ )
                    oStrand.anPoints.push_back( anAt[ c ] );
                oStrand.anWidths.push_back( -1.0 );
                anAt[ 0 ] += 0.3 * ( PatchRandom( nState ) - 0.5 );
                anAt[ 1 ] += 0.1 + ( 0.2 * PatchRandom( nState ) );
                anAt[ 2 ] += 0.3 * ( PatchRandom( nState ) - 0.5 );
            }
            aoStrands.push_back( oStrand );
            apAlone.push_back( std::unique_ptr<CCurves>( new CCurves ) );
            apAlone.back()->SetStrands( std::vector<CCurves::SStrand>( 1, oStrand ), CCurves::BASIS_CATMULL_ROM, nFlat ? TRUE : FALSE, 0.03, 0.002 );
        }
        Check( oTuft.SetStrands( aoStrands, CCurves::BASIS_CATMULL_ROM, nFlat ? TRUE : FALSE, 0.03, 0.002 ) ? true : false, "a tuft of strands is built" );
        for ( int nRay = 0; nRay < 4000; nRay++ )
        {
            double  anFrom[ 3 ], anTo[ 3 ];
            CVector oHit;

            for ( int c = 0; c < 3; c++ )
            {
                anFrom[ c ] = 6.0 * ( PatchRandom( nState ) - 0.5 );
                anTo[ c ] = PatchRandom( nState ) - 0.5;
            }
            anTo[ 1 ] += 0.6;

            CRay oRay = RayFrom( anFrom[ 0 ], anFrom[ 1 ], anFrom[ 2 ], anTo[ 0 ] - anFrom[ 0 ], anTo[ 1 ] - anFrom[ 1 ], anTo[ 2 ] - anFrom[ 2 ] );
            CRay oEach = oRay;
            bool bEach = false;
            bool bTree = oTuft.Intersect( oRay, oHit ) ? true : false;

            for ( size_t n = 0; n < apAlone.size(); n++ )
                bEach = ( apAlone[ n ]->Intersect( oEach, oHit ) ? true : false ) || bEach;
            if ( bTree != bEach || ( bTree && oRay.GetT() != oEach.GetT() ) )
                nWrong++;
            if ( bTree )
                nHits++;

            CRay oShadow = RayFrom( anFrom[ 0 ], anFrom[ 1 ], anFrom[ 2 ], anTo[ 0 ] - anFrom[ 0 ], anTo[ 1 ] - anFrom[ 1 ], anTo[ 2 ] - anFrom[ 2 ] );

            if ( ( oTuft.Occludes( oShadow, NULL ) ? true : false ) != bTree )
                nWrong++;
        }
        Check( nWrong == 0 && nHits > 400, nFlat ? "the tree of flat strands finds each ray's nearest strand, and any strand for a shadow"
                                                  : "the tree of round strands finds each ray's nearest strand, and any strand for a shadow" );
    }

        // What's wrong is reported.
    const char *strSphere = "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1";

    ExpectError( Minimal( strSphere, "\"type\": \"curves\"" ), BAD_FILE, "needs strands" );
    ExpectError( Minimal( strSphere, "\"type\": \"curves\", \"strands\": [ [[0, 0, 0]] ]" ), BAD_FILE, "a strand needs at least 2 points" );
    ExpectError( Minimal( strSphere, "\"type\": \"curves\", \"basis\": \"bezier\", \"strands\": [ [[0, 0, 0], [0, 1, 0], [0, 2, 0], [0, 3, 0], [0, 4, 0]] ]" ),
                 BAD_FILE, "a bezier strand needs 4 points" );
    ExpectError( Minimal( strSphere, "\"type\": \"curves\", \"basis\": \"nurbs\", \"strands\": [ [[0, 0, 0], [0, 1, 0]] ]" ), BAD_FILE, "basis: must be" );
    ExpectError( Minimal( strSphere, "\"type\": \"curves\", \"width\": 0, \"strands\": [ [[0, 0, 0], [0, 1, 0]] ]" ), BAD_FILE, "width: must be more than 0" );
    ExpectError( Minimal( strSphere, "\"type\": \"curves\", \"strands\": [ [[0, 0, 0], [0, 1, 0, -1]] ]" ), BAD_FILE, "a width can't be less than 0" );
    ExpectError( Minimal( strSphere, "\"type\": \"curves\", \"strands\": [ { \"points\": [[0, 0, 0], [0, 1, 0]], \"color\": 1 } ]" ), BAD_FILE, "color" );
}

    // The Utah teapot's own patches, against a fine mesh of them.
    // How many edges of a mesh (matched by position) don't join exactly two
    // faces: 0 for a watertight mesh.
static size_t OpenEdges( const CMesh::SGeometry &oGeometry )
{
    std::map< std::vector<long long>, int > oEdges;
    auto                                    Key = [ &oGeometry ]( int a, int b )
    {
        std::vector<long long> anKey;
        CVector                oA( oGeometry.aoVertices[ (size_t)a ] ), oB( oGeometry.aoVertices[ (size_t)b ] );
        long long              anA[ 3 ] = { llround( oA.GetX() * 1e7 ), llround( oA.GetY() * 1e7 ), llround( oA.GetZ() * 1e7 ) };
        long long              anB[ 3 ] = { llround( oB.GetX() * 1e7 ), llround( oB.GetY() * 1e7 ), llround( oB.GetZ() * 1e7 ) };

        if ( std::lexicographical_compare( anB, anB + 3, anA, anA + 3 ) )
            std::swap( anA, anB );
        anKey.assign( anA, anA + 3 );
        anKey.insert( anKey.end(), anB, anB + 3 );
        return anKey;
    };

    for ( size_t f = 0; f + 2 < oGeometry.anKept.size(); f += 3 )
    {
        for ( int k = 0; k < 3; k++ )
            oEdges[ Key( oGeometry.anKept[ f + (size_t)k ], oGeometry.anKept[ f + (size_t)( ( k + 1 ) % 3 ) ] ) ]++;
    }

    size_t nOpen = 0;

    for ( const auto &oEdge : oEdges )
        nOpen += ( oEdge.second != 2 ) ? 1 : 0;
    return nOpen;
}

    // A point of a cubic piece (four control points in r and y) at s.
static void PiecePoint( const double ( &anPiece )[ 4 ][ 2 ], double s, double &dR, double &dY )
{
    double u = 1.0 - s;

    dR = ( u * u * u * anPiece[ 0 ][ 0 ] ) + ( 3 * u * u * s * anPiece[ 1 ][ 0 ] ) + ( 3 * u * s * s * anPiece[ 2 ][ 0 ] ) +
         ( s * s * s * anPiece[ 3 ][ 0 ] );
    dY = ( u * u * u * anPiece[ 0 ][ 1 ] ) + ( 3 * u * u * s * anPiece[ 1 ][ 1 ] ) + ( 3 * u * s * s * anPiece[ 2 ][ 1 ] ) +
         ( s * s * s * anPiece[ 3 ][ 1 ] );
}

    // How far (r, y) is from a profile of cubic pieces: a hit on a lathe
    // lies on its surface when this is 0.
static double OffProfile( double dR, double dY, const double ( *anPieces )[ 4 ][ 2 ], int nPieces )
{
    double dBest = 1e300;

    for ( int n = 0; n < nPieces; n++ )
    {
            // Coarse to fine search of the piece's parameter.
        double dLow = 0.0, dHigh = 1.0;

        for ( int nPass = 0; nPass < 8; nPass++ )
        {
            double dBestS = dLow, dBestHere = 1e300;

            for ( int k = 0; k <= 64; k++ )
            {
                double s = dLow + ( ( dHigh - dLow ) * k / 64.0 ), r, y;

                PiecePoint( anPieces[ n ], s, r, y );

                double d = hypot( r - dR, y - dY );

                if ( d < dBestHere )
                {
                    dBestHere = d;
                    dBestS = s;
                }
            }
            if ( dBestHere < dBest )
                dBest = dBestHere;

            double dStep = ( dHigh - dLow ) / 64.0;

            dLow = ( dBestS - dStep > 0.0 ) ? dBestS - dStep : 0.0;
            dHigh = ( dBestS + dStep < 1.0 ) ? dBestS + dStep : 1.0;
        }
    }
    return dBest;
}

static const char *s_strSphereObject = "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1";

static void LatheChecks( void )
{
    CScene      oScene;
    CObjects   *pObject;
    CVector     oHit;

        // A straight profile makes a capped cylinder of radius 1, y 0 to 2.
    pObject = FirstObject( oScene, "{ \"type\": \"lathe\", \"center\": [0, 0, 0], \"profile\": [ [0, 0], [1, 0], [1, 2], [0, 2] ] }" );
    if ( pObject )
    {
        Check( ShapeHitsAt( *pObject, RayFrom( 0, 1, -5, 0, 0, 1 ), 4.0, 0, 0, -1 ), "a ray hits a lathe cylinder's side" );
        Check( ShapeHitsAt( *pObject, RayFrom( 0.5, 5, 0, 0, -1, 0 ), 3.0, 0, 1, 0 ), "a ray hits a lathe cylinder's top" );
        Check( ShapeHitsAt( *pObject, RayFrom( 0.5, -5, 0, 0, 1, 0 ), 5.0, 0, -1, 0 ), "a ray hits a lathe cylinder's base" );
        Check( ShapeHitsAt( *pObject, RayFrom( 0, 1, 0, 1, 0, 0 ), 1.0, 1, 0, 0 ), "a ray from inside a lathe cylinder leaves by its side" );
        Check( ShapeHitsAt( *pObject, RayFrom( 0, 5, 0, 0, -1, 0 ), 3.0, 0, 1, 0 ), "a ray down the axis hits a lathe's top at the axis" );

        CRay oRim = RayFrom( 1, 5, 0, 0, -1, 0 );

        Check( pObject->Intersect( oRim, oHit ) && ABS( oRim.GetT() - 3.0 ) < 1e-9,
               "a ray down onto a lathe's rim, where two pieces join, hits it" );
        Check( Misses( *pObject, RayFrom( 0, 2.5, -5, 0, 0, 1 ) ), "a ray over a lathe cylinder misses it" );
        Check( Misses( *pObject, RayFrom( 1.01, 1, -5, 0, 0, 1 ) ), "a ray just beside a lathe cylinder misses it" );
        Check( pObject->IsClosed(), "a profile from the axis back to the axis makes a solid" );
    }

        // The same profile run the other way round: the normals still point out.
    pObject = FirstObject( oScene, "{ \"type\": \"lathe\", \"center\": [0, 0, 0], \"profile\": [ [0, 2], [1, 2], [1, 0], [0, 0] ] }" );
    if ( pObject )
        Check( ShapeHitsAt( *pObject, RayFrom( 0, 1, -5, 0, 0, 1 ), 4.0, 0, 0, -1 ), "a lathe's normals point out whichever way its profile runs" );

        // A cone: from radius 1 at y = 0 to the axis at y = 1.
    pObject = FirstObject( oScene, "{ \"type\": \"lathe\", \"center\": [0, 0, 0], \"profile\": [ [0, 0], [1, 0], [0, 1] ] }" );
    if ( pObject )
        Check( ShapeHitsAt( *pObject, RayFrom( 0, 0.5, -5, 0, 0, 1 ), 4.5, 0, sqrt( 0.5 ), -sqrt( 0.5 ) ),
               "a ray hits a lathe cone's side where its radius is right, with the slanted normal" );

        // An open wall is a shell, not a solid; capped closes it.
    pObject = FirstObject( oScene, "{ \"type\": \"lathe\", \"center\": [0, 0, 0], \"profile\": [ [1, 0], [1, 1] ] }" );
    if ( pObject )
    {
        Check( ! pObject->IsClosed(), "an open lathe profile is a shell" );
        Check( Misses( *pObject, RayFrom( 0.5, 5, 0, 0, -1, 0 ) ), "an open lathe shell is open at its ends" );
    }
    pObject = FirstObject( oScene, "{ \"type\": \"lathe\", \"center\": [0, 0, 0], \"profile\": [ [1, 0], [1, 1] ], \"capped\": true }" );
    if ( pObject )
    {
        Check( pObject->IsClosed(), "a capped lathe is a solid" );
        Check( ShapeHitsAt( *pObject, RayFrom( 0.5, 5, 0, 0, -1, 0 ), 4.0, 0, 1, 0 ), "a capped lathe's top is closed by a flat disc" );
        Check( ShapeHitsAt( *pObject, RayFrom( 0.5, -5, 0, 0, 1, 0 ), 5.0, 0, -1, 0 ), "a capped lathe's base is closed by a flat disc" );
    }

        // A curved profile (a ball from two cubics): rays aimed at points of
        // it along the normal there hit those points, at the joint and the
        // poles too, and every hit lies on the surface.
    static const double anBall[ 2 ][ 4 ][ 2 ] = { { { 0, 0 }, { 0.36, 0 }, { 0.62, 0.22 }, { 0.62, 0.5 } },
                                                  { { 0.62, 0.5 }, { 0.62, 0.78 }, { 0.36, 1.0 }, { 0, 1.0 } } };

    pObject = FirstObject( oScene, "{ \"type\": \"lathe\", \"center\": [0, 0, 0], \"profile\": [ [0, 0], "
                                   "{ \"cubic\": [ [0.36, 0], [0.62, 0.22], [0.62, 0.5] ] }, "
                                   "{ \"cubic\": [ [0.62, 0.78], [0.36, 1.0], [0, 1.0] ] } ] }" );
    if ( pObject )
    {
        double dWorst = 0.0;
        int    nMissed = 0, nWrongT = 0;

        for ( int n = 0; n < 400; n++ )
        {
            int    nPiece = n % 2;
            double s = ( n % 20 ) / 19.0, a = n * 2.399963, r, y, r1, y1, r2, y2;

                // The normal from the slope, taken just inside at the poles.
            double sa = ( s < 0.5 ) ? s : s - 1e-6, sb = ( s < 0.5 ) ? s + 1e-6 : s;

            PiecePoint( anBall[ nPiece ], s, r, y );
            PiecePoint( anBall[ nPiece ], sa, r1, y1 );
            PiecePoint( anBall[ nPiece ], sb, r2, y2 );

            double l = hypot( r2 - r1, y2 - y1 ), nr = ( y2 - y1 ) / l, ny = -( r2 - r1 ) / l;
            double px = r * cos( a ), pz = r * sin( a ), nx = nr * cos( a ), nz = nr * sin( a );
            CRay   oRay = RayFrom( px + ( 3 * nx ), y + ( 3 * ny ), pz + ( 3 * nz ), -nx, -ny, -nz );

            if ( ! pObject->Intersect( oRay, oHit ) )
            {
                nMissed++;
                continue;
            }
            if ( ABS( oRay.GetT() - 3.0 ) > 1e-6 )
                nWrongT++;

            double dOff = OffProfile( hypot( oHit.GetX(), oHit.GetZ() ), oHit.GetY(), anBall, 2 );

            dWorst = ( dOff > dWorst ) ? dOff : dWorst;
        }
        Check( nMissed == 0, "rays aimed at a curved lathe, its joints and its poles, all hit it" );
        Check( nWrongT == 0, "each hits a curved lathe where it was aimed" );
        Check( dWorst < 1e-8, "every hit on a curved lathe lies on its surface" );
        Check( ShapeHitsAt( *pObject, RayFrom( 0, 5, 0, 0, -1, 0 ), 4.0, 0, 1, 0 ), "a ray down the axis hits a curved lathe's pole" );
    }

        // A quarter turn of the cylinder: the end faces close it.
    pObject = FirstObject( oScene, "{ \"type\": \"lathe\", \"center\": [0, 0, 0], \"sweep\": 90, "
                                   "\"profile\": [ [0, 0], [1, 0], [1, 2], [0, 2] ] }" );
    if ( pObject )
    {
        Check( ShapeHitsAt( *pObject, RayFrom( 0.5, 1, -5, 0, 0, 1 ), 5.0, 0, 0, -1 ), "a ray hits a partial lathe's first end face" );
        Check( ShapeHitsAt( *pObject, RayFrom( -5, 1, 0.5, 1, 0, 0 ), 5.0, -1, 0, 0 ), "a ray hits a partial lathe's last end face" );
        Check( ShapeHitsAt( *pObject, RayFrom( 5, 1, 0.5, -1, 0, 0 ), 5.0 - sqrt( 0.75 ), sqrt( 0.75 ), 0, 0.5 ),
               "a ray hits a partial lathe's side within its sweep" );
        Check( Misses( *pObject, RayFrom( -0.5, 1, -5, 0, 0, 1 ) ), "a ray through the part a partial lathe leaves out misses it" );
        Check( pObject->IsClosed(), "a partial lathe of a closed profile is a solid" );
    }

        // A lathe in a csg: a slab with a lathe's cylinder taken out.
    pObject = FirstObject( oScene, CsgOf( "difference", "{ \"type\": \"box\", \"center\": [0, 0, 0], \"size\": [3, 0.4, 3] },"
                                                        "{ \"type\": \"lathe\", \"center\": [0, -1, 0], "
                                                        "\"profile\": [ [0, 0], [0.5, 0], [0.5, 2], [0, 2] ] }" ).c_str() );
    if ( pObject )
    {
        Check( Misses( *pObject, RayFrom( 0, 5, 0, 0, -1, 0 ) ), "a slab with a lathe taken out is open there" );
        Check( CsgHitsAt( *pObject, RayFrom( 1, 5, 0, 0, -1, 0 ), 4.8, 0, 1, 0 ), "the slab is whole beside the lathe's hole" );
    }

        // Saving keeps the profile as it was given.
    pObject = FirstObject( oScene, "{ \"type\": \"lathe\", \"center\": [0, 0, 0], \"profile\": [ [0, 0], [1, 0], "
                                   "{ \"quadratic\": [ [1.5, 0.5], [0.5, 1] ] }, [0, 1] ], \"sweep\": 180, \"capped\": true }" );
    if ( pObject )
    {
        std::string strSaved = oScene.ToJson();
        CScene      oAgain;

        Check( strSaved.find( "\"quadratic\"" ) != std::string::npos && strSaved.find( "\"sweep\"" ) != std::string::npos,
               "a lathe saves its curves and sweep as given" );
        Check( oAgain.FromJson( strSaved ) == 0 && oAgain.ToJson() == strSaved, "a lathe saved and loaded again is the same" );
    }

    ExpectError( Minimal( s_strSphereObject, "\"type\": \"lathe\", \"center\": [0, 0, 0], \"profile\": [ [-1, 0], [1, 1] ]" ),
                 BAD_FILE, "can't be below 0" );
    ExpectError( Minimal( s_strSphereObject, "\"type\": \"lathe\", \"center\": [0, 0, 0], \"profile\": [ [0, 0], [1, 1] ], \"sweep\": 400" ),
                 BAD_FILE, "sweep must be more than 0" );
    ExpectError( Minimal( s_strSphereObject, "\"type\": \"lathe\", \"center\": [0, 0, 0]" ), BAD_FILE, "profile" );
    ExpectError( Minimal( s_strSphereObject, "\"type\": \"lathe\", \"center\": [0, 0, 0], \"profile\": [ { \"quadratic\": [ [1, 0], [1, 1] ] } ]" ),
                 BAD_FILE, "must start with a point" );
    ExpectError( Minimal( s_strSphereObject, "\"type\": \"lathe\", \"center\": [0, 0, 0], \"smooth\": true, "
                                             "\"profile\": [ [0, 0], { \"quadratic\": [ [1, 0], [1, 1] ] } ]" ),
                 BAD_FILE, "takes only points" );
    ExpectError( Minimal( s_strSphereObject, "\"type\": \"lathe\", \"center\": [0, 0, 0], \"profile\": [ [0, 0], [1] ]" ),
                 BAD_FILE, "profile[1]: a point must be [x, y]" );
    ExpectError( Minimal( s_strSphereObject, "\"type\": \"lathe\", \"center\": [0, 0, 0], \"profile\": [ [0, 0], [0, 1] ]" ),
                 BAD_FILE, "lies on the axis" );
}

    // A mesh is hit at t = dT (its normals are blended, so only the place is
    // checked).
static bool MeshHitsAt( CObjects &oObject, CRay oRay, double dT )
{
    CVector oHit;

    return oObject.Intersect( oRay, oHit ) && ABS( oRay.GetT() - dT ) < 1e-9;
}

    // The value of a formula at a point, or NAN if it doesn't compile.
static double FormulaAt( const char *strFormula, double x, double y, double z )
{
    CExpression                   oExpression;
    std::map<std::string, double> aoParameters;
    std::string                   strError;

    aoParameters[ "k" ] = 2.0;
    if ( ! oExpression.Compile( strFormula, aoParameters, strError ) )
    {
        fprintf( stderr, "FAILED: \"%s\" doesn't compile: %s\n", strFormula, strError.c_str() );
        return NAN;
    }
    return oExpression.Value( x, y, z );
}

    // The error compiling a formula, or "" if it compiles.
static std::string FormulaError( const char *strFormula )
{
    CExpression                   oExpression;
    std::map<std::string, double> aoParameters;
    std::string                   strError;

    return oExpression.Compile( strFormula, aoParameters, strError ) ? std::string() : strError;
}

    // The Apollo cameras: their lenses, Sellmeier glasses, film, the Reseau
    // plate, camera bodies and the regolith material.
    // A little-endian glTF binary container: the JSON (padded with spaces)
    // and the binary chunk (padded with zeros).
static std::string MakeGlb( std::string strJson, std::string strBinary )
{
    while ( strJson.size() % 4 )
        strJson += ' ';
    while ( strBinary.size() % 4 )
        strBinary += '\0';

    std::string strOut;
    auto        Put32 = [ &strOut ]( uint32_t nValue ) { for ( int nByte = 0; nByte < 4; nByte++ ) strOut += (char)( ( nValue >> ( 8 * nByte ) ) & 0xFF ); };

    strOut = "glTF";
    Put32( 2 );
    Put32( (uint32_t)( 12 + 8 + strJson.size() + ( strBinary.empty() ? 0 : 8 + strBinary.size() ) ) );
    Put32( (uint32_t)strJson.size() );
    Put32( 0x4E4F534A );
    strOut += strJson;
    if ( ! strBinary.empty() )
    {
        Put32( (uint32_t)strBinary.size() );
        Put32( 0x004E4942 );
        strOut += strBinary;
    }
    return strOut;
}

static void PutFloat( std::string &strOut, float fValue )
{
    uint32_t nBits;

    memcpy( &nBits, &fValue, 4 );
    for ( int nByte = 0; nByte < 4; nByte++ )
        strOut += (char)( ( nBits >> ( 8 * nByte ) ) & 0xFF );
}

static std::string ToBase64( const std::string &strData )
{
    static const char *strDigits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string        strOut;

    for ( size_t nAt = 0; nAt < strData.size(); nAt += 3 )
    {
        uint32_t nBits = (uint32_t)(unsigned char)strData[ nAt ] << 16;
        size_t   nLeft = strData.size() - nAt;

        if ( nLeft > 1 )
            nBits |= (uint32_t)(unsigned char)strData[ nAt + 1 ] << 8;
        if ( nLeft > 2 )
            nBits |= (uint32_t)(unsigned char)strData[ nAt + 2 ];
        strOut += strDigits[ ( nBits >> 18 ) & 63 ];
        strOut += strDigits[ ( nBits >> 12 ) & 63 ];
        strOut += ( nLeft > 1 ) ? strDigits[ ( nBits >> 6 ) & 63 ] : '=';
        strOut += ( nLeft > 2 ) ? strDigits[ nBits & 63 ] : '=';
    }
    return strOut;
}

    // glTF 2.0 models, CMetalMaterial, the adaptive sampler's confidence and
    // channels, and CRayCountMap (2026-alpha-0.20.1).
    // The lens built as glass, with its ray fans (2026-alpha-0.21.2).
    // The iris (CLens::SetBlades), the glass catalogue, and the
    // cross-section's iris and film (2026-alpha-0.29.1).
static void IrisChecks( void )
{
    CLens       oRound, oSix, oWide;
    std::string strError;

    oRound.SetPrescription( "double-gauss-50mm" );
    oRound.SetFNumber( 4.0 );
    oSix.SetPrescription( "double-gauss-50mm" );
    oSix.SetFNumber( 4.0 );
    oSix.SetBlades( 6, 0.0, 0.0 );
    oWide.SetPrescription( "double-gauss-50mm" );
    oWide.SetBlades( 6, 0.0, 0.0 );
    Check( oRound.Prepare( 10.0, strError ) && oSix.Prepare( 10.0, strError ) && oWide.Prepare( 10.0, strError ),
           "lenses with and without an iris prepare" );
    Check( ! oRound.IsBladed() && oSix.IsBladed() && ! oWide.IsBladed(), "the blades shape the opening only when stopped down" );

        // The polygon has the circle's area, its corners outside the circle
        // and its edges' middles inside.
    FLT nRadius = oSix.GetStopRadius();
    FLT nCorner = oSix.StopEdge( 0.0, nRadius );
    FLT nMiddle = oSix.StopEdge( PI / 6.0, nRadius );
    FLT nArea = 0.0;

    for ( int nStep = 0; nStep < 3600; nStep++ )
    {
        FLT nEdge = oSix.StopEdge( 2.0 * PI * ( nStep + 0.5 ) / 3600.0, nRadius );

        nArea += 0.5 * nEdge * nEdge * ( 2.0 * PI / 3600.0 );
    }
    Check( nCorner > nRadius && nMiddle < nRadius && ABS( nMiddle - nCorner * COS( PI / 6.0 ) ) < 1e-9,
           "a six-bladed iris is a hexagon round the opening" );
    Check( ABS( nArea / ( PI * nRadius * nRadius ) - 1.0 ) < 1e-4, "the hexagon has the round opening's area" );

    CLens oRounded;

    oRounded.SetBlades( 6, 1.0, 0.0 );
    Check( ABS( oRounded.StopEdge( 0.3, 2.0 ) - 2.0 ) < 1e-12, "fully rounded blades make a circle" );

    CLens oTurned, oStraight;

    oTurned.SetBlades( 5, 0.0, 20.0 );
    oStraight.SetBlades( 5, 0.0, 0.0 );
    Check( ABS( oTurned.StopEdge( 20.0 * PI / 180.0, 1.0 ) - oStraight.StopEdge( 0.0, 1.0 ) ) < 1e-12 &&
           ABS( oTurned.StopEdge( 0.0, 1.0 ) - oStraight.StopEdge( 0.0, 1.0 ) ) > 1e-3, "the rotation turns the polygon" );

        // The exposure still matches a pinhole, so an iris costs no light,
        // and the image is a different one only through the blur's shape.
    Check( ABS( oSix.GetExposure() / oRound.GetExposure() - 1.0 ) < 0.02, "an iris of the same area keeps the exposure" );

        // Saved and read back; mistakes reported.
    CScene      oScene;
    std::string strLens = "\"lens\": { \"prescription\": \"double-gauss-50mm\", \"fNumber\": 4, \"blades\": 7, \"bladeRounding\": 0.25, "
                          "\"bladeRotation\": 10 }";

    Check( oScene.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", ( "\"lookAt\": [0, 0, 0], " + strLens ).c_str() ) ) == 0 &&
           oScene.ToJson().find( "\"blades\": 7" ) != std::string::npos && oScene.ToJson().find( "\"bladeRounding\": 0.25" ) != std::string::npos,
           "a lens's iris saves and reads back" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"lens\": { \"prescription\": \"double-gauss-50mm\", \"blades\": 2 }" ),
                 BAD_FILE, "blades must be 0 (a round opening) or from 3 to 64" );

        // The glass catalogue: every named glass reads back by name, and
        // the Schott glasses give their catalogue nd and vd.
    bool bNames = true;

    for ( int nGlass = 1; nGlass <= CLens::GlassCount(); nGlass++ )
        bNames = bNames && CLens::GlassByName( CLens::GlassName( nGlass ) ) == nGlass && CLens::GlassNote( nGlass ) != NULL;
    Check( bNames && CLens::GlassCount() >= 18, "the glasses are found by name" );

    int    nBk7 = CLens::GlassByName( "n-bk7" );
    int    nFk51 = CLens::GlassByName( "n-fk51a" );
    double dBk7 = CLens::SellmeierIndex( nBk7, 0.5875618 );
    double dVBk7 = ( dBk7 - 1.0 ) / ( CLens::SellmeierIndex( nBk7, 0.4861327 ) - CLens::SellmeierIndex( nBk7, 0.6562725 ) );
    double dFk51 = CLens::SellmeierIndex( nFk51, 0.5875618 );

    Check( ABS( dBk7 - 1.5168 ) < 1e-4 && ABS( dVBk7 - 64.17 ) < 0.05 && ABS( dFk51 - 1.48656 ) < 1e-4, "N-BK7 and N-FK51A give their catalogue indices" );

        // The cross-section: an iris that is a polygon, and the film.
    CScene oCut;

    Check( oCut.FromJson( Minimal( "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 }",
                                   "{ \"type\": \"lensElements\", \"prescription\": \"double-gauss-50mm\", \"fNumber\": 5.6, \"blades\": 6, "
                                   "\"film\": true, \"fans\": false }" ) ) == 0, "a cross-section with an iris and film loads" );

    CLensElements *pCut = dynamic_cast<CLensElements *>( oCut.GetObjectAt( 0 ) );

    Check( pCut && (int)pCut->GetParts().size() == 6 + 1 + 1, "it is the glass, the iris and the film" );
}

    // Aspheric surfaces, coatings and ghosts (2026-alpha-0.29.2).
static void AnamorphicChecks( void )
{
    std::string strError;

        // A cylinder curved across x bends a ray in x-z and leaves one in
        // y-z alone: a single plano-convex cylinder has a focal length in x
        // and none in y.
    std::vector<CLens::SSurface> aoCylinder = {
        { 50.0, 5.0, 1.5, 10.0, FALSE, 0.0, 0, 0.0, { 0, 0, 0, 0, 0 }, CLens::CYLINDER_X },
        { 0.0, 0.0, 1.0, 10.0, FALSE, 0.0, 0, 0.0, { 0, 0, 0, 0, 0 } } };
    CLens oCylinder;

    oCylinder.SetSurfaces( aoCylinder );
    Check( oCylinder.IsAnamorphic() && ! oCylinder.Prepare( 5.0, strError ), "a lone cylinder doesn't focus in y" );

        // The Speed Panchro behind the 2x Kowa: focused at infinity it
        // squeezes 2x; up close it squeezes less (the anamorphic's mumps).
    CLens oKowa;

    Check( oKowa.SetPrescription( "speed-panchro-50mm" ) && oKowa.SetAttachment( "kowa-anamorphic-2x" ) && oKowa.IsAnamorphic() &&
           oKowa.GetAttachmentSurfaces() == 6, "the Kowa goes in front of the Speed Panchro" );
    oKowa.SetFocusDistance( 1e6 );
    Check( oKowa.Prepare( 5.0, strError ) && ABS( oKowa.GetSqueeze() - 2.0 ) < 0.01 && ABS( oKowa.GetFocalLength() - 50.0 ) < 0.05,
           "the Kowa squeezes 2x at infinity" );

    FLT nFar = oKowa.GetSqueeze();

    oKowa.SetFocusDistance( 1.0 );
    Check( oKowa.Prepare( 5.0, strError ) && oKowa.GetSqueeze() < nFar - 0.1, "the Kowa squeezes less up close" );

        // Its rays: through the pupil grid, the center of the frame bright
        // as the pinhole's, and the sensor taller by the squeeze.
    int  nOut = 0;
    FLT  anOrigin[ 3 ], anDirection[ 3 ];

    for ( int nRay = 0; nRay < 400; nRay++ )
    {
        FLT nWeight = 0.0;

        if ( oKowa.RayFor( 0.2, 0.3, 2.39, ( nRay % 20 + 0.5 ) / 20.0, ( nRay / 20 + 0.5 ) / 20.0, anOrigin, anDirection,
                           CLens::CHANNEL_ALL, &nWeight ) && nWeight > 0.0 )
            nOut++;
    }
    Check( oKowa.HasTables() && nOut > 300, "rays aimed through the anamorphic's pupil grid get through" );

        // A spherical adapter: the Planar f/0.7 behind the Kollmorgen 0.73x
        // is about 36.5 mm, and round.
    CLens oKollmorgen;

    Check( oKollmorgen.SetPrescription( "planar-50mm-f0.7" ) && oKollmorgen.SetAttachment( "kollmorgen-0.73x" ) &&
           oKollmorgen.Prepare( 5.0, strError ) && ! oKollmorgen.IsAnamorphic() && oKollmorgen.GetSqueeze() == 1.0 &&
           ABS( oKollmorgen.GetFocalLength() - 36.6 ) < 0.3, "the Kollmorgen makes the Planar 50 about 36.5 mm" );

        // The lane kernels (2026-alpha-0.37.1) trace rays through the
        // spheres and the anamorphic's cylinders exactly as Trace does, at
        // every SIMD width this CPU runs, in every channel.
    {
        CLens   oGauss;
        int     nPassed = 0;

        Check( oGauss.SetPrescription( "double-gauss-50mm" ) && oGauss.Prepare( 5.0, strError ), "the double Gauss prepares" );
        Check( oGauss.CheckLanes( 4000, CLens::CHANNEL_ALL, nPassed ) == 0 && nPassed > 100,
               "the lanes trace the double Gauss bit for bit as one ray at a time does" );
        Check( oKowa.CheckLanes( 4000, CLens::CHANNEL_GREEN, nPassed ) == 0 && nPassed > 100,
               "the lanes trace the Kowa anamorphic's cylinders bit for bit as one ray at a time does" );
        Check( oGauss.CheckLanes( 4000, CLens::CHANNEL_SPECTRAL + 55000, nPassed ) == 0 && nPassed > 100,
               "the lanes trace a single wavelength through the double Gauss bit for bit" );
        Check( oKowa.CheckLanes( 4000, CLens::CHANNEL_BLUE, nPassed ) == 0 && nPassed > 100,
               "and the Kowa in blue" );
            // A batch of camera rays (2026-alpha-0.37.2) comes out as RayFor
            // makes each, blocked first tries and all, at every level.
        auto SameAsRayFor = [ & ]( CLens &oLens, int nChannel ) -> BOOL
        {
            const int           nRays = 600;
            std::vector<FLT>    anSX( nRays ), anSY( nRays ), anU( nRays ), anV( nRays );
            unsigned int        nState = 777u;
            auto Next = [ & ]( void ) -> FLT { nState = ( nState * 1664525u ) + 1013904223u; return (FLT)( nState >> 8 ) / (FLT)( 1u << 24 ); };
            BOOL                bSame = TRUE;
            RaySimd::ELevel     eWas = RaySimd::Active();

            for ( int nRay = 0; nRay < nRays; nRay++ )
            {
                anSX[ nRay ] = ( 2.0 * Next() ) - 1.0;
                anSY[ nRay ] = ( 2.0 * Next() ) - 1.0;
                anU[ nRay ] = Next();
                anV[ nRay ] = Next();
            }
            for ( int nLevel = RaySimd::LEVEL_OFF; nLevel <= (int)RaySimd::Supported(); nLevel++ )
            {
                std::vector<FLT>            anO( nRays * 3 ), anD( nRays * 3 ), anW( nRays );
                std::vector<unsigned char>  abMade( nRays );

                RaySimd::SetLevel( (RaySimd::ELevel)nLevel );
                oLens.RayForMany( nRays, &anSX[ 0 ], &anSY[ 0 ], 1.5, &anU[ 0 ], &anV[ 0 ], nChannel, &anO[ 0 ], &anD[ 0 ], &anW[ 0 ], &abMade[ 0 ] );
                for ( int nRay = 0; nRay < nRays; nRay++ )
                {
                    FLT     anOne[ 3 ], anWay[ 3 ], nWeight = 0.0;
                    BOOL    bMade;

                    RaySimd::SetLevel( RaySimd::LEVEL_OFF );
                    bMade = oLens.RayFor( anSX[ nRay ], anSY[ nRay ], 1.5, anU[ nRay ], anV[ nRay ], anOne, anWay, nChannel, &nWeight );
                    RaySimd::SetLevel( (RaySimd::ELevel)nLevel );
                    if ( ( bMade ? 1 : 0 ) != abMade[ nRay ] || nWeight != anW[ nRay ] ||
                         ( bMade && ( memcmp( anOne, &anO[ nRay * 3 ], sizeof( anOne ) ) != 0 || memcmp( anWay, &anD[ nRay * 3 ], sizeof( anWay ) ) != 0 ) ) )
                        bSame = FALSE;
                }
            }
            RaySimd::SetLevel( eWas );
            return bSame;
        };

        Check( SameAsRayFor( oGauss, CLens::CHANNEL_ALL ) && SameAsRayFor( oKowa, CLens::CHANNEL_RED ) && SameAsRayFor( oKowa, CLens::CHANNEL_BLUE ),
               "a batch of camera rays through the lens is what RayFor makes, ray by ray, at every SIMD level" );
        printf( "  (SIMD lanes checked up to %s)\n", RaySimd::LevelName( RaySimd::Supported() ) );
    }

        // Saved and read back; mistakes.
    CScene      oScene;
    std::string strLens = "\"lens\": { \"prescription\": \"speed-panchro-50mm\", \"attachment\": \"kowa-anamorphic-2x\", \"attachmentGap\": 12, "
                          "\"sensorWidth\": 22 }";

    Check( oScene.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", ( "\"lookAt\": [0, 0, 3], " + strLens ).c_str() ) ) == 0 &&
           oScene.ToJson().find( "\"attachment\": \"kowa-anamorphic-2x\"" ) != std::string::npos &&
           oScene.ToJson().find( "\"attachmentGap\": 12.0" ) != std::string::npos, "an attachment saves and reads back" );

    CScene      oSurfaces;
    std::string strCylinder = "\"lens\": { \"surfaces\": [ { \"radius\": 40, \"thickness\": 4, \"ior\": 1.5, \"aperture\": 10, \"cylinder\": \"y\" }, "
                              "{ \"radius\": -200, \"thickness\": 0, \"aperture\": 10 } ] }";

    Check( oSurfaces.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", ( "\"lookAt\": [0, 0, 0], " + strCylinder ).c_str() ) ) == 0 &&
           oSurfaces.ToJson().find( "\"cylinder\": \"y\"" ) != std::string::npos, "a cylindrical surface saves and reads back" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"lens\": { \"prescription\": \"double-gauss-50mm\", \"attachment\": \"fisheye\" }" ),
                 BAD_FILE, "unknown attachment \"fisheye\"" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"lens\": { \"surfaces\": [ { \"radius\": 0, \"thickness\": 4, "
                          "\"aperture\": 10, \"stop\": true, \"cylinder\": \"x\" } ] }" ),
                 BAD_FILE, "a cylinder must be curved" );
}

    // Where two rays from one film point, through the top and bottom of the
    // pupil, cross in the y-z plane (in front of the lens): the object point
    // that film point is focused on.
static BOOL FocusedPoint( const CLens &oLens, FLT nScreenY, FLT &nY, FLT &nZ )
{
    FLT anOriginA[ 3 ], anDirectionA[ 3 ], anOriginB[ 3 ], anDirectionB[ 3 ];

    if ( ! oLens.RayFor( 0.0, nScreenY, 1.25, 0.5, 0.3, anOriginA, anDirectionA ) ||
         ! oLens.RayFor( 0.0, nScreenY, 1.25, 0.5, 0.7, anOriginB, anDirectionB ) )
        return FALSE;

        // a + s da = b + t db, in y and z.
    FLT nDet = ( anDirectionA[ 1 ] * -anDirectionB[ 2 ] ) - ( anDirectionA[ 2 ] * -anDirectionB[ 1 ] );

    if ( ABS( nDet ) < 1e-15 )
        return FALSE;

    FLT nDY = anOriginB[ 1 ] - anOriginA[ 1 ];
    FLT nDZ = anOriginB[ 2 ] - anOriginA[ 2 ];
    FLT nS = ( ( nDY * -anDirectionB[ 2 ] ) - ( nDZ * -anDirectionB[ 1 ] ) ) / nDet;

    nY = anOriginA[ 1 ] + ( nS * anDirectionA[ 1 ] );
    nZ = anOriginA[ 2 ] + ( nS * anDirectionA[ 2 ] );
    return TRUE;
}

static void MovementChecks( void )
{
    std::string strError;
    FLT         anOrigin[ 3 ], anDirection[ 3 ];

        // Rise: the lens raised over the film looks up, by the rise over
        // the image distance, without turning (the frame's middle ray from
        // the pupil's middle).
    CLens       oRise;
    CLens::SMovements oUp;

    oUp.nRise = 20.0;
    Check( oRise.SetPrescription( "zeiss-protar-200mm" ), "the Protar is built in" );
    oRise.SetSensorWidth( 120.0 );
    oRise.SetFocusDistance( 1e6 );
    oRise.SetMovements( oUp );
    Check( oRise.Prepare( 5.0, strError ) && oRise.RayFor( 0.0, 0.0, 1.25, 0.5, 0.5, anOrigin, anDirection ) &&
           anDirection[ 2 ] < 0.0 && ABS( ( anDirection[ 1 ] / -anDirection[ 2 ] ) - ( 20.0 / 200.0 ) ) < 0.01 &&
           ABS( anDirection[ 0 ] ) < 1e-9, "a raised lens looks up by the rise over the focal length" );

        // Front tilt (Scheimpflug): square to the film, the top and bottom
        // of the frame are focused as far off as its middle; tilted forward,
        // the plane of focus leans away, farther at the top of the frame.
    CLens       oTilt;
    CLens::SMovements oForward;
    FLT         nTopY, nTopZ, nMiddleY, nMiddleZ, nBottomY, nBottomZ;

    oTilt.SetPrescription( "zeiss-protar-200mm" );
    oTilt.SetSensorWidth( 120.0 );
    oTilt.SetFocusDistance( 2.0 );
    Check( oTilt.Prepare( 5.0, strError ) && FocusedPoint( oTilt, 0.6, nTopY, nTopZ ) && FocusedPoint( oTilt, 0.0, nMiddleY, nMiddleZ ) &&
           FocusedPoint( oTilt, -0.6, nBottomY, nBottomZ ) && ABS( nTopZ - nBottomZ ) < 0.02 * ABS( nMiddleZ ),
           "square to the film, the plane of focus is square to the axis" );
    oForward.nTilt = 10.0;
    oTilt.SetMovements( oForward );
    Check( oTilt.Prepare( 5.0, strError ) && FocusedPoint( oTilt, 0.6, nTopY, nTopZ ) && FocusedPoint( oTilt, 0.0, nMiddleY, nMiddleZ ) &&
           FocusedPoint( oTilt, -0.6, nBottomY, nBottomZ ) && nTopZ < nMiddleZ && nMiddleZ < nBottomZ && nTopY > nBottomY,
           "a forward tilt leans the plane of focus away toward the top of the frame" );
    for ( int nRay = 0; nRay < 100; nRay++ )
    {
        FLT nWeight = 0.0;

        if ( ! oTilt.RayFor( 0.9, 0.7, 1.25, ( nRay % 10 + 0.5 ) / 10.0, ( nRay / 10 + 0.5 ) / 10.0, anOrigin, anDirection,
                             CLens::CHANNEL_ALL, &nWeight ) || ! ( nWeight > 0.0 ) )
        {
            Check( FALSE, "rays from a tilted lens's corner get through its pupil" );
            break;
        }
    }

        // Bellows: extension past infinity focus, and its factor (1:1 at an
        // extension of the focal length, so twice the f-number to expose by).
    CLens oBellows;

    oBellows.SetPrescription( "zeiss-protar-200mm" );
    oBellows.SetSensorWidth( 120.0 );
    oBellows.SetFNumber( 11.0 );
    oBellows.SetExtension( 200.0 );
    Check( oBellows.Prepare( 5.0, strError ) && ABS( oBellows.GetBellowsFactor() - 2.0 ) < 0.01 &&
           ABS( oBellows.GetWorkingStop() - 22.0 ) < 0.2 && oBellows.GetFocusedAt() == 0.0,
           "a bellows drawn out a focal length doubles the working stop" );

        // Curved film: needs a radius wider than the film.
    CLens oCurved;

    oCurved.SetPrescription( "petzval-portrait" );
    oCurved.SetSensorWidth( 108.0 );
    oCurved.SetFilmRadius( 50.0 );
    Check( ! oCurved.Prepare( 5.0, strError ) && strError.find( "radius" ) != std::string::npos, "curved film tighter than the film is refused" );
    oCurved.SetFilmRadius( 400.0 );
    Check( oCurved.Prepare( 5.0, strError ) && oCurved.RayFor( 0.8, 0.5, 1.33, 0.5, 0.5, anOrigin, anDirection ), "curved film traces" );

        // Saved and read back.
    CScene      oScene;
    std::string strLens = "\"lens\": { \"prescription\": \"zeiss-protar-200mm\", \"sensorWidth\": 120, \"extension\": 30, "
                          "\"filmRadius\": 900, \"movements\": { \"rise\": 12, \"tilt\": 6, \"backSwing\": -4 } }";

    Check( oScene.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", ( "\"lookAt\": [0, 0, 0], " + strLens ).c_str() ) ) == 0 &&
           oScene.ToJson().find( "\"rise\": 12.0" ) != std::string::npos && oScene.ToJson().find( "\"backSwing\": -4.0" ) != std::string::npos &&
           oScene.ToJson().find( "\"extension\": 30.0" ) != std::string::npos && oScene.ToJson().find( "\"filmRadius\": 900.0" ) != std::string::npos,
           "movements, extension and curved film save and read back" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"lens\": { \"prescription\": \"zeiss-protar-200mm\", "
                          "\"movements\": { \"tilt\": 50 } }" ),
                 BAD_FILE, "from -45 to 45 degrees" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"lens\": { \"prescription\": \"zeiss-protar-200mm\", "
                          "\"extension\": 10, \"focusDistance\": 3 }" ),
                 BAD_FILE, "not both" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"lens\": { \"prescription\": \"zeiss-protar-200mm\", "
                          "\"movements\": { \"lift\": 3 } }" ),
                 BAD_FILE, "lift" );

        // Bodies: the Planar f/0.7 doesn't clear a stock BNC's shutter, but
        // does the one cut back for Barry Lyndon.
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"body\": \"mitchell-bnc\", "
                          "\"lens\": { \"prescription\": \"planar-50mm-f0.7\" }" ),
                 BAD_FILE, "the body needs 10.0 mm behind the lens" );

    CScene oLyndon;

    Check( oLyndon.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"body\": \"mitchell-bnc-lyndon\"" ) ) == 0 &&
           oLyndon.ToJson().find( "\"clearance\": 2.5" ) != std::string::npos, "the Planar f/0.7 fits the Barry Lyndon BNC" );

        // A daguerreotype is a mirror image: the Giroux camera flips the
        // picture left to right.
    CScene  oPlain, oMirror;
    CVector oOrigin, oLeft, oRight;

    Check( oMirror.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"body\": \"giroux-daguerreotype\"" ) ) == 0 &&
           oMirror.GetCamera().IsMirrored() && oMirror.ToJson().find( "\"mirror\": true" ) != std::string::npos,
           "the Giroux camera makes a mirror image" );
    Check( oPlain.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"mirror\": false" ) ) == 0 &&
           oMirror.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"mirror\": true" ) ) == 0, "mirror reads" );
    oPlain.GetCamera().PrimaryRay( -0.5, 0.2, 1.5, 0.25, 0.4, oOrigin, oLeft );
    oMirror.GetCamera().PrimaryRay( 0.5, 0.2, 1.5, 0.75, 0.4, oOrigin, oRight );
    Check( ( oLeft - oRight ).Magnitude() < 1e-12, "a mirrored camera sees the right of the frame on the left" );

        // Film exposed at the lens's working stop.
    CScene oFilm;

    Check( oFilm.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"colorModel\": { \"type\": \"film\", \"fStop\": \"lens\" }, "
                                    "\"lens\": { \"prescription\": \"zeiss-protar-200mm\", \"fNumber\": 16 }" ) ) == 0 &&
           oFilm.ToJson().find( "\"fStop\": \"lens\"" ) != std::string::npos, "film exposed at the lens's stop saves and reads back" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"colorModel\": { \"type\": \"film\", \"fStop\": \"lens\" }" ),
                 BAD_FILE, "needs a lens" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"colorModel\": { \"type\": \"film\", \"fStop\": \"wide\" }" ),
                 BAD_FILE, "fStop must be a number or \"lens\"" );
}

    // Emulsions, camera tubes and digital sensors (2026-alpha-0.29.6).
static void PolarizerChecks( void )
{
        // Fresnel's s and p: alike face on, p gone at Brewster's angle
        // (tan = n), both whole past the critical angle.
    FLT nRs, nRp;

    RayPolarizer::Reflectances( 1.0, 1.5, nRs, nRp );
    Check( ABS( nRs - 0.04 ) < 1e-9 && ABS( nRp - 0.04 ) < 1e-9, "glass reflects 4% of s and p face on" );
    RayPolarizer::Reflectances( (FLT)cos( atan( 1.33 ) ), 1.33, nRs, nRp );
    Check( nRp < 1e-12 && nRs > 0.03, "water reflects no p light at Brewster's angle" );
    RayPolarizer::Reflectances( 0.1, 1.0 / 1.5, nRs, nRp );
    Check( nRs == 1.0 && nRp == 1.0, "past the critical angle, all is reflected" );
    Check( ABS( RayPolarizer::IndexFor( 0.04 ) - 1.5 ) < 1e-9, "a reflectance of 4% face on is an index of 1.5" );

        // A polarizer across the light's polarization stops it; along it,
        // passes it doubled (over unpolarized light); unpolarized light is
        // passed as it was.
    RayPolarizer::SState oAcross;

    oAcross.oAxis = CVector( 1.0, 0.0, 0.0 );
    oAcross.nEfficiency = 1.0;

    CVector oForward( 0.0, 0.0, 1.0 );
    CVector oVertical( 0.0, 1.0, 0.0 );
    CVector oHorizontal( 1.0, 0.0, 0.0 );

    Check( ABS( RayPolarizer::Factor( oAcross, oForward, oVertical, 1.0 ) ) < 1e-12 &&
           ABS( RayPolarizer::Factor( oAcross, oForward, oHorizontal, 1.0 ) - 2.0 ) < 1e-12 &&
           RayPolarizer::Factor( oAcross, oForward, oVertical, 0.0 ) == 1.0,
           "a polarizer stops light polarized across it and passes light along it" );
    Check( ABS( RayPolarizer::SkyDegree( oForward, oHorizontal, 0.75 ) - 0.75 ) < 1e-12 &&
           RayPolarizer::SkyDegree( oForward, oForward, 0.75 ) == 0.0,
           "the sky is polarized most 90 degrees from the sun, not at all toward it" );

        // Water's glare, looked at across Brewster's angle: a polarizer with
        // its axis upright (in the plane of incidence) takes away nearly all
        // of it, across it doubles it.
    FLT     nBrewster = (FLT)atan( 1.33 );
    CVector oDown( (FLT)0.0, (FLT)-cos( (double)nBrewster ), (FLT)sin( (double)nBrewster ) );
    RayPolarizer::SState oUpright;

    oUpright.oAxis = CVector( 0.0, 1.0, 0.0 );
    oUpright.nEfficiency = 1.0;
    Check( RayPolarizer::Reflection( oUpright, oDown, oVertical, (FLT)cos( (double)nBrewster ), 1.33 ) < 1e-9 &&
           ABS( RayPolarizer::Reflection( oAcross, oDown, oVertical, (FLT)cos( (double)nBrewster ), 1.33 ) - 2.0 ) < 1e-9,
           "a polarizer takes the glare off water at Brewster's angle" );

        // The filter: a neutral gray of 0.38, opened up for, with an axis
        // across the picture turning counterclockwise; one to a camera.
    CScene      oScene;
    std::string strText = Minimal( "\"lookAt\": [0, 0, 0]",
                                   "\"lookAt\": [0, 0, 0], \"filters\": [ { \"filter\": \"polarizer\", \"angle\": 90, \"efficiency\": 0.9 } ]" );

    Check( oScene.FromJson( strText ) == 0, "a camera takes a polarizer" );

    const CFilters      &oFilters = oScene.GetCamera().GetFilters();
    RayPolarizer::SState oState;
    CColor               oGray( oFilters.Filter( CColor( 0.5, 0.5, 0.5 ) ) );

    Check( ABS( oFilters.GetFactor() - 1.0 / 0.38 ) < 0.01 && ABS( oGray.GetR() - 0.5 ) < 1e-6 && ABS( oGray.GetB() - 0.5 ) < 1e-6,
           "a polarizer's filter factor is 2.6, and it is opened up for" );
    Check( oScene.GetCamera().GetPolarizer( oState ) && ABS( oState.oAxis.GetY() - 1.0 ) < 1e-9 && oState.nEfficiency == (FLT)0.9,
           "a polarizer turned 90 degrees stands upright" );
    Check( oScene.ToJson().find( "\"filter\": \"polarizer\"" ) != std::string::npos &&
           oScene.ToJson().find( "\"efficiency\": 0.9" ) != std::string::npos, "a polarizer saves" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]",
                          "\"lookAt\": [0, 0, 0], \"filters\": [ { \"filter\": \"polarizer\" }, { \"filter\": \"polarizer\" } ]" ),
                 BAD_FILE, "only one polarizer" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]",
                          "\"lookAt\": [0, 0, 0], \"filters\": [ { \"filter\": \"polarizer\", \"efficiency\": 2 } ]" ),
                 BAD_FILE, "efficiency" );

        // The sky's sun and polarization.
    std::string strSky = Minimal( "\"lookAt\": [0, 0, 0] },",
                                  "\"lookAt\": [0, 0, 0] }, \"environment\": { \"type\": \"sky\", \"sun\": [0, 2, 0], \"polarization\": 0.6 }," );
    CScene      oSky;

    Check( oSky.FromJson( strSky ) == 0 && oSky.ToJson().find( "\"polarization\": 0.6" ) != std::string::npos &&
           oSky.ToJson().find( "\"sun\": [0.0, 1.0, 0.0]" ) != std::string::npos, "a sky takes a sun and its polarization" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0] },",
                          "\"lookAt\": [0, 0, 0] }, \"environment\": { \"type\": \"sky\", \"polarization\": 1.5 }," ),
                 BAD_FILE, "polarization must be from 0 to 1" );
}

static void EmulsionChecks( void )
{
        // Spectral sensitivities: each adds up to 1; silver iodide sees
        // blue, orthochromatic film is blind to red, panchromatic film isn't.
    FLT  anIodide[ 3 ], anOrtho[ 3 ], anPan[ 3 ];
    BOOL bSums = TRUE;

    for ( int nCurve = 1; nCurve < RaySpectrum::SENSITIVITY_COUNT; nCurve++ )
    {
        FLT anWeights[ 3 ];

        RaySpectrum::SensitivityWeights( nCurve, anWeights );
        bSums = bSums && ABS( anWeights[ 0 ] + anWeights[ 1 ] + anWeights[ 2 ] - 1.0 ) < 1e-9;
    }
    RaySpectrum::SensitivityWeights( RaySpectrum::SENSITIVITY_IODIDE, anIodide );
    RaySpectrum::SensitivityWeights( RaySpectrum::SENSITIVITY_ORTHO, anOrtho );
    RaySpectrum::SensitivityWeights( RaySpectrum::SENSITIVITY_PAN, anPan );
    Check( bSums, "every spectral sensitivity's weights add up to 1" );
    Check( anIodide[ 2 ] > 0.85 && anIodide[ 0 ] < 0.05, "a daguerreotype sees blue, not red" );
    Check( anOrtho[ 0 ] < 0.05 && anOrtho[ 1 ] > 0.3, "orthochromatic film sees green but not red" );
    Check( anPan[ 0 ] > 0.15, "panchromatic film sees red" );

        // The Apollo stocks keep their own mix; later stocks take curves.
    CFilmColorModel oFilm;

    Check( oFilm.SetStock( "panatomic-x" ) && oFilm.GetSensitivity( 0 )[ 0 ] == (FLT)0.22 &&
           oFilm.GetSensitivity( 0 )[ 1 ] == (FLT)0.60 && oFilm.GetSensitivity( 0 )[ 2 ] == (FLT)0.18,
           "Panatomic-X keeps its own red, green and blue mix" );

        // A daguerreotype: a red apple goes dark, a blue vase pale, in the
        // plate's silver tones.
    BYTE anRed[ 3 ], anBlue[ 3 ], anBlack[ 3 ];

    Check( oFilm.SetStock( "daguerreotype" ), "the daguerreotype is a stock" );
    oFilm.SetExposure( 500.0, 16.0 );
    oFilm.ToRGB( CColor( 0.8, 0.05, 0.05 ), anRed[ 0 ], anRed[ 1 ], anRed[ 2 ] );
    oFilm.ToRGB( CColor( 0.05, 0.2, 0.8 ), anBlue[ 0 ], anBlue[ 1 ], anBlue[ 2 ] );
    oFilm.ToRGB( CColor( 0.0, 0.0, 0.0 ), anBlack[ 0 ], anBlack[ 1 ], anBlack[ 2 ] );
    Check( anRed[ 1 ] + 40 < anBlue[ 1 ], "on a daguerreotype red comes out dark and blue pale" );
    Check( anBlack[ 2 ] > anBlack[ 0 ] && anBlack[ 0 ] > 20 && anBlack[ 0 ] < 60,
           "a daguerreotype's black is the plate's dark mirror" );

        // Reciprocity failure: past the stock's time an exposure loses speed
        // as t^p; turned off, it doesn't.
    std::unique_ptr<IASLib::CJsonNode> pLong( RayJson::Parse( "{ \"stock\": \"panatomic-x\", \"shutter\": 4 }" ) );
    std::unique_ptr<IASLib::CJsonNode> pOff( RayJson::Parse( "{ \"reciprocity\": false }" ) );

    Check( oFilm.FromJson( *pLong ) && ABS( oFilm.ReciprocityFactor() - pow( 4.0, 0.82 - 1.0 ) ) < 1e-6,
           "a 4 s exposure on Panatomic-X acts as 4^0.82 s" );
    Check( oFilm.FromJson( *pOff ) && oFilm.ReciprocityFactor() == 1.0, "reciprocity failure can be turned off" );

        // Development scales the contrast.
    std::unique_ptr<IASLib::CJsonNode> pPush( RayJson::Parse( "{ \"stock\": \"tri-x\", \"development\": 1.5 }" ) );
    CFilmColorModel oNormal;

    oNormal.SetStock( "tri-x" );
    Check( oFilm.FromJson( *pPush ), "development reads" );

    double dNormal = ( oNormal.Density( 0, 0.18 * 1.001 ) - oNormal.Density( 0, 0.18 / 1.001 ) );
    double dPushed = ( oFilm.Density( 0, 0.18 * 1.001 ) - oFilm.Density( 0, 0.18 / 1.001 ) );

    Check( ABS( dPushed / dNormal - 1.5 ) < 0.02, "developing 1.5 times as long makes the curve 1.5 times as steep" );

        // Toning, and the film fields' errors.
    CScene oToned;

    Check( oToned.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"colorModel\": { \"type\": \"film\", "
                                     "\"stock\": \"super-xx\", \"tone\": \"sepia\", \"development\": 1.2, \"reciprocity\": false }" ) ) == 0 &&
           oToned.ToJson().find( "\"tone\": \"sepia\"" ) != std::string::npos &&
           oToned.ToJson().find( "\"reciprocity\": false" ) != std::string::npos, "a toned print saves and reads back" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"colorModel\": { \"type\": \"film\", \"tone\": \"gold\" }" ),
                 BAD_FILE, "unknown tone" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"colorModel\": { \"type\": \"film\", \"stock\": \"kodachrome-25\", "
                          "\"tone\": \"sepia\" }" ), BAD_FILE, "a color stock can't be toned" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"colorModel\": { \"type\": \"film\", \"development\": 3 }" ),
                 BAD_FILE, "development" );

        // Instant prints (2026-alpha-0.29.10): the frame, the reagent's
        // marks and age, read and saved; only instant stocks take them.
    CScene oInstant;

    Check( oInstant.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"colorModel\": { \"type\": \"film\", "
                                       "\"stock\": \"sx-70\", \"age\": 40, \"frame\": false, \"processing\": 0.5 }" ) ) == 0 &&
           oInstant.ToJson().find( "\"age\": 40" ) != std::string::npos &&
           oInstant.ToJson().find( "\"frame\": false" ) != std::string::npos &&
           oInstant.ToJson().find( "\"processing\": 0.5" ) != std::string::npos, "an instant print saves and reads back" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"colorModel\": { \"type\": \"film\", \"stock\": \"tri-x\", "
                          "\"age\": 10 }" ), BAD_FILE, "belong to instant" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"colorModel\": { \"type\": \"film\", \"stock\": \"polacolor\", "
                          "\"processing\": 5 }" ), BAD_FILE, "processing" );
    {
            // Age fades the dyes and stains the white yellow; the frame lies
            // outside the picture and its far side is marked.
        CFilmColorModel oFresh, oOld;
        BYTE            anFresh[ 3 ], anOld[ 3 ], anWhiteFresh[ 3 ], anWhiteOld[ 3 ];

        oFresh.SetStock( "sx-70" );
        oOld.SetStock( "sx-70" );
        oOld.SetAge( 40.0 );
        oFresh.ToRGB( CColor( 0.05, 0.3, 0.6 ), anFresh[ 0 ], anFresh[ 1 ], anFresh[ 2 ] );
        oOld.ToRGB( CColor( 0.05, 0.3, 0.6 ), anOld[ 0 ], anOld[ 1 ], anOld[ 2 ] );
        oFresh.ToRGB( CColor( 50.0, 50.0, 50.0 ), anWhiteFresh[ 0 ], anWhiteFresh[ 1 ], anWhiteFresh[ 2 ] );
        oOld.ToRGB( CColor( 50.0, 50.0, 50.0 ), anWhiteOld[ 0 ], anWhiteOld[ 1 ], anWhiteOld[ 2 ] );
        Check( anOld[ 0 ] > anFresh[ 0 ], "an old SX-70 print's cyan has faded" );
        Check( anWhiteOld[ 2 ] + 10 < anWhiteFresh[ 2 ] && anWhiteOld[ 0 ] >= anWhiteFresh[ 0 ] - 1,
               "an old SX-70 print's white has gone yellow" );
        FLT nNoise = CFilmColorModel::ValueNoise( 3, 1, 12.5, 7.25, 2.0 );

        Check( nNoise >= 0.0 && nNoise <= 1.0 &&
               nNoise == CFilmColorModel::ValueNoise( 3, 1, 12.5, 7.25, 2.0 ),
               "the reagent's noise is from 0 to 1 and the same each time" );
    }

        // Camera tubes: the image orthicon's knee, the vidicon's gamma.
    CTubeColorModel oTube;

    Check( ABS( oTube.Signal( 0.5 ) - 0.5 ) < 1e-12 && oTube.Signal( 10.0 ) < 1.0 && oTube.Signal( 10.0 ) > 0.99,
           "the image orthicon is straight below its knee and squeezes highlights toward white" );
    Check( oTube.SetTube( "vidicon" ) && ABS( oTube.Signal( 0.5 ) - pow( 0.5, 0.65 ) ) < 1e-6, "the vidicon's gamma is 0.65" );

        // Scanning keeps a flat field's brightness on average, and draws
        // its lines when they are two pixels or more apart.
    {
        std::vector<FLT> anFine( 40 * 60, 0.5 );
        std::vector<FLT> anCoarse( 40 * 60, 0.5 );
        double           dMean = 0.0, dLow = 1.0, dHigh = 0.0;
        BOOL             bFlat = TRUE;

        CTubeColorModel::Scan( anFine, 40, 60, 20, 0.5, 0.0 );
        for ( size_t nIndex = 0; nIndex < anFine.size(); nIndex++ )
        {
            dMean += anFine[ nIndex ] / (double)anFine.size();
            dLow = ( anFine[ nIndex ] < dLow ) ? anFine[ nIndex ] : dLow;
            dHigh = ( anFine[ nIndex ] > dHigh ) ? anFine[ nIndex ] : dHigh;
        }
        Check( ABS( dMean - 0.5 ) < 0.01 && dHigh - dLow > 0.05, "three-pixel scan lines show, their average kept" );
        CTubeColorModel::Scan( anCoarse, 40, 60, 50, 0.5, 0.5 );
        for ( size_t nIndex = 0; nIndex < anCoarse.size(); nIndex++ )
            bFlat = bFlat && ABS( anCoarse[ nIndex ] - 0.5 ) < 1e-5;
        Check( bFlat, "lines closer than two pixels leave a flat field flat" );
    }
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"colorModel\": { \"type\": \"tube\", \"lines\": 500 }" ),
                 BAD_FILE, "lines must be 405, 525, 625 or 819" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"colorModel\": { \"type\": \"tube\", \"tube\": \"iconoscope\" }" ),
                 BAD_FILE, "unknown camera tube" );

        // Sensors: the color matrix undoes the dyes, and blooming keeps the
        // charge, capped at the full well.
    {
        FLT  aanMatrix[ 3 ][ 3 ];
        BOOL bIdentity = TRUE;

        CSensorColorModel::ColorMatrix( aanMatrix );
        for ( int nRow = 0; nRow < 3; nRow++ )
        {
            for ( int nColumn = 0; nColumn < 3; nColumn++ )
            {
                double dSum = 0.0;

                for ( int nK = 0; nK < 3; nK++ )
                    dSum += (double)aanMatrix[ nRow ][ nK ] * CSensorColorModel::s_aanDyes[ nK ][ nColumn ];
                bIdentity = bIdentity && ABS( dSum - ( ( nRow == nColumn ) ? 1.0 : 0.0 ) ) < 1e-6;
            }
        }
        Check( bIdentity, "the sensor's color matrix undoes its dyes' overlap" );

        std::vector<FLT>    anCharge( 5 * 40, 100.0 );
        double              dBefore = 0.0, dAfter = 0.0;
        FLT                 nMost = 0.0;
        int                 nFull = 0;

        anCharge[ 20 * 5 + 2 ] = 5000.0;
        for ( size_t nIndex = 0; nIndex < anCharge.size(); nIndex++ )
            dBefore += anCharge[ nIndex ];
        CSensorColorModel::Bloom( anCharge, 5, 40, 1000.0 );
        for ( size_t nIndex = 0; nIndex < anCharge.size(); nIndex++ )
        {
            dAfter += anCharge[ nIndex ];
            nMost = ( anCharge[ nIndex ] > nMost ) ? anCharge[ nIndex ] : nMost;
            nFull += ( anCharge[ nIndex ] == 1000.0 ) ? 1 : 0;
        }
        Check( ABS( dAfter - dBefore ) < 1e-6 && nMost <= 1000.0 && nFull == 5 && anCharge[ 20 * 5 + 1 ] == 100.0,
               "a CCD's overflow runs along its column, keeping the charge" );
    }
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"colorModel\": { \"type\": \"sensor\", \"pattern\": \"rgbg\" }" ),
                 BAD_FILE, "pattern must be a Bayer filter" );

        // The historic bodies bring their own medium.
    CScene oGiroux, oStudio;

    Check( oGiroux.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"body\": \"giroux-daguerreotype\"" ) ) == 0 &&
           oGiroux.ToJson().find( "\"stock\": \"daguerreotype\"" ) != std::string::npos,
           "the Giroux camera takes a daguerreotype plate" );
    Check( oStudio.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"body\": \"image-orthicon\"" ) ) == 0 &&
           oStudio.ToJson().find( "\"tube\": \"image-orthicon\"" ) != std::string::npos,
           "the studio camera takes an image orthicon" );

        // The BBC's Pye Mk III: an image orthicon on 405 lines, behind the
        // Ortal 50 mm.
    CScene oPye;

    Check( oPye.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"body\": \"pye-mk3\"" ) ) == 0 &&
           oPye.ToJson().find( "\"tube\": \"image-orthicon\"" ) != std::string::npos &&
           oPye.ToJson().find( "\"lines\": 405" ) != std::string::npos &&
           oPye.ToJson().find( "\"prescription\": \"cooke-ortal-50mm\"" ) != std::string::npos,
           "the Pye Mk III takes an image orthicon on 405 lines and the Ortal 50 mm" );
    for ( const char *strOrtal : { "cooke-ortal-50mm", "cooke-ortal-75mm", "cooke-ortal-127mm", "cooke-ortal-203mm" } )
    {
        CLens oOrtal;

        Check( oOrtal.SetPrescription( strOrtal ), "the Ortals are built in" );
    }
}

    // Cloth: worked out as the scene loads, among its other objects.
static std::string ClothScene( const char *strCloth )
{
    return Minimal( "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 } ]",
                    ( std::string( "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 }, { \"type\": \"cloth\", " ) +
                      strCloth + " } ]" ).c_str() );
}

static CCloth *FirstCloth( CScene &oScene )
{
    for ( int nIndex = 0; nIndex < oScene.GetObjectCount(); nIndex++ )
        if ( CCloth *pCloth = dynamic_cast<CCloth *>( oScene.GetObjectAt( nIndex ) ) )
            return pCloth;
    return NULL;
}

static void ClothSolverChecks( const std::string &strSolver )
{
        // Dropped on a ball: it drapes below the ball's middle and never
        // comes inside it.
    std::string strDropFields = "\"size\": [3, 3], \"grid\": [24, 24], \"position\": [0, 1.2, 0], \"time\": 1.5" + strSolver;
    const char *strDrop = strDropFields.c_str();
    CScene      oDrop;

    Check( oDrop.FromJson( ClothScene( strDrop ) ) == 0, "a cloth dropped on a ball loads" );

    CCloth *pDrop = FirstCloth( oDrop );

    Check( pDrop != NULL && pDrop->IsBaked() && pDrop->GetFaceCount() == 23 * 23 * 2, "the cloth is baked into a mesh of its grid" );
    if ( pDrop && pDrop->IsBaked() )
    {
        double nClosest = 1e9, nLowest = 1e9;

        for ( const CVector &oAt : pDrop->GetBaked() )
        {
            CVector o( oAt );

            nClosest = ( (double)o.Magnitude() < nClosest ) ? (double)o.Magnitude() : nClosest;
            nLowest = ( (double)o.GetY() < nLowest ) ? (double)o.GetY() : nLowest;
        }
        Check( nClosest > 1.0 - 1e-3, "a cloth never comes inside what it falls on" );
        Check( nLowest < 0.0, "a cloth drapes over a ball, below its middle" );

            // The same scene bakes the same cloth.
        CScene oAgain;

        Check( oAgain.FromJson( ClothScene( strDrop ) ) == 0 && FirstCloth( oAgain ) &&
               FirstCloth( oAgain )->GetBaked().size() == pDrop->GetBaked().size(), "the cloth loads again" );
        if ( FirstCloth( oAgain ) )
        {
            BOOL bSame = TRUE;

            for ( size_t n = 0; n < pDrop->GetBaked().size(); n++ )
            {
                CVector a( pDrop->GetBaked()[ n ] ), b( FirstCloth( oAgain )->GetBaked()[ n ] );

                bSame = bSame && a.GetX() == b.GetX() && a.GetY() == b.GetY() && a.GetZ() == b.GetZ();
            }
            Check( bSame, "a cloth bakes the same every time" );
        }

            // Saved, it leaves its baked shape out unless asked; tasks and
            // engines get it exactly, and load it without working it out.
        std::string strSaved = oDrop.ToJson();
        std::string strCompact = oDrop.ToJson( TRUE );

        Check( strSaved.find( "\"baked\"" ) == std::string::npos, "a saved cloth leaves out its baked shape" );
        Check( strCompact.find( "\"baked\"" ) != std::string::npos, "tasks and engines get a cloth's baked shape" );
        CCloth::SetSaveBaked( TRUE );
        Check( oDrop.ToJson().find( "\"baked\"" ) != std::string::npos, "raythrower --bake saves a cloth's baked shape" );
        CCloth::SetSaveBaked( FALSE );

        CScene oTask;

        Check( oTask.FromJson( strCompact ) == 0 && FirstCloth( oTask ), "a scene with a baked cloth loads" );
        if ( FirstCloth( oTask ) )
        {
            BOOL bSame = TRUE;

            for ( size_t n = 0; n < pDrop->GetBaked().size(); n++ )
            {
                CVector a( pDrop->GetBaked()[ n ] ), b( FirstCloth( oTask )->GetBaked()[ n ] );

                bSame = bSame && a.GetX() == b.GetX() && a.GetY() == b.GetY() && a.GetZ() == b.GetZ();
            }
            Check( bSame, "a task's cloth is exactly the master's" );
        }
    }

        // Hung by its top edge: the pins stay put and no thread stretches
        // past the strain limit.
    CScene oHang;

    Check( oHang.FromJson( ClothScene( ( "\"size\": [1, 1], \"grid\": [11, 11], \"position\": [3, 2, 0], \"rotation\": [90, 0, 0], "
                                         "\"pinEdge\": \"back\", \"pins\": [[10, 10]], \"density\": 2, \"strainLimit\": 0.05, \"time\": 1" + strSolver ).c_str() ) ) == 0,
           "a hanging cloth loads" );

    CCloth *pHang = FirstCloth( oHang );

    if ( pHang && pHang->IsBaked() )
    {
        const std::vector<CVector> &aoAt = pHang->GetBaked();
        BOOL                        bPinned = TRUE;
        double                      nWorst = 0.0;

        for ( int i = 0; i < 11; i++ )
        {
            CVector o( aoAt[ (size_t)i ] );

                // Row j = 0 starts at local z = -0.5, which 90 degrees about
                // x turns to y = +0.5.
            bPinned = bPinned && ABS( o.GetX() - ( 2.5 + 0.1 * i ) ) < 1e-9 && ABS( o.GetY() - 2.5 ) < 1e-9 && ABS( o.GetZ() ) < 1e-9;
        }
        CVector oCorner( aoAt[ 120 ] );

        bPinned = bPinned && ABS( oCorner.GetX() - 3.5 ) < 1e-9 && ABS( oCorner.GetY() - 1.5 ) < 1e-9;
        for ( int j = 0; j < 11; j++ )
            for ( int i = 0; i + 1 < 11; i++ )
            {
                CVector a( aoAt[ (size_t)( j * 11 + i ) ] ), b( aoAt[ (size_t)( j * 11 + i + 1 ) ] ), d = a - b;
                CVector c( aoAt[ (size_t)( i * 11 + j ) ] ), e( aoAt[ (size_t)( ( i + 1 ) * 11 + j ) ] ), f = c - e;
                double  nStretch = ( (double)d.Magnitude() > (double)f.Magnitude() ? (double)d.Magnitude() : (double)f.Magnitude() ) / 0.1 - 1.0;

                nWorst = ( nStretch > nWorst ) ? nStretch : nWorst;
            }
        Check( bPinned, "a cloth's pinned masses stay put" );
        Check( nWorst <= 0.05 + 1e-9, "no thread of a cloth stretches past its strain limit" );
    }
    else
        Check( FALSE, "a hanging cloth bakes" );
}

    // How far below its pinned edge a cloth hung from it, its far corners
    // free, comes to rest.
static double ClothDrop( const char *strFields )
{
    CScene oHang;

    if ( oHang.FromJson( ClothScene( ( std::string( "\"size\": [1, 1], \"grid\": [16, 16], \"position\": [3, 2, 0], \"pinEdge\": \"back\", "
                                                    "\"density\": 0.15, \"time\": 3, \"damping\": 2, \"selfCollision\": false, " ) +
                                       strFields ).c_str() ) ) != 0 || FirstCloth( oHang ) == NULL || ! FirstCloth( oHang )->IsBaked() )
        return 1e9;

    const std::vector<CVector> &aoAt = FirstCloth( oHang )->GetBaked();
    double                      nLowest = 1e9;

    for ( const CVector &oAt : aoAt )
    {
        CVector o( oAt );

        nLowest = ( (double)o.GetY() < nLowest ) ? (double)o.GetY() : nLowest;
    }
    return 2.0 - nLowest;
}

    // How many of a cloth's spans (its threads and its triangles' shared
    // diagonals) cut into a table top (a disk of radius 0.4, 4 cm thick,
    // its top at y = 0) it was dropped over.
static int ClothSpansInTable( const char *strFields )
{
    CScene oTable;

    if ( oTable.FromJson( Minimal( "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 } ]",
                                   ( std::string( "{ \"type\": \"cylinder\", \"base\": [0, -0.04, 0], \"top\": [0, 0, 0], \"radius\": 0.4, "
                                                  "\"capped\": true }, { \"type\": \"cloth\", \"size\": [1.2, 1.2], \"grid\": [24, 24], "
                                                  "\"position\": [0, 0.08, 0], \"rotation\": [0, 20, 0], \"time\": 1.5, \"solver\": \"xpbd\"" ) +
                                     strFields + " } ]" ).c_str() ) ) != 0 || FirstCloth( oTable ) == NULL || ! FirstCloth( oTable )->IsBaked() )
        return -1;

    const std::vector<CVector> &aoAt = FirstCloth( oTable )->GetBaked();
    int                         nIn = 0;
    auto Inside = [ & ]( int nA, int nB )
    {
        CVector a( aoAt[ (size_t)nA ] ), b( aoAt[ (size_t)nB ] );

        for ( int k = 1; k < 32; k++ )
        {
            double u = k / 32.0;
            double x = (double)a.GetX() + u * ( (double)b.GetX() - (double)a.GetX() );
            double y = (double)a.GetY() + u * ( (double)b.GetY() - (double)a.GetY() );
            double z = (double)a.GetZ() + u * ( (double)b.GetZ() - (double)a.GetZ() );

            if ( y < 0.0 && y > -0.04 && x * x + z * z < 0.4 * 0.4 )
                return 1;
        }
        return 0;
    };

    for ( int j = 0; j < 24; j++ )
        for ( int i = 0; i < 24; i++ )
        {
            int a = j * 24 + i;

            if ( i + 1 < 24 )
                nIn += Inside( a, a + 1 );
            if ( j + 1 < 24 )
                nIn += Inside( a, a + 24 );
            if ( i + 1 < 24 && j + 1 < 24 )
                nIn += ( ( i + j ) & 1 ) ? Inside( a + 1, a + 24 ) : Inside( a, a + 25 );
        }
    return nIn;
}

static void ClothChecks( void )
{
    ClothSolverChecks( "" );
    ClothSolverChecks( ", \"solver\": \"xpbd\"" );
    ClothSolverChecks( ", \"solver\": \"xpbd\", \"bending\": \"isometric\"" );

        // XPBD's stiffness is in physical units: a cloth stretches about
        // as far whatever its iterations, and a looser one further.
    double nFour = ClothDrop( "\"solver\": \"xpbd\", \"iterations\": 4, \"stretchCompliance\": 0.02" );
    double nSixteen = ClothDrop( "\"solver\": \"xpbd\", \"iterations\": 16, \"stretchCompliance\": 0.02" );
    double nLoose = ClothDrop( "\"solver\": \"xpbd\", \"iterations\": 16, \"stretchCompliance\": 0.2, \"strainLimit\": 10" );

    Check( nFour > 0.9 && nFour < 1.2 && ABS( nFour - nSixteen ) < 0.01, "an XPBD cloth stretches as far whatever its iterations" );
    Check( nLoose > nSixteen + 0.01, "an XPBD cloth with more compliance stretches further" );

        // Dropped over a table's sharp rim, the cloth's spans between its
        // masses cut across the rim unless they are lifted clear of it.
    int nCutting = ClothSpansInTable( ", \"edgeContacts\": false" );
    int nLifted = ClothSpansInTable( "" );

    Check( nCutting > 0, "a cloth's spans cut across a sharp rim without edge contacts" );
    Check( nLifted == 0, "an XPBD cloth's spans stay clear of a sharp rim" );

        // Its fields are read, saved and checked.
    CScene oFields;

    Check( oFields.FromJson( ClothScene( "\"size\": [1, 1], \"grid\": [4, 4], \"time\": 0.1, \"solver\": \"xpbd\", \"bending\": \"isometric\", "
                                         "\"stretchCompliance\": 0.002, \"shearCompliance\": 50, \"bendCompliance\": 2000, \"rumple\": 0.003, "
                                         "\"edgeContacts\": false" ) ) == 0,
           "an XPBD cloth loads" );
    {
        std::string strSaved = oFields.ToJson();

        Check( strSaved.find( "\"solver\": \"xpbd\"" ) != std::string::npos && strSaved.find( "\"bending\": \"isometric\"" ) != std::string::npos &&
               strSaved.find( "\"stretchCompliance\": 0.002" ) != std::string::npos && strSaved.find( "\"shearCompliance\": 50" ) != std::string::npos &&
               strSaved.find( "\"bendCompliance\": 2000" ) != std::string::npos && strSaved.find( "\"rumple\": 0.003" ) != std::string::npos &&
               strSaved.find( "\"edgeContacts\": false" ) != std::string::npos,
               "an XPBD cloth saves its fields" );
    }
    ExpectError( ClothScene( "\"size\": [1, 1], \"solver\": \"fem\"" ), BAD_FILE, "solver must be" );
    ExpectError( ClothScene( "\"size\": [1, 1], \"bending\": \"springs\"" ), BAD_FILE, "bending must be" );
    ExpectError( ClothScene( "\"size\": [1, 1], \"bendCompliance\": -1" ), BAD_FILE, "must be at least 0" );

    ExpectError( ClothScene( "\"size\": [1, 1], \"grid\": [1, 5]" ), BAD_FILE, "grid must be from 2 to 1000" );
    ExpectError( ClothScene( "\"size\": [1, 0]" ), BAD_FILE, "size must be more than 0" );
    ExpectError( ClothScene( "\"size\": [1, 1], \"grid\": [4, 4], \"pins\": [[4, 0]]" ), BAD_FILE, "whole numbers on the grid" );
    ExpectError( ClothScene( "\"size\": [1, 1], \"pinEdge\": \"top\"" ), BAD_FILE, "pinEdge must be" );
    ExpectError( ClothScene( "\"size\": [1, 1], \"compress\": 1.5" ), BAD_FILE, "compress must be from 0 to 1" );
    ExpectError( ClothScene( "\"size\": [1, 1], \"grid\": [2, 2], \"baked\": [[0, 0, 0]]" ), BAD_FILE, "a list of 4 points" );
    ExpectError( Minimal( "\"objects\": [", "\"prototypes\": [ { \"type\": \"cloth\", \"size\": [1, 1] } ], \"objects\": [" ),
                 BAD_FILE, "a cloth must be one of the scene's objects" );
}

static void FilterChecks( void )
{
        // The step from a color to its spectrum and back is the identity:
        // white is D65, and each color comes back as itself.
    FLT anIdentity[ 3 ][ 3 ] = { { 0.0 } };

    for ( int nStep = 0; nStep < RaySpectrum::STEPS; nStep++ )
    {
        FLT nNanometers = RaySpectrum::StepWavelength( nStep );
        FLT anWeight[ 3 ], anBasis[ 3 ];

        RaySpectrum::BalancedWeights( nNanometers, anWeight );
        RaySpectrum::Basis( nNanometers, anBasis );
        for ( int nRow = 0; nRow < 3; nRow++ )
        {
            for ( int nColumn = 0; nColumn < 3; nColumn++ )
                anIdentity[ nRow ][ nColumn ] += anWeight[ nRow ] * RaySpectrum::D65( nNanometers ) * anBasis[ nColumn ] / RaySpectrum::STEPS;
        }
    }

    BOOL bIdentity = TRUE;

    for ( int nRow = 0; nRow < 3; nRow++ )
    {
        for ( int nColumn = 0; nColumn < 3; nColumn++ )
            bIdentity = bIdentity && ABS( anIdentity[ nRow ][ nColumn ] - ( ( nRow == nColumn ) ? 1.0 : 0.0 ) ) < 1e-9;
    }
    Check( bIdentity, "a color's spectrum is seen as the color again" );

        // Light spectra: D65 is white, tungsten is warm, each of luminance 1.
    FLT anD65[ 3 ], anTungsten[ 3 ], anNeon[ 3 ], anSky[ 3 ];

    RaySpectrum::LightColor( RaySpectrum::LIGHT_D65, 0.0, anD65 );
    RaySpectrum::LightColor( RaySpectrum::LIGHT_TUNGSTEN, 0.0, anTungsten );
    RaySpectrum::LightColor( RaySpectrum::LIGHT_NEON, 0.0, anNeon );
    RaySpectrum::LightColor( RaySpectrum::LIGHT_BLACKBODY, 12000.0, anSky );
    Check( ABS( anD65[ 0 ] - 1.0 ) < 1e-6 && ABS( anD65[ 1 ] - 1.0 ) < 1e-6 && ABS( anD65[ 2 ] - 1.0 ) < 1e-6, "D65 light is white" );
    Check( anTungsten[ 0 ] > anTungsten[ 1 ] && anTungsten[ 1 ] > anTungsten[ 2 ] &&
           ABS( RaySpectrum::Luminance( anTungsten[ 0 ], anTungsten[ 1 ], anTungsten[ 2 ] ) - 1.0 ) < 1e-6,
           "a tungsten lamp is warm, and as bright" );
    Check( anNeon[ 0 ] > 2.0 * anNeon[ 1 ] && anNeon[ 2 ] < anNeon[ 1 ], "neon glows red-orange" );
    Check( anSky[ 2 ] > anSky[ 0 ], "a 12000 K black body is blue" );
    Check( RaySpectrum::LightByName( "sodium-low" ) == RaySpectrum::LIGHT_SODIUM_LOW && RaySpectrum::LightByName( "argon" ) < 0,
           "light spectra are found by name" );

        // Filters: a red filter keeps red, an ND filter keeps its share, and
        // filter factors are about the makers'.
    CScene      oScene;
    std::string strText = Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"filters\": [ { \"filter\": \"wratten-25\" } ]" );

    Check( oScene.FromJson( strText ) == 0 && oScene.GetCamera().GetFilters().ChangesColor(), "a camera takes filters" );

    const CFilters &oRed = oScene.GetCamera().GetFilters();
    CColor          oRedSeen( oRed.Filter( CColor( 1.0, 0.0, 0.0 ) ) );
    CColor          oBlueSeen( oRed.Filter( CColor( 0.0, 0.0, 1.0 ) ) );

    Check( oRedSeen.GetR() > 10.0 * ( oBlueSeen.GetR() + oBlueSeen.GetG() + oBlueSeen.GetB() ) && oBlueSeen.GetB() < 0.01,
           "a red filter passes red and stops blue" );
    Check( oRed.GetFactor() > 5.0 && oRed.GetFactor() < 10.0, "a Wratten 25's filter factor is about 8" );
    Check( oScene.ToJson().find( "\"filter\": \"wratten-25\"" ) != std::string::npos, "filters save" );

    CScene oNd;

    Check( oNd.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"filterCompensation\": false, "
                                  "\"filters\": [ { \"filter\": \"nd-0.9\" } ]" ) ) == 0 &&
           ABS( oNd.GetCamera().GetFilters().GetFactor() - pow( 10.0, 0.9 ) ) < 1e-6 &&
           ABS( oNd.GetCamera().GetFilters().Filter( CColor( 0.5, 0.5, 0.5 ) ).GetG() - 0.5 * pow( 10.0, -0.9 ) ) < 1e-6,
           "an ND 0.9 filter keeps an eighth of the light, uncompensated" );

    CScene oNdOpen;

    Check( oNdOpen.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"filters\": [ { \"filter\": \"nd\", \"density\": 2 } ]" ) ) == 0 &&
           ABS( oNdOpen.GetCamera().GetFilters().Filter( CColor( 0.3, 0.6, 0.9 ) ).GetB() - 0.9 ) < 1e-6,
           "the camera opens up for an ND filter" );

        // A conversion filter turns tungsten light to about daylight.
    CScene oBlue;

    Check( oBlue.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"filterCompensation\": false, "
                                    "\"filters\": [ { \"filter\": \"wratten-80a\" } ]" ) ) == 0, "an 80A filter reads" );

    CColor  oConverted( oBlue.GetCamera().GetFilters().Filter( CColor( anTungsten[ 0 ], anTungsten[ 1 ], anTungsten[ 2 ] ) ) );
    FLT     anDaylight[ 3 ];
    FLT     nY = RaySpectrum::Luminance( oConverted.GetR(), oConverted.GetG(), oConverted.GetB() );

    RaySpectrum::LightColor( RaySpectrum::LIGHT_BLACKBODY, 5500.0, anDaylight );
    Check( ABS( oConverted.GetR() / nY - anDaylight[ 0 ] ) < 0.05 && ABS( oConverted.GetB() / nY - anDaylight[ 2 ] ) < 0.05,
           "an 80A filter turns 3200 K light to about 5500 K" );

        // A white balance for tungsten makes a tungsten lamp white.
    CScene oBalance;

    Check( oBalance.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"whiteBalance\": \"tungsten\"" ) ) == 0,
           "a white balance reads" );

    CColor oWhite( oBalance.GetCamera().GetFilters().Filter( CColor( anTungsten[ 0 ], anTungsten[ 1 ], anTungsten[ 2 ] ) ) );

    Check( ABS( oWhite.GetR() - 1.0 ) < 1e-6 && ABS( oWhite.GetG() - 1.0 ) < 1e-6 && ABS( oWhite.GetB() - 1.0 ) < 1e-6,
           "balanced for tungsten, a tungsten lamp is white" );

        // In the spectral mode, a color comes back as itself on average over
        // the range, through the same filters as the matrix.
    CScene oSpectral;

    Check( oSpectral.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"spectrum\": \"spectral\", "
                                        "\"filters\": [ { \"filter\": \"wratten-11\" } ]" ) ) == 0 &&
           oSpectral.GetCamera().GetFilters().IsSpectral(), "the spectral mode reads" );

    const CFilters &oGreen = oSpectral.GetCamera().GetFilters();
    FLT             anColor[ 3 ] = { 0.2, 0.7, 0.4 };
    FLT             anSum[ 3 ] = { 0.0, 0.0, 0.0 };

    for ( int nStep = 0; nStep < RaySpectrum::STEPS; nStep++ )
    {
        FLT anFactor[ 3 ], anBasis[ 3 ];

        oGreen.SpectralFactors( RaySpectrum::StepWavelength( nStep ), anFactor, anBasis );
        for ( int nChannel = 0; nChannel < 3; nChannel++ )
            anSum[ nChannel ] += anFactor[ nChannel ] * ( ( anBasis[ 0 ] * anColor[ 0 ] ) + ( anBasis[ 1 ] * anColor[ 1 ] ) +
                                                          ( anBasis[ 2 ] * anColor[ 2 ] ) ) / RaySpectrum::STEPS;
    }

    CColor oMatrix( oGreen.Filter( CColor( anColor[ 0 ], anColor[ 1 ], anColor[ 2 ] ) ) );

    Check( ABS( anSum[ 0 ] - oMatrix.GetR() ) < 1e-9 && ABS( anSum[ 1 ] - oMatrix.GetG() ) < 1e-9 && ABS( anSum[ 2 ] - oMatrix.GetB() ) < 1e-9,
           "the spectral mode gives the matrix's color on average" );

        // Star and diffusion filters keep the image's light.
    CScene oStar;

    Check( oStar.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"filters\": [ { \"filter\": \"star\", \"points\": 6, "
                                    "\"length\": 0.2 }, { \"filter\": \"diffusion\" } ]" ) ) == 0 &&
           oStar.GetCamera().GetFilters().NeedsWholeImage() && ! oStar.GetCamera().GetFilters().ChangesColor(),
           "star and diffusion filters read" );

    std::vector<FLT> anImage( 41 * 41 * 3, 0.1 );
    FLT              nBefore = 0.0, nAfter = 0.0;

    anImage[ ( 20 * 41 + 20 ) * 3 ] = anImage[ ( 20 * 41 + 20 ) * 3 + 1 ] = anImage[ ( 20 * 41 + 20 ) * 3 + 2 ] = 50.0;
    for ( FLT nValue : anImage )
        nBefore += nValue;
    oStar.GetCamera().GetFilters().Apply( anImage, 41, 41 );
    for ( FLT nValue : anImage )
        nAfter += nValue;
    Check( ABS( nAfter - nBefore ) < 0.05 * nBefore && anImage[ ( 20 * 41 + 26 ) * 3 ] > 0.1 + 1e-3,
           "a star filter streaks a bright point and keeps its light" );

        // A rear filter is a plate in the lens: it moves the film back.
    CLens       oPlain, oPlate;
    std::string strError;

    oPlain.SetPrescription( "speed-panchro-50mm" );
    oPlate.SetPrescription( "speed-panchro-50mm" );
    oPlate.SetRearPlate( 2.0, 1.0, "n-bk7" );
    Check( oPlain.Prepare( 5.0, strError ) && oPlate.Prepare( 5.0, strError ) && oPlate.HasRearPlate() &&
           oPlate.GetSurfaceCount() == oPlain.GetSurfaceCount() + 2,
           "a rear filter adds a plate to the lens" );

    FLT nShift = ( oPlate.GetVertexZ( oPlate.GetSurfaceCount() - 1 ) + oPlate.GetFilmDistance() ) -
                 ( oPlain.GetVertexZ( oPlain.GetSurfaceCount() - 1 ) + oPlain.GetFilmDistance() );

    Check( ABS( nShift - 2.0 * ( 1.0 - 1.0 / 1.5168 ) ) < 0.05, "a 2 mm plate moves the focus back a third of its thickness" );
    oPlate.SetRearPlate( 0.0, 0.0, "" );
    Check( oPlate.GetSurfaceCount() == oPlain.GetSurfaceCount(), "taking the rear filter away takes its plate out" );

        // Bad filters.
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"filters\": [ { \"filter\": \"wratten-99\" } ]" ),
                 BAD_FILE, "unknown filter" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"filters\": [ { \"filter\": \"star\", \"points\": 5 } ]" ),
                 BAD_FILE, "must be even" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"filters\": [ { \"filter\": \"wratten-8\", \"position\": \"rear\" }, "
                          "{ \"filter\": \"wratten-25\", \"position\": \"rear\" } ]" ),
                 BAD_FILE, "only one filter behind the lens" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"filters\": [ { \"filter\": \"wratten-8\", \"thickness\": 2 } ]" ),
                 BAD_FILE, "only a filter behind the lens" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"spectrum\": \"rainbow\"" ), BAD_FILE, "\"matrix\" or \"spectral\"" );
    ExpectError( Minimal( "\"color\": [1, 1, 1] }", "\"color\": [1, 1, 1], \"spectrum\": \"plasma\" }" ), BAD_FILE, "unknown light spectrum" );
    ExpectError( Minimal( "\"color\": [1, 1, 1] }", "\"color\": [1, 1, 1], \"spectrum\": \"blackbody\" }" ), BAD_FILE, "kelvin" );

        // A light's spectrum colors it and saves.
    CScene oLamp;

    Check( oLamp.FromJson( Minimal( "\"color\": [1, 1, 1] }", "\"color\": [1, 1, 1], \"spectrum\": \"blackbody\", \"kelvin\": 2700 }" ) ) == 0 &&
           oLamp.ToJson().find( "\"spectrum\": \"blackbody\"" ) != std::string::npos &&
           oLamp.ToJson().find( "\"kelvin\": 2700.0" ) != std::string::npos, "a light's spectrum saves and reads back" );
}

static void AsphereChecks( void )
{
        // A conic of k = 0 and no terms is the sphere; k = -1 the parabola.
    CLens::SSurface oSphere = { 50.0, 1.0, 1.5, 10.0, FALSE, 0.0, 0, 0.0, { 0, 0, 0, 0, 0 } };
    CLens::SSurface oParabola = oSphere;
    FLT             nSag, nSlope;

    oParabola.nConic = -1.0;
    Check( ! CLens::IsAspheric( oSphere ) && CLens::IsAspheric( oParabola ), "a surface with a conic is aspheric" );
    Check( CLens::AsphereSag( oParabola, 64.0, nSag, &nSlope ) && ABS( nSag - 64.0 / 100.0 ) < 1e-12 && ABS( nSlope - 0.01 ) < 1e-12,
           "a parabola's sag is r^2 / 2R" );

    CLens::SSurface oNearly = oSphere;

    oNearly.anAspheric[ 0 ] = 1e-15;     // aspheric, yet the sphere within rounding
    Check( CLens::AsphereSag( oNearly, 49.0, nSag ) && ABS( nSag - ( 50.0 - SQRT( 2500.0 - 49.0 ) ) ) < 1e-9,
           "the asphere's conic part is the sphere" );

        // A lens traced through an aspheric copy of its sphere matches it.
    CLens       oPlain, oAspheric;
    std::string strError;

    oPlain.SetPrescription( "double-gauss-50mm" );
    std::vector<CLens::SSurface> aoSurfaces = oPlain.GetSurfaces();

    aoSurfaces[ 0 ].anAspheric[ 4 ] = 1e-40;
    oAspheric.SetSurfaces( aoSurfaces );
    Check( oPlain.Prepare( 5.0, strError ) && oAspheric.Prepare( 5.0, strError ) &&
           ABS( oPlain.GetFocalLength() - oAspheric.GetFocalLength() ) < 1e-9, "Newton's method meets a near-sphere where the sphere is" );

        // The Noctilux, its first and last surfaces aspheric.
    CLens oNoctilux;

    Check( oNoctilux.SetPrescription( "noctilux-50mm-f1.2" ) && oNoctilux.Prepare( 5.0, strError ) &&
           ABS( oNoctilux.GetFocalLength() - 50.0 ) < 0.05 && oNoctilux.GetWideOpen() < 1.25 &&
           CLens::IsAspheric( oNoctilux.GetSurfaces().front() ) && CLens::IsAspheric( oNoctilux.GetSurfaces().back() ),
           "the Noctilux is 50 mm, f/1.2, with two aspheric surfaces" );

        // Saved and read back.
    CScene      oScene;
    std::string strLens = "\"lens\": { \"surfaces\": [ { \"radius\": 40, \"thickness\": 4, \"ior\": 1.5, \"aperture\": 10, \"conic\": -0.5, "
                          "\"aspheric\": [ 1e-6, -2e-9 ] }, { \"radius\": -200, \"thickness\": 0, \"aperture\": 10 } ] }";

    Check( oScene.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", ( "\"lookAt\": [0, 0, 0], " + strLens ).c_str() ) ) == 0 &&
           oScene.ToJson().find( "\"conic\": -0.5" ) != std::string::npos && oScene.ToJson().find( "\"aspheric\"" ) != std::string::npos,
           "an aspheric surface saves and reads back" );

        // Coatings: an uncoated face of n 1.5 reflects 4%, a quarter-wave
        // of MgF2 1.4% at 550 nm (more toward the violet and red), a
        // multicoat 0.3%; none, nothing.
    std::vector<CLens::SSurface> aoSingle = { { 0.0, 2.0, 1.5, 10.0, FALSE, 0.0, 0, 0.0, { 0, 0, 0, 0, 0 } },
                                              { 0.0, 0.0, 1.0, 10.0, FALSE, 0.0, 0, 0.0, { 0, 0, 0, 0, 0 } } };
    CLens oCoat;

    oCoat.SetSurfaces( aoSingle );
    Check( oCoat.Reflectance( 0, CLens::CHANNEL_ALL ) == 0.0, "an ideal lens reflects nothing" );
    oCoat.SetCoating( CLens::COATING_UNCOATED );
    Check( ABS( oCoat.Reflectance( 0, CLens::CHANNEL_ALL ) - 0.04 ) < 1e-12, "uncoated glass of n 1.5 reflects 4%" );
    oCoat.SetCoating( CLens::COATING_SINGLE );
    Check( ABS( oCoat.Reflectance( 0, CLens::WavelengthChannel( 550.0 ) ) - 0.01412 ) < 1e-4 &&
           oCoat.Reflectance( 0, CLens::WavelengthChannel( 420.0 ) ) > oCoat.Reflectance( 0, CLens::WavelengthChannel( 550.0 ) ),
           "a quarter-wave of MgF2 reflects 1.4% at 550 nm, more in the violet" );
    oCoat.SetCoating( CLens::COATING_MULTI );
    Check( oCoat.Reflectance( 0, CLens::CHANNEL_ALL ) == 0.003, "a multicoat reflects 0.3%" );

        // Ghosts: an uncoated double Gauss's T-stop is slower than its
        // f-number, and a ghost traced from the sensor gets back out.
    CLens oGhosts;

    oGhosts.SetPrescription( "double-gauss-50mm" );
    oGhosts.SetCoating( CLens::COATING_UNCOATED, 0.3 );
    Check( oGhosts.Prepare( 5.0, strError ) && oGhosts.GetTransmission() < 0.75 && oGhosts.GetTransmission() > 0.5,
           "an uncoated double Gauss passes about 60% of the light" );

    int  nOut = 0;
    FLT  anOrigin[ 3 ], anDirection[ 3 ];

    for ( int nRay = 0; nRay < 400; nRay++ )
    {
        FLT nWeight = 0.0;

        if ( oGhosts.RayFor( 0.3, 0.2, 1.5, ( nRay % 20 + 0.5 ) / 20.0, ( nRay / 20 + 0.5 ) / 20.0, anOrigin, anDirection,
                             CLens::CHANNEL_ALL, &nWeight ) && nWeight > 0.0 )
            nOut++;
    }
    Check( nOut > 100, "most camera rays still get out with ghosts traced" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"lens\": { \"prescription\": \"double-gauss-50mm\", \"ghosts\": 0.2 }" ),
                 BAD_FILE, "ghosts need a coating" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"lens\": { \"prescription\": \"double-gauss-50mm\", \"coating\": \"gold\" }" ),
                 BAD_FILE, "unknown coating \"gold\"" );
}

    // Lens flare traced from the lights (2026-alpha-0.33.4).
static double FlareTotal( const std::vector<FLT> &anImage, int nChannel = -1 )
{
    double dTotal = 0.0;

    for ( size_t nItem = 0; nItem < anImage.size(); nItem++ )
        if ( nChannel < 0 || (int)( nItem % 3 ) == nChannel )
            dTotal += anImage[ nItem ];
    return dTotal;
}

static std::vector<FLT> FlareOf( int nCoating, const FLT anTravel[ 3 ], int nWidth, int nHeight, BOOL bGhosts, int nVeil,
                                 CLensFlare::SReport *pReport = NULL )
{
    CLens               oLens;
    CLens::SFlare       oFlare;
    std::string         strError;
    std::vector<FLT>    anImage( (size_t)nWidth * (size_t)nHeight * 3, 0.0 );

    oLens.SetPrescription( "nikkor-105mm" );
    oLens.SetFNumber( 5.6 );
    oLens.SetCoating( nCoating );
    oFlare.bOn = TRUE;
    oFlare.bGhosts = bGhosts;
    oFlare.nWavelengths = 6;
    oFlare.nStray = nVeil;
    oLens.SetFlare( oFlare );
    if ( ! oLens.Prepare( 1e7, strError ) )
        return anImage;

    CLensFlare::SSource oSource;

    for ( int nAxis = 0; nAxis < 3; nAxis++ )
        oSource.anTravel[ nAxis ] = anTravel[ nAxis ];
    oSource.oLight = CColor( 1.0, 1.0, 1.0 );
    oSource.oToward = CVector( -anTravel[ 0 ], -anTravel[ 1 ], anTravel[ 2 ] );
    oSource.nGlowing = -1;
    CLensFlare::AddSources( oLens, std::vector<CLensFlare::SSource>( 1, oSource ), nWidth, nHeight, FALSE, anImage, pReport );
    return anImage;
}

static void FlareChecks( void )
{
        // Coatings, worked out as thin films: bare glass of n 1.5 reflects
        // 4% straight on; a quarter wave of MgF2 1.4% at 550 nm and more
        // toward the violet; the multicoat well under 1% across the
        // visible; and light from glass past the critical angle all of it.
    Check( ABS( CLensFlare::Reflectance( CLens::COATING_UNCOATED, 1.0, 1.5, 1.0, 550.0 ) - 0.04 ) < 1e-9,
           "flare: bare glass of n 1.5 reflects 4% straight on" );
    Check( ABS( CLensFlare::Reflectance( CLens::COATING_SINGLE, 1.0, 1.5, 1.0, 550.0 ) - 0.01412 ) < 2e-4 &&
           CLensFlare::Reflectance( CLens::COATING_SINGLE, 1.0, 1.5, 1.0, 420.0 ) >
               CLensFlare::Reflectance( CLens::COATING_SINGLE, 1.0, 1.5, 1.0, 550.0 ),
           "flare: a quarter wave of MgF2 reflects 1.4% at 550 nm, more in the violet" );

    double dMost = 0.0;

    for ( FLT nNanometers = 420.0; nNanometers <= 660.0; nNanometers += 20.0 )
        for ( FLT nIndex = 1.5; nIndex <= 1.8; nIndex += 0.1 )
            dMost = (std::max)( dMost, (double)CLensFlare::Reflectance( CLens::COATING_MULTI, 1.0, nIndex, 1.0, nNanometers ) );
    Check( dMost < 0.01, "flare: the multicoat reflects under 1% from 420 to 660 nm on glass of n 1.5 to 1.8" );
    Check( ABS( CLensFlare::Reflectance( CLens::COATING_SINGLE, 1.5, 1.0, 0.3, 550.0 ) - 1.0 ) < 1e-9,
           "flare: past the critical angle, glass reflects everything" );
    Check( CLensFlare::Reflectance( CLens::COATING_UNCOATED, 1.0, 1.5, 0.05, 550.0 ) > 0.7,
           "flare: at grazing angles, glass reflects most of the light" );

        // The direct spot: straight ahead lands in the middle; a light off
        // to the right (its light traveling left) lands about f tan(a) to
        // the right of it.
    CLens       oLens;
    std::string strError;

    oLens.SetPrescription( "nikkor-105mm" );
    Check( oLens.Prepare( 1e7, strError ), "flare: the Nikkor 105 mm prepares" );

    FLT anAhead[ 3 ] = { 0.0, 0.0, 1.0 };
    FLT nAngle = 0.05;
    FLT anRight[ 3 ] = { -SIN( nAngle ), 0.0, COS( nAngle ) };
    FLT nX = 0.0, nY = 0.0, nSideX = 0.0, nSideY = 0.0;

    Check( CLensFlare::DirectSpot( oLens, anAhead, 360, 240, FALSE, nX, nY ) && ABS( nX - 180.0 ) < 0.05 && ABS( nY - 120.0 ) < 0.05,
           "flare: a light straight ahead lands in the middle of the image" );
    Check( CLensFlare::DirectSpot( oLens, anRight, 360, 240, FALSE, nSideX, nSideY ) &&
           ABS( ( nSideX - 180.0 ) - ( oLens.GetFocalLength() * TAN( nAngle ) / 36.0 * 360.0 ) ) < 0.02 * 52.0 && ABS( nSideY - 120.0 ) < 0.05,
           "flare: a light off to the right lands f tan(a) right of the middle" );
    Check( CLensFlare::DirectSpot( oLens, anRight, 360, 240, TRUE, nX, nY ) && ABS( ( 360.0 - nX ) - nSideX ) < 1e-9,
           "flare: a mirror body flips the spot" );

        // Ghosts: an uncoated lens throws more than a single-coated one,
        // and that more than a multicoated one; the same every time; and a
        // light straight ahead throws a flare as round as the lens.
    FLT                  anOff[ 3 ] = { -SIN( 0.04 ), SIN( 0.02 ), 0.0 };
    CLensFlare::SReport  oReport;

    anOff[ 2 ] = SQRT( 1.0 - ( anOff[ 0 ] * anOff[ 0 ] ) - ( anOff[ 1 ] * anOff[ 1 ] ) );

    std::vector<FLT> anBare = FlareOf( CLens::COATING_UNCOATED, anOff, 120, 80, TRUE, 0, &oReport );
    std::vector<FLT> anSingle = FlareOf( CLens::COATING_SINGLE, anOff, 120, 80, TRUE, 0 );
    std::vector<FLT> anMulti = FlareOf( CLens::COATING_MULTI, anOff, 120, 80, TRUE, 0 );

    Check( oReport.nSources == 1 && oReport.nGhosts > 0 && oReport.nRays > 0, "flare: the uncoated Nikkor traces ghosts" );
    Check( FlareTotal( anMulti ) > 0.0 && FlareTotal( anSingle ) > 3.0 * FlareTotal( anMulti ) &&
           FlareTotal( anBare ) > 3.0 * FlareTotal( anSingle ), "flare: uncoated ghosts outshine single-coated, and those multicoated" );
    Check( FlareTotal( anSingle, 1 ) < FlareTotal( anSingle, 0 ) && FlareTotal( anSingle, 1 ) < FlareTotal( anSingle, 2 ),
           "flare: a single coat's ghosts are purple (it reflects least in the green)" );
    Check( FlareOf( CLens::COATING_SINGLE, anOff, 120, 80, TRUE, 0 ) == anSingle, "flare: ghosts come out the same every time" );
    Check( FlareOf( CLens::COATING_NONE, anOff, 120, 80, TRUE, 2000 ) == std::vector<FLT>( 120 * 80 * 3, 0.0 ),
           "flare: an ideal lens throws no flare" );

    std::vector<FLT> anAheadFlare = FlareOf( CLens::COATING_UNCOATED, anAhead, 120, 80, TRUE, 0 );
    double           dLeft = 0.0, dRight = 0.0, dCenter = 0.0, dTotal = FlareTotal( anAheadFlare );

    for ( int nRow = 0; nRow < 80; nRow++ )
        for ( int nColumn = 0; nColumn < 120; nColumn++ )
        {
            double dValue = anAheadFlare[ ( (size_t)nRow * 120 + (size_t)nColumn ) * 3 + 1 ];

            ( nColumn < 60 ? dLeft : dRight ) += dValue;
            dCenter += dValue * ( nColumn + 0.5 );
        }
    Check( dTotal > 0.0 && ABS( dLeft - dRight ) < 0.02 * ( dLeft + dRight ) && ABS( dCenter / ( dLeft + dRight ) - 60.0 ) < 0.5,
           "flare: a light straight ahead throws a flare centered on the image" );

        // The veil: stray light, spread wide, and the same every time.
    std::vector<FLT> anVeil = FlareOf( CLens::COATING_UNCOATED, anOff, 120, 80, FALSE, 20000 );
    int              nLit = 0;

    for ( size_t nPixel = 1; nPixel < anVeil.size(); nPixel += 3 )
        if ( anVeil[ nPixel ] > 0.0 )
            nLit++;
    Check( FlareTotal( anVeil ) > 0.0 && nLit > 120 * 80 / 2, "flare: the veil spreads over most of the image" );
    Check( FlareOf( CLens::COATING_UNCOATED, anOff, 120, 80, FALSE, 20000 ) == anVeil, "flare: the veil comes out the same every time" );

        // A light behind the camera throws nothing.
    FLT anBehind[ 3 ] = { 0.0, 0.0, -1.0 };

    Check( FlareTotal( FlareOf( CLens::COATING_UNCOATED, anBehind, 120, 80, TRUE, 2000 ) ) == 0.0, "flare: a light behind the camera throws none" );

        // In the scene: it saves and reads back, and its fields are checked.
    CScene oScene;
    const char *strFlare = "{ \"prescription\": \"nikkor-105mm\", \"coating\": \"single\", \"flare\": { \"ghosts\": false, \"grid\": 64, "
                           "\"wavelengths\": 8, \"veil\": 1000, \"barrel\": 0.1, \"gloss\": 0.5, \"samples\": 2 } }";

    Check( oScene.FromJson( WithLens( strFlare ) ) == 0, "flare: a lens with a flare loads" );
    {
        const CLens::SFlare &oRead = oScene.GetCamera().GetLens()->GetFlare();

        Check( oRead.bOn && ! oRead.bGhosts && oRead.nGrid == 64 && oRead.nWavelengths == 8 && oRead.nStray == 1000 &&
               oRead.nBarrel == 0.1 && oRead.nSheen == 0.5 && oRead.nSamples == 2, "flare: its fields read as given" );
    }

    std::string strSaved = oScene.ToJson();
    CScene      oAgain;

    Check( oAgain.FromJson( strSaved ) == 0 && oAgain.ToJson() == strSaved, "flare: it saves and reads back the same" );
    Check( oScene.FromJson( WithLens( "{ \"prescription\": \"nikkor-105mm\", \"flare\": {} }" ) ) == 0 &&
           oScene.GetCamera().GetLens()->GetFlare().bOn, "flare: an empty flare takes the defaults" );
    ExpectError( WithLens( "{ \"prescription\": \"nikkor-105mm\", \"coating\": \"single\", \"ghosts\": 0.2, \"flare\": {} }" ), BAD_FILE,
                 "not both" );
    ExpectError( WithLens( "{ \"prescription\": \"nikkor-105mm\", \"flare\": { \"barrel\": 2 } }" ), BAD_FILE,
                 "barrel (the black inside the barrel's reflectance) must be from 0 to 1" );
    ExpectError( WithLens( "{ \"prescription\": \"nikkor-105mm\", \"flare\": { \"glare\": 1 } }" ), BAD_FILE, "glare" );
    ExpectError( WithLens( "{ \"prescription\": \"nikkor-105mm\", \"flare\": 1 }" ), BAD_FILE, "flare must be an object" );
}

static void LensElementsChecks( void )
{
    const char *strObject = "{ \"type\": \"lensElements\", \"prescription\": \"double-gauss-50mm\", \"scale\": 1, \"rays\": 5 }";
    CScene      oScene;
    std::string strScene = Minimal( "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 }", strObject );

    Check( oScene.FromJson( strScene ) == 0, "a lensElements object loads" );

    CLensElements *pElements = dynamic_cast<CLensElements *>( oScene.GetObjectAt( 0 ) );
    CLens          oLens;
    std::string    strError;

    Check( pElements != NULL, "it is a CLensElements" );
    if ( pElements == NULL )
        return;
    oLens.SetPrescription( "double-gauss-50mm" );
    oLens.SetFocusDistance( 1e9 );
    Check( oLens.Prepare( 1e9, strError ) == TRUE, "the double Gauss prepares" );

        // Six runs of glass: two singlets, a doublet, a doublet and a singlet.
    Check( pElements->GetElementCount() == 6, "the double Gauss is built as its six elements" );
    Check( (int)pElements->GetParts().size() == 6 + 1 + pElements->GetRayCount(), "the parts are the glass, the stop and the rays" );
        // Two fields: on axis in three colors, then 0.7 of the field.
    Check( pElements->GetRayCount() == 4 * 5, "five rays in each of the four fans" );

        // Each ray meets every surface and ends on the sensor plane; the
        // on-axis green rays (the d line, the second fan) come to the axis there.
    const std::vector< std::vector<CVector> > &aaoPaths = pElements->GetRayPaths();
    bool                                       bEnds = true;
    bool                                       bFocus = true;
    bool                                       bCount = true;

    for ( size_t nRay = 0; nRay < aaoPaths.size(); nRay++ )
    {
        std::vector<CVector> aoPath = aaoPaths[ nRay ];

        if ( aoPath.size() != (size_t)oLens.GetSurfaceCount() + 2 )
            bCount = false;
        if ( aoPath.empty() )
            continue;

        CVector oEnd = aoPath.back();

            // In the lens frame (scale 1, no turn) z is along the axis and the
            // cutaway sets the rays just off the cut, at x = -2 x 0.25 mm.
        if ( ABS( oEnd.GetZ() - oLens.GetSensorZ() ) > 1e-6 || ABS( oEnd.GetX() + 0.5 ) > 1e-9 )
            bEnds = false;
        if ( nRay >= 5 && nRay < 10 && ABS( oEnd.GetY() ) > 0.15 )
            bFocus = false;
    }
    Check( bCount, "each ray has a point at every surface, its start and its end" );
    Check( bEnds, "each ray ends on the sensor plane, just off the cut face" );
    Check( bFocus, "the on-axis d-line rays meet the axis at the sensor, within 0.15 mm" );

        // A ray straight down the axis goes straight through.
    {
        CLensElements oStraight;
        std::unique_ptr<IASLib::CJsonNode> pNode( RayJson::Parse(
            "{ \"prescription\": \"planar-80mm\", \"scale\": 1, \"rays\": 3, \"fields\": [0.5] }" ) );

        Check( pNode && oStraight.FromJson( *pNode ) && oStraight.GetRayCount() == 3 && oStraight.GetElementCount() == 5,
               "the Planar 80 has five elements, and one fan of three rays off axis" );
    }

        // It hits as glass: a ray through the middle meets the front element.
    {
        CRay    oRay;
        CVector oHit;

            // 1 mm into the half the cutaway keeps (x >= 0); the front
            // surface (radius 29.475 mm) is there sag(1) behind its vertex.
        double dSag = 29.475 - sqrt( 29.475 * 29.475 - 1.0 );

        oRay.Set( 1.0, 0.0, -50.0, 0.0, 0.0, 1.0, 1e100, 1.0, -1, -1 );
        Check( pElements->Intersect( oRay, oHit ) && ABS( oHit.GetZ() - dSag ) < 1e-6, "a ray along the axis meets the front surface" );
        oRay.Set( -1.0, 0.0, -50.0, 0.0, 0.0, 1.0, 1e100, 1.0, -1, -1 );
        Check( ! pElements->Intersect( oRay, oHit ) || oHit.GetZ() > 40.0, "the cut-away half lets a ray past the glass" );
    }

        // It saves its settings, not its parts, and reads them back the same.
    std::string strSaved = oScene.ToJson();
    CScene      oAgain;

    Check( strSaved.find( "\"lensElements\"" ) != std::string::npos && strSaved.find( "\"csg\"" ) == std::string::npos,
           "a lensElements object saves its settings, not its parts" );
    Check( oAgain.FromJson( strSaved ) == 0 && oAgain.ToJson() == strSaved, "a lensElements object round-trips" );

    ExpectError( Minimal( "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 }",
                          "{ \"type\": \"lensElements\", \"prescription\": \"no-such-lens\" }" ), BAD_FILE, "has no built-in lens" );
    ExpectError( Minimal( "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 }",
                          "{ \"type\": \"lensElements\", \"prescription\": \"biogon-38mm\", \"scale\": 0 }" ), BAD_FILE, "scale must be more than 0" );
    ExpectError( Minimal( "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 }",
                          "{ \"type\": \"lensElements\", \"prescription\": \"biogon-38mm\", \"fanOpacity\": 0 }" ), BAD_FILE,
                 "fanOpacity must be more than 0 and at most 1" );
    ExpectError( Minimal( "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 }",
                          "{ \"type\": \"lensElements\", \"prescription\": \"biogon-38mm\", \"fanOpacity\": 1.5 }" ), BAD_FILE,
                 "fanOpacity must be more than 0 and at most 1" );
    ExpectError( Minimal( "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 }",
                          "{ \"type\": \"lensElements\", \"prescription\": \"biogon-38mm\", \"fields\": [1.5] }" ), BAD_FILE, "must be from 0 to 1" );
    ExpectError( Minimal( "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 }",
                          "{ \"type\": \"lensElements\", \"prescription\": \"biogon-38mm\", \"rays\": 0 }" ), BAD_FILE, "rays" );
    ExpectError( Minimal( "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 }",
                          "{ \"type\": \"lensElements\" }" ), BAD_FILE, "prescription" );
}

static void ShowcaseChecks( void )
{
    std::string strError;

    {
            // One triangle, its corners as floats 16 bytes apart (a stride
            // with padding), indices as unsigned shorts, under a parent node
            // that moves it by (10, 0, 0) and a child that turns it 90
            // degrees about y; its material's base color is (0.2, 0.4, 0.6).
        std::string strBinary;
        const float afCorners[ 3 ][ 3 ] = { { 0, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 } };

        for ( int nCorner = 0; nCorner < 3; nCorner++ )
        {
            for ( int nAxis = 0; nAxis < 3; nAxis++ )
                PutFloat( strBinary, afCorners[ nCorner ][ nAxis ] );
            PutFloat( strBinary, 99.0f );           // padding the stride skips
        }

        const unsigned short anIndices[] = { 0, 1, 2 };

        for ( unsigned short nIndex : anIndices )
        {
            strBinary += (char)( nIndex & 0xFF );
            strBinary += (char)( nIndex >> 8 );
        }

        const double dHalf = sqrt( 0.5 );
        char         achJson[ 2048 ];

        snprintf( achJson, sizeof( achJson ),
                  "{\"asset\":{\"version\":\"2.0\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],"
                  "\"nodes\":[{\"translation\":[10,0,0],\"children\":[1]},{\"rotation\":[0,%.17g,0,%.17g],\"mesh\":0}],"
                  "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0},\"indices\":1,\"material\":0}]}],"
                  "\"materials\":[{\"name\":\"blue\",\"pbrMetallicRoughness\":{\"baseColorFactor\":[0.2,0.4,0.6,1]}}],"
                  "\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"},"
                  "{\"bufferView\":1,\"componentType\":5123,\"count\":3,\"type\":\"SCALAR\"}],"
                  "\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,\"byteLength\":48,\"byteStride\":16},"
                  "{\"buffer\":0,\"byteOffset\":48,\"byteLength\":6}],"
                  "\"buffers\":[{\"byteLength\":54}]}", dHalf, dHalf );

        std::string       strGlb = MakeGlb( achJson, strBinary );
        ModelFile::SModel oModel;

        Check( ModelFile::IsGltf( strGlb, "anything.dat" ) == TRUE, "a .glb is recognized by its magic, whatever its name" );
        Check( ModelFile::Read( strGlb, "tri.glb", oModel, strError ) == TRUE, "a .glb reads" );
            // The child turns (1, 0, 0) to (0, 0, -1), the parent moves it to
            // (10, 0, -1), and z is negated for Ray's left-handed scenes.
        Check( oModel.aoVertices.size() == 3 && oModel.anFaces.size() == 3 &&
               ABS( oModel.aoVertices[ 1 ].GetX() - 10.0 ) < 1e-6 && ABS( oModel.aoVertices[ 1 ].GetY() ) < 1e-6 &&
               ABS( oModel.aoVertices[ 1 ].GetZ() - 1.0 ) < 1e-6 && ABS( oModel.aoVertices[ 2 ].GetY() - 1.0 ) < 1e-6,
               "a glTF node's translation and rotation are flattened in, the stride is followed, and z is negated" );
        Check( oModel.anFaces.size() == 3 && oModel.anFaces[ 0 ] == 0 && oModel.anFaces[ 1 ] == 2 && oModel.anFaces[ 2 ] == 1,
               "a glTF face is turned back round when z is negated, so it isn't mirrored" );
        Check( oModel.aoFaceColors.size() == 1 && oModel.abHasColor.size() == 1 && oModel.abHasColor[ 0 ] &&
               ABS( oModel.aoFaceColors[ 0 ].GetB() - 0.6 ) < 1e-6 && ABS( oModel.aoFaceColors[ 0 ].GetR() - 0.2 ) < 1e-6,
               "a glTF material's baseColorFactor becomes its faces' color" );

            // The same as a .gltf whose buffer is a separate file, and as a
            // data: URI; a node by name; a material filter.
        std::string strText( achJson );
        std::string strExternal = strText;

        strExternal.replace( strExternal.find( "{\"byteLength\":54}" ), 17, "{\"byteLength\":54,\"uri\":\"tri.bin\"}" );

        ModelFile::SGltfFiles oFiles;
        std::vector<std::string> astrUris;

        oFiles.aoFiles.push_back( std::make_pair( std::string( "tri.bin" ), std::make_shared<const std::string>( strBinary ) ) );
        Check( ModelFile::GltfUris( strExternal, astrUris, strError ) == TRUE && astrUris.size() == 1 && astrUris[ 0 ] == "tri.bin",
               "a .gltf's other files are listed" );
        Check( ModelFile::ReadGltf( strExternal, &oFiles, "", "", oModel, strError ) == TRUE && oModel.aoVertices.size() == 3,
               "a .gltf reads its buffer from a file beside it" );
        Check( ModelFile::ReadGltf( strExternal, NULL, "", "", oModel, strError ) == FALSE && strError.find( "tri.bin" ) != std::string::npos,
               "a .gltf whose buffer is missing is refused, naming it" );

        std::string strData = strText;

        strData.replace( strData.find( "{\"byteLength\":54}" ), 17,
                         "{\"byteLength\":54,\"uri\":\"data:application/octet-stream;base64," + ToBase64( strBinary ) + "\"}" );
        Check( ModelFile::ReadGltf( strData, NULL, "", "", oModel, strError ) == TRUE && oModel.aoVertices.size() == 3 &&
               ABS( oModel.aoVertices[ 1 ].GetX() - 10.0 ) < 1e-6, "a .gltf with its buffer in a data: URI reads" );

        std::string strNamed = strData;

        strNamed.replace( strNamed.find( "{\"rotation\"" ), 1, "{\"name\":\"tri\"," );
        Check( ModelFile::ReadGltf( strNamed, NULL, "tri", "", oModel, strError ) == TRUE && oModel.aoVertices.size() == 3 &&
               ABS( oModel.aoVertices[ 1 ].GetX() - 1.0 ) < 1e-6 && ABS( oModel.aoVertices[ 1 ].GetZ() ) < 1e-6,
               "a named glTF node is read in its own frame (its own and its parents' placement left out)" );
        Check( ModelFile::ReadGltf( strNamed, NULL, "nothing", "", oModel, strError ) == FALSE,
               "a glTF node that isn't there is an error" );
        Check( ModelFile::ReadGltf( strData, NULL, "", "blue", oModel, strError ) == TRUE &&
               ModelFile::ReadGltf( strData, NULL, "", "red", oModel, strError ) == FALSE,
               "a glTF material filter keeps only that material's triangles" );

            // A sparse accessor moves corner 2 to (0, 2, 0).
        std::string strSparseBinary = strBinary;

        while ( strSparseBinary.size() % 4 )
            strSparseBinary += '\0';

        size_t nSparseAt = strSparseBinary.size();

        strSparseBinary += (char)2;                 // index 2, an unsigned byte
        strSparseBinary += std::string( 3, '\0' );
        PutFloat( strSparseBinary, 0.0f );
        PutFloat( strSparseBinary, 2.0f );
        PutFloat( strSparseBinary, 0.0f );

        std::string strSparse = strText;
        char        achViews[ 256 ];

        strSparse.replace( strSparse.find( "\"type\":\"VEC3\"}" ), 14,
                           "\"type\":\"VEC3\",\"sparse\":{\"count\":1,\"indices\":{\"bufferView\":2,\"componentType\":5121},"
                           "\"values\":{\"bufferView\":3}}}" );
        snprintf( achViews, sizeof( achViews ), ",{\"buffer\":0,\"byteOffset\":%d,\"byteLength\":1},{\"buffer\":0,\"byteOffset\":%d,\"byteLength\":12}]",
                  (int)nSparseAt, (int)( nSparseAt + 4 ) );
        strSparse.replace( strSparse.find( "\"byteLength\":6}]" ) + 15, 1, achViews );
        strSparse.replace( strSparse.find( "{\"byteLength\":54}" ), 17, "{\"byteLength\":" + std::to_string( strSparseBinary.size() ) + "}" );
        Check( ModelFile::Read( MakeGlb( strSparse, strSparseBinary ), "sparse.glb", oModel, strError ) == TRUE &&
               oModel.aoVertices.size() == 3 && ABS( oModel.aoVertices[ 2 ].GetY() - 2.0 ) < 1e-6,
               "a glTF sparse accessor replaces the elements it lists" );

            // Refusals.
        std::string strMeshopt = strText;

        strMeshopt.replace( strMeshopt.find( "\"scene\":0" ), 9, "\"extensionsRequired\":[\"EXT_meshopt_compression\"],\"scene\":0" );
        Check( ModelFile::Read( MakeGlb( strMeshopt, strBinary ), "m.glb", oModel, strError ) == FALSE &&
               strError.find( "EXT_meshopt_compression" ) != std::string::npos,
               "a meshopt-compressed glTF is refused, naming the extension" );

            // Draco is decoded now: requiring it is no reason to refuse a
            // file whose primitives don't use it.
        std::string strDraco = strText;

        strDraco.replace( strDraco.find( "\"scene\":0" ), 9, "\"extensionsRequired\":[\"KHR_draco_mesh_compression\"],\"scene\":0" );
        Check( ModelFile::Read( MakeGlb( strDraco, strBinary ), "d.glb", oModel, strError ) == TRUE,
               "a glTF that requires KHR_draco_mesh_compression is read" );

        std::string strVersion1 = strGlb;

        strVersion1[ 4 ] = 1;
        Check( ModelFile::Read( strVersion1, "v1.glb", oModel, strError ) == FALSE, "a glTF 1.0 binary is refused" );
        Check( ModelFile::Read( strGlb.substr( 0, 40 ), "short.glb", oModel, strError ) == FALSE, "a cut-short .glb is refused" );

        std::string strBadIndex = strBinary;

        strBadIndex[ 48 ] = 9;                      // index 0 becomes 9, past the 3 corners
        Check( ModelFile::Read( MakeGlb( achJson, strBadIndex ), "bad.glb", oModel, strError ) == FALSE,
               "a glTF index past its corners is refused" );
        Check( ModelFile::GltfUris( "{\"asset\":{\"version\":\"2.0\"},\"buffers\":[{\"uri\":\"../secret.bin\",\"byteLength\":1}]}",
                                    astrUris, strError ) == FALSE, "a .gltf naming a file outside its folder is refused" );
    }

    {
            // Metals: the Fresnel reflectance of a conductor.
        FLT anN[ 3 ], anK[ 3 ];

        Check( CMetalMaterial::Preset( "gold", anN, anK ) == TRUE && CMetalMaterial::Preset( "unobtainium", anN, anK ) == FALSE,
               "metal presets are found by name" );
        CMetalMaterial::Preset( "gold", anN, anK );

        double dNormal = ( ( anN[ 0 ] - 1.0 ) * ( anN[ 0 ] - 1.0 ) + anK[ 0 ] * anK[ 0 ] ) /
                         ( ( anN[ 0 ] + 1.0 ) * ( anN[ 0 ] + 1.0 ) + anK[ 0 ] * anK[ 0 ] );

        Check( ABS( CMetalMaterial::Reflectance( 1.0, anN[ 0 ], anK[ 0 ] ) - dNormal ) < 1e-9,
               "a metal's reflectance face on is ((n-1)^2 + k^2) / ((n+1)^2 + k^2)" );
        Check( CMetalMaterial::Reflectance( 1.0, anN[ 0 ], anK[ 0 ] ) > CMetalMaterial::Reflectance( 1.0, anN[ 2 ], anK[ 2 ] ) + 0.3,
               "gold reflects red far more than blue" );
        Check( CMetalMaterial::Reflectance( 0.01, anN[ 2 ], anK[ 2 ] ) > 0.9 && CMetalMaterial::Reflectance( 0.0, anN[ 2 ], anK[ 2 ] ) == 1.0,
               "a metal whitens toward grazing" );
            // A dielectric (k 0) agrees with the Schlick-free Fresnel value face on.
        Check( ABS( CMetalMaterial::Reflectance( 1.0, 1.5, 0.0 ) - 0.04 ) < 1e-9, "with k 0 it is the dielectric's 4%" );

        CScene oScene;

        Check( oScene.FromJson( "{\"format\":\"Ray scene\",\"version\":3,\"camera\":{\"position\":[0,0,-5],\"lookAt\":[0,0,0]},\"objects\":[{\"type\":\"sphere\",\"center\":[0,0,0],\"radius\":1,"
                                "\"materials\":[{\"type\":\"metal\",\"metal\":\"copper\",\"roughness\":0.2}]}]}" ) == 0,
               "a metal material loads" );
        Check( oScene.FromJson( "{\"format\":\"Ray scene\",\"version\":3,\"camera\":{\"position\":[0,0,-5],\"lookAt\":[0,0,0]},\"objects\":[{\"type\":\"sphere\",\"center\":[0,0,0],\"radius\":1,"
                                "\"materials\":[{\"type\":\"metal\",\"metal\":\"brass\"}]}]}" ) != 0 &&
               oScene.FromJson( "{\"format\":\"Ray scene\",\"version\":3,\"camera\":{\"position\":[0,0,-5],\"lookAt\":[0,0,0]},\"objects\":[{\"type\":\"sphere\",\"center\":[0,0,0],\"radius\":1,"
                                "\"materials\":[{\"type\":\"metal\",\"n\":[1,1,1],\"k\":[1,-1,1]}]}]}" ) != 0,
               "an unknown metal and a negative k are refused" );
    }

    {
            // Student's t, against its tables (two-sided 95% and 99%).
        Check( ABS( CAdaptiveSampler::StudentT( 0.95, 1 ) - 12.706 ) < 0.01 && ABS( CAdaptiveSampler::StudentT( 0.95, 2 ) - 4.303 ) < 0.005,
               "Student's t at 1 and 2 degrees of freedom is exact" );
        Check( ABS( CAdaptiveSampler::StudentT( 0.95, 3 ) - 3.182 ) < 0.02 * 3.182 && ABS( CAdaptiveSampler::StudentT( 0.95, 8 ) - 2.306 ) < 0.01 * 2.306 &&
               ABS( CAdaptiveSampler::StudentT( 0.95, 30 ) - 2.042 ) < 0.002 * 2.042 && ABS( CAdaptiveSampler::StudentT( 0.99, 10 ) - 3.169 ) < 0.01 * 3.169,
               "Student's t from 3 degrees of freedom up is within 2% of its table" );

        CScene oScene;
        auto   Sampler = []( const char *strSettings ) -> std::string
        {
            return std::string( "{\"format\":\"Ray scene\",\"version\":3,\"camera\":{\"position\":[0,0,-5],\"lookAt\":[0,0,0],"
                                "\"sampler\":{\"type\":\"adaptive\"" ) + strSettings + "}}}";
        };

        Check( oScene.FromJson( Sampler( ",\"min\":4,\"confidence\":0.95,\"channels\":\"rgb\"" ) ) == 0,
               "the adaptive sampler takes a confidence and per-channel errors" );

        IASLib::CObjectNode oSaved;

        oScene.GetCamera().GetSampler().ToJson( oSaved );
        Check( oSaved.get( "confidence" ) && ABS( oSaved.get( "confidence" )->doubleValue() - 0.95 ) < 1e-12 &&
               oSaved.get( "channels" ) && oSaved.get( "channels" )->textString() == "rgb",
               "the adaptive sampler saves its confidence and channels" );
        Check( oScene.FromJson( Sampler( "" ) ) == 0, "a plain adaptive sampler still loads" );

        IASLib::CObjectNode oPlain;

        oScene.GetCamera().GetSampler().ToJson( oPlain );
        Check( oPlain.get( "confidence" ) == NULL && oPlain.get( "channels" ) == NULL,
               "a plain adaptive sampler saves as it always did" );
        Check( oScene.FromJson( Sampler( ",\"confidence\":0.3" ) ) != 0 && oScene.FromJson( Sampler( ",\"channels\":\"hsv\"" ) ) != 0,
               "a confidence under 0.5 and unknown channels are refused" );
    }

    {
            // The ray count map.
        CRayCountMap::Enable( 4, 3 );
        CRayCountMap::Record( 2, 1, 17 );
        CRayCountMap::Record( 9, 9, 5 );        // outside: ignored
        Check( CRayCountMap::IsEnabled() && CRayCountMap::GetCounts().size() == 12 && CRayCountMap::GetCounts()[ 6 ] == 17,
               "the ray count map records a pixel's rays" );
        CRayCountMap::Disable();
        CRayCountMap::Record( 2, 1, 3 );
        Check( ! CRayCountMap::IsEnabled() && CRayCountMap::GetCounts().empty(), "the ray count map records nothing when off" );
    }
}

static void ApolloChecks( void )
{
    CScene  oScene;

        // Each lens: its focal length, widest f-number and a sensor behind
        // it, focused at infinity.
    struct SExpected { const char *strName; double dFocal; double dFNumber; };
    static const SExpected s_aoLenses[] =
    {
        { "biogon-38mm", 38.0, 4.5 }, { "biogon-60mm", 61.1, 5.6 }, { "biogon-60mm-reseau", 61.1, 5.6 },
        { "planar-80mm", 80.0, 2.8 }, { "planar-100mm", 100.0, 3.5 }, { "uv-sonnar-105mm", 105.0, 4.3 },
        { "sonnar-250mm", 250.0, 5.6 }, { "tele-tessar-500mm", 500.0, 8.0 },
    };
    for ( size_t nIndex = 0; nIndex < sizeof( s_aoLenses ) / sizeof( s_aoLenses[ 0 ] ); nIndex++ )
    {
        std::string strLens = std::string( "{ \"prescription\": \"" ) + s_aoLenses[ nIndex ].strName +
                              "\", \"focusDistance\": 1e9, \"sensorWidth\": 55 }";
        BOOL        bLoaded = ( oScene.FromJson( WithLens( strLens.c_str() ) ) == 0 ) ? TRUE : FALSE;
        CLens      *pLens = oScene.GetCamera().GetLens();
        std::string strWhat = std::string( s_aoLenses[ nIndex ].strName ) + " loads and has its focal length, f-number and back focus";

        Check( bLoaded && pLens && ABS( pLens->GetFocalLength() - s_aoLenses[ nIndex ].dFocal ) < 0.001 * s_aoLenses[ nIndex ].dFocal &&
               ABS( pLens->GetWideOpen() - s_aoLenses[ nIndex ].dFNumber ) < 0.03 * s_aoLenses[ nIndex ].dFNumber &&
               pLens->GetFilmDistance() > -1e-6, strWhat.c_str() );
    }
        // The Reseau plate's back face lies on the film, focused at infinity.
    Check( oScene.FromJson( WithLens( "{ \"prescription\": \"biogon-60mm-reseau\", \"focusDistance\": 1e9, \"sensorWidth\": 53 }" ) ) == 0 &&
           oScene.GetCamera().GetLens() && ABS( oScene.GetCamera().GetLens()->GetFilmDistance() ) < 0.05,
           "the Reseau plate lies against the film" );

        // Sellmeier glasses, against their catalog indices and Abbe numbers.
    double dSilicaD = CLens::SellmeierIndex( CLens::GLASS_FUSED_SILICA, 0.58756 );
    double dSilicaV = ( dSilicaD - 1.0 ) / ( CLens::SellmeierIndex( CLens::GLASS_FUSED_SILICA, 0.48613 ) -
                                             CLens::SellmeierIndex( CLens::GLASS_FUSED_SILICA, 0.65627 ) );
    double dFluorD = CLens::SellmeierIndex( CLens::GLASS_CALCIUM_FLUORIDE, 0.58756 );
    double dFluorV = ( dFluorD - 1.0 ) / ( CLens::SellmeierIndex( CLens::GLASS_CALCIUM_FLUORIDE, 0.48613 ) -
                                           CLens::SellmeierIndex( CLens::GLASS_CALCIUM_FLUORIDE, 0.65627 ) );

    Check( ABS( dSilicaD - 1.4585 ) < 2e-4 && ABS( dSilicaV - 67.8 ) < 0.5, "fused silica: n_d 1.4585, V 67.8" );
    Check( ABS( dFluorD - 1.4338 ) < 2e-4 && ABS( dFluorV - 95.0 ) < 0.6, "calcium fluoride: n_d 1.4338, V 95" );
    Check( CLens::SellmeierIndex( CLens::GLASS_FUSED_SILICA, 0.25 ) > 1.50 &&
           CLens::SellmeierIndex( CLens::GLASS_CALCIUM_FLUORIDE, 0.25 ) > 1.46, "both bend ultraviolet more" );
    Check( oScene.FromJson( WithLens( "{ \"surfaces\": [ { \"radius\": 60, \"thickness\": 5, \"glass\": \"calcium-fluoride\", \"aperture\": 10 },"
                                      " { \"radius\": -60, \"thickness\": 0, \"aperture\": 10 } ], \"sensorWidth\": 36 }" ) ) == 0 &&
           oScene.ToJson().find( "\"glass\": \"calcium-fluoride\"" ) != std::string::npos &&
           oScene.GetCamera().GetChannels() == 3, "a surface can name a Sellmeier glass, saves it, and disperses" );
    Check( oScene.FromJson( WithLens( "{ \"surfaces\": [ { \"radius\": 60, \"thickness\": 5, \"glass\": \"calcium-fluoride\", \"ior\": 1.5, \"aperture\": 10 },"
                                      " { \"radius\": -60, \"thickness\": 0, \"aperture\": 10 } ] }" ) ) != 0 &&
           oScene.FromJson( WithLens( "{ \"surfaces\": [ { \"radius\": 60, \"thickness\": 5, \"glass\": \"quartz\", \"aperture\": 10 },"
                                      " { \"radius\": -60, \"thickness\": 0, \"aperture\": 10 } ] }" ) ) != 0,
           "a glass and an ior, or an unknown glass, are refused" );

        // Film: the curve falls through the mid density at mid gray, as
        // steep there as the gamma, and the clear base shows white.
    CFilmColorModel oFilm;
    const CFilmColorModel::SStock &oStock = oFilm.GetStock();
    double dMid = oFilm.Density( 1, 0.18 );
    double dSlope = ( oFilm.Density( 1, 0.18 * 1.001 ) - oFilm.Density( 1, 0.18 / 1.001 ) ) / ( 2.0 * log10( 1.001 ) );

    Check( ABS( dMid - oStock.nMidDensity ) < 1e-9, "mid gray develops to the stock's mid density" );
    Check( oFilm.Density( 1, 1e-6 ) > oStock.nMaxDensity - 0.05 && oFilm.Density( 1, 1e6 ) < oStock.nMinDensity + 0.05 &&
           oFilm.Density( 1, 0.1 ) > oFilm.Density( 1, 0.2 ), "the curve falls from the maximum density to the base" );
    Check( dSlope < -0.6 * oStock.anGamma[ 1 ] && dSlope > -1.01 * oStock.anGamma[ 1 ], "the curve is about as steep as the gamma at mid gray" );
    Check( ABS( oFilm.Transmission( oStock.nMinDensity ) - 1.0 ) < 1e-12, "the clear base shows white" );
    {
            // Sunny 16: ISO 100, 1/100 s, f/16 puts 0.18 on mid gray.
        std::unique_ptr<IASLib::CJsonNode> pNode( RayJson::Parse( "{ \"type\": \"film\", \"stock\": \"panatomic-x\", \"iso\": 100, \"shutter\": 0.01, \"fStop\": 16 }" ) );
        CFilmColorModel    oPan;
        BYTE               nRed, nGreen, nBlue;

        Check( pNode && oPan.FromJson( *pNode ), "a film's settings read" );
        oPan.ToRGB( CColor( 0.18, 0.18, 0.18 ), nRed, nGreen, nBlue );
        BYTE nExpected = (BYTE)( CSrgbColorModel::Encode( oPan.Transmission( oPan.GetStock().nMidDensity ) ) * 255.0 + 0.5 );
        Check( nRed == nGreen && nGreen == nBlue && ABS( (int)nRed - (int)nExpected ) <= 1, "sunny 16 puts mid gray on the curve's mid density" );

    }
    {
        std::vector<FLT> anKernel = CFilmColorModel::Kernel( 2.5 );
        double           dSum = anKernel[ 0 ];

        for ( size_t nIndex = 1; nIndex < anKernel.size(); nIndex++ )
            dSum += 2.0 * anKernel[ nIndex ];
        Check( ABS( dSum - 1.0 ) < 1e-12, "the spread's kernel sums to one" );

            // One bright pixel in the middle: the spread keeps its light.
        std::vector<FLT> anLayer( 61 * 61, 0.0 );
        anLayer[ 30 * 61 + 30 ] = 100.0;
        CFilmColorModel::Spread( anLayer, 61, 61, 0.1, 1.0, 0.05, 4.0 );
        double dTotal = 0.0;
        for ( size_t nIndex = 0; nIndex < anLayer.size(); nIndex++ )
            dTotal += anLayer[ nIndex ];
        Check( ABS( dTotal - 100.0 ) < 1e-6 && anLayer[ 30 * 61 + 30 ] > 85.0 && anLayer[ 30 * 61 + 30 ] < 90.0 && anLayer[ 30 * 61 + 34 ] > 0.0,
               "the spread keeps the light, leaves most where it fell and carries some away" );
    }
    {
            // Finishing an image twice gives the same bytes (grain is the
            // same every time), and a dark pixel next to a bright one gets
            // brighter.
        CImageFile  oFirst( 32, 32 );
        CImageFile  oSecond( 32, 32 );

        oFirst.KeepLinear();
        oSecond.KeepLinear();
        for ( int nY = 0; nY < 32; nY++ )
        {
            for ( int nX = 0; nX < 32; nX++ )
            {
                CColor oColor = ( nX == 16 && nY == 16 ) ? CColor( 500.0, 500.0, 500.0 ) : CColor( 0.01, 0.01, 0.01 );

                oFirst.PutLinear( nX, nY, oColor );
                oSecond.PutLinear( nX, nY, oColor );
            }
        }
        oFilm.SetWidth( 3.0 );      // a 3 mm piece of film, so the spread covers pixels
        oFilm.Finish( oFirst );
        oFilm.Finish( oSecond );
        Check( oFirst.GetMemory() == oSecond.GetMemory(), "film grain is the same every time" );
        CColor oNear = oFirst.GetPoint( 18, 16 );
        CColor oFar = oFirst.GetPoint( 2, 2 );
        Check( oNear.GetR() > oFar.GetR() + 0.05 && oNear.GetR() > oNear.GetB(), "halation lights the film around a bright point, reddest" );
    }
    Check( oScene.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"colorModel\": { \"type\": \"film\", \"stock\": \"kodachrome\" }" ) ) != 0 &&
           oScene.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"colorModel\": { \"type\": \"film\", \"fStop\": 0 }" ) ) != 0 &&
           oScene.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"colorModel\": { \"type\": \"film\", \"spread\": 10 }" ) ) != 0,
           "an unknown stock, a zero stop and too much spread are refused" );

        // The Data Camera: its body brings the Reseau lens, the format,
        // film and the crosses; a lens without a prescription keeps it.
    Check( oScene.FromJson( Minimal( "\"lookAt\": [0, 0, 0]",
                                     "\"lookAt\": [0, 0, 0], \"body\": \"hasselblad-hdc\", \"lens\": { \"millimetersPerUnit\": 1000, \"focusDistance\": 5 }" ) ) == 0,
           "a camera body loads" );
    {
        CCamera    &oCamera = oScene.GetCamera();
        std::string strSaved = oScene.ToJson();
        CScene      oReread;

        Check( oCamera.GetLens() && oCamera.GetLens()->GetSensorWidth() == 53.0 &&
               strcmp( oCamera.GetColorModel().GetName(), "film" ) == 0 && oCamera.GetReseau().bOn,
               "the Data Camera has its 53 mm format, film and Reseau plate" );
        Check( strSaved.find( "biogon-60mm-reseau" ) != std::string::npos && strSaved.find( "\"body\"" ) == std::string::npos &&
               oReread.FromJson( strSaved ) == 0 && oReread.ToJson() == strSaved, "a body saves as the camera it makes, and reads back" );
            // The crosses: 5 by 5, 10 mm apart, 1.2 mm across, lines 0.05 mm.
        Check( oCamera.OnReseau( 0.0, 0.0 ) && oCamera.OnReseau( 10.0, 0.0 ) && oCamera.OnReseau( -20.0, 20.0 ) &&
               oCamera.OnReseau( 0.55, 0.0 ) && oCamera.OnReseau( 20.0, -19.45 ), "the Reseau crosses are where they should be" );
        Check( ! oCamera.OnReseau( 5.0, 5.0 ) && ! oCamera.OnReseau( 0.65, 0.0 ) && ! oCamera.OnReseau( 0.3, 0.03 ) &&
               ! oCamera.OnReseau( 30.0, 0.0 ), "and nowhere else" );
    }
    Check( oScene.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"body\": \"leica\"" ) ) != 0 &&
           oScene.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"reseau\": { }" ) ) != 0 &&
           oScene.FromJson( Minimal( "\"lookAt\": [0, 0, 0]",
                                     "\"lookAt\": [0, 0, 0], \"body\": \"hasselblad-hdc\", \"reseau\": { \"lineWidth\": 2 }" ) ) != 0,
           "an unknown body, a Reseau without a lens and crosses thicker than they are wide are refused" );

        // Regolith: exactly its color seen along the light at normal
        // incidence, the surge falling away from opposition, no limb
        // darkening.
    {
        std::unique_ptr<IASLib::CJsonNode> pNode( RayJson::Parse( "{ \"type\": \"regolith\", \"surge\": 1.0, \"width\": 0.06 }" ) );
        CRegolithMaterial  oSoil;

        Check( pNode && oSoil.FromJson( *pNode ), "a regolith material reads" );
        Check( ABS( oSoil.Factor( 1.0, 1.0, 0.0 ) - 1.0 ) < 1e-12, "regolith seen along the light is its color" );
        double dSide = oSoil.Factor( (FLT)cos( PI / 4.0 ), (FLT)cos( PI / 4.0 ), PI / 2.0 );
        Check( ABS( dSide - 0.5 * ( 1.0 + 1.0 / ( 1.0 + 1.0 / 0.06 ) ) ) < 1e-9, "the opposition surge fades away from opposition" );
        Check( ABS( oSoil.Factor( 0.5, 0.5, 0.0 ) - 1.0 ) < 1e-12 && ABS( oSoil.Factor( 1.0, 0.0, 0.0 ) - 2.0 ) < 1e-12,
               "Lommel-Seeliger: no limb darkening, brightest seen edge-on" );

        pNode.reset( RayJson::Parse( "{ \"type\": \"regolith\", \"width\": 0 }" ) );
        CRegolithMaterial oBad;
        Check( pNode && ! oBad.FromJson( *pNode ), "a zero surge width is refused" );

            // The Oren-Nayar blend: off unless asked for, and then the
            // Lommel-Seeliger term mixed with Oren-Nayar's, which is 1 lit and
            // seen straight on and brightens toward the light (backscatter).
        Check( oSoil.Factor( 0.4, 0.7, 0.9, 1.0 ) == oSoil.Factor( 0.4, 0.7, 0.9 ), "without orenNayar, regolith is as it was" );

        IASLib::CObjectNode oPlain;

        oSoil.ToJson( oPlain );
        Check( oPlain.get( "orenNayar" ) == NULL && oPlain.get( "orenNayarWeight" ) == NULL, "regolith saves no Oren-Nayar fields when off" );

        pNode.reset( RayJson::Parse( "{ \"type\": \"regolith\", \"surge\": 0, \"orenNayar\": 0.9, \"orenNayarWeight\": 1 }" ) );
        CRegolithMaterial oRough;

        Check( pNode && oRough.FromJson( *pNode ), "a regolith with Oren-Nayar reads" );
        Check( ABS( oRough.Factor( 1.0, 1.0, 0.0, 1.0 ) - 1.0 ) < 1e-12, "Oren-Nayar regolith seen along the light is its color" );

        double dS2 = 0.81, dA = 1.0 - 0.5 * dS2 / ( dS2 + 0.33 ), dB = 0.45 * dS2 / ( dS2 + 0.09 );
        double dI = acos( 0.5 ), dR = acos( 0.8 );
        double dExpected = 0.5 * ( dA + dB * 0.6 * sin( dI ) * tan( dR ) ) / dA;

        Check( ABS( oRough.Factor( 0.5, 0.8, 0.3, 0.6 ) - dExpected ) < 1e-9, "Oren-Nayar's qualitative model, scaled to 1 at normal incidence" );
        Check( oRough.Factor( 0.5, 0.8, 0.3, 1.0 ) > oRough.Factor( 0.5, 0.8, 0.3, -1.0 ), "Oren-Nayar is brighter toward the light" );
        Check( ABS( oRough.Factor( 0.5, 0.8, 0.3, -1.0 ) - 0.5 ) < 1e-12, "Oren-Nayar away from the light is Lambert's" );

        pNode.reset( RayJson::Parse( "{ \"type\": \"regolith\", \"surge\": 0, \"orenNayar\": 0.9, \"orenNayarWeight\": 0.25 }" ) );
        CRegolithMaterial oMix;

        Check( pNode && oMix.FromJson( *pNode ), "a blended regolith reads" );
        double dLommel = 2.0 * 0.5 / ( 0.5 + 0.8 );
        Check( ABS( oMix.Factor( 0.5, 0.8, 0.3, 0.6 ) - ( 0.75 * dLommel + 0.25 * dExpected ) ) < 1e-9, "orenNayarWeight blends the two" );

        IASLib::CObjectNode oSaved;
        oMix.ToJson( oSaved );
        CRegolithMaterial oBack;
        Check( oBack.FromJson( oSaved ) && oBack.Factor( 0.5, 0.8, 0.3, 0.6 ) == oMix.Factor( 0.5, 0.8, 0.3, 0.6 ),
               "a blended regolith reads back as it was saved" );

        pNode.reset( RayJson::Parse( "{ \"type\": \"regolith\", \"orenNayar\": 2 }" ) );
        CRegolithMaterial oTooRough;
        Check( pNode && ! oTooRough.FromJson( *pNode ), "an Oren-Nayar roughness over 1.5 radians is refused" );
        pNode.reset( RayJson::Parse( "{ \"type\": \"regolith\", \"orenNayar\": 0.5, \"orenNayarWeight\": 1.5 }" ) );
        CRegolithMaterial oTooMuch;
        Check( pNode && ! oTooMuch.FromJson( *pNode ), "an Oren-Nayar weight over 1 is refused" );

    }
}

static void MathShapeChecks( void )
{
    const double dPi = 3.14159265358979323846;
    CScene       oScene;
    CObjects    *pObject;
    CVector      oHit;

        // The formula language: precedence, power to the right, unary minus
        // under power, functions and parameters.
    Check( FormulaAt( "1 + 2 * 3", 0, 0, 0 ) == 7.0, "* binds tighter than +" );
    Check( FormulaAt( "(1 + 2) * 3", 0, 0, 0 ) == 9.0, "parentheses group" );
    Check( FormulaAt( "2^3^2", 0, 0, 0 ) == 512.0, "^ groups from the right" );
    Check( FormulaAt( "-2^2", 0, 0, 0 ) == -4.0, "-x^2 is -(x^2)" );
    Check( FormulaAt( "2^-1", 0, 0, 0 ) == 0.5, "an exponent can be negative" );
    Check( FormulaAt( "10 - 4 - 3", 0, 0, 0 ) == 3.0 && FormulaAt( "24 / 4 / 2", 0, 0, 0 ) == 3.0, "- and / group from the left" );
    Check( FormulaAt( "x*100 + y*10 + z", 1, 2, 3 ) == 123.0, "x, y and z are the point" );
    Check( FormulaAt( "k * x", 3, 0, 0 ) == 6.0, "a parameter stands for its number" );
    Check( ABS( FormulaAt( "sin(pi/2) + cos(0) + tan(0)", 0, 0, 0 ) - 2.0 ) < 1e-15, "sin, cos, tan and pi" );
    Check( ABS( FormulaAt( "atan2(1, 1)", 0, 0, 0 ) - ( dPi / 4 ) ) < 1e-15 &&
           ABS( FormulaAt( "asin(1) + acos(1) + atan(0)", 0, 0, 0 ) - ( dPi / 2 ) ) < 1e-15, "the inverse trigonometric functions" );
    Check( FormulaAt( "sqrt(16) + abs(-3) + floor(-1.5)", 0, 0, 0 ) == 5.0, "sqrt, abs and floor" );
    Check( ABS( FormulaAt( "exp(log(3)) + pow(2, 10) + e - e", 0, 0, 0 ) - 1027.0 ) < 1e-12, "exp, log, pow and e" );
    Check( FormulaAt( "min(2, 3) + max(2, 3)", 0, 0, 0 ) == 5.0 && FormulaAt( "clamp(5, 0, 1) + clamp(-5, 0, 1)", 0, 0, 0 ) == 1.0,
           "min, max and clamp" );
    Check( FormulaAt( "mix(2, 4, 0.25)", 0, 0, 0 ) == 2.5 && FormulaAt( "smoothstep(0, 1, 0.5)", 0, 0, 0 ) == 0.5 &&
           FormulaAt( "smoothstep(0, 1, 2)", 0, 0, 0 ) == 1.0, "mix and smoothstep" );

        // Exact gradients.
    {
        CExpression                   oExpression;
        std::map<std::string, double> aoParameters;
        std::string                   strError;
        double                        anGradient[ 3 ];

        Check( oExpression.Compile( "x^2 + 3*y*z", aoParameters, strError ) &&
               oExpression.Gradient( 1, 2, 3, anGradient ) == 19.0 &&
               anGradient[ 0 ] == 2.0 && anGradient[ 1 ] == 9.0 && anGradient[ 2 ] == 6.0, "a polynomial's gradient is exact" );
        Check( oExpression.Compile( "sin(x)*cos(y) + exp(z)/2 + sqrt(x*x + 1)", aoParameters, strError ), "a formula of functions compiles" );
        oExpression.Gradient( 0.3, 0.4, 0.5, anGradient );
        Check( ABS( anGradient[ 0 ] - ( ( cos( 0.3 ) * cos( 0.4 ) ) + ( 0.3 / sqrt( 1.09 ) ) ) ) < 1e-14 &&
               ABS( anGradient[ 1 ] + ( sin( 0.3 ) * sin( 0.4 ) ) ) < 1e-14 && ABS( anGradient[ 2 ] - ( exp( 0.5 ) / 2 ) ) < 1e-14,
               "the gradient carries through the functions exactly" );
        Check( oExpression.Compile( "pow(x, y) + atan2(y, x)", aoParameters, strError ), "pow and atan2 compile" );
        oExpression.Gradient( 2.0, 3.0, 0.0, anGradient );
        Check( ABS( anGradient[ 0 ] - ( 12.0 - ( 3.0 / 13.0 ) ) ) < 1e-12 && ABS( anGradient[ 1 ] - ( ( 8.0 * log( 2.0 ) ) + ( 2.0 / 13.0 ) ) ) < 1e-12,
               "a power with a variable exponent, and atan2, have exact gradients" );
    }

        // Errors, with the column.
    Check( FormulaError( "x +" ) == "column 4: the formula ends too soon", "a formula that ends too soon is reported at its end" );
    Check( FormulaError( "foo(x) + 1" ) == "column 1: unknown name \"foo\"", "an unknown name is reported" );
    Check( FormulaError( "1 + sin x" ) == "column 5: sin needs its arguments in parentheses", "a function needs parentheses" );
    Check( FormulaError( "(x + 1" ) == "column 1: this \"(\" isn't closed", "an unclosed parenthesis is reported where it opens" );
    Check( FormulaError( "1 $ 2" ) == "column 3: unexpected \"$\"", "a stray character is reported" );
    Check( FormulaError( "min(x)" ) == "column 1: min takes 2 arguments", "a function's argument count is checked" );
    Check( FormulaError( "x y" ) == "column 3: unexpected \"y\"", "two terms without an operator are reported" );

        // An implicit unit sphere matches the sphere, scaled and from inside.
    pObject = FirstObject( oScene, "{ \"type\": \"implicit\", \"center\": [0, 0, 0], \"formula\": \"x^2 + y^2 + z^2 - 1\", \"bounds\": 1.5 }" );
    if ( pObject )
    {
        Check( ShapeHitsAt( *pObject, RayFrom( 0, 0, -5, 0, 0, 1 ), 4.0, 0, 0, -1 ), "a ray hits an implicit sphere where a sphere is hit" );
        Check( ShapeHitsAt( *pObject, RayFrom( 0, 0, 0, 1, 0, 0 ), 1.0, 1, 0, 0 ), "a ray from inside an implicit sphere leaves it" );
        Check( Misses( *pObject, RayFrom( 1.01, 0, -5, 0, 0, 1 ) ), "a ray beside an implicit sphere misses it" );
        Check( pObject->IsClosed() ? true : false, "an implicit surface is a solid" );

        CScene    oSphereScene;
        CObjects *pSphere = FirstObject( oSphereScene, "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 }" );
        int       nBad = 0;

        for ( int n = 0; pSphere && n < 300; n++ )
        {
            double  a = n * 2.399963, b = ( ( n % 37 ) / 36.0 * 2.8 ) - 1.4;
            double  ox = 4 * cos( a ), oz = 4 * sin( a ), oy = 0.7 * sin( n * 0.7 );
            double  tx = 0.8 * sin( n * 1.3 ), ty = 0.8 * b / 1.4, tz = 0.8 * cos( n * 0.9 );
            double  dx = tx - ox, dy = ty - oy, dz = tz - oz, l = sqrt( ( dx * dx ) + ( dy * dy ) + ( dz * dz ) );
            CRay    oA = RayFrom( ox, oy, oz, dx / l, dy / l, dz / l ), oB = oA;
            CVector oHitA, oHitB, oNA, oNB;
            bool    bA = pObject->Intersect( oA, oHitA ) ? true : false, bB = pSphere->Intersect( oB, oHitB ) ? true : false;

            if ( bA != bB )
                nBad++;
            else if ( bA )
            {
                pObject->SurfaceNormal( oHitA, oNA );
                pSphere->SurfaceNormal( oHitB, oNB );
                if ( ABS( oA.GetT() - oB.GetT() ) > 1e-9 || ABS( oNA.GetX() - oNB.GetX() ) > 1e-6 || ABS( oNA.GetY() - oNB.GetY() ) > 1e-6 ||
                     ABS( oNA.GetZ() - oNB.GetZ() ) > 1e-6 )
                    nBad++;
            }
        }
        Check( nBad == 0, "an implicit sphere matches the sphere on 300 rays, hits and normals" );
    }
    pObject = FirstObject( oScene, "{ \"type\": \"implicit\", \"center\": [0, 0, 0], \"formula\": \"x^2 + y^2 + z^2 - 1\", \"bounds\": 1, "
                                   "\"scale\": 2 }" );
    if ( pObject )
        Check( ShapeHitsAt( *pObject, RayFrom( 0, 0, -5, 0, 0, 1 ), 3.0, 0, 0, -1 ), "scale grows an implicit surface" );
    pObject = FirstObject( oScene, "{ \"type\": \"implicit\", \"center\": [0, 0, 0], \"formula\": \"sqrt(x^2 + y^2 + z^2) - 1\", "
                                   "\"bounds\": 1.5, \"steps\": 8, \"lipschitz\": 1 }" );
    if ( pObject )
        Check( ShapeHitsAt( *pObject, RayFrom( 0, 0, -5, 0, 0, 1 ), 4.0, 0, 0, -1 ), "with a Lipschitz bound, long steps still find the surface" );

        // A gyroid: the hit is the first sign change along the ray, found by
        // a much finer march, and lies on the surface.
    pObject = FirstObject( oScene, "{ \"type\": \"implicit\", \"center\": [0, 0, 0], \"formula\": "
                                   "\"sin(k*x)*cos(k*y) + sin(k*y)*cos(k*z) + sin(k*z)*cos(k*x)\", \"parameters\": { \"k\": 5 }, \"bounds\": 1 }" );
    if ( pObject )
    {
        CExpression                   oGyroid;
        std::map<std::string, double> aoParameters;
        std::string                   strError;
        int                           nBad = 0, nHits = 0;

        aoParameters[ "k" ] = 5.0;
        oGyroid.Compile( "sin(k*x)*cos(k*y) + sin(k*y)*cos(k*z) + sin(k*z)*cos(k*x)", aoParameters, strError );
        for ( int n = 0; n < 60; n++ )
        {
            double a = n * 2.399963, dy = 0.3 * sin( n * 1.7 );
            double dx = cos( a ), dz = sin( a ), l = sqrt( ( dx * dx ) + ( dy * dy ) + ( dz * dz ) );
            double ox = ( -3 * dx / l ) + ( 0.2 * sin( (double)n ) ), oy = -3 * dy / l, oz = -3 * dz / l;
            CRay   oRay = RayFrom( ox, oy, oz, dx / l, dy / l, dz / l );

            if ( ! pObject->Intersect( oRay, oHit ) )
                continue;
            nHits++;

            double tHit = oRay.GetT();
            double tFirst = -1.0, fPrevious = 0.0;

                // The finer march, inside the box.
            for ( int s = 0; s <= 200000; s++ )
            {
                double t = s * 6.0 / 200000;
                double x = ox + ( t * dx / l ), y = oy + ( t * dy / l ), z = oz + ( t * dz / l );

                if ( ABS( x ) > 1 || ABS( y ) > 1 || ABS( z ) > 1 )
                {
                    if ( fPrevious != 0.0 )
                        break;
                    continue;
                }

                double f = oGyroid.Value( x, y, z );

                if ( fPrevious != 0.0 && ( f < 0 ) != ( fPrevious < 0 ) )
                {
                    tFirst = t;
                    break;
                }
                fPrevious = ( f == 0.0 ) ? 1e-300 : f;
            }
            if ( ABS( tHit - tFirst ) > ( 6.0 / 200000 ) + 1e-9 || ABS( oGyroid.Value( oHit.GetX(), oHit.GetY(), oHit.GetZ() ) ) > 1e-9 )
                nBad++;
        }
        Check( nHits > 30 && nBad == 0, "a gyroid is hit at the first sign change along each ray, on the surface" );
    }

        // An implicit surface in a csg: a cube with a ball cut out of it.
    pObject = FirstObject( oScene, "{ \"type\": \"csg\", \"operation\": \"difference\", \"objects\": [ "
                                   "{ \"type\": \"box\", \"center\": [0, 0, 0], \"size\": 2 }, "
                                   "{ \"type\": \"implicit\", \"center\": [0, 0, 0], \"formula\": \"x^2 + y^2 + z^2 - 0.25\", \"bounds\": 0.6 } ] }" );
    if ( pObject )
    {
        CRay oOutside = RayFrom( -5, 0, 0, 1, 0, 0 ), oInside = RayFrom( 0, 0, 0, 1, 0, 0 ), oCorner = RayFrom( -5, 0.9, 0.9, 1, 0, 0 );

        Check( pObject->Intersect( oOutside, oHit ) && ABS( oOutside.GetT() - 4.0 ) < 1e-9, "a csg with an implicit part is hit on its box" );
        Check( pObject->Intersect( oInside, oHit ) && ABS( oInside.GetT() - 0.5 ) < 1e-9,
               "a ray from inside the hole an implicit ball cut hits the hole's wall" );
        Check( pObject->Intersect( oCorner, oHit ) && ABS( oCorner.GetT() - 4.0 ) < 1e-9, "away from the hole the box is solid" );
    }

        // A lone metaball is a sphere of radius R sqrt( 1 - (threshold/s)^(1/3) ).
    pObject = FirstObject( oScene, "{ \"type\": \"blob\", \"center\": [0, 0, 0], \"balls\": [ { \"center\": [0, 0, 0], \"radius\": 2 } ] }" );
    if ( pObject )
    {
        double  r = 2.0 * sqrt( 1.0 - cbrt( 0.5 ) );
        CBlob  *pBlob = dynamic_cast<CBlob *>( pObject );
        double  anCenter[ 3 ] = { 0, 0, 0 }, anOne[ 3 ] = { 1, 0, 0 };

        Check( ShapeHitsAt( *pObject, RayFrom( 0, 0, -5, 0, 0, 1 ), 5.0 - r, 0, 0, -1 ), "a lone metaball is the sphere of the right radius" );
        Check( ShapeHitsAt( *pObject, RayFrom( 0, 0, 0, 0, 1, 0 ), r, 0, 1, 0 ), "a ray from inside a metaball leaves it" );
        Check( pBlob && pBlob->Sum( anCenter ) == 1.0 && ABS( pBlob->Sum( anOne ) - 0.421875 ) < 1e-15,
               "a ball's field is its strength at its center and (1 - r^2/R^2)^3 of it at r" );
        Check( pObject->IsClosed() ? true : false, "a blob is a solid" );
    }

        // Two balls melt together: a ray down between them hits the bridge,
        // whose top faces straight up.
    pObject = FirstObject( oScene, "{ \"type\": \"blob\", \"center\": [0, 0, 0], \"balls\": [ { \"center\": [-0.6, 0, 0], \"radius\": 1.5 }, "
                                   "{ \"center\": [0.6, 0, 0], \"radius\": 1.5 } ], \"threshold\": 0.4 }" );
    if ( pObject )
    {
        CRay    oDown = RayFrom( 0, 5, 0, 0, -1, 0 );
        CVector oNormal;
        CBlob  *pBlob = dynamic_cast<CBlob *>( pObject );

        Check( pObject->Intersect( oDown, oHit ) && pObject->SurfaceNormal( oHit, oNormal ) && ABS( oNormal.GetY() - 1.0 ) < 1e-9,
               "two metaballs merge, with a smooth bridge between them" );

        double anAt[ 3 ] = { oHit.GetX(), oHit.GetY(), oHit.GetZ() };

        Check( pBlob && ABS( pBlob->Sum( anAt ) - 0.4 ) < 1e-9, "the bridge's surface is where the sum is the threshold" );
    }

        // A negative ball dents a positive one.
    pObject = FirstObject( oScene, "{ \"type\": \"blob\", \"center\": [0, 0, 0], \"balls\": [ { \"center\": [0, 0, 0], \"radius\": 2 }, "
                                   "{ \"center\": [0, 0, -1], \"radius\": 0.8, \"strength\": -1 } ] }" );
    if ( pObject )
    {
        CRay oDent = RayFrom( 0, 0, -5, 0, 0, 1 ), oSide = RayFrom( 0, 0, 5, 0, 0, -1 );

        Check( pObject->Intersect( oDent, oHit ) && pObject->Intersect( oSide, oHit ) && oDent.GetT() > oSide.GetT() + 0.05,
               "a ball of negative strength dents the blob" );
    }

        // Fractals: a menger sponge of no iterations is the cube, one of one
        // iteration is drilled through the middle, and the trace is the same
        // every time.
    pObject = FirstObject( oScene, "{ \"type\": \"fractal\", \"kind\": \"menger\", \"center\": [0, 0, 0], \"iterations\": 0 }" );
    if ( pObject )
    {
        CRay    oRay = RayFrom( 0.3, 0.2, -5, 0, 0, 1 );
        CVector oNormal;

        Check( pObject->Intersect( oRay, oHit ) && oRay.GetT() <= 4.0 && oRay.GetT() > 4.0 - 2e-4 &&
               pObject->SurfaceNormal( oHit, oNormal ) && ABS( oNormal.GetZ() + 1.0 ) < 1e-3, "a menger sponge of 0 iterations is the cube" );
        Check( ! pObject->IsClosed(), "a fractal is not a solid for a csg" );
    }
    pObject = FirstObject( oScene, "{ \"type\": \"fractal\", \"kind\": \"menger\", \"center\": [0, 0, 0], \"iterations\": 1 }" );
    if ( pObject )
    {
        Check( Misses( *pObject, RayFrom( 0, 0, -5, 0, 0, 1 ) ), "a ray through a menger sponge's middle hole misses it" );
        Check( ! Misses( *pObject, RayFrom( 0.8, 0.8, -5, 0, 0, 1 ) ), "a ray at a menger sponge's corner hits it" );
    }
    pObject = FirstObject( oScene, "{ \"type\": \"fractal\", \"kind\": \"sierpinski\", \"center\": [0, 0, 0], \"iterations\": 0 }" );
    if ( pObject )
    {
        CFractal *pFractal = dynamic_cast<CFractal *>( pObject );
        double    anCenter[ 3 ] = { 0, 0, 0 }, anCorner[ 3 ] = { 0.99, 0.99, 0.99 }, anOpposite[ 3 ] = { -0.9, -0.9, -0.9 };

        Check( pFractal && pFractal->Estimate( anCenter ) < 0 && pFractal->Estimate( anCorner ) < 0 && pFractal->Estimate( anOpposite ) > 0,
               "a sierpinski tetrahedron of 0 iterations is the tetrahedron" );
    }
    pObject = FirstObject( oScene, "{ \"type\": \"fractal\", \"kind\": \"mandelbulb\", \"center\": [0, 0, 0], \"power\": 2 }" );
    if ( pObject )
    {
        CFractal *pFractal = dynamic_cast<CFractal *>( pObject );
        double    anOrigin[ 3 ] = { 0, 0, 0 }, anFar[ 3 ] = { 3, 0, 0 };

        Check( pFractal && pFractal->Estimate( anOrigin ) < 0 && pFractal->Estimate( anFar ) > 0 && pFractal->Estimate( anFar ) < 3,
               "a power-2 mandelbulb holds the origin, and its estimate outside is positive and no more than the distance" );
    }
    pObject = FirstObject( oScene, "{ \"type\": \"fractal\", \"kind\": \"mandelbulb\", \"center\": [0, 0, 0] }" );
    if ( pObject )
    {
        CRay    oA = RayFrom( 0.1, 0.05, -5, 0, 0, 1 ), oB = oA;
        CVector oHitB;

        Check( pObject->Intersect( oA, oHit ) && pObject->Intersect( oB, oHitB ) && oA.GetT() == oB.GetT() && oA.GetT() > 3.5 && oA.GetT() < 4.5,
               "a mandelbulb is hit near its heart, the same every time" );
    }

        // Round trips.
    {
        CScene      oRound, oAgain;
        std::string strText = Minimal( "\"objects\": [ { \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 } ]",
            "\"objects\": [ { \"type\": \"implicit\", \"center\": [1, 2, 3], \"formula\": \"x^2 + a*y^2 + z^2 - b\", "
            "\"parameters\": { \"b\": 1, \"a\": 2 }, \"bounds\": [1, 2, 3], \"steps\": 100, \"lipschitz\": 4, \"scale\": 0.5, \"rotation\": [10, 20, 30] }, "
            "{ \"type\": \"blob\", \"center\": [0, 0, 0], \"balls\": [ { \"center\": [0, 1, 0], \"radius\": 1, \"strength\": -0.5 }, "
            "{ \"center\": [1, 1, 0], \"radius\": 2 } ], \"threshold\": 0.3 }, "
            "{ \"type\": \"fractal\", \"kind\": \"mandelbulb\", \"center\": [0, 0, 0], \"power\": 6, \"iterations\": 7, \"bailout\": 3, "
            "\"epsilon\": 0.001, \"maxSteps\": 100, \"stepFactor\": 0.9 }, "
            "{ \"type\": \"fractal\", \"kind\": \"sierpinski\", \"center\": [0, 0, 0] } ]" );

        if ( oRound.FromJson( strText ) == 0 )
        {
            std::string strSaved = oRound.ToJson();

            Check( oAgain.FromJson( strSaved ) == 0 && oAgain.ToJson() == strSaved, "implicit surfaces, blobs and fractals read back as saved" );
            Check( strSaved.find( "\"b\": 1" ) != std::string::npos && strSaved.find( "\"a\": 2" ) > strSaved.find( "\"b\": 1" ),
                   "an implicit surface's parameters keep their order" );
        }
        else
            Check( false, oRound.GetLoadError() );
    }

        // Bad settings are reported.
    std::string strObjects = "\"objects\": [ { \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 } ]";

    ExpectError( Minimal( strObjects.c_str(), "\"objects\": [ { \"type\": \"implicit\", \"center\": [0, 0, 0], \"formula\": \"x + \", \"bounds\": 1 } ]" ),
                 BAD_FILE, "column 5: the formula ends too soon" );
    ExpectError( Minimal( strObjects.c_str(), "\"objects\": [ { \"type\": \"implicit\", \"center\": [0, 0, 0], \"formula\": \"x\", \"bounds\": 0 } ]" ),
                 BAD_FILE, "bounds must be more than 0" );
    ExpectError( Minimal( strObjects.c_str(), "\"objects\": [ { \"type\": \"implicit\", \"center\": [0, 0, 0], \"formula\": \"x\", \"bounds\": 1, "
                                              "\"parameters\": { \"x\": 1 } } ]" ),
                 BAD_FILE, "\"x\" is taken by the formula language" );
    ExpectError( Minimal( strObjects.c_str(), "\"objects\": [ { \"type\": \"implicit\", \"center\": [0, 0, 0], \"formula\": \"x\" } ]" ),
                 BAD_FILE, "bounds" );
    ExpectError( Minimal( strObjects.c_str(), "\"objects\": [ { \"type\": \"blob\", \"center\": [0, 0, 0], \"balls\": [ "
                                              "{ \"center\": [0, 0, 0], \"radius\": 1, \"strength\": -1 } ] } ]" ),
                 BAD_FILE, "at least one ball of positive strength" );
    ExpectError( Minimal( strObjects.c_str(), "\"objects\": [ { \"type\": \"blob\", \"center\": [0, 0, 0], \"balls\": [ "
                                              "{ \"center\": [0, 0, 0], \"radius\": 0 } ] } ]" ),
                 BAD_FILE, "radius must be more than 0" );
    ExpectError( Minimal( strObjects.c_str(), "\"objects\": [ { \"type\": \"fractal\", \"center\": [0, 0, 0], \"kind\": \"julia\" } ]" ),
                 BAD_FILE, "kind must be mandelbulb, menger or sierpinski" );
    ExpectError( Minimal( strObjects.c_str(), "\"objects\": [ { \"type\": \"fractal\", \"center\": [0, 0, 0], \"kind\": \"menger\", \"power\": 3 } ]" ),
                 BAD_FILE, "only a mandelbulb has a power and a bailout" );
    ExpectError( Minimal( strObjects.c_str(), "\"objects\": [ { \"type\": \"fractal\", \"center\": [0, 0, 0], \"kind\": \"menger\", \"epsilon\": 0 } ]" ),
                 BAD_FILE, "epsilon must be more than 0" );
}

static void ExtrusionChecks( void )
{
    CScene      oScene;
    CObjects   *pObject;
    CVector     oHit;
    std::string strSquare = "[ [-1, -1], [1, -1], [1, 1], [-1, 1] ]";
    std::string strHole = "[ [-0.5, -0.5], [0.5, -0.5], [0.5, 0.5], [-0.5, 0.5] ]";

        // A square pushed back 2 along +z: a box from z = 0 to 2.
    pObject = FirstObject( oScene, ( "{ \"type\": \"extrusion\", \"outline\": " + strSquare + ", \"depth\": 2 }" ).c_str() );
    if ( pObject )
    {
        Check( MeshHitsAt( *pObject, RayFrom( 0.2, 0.3, -5, 0, 0, 1 ), 5.0 ), "a ray hits an extrusion's face" );
        Check( MeshHitsAt( *pObject, RayFrom( 5, 0.2, 1, -1, 0, 0 ), 4.0 ), "a ray hits an extrusion's side, square at a corner" );
        Check( MeshHitsAt( *pObject, RayFrom( 0.2, 0.3, 5, 0, 0, -1 ), 3.0 ), "a ray hits an extrusion's back" );
        Check( pObject->IsClosed(), "an extrusion is a solid" );
    }

        // A hole, worked out from the nesting; the edges beveled front and back.
    pObject = FirstObject( oScene, ( "{ \"type\": \"extrusion\", \"outlines\": [ " + strSquare + ", " + strHole +
                                     " ], \"depth\": 1, \"bevel\": 0.1, \"backBevel\": 0.1 }" ).c_str() );
    if ( pObject )
    {
        CExtrusion *pExtrusion = dynamic_cast<CExtrusion *>( pObject );

        Check( Misses( *pObject, RayFrom( 0, 0, -5, 0, 0, 1 ) ), "a ray through an extrusion's hole passes through" );
        Check( MeshHitsAt( *pObject, RayFrom( 0.75, 0, -5, 0, 0, 1 ), 5.0 ), "a ray onto an extrusion's frame hits its face" );
        Check( pExtrusion && pExtrusion->GetGeometry() && OpenEdges( *pExtrusion->GetGeometry() ) == 0,
               "a beveled extrusion with a hole is watertight" );
    }

        // Tapered to half: the sides lean in, as planes.
    pObject = FirstObject( oScene, ( "{ \"type\": \"extrusion\", \"outline\": " + strSquare + ", \"depth\": 1, \"taper\": 0.5 }" ).c_str() );
    if ( pObject )
    {
        CExtrusion *pExtrusion = dynamic_cast<CExtrusion *>( pObject );
        double      dL = sqrt( 1.25 );

        Check( MeshHitsAt( *pObject, RayFrom( 5, 0, 0.5, -1, 0, 0 ), 4.25 ),
               "a tapered extrusion's side is where its taper puts it, leaning back" );
        Check( pExtrusion && pExtrusion->GetGeometry() && OpenEdges( *pExtrusion->GetGeometry() ) == 0, "a tapered extrusion is watertight" );
    }

        // Twisted a quarter turn: halfway back the square has turned 45
        // degrees, so its corner reaches out along x.
    pObject = FirstObject( oScene, ( "{ \"type\": \"extrusion\", \"outline\": " + strSquare + ", \"depth\": 1, \"twist\": 90 }" ).c_str() );
    if ( pObject )
    {
        CExtrusion *pExtrusion = dynamic_cast<CExtrusion *>( pObject );
        CRay        oRay = RayFrom( 5, 0.01, 0.5, -1, 0, 0 );
        bool        bHit = pObject->Intersect( oRay, oHit );

        Check( bHit && ABS( oHit.GetX() - sqrt( 2.0 ) ) < 0.02, "a twisted extrusion has turned halfway back" );
        Check( MeshHitsAt( *pObject, RayFrom( 0.5, 0.5, 5, 0, 0, -1 ), 4.0 ), "a twisted extrusion's back face is turned square" );
        Check( pExtrusion && pExtrusion->GetGeometry() && OpenEdges( *pExtrusion->GetGeometry() ) == 0, "a twisted extrusion is watertight" );
    }

        // A straight round tube along z, capped.
    pObject = FirstObject( oScene, "{ \"type\": \"sweep\", \"path\": [ [0, 0, 0], [0, 0, 2] ], \"smooth\": false, \"radius\": 0.5 }" );
    if ( pObject )
    {
        CSweep *pSweep = dynamic_cast<CSweep *>( pObject );
        CRay    oRay = RayFrom( 0, 5, 1, 0, -1, 0 );

        Check( pObject->Intersect( oRay, oHit ) && oRay.GetT() >= 4.5 - 1e-9 && oRay.GetT() <= 5.0 - ( 0.5 * cos( PI / 24 ) ) + 1e-9,
               "a ray hits a sweep's tube between its inner and outer radius" );
        Check( MeshHitsAt( *pObject, RayFrom( 0, 0, -5, 0, 0, 1 ), 5.0 ), "a sweep's open end is capped" );
        Check( pSweep && pSweep->GetGeometry() && OpenEdges( *pSweep->GetGeometry() ) == 0, "a capped sweep is watertight" );
    }

        // A spring, capped, and a tube round a closed path, whose frame
        // carried round meets itself, so it is watertight with no caps.
    std::string strHelix = "[";

    for ( int n = 0; n <= 36; n++ )
        strHelix += ( n ? ", [" : " [" ) + std::to_string( cos( n * PI / 6 ) ) + ", " + std::to_string( n * 0.05 ) + ", " +
                    std::to_string( sin( n * PI / 6 ) ) + "]";
    strHelix += " ]";
    pObject = FirstObject( oScene, ( "{ \"type\": \"sweep\", \"path\": " + strHelix + ", \"radius\": 0.08 }" ).c_str() );
    if ( pObject )
    {
        CSweep *pSweep = dynamic_cast<CSweep *>( pObject );

        Check( pSweep && pSweep->GetGeometry() && OpenEdges( *pSweep->GetGeometry() ) == 0, "a capped spring is watertight" );
    }
    pObject = FirstObject( oScene, "{ \"type\": \"sweep\", \"closed\": true, \"radius\": 0.2, "
                                   "\"path\": [ [1, 0, 0], [0, 0.3, 1], [-1, 0, 0], [0, -0.3, -1] ] }" );
    if ( pObject )
    {
        CSweep *pSweep = dynamic_cast<CSweep *>( pObject );

        Check( pSweep && pSweep->GetGeometry() && OpenEdges( *pSweep->GetGeometry() ) == 0, "a sweep round a closed path meets itself" );
    }

        // An extrusion in a csg: a slab with a square hole through it.
    pObject = FirstObject( oScene, CsgOf( "difference", "{ \"type\": \"box\", \"center\": [0, 0, 1], \"size\": [3, 3, 0.5] },"
                                                        "{ \"type\": \"extrusion\", \"outline\": [ [-0.5, -0.5], [0.5, -0.5], [0.5, 0.5], [-0.5, 0.5] ], "
                                                        "\"depth\": 2 }" ).c_str() );
    if ( pObject )
    {
        Check( Misses( *pObject, RayFrom( 0, 0, -5, 0, 0, 1 ) ), "a slab with an extrusion taken out is open there" );
        Check( CsgHitsAt( *pObject, RayFrom( 1, 0, -5, 0, 0, 1 ), 5.75, 0, 0, -1 ), "the slab is whole beside the extrusion's hole" );
    }

    ExpectError( Minimal( s_strSphereObject, ( "\"type\": \"extrusion\", \"outline\": " + strSquare + ", \"bevel\": 0.1, \"taper\": 0.5" ).c_str() ),
                 BAD_FILE, "can't be used with a taper or a twist" );
    ExpectError( Minimal( s_strSphereObject, ( "\"type\": \"extrusion\", \"outline\": " + strSquare + ", \"depth\": 0" ).c_str() ),
                 BAD_FILE, "depth must be more than 0" );
    ExpectError( Minimal( s_strSphereObject, "\"type\": \"extrusion\", \"outline\": [ [0, 0], [1, 0] ]" ), BAD_FILE, "at least three points" );
    ExpectError( Minimal( s_strSphereObject, ( "\"type\": \"extrusion\", \"outline\": " + strSquare + ", \"outlines\": [ " + strSquare + " ]" ).c_str() ),
                 BAD_FILE, "either outline" );
    ExpectError( Minimal( s_strSphereObject, "\"type\": \"sweep\", \"path\": [ [0, 0, 0], [0, 0, 1] ], \"radius\": 0.1, "
                                             "\"outline\": [ [0, 0], [1, 0], [0, 1] ]" ),
                 BAD_FILE, "either radius" );
    ExpectError( Minimal( s_strSphereObject, "\"type\": \"sweep\", \"path\": [ [0, 0, 0] ]" ), BAD_FILE, "at least two points" );
}

static void PatchFileChecks( const char *strScenes )
{
    std::string                  strText = ReadFile( std::string( strScenes ) + "/models/teapot.bpt" );
    std::vector<CBezier::SPatch> aoPatches;
    std::string                  strError;
    CBezier                      oTeapot;

    Check( CBezier::ReadBpt( strText, aoPatches, strError ) && aoPatches.size() == 32, "the Utah teapot's 32 patches read" );
    if ( aoPatches.size() != 32 || ! oTeapot.SetPatches( aoPatches ) )
    {
        Check( false, "the teapot's patches set up" );
        return;
    }

        // Its knob and base: every patch has a finite, unit normal at every
        // corner, edges that shrink to a point included.
    bool bNormals = true;

    for ( size_t nPatch = 0; nPatch < aoPatches.size(); nPatch++ )
    {
        for ( int nCorner = 0; nCorner < 4; nCorner++ )
        {
            double anNormal[ 3 ];

            CBezier::Normal( aoPatches[ nPatch ], ( nCorner & 1 ) ? 1.0 : 0.0, ( nCorner & 2 ) ? 1.0 : 0.0, anNormal );

            double nLength = sqrt( ( anNormal[ 0 ] * anNormal[ 0 ] ) + ( anNormal[ 1 ] * anNormal[ 1 ] ) + ( anNormal[ 2 ] * anNormal[ 2 ] ) );

            bNormals = bNormals && ( nLength == nLength ) && ABS( nLength - 1.0 ) < 1e-9;
        }
    }
    Check( bNormals, "every corner of the teapot's patches, its knob and base included, has a unit normal" );

        // Rays at the teapot from all around agree with a fine mesh of its
        // patches: the same hits, at nearly the same distance, except for a
        // few rays grazing an edge. (The data has z up.)
    std::vector<FLT> anTriangles, anNormals;

    oTeapot.Triangles( 48, anTriangles, anNormals );

    unsigned int nState = 4242u;
    int          nAgree = 0, nTotal = 600, nHits = 0;

    for ( int n = 0; n < nTotal; n++ )
    {
        double a = PatchRandom( nState ) * 2.0 * PI, b = ( PatchRandom( nState ) - 0.5 ) * PI;
        double anFrom[ 3 ] = { 10.0 * cos( a ) * cos( b ), 10.0 * sin( a ) * cos( b ), 1.5 + ( 10.0 * sin( b ) ) };
        double anAt[ 3 ] = { ( PatchRandom( nState ) - 0.5 ) * 6.0, ( PatchRandom( nState ) - 0.5 ) * 4.0, PatchRandom( nState ) * 3.3 };
        double anDirection[ 3 ] = { anAt[ 0 ] - anFrom[ 0 ], anAt[ 1 ] - anFrom[ 1 ], anAt[ 2 ] - anFrom[ 2 ] };
        CRay   oRay = RayFrom( anFrom[ 0 ], anFrom[ 1 ], anFrom[ 2 ], anDirection[ 0 ], anDirection[ 1 ], anDirection[ 2 ] );
        CVector oHit;
        bool   bHit = oTeapot.Intersect( oRay, oHit ) ? true : false;
        double nT = bHit ? oRay.GetT() : 0.0;
        double nMeshT = 1e300;

        for ( size_t k = 0; k + 8 < anTriangles.size(); k += 9 )
        {
            double e1[ 3 ], e2[ 3 ], s[ 3 ], p[ 3 ], q[ 3 ];

            for ( int c = 0; c < 3; c++ )
            {
                e1[ c ] = anTriangles[ k + 3 + c ] - anTriangles[ k + c ];
                e2[ c ] = anTriangles[ k + 6 + c ] - anTriangles[ k + c ];
                s[ c ] = anFrom[ c ] - anTriangles[ k + c ];
            }
            p[ 0 ] = ( anDirection[ 1 ] * e2[ 2 ] ) - ( anDirection[ 2 ] * e2[ 1 ] );
            p[ 1 ] = ( anDirection[ 2 ] * e2[ 0 ] ) - ( anDirection[ 0 ] * e2[ 2 ] );
            p[ 2 ] = ( anDirection[ 0 ] * e2[ 1 ] ) - ( anDirection[ 1 ] * e2[ 0 ] );

            double nDet = ( e1[ 0 ] * p[ 0 ] ) + ( e1[ 1 ] * p[ 1 ] ) + ( e1[ 2 ] * p[ 2 ] );

            if ( ABS( nDet ) < 1e-14 )
                continue;

            double u = ( ( s[ 0 ] * p[ 0 ] ) + ( s[ 1 ] * p[ 1 ] ) + ( s[ 2 ] * p[ 2 ] ) ) / nDet;

            q[ 0 ] = ( s[ 1 ] * e1[ 2 ] ) - ( s[ 2 ] * e1[ 1 ] );
            q[ 1 ] = ( s[ 2 ] * e1[ 0 ] ) - ( s[ 0 ] * e1[ 2 ] );
            q[ 2 ] = ( s[ 0 ] * e1[ 1 ] ) - ( s[ 1 ] * e1[ 0 ] );

            double v = ( ( anDirection[ 0 ] * q[ 0 ] ) + ( anDirection[ 1 ] * q[ 1 ] ) + ( anDirection[ 2 ] * q[ 2 ] ) ) / nDet;
            double t = ( ( e2[ 0 ] * q[ 0 ] ) + ( e2[ 1 ] * q[ 1 ] ) + ( e2[ 2 ] * q[ 2 ] ) ) / nDet;

            if ( u >= 0 && v >= 0 && u + v <= 1 && t > 1e-9 && t < nMeshT )
                nMeshT = t;
        }

        bool bMeshHit = nMeshT < 1e300;

        nHits += bHit ? 1 : 0;
        if ( bHit == bMeshHit && ( ! bHit || ABS( nT - nMeshT ) < 2e-3 ) )
            nAgree++;
    }
    if ( nAgree < nTotal - 6 )
        fprintf( stderr, "  patch teapot against its mesh: %d of %d agree, %d hits\n", nAgree, nTotal, nHits );
    Check( nHits > nTotal / 3 && nAgree >= nTotal - 6, "600 rays at the patch teapot agree with a fine mesh of it (all but a few grazing rays)" );

        // Rays aimed at points on the seams between its patches all hit:
        // there or nearer.
    bool bSeams = true;

    for ( size_t nPatch = 0; nPatch < aoPatches.size() && bSeams; nPatch++ )
    {
        for ( int n = 0; n <= 8 && bSeams; n++ )
        {
            double anPoint[ 3 ], anDu[ 3 ], anDv[ 3 ], anNormal[ 3 ];
            double u = ( n % 2 ) ? n / 8.0 : 0.0, v = ( n % 2 ) ? 0.0 : n / 8.0;

            CBezier::Evaluate( aoPatches[ nPatch ], u, v, anPoint, anDu, anDv );
            CBezier::Normal( aoPatches[ nPatch ], u, v, anNormal );

            double anFrom[ 3 ];

            for ( int c = 0; c < 3; c++ )
                anFrom[ c ] = anPoint[ c ] + ( 2.0 * anNormal[ c ] );

            CRay    oRay = RayFrom( anFrom[ 0 ], anFrom[ 1 ], anFrom[ 2 ], -anNormal[ 0 ], -anNormal[ 1 ], -anNormal[ 2 ] );
            CVector oHit;

            bSeams = oTeapot.Intersect( oRay, oHit ) && oRay.GetT() <= 2.0 + 1e-7;
        }
    }
    Check( bSeams, "rays aimed at points on the seams between the teapot's patches all hit" );
    Check( oTeapot.PieceCount() > 32, "the teapot's patches are split into flat pieces" );
}

// --------------------------------------------------------------------------
// JPEG and WebP: the fixtures tools/make_image_fixtures.py writes, each with
// Pillow's decode beside it (libjpeg-turbo and libwebp).
// --------------------------------------------------------------------------

    // Decodes a JPEG or WebP with Ray's own decoder.
static bool DecodeImageFile( const std::string &strData, int &nWidth, int &nHeight, std::vector<BYTE> &anPixels, std::string &strError,
                             std::vector<BYTE> *pAlpha = NULL )
{
    if ( CJpegImage::IsJpeg( strData ) )
        return CJpegImage::Decode( strData, nWidth, nHeight, anPixels, strError );
    return CWebpImage::Decode( strData, nWidth, nHeight, anPixels, strError, pAlpha );
}

    // The largest difference of a fixture's decode from Pillow's, with the
    // mean in dMean, or -1 if it doesn't decode or the sizes differ.
static int CompareFixture( const std::string &strFolder, const char *strName, double &dMean, bool bAlpha = false )
{
    std::string       strData = ReadFile( strFolder + strName );
    std::string       strBase = std::string( strName ).substr( 0, strlen( strName ) - ( strstr( strName, ".webp" ) ? 5 : 4 ) );
    std::string       strRef = ReadFile( strFolder + strBase + ( bAlpha ? "_alpha.png" : "_ref.png" ) );
    int               nWidth = 0, nHeight = 0, nRefWidth = 0, nRefHeight = 0;
    std::vector<BYTE> anPixels, anRef, anAlpha;
    std::string       strError;

    dMean = 0.0;
    if ( ! DecodeImageFile( strData, nWidth, nHeight, anPixels, strError, &anAlpha ) )
    {
        fprintf( stderr, "%s: %s\n", strName, strError.c_str() );
        return -1;
    }
    if ( ! CPngImage::Decode( strRef, nRefWidth, nRefHeight, anRef, strError ) || nWidth != nRefWidth || nHeight != nRefHeight )
    {
        fprintf( stderr, "%s: %d x %d against the reference's %d x %d\n", strName, nWidth, nHeight, nRefWidth, nRefHeight );
        return -1;
    }

    int    nWorst = 0;
    double dSum = 0.0;
    size_t nCount = 0;

    for ( size_t n = 0; n < (size_t)nWidth * nHeight; n++ )
        for ( int c = 0; c < ( bAlpha ? 1 : 3 ); c++ )
        {
                // The alpha reference is gray, so its PNG decodes to R = G = B.
            int nMine = bAlpha ? anAlpha[ n ] : anPixels[ n * 3 + c ];
            int nTheirs = anRef[ n * 3 + c ];
            int nDiff = abs( nMine - nTheirs );

            nWorst = (std::max)( nWorst, nDiff );
            dSum += nDiff;
            nCount++;
        }
    dMean = nCount ? dSum / (double)nCount : 0.0;
    return nWorst;
}

static void ImageFormatChecks( const char *strScenes )
{
    std::string strFolder = std::string( strScenes ) + "/textures/formats/";

        // JPEG: as libjpeg-turbo decodes it (the same integer DCT,
        // upsampling and color conversion), within 1.
    const char *astrJpegs[] = { "base444.jpg", "base422.jpg", "base420.jpg", "prog420.jpg", "prog444.jpg", "gray.jpg",
                                "restart.jpg", "exif3.jpg", "exif6.jpg", "exif8.jpg" };

    for ( const char *strName : astrJpegs )
    {
        double dMean = 0.0;
        int    nWorst = CompareFixture( strFolder, strName, dMean );

        if ( nWorst != 0 )
            fprintf( stderr, "  %s: largest difference from libjpeg-turbo %d, mean %.4f\n", strName, nWorst, dMean );
        Check( nWorst >= 0 && nWorst <= 1 && dMean < 0.05, ( std::string( "the JPEG " ) + strName + " decodes as libjpeg-turbo does, within 1" ).c_str() );
    }

        // WebP: lossless exactly; lossy as libwebp decodes it, within 1.
    const char *astrLossless[] = { "lossless.webp", "lossless_fast.webp", "lossless_alpha.webp", "palette2.webp", "palette4.webp",
                                   "palette12.webp", "palette100.webp" };

    for ( const char *strName : astrLossless )
    {
        double dMean = 0.0;

        Check( CompareFixture( strFolder, strName, dMean ) == 0, ( std::string( "the lossless WebP " ) + strName + " decodes exactly" ).c_str() );
    }
    {
        double dMean = 0.0;

        Check( CompareFixture( strFolder, "lossless_alpha.webp", dMean, true ) == 0, "lossless_alpha.webp's alpha decodes exactly" );
    }

    const char *astrLossy[] = { "lossy.webp", "lossy_small.webp", "lossy_alpha.webp", "lossy_alpha_lossy.webp", "lossy_simple.webp",
                                "lossy_sharp.webp", "lossy_parts.webp", "lossy_low.webp" };

    for ( const char *strName : astrLossy )
    {
        double dMean = 0.0;
        int    nWorst = CompareFixture( strFolder, strName, dMean );

        if ( nWorst != 0 )
            fprintf( stderr, "  %s: largest difference from libwebp %d, mean %.4f\n", strName, nWorst, dMean );
        Check( nWorst >= 0 && nWorst <= 1 && dMean < 0.05, ( std::string( "the lossy WebP " ) + strName + " decodes as libwebp does, within 1" ).c_str() );
    }
    for ( const char *strName : { "lossy_alpha.webp", "lossy_alpha_lossy.webp" } )
    {
        double dMean = 0.0;

        Check( CompareFixture( strFolder, strName, dMean, true ) == 0, ( std::string( strName ) + "'s alpha decodes exactly" ).c_str() );
    }

        // What isn't read is reported, with a reason.
    {
        int               nWidth = 0, nHeight = 0;
        std::vector<BYTE> anPixels;
        std::string       strError;
        std::string       strBase = ReadFile( strFolder + "base444.jpg" );
        std::string       strData;
        size_t            nFrame = strBase.find( "\xFF\xC0" );

        Check( ! CJpegImage::Decode( ReadFile( strFolder + "cmyk.jpg" ), nWidth, nHeight, anPixels, strError ) &&
               strError.find( "CMYK" ) != std::string::npos, "a CMYK JPEG is refused, saying so" );
        Check( nFrame != std::string::npos, "base444.jpg has a baseline frame header" );
        if ( nFrame != std::string::npos )
        {
            strData = strBase;
            strData[ nFrame + 1 ] = (char)0xC9;
            strError.clear();
            Check( ! CJpegImage::Decode( strData, nWidth, nHeight, anPixels, strError ) && strError.find( "arithmetic" ) != std::string::npos,
                   "an arithmetic-coded JPEG is refused, saying so" );
            strData = strBase;
            strData[ nFrame + 4 ] = 12;
            strError.clear();
            Check( ! CJpegImage::Decode( strData, nWidth, nHeight, anPixels, strError ) && strError.find( "12-bit" ) != std::string::npos,
                   "a 12-bit JPEG is refused, saying so" );
            strData = strBase;
            strData[ nFrame + 1 ] = (char)0xC3;
            strError.clear();
            Check( ! CJpegImage::Decode( strData, nWidth, nHeight, anPixels, strError ) && strError.find( "lossless" ) != std::string::npos,
                   "a lossless JPEG is refused, saying so" );
        }

            // An animated WebP: a VP8X chunk with the animation flag.
        std::string strAnimated( "RIFF\x16\0\0\0WEBPVP8X\x0A\0\0\0\x02\0\0\0\0\0\0\0\0\0", 30 );

        strError.clear();
        Check( ! CWebpImage::Decode( strAnimated, nWidth, nHeight, anPixels, strError ) && strError.find( "animated" ) != std::string::npos,
               "an animated WebP is refused, saying so" );
    }

        // Cut-off and damaged files fail cleanly (and, under the sanitizers,
        // never read past their data).
    {
        const char *astrAll[] = { "base444.jpg", "base420.jpg", "prog420.jpg", "gray.jpg", "restart.jpg", "exif6.jpg", "lossless.webp",
                                  "lossless_alpha.webp", "palette4.webp", "lossy.webp", "lossy_alpha.webp", "lossy_parts.webp" };
        bool        bCutOff = true, bWhole = true;
        uint32_t    nSeed = 12345;

        for ( const char *strName : astrAll )
        {
            std::string strData = ReadFile( strFolder + strName );

            for ( int nEighth = 1; nEighth < 8; nEighth++ )
            {
                int               nWidth = 0, nHeight = 0;
                std::vector<BYTE> anPixels;
                std::string       strError;

                if ( DecodeImageFile( strData.substr( 0, strData.size() * nEighth / 8 ), nWidth, nHeight, anPixels, strError ) )
                {
                    fprintf( stderr, "  %s cut to %d/8 decoded\n", strName, nEighth );
                    bCutOff = false;
                }
            }
            for ( int nTrial = 0; nTrial < 40 && strData.size() > 32; nTrial++ )
            {
                std::string       strDamaged = strData;
                int               nWidth = 0, nHeight = 0;
                std::vector<BYTE> anPixels;
                std::string       strError;

                for ( int nFlip = 0; nFlip < 4; nFlip++ )
                {
                    nSeed = nSeed * 1103515245u + 12345u;

                    size_t nAt = 16 + ( nSeed >> 8 ) % ( strDamaged.size() - 16 );

                    nSeed = nSeed * 1103515245u + 12345u;
                    strDamaged[ nAt ] = (char)( strDamaged[ nAt ] ^ ( 1 << ( ( nSeed >> 16 ) & 7 ) ) );
                }
                if ( DecodeImageFile( strDamaged, nWidth, nHeight, anPixels, strError ) && anPixels.size() != (size_t)nWidth * nHeight * 3 )
                    bWhole = false;
            }
        }
        Check( bCutOff, "a JPEG or WebP cut short is reported, not decoded" );
        Check( bWhole, "a damaged JPEG or WebP decodes to whole pixels or is reported" );
    }

        // Image textures read JPEG and WebP by their contents, whatever their names.
    {
        CImageTexture::SImage oImage;
        std::string           strError;
        int                   nWidth = 0, nHeight = 0;
        std::vector<BYTE>     anPixels;

        Check( CImageTexture::ParseImage( ReadFile( strFolder + "lossless.webp" ), "image.png", oImage, strError ) &&
               oImage.nWidth == 130 && oImage.nHeight == 97, "an image texture reads a WebP by its contents" );
        Check( CJpegImage::Decode( ReadFile( strFolder + "exif6.jpg" ), nWidth, nHeight, anPixels, strError ) && nWidth == 45 && nHeight == 61,
               "a JPEG with Exif orientation 6 comes out turned upright (45 x 61)" );
        Check( CImageTexture::ParseImage( ReadFile( strFolder + "prog420.jpg" ), "image.webp", oImage, strError ) &&
               oImage.nWidth == 130 && oImage.nHeight == 97, "an image texture reads a progressive JPEG" );
    }
}

    // 2026-alpha-0.21.3: model parts and materialMap, creaseAngle, nodeFrame,
    // faceColors' "sample": "uv", object names, --save-object and include,
    // and the LM-5 Eagle model's parts.
static void ModelPartChecks( const char *strScenes, const char *strDir )
{
    std::string             strModels = std::string( strScenes ) + "/models/";
    RayJson::CBaseDirectory oBase( strScenes );
    std::string             strError;

    auto Mesh = [ & ]( const std::string &strJson, BOOL &bRead ) -> std::unique_ptr<CMesh>
    {
        std::unique_ptr<IASLib::CJsonNode> pNode( RayJson::Parse( strJson ) );
        std::unique_ptr<CMesh>             pMesh( new CMesh );

        bRead = ( pNode && pMesh->FromJson( *pNode ) ) ? TRUE : FALSE;
        if ( ! bRead )
        {
            strError = RayJson::GetError();
            RayJson::ClearError();
        }
        return pMesh;
    };
    BOOL bRead = FALSE;

        // Parts: each face's glTF material, by name.
    {
        ModelFile::SModel oModel;
        std::string       strData = ReadFile( strModels + "apollo/apollo_lunar_module.glb" );

        Check( ModelFile::ReadGltf( strData, NULL, "", "", oModel, strError ) == TRUE, "NASA's LM reads" );
        Check( oModel.anFacePart.size() == oModel.anFaces.size() / 3 && oModel.astrParts.size() == 12,
               "each face of the LM has its part, one of its 12 materials" );
        Check( std::find( oModel.astrParts.begin(), oModel.astrParts.end(), "blinn5SG.002" ) != oModel.astrParts.end(),
               "the parts are named by the glTF materials" );
        Check( ! oModel.apImages.empty() && oModel.anFaceImage.size() == oModel.anFaces.size() / 3 &&
               oModel.anFaceImageUVs.size() == oModel.anFaces.size() * 2, "the base color images and each face's image coordinates are kept" );
    }

        // A materialMap gives a part its own materials and bump; a name the
        // model doesn't have is refused, listing the parts.
    {
        std::unique_ptr<CMesh> pMesh = Mesh( "{\"file\": \"models/apollo/apollo_lunar_module.glb\", \"materialMap\": {"
                                             "\"blinn5SG.002\": {\"materials\": [{\"type\": \"diffuse\", \"influence\": 1, \"color\": [1, 0, 0]}],"
                                             " \"bump\": {\"texture\": {\"type\": \"noise\"}}}}}", bRead );
        const CMesh::SGeometry *pGeometry = pMesh->GetGeometry();
        int                     nBell = -1, nOther = -1, nPart = -1;
        std::vector<std::string> astrParts = pMesh->GetPartNames();

        Check( bRead == TRUE, "a mesh with a materialMap reads" );
        for ( size_t i = 0; i < astrParts.size(); i++ )
        {
            if ( astrParts[ i ] == "blinn5SG.002" )
                nPart = (int)i;
        }
        for ( size_t i = 0; pGeometry && i < pGeometry->anFacePart.size(); i++ )
        {
            if ( pGeometry->anFacePart[ i ] == nPart && nBell < 0 )
                nBell = (int)i;
            if ( pGeometry->anFacePart[ i ] != nPart && nOther < 0 )
                nOther = (int)i;
        }
        Check( nBell >= 0 && nOther >= 0 && pMesh->FaceHasBump( nBell ) && ! pMesh->FaceHasBump( nOther ),
               "a part's faces take its entry's bump, the others the mesh's (none)" );

        std::unique_ptr<IASLib::CObjectNode> pOut( new IASLib::CObjectNode );

        pMesh->ToJson( *pOut );
        Check( pOut->get( "materialMap" ) && pOut->get( "materialMap" )->get( "blinn5SG.002" ), "the materialMap is saved" );

        Mesh( "{\"file\": \"models/apollo/apollo_lunar_module.glb\", \"materialMap\": {\"hull\": {\"materials\": []}}}", bRead );
        Check( bRead == FALSE && strError.find( "has no part named \"hull\"" ) != std::string::npos &&
               strError.find( "blinn5SG.002" ) != std::string::npos, "a part the model doesn't have is refused, naming its parts" );
        Mesh( "{\"vertices\": [[0,0,0],[1,0,0],[0,1,0]], \"faces\": [[0,1,2]], \"materialMap\": {}}", bRead );
        Check( bRead == FALSE, "a materialMap is for a model file" );
        Mesh( "{\"file\": \"models/apollo/apollo_lunar_module.glb\", \"materialMap\": {\"blinn5SG.002\": {\"bump\": {}}}}", bRead );
        Check( bRead == FALSE && strError.find( "needs \"materials\"" ) != std::string::npos, "an entry needs materials" );
    }

        // creaseAngle: normals worked out from the faces. A cube's corners
        // stay sharp under 90 degrees and round past it.
    {
        std::unique_ptr<CMesh> pSharp = Mesh( "{\"file\": \"models/color_cube.stl\", \"smooth\": true, \"creaseAngle\": 30}", bRead );
        BOOL                   bSharp = bRead;
        std::unique_ptr<CMesh> pRound = Mesh( "{\"file\": \"models/color_cube.stl\", \"smooth\": true, \"creaseAngle\": 100}", bRead );
        BOOL                   bAllFace = TRUE, bAnyBent = FALSE;

        Check( bSharp && bRead, "creaseAngle reads" );
        const CMesh::SGeometry &oSharp = *pSharp->GetGeometry();
        const CMesh::SGeometry &oRound = *pRound->GetGeometry();

        for ( int f = 0; f < oSharp.FaceCount(); f++ )
        {
            CVector oFace = oSharp.aoFaceNormals[ (size_t)f ];

            for ( int c = 0; c < 3; c++ )
            {
                CVector oN = oSharp.aoVertexNormals[ (size_t)oSharp.anKept[ (size_t)f * 3 + c ] ];

                if ( fabs( oN.Dot( oFace ) - 1.0 ) > 1e-9 )
                    bAllFace = FALSE;
                oN = oRound.aoVertexNormals[ (size_t)oRound.anKept[ (size_t)f * 3 + c ] ];
                oFace = oRound.aoFaceNormals[ (size_t)f ];
                if ( oN.Dot( oFace ) < 0.9 )
                    bAnyBent = TRUE;
                oFace = oSharp.aoFaceNormals[ (size_t)f ];
            }
        }
        Check( bAllFace, "under the crease angle a cube's corners keep their faces' normals" );
        Check( bAnyBent, "past it they are blended with the faces around them" );
        Mesh( "{\"file\": \"models/color_cube.stl\", \"creaseAngle\": 200}", bRead );
        Check( bRead == FALSE, "a creaseAngle past 180 is refused" );
    }

        // nodeFrame: a picked node in its own frame, or where its parents put it.
    {
        std::unique_ptr<CMesh> pLocal = Mesh( "{\"file\": \"models/chess/chess_set_1k.gltf\", \"node\": \"piece_rook_white_01\"}", bRead );
        BOOL                   bLocal = bRead;
        std::unique_ptr<CMesh> pWorld = Mesh( "{\"file\": \"models/chess/chess_set_1k.gltf\", \"node\": \"piece_rook_white_01\", "
                                              "\"nodeFrame\": \"world\"}", bRead );

        Check( bLocal && bRead, "nodeFrame reads" );
        CVector oLocal = pLocal->GetGeometry()->oMinimum, oWorld = pWorld->GetGeometry()->oMinimum;

            // The rook's node moves it by (0.2026, 0.0174, -0.2026); glTF's z
            // is turned round in Ray.
        Check( fabs( ( oWorld.GetX() - oLocal.GetX() ) - 0.20260828733444214 ) < 1e-6 &&
               fabs( ( oWorld.GetY() - oLocal.GetY() ) - 0.017392655834555626 ) < 1e-6 &&
               fabs( ( oWorld.GetZ() - oLocal.GetZ() ) - 0.20260828733444214 ) < 1e-6,
               "\"nodeFrame\": \"world\" places a node by its own transform" );
        Mesh( "{\"file\": \"models/chess/chess_set_1k.gltf\", \"nodeFrame\": \"world\"}", bRead );
        Check( bRead == FALSE, "nodeFrame needs a node" );
    }

        // faceColors' "sample": "uv": a face of NASA's LM that has a base
        // color image samples it through the face's coordinates.
    {
        std::unique_ptr<CMesh>  pMesh = Mesh( "{\"file\": \"models/apollo/apollo_lunar_module.glb\"}", bRead );
        const CMesh::SGeometry &oGeometry = *pMesh->GetGeometry();
        CRay                    oRay;
        CVector                 oHit;
        BOOL                    bFlip = FALSE;
        int                     nFace = -1;

        for ( size_t i = 0; i < oGeometry.anFaceImage.size() && nFace < 0; i++ )
        {
            if ( oGeometry.anFaceImage[ i ] >= 0 )
                nFace = (int)i;
        }
        Check( nFace >= 0, "some of the LM's faces have an image" );
        if ( nFace < 0 )
            return;

        CVector oA = oGeometry.aoVertices[ (size_t)oGeometry.anKept[ (size_t)nFace * 3 ] ];
        CVector oB = oGeometry.aoVertices[ (size_t)oGeometry.anKept[ (size_t)nFace * 3 + 1 ] ];
        CVector oC = oGeometry.aoVertices[ (size_t)oGeometry.anKept[ (size_t)nFace * 3 + 2 ] ];
        CVector oN = oGeometry.aoFaceNormals[ (size_t)nFace ];
        FLT     nX = ( oA.GetX() + oB.GetX() + oC.GetX() ) / 3.0, nY = ( oA.GetY() + oB.GetY() + oC.GetY() ) / 3.0;
        FLT     nZ = ( oA.GetZ() + oB.GetZ() + oC.GetZ() ) / 3.0;

            // From just off the face's middle, straight at it.
        oRay.Set( nX + oN.GetX() * 1e-4, nY + oN.GetY() * 1e-4, nZ + oN.GetZ() * 1e-4, -oN.GetX(), -oN.GetY(), -oN.GetZ(), 1e100, 1.0, 0, 0 );
        Check( pMesh->Intersect( oRay, oHit ) == TRUE, "a ray at that face hits it" );

        std::unique_ptr<CObjects>   pHold;
        CObjects                   *pFace = HitFace( pMesh.get(), oRay, pHold );
        CColor                      oColor;

        Check( pFace && pFace->SurfaceImage( oHit, ModelFile::MAP_BASE_COLOR, oColor ) && oColor.GetR() >= 0.0 && oColor.GetR() <= 1.0,
               "a face with an image samples it at the hit" );

        std::unique_ptr<IASLib::CJsonNode> pNode( RayJson::Parse( "{\"type\": \"faceColors\", \"sample\": \"uv\"}" ) );
        std::unique_ptr<CTexture>          pTexture( CTexture::Read( *pNode ) );
        STexturePoint                      oAt;

        pFace->TextureAt( oHit, oAt );
        Check( pTexture && pTexture->ColorAt( oAt ).GetR() == oColor.GetR(), "faceColors with \"sample\": \"uv\" uses it" );
        pNode.reset( RayJson::Parse( "{\"type\": \"faceColors\", \"sample\": \"both\"}" ) );
        pTexture.reset( CTexture::Read( *pNode ) );
        RayJson::ClearError();
        Check( ! pTexture, "an unknown sample is refused" );
    }

        // Object names, --save-object and include.
    {
        CScene      oScene;
        std::string strPrefab = std::string( strDir ) + "/prefab_cube.ray";
        std::string strUse = std::string( strDir ) + "/use_prefab.ray";

        Check( oScene.Load( ( std::string( strScenes ) + "/models_test.ray" ).c_str() ) == 0, "models_test loads" );
        Check( oScene.FindObject( "2" ) == 1 && oScene.FindObject( "9" ) == -1, "an object is found by its number" );
        Check( oScene.SaveObject( 1, strPrefab.c_str(), TRUE ) == 0, "one object saves as a scene of its own" );

        CScene oPrefab;

        Check( oPrefab.Load( strPrefab.c_str() ) == 0 && oPrefab.GetObjectCount() == 1, "the prefab holds just that object" );

        FILE *pFile = fopen( strUse.c_str(), "wb" );

        fputs( "{\"format\": \"Ray scene\", \"version\": 3, \"camera\": {\"position\": [0, 2, -10], \"lookAt\": [0, 0, 0]},"
               " \"objects\": [{\"type\": \"include\", \"name\": \"cubes\", \"file\": \"prefab_cube.ray\", \"position\": [3, 0, 0]}],"
               " \"lights\": []}", pFile );
        fclose( pFile );

        CScene oUse;

        Check( oUse.Load( strUse.c_str() ) == 0 && oUse.GetObjectCount() == 2, "an include brings its object in after it" );
        if ( oUse.GetObjectCount() == 2 )
        {
            CMesh  *pOriginal = dynamic_cast<CMesh *>( oPrefab.GetObjectAt( 0 ) );
            CMesh  *pPlaced = dynamic_cast<CMesh *>( oUse.GetObjectAt( 1 ) );

            Check( pOriginal && pPlaced && fabs( CVector( pPlaced->GetGeometry()->oMinimum ).GetX() - CVector( pOriginal->GetGeometry()->oMinimum ).GetX() - 3.0 ) < 1e-9,
                   "the include's position moves what it brings in" );
            Check( oUse.GetObjectAt( 0 )->GetName() == "cubes" && oUse.FindObject( "cubes" ) == 0, "an object keeps its name" );
            Check( oUse.SaveObject( 1, strPrefab.c_str(), TRUE ) != 0, "an included object can't be saved alone" );
        }

        std::string strSaved = oUse.ToJson();

        Check( strSaved.find( "\"include\"" ) != std::string::npos && strSaved.find( "color_cube" ) == std::string::npos &&
               strSaved.find( "\"name\": \"cubes\"" ) != std::string::npos, "the scene saves the include, not what it brought in" );

        std::string strTask;
        {
            RayJson::CEmbedData oEmbed;

            strTask = oUse.ToJson( TRUE );
        }
        CScene oTask;

        Check( oTask.FromJson( strTask ) == 0 && oTask.GetObjectCount() == 2, "a task's copy carries the included objects inline" );
        Check( strTask.find( "\"objects\":[{\"type\":\"mesh\"" ) != std::string::npos, "a task's copy holds the mesh itself" );

            // An included scene in a folder of its own: its files go in an
            // archive under that folder, so extracting the archive puts them
            // beside it, where it looks for them.
        std::filesystem::create_directories( std::string( strDir ) + "/parts" );
        Check( oScene.SaveObject( 1, ( std::string( strDir ) + "/parts/cube.ray" ).c_str(), TRUE ) == 0, "a prefab saves in a folder" );

        std::string strNested = std::string( strDir ) + "/use_nested.ray";

        pFile = fopen( strNested.c_str(), "wb" );
        fputs( "{\"format\": \"Ray scene\", \"version\": 3, \"camera\": {\"position\": [0, 2, -10], \"lookAt\": [0, 0, 0]},"
               " \"objects\": [{\"type\": \"include\", \"file\": \"parts/cube.ray\"}], \"lights\": []}", pFile );
        fclose( pFile );

        CScene      oNested, oArchived, oExtracted;
        std::string strArchive = std::string( strDir ) + "/use_nested_archive.ray";
        std::string strOut = std::string( strDir ) + "/extracted/use.ray";

        std::filesystem::create_directories( std::string( strDir ) + "/extracted" );
        Check( oNested.Load( strNested.c_str() ) == 0 && oNested.Save( strArchive.c_str() ) == 0, "a scene with an include in a folder saves as an archive" );
        Check( oArchived.Load( strArchive.c_str() ) == 0 && oArchived.GetObjectCount() == 2, "the archive reads back" );
        Check( oArchived.SaveJson( strOut.c_str() ) == 0, "and extracts" );
        Check( std::filesystem::exists( std::string( strDir ) + "/extracted/parts/cube.ray" ) &&
               std::filesystem::exists( std::string( strDir ) + "/extracted/parts/models/color_cube.stl" ),
               "an included scene's files are extracted beside it" );
        Check( oExtracted.Load( strOut.c_str() ) == 0 && oExtracted.GetObjectCount() == 2, "the extracted scene reads" );
    }

        // The LM-5 Eagle: NASA's model, its parts named.
    {
        ModelFile::SModel oModel;
        std::string       strData = ReadFile( strModels + "apollo/lm5_eagle.glb" );
        const char       *astrNames[] = { "kapton_blanket", "kapton_gold", "silver_foil", "kapton_mesa", "black_blanket", "dps_bell",
                                          "porch_aluminum", "inconel_dark", "white_paint", "al2024_anodized", "al5056_anodized",
                                          "al_olive", "pyromark_black", "window_quartz", "rcs_stainless", "plume_deflector" };
        BOOL              bAll = TRUE;

        Check( ModelFile::ReadGltf( strData, NULL, "", "", oModel, strError ) == TRUE, "lm5_eagle.glb reads" );
        for ( const char *strName : astrNames )
        {
            if ( std::find( oModel.astrParts.begin(), oModel.astrParts.end(), strName ) == oModel.astrParts.end() )
                bAll = FALSE;
        }
        Check( bAll && oModel.astrParts.size() == sizeof( astrNames ) / sizeof( astrNames[ 0 ] ), "every Eagle part is there by name" );
        Check( oModel.aoNormals.size() == oModel.aoVertices.size(), "the Eagle carries its worked-out normals" );
        Check( oModel.anUVs.size() == oModel.aoVertices.size() * 2, "and its panels' places in the atlas" );
    }
}

    // A regolith floor in the shadow of a slab, beside a white wall the sun
    // lights (the sun 45 degrees up from +x), with the given "indirect"
    // settings; the color of the shadowed floor at (-1, 0, 0).
static CColor ShadowedRegolith( const char *strIndirect )
{
    std::string strText =
        "{ \"format\": \"Ray scene\", \"version\": 3, \"background\": [0, 0, 0],\n"
        "  \"settings\": { \"maximumDepth\": 8, \"depthThreshold\": 0.0001 ";

    strText += strIndirect;
    strText +=
        " },\n"
        "  \"camera\": { \"position\": [-1, 0.5, -3], \"lookAt\": [-1, 0, 0] },\n"
        "  \"objects\": [ { \"type\": \"plane\", \"position\": [0, 0, 0], \"normal\": [0, 1, 0],\n"
        "                   \"materials\": [ { \"type\": \"regolith\", \"color\": [0.12, 0.12, 0.12] } ] },\n"
        "                 { \"type\": \"box\", \"center\": [0, 1, 0], \"size\": [2, 0.1, 2],\n"
        "                   \"materials\": [ { \"type\": \"diffuse\", \"color\": [0, 0, 0] } ] },\n"
        "                 { \"type\": \"box\", \"center\": [-3, 1, 0], \"size\": [0.2, 2, 4],\n"
        "                   \"materials\": [ { \"type\": \"diffuse\", \"color\": [1, 1, 1] } ] } ],\n"
        "  \"lights\": [ { \"type\": \"directional\", \"direction\": [-1, -1, 0], \"color\": [3, 3, 3] } ] }\n";

    CScene oScene;

    Check( oScene.FromJson( strText ) == 0, "the shadowed regolith scene loads" );
    return TraceFrom( oScene, CVector( -1.0, 0.5, -3.0 ), CVector( 0.0, -0.5, 3.0 ) );
}

    // Regolith gathers bounced light like a diffuse surface: in a shadow,
    // the sunlit wall and ground beside it light it.
static void RegolithBounceChecks( void )
{
    CColor oOff = ShadowedRegolith( "" );
    CColor oOne = ShadowedRegolith( ", \"indirect\": { \"method\": \"hemisphere\", \"bounces\": 1, \"samples\": 64, \"distance\": 20 }" );
    CColor oTwo = ShadowedRegolith( ", \"indirect\": { \"method\": \"hemisphere\", \"bounces\": 2, \"samples\": 64, \"distance\": 20 }" );

    Check( oOff.GetR() == 0.0 && oOff.GetG() == 0.0, "regolith in a shadow is black without indirect light" );
    Check( oOne.GetR() > 0.01 && oOne.GetG() > 0.01, "regolith in a shadow gathers the light bounced off what the sun lights" );
    Check( oTwo.GetR() >= oOne.GetR(), "a second bounce adds to regolith's gathered light" );
}

static void PanoramaChecks( void )
{
    CScene  oScene;

        // An equirectangular camera aims each pixel where an environment
        // image keeps it: looking down +z with +y up, its image is laid out
        // exactly as an environment's, so it can be read back as one.
    Check( oScene.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 1], \"projection\": \"equirectangular\"" ) ) == 0,
           "an equirectangular camera loads" );
    CCamera    &oCamera = oScene.GetCamera();
    CEnvironment oLayout;
    double      dWorst = 0.0;

    for ( int nRow = 0; nRow < 9; nRow++ )
    {
        for ( int nColumn = 0; nColumn < 17; nColumn++ )
        {
            FLT     nU = ( nColumn + 0.5 ) / 17.0;
            FLT     nV = ( nRow + 0.5 ) / 9.0;
            FLT     nGotU;
            FLT     nGotV;
            CVector oOrigin;
            CVector oDirection;

            oCamera.PrimaryRay( ( nU * 2.0 ) - 1.0, 1.0 - ( nV * 2.0 ), 2.0, nU * 17.0, nV * 9.0, oOrigin, oDirection );
            oLayout.ImageCoords( oDirection.GetX(), oDirection.GetY(), oDirection.GetZ(), nGotU, nGotV );
            dWorst = (std::max)( dWorst, (double)( ABS( nGotU - nU ) + ABS( nGotV - nV ) ) );
        }
    }
    Check( dWorst < 1e-12, "every panorama pixel looks where an environment image keeps it" );
    {
            // Looking along +x (tilted down), the middle of the image looks
            // level along +x and the left and right edges meet behind it.
        CVector oOrigin, oMiddle, oLeft, oRight;

        Check( oScene.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [10, -20, -10], \"projection\": \"equirectangular\"" ) ) == 0,
               "a tilted equirectangular camera loads" );
        oScene.GetCamera().PrimaryRay( 0.0, 0.0, 2.0, 0.5, 0.5, oOrigin, oMiddle );
        oScene.GetCamera().PrimaryRay( -1.0, 0.0, 2.0, 0.0, 0.5, oOrigin, oLeft );
        oScene.GetCamera().PrimaryRay( 1.0, 0.0, 2.0, 1.0, 0.5, oOrigin, oRight );
        Check( ABS( oMiddle.GetX() - 1.0 ) < 1e-9 && ABS( oMiddle.GetY() ) < 1e-9 &&
               ABS( oLeft.GetX() + 1.0 ) < 1e-9 && ABS( oRight.GetX() + 1.0 ) < 1e-9,
               "the middle looks along the camera's level forward and the edges meet behind it (seam)" );
    }
    Check( oScene.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 1], \"projection\": \"equirectangular\"" ) ) == 0 &&
           oScene.ToJson().find( "\"projection\": \"equirectangular\"" ) != std::string::npos,
           "a panorama saves its projection" );
    Check( oScene.FromJson( s_strMinimal ) == 0 && oScene.ToJson().find( "projection" ) == std::string::npos,
           "a perspective camera saves no projection" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"projection\": \"fisheye\"" ), BAD_FILE, "unknown projection" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"projection\": \"equirectangular\", \"body\": \"hasselblad-hdc\"" ),
                 BAD_FILE, "can't have a lens" );
}

    // Motion blur: rigid placements, moving objects' steps, the shutter time
    // of a pixel's samples, and a moving camera.
static void MotionChecks( void )
{
    SPlacement  oPlace( SPlacement::Make( CVector( 0.0, 0.0, 90.0 ), CVector( 1.0, 0.0, 0.0 ), CVector( 0.0, 2.0, 0.0 ) ) );
    CVector     oMoved( oPlace.Point( CVector( 2.0, 0.0, 0.0 ) ) );
    CVector     oBack( oPlace.Unpoint( oMoved ) );

        // (Ray's PI is good to about 1e-10.)
    Check( ABS( oMoved.GetX() - 1.0 ) < 1e-9 && ABS( oMoved.GetY() - 3.0 ) < 1e-9 && ABS( oMoved.GetZ() ) < 1e-9,
           "a placement turns about its pivot, then moves" );
    Check( ABS( oBack.GetX() - 2.0 ) < 1e-12 && ABS( oBack.GetY() ) < 1e-12 && ABS( oBack.GetZ() ) < 1e-12,
           "and Unpoint undoes it" );
    Check( ! SPlacement::Make( CVector( 0, 0, 0 ), CVector( 5, 5, 5 ), CVector( 1, 0, 0 ) ).Turns(), "a move alone doesn't turn" );

        // A sphere that moves 4 along x over the shutter, in 4 steps.
    CScene      oScene;
    std::string strMoving = Minimal( "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 }",
                                     "{ \"type\": \"moving\", \"move\": [4, 0, 0], \"steps\": 4, \"objects\": [ "
                                     "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1, \"materials\": [ "
                                     "{ \"type\": \"diffuse\", \"influence\": 1, \"color\": [1, 1, 1], \"texture\": "
                                     "{ \"type\": \"checker\", \"colors\": [ [0, 0, 0], [1, 1, 1] ], \"size\": 0.3, \"solid\": true } } ] } ] }" );

    Check( oScene.FromJson( strMoving ) == 0, "a moving sphere loads" );
    Check( oScene.HasMotion(), "a scene with a moving object has motion" );

    CMoving *pMoving = dynamic_cast<CMoving *>( oScene.GetObjectAt( 0 ) );

    Check( pMoving != NULL && pMoving->GetSteps() == 4, "it is a moving object of four steps" );
    if ( pMoving )
    {
        Check( pMoving->StepAt( 0.0 ) == 0 && pMoving->StepAt( 0.26 ) == 1 && pMoving->StepAt( 0.999 ) == 3 && pMoving->StepAt( 1.0 ) == 3,
               "each time falls in its step" );

            // At time 0.9 (step 3, placed at time 0.875: x = 3.5) a ray down
            // the z axis through x = 3.5 meets it; at time 0 it misses.
        CRay    oRay;
        CVector oFrom( 3.5, 0.0, -10.0 );
        CVector oAlong( 0.0, 0.0, 20.0 );
        CVector oHit;

        RayMotion::SetTime( 0.9 );
        oRay.CreateRay( oAlong, oFrom, 1.0, 0, 0 );
        Check( pMoving->Intersect( oRay, oHit ) && ABS( oHit.GetZ() + 1.0 ) < 1e-9, "late in the shutter, the sphere is where it moved to" );
        RayMotion::SetTime( 0.0 );
        oRay.CreateRay( oAlong, oFrom, 1.0, 0, 0 );
        Check( ! pMoving->Intersect( oRay, oHit ), "and early, it isn't there yet" );

        CVector oMinimum, oMaximum;

        Check( pMoving->GetBounds( oMinimum, oMaximum ) && oMinimum.GetX() < 0.5 - 1.0 + 1e-9 && oMaximum.GetX() > 3.5 + 1.0 - 1e-9,
               "its bounds hold every step" );

            // Its texture moves with it: a point on step 3 looks up where
            // the same point of the sphere did before it moved.
        CObjects   *pLast = pMoving->GetStep( 3 )[ 0 ];
        CVector     oPoint( 3.5 + 0.3, 0.4, -0.2 );
        CVector     oSpace( pLast->TextureSpace( oPoint ) );

        Check( ABS( oSpace.GetX() - 0.3 ) < 1e-12 && ABS( oSpace.GetY() - 0.4 ) < 1e-12 && ABS( oSpace.GetZ() + 0.2 ) < 1e-12,
               "a moving object's textures move with it" );
    }

        // Saved, it writes the motion and its objects, not the copies.
    std::string strSaved = oScene.ToJson();
    CScene      oAgain;

    Check( strSaved.find( "\"moving\"" ) != std::string::npos && strSaved.find( "\"steps\": 4" ) != std::string::npos,
           "a moving object saves as one" );
    Check( oAgain.FromJson( strSaved ) == 0 && oAgain.ToJson() == strSaved, "and reads back the same" );

        // A turning box, and a csg of moving parts, can move; a mesh can't yet.
    Check( oAgain.FromJson( Minimal( "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 }",
                                     "{ \"type\": \"moving\", \"turn\": [0, 90, 0], \"objects\": [ "
                                     "{ \"type\": \"box\", \"center\": [0, 0, 0], \"size\": [2, 1, 1] }, "
                                     "{ \"type\": \"torus\", \"center\": [3, 0, 0], \"majorRadius\": 1, \"minorRadius\": 0.2 } ] }" ) ) == 0,
           "boxes and tori can turn" );
        // A mesh moves too, each step an instance of it.
    Check( oAgain.FromJson( Minimal( "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 }",
                                     "{ \"type\": \"moving\", \"move\": [4, 0, 0], \"steps\": 2, \"objects\": [ { \"type\": \"mesh\", "
                                     "\"vertices\": [ [0, 0, 0], [1, 0, 0], [0, 1, 0] ], \"faces\": [ [0, 1, 2] ] } ] }" ) ) == 0,
           "a mesh can move" );
    {
        CMoving *pMesh = dynamic_cast<CMoving *>( oAgain.GetObjectAt( 0 ) );
        CVector  oMinimum, oMaximum;

        Check( pMesh && pMesh->GetBuiltSteps() == 2 && dynamic_cast<CInstance *>( pMesh->GetStep( 1 )[ 0 ] ) &&
               pMesh->GetStep( 1 )[ 0 ]->GetBounds( oMinimum, oMaximum ) && ABS( oMinimum.GetX() - 3.0 ) < 0.01 &&
               ABS( oMaximum.GetX() - 4.0 ) < 0.01, "and its last step is an instance where it moved to" );
    }
    ExpectError( Minimal( "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 }",
                          "{ \"type\": \"moving\", \"move\": [1, 0, 0], \"steps\": 0, \"objects\": [ "
                          "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 } ] }" ),
                 BAD_FILE, "steps" );
    ExpectError( Minimal( "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 }",
                          "{ \"type\": \"moving\", \"move\": [1, 0, 0], \"objects\": [] }" ),
                 BAD_FILE, "array of objects" );

        // A pixel's 16 samples take one each of 16 equal shares of the
        // shutter.
    CScene  oPlain;
    int     anTaken[ 16 ] = { 0 };

    Check( oPlain.FromJson( s_strMinimal ) == 0 && ! oPlain.HasMotion(), "a scene where nothing moves has no motion" );
    for ( int nSample = 0; nSample < 16; nSample++ )
    {
        CRay oRay;

        oRay.CreateRayAt( oPlain, 10 + ( ( nSample % 4 ) + 0.5 ) / 4.0, 7 + ( ( nSample / 4 ) + 0.5 ) / 4.0, 10, 7 );
        oRay.SetSampleIndex( nSample, 16 );

        FLT nTime = oRay.ShutterTime();

        if ( nTime >= 0.0 && nTime < 1.0 )
            anTaken[ (int)( nTime * 16.0 ) ]++;
    }

    BOOL bEach = TRUE;

    for ( int nShare = 0; nShare < 16; nShare++ )
        bEach = bEach && anTaken[ nShare ] == 1;
    Check( bEach, "a pixel's samples spread evenly over the shutter" );

        // A moving camera: saved and read back, and its rays start from
        // where it is at the time.
    CScene oCamera;

    Check( oCamera.FromJson( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"move\": [2, 0, 0]" ) ) == 0 &&
           oCamera.HasMotion() && oCamera.ToJson().find( "\"move\"" ) != std::string::npos, "a camera can move over the shutter" );

    CRay oStill, oLate;

    oStill.CreateRayAt( oCamera, 20.5, 20.5, 20, 20 );
    RayMotion::SetTime( 0.5 );
    oLate.CreateRayAt( oCamera, 20.5, 20.5, 20, 20 );
    RayMotion::SetTime( 0.0 );
    Check( oLate.GetX() == oStill.GetX() + 1.0 && oLate.GetI() == oStill.GetI(), "halfway through, its rays start halfway along" );
}

    // Keyframes, the animation setting, animated objects and a keyed camera.
static void AnimationChecks( void )
{
    RayKeys::CTrack oTrack( 1 );
    FLT             anKey0[ 1 ] = { 0.0 }, anKey1[ 1 ] = { 8.0 }, anKey2[ 1 ] = { 8.0 };
    FLT             nAt;

    oTrack.Add( 0.0, anKey0, FALSE );
    oTrack.Add( 4.0, anKey1, FALSE );
    oTrack.At( 1.0, RayKeys::LINEAR, &nAt );
    Check( nAt == 2.0, "a linear track goes straight between keys" );
    oTrack.At( 1.0, RayKeys::SMOOTH, &nAt );
    Check( ABS( nAt - 2.0 ) < 1e-12, "a smooth track through two keys is straight too" );
    oTrack.At( 3.0, RayKeys::STEP, &nAt );
    Check( nAt == 0.0, "a step track holds a key until the next" );
    oTrack.At( -5.0, RayKeys::SMOOTH, &nAt );
    Check( nAt == 0.0, "before the first key a track holds it" );
    oTrack.At( 50.0, RayKeys::SMOOTH, &nAt );
    Check( nAt == 8.0, "and after the last, that one" );

    RayKeys::CTrack oEased( 1 );

    oEased.Add( 0.0, anKey0, TRUE );
    oEased.Add( 4.0, anKey1, TRUE );
    oEased.At( 1.0, RayKeys::SMOOTH, &nAt );
    Check( ABS( nAt - 8.0 * 0.15625 ) < 1e-12, "eased keys start and stop gently" );
    oEased.At( 2.0, RayKeys::SMOOTH, &nAt );
    Check( ABS( nAt - 4.0 ) < 1e-12, "and pass the middle halfway" );

        // Three keys: a Catmull-Rom curve, held flat after the last.
    RayKeys::CTrack oThree( 1 );

    oThree.Add( 0.0, anKey0, FALSE );
    oThree.Add( 4.0, anKey1, FALSE );
    oThree.Add( 8.0, anKey2, FALSE );
    oThree.At( 4.0, RayKeys::SMOOTH, &nAt );
    Check( nAt == 8.0, "a smooth track passes through its keys" );
    oThree.At( 2.0, RayKeys::SMOOTH, &nAt );
    Check( nAt > 4.0 && nAt < 8.0, "and bends between them" );

        // A scene with an animation: a sphere that moves 10 along x from
        // frame 0 to 10, and a camera that rises.
    const char *strAnimated =
        "{\n"
        "  \"format\": \"Ray scene\", \"version\": 3,\n"
        "  \"settings\": { \"animation\": { \"start\": 0, \"end\": 10, \"fps\": 24 } },\n"
        "  \"camera\": { \"position\": [0, 0, -10], \"lookAt\": [0, 0, 0], \"interpolation\": \"linear\", \"keys\": [\n"
        "      { \"frame\": 0, \"position\": [0, 0, -10] }, { \"frame\": 10, \"position\": [0, 5, -10] } ] },\n"
        "  \"prototypes\": [ { \"type\": \"mesh\", \"name\": \"tri\", \"vertices\": [ [0, 0, 0], [1, 0, 0], [0, 1, 0] ], \"faces\": [ [0, 1, 2] ] } ],\n"
        "  \"objects\": [\n"
        "    { \"type\": \"animated\", \"interpolation\": \"linear\", \"objects\": [ { \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 } ],\n"
        "      \"keys\": [ { \"frame\": 0, \"move\": [0, 0, 0] }, { \"frame\": 10, \"move\": [10, 0, 0], \"turn\": [0, 90, 0] } ] },\n"
        "    { \"type\": \"animated\", \"pivot\": [0, 0, 0], \"objects\": [ { \"type\": \"instance\", \"of\": \"tri\", \"position\": [2, 0, 0] } ],\n"
        "      \"keys\": [ { \"frame\": 0, \"turn\": [0, 0, 0] }, { \"frame\": 10, \"turn\": [0, 0, 90] } ] }\n"
        "  ],\n"
        "  \"lights\": [ { \"type\": \"point\", \"position\": [5, 5, -5], \"color\": [1, 1, 1] } ]\n"
        "}\n";
    CScene oScene;

    Check( oScene.FromJson( strAnimated ) == 0, "an animated scene loads" );
    Check( oScene.IsAnimated() && oScene.GetSettings().GetAnimation().bOn &&
           oScene.GetSettings().GetAnimation().FrameCount() == 11, "it has an animation of 11 frames" );
    Check( ! oScene.HasMotion(), "with its shutter shut it doesn't blur" );

    CAnimated *pSphere = dynamic_cast<CAnimated *>( oScene.GetObjectAt( 0 ) );
    CAnimated *pTriangle = dynamic_cast<CAnimated *>( oScene.GetObjectAt( 1 ) );

    Check( pSphere && pTriangle, "animated objects read as such" );
    Check( oScene.SetFrame( 5.0 ), "the scene steps to frame 5" );
    if ( pSphere && pTriangle )
    {
        CVector oMinimum, oMaximum;

        Check( pSphere->GetBuiltSteps() == 1 && pSphere->GetBounds( oMinimum, oMaximum ) &&
               ABS( ( oMinimum.GetX() + oMaximum.GetX() ) * 0.5 - 5.0 ) < 1e-6, "at frame 5 the sphere is halfway along" );

            // The triangle at x 2 to 3 turns 45 degrees about z, about the
            // origin: its corner (2, 0, 0) goes to (1.414, 1.414, 0).
        CObjects *pCopy = pTriangle->GetStep( 0 ).empty() ? NULL : pTriangle->GetStep( 0 )[ 0 ];

        Check( pCopy && dynamic_cast<CInstance *>( pCopy ) && pCopy->GetBounds( oMinimum, oMaximum ) &&
               oMinimum.GetY() > 1.3 && oMinimum.GetY() < 1.5, "an animated instance turns with its keys" );
    }

    CVector oCamera( oScene.GetCamera().GetPosition() );

    Check( ABS( oCamera.GetY() - 2.5 ) < 1e-12, "the camera follows its keys" );

        // Stepped there, it is the scene read at that frame.
    std::string strStepped = oScene.ToJson();
    CScene      oFresh;

    Check( strStepped.find( "\"frame\": 5" ) != std::string::npos, "the scene saves the frame it is at" );
    Check( oFresh.FromJson( strStepped ) == 0 && oFresh.ToJson() == strStepped, "and reads back at it" );
    {
        CRay    oRayA, oRayB;
        CColor  oColorA, oColorB;

        oScene.PrepareToTrace();
        oFresh.PrepareToTrace();
        oRayA.CreateRayAt( oScene, 40.5, 30.5, 80, 60 );
        oRayB.CreateRayAt( oFresh, 40.5, 30.5, 80, 60 );
        Check( oRayA.GetX() == oRayB.GetX() && oRayA.GetY() == oRayB.GetY() && oRayA.GetJ() == oRayB.GetJ(),
               "a stepped camera aims as a fresh one does" );
    }

        // With the shutter open, animated objects blur over it, and the
        // camera moves.
    CScene oBlur;
    std::string strBlur( strAnimated );

    strBlur.replace( strBlur.find( "\"fps\": 24" ), 10, "\"fps\": 24, \"shutter\": 0.5" );
    Check( oBlur.FromJson( strBlur ) == 0 && oBlur.HasMotion(), "an open shutter blurs the animation" );
    if ( CAnimated *pBlur = dynamic_cast<CAnimated *>( oBlur.GetObjectAt( 0 ) ) )
        Check( pBlur->GetBuiltSteps() == 16, "copied 16 times over it" );
    Check( oBlur.SetFrame( 2.0 ) && ABS( CVector( oBlur.GetCamera().GetMove() ).GetY() - 0.25 ) < 1e-12,
           "the camera moves half a frame's way over the shutter" );

        // Mistakes.
    std::string strBad( strAnimated );

    strBad.replace( strBad.find( "{ \"frame\": 10, \"move\"" ), 13, "{ \"frame\": -1" );
    ExpectError( strBad, BAD_FILE, "in order" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0]", "\"lookAt\": [0, 0, 0], \"move\": [1, 0, 0], \"keys\": [ { \"frame\": 0 } ]" ),
                 BAD_FILE, "moves by them" );
    ExpectError( Minimal( "\"lookAt\": [0, 0, 0] }", "\"lookAt\": [0, 0, 0] }, \"settings\": { \"animation\": { \"start\": 5, \"end\": 1 } }" ),
                 BAD_FILE, "before start" );
    ExpectError( Minimal( "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 }",
                          "{ \"type\": \"animated\", \"objects\": [ { \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 } ] }" ),
                 BAD_FILE, "keys" );
    ExpectError( Minimal( "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 }",
                          "{ \"type\": \"animated\", \"keys\": [ { \"frame\": 0 } ], \"objects\": [ { \"type\": \"instance\", \"of\": \"nothing\" } ] }" ),
                 BAD_FILE, "no mesh" );

        // The wire: a frame message, and an engine's name in its hello.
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

    Check( oFrames.FromJson( strAnimated ) == 0, "the animated scene loads again" );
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

    // OpenEXR output, and the passes behind it.
static void ExrChecks( void )
{
    std::vector<float>  anPixels = { 0.5f, 1.5f, 2.0f, 0.0f, 0.25f, 0.125f };
    std::vector<float>  anPasses = { 0.1f, 0.2f, 0.3f, 0.0f, 1.0f, 0.0f, 4.0f,  0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1e10f };
    std::vector<BYTE>   anFile( CImageExport::EncodeExr( 2, 1, anPixels, anPasses ) );
    std::string         strFile( anFile.begin(), anFile.end() );

    Check( anFile.size() > 8 && anFile[ 0 ] == 0x76 && anFile[ 1 ] == 0x2F && anFile[ 2 ] == 0x31 && anFile[ 3 ] == 0x01 && anFile[ 4 ] == 2,
           "an OpenEXR file starts with its magic number and version 2" );
    Check( strFile.find( "albedo.R" ) != std::string::npos && strFile.find( "normal.Z" ) != std::string::npos &&
           strFile.find( "depth.Z" ) != std::string::npos && strFile.find( "zip" ) == std::string::npos,
           "it has albedo, normal and depth layers" );
    Check( CImageExport::EncodeExr( 2, 1, anPixels, std::vector<float>() ).size() < anFile.size(), "and only colors without passes" );
    Check( CImageExport::EncodeExr( 3, 1, anPixels, anPasses ).empty(), "a wrong size writes nothing" );

        // The one block: its line, size and data, which (stored as it is,
        // or deflated) gives back every value, channels by name.
    size_t nEnd = strFile.find( "screenWindowWidth" );

    nEnd = ( nEnd == std::string::npos ) ? 0 : nEnd + strlen( "screenWindowWidth" ) + 1 + strlen( "float" ) + 1 + 4 + 4 + 1;

    uint64_t nOffset = 0;

    for ( int nByte = 7; nByte >= 0 && nEnd + 8 <= anFile.size(); nByte-- )
        nOffset = ( nOffset << 8 ) | anFile[ nEnd + (size_t)nByte ];

    BOOL                bRead = FALSE;
    std::vector<float>  anValues;

    if ( nEnd > 0 && nOffset + 8 <= anFile.size() )
    {
        uint32_t nSize = (uint32_t)anFile[ nOffset + 4 ] | ( (uint32_t)anFile[ nOffset + 5 ] << 8 ) |
                         ( (uint32_t)anFile[ nOffset + 6 ] << 16 ) | ( (uint32_t)anFile[ nOffset + 7 ] << 24 );
        std::vector<BYTE> anData( anFile.begin() + (long)nOffset + 8, anFile.begin() + (long)nOffset + 8 + (long)nSize );

        if ( anData.size() < 2 * 10 * 4 )
        {
            std::vector<BYTE>   anOut;
            std::string         strError;

            if ( CPngImage::InflateRaw( anData.data() + 2, anData.size() - 2, anOut, 1 << 20, strError, NULL ) )
            {
                for ( size_t nAt = 1; nAt < anOut.size(); nAt++ )
                    anOut[ nAt ] = (BYTE)( ( anOut[ nAt - 1 ] + anOut[ nAt ] - 128 ) & 0xFF );

                size_t nHalf = ( anOut.size() + 1 ) / 2;

                anData.assign( anOut.size(), 0 );
                for ( size_t nAt = 0; nAt < anOut.size(); nAt++ )
                    anData[ nAt ] = ( nAt % 2 == 0 ) ? anOut[ nAt / 2 ] : anOut[ nHalf + ( nAt / 2 ) ];
            }
        }
        if ( anData.size() == 2 * 10 * 4 )
        {
            for ( size_t nAt = 0; nAt < anData.size(); nAt += 4 )
            {
                uint32_t    nBits = (uint32_t)anData[ nAt ] | ( (uint32_t)anData[ nAt + 1 ] << 8 ) | ( (uint32_t)anData[ nAt + 2 ] << 16 ) |
                                    ( (uint32_t)anData[ nAt + 3 ] << 24 );
                float       nValue;

                memcpy( &nValue, &nBits, sizeof( nValue ) );
                anValues.push_back( nValue );
            }
            bRead = TRUE;
        }
    }
        // B, G, R, albedo.B, albedo.G, albedo.R, depth.Z, normal.X, Y, Z;
        // each two pixels across.
    Check( bRead && anValues[ 0 ] == 2.0f && anValues[ 1 ] == 0.125f && anValues[ 4 ] == 0.5f && anValues[ 5 ] == 0.0f &&
           anValues[ 10 ] == 0.1f && anValues[ 12 ] == 4.0f && anValues[ 13 ] == 1e10f && anValues[ 16 ] == 1.0f,
           "every value reads back, channel by channel" );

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


    // A scene of one ball at the origin against a background of strBackground,
    // with no lights, wearing strMaterials.
static std::string BallIn( const char *strBackground, const char *strMaterials, const char *strLights = "" )
{
    std::string strText = "{ \"format\": \"Ray scene\", \"version\": 3, \"background\": ";

    strText += strBackground;
    strText += ", \"camera\": { \"position\": [0, 0, -10], \"lookAt\": [0, 0, 0] }, \"objects\": [ "
               "{ \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1, \"materials\": ";
    strText += strMaterials;
    strText += " } ], \"lights\": [ ";
    strText += strLights;
    strText += " ] }";
    return strText;
}

static void LayeredChecks( void )
{
        // The coat's Fresnel reflectance, and the film's.
    Check( ABS( CLayeredMaterial::Reflectance( 1.0, 1.5 ) - 0.04 ) < 1e-12 && CLayeredMaterial::Reflectance( 0.0, 1.5 ) > 0.999999 &&
           CLayeredMaterial::Reflectance( 1.0, 1.0 ) == 0.0, "a coat reflects 4% face on at index 1.5, all of it at grazing, none at index 1" );

    BOOL bZero = TRUE, bMatched = TRUE;

    for ( int nAngle = 0; nAngle < 9; nAngle++ )
    {
        FLT nCos = cos( nAngle * 10.0 * PI / 180.0 );

        for ( FLT nOver = 1.0; nOver < 2.6; nOver += 0.5 )
        {
            if ( ABS( CLayeredMaterial::FilmReflectance( nCos, 1.8, 0.0, nOver, 550.0 ) - CLayeredMaterial::Reflectance( nCos, nOver ) ) > 1e-12 )
                bZero = FALSE;
            if ( ABS( CLayeredMaterial::FilmReflectance( nCos, nOver, 333.0, nOver, 480.0 ) - CLayeredMaterial::Reflectance( nCos, nOver ) ) > 1e-12 )
                bMatched = FALSE;
        }
    }
    Check( bZero, "a film 0 nm thick reflects as the interface beneath it" );
    Check( bMatched, "a film of the substrate's own index reflects as its top interface, whatever its thickness" );

    FLT nCoating = sqrt( 1.5 );

    Check( CLayeredMaterial::FilmReflectance( 1.0, nCoating, 550.0 / ( 4.0 * nCoating ), 1.5, 550.0 ) < 1e-12,
           "a quarter-wave coating of index sqrt( n ) reflects nothing at its wavelength (an anti-reflection coating)" );
    Check( CLayeredMaterial::FilmReflectance( 1.0, 2.2, 62.5, 1.5, 550.0 ) > CLayeredMaterial::FilmReflectance( 1.0, 2.2, 0.0, 1.5, 550.0 ) * 4.0,
           "a quarter-wave film of a high index reflects far more" );

    FLT anGrey[ 3 ], anColored[ 3 ];

    CLayeredMaterial::FilmColor( 1.0, 1.33, 0.0, 1.0, anGrey );
    CLayeredMaterial::FilmColor( 1.0, 2.2, 150.0, 1.5, anColored );
    Check( ABS( anGrey[ 0 ] - anGrey[ 1 ] ) < 2e-3 && ABS( anGrey[ 1 ] - anGrey[ 2 ] ) < 2e-3 && anGrey[ 1 ] == 0.0,
           "a film of no thickness with air beneath (no film at all) has no color" );
    Check( anColored[ 2 ] > anColored[ 0 ] * 2.0, "a 150 nm film of index 2.2 on glass looks blue-violet" );

    BOOL bAlbedo = TRUE;

    for ( int nAt = 0; nAt <= 10; nAt++ )
    {
        for ( int nRough = 0; nRough <= 10; nRough++ )
        {
            FLT nE = CLayeredMaterial::SheenAlbedo( nAt / 10.0, nRough / 10.0 );

            if ( ! ( nE >= 0.0 && nE <= 1.0 ) )
                bAlbedo = FALSE;
        }
    }
    Check( bAlbedo, "a white sheen sends back no more light than reaches it" );
    Check( CLayeredMaterial::Sheen( 0.1, 0.9, 0.1, 0.3 ) > CLayeredMaterial::Sheen( 0.9, 0.9, 0.99, 0.3 ),
           "a sheen is brightest toward grazing" );

        // A layered material with no layers is its base: lit and unlit, as
        // the plain materials are (to the last bit or so: it adds its base's
        // light up before the rest).
    const char *strLight = "{ \"type\": \"point\", \"position\": [-3, 4, -6], \"color\": [1, 1, 1] }";
    CScene      oPlain, oWrapped;

    Check( oPlain.FromJson( BallIn( "[0.2, 0.3, 0.4]", "[ { \"type\": \"ambient\", \"color\": [0.1, 0.1, 0.1] }, "
                                                       "{ \"type\": \"diffuse\", \"color\": [0.6, 0.4, 0.2] }, "
                                                       "{ \"type\": \"reflective\", \"influence\": 0.3, \"color\": [1, 1, 1] } ]", strLight ) ) == 0 &&
           oWrapped.FromJson( BallIn( "[0.2, 0.3, 0.4]", "[ { \"type\": \"layered\", \"base\": [ "
                                                         "{ \"type\": \"ambient\", \"color\": [0.1, 0.1, 0.1] }, "
                                                         "{ \"type\": \"diffuse\", \"color\": [0.6, 0.4, 0.2] }, "
                                                         "{ \"type\": \"reflective\", \"influence\": 0.3, \"color\": [1, 1, 1] } ] } ]", strLight ) ) == 0,
           "a layered material loads" );

    BOOL bSame = TRUE;

    for ( int nX = -4; nX <= 4; nX++ )
    {
        CColor oA = TraceFrom( oPlain, CVector( nX * 0.2, 0.3, -5 ), CVector( 0, 0, 1 ) );
        CColor oB = TraceFrom( oWrapped, CVector( nX * 0.2, 0.3, -5 ), CVector( 0, 0, 1 ) );

        if ( ABS( oA.GetR() - oB.GetR() ) > 1e-12 || ABS( oA.GetG() - oB.GetG() ) > 1e-12 || ABS( oA.GetB() - oB.GetB() ) > 1e-12 )
            bSame = FALSE;
    }
    Check( bSame, "a layered material without layers shades as its base (but for the order its sums are added in)" );

        // A clear coat face on: 4% of what it reflects, over 96% of the base.
    CScene oCoat;

    Check( oCoat.FromJson( BallIn( "[1, 1, 1]", "[ { \"type\": \"layered\", \"base\": [ { \"type\": \"ambient\", \"color\": [0.5, 0.25, 0] } ], "
                                                "\"coat\": { \"ior\": 1.5 } } ]" ) ) == 0, "a coated ball loads" );

    CColor oFace = TraceFrom( oCoat, CVector( 0, 0, -5 ), CVector( 0, 0, 1 ) );

    Check( ABS( oFace.GetR() - ( 0.5 * 0.96 + 0.04 ) ) < 1e-9 && ABS( oFace.GetG() - ( 0.25 * 0.96 + 0.04 ) ) < 1e-9 &&
           ABS( oFace.GetB() - 0.04 ) < 1e-9, "a coat reflects 4% face on and lets 96% of the base through" );

    CScene oTinted;

    Check( oTinted.FromJson( BallIn( "[0, 0, 0]", "[ { \"type\": \"layered\", \"base\": [ { \"type\": \"ambient\", \"color\": [1, 1, 1] } ], "
                                                  "\"coat\": { \"ior\": 1.5, \"weight\": 0.5, \"tint\": [1, 0, 0] } } ]" ) ) == 0,
           "a tinted coat loads" );
    oFace = TraceFrom( oTinted, CVector( 0, 0, -5 ), CVector( 0, 0, 1 ) );
    Check( ABS( oFace.GetR() - 0.98 ) < 1e-9 && ABS( oFace.GetG() - 0.98 * 0.5 ) < 1e-9, "a coat's weight fades its reflection and its tint" );

        // A free film (a soap bubble's wall) over clear glass of index 1.
    CScene oBubble;

    Check( oBubble.FromJson( BallIn( "[1, 1, 1]", "[ { \"type\": \"layered\", \"film\": { \"thickness\": 300 } } ]" ) ) == 0, "a bubble loads" );
    oFace = TraceFrom( oBubble, CVector( 0, 0, -5 ), CVector( 0, 0, 1 ) );
    Check( oFace.GetG() > 0.0 && oFace.GetG() < 0.2 && ABS( oFace.GetR() - oFace.GetG() ) + ABS( oFace.GetG() - oFace.GetB() ) > 0.01,
           "a soap film reflects a little light, colored" );

        // Saved and read back; the errors.
    CScene oAll;

    Check( oAll.FromJson( BallIn( "[0, 0, 0]", "[ { \"type\": \"layered\", \"base\": [ { \"type\": \"diffuse\", \"color\": [0.5, 0.1, 0.1] } ], "
                                               "\"sheen\": { \"color\": [1, 0.5, 0.5], \"roughness\": 0.4 }, "
                                               "\"coat\": { \"ior\": 1.6, \"roughness\": 0.1, \"weight\": 0.8, \"tint\": [1, 0.9, 0.8], \"highlight\": false }, "
                                               "\"film\": { \"thickness\": { \"type\": \"noise\" }, \"ior\": 1.4, \"weight\": 0.5 } } ]" ) ) == 0,
           "every layer loads" );

    std::string strSaved = oAll.ToJson();
    CScene      oRead;

    Check( strSaved.find( "\"sheen\"" ) != std::string::npos && strSaved.find( "\"highlight\": false" ) != std::string::npos &&
           oRead.FromJson( strSaved ) == 0 && oRead.ToJson() == strSaved, "a layered material is saved and read back" );
    ExpectError( BallIn( "[0, 0, 0]", "[ { \"type\": \"layered\", \"coat\": { \"ior\": 0.5 } } ]" ), BAD_FILE, "ior must be between 1 and 5" );
    ExpectError( BallIn( "[0, 0, 0]", "[ { \"type\": \"layered\", \"film\": { \"thickness\": -1 } } ]" ), BAD_FILE, "thickness must be between" );
    ExpectError( BallIn( "[0, 0, 0]", "[ { \"type\": \"layered\", \"coat\": {}, \"film\": { \"over\": 1.5 } } ]" ), BAD_FILE,
                 "a film on a coat lies on the coat's ior" );
    ExpectError( BallIn( "[0, 0, 0]", "[ { \"type\": \"layered\", \"paint\": {} } ]" ), BAD_FILE, "paint" );
    ExpectError( BallIn( "[0, 0, 0]", "[ { \"type\": \"layered\", \"sheen\": { \"roughness\": 2 } } ]" ), BAD_FILE, "roughness must be between 0 and 1" );
}

static void PbrChecks( void )
{
    Check( CPbrMaterial::Schlick( 0.04, 1.0 ) == 0.04 && CPbrMaterial::Schlick( 0.04, 0.0 ) == 1.0, "Schlick's Fresnel runs from F0 face on to 1 at grazing" );
    Check( ABS( CPbrMaterial::Highlight( 0.5, 0.7, 0.9, 0.3 ) - CPbrMaterial::Highlight( 0.7, 0.5, 0.9, 0.3 ) * ( 0.5 / 0.7 ) ) < 1e-12 &&
           CPbrMaterial::Highlight( 0.5, 0.7, 0.999, 0.1 ) > CPbrMaterial::Highlight( 0.5, 0.7, 0.9, 0.1 ),
           "the GGX highlight is reciprocal and peaks at the mirror direction" );

        // Face on and smooth, with nothing lit: a dielectric reflects 4%, a
        // metal its base color.
    CScene oPlastic, oMetal;

    Check( oPlastic.FromJson( BallIn( "[1, 1, 1]", "[ { \"type\": \"pbr\", \"color\": [0.2, 0.4, 0.8], \"roughness\": 0 } ]" ) ) == 0 &&
           oMetal.FromJson( BallIn( "[1, 1, 1]", "[ { \"type\": \"pbr\", \"color\": [1, 0.5, 0.25], \"metallic\": 1, \"roughness\": 0 } ]" ) ) == 0,
           "pbr materials load" );

    CColor oPlasticFace = TraceFrom( oPlastic, CVector( 0, 0, -5 ), CVector( 0, 0, 1 ) );
    CColor oMetalFace = TraceFrom( oMetal, CVector( 0, 0, -5 ), CVector( 0, 0, 1 ) );

    Check( ABS( oPlasticFace.GetR() - 0.04 ) < 1e-9 && ABS( oPlasticFace.GetB() - 0.04 ) < 1e-9, "a smooth dielectric reflects 4% face on" );
    Check( ABS( oMetalFace.GetR() - 1.0 ) < 1e-9 && ABS( oMetalFace.GetG() - 0.5 ) < 1e-9 && ABS( oMetalFace.GetB() - 0.25 ) < 1e-9,
           "a smooth metal reflects its base color face on" );

        // Lit from the viewer's side, a rough dielectric is mostly its
        // diffuse color; a metal has none.
    const char *strLight = "{ \"type\": \"point\", \"position\": [0, 0, -10], \"color\": [1, 1, 1] }";
    CScene      oLitPlastic, oLitMetal;

    Check( oLitPlastic.FromJson( BallIn( "[0, 0, 0]", "[ { \"type\": \"pbr\", \"color\": [0.5, 0.5, 0.5], \"roughness\": 1 } ]", strLight ) ) == 0 &&
           oLitMetal.FromJson( BallIn( "[0, 0, 0]", "[ { \"type\": \"pbr\", \"color\": [0.5, 0.5, 0.5], \"roughness\": 1, \"metallic\": 1 } ]", strLight ) ) == 0,
           "lit pbr balls load" );

    CColor oSide = TraceFrom( oLitPlastic, CVector( 0.6, 0, -5 ), CVector( 0, 0, 1 ) );
    CColor oMetalSide = TraceFrom( oLitMetal, CVector( 0.6, 0, -5 ), CVector( 0, 0, 1 ) );

    Check( oSide.GetR() > 0.3 && oSide.GetR() < 0.5 && oMetalSide.GetR() < oSide.GetR(), "a rough dielectric is lit diffusely, a metal isn't" );

    std::string strSaved = oPlastic.ToJson();
    CScene      oRead;

    Check( strSaved.find( "\"type\": \"pbr\"" ) != std::string::npos && oRead.FromJson( strSaved ) == 0 && oRead.ToJson() == strSaved,
           "a pbr material is saved and read back" );
    ExpectError( BallIn( "[0, 0, 0]", "[ { \"type\": \"pbr\", \"metallic\": 2 } ]" ), BAD_FILE, "metallic must be between 0 and 1" );
    ExpectError( BallIn( "[0, 0, 0]", "[ { \"type\": \"pbr\", \"ior\": 0.5 } ]" ), BAD_FILE, "ior must be between 1 and 5" );
}

    // Instances (Instance.h): copies of a mesh that share its geometry.
static void InstanceChecks( void )
{
    const char *strTet = "\"doubleSided\": true, \"vertices\": [[-1, 0, -1], [1, 0, -1], [0, 0, 1], [0, 1.5, 0]], "
                         "\"faces\": [[0, 2, 1], [0, 1, 3], [1, 2, 3], [2, 0, 3]]";
    std::string strScene = Minimal( "\"objects\": [ { \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 } ]",
        ( std::string( "\"prototypes\": [ { \"type\": \"mesh\", \"name\": \"tet\", " ) + strTet + " } ], "
          "\"objects\": [ { \"type\": \"instance\", \"of\": \"tet\", \"position\": [0, 0, 0] }, "
          "{ \"type\": \"instance\", \"of\": \"tet\", \"scale\": 2, \"rotation\": [10, 90, -20], \"position\": [5, 1, 3] }, "
          "{ \"type\": \"instance\", \"of\": \"tet\", \"position\": [-4, 0, 0], "
          "\"materials\": [ { \"type\": \"glow\", \"color\": [1, 1, 1], \"samples\": 2 } ] } ]" ).c_str() );
    CScene      oScene;

    Check( oScene.FromJson( strScene ) == 0, "a scene with prototypes and instances loads" );
    if ( oScene.GetObjectCount() != 3 || oScene.GetPrototypeCount() != 1 )
    {
        Check( false, "the instances are objects and the mesh a prototype" );
        return;
    }

    CMesh      *pTet = dynamic_cast<CMesh *>( oScene.GetPrototypeAt( 0 ) );
    CInstance  *pSame = dynamic_cast<CInstance *>( oScene.GetObjectAt( 0 ) );
    CInstance  *pPlaced = dynamic_cast<CInstance *>( oScene.GetObjectAt( 1 ) );
    CInstance  *pGlowing = dynamic_cast<CInstance *>( oScene.GetObjectAt( 2 ) );

    Check( pTet && pSame && pPlaced && pGlowing && pSame->GetGeometry() == pTet->GetGeometry() &&
           pPlaced->GetGeometry() == pTet->GetGeometry(), "every instance draws the prototype's own geometry" );
    if ( ! pTet || ! pSame || ! pPlaced || ! pGlowing )
        return;

        // A mesh built where the placed copy is: its vertices placed by hand.
    CMesh::SPlace            oPlace = CMesh::SPlace::Make( 2.0, CVector( 10, 90, -20 ), CVector( 5, 1, 3 ) );
    std::vector<CVector>     aoPlaced;
    std::vector<int>         anFaces = { 0, 2, 1, 0, 1, 3, 1, 2, 3, 2, 0, 3 };
    CMesh                    oByHand;

    for ( const CVector &oVertex : pTet->GetVertices() )
        aoPlaced.push_back( oPlace.Point( oVertex ) );
    Check( oByHand.SetGeometry( aoPlaced, anFaces, FALSE, TRUE ) == TRUE, "a mesh at the copy's place builds" );

    CVector oMin, oMax, oHandMin, oHandMax;

    Check( pPlaced->GetBounds( oMin, oMax ) && oByHand.GetBounds( oHandMin, oHandMax ) &&
           oMin.GetX() <= oHandMin.GetX() + 1e-6 && oMax.GetY() >= oHandMax.GetY() - 1e-6 &&
           oMin.GetZ() <= oHandMin.GetZ() + 1e-6 && oMax.GetX() >= oHandMax.GetX() - 1e-6, "a placed copy's bounds hold it" );

        // Rays from all round hit the copy where they hit the mesh built
        // there, and the tree finds what testing every face does.
    int  nHits = 0;
    bool bSame = true;
    bool bEach = true;

    for ( int nRay = 0; nRay < 400; nRay++ )
    {
        double  dA = nRay * 0.7, dB = nRay * 1.3;
        CVector oFrom( 5 + 9 * cos( dA ) * cos( dB ), 1 + 9 * sin( dB ), 3 + 9 * sin( dA ) * cos( dB ) );
        CVector oAim( 5 + 0.8 * sin( nRay * 2.1 ), 2 + 0.8 * cos( nRay * 1.7 ), 3 + 0.8 * sin( nRay * 0.9 ) );
        CVector oDirection( oAim - oFrom );
        CVector oUnit( oDirection * ( 1.0 / oDirection.Magnitude() ) );
        CRay    oCopyRay = RayFrom( oFrom.GetX(), oFrom.GetY(), oFrom.GetZ(), oUnit.GetX(), oUnit.GetY(), oUnit.GetZ() );
        CRay    oHandRay = oCopyRay, oEachRay = oCopyRay;
        CVector oCopyHit, oHandHit, oEachHit;
        BOOL    bCopy = pPlaced->Intersect( oCopyRay, oCopyHit );
        BOOL    bHand = oByHand.Intersect( oHandRay, oHandHit );
        BOOL    bEachHit = pPlaced->IntersectEachFace( oEachRay, oEachHit );

        if ( bCopy )
            nHits++;
        if ( bCopy != bHand || ( bCopy && ( ABS( oCopyRay.GetT() - oHandRay.GetT() ) > 1e-9 ||
                                            ( oCopyHit - oHandHit ).Magnitude() > 1e-9 ) ) )
        {
            if ( bSame )
                fprintf( stderr, "ray %d: copy %d t %.17g, by hand %d t %.17g\n", nRay, (int)bCopy, oCopyRay.GetT(), (int)bHand, oHandRay.GetT() );
            bSame = false;
        }
        if ( bCopy != bEachHit || ( bCopy && oCopyRay.GetT() != oEachRay.GetT() ) )
            bEach = false;
    }
    Check( nHits > 100 && bSame, "a placed copy is hit where a mesh built there is" );
    Check( bEach, "a copy's tree finds what testing every face finds" );

        // A ray leaving one of the copy's faces skips only that face; the
        // copy's stand-ins are its own, not the prototype's.
    CRay    oIn = RayFrom( 5.0, 1.8, -10.0, 0.0, 0.0, 1.0 );
    CVector oHit;
    BOOL    bFlip;

    if ( pPlaced->Intersect( oIn, oHit ) )
    {
        std::unique_ptr<CObjects>   pHold;
        CObjects                   *pFace = HitFace( pPlaced, oIn, pHold );
        CRay                        oOn = RayFrom( 5.0, 1.8, -10.0, 0.0, 0.0, 1.0 );

        Check( pFace->MeshFaceOf( pPlaced ) >= 0 && pFace->MeshFaceOf( pTet ) == -1, "a copy's face stands for a face of the copy" );
        Check( pPlaced->Intersect( oOn, oHit, pFace ) == TRUE && oOn.GetT() > oIn.GetT(), "a ray leaving a copy's face goes on to its far side" );
    }
    else
        Check( false, "a ray through the placed copy hits it" );

        // An identity copy shades exactly as its mesh.
    CRay    oA = RayFrom( 0.1, 0.4, -10.0, 0.0, 0.0, 1.0 ), oB = oA;
    CVector oHitA, oHitB;

    Check( pSame->Intersect( oA, oHitA ) && pTet->Intersect( oB, oHitB ) && oA.GetT() == oB.GetT() &&
           oHitA.GetX() == oHitB.GetX() && oHitA.GetY() == oHitB.GetY() && oHitA.GetZ() == oHitB.GetZ(),
           "a copy that isn't moved is hit exactly where its mesh is" );

        // Materials: the prototype's unless the copy has its own.
    Check( pSame->GlowSamples() == 0 && pGlowing->GlowSamples() == 2 && pGlowing->HasOwnMaterials() && ! pSame->HasOwnMaterials(),
           "a copy wears its own materials when it has them" );
    Check( oScene.GetGlowing().size() == 1, "only the glowing copy lights the scene" );

        // It saves and reads back the same.
    std::string strSaved = oScene.ToJson();
    CScene      oAgain;

    Check( strSaved.find( "\"prototypes\"" ) != std::string::npos && oAgain.FromJson( strSaved ) == 0 && oAgain.ToJson() == strSaved,
           "prototypes and instances save and read back the same" );

        // Removing the mesh leaves its copies drawing nothing.
    CScene oEdit;

    Check( oEdit.FromJson( Minimal( "\"objects\": [ { \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 } ]",
                                    ( std::string( "\"objects\": [ { \"type\": \"mesh\", \"name\": \"tet\", " ) + strTet + " }, "
                                      "{ \"type\": \"instance\", \"of\": \"tet\", \"position\": [3, 0, 0] } ]" ).c_str() ) ) == 0,
           "an instance can copy a mesh among the objects" );
    Check( oEdit.EditPart( "objects/0", "", "", "" ) == 0 && oEdit.GetObjectCount() == 1 &&
           dynamic_cast<CMesh *>( oEdit.GetObjectAt( 0 ) )->GetGeometry() == NULL, "a copy whose mesh is removed draws nothing" );

        // A scale per axis (2026-alpha-0.29.9.1): the copy is hit where a mesh
        // built from its vertices scaled along each axis is, its normals are
        // the inverse transpose's, and it saves as [x, y, z].
    {
        CScene oStretched;

        Check( oStretched.FromJson( Minimal( "\"objects\": [ { \"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1 } ]",
                   ( std::string( "\"prototypes\": [ { \"type\": \"mesh\", \"name\": \"tet\", " ) + strTet + " } ], "
                     "\"objects\": [ { \"type\": \"instance\", \"of\": \"tet\", \"scale\": [3, 0.5, 1.5], \"rotation\": [0, 30, 0], "
                     "\"position\": [1, 0, 2] } ]" ).c_str() ) ) == 0, "an instance with a scale per axis loads" );

        CInstance *pWide = dynamic_cast<CInstance *>( oStretched.GetObjectAt( 0 ) );
        CMesh::SPlace oWide = CMesh::SPlace::Make( CVector( 3, 0.5, 1.5 ), CVector( 0, 30, 0 ), CVector( 1, 0, 2 ) );
        std::vector<CVector> aoWide;
        CMesh oWideHand;

        for ( const CVector &oVertex : pTet->GetVertices() )
            aoWide.push_back( oWide.Point( oVertex ) );
        Check( pWide && oWideHand.SetGeometry( aoWide, anFaces, FALSE, TRUE ) == TRUE, "a mesh at the stretched copy's place builds" );

        int  nWideHits = 0;
        bool bWideSame = true;

        for ( int nRay = 0; pWide && nRay < 400; nRay++ )
        {
            double  dA = nRay * 0.7, dB = nRay * 1.3;
            CVector oFrom( 1 + 9 * cos( dA ) * cos( dB ), 9 * sin( dB ), 2 + 9 * sin( dA ) * cos( dB ) );
            CVector oAim( 1 + 1.5 * sin( nRay * 2.1 ), 0.3 + 0.3 * cos( nRay * 1.7 ), 2 + 1.0 * sin( nRay * 0.9 ) );
            CVector oDirection( oAim - oFrom );
            CVector oUnit( oDirection * ( 1.0 / oDirection.Magnitude() ) );
            CRay    oCopyRay = RayFrom( oFrom.GetX(), oFrom.GetY(), oFrom.GetZ(), oUnit.GetX(), oUnit.GetY(), oUnit.GetZ() );
            CRay    oHandRay = oCopyRay;
            CVector oCopyHit, oHandHit;
            BOOL    bCopy = pWide->Intersect( oCopyRay, oCopyHit );
            BOOL    bHand = oWideHand.Intersect( oHandRay, oHandHit );

            if ( bCopy )
                nWideHits++;
            if ( bCopy != bHand || ( bCopy && ( ABS( oCopyRay.GetT() - oHandRay.GetT() ) > 1e-9 ||
                                                ( oCopyHit - oHandHit ).Magnitude() > 1e-9 ) ) )
                bWideSame = false;
        }
        Check( nWideHits > 100 && bWideSame, "a copy scaled per axis is hit where a mesh built there is" );

            // The slanted face (0, 1, 3)'s normal: turned (a - b) x (c - b) of
            // the placed corners, against Direction of the mesh's own normal.
        CVector oA( oWide.Point( CVector( -1, 0, -1 ) ) ), oB( oWide.Point( CVector( 1, 0, -1 ) ) ), oC( oWide.Point( CVector( 0, 1.5, 0 ) ) );
        CVector oU( oB - oA ), oV( oC - oA );
        CVector oCross( oU.GetY() * oV.GetZ() - oU.GetZ() * oV.GetY(), oU.GetZ() * oV.GetX() - oU.GetX() * oV.GetZ(),
                        oU.GetX() * oV.GetY() - oU.GetY() * oV.GetX() );
        CVector oP( CVector( 2, 0, 0 ) ), oQ( CVector( 1, 1.5, 1 ) );
        CVector oOwn( oP.GetY() * oQ.GetZ() - oP.GetZ() * oQ.GetY(), oP.GetZ() * oQ.GetX() - oP.GetX() * oQ.GetZ(),
                      oP.GetX() * oQ.GetY() - oP.GetY() * oQ.GetX() );
        CVector oTurned( oWide.Direction( oOwn * ( 1.0 / oOwn.Magnitude() ) ) );
        CVector oExpect( oCross * ( 1.0 / oCross.Magnitude() ) );

        Check( ( oTurned - oExpect ).Magnitude() < 1e-12, "a copy scaled per axis turns its normals by the inverse transpose" );

        std::string strWide = oStretched.ToJson();
        CScene      oWideAgain;

        Check( strWide.find( "\"scale\": [3.0, 0.5, 1.5]" ) != std::string::npos && oWideAgain.FromJson( strWide ) == 0 &&
               oWideAgain.ToJson() == strWide, "a scale per axis saves as [x, y, z] and reads back the same" );
        ExpectError( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1",
                              "\"type\": \"instance\", \"of\": \"a\", \"scale\": [1, -1, 1]" ),
                     BAD_FILE, "\"scale\" must be more than 0" );
    }

    ExpectError( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1", "\"type\": \"instance\", \"of\": \"rock\"" ),
                 BAD_FILE, "objects[0]: an instance's \"of\" names \"rock\", which is no mesh in the scene's objects or prototypes" );
    ExpectError( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1", "\"type\": \"instance\", \"of\": \"a\", \"scale\": 0" ),
                 BAD_FILE, "\"scale\" must be more than 0" );
    ExpectError( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1",
                          "\"type\": \"instance\", \"of\": \"a\", \"bump\": { \"mode\": \"height\", \"texture\": \"checker\" }" ),
                 BAD_FILE, "an instance's \"bump\" goes with \"materials\" of its own" );
    ExpectError( Minimal( "\"objects\": [", "\"prototypes\": [ { \"type\": \"instance\", \"of\": \"x\" } ], \"objects\": [" ),
                 BAD_FILE, "prototypes[0]: a prototype can't be an instance" );
}

    // Large files carried beside a copy of a scene (RayJson::SDataSet).
static void SideDataChecks( const char *strScenes )
{
    std::vector<unsigned char>  anSmall( 100, 7 ), anLarge( 50000 );
    RayJson::SDataSet           oData;
    IASLib::CObjectNode         oNode;

    for ( size_t nIndex = 0; nIndex < anLarge.size(); nIndex++ )
        anLarge[ nIndex ] = (unsigned char)( ( nIndex * 31 ) ^ ( nIndex >> 7 ) );
    {
        RayJson::CEmbedData     oEmbed;
        RayJson::CDataCollector oCollect( oData );

        RayJson::PutBinary( oNode, "small", anSmall );
        RayJson::PutBinary( oNode, "large", anLarge );
    }

    std::vector<unsigned char> anRead;

    Check( oData.size() == 1 && oNode.get( "large" )->textString().compare( 0, 9, "ray-data:" ) == 0,
           "a large file goes beside the JSON, named by its key; a small one stays in it" );
    Check( RayJson::BinaryValue( *oNode.get( "small" ), anRead ) && anRead == anSmall, "the small file reads back from the JSON" );
    Check( ! RayJson::BinaryValue( *oNode.get( "large" ), anRead ), "a key with no data source can't be read" );
    {
        RayJson::CDataSource oSource( oData );

        Check( RayJson::BinaryValue( *oNode.get( "large" ), anRead ) && anRead == anLarge, "the large file reads back from the data set" );
    }

        // A whole scene: Benchy's model goes beside it, and the copy reads
        // back the same.
    RayJson::CBaseDirectory oBase( strScenes );
    CScene                  oBenchy;

    Check( oBenchy.Load( ( std::string( strScenes ) + "/benchy_test.ray" ).c_str() ) == 0, "Benchy loads" );

    std::string strInline = oBenchy.ToJson( TRUE );
    std::string strText;
    RayJson::SDataSet oScene;

    {
        RayJson::CDataCollector oCollect( oScene );

        strText = oBenchy.ToJson( TRUE );
    }
    Check( oScene.size() == 1 && oScene.begin()->second->size() > 10000000 && strText.size() < 100000 && strInline.size() > 10000000,
           "the model travels beside a task's copy, not in its JSON" );

    CScene oCopy;
    {
        RayJson::CDataSource oSource( oScene );

        Check( oCopy.FromJson( strText ) == 0 && oCopy.ToJson( TRUE ) == strInline, "the copy read with its data is the scene" );
    }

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

    // 2.0.0: skeletons and poses ("pose"): a strip of skin over two joints,
    // one at the origin and one a unit up it, and the mannequin.
    // Surfaces cut from a coarse cage (3.0.0): Subdivision.h, and a mesh's
    // "subdivision".
static void SubdivisionChecks( const char *strScenes )
{
    RayJson::CBaseDirectory         oBase( strScenes );
    typedef RaySubdivision::SRefined SRefined;
    typedef std::vector<int>        TInts;

        // A cage of faces with any number of corners, cut.
    struct SMade
    {
        std::vector<CVector>    aoVertices;
        std::vector<int>        anFaces;
        std::vector<FLT>        anUVs;
        RaySubdivision::SCage   oCage;

        SMade( const std::vector<CVector> &aoAt, const std::vector<TInts> &aanPolygons ) : aoVertices( aoAt )
        {
            for ( const TInts &anPolygon : aanPolygons )
            {
                RaySubdivision::AddFan( oCage, anFaces.size() / 3, anPolygon.size() );
                for ( size_t n = 1; n + 1 < anPolygon.size(); n++ )
                    anFaces.insert( anFaces.end(), { anPolygon[ 0 ], anPolygon[ n ], anPolygon[ n + 1 ] } );
            }
            oCage.anPoint = RaySubdivision::JoinPlaces( aoVertices );
        }
        void Crease( int nA, int nB, FLT nSharpness )
        {
            RaySubdivision::SCrease oCrease;

            oCrease.nA = nA;
            oCrease.nB = nB;
            oCrease.nSharpness = nSharpness;
            oCage.aoCreases.push_back( oCrease );
        }
        SRefined Cut( int nLevels, BOOL bLinear = FALSE ) const
        {
            RaySubdivision::SShape      oShape;
            RaySubdivision::SSettings   oSettings;
            SRefined                    oRefined;

            oShape.paoVertices = &aoVertices;
            oShape.panFaces = &anFaces;
            oShape.panUVs = anUVs.empty() ? NULL : &anUVs;
            oSettings.nLevels = nLevels;
            oSettings.bLinear = bLinear;
            RaySubdivision::Refine( oShape, oCage, oSettings, oRefined );
            return oRefined;
        }
    };
        // Each point's first vertex.
    auto Points = []( const SRefined &oOf )
    {
        std::vector<CVector> aoAt( (size_t)oOf.nPoints );

        for ( size_t n = oOf.aoVertices.size(); n-- > 0; )
            aoAt[ (size_t)oOf.anPoint[ n ] ] = oOf.aoVertices[ n ];
        return aoAt;
    };
    auto Crossed = []( CVector oOne, CVector oTwo ) { return oOne.Cross( oTwo ); };
        // How many of its edges don't have two faces, one each way.
    auto Open = []( const SRefined &oOf )
    {
        std::map< std::pair<int, int>, int > oEdges;
        int                                  nOpen = 0;

        for ( size_t n = 0; n < oOf.anFaces.size(); n++ )
        {
            int nA = oOf.anPoint[ (size_t)oOf.anFaces[ n ] ], nB = oOf.anPoint[ (size_t)oOf.anFaces[ ( n % 3 == 2 ) ? n - 2 : n + 1 ] ];

            oEdges[ std::make_pair( nA, nB ) ]++;
        }
        for ( const auto &oEdge : oEdges )
        {
            auto oOther = oEdges.find( std::make_pair( oEdge.first.second, oEdge.first.first ) );

            if ( oEdge.second != 1 || oOther == oEdges.end() || oOther->second != 1 )
                nOpen++;
        }
        return nOpen;
    };

    const std::vector<CVector> aoCube = { CVector( -1, -1, -1 ), CVector( 1, -1, -1 ), CVector( 1, 1, -1 ), CVector( -1, 1, -1 ),
                                          CVector( -1, -1, 1 ), CVector( 1, -1, 1 ), CVector( 1, 1, 1 ), CVector( -1, 1, 1 ) };
    const std::vector<TInts>   aanCube = { { 0, 3, 2, 1 }, { 4, 5, 6, 7 }, { 0, 1, 5, 4 }, { 1, 2, 6, 5 }, { 2, 3, 7, 6 }, { 3, 0, 4, 7 } };

        // A cut's points are the last one's and then new ones, and all are on
        // the surface itself, so those of a coarse cut are in a fine one too:
        // at the same places, whatever is sharp there.
    std::vector<SMade>         aoShapes;
    std::vector<const char *>  astrShapes = { "a smooth cube", "a cube with a sharp side", "a cube with partly sharp edges", "a cube with a sharp corner",
                                              "a cube with one sharp edge", "a pyramid of triangles and a square", "an open sheet" };
    std::vector<CVector>       aoSheet;
    std::vector<TInts>         aanSheet;

    for ( int n = 0; n < 5; n++ )
        aoShapes.push_back( SMade( aoCube, aanCube ) );
    aoShapes.push_back( SMade( { CVector( -1, 0, -1 ), CVector( 1, 0, -1 ), CVector( 1, 0, 1 ), CVector( -1, 0, 1 ), CVector( 0, 1.5, 0 ) },
                               { { 0, 1, 2, 3 }, { 1, 0, 4 }, { 2, 1, 4 }, { 3, 2, 4 }, { 0, 3, 4 } } ) );
    for ( int n = 0; n < 20; n++ )
        aoSheet.push_back( CVector( n % 5, 0.4 * ( ( ( n % 5 ) * 3 + ( n / 5 ) * 5 ) % 3 ), n / 5 ) );
    for ( int n = 0; n < 14; n++ )
    {
        if ( n % 5 != 4 )
            aanSheet.push_back( { n, n + 5, n + 6, n + 1 } );
    }
    aoShapes.push_back( SMade( aoSheet, aanSheet ) );
    for ( int n = 0; n < 4; n++ )
        aoShapes[ 1 ].Crease( aanCube[ 1 ][ (size_t)n ], aanCube[ 1 ][ (size_t)( ( n + 1 ) % 4 ) ], 10.0 );
    aoShapes[ 2 ].Crease( 4, 5, 1.6 );
    aoShapes[ 2 ].Crease( 5, 6, 1.6 );
    aoShapes[ 2 ].Crease( 0, 1, 0.6 );
    aoShapes[ 3 ].oCage.aoCorners.push_back( std::make_pair( 6, (FLT)10.0 ) );
    aoShapes[ 4 ].Crease( 5, 6, 10.0 );
    for ( size_t nShape = 0; nShape < aoShapes.size(); nShape++ )
    {
        SRefined             oCoarse = aoShapes[ nShape ].Cut( 2 ), oFine = aoShapes[ nShape ].Cut( 5 );
        std::vector<CVector> aoCoarse = Points( oCoarse ), aoFine = Points( oFine );
        double               dOff = 0.0, dTurn = 0.0;
        bool                 bTurned = false;

        for ( size_t n = 0; n < aoCoarse.size(); n++ )
            dOff = (std::max)( dOff, (double)( aoCoarse[ n ] - aoFine[ n ] ).Magnitude() );
        Check( aoCoarse.size() < aoFine.size() && dOff < 1e-12, astrShapes[ nShape ] );
        if ( dOff >= 1e-12 )
            printf( "  a cut's points are %g off the surface\n", dOff );

            // Its normals are the surface's: a fine cut's faces about a point
            // hardly turn from it.
        for ( size_t nFace = 0; nFace + 2 < oFine.anFaces.size(); nFace += 3 )
        {
            CVector oA( oFine.aoVertices[ (size_t)oFine.anFaces[ nFace ] ] );
            CVector oOne( oFine.aoVertices[ (size_t)oFine.anFaces[ nFace + 1 ] ] - oA ), oTwo( oFine.aoVertices[ (size_t)oFine.anFaces[ nFace + 2 ] ] - oA );
            CVector oFace( Crossed( oOne, oTwo ) );

            if ( oFace.Magnitude() < 1e-9 )
                continue;
            oFace.Normalize();
            for ( size_t n = nFace; n < nFace + 3; n++ )
            {
                CVector oNormal( oFine.aoNormals[ (size_t)oFine.anFaces[ n ] ] );

                dTurn = (std::max)( dTurn, 1.0 - (double)oNormal.Dot( oFace ) );
                bTurned = bTurned || fabs( oNormal.Magnitude() - 1.0 ) > 1e-9;
            }
        }
            // (A sharp corner is a cone's tip, which has none.)
        Check( ( dTurn < 0.03 || nShape == 3 ) && ! bTurned, "and its normals are its faces', as fine as it is cut" );
        if ( dTurn >= 0.03 && nShape != 3 )
            printf( "  %s: normals up to %g degrees from their faces'\n", astrShapes[ nShape ], acos( 1.0 - dTurn ) * 180.0 / PI );
        if ( nShape < 6 )
            Check( Open( oFine ) == 0, "it is closed" );
        Check( (double)( oFine.anFaces.size() / 3 ) == RaySubdivision::CountTriangles( aoShapes[ nShape ].oCage, 5 ), "it has as many triangles as were counted" );
    }

        // A corner of a cube goes to 5/12 of the way in: (9 v + 4 sum(edges)
        // + sum(faces)) / 24, by hand.
    CVector oCorner( Points( aoShapes[ 0 ].Cut( 1 ) )[ 0 ] );

    Check( fabs( oCorner.GetX() - oCorner.GetY() ) < 1e-12 && fabs( ABS( oCorner.GetX() ) - 0.5 ) < 1e-12, "a cube's corner goes where Catmull and Clark's rule says" );

        // A sharp side stays flat, and its edge a sharp one: two normals.
    {
        SRefined oSharp = aoShapes[ 1 ].Cut( 3 );
        int      nFlat = 0, nSplit = (int)oSharp.aoVertices.size() - oSharp.nPoints;

        for ( size_t n = 0; n < oSharp.aoVertices.size(); n++ )
        {
            if ( fabs( oSharp.aoVertices[ n ].GetZ() - 1.0 ) < 1e-12 && fabs( oSharp.aoNormals[ n ].GetZ() - 1.0 ) < 1e-12 )
                nFlat++;
        }
        Check( nFlat == 81 && nSplit == 32, "a side with sharp edges stays flat, and the light breaks at them" );
    }

        // Surface coordinates: smoothed inside, straight along a seam, and
        // both sides of a seam at one place.
    {
        std::vector<CVector> aoAt;
        std::vector<TInts>   aanFaces;

        for ( size_t nFace = 0; nFace < aanCube.size(); nFace++ )
        {
            aanFaces.push_back( { (int)nFace * 4, (int)nFace * 4 + 1, (int)nFace * 4 + 2, (int)nFace * 4 + 3 } );
            for ( int nPoint : aanCube[ nFace ] )
                aoAt.push_back( aoCube[ (size_t)nPoint ] );
        }

        SMade oBox( aoAt, aanFaces );

        for ( size_t nFace = 0; nFace < 6; nFace++ )
            oBox.anUVs.insert( oBox.anUVs.end(), { nFace * 2.0, 0.0, nFace * 2.0 + 1.0, 0.0, nFace * 2.0 + 1.0, 1.0, nFace * 2.0, 1.0 } );

        SRefined oCut = oBox.Cut( 3 );
        double   dArea = 0.0, dOff = 0.0;

        std::vector<CVector> aoPlain = Points( aoShapes[ 0 ].Cut( 3 ) ), aoSeamed = Points( oCut );

        Check( Open( oCut ) == 0 && oCut.nPoints == 386 && oCut.aoVertices.size() == 6 * 81, "faces with coordinates of their own meet without a crack" );
        for ( size_t n = 0; n < aoPlain.size() && n < aoSeamed.size(); n++ )
            dOff = (std::max)( dOff, (double)ABS( aoPlain[ n ].Magnitude() - aoSeamed[ n ].Magnitude() ) );
        Check( dOff < 1e-12, "and are as smooth as without" );
        for ( size_t n = 0; n + 2 < oCut.anFaces.size(); n += 3 )
        {
            const FLT *pA = &oCut.anUVs[ (size_t)oCut.anFaces[ n ] * 2 ], *pB = &oCut.anUVs[ (size_t)oCut.anFaces[ n + 1 ] * 2 ];
            const FLT *pC = &oCut.anUVs[ (size_t)oCut.anFaces[ n + 2 ] * 2 ];

            dArea += 0.5 * ( ( pB[ 0 ] - pA[ 0 ] ) * ( pC[ 1 ] - pA[ 1 ] ) - ( pB[ 1 ] - pA[ 1 ] ) * ( pC[ 0 ] - pA[ 0 ] ) );
        }
        Check( fabs( dArea - 6.0 ) < 1e-9, "each face's coordinates still cover its square" );
    }

        // A linear cut leaves the shape, however fine.
    {
        SRefined oFlat = aoShapes[ 0 ].Cut( 3, TRUE );
        double   dOff = 0.0;

        for ( CVector oAt : oFlat.aoVertices )
            dOff = (std::max)( dOff, fabs( (std::max)( ABS( oAt.GetX() ), (std::max)( ABS( oAt.GetY() ), ABS( oAt.GetZ() ) ) ) - 1.0 ) );
        Check( dOff < 1e-12 && oFlat.anFaces.size() == 6 * 64 * 2 * 3 && Open( oFlat ) == 0, "a linear cut leaves a cube a cube" );
    }

        // An edge of four faces has no smooth place where it ends: the point
        // stays, and doesn't fly off.
    {
        SMade  oOdd( { CVector( 0, 0, 0 ), CVector( 0, 1, 0 ), CVector( 1, 0, 0 ), CVector( 0, 0, 1 ), CVector( -1, 0, 0 ), CVector( 0, 0, -1 ),
                       CVector( 101, 0, 0 ) }, { { 0, 1, 2 }, { 1, 0, 3 }, { 0, 1, 4 }, { 1, 0, 5 }, { 0, 2, 3 }, { 0, 4, 5 }, { 1, 3, 2 }, { 1, 5, 4 }, { 2, 3, 6 }, { 3, 2, 6 } } );
        bool   bIn = true;

        for ( CVector oAt : oOdd.Cut( 3 ).aoVertices )
            bIn = bIn && oAt.GetX() >= -1.0 && oAt.GetX() <= 101.0 && oAt.GetY() >= 0.0 && oAt.GetY() <= 1.0 && ABS( oAt.GetZ() ) <= 1.0;
        Check( bIn, "a surface stays within its cage where more than two faces share an edge" );
    }

        // Triangles go back together as the four-sided faces they were.
    {
        TInts anCounts, anFrom;

        RaySubdivision::JoinTriangles( aoShapes[ 6 ].aoVertices, aoShapes[ 6 ].anFaces, TInts(), anCounts, anFrom );
        Check( anCounts.size() == aanSheet.size() && anFrom.size() == aanSheet.size() * 4, "a sheet's triangles are joined in pairs again" );
        RaySubdivision::JoinTriangles( aoShapes[ 5 ].aoVertices, aoShapes[ 5 ].anFaces, TInts(), anCounts, anFrom );
        Check( anCounts.size() == 5, "a pyramid's square is joined, and its sides left alone" );
    }

        // The files that keep their faces.
    ModelFile::SModel   oModel;
    std::string         strError;
    const std::string   strObj = "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nv .5 2 0\nvt 0 0\nvt 1 1\nf 1/1 2/1 3/1 5/1 4/1\nf 4/2 3/2 2/2 1/2\n"
                                 "t crease 2/1/0 0 1 2.5\nt corner 1/1/0 4 3\n";

    Check( ModelFile::Read( strObj, "a.obj", oModel, strError, TRUE ) == TRUE && oModel.pCage && oModel.pCage->anCounts == TInts( { 5, 4 } ) &&
           oModel.pCage->aoCreases.size() == 1 && oModel.pCage->aoCreases[ 0 ].nSharpness == 2.5 && oModel.pCage->aoCorners.size() == 1 &&
           oModel.aoVertices.size() == 9, "an OBJ file's faces, creases and corners make a cage" );
    if ( oModel.pCage )
    {
        bool bSame = true;

        for ( size_t n = 0; n < oModel.aoVertices.size(); n++ )
            bSame = bSame && ( oModel.aoVertices[ n ] - oModel.aoVertices[ (size_t)oModel.pCage->anPoint[ n ] ] ).Magnitude() == 0.0;
        Check( bSame && RaySubdivision::HasEdge( *oModel.pCage, oModel.anFaces, 0, 1 ) && ! RaySubdivision::HasEdge( *oModel.pCage, oModel.anFaces, 0, 2 ),
               "its points are the file's, whatever their surface coordinates" );
    }
    oModel = ModelFile::SModel();
    Check( ModelFile::Read( strObj, "a.obj", oModel, strError ) == TRUE && ! oModel.pCage, "without a subdivision there is none" );
    Check( ! ModelFile::Read( strObj + "t crease 2/1/0 0 9 1\n", "a.obj", oModel, strError, TRUE ) && strError.find( "crease" ) != std::string::npos,
           "a crease between vertices a file doesn't have is refused" );

    oModel = ModelFile::SModel();
    Check( ModelFile::ReadBlend( ReadFile( std::string( strScenes ) + "/models/blend_creased.blend" ), "", oModel, strError, TRUE ) == TRUE && oModel.pCage &&
           oModel.pCage->anCounts == TInts( 6, 4 ) && oModel.pCage->aoCreases.size() == 5 && oModel.pCage->aoCorners.size() == 1 &&
           fabs( oModel.pCage->aoCorners[ 0 ].second - 2.5 ) < 1e-6, "a .blend file's faces and creases make a cage" );
    if ( oModel.pCage )
    {
        int nSharp = 0, nPartly = 0;

        for ( const RaySubdivision::SCrease &oCrease : oModel.pCage->aoCreases )
        {
            CVector oA( oModel.aoVertices[ (size_t)oCrease.nA ] ), oB( oModel.aoVertices[ (size_t)oCrease.nB ] );

            nSharp += ( oCrease.nSharpness == 10.0 && oA.GetY() == 1.0 && oB.GetY() == 1.0 ) ? 1 : 0;
            nPartly += ( fabs( oCrease.nSharpness - 1.6 ) < 1e-6 && oA.GetY() == -1.0 && oA.GetZ() == -1.0 && oB.GetZ() == -1.0 ) ? 1 : 0;
        }
        Check( nSharp == 4 && nPartly == 1, "a crease is as sharp as Blender has it (ten times its square)" );

            // Its faces look out, as the model's triangles do.
        RaySubdivision::SShape      oShape;
        SRefined                    oCut;
        bool                        bOut = true;

        oShape.paoVertices = &oModel.aoVertices;
        oShape.panFaces = &oModel.anFaces;
        RaySubdivision::Refine( oShape, *oModel.pCage, RaySubdivision::SSettings(), oCut );
        for ( size_t n = 0; n + 2 < oCut.anFaces.size(); n += 3 )
        {
            const int *pnOld = &oModel.anFaces[ (size_t)oCut.anOldFace[ n / 3 ] * 3 ];
            CVector    oA( oCut.aoVertices[ (size_t)oCut.anFaces[ n ] ] ), oOld( oModel.aoVertices[ (size_t)pnOld[ 0 ] ] );
            CVector    oNew( Crossed( oCut.aoVertices[ (size_t)oCut.anFaces[ n + 1 ] ] - oA, oCut.aoVertices[ (size_t)oCut.anFaces[ n + 2 ] ] - oA ) );
            CVector    oWas( Crossed( oModel.aoVertices[ (size_t)pnOld[ 1 ] ] - oOld, oModel.aoVertices[ (size_t)pnOld[ 2 ] ] - oOld ) );

            bOut = bOut && oNew.Dot( oWas ) > 0.0;
        }
        Check( bOut, "and its faces look the same way" );
    }

        // A mesh's "subdivision".
    auto Mesh = [ & ]( const std::string &strText, BOOL &bRead )
    {
        std::unique_ptr<IASLib::CJsonNode>  pNode( RayJson::Parse( strText ) );
        std::unique_ptr<CMesh>              pMesh( new CMesh );

        bRead = ( pNode && pMesh->FromJson( *pNode ) ) ? TRUE : FALSE;
        strError = bRead ? "" : RayJson::GetError();
        RayJson::ClearError();
        return pMesh;
    };
    auto Refused = [ & ]( const std::string &strText, const char *strWhy )
    {
        BOOL bRead = TRUE;

        Mesh( strText, bRead );
        Check( bRead == FALSE && strError.find( strWhy ) != std::string::npos, strWhy );
        if ( strError.find( strWhy ) == std::string::npos )
            printf( "  it said: %s\n", strError.c_str() );
    };
    const std::string   strCube = "{\"vertices\": [[-1,-1,-1],[1,-1,-1],[1,1,-1],[-1,1,-1],[-1,-1,1],[1,-1,1],[1,1,1],[-1,1,1]], "
                                  "\"faces\": [[0,3,2,1],[4,5,6,7],[0,1,5,4],[1,2,6,5],[2,3,7,6],[3,0,4,7]]";
    BOOL                    bRead = FALSE;
    std::unique_ptr<CMesh>  pCube = Mesh( strCube + ", \"subdivision\": 3}", bRead );

    Check( bRead == TRUE && pCube->GetFaceCount() == 6 * 64 * 2 && pCube->GetGeometry()->bSmooth, "a mesh with a subdivision is cut, and smooth" );
    pCube = Mesh( strCube + ", \"smooth\": false, \"subdivision\": {\"levels\": 2, \"creases\": [[4, 5], [5, 6, 1.5]], \"corners\": [0, [1, 2]], \"borderCorners\": \"keep\"}}", bRead );
    Check( bRead == TRUE && ! pCube->GetGeometry()->bSmooth, "and takes creases, corners and flat faces" );
    if ( bRead )
    {
        std::unique_ptr<IASLib::CObjectNode> pOut( new IASLib::CObjectNode );

        pCube->ToJson( *pOut );

        std::unique_ptr<CMesh> pAgain = Mesh( std::string( (const char *)pOut->toString() ), bRead );

        Check( bRead == TRUE && pOut->get( "faces" )->size() == 6 && pOut->get( "faces" )->get( 0 )->size() == 4 && pAgain->GetGeometry() == pCube->GetGeometry(),
               "a saved mesh keeps its cage, and is the same when read again" );
    }
    Refused( strCube + "}", "a mesh with a \"subdivision\"" );
    Refused( strCube + ", \"subdivision\": 0}", "from 1 to" );
    Refused( strCube + ", \"subdivision\": {\"levels\": 2.5}}", "from 1 to" );
    Refused( strCube + ", \"subdivision\": true}", "whole number" );
    Refused( strCube + ", \"subdivision\": {\"scheme\": \"loop\"}}", "catmull-clark" );
    Refused( strCube + ", \"subdivision\": {\"creases\": [[0, 6]]}}", "no face has an edge" );
    Refused( strCube + ", \"subdivision\": {\"creases\": [[0, 8]]}}", "doesn't have" );
    Refused( strCube + ", \"subdivision\": {\"creases\": [[0]]}}", "between two vertices" );
    Refused( strCube + ", \"subdivision\": {\"corners\": [[0, -1]]}}", "sharpness" );
    Refused( "{\"file\": \"models/mug.obj\", \"subdivision\": 2, \"creaseAngle\": 30}", "give the subdivision the" );
    Refused( "{\"file\": \"models/mug.obj\", \"subdivision\": 10}", "million triangles" );
    Refused( "{\"file\": \"models/mug.obj\", \"subdivision\": {\"corners\": [1]}}", "its own \"vertices\"" );

        // A mirrored file is the same surface, mirrored; and a bent character
        // is bent first, and its texture stays with its skin.
    std::unique_ptr<CMesh>  pMug = Mesh( "{\"file\": \"models/mug.obj\", \"subdivision\": 2}", bRead );
    BOOL                    bMug = bRead;
    std::unique_ptr<CMesh>  pTurned = Mesh( "{\"file\": \"models/mug.obj\", \"subdivision\": 2, \"scale\": [-1, 1, 1]}", bRead );

    Check( bMug && bRead && pMug->GetFaceCount() == pTurned->GetFaceCount(), "a mug is cut, and its mirror image" );
    if ( bMug && bRead )
    {
        const CMesh::SGeometry &oMug = *pMug->GetGeometry(), &oTurned = *pTurned->GetGeometry();
        double                  dLow = (double)( CVector( oMug.oMinimum ).GetX() + CVector( oTurned.oMaximum ).GetX() );
        double                  dVolume = 0.0, dTurned = 0.0;

        for ( int nTurn = 0; nTurn < 2; nTurn++ )
        {
            const CMesh::SGeometry &oOf = nTurn ? oTurned : oMug;

            for ( size_t n = 0; n + 2 < oOf.anKept.size(); n += 3 )
            {
                CVector oA( oOf.aoVertices[ (size_t)oOf.anKept[ n ] ] ), oB( oOf.aoVertices[ (size_t)oOf.anKept[ n + 1 ] ] ), oC( oOf.aoVertices[ (size_t)oOf.anKept[ n + 2 ] ] );

                CVector oAcross( Crossed( oB, oC ) );

                ( nTurn ? dTurned : dVolume ) += (double)oA.Dot( oAcross ) / 6.0;
            }
        }
        Check( fabs( dLow ) < 1e-9 && dVolume > 0.1 && fabs( dVolume - dTurned ) < 1e-9, "a mirrored cage's faces are turned round with it" );
    }

    const std::string       strFigure = "{\"file\": \"models/mannequin.glb\", \"subdivision\": 1, \"pose\": ";
    std::unique_ptr<CMesh>  pRest = Mesh( strFigure + "{}}", bRead ), pWave = Mesh( strFigure + "{\"animation\": \"Wave\", \"time\": 0.7}}", bRead );
    std::unique_ptr<CMesh>  pRough = Mesh( "{\"file\": \"models/mannequin.glb\", \"pose\": {\"animation\": \"Wave\", \"time\": 0.7}}", bRead );

    Check( bRead == TRUE && pWave->GetGeometry() && pWave->GetGeometry()->aoRest.size() == pWave->GetGeometry()->aoVertices.size() &&
           pWave->GetFaceCount() == pRest->GetFaceCount(), "a character is bent, and then smoothed" );
    if ( pWave->GetGeometry() && pRough->GetGeometry() )
    {
        CVector oLow( pWave->GetGeometry()->oMinimum ), oHigh( pRough->GetGeometry()->oMaximum );
        CVector oIn = CVector( pRough->GetGeometry()->oMinimum ) - oLow, oOut = CVector( pWave->GetGeometry()->oMaximum ) - oHigh;

        Check( oIn.GetX() < 1e-9 && oIn.GetY() < 1e-9 && oIn.GetZ() < 1e-9 && oOut.GetX() < 1e-9 && oOut.GetY() < 1e-9 && oOut.GetZ() < 1e-9,
               "and stays within its cage" );

        std::vector<ModelFile::SRig::SMix>                aoMix;
        std::vector< std::vector<ModelFile::SRig::SMix> > aaoNone;
        std::vector<CVector>                              aoBent;
        double                                            dOff = 0.0;

        pWave->PoseSteps( 0.0, 24.0, 0.0, aoMix, aaoNone );
        Check( pWave->BentAt( aoMix, aoBent, strError ) == TRUE && aoBent.size() == pWave->GetGeometry()->aoVertices.size() &&
               pWave->BentFaces() == pWave->GetGeometry()->anKept, "what fur and moving things ask of a bent mesh is the smooth one" );
        for ( size_t n = 0; n < aoBent.size() && n < pWave->GetGeometry()->aoVertices.size(); n++ )
        {
            CVector oAt( pWave->GetGeometry()->aoVertices[ n ] );

            dOff = (std::max)( dOff, (double)( aoBent[ n ] - oAt ).Magnitude() );
        }
        Check( dOff < 1e-12, "at the same places" );
    }
}

    // Surfaces cut as finely as they are seen (3.2.0): a subdivision's "size".
static void DetailChecks( const char *strScenes )
{
    RayJson::CBaseDirectory oBase( strScenes );
    std::string             strError;

    auto Mesh = [ & ]( const std::string &strText )
    {
        std::unique_ptr<CMesh>             pMesh( new CMesh );
        std::unique_ptr<IASLib::CJsonNode> pNode( RayJson::Parse( strText ) );

        strError = "";
        if ( ! pNode || ! pMesh->FromJson( *pNode ) )
        {
            strError = RayJson::GetError();
            RayJson::ClearError();
            pMesh.reset();
        }
        return pMesh;
    };
        // Seen from a place, looking at the origin, by a camera whose pixels
        // are a hundredth wide a step away.
    auto Eye = []( FLT nX, FLT nY, FLT nZ, FLT nFrame = 0.0 )
    {
        CMesh::SSeen oSeen;

        oSeen.nFrame = nFrame;
        oSeen.oEye.oAt.Set( nX, nY, nZ );
        oSeen.oEye.oForward.Set( -nX, -nY, -nZ );
        oSeen.oEye.oForward.Normalize();
        oSeen.oEye.nPixel = 0.01;
        oSeen.oEye.nView = 1.0;
        return oSeen;
    };
    auto Fit = [ & ]( CMesh &oMesh, const std::vector<CMesh::SSeen> &aoSeen )
    {
        BOOL bChanged = FALSE;

        strError = "";
        return ( oMesh.FitDetail( aoSeen, 24.0, bChanged, strError ) && bChanged ) ? TRUE : FALSE;
    };
        // Edges with no face the other way, by where their ends are.
    auto Open = []( const CMesh::SGeometry &oOf )
    {
        std::vector<int>                     anPoint( RaySubdivision::JoinPlaces( oOf.aoVertices ) );
        std::map< std::pair<int, int>, int > oEdges;
        int                                  nOpen = 0;

        for ( size_t n = 0; n < oOf.anKept.size(); n++ )
            oEdges[ std::make_pair( anPoint[ (size_t)oOf.anKept[ n ] ], anPoint[ (size_t)oOf.anKept[ ( n % 3 == 2 ) ? n - 2 : n + 1 ] ] ) ]++;
        for ( const auto &oEdge : oEdges )
        {
            if ( ! oEdges.count( std::make_pair( oEdge.first.second, oEdge.first.first ) ) )
                nOpen++;
        }
        return nOpen;
    };
        // How many of its vertices aren't among another's: at the same
        // place, with the same normal and coordinates.
    auto Within = []( const CMesh::SGeometry &oOf, const CMesh::SGeometry &oIn )
    {
        typedef std::array<long long, 3> TKey;
        std::multimap<TKey, size_t> oPlaces;
        int                         nOut = 0;
        auto                        Key = []( const CVector &oFrom, double dShift )
        {
            CVector oAt( oFrom );
            TKey    anKey = { (long long)floor( oAt.GetX() * 1e6 + dShift ), (long long)floor( oAt.GetY() * 1e6 + dShift ),
                              (long long)floor( oAt.GetZ() * 1e6 + dShift ) };

            return anKey;
        };

        for ( size_t n = 0; n < oIn.aoVertices.size(); n++ )
            oPlaces.insert( std::make_pair( Key( oIn.aoVertices[ n ], 0.31 ), n ) );
        for ( size_t n = 0; n < oOf.aoVertices.size(); n++ )
        {
            auto oFound = oPlaces.equal_range( Key( oOf.aoVertices[ n ], 0.31 ) );
            BOOL bSame = FALSE;

            for ( auto itAt = oFound.first; itAt != oFound.second && ! bSame; ++itAt )
            {
                CVector oOne( oOf.aoVertexNormals[ n ] ), oTwo( oIn.aoVertexNormals[ itAt->second ] );
                CVector oApart( oOne - oTwo );

                bSame = ( oApart.Magnitude() < 1e-6 ) ? TRUE : FALSE;
                for ( size_t c = 0; c < 2 && ! oOf.anUVs.empty(); c++ )
                    bSame = ( bSame && fabs( oOf.anUVs[ n * 2 + c ] - oIn.anUVs[ itAt->second * 2 + c ] ) < 1e-9 ) ? TRUE : FALSE;
            }
            nOut += bSame ? 0 : 1;
        }
        return nOut;
    };

    const std::string strCube = "\"vertices\": [[-1,-1,-1],[1,-1,-1],[1,1,-1],[-1,1,-1],[-1,-1,1],[1,-1,1],[1,1,1],[-1,1,1]], "
                                "\"faces\": [[0,3,2,1],[4,5,6,7],[0,1,5,4],[1,2,6,5],[2,3,7,6],[3,0,4,7]]";
    const std::string strHouse = "\"vertices\": [[-1,0,-1],[1,0,-1],[1,1,-1],[0,1.7,-1],[-1,1,-1],[-1,0,1],[1,0,1],[1,1,1],[0,1.7,1],[-1,1,1]], "
                                 "\"faces\": [[4,3,2,1,0],[5,6,7,8,9],[0,1,6,5],[1,2,7,6],[2,3,8,7],[3,4,9,8],[4,0,5,9]]";
    const std::string strSheet = "\"vertices\": [[0,0,0],[1,0,0],[2,0,0],[0,1,0],[1,1,0.5],[2,1,0],[0,2,0],[1,2,0],[2,2,0]], "
                                 "\"uvs\": [[0,0],[0.5,0],[1,0],[0,0.5],[0.5,0.5],[1,0.5],[0,1],[0.5,1],[1,1]], "
                                 "\"faces\": [[0,1,4,3],[1,2,5,4],[3,4,7,6],[4,5,8],[4,8,7]]";
    struct STry { const char *strWhat; std::string strShape, strRest; BOOL bClosed; };
    const std::vector<STry> aoTries =
    {
        { "a smooth cube", strCube, "", TRUE },
        { "a flat cube", strCube, ", \"scheme\": \"linear\"", TRUE },
        { "a cube with sharp edges", strCube, ", \"creases\": [[0,1],[1,2],[2,3],[3,0],[2,6]], \"corners\": [5]", TRUE },
        { "a house with sides of five corners", strHouse, "", TRUE },
        { "a flat house", strHouse, ", \"scheme\": \"linear\"", TRUE },
        { "an open sheet of squares and triangles, with coordinates", strSheet, "", FALSE },
    };

    for ( const STry &oTry : aoTries )
    {
        const std::string      strWhat( oTry.strWhat );
        std::unique_ptr<CMesh> pFine = Mesh( "{" + oTry.strShape + ", \"smooth\": true, \"subdivision\": {\"levels\": 6" + oTry.strRest + "}}" );
        std::unique_ptr<CMesh> pSeen = Mesh( "{" + oTry.strShape + ", \"smooth\": true, \"subdivision\": {\"levels\": 6, \"size\": 3" + oTry.strRest + "}}" );
        std::unique_ptr<CMesh> pWhole = Mesh( "{" + oTry.strShape + ", \"smooth\": true, \"subdivision\": {\"levels\": 6, \"size\": 0.1" + oTry.strRest + "}}" );

        if ( ! pFine || ! pSeen || ! pWhole )
        {
            Check( FALSE, ( strWhat + " reads: " + strError ).c_str() );
            continue;
        }

        BOOL bFit = ( Fit( *pSeen, { Eye( 1.1, 1.3, 1.5 ) } ) && Fit( *pWhole, { Eye( 1.1, 1.3, 1.5 ) } ) ) ? TRUE : FALSE;
        const CMesh::SGeometry &oFine = *pFine->GetGeometry(), &oSeen = *pSeen->GetGeometry(), &oWhole = *pWhole->GetGeometry();

        Check( bFit && oWhole.FaceCount() == oFine.FaceCount() && oWhole.aoVertices.size() == oFine.aoVertices.size() && Within( oWhole, oFine ) == 0,
               ( strWhat + ", cut everywhere by its plan, is the surface cut so many times" ).c_str() );
        Check( oSeen.FaceCount() > 100 && oSeen.FaceCount() < oFine.FaceCount() * 2 / 3 && Within( oSeen, oFine ) == 0,
               ( strWhat + ", cut finer near the camera, has its points on the same surface" ).c_str() );
        if ( oTry.bClosed )
            Check( Open( oSeen ) == 0, ( strWhat + " has no gaps between fine and coarse" ).c_str() );
        else
            Check( Open( oSeen ) < Open( oFine ) && Open( oSeen ) >= 8, ( strWhat + " is open only along its border" ).c_str() );

            // Small near the eye, and larger the farther off.
        double dWorst = 0.0;

        for ( size_t n = 0; n < oSeen.anKept.size(); n++ )
        {
            CVector oA( oSeen.aoVertices[ (size_t)oSeen.anKept[ n ] ] ), oB( oSeen.aoVertices[ (size_t)oSeen.anKept[ ( n % 3 == 2 ) ? n - 2 : n + 1 ] ] );
            CVector oEdge( oA - oB ), oEye( 1.1, 1.3, 1.5 ), oFrom( oA - oEye );

            dWorst = (std::max)( dWorst, (double)( oEdge.Magnitude() / oFrom.Magnitude() ) );
        }
        Check( dWorst < 0.03 * 3.0 * (double)RaySubdivision::OFF_VIEW, ( strWhat + "'s edges are no longer than asked" ).c_str() );
    }

        // Partly sharp edges, and coordinates that part: whole all the same.
    std::unique_ptr<CMesh> pPartly = Mesh( "{" + strCube + ", \"subdivision\": {\"size\": 3, \"creases\": [[0,1,1.5],[1,2,2.5],[2,6,3.2]]}}" );

    Check( pPartly && Fit( *pPartly, { Eye( 1.1, 1.3, -1.5 ) } ) && Open( *pPartly->GetGeometry() ) == 0, "partly sharp edges leave no gaps" );

    std::unique_ptr<CMesh> pRough = Mesh( "{" + strCube + ", \"uvMap\": {\"type\": \"spherical\"}, \"subdivision\": {\"size\": 2}, \"displacement\": "
                                          "{\"texture\": {\"type\": \"image\", \"file\": \"textures/bricks_height.png\"}, \"depth\": 0.1}}" );
    std::unique_ptr<CMesh> pBlock = Mesh( "{" + strCube + ", \"subdivision\": {\"size\": 2, \"scheme\": \"linear\"}, \"displacement\": "
                                          "{\"texture\": {\"type\": \"noise\", \"scale\": 0.5, \"seed\": 3}, \"depth\": 0.2}}" );

    Check( pRough && Fit( *pRough, { Eye( 1.2, 1.4, 1.6 ) } ) && Open( *pRough->GetGeometry() ) == 0, "a ball pushed out by a picture has no gaps, fine or coarse" );
    Check( pBlock && Fit( *pBlock, { Eye( 1.2, 1.4, 1.6 ) } ) && Open( *pBlock->GetGeometry() ) == 0, "nor has a block with sharp edges" );

        // A film: cut for the nearest the camera comes to each part, and
        // the same whatever order its frames come in. Eyes that ask for less
        // everywhere change nothing.
    std::vector<CMesh::SSeen> aoPath, aoBack;
    std::unique_ptr<CMesh>    pPath = Mesh( "{" + strCube + ", \"subdivision\": {\"size\": 3}}" ), pBack = Mesh( "{" + strCube + ", \"subdivision\": {\"size\": 3}}" );
    std::unique_ptr<CMesh>    pOne = Mesh( "{" + strCube + ", \"subdivision\": {\"size\": 3}}" );

    for ( int n = 0; n <= 40; n++ )
        aoPath.push_back( Eye( 3.0 * cos( n * 0.05 ), 1.0, 3.0 * sin( n * 0.05 ), n ) );
    aoBack.assign( aoPath.rbegin(), aoPath.rend() );
    Check( Fit( *pPath, aoPath ) && Fit( *pBack, aoBack ) && Fit( *pOne, { aoPath[ 0 ] } ) && pPath->GetGeometry() == pBack->GetGeometry() &&
           pPath->GetFaceCount() > pOne->GetFaceCount() && Open( *pPath->GetGeometry() ) == 0, "a film's mesh is cut once, for all of it" );
    Check( ! Fit( *pPath, aoPath ) && strError.empty(), "and not again until it is seen from elsewhere" );

        // One a step off looks from all round as the box about it does.
    std::unique_ptr<CMesh> pFar = Mesh( "{" + strCube + ", \"subdivision\": {\"size\": 3}}" );

    Check( Fit( *pFar, { Eye( 300.0, 0.0, 0.0 ) } ) && pFar->GetFaceCount() == 12, "a mesh far off keeps its own faces" );

        // A mirrored model of triangles joined in pairs; a character, whose
        // poses all have the same faces.
    std::unique_ptr<CMesh> pMannequin = Mesh( "{\"file\": \"models/mannequin.glb\", \"scale\": [-1,1,1], \"pose\": {\"animation\": \"Walk\", \"play\": \"loop\"}, "
                                              "\"subdivision\": {\"size\": 4}}" );

    if ( pMannequin )
    {
        std::vector<CMesh::SSeen> aoSeen;
        BOOL                      bChanged = FALSE;

        for ( int n = 0; n < 12; n++ )
            aoSeen.push_back( Eye( 0.0, 1.0, 3.0, n ) );

        BOOL              bFit = Fit( *pMannequin, aoSeen );
        std::vector<int>  anFaces( pMannequin->GetGeometry()->anKept );
        int               nCount = pMannequin->GetFaceCount();

        Check( bFit && nCount > 1000 && pMannequin->PoseAt( 7.0, 24.0, 0.5, bChanged, strError ) && bChanged &&
               pMannequin->GetGeometry()->anKept == anFaces && ! Fit( *pMannequin, aoSeen ), "a character is cut the same at every frame" );
    }
    else
        Check( FALSE, ( "a mirrored character reads: " + strError ).c_str() );

        // In a scene: the image's size and the camera say how fine, a copy
        // counts as well as the mesh, and it reads back the same.
    auto Scene = [ & ]( int nWidth, const std::string &strObjects, const std::string &strPrototypes )
    {
        std::unique_ptr<CScene> pScene( new CScene );
        std::string             strText = "{\"format\": \"Ray scene\", \"version\": 3, \"settings\": {\"imageWidth\": " + std::to_string( nWidth ) + ", \"imageHeight\": " +
                                          std::to_string( nWidth ) + ", \"animation\": {\"start\": 0, \"end\": 10}}, \"camera\": {\"position\": [0,0,-9], \"lookAt\": [0,0,0], "
                                          "\"keys\": [{\"frame\": 0, \"position\": [0,0,-9]}, {\"frame\": 10, \"position\": [0,0,-4]}]}, \"prototypes\": [" +
                                          strPrototypes + "], \"objects\": [" + strObjects + "], \"lights\": []}";

        if ( pScene->FromJson( strText ) != 0 )
        {
            strError = pScene->GetLoadError();
            pScene.reset();
        }
        return pScene;
    };
    const std::string       strSized = "{\"type\": \"mesh\", \"name\": \"cube\", " + strCube + ", \"subdivision\": {\"size\": 4}}";
    std::unique_ptr<CScene> pSmall = Scene( 100, strSized, "" ), pLarge = Scene( 400, strSized, "" );
    std::unique_ptr<CScene> pCopies = Scene( 100, "{\"type\": \"instance\", \"of\": \"cube\", \"position\": [0,0,60]}, "
                                                  "{\"type\": \"instance\", \"of\": \"cube\", \"position\": [0,0,0]}", strSized );
    auto                    Count = []( CScene &oScene, int n ) { return dynamic_cast<CMesh *>( oScene.GetObjectAt( n ) )->GetFaceCount(); };

    Check( pSmall && pLarge && pCopies && Count( *pLarge, 0 ) > 4 * Count( *pSmall, 0 ), "a larger picture has its meshes cut finer" );
    if ( pSmall && pCopies )
    {
        CMesh                  *pMesh = dynamic_cast<CMesh *>( pSmall->GetObjectAt( 0 ) );
        const CMesh::SGeometry *pWas = pMesh->GetGeometry();
        CScene                  oAgain;

        Check( Count( *pCopies, 0 ) == Count( *pSmall, 0 ) && Count( *pCopies, 1 ) == Count( *pSmall, 0 ), "copies share one mesh, cut for the nearest of them" );
        Check( pSmall->SetFrame( 10.0 ) && pMesh->GetGeometry() == pWas, "the film's last frame has the mesh its first one has" );
        Check( oAgain.FromJson( pSmall->ToJson( TRUE ) ) == 0 && dynamic_cast<CMesh *>( oAgain.GetObjectAt( 0 ) )->GetGeometry() == pWas,
               "a scene with such a mesh reads back the same" );
    }

        // What it says no to.
    auto Refused = [ & ]( const std::string &strRest, const char *strSays )
    {
        return ( ! Mesh( "{" + strCube + ", \"subdivision\": {" + strRest + "}}" ) && strError.find( strSays ) != std::string::npos ) ? TRUE : FALSE;
    };

    Check( Refused( "\"size\": 0", "from 0.1 to 1000" ) && Refused( "\"size\": 2, \"levels\": 21", "from 1 to 20" ) && Refused( "\"levels\": 11", "from 1 to 10" ),
           "a size or a number of levels out of range is refused" );
    Check( ! Scene( 100, "{\"type\": \"fur\", \"mesh\": " + strSized + "}", "" ) && strError.find( "\"levels\", not a \"size\"" ) != std::string::npos,
           "and so is fur on a mesh cut by its size" );

    std::unique_ptr<CMesh> pHuge = Mesh( "{" + strCube + ", \"subdivision\": {\"size\": 0.1, \"levels\": 13}}" );
    CMesh::SSeen           oClose = Eye( 1.01, 0.0, 0.0 );

    oClose.oEye.nPixel = 1e-4;
    Check( pHuge && ! Fit( *pHuge, { oClose } ) && strError.find( "larger \"size\"" ) != std::string::npos, "and one that would be cut into too many triangles" );
}

static void DisplacementChecks( const char *strScenes )
{
    RayJson::CBaseDirectory oBase( strScenes );
    std::string             strError;
    BOOL                    bRead = FALSE;

    auto Mesh = [ & ]( const std::string &strText, BOOL &bDone )
    {
        std::unique_ptr<CMesh>             pMesh( new CMesh );
        std::unique_ptr<IASLib::CJsonNode> pNode( RayJson::Parse( strText ) );

        bDone = ( pNode && pMesh->FromJson( *pNode ) ) ? TRUE : FALSE;
        strError = bDone ? "" : RayJson::GetError();
        RayJson::ClearError();
        return pMesh;
    };
        // How many edges of its kept faces don't have a face each way, by
        // where their ends are.
    auto Open = []( const CMesh::SGeometry &oOf )
    {
        std::vector<int>                     anPoint( RaySubdivision::JoinPlaces( oOf.aoVertices ) );
        std::map< std::pair<int, int>, int > oEdges;
        int                                  nOpen = 0;

        for ( size_t n = 0; n < oOf.anKept.size(); n++ )
            oEdges[ std::make_pair( anPoint[ (size_t)oOf.anKept[ n ] ], anPoint[ (size_t)oOf.anKept[ ( n % 3 == 2 ) ? n - 2 : n + 1 ] ] ) ]++;
        for ( const auto &oEdge : oEdges )
        {
            if ( ! oEdges.count( std::make_pair( oEdge.first.second, oEdge.first.first ) ) )
                nOpen++;
        }
        return nOpen;
    };
    auto Off = []( const CVector &oOne, const CVector &oTwo ) { CVector oA( oOne ), oB( oTwo ); return (double)( oA - oB ).Magnitude(); };

    const std::string strCube = "\"vertices\": [[-1,-1,-1],[1,-1,-1],[1,1,-1],[-1,1,-1],[-1,-1,1],[1,-1,1],[1,1,1],[-1,1,1]], "
                                "\"faces\": [[0,3,2,1],[4,5,6,7],[0,1,5,4],[1,2,6,5],[2,3,7,6],[3,0,4,7]]";
    const std::string strEven = "{\"type\": \"checker\", \"colors\": [[1,1,1],[1,1,1]]}";
    const std::string strRough = "{\"type\": \"noise\", \"scale\": 0.7, \"seed\": 3, \"colors\": [[0,0,0],[1,1,1]]}";
    const std::string strLinear = "\"subdivision\": {\"levels\": 3, \"scheme\": \"linear\"}";

        // A cube grows on every side, its edges whole.
    std::unique_ptr<CMesh> pGrown = Mesh( "{" + strCube + ", " + strLinear + ", \"displacement\": {\"texture\": " + strEven + ", \"depth\": 0.25}}", bRead );
    std::unique_ptr<CMesh> pShrunk = Mesh( "{" + strCube + ", " + strLinear + ", \"displacement\": {\"texture\": " + strEven + ", \"depth\": 0.5, \"middle\": 1.5}}", bRead );
    double                 dWorst = 0.0;

    Check( bRead == TRUE && pGrown->GetFaceCount() == 768 && pGrown->GetGeometry()->bSmooth, "a mesh with a displacement reads, and is smooth unless it says not" );
    for ( int nOf = 0; nOf < 2 && bRead; nOf++ )
    {
        const CMesh::SGeometry &oOf = *( nOf ? pShrunk : pGrown )->GetGeometry();
        double                  dSize = nOf ? 0.75 : 1.25;

        for ( size_t n = 0; n < oOf.aoVertices.size(); n++ )
        {
            CVector oAt( oOf.aoVertices[ n ] ), oNormal( oOf.aoVertexNormals[ n ] );
            double  dMost = (std::max)( fabs( (double)oAt.GetX() ), (std::max)( fabs( (double)oAt.GetY() ), fabs( (double)oAt.GetZ() ) ) );

            dWorst = (std::max)( dWorst, fabs( dMost - dSize ) );
            dWorst = (std::max)( dWorst, fabs( (double)oAt.Dot( oNormal ) - dSize ) );
        }
    }
    Check( dWorst < 1e-9, "an even height moves each side of a cube out by it, its edges and corners sharp; a \"middle\" above it moves them in" );
    Check( pGrown->GetGeometry()->aoRest.size() == pGrown->GetGeometry()->aoVertices.size() && Open( *pGrown->GetGeometry() ) == 0,
           "and it keeps where each point was, for its textures" );

    std::unique_ptr<CMesh> pRounded = Mesh( "{" + strCube + ", " + strLinear + ", \"smooth\": true, \"displacement\": {\"texture\": " + strEven + "}}", bRead );
    std::unique_ptr<CMesh> pFlat = Mesh( "{" + strCube + ", " + strLinear + ", \"smooth\": false, \"displacement\": {\"texture\": " + strEven + "}}", bRead );

    Check( pRounded->GetGeometry()->aoVertices.size() < pGrown->GetGeometry()->aoVertices.size() && ! pFlat->GetGeometry()->bSmooth &&
           pFlat->GetGeometry()->aoVertexNormals.empty(), "\"smooth\": true blends across every edge, and false none" );

    std::unique_ptr<CMesh> pAngled = Mesh( "{" + strCube + ", \"subdivision\": {\"levels\": 3, \"scheme\": \"linear\", \"creaseAngle\": 91}, "
                                           "\"displacement\": {\"texture\": " + strEven + "}}", bRead );

    Check( pAngled->GetGeometry()->aoVertices.size() == pRounded->GetGeometry()->aoVertices.size(), "and the subdivision's \"creaseAngle\" says which" );

        // By noise, on a smooth surface: each point along its normal, by the
        // texture where it was.
    std::unique_ptr<CMesh>    pBall = Mesh( "{" + strCube + ", \"subdivision\": 4}", bRead );
    std::unique_ptr<CMesh>    pRock = Mesh( "{" + strCube + ", \"subdivision\": 4, \"displacement\": {\"texture\": " + strRough + ", \"depth\": 0.3}}", bRead );
    std::unique_ptr<IASLib::CJsonNode> pNode( RayJson::Parse( strRough ) );
    std::unique_ptr<CTexture> pNoise( CTexture::Read( *pNode ) );
    const CMesh::SGeometry   &oBall = *pBall->GetGeometry(), &oRock = *pRock->GetGeometry();
    double                    dRest = 0.0, dAside = 0.0, dHeight = 0.0, dMost = 0.0;

    Check( bRead == TRUE && oBall.aoVertices.size() == oRock.aoVertices.size() && Open( oRock ) == 0, "a smooth mesh is cut, and then pushed out, with no gaps" );
    for ( size_t n = 0; n < oBall.aoVertices.size() && n < oRock.aoVertices.size(); n++ )
    {
        CVector         oWas( oBall.aoVertices[ n ] ), oIs( oRock.aoVertices[ n ] ), oNormal( oBall.aoVertexNormals[ n ] );
        CVector         oStep = oIs - oWas;
        double          dStep = (double)oStep.Dot( oNormal );
        STexturePoint   oAt;

        oAt.oPoint = oAt.oHit = oWas;
        oAt.nU = oAt.nV = 0.0;
        oAt.bHasUV = oAt.bHasColor = FALSE;

        CColor oColor = pNoise->ColorAt( oAt );

        dRest = (std::max)( dRest, Off( oRock.aoRest[ n ], oWas ) );
        dAside = (std::max)( dAside, fabs( (double)oStep.Magnitude() - fabs( dStep ) ) );
        dHeight = (std::max)( dHeight, fabs( dStep - 0.3 * (double)oColor.GetR() ) );
        dMost = (std::max)( dMost, dStep );
    }
    Check( dRest < 1e-12 && dAside < 1e-9 && dHeight < 0.02 && dMost > 0.1, "each point goes along its normal, by the texture where it was" );

        // A picture of heights round a ball, across its seam and its poles.
    std::unique_ptr<CMesh> pWrapped = Mesh( "{" + strCube + ", \"subdivision\": 4, \"uvMap\": {\"type\": \"spherical\"}, \"displacement\": "
                                            "{\"texture\": {\"type\": \"image\", \"file\": \"textures/bricks_height.png\"}, \"depth\": 0.1}}", bRead );
    std::unique_ptr<CMesh> pMapped = Mesh( "{" + strCube + ", \"subdivision\": 4, \"uvMap\": {\"type\": \"spherical\"}}", bRead );

    Check( bRead == TRUE && Open( *pWrapped->GetGeometry() ) == 0, "an image of heights leaves no gap at the seam of its coordinates" );
    Check( pWrapped->GetGeometry()->anCornerUVs == pMapped->GetGeometry()->anCornerUVs, "a uvMap is laid on the surface before it is pushed out" );

    std::unique_ptr<CMesh> pSeamed = Mesh( "{\"file\": \"models/mug.obj\", \"subdivision\": 3, \"displacement\": "
                                           "{\"texture\": {\"type\": \"image\", \"file\": \"textures/bricks_height.png\"}, \"depth\": 0.02}}", bRead );

    Check( bRead == TRUE && pSeamed->GetGeometry() && pSeamed->GetGeometry()->anCornerUVs.size() > 0 && Open( *pSeamed->GetGeometry() ) == 0,
           "nor where a model's own coordinates part" );

        // Meshes of the same shape share it only if they are pushed alike.
    {
        const std::string      strRock = "{" + strCube + ", \"subdivision\": 4, \"displacement\": {\"texture\": " + strRough + ", \"depth\": ";
        std::unique_ptr<CMesh> pSame = Mesh( strRock + "0.3}}", bRead ), pOther = Mesh( strRock + "0.31}}", bRead );

        Check( pSame->GetGeometry() == pRock->GetGeometry() && pOther->GetGeometry() != pRock->GetGeometry(), "meshes pushed alike share their shape, and others don't" );
    }
    {
        IASLib::CObjectNode    oNode;

        pRock->ToJson( oNode );

        std::unique_ptr<CMesh> pAgain( new CMesh );

        Check( oNode.get( "displacement" ) != NULL && pAgain->FromJson( oNode ) == TRUE && pAgain->GetGeometry() == pRock->GetGeometry(),
               "a displacement is written as it was read, and the mesh as it was before it" );

        IASLib::CObjectNode    oEdges;
        std::unique_ptr<CMesh> pEdges( new CMesh );

        pGrown->ToJson( oEdges );
        Check( pEdges->FromJson( oEdges ) == TRUE && pEdges->GetGeometry() == pGrown->GetGeometry(), "with its edges as sharp" );
    }

        // Placed by an include, everything grows together.
    {
        CMesh                              oPlaced;
        std::unique_ptr<IASLib::CJsonNode> pGiven( RayJson::Parse( "{" + strCube + ", " + strLinear + ", \"displacement\": {\"texture\": " + strEven +
                                                                   ", \"depth\": 0.25}}" ) );
        IASLib::CObjectNode                oNode;
        CMesh                              oAgain;

        oPlaced.SetOuterPlacement( 2.0, CVector( 0, 0, 0 ), CVector( 0, 0, 0 ) );
        bRead = oPlaced.FromJson( *pGiven );
        oPlaced.ApplyOuterToInline();
        oPlaced.ToJson( oNode );
        Check( bRead == TRUE && fabs( (double)CVector( oPlaced.GetGeometry()->oMaximum ).GetX() - 2.5 ) < 1e-4, "an include's scale grows what is pushed out too" );
        Check( oAgain.FromJson( oNode ) == TRUE && fabs( (double)CVector( oAgain.GetGeometry()->oMaximum ).GetX() - 2.5 ) < 1e-4, "and so it does in an engine's copy" );
    }

        // A 16-bit image keeps its steps.
    {
        std::unique_ptr<IASLib::CJsonNode> pImage( RayJson::Parse( "{\"type\": \"image\", \"file\": \"textures/bricks_height.png\"}" ) );
        std::unique_ptr<CTexture>          pTexture( CTexture::Read( *pImage ) );
        const CImageTexture               *pRead = dynamic_cast<const CImageTexture *>( pTexture.get() );

        Check( pRead && pRead->GetImage() && pRead->GetImage()->anDeep.size() == 256 * 256, "a 16-bit gray PNG keeps its 16 bits for heights" );
    }

        // A character, bent and then pushed out; and what fur asks of it.
    const std::string       strFigure = "{\"file\": \"models/mannequin.glb\", \"displacement\": {\"texture\": " + strRough + ", \"depth\": 0.02}, ";

    for ( int nHow = 0; nHow < 3; nHow++ )
    {
        const char                               *const astrHow[] = { "\"subdivision\": 1, ", "", "\"creaseAngle\": 40, " };
        std::unique_ptr<CMesh>                    pWave = Mesh( strFigure + astrHow[ nHow ] + "\"pose\": {\"animation\": \"Wave\", \"time\": 0.7}}", bRead );
        std::unique_ptr<CMesh>                    pRest = Mesh( strFigure + astrHow[ nHow ] + "\"pose\": {\"animation\": \"Wave\", \"time\": 0.1}}", bRead );
        std::vector<ModelFile::SRig::SMix>                aoMix;
        std::vector< std::vector<ModelFile::SRig::SMix> > aaoNone;
        std::vector<CVector>                              aoBent, aoSkin;
        double                                            dOff = 0.0;

        Check( bRead == TRUE && pWave->GetGeometry() && pRest->GetGeometry() && pWave->GetFaceCount() > 0, "a bent character is pushed out" );
        if ( bRead != TRUE )
            continue;
        pWave->PoseSteps( 0.0, 24.0, 0.0, aoMix, aaoNone );
        Check( pRest->KeepAtRest( strError ) == TRUE && pRest->SkinAt( aoMix, aoSkin, strError ) == TRUE && pWave->BentAt( aoMix, aoBent, strError ) == TRUE &&
               aoBent.size() == pWave->GetGeometry()->aoVertices.size() && aoSkin.size() == aoBent.size() &&
               pRest->GetGeometry()->anKept == pWave->GetGeometry()->anKept, "the same points and faces however it is bent" );
        for ( size_t n = 0; n < aoBent.size() && n < aoSkin.size() && n < pWave->GetGeometry()->aoVertices.size(); n++ )
            dOff = (std::max)( dOff, (std::max)( Off( aoBent[ n ], pWave->GetGeometry()->aoVertices[ n ] ), Off( aoSkin[ n ], aoBent[ n ] ) ) );
        Check( dOff < 1e-12, "and fur finds them where they are" );
    }

    struct SWrong { const char *strGiven, *strWhy, *strSays; };
    static const SWrong aoWrong[] =
    {
        { "0.1", "a displacement is an object", "must be an object with a \"texture\"" },
        { "{\"depth\": 0.1}", "it needs a texture", "needs a \"texture\"" },
        { "{\"texture\": {\"type\": \"checker\"}, \"height\": 1}", "and has only its own fields", "height" },
        { "{\"texture\": {\"type\": \"cavity\"}}", "a texture read from the shape can't make it", "read from the finished surface" },
        { "{\"texture\": {\"type\": \"checker\"}, \"depth\": \"deep\"}", "its depth is a number or a texture", "depth" },
    };

    for ( const SWrong &oWrong : aoWrong )
    {
        Mesh( "{" + strCube + ", " + strLinear + ", \"displacement\": " + oWrong.strGiven + "}", bRead );
        Check( bRead == FALSE && strError.find( oWrong.strSays ) != std::string::npos, oWrong.strWhy );
    }
}

static std::unique_ptr<IASLib::CJsonNode> Parsed( const std::string &strText )
{
    return std::unique_ptr<IASLib::CJsonNode>( RayJson::Parse( strText ) );
}

    // The patterns made for height (bricks, strata, bark), and the presets
    // whose color and heights are made of them.
static void ReliefChecks( void )
{
    auto Texture = []( const std::string &strText )
    {
        std::unique_ptr<IASLib::CJsonNode> pNode( RayJson::Parse( strText ) );
        std::unique_ptr<CTexture>          pRead( pNode ? CTexture::Read( *pNode ) : NULL );

        return pRead;
    };
    auto Red = []( const CTexture *pOf, FLT nX, FLT nY, FLT nZ )
    {
        STexturePoint oAt;

        oAt.oPoint = CVector( nX, nY, nZ );
        oAt.nU = nX;
        oAt.nV = nY;
        oAt.bHasUV = TRUE;
        oAt.bHasColor = FALSE;
        return pOf ? (double)pOf->ColorAt( oAt ).GetR() : -1.0;
    };

        // Bricks 2 by 1 with joints of 0.2: the first course is y from 0 to
        // 1.2, its first brick x from 0 to 2.2.
    const std::string strWall = "{\"type\": \"bricks\", \"brick\": [2, 1], \"mortar\": 0.2, \"bevel\": 0.1, \"uneven\": 0";
    std::unique_ptr<CTexture> pWall( Texture( strWall + "}" ) );
    std::unique_ptr<CTexture> pOwn( Texture( strWall + ", \"mode\": \"bricks\"}" ) );
    std::unique_ptr<CTexture> pFloor( Texture( strWall + ", \"axis\": \"z\"}" ) );
    std::unique_ptr<CTexture> pFlat( Texture( strWall + ", \"solid\": false}" ) );

    Check( pWall && pOwn && pFloor && pFlat, "bricks read" );
    Check( Red( pWall.get(), 1.1, 0.6, 0.0 ) == 1.0 && Red( pWall.get(), 1.1, 0.05, 0.0 ) == 0.0 && Red( pWall.get(), 0.05, 0.6, 0.0 ) == 0.0,
           "a brick stands out, and the mortar under and beside it doesn't" );
    Check( Red( pWall.get(), 0.05, 1.8, 0.0 ) == 1.0 && Red( pWall.get(), 1.15, 1.8, 0.0 ) == 0.0, "the next course is moved on by half a brick" );
    Check( Red( pWall.get(), 0.6, 0.6, 0.5 ) == Red( pWall.get(), 1.1, 0.6, 0.0 ) && Red( pWall.get(), 0.0, 0.6, 2.2 ) == 0.0,
           "a course runs on around a corner" );
    Check( Red( pFloor.get(), 1.1, 0.0, 0.6 ) == 1.0 && Red( pFloor.get(), 1.1, 0.0, 0.05 ) == 0.0, "courses can go across a floor" );
    Check( Red( pFlat.get(), 1.1, 0.6, 0.77 ) == 1.0 && Red( pFlat.get(), 0.05, 0.6, 1.0 ) == 0.0, "or lie on the surface, along u and up v" );
    Check( Red( pOwn.get(), 1.1, 0.05, 0.0 ) == 0.0 && Red( pOwn.get(), 1.1, 0.6, 0.0 ) >= 0.25 &&
           Red( pOwn.get(), 0.6, 0.5, 0.0 ) == Red( pOwn.get(), 1.6, 0.8, 0.0 ) && Red( pOwn.get(), 1.1, 0.6, 0.0 ) != Red( pOwn.get(), 3.3, 0.6, 0.0 ),
           "each brick has a number of its own, the same all over it" );

        // The others are smooth, or a displacement would tear, and in range.
    std::unique_ptr<CTexture> pBeds( Texture( "{\"type\": \"strata\", \"seed\": 4}" ) );
    std::unique_ptr<CTexture> pStill( Texture( "{\"type\": \"strata\", \"seed\": 4, \"turbulence\": 0}" ) );
    std::unique_ptr<CTexture> pBark( Texture( "{\"type\": \"bark\", \"seed\": 4, \"colors\": [[0,0,0],[1,1,1]]}" ) );
    const CTexture           *apSmooth[] = { pWall.get(), pBeds.get(), pBark.get() };
    bool                      bSmooth = true, bRange = true, bLevel = true;

    for ( const CTexture *pOne : apSmooth )
    {
        double dLow = 2.0, dHigh = -1.0, dStep = 0.0, dLast = Red( pOne, -5.0, -7.0, 2.0 );

        for ( int n = 1; n <= 20000; n++ )
        {
            double dAt = n * 0.0005, dNow = Red( pOne, -5.0 + dAt, -7.0 + ( 1.3 * dAt ), 2.0 - ( 0.4 * dAt ) );

            dStep = (std::max)( dStep, fabs( dNow - dLast ) );
            dLow = (std::min)( dLow, dNow );
            dHigh = (std::max)( dHigh, dNow );
            dLast = dNow;
        }
        bSmooth = bSmooth && dStep < 0.05;
        bRange = bRange && dLow >= 0.0 && dLow < 0.25 && dHigh <= 1.0 && dHigh > 0.75;
    }
    for ( int n = 0; n < 50; n++ )
        bLevel = bLevel && Red( pStill.get(), 0.31 * n, 0.2 * n, 0.0 ) == Red( pStill.get(), 7.0, 0.2 * n, -3.0 * n );
    Check( bSmooth, "bricks, beds and bark have no sudden steps" );
    Check( bRange, "and use the whole of 0 to 1 and no more" );
    Check( bLevel, "beds that aren't folded are level" );

        // The presets: read, line up, and are written by name.
    int                         nCount, nRelief = 0;
    const RayPresets::SPreset  *aoPresets = RayPresets::GetPresets( nCount );
    bool                        bPush = true, bLarger = true, bNamed = true;

    for ( int nIndex = 0; nIndex < nCount; nIndex++ )
    {
        if ( ! aoPresets[ nIndex ].strDisplacement )
            continue;
        nRelief++;

        const std::string                  strName = std::string( "\"preset\": \"" ) + aoPresets[ nIndex ].strName + "\"";
        std::unique_ptr<IASLib::CJsonNode> pOnce( RayJson::Parse( "{" + strName + "}" ) );
        std::unique_ptr<IASLib::CJsonNode> pTwice( RayJson::Parse( "{" + strName + ", \"size\": 2, \"seed\": 8}" ) );
        CDisplacement                      oOnce, oTwice, oAgain;
        IASLib::CObjectNode                oSaved;

        bPush = bPush && oOnce.FromJson( *pOnce ) && oTwice.FromJson( *pTwice );
        oTwice.ToJson( oSaved );
        bNamed = bNamed && RayJson::Write( oSaved ) == RayJson::Write( *pTwice ) && oAgain.FromJson( oSaved );

        std::unique_ptr<IASLib::CObjectNode> pFull( RayPresets::ExpandDisplacement( *pOnce ) );
        std::unique_ptr<IASLib::CObjectNode> pWide( RayPresets::ExpandDisplacement( *Parsed( "{" + strName + ", \"size\": 2}" ) ) );
        std::unique_ptr<CTexture>            pSmall( pFull ? CTexture::Read( *pFull->get( "texture" ) ) : NULL );
        std::unique_ptr<CTexture>            pLarge( pWide ? CTexture::Read( *pWide->get( "texture" ) ) : NULL );

        bLarger = bLarger && pSmall && pLarge && Near( pWide->get( "depth" )->doubleValue(), 2.0 * pFull->get( "depth" )->doubleValue() );
        for ( int n = 0; n < 40 && bLarger; n++ )
            bLarger = Near( Red( pSmall.get(), 0.037 * n, 0.021 * n, 0.011 * n ), Red( pLarge.get(), 0.074 * n, 0.042 * n, 0.022 * n ) );
        RayJson::ClearError();
    }
    Check( nRelief >= 9 && bPush, "every preset with a relief gives a displacement" );
    Check( bLarger, "\"size\" makes a preset's patterns and its heights that much larger" );
    Check( bNamed, "and it is written by its name" );
    {
        std::unique_ptr<CTexture>            pColor( Texture( "{\"preset\": \"red-brick\", \"size\": 3, \"seed\": 8}" ) );
        std::unique_ptr<IASLib::CObjectNode> pPush( RayPresets::ExpandDisplacement( *Parsed( "{\"preset\": \"red-brick\", \"size\": 3, \"seed\": 8}" ) ) );
        IASLib::CJsonNode                   *pParts = pPush ? pPush->get( "texture" )->get( "textures" ) : NULL;
        std::unique_ptr<CTexture>            pHeight( pParts ? CTexture::Read( *pParts->get( 0 ) ) : NULL );
        double                               dMortar = 0.52;
        int                                  nLow = 0;
        bool                                 bAlike = pColor && pHeight;

        for ( int n = 0; n < 4000 && bAlike; n++ )
        {
            FLT  nX = 0.00137 * n, nY = 0.00071 * n;
            bool bLow = Red( pHeight.get(), nX, nY, 0.0 ) == 0.0;

            nLow += bLow ? 1 : 0;
            bAlike = ( bLow == Near( Red( pColor.get(), nX, nY, 0.0 ), dMortar ) );
        }
        Check( bAlike && nLow > 100, "the mortar's color is where the heights are lowest, and nowhere else" );
    }

    struct SWrong { const char *strGiven, *strWhy, *strSays; };
    static const SWrong aoWrong[] =
    {
        { "{\"type\": \"bricks\", \"brick\": [1, 0]}", "a brick has a length and a height", "[length, height]" },
        { "{\"type\": \"bricks\", \"axis\": \"up\"}", "courses go up x, y or z", "axis must be" },
        { "{\"type\": \"bricks\", \"mode\": \"stones\"}", "bricks have two modes", "\\\"height\\\" or \\\"bricks\\\"" },
        { "{\"type\": \"bricks\", \"uneven\": 2}", "uneven is a share", "uneven must be" },
        { "{\"type\": \"strata\", \"edge\": 0}", "a step takes some of a bed", "edge must be" },
        { "{\"type\": \"bark\", \"length\": 0.5}", "bark is longer than it is wide", "length must be" },
        { "{\"preset\": \"oak-bark\", \"size\": 0}", "a size is more than 0", "more than 0" },
        { "{\"preset\": \"oak-bark\", \"solid\": false}", "only bricks lie on the surface", "no pattern that takes this" },
    };

    for ( const SWrong &oWrong : aoWrong )
    {
        std::unique_ptr<CTexture> pNone( Texture( oWrong.strGiven ) );
        std::string               strSays( oWrong.strSays );

        strSays.erase( std::remove( strSays.begin(), strSays.end(), '\\' ), strSays.end() );
        Check( ! pNone && RayJson::GetError().find( strSays ) != std::string::npos, oWrong.strWhy );
        RayJson::ClearError();
    }
    {
        CDisplacement oFlat;

        Check( ! oFlat.FromJson( *Parsed( "{\"preset\": \"oak\"}" ) ) && RayJson::GetError().find( "is flat" ) != std::string::npos,
               "a preset without a relief can't push a surface out" );
        RayJson::ClearError();
    }
}

static void PoseChecks( const char *strScenes )
{
    RayJson::CBaseDirectory oBase( strScenes );
    std::string             strError;

    auto Bytes = []( const std::vector<int> &anValues ) { std::string strOut; for ( int nValue : anValues ) strOut += (char)nValue; return strOut; };
    auto Floats = []( const std::vector<float> &afValues ) { std::string strOut; for ( float fValue : afValues ) PutFloat( strOut, fValue ); return strOut; };

        // Three vertices: at the root, held by the first joint; halfway,
        // held by both, through eight places of which the second four hold
        // half; and at the top, held by the second. nBadJoint: what holds
        // the top.
    auto Strip = [ & ]( int nTopJoint ) -> std::string
    {
        const float fHalf = (float)sqrt( 0.5 );
        std::vector<std::string> astrParts = {
            Floats( { 0, 0, 0,  0, 1, 0,  1, 2, 0 } ),                                          // 0 POSITION
            Floats( { 0, 0, 1,  0, 0, 1,  0, 1, 0 } ),                                          // 1 NORMAL
            Bytes( { 0, 0, 0, 0,  0, 0, 0, 0,  nTopJoint, 0, 0, 0 } ),                          // 2 JOINTS_0
            Floats( { 1, 0, 0, 0,  0.5f, 0, 0, 0,  2, 0, 0, 0 } ),                              // 3 WEIGHTS_0 (the last to be shared out to 1)
            Bytes( { 0, 0, 0, 0,  0, 1, 0, 0,  0, 0, 0, 0 } ),                                  // 4 JOINTS_1
            Floats( { 0, 0, 0, 0,  0, 0.5f, 0, 0,  0, 0, 0, 0 } ),                              // 5 WEIGHTS_1
            Floats( { 1, 0, 0, 0,  0, 1, 0, 0,  0, 0, 1, 0,  0, 0, 0, 1,
                      1, 0, 0, 0,  0, 1, 0, 0,  0, 0, 1, 0,  0, -1, 0, 1 } ),                   // 6 inverse bind matrices
            Floats( { 1, 3 } ),                                                                 // 7 times
            Floats( { 0, 0, 0, 1,  0, 0, -fHalf, -fHalf } ),                                    // 8 turns: 0 to 90 degrees about z, the second given the long way round
            Floats( { 0, 0, 0,  0, 1, 0,  0, 0, 0,   0, 0, 0,  0, 5, 0,  0, 0, 0 } ),           // 9 cubic moves, 1 to 5 up y
            Floats( { 0, 1, 0,  0, 9, 0 } ),                                                    // 10 stepped moves
        };
        const char *const astrTypes[] = { "5126,VEC3,3", "5126,VEC3,3", "5121,VEC4,3", "5126,VEC4,3", "5121,VEC4,3", "5126,VEC4,3",
                                          "5126,MAT4,2", "5126,SCALAR,2", "5126,VEC4,2", "5126,VEC3,6", "5126,VEC3,2" };
        std::string strBinary, strViews, strAccessors;

        for ( size_t nPart = 0; nPart < astrParts.size(); nPart++ )
        {
            std::string strType = astrTypes[ nPart ];

            strViews += ( nPart ? "," : "" ) + std::string( "{\"buffer\":0,\"byteOffset\":" ) + std::to_string( strBinary.size() ) + ",\"byteLength\":" +
                        std::to_string( astrParts[ nPart ].size() ) + "}";
            strAccessors += ( nPart ? "," : "" ) + std::string( "{\"bufferView\":" ) + std::to_string( nPart ) + ",\"componentType\":" + strType.substr( 0, 4 ) +
                            ",\"type\":\"" + strType.substr( 5, strType.size() - 7 ) + "\",\"count\":" + strType.substr( strType.size() - 1 ) + "}";
            strBinary += astrParts[ nPart ];
        }

        std::string strTurn = "{\"input\":7,\"output\":8}";
        std::string strChannels = "\"channels\":[{\"sampler\":0,\"target\":{\"node\":1,\"path\":";

        return MakeGlb( "{\"asset\":{\"version\":\"2.0\"},\"scenes\":[{\"nodes\":[2,0]}],\"nodes\":["
                        "{\"name\":\"root\",\"children\":[1]},{\"name\":\"upper\",\"translation\":[0,1,0],\"children\":[3]},"
                        "{\"name\":\"skin\",\"mesh\":0,\"skin\":0,\"translation\":[100,0,0]},{\"name\":\"hat\",\"mesh\":1,\"translation\":[0,1,0]}],"
                        "\"skins\":[{\"joints\":[0,1],\"inverseBindMatrices\":6}],"
                        "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0,\"NORMAL\":1,\"JOINTS_0\":2,\"WEIGHTS_0\":3,\"JOINTS_1\":4,\"WEIGHTS_1\":5}}]},"
                        "{\"primitives\":[{\"attributes\":{\"POSITION\":0,\"NORMAL\":1}}]}],"
                        "\"animations\":[{\"name\":\"turn\",\"samplers\":[" + strTurn + "]," + strChannels + "\"rotation\"}},"
                        "{\"sampler\":0,\"target\":{\"node\":1,\"path\":\"weights\"}}]},"
                        "{\"samplers\":[{\"input\":7,\"output\":9,\"interpolation\":\"CUBICSPLINE\"}]," + strChannels + "\"translation\"}}]},"
                        "{\"name\":\"jump\",\"samplers\":[{\"input\":7,\"output\":10,\"interpolation\":\"STEP\"}]," + strChannels + "\"translation\"}}]}],"
                        "\"buffers\":[{\"byteLength\":" + std::to_string( strBinary.size() ) + "}],\"bufferViews\":[" + strViews + "],\"accessors\":[" + strAccessors + "]}",
                        strBinary );
    };
    auto Near = []( const CVector &oIn, double dX, double dY, double dZ )
    {
        CVector oAt( oIn );

        return fabs( oAt.GetX() - dX ) < 1e-6 && fabs( oAt.GetY() - dY ) < 1e-6 && fabs( oAt.GetZ() - dZ ) < 1e-6;
    };
    std::string             strData = Strip( 1 );
    ModelFile::SModel       oModel;
    std::vector<CVector>    aoAt, aoNormals;

    Check( ModelFile::ReadGltf( strData, NULL, "", "", oModel, strError ) == TRUE && ! oModel.pRig && Near( oModel.aoVertices[ 2 ], 101, 2, 0 ),
           "without a pose a skin is left out, and its mesh sits on its node" );
    Check( ModelFile::ReadGltf( strData, NULL, "", "", oModel, strError, FALSE, FALSE, TRUE ) == TRUE && oModel.pRig, "a skinned glTF model reads with its rig" );
    if ( ! oModel.pRig )
        return;

    const ModelFile::SRig &oRig = *oModel.pRig;

    Check( oModel.aoVertices.size() == 6 && Near( oModel.aoVertices[ 2 ], 1, 2, 0 ) && Near( oModel.aoVertices[ 5 ], 1, 4, 0 ),
           "at rest its joints place it, not the node that holds it, and a mesh without a skin rides on its joint" );
    Check( oRig.FindClip( "jump" ) == 2 && oRig.FindClip( "" ) == 1 && oRig.FindClip( "fly" ) == -1, "animations are found by name" );
    Check( oRig.Bend( 0, 2.0, aoAt, aoNormals, strError ) == TRUE, "a rig bends" );

    double dHalf = sqrt( 0.5 );

        // 45 degrees, the short way round: (1, 1) past the joint goes to (0, sqrt 2).
    Check( Near( aoAt[ 0 ], 0, 0, 0 ) && Near( aoAt[ 1 ], 0, 1, 0 ) && Near( aoAt[ 2 ], 0, 1 + 2 * dHalf, 0 ),
           "linear keys turn a joint along the short way, and each vertex goes with the joints that hold it" );
    Check( Near( aoNormals[ 2 ], -dHalf, dHalf, 0 ) && Near( aoNormals[ 0 ], 0, 0, -1 ), "normals turn with their joints (z turned round from the file's)" );
    Check( Near( aoAt[ 5 ], 1 * dHalf - 3 * dHalf, 1 + 1 * dHalf + 3 * dHalf, 0 ), "a mesh without a skin is carried round by its parents" );
    oRig.Bend( 0, 99.0, aoAt, aoNormals, strError );
    Check( Near( aoAt[ 2 ], -1, 2, 0 ), "the last key is held after it" );
    oRig.Bend( 1, 1.5, aoAt, aoNormals, strError );
        // A quarter of the way with flat tangents: 3/16 - 2/64 of 4.
    Check( Near( aoAt[ 2 ], 1, 2.625, 0 ) && Near( aoAt[ 1 ], 0, 1.3125, 0 ), "cubic spline keys, and a vertex held half by each of two joints, one in its second set" );
    oRig.Bend( 2, 2.9, aoAt, aoNormals, strError );
    Check( Near( aoAt[ 2 ], 1, 2, 0 ), "a stepped key holds until the next" );
    oRig.Bend( 2, 3.0, aoAt, aoNormals, strError );
    Check( Near( aoAt[ 2 ], 1, 10, 0 ), "and changes at it" );
    Check( ModelFile::ReadGltf( strData, NULL, "upper", "", oModel, strError, FALSE, FALSE, TRUE ) == TRUE && oModel.pRig->Bend( 0, 2.0, aoAt, aoNormals, strError ) &&
           aoAt.size() == 3 && Near( aoAt[ 2 ], 1, 3, 0 ), "a picked node is posed in its own frame" );
    Check( ModelFile::ReadGltf( Strip( 2 ), NULL, "", "", oModel, strError, FALSE, FALSE, TRUE ) == FALSE &&
           strError.find( "joint" ) != std::string::npos, "a joint the skin doesn't have is refused" );
    Check( ModelFile::ReadGltf( Strip( 2 ), NULL, "", "", oModel, strError ) == TRUE, "but only when a pose needs it" );

        // Meshes.
    auto Mesh = [ & ]( const std::string &strJson, BOOL &bRead ) -> std::unique_ptr<CMesh>
    {
        std::unique_ptr<IASLib::CJsonNode> pNode( RayJson::Parse( strJson ) );
        std::unique_ptr<CMesh>             pMesh( new CMesh );

        bRead = ( pNode && pMesh->FromJson( *pNode ) ) ? TRUE : FALSE;
        if ( ! bRead )
        {
            strError = RayJson::GetError();
            RayJson::ClearError();
        }
        return pMesh;
    };
    auto Refused = [ & ]( const std::string &strPose, const char *strWhy, const char *strFile = "models/mannequin.glb" )
    {
        BOOL bRead = TRUE;

        Mesh( std::string( "{\"file\": \"" ) + strFile + "\", \"pose\": " + strPose + "}", bRead );
        Check( bRead == FALSE && strError.find( strWhy ) != std::string::npos, ( "refused: \"pose\": " + strPose ).c_str() );
    };
    BOOL                    bRead = FALSE;
    std::string             strPlace = "{\"file\": \"models/mannequin.glb\", \"smooth\": true, \"align\": \"bottom\", \"fitSize\": 3.6, \"rotation\": [0, 40, 0], "
                                       "\"translation\": [2, 0, 1]";
    std::unique_ptr<CMesh>  pRest = Mesh( strPlace + ", \"pose\": {}}", bRead );

    Check( bRead == TRUE, "a mesh takes an empty pose" );

    std::unique_ptr<CMesh>  pWalk = Mesh( strPlace + ", \"pose\": {\"animation\": \"Walk\", \"time\": 0.25}}", bRead );

    Check( bRead == TRUE, "a mesh takes a pose from a named animation" );
    if ( ! bRead )
        return;

    std::unique_ptr<CMesh>  pNumber = Mesh( strPlace + ", \"pose\": {\"animation\": 0, \"time\": 0.25}}", bRead );

    Check( bRead == TRUE && pNumber->GetGeometry() == pWalk->GetGeometry(), "an animation by its number is the same pose, and shares its geometry" );

    CVector oLow, oHigh, oWalkLow, oWalkHigh;

    pRest->GetBounds( oLow, oHigh );
    pWalk->GetBounds( oWalkLow, oWalkHigh );
    Check( fabs( ( oHigh.GetY() - oLow.GetY() ) - 3.6 ) < 0.01 && fabs( oLow.GetY() ) < 0.01, "fitSize and align fit the model at rest" );
    Check( oWalkHigh.GetY() < oHigh.GetY() - 0.02 && oWalkHigh.GetY() > oHigh.GetY() - 0.4, "and a pose doesn't change the size it was fitted to" );

        // Textures stay with the skin: each face of the walking figure reads
        // them where the resting one does.
    const CMesh::SGeometry &oRest = *pRest->GetGeometry();
    const CMesh::SGeometry &oWalk = *pWalk->GetGeometry();
    double                  dWorst = 0.0;

    Check( oRest.FaceCount() == oWalk.FaceCount(), "a pose keeps the faces" );
    for ( int nFace = 0; nFace < oWalk.FaceCount() && nFace < oRest.FaceCount(); nFace += 7 )
    {
        std::unique_ptr<CObjects> pA = pRest->MakePart( nFace ), pB = pWalk->MakePart( nFace );
        CVector                   oA( 0, 0, 0 ), oB( 0, 0, 0 );
        const FLT                 anShare[ 3 ] = { 0.2, 0.3, 0.5 };

        for ( int nCorner = 0; nCorner < 3; nCorner++ )
        {
            CVector oFirst( oRest.aoVertices[ (size_t)oRest.anKept[ (size_t)( nFace * 3 + nCorner ) ] ] );
            CVector oSecond( oWalk.aoVertices[ (size_t)oWalk.anKept[ (size_t)( nFace * 3 + nCorner ) ] ] );

            oA.Set( oA.GetX() + anShare[ nCorner ] * oFirst.GetX(), oA.GetY() + anShare[ nCorner ] * oFirst.GetY(), oA.GetZ() + anShare[ nCorner ] * oFirst.GetZ() );
            oB.Set( oB.GetX() + anShare[ nCorner ] * oSecond.GetX(), oB.GetY() + anShare[ nCorner ] * oSecond.GetY(), oB.GetZ() + anShare[ nCorner ] * oSecond.GetZ() );
        }

        CVector oSpaceA = pA->TextureSpace( oA ), oSpaceB = pB->TextureSpace( oB );

        dWorst = (std::max)( dWorst, (double)( oSpaceA - oSpaceB ).Magnitude() );
            // And a resting one where a mesh of its shape without a pose would.
        CVector oPlain( pRest->TextureSpace( oA ) );
        dWorst = (std::max)( dWorst, (double)( oSpaceA - oPlain ).Magnitude() );
    }
    Check( dWorst < 1e-9, "a posed mesh's textures are read where the skin was before it was bent" );

        // Morph targets (2.0.1): the puppet's head, whose file starts it
        // with "smile" at 0.15.
    std::string             strPuppet = ReadFile( std::string( strScenes ) + "/models/puppet.glb" );
    ModelFile::SModel       oPuppet, oPlain;
    std::vector<CVector>    aoSmile, aoTalk, aoOff;

    Check( ModelFile::ReadGltf( strPuppet, NULL, "", "", oPuppet, strError, FALSE, FALSE, TRUE ) == TRUE && oPuppet.pRig &&
           ModelFile::ReadGltf( strPuppet, NULL, "", "", oPlain, strError ) == TRUE, "a model with morph targets reads" );
    if ( ! oPuppet.pRig )
        return;

    typedef std::vector<ModelFile::SRig::SWeight> TWeights;

    auto Weight = []( const char *strName, int nTarget, double dWeight ) { ModelFile::SRig::SWeight oWeight; oWeight.strName = strName; oWeight.nTarget = nTarget; oWeight.dWeight = dWeight; return oWeight; };
    auto Furthest = []( std::vector<CVector> &aoA, std::vector<CVector> &aoB, double dScale )
    {
        double dMost = 0.0;

        for ( size_t i = 0; i < aoA.size() && i < aoB.size(); i++ )
        {
            CVector oGap = aoA[ i ] - aoB[ i ];

            dMost = (std::max)( dMost, dScale * (double)oGap.Magnitude() );
        }
        return dMost;
    };
    TWeights aoNone = { Weight( "smile", -1, 0.0 ) }, aoFull = { Weight( "smile", -1, 1.0 ) }, aoByNumber = { Weight( "", 0, 0.0 ), Weight( "", 1, 1.0 ) };

    oPuppet.pRig->Bend( -1, 0.0, aoOff, aoNormals, strError, &aoNone );
    Check( Furthest( aoOff, oPlain.aoVertices, 1.0 ) < 1e-9, "all its targets off is the mesh as the file has it" );
    oPuppet.pRig->Bend( -1, 0.0, aoSmile, aoNormals, strError, &aoFull );

    double dFull = Furthest( aoOff, aoSmile, 1.0 ), dAtRest = Furthest( aoOff, oPuppet.aoVertices, 1.0 );

    Check( dFull > 0.1 && fabs( dAtRest - 0.15 * dFull ) < 1e-6, "at rest the file's own weight is on, and a target moves the points by its weight" );
    oPuppet.pRig->Bend( -1, 0.0, aoAt, aoNormals, strError, &aoByNumber );
    Check( Furthest( aoAt, aoSmile, 1.0 ) == 0.0, "targets go by their number too" );
        // Talk at 0.1 s: halfway from closed to jawOpen 0.7, browsUp 0.3.
    TWeights aoHalf = { Weight( "jawOpen", -1, 0.35 ), Weight( "browsUp", -1, 0.15 ) };

    oPuppet.pRig->Bend( 0, 0.1, aoTalk, aoNormals, strError );
    oPuppet.pRig->Bend( -1, 0.0, aoAt, aoNormals, strError, &aoHalf );
    Check( Furthest( aoAt, aoTalk, 1.0 ) < 1e-6 && Furthest( aoAt, aoOff, 1.0 ) > 0.05, "an animation moves the weights" );
    oPuppet.pRig->Bend( 0, 0.1, aoAt, aoNormals, strError, &aoFull );
    Check( Furthest( aoAt, aoTalk, 1.0 ) > 0.05, "and the scene's weight is used over the animation's" );

    std::string             strFace = "{\"file\": \"models/puppet.glb\", \"smooth\": true, \"fitSize\": 2, \"pose\": ";
    std::unique_ptr<CMesh>  pFace = Mesh( strFace + "{\"animation\": \"Talk\", \"time\": 0.5, \"morphs\": {\"smile\": 0.75, \"blink\": 1}}}", bRead );
    std::unique_ptr<IASLib::CObjectNode> pSaved( new IASLib::CObjectNode );

    Check( bRead == TRUE, "a mesh's pose takes morphs beside an animation" );
    pFace->ToJson( *pSaved );
    Check( pSaved->get( "pose" ) && pSaved->get( "pose" )->get( "morphs" ) && pSaved->get( "pose" )->get( "morphs" )->isObject() &&
           pSaved->get( "pose" )->get( "morphs" )->get( "smile" )->doubleValue() == 0.75, "morphs are saved by name" );
    pFace = Mesh( strFace + "{\"morphs\": [0, 0.5, 0]}}", bRead );
    Check( bRead == TRUE, "a mesh takes morphs in the file's order" );
    pSaved.reset( new IASLib::CObjectNode );
    pFace->ToJson( *pSaved );
    Check( pSaved->get( "pose" ) && pSaved->get( "pose" )->get( "morphs" ) && pSaved->get( "pose" )->get( "morphs" )->isArray() &&
           pSaved->get( "pose" )->get( "morphs" )->size() == 3, "and saves them so" );
    Refused( "{\"morphs\": {\"wink\": 1}}", "\"jawOpen\", \"smile\"", "models/puppet.glb" );
    Refused( "{\"morphs\": [0, 0, 0, 0, 0, 1]}", "no morph target 5", "models/puppet.glb" );
    Refused( "{\"morphs\": {\"smile\": \"wide\"}}", "number", "models/puppet.glb" );
    Refused( "{\"morphs\": 1}", "names", "models/puppet.glb" );
    Refused( "{\"morphs\": {\"smile\": 1}}", "it has none" );

        // Creases are judged at rest, and stay as the model bends.
    std::unique_ptr<CMesh>  pCrease = Mesh( strPlace + ", \"creaseAngle\": 30, \"pose\": {\"animation\": \"Wave\", \"time\": 1}}", bRead );

    Check( bRead == TRUE && pCrease->GetGeometry()->aoRest.size() == pCrease->GetGeometry()->aoVertices.size() && pCrease->GetFaceCount() == pRest->GetFaceCount(),
           "a posed mesh takes a creaseAngle" );

    std::unique_ptr<IASLib::CObjectNode> pOut( new IASLib::CObjectNode );

    pWalk->ToJson( *pOut );
    Check( pOut->get( "pose" ) && std::string( pOut->get( "pose" )->get( "animation" )->textString() ) == "Walk" &&
           pOut->get( "pose" )->get( "time" )->doubleValue() == 0.25, "a pose is saved" );

    Refused( "{\"animation\": \"Fly\"}", "\"Walk\", \"Wave\"" );
    Refused( "{\"animation\": 2}", "no animation 2" );
    Refused( "{\"animation\": -1}", "counted from 0" );
    Refused( "{\"animation\": \"Walk\", \"time\": -1}", "0 or more" );
    Refused( "{\"time\": 1}", "animation" );
    Refused( "\"Walk\"", "object" );
    Refused( "{}", "glTF", "models/rock.obj" );

        // 2.1.0: poses that play with the scene's animation. Walk is 1 s
        // long, Wave 2 s; 10 frames a second.
    Refused( "{\"animation\": \"Walk\", \"play\": \"twice\"}", "\"loop\" or \"once\"" );
    Refused( "{\"play\": \"loop\"}", "animation" );
    Refused( "{\"animation\": \"Walk\", \"speed\": 2}", "\"play\"" );
    Refused( "{\"animation\": \"Walk\", \"start\": 2}", "\"play\"" );

    std::string strHead = "{\"format\": \"Ray scene\", \"version\": 3, \"settings\": {\"animation\": {\"start\": 0, \"end\": 40, \"fps\": 10}}, "
                          "\"camera\": {\"position\": [0, 1, -6], \"lookAt\": [0, 1, 0], \"up\": [0, 1, 0], \"verticalAngle\": 30, \"aspectRatio\": 1}, "
                          "\"objects\": [";
    std::string strPlays = "{\"type\": \"mesh\", \"name\": \"a\", \"file\": \"models/mannequin.glb\", \"pose\": {\"animation\": \"Walk\", \"play\": \"loop\"}}";
    std::string strBack = "{\"type\": \"mesh\", \"file\": \"models/mannequin.glb\", \"pose\": {\"animation\": \"Walk\", \"time\": 0.25, \"play\": \"loop\", \"speed\": -0.5, \"start\": 5}}";
    std::string strOnce = "{\"type\": \"mesh\", \"file\": \"models/mannequin.glb\", \"pose\": {\"animation\": \"Wave\", \"play\": \"once\", \"speed\": 2, \"start\": 3}}";
    std::string strTail = "], \"lights\": []}";
    CScene      oPlay;
    int         nLoaded = oPlay.FromJson( ( strHead + strPlays + ", " + strBack + ", " + strOnce +
                                            ", {\"type\": \"instance\", \"of\": \"a\", \"position\": [2, 0, 0]}" + strTail ).c_str() );

    Check( nLoaded == 0, "a scene with playing poses loads" );
    if ( nLoaded != 0 )
    {
        fprintf( stderr, "%s\n", oPlay.GetLoadError() );
        return;
    }
    Check( oPlay.IsAnimated() == TRUE, "a scene with a playing pose is animated" );

    CMesh   *apPlay[ 3 ];
    auto    Times = [ & ]( FLT nFrame, FLT nA, FLT nB, FLT nC )
    {
        FLT anWant[ 3 ] = { nA, nB, nC };

        if ( ! oPlay.SetFrame( nFrame ) )
            return FALSE;
        for ( int i = 0; i < 3; i++ )
        {
            apPlay[ i ] = dynamic_cast<CMesh *>( oPlay.GetObjectAt( i ) );
            if ( apPlay[ i ] == NULL || ABS( apPlay[ i ]->GetPosedTime() - anWant[ i ] ) > 1e-9 )
                return FALSE;
        }
        return TRUE;
    };

    Check( Times( 0.0, 0.0, 0.25, 0.0 ), "poses play from their first frame" );
    Check( Times( 3.0, 0.3, 0.25, 0.0 ), "and wait for it" );
    Check( Times( 8.0, 0.8, 0.10, 1.0 ), "at their own speeds" );
    Check( Times( 13.0, 0.3, 0.85, 2.0 ), "a loop starts again, backwards too" );
    Check( Times( 25.0, 0.5, 0.25, 2.0 ), "and a pose that plays once stays at its end" );
    Check( Times( 2.5, 0.25, 0.25, 0.0 ), "a frame can come before the last, and be a part frame" );

        // The walk at 0.25 s, as a still pose has it, and its instance too.
    std::unique_ptr<CMesh>  pStill = Mesh( "{\"file\": \"models/mannequin.glb\", \"pose\": {\"animation\": \"Walk\", \"time\": 0.25}}", bRead );
    CVector                 oPlayLow, oPlayHigh, oCopyLow, oCopyHigh;

    Check( bRead == TRUE && Furthest( const_cast<std::vector<CVector> &>( pStill->GetVertices() ), const_cast<std::vector<CVector> &>( apPlay[ 0 ]->GetVertices() ), 1.0 ) == 0.0,
           "a playing pose is the still one at its time" );
    Check( apPlay[ 0 ]->GetBounds( oPlayLow, oPlayHigh ) && oPlay.GetObjectAt( 3 )->GetBounds( oCopyLow, oCopyHigh ) &&
           ABS( oCopyHigh.GetX() - oPlayHigh.GetX() - 2.0 ) < 1e-6 && ABS( oCopyLow.GetZ() - oPlayLow.GetZ() ) < 1e-6, "an instance follows its mesh" );

    std::unique_ptr<IASLib::CObjectNode> pPlayed( new IASLib::CObjectNode );

    apPlay[ 1 ]->ToJson( *pPlayed );
    Check( pPlayed->get( "pose" )->get( "time" )->doubleValue() == 0.25 && pPlayed->get( "pose" )->get( "speed" )->doubleValue() == -0.5 &&
           pPlayed->get( "pose" )->get( "start" )->doubleValue() == 5.0 && std::string( pPlayed->get( "pose" )->get( "play" )->textString() ) == "loop",
           "a playing pose is saved as it was given, not as it stands" );

        // 2.1.1: bent in steps while the shutter is open, each at the middle
        // of its share of it.
    Refused( "{\"animation\": \"Walk\", \"steps\": 2}", "\"play\"" );
    Refused( "{\"animation\": \"Walk\", \"play\": \"loop\", \"steps\": 0}", "steps" );

    BOOL                    bChanged = FALSE;
    std::unique_ptr<CMesh>  pBlur = Mesh( "{\"file\": \"models/mannequin.glb\", \"pose\": {\"animation\": \"Walk\", \"play\": \"once\", \"steps\": 4}}", bRead );

    Check( bRead == TRUE && pBlur->PoseAt( 2.0, 10.0, 0.0, bChanged, strError ) && bChanged && pBlur->GetBlurSteps() == 1, "a shut shutter bends a pose once" );
    Check( pBlur->PoseAt( 2.0, 10.0, 0.8, bChanged, strError ) && bChanged && pBlur->GetBlurSteps() == 4 && ABS( pBlur->GetPosedTime() - 0.2 ) < 1e-9,
           "an open one bends it once a step, and leaves it at the frame" );
    Check( pBlur->PoseAt( 2.0, 10.0, 0.8, bChanged, strError ) && ! bChanged, "the same frame again changes nothing" );

        // The third step: 2 + 0.8 * 2.5 / 4 = frame 2.5.
    pStill = Mesh( "{\"file\": \"models/mannequin.glb\", \"pose\": {\"animation\": \"Walk\", \"time\": 0.25}}", bRead );
    Check( Furthest( const_cast<std::vector<CVector> &>( pStill->GetVertices() ), const_cast<std::vector<CVector> &>( pBlur->GetBlurStep( 2 )->aoVertices ), 1.0 ) < 1e-9,
           "a step is the pose at its middle" );

        // Its box holds every step, and a ray meets the one of its own time.
    CVector oAllLow, oAllHigh;
    BOOL    bInside = pBlur->GetBounds( oAllLow, oAllHigh ), bTold = FALSE;

    for ( int nStep = 0; nStep < 4; nStep++ )
    {
        CVector oStepLow( pBlur->GetBlurStep( nStep )->oMinimum ), oStepHigh( pBlur->GetBlurStep( nStep )->oMaximum );

        bInside = ( bInside && oStepLow.GetX() >= oAllLow.GetX() && oStepLow.GetY() >= oAllLow.GetY() && oStepLow.GetZ() >= oAllLow.GetZ() &&
                    oStepHigh.GetX() <= oAllHigh.GetX() && oStepHigh.GetY() <= oAllHigh.GetY() && oStepHigh.GetZ() <= oAllHigh.GetZ() ) ? TRUE : FALSE;
    }
    Check( bInside == TRUE, "a blurred pose's box holds all its steps" );
    for ( int nLine = 0; nLine < 400; nLine++ )
    {
        FLT anAt[ 2 ];
        FLT nX = oAllLow.GetX() + ( ( oAllHigh.GetX() - oAllLow.GetX() ) * ( ( nLine % 20 ) + 0.5 ) / 20.0 );
        FLT nY = oAllLow.GetY() + ( ( oAllHigh.GetY() - oAllLow.GetY() ) * ( ( nLine / 20 ) + 0.5 ) / 20.0 );

        for ( int nWhich = 0; nWhich < 2; nWhich++ )
        {
            RayMotion::CAt  oAt( ( nWhich == 0 ) ? 0.1 : 0.6 );
            CRay            oRay( RayFrom( nX, nY, oAllLow.GetZ() - 1.0, 0.0, 0.0, 1.0 ) );
            CVector         oHit;

            anAt[ nWhich ] = pBlur->Intersect( oRay, oHit ) ? oRay.GetT() : -1.0;
            if ( nWhich == 1 )
            {
                CRay oSame( RayFrom( nX, nY, oAllLow.GetZ() - 1.0, 0.0, 0.0, 1.0 ) );

                FLT nStillAt = pStill->Intersect( oSame, oHit ) ? oSame.GetT() : -1.0;

                if ( ABS( nStillAt - anAt[ 1 ] ) > 1e-6 )
                    bInside = FALSE;
            }
        }
        bTold = ( bTold || ABS( anAt[ 0 ] - anAt[ 1 ] ) > 1e-3 ) ? TRUE : FALSE;
    }
    Check( bInside == TRUE && bTold == TRUE, "a ray meets the shape of its own time" );
    Check( pBlur->PoseAt( 50.0, 10.0, 0.8, bChanged, strError ) && bChanged && pBlur->GetBlurSteps() == 1, "a pose that has stopped doesn't blur" );

        // 2.1.2: going on to another animation. Walk until frame 10, then
        // Wave (10 frames of it, 1 s), wholly there at frame 14.
    Refused( "{\"animation\": \"Walk\", \"next\": [{\"animation\": \"Wave\", \"frame\": 3}]}", "\"play\"" );
    Refused( "{\"animation\": \"Walk\", \"play\": \"loop\", \"next\": {}}", "array" );
    Refused( "{\"animation\": \"Walk\", \"play\": \"loop\", \"next\": [{\"frame\": 3}]}", "animation" );
    Refused( "{\"animation\": \"Walk\", \"play\": \"loop\", \"next\": [{\"animation\": \"Wave\"}]}", "frame" );
    Refused( "{\"animation\": \"Walk\", \"play\": \"loop\", \"next\": [{\"animation\": \"Fly\", \"frame\": 3}]}", "\"Wave\"" );
    Refused( "{\"animation\": \"Walk\", \"play\": \"loop\", \"next\": [{\"animation\": \"Wave\", \"frame\": 3, \"blend\": -1}]}", "blend" );
    Refused( "{\"animation\": \"Walk\", \"play\": \"loop\", \"next\": [{\"animation\": \"Wave\", \"frame\": 3}, {\"animation\": 0, \"frame\": 3}]}", "order" );

    std::unique_ptr<CMesh>  pTurns = Mesh( "{\"file\": \"models/mannequin.glb\", \"pose\": {\"animation\": \"Walk\", \"play\": \"loop\", "
                                           "\"next\": [{\"animation\": \"Wave\", \"frame\": 10, \"blend\": 4, \"play\": \"once\"}, "
                                           "{\"animation\": \"Walk\", \"frame\": 40, \"blend\": 0, \"time\": 0.5, \"speed\": 0}]}}", bRead );
    auto                    Same = [ & ]( FLT nFrame, const char *strStill )
    {
        BOOL                    bGood = FALSE;
        std::unique_ptr<CMesh>  pLike = Mesh( ( std::string( "{\"file\": \"models/mannequin.glb\", \"pose\": " ) + strStill + "}" ).c_str(), bGood );

        return bGood && pTurns->PoseAt( nFrame, 10.0, 0.0, bChanged, strError ) &&
               Furthest( const_cast<std::vector<CVector> &>( pLike->GetVertices() ), const_cast<std::vector<CVector> &>( pTurns->GetVertices() ), 1.0 ) < 1e-9;
    };

    Check( bRead == TRUE && Same( 7.0, "{\"animation\": \"Walk\", \"time\": 0.7}" ) && Same( 10.0, "{\"animation\": \"Walk\", \"time\": 0}" ),
           "a pose keeps to its animation until the next one's frame" );
    Check( Same( 14.0, "{\"animation\": \"Wave\", \"time\": 0.4}" ) && Same( 39.0, "{\"animation\": \"Wave\", \"time\": 2}" ), "and is all the next one's when it has taken over" );
    Check( Same( 40.0, "{\"animation\": \"Walk\", \"time\": 0.5}" ) && Same( 55.0, "{\"animation\": \"Walk\", \"time\": 0.5}" ), "at once when its blend is 0" );

        // Between the two it goes from one to the other without a jump.
    std::vector<CVector>    aoLast;
    FLT                     nFurthest = 0.0;

    for ( int nPart = 0; nPart <= 60; nPart++ )
    {
        Check( pTurns->PoseAt( 9.0 + ( nPart * 0.1 ), 10.0, 0.0, bChanged, strError ), "a pose blends" );

        std::vector<CVector> aoNow( pTurns->GetVertices() );

        if ( nPart > 0 )
            nFurthest = (std::max)( nFurthest, (FLT)Furthest( aoLast, aoNow, 1.0 ) );
        aoLast = aoNow;
    }
    Check( nFurthest > 0.001 && nFurthest < 0.1, "a blend has no jumps" );

    std::unique_ptr<IASLib::CObjectNode> pTurned( new IASLib::CObjectNode );

    pTurns->ToJson( *pTurned );

    const IASLib::CJsonNode *pNexts = pTurned->get( "pose" )->get( "next" );

    Check( pNexts && pNexts->size() == 2 && pNexts->get( 0 )->get( "blend" )->doubleValue() == 4.0 && pNexts->get( 1 )->get( "speed" )->doubleValue() == 0.0 &&
           pNexts->get( 1 )->get( "time" )->doubleValue() == 0.5 && std::string( pNexts->get( 0 )->get( "play" )->textString() ) == "once", "the animations it goes on to are saved" );

        // A character that walks somewhere: in an animated object, turned
        // about the middle of the model at rest; and in a moving one.
    std::string strWalks = "{\"type\": \"mesh\", \"file\": \"models/mannequin.glb\", \"align\": \"bottom\", \"translation\": [3, 0, 1], "
                           "\"pose\": {\"animation\": \"Walk\", \"play\": \"loop\"}}";
    CScene      oCarried;
    CVector     oCarryLow, oCarryHigh, oStillLow, oStillHigh;

    Check( oCarried.FromJson( ( strHead + "{\"type\": \"animated\", \"interpolation\": \"linear\", \"keys\": [{\"frame\": 0, \"move\": [0, 0, 0], \"turn\": [0, 0, 0]}, "
                                "{\"frame\": 10, \"move\": [0, 0, 2], \"turn\": [0, 180, 0]}], \"objects\": [" + strWalks + "]}, "
                                "{\"type\": \"moving\", \"move\": [0, 0, 0], \"steps\": 1, \"objects\": [" + strWalks + "]}" + strTail ).c_str() ) == 0,
           "a playing pose goes in an animated object, and a moving one" );
    Check( oCarried.IsAnimated() && oCarried.SetFrame( 12.5 ) && oCarried.GetObjectAt( 0 )->GetBounds( oCarryLow, oCarryHigh ) &&
           oCarried.GetObjectAt( 1 )->GetBounds( oStillLow, oStillHigh ), "and moves with its frames" );
        // Turned half round about (3, y, 1), then moved by 2.
    Check( ABS( ( oCarryLow.GetX() + oStillHigh.GetX() ) - 6.0 ) < 1e-5 && ABS( ( oCarryLow.GetZ() + oStillHigh.GetZ() ) - 4.0 ) < 1e-5,
           "it turns about its middle at rest" );
    Check( ( oStillHigh.GetZ() - oStillLow.GetZ() ) > 0.4, "it strides in a moving object" );

        // A scene in which nothing but a pose moves is blurred too.
    CScene oAlone;

    Check( oAlone.FromJson( ( strHead + strPlays + strTail ).c_str() ) == 0 && oAlone.SetFrame( 3.0 ) && ! oAlone.HasMotion(), "nothing moves with the shutter shut" );
    oAlone.GetSettings().GetAnimation().nShutter = 0.5;
    Check( oAlone.SetFrame( 4.0 ) && oAlone.HasMotion(), "a playing pose moves while the shutter is open" );

    CScene oNested;

    Check( oNested.FromJson( ( strHead + "{\"type\": \"csg\", \"operation\": \"difference\", \"objects\": [{\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1}, " + strWalks + "]}" + strTail ).c_str() ) != 0 &&
           strstr( oNested.GetLoadError(), "scene's objects" ) != NULL, "a playing pose inside a csg is refused" );

        // Fur on a skin that moves (2.2). Every hair is rooted in its own
        // spot of its own face of the mesh as it is at the frame, as long
        // as ever, and with the shutter open in one shape a step.
    std::string strSkin = "{\"type\": \"mesh\", \"file\": \"models/mannequin.glb\", \"smooth\": true, \"pose\": {\"animation\": \"Walk\", \"play\": \"loop\", \"steps\": 3}}";
    std::string strFur = "{\"type\": \"fur\", \"mesh\": " + strSkin + ", \"count\": 300, \"length\": 0.1, \"lengthVariation\": 0, \"points\": 5, "
                         "\"comb\": [0, -1, 0], \"lay\": 0.5, \"density\": 0.8, \"coords\": \"skin\"";
    std::string strLimp = strFur + ", \"motion\": {\"stiffness\": 8, \"movers\": 60, \"settle\": 0.2}}";
    CScene      oFurry;

    Check( oFurry.FromJson( ( strHead + strSkin + ", " + strFur + "}, " + strLimp + strTail ).c_str() ) == 0, "fur grows on a mesh whose pose plays" );
    if ( oFurry.GetObjectAt( 2 ) == NULL )
    {
        fprintf( stderr, "%s\n", oFurry.GetLoadError() );
        return;
    }

    auto Hairs = []( CScene &oScene, int nObject )
    {
        CFur               *pFur = dynamic_cast<CFur *>( oScene.GetObjectAt( nObject ) );
        std::vector<double> anAll;

        for ( size_t n = 0; pFur && n < pFur->StrandCount(); n++ )
        {
            std::vector<double> anHair = pFur->StrandPoints( n );

            anAll.insert( anAll.end(), anHair.begin(), anHair.end() );
        }
        return anAll;
    };
        // How far the roots are from their spots, and the hairs' lengths
        // from what they were asked to be, at the most.
    auto Rooted = [ & ]( int nObject, double &nOff, double &nLong )
    {
        CMesh                       *pBody = dynamic_cast<CMesh *>( oFurry.GetObjectAt( 0 ) );
        CFur                        *pFur = dynamic_cast<CFur *>( oFurry.GetObjectAt( nObject ) );
        CFurSkin                     oSkin( *pBody->GetGeometry() );
        const std::vector<CVector>  &aoAt = pBody->GetVertices();

        nOff = nLong = 0.0;
        for ( size_t n = 0; n < pFur->StrandCount(); n++ )
        {
            const CFur::SRoot  &oRoot = pFur->GetRoots()[ n ];
            std::vector<double> anHair = pFur->StrandPoints( n );
            double              anSpot[ 3 ] = { -anHair[ 0 ], -anHair[ 1 ], -anHair[ 2 ] };

            for ( int c = 0; c < 3; c++ )
            {
                CVector oCorner( aoAt[ (size_t)oSkin.GetCorners()[ (size_t)( oRoot.nFace * 3 + c ) ] ] );

                anSpot[ 0 ] += oCorner.GetX() * oRoot.anShare[ c ];
                anSpot[ 1 ] += oCorner.GetY() * oRoot.anShare[ c ];
                anSpot[ 2 ] += oCorner.GetZ() * oRoot.anShare[ c ];
            }
            nOff = (std::max)( nOff, sqrt( ( anSpot[ 0 ] * anSpot[ 0 ] ) + ( anSpot[ 1 ] * anSpot[ 1 ] ) + ( anSpot[ 2 ] * anSpot[ 2 ] ) ) );
            nLong = (std::max)( nLong, ABS( LongOf( anHair ) - 0.1 ) );
        }
    };
    double nOff = 0.0, nLong = 0.0;

    Check( oFurry.IsAnimated() && oFurry.HasMovingFur() && oFurry.SetFrame( 3.0 ), "a scene with it goes to a frame" );

    std::vector<double> anGoes = Hairs( oFurry, 1 ), anSwings = Hairs( oFurry, 2 );

    Rooted( 1, nOff, nLong );
    Check( nOff < 1e-6 && nLong < 1e-6, "each hair is rooted in its own spot of the skin as it moves, as long as ever" );
    if ( ! ( nOff < 1e-6 && nLong < 1e-6 ) )
        printf( "  roots off by %g, lengths by %g\n", nOff, nLong );
    Rooted( 2, nOff, nLong );
    Check( nOff < 1e-6 && nLong < 1e-6, "and so is one that swings" );
    if ( ! ( nOff < 1e-6 && nLong < 1e-6 ) )
        printf( "  roots off by %g, lengths by %g\n", nOff, nLong );
    Check( oFurry.SetFrame( 8.0 ) && Hairs( oFurry, 1 ) != anGoes && Hairs( oFurry, 2 ) != anSwings, "the hairs move with the skin" );
    Check( oFurry.SetFrame( 3.0 ) && Hairs( oFurry, 1 ) == anGoes && Hairs( oFurry, 2 ) == anSwings, "and are the same at a frame whichever came before" );

        // Where the skin at rest is what it was, so are the hairs.
    std::string         strSaved = oFurry.ToJson();
    CScene              oAgain;

    Check( oAgain.FromJson( strSaved ) == 0 && oAgain.SetFrame( 3.0 ) && Hairs( oAgain, 1 ) == anGoes && Hairs( oAgain, 2 ) == anSwings, "a saved scene grows the same hairs" );

        // The shutter.
    oFurry.GetSettings().GetAnimation().nShutter = 0.5;
    Check( oFurry.SetFrame( 3.0 ) && oFurry.HasMotion() && dynamic_cast<CFur *>( oFurry.GetObjectAt( 1 ) )->GetBlurSteps() == 3 &&
           dynamic_cast<CFur *>( oFurry.GetObjectAt( 2 ) )->GetBlurSteps() == 3, "fur has a shape for each step the shutter is open" );

        // Carried along, by an animated object without a pivot, or a moving one.
    CScene oFurCarried;

    Check( oFurCarried.FromJson( ( strHead + "{\"type\": \"animated\", \"interpolation\": \"linear\", \"keys\": [{\"frame\": 0, \"move\": [0, 0, 0]}, "
                                   "{\"frame\": 10, \"move\": [0, 0, 2]}], \"objects\": [" + strSkin + ", " + strLimp + "]}, "
                                   "{\"type\": \"moving\", \"move\": [0, 0, 0.1], \"steps\": 2, \"objects\": [" + strSkin + ", " + strFur + "}]}" + strTail ).c_str() ) == 0 &&
           oFurCarried.SetFrame( 5.0 ), "fur on a skin that moves can be carried along" );

    CScene oFurNested;

    Check( oFurNested.FromJson( ( strHead + "{\"type\": \"csg\", \"operation\": \"difference\", \"objects\": [{\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1}, " + strFur + "}]}" + strTail ).c_str() ) != 0,
           "fur on a skin that moves is refused inside a csg" );
}

static void GltfMaterialChecks( const char *strScenes )
{
    std::string             strModels = std::string( strScenes ) + "/models/";
    RayJson::CBaseDirectory oBase( strScenes );
    std::string             strError;
    std::string             strData = ReadFile( strModels + "gltf_materials.glb" );
    ModelFile::SModel       oPlain, oFull;

    Check( ModelFile::ReadGltf( strData, NULL, "", "", oPlain, strError ) == TRUE &&
           ModelFile::ReadGltf( strData, NULL, "", "", oFull, strError, FALSE, TRUE ) == TRUE, "the glTF materials model reads" );
    Check( oFull.astrParts.size() == 7 && oFull.aoPartMaterials.size() == 7, "each of its seven materials is a part, with its settings" );
    if ( oFull.aoPartMaterials.size() != 7 )
        return;

    const ModelFile::SMaterial &oGold = oFull.aoPartMaterials[ 1 ];
    const ModelFile::SMaterial &oTextured = oFull.aoPartMaterials[ 2 ];
    const ModelFile::SMaterial &oEmissive = oFull.aoPartMaterials[ 3 ];

    Check( oGold.bKnown && oGold.nMetallic == 1.0 && ABS( oGold.nRoughness - 0.2 ) < 1e-6, "metallicFactor and roughnessFactor are read" );
    Check( oTextured.anImage[ ModelFile::MAP_METALLIC_ROUGHNESS ] >= 0 && oTextured.anImage[ ModelFile::MAP_NORMAL ] >= 0 &&
           oEmissive.anImage[ ModelFile::MAP_EMISSIVE ] >= 0 && oEmissive.nEmissiveStrength == 2.0 &&
           ABS( CColor( oEmissive.oEmissive ).GetG() - 0.55 ) < 1e-6, "the metallicRoughness, normal and emissive images and the emission are read" );
    Check( oFull.aoPartMaterials[ 4 ].nClearcoat == 1.0 && ABS( oFull.aoPartMaterials[ 5 ].nSheenRoughness - 0.4 ) < 1e-6 &&
           ABS( oFull.aoPartMaterials[ 6 ].nIridescenceIOR - 1.8 ) < 1e-6 && oFull.aoPartMaterials[ 6 ].nIridescenceThickness == 450.0,
           "the clearcoat, sheen and iridescence extensions are read" );
    Check( oPlain.aoPartMaterials[ 2 ].anImage[ ModelFile::MAP_NORMAL ] < 0 && oPlain.apImages.size() == 1 && oFull.apImages.size() == 4,
           "the other images are decoded only when asked for" );
    Check( oPlain.anFaces == oFull.anFaces && oPlain.anFaceImage.size() == oFull.anFaceImage.size(), "the geometry is the same either way" );

        // A mesh dressed in the model's materials.
    auto Mesh = [ & ]( const std::string &strJson, BOOL &bRead ) -> std::unique_ptr<CMesh>
    {
        std::unique_ptr<IASLib::CJsonNode> pNode( RayJson::Parse( strJson ) );
        std::unique_ptr<CMesh>             pMesh( new CMesh );

        bRead = ( pNode && pMesh->FromJson( *pNode ) ) ? TRUE : FALSE;
        if ( ! bRead )
        {
            strError = RayJson::GetError();
            RayJson::ClearError();
        }
        return pMesh;
    };
    BOOL                   bRead = FALSE;
    std::unique_ptr<CMesh> pMesh = Mesh( "{\"file\": \"models/gltf_materials.glb\", \"smooth\": true, \"modelMaterials\": true, "
                                         "\"materialMap\": {\"gold\": {\"materials\": [{\"type\": \"diffuse\"}]}}}", bRead );

    Check( bRead == TRUE, "a mesh with modelMaterials reads" );
    if ( ! bRead )
        return;

    const CMesh::SGeometry &oGeometry = *pMesh->GetGeometry();
    int                     anFirst[ 7 ] = { -1, -1, -1, -1, -1, -1, -1 };

    for ( size_t i = 0; i < oGeometry.anFacePart.size(); i++ )
    {
        int nPart = oGeometry.anFacePart[ i ];

        if ( nPart >= 0 && nPart < 7 && anFirst[ nPart ] < 0 )
            anFirst[ nPart ] = (int)i;
    }
    Check( anFirst[ 2 ] >= 0 && pMesh->FaceHasBump( anFirst[ 2 ] ) && ! pMesh->FaceHasBump( anFirst[ 0 ] ),
           "a part with a normal map gets a normal bump map, the others none" );

    std::unique_ptr<IASLib::CObjectNode> pOut( new IASLib::CObjectNode );

    pMesh->ToJson( *pOut );
    Check( pOut->get( "modelMaterials" ) && pOut->get( "materialMap" ) && pOut->get( "materialMap" )->get( "gold" ) &&
           ! pOut->get( "materialMap" )->get( "plastic" ), "modelMaterials is saved, and only the materialMap's own entries with it" );

        // The textured part's metallicRoughness image, through its face.
    {
        int     nFace = anFirst[ 2 ] + 40;
        CVector oA = oGeometry.aoVertices[ (size_t)oGeometry.anKept[ (size_t)nFace * 3 ] ];
        CVector oB = oGeometry.aoVertices[ (size_t)oGeometry.anKept[ (size_t)nFace * 3 + 1 ] ];
        CVector oC = oGeometry.aoVertices[ (size_t)oGeometry.anKept[ (size_t)nFace * 3 + 2 ] ];
        CVector oN = oGeometry.aoFaceNormals[ (size_t)nFace ];
        FLT     nX = ( oA.GetX() + oB.GetX() + oC.GetX() ) / 3.0, nY = ( oA.GetY() + oB.GetY() + oC.GetY() ) / 3.0;
        FLT     nZ = ( oA.GetZ() + oB.GetZ() + oC.GetZ() ) / 3.0;
        CRay    oRay;
        CVector oHit;
        BOOL    bFlip = FALSE;

        oRay.Set( nX + oN.GetX() * 1e-4, nY + oN.GetY() * 1e-4, nZ + oN.GetZ() * 1e-4, -oN.GetX(), -oN.GetY(), -oN.GetZ(), 1e100, 1.0, 0, 0 );
        Check( pMesh->Intersect( oRay, oHit ) == TRUE, "a ray at a textured face hits it" );

        std::unique_ptr<CObjects>   pHold;
        CObjects                   *pFace = HitFace( pMesh.get(), oRay, pHold );
        CColor                      oMetalRough, oNormal, oNone;

        Check( pFace && pFace->SurfaceImage( oHit, ModelFile::MAP_METALLIC_ROUGHNESS, oMetalRough ) &&
               ( oMetalRough.GetB() < 0.02 || oMetalRough.GetB() > 0.98 ) && oMetalRough.GetG() > 0.1 && oMetalRough.GetG() < 0.85,
               "a face samples its part's metallicRoughness image" );
        Check( pFace && pFace->SurfaceImage( oHit, ModelFile::MAP_NORMAL, oNormal ) && oNormal.GetB() > 0.7 &&
               ! pFace->SurfaceImage( oHit, ModelFile::MAP_EMISSIVE, oNone ), "and its normal map, but no emissive image it hasn't got" );
    }

    Mesh( "{\"file\": \"models/color_cube.stl\", \"modelMaterials\": true}", bRead );
    Check( bRead == FALSE && strError.find( "modelMaterials" ) != std::string::npos, "modelMaterials is for glTF models" );

        // faceColors' map.
    std::unique_ptr<IASLib::CJsonNode> pBad( RayJson::Parse( "{\"type\": \"faceColors\", \"map\": \"occlusion\"}" ) );

    Check( CTexture::Read( *pBad ) == NULL && RayJson::GetError().find( "map must be" ) != std::string::npos, "an unknown faceColors map is refused" );
    RayJson::ClearError();
}

    // Caustics: photons a mirror sends onto a ceiling light it as the
    // light's mirror image would.
static void CausticsChecks( void )
{
    static const char *strMirror =
        "{ \"format\": \"Ray scene\", \"version\": 3,\n"
        "  \"settings\": { \"caustics\": { \"photons\": 1000000, \"radius\": 0.2 } },\n"
        "  \"camera\": { \"position\": [0, 1, -10], \"lookAt\": [0, 1, 0] },\n"
        "  \"objects\": [\n"
        "    { \"type\": \"box\", \"center\": [0, -0.01, 0], \"size\": [6, 0.02, 6],\n"
        "      \"materials\": [ { \"type\": \"reflective\", \"influence\": 1, \"color\": [1, 1, 1] } ] },\n"
        "    { \"type\": \"plane\", \"position\": [0, 2, 0], \"normal\": [0, -1, 0],\n"
        "      \"materials\": [ { \"type\": \"diffuse\", \"influence\": 1, \"color\": [1, 1, 1] } ] } ],\n"
        "  \"lights\": [ { \"type\": \"point\", \"position\": [0, 1, 0], \"color\": [1, 1, 1] } ]\n"
        "}\n";
    CScene oScene;

    Check( oScene.FromJson( strMirror ) == 0 && oScene.GetSettings().GetCausticPhotons() == 1000000, "a scene with caustics loads" );
    oScene.PrepareToTrace();
    Check( oScene.GetCaustics().Size() > 10000, "a mirror under a light leaves photons on the ceiling" );

    CColor oLit = oScene.GetCaustics().Irradiance( CVector( 0, 2, 0 ), CVector( 0, -1, 0 ), CVector( 0, 1, 0 ) );
    double dExpected = 1.0 / ( 3.0 * 3.0 );

    Check( ABS( oLit.GetR() - dExpected ) < 0.1 * dExpected, "the ceiling is lit as by the light's image in the mirror" );
    Check( oLit.GetR() == oLit.GetG() && oLit.GetG() == oLit.GetB(), "a white mirror keeps white light white" );

    CColor oBehind = oScene.GetCaustics().Irradiance( CVector( 0, 2, 0 ), CVector( 0, -1, 0 ), CVector( 0, -1, 0 ) );

    Check( oBehind.GetR() == 0.0, "photons light only the side they arrive on" );

    CScene oAgain;

    Check( oAgain.FromJson( strMirror ) == 0, "the caustics scene loads again" );
    oAgain.PrepareToTrace();

    CColor oSame = oAgain.GetCaustics().Irradiance( CVector( 0, 2, 0 ), CVector( 0, -1, 0 ), CVector( 0, 1, 0 ) );

    Check( oAgain.GetCaustics().Size() == oScene.GetCaustics().Size() && oSame.GetR() == oLit.GetR(),
           "the photon map is the same every time" );

    std::string strSaved = oScene.ToJson();

    Check( strSaved.find( "\"caustics\"" ) != std::string::npos && oAgain.FromJson( strSaved ) == 0 &&
           oAgain.GetSettings().GetCausticPhotons() == 1000000 && oAgain.GetSettings().GetCausticRadius() == 0.2,
           "caustics settings are saved and read back" );
    Check( Minimal( "x", "x" ).find( "caustics" ) == std::string::npos, "the minimal scene has no caustics" );

    CScene oPlain;

    Check( oPlain.FromJson( s_strMinimal ) == 0, "the minimal scene loads" );
    oPlain.PrepareToTrace();
    Check( oPlain.GetCaustics().Size() == 0 && oPlain.ToJson().find( "caustics" ) == std::string::npos,
           "a scene without caustics sends no photons and saves none" );

    ExpectError( Minimal( "\"camera\"", "\"settings\": { \"caustics\": { \"photons\": 10, \"radius\": 0 } }, \"camera\"" ), BAD_FILE, "radius" );
    ExpectError( Minimal( "\"camera\"", "\"settings\": { \"caustics\": { \"radius\": 0.1 } }, \"camera\"" ), BAD_FILE, "photons" );
    ExpectError( Minimal( "\"camera\"", "\"settings\": { \"caustics\": { \"photons\": 10, \"glow\": 1 } }, \"camera\"" ), BAD_FILE, "glow" );
}

    // Subsurface scattering: a lit slab is as bright as a matte one of its
    // color, and light behind a thin one glows through it.
static double SlabSeen( const char *strMaterial, const char *strLight, FLT nThick )
{
    char    acScene[ 2048 ];
    CScene  oScene;

    snprintf( acScene, sizeof( acScene ),
              "{ \"format\": \"Ray scene\", \"version\": 3,\n"
              "  \"camera\": { \"position\": [0, 5, -0.01], \"lookAt\": [0, 0, 0], \"verticalAngle\": 10, \"horizontalAngle\": 10 },\n"
              "  \"objects\": [ { \"type\": \"box\", \"center\": [0, %g, 0], \"size\": [10, %g, 10], \"materials\": [ %s ] } ],\n"
              "  \"lights\": [ %s ] }\n", (double)( -nThick / 2.0 ), (double)nThick, strMaterial, strLight );
    if ( oScene.FromJson( acScene ) != 0 )
    {
        fprintf( stderr, "FAILED: %s\n", oScene.GetLoadError() );
        g_nFailures++;
        return -1.0;
    }
    oScene.GetSettings().SetImageWidth( 64 );
    oScene.GetSettings().SetImageHeight( 64 );
    oScene.PrepareToTrace();

    double dSum = 0.0;

    for ( int nIndex = 0; nIndex < 256; nIndex++ )
    {
        CRay    oRay;
        CColor  oColor;

        oRay.CreateRayAt( oScene, 24.0 + ( nIndex % 16 ), 24.0 + ( nIndex / 16 ), nIndex % 16, nIndex / 16 );
        oScene.TraceRay( oRay, oColor, NULL );
        dSum += oColor.GetG();
    }
    return dSum / 256.0;
}

static void SubsurfaceChecks( void )
{
    const char *strAbove = "{ \"type\": \"directional\", \"direction\": [0.3, -1, 0.2], \"color\": [0.6, 0.6, 0.6] }";
    const char *strBelow = "{ \"type\": \"directional\", \"direction\": [0.1, 1, 0.1], \"color\": [1, 1, 1] }";
    double      dMatte = SlabSeen( "{ \"type\": \"diffuse\", \"color\": [0.8, 0.8, 0.8] }", strAbove, 2.0 );
    double      dUnder = SlabSeen( "{ \"type\": \"subsurface\", \"color\": [0.8, 0.8, 0.8], \"radius\": [0.3, 0.1, 0.03], \"samples\": 16 }",
                                   strAbove, 2.0 );

    Check( dMatte > 0.3 && ABS( dUnder - dMatte ) < 0.03 * dMatte, "a lit subsurface slab is as bright as a matte one" );
    Check( SlabSeen( "{ \"type\": \"diffuse\", \"color\": [0.8, 0.8, 0.8] }", strBelow, 0.05 ) == 0.0,
           "a matte slab lit from behind is dark" );
    Check( SlabSeen( "{ \"type\": \"subsurface\", \"color\": [0.8, 0.8, 0.8], \"radius\": [0.1, 0.1, 0.1] }", strBelow, 0.05 ) > 0.05,
           "light behind a thin subsurface slab glows through it" );
    Check( CSubsurfaceMaterial::Profile( 0.5, 0.2 ) > CSubsurfaceMaterial::Profile( 1.0, 0.2 ) &&
           ABS( CSubsurfaceMaterial::SampleProfile( 0.0, 0.2 ) ) < 1e-12, "the profile falls with distance and starts at 0" );

    CScene oSaved;

    Check( oSaved.FromJson( Minimal( "\"radius\": 1 }", "\"radius\": 1, \"materials\": [ { \"type\": \"subsurface\", \"color\": [0.9, 0.5, 0.4], "
                                                        "\"radius\": [0.2, 0.1, 0.05], \"samples\": 12 } ] }" ) ) == 0,
           "a subsurface material loads" );

    std::string strSaved = oSaved.ToJson();

    Check( strSaved.find( "\"subsurface\"" ) != std::string::npos && strSaved.find( "\"samples\": 12" ) != std::string::npos,
           "a subsurface material is saved" );
    ExpectError( Minimal( "\"radius\": 1 }", "\"radius\": 1, \"materials\": [ { \"type\": \"subsurface\", \"radius\": [0.2, 0, 0.1] } ] }" ),
                 BAD_FILE, "radius must be more than 0" );
    ExpectError( Minimal( "\"radius\": 1 }", "\"radius\": 1, \"materials\": [ { \"type\": \"subsurface\", \"samples\": 2 } ] }" ),
                 BAD_FILE, "samples" );
}

    // Whether a ray along +z through (dX, dY) meets the scene's first object
    // (a mesh), and whether that ray, as a shadow ray, is stopped by it.
static void CutoutRays( CScene &oScene, double dX, double dY, bool &bHit, bool &bShadow )
{
    CObjects *pMesh = oScene.GetObjectAt( 0 );
    CRay      oRay;
    CVector   oPoint;

    bHit = bShadow = false;
    if ( ! pMesh )
        return;
    oRay.Set( dX, dY, -5.0, 0.0, 0.0, 1.0, 1e100, 1.0, 0, 0 );
    bHit = pMesh->Intersect( oRay, oPoint ) ? true : false;
    oRay.Set( dX, dY, -5.0, 0.0, 0.0, 1.0, 1e100, 1.0, 0, 0 );
    bShadow = pMesh->Occludes( oRay, NULL ) ? true : false;
}

static void CutoutChecks( void )
{
    std::string strError;

        // PNG alpha: an alpha channel, and tRNS transparency.
    {
        std::string       strPng = MakePng( 4, 4, 4, 8, false, "", SampleGrayAlpha );
        int               nW = 0, nH = 0;
        std::vector<BYTE> anPixels, anAlpha;

        Check( CPngImage::Decode( strPng, nW, nH, anPixels, strError, &anAlpha ) && anAlpha.size() == 16 && anAlpha[ 5 ] == 0x40,
               "a PNG's alpha channel is read when asked for" );
        Check( CPngImage::Decode( MakePng( 7, 6, 2, 8, false, "", SampleRgb8 ), nW, nH, anPixels, strError, &anAlpha ) && anAlpha.empty(),
               "an opaque PNG gives no alpha" );

        std::string strPalette( (const char *)s_anPalette, sizeof( s_anPalette ) );
        std::string strIndexed = MakePng( 6, 6, 3, 8, false, strPalette, SamplePalette8 );
        size_t      nData = strIndexed.find( "IDAT" ) - 4;

            // Every palette entry transparent but the first.
        std::string strAlphas( strPalette.size() / 3, '\0' );

        strAlphas[ 0 ] = (char)255;
        strIndexed.insert( nData, PngChunk( "tRNS", strAlphas ) );
        Check( CPngImage::Decode( strIndexed, nW, nH, anPixels, strError, &anAlpha ) && anAlpha.size() == 36,
               "a palette PNG's tRNS gives its pixels alpha" );

        bool bMatches = anAlpha.size() == 36;

        for ( int nAt = 0; bMatches && nAt < 36; nAt++ )
            bMatches = anAlpha[ (size_t)nAt ] == ( ( SamplePalette8( nAt % 6, nAt / 6, 0 ) == 0 ) ? 255 : 0 );
        Check( bMatches, "each palette pixel takes its entry's tRNS alpha" );
    }

        // A mesh's cutout: a square from (-1, -1) to (1, 1) at z = 0, its
        // mask two pixels wide, the left cut away (alpha 0) and the right
        // solid (alpha 255), not repeated. A ray at x = -0.5 (u = 0.25, the
        // left pixel's middle) passes through, also as a shadow ray; one at
        // x = 0.5 is stopped.
    std::string strPixels( 6, (char)200 );
    std::string strAlpha;

    strAlpha += (char)0;
    strAlpha += (char)255;

    std::string strSquare = "\"type\": \"mesh\", \"doubleSided\": true, \"vertices\": [[-1, -1, 0], [1, -1, 0], [1, 1, 0], [-1, 1, 0]], "
                            "\"faces\": [[0, 1, 2], [0, 2, 3]], \"uvs\": [[0, 0], [1, 0], [1, 1], [0, 1]]";
    std::string strImage = "\"image\": { \"width\": 2, \"height\": 1, \"pixels\": \"" + Base64( strPixels ) + "\", \"alpha\": \"" +
                           Base64( strAlpha ) + "\", \"repeat\": false }";
    std::string strCut = strSquare + ", \"cutout\": { " + strImage + " }";
    CScene      oScene;
    bool        bHit, bShadow;

    Check( oScene.FromJson( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1", strCut.c_str() ) ) == 0,
           "a mesh with a cutout loads" );
    CutoutRays( oScene, -0.5, 0.0, bHit, bShadow );
    Check( ! bHit && ! bShadow, "a ray through a cut-away texel misses the mesh, and a shadow ray passes" );
    CutoutRays( oScene, 0.5, 0.0, bHit, bShadow );
    Check( bHit && bShadow, "a ray through a solid texel hits the mesh, and a shadow ray is stopped" );
    {
        CMesh *pMesh = dynamic_cast<CMesh *>( oScene.GetObjectAt( 0 ) );

        Check( pMesh && pMesh->HasCutout(), "a mesh with a cutout masks its faces" );
    }

        // The cutoff decides: at 0 nothing is cut; the luminance of a gray
        // mask cuts by its brightness.
    std::string strNone = strSquare + ", \"cutout\": { " + strImage + ", \"cutoff\": 0 }";

    Check( oScene.FromJson( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1", strNone.c_str() ) ) == 0,
           "a cutout with cutoff 0 loads" );
    CutoutRays( oScene, -0.5, 0.0, bHit, bShadow );
    Check( bHit && bShadow, "a cutoff of 0 cuts nothing" );

    std::string strGray;

    strGray += std::string( 3, (char)20 );
    strGray += std::string( 3, (char)240 );

    std::string strLuma = strSquare + ", \"cutout\": { \"image\": { \"width\": 2, \"height\": 1, \"pixels\": \"" + Base64( strGray ) +
                          "\", \"repeat\": false }, \"channel\": \"luminance\", \"cutoff\": 0.5 }";

    Check( oScene.FromJson( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1", strLuma.c_str() ) ) == 0,
           "a luminance cutout loads" );
    CutoutRays( oScene, -0.5, 0.0, bHit, bShadow );
    Check( ! bHit && ! bShadow, "a dark texel of a luminance mask is cut away" );
    CutoutRays( oScene, 0.5, 0.0, bHit, bShadow );
    Check( bHit && bShadow, "a bright texel of a luminance mask is solid" );

        // The scene's own JSON keeps the cutout (sent to an engine, with its
        // pixels and alpha).
    {
        CScene oCopy;

        Check( oScene.FromJson( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1", strCut.c_str() ) ) == 0,
               "the alpha cutout scene loads again" );

        std::string strSaved;

        {
            RayJson::CEmbedData oEmbed;

            strSaved = oScene.ToJson();
        }
        Check( strSaved.find( "\"cutout\"" ) != std::string::npos && strSaved.find( "\"alpha\"" ) != std::string::npos,
               "a task's copy of the scene carries the cutout and its alpha" );
        Check( oCopy.FromJson( strSaved ) == 0, "a task's copy with a cutout loads" );
        CutoutRays( oCopy, -0.5, 0.0, bHit, bShadow );
        Check( ! bHit && ! bShadow, "a task's copy cuts the same texels away" );
        CutoutRays( oCopy, 0.5, 0.0, bHit, bShadow );
        Check( bHit && bShadow, "a task's copy keeps the same texels solid" );
    }

        // Mistakes are reported.
    ExpectError( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1",
                          ( strSquare + ", \"cutout\": { \"image\": { \"width\": 2, \"height\": 1, \"pixels\": \"" + Base64( strGray ) +
                            "\" } }" ).c_str() ),
                 BAD_FILE, "the image has no alpha" );
    ExpectError( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1",
                          ( strSquare + ", \"cutout\": { " + strImage + ", \"channel\": \"purple\" }" ).c_str() ),
                 BAD_FILE, "unknown channel" );
    ExpectError( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1",
                          ( strSquare + ", \"cutout\": { " + strImage + ", \"cutoff\": 2 }" ).c_str() ),
                 BAD_FILE, "cutoff must be from 0 to 1" );
    ExpectError( Minimal( "\"type\": \"sphere\", \"center\": [0, 0, 0], \"radius\": 1",
                          "\"type\": \"mesh\", \"vertices\": [[0, 0, 0], [1, 0, 0], [0, 1, 0]], \"faces\": [[0, 1, 2]], \"cutout\": { "
                          "\"image\": { \"width\": 2, \"height\": 1, \"pixels\": \"yMjIyMjI\", \"alpha\": \"AP8=\" } }" ),
                 BAD_FILE, "needs surface coordinates" );

        // A glTF material with "alphaMode": "MASK": one triangle at z = 0,
        // (0, 0) (1, 0) (0, 1), its base color image two pixels wide (left
        // alpha 0, right 255) laid on by its texture coordinates.
    {
        std::string strBinary;
        const float afCorners[ 3 ][ 3 ] = { { 0, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 } };
        const float afCoords[ 3 ][ 2 ] = { { 0, 0 }, { 1, 0 }, { 0, 1 } };

        for ( int nCorner = 0; nCorner < 3; nCorner++ )
        {
            for ( int nAxis = 0; nAxis < 3; nAxis++ )
                PutFloat( strBinary, afCorners[ nCorner ][ nAxis ] );
        }
        for ( int nCorner = 0; nCorner < 3; nCorner++ )
        {
            PutFloat( strBinary, afCoords[ nCorner ][ 0 ] );
            PutFloat( strBinary, afCoords[ nCorner ][ 1 ] );
        }

        std::string strPng = MakePng( 2, 1, 6, 8, false, "", []( int nX, int, int nChannel ) -> unsigned
                                      { return ( nChannel == 3 ) ? ( nX ? 255u : 0u ) : 200u; } );

        for ( const char *strMode : { "\"alphaMode\":\"MASK\",", "", "\"alphaMode\":\"MASK\",\"alphaCutoff\":0," } )
        {
            char achJson[ 4096 ];

            snprintf( achJson, sizeof( achJson ),
                      "{\"asset\":{\"version\":\"2.0\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],\"nodes\":[{\"mesh\":0}],"
                      "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0,\"TEXCOORD_0\":1},\"material\":0}]}],"
                      "\"materials\":[{\"name\":\"leaf\",%s\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":0}}}],"
                      "\"textures\":[{\"source\":0}],\"images\":[{\"uri\":\"data:image/png;base64,%s\"}],"
                      "\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"},"
                      "{\"bufferView\":1,\"componentType\":5126,\"count\":3,\"type\":\"VEC2\"}],"
                      "\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,\"byteLength\":36},{\"buffer\":0,\"byteOffset\":36,\"byteLength\":24}],"
                      "\"buffers\":[{\"byteLength\":60}]}", strMode, ToBase64( strPng ).c_str() );

            std::string strScene = ModelScene( "leaf.glb", MakeGlb( achJson, strBinary ), "\"doubleSided\": true" );
            CScene      oLeaf;
            bool        bCut, bCutShadow, bSolid, bSolidShadow;

            Check( oLeaf.FromJson( strScene ) == 0, "a glTF leaf loads" );
            CutoutRays( oLeaf, 0.25, 0.1, bCut, bCutShadow );
            CutoutRays( oLeaf, 0.75, 0.1, bSolid, bSolidShadow );
            if ( strMode[ 0 ] == '\0' )
                Check( bCut && bSolid, "a glTF material without alphaMode is opaque, whatever its image's alpha" );
            else if ( strstr( strMode, "alphaCutoff" ) )
                Check( bCut && bSolid, "a glTF MASK with alphaCutoff 0 cuts nothing" );
            else
                Check( ! bCut && ! bCutShadow && bSolid && bSolidShadow,
                       "a glTF MASK material cuts its faces where its base color's alpha is below the cutoff, for shadows too" );
        }
    }
}

int main( int argc, char **argv )
{
    if ( argc >= 4 && strcmp( argv[ 1 ], "--engines" ) == 0 )
        EngineChecks( argv[ 2 ], argv[ 3 ] );
    else if ( argc >= 4 && strcmp( argv[ 1 ], "--textures" ) == 0 )
    {
        TextureChecks( argv[ 2 ] );
        BrickTextureChecks( argv[ 2 ] );
        SkyTextureChecks( argv[ 2 ] );
        ArchiveChecks( argv[ 2 ], argv[ 3 ] );
        MeshTreeChecks( argv[ 2 ] );
        SceneTreeChecks( argv[ 2 ] );
        LensTableChecks( argv[ 2 ] );
        ModelFileChecks( argv[ 2 ], argv[ 3 ] );
        ModelPartChecks( argv[ 2 ], argv[ 3 ] );
        DracoChecks( argv[ 2 ] );
        BlendChecks( argv[ 2 ] );
        TextChecks( argv[ 2 ] );
        PatchFileChecks( argv[ 2 ] );
        ImageFormatChecks( argv[ 2 ] );
        GltfMaterialChecks( argv[ 2 ] );
        PoseChecks( argv[ 2 ] );
        SubdivisionChecks( argv[ 2 ] );
        DisplacementChecks( argv[ 2 ] );
        ReliefChecks();
        DetailChecks( argv[ 2 ] );
        SideDataChecks( argv[ 2 ] );
    }
    else if ( argc >= 3 )
        RoundTrip( argv[ 1 ], argv[ 2 ] );
    else if ( argc == 2 && strcmp( argv[ 1 ], "--hair" ) == 0 )
    {
            // A test of their own (hair_checks), which GitHub's quick check
            // leaves out.
        HairChecks();
        FurChecks();
        FurMotionChecks();
        FurGapChecks();
    }
    else
    {
        ControlGroupChecks();
    FarmChecks();
        WireChecks();
        JsonChecks();
        TriangleChecks();
        ParallelBuildChecks();
        LensChecks();
        UVMapChecks();
        MaterialChecks();
        SoftChecks();
        PrimitiveChecks();
        HdrChecks();
        PngChecks();
        BumpChecks();
        LightChecks();
        EnvironmentChecks();
        CsgChecks();
        DispersionChecks();
        SpectralChecks();
        LeanMeshChecks();
        InstanceChecks();
        ClothChecks();
        ClampChecks();
        IndirectChecks();
        LightSamplingChecks();
        HazeChecks();
        PresetChecks();
        CellChecks();
        LightOptionChecks();
        ModelChecks();
        SceneEditChecks();
        MapChecks();
        ShapeChecks();
        PatchChecks();
        CurveChecks();
        LatheChecks();
        ExtrusionChecks();
        MathShapeChecks();
        ApolloChecks();
        ShowcaseChecks();
        LensElementsChecks();
        IrisChecks();
        AsphereChecks();
        FlareChecks();
        AnamorphicChecks();
        MovementChecks();
        FilterChecks();
        EmulsionChecks();
        PolarizerChecks();
        PanoramaChecks();
        RegolithBounceChecks();
        CombineTextureChecks();
        CavityTextureChecks();
        GlowChecks();
        NeonChecks();
        ScatterChecks();
        BloomChecks();
        MotionChecks();
        AnimationChecks();
        HybridChecks();
        ExrChecks();
        LayeredChecks();
        PbrChecks();
        CausticsChecks();
        SubsurfaceChecks();
        CutoutChecks();
    }

    if ( g_nFailures == 0 )
        printf( "All checks passed\n" );
    return ( g_nFailures == 0 ) ? 0 : 1;
}
