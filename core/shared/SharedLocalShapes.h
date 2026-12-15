/*************************************************************************
*   SharedLocalShapes                                                    *
*                                                                        *
*   Shapes worked out in a frame of their own (CLocalShape: standing on  *
*   +y about their center, turned by their axes) as shared code          *
*   (2026-alpha-0.38.4): the frame's turns, and the disc (and annulus),  *
*   paraboloid and hyperboloid's hits, normals and surface coordinates.  *
*   Each shape's numbers go in an array of eight (its kind's own         *
*   layout, below). Each function is the CPU's own arithmetic, in its    *
*   order.                                                               *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef RAY_SHARED_LOCAL_SHAPES_H
#define RAY_SHARED_LOCAL_SHAPES_H

#include "RayShared.h"

namespace RayShared
{
    enum ELocalShape
    {
        LOCAL_DISC = 0,         // radius, inner radius
        LOCAL_PARABOLOID = 1,   // radius, height, capped, k (radius^2 / height)
        LOCAL_HYPERBOLOID = 2   // radius, top radius, height, capped, k
    };

        /// A point in a shape's frame: its offset from oCenter along each of
        /// the frame's axes (anAxes, three a row) (CLocalShape::ToLocal).
    template <class T>
    RAY_HD_INLINE void ToLocal( const TVec3<T> &oPoint, const TVec3<T> &oCenter, const T anAxes[ 9 ], T anLocal[ 3 ] )
    {
        T anOffset[ 3 ] = { oPoint.x - oCenter.x, oPoint.y - oCenter.y, oPoint.z - oCenter.z };

        for ( int nAxis = 0; nAxis < 3; nAxis++ )
            anLocal[ nAxis ] = ( anOffset[ 0 ] * anAxes[ nAxis * 3 ] ) + ( anOffset[ 1 ] * anAxes[ nAxis * 3 + 1 ] ) +
                               ( anOffset[ 2 ] * anAxes[ nAxis * 3 + 2 ] );
    }

        /// A direction in a shape's frame (CLocalShape::DirectionToLocal).
    template <class T>
    RAY_HD_INLINE void DirectionToLocal( const TVec3<T> &oDirection, const T anAxes[ 9 ], T anLocal[ 3 ] )
    {
        T anIn[ 3 ] = { oDirection.x, oDirection.y, oDirection.z };

        for ( int nAxis = 0; nAxis < 3; nAxis++ )
            anLocal[ nAxis ] = ( anIn[ 0 ] * anAxes[ nAxis * 3 ] ) + ( anIn[ 1 ] * anAxes[ nAxis * 3 + 1 ] ) + ( anIn[ 2 ] * anAxes[ nAxis * 3 + 2 ] );
    }

        /// A direction from a shape's frame to the scene
        /// (CLocalShape::FromLocalDirection).
    template <class T>
    RAY_HD_INLINE TVec3<T> FromLocalDirection( const T anAxes[ 9 ], const T anLocal[ 3 ] )
    {
        T anOut[ 3 ];

        for ( int i = 0; i < 3; i++ )
            anOut[ i ] = ( anAxes[ i ] * anLocal[ 0 ] ) + ( anAxes[ 3 + i ] * anLocal[ 1 ] ) + ( anAxes[ 6 + i ] * anLocal[ 2 ] );
        return Vec3<T>( anOut[ 0 ], anOut[ 1 ], anOut[ 2 ] );
    }

        /// A quadric's roots, in the form that keeps precision when b dwarfs
        /// a c: two, one, or none.
    template <class T>
    RAY_HD_INLINE int QuadricRoots( T a, T b, T c, T anRoots[ 2 ] )
    {
        int nRoots = 0;

        if ( Abs( a ) > (T)1e-14 )
        {
            T nDet = ( b * b ) - ( (T)4.0 * a * c );

            if ( nDet >= (T)0.0 )
            {
                T q = (T)-0.5 * ( b + ( ( b >= (T)0.0 ) ? Sqrt( nDet ) : -Sqrt( nDet ) ) );

                anRoots[ nRoots++ ] = q / a;
                if ( q != (T)0.0 )
                    anRoots[ nRoots++ ] = c / q;
            }
        }
        else if ( b != (T)0.0 )
            anRoots[ nRoots++ ] = -c / b;
        return nRoots;
    }

        /// The nearest t in (nLow, nHigh) where a unit ray in the shape's
        /// frame meets it (each CLocalShape's LocalHit).
    template <class T>
    RAY_HD_INLINE bool LocalHit( int nKind, const T *anShape, const T o[ 3 ], const T d[ 3 ], T nLow, T nHigh, T &nT )
    {
        if ( nKind == LOCAL_DISC )
        {
            T nRadius = anShape[ 0 ];
            T nInner = anShape[ 1 ];

            if ( d[ 1 ] == (T)0.0 )
                return false;

            T t = -o[ 1 ] / d[ 1 ];
            T x = o[ 0 ] + ( t * d[ 0 ] );
            T z = o[ 2 ] + ( t * d[ 2 ] );
            T r2 = ( x * x ) + ( z * z );

            if ( t <= nLow || t >= nHigh || r2 > nRadius * nRadius || r2 < nInner * nInner )
                return false;
            nT = t;
            return true;
        }

        T    anRoots[ 2 ];
        int  nRoots;
        T    nBest = nHigh;
        bool bFound = false;

        if ( nKind == LOCAL_PARABOLOID )
        {
            T    nRadius = anShape[ 0 ];
            T    nHeight = anShape[ 1 ];
            bool bCapped = anShape[ 2 ] != (T)0.0;
            T    nK = anShape[ 3 ];
            T    a = ( d[ 0 ] * d[ 0 ] ) + ( d[ 2 ] * d[ 2 ] );
            T    b = (T)2.0 * ( ( o[ 0 ] * d[ 0 ] ) + ( o[ 2 ] * d[ 2 ] ) ) - ( nK * d[ 1 ] );
            T    c = ( o[ 0 ] * o[ 0 ] ) + ( o[ 2 ] * o[ 2 ] ) - ( nK * o[ 1 ] );

            nRoots = QuadricRoots<T>( a, b, c, anRoots );
            for ( int n = 0; n < nRoots; n++ )
            {
                T t = anRoots[ n ];
                T y = o[ 1 ] + ( t * d[ 1 ] );

                if ( t > nLow && t < nBest && y >= (T)0.0 && y <= nHeight )
                {
                    nBest = t;
                    bFound = true;
                }
            }
            if ( bCapped && d[ 1 ] != (T)0.0 )
            {
                T t = ( nHeight - o[ 1 ] ) / d[ 1 ];
                T x = o[ 0 ] + ( t * d[ 0 ] ), z = o[ 2 ] + ( t * d[ 2 ] );

                if ( t > nLow && t < nBest && ( ( x * x ) + ( z * z ) ) <= nRadius * nRadius )
                {
                    nBest = t;
                    bFound = true;
                }
            }
        }
        else
        {
            T    nRadius = anShape[ 0 ];
            T    nTopRadius = anShape[ 1 ];
            T    nHeight = anShape[ 2 ];
            bool bCapped = anShape[ 3 ] != (T)0.0;
            T    nK = anShape[ 4 ];
            T    nHalf = nHeight / (T)2.0;
            T    a = ( d[ 0 ] * d[ 0 ] ) + ( d[ 2 ] * d[ 2 ] ) - ( nK * d[ 1 ] * d[ 1 ] );
            T    b = (T)2.0 * ( ( o[ 0 ] * d[ 0 ] ) + ( o[ 2 ] * d[ 2 ] ) - ( nK * o[ 1 ] * d[ 1 ] ) );
            T    c = ( o[ 0 ] * o[ 0 ] ) + ( o[ 2 ] * o[ 2 ] ) - ( nK * o[ 1 ] * o[ 1 ] ) - ( nRadius * nRadius );

            nRoots = QuadricRoots<T>( a, b, c, anRoots );
            for ( int n = 0; n < nRoots; n++ )
            {
                T t = anRoots[ n ];
                T y = o[ 1 ] + ( t * d[ 1 ] );

                if ( t > nLow && t < nBest && y >= -nHalf && y <= nHalf )
                {
                    nBest = t;
                    bFound = true;
                }
            }
            if ( bCapped && d[ 1 ] != (T)0.0 )
            {
                for ( int nEnd = -1; nEnd <= 1; nEnd += 2 )
                {
                    T t = ( ( nEnd * nHalf ) - o[ 1 ] ) / d[ 1 ];
                    T x = o[ 0 ] + ( t * d[ 0 ] ), z = o[ 2 ] + ( t * d[ 2 ] );

                    if ( t > nLow && t < nBest && ( ( x * x ) + ( z * z ) ) <= nTopRadius * nTopRadius )
                    {
                        nBest = t;
                        bFound = true;
                    }
                }
            }
        }
        if ( bFound )
            nT = nBest;
        return bFound;
    }

        /// Which cap of a capped paraboloid or hyperboloid a point is on: 1
        /// the top, -1 a hyperboloid's bottom, 0 neither.
    template <class T>
    RAY_HD_INLINE int LocalCap( int nKind, const T *anShape, const T anPoint[ 3 ] )
    {
        if ( nKind == LOCAL_PARABOLOID )
            return ( anShape[ 2 ] != (T)0.0 && Abs( anPoint[ 1 ] - anShape[ 1 ] ) <= (T)1e-7 * ( anShape[ 1 ] + anShape[ 0 ] ) ) ? 1 : 0;
        if ( nKind == LOCAL_HYPERBOLOID )
        {
            if ( anShape[ 3 ] == (T)0.0 )
                return 0;

            T nNear = (T)1e-7 * ( anShape[ 2 ] + anShape[ 1 ] );

            if ( Abs( anPoint[ 1 ] - ( anShape[ 2 ] / (T)2.0 ) ) <= nNear )
                return 1;
            if ( Abs( anPoint[ 1 ] + ( anShape[ 2 ] / (T)2.0 ) ) <= nNear )
                return -1;
        }
        return 0;
    }

        /// The shape's normal at a point of it, in its frame, not unit length
        /// (each CLocalShape's LocalNormal).
    template <class T>
    RAY_HD_INLINE void LocalNormal( int nKind, const T *anShape, const T anPoint[ 3 ], T anNormal[ 3 ] )
    {
        int nCap = LocalCap<T>( nKind, anShape, anPoint );

        if ( nKind == LOCAL_DISC || nCap != 0 )
        {
            anNormal[ 0 ] = (T)0.0;
            anNormal[ 1 ] = ( nKind == LOCAL_DISC ) ? (T)1.0 : (T)nCap;
            anNormal[ 2 ] = (T)0.0;
            return;
        }
        if ( nKind == LOCAL_PARABOLOID )
        {
            anNormal[ 0 ] = (T)2.0 * anPoint[ 0 ];
            anNormal[ 1 ] = -anShape[ 3 ];
            anNormal[ 2 ] = (T)2.0 * anPoint[ 2 ];
            return;
        }
        anNormal[ 0 ] = anPoint[ 0 ];
        anNormal[ 1 ] = -anShape[ 4 ] * anPoint[ 1 ];
        anNormal[ 2 ] = anPoint[ 2 ];
    }

        /// The shape's surface coordinates at a point of it, in its frame
        /// (each CLocalShape's LocalCoords).
    template <class T>
    RAY_HD_INLINE void LocalCoords( int nKind, const T *anShape, const T anPoint[ 3 ], T &nU, T &nV )
    {
        if ( nKind == LOCAL_DISC )
        {
            T nRadial = Sqrt( ( anPoint[ 0 ] * anPoint[ 0 ] ) + ( anPoint[ 2 ] * anPoint[ 2 ] ) );

            nU = (T)0.5 + ( Atan2( anPoint[ 2 ], anPoint[ 0 ] ) / ( (T)2.0 * Pi<T>() ) );
            nV = ( nRadial - anShape[ 1 ] ) / ( anShape[ 0 ] - anShape[ 1 ] );
            return;
        }

        int nCap = LocalCap<T>( nKind, anShape, anPoint );

        if ( nKind == LOCAL_PARABOLOID )
        {
            if ( nCap != 0 )
            {
                nU = (T)0.5 + ( anPoint[ 0 ] / ( (T)2.0 * anShape[ 0 ] ) );
                nV = (T)0.5 + ( anPoint[ 2 ] / ( (T)2.0 * anShape[ 0 ] ) );
                return;
            }
            nU = (T)0.5 + ( Atan2( anPoint[ 2 ], anPoint[ 0 ] ) / ( (T)2.0 * Pi<T>() ) );
            nV = anPoint[ 1 ] / anShape[ 1 ];
            return;
        }
        if ( nCap != 0 )
        {
            nU = (T)0.5 + ( anPoint[ 0 ] / ( (T)2.0 * anShape[ 1 ] ) );
            nV = (T)0.5 + ( nCap * anPoint[ 2 ] / ( (T)2.0 * anShape[ 1 ] ) );
            return;
        }
        nU = (T)0.5 + ( Atan2( anPoint[ 2 ], anPoint[ 0 ] ) / ( (T)2.0 * Pi<T>() ) );
        nV = ( anPoint[ 1 ] / anShape[ 2 ] ) + (T)0.5;
    }
}

#endif // RAY_SHARED_LOCAL_SHAPES_H
