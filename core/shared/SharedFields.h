/*************************************************************************
*   SharedFields.h                                                       *
*                                                                        *
*   The shapes defined by a number at every point (CFieldShape) as       *
*   shared code (2026-alpha-0.38.4.16): what the field shapes share (the *
*   box a ray is clipped to, the surface coordinates on a sphere about   *
*   the center) and the fractals' distance estimates and sphere tracing  *
*   (CFractal). The CPU runs them in double, each its own arithmetic in  *
*   its order; the GPU in float.                                         *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#ifndef RAY_SHARED_FIELDS_H
#define RAY_SHARED_FIELDS_H

#include "RayShared.h"
#include "SharedExpression.h"

namespace RayShared
{
        /// Where a ray's unit-direction line crosses the box: false if it
        /// misses it or the crossing is outside (nLow, nHigh)
        /// (CFieldShape::ClipToBox).
    template <class T>
    RAY_HD_INLINE bool FieldClip( const T anOrigin[ 3 ], const T anDirection[ 3 ], const T anLow[ 3 ], const T anHigh[ 3 ], T &nLow, T &nHigh )
    {
        for ( int i = 0; i < 3; i++ )
        {
            if ( anDirection[ i ] == (T)0.0 )
            {
                if ( anOrigin[ i ] < anLow[ i ] || anOrigin[ i ] > anHigh[ i ] )
                    return false;
                continue;
            }

            T t1 = ( anLow[ i ] - anOrigin[ i ] ) / anDirection[ i ];
            T t2 = ( anHigh[ i ] - anOrigin[ i ] ) / anDirection[ i ];

            if ( t1 > t2 )
            {
                T t = t1;

                t1 = t2;
                t2 = t;
            }
            nLow = ( t1 > nLow ) ? t1 : nLow;
            nHigh = ( t2 < nHigh ) ? t2 : nHigh;
            if ( nLow > nHigh )
                return false;
        }
        return true;
    }

        /// A field shape's surface coordinates: projected onto a sphere
        /// about the center, u the angle round +y, v from the bottom (0) to
        /// the top (1) (CFieldShape::LocalCoords).
    template <class T>
    RAY_HD_INLINE void FieldCoords( const T anPoint[ 3 ], T &nU, T &nV )
    {
        T nR = Sqrt( ( anPoint[ 0 ] * anPoint[ 0 ] ) + ( anPoint[ 1 ] * anPoint[ 1 ] ) + ( anPoint[ 2 ] * anPoint[ 2 ] ) );

        if ( ! ( nR > (T)0.0 ) )
        {
            nU = (T)0.5;
            nV = (T)0.5;
            return;
        }

        T nUp = anPoint[ 1 ] / nR;

        nUp = ( nUp > (T)1.0 ) ? (T)1.0 : ( nUp < (T)-1.0 ) ? (T)-1.0 : nUp;
        nU = (T)0.5 + ( Atan2( anPoint[ 2 ], anPoint[ 0 ] ) / ( (T)2.0 * (T)3.14159265358979323846 ) );
        nV = (T)0.5 + ( Asin( nUp ) / (T)3.14159265358979323846 );
    }

    RAY_HD_INLINE double FractalLog( double nValue ) { return log( nValue ); }
    RAY_HD_INLINE float  FractalLog( float nValue ) { return logf( nValue ); }
    RAY_HD_INLINE double FractalTiny( double ) { return 1e-300; }
    RAY_HD_INLINE float  FractalTiny( float ) { return 1e-30f; }

    enum EFractalKind { FRACTAL_MANDELBULB = 0, FRACTAL_MENGER = 1, FRACTAL_SIERPINSKI = 2 };

        /// A fractal's settings, as its hit test reads them.
    template <class T>
    struct TFractal
    {
        int nKind;
        int nIterations;
        T   nPower;
        T   nBailout;
        T   nEpsilon;
        int nMaxSteps;
        T   nStepFactor;
    };

    template <class T> RAY_HD_INLINE T FractalLength( const T v[ 3 ] ) { return Sqrt( ( v[ 0 ] * v[ 0 ] ) + ( v[ 1 ] * v[ 1 ] ) + ( v[ 2 ] * v[ 2 ] ) ); }
    template <class T> RAY_HD_INLINE T FractalLarger( T a, T b ) { return ( a > b ) ? a : b; }
    template <class T> RAY_HD_INLINE T FractalSmaller( T a, T b ) { return ( a < b ) ? a : b; }

        /// GLSL's mod: x - y floor( x / y ), never negative for y > 0.
    template <class T> RAY_HD_INLINE T FractalModulo( T x, T y ) { return x - ( y * Floor( x / y ) ); }

        /// The distance to a box of half-size 1 (negative inside).
    template <class T>
    RAY_HD_INLINE T FractalUnitBox( const T p[ 3 ] )
    {
        T q[ 3 ] = { Abs( p[ 0 ] ) - (T)1.0, Abs( p[ 1 ] ) - (T)1.0, Abs( p[ 2 ] ) - (T)1.0 };
        T o[ 3 ] = { FractalLarger( q[ 0 ], (T)0.0 ), FractalLarger( q[ 1 ], (T)0.0 ), FractalLarger( q[ 2 ], (T)0.0 ) };

        return FractalLength( o ) + FractalSmaller( FractalLarger( q[ 0 ], FractalLarger( q[ 1 ], q[ 2 ] ) ), (T)0.0 );
    }

        /// White and Nylander's Mandelbulb's distance estimate.
    template <class T>
    RAY_HD_INLINE T Mandelbulb( const T p[ 3 ], int nIterations, T nPower, T nBailout )
    {
        T z[ 3 ] = { p[ 0 ], p[ 1 ], p[ 2 ] };
        T dr = (T)1.0, r = FractalLength( z );

        for ( int i = 0; i < nIterations; i++ )
        {
            r = FractalLength( z );
            if ( r > nBailout || r < FractalTiny( r ) )
                break;

            T nCos = z[ 1 ] / r;

            nCos = ( nCos > (T)1.0 ) ? (T)1.0 : ( nCos < (T)-1.0 ) ? (T)-1.0 : nCos;

            T nTheta = Acos( nCos ) * nPower;
            T nPhi = Atan2( z[ 2 ], z[ 0 ] ) * nPower;
            T nRadius = Pow( r, nPower );

            dr = ( Pow( r, nPower - (T)1.0 ) * nPower * dr ) + (T)1.0;
            z[ 0 ] = ( nRadius * Sin( nTheta ) * Cos( nPhi ) ) + p[ 0 ];
            z[ 1 ] = ( nRadius * Cos( nTheta ) ) + p[ 1 ];
            z[ 2 ] = ( nRadius * Sin( nTheta ) * Sin( nPhi ) ) + p[ 2 ];
        }
        if ( r < FractalTiny( r ) )
            return (T)-1e-3;
        return (T)0.5 * FractalLog( r ) * r / dr;
    }

        /// Inigo Quilez's Menger sponge estimate: the cube, then crosses cut
        /// out at ever finer scales.
    template <class T>
    RAY_HD_INLINE T Menger( const T p[ 3 ], int nIterations )
    {
        T d = FractalUnitBox( p );
        T s = (T)1.0;

        for ( int m = 0; m < nIterations; m++ )
        {
            T a[ 3 ], r[ 3 ];

            for ( int i = 0; i < 3; i++ )
                a[ i ] = FractalModulo( p[ i ] * s, (T)2.0 ) - (T)1.0;
            s *= (T)3.0;
            for ( int i = 0; i < 3; i++ )
                r[ i ] = Abs( (T)1.0 - ( (T)3.0 * Abs( a[ i ] ) ) );

            T da = FractalLarger( r[ 0 ], r[ 1 ] ), db = FractalLarger( r[ 1 ], r[ 2 ] ), dc = FractalLarger( r[ 2 ], r[ 0 ] );
            T c = ( FractalSmaller( da, FractalSmaller( db, dc ) ) - (T)1.0 ) / s;

            d = FractalLarger( d, c );
        }
        return d;
    }

        /// Folds a point toward the corner (1, 1, 1) and doubles it, each
        /// time; then the distance to the tetrahedron, scaled back.
    template <class T>
    RAY_HD_INLINE T Sierpinski( const T p[ 3 ], int nIterations )
    {
        T z[ 3 ] = { p[ 0 ], p[ 1 ], p[ 2 ] };
        T nScale = (T)1.0;

        for ( int n = 0; n < nIterations; n++ )
        {
            T t;

            if ( z[ 0 ] + z[ 1 ] < (T)0.0 )
            {
                t = -z[ 1 ];
                z[ 1 ] = -z[ 0 ];
                z[ 0 ] = t;
            }
            if ( z[ 0 ] + z[ 2 ] < (T)0.0 )
            {
                t = -z[ 2 ];
                z[ 2 ] = -z[ 0 ];
                z[ 0 ] = t;
            }
            if ( z[ 1 ] + z[ 2 ] < (T)0.0 )
            {
                t = -z[ 2 ];
                z[ 2 ] = -z[ 1 ];
                z[ 1 ] = t;
            }
            for ( int i = 0; i < 3; i++ )
                z[ i ] = ( (T)2.0 * z[ i ] ) - (T)1.0;
            nScale *= (T)0.5;
        }

            // The tetrahedron with corners at (1, 1, 1), (-1, -1, 1),
            // (-1, 1, -1) and (1, -1, -1): four planes.
        T nPlanes = FractalLarger( FractalLarger( -z[ 0 ] - z[ 1 ] - z[ 2 ], z[ 0 ] + z[ 1 ] - z[ 2 ] ),
                                   FractalLarger( -z[ 0 ] + z[ 1 ] + z[ 2 ], z[ 0 ] - z[ 1 ] + z[ 2 ] ) );

        return ( nPlanes - (T)1.0 ) / Sqrt( (T)3.0 ) * nScale;
    }

        /// The distance estimate at a point at size 1: negative or near zero
        /// inside (CFractal::Estimate).
    template <class T>
    RAY_HD_INLINE T FractalEstimate( const TFractal<T> &oFractal, const T p[ 3 ] )
    {
        if ( oFractal.nKind == FRACTAL_MANDELBULB )
            return Mandelbulb( p, oFractal.nIterations, oFractal.nPower, oFractal.nBailout );
        if ( oFractal.nKind == FRACTAL_MENGER )
            return Menger( p, oFractal.nIterations );
        return Sierpinski( p, oFractal.nIterations );
    }

        /// The box the fractal stays inside (CFractal::FieldBounds).
    template <class T>
    RAY_HD_INLINE void FractalBounds( const TFractal<T> &oFractal, T anLow[ 3 ], T anHigh[ 3 ] )
    {
        T nHalf = (T)1.0;

        if ( oFractal.nKind == FRACTAL_MANDELBULB )
            nHalf = ( oFractal.nPower >= (T)6.0 ) ? (T)1.25 : ( oFractal.nPower >= (T)3.0 ) ? (T)1.6 : (T)2.1;
        nHalf += (T)4.0 * oFractal.nEpsilon;
        for ( int i = 0; i < 3; i++ )
        {
            anLow[ i ] = -nHalf;
            anHigh[ i ] = nHalf;
        }
    }

        /// Sphere tracing: the nearest place in (nLow, nHigh) along the unit
        /// direction where the estimate drops below epsilon, at size 1
        /// (CFractal::FieldHit).
    template <class T>
    RAY_HD_INLINE bool FractalHit( const TFractal<T> &oFractal, const T anOrigin[ 3 ], const T anDirection[ 3 ], T nLow, T nHigh, T &nT )
    {
        T anLow[ 3 ], anHigh[ 3 ];
        T nFrom = nLow, nTo = nHigh;

        FractalBounds( oFractal, anLow, anHigh );
        if ( ! FieldClip( anOrigin, anDirection, anLow, anHigh, nFrom, nTo ) )
            return false;

        T t = nFrom;
        T p[ 3 ];

            // A ray that starts on the surface (leaving it) steps off it first.
        if ( nFrom <= nLow )
        {
            for ( int nPush = 0; nPush < 16; nPush++ )
            {
                for ( int i = 0; i < 3; i++ )
                    p[ i ] = anOrigin[ i ] + ( t * anDirection[ i ] );
                if ( FractalEstimate( oFractal, p ) >= oFractal.nEpsilon )
                    break;
                t += (T)2.0 * oFractal.nEpsilon;
            }
        }
        for ( int nStep = 0; nStep < oFractal.nMaxSteps && t <= nTo; nStep++ )
        {
            for ( int i = 0; i < 3; i++ )
                p[ i ] = anOrigin[ i ] + ( t * anDirection[ i ] );

            T d = FractalEstimate( oFractal, p );

            if ( d < oFractal.nEpsilon )
            {
                if ( t > nLow && t < nHigh )
                {
                    nT = t;
                    return true;
                }
                return false;
            }
            t += d * oFractal.nStepFactor;
        }
        return false;
    }

        /// The estimate's slope by central differences, outward, at size 1
        /// (CFractal::FieldNormal through CFieldShape::FieldGradient).
    template <class T>
    RAY_HD_INLINE void FractalNormal( const TFractal<T> &oFractal, const T anPoint[ 3 ], T anNormal[ 3 ] )
    {
        T nStep = ( oFractal.nEpsilon > (T)1e-7 ) ? oFractal.nEpsilon : (T)1e-7;

        for ( int i = 0; i < 3; i++ )
        {
            T anA[ 3 ] = { anPoint[ 0 ], anPoint[ 1 ], anPoint[ 2 ] };
            T anB[ 3 ] = { anPoint[ 0 ], anPoint[ 1 ], anPoint[ 2 ] };

            anA[ i ] += nStep;
            anB[ i ] -= nStep;
            anNormal[ i ] = ( ( FractalEstimate( oFractal, anA ) - oFractal.nEpsilon ) - ( FractalEstimate( oFractal, anB ) - oFractal.nEpsilon ) ) /
                            ( (T)2.0 * nStep );
        }
    }

        /// A fractal from a backend's eight numbers: scale, kind,
        /// iterations, power, bailout, epsilon, maximum steps, step factor.
    template <class T>
    RAY_HD_INLINE TFractal<T> FractalOf( const T *anShape )
    {
        TFractal<T> oFractal;

        oFractal.nKind = (int)anShape[ 1 ];
        oFractal.nIterations = (int)anShape[ 2 ];
        oFractal.nPower = anShape[ 3 ];
        oFractal.nBailout = anShape[ 4 ];
        oFractal.nEpsilon = anShape[ 5 ];
        oFractal.nMaxSteps = (int)anShape[ 6 ];
        oFractal.nStepFactor = anShape[ 7 ];
        return oFractal;
    }

        /// The scale wrapper every field shape shares (CFieldShape::
        /// LocalHit): the shape worked out at size 1.
    template <class T>
    RAY_HD_INLINE bool FractalLocalHit( const T *anShape, const T o[ 3 ], const T d[ 3 ], T nLow, T nHigh, T &nT )
    {
        T           nScale = anShape[ 0 ];
        T           anO[ 3 ] = { o[ 0 ] / nScale, o[ 1 ] / nScale, o[ 2 ] / nScale };
        T           nUnitT;
        TFractal<T> oFractal = FractalOf( anShape );

        if ( ! FractalHit( oFractal, anO, d, nLow / nScale, nHigh / nScale, nUnitT ) )
            return false;
        nT = nUnitT * nScale;
        return nT > nLow && nT < nHigh;
    }

        /// The normal, with CFieldShape::LocalNormal's fallback for none.
    template <class T>
    RAY_HD_INLINE void FractalLocalNormal( const T *anShape, const T anPoint[ 3 ], T anNormal[ 3 ] )
    {
        T nScale = anShape[ 0 ];
        T anUnit[ 3 ] = { anPoint[ 0 ] / nScale, anPoint[ 1 ] / nScale, anPoint[ 2 ] / nScale };

        FractalNormal( FractalOf( anShape ), anUnit, anNormal );
        if ( ! ( ( anNormal[ 0 ] * anNormal[ 0 ] ) + ( anNormal[ 1 ] * anNormal[ 1 ] ) + ( anNormal[ 2 ] * anNormal[ 2 ] ) > (T)0.0 ) )
        {
            anNormal[ 0 ] = (T)0.0;
            anNormal[ 1 ] = (T)1.0;
            anNormal[ 2 ] = (T)0.0;
        }
    }
        /// A blob's ball (metaball): its field is strength ( 1 - q )^3 where
        /// q, the squared distance over the squared radius, is below 1.
    struct SBlobBall
    {
        double  anCenter[ 3 ];
        double  nRadius;
        double  nStrength;
    };

    enum { BLOB_GPU_BALLS = 32 };    // the most balls a blob the GPU traces may have

        /// Where a ray enters (nBall >= 0) or leaves (-1 - ball) a ball.
    struct SBlobEvent
    {
        double  t;
        int     nBall;
    };

    RAY_HD_INLINE bool BlobEarlier( const SBlobEvent &a, const SBlobEvent &b )
    {
        return ( a.t < b.t ) || ( a.t == b.t && a.nBall < b.nBall );
    }

        /// A blob, as its hit test reads it.
    struct SBlob
    {
        const SBlobBall    *pBalls;
        int                 nBalls;
        double              nThreshold;
        double              anLow[ 3 ];         // the box the positive balls stay inside
        double              anHigh[ 3 ];
    };

        /// The room a blob's hit test works in: two events, a b, a c and an
        /// active place for each ball.
    struct SBlobScratch
    {
        SBlobEvent *pEvents;
        double     *anB;
        double     *anC;
        int        *anActive;
    };

        /// The nearest place in (nLow, nHigh) along the unit direction where
        /// the ray meets the blob, at size 1 (CBlob::FieldHit). Between the
        /// places it enters and leaves balls, the same balls count, so their
        /// sum is one polynomial of degree 6. oBackend sorts the events
        /// (Sort) and finds roots in increasing order (Roots).
    template <class TBackend>
    RAY_HD_INLINE bool BlobHit( const TBackend &oBackend, const SBlob &oBlob, const SBlobScratch &oScratch, const double anOrigin[ 3 ],
                                const double anDirection[ 3 ], double nLow, double nHigh, double &nT )
    {
        double nFrom = nLow, nTo = nHigh;

        if ( ! FieldClip<double>( anOrigin, anDirection, oBlob.anLow, oBlob.anHigh, nFrom, nTo ) )
            return false;

            // Where the ray enters and leaves each ball it crosses.
        int nEvents = 0;

        for ( int n = 0; n < oBlob.nBalls; n++ )
        {
            const SBlobBall &oBall = oBlob.pBalls[ n ];
            double           o[ 3 ] = { anOrigin[ 0 ] - oBall.anCenter[ 0 ], anOrigin[ 1 ] - oBall.anCenter[ 1 ],
                                        anOrigin[ 2 ] - oBall.anCenter[ 2 ] };
            double           b = ( o[ 0 ] * anDirection[ 0 ] ) + ( o[ 1 ] * anDirection[ 1 ] ) + ( o[ 2 ] * anDirection[ 2 ] );
            double           c = ( o[ 0 ] * o[ 0 ] ) + ( o[ 1 ] * o[ 1 ] ) + ( o[ 2 ] * o[ 2 ] );
            double           nDet = ( b * b ) - c + ( oBall.nRadius * oBall.nRadius );

            oScratch.anB[ n ] = b;
            oScratch.anC[ n ] = c;
            if ( nDet <= 0.0 )
                continue;

            double     nRoot = sqrt( nDet );
            SBlobEvent oIn = { -b - nRoot, n }, oOut = { -b + nRoot, -1 - n };

            if ( oOut.t <= nLow || oIn.t >= nHigh )
                continue;
            oScratch.pEvents[ nEvents++ ] = oIn;
            oScratch.pEvents[ nEvents++ ] = oOut;
        }
        if ( nEvents == 0 )
            return false;
        oBackend.Sort( oScratch.pEvents, nEvents );

            // Between each pair of events the same balls count: their sum is
            // one polynomial in s = t - (the stretch's start).
        int nActive = 0;

        for ( int e = 0; e + 1 < nEvents; e++ )
        {
            const SBlobEvent &oEvent = oScratch.pEvents[ e ];

            if ( oEvent.nBall >= 0 )
                oScratch.anActive[ nActive++ ] = oEvent.nBall;
            else
            {
                int nKept = 0;

                for ( int a = 0; a < nActive; a++ )
                {
                    if ( oScratch.anActive[ a ] != -1 - oEvent.nBall )
                        oScratch.anActive[ nKept++ ] = oScratch.anActive[ a ];
                }
                nActive = nKept;
            }

            double tStart = oEvent.t, tEnd = oScratch.pEvents[ e + 1 ].t;

            if ( nActive == 0 || tEnd <= nLow || tEnd <= tStart )
                continue;
            if ( tStart >= nHigh )
                break;

            double anPoly[ 7 ] = { 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 };

            for ( int a = 0; a < nActive; a++ )
            {
                int              n = oScratch.anActive[ a ];
                const SBlobBall &oBall = oBlob.pBalls[ n ];
                double           nAlpha = 1.0 / ( oBall.nRadius * oBall.nRadius );
                double           nBeta = tStart + oScratch.anB[ n ];
                double           nGamma = ( tStart * tStart ) + ( 2.0 * oScratch.anB[ n ] * tStart ) + oScratch.anC[ n ];
                    // 1 - q = u0 + u1 s + u2 s^2, then cubed.
                double           u[ 3 ] = { 1.0 - ( nAlpha * nGamma ), -2.0 * nAlpha * nBeta, -nAlpha };
                double           u2[ 5 ] = { 0.0, 0.0, 0.0, 0.0, 0.0 };
                double           u3[ 7 ] = { 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 };

                for ( int i = 0; i < 3; i++ )
                    for ( int j = 0; j < 3; j++ )
                        u2[ i + j ] += u[ i ] * u[ j ];
                for ( int i = 0; i < 5; i++ )
                    for ( int j = 0; j < 3; j++ )
                        u3[ i + j ] += u2[ i ] * u[ j ];
                for ( int i = 0; i < 7; i++ )
                    anPoly[ i ] += oBall.nStrength * u3[ i ];
            }
            anPoly[ 0 ] -= oBlob.nThreshold;

            double nFromS = ( nLow > tStart ) ? nLow - tStart : 0.0;
            double nToS = ( ( nHigh < tEnd ) ? nHigh : tEnd ) - tStart;
            double anRoots[ 6 ];
            int    nRoots = oBackend.Roots( anPoly, 6, nFromS, nToS, anRoots );

            for ( int r = 0; r < nRoots; r++ )
            {
                double t = anRoots[ r ] + tStart;

                if ( t > nLow && t < nHigh )
                {
                    nT = t;
                    return true;
                }
            }
        }
        return false;
    }

        /// The blob's outward normal at a point, at size 1 (CBlob::
        /// FieldNormal): the field is threshold - sum, so its gradient is
        /// minus the sum's, each ball adding 6 s (1 - q)^2 (p - c) / R^2.
    RAY_HD_INLINE void BlobNormal( const SBlob &oBlob, const double anPoint[ 3 ], double anNormal[ 3 ] )
    {
        anNormal[ 0 ] = anNormal[ 1 ] = anNormal[ 2 ] = 0.0;
        for ( int n = 0; n < oBlob.nBalls; n++ )
        {
            const SBlobBall &oBall = oBlob.pBalls[ n ];
            double           d[ 3 ] = { anPoint[ 0 ] - oBall.anCenter[ 0 ], anPoint[ 1 ] - oBall.anCenter[ 1 ],
                                        anPoint[ 2 ] - oBall.anCenter[ 2 ] };
            double           nAlpha = 1.0 / ( oBall.nRadius * oBall.nRadius );
            double           q = ( ( d[ 0 ] * d[ 0 ] ) + ( d[ 1 ] * d[ 1 ] ) + ( d[ 2 ] * d[ 2 ] ) ) * nAlpha;

            if ( q < 1.0 )
            {
                double nWeight = 6.0 * oBall.nStrength * ( 1.0 - q ) * ( 1.0 - q ) * nAlpha;

                for ( int i = 0; i < 3; i++ )
                    anNormal[ i ] += nWeight * d[ i ];
            }
        }
    }

        /// A blob as a render backend carries it: its balls' place in the
        /// backend's list, and its numbers.
    struct SBlobRecord
    {
        double  nScale;
        double  nThreshold;
        double  anLow[ 3 ];
        double  anHigh[ 3 ];
        int     nFirstBall;
        int     nBalls;
    };

    RAY_HD_INLINE SBlob BlobOf( const SBlobRecord &oRecord, const SBlobBall *pBalls )
    {
        SBlob oBlob;

        oBlob.pBalls = pBalls + oRecord.nFirstBall;
        oBlob.nBalls = oRecord.nBalls;
        oBlob.nThreshold = oRecord.nThreshold;
        for ( int i = 0; i < 3; i++ )
        {
            oBlob.anLow[ i ] = oRecord.anLow[ i ];
            oBlob.anHigh[ i ] = oRecord.anHigh[ i ];
        }
        return oBlob;
    }
        /// An implicit surface (CImplicit): where its formula, a program for
        /// the shared stack machine, is zero inside its box.
    template <class T>
    struct TImplicit
    {
        T               anHalf[ 3 ];        // the box's half-sizes
        int             nSteps;
        T               nLipschitz;         // 0: none
        const SExprOp  *pProgram;
        int             nOps;
    };

        /// What a backend keeps of an implicit surface; its program is in a
        /// list of its own, from nFirstOp.
    struct SImplicitRecord
    {
        double  nScale;
        double  anHalf[ 3 ];
        int     nSteps;
        double  nLipschitz;
        int     nFirstOp;
        int     nOps;
    };

    template <class T>
    RAY_HD_INLINE TImplicit<T> ImplicitOf( const SImplicitRecord &oRecord, const SExprOp *pOps )
    {
        TImplicit<T> oImplicit;

        for ( int i = 0; i < 3; i++ )
            oImplicit.anHalf[ i ] = (T)oRecord.anHalf[ i ];
        oImplicit.nSteps = oRecord.nSteps;
        oImplicit.nLipschitz = (T)oRecord.nLipschitz;
        oImplicit.pProgram = pOps + oRecord.nFirstOp;
        oImplicit.nOps = oRecord.nOps;
        return oImplicit;
    }

    template <class T>
    RAY_HD_INLINE T ImplicitField( const TImplicit<T> &oImplicit, const T anPoint[ 3 ] )
    {
        return ExprRun<T>( oImplicit.pProgram, oImplicit.nOps, anPoint[ 0 ], anPoint[ 1 ], anPoint[ 2 ] );
    }

        /// The first crossing along the ray from nLow to nHigh, at size 1
        /// (CImplicit::FieldHit): short steps (longer where the Lipschitz
        /// bound allows), then halving down to rounding.
    template <class T>
    RAY_HD_INLINE bool ImplicitHit( const TImplicit<T> &oImplicit, const T anOrigin[ 3 ], const T anDirection[ 3 ], T nLow, T nHigh, T &nT )
    {
        T anLow[ 3 ], anHigh[ 3 ];
        T nFrom = nLow, nTo = nHigh;

        for ( int i = 0; i < 3; i++ )
        {
            anHigh[ i ] = oImplicit.anHalf[ i ];
            anLow[ i ] = -oImplicit.anHalf[ i ];
        }
        if ( ! FieldClip( anOrigin, anDirection, anLow, anHigh, nFrom, nTo ) )
            return false;

        T nDiagonal = (T)2.0 * Sqrt( ( anHigh[ 0 ] * anHigh[ 0 ] ) + ( anHigh[ 1 ] * anHigh[ 1 ] ) + ( anHigh[ 2 ] * anHigh[ 2 ] ) );
        T nShort = nDiagonal / oImplicit.nSteps;
        T t = nFrom;
        T p[ 3 ];
        T f;

        for ( int i = 0; i < 3; i++ )
            p[ i ] = anOrigin[ i ] + ( t * anDirection[ i ] );
        f = ImplicitField( oImplicit, p );

            // The count is limited, for a formula that isn't finite anywhere
            // along the ray.
        for ( int nStep = 0; t < nTo && nStep < ( 4 * oImplicit.nSteps ) + 16; nStep++ )
        {
            T nStepLength = nShort;

            if ( oImplicit.nLipschitz > (T)0.0 && Abs( f ) / oImplicit.nLipschitz > nShort )
                nStepLength = Abs( f ) / oImplicit.nLipschitz;

            T tNext = ( t + nStepLength < nTo ) ? t + nStepLength : nTo;
            T q[ 3 ];

            for ( int i = 0; i < 3; i++ )
                q[ i ] = anOrigin[ i ] + ( tNext * anDirection[ i ] );

            T fNext = ImplicitField( oImplicit, q );

            if ( fNext == (T)0.0 && tNext > nLow )
            {
                nT = tNext;
                return true;
            }
            if ( ( f < (T)0.0 ) != ( fNext < (T)0.0 ) && f == f && fNext == fNext )
            {
                T a = t, b = tNext, fa = f;

                for ( int nHalf = 0; nHalf < 100; nHalf++ )
                {
                    T m = ( a + b ) / (T)2.0;

                    if ( m <= a || m >= b )
                        break;

                    T r[ 3 ];

                    for ( int i = 0; i < 3; i++ )
                        r[ i ] = anOrigin[ i ] + ( m * anDirection[ i ] );

                    T fm = ImplicitField( oImplicit, r );

                    if ( ( fm < (T)0.0 ) == ( fa < (T)0.0 ) )
                    {
                        a = m;
                        fa = fm;
                    }
                    else
                        b = m;
                }
                nT = ( a + b ) / (T)2.0;
                if ( nT > nLow && nT < nHigh )
                    return true;
            }
            t = tNext;
            f = fNext;
        }
        return false;
    }

    template <class T> RAY_HD_INLINE T ImplicitHuge( void );
    template <> RAY_HD_INLINE double ImplicitHuge<double>( void ) { return 1e300; }
    template <> RAY_HD_INLINE float ImplicitHuge<float>( void ) { return 1e30f; }

        /// The normal at size 1 (CImplicit::FieldNormal): the formula's exact
        /// gradient, or differences where that isn't finite.
    template <class T>
    RAY_HD_INLINE void ImplicitNormal( const TImplicit<T> &oImplicit, const T anPoint[ 3 ], T anNormal[ 3 ] )
    {
        ExprGradient<T>( oImplicit.pProgram, oImplicit.nOps, anPoint[ 0 ], anPoint[ 1 ], anPoint[ 2 ], anNormal );
        if ( ! ( anNormal[ 0 ] == anNormal[ 0 ] && anNormal[ 1 ] == anNormal[ 1 ] && anNormal[ 2 ] == anNormal[ 2 ] ) ||
             Abs( anNormal[ 0 ] ) > ImplicitHuge<T>() || Abs( anNormal[ 1 ] ) > ImplicitHuge<T>() || Abs( anNormal[ 2 ] ) > ImplicitHuge<T>() )
        {
                // CFieldShape::FieldGradient.
            T nStep = (T)1e-6 * ( oImplicit.anHalf[ 0 ] + oImplicit.anHalf[ 1 ] + oImplicit.anHalf[ 2 ] );

            for ( int i = 0; i < 3; i++ )
            {
                T anA[ 3 ] = { anPoint[ 0 ], anPoint[ 1 ], anPoint[ 2 ] };
                T anB[ 3 ] = { anPoint[ 0 ], anPoint[ 1 ], anPoint[ 2 ] };

                anA[ i ] += nStep;
                anB[ i ] -= nStep;
                anNormal[ i ] = ( ImplicitField( oImplicit, anA ) - ImplicitField( oImplicit, anB ) ) / ( (T)2.0 * nStep );
            }
        }
    }
}

#endif // RAY_SHARED_FIELDS_H
