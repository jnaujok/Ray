/*************************************************************************
*   RayShared                                                            *
*                                                                        *
*   The base of Ray's shared code (2026-alpha-0.38.1): plain functions   *
*   over plain structs that both the CPU tracer and the GPU backend      *
*   compile, so each formula is written once. RAY_HD marks a function    *
*   __host__ __device__ under nvcc and nothing elsewhere.                *
*                                                                        *
*   Everything is templated on the scalar: the CPU instantiates it with  *
*   double (FLT), and must keep its images byte for byte, so each        *
*   function makes exactly the operations, in exactly the order, that    *
*   the CPU code it came from made (Ray builds with -ffp-contract=off).  *
*   The GPU instantiates it with float. No virtual calls, allocation,    *
*   exceptions or library types beyond <math.h> and <stdint.h>.          *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef RAY_SHARED_H
#define RAY_SHARED_H

#include <math.h>
#include <stdint.h>

#if defined( __CUDACC__ )
#define RAY_HD          __host__ __device__
#define RAY_HD_INLINE   __host__ __device__ __forceinline__
#else
#define RAY_HD
#define RAY_HD_INLINE   inline
#endif

namespace RayShared
{
        // Ray's pi since 1997 (Globals.h's PI): not quite M_PI, and kept so
        // the CPU's images stay the same.
    template <class T> RAY_HD_INLINE T Pi( void ) { return (T)3.1415926536897932; }

        // The math library, by scalar: double on the CPU, float on the GPU.
    RAY_HD_INLINE double Sqrt( double nValue ) { return sqrt( nValue ); }
    RAY_HD_INLINE float  Sqrt( float nValue ) { return sqrtf( nValue ); }
    RAY_HD_INLINE double Sin( double nValue ) { return sin( nValue ); }
    RAY_HD_INLINE float  Sin( float nValue ) { return sinf( nValue ); }
    RAY_HD_INLINE double Cos( double nValue ) { return cos( nValue ); }
    RAY_HD_INLINE float  Cos( float nValue ) { return cosf( nValue ); }
    RAY_HD_INLINE double Abs( double nValue ) { return fabs( nValue ); }
    RAY_HD_INLINE float  Abs( float nValue ) { return fabsf( nValue ); }
    RAY_HD_INLINE double Floor( double nValue ) { return floor( nValue ); }
    RAY_HD_INLINE float  Floor( float nValue ) { return floorf( nValue ); }
    RAY_HD_INLINE double Exp( double nValue ) { return exp( nValue ); }
    RAY_HD_INLINE float  Exp( float nValue ) { return expf( nValue ); }
    RAY_HD_INLINE double Log( double nValue ) { return log( nValue ); }
    RAY_HD_INLINE float  Log( float nValue ) { return logf( nValue ); }
    RAY_HD_INLINE double Acos( double nValue ) { return acos( nValue ); }
    RAY_HD_INLINE float  Acos( float nValue ) { return acosf( nValue ); }
    RAY_HD_INLINE double Tan( double nValue ) { return tan( nValue ); }
    RAY_HD_INLINE float  Tan( float nValue ) { return tanf( nValue ); }
    RAY_HD_INLINE double Atan2( double nY, double nX ) { return atan2( nY, nX ); }
    RAY_HD_INLINE float  Atan2( float nY, float nX ) { return atan2f( nY, nX ); }
    RAY_HD_INLINE double Asin( double nValue ) { return asin( nValue ); }
    RAY_HD_INLINE float  Asin( float nValue ) { return asinf( nValue ); }
    RAY_HD_INLINE double Pow( double nBase, double nPower ) { return pow( nBase, nPower ); }
    RAY_HD_INLINE float  Pow( float nBase, float nPower ) { return powf( nBase, nPower ); }

        // A double product or sum the GPU must not fuse into a multiply-add
        // (nvcc contracts by default; Ray's CPU builds don't): sample points
        // and the adaptive sampler's sums must come out bit for bit the CPU's.
#if defined( __CUDA_ARCH__ )
    RAY_HD_INLINE double MulD( double nA, double nB ) { return __dmul_rn( nA, nB ); }
    RAY_HD_INLINE double AddD( double nA, double nB ) { return __dadd_rn( nA, nB ); }
#else
    RAY_HD_INLINE double MulD( double nA, double nB ) { return nA * nB; }
    RAY_HD_INLINE double AddD( double nA, double nB ) { return nA + nB; }
#endif

        /// A point or direction.
    template <class T>
    struct TVec3
    {
        T   x;
        T   y;
        T   z;
    };

    template <class T> RAY_HD_INLINE TVec3<T> Vec3( T nX, T nY, T nZ )
    {
        TVec3<T> oResult;

        oResult.x = nX;
        oResult.y = nY;
        oResult.z = nZ;
        return oResult;
    }
    template <class T> RAY_HD_INLINE TVec3<T> Add( const TVec3<T> &oA, const TVec3<T> &oB )
    {
        return Vec3<T>( oA.x + oB.x, oA.y + oB.y, oA.z + oB.z );
    }
    template <class T> RAY_HD_INLINE TVec3<T> Sub( const TVec3<T> &oA, const TVec3<T> &oB )
    {
        return Vec3<T>( oA.x - oB.x, oA.y - oB.y, oA.z - oB.z );
    }
    template <class T> RAY_HD_INLINE TVec3<T> Scale( const TVec3<T> &oA, T nScale )
    {
        return Vec3<T>( oA.x * nScale, oA.y * nScale, oA.z * nScale );
    }
    template <class T> RAY_HD_INLINE T Dot( const TVec3<T> &oA, const TVec3<T> &oB )
    {
        return ( oA.x * oB.x ) + ( oA.y * oB.y ) + ( oA.z * oB.z );
    }
        /// oA x oB.
    template <class T> RAY_HD_INLINE TVec3<T> Cross( const TVec3<T> &oA, const TVec3<T> &oB )
    {
        return Vec3<T>( ( oA.y * oB.z ) - ( oA.z * oB.y ), ( oA.z * oB.x ) - ( oA.x * oB.z ), ( oA.x * oB.y ) - ( oA.y * oB.x ) );
    }
    template <class T> RAY_HD_INLINE T Magnitude( const TVec3<T> &oA )
    {
        return Sqrt( ( oA.x * oA.x ) + ( oA.y * oA.y ) + ( oA.z * oA.z ) );
    }
        /// Made unit length, by dividing (as CVector::Normalize does); a
        /// zero vector stays zero.
    template <class T> RAY_HD_INLINE void Normalize( TVec3<T> &oA )
    {
        T nMagnitude = Sqrt( ( oA.x * oA.x ) + ( oA.y * oA.y ) + ( oA.z * oA.z ) );

        if ( nMagnitude != (T)0 )
        {
            oA.x /= nMagnitude;
            oA.y /= nMagnitude;
            oA.z /= nMagnitude;
        }
    }
    template <class T> RAY_HD_INLINE TVec3<T> Normalized( TVec3<T> oA )
    {
        Normalize( oA );
        return oA;
    }

        /// A linear color, red, green and blue.
    template <class T>
    struct TColor
    {
        T   r;
        T   g;
        T   b;
    };

    template <class T> RAY_HD_INLINE TColor<T> Color( T nRed, T nGreen, T nBlue )
    {
        TColor<T> oResult;

        oResult.r = nRed;
        oResult.g = nGreen;
        oResult.b = nBlue;
        return oResult;
    }
    template <class T> RAY_HD_INLINE TColor<T> Add( const TColor<T> &oA, const TColor<T> &oB )
    {
        return Color<T>( oA.r + oB.r, oA.g + oB.g, oA.b + oB.b );
    }
    template <class T> RAY_HD_INLINE TColor<T> Scale( const TColor<T> &oA, T nScale )
    {
        return Color<T>( oA.r * nScale, oA.g * nScale, oA.b * nScale );
    }
    template <class T> RAY_HD_INLINE TColor<T> Mul( const TColor<T> &oA, const TColor<T> &oB )
    {
        return Color<T>( oA.r * oB.r, oA.g * oB.g, oA.b * oB.b );
    }
    template <class T> RAY_HD_INLINE bool IsBlack( const TColor<T> &oA )
    {
        return oA.r == (T)0 && oA.g == (T)0 && oA.b == (T)0;
    }
        /// Rec. 709 luminance of the color's magnitudes (the light picker's
        /// brightness).
    template <class T> RAY_HD_INLINE T Brightness( const TColor<T> &oA )
    {
        return ( (T)0.2126 * Abs( oA.r ) ) + ( (T)0.7152 * Abs( oA.g ) ) + ( (T)0.0722 * Abs( oA.b ) );
    }
}

#endif // RAY_SHARED_H
