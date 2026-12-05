/*************************************************************************
*   RayPasses                                                            *
*                                                                        *
*   The passes an OpenEXR file carries beside the image (and a denoiser  *
*   reads): for each camera sample, the albedo, normal and depth of the  *
*   surface its ray meets first. CTileTracer arms a sample on its thread *
*   before tracing a camera ray, when the scene's "passes" setting is    *
*   on; the first surface shaded for that ray (CObjects::BaseShade, at   *
*   the camera ray's depth) fills it in. Rays it makes (reflections,     *
*   shadows) never do.                                                   *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#ifndef __PASSES_H__
#define __PASSES_H__

#include "Globals.h"
#include "Color.h"
#include "Vector.h"

namespace RayPasses
{
        // The number of values a pixel's passes take: albedo (red, green,
        // blue), normal (x, y, z) and depth.
    const int   VALUES = 7;
        // The depth of a pixel none of whose samples met a surface.
    const double NO_DEPTH = 1e10;

    struct SSample
    {
        BOOL        bHit = FALSE;
        CColor      oAlbedo;
        CVector     oNormal;
        FLT         nDepth = 0.0;
    };

        /// The sample this thread is filling in, or NULL.
    SSample    *Armed( void );
        /// Arms pSample (cleared), or disarms with NULL.
    void        Arm( SSample *pSample );
}

#endif // __PASSES_H__
