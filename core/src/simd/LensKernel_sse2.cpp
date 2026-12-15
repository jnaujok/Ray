/*************************************************************************
*   The lens lane kernel at SSE2's width                                 *
*                                                                        *
*   See LensKernel.inl. Compiled for SSE2 alone (CMakeLists.txt), with   *
*   floating-point contraction off.                                      *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#define RAY_LANES_SSE2 1

#include <immintrin.h>

#include "LensPlan.h"

namespace RayLensSse2
{
    // The lanes inside the namespace, so no other width shares their code.
#include "SimdLanes.h"
#include "LensKernel.inl"
}
