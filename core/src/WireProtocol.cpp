
#include "WireProtocol.h"
#include "FarmKey.h"
#include "Passes.h"
#include "Scene.h"
#include "SceneJson.h"

#include "Exceptions/StreamException.h"
#include "JSON/ArrayNode.h"
#include "JSON/ObjectNode.h"
#include "Sockets/Socket.h"

#include <algorithm>
#include <chrono>
#include <memory>
#include <string.h>
#include <vector>

namespace
{
    void PutUInt32( std::string &strOut, uint32_t nValue )
    {
        strOut += (char)( ( nValue >> 24 ) & 0xFF );
        strOut += (char)( ( nValue >> 16 ) & 0xFF );
        strOut += (char)( ( nValue >> 8 ) & 0xFF );
        strOut += (char)( nValue & 0xFF );
    }

    uint32_t GetUInt32( const std::string &strIn, size_t nAt )
    {
        return ( (uint32_t)(unsigned char)strIn[ nAt ] << 24 ) | ( (uint32_t)(unsigned char)strIn[ nAt + 1 ] << 16 ) |
               ( (uint32_t)(unsigned char)strIn[ nAt + 2 ] << 8 ) | (uint32_t)(unsigned char)strIn[ nAt + 3 ];
    }

        // A double as its IEEE-754 bits, big-endian: exact, and the same on
        // every platform.
    void PutDouble( std::string &strOut, double dValue )
    {
        uint64_t nBits;

        memcpy( &nBits, &dValue, sizeof( nBits ) );
        PutUInt32( strOut, (uint32_t)( nBits >> 32 ) );
        PutUInt32( strOut, (uint32_t)( nBits & 0xFFFFFFFFu ) );
    }

    double GetDouble( const std::string &strIn, size_t nAt )
    {
        uint64_t    nBits = ( (uint64_t)GetUInt32( strIn, nAt ) << 32 ) | GetUInt32( strIn, nAt + 4 );
        double      dValue;

        memcpy( &dValue, &nBits, sizeof( dValue ) );
        return dValue;
    }

        // Anything outside printable ASCII in a peer's name becomes '?', so
        // it can't disturb a log or a terminal.
    void CleanName( std::string &strName )
    {
        for ( char &chName : strName )
        {
            if ( (unsigned char)chName < 32 || (unsigned char)chName > 126 )
                chName = '?';
        }
    }

        // A tile's header: the trace number, left, top, width, height, and
        // its step and skip (a progressive pass's sparse tiles, TileTracer.h).
    const size_t s_nTileBytes = 7 * 4;
    const size_t s_nCountBytes = (size_t)CRayCounts::KINDS * 8;
        // The most pixels a tile may have.
    const uint64_t s_nMaxTilePixels = 4096u * 4096u;

    void PutTile( std::string &strOut, uint32_t nTrace, const STile &oTile )
    {
        PutUInt32( strOut, nTrace );
        PutUInt32( strOut, (uint32_t)oTile.nLeft );
        PutUInt32( strOut, (uint32_t)oTile.nTop );
        PutUInt32( strOut, (uint32_t)oTile.nWidth );
        PutUInt32( strOut, (uint32_t)oTile.nHeight );
        PutUInt32( strOut, (uint32_t)oTile.nStep );
        PutUInt32( strOut, (uint32_t)oTile.nSkip );
    }

    bool GetTile( const std::string &strIn, uint32_t &nTrace, STile &oTile )
    {
        if ( strIn.size() < s_nTileBytes )
            return false;
        nTrace = GetUInt32( strIn, 0 );
        oTile.nLeft = (int)GetUInt32( strIn, 4 );
        oTile.nTop = (int)GetUInt32( strIn, 8 );
        oTile.nWidth = (int)GetUInt32( strIn, 12 );
        oTile.nHeight = (int)GetUInt32( strIn, 16 );

        uint32_t nStep = GetUInt32( strIn, 20 );
        uint32_t nSkip = GetUInt32( strIn, 24 );

            // A step is a power of two, up to 256.
        if ( nStep == 0 || nStep > 256 || ( nStep & ( nStep - 1 ) ) != 0 || nSkip > 1 )
            return false;
        oTile.nStep = (int)nStep;
        oTile.nSkip = (int)nSkip;
        return oTile.nLeft >= 0 && oTile.nTop >= 0 && oTile.nWidth > 0 && oTile.nHeight > 0 &&
               (uint64_t)oTile.nWidth * (uint64_t)oTile.nHeight <= s_nMaxTilePixels;
    }
}

