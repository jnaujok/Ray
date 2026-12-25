#include "DnsSd.h"
#include "Farm.h"
#include "WireProtocol.h"

#include "Sockets/Socket.h"

#include <algorithm>
#include <chrono>
#include <random>
#include <string.h>

#if defined( _WIN32 )
#include <iphlpapi.h>
#else
#include <errno.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <poll.h>
#endif

namespace
{
    const uint32_t  FARM_MAGIC = 0x52415946;        // "RAYF"
    const uint8_t   FARM_FORMAT = 1;                // of these messages
    const uint8_t   KIND_QUERY = 1, KIND_ENGINE = 2;

        // How often an engine says it is there unasked, and looks at which
        // networks the machine is on.
    const int       ANNOUNCE_MS = 5000;
        // The most questions an engine answers a second.
    const int       MOST_ANSWERS = 50;
        // How far messages go: not past a router. Multicast DNS asks for 255.
    const int       FARM_HOPS = 1, DNSSD_HOPS = 255;

    long long NowMs( void )
    {
        return (long long)std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now().time_since_epoch() ).count();
    }

    void PutBytes( std::string &strInto, uint64_t nValue, int nBytes )
    {
        for ( int nByte = nBytes - 1; nByte >= 0; nByte-- )
            strInto += (char)( ( nValue >> ( 8 * nByte ) ) & 0xFF );
    }

    void PutText( std::string &strInto, const std::string &strText, size_t nMost )
    {
        std::string strCut = strText.substr( 0, nMost );

        strInto += (char)strCut.size();
        strInto += strCut;
    }

        // Reads a message a piece at a time; once a piece isn't there,
        // everything after it fails.
    class CReader
    {
        protected:
            const std::string  &m_strFrom;
            size_t              m_nAt;

        public:
            bool                m_bGood;

            explicit CReader( const std::string &strFrom ) : m_strFrom( strFrom ), m_nAt( 0 ), m_bGood( true ) {}

            uint64_t Number( int nBytes )
            {
                uint64_t nValue = 0;

                if ( ! m_bGood || m_strFrom.size() - m_nAt < (size_t)nBytes )
                {
                    m_bGood = false;
                    return 0;
                }
                while ( nBytes-- > 0 )
                    nValue = ( nValue << 8 ) | (unsigned char)m_strFrom[ m_nAt++ ];
                return nValue;
            }

            size_t Left( void ) const { return m_strFrom.size() - m_nAt; }

                // Printable ASCII only: anything else becomes '?'.
            std::string Text( size_t nMost )
            {
                size_t      nSize = (size_t)Number( 1 );
                std::string strText;

                if ( ! m_bGood || nSize > nMost || m_strFrom.size() - m_nAt < nSize )
                {
                    m_bGood = false;
                    return strText;
                }
                strText = m_strFrom.substr( m_nAt, nSize );
                m_nAt += nSize;
                for ( char &chText : strText )
                {
                    if ( (unsigned char)chText < 32 || (unsigned char)chText > 126 )
                        chText = '?';
                }
                return strText;
            }

            bool Header( uint8_t nKind )
            {
                return Number( 4 ) == FARM_MAGIC && Number( 1 ) == FARM_FORMAT && Number( 1 ) == nKind && m_bGood;
            }
    };

    std::string Header( uint8_t nKind )
    {
        std::string strMessage;

        PutBytes( strMessage, FARM_MAGIC, 4 );
        PutBytes( strMessage, FARM_FORMAT, 1 );
        PutBytes( strMessage, nKind, 1 );
        return strMessage;
    }

    std::string AddressText( uint32_t nAddress )
    {
        return std::to_string( nAddress >> 24 ) + "." + std::to_string( ( nAddress >> 16 ) & 255 ) + "." +
               std::to_string( ( nAddress >> 8 ) & 255 ) + "." + std::to_string( nAddress & 255 );
    }

    uint32_t ReadAddress( const char *strAddress )
    {
        struct in_addr stAddress;

        return ( inet_pton( AF_INET, strAddress, &stAddress ) == 1 ) ? ntohl( stAddress.s_addr ) : 0;
    }

    struct sockaddr_in SocketAddress( uint32_t nAddress, int nPort )
    {
        struct sockaddr_in stAddress;

        memset( &stAddress, 0, sizeof( stAddress ) );
        stAddress.sin_family = AF_INET;
        stAddress.sin_port = htons( (unsigned short)nPort );
        stAddress.sin_addr.s_addr = htonl( nAddress );
        return stAddress;
    }
}

