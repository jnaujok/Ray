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
}

#endif // RAY_SHARED_SHAPES_H
