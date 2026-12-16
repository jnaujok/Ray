/*************************************************************************
*   SharedHaze                                                           *
*                                                                        *
*   Haze's math as shared code (2026-alpha-0.38.4.9): the stretch of a  *
*   ray inside a haze's box, its density at a point (even, thinning     *
*   with height, faded toward its edges, or a texture's), how deep a    *
*   path goes into it (closed form, or marched), how much light gets    *
*   through and how a color is seen through it. CHaze calls these with  *
*   double, the GPU backend with float; each is the CPU's own           *
*   arithmetic, in its order.                                           *
*                                                                        *
*   A textured density comes from the caller, as a functor that gives   *
*   the texture's density at a point in scene space (CScalarMap::At).   *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef RAY_SHARED_HAZE_H
#define RAY_SHARED_HAZE_H

#include "RayShared.h"

namespace RayShared
{
    RAY_HD_INLINE double Log1p( double nValue ) { return log1p( nValue ); }
    RAY_HD_INLINE float  Log1p( float nValue ) { return log1pf( nValue ); }
    RAY_HD_INLINE double Expm1( double nValue ) { return expm1( nValue ); }
    RAY_HD_INLINE float  Expm1( float nValue ) { return expm1f( nValue ); }
    RAY_HD_INLINE double Ceil( double nValue ) { return ceil( nValue ); }
    RAY_HD_INLINE float  Ceil( float nValue ) { return ceilf( nValue ); }

        // A number past any the haze means (CHaze's 1e300), and the most an
        // exponent may be before exp overflows the scalar.
    template <class T> RAY_HD_INLINE T HazeHuge( void ) { return (T)1e300; }
    template <> RAY_HD_INLINE float HazeHuge<float>( void ) { return 3e38f; }
    template <class T> RAY_HD_INLINE T HazeLimit( void ) { return (T)700.0; }
    template <> RAY_HD_INLINE float HazeLimit<float>( void ) { return 80.0f; }
    template <class T> RAY_HD_INLINE T HazeTiny( void ) { return (T)1e-300; }
    template <> RAY_HD_INLINE float HazeTiny<float>( void ) { return 1e-30f; }

        // The most steps one march takes: a longer stretch takes longer steps.
    const int HAZE_MAXIMUM_STEPS = 4096;

        /// A haze or a volume (CHaze's settings).
    template <class T>
    struct THaze
    {
        TColor<T>   oColor;
        T           nDensity;
        T           nHeightFalloff;
        T           nBaseHeight;
        int         bMapped;            // the density is a texture
        T           nStep;              // how far apart a marched haze is read
        int         bBounded;
        TVec3<T>    oMin;
        TVec3<T>    oMax;
        int         bEllipsoid;         // only the ellipsoid in the bounds
        T           nFade;              // how far in from the edge the density thins
        T           nAnisotropy;
        T           nScatter;           // the share of its density that scatters lamp light toward the eye
        int         nSteps;             // places along a ray each lamp's light is sampled
        int         nScatterDepth;      // the most bounces from the camera a ray scatters along (0: any)
    };

        /// Whether the haze is marched (CHaze::IsMarched).
    template <class T> RAY_HD_INLINE bool HazeIsMarched( const THaze<T> &oHaze )
    {
        return oHaze.bMapped || oHaze.bEllipsoid || oHaze.nFade > (T)0.0;
    }
        /// Whether there is any haze at all (CHaze::HasDensity).
    template <class T> RAY_HD_INLINE bool HazeHasDensity( const THaze<T> &oHaze )
    {
        return oHaze.bMapped || oHaze.nDensity > (T)0.0;
    }

        /// How much of the density is left at a point in the bounds: 1, or
        /// less near the edge of a faded haze; 0 outside its shape
        /// (CHaze::ShapeAt).
    template <class T> RAY_HD T HazeShapeAt( const THaze<T> &oHaze, const TVec3<T> &oPoint )
    {
        T   anAt[ 3 ] = { oPoint.x, oPoint.y, oPoint.z };
        T   anMin[ 3 ] = { oHaze.oMin.x, oHaze.oMin.y, oHaze.oMin.z };
        T   anMax[ 3 ] = { oHaze.oMax.x, oHaze.oMax.y, oHaze.oMax.z };
        T   nInside = HazeHuge<T>();    // how far in from the edge, in scene units

        if ( oHaze.bEllipsoid )
        {
                // The distance in, roughly: how far inside the unit sphere the
                // point is once the box is squashed to a cube, times the
                // shortest half-width.
            T nSum = (T)0.0;
            T nHalf = HazeHuge<T>();

            for ( int nAxis = 0; nAxis < 3; nAxis++ )
            {
                T nSize = (T)0.5 * ( anMax[ nAxis ] - anMin[ nAxis ] );
                T nOff = ( anAt[ nAxis ] - ( (T)0.5 * ( anMin[ nAxis ] + anMax[ nAxis ] ) ) ) / nSize;

                nSum += nOff * nOff;
                if ( nSize < nHalf )
                    nHalf = nSize;
            }
            if ( nSum >= (T)1.0 )
                return (T)0.0;
            nInside = ( (T)1.0 - Sqrt( nSum ) ) * nHalf;
        }
        else
        {
            for ( int nAxis = 0; nAxis < 3; nAxis++ )
            {
                T nNear = anAt[ nAxis ] - anMin[ nAxis ];
                T nFar = anMax[ nAxis ] - anAt[ nAxis ];

                if ( nNear < (T)0.0 || nFar < (T)0.0 )
                    return (T)0.0;
                if ( nNear < nInside )
                    nInside = nNear;
                if ( nFar < nInside )
                    nInside = nFar;
            }
        }
        if ( ! ( oHaze.nFade > (T)0.0 ) || nInside >= oHaze.nFade )
            return (T)1.0;

            // Smoothly from 0 at the edge to 1 at the fade's depth.
        T nShare = nInside / oHaze.nFade;

        return nShare * nShare * ( (T)3.0 - ( (T)2.0 * nShare ) );
    }

        /// The stretch nStart to nEnd of the ray from oOrigin along the unit
        /// vector oDirection, up to nLength, that is in the haze's bounds
        /// (all of it, with none); false if none is (CHaze::Clip).
    template <class T> RAY_HD bool HazeClip( const THaze<T> &oHaze, const TVec3<T> &oOrigin, const TVec3<T> &oDirection, T nLength,
                                             T &nStart, T &nEnd )
    {
        nStart = (T)0.0;
        nEnd = nLength;
        if ( ! oHaze.bBounded )
            return nLength > (T)0.0;

        T   anFrom[ 3 ] = { oOrigin.x, oOrigin.y, oOrigin.z };
        T   anAlong[ 3 ] = { oDirection.x, oDirection.y, oDirection.z };
        T   anMin[ 3 ] = { oHaze.oMin.x, oHaze.oMin.y, oHaze.oMin.z };
        T   anMax[ 3 ] = { oHaze.oMax.x, oHaze.oMax.y, oHaze.oMax.z };
        T   nFirst = (T)0.0;
        T   nLast = nLength;

        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            if ( Abs( anAlong[ nAxis ] ) < HazeTiny<T>() )
            {
                if ( anFrom[ nAxis ] < anMin[ nAxis ] || anFrom[ nAxis ] > anMax[ nAxis ] )
                    return false;
                continue;
            }

            T nNear = ( anMin[ nAxis ] - anFrom[ nAxis ] ) / anAlong[ nAxis ];
            T nFar = ( anMax[ nAxis ] - anFrom[ nAxis ] ) / anAlong[ nAxis ];

            if ( nNear > nFar )
            {
                T nSwap = nNear;

                nNear = nFar;
                nFar = nSwap;
            }
            if ( nNear > nFirst )
                nFirst = nNear;
            if ( nFar < nLast )
                nLast = nFar;
            if ( ! ( nLast > nFirst ) )
                return false;
        }
        nStart = nFirst;
        nEnd = nLast;
        return true;
    }

        /// The density at a point (CHaze::DensityAt); oMap gives a textured
        /// density there.
    template <class T, class TMap> RAY_HD T HazeDensityAt( const THaze<T> &oHaze, const TVec3<T> &oPoint, const TMap &oMap )
    {
        if ( ! HazeHasDensity( oHaze ) )
            return (T)0.0;

        T nShape = (T)1.0;

        if ( oHaze.bBounded )
        {
            nShape = HazeShapeAt( oHaze, oPoint );
            if ( ! ( nShape > (T)0.0 ) )
                return (T)0.0;
        }

        T nDensity = oHaze.nDensity;

        if ( oHaze.bMapped )
        {
            nDensity = oMap( oPoint );
            if ( ! ( nDensity > (T)0.0 ) )
                return (T)0.0;
        }
        nDensity *= nShape;
        if ( oHaze.nHeightFalloff <= (T)0.0 )
            return nDensity;

        T nLift = - oHaze.nHeightFalloff * ( oPoint.y - oHaze.nBaseHeight );

        if ( nLift > HazeLimit<T>() )
            nLift = HazeLimit<T>();
        return nDensity * Exp( nLift );
    }

        /// The density's integral over nLength from oOrigin, ignoring the
        /// bounds: closed form for an untextured density, else marched, each
        /// step read nJitter (0 to 1) of the way through (CHaze::DepthAlong).
    template <class T, class TMap> RAY_HD T HazeDepthAlong( const THaze<T> &oHaze, const TVec3<T> &oOrigin, const TVec3<T> &oDirection, T nLength,
                                                            T nJitter, const TMap &oMap )
    {
        if ( ! ( nLength > (T)0.0 ) )
            return (T)0.0;
        if ( HazeIsMarched( oHaze ) )
        {
            int nSteps = (int)Ceil( nLength / oHaze.nStep );

            if ( nSteps < 1 )
                nSteps = 1;
            if ( nSteps > HAZE_MAXIMUM_STEPS )
                nSteps = HAZE_MAXIMUM_STEPS;

            T nWidth = nLength / (T)nSteps;
            T nSum = (T)0.0;

            if ( ! ( nJitter >= (T)0.0 && nJitter < (T)1.0 ) )
                nJitter = (T)0.5;
            for ( int nIndex = 0; nIndex < nSteps; nIndex++ )
            {
                TVec3<T> oAlong = Scale( oDirection, ( (T)nIndex + nJitter ) * nWidth );

                nSum += HazeDensityAt( oHaze, Add( oOrigin, oAlong ), oMap ) * nWidth;
                if ( nSum > (T)700.0 )
                    break;                  // nothing gets through already
            }
            return nSum;
        }
        if ( oHaze.nHeightFalloff <= (T)0.0 )
            return oHaze.nDensity * nLength;

            // density( t ) = d exp( -k ( y0 + t dy - base ) ), so its integral
            // from 0 to L is d exp( -k ( y0 - base ) ) ( 1 - exp( -k dy L ) ) / ( k dy ).
        T nHeight = oOrigin.y - oHaze.nBaseHeight;
        T nLift = - oHaze.nHeightFalloff * nHeight;
        T nRate = oHaze.nHeightFalloff * oDirection.y;
        T nExponent = nRate * nLength;

        if ( nLift > HazeLimit<T>() )
            return HazeHuge<T>();           // far down in ever thicker haze: nothing gets through
        T nStart = oHaze.nDensity * Exp( nLift );

        if ( Abs( nExponent ) < (T)1e-12 )
            return nStart * nLength;
        if ( nExponent < - HazeLimit<T>() )
            return HazeHuge<T>();
        return nStart * ( - Expm1( - nExponent ) ) / nRate;
    }

        /// The integral of the density from oOrigin along the unit vector
        /// oDirection for nLength scene units (CHaze::OpticalDepth).
    template <class T, class TMap> RAY_HD T HazeOpticalDepth( const THaze<T> &oHaze, const TVec3<T> &oOrigin, const TVec3<T> &oDirection, T nLength,
                                                              T nJitter, const TMap &oMap )
    {
        T nStart;
        T nEnd;

        if ( ! HazeHasDensity( oHaze ) || ! ( nLength > (T)0.0 ) || ! HazeClip( oHaze, oOrigin, oDirection, nLength, nStart, nEnd ) )
            return (T)0.0;
        if ( nStart <= (T)0.0 )
            return HazeDepthAlong( oHaze, oOrigin, oDirection, nEnd, nJitter, oMap );
        return HazeDepthAlong( oHaze, Add( oOrigin, Scale( oDirection, nStart ) ), oDirection, nEnd - nStart, nJitter, oMap );
    }

        /// How much light gets through that path, 0 to 1
        /// (CHaze::Transmittance).
    template <class T, class TMap> RAY_HD T HazeTransmittance( const THaze<T> &oHaze, const TVec3<T> &oOrigin, const TVec3<T> &oDirection, T nLength,
                                                               T nJitter, const TMap &oMap )
    {
        T nDepth = HazeOpticalDepth( oHaze, oOrigin, oDirection, nLength, nJitter, oMap );

        if ( nDepth <= (T)0.0 )
            return (T)1.0;
        if ( nDepth > (T)700.0 )
            return (T)0.0;
        return Exp( - nDepth );
    }

        /// How far from oOrigin along the unit vector oDirection the optical
        /// depth reaches nDepth; HazeHuge if it never does
        /// (CHaze::DistanceForDepth).
    template <class T, class TMap> RAY_HD T HazeDistanceForDepth( const THaze<T> &oHaze, const TVec3<T> &oOrigin, const TVec3<T> &oDirection, T nDepth,
                                                                  T nFarAway, const TMap &oMap )
    {
        if ( ! ( nDepth > (T)0.0 ) )
            return (T)0.0;
        if ( ! HazeHasDensity( oHaze ) )
            return HazeHuge<T>();

        T nStart;
        T nEnd;

        if ( ! HazeClip( oHaze, oOrigin, oDirection, nFarAway, nStart, nEnd ) )
            return HazeHuge<T>();

        TVec3<T> oFrom = Add( oOrigin, Scale( oDirection, nStart ) );

        if ( HazeIsMarched( oHaze ) )
        {
                // Step through it until the depth is reached, then back into
                // the last step by the share of it the depth still needed.
            T   nSpan = nEnd - nStart;
            int nSteps = (int)Ceil( nSpan / oHaze.nStep );

            if ( nSteps < 1 )
                nSteps = 1;
            if ( nSteps > HAZE_MAXIMUM_STEPS )
                nSteps = HAZE_MAXIMUM_STEPS;

            T nWidth = nSpan / (T)nSteps;
            T nSum = (T)0.0;

            for ( int nIndex = 0; nIndex < nSteps; nIndex++ )
            {
                TVec3<T> oAlong = Scale( oDirection, ( (T)nIndex + (T)0.5 ) * nWidth );
                T        nAdd = HazeDensityAt( oHaze, Add( oFrom, oAlong ), oMap ) * nWidth;

                if ( nSum + nAdd >= nDepth && nAdd > (T)0.0 )
                    return nStart + ( ( (T)nIndex + ( ( nDepth - nSum ) / nAdd ) ) * nWidth );
                nSum += nAdd;
            }
            return HazeHuge<T>();
        }

        T nDistance;

        if ( oHaze.nHeightFalloff <= (T)0.0 )
            nDistance = nDepth / oHaze.nDensity;
        else
        {
                // The inverse of the closed form: depth( t ) = s ( 1 - exp( -r t ) ) / r,
                // with s the density at the origin and r the falloff times the
                // climb, so t = -log( 1 - depth r / s ) / r.
            T nFirst = HazeDensityAt( oHaze, oFrom, oMap );
            T nRate = oHaze.nHeightFalloff * oDirection.y;

            if ( ! ( nFirst > (T)0.0 ) )
                return HazeHuge<T>();
            if ( Abs( nRate ) < (T)1e-12 )
                nDistance = nDepth / nFirst;
            else
            {
                T nPart = nDepth * nRate / nFirst;

                if ( nPart >= (T)1.0 )
                    return HazeHuge<T>();   // climbing out of the haze before it gets that deep
                nDistance = - Log1p( - nPart ) / nRate;
            }
        }
        if ( oHaze.bBounded && nDistance > nEnd - nStart )
            return HazeHuge<T>();           // out of the box before it gets that deep
        return nStart + nDistance;
    }

        /// The share of the light scattered at an angle of cosine nCos from
        /// its path, per unit of solid angle (Henyey-Greenstein, CHaze::Phase).
    template <class T> RAY_HD_INLINE T HazePhase( const THaze<T> &oHaze, T nCos )
    {
        T nG = oHaze.nAnisotropy;
        T nDenominator = (T)1.0 + ( nG * nG ) - ( (T)2.0 * nG * nCos );

        if ( nG == (T)0.0 )
            return (T)1.0 / ( (T)4.0 * Pi<T>() );
        return ( (T)1.0 - ( nG * nG ) ) / ( (T)4.0 * Pi<T>() * nDenominator * Sqrt( nDenominator ) );
    }

        /// oColor seen through haze that lets nTransmittance through
        /// (CHaze::Through).
    template <class T> RAY_HD_INLINE TColor<T> HazeThrough( const THaze<T> &oHaze, const TColor<T> &oColor, T nTransmittance )
    {
        return Add( Scale( oColor, nTransmittance ), Scale( oHaze.oColor, (T)1.0 - nTransmittance ) );
    }

    RAY_HD_INLINE double Log( double nValue ) { return log( nValue ); }
    RAY_HD_INLINE float  Log( float nValue ) { return logf( nValue ); }

        /// Equiangular sampling along a ray toward a point light (Kulla and
        /// Fajardo, 2012), as CScene::ScatteredAlong sets it up: where the
        /// ray from oStart along the unit oAlong comes nearest oCenter
        /// (nOffset along it, nNearest away) and the angles its ends make
        /// there. False if the stretch of nLength makes no angle.
    template <class T> RAY_HD bool HazeEquiangular( const TVec3<T> &oStart, const TVec3<T> &oAlong, const TVec3<T> &oCenter, T nLength,
                                                    T &nOffset, T &nNearest, T &nAngleA, T &nAngleB )
    {
        TVec3<T> oToCenter = Sub( oCenter, oStart );

        nOffset = Dot( oToCenter, oAlong );

        TVec3<T> oFoot = Add( oStart, Scale( oAlong, nOffset ) );
        TVec3<T> oAcross = Sub( oCenter, oFoot );

        nNearest = Magnitude( oAcross );
        if ( nNearest < (T)1e-9 * ( (T)1.0 + Magnitude( oToCenter ) ) )
            nNearest = (T)1e-9 * ( (T)1.0 + Magnitude( oToCenter ) );
        nAngleA = Atan2( - nOffset, nNearest );
        nAngleB = Atan2( nLength - nOffset, nNearest );
        return nAngleB > nAngleA;
    }

        /// The step at nU (0 to 1) of an equiangular setup: how far along
        /// the ray it falls (within 0 to nLength), and the chance density of
        /// picking it there.
    template <class T> RAY_HD void HazeEquiangularStep( T nU, T nOffset, T nNearest, T nAngleA, T nAngleB, T nLength, T &nT, T &nChance )
    {
        T nAngle = nAngleA + ( nU * ( nAngleB - nAngleA ) );
        T nFromFoot = nNearest * Tan( nAngle );

        nT = nOffset + nFromFoot;
        if ( nT < (T)0.0 )
            nT = (T)0.0;
        if ( nT > nLength )
            nT = nLength;
        nChance = nNearest / ( ( nAngleB - nAngleA ) * ( ( nNearest * nNearest ) + ( nFromFoot * nFromFoot ) ) );
    }

        /// The optical depth a sunlit step at nU falls at, picked by the
        /// share of the light the haze lets through (nThrough along all of
        /// it).
    template <class T> RAY_HD_INLINE T HazeSunDepth( T nU, T nThrough )
    {
        return - Log( (T)1.0 - ( nU * ( (T)1.0 - nThrough ) ) );
    }
}

#endif // RAY_SHARED_HAZE_H
