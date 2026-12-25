#include "DnsSd.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>

namespace
{
    const int TYPE_A = 1, TYPE_PTR = 12, TYPE_TXT = 16, TYPE_SRV = 33, TYPE_ANY = 255;
    const int CLASS_IN = 1;
        // In a question's class: the answer may come to the asker alone. In
        // a record's: it replaces any older one.
    const int TOP_BIT = 0x8000;
    const int FLAG_RESPONSE = 0x8000, FLAG_AUTHORITY = 0x0400;
        // How long records may be kept, in seconds, and by a plain client.
    const uint32_t KEEP = 120, KEEP_PLAIN = 10;
        // More of anything than a packet about an engine has.
    const int MOST_ENTRIES = 64;

    const char *const SERVICE = "_rayengine._tcp.local";
    const char *const SERVICES = "_services._dns-sd._udp.local";

    typedef std::vector<std::string> TName;     // its labels

    void Put16( std::string &strInto, int nValue )
    {
        strInto += (char)( ( nValue >> 8 ) & 0xFF );
        strInto += (char)( nValue & 0xFF );
    }

    void Put32( std::string &strInto, uint32_t nValue )
    {
        Put16( strInto, (int)( nValue >> 16 ) );
        Put16( strInto, (int)( nValue & 0xFFFF ) );
    }

    int Get16( const std::string &strFrom, size_t nAt )
    {
        return ( (int)(unsigned char)strFrom[ nAt ] << 8 ) | (int)(unsigned char)strFrom[ nAt + 1 ];
    }

    TName Split( const std::string &strDotted )
    {
        TName   astrLabels;
        size_t  nFrom = 0;

        for ( size_t nDot; ( nDot = strDotted.find( '.', nFrom ) ) != std::string::npos; nFrom = nDot + 1 )
            astrLabels.push_back( strDotted.substr( nFrom, nDot - nFrom ) );
        astrLabels.push_back( strDotted.substr( nFrom ) );
        return astrLabels;
    }

    void PutName( std::string &strInto, const TName &astrLabels )
    {
        for ( const std::string &strLabel : astrLabels )
        {
            strInto += (char)( strLabel.size() & 63 );
            strInto += strLabel.substr( 0, 63 );
        }
        strInto += '\0';
    }

        // Reads a name at nAt, following its pointers, and leaves nAt after
        // it. Each pointer must go back, so none can go round.
    bool ReadName( const std::string &strFrom, size_t &nAt, TName &astrLabels )
    {
        size_t  nRead = nAt;
        size_t  nLeast = nAt;
        size_t  nLength = 0;
        bool    bJumped = false;

        astrLabels.clear();
        for ( ;; )
        {
            if ( nRead >= strFrom.size() )
                return false;

            size_t nLabel = (unsigned char)strFrom[ nRead ];

            if ( ( nLabel & 0xC0 ) == 0xC0 )
            {
                if ( nRead + 2 > strFrom.size() )
                    return false;

                size_t nTo = (size_t)( Get16( strFrom, nRead ) & 0x3FFF );

                if ( ! bJumped )
                    nAt = nRead + 2;
                bJumped = true;
                if ( nTo >= nLeast )
                    return false;
                nLeast = nTo;
                nRead = nTo;
                continue;
            }
            if ( nLabel > 63 || nRead + 1 + nLabel > strFrom.size() )
                return false;
            nRead += 1 + nLabel;
            if ( nLabel == 0 )
                break;
            nLength += nLabel + 1;
            if ( nLength > 255 )
                return false;
            astrLabels.push_back( strFrom.substr( nRead - nLabel, nLabel ) );
        }
        if ( ! bJumped )
            nAt = nRead;
        return true;
    }

    bool SameName( const TName &astrOne, const TName &astrOther )
    {
        if ( astrOne.size() != astrOther.size() )
            return false;
        for ( size_t nLabel = 0; nLabel < astrOne.size(); nLabel++ )
        {
            if ( astrOne[ nLabel ].size() != astrOther[ nLabel ].size() )
                return false;
            for ( size_t nChar = 0; nChar < astrOne[ nLabel ].size(); nChar++ )
            {
                if ( tolower( (unsigned char)astrOne[ nLabel ][ nChar ] ) != tolower( (unsigned char)astrOther[ nLabel ][ nChar ] ) )
                    return false;
            }
        }
        return true;
    }

        // The engine's own name in the service, such as "render1-7997".
    TName InstanceName( const RayFarm::SEngine &oEngine )
    {
        TName       astrLabels = Split( SERVICE );
        std::string strPort = "-" + std::to_string( oEngine.nPort );

        astrLabels.insert( astrLabels.begin(), oEngine.strName.substr( 0, 63 - strPort.size() ) + strPort );
        return astrLabels;
    }

        // A host name nobody else has: the machine's own belongs to the
        // system's multicast DNS, which would take this for a rival.
    TName HostName( const RayFarm::SEngine &oEngine )
    {
        char achName[ 48 ];

        snprintf( achName, sizeof( achName ), "rayengine-%016llx", (unsigned long long)oEngine.nInstance );
        return TName{ achName, "local" };
    }

