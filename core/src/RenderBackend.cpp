/*************************************************************************
*   IRenderBackend                                                       *
*                                                                        *
*   Picking the CPU or the GPU to trace on (see RenderBackend.h).        *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#include "Globals.h"

#include "RenderBackend.h"
#include "SceneSnapshot.h"
#include "Scene.h"

#include <string.h>

namespace
{
    RayDevice::FMakeBackend s_fnMakeCuda = NULL;
    RayDevice::FProbe       s_fnProbeCuda = NULL;
}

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

void RayDevice::RegisterCuda( FMakeBackend fnMake, FProbe fnProbe )
{
    s_fnMakeCuda = fnMake;
    s_fnProbeCuda = fnProbe;
}

BOOL RayDevice::HasCuda( void )
{
    return ( s_fnMakeCuda != NULL ) ? TRUE : FALSE;
}

BOOL RayDevice::ProbeCuda( std::string &strDevice )
{
    if ( s_fnProbeCuda == NULL )
    {
        strDevice = "this build has no CUDA backend (configure with -DRAY_CUDA=ON)";
        return FALSE;
    }
    return ( *s_fnProbeCuda )( strDevice );
}

IRenderBackend *RayDevice::MakeCuda( std::string &strError )
{
    if ( s_fnMakeCuda == NULL )
    {
        strError = "this build has no CUDA backend (configure with -DRAY_CUDA=ON)";
        return NULL;
    }
    return ( *s_fnMakeCuda )();
}

BOOL RayDevice::WarmUp( CScene &oScene, std::string &strError )
{
    std::string strWhy;

    if ( Choose( DEVICE_CUDA, oScene, strWhy ) != DEVICE_CUDA )
    {
        strError = strWhy;
        return FALSE;
    }

    std::unique_ptr<IRenderBackend> pBackend( MakeCuda( strError ) );

    if ( ! pBackend )
        return FALSE;
    oScene.PrepareToTrace();
    return pBackend->WarmUp( oScene, strError );
}

int RayDevice::Choose( int nAsked, CScene &oScene, std::string &strWhy )
{
    strWhy.clear();
    if ( nAsked == DEVICE_CPU )
        return DEVICE_CPU;

    std::string strDevice;

    if ( ! ProbeCuda( strDevice ) )
    {
        strWhy = strDevice;
        return ( nAsked == DEVICE_CUDA ) ? -1 : DEVICE_CPU;
    }

    SSceneSnapshot oSnapshot;

    if ( ! oSnapshot.Build( oScene ) )
    {
        strWhy = "the GPU can't render " + oSnapshot.Unsupported() + " yet";
        return ( nAsked == DEVICE_CUDA ) ? -1 : DEVICE_CPU;
    }
    strWhy = strDevice;
    return ( nAsked == DEVICE_HYBRID ) ? DEVICE_HYBRID : DEVICE_CUDA;
}
