/*************************************************************************
*   SharedLathe.h                                                        *
*                                                                        *
*   A lathe's hit test, normal and surface coordinates (CLathe), shared  *
*   by the CPU and the GPU (2026-alpha-0.38.4.15). Its sums are double:  *
*   each piece of the profile spun round the axis meets a ray where a    *
*   polynomial of degree up to 6 is zero. The root search is a functor,  *
*   so the CPU keeps CLocalShape's (and its images stay byte for byte)   *
*   while the GPU isolates the roots in float (TLatheRoots) and the hit  *
*   polishes them by Newton's steps in double.                           *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#ifndef RAY_SHARED_LATHE_H
#define RAY_SHARED_LATHE_H

#include "RayShared.h"
#include "SharedPolynomial.h"

namespace RayShared
{
        /// A piece of a lathe's profile loop in r and y, as polynomials in
        /// its parameter s from 0 to 1.
    struct SLathePiece
    {
        int     nDegree;            // 1 to 3
        double  anR[ 4 ];
        double  anY[ 4 ];
        double  nRMin;              // the r range and the y range of its control points,
        double  nRMax;              // which hold the piece (as its Bezier hull)
        double  nYMin;
        double  nYMax;
        double  nV0;                // v at s = 0 and s = 1
        double  nV1;
    };

        /// A lathe, as its hit test reads it.
    struct SLathe
    {
        const SLathePiece  *pPieces;
        int                 nPieces;
        const double       *pRegion;                // the area the profile closes in r-y: x, y a point
        int                 nRegion;
        int                 bClosed;
        int                 bPartial;
        double              nOrient;                // 1, or -1 if the closed loop runs clockwise in r-y
        double              nRMax;
        double              nYMin;
        double              nYMax;
        double              nSweep;                 // radians
        double              anEndNormal[ 2 ][ 3 ];  // the end faces' outward normals (partial sweep)
        double              anEndAlong[ 2 ][ 3 ];   // the direction in each end face away from the axis
    };

        /// A lathe as a render backend carries it: SLathe's numbers, and
        /// where its pieces and region start in the backend's lists.
    struct SLatheRecord
    {
        double  nOrient;
        double  nRMax;
        double  nYMin;
        double  nYMax;
        double  nSweep;
        double  anEndNormal[ 2 ][ 3 ];
        double  anEndAlong[ 2 ][ 3 ];
        int     bClosed;
        int     bPartial;
        int     nFirstPiece;
        int     nPieces;
        int     nFirstRegion;               // in points (two numbers each)
        int     nRegion;
    };

        /// A lathe's record read through the backend's lists.
    RAY_HD_INLINE SLathe LatheOf( const SLatheRecord &oRecord, const SLathePiece *pPieces, const double *pRegion )
    {
        SLathe oLathe;

        oLathe.pPieces = pPieces + oRecord.nFirstPiece;
        oLathe.nPieces = oRecord.nPieces;
        oLathe.pRegion = pRegion + ( 2 * oRecord.nFirstRegion );
        oLathe.nRegion = oRecord.nRegion;
        oLathe.bClosed = oRecord.bClosed;
        oLathe.bPartial = oRecord.bPartial;
        oLathe.nOrient = oRecord.nOrient;
        oLathe.nRMax = oRecord.nRMax;
        oLathe.nYMin = oRecord.nYMin;
        oLathe.nYMax = oRecord.nYMax;
        oLathe.nSweep = oRecord.nSweep;
        for ( int k = 0; k < 2; k++ )
        {
            for ( int nAxis = 0; nAxis < 3; nAxis++ )
            {
                oLathe.anEndNormal[ k ][ nAxis ] = oRecord.anEndNormal[ k ][ nAxis ];
                oLathe.anEndAlong[ k ][ nAxis ] = oRecord.anEndAlong[ k ][ nAxis ];
            }
        }
        return oLathe;
    }

    RAY_HD_INLINE double LatheTwoPi( void ) { return 2.0 * Pi<double>(); }

    RAY_HD_INLINE double LathePoly( const double *anC, int nDegree, double s )
    {
        double v = 0.0;

        for ( int i = nDegree; i >= 0; i-- )
            v = ( v * s ) + anC[ i ];
        return v;
    }

    RAY_HD_INLINE double LatheSlope( const double *anC, int nDegree, double s )
    {
        double v = 0.0;

        for ( int i = nDegree; i >= 1; i-- )
            v = ( v * s ) + ( i * anC[ i ] );
        return v;
    }

        /// The product of two polynomials.
    RAY_HD_INLINE int LatheMultiply( const double *anA, int nA, const double *anB, int nB, double *anOut )
    {
        for ( int i = 0; i <= nA + nB; i++ )
            anOut[ i ] = 0.0;
        for ( int i = 0; i <= nA; i++ )
        {
            for ( int j = 0; j <= nB; j++ )
                anOut[ i + j ] += anA[ i ] * anB[ j ];
        }
        return nA + nB;
    }

        /// The roots in (nLow, nHigh) of a polynomial whose top terms may be
        /// zero (or nearly, beside its other terms).
    template <class TRoots>
    RAY_HD_INLINE int LatheRoots( const TRoots &oRoots, double *anC, int nDegree, double nLow, double nHigh, double *anRoots, double nTolerance )
    {
        double nMost = 0.0;

        for ( int i = 0; i <= nDegree; i++ )
            nMost = ( fabs( anC[ i ] ) > nMost ) ? fabs( anC[ i ] ) : nMost;
        if ( nMost == 0.0 )
            return 0;
        while ( nDegree > 0 && fabs( anC[ nDegree ] ) <= 1e-13 * nMost )
            nDegree--;
        if ( nDegree == 0 )
            return 0;
        return oRoots( anC, nDegree, nLow, nHigh, anRoots, nTolerance );
    }

    RAY_HD_INLINE bool LatheInSweep( const SLathe &oLathe, double x, double z )
    {
        if ( ! oLathe.bPartial )
            return true;

        double nAngle = atan2( z, x );

        if ( nAngle < 0.0 )
            nAngle += LatheTwoPi();
        return nAngle <= oLathe.nSweep + 1e-9 || nAngle >= LatheTwoPi() - 1e-9;
    }

    RAY_HD_INLINE bool LatheInRegion( const SLathe &oLathe, double r, double y )
    {
        bool bInside = false;
        int  nN = oLathe.nRegion;

        for ( int i = 0, j = nN - 1; i < nN; j = i++ )
        {
            const double *a = oLathe.pRegion + ( 2 * i ), *b = oLathe.pRegion + ( 2 * j );

            if ( ( a[ 1 ] > y ) != ( b[ 1 ] > y ) && r < a[ 0 ] + ( ( b[ 0 ] - a[ 0 ] ) * ( y - a[ 1 ] ) / ( b[ 1 ] - a[ 1 ] ) ) )
                bInside = ! bInside;
        }
        return bInside;
    }

        /// Where a unit ray meets one piece spun round the axis, if nearer
        /// than nBest (CLathe::PieceHit).
    template <class TRoots>
    RAY_HD_INLINE bool LathePieceHit( const TRoots &oRoots, const SLathe &oLathe, const SLathePiece &oPiece, const double anO[ 3 ], const double anD[ 3 ],
                                      double nLow, double nHigh, double &nBest )
    {
        const double nReach = 1e-9;         // how far past its ends a piece's parameter is searched
        const double nHitTolerance = 1e-10; // how closely a root is found before Newton polishes it

        double ox = anO[ 0 ], oy = anO[ 1 ], oz = anO[ 2 ], dx = anD[ 0 ], dy = anD[ 1 ], dz = anD[ 2 ];
        double A = ( dx * dx ) + ( dz * dz ), B = 2.0 * ( ( ox * dx ) + ( oz * dz ) ), C = ( ox * ox ) + ( oz * oz );
        double nMargin = 1e-9 * ( oLathe.nRMax + ( oLathe.nYMax - oLathe.nYMin ) );
        double ta = nLow, tb = nHigh;

            // Only where the ray is within the piece's height and reach.
        if ( fabs( dy ) > 1e-12 )
        {
            double t1 = ( oPiece.nYMin - nMargin - oy ) / dy, t2 = ( oPiece.nYMax + nMargin - oy ) / dy;

            ta = ( ( t1 < t2 ) ? t1 : t2 );
            tb = ( ( t1 < t2 ) ? t2 : t1 );
            ta = ( ta > nLow ) ? ta : nLow;
            tb = ( tb < nHigh ) ? tb : nHigh;
            if ( ta > tb )
                return false;
        }
        else if ( oy < oPiece.nYMin - nMargin || oy > oPiece.nYMax + nMargin )
            return false;

        double tm = ta;

        if ( A > 0.0 )
        {
            tm = -B / ( 2.0 * A );
            tm = ( tm < ta ) ? ta : ( tm > tb ) ? tb : tm;
        }
        if ( ( A * tm * tm ) + ( B * tm ) + C > ( oPiece.nRMax + nMargin ) * ( oPiece.nRMax + nMargin ) )
            return false;

        int    d = oPiece.nDegree;
        double anY[ 4 ], anYY[ 7 ], anRR[ 7 ], anQ[ 7 ], anRoots[ 7 ];
        int    nRoots;
        bool   bLevel = fabs( dy ) < 1e-7;

        for ( int i = 0; i <= 3; i++ )
            anY[ i ] = oPiece.anY[ i ];
        anY[ 0 ] -= oy;
        if ( A < 1e-12 )
        {
                // A ray along the axis stays the same distance from it: the
                // piece's s where its radius is that distance.
            double anC[ 4 ] = { oPiece.anR[ 0 ] - sqrt( C ), oPiece.anR[ 1 ], oPiece.anR[ 2 ], oPiece.anR[ 3 ] };

            nRoots = LatheRoots( oRoots, anC, d, -nReach, 1.0 + nReach, anRoots, nHitTolerance );
            bLevel = false;
        }
        else if ( bLevel )
        {
                // A ray across the axis at one height: the piece's s where
                // its height is the ray's (Newton below takes up the slope).
            double anC[ 4 ] = { anY[ 0 ], anY[ 1 ], anY[ 2 ], anY[ 3 ] };

            nRoots = LatheRoots( oRoots, anC, d, -nReach, 1.0 + nReach, anRoots, nHitTolerance );
        }
        else
        {
                // dy^2 ( x^2 + z^2 - r(s)^2 ) with t = ( y(s) - oy ) / dy.
            LatheMultiply( anY, d, anY, d, anYY );
            LatheMultiply( oPiece.anR, d, oPiece.anR, d, anRR );
            for ( int i = 0; i <= 2 * d; i++ )
                anQ[ i ] = ( A * anYY[ i ] ) + ( ( i <= d ) ? B * dy * anY[ i ] : 0.0 ) + ( dy * dy * ( ( ( i == 0 ) ? C : 0.0 ) - anRR[ i ] ) );
            nRoots = LatheRoots( oRoots, anQ, 2 * d, -nReach, 1.0 + nReach, anRoots, nHitTolerance );
        }

        bool bFound = false;

        for ( int n = 0; n < nRoots; n++ )
        {
            double s = anRoots[ n ];
            double r = LathePoly( oPiece.anR, d, s );
            double y = LathePoly( oPiece.anY, d, s );
            double anT[ 2 ];
            int    nT = 0;

            if ( A < 1e-12 )
                anT[ nT++ ] = ( y - oy ) / dy;
            else
            {
                double nDet = ( B * B ) - ( 4.0 * A * ( C - ( r * r ) ) );

                if ( nDet < 0.0 )
                    nDet = 0.0;

                double nRoot = sqrt( nDet );

                anT[ nT++ ] = ( -B - nRoot ) / ( 2.0 * A );
                anT[ nT++ ] = ( -B + nRoot ) / ( 2.0 * A );
                if ( ! bLevel )
                {
                        // The one at the right height.
                    if ( fabs( oy + ( dy * anT[ 1 ] ) - y ) < fabs( oy + ( dy * anT[ 0 ] ) - y ) )
                        anT[ 0 ] = anT[ 1 ];
                    nT = 1;
                }
            }
            for ( int k = 0; k < nT; k++ )
            {
                double t = anT[ k ], si = s;

                    // Newton on ( x^2 + z^2 - r(s)^2, oy + dy t - y(s) ).
                for ( int nStep = 0; nStep < 6; nStep++ )
                {
                    double rr = LathePoly( oPiece.anR, d, si ), r1 = LatheSlope( oPiece.anR, d, si );
                    double yy = LathePoly( oPiece.anY, d, si ), y1 = LatheSlope( oPiece.anY, d, si );
                    double F1 = ( A * t * t ) + ( B * t ) + C - ( rr * rr ), F2 = oy + ( dy * t ) - yy;
                    double J00 = ( 2.0 * A * t ) + B, J01 = -2.0 * rr * r1, J10 = dy, J11 = -y1;
                    double nDet = ( J00 * J11 ) - ( J01 * J10 );

                    if ( fabs( nDet ) < 1e-300 )
                        break;

                    double dt = ( ( F1 * J11 ) - ( J01 * F2 ) ) / nDet, ds = ( ( J00 * F2 ) - ( J10 * F1 ) ) / nDet;

                    t -= dt;
                    si -= ds;
                    if ( fabs( dt ) < oRoots.Close() * ( 1.0 + fabs( t ) ) && fabs( ds ) < oRoots.Close() )
                        break;
                }
                if ( si < -1e-6 || si > 1.0 + 1e-6 || ! ( t > nLow ) || ! ( t < nBest ) )
                    continue;

                double x = ox + ( t * dx ), z = oz + ( t * dz );

                if ( ! LatheInSweep( oLathe, x, z ) )
                    continue;
                nBest = t;
                bFound = true;
            }
        }
        return bFound;
    }

        /// The nearest t in (nLow, nHigh) where a unit ray in the lathe's
        /// frame meets it; with bAnyHit, any hit (CLathe::LocalHit).
    template <class TRoots>
    RAY_HD_INLINE bool LatheHit( const TRoots &oRoots, const SLathe &oLathe, const double anOrigin[ 3 ], const double anDirection[ 3 ], double nLow,
                                 double nHigh, double &nT, bool bAnyHit )
    {
        double nBest = nHigh;
        bool   bFound = false;

        for ( int n = 0; n < oLathe.nPieces; n++ )
        {
            if ( LathePieceHit( oRoots, oLathe, oLathe.pPieces[ n ], anOrigin, anDirection, nLow, nHigh, nBest ) )
            {
                bFound = true;
                if ( bAnyHit )
                    break;
            }
        }
        if ( oLathe.bClosed && oLathe.bPartial && ! ( bFound && bAnyHit ) )
        {
            for ( int k = 0; k < 2; k++ )
            {
                const double *n = oLathe.anEndNormal[ k ];
                double        nDenominator = ( anDirection[ 0 ] * n[ 0 ] ) + ( anDirection[ 2 ] * n[ 2 ] );

                if ( fabs( nDenominator ) < 1e-15 )
                    continue;

                double t = -( ( anOrigin[ 0 ] * n[ 0 ] ) + ( anOrigin[ 2 ] * n[ 2 ] ) ) / nDenominator;

                if ( ! ( t > nLow ) || ! ( t < nBest ) )
                    continue;

                double x = anOrigin[ 0 ] + ( t * anDirection[ 0 ] ), y = anOrigin[ 1 ] + ( t * anDirection[ 1 ] );
                double z = anOrigin[ 2 ] + ( t * anDirection[ 2 ] );
                double r = ( x * oLathe.anEndAlong[ k ][ 0 ] ) + ( z * oLathe.anEndAlong[ k ][ 2 ] );

                if ( r >= 0.0 && LatheInRegion( oLathe, r, y ) )
                {
                    nBest = t;
                    bFound = true;
                }
            }
        }
        if ( bFound )
            nT = nBest;
        return bFound;
    }

        /// The nearest point of the loop to (r, y): which piece and its s
        /// (CLathe::Nearest). Returns the distance.
    template <class TRoots>
    RAY_HD_INLINE double LatheNearest( const TRoots &oRoots, const SLathe &oLathe, double r, double y, int &nPiece, double &s )
    {
        double nBest = 1e300;

        nPiece = 0;
        s = 0.0;
        for ( int n = 0; n < oLathe.nPieces; n++ )
        {
            const SLathePiece &oPiece = oLathe.pPieces[ n ];
            int                d = oPiece.nDegree;

                // A piece lies in its control points' box, so none of its
                // points can be nearer than the box. Skip it if the box is
                // farther than the best so far, allowing for rounding.
            if ( nBest < 1e300 )
            {
                double nSlack = 1e-13 * ( fabs( r ) + fabs( y ) + fabs( oPiece.anR[ 0 ] ) + fabs( oPiece.anR[ 1 ] ) + fabs( oPiece.anR[ 2 ] ) +
                                          fabs( oPiece.anR[ 3 ] ) + fabs( oPiece.anY[ 0 ] ) + fabs( oPiece.anY[ 1 ] ) + fabs( oPiece.anY[ 2 ] ) +
                                          fabs( oPiece.anY[ 3 ] ) + 1e-300 );
                double nGapR = ( r < oPiece.nRMin ) ? oPiece.nRMin - r : ( r > oPiece.nRMax ) ? r - oPiece.nRMax : 0.0;
                double nGapY = ( y < oPiece.nYMin ) ? oPiece.nYMin - y : ( y > oPiece.nYMax ) ? y - oPiece.nYMax : 0.0;

                nGapR = ( nGapR > nSlack ) ? nGapR - nSlack : 0.0;
                nGapY = ( nGapY > nSlack ) ? nGapY - nSlack : 0.0;
                if ( ( ( nGapR * nGapR ) + ( nGapY * nGapY ) ) * ( 1.0 - 1e-12 ) > nBest )
                    continue;
            }

            double anR[ 4 ], anY[ 4 ], anR1[ 3 ], anY1[ 3 ], anA[ 6 ], anB[ 6 ], anG[ 6 ], anRoots[ 6 ];
            double anCandidates[ 8 ] = { 0.0, 1.0 };
            int    nCandidates = 2;

            for ( int i = 0; i <= 3; i++ )
            {
                anR[ i ] = oPiece.anR[ i ];
                anY[ i ] = oPiece.anY[ i ];
            }
            anR[ 0 ] -= r;
            anY[ 0 ] -= y;
            for ( int i = 1; i <= d; i++ )
            {
                anR1[ i - 1 ] = i * oPiece.anR[ i ];
                anY1[ i - 1 ] = i * oPiece.anY[ i ];
            }

                // Where the distance stops changing: ( P - p ) . P' = 0.
            int nG = LatheMultiply( anR, d, anR1, d - 1, anA );

            LatheMultiply( anY, d, anY1, d - 1, anB );
            for ( int i = 0; i <= nG; i++ )
                anG[ i ] = anA[ i ] + anB[ i ];

            int nRoots = LatheRoots( oRoots, anG, nG, 0.0, 1.0, anRoots, 0.0 );

            for ( int k = 0; k < nRoots; k++ )
                anCandidates[ nCandidates++ ] = anRoots[ k ];
            for ( int k = 0; k < nCandidates; k++ )
            {
                double dr = LathePoly( anR, d, anCandidates[ k ] ), dyy = LathePoly( anY, d, anCandidates[ k ] );
                double nDistance = ( dr * dr ) + ( dyy * dyy );

                if ( nDistance < nBest )
                {
                    nBest = nDistance;
                    nPiece = n;
                    s = anCandidates[ k ];
                }
            }
        }
        return sqrt( nBest );
    }

        /// The lathe's normal at a point of it, in its frame, not unit
        /// length (CLathe::LocalNormal).
    template <class TRoots>
    RAY_HD_INLINE void LatheNormal( const TRoots &oRoots, const SLathe &oLathe, const double anPoint[ 3 ], double anNormal[ 3 ] )
    {
        double r = sqrt( ( anPoint[ 0 ] * anPoint[ 0 ] ) + ( anPoint[ 2 ] * anPoint[ 2 ] ) );
        int    nPiece;
        double s;
        double nDistance = LatheNearest( oRoots, oLathe, r, anPoint[ 1 ], nPiece, s );

        if ( oLathe.bClosed && oLathe.bPartial )
        {
            for ( int k = 0; k < 2; k++ )
            {
                double nAlong = ( anPoint[ 0 ] * oLathe.anEndAlong[ k ][ 0 ] ) + ( anPoint[ 2 ] * oLathe.anEndAlong[ k ][ 2 ] );
                double nOff = fabs( ( anPoint[ 0 ] * oLathe.anEndNormal[ k ][ 0 ] ) + ( anPoint[ 2 ] * oLathe.anEndNormal[ k ][ 2 ] ) );

                if ( nAlong >= -1e-9 && nOff < nDistance )
                {
                    anNormal[ 0 ] = oLathe.anEndNormal[ k ][ 0 ];
                    anNormal[ 1 ] = 0.0;
                    anNormal[ 2 ] = oLathe.anEndNormal[ k ][ 2 ];
                    return;
                }
            }
        }

        const SLathePiece &oPiece = oLathe.pPieces[ nPiece ];
        double             r1 = LatheSlope( oPiece.anR, oPiece.nDegree, s ), y1 = LatheSlope( oPiece.anY, oPiece.nDegree, s );

        if ( hypot( r1, y1 ) < 1e-12 )
        {
                // A piece whose end has no slope: the slope just inside.
            double si = ( s < 0.5 ) ? s + 1e-4 : s - 1e-4;

            r1 = LatheSlope( oPiece.anR, oPiece.nDegree, si );
            y1 = LatheSlope( oPiece.anY, oPiece.nDegree, si );
        }

        double nr = y1 * oLathe.nOrient, ny = -r1 * oLathe.nOrient;
        double c = 1.0, sn = 0.0;

        if ( r > 1e-300 )
        {
            c = anPoint[ 0 ] / r;
            sn = anPoint[ 2 ] / r;
        }
        anNormal[ 0 ] = nr * c;
        anNormal[ 1 ] = ny;
        anNormal[ 2 ] = nr * sn;
    }

        /// The lathe's surface coordinates: u the angle round over the
        /// sweep, v the distance along the profile (CLathe::LocalCoords).
    template <class TRoots>
    RAY_HD_INLINE void LatheCoords( const TRoots &oRoots, const SLathe &oLathe, const double anPoint[ 3 ], double &nU, double &nV )
    {
        double r = sqrt( ( anPoint[ 0 ] * anPoint[ 0 ] ) + ( anPoint[ 2 ] * anPoint[ 2 ] ) );
        double nAngle = atan2( anPoint[ 2 ], anPoint[ 0 ] );
        int    nPiece;
        double s;

        if ( nAngle < 0.0 )
            nAngle += LatheTwoPi();
        if ( oLathe.bPartial && nAngle > oLathe.nSweep )
            nAngle = ( nAngle - oLathe.nSweep < LatheTwoPi() - nAngle ) ? oLathe.nSweep : 0.0;
        LatheNearest( oRoots, oLathe, r, anPoint[ 1 ], nPiece, s );
        nU = nAngle / oLathe.nSweep;

        const SLathePiece &oPiece = oLathe.pPieces[ nPiece ];

        nV = oPiece.nV0 + ( s * ( oPiece.nV1 - oPiece.nV0 ) );
    }

        /// A root search for a lathe's polynomials (degree up to 6) for the
        /// GPU, in T (float there, where double is slow): the turning
        /// points split the range into stretches that only rise or fall,
        /// as in TPolynomialRoots, but each root is closed in on by regula
        /// falsi (the Illinois kind), a few steps where bisection takes
        /// dozens, and only to nTolerance.
    template <class T, int MOST>
    struct TLatheRoots
    {
        static RAY_HD int Find( const T *anCoeffs, int nDegree, T nLow, T nHigh, T *anRoots, T nTolerance )
        {
            T nScale = T( 0 );

            for ( int n = 0; n <= nDegree; n++ )
                nScale = ( fabs( anCoeffs[ n ] ) > nScale ) ? fabs( anCoeffs[ n ] ) : nScale;
            if ( nScale == T( 0 ) )
                return 0;
            while ( nDegree > 0 && fabs( anCoeffs[ nDegree ] ) <= T( 1e-7 ) * nScale )
                nDegree--;
            if ( nDegree < 1 || ! ( nHigh > nLow ) )
                return 0;
            if ( nDegree == 1 )
            {
                T x = -anCoeffs[ 0 ] / anCoeffs[ 1 ];

                if ( x >= nLow && x <= nHigh )
                {
                    anRoots[ 0 ] = x;
                    return 1;
                }
                return 0;
            }

            T   anDerivative[ MOST ];
            T   anTurns[ MOST ];
            T   anEnds[ MOST + 2 ];
            int nEnds = 0;
            int nRoots = 0;

            for ( int n = 1; n <= nDegree; n++ )
                anDerivative[ n - 1 ] = anCoeffs[ n ] * T( n );

            int nTurns = TLatheRoots<T, MOST - 1>::Find( anDerivative, nDegree - 1, nLow, nHigh, anTurns, nTolerance );

            anEnds[ nEnds++ ] = nLow;
            for ( int n = 0; n < nTurns; n++ )
                anEnds[ nEnds++ ] = anTurns[ n ];
            anEnds[ nEnds++ ] = nHigh;
            for ( int n = 0; n + 1 < nEnds; n++ )
            {
                T a = anEnds[ n ], b = anEnds[ n + 1 ];
                T fa = Horner( anCoeffs, nDegree, a ), fb = Horner( anCoeffs, nDegree, b );

                if ( fa == T( 0 ) )
                {
                    if ( nRoots == 0 || anRoots[ nRoots - 1 ] != a )
                        anRoots[ nRoots++ ] = a;
                    continue;
                }
                if ( ( fa < T( 0 ) ) == ( fb < T( 0 ) ) || fb == T( 0 ) )
                {
                    if ( fb == T( 0 ) && n + 2 == nEnds )
                        anRoots[ nRoots++ ] = b;
                    continue;
                }

                int nSide = 0;

                for ( int nStep = 0; nStep < 60 && b - a > nTolerance; nStep++ )
                {
                    T m = ( ( a * fb ) - ( b * fa ) ) / ( fb - fa );

                        // Every fourth step a bisection, so a stubborn end
                        // can't hold the stretch open.
                    if ( ! ( m > a && m < b ) || ( nStep & 3 ) == 3 )
                        m = T( 0.5 ) * ( a + b );

                    T fm = Horner( anCoeffs, nDegree, m );

                    if ( fm == T( 0 ) )
                    {
                        a = b = m;
                        break;
                    }
                    if ( ( fm < T( 0 ) ) == ( fa < T( 0 ) ) )
                    {
                        a = m;
                        fa = fm;
                        if ( nSide == -1 )
                            fb *= T( 0.5 );
                        nSide = -1;
                    }
                    else
                    {
                        b = m;
                        fb = fm;
                        if ( nSide == 1 )
                            fa *= T( 0.5 );
                        nSide = 1;
                    }
                }
                anRoots[ nRoots++ ] = T( 0.5 ) * ( a + b );
            }
            return nRoots;
        }

        static RAY_HD T Horner( const T *anC, int nDegree, T x )
        {
            T v = T( 0 );

            for ( int i = nDegree; i >= 0; i-- )
                v = ( v * x ) + anC[ i ];
            return v;
        }
    };

    template <class T>
    struct TLatheRoots<T, 0>
    {
        static RAY_HD int Find( const T *, int, T, T, T *, T ) { return 0; }
    };

        /// The GPU's root search for a lathe: isolated in float, from the
        /// double coefficients, to 1e-5 of the piece's parameter. A hit's
        /// root is polished by the hit's Newton steps in double; a closest
        /// point's (for the normal) is near enough as it is.
    struct SLatheRoots
    {
            // How small a Newton step ends the polish: the hit goes on as a
            // float, so 1e-9 is ample.
        RAY_HD double Close( void ) const { return 1e-9; }

        RAY_HD int operator()( const double *anCoeffs, int nDegree, double nLow, double nHigh, double *anRoots, double ) const
        {
            float anC[ 7 ], anFound[ 7 ];
            int   nFound;

            for ( int i = 0; i <= nDegree; i++ )
                anC[ i ] = (float)anCoeffs[ i ];
            nFound = TLatheRoots<float, 6>::Find( anC, nDegree, (float)nLow, (float)nHigh, anFound, 1e-5f );
            for ( int i = 0; i < nFound; i++ )
                anRoots[ i ] = (double)anFound[ i ];
            return nFound;
        }
    };
}

#endif // RAY_SHARED_LATHE_H