namespace RayWire
{
    void SendFrame( IASLib::CStream &oStream, uint8_t nTag, const std::string &strPayload )
    {
        std::string strFrame;

            // One write per message, so small messages are not held back
            // waiting for an acknowledgement (Nagle's algorithm).
        strFrame.reserve( 5 + strPayload.size() );
        strFrame += (char)nTag;
        PutUInt32( strFrame, (uint32_t)strPayload.size() );
        strFrame += strPayload;

        oStream.PutBuffer( strFrame.data(), (int)strFrame.size() );
        oStream.Flush();
    }

    bool ReceiveFrame( IASLib::CStream &oStream, uint8_t &nTag, std::string &strPayload, std::atomic<long long> *pnHeard )
    {
        char    chTag;

            // A clean close between messages is not an error.
        if ( oStream.GetBuffer( &chTag, 1 ) != 1 )
            return false;

        nTag = (uint8_t)chTag;

        uint32_t nLength = oStream.GetUInt32();
        if ( nLength > RAY_WIRE_MAX_PAYLOAD )
            throw IASLib::CStreamException( "Message is larger than the protocol allows" );

        strPayload.assign( nLength, '\0' );

            // In parts of 4 MB, saying after each that the peer is there.
        const uint32_t nPart = 4u * 1024u * 1024u;

        for ( uint32_t nAt = 0; nAt < nLength; )
        {
            uint32_t nSize = (std::min)( nPart, nLength - nAt );

            oStream.GetExact( &strPayload[ nAt ], (int)nSize );
            nAt += nSize;
            if ( pnHeard )
                *pnHeard = (long long)std::chrono::duration_cast<std::chrono::milliseconds>(
                               std::chrono::steady_clock::now().time_since_epoch() ).count();
        }
        return true;
    }

    std::string EncodeHello( uint32_t nTasks, const std::string &strName )
    {
        std::string strHello;

        PutUInt32( strHello, RAY_WIRE_MAGIC );
        PutUInt32( strHello, RAY_WIRE_VERSION );
        PutUInt32( strHello, nTasks );
        strHello += strName.substr( 0, RAY_WIRE_MAX_NAME );
        return strHello;
    }

    bool DecodeHello( const std::string &strPayload, uint32_t &nTasks )
    {
        std::string strName;

        return DecodeHello( strPayload, nTasks, strName );
    }

    bool DecodeHello( const std::string &strPayload, uint32_t &nTasks, std::string &strName )
    {
        if ( strPayload.size() < 12 || strPayload.size() > 12 + RAY_WIRE_MAX_NAME ||
             GetUInt32( strPayload, 0 ) != RAY_WIRE_MAGIC || GetUInt32( strPayload, 4 ) != RAY_WIRE_VERSION )
            return false;
        nTasks = GetUInt32( strPayload, 8 );
        strName = strPayload.substr( 12 );
        CleanName( strName );
        return nTasks >= 1 && nTasks <= RAY_WIRE_MAX_TASKS;
    }

    bool ReceiveSmallFrame( IASLib::CSocket &oSocket, uint8_t &nTag, std::string &strPayload, uint32_t nMaxPayload, int nTimeoutMs )
    {
        auto tEnd = std::chrono::steady_clock::now() + std::chrono::milliseconds( nTimeoutMs );
        auto Read = [ & ]( std::string &strInto, size_t nBytes )
        {
            strInto.assign( nBytes, '\0' );
            for ( size_t nAt = 0; nAt < nBytes; )
            {
                long long nLeft = (long long)std::chrono::duration_cast<std::chrono::milliseconds>(
                                      tEnd - std::chrono::steady_clock::now() ).count();

                if ( nLeft <= 0 )
                    return false;

                int nRead = oSocket.ReadWithTimeout( &strInto[ nAt ], (int)( nBytes - nAt ), (int)nLeft );

                if ( nRead == IASLib::CSocket::READ_TIMEOUT )
                    continue;
                if ( nRead <= 0 )
                    return false;
                nAt += (size_t)nRead;
            }
            return true;
        };
        std::string strHead;

        if ( ! Read( strHead, 5 ) )
            return false;
        nTag = (uint8_t)strHead[ 0 ];

        uint32_t nLength = GetUInt32( strHead, 1 );

        return nLength <= nMaxPayload && Read( strPayload, nLength );
    }