    void PutRecord( std::string &strInto, const TName &astrName, int nType, int nClass, uint32_t nKeep, const std::string &strData )
    {
        PutName( strInto, astrName );
        Put16( strInto, nType );
        Put16( strInto, nClass );
        Put32( strInto, nKeep );
        Put16( strInto, (int)strData.size() );
        strInto += strData;
    }

    void PutText( std::string &strInto, const std::string &strText )
    {
        std::string strCut = strText.substr( 0, 255 );

        strInto += (char)strCut.size();
        strInto += strCut;
    }
}

std::string RayDnsSd::EncodeQuery( void )
{
    std::string strPacket;

    Put16( strPacket, 0 );      // id
    Put16( strPacket, 0 );      // flags: a question
    Put16( strPacket, 1 );
    Put16( strPacket, 0 );
    Put16( strPacket, 0 );
    Put16( strPacket, 0 );
    PutName( strPacket, Split( SERVICE ) );
    Put16( strPacket, TYPE_PTR );
    Put16( strPacket, CLASS_IN | TOP_BIT );
    return strPacket;
}

bool RayDnsSd::IsForEngine( const std::string &strPacket, const RayFarm::SEngine &oEngine, bool &bUnicast )
{
    size_t  nAt = 12;
    bool    bFor = false;

    bUnicast = false;
    if ( strPacket.size() < 12 || ( Get16( strPacket, 2 ) & 0xF800 ) != 0 )
        return false;       // an answer, or not a plain question

    int nQuestions = Get16( strPacket, 4 );

    for ( int nQuestion = 0; nQuestion < nQuestions && nQuestion < MOST_ENTRIES; nQuestion++ )
    {
        TName astrName;

        if ( ! ReadName( strPacket, nAt, astrName ) || nAt + 4 > strPacket.size() )
            return false;

        int  nType = Get16( strPacket, nAt );
        int  nClass = Get16( strPacket, nAt + 2 );
        bool bAny = ( nType == TYPE_ANY );

        nAt += 4;
        if ( ( ( bAny || nType == TYPE_PTR ) && ( SameName( astrName, Split( SERVICE ) ) || SameName( astrName, Split( SERVICES ) ) ) ) ||
             ( ( bAny || nType == TYPE_SRV || nType == TYPE_TXT ) && SameName( astrName, InstanceName( oEngine ) ) ) ||
             ( ( bAny || nType == TYPE_A ) && SameName( astrName, HostName( oEngine ) ) ) )
        {
            bFor = true;
            bUnicast = bUnicast || ( nClass & TOP_BIT ) != 0;
        }
    }
    return bFor;
}

std::string RayDnsSd::EncodeEngine( const RayFarm::SEngine &oEngine, const std::vector<uint32_t> &anAddresses, const std::string *pstrAsked,
                                    bool bGone )
{
    std::string strPacket;
    std::string strData;
    TName       astrInstance = InstanceName( oEngine );
    TName       astrHost = HostName( oEngine );
        // A plain client gets its question back, and records without the bit
        // it wouldn't know.
    size_t      nAskedEnd = 12;
    TName       astrAsked;
    bool        bPlain = ( pstrAsked != NULL && pstrAsked->size() >= 12 && Get16( *pstrAsked, 4 ) >= 1 &&
                           ReadName( *pstrAsked, nAskedEnd, astrAsked ) && nAskedEnd + 4 <= pstrAsked->size() );
    int         nOwn = bPlain ? CLASS_IN : ( CLASS_IN | TOP_BIT );
    uint32_t    nKeep = bGone ? 0 : bPlain ? KEEP_PLAIN : KEEP;

    Put16( strPacket, bPlain ? Get16( *pstrAsked, 0 ) : 0 );
    Put16( strPacket, FLAG_RESPONSE | FLAG_AUTHORITY );
    Put16( strPacket, bPlain ? 1 : 0 );
    Put16( strPacket, (int)( 4 + anAddresses.size() ) );
    Put16( strPacket, 0 );
    Put16( strPacket, 0 );
    if ( bPlain )
    {
        PutName( strPacket, astrAsked );
        strPacket += pstrAsked->substr( nAskedEnd, 2 );
        Put16( strPacket, Get16( *pstrAsked, nAskedEnd + 2 ) & ~TOP_BIT );
    }

    PutName( strData, astrInstance );
    PutRecord( strPacket, Split( SERVICE ), TYPE_PTR, CLASS_IN, nKeep, strData );
    strData.clear();
    PutName( strData, Split( SERVICE ) );
        // Other services' too, so it is never said to be gone.
    PutRecord( strPacket, Split( SERVICES ), TYPE_PTR, CLASS_IN, bPlain ? KEEP_PLAIN : KEEP, strData );

    strData.clear();
    Put32( strData, 0 );        // priority and weight
    Put16( strData, oEngine.nPort );
    PutName( strData, astrHost );
    PutRecord( strPacket, astrInstance, TYPE_SRV, nOwn, nKeep, strData );

    char achInstance[ 24 ];

    snprintf( achInstance, sizeof( achInstance ), "%016llx", (unsigned long long)oEngine.nInstance );
    strData.clear();
    PutText( strData, "txtvers=1" );
    PutText( strData, "protocol=" + std::to_string( oEngine.nVersion ) );
    PutText( strData, "threads=" + std::to_string( oEngine.nThreads ) );
    PutText( strData, std::string( "busy=" ) + ( oEngine.bBusy ? "1" : "0" ) );
    PutText( strData, "memory=" + std::to_string( oEngine.nMemory ) );
    PutText( strData, "renders=" + std::to_string( oEngine.nRenders ) );
    PutText( strData, "most=" + std::to_string( oEngine.nMostRenders ) );
    PutText( strData, "farm=" + oEngine.strFarm );
    PutText( strData, "name=" + oEngine.strName );
    PutText( strData, std::string( "id=" ) + achInstance );
    PutRecord( strPacket, astrInstance, TYPE_TXT, nOwn, nKeep, strData );

    for ( uint32_t nAddress : anAddresses )
    {
        strData.clear();
        Put32( strData, nAddress );
        PutRecord( strPacket, astrHost, TYPE_A, nOwn, nKeep, strData );
    }
    return strPacket;
}

