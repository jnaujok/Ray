#include "Machine.h"

#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <vector>

#if defined( _WIN32 )
#include <windows.h>
#else
#include <errno.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/time.h>
#include <unistd.h>
#if defined( __linux__ )
#include <stdio.h>
#include <sys/prctl.h>
#elif defined( __APPLE__ )
#include <libproc.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <mach-o/dyld.h>
#endif
#endif

    // LeakSanitizer reads the process as a debugger does, which ForbidDumps
    // would stop.
#if defined( __SANITIZE_ADDRESS__ )
#define RAY_UNDER_ASAN 1
#elif defined( __has_feature )
#if __has_feature( address_sanitizer )
#define RAY_UNDER_ASAN 1
#endif
#endif

namespace
{
        // The seconds every CPU together has been busy, and has run at all.
    bool SystemTimes( double &dBusy, double &dTotal )
    {
#if defined( _WIN32 )
        FILETIME ftIdle, ftKernel, ftUser;

        if ( ! GetSystemTimes( &ftIdle, &ftKernel, &ftUser ) )
            return false;

        auto Seconds = []( const FILETIME &ftTime )
        {
            return ( (double)ftTime.dwHighDateTime * 4294967296.0 + (double)ftTime.dwLowDateTime ) / 1.0e7;
        };

            // The kernel's time includes the idle time.
        dTotal = Seconds( ftKernel ) + Seconds( ftUser );
        dBusy = dTotal - Seconds( ftIdle );
        return true;
#elif defined( __linux__ )
        FILE               *pFile = fopen( "/proc/stat", "r" );
        unsigned long long  anTicks[ 8 ] = { 0 };
        int                 nRead = 0;

        if ( pFile == NULL )
            return false;
            // user nice system idle iowait irq softirq steal
        nRead = fscanf( pFile, "cpu %llu %llu %llu %llu %llu %llu %llu %llu", &anTicks[ 0 ], &anTicks[ 1 ], &anTicks[ 2 ],
                        &anTicks[ 3 ], &anTicks[ 4 ], &anTicks[ 5 ], &anTicks[ 6 ], &anTicks[ 7 ] );
        fclose( pFile );
        if ( nRead < 4 )
            return false;

        double dTick = (double)sysconf( _SC_CLK_TCK );

        dTotal = 0.0;
        for ( unsigned long long nTicks : anTicks )
            dTotal += (double)nTicks / dTick;
        dBusy = dTotal - (double)( anTicks[ 3 ] + anTicks[ 4 ] ) / dTick;
        return true;
#elif defined( __APPLE__ )
        host_cpu_load_info_data_t stLoad;
        mach_msg_type_number_t    nCount = HOST_CPU_LOAD_INFO_COUNT;
        mach_port_t               hHost = mach_host_self();
        kern_return_t             nResult = host_statistics( hHost, HOST_CPU_LOAD_INFO, (host_info_t)&stLoad, &nCount );

        mach_port_deallocate( mach_task_self(), hHost );
        if ( nResult != KERN_SUCCESS )
            return false;

        double dTick = (double)sysconf( _SC_CLK_TCK );

        dBusy = ( (double)stLoad.cpu_ticks[ CPU_STATE_USER ] + (double)stLoad.cpu_ticks[ CPU_STATE_NICE ] +
                  (double)stLoad.cpu_ticks[ CPU_STATE_SYSTEM ] ) / dTick;
        dTotal = dBusy + (double)stLoad.cpu_ticks[ CPU_STATE_IDLE ] / dTick;
        return true;
#else
        (void)dBusy;
        (void)dTotal;
        return false;
#endif
    }

    double OwnSeconds( void )
    {
#if defined( _WIN32 )
        return (std::max)( 0.0, Machine::ProcessSeconds( GetCurrentProcess() ) );
#else
        struct rusage stUsage;

        if ( getrusage( RUSAGE_SELF, &stUsage ) != 0 )
            return 0.0;
        return (double)( stUsage.ru_utime.tv_sec + stUsage.ru_stime.tv_sec ) +
               (double)( stUsage.ru_utime.tv_usec + stUsage.ru_stime.tv_usec ) / 1.0e6;
#endif
    }
}

Machine::CLoad::CLoad( void ) :
    m_bFirst( true ),
    m_dBusy( 0.0 ),
    m_dTotal( 0.0 ),
    m_dOwn( 0.0 ),
    m_dPercent( 0.0 )
{
}

double Machine::CLoad::Others( double dRenders )
{
    double dBusy, dTotal;
    double dOwn = OwnSeconds() + dRenders;

    if ( ! SystemTimes( dBusy, dTotal ) )
        return 0.0;
    if ( ! m_bFirst && dTotal > m_dTotal )
    {
        m_dPercent = 100.0 * ( ( dBusy - m_dBusy ) - ( dOwn - m_dOwn ) ) / ( dTotal - m_dTotal );
        if ( m_dPercent < 0.0 )
            m_dPercent = 0.0;
        if ( m_dPercent > 100.0 )
            m_dPercent = 100.0;
    }
    m_bFirst = false;
    m_dBusy = dBusy;
    m_dTotal = dTotal;
    m_dOwn = dOwn;
    return m_dPercent;
}

