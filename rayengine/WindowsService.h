/*************************************************************************
*   WindowsService                                                       *
*                                                                        *
*   Runs a standing engine as a Windows service (rayengine --serve       *
*   --service, which only the service manager starts): tells the manager *
*   how it stands, and ends the engine when it, or a shutdown, says so.  *
*                                                                        *
*************************************************************************/
#ifndef __RAYENGINE_WINDOWSSERVICE_H__
#define __RAYENGINE_WINDOWSSERVICE_H__

#if defined( _WIN32 )

#include <functional>

namespace WindowsService
{
        /// Runs fnServe as the service, on a thread of the manager's making,
        /// until fnEnd (called from another) makes it return. fnServe calls
        /// Running once masters can connect, and returns the exit code.
        /// False if the service manager didn't start this process.
    bool    Run( std::function<int( void )> fnServe, std::function<void( void )> fnEnd );
    void    Running( void );
}

#endif
#endif