bool RayFarm::IsFarmName( const std::string &strName )
{
    return ! strName.empty() && strName.size() <= RAY_FARM_MAX_NAME && strName[ 0 ] != '-' &&
           strName.find_first_not_of( "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_" ) == std::string::npos;
}

std::string RayFarm::EncodeQuery( const std::string &strFarm )
{
    std::string strMessage = Header( KIND_QUERY );

    PutText( strMessage, strFarm, RAY_FARM_MAX_NAME );
    return strMessage;
}

bool RayFarm::DecodeQuery( const std::string &strMessage, std::string &strFarm )
{
    CReader oReader( strMessage );

    if ( ! oReader.Header( KIND_QUERY ) )
        return false;
    strFarm = oReader.Text( RAY_FARM_MAX_NAME );
    return oReader.m_bGood && ( strFarm.empty() || IsFarmName( strFarm ) );
}

std::string RayFarm::EncodeEngine( const SEngine &oEngine )
{
    std::string strMessage = Header( KIND_ENGINE );

    PutBytes( strMessage, oEngine.nVersion, 4 );
    PutBytes( strMessage, (uint64_t)oEngine.nPort, 4 );
    PutBytes( strMessage, (uint64_t)oEngine.nThreads, 4 );
    PutBytes( strMessage, oEngine.bBusy ? 1 : 0, 1 );
    PutBytes( strMessage, oEngine.nMemory, 8 );
    PutBytes( strMessage, oEngine.nInstance, 8 );
    PutText( strMessage, oEngine.strFarm, RAY_FARM_MAX_NAME );
    PutText( strMessage, oEngine.strName, RAY_WIRE_MAX_NAME );
    PutBytes( strMessage, (uint64_t)oEngine.nRenders, 4 );
    PutBytes( strMessage, (uint64_t)oEngine.nMostRenders, 4 );
    return strMessage;
}

    // Bytes after what is known are left alone, so a later release can add to
    // the message.
bool RayFarm::DecodeEngine( const std::string &strMessage, SEngine &oEngine )
{
    CReader     oReader( strMessage );
    uint64_t    nPort, nThreads;

    if ( ! oReader.Header( KIND_ENGINE ) )
        return false;
    oEngine.nVersion = (uint32_t)oReader.Number( 4 );
    nPort = oReader.Number( 4 );
    nThreads = oReader.Number( 4 );
    oEngine.bBusy = ( oReader.Number( 1 ) & 1 ) != 0;
    oEngine.nMemory = oReader.Number( 8 );
    oEngine.nInstance = oReader.Number( 8 );
    oEngine.strFarm = oReader.Text( RAY_FARM_MAX_NAME );
    oEngine.strName = oReader.Text( RAY_WIRE_MAX_NAME );
    oEngine.nRenders = oEngine.bBusy ? 1 : 0;
    oEngine.nMostRenders = 1;
    if ( oReader.m_bGood && oReader.Left() > 0 )
    {
            // Since 1.7.1; an engine before it takes one at a time.
        oEngine.nRenders = (int)(std::min)( oReader.Number( 4 ), (uint64_t)RAY_FARM_MOST_RENDERS );
        oEngine.nMostRenders = (int)(std::min)( oReader.Number( 4 ), (uint64_t)RAY_FARM_MOST_RENDERS );
    }
    if ( ! oReader.m_bGood || nPort < 1 || nPort > 65535 || nThreads < 1 || nThreads > RAY_WIRE_MAX_TASKS || ! IsFarmName( oEngine.strFarm ) )
        return false;
    oEngine.nPort = (int)nPort;
    oEngine.nThreads = (int)nThreads;
    return true;
}

