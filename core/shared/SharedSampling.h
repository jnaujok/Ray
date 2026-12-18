/*************************************************************************
*   SharedSampling                                                       *
*                                                                        *
*   The sample points of Sampling.h and CRay, as shared code             *
*   (2026-alpha-0.38.1): the hashes that key every sample to its pixel   *
*   and purpose, and the maps from the unit square to discs, cones and   *
*   half spheres. Both backends draw the same numbers from them.         *
*                                                                        *
*   A ray's sample state (key and point) is always kept in double, even  *
*   on the GPU: a child ray's key hashes its parent's exact bits, so     *
*   only doubles give the GPU the CPU's numbers. The maps that use a     *
*   point are templated on the scalar.                                   *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef RAY_SHARED_SAMPLING_H
#define RAY_SHARED_SAMPLING_H

#include "RayShared.h"

#if !defined( __CUDACC__ )
#include <string.h>
#endif

namespace RayShared
{
        /// SplitMix64's finalizer.
    RAY_HD_INLINE uint64_t Mix( uint64_t nValue )
    {
        nValue += 0x9E3779B97F4A7C15ULL;
        nValue = ( nValue ^ ( nValue >> 30 ) ) * 0xBF58476D1CE4E5B9ULL;
        nValue = ( nValue ^ ( nValue >> 27 ) ) * 0x94D049BB133111EBULL;
        return nValue ^ ( nValue >> 31 );
    }

        /// A number from 0 up to 1 from a hash's top bits.
    RAY_HD_INLINE double Unit( uint64_t nValue )
    {
        return (double)( nValue >> 11 ) * ( 1.0 / 9007199254740992.0 );
    }

        /// A double's bits.
    RAY_HD_INLINE uint64_t Bits( double dValue )
    {
#if defined( __CUDA_ARCH__ )
        return (uint64_t)__double_as_longlong( dValue );
#else
        uint64_t nBits;

        memcpy( &nBits, &dValue, sizeof( nBits ) );
        return nBits;
#endif
    }

        /// Kensler's stateless permutation: where index nIndex (0 up to
        /// nCount) goes in a shuffle of 0 up to nCount picked by nSeed.
    RAY_HD_INLINE uint32_t Permute( uint32_t nIndex, uint32_t nCount, uint32_t nSeed )
    {
        uint32_t nMask = nCount - 1;

        nMask |= nMask >> 1;
        nMask |= nMask >> 2;
        nMask |= nMask >> 4;
        nMask |= nMask >> 8;
        nMask |= nMask >> 16;
        do
        {
            nIndex ^= nSeed;
            nIndex *= 0xe170893dU;
            nIndex ^= nSeed >> 16;
            nIndex ^= ( nIndex & nMask ) >> 4;
            nIndex ^= nSeed >> 8;
            nIndex *= 0x0929eb3fU;
            nIndex ^= nSeed >> 23;
            nIndex ^= ( nIndex & nMask ) >> 1;
            nIndex *= 1U | ( nSeed >> 27 );
            nIndex *= 0x6935fa69U;
            nIndex ^= ( nIndex & nMask ) >> 11;
            nIndex *= 0x74dcb303U;
            nIndex ^= ( nIndex & nMask ) >> 2;
            nIndex *= 0x9e501cc3U;
            nIndex ^= ( nIndex & nMask ) >> 2;
            nIndex *= 0xc860a3dfU;
            nIndex &= nMask;
            nIndex ^= nIndex >> 5;
        } while ( nIndex >= nCount );
        return ( nIndex + nSeed ) % nCount;
    }

        /// A camera sample's place (0 up to 1) along something every ray of
        /// it shares, its shutter time or its wavelength (CRay::ShutterTime,
        /// CRay::WavelengthOffset): with nCount samples a pixel, sample
        /// nIndex's stratum in a shuffle of them, jittered by nSalt's hash;
        /// else from the sample point's bits (dU's first if bUFirst).
    template <class T>
    RAY_HD_INLINE T SampleStratum( uint64_t nKey, uint64_t nPurpose, uint32_t nIndex, uint32_t nCount, double dU, double dV, uint64_t nSalt,
                                   bool bUFirst )
    {
        uint64_t nHash = Mix( nKey ^ Mix( nPurpose ) );

        if ( nCount > 1 )
        {
            uint32_t nStratum = Permute( nIndex, nCount, (uint32_t)( nHash >> 32 ) );
            T        nJitter = (T)Unit( Mix( nHash ^ Mix( (uint64_t)nIndex + nSalt ) ) );

            return ( (T)nStratum + nJitter ) / (T)nCount;
        }

        uint64_t nFirst = bUFirst ? Bits( dU ) : Bits( dV );
        uint64_t nSecond = bUFirst ? Bits( dV ) : Bits( dU );

        return (T)Unit( Mix( Mix( nHash ^ nFirst ) ^ nSecond ) );
    }

        /// The fractional part, from 0 up to 1.
    template <class T> RAY_HD_INLINE T Wrap( T nValue )
    {
        return nValue - (T)Floor( (double)nValue );
    }

        /// The kth of several points spread over the unit square from
        /// (nU, nV): Roberts's R2 sequence, shifted to start there.
    template <class T> RAY_HD_INLINE void Spread( T nU, T nV, int nK, T &nOutU, T &nOutV )
    {
        nOutU = Wrap<T>( nU + ( nK * (T)0.7548776662466927 ) );
        nOutV = Wrap<T>( nV + ( nK * (T)0.5698402909980532 ) );
    }

        /// Shirley and Chiu's concentric map from the unit square to the
        /// unit disc.
    template <class T> RAY_HD_INLINE void ConcentricDisc( T nU, T nV, T &nX, T &nY )
    {
        T nA = ( (T)2.0 * nU ) - (T)1.0;
        T nB = ( (T)2.0 * nV ) - (T)1.0;
        T nRadius;
        T nAngle;

        if ( nA == (T)0.0 && nB == (T)0.0 )
        {
            nX = nY = (T)0.0;
            return;
        }
        if ( Abs( nA ) > Abs( nB ) )
        {
            nRadius = nA;
            nAngle = ( Pi<T>() / (T)4.0 ) * ( nB / nA );
        }
        else
        {
            nRadius = nB;
            nAngle = ( Pi<T>() / (T)2.0 ) - ( ( Pi<T>() / (T)4.0 ) * ( nA / nB ) );
        }
        nX = nRadius * Cos( nAngle );
        nY = nRadius * Sin( nAngle );
    }

        /// Two unit vectors at right angles to the unit vector oAxis and to
        /// each other.
    template <class T> RAY_HD_INLINE void Basis( const TVec3<T> &oAxis, TVec3<T> &oFirst, TVec3<T> &oSecond )
    {
        TVec3<T> oHelper = ( Abs( oAxis.x ) < (T)0.9 ) ? Vec3<T>( 1.0, 0.0, 0.0 ) : Vec3<T>( 0.0, 1.0, 0.0 );

        oFirst = Cross( oAxis, oHelper );
        Normalize( oFirst );
        oSecond = Cross( oAxis, oFirst );
        Normalize( oSecond );
    }

        /// A direction in the cone about the unit oAxis whose edge is at
        /// cosine 1 - nSpan, even over its solid angle (2 pi nSpan).
    template <class T> RAY_HD_INLINE TVec3<T> Cone( const TVec3<T> &oAxis, T nSpan, T nU, T nV )
    {
        TVec3<T> oFirst;
        TVec3<T> oSecond;
        T        nCos = (T)1.0 - ( nU * nSpan );
        T        nSinSquared = (T)1.0 - ( nCos * nCos );
        T        nSin = ( nSinSquared > (T)0.0 ) ? Sqrt( nSinSquared ) : (T)0.0;
        T        nTurn = (T)2.0 * Pi<T>() * nV;

        Basis( oAxis, oFirst, oSecond );

        TVec3<T> oAlong = Scale( oAxis, nCos );
        TVec3<T> oSide1 = Scale( oFirst, nSin * Cos( nTurn ) );
        TVec3<T> oSide2 = Scale( oSecond, nSin * Sin( nTurn ) );
        TVec3<T> oPartway = Add( oAlong, oSide1 );

        return Add( oPartway, oSide2 );
    }

        /// A GGX (Trowbridge-Reitz) microfacet normal about the unit
        /// oNormal, of roughness nAlpha.
    template <class T> RAY_HD_INLINE TVec3<T> Microfacet( const TVec3<T> &oNormal, T nAlpha, T nU, T nV )
    {
        TVec3<T> oFirst;
        TVec3<T> oSecond;

        if ( nU > (T)0.999999 )
            nU = (T)0.999999;

        T        nTan = nAlpha * Sqrt( nU / ( (T)1.0 - nU ) );
        T        nCos = (T)1.0 / Sqrt( (T)1.0 + ( nTan * nTan ) );
        T        nSin = nTan * nCos;
        T        nPhi = (T)2.0 * Pi<T>() * nV;

        Basis( oNormal, oFirst, oSecond );

        TVec3<T> oAlong = Scale( oNormal, nCos );
        TVec3<T> oAcross1 = Scale( oFirst, nSin * Cos( nPhi ) );
        TVec3<T> oAcross2 = Scale( oSecond, nSin * Sin( nPhi ) );
        TVec3<T> oSum = Add( oAlong, oAcross1 );
        TVec3<T> oResult = Add( oSum, oAcross2 );

        Normalize( oResult );
        return oResult;
    }

        /// A direction about the unit oUp from (nU, nV), spread by the
        /// cosine (Malley's method), with oFirst and oSecond its Basis.
    template <class T> RAY_HD_INLINE TVec3<T> CosineDirection( const TVec3<T> &oUp, const TVec3<T> &oFirst, const TVec3<T> &oSecond,
                                                               T nU, T nV )
    {
        T nX;
        T nY;

        ConcentricDisc<T>( nU, nV, nX, nY );

        T        nRest = (T)1.0 - ( nX * nX ) - ( nY * nY );
        T        nAlongUp = ( nRest > (T)0.0 ) ? Sqrt( nRest ) : (T)0.0;
        TVec3<T> oAcross1 = Scale( oFirst, nX );
        TVec3<T> oAcross2 = Scale( oSecond, nY );
        TVec3<T> oAlong = Scale( oUp, nAlongUp );
        TVec3<T> oPartway = Add( oAcross1, oAcross2 );

        return Add( oPartway, oAlong );
    }

        /// A ray's sample state: its key and its point in the unit square
        /// (CRay's m_nSampleKey, m_nSampleU and m_nSampleV).
    struct SSampleState
    {
        uint64_t    nKey;
        double      nU;
        double      nV;
    };

        /// A primary ray's key, from its pixel (before any noise seed).
    RAY_HD_INLINE uint64_t PixelKey( int nPixelX, int nPixelY )
    {
        return Mix( Mix( (uint64_t)(int64_t)nPixelX ) ^ (uint64_t)(int64_t)nPixelY );
    }

        /// The point a ray at depth nDepth draws for nPurpose (CRay::
        /// SamplePoint): its own point shifted, turned and mirrored by a
        /// hash of the purpose.
    RAY_HD_INLINE void SamplePoint( const SSampleState &oState, long nDepth, uint64_t nPurpose, double &nU, double &nV )
    {
        uint64_t    nHash = Mix( oState.nKey ^ Mix( nPurpose + ( (uint64_t)nDepth << 40 ) ) );
        uint64_t    nTurn = Mix( Mix( nHash ) );
        double      nShiftedU = Wrap<double>( oState.nU + Unit( nHash ) );
        double      nShiftedV = Wrap<double>( oState.nV + Unit( Mix( nHash ) ) );

        if ( nTurn & 1 )
            nShiftedU = ( nShiftedU > 0.0 ) ? 1.0 - nShiftedU : 0.0;
        if ( nTurn & 2 )
            nShiftedV = ( nShiftedV > 0.0 ) ? 1.0 - nShiftedV : 0.0;
        if ( nTurn & 4 )
        {
            nU = nShiftedV;
            nV = nShiftedU;
        }
        else
        {
            nU = nShiftedU;
            nV = nShiftedV;
        }
    }

        /// A ray made from oParent (at depth nDepth) for nBranch: its state
        /// is a hash of the parent's exact bits (CRay::InheritSample).
    RAY_HD_INLINE SSampleState Inherit( const SSampleState &oParent, long nDepth, uint64_t nBranch )
    {
        SSampleState oChild;
        uint64_t     nBitsU = Bits( oParent.nU );
        uint64_t     nBitsV = Bits( oParent.nV );

        oChild.nKey = Mix( oParent.nKey ^ Mix( nBranch + ( (uint64_t)nDepth << 40 ) ) );

        uint64_t     nHash = Mix( Mix( oChild.nKey ^ nBitsU ) ^ nBitsV );

        oChild.nU = Unit( nHash );
        oChild.nV = Unit( Mix( nHash ) );
        return oChild;
    }
        /// The stratified sampler's key for pixel (nX, nY), from its seed's
        /// key (the seed mixed, then any noise seed: CStratifiedSampler).
    RAY_HD_INLINE uint64_t StratifiedPixelKey( uint64_t nSeedKey, int nX, int nY )
    {
        uint64_t nKey = Mix( nSeedKey ^ (uint64_t)(uint32_t)nX );

        return Mix( nKey ^ (uint64_t)(uint32_t)nY );
    }

        /// Where the stratified sampler's ray nRay of an nGrid by nGrid
        /// pixel falls in it, from the pixel's key: jittered in its cell.
    RAY_HD_INLINE void StratifiedPoint( uint64_t nPixelKey, int nRay, int nGrid, double &nU, double &nV )
    {
        uint64_t nKey = Mix( nPixelKey ^ (uint64_t)(uint32_t)nRay );

        nU = ( ( nRay % nGrid ) + Unit( nKey ) ) / nGrid;
        nV = ( ( nRay / nGrid ) + Unit( Mix( nKey ) ) ) / nGrid;
    }
}

#endif // RAY_SHARED_SAMPLING_H
