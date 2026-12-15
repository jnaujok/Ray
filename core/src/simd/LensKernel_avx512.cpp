/*************************************************************************
*   The lens lane kernel at AVX512's width                               *
*                                                                        *
*   See LensKernel.inl. Compiled for AVX512 alone (CMakeLists.txt), with *
*   floating-point contraction off.                                      *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#define RAY_LANES_AVX512 1

#include <immintrin.h>

#include "LensPlan.h"

namespace RayLensAvx512
{
    // The lanes inside the namespace, so no other width shares their code.
#include "SimdLanes.h"
#include "LensKernel.inl"
}