std::vector<RayFarm::SNetwork> RayFarm::Networks( void )
{
    std::vector<SNetwork> aoNetworks;

#if defined( _WIN32 )
    ULONG               nSize = 16384;
    std::vector<char>   achAdapters;
    ULONG               nResult = ERROR_BUFFER_OVERFLOW;
    const ULONG         nSkip = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;

    for ( int nTry = 0; nTry < 4 && nResult == ERROR_BUFFER_OVERFLOW; nTry++ )
    {
        achAdapters.resize( nSize );
        nResult = GetAdaptersAddresses( AF_INET, nSkip, NULL, (IP_ADAPTER_ADDRESSES *)achAdapters.data(), &nSize );
    }
    if ( nResult != ERROR_SUCCESS )
        return aoNetworks;
    for ( IP_ADAPTER_ADDRESSES *pAdapter = (IP_ADAPTER_ADDRESSES *)achAdapters.data(); pAdapter; pAdapter = pAdapter->Next )
    {
        if ( pAdapter->OperStatus != IfOperStatusUp )
            continue;
        for ( IP_ADAPTER_UNICAST_ADDRESS *pAddress = pAdapter->FirstUnicastAddress; pAddress; pAddress = pAddress->Next )
        {
            SNetwork    oNetwork;
            int         nBits = pAddress->OnLinkPrefixLength;

            oNetwork.nAddress = ntohl( ( (struct sockaddr_in *)pAddress->Address.lpSockaddr )->sin_addr.s_addr );
            oNetwork.nMask = ( nBits <= 0 ) ? 0 : ( nBits >= 32 ) ? 0xFFFFFFFFu : ~( 0xFFFFFFFFu >> nBits );
            oNetwork.bLoopback = ( pAdapter->IfType == IF_TYPE_SOFTWARE_LOOPBACK );
            aoNetworks.push_back( oNetwork );
        }
    }
#else
    struct ifaddrs *pList = NULL;

    if ( getifaddrs( &pList ) != 0 )
        return aoNetworks;
    for ( struct ifaddrs *pAddress = pList; pAddress; pAddress = pAddress->ifa_next )
    {
        SNetwork oNetwork;

        if ( pAddress->ifa_addr == NULL || pAddress->ifa_netmask == NULL || pAddress->ifa_addr->sa_family != AF_INET ||
             ( pAddress->ifa_flags & IFF_UP ) == 0 )
            continue;
        oNetwork.nAddress = ntohl( ( (struct sockaddr_in *)pAddress->ifa_addr )->sin_addr.s_addr );
        oNetwork.nMask = ntohl( ( (struct sockaddr_in *)pAddress->ifa_netmask )->sin_addr.s_addr );
        oNetwork.bLoopback = ( pAddress->ifa_flags & IFF_LOOPBACK ) != 0;
        aoNetworks.push_back( oNetwork );
    }
    freeifaddrs( pList );
#endif
    return aoNetworks;
}

struct RayFarm::CGroupSocket::SHandle
{
    SOCKET  hSocket = NULL_SOCKET;
    int     nHops = 1;
};

RayFarm::CGroupSocket::CGroupSocket( const char *strGroup, int nPort, int nHops ) :
    m_pHandle( new SHandle ),
    m_nGroup( ReadAddress( strGroup ) ),
    m_nPort( nPort )
{
    m_pHandle->nHops = nHops;
}

RayFarm::CGroupSocket::~CGroupSocket( void )
{
    IASLib::CSocket::CloseHandle( m_pHandle->hSocket );
}

bool RayFarm::CGroupSocket::Open( bool bOnGroupPort )
{
    IASLib::CSocket::InitializeNetworking();

    SOCKET  hSocket = socket( AF_INET, SOCK_DGRAM, IPPROTO_UDP );
    int     nOn = 1;

    if ( hSocket == NULL_SOCKET )
        return false;
    IASLib::CSocket::PrepareHandle( hSocket );
    setsockopt( hSocket, SOL_SOCKET, SO_BROADCAST, (const char *)&nOn, sizeof( nOn ) );
#if defined( _WIN32 )
        // Hops and loopback are DWORDs there, and bytes elsewhere.
    DWORD           nHops = (DWORD)m_pHandle->nHops, nLoop = 1;
#else
    unsigned char   nHops = (unsigned char)m_pHandle->nHops, nLoop = 1;
#endif
    setsockopt( hSocket, IPPROTO_IP, IP_MULTICAST_TTL, (const char *)&nHops, sizeof( nHops ) );
    setsockopt( hSocket, IPPROTO_IP, IP_MULTICAST_LOOP, (const char *)&nLoop, sizeof( nLoop ) );
    if ( bOnGroupPort )
    {
            // Shared with the machine's other engines and masters, and for
            // multicast DNS with the system's own.
        setsockopt( hSocket, SOL_SOCKET, SO_REUSEADDR, (const char *)&nOn, sizeof( nOn ) );
#if defined( SO_REUSEPORT )
        setsockopt( hSocket, SOL_SOCKET, SO_REUSEPORT, (const char *)&nOn, sizeof( nOn ) );
#endif
    }

    uint32_t nOwn = INADDR_ANY;

#if defined( __linux__ )
        // Only what is sent to the group: what is sent to this machine on
        // the port of multicast DNS is for the system's own.
    if ( bOnGroupPort && m_nPort == RAY_DNSSD_PORT )
        nOwn = m_nGroup;
#endif

    struct sockaddr_in stAddress = SocketAddress( nOwn, bOnGroupPort ? m_nPort : 0 );

    if ( bind( hSocket, (struct sockaddr *)&stAddress, sizeof( stAddress ) ) != 0 )
    {
        IASLib::CSocket::CloseHandle( hSocket );
        return false;
    }
    m_pHandle->hSocket = hSocket;
    return true;
}

