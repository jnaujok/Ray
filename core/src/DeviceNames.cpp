/*************************************************************************
*   RayDevice: the names                                                 *
*                                                                        *
*   The devices by name (see DeviceNames.h).                             *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#include "Globals.h"

#include "DeviceNames.h"

#include <string.h>

BOOL RayDevice::Parse( const char *strName, int &nDevice )
{
    if ( strName == NULL )
        return FALSE;
    if ( strcmp( strName, "cpu" ) == 0 )
        nDevice = DEVICE_CPU;
    else if ( strcmp( strName, "cuda" ) == 0 )
        nDevice = DEVICE_CUDA;
    else if ( strcmp( strName, "auto" ) == 0 )
        nDevice = DEVICE_AUTO;
    else if ( strcmp( strName, "hybrid" ) == 0 )
        nDevice = DEVICE_HYBRID;
    else
        return FALSE;
    return TRUE;
}

const char *RayDevice::Name( int nDevice )
{
    return ( nDevice == DEVICE_CUDA ) ? "cuda" : ( nDevice == DEVICE_AUTO ) ? "auto" : ( nDevice == DEVICE_HYBRID ) ? "hybrid" :
           ( nDevice == DEVICE_FARM ) ? "farm" : "cpu";
}