    std::string EncodeGreeting( const std::string &strName )
    {
        std::string strGreeting;

        PutUInt32( strGreeting, RAY_WIRE_MAGIC );
        PutUInt32( strGreeting, RAY_WIRE_VERSION );
        strGreeting += strName.substr( 0, RAY_WIRE_MAX_NAME );
        return strGreeting;
    }

    bool DecodeGreeting( const std::string &strPayload, uint32_t &nVersion, std::string &strName )
    {
        if ( strPayload.size() < 8 || GetUInt32( strPayload, 0 ) != RAY_WIRE_MAGIC )
            return false;
        nVersion = GetUInt32( strPayload, 4 );
        strName = strPayload.substr( 8, RAY_WIRE_MAX_NAME );
        CleanName( strName );
        return true;
    }

    std::string EncodeRefusal( ERefusal eWhy )
    {
        std::string strRefusal;

        PutUInt32( strRefusal, RAY_WIRE_MAGIC );
        PutUInt32( strRefusal, RAY_WIRE_VERSION );
        PutUInt32( strRefusal, (uint32_t)eWhy );
        return strRefusal;
    }

    bool DecodeRefusal( const std::string &strPayload, uint32_t &nVersion, uint32_t &nWhy )
    {
        if ( strPayload.size() < 12 || GetUInt32( strPayload, 0 ) != RAY_WIRE_MAGIC )
            return false;
        nVersion = GetUInt32( strPayload, 4 );
        nWhy = GetUInt32( strPayload, 8 );
        return true;
    }

    std::string EncodeChallenge( bool bWantsKey, const std::string &strNonce )
    {
        std::string strChallenge;

        PutUInt32( strChallenge, bWantsKey ? 1 : 0 );
        return strChallenge + strNonce;
    }

    bool DecodeChallenge( const std::string &strPayload, bool &bWantsKey, std::string &strNonce )
    {
        if ( strPayload.size() != 4 + RAY_FARM_NONCE_SIZE || GetUInt32( strPayload, 0 ) > 1 )
            return false;
        bWantsKey = ( GetUInt32( strPayload, 0 ) == 1 );
        strNonce = strPayload.substr( 4 );
        return true;
    }

    std::string EncodeAnswer( const std::string &strNonce, const std::string &strProof, const std::string &strTerms )
    {
        std::string strAnswer = strNonce + strProof;

        strAnswer.resize( 2 * RAY_FARM_NONCE_SIZE, '\0' );
        return strAnswer + strTerms;
    }

    bool DecodeAnswer( const std::string &strPayload, std::string &strNonce, std::string &strProof, std::string &strTerms )
    {
        if ( strPayload.size() < 2 * RAY_FARM_NONCE_SIZE )
            return false;
        strNonce = strPayload.substr( 0, RAY_FARM_NONCE_SIZE );
        strProof = strPayload.substr( RAY_FARM_NONCE_SIZE, RAY_FARM_NONCE_SIZE );
        strTerms = strPayload.substr( 2 * RAY_FARM_NONCE_SIZE );
        return true;
    }

    std::string EncodeTerms( const STerms &oTerms )
    {
        std::string strTerms;

        PutUInt32( strTerms, (uint32_t)oTerms.nPriority );
        PutUInt32( strTerms, (uint32_t)( oTerms.nMemory >> 32 ) );
        PutUInt32( strTerms, (uint32_t)( oTerms.nMemory & 0xFFFFFFFFu ) );
        return strTerms;
    }

    bool DecodeTerms( const std::string &strTerms, STerms &oTerms )
    {
        uint32_t nPriority;

        if ( strTerms.size() != 12 )
            return false;
        nPriority = GetUInt32( strTerms, 0 );
        if ( nPriority < 1 || nPriority > RAY_FARM_MOST_PRIORITY )
            return false;
        oTerms.nPriority = (int)nPriority;
        oTerms.nMemory = ( (uint64_t)GetUInt32( strTerms, 4 ) << 32 ) | GetUInt32( strTerms, 8 );
        return true;
    }

    std::string EncodeShare( uint32_t nShare )
    {
        std::string strShare;

        PutUInt32( strShare, nShare );
        return strShare;
    }