void RayFarm::CGroupSocket::Join( const std::vector<SNetwork> &aoNetworks )
{
    std::set<uint32_t> anNow;

    for ( const SNetwork &oNetwork : aoNetworks )
    {
        struct ip_mreq stJoin;

        anNow.insert( oNetwork.nAddress );
        if ( m_anJoined.count( oNetwork.nAddress ) || m_pHandle->hSocket == NULL_SOCKET )
            continue;
        stJoin.imr_multiaddr.s_addr = htonl( m_nGroup );
        stJoin.imr_interface.s_addr = htonl( oNetwork.nAddress );
        setsockopt( m_pHandle->hSocket, IPPROTO_IP, IP_ADD_MEMBERSHIP, (const char *)&stJoin, sizeof( stJoin ) );
    }
        // One that went, and comes back, is joined again.
    m_anJoined = anNow;
}

void RayFarm::CGroupSocket::SendTo( const std::string &strMessage, uint32_t nAddress, int nPort )
{
    struct sockaddr_in stTo = SocketAddress( nAddress, nPort );

        // It may be lost on the way anyway, so failing to send is no matter.
    if ( m_pHandle->hSocket != NULL_SOCKET )
        (void)sendto( m_pHandle->hSocket, strMessage.data(), (int)strMessage.size(), 0, (struct sockaddr *)&stTo, sizeof( stTo ) );
}

void RayFarm::CGroupSocket::SendToGroup( const std::string &strMessage, const std::vector<SNetwork> &aoNetworks, bool bBroadcast )
{
    for ( const SNetwork &oNetwork : aoNetworks )
    {
        struct in_addr stFrom;

        stFrom.s_addr = htonl( oNetwork.nAddress );
        if ( m_pHandle->hSocket != NULL_SOCKET &&
             setsockopt( m_pHandle->hSocket, IPPROTO_IP, IP_MULTICAST_IF, (const char *)&stFrom, sizeof( stFrom ) ) == 0 )
            SendTo( strMessage, m_nGroup, m_nPort );
            // A network of one or two addresses has no broadcast.
        if ( bBroadcast && ( oNetwork.nMask & 3 ) == 0 )
            SendTo( strMessage, oNetwork.Broadcast(), m_nPort );
    }
}

bool RayFarm::CGroupSocket::Receive( std::string &strMessage, uint32_t &nAddress, int &nPort, int nWaitMs )
{
    SOCKET              hSocket = m_pHandle->hSocket;
    char                achMessage[ RAY_FARM_MAX_MESSAGE + 1 ];
    struct sockaddr_in  stFrom;
    socklen_t           nFrom = (socklen_t)sizeof( stFrom );

    if ( hSocket == NULL_SOCKET )
        return false;
#if defined( _WIN32 )
    fd_set  setRead;
    timeval tvWait = { nWaitMs / 1000, ( nWaitMs % 1000 ) * 1000 };

    FD_ZERO( &setRead );
    FD_SET( hSocket, &setRead );
    if ( select( 0, &setRead, NULL, NULL, &tvWait ) <= 0 )
        return false;
#else
    struct pollfd stPoll = { hSocket, POLLIN, 0 };

    if ( poll( &stPoll, 1, nWaitMs ) <= 0 )
        return false;
#endif

    int nRead = (int)recvfrom( hSocket, achMessage, sizeof( achMessage ), 0, (struct sockaddr *)&stFrom, &nFrom );

    if ( nRead <= 0 || (size_t)nRead > RAY_FARM_MAX_MESSAGE || stFrom.sin_family != AF_INET )
        return false;
    strMessage.assign( achMessage, (size_t)nRead );
    nAddress = ntohl( stFrom.sin_addr.s_addr );
    nPort = ntohs( stFrom.sin_port );
    return true;
}

