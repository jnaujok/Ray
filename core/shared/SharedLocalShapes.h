/*************************************************************************
*   SharedLocalShapes                                                    *
*                                                                        *
*   Shapes worked out in a frame of their own (CLocalShape: standing on  *
*   +y about their center, turned by their axes) as shared code          *
*   (2026-alpha-0.38.4): the frame's turns, and the disc (and annulus),  *
*   paraboloid, hyperboloid and torus's hits, normals and surface coordinates.  *
*   Each shape's numbers go in an array of eight (its kind's own         *
*   layout, below). Each function is the CPU's own arithmetic, in its    *
*   order.                                                               *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef RAY_SHARED_LOCAL_SHAPES_H
#define RAY_SHARED_LOCAL_SHAPES_H

#include "RayShared.h"
#include "SharedPolynomial.h"

namespace RayShared
{
    enum ELocalShape
    {
        LOCAL_DISC = 0,         // radius, inner radius
        LOCAL_PARABOLOID = 1,   // radius, height, capped, k (radius^2 / height)
        LOCAL_HYPERBOLOID = 2,  // radius, top radius, height, capped, k
        LOCAL_TORUS = 3         // major radius, minor radius (2026-alpha-0.38.4.12)
    };

    RAY_HD_INLINE double LocalTiny( double ) { return 1e-300; }
    RAY_HD_INLINE float  LocalTiny( float ) { return 1e-30f; }

        /// The nearest t in (nLow, nHigh) where a unit ray from o along d
        /// meets a ring of radius nMajor about y, its tube nMinor thick
        /// (CTorus::LocalHit): the roots of a quartic, always in double,
        /// found by oRoots( anCoeffs, nDegree, nLow, nHigh, anRoots ) (the
        /// CPU's faster CLocalShape::PolynomialRoots, or the plain search
        /// it speeds up, which finds the same roots).
    struct SPlainRoots
    {
        RAY_HD int operator()( const double *anCoeffs, int nDegree, double nLow, double nHigh, double *anRoots ) const
        {
            return TPolynomialRoots<4>::Find( anCoeffs, nDegree, nLow, nHigh, anRoots );
        }
    };

    template <class TRoots>
    RAY_HD_INLINE bool TorusHit( const TRoots &oRoots, double nMajor, double nMinor, const double o0[ 3 ], const double d[ 3 ], double nLow, double nHigh, double &nT )
    {
            // Where the ray is inside the bounding sphere.
        double nOuter = AddD( nMajor, nMinor );
        double b = AddD( AddD( MulD( o0[ 0 ], d[ 0 ] ), MulD( o0[ 1 ], d[ 1 ] ) ), MulD( o0[ 2 ], d[ 2 ] ) );
        double c = AddD( AddD( MulD( o0[ 0 ], o0[ 0 ] ), MulD( o0[ 1 ], o0[ 1 ] ) ), MulD( o0[ 2 ], o0[ 2 ] ) ) - MulD( nOuter, nOuter );
        double nDet = MulD( b, b ) - c;

        if ( nDet < 0.0 )
            return false;

        double nRoot = Sqrt( nDet );
        double nEnter = -b - nRoot;
        double nLeave = -b + nRoot;

        if ( nLeave <= nLow || nEnter >= nHigh )
            return false;

            // The quartic in s, measured from where the ray enters the sphere
            // (or from where it starts, inside it), so its numbers stay small.
        double nStart = ( nEnter > 0.0 ) ? nEnter : 0.0;
        double o[ 3 ] = { AddD( o0[ 0 ], MulD( nStart, d[ 0 ] ) ), AddD( o0[ 1 ], MulD( nStart, d[ 1 ] ) ), AddD( o0[ 2 ], MulD( nStart, d[ 2 ] ) ) };
        double R2 = MulD( nMajor, nMajor );
        double nB = AddD( AddD( MulD( o[ 0 ], d[ 0 ] ), MulD( o[ 1 ], d[ 1 ] ) ), MulD( o[ 2 ], d[ 2 ] ) );
        double nK = AddD( AddD( AddD( MulD( o[ 0 ], o[ 0 ] ), MulD( o[ 1 ], o[ 1 ] ) ), MulD( o[ 2 ], o[ 2 ] ) ), R2 ) - MulD( nMinor, nMinor );
        double nAcross = AddD( MulD( d[ 0 ], d[ 0 ] ), MulD( d[ 2 ], d[ 2 ] ) );
        double nOD = AddD( MulD( o[ 0 ], d[ 0 ] ), MulD( o[ 2 ], d[ 2 ] ) );
        double nOO = AddD( MulD( o[ 0 ], o[ 0 ] ), MulD( o[ 2 ], o[ 2 ] ) );
        double anCoeffs[ 5 ];

            // ( |P|^2 + R^2 - r^2 )^2 = 4 R^2 ( Px^2 + Pz^2 ), P = o + s d.
        anCoeffs[ 4 ] = 1.0;
        anCoeffs[ 3 ] = MulD( 4.0, nB );
        anCoeffs[ 2 ] = AddD( MulD( MulD( 4.0, nB ), nB ), MulD( 2.0, nK ) ) - MulD( MulD( 4.0, R2 ), nAcross );
        anCoeffs[ 1 ] = MulD( MulD( 4.0, nB ), nK ) - MulD( MulD( 8.0, R2 ), nOD );
        anCoeffs[ 0 ] = MulD( nK, nK ) - MulD( MulD( 4.0, R2 ), nOO );

        double nFrom = ( nLow - nStart > 0.0 ) ? nLow - nStart : 0.0;
        double nTo = ( ( nHigh < nLeave ) ? nHigh : nLeave ) - nStart;
        double anRoots[ 4 ];
        int    nRoots = oRoots( anCoeffs, 4, nFrom, nTo, anRoots );

        for ( int n = 0; n < nRoots; n++ )
        {
            double t = AddD( anRoots[ n ], nStart );

            if ( t > nLow && t < nHigh )
            {
                nT = t;
                return true;
            }
        }
        return false;
    }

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
        if ( nKind == LOCAL_TORUS )
        {
            double anOrigin[ 3 ] = { (double)o[ 0 ], (double)o[ 1 ], (double)o[ 2 ] };
            double anWay[ 3 ] = { (double)d[ 0 ], (double)d[ 1 ], (double)d[ 2 ] };
            double nAt;

            SPlainRoots oRoots;

            if ( ! TorusHit( oRoots, (double)anShape[ 0 ], (double)anShape[ 1 ], anOrigin, anWay, (double)nLow, (double)nHigh, nAt ) )
                return false;
            nT = (T)nAt;
            return true;
        }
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
        if ( nKind == LOCAL_TORUS )
        {
            T nRadial = Sqrt( ( anPoint[ 0 ] * anPoint[ 0 ] ) + ( anPoint[ 2 ] * anPoint[ 2 ] ) );

                // Away from the nearest point on the circle at the tube's heart.
            if ( nRadial < LocalTiny( nRadial ) )
            {
                anNormal[ 0 ] = (T)0.0;
                anNormal[ 1 ] = ( anPoint[ 1 ] >= (T)0.0 ) ? (T)1.0 : (T)-1.0;
                anNormal[ 2 ] = (T)0.0;
                return;
            }
            anNormal[ 0 ] = anPoint[ 0 ] - ( anShape[ 0 ] * anPoint[ 0 ] / nRadial );
            anNormal[ 1 ] = anPoint[ 1 ];
            anNormal[ 2 ] = anPoint[ 2 ] - ( anShape[ 0 ] * anPoint[ 2 ] / nRadial );
            return;
        }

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
        if ( nKind == LOCAL_TORUS )
        {
            T nRadial = Sqrt( ( anPoint[ 0 ] * anPoint[ 0 ] ) + ( anPoint[ 2 ] * anPoint[ 2 ] ) );
            T nTube = Atan2( anPoint[ 1 ], nRadial - anShape[ 0 ] );

            nU = (T)0.5 + ( Atan2( anPoint[ 2 ], anPoint[ 0 ] ) / ( (T)2.0 * Pi<T>() ) );
            nV = ( nTube >= (T)0.0 ) ? nTube / ( (T)2.0 * Pi<T>() ) : (T)1.0 + ( nTube / ( (T)2.0 * Pi<T>() ) );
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
