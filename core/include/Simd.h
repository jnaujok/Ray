/**
 *  Simd.h
 *
 *  Two boxes against one ray at once: the slab test the scene's and the
 *  meshes' bounding volume trees make at each node, for both children
 *  together, in the two lanes of a 128-bit register (SSE2 on x86-64, NEON on
 *  64-bit ARM, two plain loops anywhere else).
 *
 *  Each lane does exactly the arithmetic and comparisons of the one-box
 *  test (CScene::RayHitsBox, CMesh::NodeEntry): the same subtraction and
 *  division, and each choice made as the plain test makes it ("a > b ? a :
 *  b"), so a lane answers what the one-box test answers, entry included, bit
 *  for bit. The one-box test stops at the first axis that empties the
 *  interval; this one does all three and looks at the end, which gives the
 *  same answer since the interval only ever shrinks.
 */

#ifndef RAY_SIMD_H
#define RAY_SIMD_H

#include "Globals.h"

#if defined( _M_X64 ) || defined( __SSE2__ ) || ( defined( _M_IX86_FP ) && _M_IX86_FP >= 2 )
#define RAY_SIMD_SSE2   1
#include <emmintrin.h>
#elif defined( __aarch64__ ) || defined( _M_ARM64 )
#define RAY_SIMD_NEON   1
#include <arm_neon.h>
#endif

namespace RaySimd
{
        // What the code was built with: "sse2", "neon" or "none".
    inline const char *Kind( void );

        // Whether a ray from anOrigin along anDirection passes through each of
        // two boxes (anMinA..anMaxA, anMinB..anMaxB) between 0 and nLimit, as
        // the one-box slab test answers it: bit 0 for box A, bit 1 for B. A
        // box hit has its entry (the nearer end of the stretch inside it, or
        // 0) in anEntry[ 0 ] or [ 1 ]; the other is left as it was.
    inline int HitsTwoBoxes( const FLT anMinA[ 3 ], const FLT anMaxA[ 3 ], const FLT anMinB[ 3 ], const FLT anMaxB[ 3 ],
                             const FLT anOrigin[ 3 ], const FLT anDirection[ 3 ], FLT nLimit, FLT anEntry[ 2 ] );
}

#if defined( RAY_SIMD_SSE2 ) && ! defined( __NUMERIC_COPROCESSOR )

inline int RaySimd::HitsTwoBoxes( const FLT anMinA[ 3 ], const FLT anMaxA[ 3 ], const FLT anMinB[ 3 ], const FLT anMaxB[ 3 ],
                                  const FLT anOrigin[ 3 ], const FLT anDirection[ 3 ], FLT nLimit, FLT anEntry[ 2 ] )
{
    __m128d oNear = _mm_setzero_pd();
    __m128d oFar = _mm_set1_pd( nLimit );
    int     nOutside = 0;       // lanes a ray along a slab misses

    for ( int nAxis = 0; nAxis < 3; nAxis++ )
    {
        __m128d oMin = _mm_set_pd( anMinB[ nAxis ], anMinA[ nAxis ] );
        __m128d oMax = _mm_set_pd( anMaxB[ nAxis ], anMaxA[ nAxis ] );
        __m128d oOrigin = _mm_set1_pd( anOrigin[ nAxis ] );

        if ( anDirection[ nAxis ] == 0.0 )
        {
                // Inside the slab only if the origin is.
            nOutside |= _mm_movemask_pd( _mm_or_pd( _mm_cmplt_pd( oOrigin, oMin ), _mm_cmpgt_pd( oOrigin, oMax ) ) );
            continue;
        }

        __m128d oDirection = _mm_set1_pd( anDirection[ nAxis ] );
        __m128d oT1 = _mm_div_pd( _mm_sub_pd( oMin, oOrigin ), oDirection );
        __m128d oT2 = _mm_div_pd( _mm_sub_pd( oMax, oOrigin ), oDirection );
            // MINPD( a, b ) is "a < b ? a : b" and MAXPD( a, b ) "a > b ? a :
            // b", lane by lane: the one-box test's swap and its two choices.
        __m128d oLow = _mm_min_pd( oT2, oT1 );      // t1 > t2 ? t2 : t1
        __m128d oHigh = _mm_max_pd( oT1, oT2 );     // t1 > t2 ? t1 : t2

        oNear = _mm_max_pd( oLow, oNear );          // low > near ? low : near
        oFar = _mm_min_pd( oHigh, oFar );           // high < far ? high : far
    }

    int nHit = ( ~( _mm_movemask_pd( _mm_cmpgt_pd( oNear, oFar ) ) | nOutside ) ) & 3;

    if ( nHit & 1 )
        anEntry[ 0 ] = _mm_cvtsd_f64( oNear );
    if ( nHit & 2 )
        anEntry[ 1 ] = _mm_cvtsd_f64( _mm_unpackhi_pd( oNear, oNear ) );
    return nHit;
}

#elif defined( RAY_SIMD_NEON ) && ! defined( __NUMERIC_COPROCESSOR )

