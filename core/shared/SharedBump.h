/*************************************************************************
*   SharedBump                                                           *
*                                                                        *
*   A bump map's tilt of the shading normal as shared code              *
*   (2026-alpha-0.38.4.2): heights by central differences, or a normal   *
*   map's tangent-space normal, read through a lookup the caller gives   *
*   (CBumpMap::Perturb's texture at a point near the surface: its color, *
*   and its surface coordinates if it has them). Each step is the CPU's  *
*   own arithmetic, in its order.                                        *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef RAY_SHARED_BUMP_H
#define RAY_SHARED_BUMP_H

#include "RayShared.h"

namespace RayShared
{
    enum EBumpMode { BUMP_HEIGHT = 0, BUMP_NORMAL = 1 };

    template <class T> RAY_HD_INLINE TVec3<T> BumpCombine( T nA, const TVec3<T> &oA, T nB, const TVec3<T> &oB )
    {
        return Vec3<T>( nA * oA.x + nB * oB.x, nA * oA.y + nB * oB.y, nA * oA.z + nB * oB.z );
    }

        /// A change in a surface coordinate, the short way round where it
        /// wraps.
    template <class T> RAY_HD_INLINE T BumpWrapped( T nDelta )
    {
        if ( nDelta > (T)0.5 )
            return nDelta - (T)1.0;
        if ( nDelta < (T)-0.5 )
            return nDelta + (T)1.0;
        return nDelta;
    }

        /// Tilts oNormal by a bump map (CBumpMap::Perturb). fnLookup( point,
        /// bHasUV, nU, nV ) gives the texture's color at a point near the
        /// surface; nDepth (height mode) and nStrength (normal mode) are read
        /// at the point. FALSE, oNormal untouched, where nothing tilts it.
    template <class T, class FLookup>
    RAY_HD_INLINE bool BumpTilt( int nMode, T nDepth, T nStrength, T nStep, const TVec3<T> &oPoint, const TVec3<T> &oDirection, TVec3<T> &oNormal,
                                 FLookup fnLookup )
    {
        TVec3<T> oN = Normalized( oNormal );

        if ( Magnitude( oN ) == (T)0.0 )
            return false;

        T        nAX = Abs( oN.x );
        T        nAY = Abs( oN.y );
        T        nAZ = Abs( oN.z );
        TVec3<T> oAxis = ( nAX <= nAY && nAX <= nAZ ) ? Vec3<T>( 1, 0, 0 ) : ( nAY <= nAZ ) ? Vec3<T>( 0, 1, 0 ) : Vec3<T>( 0, 0, 1 );
        TVec3<T> oT1 = Normalized( Cross( oN, oAxis ) );
        TVec3<T> oT2 = Cross( oN, oT1 );
        TVec3<T> oStep1 = Scale( oT1, nStep );
        TVec3<T> oStep2 = Scale( oT2, nStep );
        TVec3<T> oPlus1 = Add( oPoint, oStep1 );
        TVec3<T> oMinus1 = Sub( oPoint, oStep1 );
        TVec3<T> oPlus2 = Add( oPoint, oStep2 );
        TVec3<T> oMinus2 = Sub( oPoint, oStep2 );
        TVec3<T> oTilted;
        bool     bHasUV;
        T        nU, nV;

        if ( nMode == BUMP_HEIGHT )
        {
            TColor<T> oP1 = fnLookup( oPlus1, bHasUV, nU, nV );
            TColor<T> oM1 = fnLookup( oMinus1, bHasUV, nU, nV );
            T         nSlope1 = nDepth * ( ( ( oP1.r + oP1.g + oP1.b ) / (T)3.0 ) - ( ( oM1.r + oM1.g + oM1.b ) / (T)3.0 ) ) / ( (T)2.0 * nStep );
            TColor<T> oP2 = fnLookup( oPlus2, bHasUV, nU, nV );
            TColor<T> oM2 = fnLookup( oMinus2, bHasUV, nU, nV );
            T         nSlope2 = nDepth * ( ( ( oP2.r + oP2.g + oP2.b ) / (T)3.0 ) - ( ( oM2.r + oM2.g + oM2.b ) / (T)3.0 ) ) / ( (T)2.0 * nStep );
            TVec3<T>  oSlope = BumpCombine( nSlope1, oT1, nSlope2, oT2 );

            oTilted = Sub( oN, oSlope );
        }
        else
        {
            T         nUp1, nVp1, nUm1, nVm1, nUp2, nVp2, nUm2, nVm2;
            TColor<T> oColor = fnLookup( oPoint, bHasUV, nU, nV );

            if ( ! bHasUV )
                return false;

            bool bAll = true;

            fnLookup( oPlus1, bHasUV, nUp1, nVp1 );
            bAll = bAll && bHasUV;
            fnLookup( oMinus1, bHasUV, nUm1, nVm1 );
            bAll = bAll && bHasUV;
            fnLookup( oPlus2, bHasUV, nUp2, nVp2 );
            bAll = bAll && bHasUV;
            fnLookup( oMinus2, bHasUV, nUm2, nVm2 );
            bAll = bAll && bHasUV;
            if ( ! bAll )
                return false;

            T nDU1 = BumpWrapped( nUp1 - nUm1 ) / ( (T)2.0 * nStep );
            T nDV1 = BumpWrapped( nVp1 - nVm1 ) / ( (T)2.0 * nStep );
            T nDU2 = BumpWrapped( nUp2 - nUm2 ) / ( (T)2.0 * nStep );
            T nDV2 = BumpWrapped( nVp2 - nVm2 ) / ( (T)2.0 * nStep );
            T nDeterminant = ( nDU1 * nDV2 ) - ( nDU2 * nDV1 );

            if ( Abs( nDeterminant ) < (T)1e-12 )
                return false;

            TVec3<T> oAlongU = BumpCombine( nDV2 / nDeterminant, oT1, -nDV1 / nDeterminant, oT2 );
            TVec3<T> oAlongV = BumpCombine( -nDU2 / nDeterminant, oT1, nDU1 / nDeterminant, oT2 );
            TVec3<T> oTangent = Normalized( oAlongU );
            TVec3<T> oBitangent = Cross( oN, oTangent );

            if ( Dot( oBitangent, oAlongV ) < (T)0.0 )
                oBitangent = Scale( oBitangent, (T)-1.0 );

            T        nX = ( ( (T)2.0 * oColor.r ) - (T)1.0 ) * nStrength;
            T        nY = ( ( (T)2.0 * oColor.g ) - (T)1.0 ) * nStrength;
            T        nZ = ( (T)2.0 * oColor.b ) - (T)1.0;
            TVec3<T> oInPlane = BumpCombine( nX, oTangent, nY, oBitangent );
            TVec3<T> oOut = Scale( oN, nZ );

            oTilted = Add( oInPlane, oOut );
        }
        Normalize( oTilted );
        if ( Magnitude( oTilted ) == (T)0.0 )
            return false;

        T nSmooth = Dot( oN, oDirection );
        T nBumped = Dot( oTilted, oDirection );

        if ( ( nSmooth < (T)0.0 && nBumped >= (T)0.0 ) || ( nSmooth > (T)0.0 && nBumped <= (T)0.0 ) )
            return false;
        oNormal = oTilted;
        return true;
    }
}

#endif // RAY_SHARED_BUMP_H
