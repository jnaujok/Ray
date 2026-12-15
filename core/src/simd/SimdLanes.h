/**
 *  SimdLanes.h
 *
 *  Lanes of doubles for Ray's lane kernels (2026-alpha-0.37.1): one type
 *  for each instruction set, each with the same operations, so a kernel is
 *  written once as a template and built for each width. Include it only in
 *  a kernel's own source file, compiled for that instruction set (see
 *  core/src/simd/ and CMakeLists.txt), and only with RAY_LANES_SSE2,
 *  RAY_LANES_AVX2 or RAY_LANES_AVX512 defined to say which.
 *
 *  Every operation is the IEEE-754 double operation the scalar code makes
 *  (no fused multiply-add, no approximations), and each comparison is the
 *  ordered one C's operators make (false when either side is NaN), so a
 *  lane gets what the scalar code gets, bit for bit. Masks are what the
 *  comparisons give; Blend( m, a, b ) takes b where m is set.
 */

#ifndef RAY_SIMD_LANES_H
#define RAY_SIMD_LANES_H

#include <immintrin.h>

#if defined( RAY_LANES_SSE2 )

struct SLanes
{
    typedef __m128d V;
    typedef __m128d M;
    static const int N = 2;

    static V Set( double n )                    { return _mm_set1_pd( n ); }
    static V Load( const double *p )            { return _mm_loadu_pd( p ); }
    static void Store( double *p, V a )         { _mm_storeu_pd( p, a ); }
    static V Add( V a, V b )                    { return _mm_add_pd( a, b ); }
    static V Sub( V a, V b )                    { return _mm_sub_pd( a, b ); }
    static V Mul( V a, V b )                    { return _mm_mul_pd( a, b ); }
    static V Div( V a, V b )                    { return _mm_div_pd( a, b ); }
    static V Sqrt( V a )                        { return _mm_sqrt_pd( a ); }
    static V Neg( V a )                         { return _mm_xor_pd( a, _mm_set1_pd( -0.0 ) ); }
    static M Lt( V a, V b )                     { return _mm_cmplt_pd( a, b ); }
    static M Gt( V a, V b )                     { return _mm_cmpgt_pd( a, b ); }
    static M Le( V a, V b )                     { return _mm_cmple_pd( a, b ); }
    static M Eq( V a, V b )                     { return _mm_cmpeq_pd( a, b ); }
    static M And( M a, M b )                    { return _mm_and_pd( a, b ); }
    static M Or( M a, M b )                     { return _mm_or_pd( a, b ); }
    static M AndNot( M a, M b )                 { return _mm_andnot_pd( b, a ); }  // a and not b
    static M None( void )                       { return _mm_setzero_pd(); }
    static M All( void )                        { return _mm_castsi128_pd( _mm_set1_epi32( -1 ) ); }
    static V Blend( M m, V a, V b )             { return _mm_or_pd( _mm_and_pd( m, b ), _mm_andnot_pd( m, a ) ); }
    static int Bits( M m )                      { return _mm_movemask_pd( m ); }
};

#elif defined( RAY_LANES_AVX2 )

struct SLanes
{
    typedef __m256d V;
    typedef __m256d M;
    static const int N = 4;

    static V Set( double n )                    { return _mm256_set1_pd( n ); }
    static V Load( const double *p )            { return _mm256_loadu_pd( p ); }
    static void Store( double *p, V a )         { _mm256_storeu_pd( p, a ); }
    static V Add( V a, V b )                    { return _mm256_add_pd( a, b ); }
    static V Sub( V a, V b )                    { return _mm256_sub_pd( a, b ); }
    static V Mul( V a, V b )                    { return _mm256_mul_pd( a, b ); }
    static V Div( V a, V b )                    { return _mm256_div_pd( a, b ); }
    static V Sqrt( V a )                        { return _mm256_sqrt_pd( a ); }
    static V Neg( V a )                         { return _mm256_xor_pd( a, _mm256_set1_pd( -0.0 ) ); }
    static M Lt( V a, V b )                     { return _mm256_cmp_pd( a, b, _CMP_LT_OQ ); }
    static M Gt( V a, V b )                     { return _mm256_cmp_pd( a, b, _CMP_GT_OQ ); }
    static M Le( V a, V b )                     { return _mm256_cmp_pd( a, b, _CMP_LE_OQ ); }
    static M Eq( V a, V b )                     { return _mm256_cmp_pd( a, b, _CMP_EQ_OQ ); }
    static M And( M a, M b )                    { return _mm256_and_pd( a, b ); }
    static M Or( M a, M b )                     { return _mm256_or_pd( a, b ); }
    static M AndNot( M a, M b )                 { return _mm256_andnot_pd( b, a ); }
    static M None( void )                       { return _mm256_setzero_pd(); }
    static M All( void )                        { return _mm256_castsi256_pd( _mm256_set1_epi32( -1 ) ); }
    static V Blend( M m, V a, V b )             { return _mm256_blendv_pd( a, b, m ); }
    static int Bits( M m )                      { return _mm256_movemask_pd( m ); }
};

#elif defined( RAY_LANES_AVX512 )

struct SLanes
{
    typedef __m512d V;
    typedef __mmask8 M;
    static const int N = 8;

    static V Set( double n )                    { return _mm512_set1_pd( n ); }
    static V Load( const double *p )            { return _mm512_loadu_pd( p ); }
    static void Store( double *p, V a )         { _mm512_storeu_pd( p, a ); }
    static V Add( V a, V b )                    { return _mm512_add_pd( a, b ); }
    static V Sub( V a, V b )                    { return _mm512_sub_pd( a, b ); }
    static V Mul( V a, V b )                    { return _mm512_mul_pd( a, b ); }
    static V Div( V a, V b )                    { return _mm512_div_pd( a, b ); }
    static V Sqrt( V a )                        { return _mm512_sqrt_pd( a ); }
    static V Neg( V a )                         { return _mm512_castsi512_pd( _mm512_xor_epi64( _mm512_castpd_si512( a ),
                                                                                                 _mm512_set1_epi64( (long long)0x8000000000000000ULL ) ) ); }
    static M Lt( V a, V b )                     { return _mm512_cmp_pd_mask( a, b, _CMP_LT_OQ ); }
    static M Gt( V a, V b )                     { return _mm512_cmp_pd_mask( a, b, _CMP_GT_OQ ); }
    static M Le( V a, V b )                     { return _mm512_cmp_pd_mask( a, b, _CMP_LE_OQ ); }
    static M Eq( V a, V b )                     { return _mm512_cmp_pd_mask( a, b, _CMP_EQ_OQ ); }
    static M And( M a, M b )                    { return (M)( a & b ); }
    static M Or( M a, M b )                     { return (M)( a | b ); }
    static M AndNot( M a, M b )                 { return (M)( a & ~b ); }
    static M None( void )                       { return (M)0; }
    static M All( void )                        { return (M)0xff; }
    static V Blend( M m, V a, V b )             { return _mm512_mask_blend_pd( m, a, b ); }
    static int Bits( M m )                      { return (int)m; }
};

#else
#error "SimdLanes.h needs RAY_LANES_SSE2, RAY_LANES_AVX2 or RAY_LANES_AVX512"
#endif

#endif
