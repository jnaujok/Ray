/*************************************************************************
*   SharedBezier                                                         *
*                                                                        *
*   Tracing Bezier patches (CBezier, and the B-spline surfaces CBSpline  *
*   turns into them), shared by the CPU and the GPU (2026-alpha-         *
*   0.38.4.18): the tree of nearly flat pieces, each piece's start from  *
*   its corners' triangles and Newton's method to the surface, the       *
*   normal, and finding where a point is on the surface. Both run it in  *
*   double: Newton's method stops a hair from the surface, which float   *
*   can't reach. Each operation is the one CBezier made, in its order.   *
*                                                                        *
*   A patch's numbers come through a source the caller gives (TSource):  *
*   DegreeU(n), DegreeV(n) and Points(n) (four homogeneous numbers a     *
*   point, u fastest), so each backend keeps patches its own way.        *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef RAY_SHARED_BEZIER_H
#define RAY_SHARED_BEZIER_H

#include "RayShared.h"

namespace RayShared
{
    enum { BEZIER_MAX_DEGREE = 15, BEZIER_STACK = 128 };

        /// A nearly flat piece of a patch, for the tree.
    struct SBezierPiece
    {
        int     nPatch;
        double  anRange[ 4 ];       // u0, v0, u1, v1 on the patch
        double  anLow[ 3 ];
        double  anHigh[ 3 ];
        double  anCorners[ 4 ][ 3 ];    // the surface at (u0,v0), (u1,v0), (u1,v1), (u0,v1)
    };

    struct SBezierNode
    {
        double  anLow[ 3 ];
        double  anHigh[ 3 ];
        int     nLeft;              // a child, or -1 for a leaf
        int     nRight;
        int     nFirst;             // a leaf's pieces, in the order list
        int     nCount;
    };

        /// A backend's patch: its degrees, its points' place in the list of
        /// points (four numbers each) and the surface coordinates it covers.
    struct SBezierPatch
    {
        int     nDegreeU;
        int     nDegreeV;
        int     nFirstPoint;
        double  anUV[ 4 ];
    };

        /// A backend's surface of patches: where its lists start.
    struct SBezierRecord
    {
        int     nFirstPatch;
        int     nPatches;
        int     nFirstPiece;
        int     nFirstNode;
        int     nNodes;
        int     nFirstOrder;
        double  nSize;              // the sum of the box's sides
    };

        /// The patches as the shared code reads them.
    template <class TSource>
    struct TBezier
    {
        TSource             oPatches;
        const SBezierPiece *pPieces;
        const SBezierNode  *pNodes;
        const int          *pOrder;
        int                 nNodes;
        double              nSize;
    };

    template <class T> RAY_HD_INLINE T BezierDot( const T a[ 3 ], const T b[ 3 ] )
    {
        return ( a[ 0 ] * b[ 0 ] ) + ( a[ 1 ] * b[ 1 ] ) + ( a[ 2 ] * b[ 2 ] );
    }

    template <class T> RAY_HD_INLINE void BezierCross( const T a[ 3 ], const T b[ 3 ], T c[ 3 ] )
    {
        c[ 0 ] = ( a[ 1 ] * b[ 2 ] ) - ( a[ 2 ] * b[ 1 ] );
        c[ 1 ] = ( a[ 2 ] * b[ 0 ] ) - ( a[ 0 ] * b[ 2 ] );
        c[ 2 ] = ( a[ 0 ] * b[ 1 ] ) - ( a[ 1 ] * b[ 0 ] );
    }

        /// The Bernstein polynomials of degree n at t, and their slopes (in
        /// double, as the CPU works them; the GPU also starts in float).
    template <class T>
    RAY_HD_INLINE void BezierBasis( int n, T t, T *anB, T *anDB )
    {
        T anLower[ BEZIER_MAX_DEGREE + 1 ];
        T s = (T)1.0 - t;

            // Built up degree by degree; anLower ends as degree n - 1.
        anLower[ 0 ] = (T)1.0;
        for ( int nDegree = 1; nDegree < n; nDegree++ )
        {
            T nCarry = (T)0.0;

            for ( int i = 0; i < nDegree; i++ )
            {
                T nOld = anLower[ i ];

                anLower[ i ] = nCarry + ( s * nOld );
                nCarry = t * nOld;
            }
            anLower[ nDegree ] = nCarry;
        }
        if ( n == 0 )
        {
            anB[ 0 ] = (T)1.0;
            anDB[ 0 ] = (T)0.0;
            return;
        }
        for ( int i = 0; i <= n; i++ )
        {
            T nLeft = ( i > 0 ) ? anLower[ i - 1 ] : (T)0.0;
            T nRight = ( i < n ) ? anLower[ i ] : (T)0.0;

            anB[ i ] = ( t * nLeft ) + ( s * nRight );
            anDB[ i ] = n * ( nLeft - nRight );
        }
    }

        /// A patch's point and its slopes at (u, v), rational patches
        /// divided out (CBezier::Evaluate).
    template <class T>
    RAY_HD_INLINE void BezierEvaluate( int nDegreeU, int nDegreeV, const double *pPoints, T u, T v, T anPoint[ 3 ], T anDu[ 3 ], T anDv[ 3 ] )
    {
        T   anBU[ BEZIER_MAX_DEGREE + 1 ], anDBU[ BEZIER_MAX_DEGREE + 1 ];
        T   anBV[ BEZIER_MAX_DEGREE + 1 ], anDBV[ BEZIER_MAX_DEGREE + 1 ];
        T   anH[ 4 ] = { (T)0.0, (T)0.0, (T)0.0, (T)0.0 };
        T   anHU[ 4 ] = { (T)0.0, (T)0.0, (T)0.0, (T)0.0 };
        T   anHV[ 4 ] = { (T)0.0, (T)0.0, (T)0.0, (T)0.0 };
        int nRow = nDegreeU + 1;

        BezierBasis( nDegreeU, u, anBU, anDBU );
        BezierBasis( nDegreeV, v, anBV, anDBV );
        for ( int j = 0; j <= nDegreeV; j++ )
        {
            for ( int i = 0; i < nRow; i++ )
            {
                const double *p = pPoints + ( (size_t)( ( j * nRow ) + i ) * 4 );
                T             nB = anBU[ i ] * anBV[ j ];
                T             nBU = anDBU[ i ] * anBV[ j ];
                T             nBV = anBU[ i ] * anDBV[ j ];

                for ( int c = 0; c < 4; c++ )
                {
                    T nP = (T)p[ c ];

                    anH[ c ] += nB * nP;
                    anHU[ c ] += nBU * nP;
                    anHV[ c ] += nBV * nP;
                }
            }
        }
            // Divided out: S = H / w, S' = (H' - S w') / w.
        for ( int c = 0; c < 3; c++ )
        {
            anPoint[ c ] = anH[ c ] / anH[ 3 ];
            anDu[ c ] = ( anHU[ c ] - ( anPoint[ c ] * anHU[ 3 ] ) ) / anH[ 3 ];
            anDv[ c ] = ( anHV[ c ] - ( anPoint[ c ] * anHV[ 3 ] ) ) / anH[ 3 ];
        }
    }

        /// The unit normal at (u, v), taken a hair inside the patch where the
        /// slopes' cross product vanishes (CBezier::Normal).
    RAY_HD_INLINE void BezierNormal( int nDegreeU, int nDegreeV, const double *pPoints, double u, double v, double anNormal[ 3 ] )
    {
        double anPoint[ 3 ], anDu[ 3 ], anDv[ 3 ];
        double nStep = 0.0;

        for ( int nTry = 0; nTry < 8; nTry++ )
        {
            double uu = u + ( ( 0.5 - u ) * nStep );
            double vv = v + ( ( 0.5 - v ) * nStep );

            BezierEvaluate( nDegreeU, nDegreeV, pPoints, uu, vv, anPoint, anDu, anDv );
            BezierCross( anDu, anDv, anNormal );

            double nLength = sqrt( BezierDot( anNormal, anNormal ) );
            double nScale = sqrt( BezierDot( anDu, anDu ) * BezierDot( anDv, anDv ) );

            if ( nLength > 1e-10 * nScale && nLength > 0.0 )
            {
                anNormal[ 0 ] /= nLength;
                anNormal[ 1 ] /= nLength;
                anNormal[ 2 ] /= nLength;
                return;
            }
            nStep = ( nStep == 0.0 ) ? 1e-6 : nStep * 10.0;
        }
        anNormal[ 0 ] = 0.0;
        anNormal[ 1 ] = 1.0;
        anNormal[ 2 ] = 0.0;
    }

        /// A ray against the slab box: the stretch of t inside it.
    RAY_HD_INLINE bool BezierBoxStretch( const double anLow[ 3 ], const double anHigh[ 3 ], const double anOrigin[ 3 ], const double anInverse[ 3 ],
                                         double &nIn, double &nOut )
    {
        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            double a = ( anLow[ nAxis ] - anOrigin[ nAxis ] ) * anInverse[ nAxis ];
            double b = ( anHigh[ nAxis ] - anOrigin[ nAxis ] ) * anInverse[ nAxis ];

            if ( a > b )
            {
                double nSwap = a;

                a = b;
                b = nSwap;
            }
            if ( a != a || b != b )
            {
                    // A direction along the slab: inside only if the origin is.
                if ( anOrigin[ nAxis ] < anLow[ nAxis ] || anOrigin[ nAxis ] > anHigh[ nAxis ] )
                    return false;
                continue;
            }
            nIn = ( a > nIn ) ? a : nIn;
            nOut = ( b < nOut ) ? b : nOut;
            if ( nIn > nOut )
                return false;
        }
        return true;
    }

        /// Solves the 3x3 system with columns a, b, c for x; false if it is
        /// singular.
    template <class T>
    RAY_HD_INLINE bool BezierSolve3( const T a[ 3 ], const T b[ 3 ], const T c[ 3 ], const T r[ 3 ], T x[ 3 ] )
    {
        T anBC[ 3 ], anCA[ 3 ], anAB[ 3 ];

        BezierCross( b, c, anBC );
        T nDet = BezierDot( a, anBC );
        T nScale = Sqrt( BezierDot( a, a ) * BezierDot( b, b ) * BezierDot( c, c ) );

        if ( ! ( Abs( nDet ) > (T)1e-14 * nScale ) )
            return false;
        BezierCross( c, a, anCA );
        BezierCross( a, b, anAB );
        x[ 0 ] = BezierDot( r, anBC ) / nDet;
        x[ 1 ] = BezierDot( r, anCA ) / nDet;
        x[ 2 ] = BezierDot( r, anAB ) / nDet;
        return true;
    }

        /// Where the ray meets a piece's patch, from starts the piece gives
        /// (CBezier::PieceHit).
    template <class TSource>
    RAY_HD_INLINE bool BezierPieceHit( const TBezier<TSource> &oBezier, const SBezierPiece &oPiece, const double anOrigin[ 3 ],
                                       const double anDirection[ 3 ], double nLow, double nHigh, double &nT, double &u, double &v )
    {
        int           nDegreeU = oBezier.oPatches.DegreeU( oPiece.nPatch );
        int           nDegreeV = oBezier.oPatches.DegreeV( oPiece.nPatch );
        const double *pPoints = oBezier.oPatches.Points( oPiece.nPatch );
        double        anStarts[ 3 ][ 3 ];
        int           nStarts = 0;

            // A start from the triangles of the piece's corners: (u0,v0),
            // (u1,v0), (u1,v1) and (u0,v0), (u1,v1), (u0,v1). A near miss
            // still starts it.
        const int    anTriangles[ 2 ][ 3 ] = { { 0, 1, 2 }, { 0, 2, 3 } };
        const double anU[ 4 ] = { 0.0, 1.0, 1.0, 0.0 };
        const double anV[ 4 ] = { 0.0, 0.0, 1.0, 1.0 };

        for ( int nTriangle = 0; nTriangle < 2 && nStarts == 0; nTriangle++ )
        {
            const int *anK = anTriangles[ nTriangle ];
            double     e1[ 3 ], e2[ 3 ], p[ 3 ], q[ 3 ], s[ 3 ];

            for ( int c = 0; c < 3; c++ )
            {
                e1[ c ] = oPiece.anCorners[ anK[ 1 ] ][ c ] - oPiece.anCorners[ anK[ 0 ] ][ c ];
                e2[ c ] = oPiece.anCorners[ anK[ 2 ] ][ c ] - oPiece.anCorners[ anK[ 0 ] ][ c ];
                s[ c ] = anOrigin[ c ] - oPiece.anCorners[ anK[ 0 ] ][ c ];
            }
            BezierCross( anDirection, e2, p );

            double nDet = BezierDot( e1, p );

            if ( ! ( fabs( nDet ) > 1e-30 ) )
                continue;

            double b = BezierDot( s, p ) / nDet;

            BezierCross( s, e1, q );

            double c = BezierDot( anDirection, q ) / nDet;
            double a = 1.0 - b - c;

            if ( a < -0.25 || b < -0.25 || c < -0.25 )
                continue;
                // Barycentric weights to the corners' (u, v), then to the patch.
            double su = ( a * anU[ anK[ 0 ] ] ) + ( b * anU[ anK[ 1 ] ] ) + ( c * anU[ anK[ 2 ] ] );
            double sv = ( a * anV[ anK[ 0 ] ] ) + ( b * anV[ anK[ 1 ] ] ) + ( c * anV[ anK[ 2 ] ] );

            anStarts[ nStarts ][ 0 ] = oPiece.anRange[ 0 ] + ( su * ( oPiece.anRange[ 2 ] - oPiece.anRange[ 0 ] ) );
            anStarts[ nStarts ][ 1 ] = oPiece.anRange[ 1 ] + ( sv * ( oPiece.anRange[ 3 ] - oPiece.anRange[ 1 ] ) );
            anStarts[ nStarts ][ 2 ] = BezierDot( e2, q ) / nDet;
            nStarts++;
        }
            // A ray that doesn't pass near the corners' triangles misses the
            // piece: it is within a small fraction of flat. Otherwise the
            // piece's middle is a second start, if the first doesn't converge.
        if ( nStarts == 0 )
            return false;
        {
            double anMiddle[ 3 ];

            for ( int c = 0; c < 3; c++ )
                anMiddle[ c ] = 0.25 * ( oPiece.anCorners[ 0 ][ c ] + oPiece.anCorners[ 1 ][ c ] + oPiece.anCorners[ 2 ][ c ] +
                                         oPiece.anCorners[ 3 ][ c ] ) - anOrigin[ c ];
            anStarts[ nStarts ][ 0 ] = 0.5 * ( oPiece.anRange[ 0 ] + oPiece.anRange[ 2 ] );
            anStarts[ nStarts ][ 1 ] = 0.5 * ( oPiece.anRange[ 1 ] + oPiece.anRange[ 3 ] );
            anStarts[ nStarts ][ 2 ] = BezierDot( anMiddle, anDirection );
            nStarts++;
        }

        double nTolerance = 1e-11 * ( oBezier.nSize + fabs( anOrigin[ 0 ] ) + fabs( anOrigin[ 1 ] ) + fabs( anOrigin[ 2 ] ) );

        for ( int nStart = 0; nStart < nStarts; nStart++ )
        {
            double uu = anStarts[ nStart ][ 0 ], vv = anStarts[ nStart ][ 1 ], tt = anStarts[ nStart ][ 2 ];
            bool   bConverged = false;
            double nLast = 1e300;
            int    nWorse = 0;

            for ( int nStep = 0; nStep < 16; nStep++ )
            {
                double anPoint[ 3 ], anDu[ 3 ], anDv[ 3 ], anF[ 3 ], anBack[ 3 ], anX[ 3 ];

                BezierEvaluate( nDegreeU, nDegreeV, pPoints, uu, vv, anPoint, anDu, anDv );
                for ( int c = 0; c < 3; c++ )
                {
                    anF[ c ] = anPoint[ c ] - ( anOrigin[ c ] + ( tt * anDirection[ c ] ) );
                    anBack[ c ] = -anDirection[ c ];
                    anF[ c ] = -anF[ c ];
                }
                double nResidual = sqrt( BezierDot( anF, anF ) );

                if ( nResidual <= nTolerance )
                {
                    bConverged = true;
                    break;
                }
                    // Moving away from the surface three steps running: no
                    // root near this start.
                nWorse = ( nResidual >= nLast ) ? nWorse + 1 : 0;
                if ( nWorse >= 3 )
                    break;
                nLast = nResidual;
                if ( ! BezierSolve3( anDu, anDv, anBack, anF, anX ) )
                    break;
                uu += anX[ 0 ];
                vv += anX[ 1 ];
                tt += anX[ 2 ];
                    // Kept near the patch, so a wild step can come back.
                uu = ( uu < -0.5 ) ? -0.5 : ( uu > 1.5 ) ? 1.5 : uu;
                vv = ( vv < -0.5 ) ? -0.5 : ( vv > 1.5 ) ? 1.5 : vv;
            }
            if ( ! bConverged )
                continue;
                // Anywhere on the patch counts; past its edges is a surface
                // the patch doesn't have.
            if ( uu < -1e-9 || uu > 1.0 + 1e-9 || vv < -1e-9 || vv > 1.0 + 1e-9 )
                continue;
            if ( ! ( tt > nLow && tt < nHigh ) )
                continue;
            nT = tt;
            u = ( uu < 0.0 ) ? 0.0 : ( uu > 1.0 ) ? 1.0 : uu;
            v = ( vv < 0.0 ) ? 0.0 : ( vv > 1.0 ) ? 1.0 : vv;
            return true;
        }
        return false;
    }

        /// The CPU's piece test, as BezierHit's policy.
    struct SBezierExact
    {
        template <class TSource>
        RAY_HD_INLINE bool operator()( const TBezier<TSource> &oBezier, const SBezierPiece &oPiece, const double anOrigin[ 3 ],
                                       const double anDirection[ 3 ], double nLow, double nHigh, double &nT, double &u, double &v ) const
        {
            return BezierPieceHit( oBezier, oPiece, anOrigin, anDirection, nLow, nHigh, nT, u, v );
        }
    };

        /// The nearest hit in (nLow, nHigh), or with bAny the first found
        /// (CBezier::LocalHit): its t, patch and (u, v).
    template <class TSource, class TPiece>
    RAY_HD_INLINE bool BezierHit( const TPiece &oPieceHit, const TBezier<TSource> &oBezier, const double anOrigin[ 3 ], const double anDirection[ 3 ], double nLow,
                                  double nHigh, bool bAny, double &nT, int &nPatch, double &nU, double &nV )
    {
        double anInverse[ 3 ];
        double nBest = nHigh;
        int    nBestPatch = -1;
        double nBestU = 0.0, nBestV = 0.0;

        if ( oBezier.nNodes <= 0 )
            return false;
        for ( int c = 0; c < 3; c++ )
            anInverse[ c ] = 1.0 / anDirection[ c ];

        int anStack[ BEZIER_STACK ];
        int nTop = 0;

        anStack[ nTop++ ] = 0;
        while ( nTop > 0 )
        {
            const SBezierNode &oNode = oBezier.pNodes[ anStack[ --nTop ] ];
            double             nIn = nLow, nOut = nBest;

            if ( ! BezierBoxStretch( oNode.anLow, oNode.anHigh, anOrigin, anInverse, nIn, nOut ) )
                continue;
            if ( oNode.nLeft >= 0 )
            {
                    // The nearer child first, so a hit there cuts the farther
                    // one short.
                const SBezierNode &oLeft = oBezier.pNodes[ oNode.nLeft ];
                const SBezierNode &oRight = oBezier.pNodes[ oNode.nRight ];
                double             nLeftIn = nLow, nLeftOut = nBest, nRightIn = nLow, nRightOut = nBest;
                bool               bLeft = BezierBoxStretch( oLeft.anLow, oLeft.anHigh, anOrigin, anInverse, nLeftIn, nLeftOut );
                bool               bRight = BezierBoxStretch( oRight.anLow, oRight.anHigh, anOrigin, anInverse, nRightIn, nRightOut );

                if ( nTop + 2 > BEZIER_STACK )
                    continue;
                if ( bLeft && bRight )
                {
                    anStack[ nTop++ ] = ( nLeftIn <= nRightIn ) ? oNode.nRight : oNode.nLeft;
                    anStack[ nTop++ ] = ( nLeftIn <= nRightIn ) ? oNode.nLeft : oNode.nRight;
                }
                else if ( bLeft )
                    anStack[ nTop++ ] = oNode.nLeft;
                else if ( bRight )
                    anStack[ nTop++ ] = oNode.nRight;
                continue;
            }
            for ( int n = oNode.nFirst; n < oNode.nFirst + oNode.nCount; n++ )
            {
                const SBezierPiece &oPiece = oBezier.pPieces[ oBezier.pOrder[ n ] ];
                double              nPieceIn = nLow, nPieceOut = nBest;
                double              t, u, v;

                if ( ! BezierBoxStretch( oPiece.anLow, oPiece.anHigh, anOrigin, anInverse, nPieceIn, nPieceOut ) )
                    continue;
                if ( oPieceHit( oBezier, oPiece, anOrigin, anDirection, nLow, nBest, t, u, v ) )
                {
                    nBest = t;
                    nBestPatch = oPiece.nPatch;
                    nBestU = u;
                    nBestV = v;
                    if ( bAny )
                        nTop = 0;
                }
            }
        }
        if ( nBestPatch < 0 )
            return false;
        nT = nBest;
        nPatch = nBestPatch;
        nU = nBestU;
        nV = nBestV;
        return true;
    }

        /// The patch and (u, v) of the surface nearest a point, from the
        /// pieces whose boxes hold it (CBezier::Locate's search).
    template <class TSource>
    RAY_HD_INLINE bool BezierLocate( const TBezier<TSource> &oBezier, const double anPoint[ 3 ], int &nPatch, double &u, double &v )
    {
        double nBest = 1e-3 * oBezier.nSize;
        bool   bFound = false;
        double nRoom = 1e-4 * oBezier.nSize;
        int    anStack[ BEZIER_STACK ];
        int    nTop = 0;

        if ( oBezier.nNodes <= 0 )
            return false;
        anStack[ nTop++ ] = 0;
        while ( nTop > 0 )
        {
            const SBezierNode &oNode = oBezier.pNodes[ anStack[ --nTop ] ];
            bool               bInside = true;

            for ( int c = 0; c < 3; c++ )
            {
                if ( anPoint[ c ] < oNode.anLow[ c ] - nRoom || anPoint[ c ] > oNode.anHigh[ c ] + nRoom )
                    bInside = false;
            }
            if ( ! bInside )
                continue;
            if ( oNode.nLeft >= 0 )
            {
                if ( nTop + 2 <= BEZIER_STACK )
                {
                    anStack[ nTop++ ] = oNode.nRight;
                    anStack[ nTop++ ] = oNode.nLeft;
                }
                continue;
            }
            for ( int n = oNode.nFirst; n < oNode.nFirst + oNode.nCount; n++ )
            {
                const SBezierPiece &oPiece = oBezier.pPieces[ oBezier.pOrder[ n ] ];
                int                 nDegreeU = oBezier.oPatches.DegreeU( oPiece.nPatch );
                int                 nDegreeV = oBezier.oPatches.DegreeV( oPiece.nPatch );
                const double       *pPoints = oBezier.oPatches.Points( oPiece.nPatch );
                bool                bInPiece = true;

                for ( int c = 0; c < 3; c++ )
                {
                    if ( anPoint[ c ] < oPiece.anLow[ c ] - nRoom || anPoint[ c ] > oPiece.anHigh[ c ] + nRoom )
                        bInPiece = false;
                }
                if ( ! bInPiece )
                    continue;

                    // Gauss-Newton toward the nearest point of the patch.
                double uu = 0.5 * ( oPiece.anRange[ 0 ] + oPiece.anRange[ 2 ] );
                double vv = 0.5 * ( oPiece.anRange[ 1 ] + oPiece.anRange[ 3 ] );
                double nDistance = 1e300;

                for ( int nStep = 0; nStep < 25; nStep++ )
                {
                    double anS[ 3 ], anDu[ 3 ], anDv[ 3 ], anF[ 3 ];

                    BezierEvaluate( nDegreeU, nDegreeV, pPoints, uu, vv, anS, anDu, anDv );
                    for ( int c = 0; c < 3; c++ )
                        anF[ c ] = anS[ c ] - anPoint[ c ];
                    nDistance = sqrt( BezierDot( anF, anF ) );
                    if ( nDistance <= 1e-12 * oBezier.nSize )
                        break;

                    double a = BezierDot( anDu, anDu ), b = BezierDot( anDu, anDv ), d = BezierDot( anDv, anDv );
                    double ru = -BezierDot( anDu, anF ), rv = -BezierDot( anDv, anF );
                    double nDet = ( a * d ) - ( b * b );

                    if ( ! ( fabs( nDet ) > 1e-30 ) )
                        break;
                    uu += ( ( d * ru ) - ( b * rv ) ) / nDet;
                    vv += ( ( a * rv ) - ( b * ru ) ) / nDet;
                    uu = ( uu < 0.0 ) ? 0.0 : ( uu > 1.0 ) ? 1.0 : uu;
                    vv = ( vv < 0.0 ) ? 0.0 : ( vv > 1.0 ) ? 1.0 : vv;
                }
                if ( nDistance < nBest )
                {
                    nBest = nDistance;
                    nPatch = oPiece.nPatch;
                    u = uu;
                    v = vv;
                    bFound = true;
                }
            }
        }
        return bFound;
    }

        /// A backend's patches, from its lists.
    struct SBezierListSource
    {
        const SBezierPatch *pPatches;
        const double       *pPoints;

        RAY_HD_INLINE int           DegreeU( int n ) const { return pPatches[ n ].nDegreeU; }
        RAY_HD_INLINE int           DegreeV( int n ) const { return pPatches[ n ].nDegreeV; }
        RAY_HD_INLINE const double *Points( int n ) const { return pPoints + ( (size_t)pPatches[ n ].nFirstPoint * 4 ); }
        RAY_HD_INLINE const double *UV( int n ) const { return pPatches[ n ].anUV; }
    };

    RAY_HD_INLINE TBezier<SBezierListSource> BezierOf( const SBezierRecord &oRecord, const SBezierPatch *pPatches, const double *pPoints,
                                                       const SBezierPiece *pPieces, const SBezierNode *pNodes, const int *pOrder )
    {
        TBezier<SBezierListSource> oBezier;

        oBezier.oPatches.pPatches = pPatches + oRecord.nFirstPatch;
        oBezier.oPatches.pPoints = pPoints;
        oBezier.pPieces = pPieces + oRecord.nFirstPiece;
        oBezier.pNodes = pNodes + oRecord.nFirstNode;
        oBezier.pOrder = pOrder + oRecord.nFirstOrder;
        oBezier.nNodes = oRecord.nNodes;
        oBezier.nSize = oRecord.nSize;
        return oBezier;
    }
    // ---------------------------------------------------------------------
    // For a backend slow in double (the GPU): the same search over float
    // copies of the tree, the pieces and the points, with only the final
    // steps of Newton's method in double, to the CPU's tolerance.

    struct SBezierNodeF
    {
        float   anLow[ 3 ];
        float   anHigh[ 3 ];
        int     nLeft;
        int     nRight;
        int     nFirst;
        int     nCount;
    };

    struct SBezierPieceF
    {
        int     nPatch;
        float   anRange[ 4 ];
        float   anLow[ 3 ];
        float   anHigh[ 3 ];
        float   anCorners[ 4 ][ 3 ];
    };

        /// The float copies of a node and a piece, their boxes widened by a
        /// hair so float's rounding can't lose what double's box holds.
    RAY_HD_INLINE SBezierNodeF BezierNodeF( const SBezierNode &oNode, double nPad )
    {
        SBezierNodeF oOut;

        for ( int c = 0; c < 3; c++ )
        {
            oOut.anLow[ c ] = (float)( oNode.anLow[ c ] - nPad );
            oOut.anHigh[ c ] = (float)( oNode.anHigh[ c ] + nPad );
        }
        oOut.nLeft = oNode.nLeft;
        oOut.nRight = oNode.nRight;
        oOut.nFirst = oNode.nFirst;
        oOut.nCount = oNode.nCount;
        return oOut;
    }

    RAY_HD_INLINE SBezierPieceF BezierPieceF( const SBezierPiece &oPiece, double nPad )
    {
        SBezierPieceF oOut;

        oOut.nPatch = oPiece.nPatch;
        for ( int i = 0; i < 4; i++ )
            oOut.anRange[ i ] = (float)oPiece.anRange[ i ];
        for ( int c = 0; c < 3; c++ )
        {
            oOut.anLow[ c ] = (float)( oPiece.anLow[ c ] - nPad );
            oOut.anHigh[ c ] = (float)( oPiece.anHigh[ c ] + nPad );
            for ( int k = 0; k < 4; k++ )
                oOut.anCorners[ k ][ c ] = (float)oPiece.anCorners[ k ][ c ];
        }
        return oOut;
    }

        /// A backend's surface of patches with its float copies.
    struct SBezierFast
    {
        const SBezierPatch  *pPatches;
        const double        *pPoints;       // all the backend's points
        const float         *pPointsF;      // the same in float
        const SBezierPieceF *pPieces;
        const SBezierNodeF  *pNodes;
        const int           *pOrder;
        int                  nNodes;
        double               nSize;
    };

    RAY_HD_INLINE SBezierFast BezierFastOf( const SBezierRecord &oRecord, const SBezierPatch *pPatches, const double *pPoints,
                                            const float *pPointsF, const SBezierPieceF *pPieces, const SBezierNodeF *pNodes, const int *pOrder )
    {
        SBezierFast oBezier;

        oBezier.pPatches = pPatches + oRecord.nFirstPatch;
        oBezier.pPoints = pPoints;
        oBezier.pPointsF = pPointsF;
        oBezier.pPieces = pPieces + oRecord.nFirstPiece;
        oBezier.pNodes = pNodes + oRecord.nFirstNode;
        oBezier.pOrder = pOrder + oRecord.nFirstOrder;
        oBezier.nNodes = oRecord.nNodes;
        oBezier.nSize = oRecord.nSize;
        return oBezier;
    }

        /// A bicubic patch's point and tangents in float, its basis written
        /// out so every array stays in registers: a GPU's local memory is
        /// slow, and arrays sized for any degree and indexed by a degree
        /// known only when tracing go there (2026-alpha-0.38.4.25).
    template <class T>
    RAY_HD_INLINE void BezierEvaluateCubic( const T *pPoints, T u, T v, T anPoint[ 3 ], T anDu[ 3 ], T anDv[ 3 ] )
    {
        T su = (T)1.0 - u, sv = (T)1.0 - v;
        T anBU[ 4 ] = { su * su * su, (T)3.0 * u * su * su, (T)3.0 * u * u * su, u * u * u };
        T anDBU[ 4 ] = { (T)-3.0 * su * su, (T)3.0 * su * su - (T)6.0 * u * su, (T)6.0 * u * su - (T)3.0 * u * u, (T)3.0 * u * u };
        T anBV[ 4 ] = { sv * sv * sv, (T)3.0 * v * sv * sv, (T)3.0 * v * v * sv, v * v * v };
        T anDBV[ 4 ] = { (T)-3.0 * sv * sv, (T)3.0 * sv * sv - (T)6.0 * v * sv, (T)6.0 * v * sv - (T)3.0 * v * v, (T)3.0 * v * v };
        T anH[ 4 ] = { (T)0.0, (T)0.0, (T)0.0, (T)0.0 };
        T anHU[ 4 ] = { (T)0.0, (T)0.0, (T)0.0, (T)0.0 };
        T anHV[ 4 ] = { (T)0.0, (T)0.0, (T)0.0, (T)0.0 };

#ifdef __CUDACC__
#pragma unroll
#endif
        for ( int j = 0; j < 4; j++ )
        {
#ifdef __CUDACC__
#pragma unroll
#endif
            for ( int i = 0; i < 4; i++ )
            {
                const T *p = pPoints + ( ( ( j * 4 ) + i ) * 4 );
                T        nB = anBU[ i ] * anBV[ j ];
                T        nBU = anDBU[ i ] * anBV[ j ];
                T        nBV = anBU[ i ] * anDBV[ j ];

#ifdef __CUDACC__
#pragma unroll
#endif
                for ( int c = 0; c < 4; c++ )
                {
                    anH[ c ] += nB * p[ c ];
                    anHU[ c ] += nBU * p[ c ];
                    anHV[ c ] += nBV * p[ c ];
                }
            }
        }
        for ( int c = 0; c < 3; c++ )
        {
            anPoint[ c ] = anH[ c ] / anH[ 3 ];
            anDu[ c ] = ( anHU[ c ] - ( anPoint[ c ] * anHU[ 3 ] ) ) / anH[ 3 ];
            anDv[ c ] = ( anHV[ c ] - ( anPoint[ c ] * anHV[ 3 ] ) ) / anH[ 3 ];
        }
    }

        /// BezierEvaluate in double for the backends' fast tests only (the
        /// CPU's own tests keep BezierEvaluate's order).
    RAY_HD_INLINE void BezierEvaluateFastD( int nDegreeU, int nDegreeV, const double *pPoints, double u, double v, double anPoint[ 3 ],
                                            double anDu[ 3 ], double anDv[ 3 ] )
    {
        if ( nDegreeU == 3 && nDegreeV == 3 )
            BezierEvaluateCubic<double>( pPoints, u, v, anPoint, anDu, anDv );
        else
            BezierEvaluate<double>( nDegreeU, nDegreeV, pPoints, u, v, anPoint, anDu, anDv );
    }

        /// BezierEvaluate on float points.
    RAY_HD_INLINE void BezierEvaluateF( int nDegreeU, int nDegreeV, const float *pPoints, float u, float v, float anPoint[ 3 ], float anDu[ 3 ],
                                        float anDv[ 3 ] )
    {
        if ( nDegreeU == 3 && nDegreeV == 3 )
        {
            BezierEvaluateCubic<float>( pPoints, u, v, anPoint, anDu, anDv );
            return;
        }
        float anBU[ BEZIER_MAX_DEGREE + 1 ], anDBU[ BEZIER_MAX_DEGREE + 1 ];
        float anBV[ BEZIER_MAX_DEGREE + 1 ], anDBV[ BEZIER_MAX_DEGREE + 1 ];
        float anH[ 4 ] = { 0.0f, 0.0f, 0.0f, 0.0f };
        float anHU[ 4 ] = { 0.0f, 0.0f, 0.0f, 0.0f };
        float anHV[ 4 ] = { 0.0f, 0.0f, 0.0f, 0.0f };
        int   nRow = nDegreeU + 1;

        BezierBasis( nDegreeU, u, anBU, anDBU );
        BezierBasis( nDegreeV, v, anBV, anDBV );
        for ( int j = 0; j <= nDegreeV; j++ )
        {
            for ( int i = 0; i < nRow; i++ )
            {
                const float *p = pPoints + ( ( ( j * nRow ) + i ) * 4 );
                float        nB = anBU[ i ] * anBV[ j ];
                float        nBU = anDBU[ i ] * anBV[ j ];
                float        nBV = anBU[ i ] * anDBV[ j ];

                for ( int c = 0; c < 4; c++ )
                {
                    anH[ c ] += nB * p[ c ];
                    anHU[ c ] += nBU * p[ c ];
                    anHV[ c ] += nBV * p[ c ];
                }
            }
        }
        for ( int c = 0; c < 3; c++ )
        {
            anPoint[ c ] = anH[ c ] / anH[ 3 ];
            anDu[ c ] = ( anHU[ c ] - ( anPoint[ c ] * anHU[ 3 ] ) ) / anH[ 3 ];
            anDv[ c ] = ( anHV[ c ] - ( anPoint[ c ] * anHV[ 3 ] ) ) / anH[ 3 ];
        }
    }

    RAY_HD_INLINE bool BezierBoxStretchF( const float anLow[ 3 ], const float anHigh[ 3 ], const float anOrigin[ 3 ], const float anInverse[ 3 ],
                                          float &nIn, float &nOut )
    {
        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            float a = ( anLow[ nAxis ] - anOrigin[ nAxis ] ) * anInverse[ nAxis ];
            float b = ( anHigh[ nAxis ] - anOrigin[ nAxis ] ) * anInverse[ nAxis ];

            if ( a > b )
            {
                float nSwap = a;

                a = b;
                b = nSwap;
            }
            if ( a != a || b != b )
            {
                if ( anOrigin[ nAxis ] < anLow[ nAxis ] || anOrigin[ nAxis ] > anHigh[ nAxis ] )
                    return false;
                continue;
            }
            nIn = ( a > nIn ) ? a : nIn;
            nOut = ( b < nOut ) ? b : nOut;
            if ( nIn > nOut )
                return false;
        }
        return true;
    }

        /// A piece's test: CBezier::PieceHit's starts and Newton's method in
        /// float, then double steps to the CPU's tolerance.
    RAY_HD_INLINE bool BezierPieceHitFast( const SBezierFast &oBezier, const SBezierPieceF &oPiece, const double anOrigin[ 3 ],
                                           const double anDirection[ 3 ], const float anO[ 3 ], const float anD[ 3 ], double nLow, double nHigh,
                                           double &nT, double &u, double &v, bool bPolish = true )
    {
        const SBezierPatch &oPatch = oBezier.pPatches[ oPiece.nPatch ];
        const float        *pPointsF = oBezier.pPointsF + ( oPatch.nFirstPoint * 4 );
        float               anStarts[ 2 ][ 3 ];
        int                 nStarts = 0;
        const int           anTriangles[ 2 ][ 3 ] = { { 0, 1, 2 }, { 0, 2, 3 } };
        const float         anU[ 4 ] = { 0.0f, 1.0f, 1.0f, 0.0f };
        const float         anV[ 4 ] = { 0.0f, 0.0f, 1.0f, 1.0f };

        for ( int nTriangle = 0; nTriangle < 2 && nStarts == 0; nTriangle++ )
        {
            const int *anK = anTriangles[ nTriangle ];
            float      e1[ 3 ], e2[ 3 ], p[ 3 ], q[ 3 ], s[ 3 ];

            for ( int c = 0; c < 3; c++ )
            {
                e1[ c ] = oPiece.anCorners[ anK[ 1 ] ][ c ] - oPiece.anCorners[ anK[ 0 ] ][ c ];
                e2[ c ] = oPiece.anCorners[ anK[ 2 ] ][ c ] - oPiece.anCorners[ anK[ 0 ] ][ c ];
                s[ c ] = anO[ c ] - oPiece.anCorners[ anK[ 0 ] ][ c ];
            }
            BezierCross( anD, e2, p );

            float nDet = BezierDot( e1, p );

            if ( ! ( fabsf( nDet ) > 1e-30f ) )
                continue;

            float b = BezierDot( s, p ) / nDet;

            BezierCross( s, e1, q );

            float c = BezierDot( anD, q ) / nDet;
            float a = 1.0f - b - c;

            if ( a < -0.25f || b < -0.25f || c < -0.25f )
                continue;

            float su = ( a * anU[ anK[ 0 ] ] ) + ( b * anU[ anK[ 1 ] ] ) + ( c * anU[ anK[ 2 ] ] );
            float sv = ( a * anV[ anK[ 0 ] ] ) + ( b * anV[ anK[ 1 ] ] ) + ( c * anV[ anK[ 2 ] ] );

            anStarts[ nStarts ][ 0 ] = oPiece.anRange[ 0 ] + ( su * ( oPiece.anRange[ 2 ] - oPiece.anRange[ 0 ] ) );
            anStarts[ nStarts ][ 1 ] = oPiece.anRange[ 1 ] + ( sv * ( oPiece.anRange[ 3 ] - oPiece.anRange[ 1 ] ) );
            anStarts[ nStarts ][ 2 ] = BezierDot( e2, q ) / nDet;
            nStarts++;
        }
        if ( nStarts == 0 )
            return false;
        {
            float anMiddle[ 3 ];

            for ( int c = 0; c < 3; c++ )
                anMiddle[ c ] = 0.25f * ( oPiece.anCorners[ 0 ][ c ] + oPiece.anCorners[ 1 ][ c ] + oPiece.anCorners[ 2 ][ c ] +
                                          oPiece.anCorners[ 3 ][ c ] ) - anO[ c ];
            anStarts[ nStarts ][ 0 ] = 0.5f * ( oPiece.anRange[ 0 ] + oPiece.anRange[ 2 ] );
            anStarts[ nStarts ][ 1 ] = 0.5f * ( oPiece.anRange[ 1 ] + oPiece.anRange[ 3 ] );
            anStarts[ nStarts ][ 2 ] = BezierDot( anMiddle, anD );
            nStarts++;
        }

        double nScale = oBezier.nSize + fabs( anOrigin[ 0 ] ) + fabs( anOrigin[ 1 ] ) + fabs( anOrigin[ 2 ] );
        double nTolerance = 1e-11 * nScale;
        float  nNear = (float)( 4e-6 * nScale );       // as near as float's rounding allows

        for ( int nStart = 0; nStart < nStarts; nStart++ )
        {
            float uu = anStarts[ nStart ][ 0 ], vv = anStarts[ nStart ][ 1 ], tt = anStarts[ nStart ][ 2 ];
            bool  bNear = false;
            float nLast = 1e30f;
            int   nWorse = 0;

            for ( int nStep = 0; nStep < 16; nStep++ )
            {
                float anPoint[ 3 ], anDu[ 3 ], anDv[ 3 ], anF[ 3 ], anBack[ 3 ], anX[ 3 ];

                BezierEvaluateF( oPatch.nDegreeU, oPatch.nDegreeV, pPointsF, uu, vv, anPoint, anDu, anDv );
                for ( int c = 0; c < 3; c++ )
                {
                    anF[ c ] = ( anO[ c ] + ( tt * anD[ c ] ) ) - anPoint[ c ];
                    anBack[ c ] = -anD[ c ];
                }
                float nResidual = sqrtf( BezierDot( anF, anF ) );

                if ( nResidual <= nNear )
                {
                    bNear = true;
                    break;
                }
                nWorse = ( nResidual >= nLast ) ? nWorse + 1 : 0;
                if ( nWorse >= 3 )
                    break;
                nLast = nResidual;
                if ( ! BezierSolve3( anDu, anDv, anBack, anF, anX ) )
                    break;
                uu += anX[ 0 ];
                vv += anX[ 1 ];
                tt += anX[ 2 ];
                uu = ( uu < -0.5f ) ? -0.5f : ( uu > 1.5f ) ? 1.5f : uu;
                vv = ( vv < -0.5f ) ? -0.5f : ( vv > 1.5f ) ? 1.5f : vv;
            }
            if ( ! bNear )
                continue;
                // Clearly off the patch, or outside the stretch, even allowing
                // for float: no need to polish.
            if ( uu < -1e-3f || uu > 1.001f || vv < -1e-3f || vv > 1.001f )
                continue;
            if ( (double)tt < nLow - ( 4.0 * nNear ) || (double)tt > nHigh + ( 4.0 * nNear ) )
                continue;
                // Only the distance wanted, in float (a GPU's hit test): no
                // double steps, which a consumer GPU runs at a sliver of
                // float's speed (2026-alpha-0.38.4.25).
            if ( ! bPolish )
            {
                    // Two more of float's steps, to as near as float can come:
                    // a point left a few of float's widths off the surface
                    // would shadow itself.
                for ( int nStep = 0; nStep < 2; nStep++ )
                {
                    float anPoint[ 3 ], anDu[ 3 ], anDv[ 3 ], anF[ 3 ], anBack[ 3 ], anX[ 3 ];

                    BezierEvaluateF( oPatch.nDegreeU, oPatch.nDegreeV, pPointsF, uu, vv, anPoint, anDu, anDv );
                    for ( int c = 0; c < 3; c++ )
                    {
                        anF[ c ] = ( anO[ c ] + ( tt * anD[ c ] ) ) - anPoint[ c ];
                        anBack[ c ] = -anD[ c ];
                    }
                    if ( ! BezierSolve3( anDu, anDv, anBack, anF, anX ) )
                        break;
                    uu += anX[ 0 ];
                    vv += anX[ 1 ];
                    tt += anX[ 2 ];
                }
                if ( uu < -1e-6f || uu > 1.000001f || vv < -1e-6f || vv > 1.000001f || ! ( (double)tt > nLow && (double)tt < nHigh ) )
                    continue;
                nT = tt;
                u = ( uu < 0.0f ) ? 0.0 : ( uu > 1.0f ) ? 1.0 : uu;
                v = ( vv < 0.0f ) ? 0.0 : ( vv > 1.0f ) ? 1.0 : vv;
                return true;
            }

                // Polished in double.
            double u2 = uu, v2 = vv, t2 = tt;
            const double *pPoints = oBezier.pPoints + ( (size_t)oPatch.nFirstPoint * 4 );

            for ( int nStep = 0; nStep < 4; nStep++ )
            {
                double anPoint[ 3 ], anDu[ 3 ], anDv[ 3 ], anF[ 3 ], anBack[ 3 ], anX[ 3 ];

                BezierEvaluateFastD( oPatch.nDegreeU, oPatch.nDegreeV, pPoints, u2, v2, anPoint, anDu, anDv );
                for ( int c = 0; c < 3; c++ )
                {
                    anF[ c ] = ( anOrigin[ c ] + ( t2 * anDirection[ c ] ) ) - anPoint[ c ];
                    anBack[ c ] = -anDirection[ c ];
                }
                if ( sqrt( BezierDot( anF, anF ) ) <= nTolerance || ! BezierSolve3( anDu, anDv, anBack, anF, anX ) )
                    break;
                u2 += anX[ 0 ];
                v2 += anX[ 1 ];
                t2 += anX[ 2 ];
            }
            if ( u2 < -1e-9 || u2 > 1.0 + 1e-9 || v2 < -1e-9 || v2 > 1.0 + 1e-9 )
                continue;
            if ( ! ( t2 > nLow && t2 < nHigh ) )
                continue;
            nT = t2;
            u = ( u2 < 0.0 ) ? 0.0 : ( u2 > 1.0 ) ? 1.0 : u2;
            v = ( v2 < 0.0 ) ? 0.0 : ( v2 > 1.0 ) ? 1.0 : v2;
            return true;
        }
        return false;
    }

        /// BezierHit over the float copies.
    RAY_HD_INLINE bool BezierHitFast( const SBezierFast &oBezier, const double anOrigin[ 3 ], const double anDirection[ 3 ], double nLow,
                                      double nHigh, double &nT, int &nPatch, double &nU, double &nV, bool bPolish = true )
    {
        float  anO[ 3 ], anD[ 3 ], anInverse[ 3 ];
        double nBest = nHigh;
        int    nBestPatch = -1;
        double nBestU = 0.0, nBestV = 0.0;
        float  nFrom = (float)nLow;

        if ( oBezier.nNodes <= 0 )
            return false;
        for ( int c = 0; c < 3; c++ )
        {
            anO[ c ] = (float)anOrigin[ c ];
            anD[ c ] = (float)anDirection[ c ];
            anInverse[ c ] = 1.0f / anD[ c ];
        }

        int anStack[ BEZIER_STACK ];
        int nTop = 0;

        anStack[ nTop++ ] = 0;
        while ( nTop > 0 )
        {
            const SBezierNodeF &oNode = oBezier.pNodes[ anStack[ --nTop ] ];
            float               nTo = (float)nBest * 1.0001f + 1e-6f;
            float               nIn = nFrom, nOut = nTo;

            if ( ! BezierBoxStretchF( oNode.anLow, oNode.anHigh, anO, anInverse, nIn, nOut ) )
                continue;
            if ( oNode.nLeft >= 0 )
            {
                const SBezierNodeF &oLeft = oBezier.pNodes[ oNode.nLeft ];
                const SBezierNodeF &oRight = oBezier.pNodes[ oNode.nRight ];
                float               nLeftIn = nFrom, nLeftOut = nTo, nRightIn = nFrom, nRightOut = nTo;
                bool                bLeft = BezierBoxStretchF( oLeft.anLow, oLeft.anHigh, anO, anInverse, nLeftIn, nLeftOut );
                bool                bRight = BezierBoxStretchF( oRight.anLow, oRight.anHigh, anO, anInverse, nRightIn, nRightOut );

                if ( nTop + 2 > BEZIER_STACK )
                    continue;
                if ( bLeft && bRight )
                {
                    anStack[ nTop++ ] = ( nLeftIn <= nRightIn ) ? oNode.nRight : oNode.nLeft;
                    anStack[ nTop++ ] = ( nLeftIn <= nRightIn ) ? oNode.nLeft : oNode.nRight;
                }
                else if ( bLeft )
                    anStack[ nTop++ ] = oNode.nLeft;
                else if ( bRight )
                    anStack[ nTop++ ] = oNode.nRight;
                continue;
            }
            for ( int n = oNode.nFirst; n < oNode.nFirst + oNode.nCount; n++ )
            {
                const SBezierPieceF &oPiece = oBezier.pPieces[ oBezier.pOrder[ n ] ];
                float                nPieceIn = nFrom, nPieceOut = nTo;
                double               t, u, v;

                if ( ! BezierBoxStretchF( oPiece.anLow, oPiece.anHigh, anO, anInverse, nPieceIn, nPieceOut ) )
                    continue;
                if ( BezierPieceHitFast( oBezier, oPiece, anOrigin, anDirection, anO, anD, nLow, nBest, t, u, v, bPolish ) )
                {
                    nBest = t;
                    nBestPatch = oPiece.nPatch;
                    nBestU = u;
                    nBestV = v;
                }
            }
        }
        if ( nBestPatch < 0 )
            return false;
        nT = nBest;
        nPatch = nBestPatch;
        nU = nBestU;
        nV = nBestV;
        return true;
    }

        /// BezierLocate over the float copies: Gauss-Newton in float, then
        /// two steps in double; it stops at the first piece that holds the
        /// point.
    RAY_HD_INLINE bool BezierLocateFast( const SBezierFast &oBezier, const double anPoint[ 3 ], int &nPatch, double &u, double &v )
    {
        double nBest = 1e-3 * oBezier.nSize;
        bool   bFound = false;
        float  nRoom = (float)( 1e-4 * oBezier.nSize );
        float  nClose = (float)( 4e-6 * oBezier.nSize );
        float  anP[ 3 ] = { (float)anPoint[ 0 ], (float)anPoint[ 1 ], (float)anPoint[ 2 ] };
        int    anStack[ BEZIER_STACK ];
        int    nTop = 0;

        if ( oBezier.nNodes <= 0 )
            return false;
        anStack[ nTop++ ] = 0;
        while ( nTop > 0 )
        {
            const SBezierNodeF &oNode = oBezier.pNodes[ anStack[ --nTop ] ];
            bool                bInside = true;

            for ( int c = 0; c < 3; c++ )
            {
                if ( anP[ c ] < oNode.anLow[ c ] - nRoom || anP[ c ] > oNode.anHigh[ c ] + nRoom )
                    bInside = false;
            }
            if ( ! bInside )
                continue;
            if ( oNode.nLeft >= 0 )
            {
                if ( nTop + 2 <= BEZIER_STACK )
                {
                    anStack[ nTop++ ] = oNode.nRight;
                    anStack[ nTop++ ] = oNode.nLeft;
                }
                continue;
            }
            for ( int n = oNode.nFirst; n < oNode.nFirst + oNode.nCount; n++ )
            {
                const SBezierPieceF &oPiece = oBezier.pPieces[ oBezier.pOrder[ n ] ];
                const SBezierPatch  &oPatch = oBezier.pPatches[ oPiece.nPatch ];
                bool                 bInPiece = true;

                for ( int c = 0; c < 3; c++ )
                {
                    if ( anP[ c ] < oPiece.anLow[ c ] - nRoom || anP[ c ] > oPiece.anHigh[ c ] + nRoom )
                        bInPiece = false;
                }
                if ( ! bInPiece )
                    continue;

                float fu = 0.5f * ( oPiece.anRange[ 0 ] + oPiece.anRange[ 2 ] );
                float fv = 0.5f * ( oPiece.anRange[ 1 ] + oPiece.anRange[ 3 ] );

                for ( int nStep = 0; nStep < 25; nStep++ )
                {
                    float anS[ 3 ], anDu[ 3 ], anDv[ 3 ], anF[ 3 ];

                    BezierEvaluateF( oPatch.nDegreeU, oPatch.nDegreeV, oBezier.pPointsF + ( oPatch.nFirstPoint * 4 ), fu, fv, anS, anDu, anDv );
                    for ( int c = 0; c < 3; c++ )
                        anF[ c ] = anS[ c ] - anP[ c ];
                    if ( sqrtf( BezierDot( anF, anF ) ) <= nClose )
                        break;

                    float a = BezierDot( anDu, anDu ), b = BezierDot( anDu, anDv ), d = BezierDot( anDv, anDv );
                    float ru = -BezierDot( anDu, anF ), rv = -BezierDot( anDv, anF );
                    float nDet = ( a * d ) - ( b * b );

                    if ( ! ( fabsf( nDet ) > 1e-30f ) )
                        break;
                    fu += ( ( d * ru ) - ( b * rv ) ) / nDet;
                    fv += ( ( a * rv ) - ( b * ru ) ) / nDet;
                    fu = ( fu < 0.0f ) ? 0.0f : ( fu > 1.0f ) ? 1.0f : fu;
                    fv = ( fv < 0.0f ) ? 0.0f : ( fv > 1.0f ) ? 1.0f : fv;
                }

                const double *pPoints = oBezier.pPoints + ( (size_t)oPatch.nFirstPoint * 4 );
                double        uu = fu, vv = fv, nDistance = 1e300;

                for ( int nStep = 0; nStep < 3; nStep++ )
                {
                    double anS[ 3 ], anDu[ 3 ], anDv[ 3 ], anF[ 3 ];

                    BezierEvaluateFastD( oPatch.nDegreeU, oPatch.nDegreeV, pPoints, uu, vv, anS, anDu, anDv );
                    for ( int c = 0; c < 3; c++ )
                        anF[ c ] = anS[ c ] - anPoint[ c ];
                    nDistance = sqrt( BezierDot( anF, anF ) );
                    if ( nStep == 2 || nDistance <= 1e-12 * oBezier.nSize )
                        break;

                    double a = BezierDot( anDu, anDu ), b = BezierDot( anDu, anDv ), d = BezierDot( anDv, anDv );
                    double ru = -BezierDot( anDu, anF ), rv = -BezierDot( anDv, anF );
                    double nDet = ( a * d ) - ( b * b );

                    if ( ! ( fabs( nDet ) > 1e-30 ) )
                        break;
                    uu += ( ( d * ru ) - ( b * rv ) ) / nDet;
                    vv += ( ( a * rv ) - ( b * ru ) ) / nDet;
                    uu = ( uu < 0.0 ) ? 0.0 : ( uu > 1.0 ) ? 1.0 : uu;
                    vv = ( vv < 0.0 ) ? 0.0 : ( vv > 1.0 ) ? 1.0 : vv;
                }
                if ( nDistance < nBest )
                {
                    nBest = nDistance;
                    nPatch = oPiece.nPatch;
                    u = uu;
                    v = vv;
                    bFound = true;
                    if ( nDistance <= 1e-9 * oBezier.nSize )
                        return true;
                }
            }
        }
        return bFound;
    }
}

#endif // RAY_SHARED_BEZIER_H
