/*************************************************************************
*   RaySimd levels                                                       *
*                                                                        *
*   See SimdLevel.h.                                                     *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#include "SimdLevel.h"

#include <atomic>
#include <stdlib.h>
#include <string.h>

#if defined( RAY_SIMD_KERNELS_X86 ) && defined( _MSC_VER )
#include <intrin.h>
#include <immintrin.h>
#endif

namespace
{
    std::atomic<int> s_nActive( -1 );       // -1 until first asked

    RaySimd::ELevel Detect( void )
    {
#if defined( RAY_SIMD_KERNELS_X86 )
#if defined( _MSC_VER )
        int anInfo[ 4 ];

        __cpuid( anInfo, 0 );

        int nMost = anInfo[ 0 ];

        if ( nMost < 7 )
            return RaySimd::LEVEL_SSE2;
        __cpuid( anInfo, 1 );

            // AVX state saved by the OS (OSXSAVE, then XCR0's bits).
        bool bOsSaves = ( anInfo[ 2 ] & ( 1 << 27 ) ) != 0;
        unsigned long long nXcr0 = bOsSaves ? _xgetbv( 0 ) : 0;
        bool bYmm = ( nXcr0 & 0x6 ) == 0x6;
        bool bZmm = ( nXcr0 & 0xe6 ) == 0xe6;

        __cpuidex( anInfo, 7, 0 );

        bool bAvx2 = ( anInfo[ 1 ] & ( 1 << 5 ) ) != 0;
        bool bAvx512F = ( anInfo[ 1 ] & ( 1 << 16 ) ) != 0;

        if ( bAvx512F && bZmm )
            return RaySimd::LEVEL_AVX512;
        if ( bAvx2 && bYmm )
            return RaySimd::LEVEL_AVX2;
        return RaySimd::LEVEL_SSE2;
#else
            // GCC and Clang check the OS saves the registers too.
        __builtin_cpu_init();
        if ( __builtin_cpu_supports( "avx512f" ) )
            return RaySimd::LEVEL_AVX512;
        if ( __builtin_cpu_supports( "avx2" ) )
            return RaySimd::LEVEL_AVX2;
        return RaySimd::LEVEL_SSE2;
#endif
#else
        return RaySimd::LEVEL_OFF;
#endif
    }
}

RaySimd::ELevel RaySimd::Supported( void )
{
    static const ELevel s_eSupported = Detect();

    return s_eSupported;
}

RaySimd::ELevel RaySimd::Default( void )
{
        // AVX-512 only when asked for: on the CPUs measured (pico-dev's
        // i7-11800H), 512-bit lanes lower the clock enough that a whole
        // render runs slower than with AVX2 (2026-alpha-0.37.2).
    return ( Supported() > LEVEL_AVX2 ) ? LEVEL_AVX2 : Supported();
}

RaySimd::ELevel RaySimd::Active( void )
{
    int nLevel = s_nActive.load( std::memory_order_relaxed );

    if ( nLevel < 0 )
    {
        ELevel      eLevel = Default();
        const char *strAsked = getenv( "RAY_SIMD" );

        if ( strAsked && *strAsked && ParseLevel( strAsked, eLevel ) )
            eLevel = ( eLevel > Supported() ) ? Supported() : eLevel;
        else
            eLevel = Default();

        int nUnset = -1;

        s_nActive.compare_exchange_strong( nUnset, (int)eLevel );
        nLevel = s_nActive.load( std::memory_order_relaxed );
    }
    return (ELevel)nLevel;
}

RaySimd::ELevel RaySimd::SetLevel( ELevel eLevel )
{
    if ( eLevel > Supported() )
        eLevel = Supported();
    s_nActive.store( (int)eLevel );
    return eLevel;
}

const char *RaySimd::LevelName( ELevel eLevel )
{
    switch ( eLevel )
    {
        case LEVEL_SSE2:    return "sse2";
        case LEVEL_AVX2:    return "avx2";
        case LEVEL_AVX512:  return "avx512";
        default:            return "off";
    }
}

bool RaySimd::ParseLevel( const char *strName, ELevel &eLevel )
{
    if ( strName == NULL )
        return false;
    if ( strcmp( strName, "auto" ) == 0 )
        eLevel = Default();
    else if ( strcmp( strName, "off" ) == 0 || strcmp( strName, "none" ) == 0 )
        eLevel = LEVEL_OFF;
    else if ( strcmp( strName, "sse2" ) == 0 )
        eLevel = LEVEL_SSE2;
    else if ( strcmp( strName, "avx2" ) == 0 )
        eLevel = LEVEL_AVX2;
    else if ( strcmp( strName, "avx512" ) == 0 )
        eLevel = LEVEL_AVX512;
    else
        return false;
    return true;
}

int RaySimd::Width( ELevel eLevel )
{
    switch ( eLevel )
    {
        case LEVEL_SSE2:    return 2;
        case LEVEL_AVX2:    return 4;
        case LEVEL_AVX512:  return 8;
        default:            return 1;
    }
}