#if defined( _WIN32 )

double Machine::ProcessSeconds( void *hProcess )
{
    FILETIME ftStart, ftEnd, ftKernel, ftUser;

    if ( ! GetProcessTimes( (HANDLE)hProcess, &ftStart, &ftEnd, &ftKernel, &ftUser ) )
        return -1.0;
    return ( ( (double)ftKernel.dwHighDateTime + (double)ftUser.dwHighDateTime ) * 4294967296.0 +
             (double)ftKernel.dwLowDateTime + (double)ftUser.dwLowDateTime ) / 1.0e7;
}

#else

double Machine::ProcessSeconds( int hProcess )
{
#if defined( __linux__ )
    char                achFile[ 64 ], achLine[ 1024 ];
    FILE               *pFile;
    const char         *pAfter = NULL;
    unsigned long long  nUser = 0, nSystem = 0;

    snprintf( achFile, sizeof( achFile ), "/proc/%d/stat", hProcess );
    pFile = fopen( achFile, "r" );
    if ( pFile == NULL )
        return -1.0;
    if ( fgets( achLine, sizeof( achLine ), pFile ) )
        pAfter = strrchr( achLine, ')' );       // its name may hold anything
    fclose( pFile );
        // After the name: state, then ten numbers, then its user and system time.
    if ( pAfter == NULL ||
         sscanf( pAfter + 1, " %*c %*s %*s %*s %*s %*s %*s %*s %*s %*s %*s %llu %llu", &nUser, &nSystem ) != 2 )
        return -1.0;
    return (double)( nUser + nSystem ) / (double)sysconf( _SC_CLK_TCK );
#elif defined( __APPLE__ )
    struct proc_taskinfo        stInfo;
    mach_timebase_info_data_t   stBase;

    if ( proc_pidinfo( hProcess, PROC_PIDTASKINFO, 0, &stInfo, sizeof( stInfo ) ) != (int)sizeof( stInfo ) ||
         mach_timebase_info( &stBase ) != KERN_SUCCESS || stBase.denom == 0 )
        return -1.0;
    return (double)( stInfo.pti_total_user + stInfo.pti_total_system ) * (double)stBase.numer / (double)stBase.denom / 1.0e9;
#else
    (void)hProcess;
    return -1.0;
#endif
}

#endif

std::string Machine::OwnPath( void )
{
#if defined( _WIN32 )
    char  achPath[ 4096 ];
    DWORD nLength = GetModuleFileNameA( NULL, achPath, sizeof( achPath ) );

    return ( nLength > 0 && nLength < sizeof( achPath ) ) ? std::string( achPath, nLength ) : std::string();
#elif defined( __linux__ )
        // The file that is running, even if an upgrade has put another in
        // its place, so a worker is always of the service's own version.
    return "/proc/self/exe";
#elif defined( __APPLE__ )
    uint32_t nSize = 0;

    _NSGetExecutablePath( NULL, &nSize );

    std::vector<char> achPath( (size_t)nSize + 1, '\0' );

    return ( _NSGetExecutablePath( achPath.data(), &nSize ) == 0 ) ? std::string( achPath.data() ) : std::string();
#else
    return std::string();
#endif
}

void Machine::ForbidDumps( void )
{
#if defined( _WIN32 )
    SetErrorMode( SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX );
#else
    struct rlimit stLimit = { 0, 0 };

    setrlimit( RLIMIT_CORE, &stLimit );
#if defined( __linux__ ) && ! defined( RAY_UNDER_ASAN )
        // Also keeps it from a core dump handler that ignores the limit.
    prctl( PR_SET_DUMPABLE, 0, 0, 0, 0 );
#endif
#endif
}

bool Machine::LockMemory( std::string &strError )
{
#if defined( _WIN32 ) || defined( __APPLE__ )
    strError = "this system can't keep a whole process out of its swap file";
    return false;
#else
    struct rlimit stLimit;

        // Under a limit it would seem to work, until the memory ran out.
    if ( geteuid() != 0 && ( getrlimit( RLIMIT_MEMLOCK, &stLimit ) != 0 || stLimit.rlim_cur != RLIM_INFINITY ) )
    {
        strError = "the limit on locked memory (ulimit -l) must be unlimited";
        return false;
    }
    if ( mlockall( MCL_CURRENT | MCL_FUTURE ) != 0 )
    {
        strError = strerror( errno );
        return false;
    }
    return true;
#endif
}

void Machine::ExitNow( int nCode )
{
    _Exit( nCode );
}
