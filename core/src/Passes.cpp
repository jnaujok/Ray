/*************************************************************************
*   RayPasses                                                            *
*                                                                        *
*   See Passes.h.                                                        *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#include "Globals.h"

#include "Passes.h"

namespace
{
    thread_local RayPasses::SSample    *s_pArmed = NULL;
}

RayPasses::SSample *RayPasses::Armed( void )
{
    return s_pArmed;
}

void RayPasses::Arm( SSample *pSample )
{
    if ( pSample )
        *pSample = SSample();
    s_pArmed = pSample;
}
