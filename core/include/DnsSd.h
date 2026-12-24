/*************************************************************************
*   DnsSd                                                                *
*                                                                        *
*   A standing engine as a DNS-SD service (RFC 6763) over multicast DNS  *
*   (RFC 6762): _rayengine._tcp.local, as printers and the like make     *
*   themselves known, so what browses those (avahi-browse, dns-sd) shows *
*   engines too. Only what that takes: the packets are made and read     *
*   here, and sent by RayFarm's sockets.                                 *
*                                                                        *
*************************************************************************/
#ifndef __DNSSD_H__
#define __DNSSD_H__

#include "Farm.h"

#include <stdint.h>
#include <string>
#include <vector>

#define RAY_DNSSD_GROUP     "224.0.0.251"
#define RAY_DNSSD_PORT      5353

namespace RayDnsSd
{
        /// A question for every engine.
    std::string EncodeQuery( void );

        /// Whether a packet asks about oEngine: its service, its records, or
        /// what services there are. bUnicast gets whether the asker wants
        /// the answer sent to it alone.
    bool        IsForEngine( const std::string &strPacket, const RayFarm::SEngine &oEngine, bool &bUnicast );

        /// The records that describe oEngine, at anAddresses (host order).
        /// pstrAsked is the question a plain DNS client asked, which its
        /// answer repeats, or NULL. With bGone, that it is going away.
    std::string EncodeEngine( const RayFarm::SEngine &oEngine, const std::vector<uint32_t> &anAddresses, const std::string *pstrAsked,
                              bool bGone );

        /// The engine a packet describes; false if it describes none.
    bool        DecodeEngine( const std::string &strPacket, RayFarm::SEngine &oEngine );
}

#endif