    bool DecodeShare( const std::string &strPayload, uint32_t &nShare )
    {
        if ( strPayload.size() != 4 )
            return false;
        nShare = GetUInt32( strPayload, 0 );
        return nShare <= RAY_WIRE_MAX_TASKS;
    }

    std::string MachineName( void )
    {
        char achName[ 256 ] = { 0 };

#if defined( _WIN32 )
        DWORD nSize = sizeof( achName );

        if ( ! GetComputerNameA( achName, &nSize ) )
            return std::string();
#else
        if ( gethostname( achName, sizeof( achName ) - 1 ) != 0 )
            return std::string();
#endif
        return std::string( achName );
    }

    std::string EncodeFrame( uint32_t nTrace, double dFrame )
    {
        std::string strFrame;

        PutUInt32( strFrame, nTrace );
        PutDouble( strFrame, dFrame );
        return strFrame;
    }

    bool DecodeFrame( const std::string &strPayload, uint32_t &nTrace, double &dFrame )
    {
        if ( strPayload.size() != 12 )
            return false;
        nTrace = GetUInt32( strPayload, 0 );
        dFrame = GetDouble( strPayload, 4 );
        return dFrame == dFrame;
    }

    std::string ForTask( uint32_t nTask, const std::string &strPayload )
    {
        std::string strMessage;

        strMessage.reserve( 4 + strPayload.size() );
        PutUInt32( strMessage, nTask );
        strMessage += strPayload;
        return strMessage;
    }

    bool TaskOf( std::string &strPayload, uint32_t &nTask )
    {
        if ( strPayload.size() < 4 )
            return false;
        nTask = GetUInt32( strPayload, 0 );
        strPayload.erase( 0, 4 );
        return true;
    }

    std::string EncodeHeartbeat( uint32_t nIntervalMs )
    {
        std::string strBeat;

        PutUInt32( strBeat, nIntervalMs );
        return strBeat;
    }

    bool DecodeHeartbeat( const std::string &strPayload, uint32_t &nIntervalMs )
    {
        if ( strPayload.size() != 4 )
            return false;
        nIntervalMs = GetUInt32( strPayload, 0 );
        return nIntervalMs > 0;
    }

    CEncoder::CEncoder( unsigned nSenderId ) :
        m_oSjson( nSenderId, true )
    {
    }

    bool CEncoder::Encode( const IASLib::CJsonNode &oDocument, std::string &strPacket )
    {
        std::vector<unsigned char> aPacket;

        if ( ! m_oSjson.encode( oDocument, aPacket ) )
            return false;
        strPacket.assign( (const char *)aPacket.data(), aPacket.size() );
        return true;
    }

    std::string CEncoder::Scene( CScene &oScene, RayJson::SDataSet &oData )
    {
        RayJson::CEmbedData                     oEmbed;     // engines may not have the scene's files
        RayJson::CDataCollector                 oCollect( oData );
        std::unique_ptr<IASLib::CObjectNode>    pScene( oScene.ToJsonTree() );
        std::string                             strPacket;

        Encode( *pScene, strPacket );
        return strPacket;
    }

    CDecoder::CDecoder( unsigned nOwnId, unsigned nPeerId ) :
        m_oSjson( nOwnId ),
        m_nPeerId( nPeerId )
    {
    }

    IASLib::CJsonNode *CDecoder::Decode( const std::string &strPacket )
    {
        IASLib::CJsonNode *pDocument = m_oSjson.decode( (const unsigned char *)strPacket.data(), strPacket.size(), m_nPeerId );

        if ( pDocument == NULL )
            m_strError = "a packet could not be decoded: " + m_oSjson.lastErrorText();
        return pDocument;
    }

    bool CDecoder::Scene( const std::string &strPacket, CScene &oScene, const RayJson::SDataSet &oData )
    {
        std::unique_ptr<IASLib::CJsonNode> pScene( Decode( strPacket ) );
        RayJson::CDataSource               oSource( oData );

        if ( ! pScene )
            return false;
        if ( oScene.FromJsonTree( *pScene ) != 0 )
        {
            m_strError = std::string( "the scene could not be read: " ) + oScene.GetLoadError();
            return false;
        }
        return true;
    }

    std::string EncodeTile( uint32_t nTrace, const STile &oTile )
    {
        std::string strPayload;

        PutTile( strPayload, nTrace, oTile );
        return strPayload;
    }