inline int RaySimd::HitsTwoBoxes( const FLT anMinA[ 3 ], const FLT anMaxA[ 3 ], const FLT anMinB[ 3 ], const FLT anMaxB[ 3 ],
                                  const FLT anOrigin[ 3 ], const FLT anDirection[ 3 ], FLT nLimit, FLT anEntry[ 2 ] )
{
    float64x2_t oNear = vdupq_n_f64( 0.0 );
    float64x2_t oFar = vdupq_n_f64( nLimit );
    uint64x2_t  oOutside = vdupq_n_u64( 0 );

    for ( int nAxis = 0; nAxis < 3; nAxis++ )
    {
        float64x2_t oMin = vsetq_lane_f64( anMinB[ nAxis ], vdupq_n_f64( anMinA[ nAxis ] ), 1 );
        float64x2_t oMax = vsetq_lane_f64( anMaxB[ nAxis ], vdupq_n_f64( anMaxA[ nAxis ] ), 1 );
        float64x2_t oOrigin = vdupq_n_f64( anOrigin[ nAxis ] );

        if ( anDirection[ nAxis ] == 0.0 )
        {
            oOutside = vorrq_u64( oOutside, vorrq_u64( vcltq_f64( oOrigin, oMin ), vcgtq_f64( oOrigin, oMax ) ) );
            continue;
        }

        float64x2_t oDirection = vdupq_n_f64( anDirection[ nAxis ] );
        float64x2_t oT1 = vdivq_f64( vsubq_f64( oMin, oOrigin ), oDirection );
        float64x2_t oT2 = vdivq_f64( vsubq_f64( oMax, oOrigin ), oDirection );
            // Each choice by its comparison, as the one-box test makes it
            // (NEON's own min and max order the zeros by sign).
        uint64x2_t  oSwap = vcgtq_f64( oT1, oT2 );
        float64x2_t oLow = vbslq_f64( oSwap, oT2, oT1 );
        float64x2_t oHigh = vbslq_f64( oSwap, oT1, oT2 );

        oNear = vbslq_f64( vcgtq_f64( oLow, oNear ), oLow, oNear );
        oFar = vbslq_f64( vcltq_f64( oHigh, oFar ), oHigh, oFar );
    }

    uint64x2_t oMiss = vorrq_u64( vcgtq_f64( oNear, oFar ), oOutside );
    int        nHit = ( vgetq_lane_u64( oMiss, 0 ) ? 0 : 1 ) | ( vgetq_lane_u64( oMiss, 1 ) ? 0 : 2 );

    if ( nHit & 1 )
        anEntry[ 0 ] = vgetq_lane_f64( oNear, 0 );
    if ( nHit & 2 )
        anEntry[ 1 ] = vgetq_lane_f64( oNear, 1 );
    return nHit;
}

#else

inline int RaySimd::HitsTwoBoxes( const FLT anMinA[ 3 ], const FLT anMaxA[ 3 ], const FLT anMinB[ 3 ], const FLT anMaxB[ 3 ],
                                  const FLT anOrigin[ 3 ], const FLT anDirection[ 3 ], FLT nLimit, FLT anEntry[ 2 ] )
{
    int nHit = 0;

    for ( int nBox = 0; nBox < 2; nBox++ )
    {
        const FLT *anMin = nBox ? anMinB : anMinA;
        const FLT *anMax = nBox ? anMaxB : anMaxA;
        FLT        nNear = 0.0;
        FLT        nFar = nLimit;
        BOOL       bHit = TRUE;

        for ( int nAxis = 0; nAxis < 3 && bHit; nAxis++ )
        {
            if ( anDirection[ nAxis ] == 0.0 )
            {
                if ( anOrigin[ nAxis ] < anMin[ nAxis ] || anOrigin[ nAxis ] > anMax[ nAxis ] )
                    bHit = FALSE;
                continue;
            }

            FLT nT1 = ( anMin[ nAxis ] - anOrigin[ nAxis ] ) / anDirection[ nAxis ];
            FLT nT2 = ( anMax[ nAxis ] - anOrigin[ nAxis ] ) / anDirection[ nAxis ];
            FLT nLow = ( nT1 > nT2 ) ? nT2 : nT1;
            FLT nHigh = ( nT1 > nT2 ) ? nT1 : nT2;

            nNear = ( nLow > nNear ) ? nLow : nNear;
            nFar = ( nHigh < nFar ) ? nHigh : nFar;
            if ( nNear > nFar )
                bHit = FALSE;
        }
        if ( bHit )
        {
            anEntry[ nBox ] = nNear;
            nHit |= 1 << nBox;
        }
    }
    return nHit;
}

#endif

inline const char *RaySimd::Kind( void )
{
#if defined( __NUMERIC_COPROCESSOR )
    return "none";
#elif defined( RAY_SIMD_SSE2 )
    return "sse2";
#elif defined( RAY_SIMD_NEON )
    return "neon";
#else
    return "none";
#endif
}

#endif