bool RayDnsSd::DecodeEngine( const std::string &strPacket, RayFarm::SEngine &oEngine )
{
    size_t  nAt = 12;
    TName   astrService = Split( SERVICE );
    bool    bServer = false, bText = false;

    if ( strPacket.size() < 12 || ( Get16( strPacket, 2 ) & FLAG_RESPONSE ) == 0 )
        return false;

    int nQuestions = Get16( strPacket, 4 );
    int nRecords = Get16( strPacket, 6 ) + Get16( strPacket, 8 ) + Get16( strPacket, 10 );

    if ( nQuestions > MOST_ENTRIES || nRecords > MOST_ENTRIES )
        return false;
    oEngine = RayFarm::SEngine();
    for ( int nQuestion = 0; nQuestion < nQuestions; nQuestion++ )
    {
        TName astrName;

        if ( ! ReadName( strPacket, nAt, astrName ) || nAt + 4 > strPacket.size() )
            return false;
        nAt += 4;
    }
    for ( int nRecord = 0; nRecord < nRecords; nRecord++ )
    {
        TName astrName;

        if ( ! ReadName( strPacket, nAt, astrName ) || nAt + 10 > strPacket.size() )
            return false;

        int     nType = Get16( strPacket, nAt );
        bool    bGone = ( Get16( strPacket, nAt + 4 ) == 0 && Get16( strPacket, nAt + 6 ) == 0 );
        size_t  nLength = (size_t)Get16( strPacket, nAt + 8 );
        size_t  nData = nAt + 10;

        nAt = nData + nLength;
        if ( nAt > strPacket.size() )
            return false;
        if ( bGone || astrName.size() != astrService.size() + 1 ||
             ! SameName( TName( astrName.begin() + 1, astrName.end() ), astrService ) )
            continue;
        if ( nType == TYPE_SRV && nLength >= 7 )
        {
            oEngine.nPort = Get16( strPacket, nData + 4 );
            bServer = true;
        }
        else if ( nType == TYPE_TXT )
        {
            bText = true;
            for ( size_t nText = nData; nText < nAt; )
            {
                size_t      nSize = (unsigned char)strPacket[ nText ];
                std::string strText = strPacket.substr( nText + 1, ( nText + 1 + nSize <= nAt ) ? nSize : nAt - nText - 1 );
                size_t      nEquals = strText.find( '=' );
                std::string strKey = strText.substr( 0, nEquals );
                std::string strValue = ( nEquals == std::string::npos ) ? std::string() : strText.substr( nEquals + 1 );

                nText += 1 + nSize;
                if ( strKey == "protocol" )
                    oEngine.nVersion = (uint32_t)strtoul( strValue.c_str(), NULL, 10 );
                else if ( strKey == "threads" )
                    oEngine.nThreads = (int)strtol( strValue.c_str(), NULL, 10 );
                else if ( strKey == "busy" )
                    oEngine.bBusy = ( strValue == "1" );
                else if ( strKey == "memory" )
                    oEngine.nMemory = strtoull( strValue.c_str(), NULL, 10 );
                else if ( strKey == "renders" || strKey == "most" )
                    ( ( strKey == "most" ) ? oEngine.nMostRenders : oEngine.nRenders ) =
                        (int)(std::min)( strtoull( strValue.c_str(), NULL, 10 ), (unsigned long long)RAY_FARM_MOST_RENDERS );
                else if ( strKey == "farm" )
                    oEngine.strFarm = strValue;
                else if ( strKey == "name" )
                    oEngine.strName = strValue;
                else if ( strKey == "id" )
                    oEngine.nInstance = strtoull( strValue.c_str(), NULL, 16 );
            }
        }
    }
    if ( ! bServer || ! bText )
        return false;

        // Through the other message's checks, so both hold to the same.
    RayFarm::SEngine oChecked;

    if ( ! RayFarm::DecodeEngine( RayFarm::EncodeEngine( oEngine ), oChecked ) )
        return false;
    oEngine = oChecked;
    return true;
}