    bool DecodeTile( const std::string &strPayload, uint32_t &nTrace, STile &oTile )
    {
        return ( strPayload.size() == s_nTileBytes ) && GetTile( strPayload, nTrace, oTile );
    }

    std::string EncodePixels( uint32_t nTrace, const STile &oTile, const CRayCounts &oCounts, const std::vector<double> &anColors )
    {
        std::string strPayload;

        strPayload.reserve( s_nTileBytes + s_nCountBytes + ( anColors.size() * 8 ) );
        PutTile( strPayload, nTrace, oTile );
        for ( int nKind = 0; nKind < CRayCounts::KINDS; nKind++ )
        {
            PutUInt32( strPayload, (uint32_t)( oCounts.anCounts[ nKind ] >> 32 ) );
            PutUInt32( strPayload, (uint32_t)( oCounts.anCounts[ nKind ] & 0xFFFFFFFFu ) );
        }
        for ( size_t nIndex = 0; nIndex < anColors.size(); nIndex++ )
            PutDouble( strPayload, anColors[ nIndex ] );
        return strPayload;
    }

    bool DecodePixels( const std::string &strPayload, uint32_t &nTrace, STile &oTile, CRayCounts &oCounts, std::vector<double> &anColors )
    {
        if ( ! GetTile( strPayload, nTrace, oTile ) )
            return false;

            // Three values a pixel, or ten when the tile carries passes
            // (Passes.h) after its colors.
        size_t nPixels = (size_t)oTile.Pixels();
        size_t nValues = nPixels * 3;

        if ( strPayload.size() == s_nTileBytes + s_nCountBytes + ( nPixels * ( 3 + RayPasses::VALUES ) * 8 ) )
            nValues = nPixels * ( 3 + RayPasses::VALUES );
        else if ( strPayload.size() != s_nTileBytes + s_nCountBytes + ( nValues * 8 ) )
            return false;
        for ( int nKind = 0; nKind < CRayCounts::KINDS; nKind++ )
            oCounts.anCounts[ nKind ] = ( (uint64_t)GetUInt32( strPayload, s_nTileBytes + nKind * 8 ) << 32 ) |
                                        GetUInt32( strPayload, s_nTileBytes + nKind * 8 + 4 );
        anColors.resize( nValues );
        for ( size_t nIndex = 0; nIndex < nValues; nIndex++ )
            anColors[ nIndex ] = GetDouble( strPayload, s_nTileBytes + s_nCountBytes + ( nIndex * 8 ) );
        return true;
    }

    std::string ToReadable( uint8_t nTag, const std::string &strPayload )
    {
        IASLib::CObjectNode oDocument;
        uint32_t            nTrace;
        STile               oTile;

        if ( nTag == MESSAGE_TILE )
        {
            if ( ! DecodeTile( strPayload, nTrace, oTile ) )
                return "";
        }
        else if ( nTag == MESSAGE_PIXELS )
        {
            CRayCounts          oCounts;
            std::vector<double> anColors;

            if ( ! DecodePixels( strPayload, nTrace, oTile, oCounts, anColors ) )
                return "";
            oDocument.put( "rays", (double)oCounts.anCounts[ CRayCounts::CAMERA ] );

            IASLib::CObjectNode *pCounts = oDocument.putObject( "rayCounts" );

            for ( int nKind = 0; nKind < CRayCounts::KINDS; nKind++ )
                pCounts->put( CRayCounts::Name( nKind ), (double)oCounts.anCounts[ nKind ] );

            IASLib::CArrayNode *pPixels = oDocument.putArray( "pixels" );

            for ( size_t nAt = 0; nAt < (size_t)oTile.Pixels() * 3; nAt += 3 )
                pPixels->addArray()->add( anColors[ nAt ] )->add( anColors[ nAt + 1 ] )->add( anColors[ nAt + 2 ] );
        }
        else
            return "";
        oDocument.put( "trace", (double)nTrace );
        oDocument.put( "left", oTile.nLeft );
        oDocument.put( "top", oTile.nTop );
        oDocument.put( "width", oTile.nWidth );
        oDocument.put( "height", oTile.nHeight );
        if ( oTile.nStep != 1 || oTile.nSkip )
        {
            oDocument.put( "step", oTile.nStep );
            oDocument.put( "skip", oTile.nSkip );
        }
        return oDocument.toJson( 2 );
    }
}