RayFarm::CAnnouncer::CAnnouncer( const std::string &strBind, std::function<SEngine( void )> fnDescribe ) :
    m_fnDescribe( std::move( fnDescribe ) ),
    m_nOnly( strBind.empty() ? 0 : ReadAddress( strBind.c_str() ) ),
    m_nInstance( 0 ),
    m_bStop( false )
{
    std::random_device oRandom;

        // An address that isn't IPv4 is on none of the networks looked at.
    if ( ! strBind.empty() && m_nOnly == 0 && strBind != "0.0.0.0" && strBind != "::" )
        m_nOnly = 0xFFFFFFFFu;
    while ( m_nInstance == 0 )
        m_nInstance = ( (uint64_t)oRandom() << 32 ) ^ (uint64_t)oRandom();
}

void RayFarm::CAnnouncer::Start( void )
{
    m_oThread = std::thread( [ this ] { Run(); } );
}

void RayFarm::CAnnouncer::Stop( void )
{
    m_bStop = true;
    if ( m_oThread.joinable() )
        m_oThread.join();
}

std::vector<RayFarm::SNetwork> RayFarm::CAnnouncer::ServedNetworks( void ) const
{
    std::vector<SNetwork> aoServed;

    for ( const SNetwork &oNetwork : Networks() )
    {
        if ( m_nOnly == 0 || oNetwork.nAddress == m_nOnly )
            aoServed.push_back( oNetwork );
    }
    return aoServed;
}

void RayFarm::CAnnouncer::Run( void )
{
    CGroupSocket            oFarm( RAY_FARM_GROUP, RAY_FARM_PORT, FARM_HOPS );
    CGroupSocket            oDnsSd( RAY_DNSSD_GROUP, RAY_DNSSD_PORT, DNSSD_HOPS );
    bool                    bFarm = oFarm.Open( true );
    bool                    bDnsSd = oDnsSd.Open( true );
    std::vector<SNetwork>   aoNetworks;
    long long               nNextMs = 0;
    long long               nSecond = 0;
    int                     nAnswers = 0;
    int                     nSaid = 0;

    auto Describe = [ this ]
    {
        SEngine oEngine = m_fnDescribe();

        oEngine.nInstance = m_nInstance;
        return oEngine;
    };
        // To each network, the engine's address on that one: the others may
        // be out of reach from it.
    auto TellDnsSd = [ & ]( const SEngine &oEngine, bool bGone )
    {
        for ( const SNetwork &oNetwork : aoNetworks )
            oDnsSd.SendToGroup( RayDnsSd::EncodeEngine( oEngine, { oNetwork.nAddress }, NULL, bGone ), { oNetwork }, false );
    };
        // Only for someone on a network it serves, and not too often: a
        // question's sender is easily made up, and the answer goes there.
    auto MayAnswer = [ & ]( uint32_t nAddress )
    {
        long long nNow = NowMs() / 1000;

        if ( nNow != nSecond )
        {
            nSecond = nNow;
            nAnswers = 0;
        }
        return std::any_of( aoNetworks.begin(), aoNetworks.end(), [ & ]( const SNetwork &oNetwork ) { return oNetwork.Has( nAddress ); } ) &&
               nAnswers++ < MOST_ANSWERS;
    };

    while ( ! m_bStop )
    {
        std::string strMessage, strFarm;
        uint32_t    nAddress = 0;
        int         nPort = 0;

        if ( NowMs() >= nNextMs )
        {
                // The machine may have joined another network since.
            aoNetworks = ServedNetworks();
            oFarm.Join( aoNetworks );
            oDnsSd.Join( aoNetworks );
            oFarm.SendToGroup( EncodeEngine( Describe() ), aoNetworks, true );
                // Twice, as multicast DNS asks; then only when asked.
            if ( nSaid++ < 2 )
                TellDnsSd( Describe(), false );
            nNextMs = NowMs() + ( ( nSaid < 2 ) ? 1000 : ANNOUNCE_MS );
        }
        if ( bFarm && oFarm.Receive( strMessage, nAddress, nPort, bDnsSd ? 50 : 100 ) && DecodeQuery( strMessage, strFarm ) )
        {
            SEngine oEngine = Describe();

            if ( ( strFarm.empty() || strFarm == oEngine.strFarm ) && MayAnswer( nAddress ) )
                oFarm.SendTo( EncodeEngine( oEngine ), nAddress, nPort );
        }
        if ( bDnsSd && oDnsSd.Receive( strMessage, nAddress, nPort, bFarm ? 50 : 100 ) )
        {
            SEngine oEngine = Describe();
            bool    bUnicast = false;

            if ( RayDnsSd::IsForEngine( strMessage, oEngine, bUnicast ) && MayAnswer( nAddress ) )
            {
                std::vector<uint32_t> anAddresses;

                for ( const SNetwork &oNetwork : aoNetworks )
                {
                    if ( oNetwork.Has( nAddress ) )
                        anAddresses.assign( 1, oNetwork.nAddress );
                }
                    // A plain DNS client, on a port of its own, or everyone.
                if ( nPort != RAY_DNSSD_PORT )
                    oDnsSd.SendTo( RayDnsSd::EncodeEngine( oEngine, anAddresses, &strMessage, false ), nAddress, nPort );
                else if ( bUnicast )
                    oDnsSd.SendTo( RayDnsSd::EncodeEngine( oEngine, anAddresses, NULL, false ), nAddress, nPort );
                else
                    TellDnsSd( oEngine, false );
            }
        }
        if ( ! bFarm && ! bDnsSd )
            std::this_thread::sleep_for( std::chrono::milliseconds( 100 ) );
    }
    TellDnsSd( Describe(), true );
}

