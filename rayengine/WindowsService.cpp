#include "WindowsService.h"

#if defined( _WIN32 )

#include <windows.h>

#include <utility>

namespace
{
        // The manager ignores the name of a service that has its process to
        // itself, as this one does.
    char                        s_achName[] = "rayengine";
        // How long the engine may take to start or stop before the manager
        // thinks it hangs.
    const DWORD                 PATIENCE_MS = 20000;

    std::function<int( void )>  s_fnServe;
    std::function<void( void )> s_fnEnd;
    SERVICE_STATUS_HANDLE       s_hStatus = NULL;

    void Report( DWORD nState, int nCode = 0 )
    {
        SERVICE_STATUS stStatus;

        if ( s_hStatus == NULL )
            return;
        ZeroMemory( &stStatus, sizeof( stStatus ) );
        stStatus.dwServiceType = SERVICE_WIN32_OWN_PROCESS;
        stStatus.dwCurrentState = nState;
        if ( nState == SERVICE_RUNNING )
            stStatus.dwControlsAccepted = SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SHUTDOWN;
        if ( nState == SERVICE_START_PENDING || nState == SERVICE_STOP_PENDING )
            stStatus.dwWaitHint = PATIENCE_MS;
        if ( nCode != 0 )
        {
            stStatus.dwWin32ExitCode = ERROR_SERVICE_SPECIFIC_ERROR;
            stStatus.dwServiceSpecificExitCode = (DWORD)nCode;
        }
        SetServiceStatus( s_hStatus, &stStatus );
    }

    DWORD WINAPI OnControl( DWORD nControl, DWORD, LPVOID, LPVOID )
    {
        switch ( nControl )
        {
        case SERVICE_CONTROL_STOP:
        case SERVICE_CONTROL_SHUTDOWN:
            Report( SERVICE_STOP_PENDING );
            s_fnEnd();
            return NO_ERROR;
        case SERVICE_CONTROL_INTERROGATE:
            return NO_ERROR;
        default:
            return ERROR_CALL_NOT_IMPLEMENTED;
        }
    }

    void WINAPI ServiceMain( DWORD, LPSTR * )
    {
        s_hStatus = RegisterServiceCtrlHandlerExA( s_achName, OnControl, NULL );
        Report( SERVICE_START_PENDING );
        Report( SERVICE_STOPPED, s_fnServe() );
    }
}

bool WindowsService::Run( std::function<int( void )> fnServe, std::function<void( void )> fnEnd )
{
    SERVICE_TABLE_ENTRYA astServices[] = { { s_achName, ServiceMain }, { NULL, NULL } };

    s_fnServe = std::move( fnServe );
    s_fnEnd = std::move( fnEnd );
    return StartServiceCtrlDispatcherA( astServices ) != 0;
}

void WindowsService::Running( void )
{
    Report( SERVICE_RUNNING );
}

#endif
