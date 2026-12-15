/**
 *  SimdLevel.h
 *
 *  Which width of SIMD lanes Ray's lane kernels run at, chosen at run time
 *  (2026-alpha-0.37.1). One binary holds every width it was built for; the
 *  CPU's own (CPUID on x86-64) says which it runs, and the default is the
 *  widest of them up to AVX2 (AVX-512's lower clock made whole renders
 *  slower, 2026-alpha-0.37.2). `raythrower --simd off|sse2|avx2|avx512` or
 *  the RAY_SIMD environment variable forces one, never wider than the CPU
 *  runs.
 *
 *  Every width gives the same answers bit for bit as the scalar code (the
 *  lanes hold doubles and each makes the scalar code's operations in its
 *  order), so the level changes only the speed, never an image.
 *
 *  The kernels themselves (core/src/simd/) are each compiled for their own
 *  instruction set; nothing else is, so the rest of Ray runs anywhere.
 */

#ifndef RAY_SIMD_LEVEL_H
#define RAY_SIMD_LEVEL_H

namespace RaySimd
{
    enum ELevel
    {
        LEVEL_OFF = 0,      // the scalar code
        LEVEL_SSE2 = 1,     // 2 doubles a lane set (128 bits)
        LEVEL_AVX2 = 2,     // 4 (256 bits)
        LEVEL_AVX512 = 3    // 8 (512 bits)
    };

        /// The widest level this build has kernels for and this CPU runs.
    ELevel  Supported( void );
        /// The level used unless another is asked for: Supported(), at most AVX2.
    ELevel  Default( void );
        /// The level the kernels run at: Default(), or another if set so
        /// (SetLevel, or RAY_SIMD in the environment, read once).
    ELevel  Active( void );
        /// Sets the level, no wider than Supported(); returns what was set.
    ELevel  SetLevel( ELevel eLevel );
        /// "off", "sse2", "avx2" or "avx512".
    const char *LevelName( ELevel eLevel );
        /// A level from its name (or "auto": Default()); false if unknown.
    bool    ParseLevel( const char *strName, ELevel &eLevel );
        /// How many doubles a lane set of the level holds (1 when off).
    int     Width( ELevel eLevel );
}

#endif