RayFarm::CFinder::CFinder( const std::string &strFarm ) :
    m_strFarm( strFarm ),
    m_oAsking( RAY_FARM_GROUP, RAY_FARM_PORT, FARM_HOPS ),
    m_oGroup( RAY_FARM_GROUP, RAY_FARM_PORT, FARM_HOPS ),
    m_oDnsSd( RAY_DNSSD_GROUP, RAY_DNSSD_PORT, DNSSD_HOPS ),
    m_bGroup( false ),
    m_bDnsSd( false )
{
}

bool RayFarm::CFinder::Open( void )
{
    if ( ! m_oAsking.Open( false ) )
        return false;
    m_bGroup = m_oGroup.Open( true );
    m_bDnsSd = m_oDnsSd.Open( false );
    return true;
}

void RayFarm::CFinder::Ask( void )
{
    std::vector<SNetwork> aoNetworks = Networks();

    m_oGroup.Join( aoNetworks );
    m_oAsking.SendToGroup( EncodeQuery( m_strFarm ), aoNetworks, true );
    m_oDnsSd.SendToGroup( RayDnsSd::EncodeQuery(), aoNetworks, false );
}

bool RayFarm::CFinder::Hear( SEngine &oEngine, int nWaitMs )
{
    long long nEnd = NowMs() + nWaitMs;

    do
    {
        CGroupSocket *apSockets[ 3 ] = { &m_oAsking, m_bGroup ? &m_oGroup : NULL, m_bDnsSd ? &m_oDnsSd : NULL };

        for ( int nSocket = 0; nSocket < 3; nSocket++ )
        {
            std::string strMessage;
            uint32_t    nAddress = 0;
            int         nPort = 0;

                // Answers first; what else there is, without waiting.
            if ( apSockets[ nSocket ] == NULL || ! apSockets[ nSocket ]->Receive( strMessage, nAddress, nPort, ( nSocket == 0 ) ? 10 : 0 ) )
                continue;
            if ( ! ( ( nSocket == 2 ) ? RayDnsSd::DecodeEngine( strMessage, oEngine ) : DecodeEngine( strMessage, oEngine ) ) ||
                 ( ! m_strFarm.empty() && oEngine.strFarm != m_strFarm ) || ! m_anHeard.insert( oEngine.nInstance ).second )
                continue;
            oEngine.strAddress = AddressText( nAddress );
            return true;
        }
    } while ( NowMs() < nEnd );
    return false;
}
