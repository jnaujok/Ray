#include "SystemMemory.h"
#include "ControlGroup.h"

#include <stdio.h>
#include <string.h>

#if defined( _WIN32 )
#include <windows.h>
#include <psapi.h>
#else
#include <unistd.h>
#if defined( __APPLE__ )
#include <mach/mach.h>
#endif
#endif

long long SystemMemory::ResidentBytes( void )
{
#if defined( _WIN32 )
    PROCESS_MEMORY_COUNTERS stMemory;

    memset( &stMemory, 0, sizeof( stMemory ) );
    if ( ! K32GetProcessMemoryInfo( GetCurrentProcess(), &stMemory, sizeof( stMemory ) ) )
        return 0;
    return (long long)stMemory.WorkingSetSize;
#elif defined( __linux__ )
    FILE      *pFile = fopen( "/proc/self/statm", "r" );
    long long  nSize = 0, nResident = 0;

    if ( pFile == NULL )
        return 0;
    if ( fscanf( pFile, "%lld %lld", &nSize, &nResident ) != 2 )
        nResident = 0;
    fclose( pFile );
    return nResident * (long long)sysconf( _SC_PAGESIZE );
#elif defined( __APPLE__ )
    mach_task_basic_info_data_t stInfo;
    mach_msg_type_number_t      nCount = MACH_TASK_BASIC_INFO_COUNT;

    if ( task_info( mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&stInfo, &nCount ) != KERN_SUCCESS )
        return 0;
    return (long long)stInfo.resident_size;
#else
    return 0;
#endif
}

long long SystemMemory::AvailableBytes( void )
{
#if defined( _WIN32 )
    MEMORYSTATUSEX stMemory;

    memset( &stMemory, 0, sizeof( stMemory ) );
    stMemory.dwLength = sizeof( stMemory );
    return GlobalMemoryStatusEx( &stMemory ) ? (long long)stMemory.ullAvailPhys : -1;
#elif defined( __linux__ )
    FILE      *pFile = fopen( "/proc/meminfo", "r" );
    char       achLine[ 128 ];
    long long  nAvailable = -1;

    if ( pFile == NULL )
        return -1;
    while ( nAvailable < 0 && fgets( achLine, sizeof( achLine ), pFile ) )
        (void)( sscanf( achLine, "MemAvailable: %lld kB", &nAvailable ) + 0 );
    fclose( pFile );
    if ( nAvailable < 0 )
        return -1;

        // A container may have less than the machine.
    long long nLeft = ControlGroup::Own().nMemoryLeft;

    return ( nLeft >= 0 && nLeft < nAvailable * 1024 ) ? nLeft : nAvailable * 1024;
#elif defined( __APPLE__ )
    vm_statistics64_data_t  stMemory;
    mach_msg_type_number_t  nCount = HOST_VM_INFO64_COUNT;
    mach_port_t             hHost = mach_host_self();
    kern_return_t           nResult = host_statistics64( hHost, HOST_VM_INFO64, (host_info64_t)&stMemory, &nCount );

    mach_port_deallocate( mach_task_self(), hHost );
    if ( nResult != KERN_SUCCESS )
        return -1;
        // Pages nobody uses, and those the system can drop at once.
    return ( (long long)stMemory.free_count + (long long)stMemory.inactive_count + (long long)stMemory.purgeable_count ) *
           (long long)sysconf( _SC_PAGESIZE );
#else
    return -1;
#endif
}
