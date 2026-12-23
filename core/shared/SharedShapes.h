/*************************************************************************
*   SharedShapes                                                         *
*                                                                        *
*   Analytic shapes' hit tests and the aim toward a glowing object, as   *
*   shared code (2026-alpha-0.38.1): CSphere, CPlane and CBox call       *
*   these, and so does the GPU backend's intersection program. Each is   *
*   the CPU's own arithmetic, in its order.                              *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef RAY_SHARED_SHAPES_H
#define RAY_SHARED_SHAPES_H

#include "SharedSampling.h"

namespace RayShared
{
        // A number past any distance in a scene: CBox's 1e300 for double.
    RAY_HD_INLINE double Huge( double ) { return 1e300; }
    RAY_HD_INLINE float  Huge( float ) { return 1e30f; }

        /// Where the ray oOrigin + t oDirection meets the sphere, nearer
        /// than nLimit and past 0 (CSphere::Intersect). nInside comes back
        /// 1 when the ray starts inside it, 0 when outside, and -1 for the
        /// rare tangent hit, which leaves the point's flag as it was.
    template <class T>
    RAY_HD_INLINE bool SphereHit( const TVec3<T> &oOrigin, const TVec3<T> &oDirection, const TVec3<T> &oCenter, T nRadius, T nLimit,
                                  T &nHit, int &nInside )
    {
        T nA = ( oDirection.x * oDirection.x ) + ( oDirection.y * oDirection.y ) + ( oDirection.z * oDirection.z );
        T nB = ( ( (T)2.0 * oDirection.x ) * ( oOrigin.x - oCenter.x ) ) +
               ( ( (T)2.0 * oDirection.y ) * ( oOrigin.y - oCenter.y ) ) +
               ( ( (T)2.0 * oDirection.z ) * ( oOrigin.z - oCenter.z ) );
        T nC = ( oCenter.x * oCenter.x ) +
               ( oCenter.y * oCenter.y ) +
               ( oCenter.z * oCenter.z ) +
               ( oOrigin.x * oOrigin.x ) +
               ( oOrigin.y * oOrigin.y ) +
               ( oOrigin.z * oOrigin.z ) +
               ( (T)2.0 * ( ( -oCenter.x * oOrigin.x ) +
                            ( -oCenter.y * oOrigin.y ) +
                            ( -oCenter.z * oOrigin.z ) ) ) -
               ( nRadius * nRadius );
        T nBSquared = nB * nB;
        T n4AC = (T)4.0 * nA * nC;
        T n2A = (T)2.0 * nA;
        T nDet = nBSquared - n4AC;
        T nT;

        if ( nDet < (T)0.0 )
            return false;
        if ( nDet == (T)0.0 )
        {
            nT = -nB / n2A;
            if ( ( nT > (T)0.0 ) && ( nT < nLimit ) )
            {
                nHit = nT;
                nInside = -1;
                return true;
            }
        }

        T nSqrt = Sqrt( nBSquared - n4AC );
        T nT1 = ( -nB - nSqrt ) / n2A;
        T nT2 = ( -nB + nSqrt ) / n2A;

        if ( ( nT1 > (T)0.0 ) && ( nT1 < nT2 ) )
            nT = nT1;
        else if ( nT2 > (T)0.0 )
            nT = nT2;
        else if ( nT1 > (T)0.0 )
            nT = nT1;
        else
            return false;
        if ( ( nT > (T)0.0 ) && ( nT < nLimit ) )
        {
            nInside = ( ( ( nT1 > (T)0.0 ) && ( nT2 < (T)0.0 ) ) || ( ( nT2 > (T)0.0 ) && ( nT1 < (T)0.0 ) ) ) ? 1 : 0;
            nHit = nT;
            return true;
        }
        return false;
    }

        /// Where the ray meets the plane through oPoint with normal oNormal,
        /// nearer than nLimit and past 0 (CPlane::Intersect).
    template <class T>
    RAY_HD_INLINE bool PlaneHit( const TVec3<T> &oOrigin, const TVec3<T> &oDirection, const TVec3<T> &oPoint, const TVec3<T> &oNormal,
                                 T nLimit, T &nHit )
    {
        T nA = oNormal.x;
        T nB = oNormal.y;
        T nC = oNormal.z;
        T nD = -( ( oNormal.x * oPoint.x ) + ( oPoint.y * oNormal.y ) + ( oPoint.z * oNormal.z ) );
        T nNumer = -( ( nA * oOrigin.x ) + ( nB * oOrigin.y ) + ( nC * oOrigin.z ) + nD );
        T nDenom = ( nA * oDirection.x ) + ( nB * oDirection.y ) + ( nC * oDirection.z );

        if ( nDenom == (T)0.0 )
            return false;

        T nT = nNumer / nDenom;

        if ( ( nT > (T)0.0 ) && ( nT < nLimit ) )
        {
            nHit = nT;
            return true;
        }
        return false;
    }

        /// Where the ray meets the box about oCenter with unit axes aoAxes
        /// and half sizes anHalf, nearer than nLimit and past 0: where it
        /// goes in from outside, where it leaves from inside (CBox::Intersect).
    template <class T>
    RAY_HD_INLINE bool BoxHit( const TVec3<T> &oOrigin, const TVec3<T> &oDirection, const TVec3<T> &oCenter, const TVec3<T> aoAxes[ 3 ],
                               const T anHalf[ 3 ], T nLimit, T &nHit )
    {
        TVec3<T> oOffset = Sub( oOrigin, oCenter );
        T        nNear = -Huge( nLimit );
        T        nFar = Huge( nLimit );

        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            T nStart = Dot( oOffset, aoAxes[ nAxis ] );
            T nStep = Dot( oDirection, aoAxes[ nAxis ] );
            T nHalf = anHalf[ nAxis ];

            if ( nStep == (T)0.0 )
            {
                if ( nStart < -nHalf || nStart > nHalf )
                    return false;
                continue;
            }

            T nT1 = ( -nHalf - nStart ) / nStep;
            T nT2 = ( nHalf - nStart ) / nStep;

            if ( nT1 > nT2 )
            {
                T nSwap = nT1;

                nT1 = nT2;
                nT2 = nSwap;
            }
            if ( nT1 > nNear )
                nNear = nT1;
            if ( nT2 < nFar )
                nFar = nT2;
            if ( nNear > nFar )
                return false;
        }

        T nT = ( nNear > (T)0.0 ) ? nNear : nFar;

        if ( nT > (T)0.0 && nT < nLimit )
        {
            nHit = nT;
            return true;
        }
        return false;
    }

        /// The box's outward normal at a point on it: the axis the point is
        /// furthest along, in half sizes (CBox::NormalAt).
    template <class T>
    RAY_HD_INLINE TVec3<T> BoxNormal( const TVec3<T> &oPoint, const TVec3<T> &oCenter, const TVec3<T> aoAxes[ 3 ], const T anHalf[ 3 ] )
    {
        TVec3<T> oOffset = Sub( oPoint, oCenter );
        T        anLocal[ 3 ];
        int      nAxis = 0;

        for ( int nTry = 0; nTry < 3; nTry++ )
            anLocal[ nTry ] = Dot( oOffset, aoAxes[ nTry ] ) / anHalf[ nTry ];
        for ( int nTry = 1; nTry < 3; nTry++ )
        {
            if ( Abs( anLocal[ nTry ] ) > Abs( anLocal[ nAxis ] ) )
                nAxis = nTry;
        }
        return Scale( aoAxes[ nAxis ], ( anLocal[ nAxis ] < (T)0.0 ) ? (T)-1.0 : (T)1.0 );
    }

        /// A direction from oFrom toward a ball of nRadius about oCenter
        /// (CObjects::AimAtBall): evenly over the cone it fills, or every
        /// direction from inside it. nWeight is the solid angle the
        /// directions cover; nReach how far a ray need go.
    template <class T>
    RAY_HD_INLINE void AimAtBall( const TVec3<T> &oFrom, const TVec3<T> &oCenter, T nRadius, T nU, T nV, TVec3<T> &oDirection, T &nWeight,
                                  T &nReach )
    {
        TVec3<T> oTo = Sub( oCenter, oFrom );
        T        nDistance = Magnitude( oTo );

        nReach = ( ( nDistance + nRadius ) * (T)1.0001 ) + (T)1e-9;
        if ( nDistance <= nRadius * (T)1.000001 )
        {
            oDirection = Cone<T>( Vec3<T>( 0.0, 1.0, 0.0 ), (T)2.0, nU, nV );
            nWeight = (T)4.0 * Pi<T>();
            return;
        }

        T        nSin = nRadius / nDistance;
        T        nCos = Sqrt( (T)1.0 - ( nSin * nSin ) );
        T        nSpan = ( nSin * nSin ) / ( (T)1.0 + nCos );
        TVec3<T> oAxis = Scale( oTo, (T)1.0 / nDistance );

        oDirection = Cone<T>( oAxis, nSpan, nU, nV );
        nWeight = (T)2.0 * Pi<T>() * nSpan;
    }

        /// A piece of a round tube's middle line, oA to oB, as CSweep::AimAt
        /// weighs it seen from oFrom: about the angle it fills (its sine,
        /// while that is less than a right angle; the angle itself past one).
    template <class T>
    RAY_HD_INLINE T SweepShare( const TVec3<T> &oFrom, const TVec3<T> &oA, const TVec3<T> &oB )
    {
        T nAX = oA.x - oFrom.x;
        T nAY = oA.y - oFrom.y;
        T nAZ = oA.z - oFrom.z;
        T nALength = Sqrt( ( nAX * nAX ) + ( nAY * nAY ) + ( nAZ * nAZ ) );
        T nBX = oB.x - oFrom.x;
        T nBY = oB.y - oFrom.y;
        T nBZ = oB.z - oFrom.z;
        T nBLength = Sqrt( ( nBX * nBX ) + ( nBY * nBY ) + ( nBZ * nBZ ) );
        T nCX = ( nAY * nBZ ) - ( nAZ * nBY );
        T nCY = ( nAZ * nBX ) - ( nAX * nBZ );
        T nCZ = ( nAX * nBY ) - ( nAY * nBX );
        T nSin = Sqrt( ( nCX * nCX ) + ( nCY * nCY ) + ( nCZ * nCZ ) );
        T nCos = ( nAX * nBX ) + ( nAY * nBY ) + ( nAZ * nBZ );
        T nLengths = nALength * nBLength;

        if ( ! ( nLengths > (T)0.0 ) )
            return (T)0.0;
        return ( nCos > (T)0.0 ) ? nSin / nLengths : Atan2( nSin, nCos );
    }

#if ! defined( __CUDACC__ )
        /// SweepShare from the piece's ends seen from the eye (oA and oB) and
        /// their distances: the same number (CSweep::AimAt keeps them, 1.1.6).
    template <class T>
    RAY_HD_INLINE T SweepShareOf( const TVec3<T> &oA, T nALength, const TVec3<T> &oB, T nBLength )
    {
        T nCX = ( oA.y * oB.z ) - ( oA.z * oB.y );
        T nCY = ( oA.z * oB.x ) - ( oA.x * oB.z );
        T nCZ = ( oA.x * oB.y ) - ( oA.y * oB.x );
        T nSin = Sqrt( ( nCX * nCX ) + ( nCY * nCY ) + ( nCZ * nCZ ) );
        T nCos = ( oA.x * oB.x ) + ( oA.y * oB.y ) + ( oA.z * oB.z );
        T nLengths = nALength * nBLength;

        if ( ! ( nLengths > (T)0.0 ) )
            return (T)0.0;
        return ( nCos > (T)0.0 ) ? nSin / nLengths : Atan2( nSin, nCos );
    }
#endif

        /// The rest of SweepAim, once the piece nPiece is picked: nPick is
        /// what was left of the pick within its share, nShare, of nTotal.
    template <class T, class TSpine>
    RAY_HD_INLINE bool SweepAimPiece( const TSpine &oSpine, int nPiece, T nPick, T nShare, T nTotal, T nRadius, int nSegments,
                                      const TVec3<T> &oFrom, T nV, TVec3<T> &oDirection, T &nWeight, T &nReach )
    {
        T        nPart = nPick / nShare;
        TVec3<T> oStart = oSpine( nPiece );
        TVec3<T> oLine = Sub( oSpine( nPiece + 1 ), oStart );
        T        nLength = Magnitude( oLine );

        if ( nPart > (T)1.0 )
            nPart = (T)1.0;
        if ( ! ( nLength > (T)0.0 ) )
            return false;
        oLine = Scale( oLine, (T)1.0 / nLength );

        T        nFoot = Dot( Sub( oFrom, oStart ), oLine );
        TVec3<T> oFootAt = Add( oStart, Scale( oLine, nFoot ) );
        T        nNearest = Magnitude( Sub( oFrom, oFootAt ) );

        if ( ! ( nNearest > (T)1e-12 * ( (T)1.0 + nLength ) ) )
            return false;

            // Even by angle along the piece (equiangular).
        T nAngleA = Atan2( - nFoot, nNearest );
        T nAngleB = Atan2( nLength - nFoot, nNearest );
        T nAngle = nAngleB - nAngleA;
        T nAlong = nFoot + ( nNearest * Tan( nAngleA + ( nPart * nAngle ) ) );

        if ( nAlong < (T)0.0 )
            nAlong = (T)0.0;
        if ( nAlong > nLength )
            nAlong = nLength;

        TVec3<T> oMiddle = Add( oStart, Scale( oLine, nAlong ) );
        TVec3<T> oToMiddle = Sub( oMiddle, oFrom );
        T        nDistance = Magnitude( oToMiddle );

        if ( ! ( nDistance > nRadius ) )
            return false;

            // Across the tube, square to its line and to the line of sight,
            // within the faceted tube's inner radius so the ray meets it.
        TVec3<T> oSide = Cross( oLine, oToMiddle );
        T        nSide = Magnitude( oSide );
        T        nInner = nRadius * Cos( Pi<T>() / (T)nSegments ) * (T)0.98;
        TVec3<T> oAim = oMiddle;

        if ( nSide > (T)0.0 )
            oAim = Add( oMiddle, Scale( oSide, ( ( (T)2.0 * nV ) - (T)1.0 ) * nInner / nSide ) );
        oDirection = Normalized( Sub( oAim, oFrom ) );

        T nHalfWidth = nRadius / nDistance;

        if ( nHalfWidth > (T)1.0 )
            nHalfWidth = (T)1.0;
        nWeight = (T)2.0 * Asin( nHalfWidth ) * nAngle * nTotal / nShare;
        nReach = ( ( nDistance + nRadius ) * (T)1.0001 ) + (T)1e-9;
        return true;
    }

        /// A direction from oFrom toward a round tube of nRadius (nSegments
        /// faces round) along the nPoints points oSpine( i ) gives
        /// (CSweep::AimAt): a piece of its middle line by about the angle
        /// it fills, a place along it evenly by angle, and a point across
        /// it. nWeight is the solid angle the direction stands for.
    template <class T, class TSpine>
    RAY_HD bool SweepAim( const TSpine &oSpine, int nPoints, T nRadius, int nSegments, const TVec3<T> &oFrom, T nU, T nV,
                          TVec3<T> &oDirection, T &nWeight, T &nReach )
    {
        int nPieces = nPoints - 1;
        T   nTotal = (T)0.0;

        for ( int i = 0; i < nPieces; i++ )
            nTotal = nTotal + SweepShare<T>( oFrom, oSpine( i ), oSpine( i + 1 ) );
        if ( ! ( nTotal > (T)0.0 ) )
            return false;

            // The piece, then the place along it, from nU.
        T   nPick = nU * nTotal;
        int nPiece = 0;
        T   nShare = SweepShare<T>( oFrom, oSpine( 0 ), oSpine( 1 ) );

        while ( nPiece + 1 < nPieces && nPick >= nShare )
        {
            nPick = nPick - nShare;
            nPiece++;
            nShare = SweepShare<T>( oFrom, oSpine( nPiece ), oSpine( nPiece + 1 ) );
        }
        if ( ! ( nShare > (T)0.0 ) )
            return false;
        return SweepAimPiece<T>( oSpine, nPiece, nPick, nShare, nTotal, nRadius, nSegments, oFrom, nV, oDirection, nWeight, nReach );
    }

        /// The chance per solid angle that AimAtBall picks the direction
        /// oAlong (CMesh::AimWeight's cone): 0 outside the cone.
    template <class T>
    RAY_HD_INLINE T BallDensity( const TVec3<T> &oFrom, const TVec3<T> &oCenter, T nRadius, const TVec3<T> &oAlong )
    {
        TVec3<T> oToCenter = Sub( oCenter, oFrom );
        T        nCenter = Magnitude( oToCenter );

        if ( nCenter <= nRadius * (T)1.000001 )
            return (T)1.0 / ( (T)4.0 * Pi<T>() );

        T        nSin = nRadius / nCenter;
        T        nCos = Sqrt( (T)1.0 - ( nSin * nSin ) );
        T        nSpan = ( nSin * nSin ) / ( (T)1.0 + nCos );

        if ( Dot( oAlong, oToCenter ) >= nCos * nCenter * ( (T)1.0 - (T)1e-9 ) )
            return (T)1.0 / ( (T)2.0 * Pi<T>() * nSpan );
        return (T)0.0;
    }
        /// A sphere's surface coordinates at a point (CSphere::SurfaceCoords):
        /// longitude and latitude, 0 to 1.
    template <class T>
    RAY_HD_INLINE void SphereCoords( const TVec3<T> &oPoint, const TVec3<T> &oCenter, T &nU, T &nV )
    {
        TVec3<T> oFromCenter = Normalized( Sub( oPoint, oCenter ) );
        T        nY = oFromCenter.y;

        if ( nY > (T)1.0 )
            nY = (T)1.0;
        else if ( nY < (T)-1.0 )
            nY = (T)-1.0;
        nU = (T)0.5 + ( Atan2( oFromCenter.z, oFromCenter.x ) / ( (T)2.0 * Pi<T>() ) );
        nV = (T)0.5 + ( Asin( nY ) / Pi<T>() );
    }

        /// A plane's surface coordinates (CPlane::SurfaceCoords): distances
        /// along u = normal x reference and v = u x normal, the reference +y
        /// (or +z for a plane facing up or down).
    template <class T>
    RAY_HD_INLINE void PlaneCoords( const TVec3<T> &oPoint, const TVec3<T> &oPosition, TVec3<T> oNormal, T &nU, T &nV )
    {
        Normalize( oNormal );

        TVec3<T> oReference = ( Abs( oNormal.y ) < (T)0.999 ) ? Vec3<T>( 0.0, 1.0, 0.0 ) : Vec3<T>( 0.0, 0.0, 1.0 );
        TVec3<T> oAxisU = Cross( oNormal, oReference );

        Normalize( oAxisU );

        TVec3<T> oAxisV = Cross( oAxisU, oNormal );
        TVec3<T> oOffset = Sub( oPoint, oPosition );

        nU = Dot( oOffset, oAxisU );
        nV = Dot( oOffset, oAxisV );
    }

        /// A box's surface coordinates (CBox::SurfaceCoords): across and up
        /// on the face the point is on, as seen from outside it, 0 to 1.
    template <class T>
    RAY_HD_INLINE void BoxCoords( const TVec3<T> &oPoint, const TVec3<T> &oCenter, const TVec3<T> aoAxes[ 3 ], const T anHalf[ 3 ], T &nU, T &nV )
    {
        TVec3<T> oOffset = Sub( oPoint, oCenter );
        T        anLocal[ 3 ];
        int      nAxis = 0;
        T        nAcross;
        T        nUp;

        for ( int nTry = 0; nTry < 3; nTry++ )
            anLocal[ nTry ] = Dot( oOffset, aoAxes[ nTry ] ) / anHalf[ nTry ];
        for ( int nTry = 1; nTry < 3; nTry++ )
        {
            if ( Abs( anLocal[ nTry ] ) > Abs( anLocal[ nAxis ] ) )
                nAxis = nTry;
        }

        int nSign = ( anLocal[ nAxis ] < (T)0.0 ) ? -1 : 1;

        if ( nAxis == 0 )
        {
            nAcross = anLocal[ 2 ] * nSign;
            nUp = anLocal[ 1 ];
        }
        else if ( nAxis == 1 )
        {
            nAcross = anLocal[ 0 ];
            nUp = anLocal[ 2 ] * nSign;
        }
        else
        {
            nAcross = -anLocal[ 0 ] * nSign;
            nUp = anLocal[ 1 ];
        }
        nU = (T)0.5 + ( nAcross / (T)2.0 );
        nV = (T)0.5 + ( nUp / (T)2.0 );
    }
        /// A cone (or cylinder) standing on oBase along the unit oAxis, its
        /// radius nBaseRadius there falling by nSlope a unit up to nHeight,
        /// with oAcross1 and oAcross2 square to the axis: where a ray meets
        /// its side (or, capped, its end discs) past nMinimum and nearer
        /// than nLimit (CCone::Hit).
    template <class T>
    RAY_HD_INLINE bool ConeHit( const TVec3<T> &oOrigin, const TVec3<T> &oDirection, const TVec3<T> &oBase, const TVec3<T> &oAxis,
                                const TVec3<T> &oAcross1, const TVec3<T> &oAcross2, T nHeight, T nBaseRadius, T nTopRadius, T nSlope,
                                bool bCapped, T nMinimum, T nLimit, T &nT )
    {
        TVec3<T> oOffset = Sub( oOrigin, oBase );
        T        nOA = Dot( oOffset, oAxis );
        T        nO1 = Dot( oOffset, oAcross1 );
        T        nO2 = Dot( oOffset, oAcross2 );
        T        nBest = nLimit;
        bool     bFound = false;
        T        nDA = Dot( oDirection, oAxis );
        T        nD1 = Dot( oDirection, oAcross1 );
        T        nD2 = Dot( oDirection, oAcross2 );
        T        nC0 = nBaseRadius - ( nSlope * nOA );
        T        nA = ( nD1 * nD1 ) + ( nD2 * nD2 ) - ( nSlope * nSlope * nDA * nDA );
        T        nB = (T)2.0 * ( ( nO1 * nD1 ) + ( nO2 * nD2 ) + ( nC0 * nSlope * nDA ) );
        T        nC = ( nO1 * nO1 ) + ( nO2 * nO2 ) - ( nC0 * nC0 );
        T        anRoots[ 2 ];
        int      nRoots = 0;

        if ( Abs( nA ) > (T)1e-12 )
        {
            T nDet = ( nB * nB ) - ( (T)4.0 * nA * nC );

            if ( nDet >= (T)0.0 )
            {
                T nSqrt = Sqrt( nDet );

                anRoots[ nRoots++ ] = ( -nB - nSqrt ) / ( (T)2.0 * nA );
                anRoots[ nRoots++ ] = ( -nB + nSqrt ) / ( (T)2.0 * nA );
            }
        }
        else if ( Abs( nB ) > (T)1e-12 )
            anRoots[ nRoots++ ] = -nC / nB;
        for ( int nRoot = 0; nRoot < nRoots; nRoot++ )
        {
            T nRootT = anRoots[ nRoot ];
            T nY = nOA + ( nRootT * nDA );

            if ( nRootT > nMinimum && nRootT < nBest && nY >= (T)0.0 && nY <= nHeight )
            {
                nBest = nRootT;
                bFound = true;
            }
        }
        if ( bCapped && nDA != (T)0.0 )
        {
            for ( int nEnd = 0; nEnd < 2; nEnd++ )
            {
                T nRadius = ( nEnd == 0 ) ? nBaseRadius : nTopRadius;
                T nPlane = ( nEnd == 0 ) ? (T)0.0 : nHeight;

                if ( nRadius <= (T)0.0 )
                    continue;

                T nCapT = ( nPlane - nOA ) / nDA;
                T nX = nO1 + ( nCapT * nD1 );
                T nZ = nO2 + ( nCapT * nD2 );

                if ( nCapT > nMinimum && nCapT < nBest && ( ( nX * nX ) + ( nZ * nZ ) ) <= nRadius * nRadius )
                {
                    nBest = nCapT;
                    bFound = true;
                }
            }
        }
        if ( bFound )
            nT = nBest;
        return bFound;
    }

        /// Which part of a cone a point is nearest (CCone::PartAt): 0 its
        /// side, 1 its base cap, 2 its top cap; nY, nX, nZ its place along
        /// the axis and across.
    template <class T>
    RAY_HD_INLINE int ConePart( const TVec3<T> &oPoint, const TVec3<T> &oBase, const TVec3<T> &oAxis, const TVec3<T> &oAcross1,
                                const TVec3<T> &oAcross2, T nHeight, T nBaseRadius, T nTopRadius, T nSlope, bool bCapped, T &nY, T &nX, T &nZ )
    {
        TVec3<T> oOffset = Sub( oPoint, oBase );

        nY = Dot( oOffset, oAxis );
        nX = Dot( oOffset, oAcross1 );
        nZ = Dot( oOffset, oAcross2 );
        if ( ! bCapped )
            return 0;

        T nSide = Abs( Sqrt( ( nX * nX ) + ( nZ * nZ ) ) - ( nBaseRadius - ( nSlope * nY ) ) ) / Sqrt( (T)1.0 + ( nSlope * nSlope ) );
        T nBaseGap = ( nBaseRadius > (T)0.0 ) ? Abs( nY ) : Huge( nY );
        T nTopGap = ( nTopRadius > (T)0.0 ) ? Abs( nY - nHeight ) : Huge( nY );

        if ( nBaseGap < nSide && nBaseGap <= nTopGap )
            return 1;
        if ( nTopGap < nSide )
            return 2;
        return 0;
    }

        /// A cone's outward normal at a point on it (CCone::NormalAt).
    template <class T>
    RAY_HD_INLINE TVec3<T> ConeNormal( const TVec3<T> &oPoint, const TVec3<T> &oBase, const TVec3<T> &oAxis, const TVec3<T> &oAcross1,
                                       const TVec3<T> &oAcross2, T nHeight, T nBaseRadius, T nTopRadius, T nSlope, bool bCapped )
    {
        T   nY;
        T   nX;
        T   nZ;
        int nPart = ConePart<T>( oPoint, oBase, oAxis, oAcross1, oAcross2, nHeight, nBaseRadius, nTopRadius, nSlope, bCapped, nY, nX, nZ );

        if ( nPart == 1 )
            return Scale( oAxis, (T)-1.0 );
        if ( nPart == 2 )
            return oAxis;

        T nRadial = Sqrt( ( nX * nX ) + ( nZ * nZ ) );

        if ( nRadial < (T)1e-12 )
            return oAxis;

        TVec3<T> oOut1 = Scale( oAcross1, nX / nRadial );
        TVec3<T> oOut2 = Scale( oAcross2, nZ / nRadial );
        TVec3<T> oTip = Scale( oAxis, nSlope );
        TVec3<T> oNormal = Add( oOut1, oOut2 );

        oNormal = Add( oNormal, oTip );
        Normalize( oNormal );
        return oNormal;
    }

        /// A cone's surface coordinates (CCone::SurfaceCoords): around and
        /// up its side, or across its caps as seen from outside.
    template <class T>
    RAY_HD_INLINE void ConeCoords( const TVec3<T> &oPoint, const TVec3<T> &oBase, const TVec3<T> &oAxis, const TVec3<T> &oAcross1,
                                   const TVec3<T> &oAcross2, T nHeight, T nBaseRadius, T nTopRadius, T nSlope, bool bCapped, T &nU, T &nV )
    {
        T   nY;
        T   nX;
        T   nZ;
        int nPart = ConePart<T>( oPoint, oBase, oAxis, oAcross1, oAcross2, nHeight, nBaseRadius, nTopRadius, nSlope, bCapped, nY, nX, nZ );

        if ( nPart == 0 )
        {
            nU = (T)0.5 + ( Atan2( nZ, nX ) / ( (T)2.0 * Pi<T>() ) );
            nV = nY / nHeight;
        }
        else
        {
            T nRadius = ( nPart == 1 ) ? nBaseRadius : nTopRadius;

            nU = (T)0.5 + ( nX / ( (T)2.0 * nRadius ) );
            nV = ( nPart == 1 ) ? (T)0.5 - ( nZ / ( (T)2.0 * nRadius ) ) : (T)0.5 + ( nZ / ( (T)2.0 * nRadius ) );
        }
    }
}

#endif // RAY_SHARED_SHAPES_H
