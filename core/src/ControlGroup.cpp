#include "ControlGroup.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>

namespace
{
        // The first line of a small file, without its end; empty if there is none.
    std::string FirstLine( const std::string &strFile )
    {
        FILE       *pFile = fopen( strFile.c_str(), "r" );
        char        achLine[ 256 ] = "";

        if ( pFile == NULL )
            return std::string();
        if ( fgets( achLine, sizeof( achLine ), pFile ) == NULL )
            achLine[ 0 ] = '\0';
        fclose( pFile );
        achLine[ strcspn( achLine, "\r\n" ) ] = '\0';
        return achLine;
    }

        // A file of one number; -1 if it holds none ("max", or no such file).
    long long Number( const std::string &strFile )
    {
        std::string strLine = FirstLine( strFile );

        return ( strLine.empty() || strLine[ 0 ] < '0' || strLine[ 0 ] > '9' ) ? -1 : atoll( strLine.c_str() );
    }

        // Files the group has read, which the system drops when it needs the room.
    long long Droppable( const std::string &strFolder )
    {
        FILE       *pFile = fopen( ( strFolder + "/memory.stat" ).c_str(), "r" );
        char        achLine[ 128 ];
        long long   nBytes = 0;

        if ( pFile == NULL )
            return 0;
        while ( fgets( achLine, sizeof( achLine ), pFile ) && sscanf( achLine, "inactive_file %lld", &nBytes ) != 1 )
            ;
        fclose( pFile );
        return nBytes;
    }

    void Tighten( const std::string &strFolder, ControlGroup::SLimits &oLimits )
    {
        std::string strCpus = FirstLine( strFolder + "/cpu.max" );
        long long   nQuota = 0, nPeriod = 0;
        long long   nMost = Number( strFolder + "/memory.max" );
        long long   nHeld = Number( strFolder + "/memory.current" );

            // "<microseconds> <of each so many>", or "max <of each so many>".
        if ( sscanf( strCpus.c_str(), "%lld %lld", &nQuota, &nPeriod ) == 2 && nQuota > 0 && nPeriod > 0 )
        {
            double dCpus = (double)nQuota / (double)nPeriod;

            oLimits.dCpus = ( oLimits.dCpus > 0.0 ) ? (std::min)( oLimits.dCpus, dCpus ) : dCpus;
        }
        if ( nMost >= 0 && nHeld >= 0 )
        {
            long long nLeft = (std::max)( 0LL, nMost - (std::max)( 0LL, nHeld - Droppable( strFolder ) ) );

            oLimits.nMemoryLeft = ( oLimits.nMemoryLeft >= 0 ) ? (std::min)( oLimits.nMemoryLeft, nLeft ) : nLeft;
        }
    }
}

ControlGroup::SLimits ControlGroup::Read( const std::string &strMount, const std::string &strGroup )
{
    SLimits     oLimits;
    std::string strPath = strGroup;

        // A group outside the root this process sees: the root is what there is.
    if ( strPath.find( ".." ) != std::string::npos )
        strPath.clear();
    while ( ! strPath.empty() && strPath != "/" )
    {
        Tighten( strMount + strPath, oLimits );
        strPath = strPath.substr( 0, strPath.rfind( '/' ) );
    }
    Tighten( strMount, oLimits );
    return oLimits;
}

ControlGroup::SLimits ControlGroup::Own( void )
{
#if defined( __linux__ )
    FILE       *pFile = fopen( "/proc/self/cgroup", "r" );
    char        achLine[ 4096 ];
    std::string strGroup;

    if ( pFile == NULL )
        return SLimits();
        // Version 2's line is "0::/its/path"; version 1 has others.
    while ( strGroup.empty() && fgets( achLine, sizeof( achLine ), pFile ) )
    {
        achLine[ strcspn( achLine, "\n" ) ] = '\0';
        if ( strncmp( achLine, "0::/", 4 ) == 0 )
            strGroup = achLine + 3;
    }
    fclose( pFile );
    return strGroup.empty() ? SLimits() : Read( "/sys/fs/cgroup", strGroup );
#else
    return SLimits();
#endif
}
