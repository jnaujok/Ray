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
#include "SharedFields.h"

namespace RayShared
{
    enum ELocalShape
    {
        LOCAL_DISC = 0,         // radius, inner radius
        LOCAL_PARABOLOID = 1,   // radius, height, capped, k (radius^2 / height)
        LOCAL_HYPERBOLOID = 2,  // radius, top radius, height, capped, k
        LOCAL_TORUS = 3,        // major radius, minor radius (2026-alpha-0.38.4.12)
        LOCAL_ROUNDED_BOX = 4,  // the inner box's half sizes (3), radius, half sizes (3) (2026-alpha-0.38.4.14)
        LOCAL_SUPERQUADRIC = 5, // radii (3), e1, e2 (2026-alpha-0.38.4.14)
        LOCAL_LATHE = 6,        // its record's place in the backend's lathes (2026-alpha-0.38.4.15); the backend traces it (SharedLathe.h)
        LOCAL_FRACTAL = 7,      // scale, kind, iterations, power, bailout, epsilon, maximum steps, step factor (2026-alpha-0.38.4.16, SharedFields.h)
        LOCAL_BLOB = 8,         // its record's place in the backend's blobs (2026-alpha-0.38.4.16); the backend traces it (SharedFields.h)
        LOCAL_IMPLICIT = 9,     // its record's place in the backend's implicit surfaces (2026-alpha-0.38.4.17); the backend traces it (SharedFields.h)
        LOCAL_BEZIER = 10,      // its record's place in the backend's patch surfaces (2026-alpha-0.38.4.18); the backend traces it (SharedBezier.h)
        LOCAL_CURVES = 11       // its record's place in the backend's curves (1.8.1); the backend's own curve test finds its hits (SharedCurves.h)
    };

    RAY_HD_INLINE double LocalTiny( double ) { return 1e-300; }
    RAY_HD_INLINE float  LocalTiny( float ) { return 1e-30f; }
    RAY_HD_INLINE double LocalHuge( double ) { return 1e300; }
    RAY_HD_INLINE float  LocalHuge( float ) { return 1e30f; }

        /// Widens [nEnter, nLeave] to hold [t1, t2] (when t1 < t2): a rounded
        /// box is every piece's stretches together (CRoundedBox).
    template <class T>
    RAY_HD_INLINE void RoundedWiden( T t1, T t2, T &nEnter, T &nLeave, bool &bAny )
    {
        if ( ! ( t2 > t1 ) )
            return;
        if ( ! bAny || t1 < nEnter )
            nEnter = t1;
        if ( ! bAny || t2 > nLeave )
            nLeave = t2;
        bAny = true;
    }

