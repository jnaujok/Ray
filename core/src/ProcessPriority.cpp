/**********************************************************************
*   ProcessPriority.cpp                                                *
*                                                                     *
*   See ProcessPriority.h.                                             *
**********************************************************************/
#include "ProcessPriority.h"

#include <cerrno>
#include <cstdlib>

#if defined( _WIN32 )
#include <windows.h>
#else
#include <sys/resource.h>
#endif

bool RayPriority::SetNice( int nNice )
{
    if ( nNice <= 0 )
        return true;
    if ( nNice > 19 )
        nNice = 19;
#if defined( _WIN32 )
    return SetPriorityClass( GetCurrentProcess(), ( nNice >= 15 ) ? IDLE_PRIORITY_CLASS : BELOW_NORMAL_PRIORITY_CLASS ) != 0;
#else
    errno = 0;
    int nNow = getpriority( PRIO_PROCESS, 0 );
    if ( errno == 0 && nNow >= nNice )
        return true;
    return setpriority( PRIO_PROCESS, 0, nNice ) == 0;
#endif
}

bool RayPriority::ParseNice( const char *strValue, int &nNice )
{
    char *pEnd = NULL;
    long  nParsed;

    if ( strValue == NULL || *strValue == '\0' )
        return false;
    nParsed = strtol( strValue, &pEnd, 10 );
    if ( *pEnd != '\0' || nParsed < 0 || nParsed > 19 )
        return false;
    nNice = (int)nParsed;
    return true;
}