        /// The stretch of a unit ray inside the box of half sizes anHalf
        /// about the origin; false if it misses.
    template <class T>
    RAY_HD_INLINE bool RoundedSlabs( const T o[ 3 ], const T d[ 3 ], const T anHalf[ 3 ], T &t1, T &t2 )
    {
        t1 = -LocalHuge( (T)0.0 );
        t2 = LocalHuge( (T)0.0 );
        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            if ( d[ nAxis ] == (T)0.0 )
            {
                if ( Abs( o[ nAxis ] ) > anHalf[ nAxis ] )
                    return false;
                continue;
            }

            T a = ( -anHalf[ nAxis ] - o[ nAxis ] ) / d[ nAxis ];
            T b = ( anHalf[ nAxis ] - o[ nAxis ] ) / d[ nAxis ];

            if ( a > b )
            {
                T nSwap = a;

                a = b;
                b = nSwap;
            }
            t1 = ( a > t1 ) ? a : t1;
            t2 = ( b < t2 ) ? b : t2;
        }
        return t2 > t1;
    }

        /// A superquadric's field (radii anRadius, exponents e1 and e2): below
        /// 0 inside, 0 on it (CSuperquadric::Field).
    template <class T>
    RAY_HD_INLINE T SuperField( const T anRadius[ 3 ], T e1, T e2, const T anPoint[ 3 ] )
    {
        T x = Abs( anPoint[ 0 ] / anRadius[ 0 ] );
        T y = Abs( anPoint[ 1 ] / anRadius[ 1 ] );
        T z = Abs( anPoint[ 2 ] / anRadius[ 2 ] );
        T nAround = Pow( x, (T)2.0 / e2 ) + Pow( z, (T)2.0 / e2 );
        T nF = Pow( nAround, e2 / e1 ) + Pow( y, (T)2.0 / e1 );

        return Pow( nF, e1 / (T)2.0 ) - (T)1.0;
    }

    template <class T>
    RAY_HD_INLINE T SuperFieldAlong( const T anRadius[ 3 ], T e1, T e2, const T o[ 3 ], const T d[ 3 ], T t )
    {
        T anPoint[ 3 ] = { o[ 0 ] + ( t * d[ 0 ] ), o[ 1 ] + ( t * d[ 1 ] ), o[ 2 ] + ( t * d[ 2 ] ) };

        return SuperField<T>( anRadius, e1, e2, anPoint );
    }

        /// Where the field changes sign in [a, b] (fa its value at a).
    template <class T>
    RAY_HD_INLINE T SuperBisect( const T anRadius[ 3 ], T e1, T e2, const T o[ 3 ], const T d[ 3 ], T a, T b, T fa )
    {
        for ( int nStep = 0; nStep < 100; nStep++ )
        {
            T m = ( a + b ) / (T)2.0;

            if ( m <= a || m >= b )
                break;

            T fm = SuperFieldAlong<T>( anRadius, e1, e2, o, d, m );

            if ( ( fm < (T)0.0 ) == ( fa < (T)0.0 ) )
            {
                a = m;
                fa = fm;
            }
            else
                b = m;
        }
        return ( a + b ) / (T)2.0;
    }

        /// A superquadric: the nearest t in (nLow, nHigh) on a unit ray
        /// (CSuperquadric::LocalHit). A convex one is entered once, found by
        /// the field's lowest point along the ray; a pinched one is stepped
        /// through for the first change.
    template <class T>
    RAY_HD_INLINE bool SuperquadricHit( const T anRadius[ 3 ], T e1, T e2, const T o[ 3 ], const T d[ 3 ], T nLow, T nHigh, T &nT )
    {
        T nEnter = nLow, nLeave = nHigh;

        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            T nHalf = anRadius[ nAxis ] * ( (T)1.0 + (T)1e-9 );

            if ( d[ nAxis ] == (T)0.0 )
            {
                if ( Abs( o[ nAxis ] ) > nHalf )
                    return false;
                continue;
            }

            T t1 = ( -nHalf - o[ nAxis ] ) / d[ nAxis ];
            T t2 = ( nHalf - o[ nAxis ] ) / d[ nAxis ];

            if ( t1 > t2 )
            {
                T nSwap = t1;

                t1 = t2;
                t2 = nSwap;
            }
            nEnter = ( t1 > nEnter ) ? t1 : nEnter;
            nLeave = ( t2 < nLeave ) ? t2 : nLeave;
        }
        if ( ! ( nLeave > nEnter ) )
            return false;

        T nStart = SuperFieldAlong<T>( anRadius, e1, e2, o, d, nEnter );
        T nRoot = (T)0.0;

        if ( e1 <= (T)2.0 && e2 <= (T)2.0 )
        {
            if ( nStart < (T)0.0 )
            {
                if ( SuperFieldAlong<T>( anRadius, e1, e2, o, d, nLeave ) < (T)0.0 )
                    return false;
                nRoot = SuperBisect<T>( anRadius, e1, e2, o, d, nEnter, nLeave, nStart );
            }
            else
            {
                const T nGolden = (T)0.6180339887498949;
                T       a = nEnter, b = nLeave;
                T       c = b - ( nGolden * ( b - a ) ), dd = a + ( nGolden * ( b - a ) );
                T       fc = SuperFieldAlong<T>( anRadius, e1, e2, o, d, c ), fd = SuperFieldAlong<T>( anRadius, e1, e2, o, d, dd );

                for ( int nStep = 0; nStep < 80 && fc >= (T)0.0 && fd >= (T)0.0; nStep++ )
                {
                    if ( fc < fd )
                    {
                        b = dd;
                        dd = c;
                        fd = fc;
                        c = b - ( nGolden * ( b - a ) );
                        fc = SuperFieldAlong<T>( anRadius, e1, e2, o, d, c );
                    }
                    else
                    {
                        a = c;
                        c = dd;
                        fc = fd;
                        dd = a + ( nGolden * ( b - a ) );
                        fd = SuperFieldAlong<T>( anRadius, e1, e2, o, d, dd );
                    }
                }

                T nInside = ( fc < fd ) ? c : dd;

                if ( SuperFieldAlong<T>( anRadius, e1, e2, o, d, nInside ) > (T)0.0 )
                    return false;
                nRoot = SuperBisect<T>( anRadius, e1, e2, o, d, nEnter, nInside, nStart );
            }
        }
        else
        {
            const int nSteps = 256;
            T         a = nEnter, fa = nStart;
            bool      bFound = false;

            for ( int nStep = 1; nStep <= nSteps; nStep++ )
            {
                T b = nEnter + ( ( nLeave - nEnter ) * nStep / nSteps );
                T fb = SuperFieldAlong<T>( anRadius, e1, e2, o, d, b );

                if ( ( fb < (T)0.0 ) != ( fa < (T)0.0 ) )
                {
                    nRoot = SuperBisect<T>( anRadius, e1, e2, o, d, a, b, fa );
                    bFound = true;
                    break;
                }
                a = b;
                fa = fb;
            }
            if ( ! bFound )
                return false;
        }
        if ( ! ( nRoot > nLow && nRoot < nHigh ) )
            return false;
        nT = nRoot;
        return true;
    }

        /// How far a gradient by central differences steps, for the shape's
        /// size: what double resolves, and float's coarser.
    RAY_HD_INLINE double GradientStep( double ) { return 1e-6; }
    RAY_HD_INLINE float  GradientStep( float ) { return 3e-4f; }

        /// A superquadric's normal: its field's gradient by central
        /// differences (CSuperquadric::LocalNormal).
    template <class T>
    RAY_HD_INLINE void SuperquadricNormal( const T anRadius[ 3 ], T e1, T e2, const T anPoint[ 3 ], T anNormal[ 3 ] )
    {
        T nStep = GradientStep( (T)0.0 ) * ( anRadius[ 0 ] + anRadius[ 1 ] + anRadius[ 2 ] );

        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            T anAbove[ 3 ] = { anPoint[ 0 ], anPoint[ 1 ], anPoint[ 2 ] };
            T anBelow[ 3 ] = { anPoint[ 0 ], anPoint[ 1 ], anPoint[ 2 ] };

            anAbove[ nAxis ] += nStep;
            anBelow[ nAxis ] -= nStep;
            anNormal[ nAxis ] = SuperField<T>( anRadius, e1, e2, anAbove ) - SuperField<T>( anRadius, e1, e2, anBelow );
        }
        if ( anNormal[ 0 ] == (T)0.0 && anNormal[ 1 ] == (T)0.0 && anNormal[ 2 ] == (T)0.0 )
            anNormal[ 1 ] = (T)1.0;
    }

        /// A superquadric's surface coordinates: around and up, as a ball's.
    template <class T>
    RAY_HD_INLINE void SuperquadricCoords( const T anRadius[ 3 ], const T anPoint[ 3 ], T &nU, T &nV )
    {
        T x = anPoint[ 0 ] / anRadius[ 0 ], y = anPoint[ 1 ] / anRadius[ 1 ], z = anPoint[ 2 ] / anRadius[ 2 ];

        nU = (T)0.5 + ( Atan2( z, x ) / ( (T)2.0 * Pi<T>() ) );
        nV = (T)0.5 + ( Atan2( y, Sqrt( ( x * x ) + ( z * z ) ) ) / Pi<T>() );
    }

        /// A rounded box (anInner its inner box's half sizes, r its radius):
        /// the nearest t in (nLow, nHigh) on a unit ray (CRoundedBox::LocalHit).
        /// It is the union of three slabs, twelve edge cylinders and eight
        /// corner balls, all convex, so its stretch is theirs together.
    template <class T>
    RAY_HD_INLINE bool RoundedBoxHit( const T anInner[ 3 ], T r, const T o[ 3 ], const T d[ 3 ], T nLow, T nHigh, T &nT )
    {
        T    nEnter = (T)0.0, nLeave = (T)0.0;
        bool bAny = false;
        T    t1, t2;

            // The three slabs: the inner box grown by the radius along one axis.
        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            T anHalf[ 3 ] = { anInner[ 0 ], anInner[ 1 ], anInner[ 2 ] };

            anHalf[ nAxis ] += r;
            if ( RoundedSlabs<T>( o, d, anHalf, t1, t2 ) )
                RoundedWiden<T>( t1, t2, nEnter, nLeave, bAny );
        }

            // The twelve edge cylinders, along each axis at each corner of the
            // inner box's cross-section.
        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            int j = ( nAxis + 1 ) % 3, k = ( nAxis + 2 ) % 3;
            T   a = ( d[ j ] * d[ j ] ) + ( d[ k ] * d[ k ] );

            if ( a < LocalTiny( a ) )
                continue;
            for ( int nCorner = 0; nCorner < 4; nCorner++ )
            {
                T cj = ( nCorner & 1 ) ? anInner[ j ] : -anInner[ j ];
                T ck = ( nCorner & 2 ) ? anInner[ k ] : -anInner[ k ];
                T oj = o[ j ] - cj, ok = o[ k ] - ck;
                T b = ( oj * d[ j ] ) + ( ok * d[ k ] );
                T c = ( oj * oj ) + ( ok * ok ) - ( r * r );
                T nDet = ( b * b ) - ( a * c );

                if ( nDet < (T)0.0 )
                    continue;

                T nRoot = Sqrt( nDet );
                T s1 = ( -b - nRoot ) / a, s2 = ( -b + nRoot ) / a;

                    // Clipped to the edge's length along its axis.
                if ( d[ nAxis ] != (T)0.0 )
                {
                    T a1 = ( -anInner[ nAxis ] - o[ nAxis ] ) / d[ nAxis ];
                    T a2 = ( anInner[ nAxis ] - o[ nAxis ] ) / d[ nAxis ];

                    if ( a1 > a2 )
                    {
                        T nSwap = a1;

                        a1 = a2;
                        a2 = nSwap;
                    }
                    s1 = ( a1 > s1 ) ? a1 : s1;
                    s2 = ( a2 < s2 ) ? a2 : s2;
                }
                else if ( Abs( o[ nAxis ] ) > anInner[ nAxis ] )
                    continue;
                RoundedWiden<T>( s1, s2, nEnter, nLeave, bAny );
            }
        }

            // The eight corner balls.
        for ( int nCorner = 0; nCorner < 8; nCorner++ )
        {
            T oc[ 3 ];

            for ( int nAxis = 0; nAxis < 3; nAxis++ )
                oc[ nAxis ] = o[ nAxis ] - ( ( nCorner & ( 1 << nAxis ) ) ? anInner[ nAxis ] : -anInner[ nAxis ] );

            T b = ( oc[ 0 ] * d[ 0 ] ) + ( oc[ 1 ] * d[ 1 ] ) + ( oc[ 2 ] * d[ 2 ] );
            T c = ( oc[ 0 ] * oc[ 0 ] ) + ( oc[ 1 ] * oc[ 1 ] ) + ( oc[ 2 ] * oc[ 2 ] ) - ( r * r );
            T nDet = ( b * b ) - c;

            if ( nDet < (T)0.0 )
                continue;

            T nRoot = Sqrt( nDet );

            RoundedWiden<T>( -b - nRoot, -b + nRoot, nEnter, nLeave, bAny );
        }

        if ( ! bAny )
            return false;
        if ( nEnter > nLow && nEnter < nHigh )
        {
            nT = nEnter;
            return true;
        }
        if ( nEnter <= nLow && nLeave > nLow && nLeave < nHigh )
        {
            nT = nLeave;
            return true;
        }
        return false;
    }

        /// A rounded box's normal (CRoundedBox::LocalNormal): away from the
        /// nearest point of the inner box, or inside it the nearest face.
    template <class T>
    RAY_HD_INLINE void RoundedBoxNormal( const T anInner[ 3 ], T r, const T anHalf[ 3 ], const T anPoint[ 3 ], T anNormal[ 3 ] )
    {
        T nLength = (T)0.0;

        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            T nClamped = anPoint[ nAxis ];

            if ( nClamped > anInner[ nAxis ] )
                nClamped = anInner[ nAxis ];
            if ( nClamped < -anInner[ nAxis ] )
                nClamped = -anInner[ nAxis ];
            anNormal[ nAxis ] = anPoint[ nAxis ] - nClamped;
            nLength += anNormal[ nAxis ] * anNormal[ nAxis ];
        }
        if ( nLength > (T)1e-24 * r * r )
            return;

        int nBest = 0;
        T   nGap = LocalHuge( (T)0.0 );

        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            T nThis = anHalf[ nAxis ] - Abs( anPoint[ nAxis ] );

            anNormal[ nAxis ] = (T)0.0;
            if ( nThis < nGap )
            {
                nGap = nThis;
                nBest = nAxis;
            }
        }
        anNormal[ nBest ] = ( anPoint[ nBest ] >= (T)0.0 ) ? (T)1.0 : (T)-1.0;
    }

        /// A rounded box's surface coordinates (CRoundedBox::LocalCoords): as
        /// a box's faces, across and up as seen from outside each.
    template <class T>
    RAY_HD_INLINE void RoundedBoxCoords( const T anInner[ 3 ], T r, const T anHalf[ 3 ], const T anPoint[ 3 ], T &nU, T &nV )
    {
        T   anNormal[ 3 ], anLocal[ 3 ];
        int nAxis = 0;

        RoundedBoxNormal<T>( anInner, r, anHalf, anPoint, anNormal );
        for ( int n = 0; n < 3; n++ )
        {
            anLocal[ n ] = anPoint[ n ] / anHalf[ n ];
            if ( Abs( anNormal[ n ] ) > Abs( anNormal[ nAxis ] ) )
                nAxis = n;
        }

        T nSign = ( anNormal[ nAxis ] >= (T)0.0 ) ? (T)1.0 : (T)-1.0;
        T nAcross, nUp;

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

        /// Whether a unit ray surely misses the ring (TorusHit) in (nLow, nHigh):
        /// quick, and never true for one that meets it (1.1.15). The part of
        /// the ray between the planes the ring lies between must come within
        /// the ring's outer radius and reach past its inner one. Lengths are
        /// from the ray's nearest point to the center, so float will do, with
        /// a margin past its error.
    template <class T>
    RAY_HD_INLINE bool TorusMisses( T nMajor, T nMinor, const T o[ 3 ], const T d[ 3 ], T nLow, T nHigh )
    {
        T nNearest = -( ( o[ 0 ] * d[ 0 ] ) + ( o[ 1 ] * d[ 1 ] ) + ( o[ 2 ] * d[ 2 ] ) );
        T nMargin = (T)8e-6 * ( Abs( o[ 0 ] ) + Abs( o[ 1 ] ) + Abs( o[ 2 ] ) + nMajor + nMinor );
        T x = o[ 0 ] + ( nNearest * d[ 0 ] );
        T y = o[ 1 ] + ( nNearest * d[ 1 ] );
        T z = o[ 2 ] + ( nNearest * d[ 2 ] );
        T nThick = nMinor + nMargin;
        T nReach = nMajor + nThick;
        T nFrom = -nReach, nTo = nReach;

        if ( nLow - nNearest - nMargin > nFrom )
            nFrom = nLow - nNearest - nMargin;
        if ( nHigh - nNearest + nMargin < nTo )
            nTo = nHigh - nNearest + nMargin;
        if ( Abs( d[ 1 ] ) > (T)1e-6 )
        {
            T nOne = ( -nThick - y ) / d[ 1 ];
            T nTwo = ( nThick - y ) / d[ 1 ];
            T nIn = ( nOne < nTwo ) ? nOne : nTwo;
            T nOut = ( nOne < nTwo ) ? nTwo : nOne;

            if ( nIn > nFrom )
                nFrom = nIn;
            if ( nOut < nTo )
                nTo = nOut;
        }
        else if ( Abs( y ) > nThick + ( (T)2e-6 * nReach ) )
            return true;
        if ( nFrom > nTo )
            return true;

            // Its squared distance from the ring's axis along that part:
            // least where it comes nearest, most at an end.
        T nInner = nMajor - nThick;
        T nA = ( d[ 0 ] * d[ 0 ] ) + ( d[ 2 ] * d[ 2 ] );
        T nB = ( x * d[ 0 ] ) + ( z * d[ 2 ] );
        T nC = ( x * x ) + ( z * z );
        T nAt = ( nA > (T)0.0 ) ? -nB / nA : nFrom;

        if ( nAt < nFrom )
            nAt = nFrom;
        if ( nAt > nTo )
            nAt = nTo;
        if ( ( ( ( nA * nAt ) + ( (T)2.0 * nB ) ) * nAt ) + nC > nReach * nReach )
            return true;
        return nInner > (T)0.0 && ( ( ( nA * nFrom ) + ( (T)2.0 * nB ) ) * nFrom ) + nC < nInner * nInner &&
               ( ( ( nA * nTo ) + ( (T)2.0 * nB ) ) * nTo ) + nC < nInner * nInner;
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
        if ( nKind == LOCAL_FRACTAL )
            return FractalLocalHit<T>( anShape, o, d, nLow, nHigh, nT );
        if ( nKind == LOCAL_TORUS )
        {
                // The quartic is in double, which the GPU is slow at.
            if ( TorusMisses<T>( anShape[ 0 ], anShape[ 1 ], o, d, nLow, nHigh ) )
                return false;

            double anOrigin[ 3 ] = { (double)o[ 0 ], (double)o[ 1 ], (double)o[ 2 ] };
            double anWay[ 3 ] = { (double)d[ 0 ], (double)d[ 1 ], (double)d[ 2 ] };
            double nAt;

            SPlainRoots oRoots;

            if ( ! TorusHit( oRoots, (double)anShape[ 0 ], (double)anShape[ 1 ], anOrigin, anWay, (double)nLow, (double)nHigh, nAt ) )
                return false;
            nT = (T)nAt;
            return true;
        }
        if ( nKind == LOCAL_SUPERQUADRIC )
            return SuperquadricHit<T>( anShape, anShape[ 3 ], anShape[ 4 ], o, d, nLow, nHigh, nT );
        if ( nKind == LOCAL_ROUNDED_BOX )
            return RoundedBoxHit<T>( anShape, anShape[ 3 ], o, d, nLow, nHigh, nT );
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
        if ( nKind == LOCAL_FRACTAL )
        {
            FractalLocalNormal<T>( anShape, anPoint, anNormal );
            return;
        }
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

        if ( nKind == LOCAL_SUPERQUADRIC )
        {
            SuperquadricNormal<T>( anShape, anShape[ 3 ], anShape[ 4 ], anPoint, anNormal );
            return;
        }
        if ( nKind == LOCAL_ROUNDED_BOX )
        {
            RoundedBoxNormal<T>( anShape, anShape[ 3 ], anShape + 4, anPoint, anNormal );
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
        if ( nKind == LOCAL_FRACTAL )
        {
            FieldCoords<T>( anPoint, nU, nV );
            return;
        }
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

        if ( nKind == LOCAL_SUPERQUADRIC )
        {
            SuperquadricCoords<T>( anShape, anPoint, nU, nV );
            return;
        }
        if ( nKind == LOCAL_ROUNDED_BOX )
        {
            RoundedBoxCoords<T>( anShape, anShape[ 3 ], anShape + 4, anPoint, nU, nV );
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
