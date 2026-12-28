/*************************************************************************
*   CCurves                                                              *
*                                                                        *
*   Strands of hair, fur, grass or wire. See Curves.h.                   *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

    #include "Globals.h"

#include "Curves.h"
#include "Motion.h"
#include "Parallel.h"
#include "SceneJson.h"
#include "SharedCurves.h"
#include "Decompress.h"

#include <algorithm>
#include <functional>
#include <mutex>
#include <math.h>
#include <stdlib.h>
#include <string.h>


DYNAMIC_IMPLEMENTS( CCurves, "curves" );

namespace
{
    const int   MAX_DEPTH = 8;          // halvings of a segment, at most
    const int   TREE_DEPTH = 2;         // of those, done when the tree is built
    const int   MOST_POINTS = 1000000;  // a strand's, so a part can say which piece it is of
    const double FLATNESS = 0.05;       // how straight a piece is taken to be, in widths

    const char *const s_astrBasis[] = { "catmull-rom", "bspline", "bezier", "linear" };

        // Halves a Bezier curve of four numbers a point (de Casteljau).
    void Halve( const double anIn[ 4 ][ 4 ], double anFirst[ 4 ][ 4 ], double anSecond[ 4 ][ 4 ] )
    {
        for ( int c = 0; c < 4; c++ )
        {
            double a = 0.5 * ( anIn[ 0 ][ c ] + anIn[ 1 ][ c ] );
            double b = 0.5 * ( anIn[ 1 ][ c ] + anIn[ 2 ][ c ] );
            double d = 0.5 * ( anIn[ 2 ][ c ] + anIn[ 3 ][ c ] );
            double e = 0.5 * ( a + b );
            double f = 0.5 * ( b + d );
            double g = 0.5 * ( e + f );

            anFirst[ 0 ][ c ] = anIn[ 0 ][ c ];
            anFirst[ 1 ][ c ] = a;
            anFirst[ 2 ][ c ] = e;
            anFirst[ 3 ][ c ] = g;
            anSecond[ 0 ][ c ] = g;
            anSecond[ 1 ][ c ] = f;
            anSecond[ 2 ][ c ] = d;
            anSecond[ 3 ][ c ] = anIn[ 3 ][ c ];
        }
    }

        // How many times a curve must be halved before each piece is within
        // nTolerance of its chord (as pbrt bounds it, from the second
        // differences of the control points), counted in a loop so every
        // platform agrees.
    int Halvings( const double anBezier[ 4 ][ 4 ], double nTolerance, int nMost )
    {
        double nBend = 0.0;
        int    nDepth = 0;

        for ( int i = 0; i < 2; i++ )
        {
            for ( int c = 0; c < 3; c++ )
            {
                double nSecond = ABS( anBezier[ i ][ c ] - ( 2.0 * anBezier[ i + 1 ][ c ] ) + anBezier[ i + 2 ][ c ] );

                nBend = ( nSecond > nBend ) ? nSecond : nBend;
            }
        }
        nBend *= 1.0606601717798212;        // sqrt( 2 ) * 6 / 8
        while ( nBend > nTolerance && nDepth < nMost )
        {
            nBend *= 0.25;
            nDepth++;
        }
        return nDepth;
    }

        // A ray's search through the strands: the ray's frame (it runs down
        // the frame's z from the origin), what it is looking for and the
        // nearest hit so far.
    struct SSearch
    {
        double  anOrigin[ 3 ];
        double  anX[ 3 ];
        double  anY[ 3 ];
        double  anZ[ 3 ];
        double  nLow;
        double  nBest;
        bool    bFlat;
        bool    bLeaving;           // the ray starts on a strand of this object
        bool    bThrough;           // only where the ray enters a round strand counts
        bool    bHit;
        double  nAlong;
        double  nAcross;
        int     nSegment;
    };

        // The straight tapered piece from anFrom to anTo (in the ray's
        // frame), covering nFrom to nTo of its segment's parameter.
        // A round piece ends at the planes through its end points square to
        // the curve there (anStart, anEnd), which the piece before and the
        // piece after share, so the tube has neither a gap nor an overlap at
        // a bend: a mitre joint.
    void StraightPiece( const double anFrom[ 4 ], const double anTo[ 4 ], const double anStart[ 3 ], const double anEnd[ 3 ],
                        double nFrom, double nTo, int nEnds, int nSegment, SSearch &oSearch )
    {
        double anAxis[ 3 ] = { anTo[ 0 ] - anFrom[ 0 ], anTo[ 1 ] - anFrom[ 1 ], anTo[ 2 ] - anFrom[ 2 ] };
        double nRadiusFrom = ( anFrom[ 3 ] > 0.0 ) ? anFrom[ 3 ] : 0.0;
        double nRadiusTo = ( anTo[ 3 ] > 0.0 ) ? anTo[ 3 ] : 0.0;
        double nTaper = nRadiusTo - nRadiusFrom;
        double nWidest = ( nRadiusFrom > nRadiusTo ) ? nRadiusFrom : nRadiusTo;

        if ( oSearch.bFlat )
        {
                // A ribbon facing the ray: the ray passes within the
                // strand's radius of its axis, seen down the ray.
            double nLength2 = ( anAxis[ 0 ] * anAxis[ 0 ] ) + ( anAxis[ 1 ] * anAxis[ 1 ] );
            double nWhere = 0.5;
            double nOver = 1.0;

            if ( nLength2 > 0.0 )
            {
                nWhere = -( ( anFrom[ 0 ] * anAxis[ 0 ] ) + ( anFrom[ 1 ] * anAxis[ 1 ] ) ) / nLength2;
                nOver = nWidest / sqrt( nLength2 );
                nOver = ( nOver > 1.0 ) ? 1.0 : nOver;
            }
                // Pieces overlap a little inside a strand, so a bend leaves
                // no gap; a strand's own ends are cut square.
            if ( nWhere < ( ( nEnds & 1 ) ? 0.0 : -nOver ) || nWhere > ( ( nEnds & 2 ) ? 1.0 : 1.0 + nOver ) )
                return;
            nWhere = ( nWhere < 0.0 ) ? 0.0 : ( nWhere > 1.0 ) ? 1.0 : nWhere;

            double nX = anFrom[ 0 ] + ( nWhere * anAxis[ 0 ] );
            double nY = anFrom[ 1 ] + ( nWhere * anAxis[ 1 ] );
            double nRadius = nRadiusFrom + ( nTaper * nWhere );
            double nAt = anFrom[ 2 ] + ( nWhere * anAxis[ 2 ] );

            if ( ! ( nRadius > 0.0 ) || ( ( nX * nX ) + ( nY * nY ) ) > ( nRadius * nRadius ) )
                return;
                // A ribbon turns to face every ray, so a ray leaving one
                // would meet it again at once: it skips what is within the
                // strand's own radius.
            if ( ! ( nAt > ( oSearch.bLeaving ? oSearch.nLow + nRadius : oSearch.nLow ) ) || ! ( nAt < oSearch.nBest ) )
                return;

            double nAcross = 0.0;

            if ( nLength2 > 0.0 )
                nAcross = ( ( anAxis[ 1 ] * nX ) - ( anAxis[ 0 ] * nY ) ) / ( sqrt( nLength2 ) * nRadius );
            nAcross = ( nAcross < -1.0 ) ? -1.0 : ( nAcross > 1.0 ) ? 1.0 : nAcross;
            oSearch.bHit = true;
            oSearch.nBest = nAt;
            oSearch.nAlong = nFrom + ( nWhere * ( nTo - nFrom ) );
            oSearch.nAcross = nAcross;
            oSearch.nSegment = nSegment;
            return;
        }

            // A tube: the cone about the axis whose radius runs from one
            // end's to the other's. At the ray's distance s the point is
            // ( 0, 0, s ); along the axis it is at nAlong0 + nAlong1 s (0 at
            // one end, 1 at the other), where the radius is nRadius0 +
            // nRadius1 s, and it is on the cone where its distance from the
            // axis is that radius: a quadratic in s.
        double nLength2 = ( anAxis[ 0 ] * anAxis[ 0 ] ) + ( anAxis[ 1 ] * anAxis[ 1 ] ) + ( anAxis[ 2 ] * anAxis[ 2 ] );

        if ( ! ( nLength2 > 0.0 ) || ! ( nWidest > 0.0 ) )
            return;

        double nAlong0 = -( ( anFrom[ 0 ] * anAxis[ 0 ] ) + ( anFrom[ 1 ] * anAxis[ 1 ] ) + ( anFrom[ 2 ] * anAxis[ 2 ] ) ) / nLength2;
        double nAlong1 = anAxis[ 2 ] / nLength2;
        double nRadius0 = nRadiusFrom + ( nTaper * nAlong0 );
        double nRadius1 = nTaper * nAlong1;
        double nA = 1.0 - ( nLength2 * nAlong1 * nAlong1 ) - ( nRadius1 * nRadius1 );
        double nHalfB = -anFrom[ 2 ] - ( nLength2 * nAlong0 * nAlong1 ) - ( nRadius0 * nRadius1 );
        double nC = ( anFrom[ 0 ] * anFrom[ 0 ] ) + ( anFrom[ 1 ] * anFrom[ 1 ] ) + ( anFrom[ 2 ] * anFrom[ 2 ] ) -
                    ( nLength2 * nAlong0 * nAlong0 ) - ( nRadius0 * nRadius0 );
        double anRoots[ 2 ];
        int    nRoots = 0;

        if ( ABS( nA ) < 1e-12 )
        {
                // The ray runs along the cone's side: one crossing.
            if ( nHalfB != 0.0 )
                anRoots[ nRoots++ ] = -nC / ( 2.0 * nHalfB );
        }
        else
        {
            double nInside = ( nHalfB * nHalfB ) - ( nA * nC );

            if ( nInside < 0.0 )
                return;

            double nRoot = sqrt( nInside );
            double nFirst = ( -nHalfB - nRoot ) / nA;
            double nSecond = ( -nHalfB + nRoot ) / nA;

            anRoots[ 0 ] = ( nFirst < nSecond ) ? nFirst : nSecond;
            anRoots[ 1 ] = ( nFirst < nSecond ) ? nSecond : nFirst;
            nRoots = 2;
        }

        const double *anFirstPlane = ( ( ( anStart[ 0 ] * anAxis[ 0 ] ) + ( anStart[ 1 ] * anAxis[ 1 ] ) + ( anStart[ 2 ] * anAxis[ 2 ] ) ) > 0.0 ) ? anStart : anAxis;
        const double *anLastPlane = ( ( ( anEnd[ 0 ] * anAxis[ 0 ] ) + ( anEnd[ 1 ] * anAxis[ 1 ] ) + ( anEnd[ 2 ] * anAxis[ 2 ] ) ) > 0.0 ) ? anEnd : anAxis;

        for ( int n = 0; n < nRoots; n++ )
        {
            double nAt = anRoots[ n ];
            double nWhere = nAlong0 + ( nAlong1 * nAt );
            double nRadius = nRadius0 + ( nRadius1 * nAt );

            if ( ! ( nAt > oSearch.nLow ) || ! ( nAt < oSearch.nBest ) )
                continue;
            if ( ! ( nRadius > 0.0 ) )
                continue;       // the cone's other half, past its tip
                // A ray leaving the tube starts on it, and a joint's two
                // pieces meet only to within a hair: it skips that hair.
            if ( oSearch.bLeaving && nAt < oSearch.nLow + ( 0.05 * nRadius ) )
                continue;
                // Leaving the strand: its distance from the axis, less the
                // radius there, is growing.
            if ( oSearch.bThrough && ! ( ( ( nA * nAt ) + nHalfB ) < 0.0 ) )
                continue;
            if ( ( ( -anFrom[ 0 ] * anFirstPlane[ 0 ] ) + ( -anFrom[ 1 ] * anFirstPlane[ 1 ] ) + ( ( nAt - anFrom[ 2 ] ) * anFirstPlane[ 2 ] ) ) < 0.0 )
                continue;
            if ( ( ( -anTo[ 0 ] * anLastPlane[ 0 ] ) + ( -anTo[ 1 ] * anLastPlane[ 1 ] ) + ( ( nAt - anTo[ 2 ] ) * anLastPlane[ 2 ] ) ) > 0.0 )
                continue;
            nWhere = ( nWhere < 0.0 ) ? 0.0 : ( nWhere > 1.0 ) ? 1.0 : nWhere;
            oSearch.bHit = true;
            oSearch.nBest = nAt;
            oSearch.nAlong = nFrom + ( nWhere * ( nTo - nFrom ) );
            oSearch.nAcross = 0.0;
            oSearch.nSegment = nSegment;
            return;
        }
    }

        // Whether the ray can't touch a Bezier piece in its frame.
    bool Misses( const double anPoints[ 4 ][ 4 ], const SSearch &oSearch )
    {
        double nWidest = 0.0;

        for ( int i = 0; i < 4; i++ )
            nWidest = ( anPoints[ i ][ 3 ] > nWidest ) ? anPoints[ i ][ 3 ] : nWidest;
        for ( int c = 0; c < 3; c++ )
        {
            double nLowest = anPoints[ 0 ][ c ], nHighest = anPoints[ 0 ][ c ];

            for ( int i = 1; i < 4; i++ )
            {
                nLowest = ( anPoints[ i ][ c ] < nLowest ) ? anPoints[ i ][ c ] : nLowest;
                nHighest = ( anPoints[ i ][ c ] > nHighest ) ? anPoints[ i ][ c ] : nHighest;
            }
            if ( c < 2 )
            {
                if ( ( nLowest - nWidest ) > 0.0 || ( nHighest + nWidest ) < 0.0 )
                    return true;
            }
            else if ( ( nHighest + nWidest ) < oSearch.nLow || ( nLowest - nWidest ) > oSearch.nBest )
                return true;
        }
        return false;
    }

        // A Bezier piece in the ray's frame: dropped if the ray can't touch
        // it, halved while it still bends, then solved as a straight piece.
    void CurvedPiece( const double anPoints[ 4 ][ 4 ], const double anStart[ 3 ], const double anEnd[ 3 ], double nFrom, double nTo,
                      int nDepth, int nEnds, int nSegment, SSearch &oSearch )
    {
        if ( Misses( anPoints, oSearch ) )
            return;
        if ( nDepth <= 0 )
        {
            StraightPiece( anPoints[ 0 ], anPoints[ 3 ], anStart, anEnd, nFrom, nTo, nEnds, nSegment, oSearch );
            return;
        }

        double anFirst[ 4 ][ 4 ], anSecond[ 4 ][ 4 ];
        double nMiddle = 0.5 * ( nFrom + nTo );

        Halve( anPoints, anFirst, anSecond );

            // The curve's direction where the halves meet.
        double anMiddle[ 3 ];

        for ( int c = 0; c < 3; c++ )
            anMiddle[ c ] = anSecond[ 1 ][ c ] - anFirst[ 2 ][ c ];
        if ( anMiddle[ 0 ] == 0.0 && anMiddle[ 1 ] == 0.0 && anMiddle[ 2 ] == 0.0 )
        {
            for ( int c = 0; c < 3; c++ )
                anMiddle[ c ] = anPoints[ 3 ][ c ] - anPoints[ 0 ][ c ];
        }
        CurvedPiece( anFirst, anStart, anMiddle, nFrom, nMiddle, nDepth - 1, nEnds & 1, nSegment, oSearch );
        CurvedPiece( anSecond, anMiddle, anEnd, nMiddle, nTo, nDepth - 1, nEnds & 2, nSegment, oSearch );
    }

    void Normalize( double anVector[ 3 ] ) { RayShared::CurveUnit<double>( anVector ); }
    void SquareTo( const double anAxis[ 3 ], double anOut[ 3 ] ) { RayShared::CurveSquareTo<double>( anAxis, anOut ); }
}


BOOL CCurves::ReadWidth( const IASLib::CJsonNode &oNode, double &nRoot, double &nTip )
{
    if ( oNode.isNumber() )
        nRoot = nTip = oNode.doubleValue();
    else if ( oNode.isArray() && oNode.size() == 2 && oNode.get( 0 )->isNumber() && oNode.get( 1 )->isNumber() )
    {
        nRoot = oNode.get( 0 )->doubleValue();
        nTip = oNode.get( 1 )->doubleValue();
    }
    else
        return RayJson::Fail( "must be a number, or [root, tip]" );
    if ( ! ( nRoot >= 0.0 && nTip >= 0.0 ) || ! ( ( nRoot + nTip ) > 0.0 ) )
        return RayJson::Fail( "must be more than 0 (the root or the tip may be 0)" );
    return TRUE;
}

void CCurves::WriteWidth( IASLib::CObjectNode &oNode, double nRoot, double nTip )
{
    if ( nRoot == nTip )
        oNode.put( "width", RayJson::Rounded( nRoot ) );
    else
        oNode.putArray( "width" )->add( RayJson::Rounded( nRoot ) )->add( RayJson::Rounded( nTip ) );
}

CCurves::CCurves( void ) :
    m_nBasis( BASIS_CATMULL_ROM ),
    m_bFlat( FALSE ),
    m_bThrough( FALSE ),
    m_nRootWidth( 0.01 ),
    m_nTipWidth( 0.01 )
{
    Prepare();
}

CCurves::~CCurves( void )
{
}

BOOL CCurves::SetStrands( const std::vector<SStrand> &aoStrands, int nBasis, BOOL bFlat, double nRootWidth, double nTipWidth )
{
    m_aoStrands = aoStrands;
    m_nBasis = nBasis;
    m_bFlat = bFlat;
    m_nRootWidth = nRootWidth;
    m_nTipWidth = nTipWidth;
    return Prepare();
}

void CCurves::Evaluate( const SSegment &oSegment, double nAt, double anPoint[ 4 ], double anSlope[ 4 ] )
{
    RayShared::CurvePoint<double>( &oSegment.anPoints[ 0 ][ 0 ], nAt, anPoint, anSlope );
}

    // The direction a Bezier curve leaves its first point in (bEnd: reaches
    // its last in), unit length: toward the next point that isn't on it.
static void EndDirection( const double anPoints[ 4 ][ 4 ], BOOL bEnd, double anOut[ 3 ] )
{
    for ( int nStep = 1; nStep < 4; nStep++ )
    {
        const double *anA = bEnd ? anPoints[ 3 - nStep ] : anPoints[ 0 ];
        const double *anB = bEnd ? anPoints[ 3 ] : anPoints[ nStep ];
        double        nLength2 = 0.0;

        for ( int c = 0; c < 3; c++ )
        {
            anOut[ c ] = anB[ c ] - anA[ c ];
            nLength2 += anOut[ c ] * anOut[ c ];
        }
        if ( nLength2 > 0.0 )
        {
            Normalize( anOut );
            return;
        }
    }
    anOut[ 0 ] = 0.0;
    anOut[ 1 ] = 1.0;
    anOut[ 2 ] = 0.0;
}

    // A part of a piece: halved as its path says (1, then a bit a halving, 0
    // for the first half).
static void Part( const double anPiece[ 4 ][ 4 ], int nPath, double anPart[ 4 ][ 4 ] )
{
    int nLevel = 0;

    while ( ( nPath >> ( nLevel + 1 ) ) != 0 )
        nLevel++;
    memcpy( anPart, anPiece, sizeof( double ) * 16 );
    while ( nLevel-- > 0 )
    {
        double anFirst[ 4 ][ 4 ], anSecond[ 4 ][ 4 ];

        Halve( anPart, anFirst, anSecond );
        memcpy( anPart, ( ( nPath >> nLevel ) & 1 ) ? anSecond : anFirst, sizeof( double ) * 16 );
    }
}

    // The stretch of its piece's parameter a part covers.
static void Stretch( int nPath, double &nFrom, double &nTo )
{
    int nLevel = 0;

    while ( ( nPath >> ( nLevel + 1 ) ) != 0 )
        nLevel++;
    nFrom = (double)( nPath - ( 1 << nLevel ) ) / ( 1 << nLevel );
    nTo = (double)( nPath - ( 1 << nLevel ) + 1 ) / ( 1 << nLevel );
}

    // Bit 0: the part starts its strand; bit 1: it ends it.
static int EndBits( int nPath, int nPiece, int nPieces )
{
    BOOL bFirst = ( ( nPath & ( nPath - 1 ) ) == 0 ) ? TRUE : FALSE;
    BOOL bLast = ( ( nPath & ( nPath + 1 ) ) == 0 ) ? TRUE : FALSE;

    return ( ( bFirst && nPiece == 0 ) ? 1 : 0 ) | ( ( bLast && nPiece == nPieces - 1 ) ? 2 : 0 );
}

void CCurves::PartEnds( size_t nStrand, int nPiece, const double anPiece[ 4 ][ 4 ], int nPath, double anStart[ 3 ], double anEnd[ 3 ] ) const
{
    double  anPart[ 4 ][ 4 ];
    int     nLevel = 0;

    while ( ( nPath >> ( nLevel + 1 ) ) != 0 )
        nLevel++;
    EndsOf( nStrand, nPiece, anPiece, anStart, anEnd );
    memcpy( anPart, anPiece, sizeof( anPart ) );
    while ( nLevel-- > 0 )
    {
        double  anFirst[ 4 ][ 4 ], anSecond[ 4 ][ 4 ];
        BOOL    bSecond = ( ( nPath >> nLevel ) & 1 ) ? TRUE : FALSE;

        Halve( anPart, anFirst, anSecond );
        EndDirection( anSecond, FALSE, bSecond ? anStart : anEnd );
        memcpy( anPart, bSecond ? anSecond : anFirst, sizeof( anPart ) );
    }
}

size_t CCurves::StrandOf( size_t nSegment ) const
{
    if ( Tree()->oStore.nPoints )
        return nSegment / (size_t)( Tree()->oStore.nPoints - 1 );
    return (size_t)( std::upper_bound( Tree()->oStore.anFirst.begin(), Tree()->oStore.anFirst.end(), (uint32_t)nSegment ) - Tree()->oStore.anFirst.begin() ) - 1;
}

void CCurves::StrandPoint( size_t nStrand, int nPoint, double anPoint[ 4 ] ) const
{
    if ( Tree()->oStore.nPoints )
    {
        const double *anAt = &Tree()->oStore.anGrown[ ( ( nStrand * (size_t)Tree()->oStore.nPoints ) + (size_t)nPoint ) * 3 ];

        for ( int c = 0; c < 3; c++ )
            anPoint[ c ] = anAt[ c ];
        anPoint[ 3 ] = 0.5 * ( Tree()->nRootWidth + ( ( Tree()->nTipWidth - Tree()->nRootWidth ) * nPoint / ( Tree()->oStore.nPoints - 1 ) ) );
        return;
    }

        // A strand has a point more than it has pieces, or for Bezier
        // curves than three times as many.
    size_t          nFirst = ( (size_t)Tree()->oStore.anFirst[ nStrand ] * ( ( m_nBasis == BASIS_BEZIER ) ? 3 : 1 ) ) + nStrand;
    const double   *anAt = &Tree()->oStore.anWide[ ( nFirst + (size_t)nPoint ) * 4 ];

    for ( int c = 0; c < 4; c++ )
        anPoint[ c ] = anAt[ c ];
}

void CCurves::PieceOf( size_t nStrand, int nPiece, double anBezier[ 4 ][ 4 ] ) const
{
    if ( m_nBasis == BASIS_BEZIER )
    {
        for ( int i = 0; i < 4; i++ )
            StrandPoint( nStrand, ( nPiece * 3 ) + i, anBezier[ i ] );
    }
    else if ( m_nBasis == BASIS_LINEAR )
    {
        double anA[ 4 ], anB[ 4 ];

        StrandPoint( nStrand, nPiece, anA );
        StrandPoint( nStrand, nPiece + 1, anB );
        for ( int c = 0; c < 4; c++ )
        {
            anBezier[ 0 ][ c ] = anA[ c ];
            anBezier[ 1 ][ c ] = anA[ c ] + ( ( anB[ c ] - anA[ c ] ) / 3.0 );
            anBezier[ 2 ][ c ] = anA[ c ] + ( ( anB[ c ] - anA[ c ] ) * 2.0 / 3.0 );
            anBezier[ 3 ][ c ] = anB[ c ];
        }
    }
    else
    {
            // A spline: a point is added before the first and after the
            // last (each end's neighbor mirrored through it), so the curve
            // runs from the first point to the last.
        int    nPieces = PiecesOf( nStrand );
        double anP[ 4 ][ 4 ];

        StrandPoint( nStrand, nPiece, anP[ 1 ] );
        StrandPoint( nStrand, nPiece + 1, anP[ 2 ] );
        if ( nPiece > 0 )
            StrandPoint( nStrand, nPiece - 1, anP[ 0 ] );
        if ( nPiece + 1 < nPieces )
            StrandPoint( nStrand, nPiece + 2, anP[ 3 ] );
        for ( int c = 0; c < 4; c++ )
        {
            if ( nPiece == 0 )
                anP[ 0 ][ c ] = ( 2.0 * anP[ 1 ][ c ] ) - anP[ 2 ][ c ];
            if ( nPiece + 1 == nPieces )
                anP[ 3 ][ c ] = ( 2.0 * anP[ 2 ][ c ] ) - anP[ 1 ][ c ];

            double a = anP[ 0 ][ c ], b = anP[ 1 ][ c ], d = anP[ 2 ][ c ], e = anP[ 3 ][ c ];

            if ( m_nBasis == BASIS_BSPLINE )
            {
                anBezier[ 0 ][ c ] = ( a + ( 4.0 * b ) + d ) / 6.0;
                anBezier[ 1 ][ c ] = ( ( 4.0 * b ) + ( 2.0 * d ) ) / 6.0;
                anBezier[ 2 ][ c ] = ( ( 2.0 * b ) + ( 4.0 * d ) ) / 6.0;
                anBezier[ 3 ][ c ] = ( b + ( 4.0 * d ) + e ) / 6.0;
            }
            else
            {
                anBezier[ 0 ][ c ] = b;
                anBezier[ 1 ][ c ] = b + ( ( d - a ) / 6.0 );
                anBezier[ 2 ][ c ] = d - ( ( e - b ) / 6.0 );
                anBezier[ 3 ][ c ] = d;
            }
        }
    }
        // A spline can swing a radius below 0 between its points.
    for ( int i = 0; i < 4; i++ )
        anBezier[ i ][ 3 ] = ( anBezier[ i ][ 3 ] < 0.0 ) ? 0.0 : anBezier[ i ][ 3 ];
}

void CCurves::EndsOf( size_t nStrand, int nPiece, const double anBezier[ 4 ][ 4 ], double anStart[ 3 ], double anEnd[ 3 ] ) const
{
    EndDirection( anBezier, FALSE, anStart );
    EndDirection( anBezier, TRUE, anEnd );
    for ( int nSide = 0; nSide < 2; nSide++ )
    {
        double  anOther[ 4 ][ 4 ], anThere[ 3 ], anBoth[ 3 ];
        double *anHere = nSide ? anEnd : anStart;

        if ( nSide ? ( nPiece + 1 >= PiecesOf( nStrand ) ) : ( nPiece == 0 ) )
            continue;
        PieceOf( nStrand, nSide ? nPiece + 1 : nPiece - 1, anOther );
        EndDirection( anOther, nSide ? FALSE : TRUE, anThere );
        for ( int c = 0; c < 3; c++ )
            anBoth[ c ] = anHere[ c ] + anThere[ c ];
        if ( ( ( anBoth[ 0 ] * anBoth[ 0 ] ) + ( anBoth[ 1 ] * anBoth[ 1 ] ) + ( anBoth[ 2 ] * anBoth[ 2 ] ) ) < 1e-12 )
            continue;       // the strand doubles back on itself: each cut square
        Normalize( anBoth );
        for ( int c = 0; c < 3; c++ )
            anHere[ c ] = anBoth[ c ];
    }
}

CCurves::SSegment CCurves::GetSegment( size_t nSegment ) const
{
    SSegment oSegment;
    size_t   nStrand = StrandOf( nSegment );

    oSegment.nStrand = (int)nStrand;
    oSegment.nInStrand = (int)( nSegment - FirstPiece( nStrand ) );
    oSegment.nOfStrand = PiecesOf( nStrand );
    PieceOf( nStrand, oSegment.nInStrand, oSegment.anPoints );
    EndsOf( nStrand, oSegment.nInStrand, oSegment.anPoints, oSegment.anStart, oSegment.anEnd );
    return oSegment;
}

std::vector<double> CCurves::StrandPoints( size_t nStrand ) const
{
    int                 nPoints = ( PiecesOf( nStrand ) * ( ( m_nBasis == BASIS_BEZIER ) ? 3 : 1 ) ) + 1;
    std::vector<double> anPoints;

    for ( int n = 0; n < nPoints; n++ )
    {
        double anPoint[ 4 ];

        StrandPoint( nStrand, n, anPoint );
        anPoints.insert( anPoints.end(), anPoint, anPoint + 3 );
    }
    return anPoints;
}

size_t CCurves::GetBytes( void ) const
{
    return ( Tree()->oStore.anWide.capacity() * sizeof( double ) ) + ( Tree()->oStore.anGrown.capacity() * sizeof( double ) ) +
           ( Tree()->oStore.anFirst.capacity() * sizeof( uint32_t ) ) +
           ( Tree()->aoParts.capacity() * sizeof( SPart ) ) + ( Tree()->aoNodes.capacity() * sizeof( SNode ) );
}

BOOL CCurves::CheckWidth( void ) const
{
    if ( ! ( m_nRootWidth >= 0.0 && m_nTipWidth >= 0.0 ) || ! ( ( m_nRootWidth + m_nTipWidth ) > 0.0 ) )
    {
        RayJson::CWhere oWhere( "width" );

        return RayJson::Fail( "must be more than 0 (the root or the tip may be 0)" );
    }
    return TRUE;
}

BOOL CCurves::PrepareShape( void )
{
    SStore oStore;

    if ( ! CheckWidth() )
        return FALSE;
        // A file's strands are stored once and not kept beside that.
    if ( m_pTree && ! m_strFile.empty() && m_aoStrands.empty() )
        return TRUE;
    if ( ! StoreStrands( oStore ) )
        return FALSE;
    if ( ! m_strFile.empty() )
        std::vector<SStrand>().swap( m_aoStrands );
    BuildTree( oStore );
    return TRUE;
}

BOOL CCurves::StoreStrands( SStore &oStore ) const
{
    oStore = SStore();
    oStore.anFirst.push_back( 0 );
    for ( size_t nStrand = 0; nStrand < m_aoStrands.size(); nStrand++ )
    {
        RayJson::CWhere oWhere( "strands", (int)nStrand );
        const SStrand  &oStrand = m_aoStrands[ nStrand ];
        int             nPoints = (int)( oStrand.anPoints.size() / 3 );

        if ( m_nBasis == BASIS_BEZIER )
        {
            if ( nPoints < 4 || ( ( nPoints - 1 ) % 3 ) != 0 )
                return RayJson::Fail( "a bezier strand needs 4 points, or 7, 10, ... (three more for each piece)" );
        }
        else if ( nPoints < 2 )
            return RayJson::Fail( "a strand needs at least 2 points" );
        if ( nPoints > MOST_POINTS )
            return RayJson::Fail( "a strand can't have more than a million points" );
        if ( (int)oStrand.anWidths.size() != nPoints )
            return RayJson::Fail( "needs a width (or none) for each point" );

            // Each point with its radius: its own width, or the strand's
            // (else the object's) from root to tip.
        double nRoot = ( oStrand.nRootWidth >= 0.0 ) ? oStrand.nRootWidth : m_nRootWidth;
        double nTip = ( oStrand.nRootWidth >= 0.0 ) ? oStrand.nTipWidth : m_nTipWidth;

        for ( int n = 0; n < nPoints; n++ )
        {
            double nWidth = oStrand.anWidths[ (size_t)n ];

            if ( nWidth < 0.0 )
                nWidth = nRoot + ( ( nTip - nRoot ) * n / ( nPoints - 1 ) );
            for ( int c = 0; c < 3; c++ )
                oStore.anWide.push_back( oStrand.anPoints[ ( (size_t)n * 3 ) + c ] );
            oStore.anWide.push_back( 0.5 * nWidth );
        }
        oStore.anFirst.push_back( oStore.anFirst.back() + (uint32_t)( ( nPoints - 1 ) / ( ( m_nBasis == BASIS_BEZIER ) ? 3 : 1 ) ) );
    }
    oStore.anWide.shrink_to_fit();
    oStore.anFirst.shrink_to_fit();
    return TRUE;
}

    // A part while the tree is built: its box, the middle of its ends (twice
    // over) and what is kept of it.
struct CCurves::SBuild
{
    float   anLow[ 3 ];
    float   anHigh[ 3 ];
    float   anMiddle[ 3 ];
    SPart   oPart;
};

namespace
{
        // The float at or below (above) a number, so a box holds what the
        // doubles it was made from hold.
    float Below( double nValue )
    {
        float nNear = (float)nValue;

        return ( (double)nNear > nValue ) ? nextafterf( nNear, -HUGE_VALF ) : nNear;
    }

    float Above( double nValue )
    {
        float nNear = (float)nValue;

        return ( (double)nNear < nValue ) ? nextafterf( nNear, HUGE_VALF ) : nNear;
    }

        // A quick hash of nBytes bytes (a multiple of 4), going on from nHash.
    uint64_t HashOf( const void *pData, size_t nBytes, uint64_t nHash )
    {
        const unsigned char *pAt = (const unsigned char *)pData;

        for ( size_t n = 0; n + 4 <= nBytes; n += 8 )
        {
            uint64_t nWord = 0;

            memcpy( &nWord, pAt + n, ( n + 8 <= nBytes ) ? 8 : 4 );
            nHash = ( nHash ^ nWord ) * 0x9E3779B97F4A7C15ULL;
            nHash ^= nHash >> 29;
        }
        return nHash;
    }

        // Half the area of a box's faces: how often a ray crossing the tree
        // enters it.
    float BoxArea( const float anLow[ 3 ], const float anHigh[ 3 ] )
    {
        float nX = anHigh[ 0 ] - anLow[ 0 ], nY = anHigh[ 1 ] - anLow[ 1 ], nZ = anHigh[ 2 ] - anLow[ 2 ];

        return ( nX * nY ) + ( nY * nZ ) + ( nZ * nX );
    }

    const int   BINS = 16;              // places a branch may be split along each axis
    const int   MOST_IN_LEAF = 4;
    const uint32_t ASIDE = 0xFFFFFFFFu;    // a node that stands for a branch built apart

    int BinOf( float nMiddle, float nLeast, float nScale )
    {
        int nBin = (int)( ( nMiddle - nLeast ) * nScale );

        return ( nBin < 0 ) ? 0 : ( nBin >= BINS ) ? BINS - 1 : nBin;
    }

        // The box round some boxes, empty at first.
    struct SReach
    {
        float   anLow[ 3 ] = { HUGE_VALF, HUGE_VALF, HUGE_VALF };
        float   anHigh[ 3 ] = { -HUGE_VALF, -HUGE_VALF, -HUGE_VALF };

        void Add( const float anMoreLow[ 3 ], const float anMoreHigh[ 3 ] )
        {
            for ( int c = 0; c < 3; c++ )
            {
                anLow[ c ] = ( anMoreLow[ c ] < anLow[ c ] ) ? anMoreLow[ c ] : anLow[ c ];
                anHigh[ c ] = ( anMoreHigh[ c ] > anHigh[ c ] ) ? anMoreHigh[ c ] : anHigh[ c ];
            }
        }
    };

        // The parts of a branch by where along each axis their middles are.
    struct SBins
    {
        size_t  anIn[ 3 ][ BINS ] = {};
        SReach  aoReach[ 3 ][ BINS ];
    };
}

    // Whether two trees are, or will be, of the same strands.
bool CCurves::SameStrands( const STree &oA, const STree &oB )
{
    return oA.nHash == oB.nHash && oA.nBasis == oB.nBasis && oA.nRootWidth == oB.nRootWidth && oA.nTipWidth == oB.nTipWidth &&
           oA.oStore.nPoints == oB.oStore.nPoints && oA.oStore.anFirst == oB.oStore.anFirst && oA.oStore.anWide == oB.oStore.anWide &&
           oA.oStore.anGrown == oB.oStore.anGrown;
}

void CCurves::BuildTree( SStore &oStore, double nWiden )
{
        // The trees in use, for objects with the same strands to share.
    static std::mutex                               s_oLock;
    static std::vector<std::weak_ptr<const STree> > s_apTrees;

    std::shared_ptr<STree>              pTree = std::make_shared<STree>();
    STree                              &oTree = *pTree;

    std::swap( oTree.oStore, oStore );
    oTree.nBasis = m_nBasis;
    oTree.nRootWidth = m_nRootWidth * nWiden;
    oTree.nTipWidth = m_nTipWidth * nWiden;
    oTree.nHash = HashOf( &m_nBasis, sizeof( m_nBasis ), (uint64_t)oTree.oStore.nPoints );
    oTree.nHash = HashOf( &oTree.nRootWidth, sizeof( double ), oTree.nHash );
    oTree.nHash = HashOf( &oTree.nTipWidth, sizeof( double ), oTree.nHash );
    oTree.nHash = HashOf( oTree.oStore.anWide.data(), oTree.oStore.anWide.size() * sizeof( double ), oTree.nHash );
    oTree.nHash = HashOf( oTree.oStore.anGrown.data(), oTree.oStore.anGrown.size() * sizeof( double ), oTree.nHash );
    oTree.nHash = HashOf( oTree.oStore.anFirst.data(), oTree.oStore.anFirst.size() * sizeof( uint32_t ), oTree.nHash );
    for ( int c = 0; c < 3; c++ )
        oTree.anLow[ c ] = oTree.anHigh[ c ] = 0.0;
    oTree.nSize = 0.0;
    {
        std::lock_guard<std::mutex>     oGuard( s_oLock );

        for ( size_t n = 0; n < s_apTrees.size(); )
        {
            std::shared_ptr<const STree> pOther = s_apTrees[ n ].lock();

            if ( ! pOther )
            {
                s_apTrees.erase( s_apTrees.begin() + (std::ptrdiff_t)n );
                continue;
            }
            if ( SameStrands( *pOther, oTree ) )
            {
                m_pTree = pOther;
                return;
            }
            n++;
        }
    }
    m_pTree = pTree;

    const size_t                        BLOCK = 2048;
    const size_t                        nStrands = oTree.oStore.Strands();
    const size_t                        nBlocks = ( nStrands + BLOCK - 1 ) / BLOCK;
    std::vector<size_t>                 anStart( nBlocks + 1, 0 );
    std::unique_ptr<SBuild[]>           pBuild;

        // Each piece's nearly straight parts, each with a box in the tree:
        // halved here while it bends by more than its width, and the rest of
        // the way (to a twentieth of its width) when a ray tests it. Counted
        // first, then put in their places.
    auto Halved = [ this ]( size_t nStrand, int nPiece, double anBezier[ 4 ][ 4 ], double &nWidest )
    {
        PieceOf( nStrand, nPiece, anBezier );
        nWidest = 0.0;
        for ( int i = 0; i < 4; i++ )
            nWidest = ( anBezier[ i ][ 3 ] > nWidest ) ? anBezier[ i ][ 3 ] : nWidest;
        return ( nWidest > 0.0 ) ? Halvings( anBezier, 2.0 * nWidest, TREE_DEPTH ) : -1;    // -1: nothing to see
    };

    RayParallel::For( (int)nBlocks, [ & ]( int nBlock )
    {
        size_t nParts = 0;

        for ( size_t n = (size_t)nBlock * BLOCK; n < (std::min)( nStrands, (size_t)( nBlock + 1 ) * BLOCK ); n++ )
        {
            for ( int nPiece = 0; nPiece < PiecesOf( n ); nPiece++ )
            {
                double  anBezier[ 4 ][ 4 ], nWidest;
                int     nNow = Halved( n, nPiece, anBezier, nWidest );

                nParts += ( nNow < 0 ) ? 0 : ( (size_t)1 << nNow );
            }
        }
        anStart[ (size_t)nBlock + 1 ] = nParts;
    } );
    for ( size_t n = 0; n < nBlocks; n++ )
        anStart[ n + 1 ] += anStart[ n ];

    const size_t nParts = anStart[ nBlocks ];

    if ( nParts == 0 )
        return;

    std::vector<double> anLows( nBlocks * 3, 1e300 ), anHighs( nBlocks * 3, -1e300 );

    pBuild.reset( new SBuild[ nParts ] );
    RayParallel::For( (int)nBlocks, [ & ]( int nBlock )
    {
        SBuild *pNext = &pBuild[ anStart[ (size_t)nBlock ] ];

        for ( size_t n = (size_t)nBlock * BLOCK; n < (std::min)( nStrands, (size_t)( nBlock + 1 ) * BLOCK ); n++ )
        {
            for ( int nPiece = 0; nPiece < PiecesOf( n ); nPiece++ )
            {
                double  anBezier[ 4 ][ 4 ], nWidest;
                int     nNow = Halved( n, nPiece, anBezier, nWidest );
                int     nWhole = ( nNow < 0 ) ? 0 : Halvings( anBezier, FLATNESS * 2.0 * nWidest, MAX_DEPTH );

                for ( int nPath = ( nNow < 0 ) ? 0 : ( 1 << nNow ); nPath < ( ( nNow < 0 ) ? 0 : ( 2 << nNow ) ); nPath++ )
                {
                    double  anPart[ 4 ][ 4 ];
                    double  nRound = 0.0;

                    Part( anBezier, nPath, anPart );
                        // A Bezier curve lies inside the hull of its points,
                        // and its radius never passes the largest of theirs.
                    for ( int i = 0; i < 4; i++ )
                        nRound = ( anPart[ i ][ 3 ] > nRound ) ? anPart[ i ][ 3 ] : nRound;
                    for ( int c = 0; c < 3; c++ )
                    {
                        double nLow = 1e300, nHigh = -1e300;

                        for ( int i = 0; i < 4; i++ )
                        {
                            nLow = (std::min)( nLow, anPart[ i ][ c ] - nRound );
                            nHigh = (std::max)( nHigh, anPart[ i ][ c ] + nRound );
                        }
                        anLows[ ( (size_t)nBlock * 3 ) + c ] = (std::min)( anLows[ ( (size_t)nBlock * 3 ) + c ], nLow );
                        anHighs[ ( (size_t)nBlock * 3 ) + c ] = (std::max)( anHighs[ ( (size_t)nBlock * 3 ) + c ], nHigh );
                        pNext->anLow[ c ] = Below( nLow );
                        pNext->anHigh[ c ] = Above( nHigh );
                        pNext->anMiddle[ c ] = (float)( anPart[ 0 ][ c ] + anPart[ 3 ][ c ] );
                    }
                    pNext->oPart.nStrand = (uint32_t)n;
                    pNext->oPart.nPiece = (uint32_t)nPiece;
                    pNext->oPart.nPath = (uint32_t)nPath;
                    pNext->oPart.nDepth = (uint32_t)( nWhole - nNow );
                    pNext++;
                }
            }
        }
    } );
    for ( int c = 0; c < 3; c++ )
    {
        oTree.anLow[ c ] = 1e300;
        oTree.anHigh[ c ] = -1e300;
        for ( size_t n = 0; n < nBlocks; n++ )
        {
            oTree.anLow[ c ] = (std::min)( oTree.anLow[ c ], anLows[ ( n * 3 ) + c ] );
            oTree.anHigh[ c ] = (std::max)( oTree.anHigh[ c ], anHighs[ ( n * 3 ) + c ] );
        }
        oTree.nSize += oTree.anHigh[ c ] - oTree.anLow[ c ];
    }

        // The top of the tree, then its branches side by side, each in a
        // list of its own that keeps only the room it needs.
    std::vector<size_t>                 anAside;
    std::vector<SNode>                  aoTop;
    size_t                              nAlone = (std::max)( (size_t)4096, nParts / 256 );

    BuildNode( aoTop, &pBuild[ 0 ], nAlone, 0, nParts, &anAside );

    std::vector<std::vector<SNode> >    aoBranches( anAside.size() / 2 );

    RayParallel::For( (int)aoBranches.size(), [ & ]( int n )
    {
        std::vector<SNode> &aoBranch = aoBranches[ (size_t)n ];

        BuildNode( aoBranch, &pBuild[ 0 ], 0, anAside[ (size_t)n * 2 ], anAside[ ( (size_t)n * 2 ) + 1 ], NULL );
        std::vector<SNode>( aoBranch ).swap( aoBranch );
    } );
    oTree.aoParts.resize( nParts );
    for ( size_t n = 0; n < nParts; n++ )
        oTree.aoParts[ n ] = pBuild[ n ].oPart;
    pBuild.reset();

        // One tree of them: the top's nodes, each of its notes replaced by
        // the branch it stands for.
    size_t                              nNodes = 0;
    std::vector<uint32_t>               anPlace( aoTop.size() );

    for ( size_t n = 0; n < aoTop.size(); n++ )
    {
        anPlace[ n ] = (uint32_t)nNodes;
        nNodes += ( aoTop[ n ].nCount == ASIDE ) ? aoBranches[ aoTop[ n ].nNext ].size() : 1;
    }
    oTree.aoNodes.reserve( nNodes );
    for ( size_t n = 0; n < aoTop.size(); n++ )
    {
        if ( aoTop[ n ].nCount != ASIDE )
        {
            oTree.aoNodes.push_back( aoTop[ n ] );
            if ( aoTop[ n ].nCount == 0 )
                oTree.aoNodes.back().nNext = anPlace[ aoTop[ n ].nNext ];
            continue;
        }

        std::vector<SNode> &aoBranch = aoBranches[ aoTop[ n ].nNext ];

        for ( size_t nIn = 0; nIn < aoBranch.size(); nIn++ )
        {
            oTree.aoNodes.push_back( aoBranch[ nIn ] );
            if ( aoBranch[ nIn ].nCount == 0 )
                oTree.aoNodes.back().nNext += anPlace[ n ];
        }
        std::vector<SNode>().swap( aoBranch );
    }

        // Only a tree that is done is shared.
    std::lock_guard<std::mutex>         oGuard( s_oLock );

    s_apTrees.push_back( pTree );
}

    // Adds the branch over nCount parts from nFirst to the end of aoNodes; or,
    // if it has no more than nAlone, a note of it, for pAside to be built
    // from later.
void CCurves::BuildNode( std::vector<SNode> &aoNodes, SBuild *pParts, size_t nAlone, size_t nFirst, size_t nCount,
                         std::vector<size_t> *pAside )
{
    size_t  nNode = aoNodes.size();
    SNode   oNode;

    if ( pAside && nCount <= nAlone )
    {
        memset( &oNode, 0, sizeof( oNode ) );
        oNode.nNext = (uint32_t)( pAside->size() / 2 );
        oNode.nCount = ASIDE;
        aoNodes.push_back( oNode );
        pAside->push_back( nFirst );
        pAside->push_back( nCount );
        return;
    }
        // A big branch is measured by all the cores, a block of parts each.
    const size_t    BLOCK = 65536;
    const size_t    nBlocks = pAside ? ( nCount + BLOCK - 1 ) / BLOCK : 1;
    auto Blocks = [ & ]( const std::function<void( size_t, size_t, size_t )> &fnBlock )
    {
        if ( nBlocks == 1 )
            fnBlock( 0, nFirst, nFirst + nCount );
        else
            RayParallel::For( (int)nBlocks, [ & ]( int n )
            {
                fnBlock( (size_t)n, nFirst + ( (size_t)n * BLOCK ), nFirst + (std::min)( nCount, (size_t)( n + 1 ) * BLOCK ) );
            } );
    };
    SReach              oWhole, oMiddles;
    std::vector<SReach> aoReach( ( nBlocks > 1 ) ? nBlocks * 2 : 0 );

    Blocks( [ & ]( size_t nBlock, size_t nFrom, size_t nTo )
    {
        SReach oBoxes, oCenters;

        for ( size_t n = nFrom; n < nTo; n++ )
        {
            oBoxes.Add( pParts[ n ].anLow, pParts[ n ].anHigh );
            oCenters.Add( pParts[ n ].anMiddle, pParts[ n ].anMiddle );
        }
        ( ( nBlocks > 1 ) ? aoReach[ nBlock * 2 ] : oWhole ) = oBoxes;
        ( ( nBlocks > 1 ) ? aoReach[ ( nBlock * 2 ) + 1 ] : oMiddles ) = oCenters;
    } );
    for ( size_t n = 0; n < aoReach.size(); n++ )
        ( ( n & 1 ) ? oMiddles : oWhole ).Add( aoReach[ n ].anLow, aoReach[ n ].anHigh );

    const float *anLeast = oMiddles.anLow, *anMost = oMiddles.anHigh;       // of the parts' middles

    for ( int c = 0; c < 3; c++ )
    {
        oNode.anLow[ c ] = oWhole.anLow[ c ];
        oNode.anHigh[ c ] = oWhole.anHigh[ c ];
    }
    oNode.nNext = (uint32_t)nFirst;
    oNode.nCount = (uint32_t)nCount;
    aoNodes.push_back( oNode );
    if ( nCount <= 1 )
        return;

        // Split where a ray is expected to test the least: each side's area
        // by its parts. A part costs a ray about as much as two boxes.
    float               nBest = HUGE_VALF;
    int                 nAxis = -1, nSplit = 0;
    float               anScale[ 3 ];
    SBins               oBins;
    std::vector<SBins>  aoBins( ( nBlocks > 1 ) ? nBlocks : 0 );

    for ( int c = 0; c < 3; c++ )
    {
        anScale[ c ] = ( anMost[ c ] > anLeast[ c ] ) ? (float)BINS / ( anMost[ c ] - anLeast[ c ] ) : 0.0f;
        if ( ! ( anScale[ c ] < HUGE_VALF ) )
            anScale[ c ] = 0.0f;
    }
    Blocks( [ & ]( size_t nBlock, size_t nFrom, size_t nTo )
    {
        SBins &oInto = ( nBlocks > 1 ) ? aoBins[ nBlock ] : oBins;

        for ( size_t n = nFrom; n < nTo; n++ )
        {
            for ( int c = 0; c < 3; c++ )
            {
                int nBin = BinOf( pParts[ n ].anMiddle[ c ], anLeast[ c ], anScale[ c ] );

                oInto.anIn[ c ][ nBin ]++;
                oInto.aoReach[ c ][ nBin ].Add( pParts[ n ].anLow, pParts[ n ].anHigh );
            }
        }
    } );
    for ( size_t n = 0; n < aoBins.size(); n++ )
    {
        for ( int c = 0; c < 3; c++ )
        {
            for ( int nBin = 0; nBin < BINS; nBin++ )
            {
                oBins.anIn[ c ][ nBin ] += aoBins[ n ].anIn[ c ][ nBin ];
                oBins.aoReach[ c ][ nBin ].Add( aoBins[ n ].aoReach[ c ][ nBin ].anLow, aoBins[ n ].aoReach[ c ][ nBin ].anHigh );
            }
        }
    }
    for ( int c = 0; c < 3; c++ )
    {
        float   anRight[ BINS ];
        SReach  oRight, oLeft;
        size_t  nSide = 0;

        if ( anScale[ c ] == 0.0f )
            continue;
        for ( int n = BINS - 1; n > 0; n-- )
        {
            nSide += oBins.anIn[ c ][ n ];
            oRight.Add( oBins.aoReach[ c ][ n ].anLow, oBins.aoReach[ c ][ n ].anHigh );
            anRight[ n ] = nSide ? BoxArea( oRight.anLow, oRight.anHigh ) * (float)nSide : HUGE_VALF;
        }
        nSide = 0;
        for ( int n = 1; n < BINS; n++ )
        {
            nSide += oBins.anIn[ c ][ n - 1 ];
            oLeft.Add( oBins.aoReach[ c ][ n - 1 ].anLow, oBins.aoReach[ c ][ n - 1 ].anHigh );
            if ( nSide == 0 || nSide == nCount )
                continue;

            float nCost = ( BoxArea( oLeft.anLow, oLeft.anHigh ) * (float)nSide ) + anRight[ n ];

            if ( nCost < nBest )
            {
                nBest = nCost;
                nAxis = c;
                nSplit = n;
            }
        }
    }

    float nWhole = BoxArea( oNode.anLow, oNode.anHigh );

    if ( nCount <= (size_t)MOST_IN_LEAF && ! ( nBest + nWhole < nWhole * (float)nCount ) )
        return;

    size_t nHalf = nCount / 2;

    if ( nAxis >= 0 )
    {
        float   nLeast = anLeast[ nAxis ], nScale = anScale[ nAxis ];
        SBuild *pMiddle = std::partition( pParts + nFirst, pParts + nFirst + nCount,
                                          [ = ]( const SBuild &oPart ) { return BinOf( oPart.anMiddle[ nAxis ], nLeast, nScale ) < nSplit; } );

        nHalf = (size_t)( pMiddle - ( pParts + nFirst ) );
    }

    BuildNode( aoNodes, pParts, nAlone, nFirst, nHalf, pAside );
    aoNodes[ nNode ].nNext = (uint32_t)aoNodes.size();
    aoNodes[ nNode ].nCount = 0;
    BuildNode( aoNodes, pParts, nAlone, nFirst + nHalf, nCount - nHalf, pAside );
}

    // Where a ray enters a box, if it does before nFar: FALSE if it misses.
static inline BOOL EntersBox( const float anLow[ 3 ], const float anHigh[ 3 ], const double anOrigin[ 3 ],
                              const double anInverse[ 3 ], const double anDirection[ 3 ], double nNear, double nFar, double &nEnter )
{
    for ( int c = 0; c < 3; c++ )
    {
        if ( anDirection[ c ] == 0.0 )
        {
            if ( anOrigin[ c ] < anLow[ c ] || anOrigin[ c ] > anHigh[ c ] )
                return FALSE;
            continue;
        }

        double nFirst = ( anLow[ c ] - anOrigin[ c ] ) * anInverse[ c ];
        double nSecond = ( anHigh[ c ] - anOrigin[ c ] ) * anInverse[ c ];

        if ( nFirst > nSecond )
        {
            double nSwap = nFirst;

            nFirst = nSecond;
            nSecond = nSwap;
        }
        nNear = ( nFirst > nNear ) ? nFirst : nNear;
        nFar = ( nSecond < nFar ) ? nSecond : nFar;
        if ( nNear > nFar )
            return FALSE;
    }
    nEnter = nNear;
    return TRUE;
}

BOOL CCurves::LocalHit( const FLT anOriginIn[ 3 ], const FLT anDirectionIn[ 3 ], FLT nLow, FLT nHigh, FLT &nT, CRay *pRay )
{
    const STree *pTree = Tree();

    if ( pTree->aoNodes.empty() )
        return FALSE;

    SSearch oSearch;
    double  anDirection[ 3 ], anInverse[ 3 ];
    bool    bAny = ( pRay && pRay->IsAnyHit() ) ? true : false;

    for ( int c = 0; c < 3; c++ )
    {
        oSearch.anOrigin[ c ] = (double)anOriginIn[ c ];
        oSearch.anZ[ c ] = anDirection[ c ] = (double)anDirectionIn[ c ];
        anInverse[ c ] = ( anDirection[ c ] != 0.0 ) ? 1.0 / anDirection[ c ] : 0.0;
    }
    SquareTo( oSearch.anZ, oSearch.anX );
    oSearch.anY[ 0 ] = ( oSearch.anZ[ 1 ] * oSearch.anX[ 2 ] ) - ( oSearch.anZ[ 2 ] * oSearch.anX[ 1 ] );
    oSearch.anY[ 1 ] = ( oSearch.anZ[ 2 ] * oSearch.anX[ 0 ] ) - ( oSearch.anZ[ 0 ] * oSearch.anX[ 2 ] );
    oSearch.anY[ 2 ] = ( oSearch.anZ[ 0 ] * oSearch.anX[ 1 ] ) - ( oSearch.anZ[ 1 ] * oSearch.anX[ 0 ] );
    oSearch.nLow = (double)nLow;
    oSearch.nBest = (double)nHigh;
    oSearch.bFlat = m_bFlat ? true : false;
    oSearch.bLeaving = ( nLow > 0.0 ) ? true : false;
    oSearch.bThrough = m_bThrough ? true : false;
    oSearch.bHit = false;
    oSearch.nAlong = oSearch.nAcross = 0.0;
    oSearch.nSegment = -1;

    double   anPiece[ 4 ][ 4 ];
    uint32_t nStrandNow = 0xFFFFFFFFu;
    uint32_t nPieceNow = 0;

    uint32_t anStack[ 96 ];
    int     nTop = 0;
    double  nEnter;

    if ( ! EntersBox( pTree->aoNodes[ 0 ].anLow, pTree->aoNodes[ 0 ].anHigh, oSearch.anOrigin, anInverse, anDirection, oSearch.nLow,
                      oSearch.nBest, nEnter ) )
        return FALSE;
    anStack[ nTop++ ] = 0;
    while ( nTop > 0 )
    {
        const uint32_t nHere = anStack[ --nTop ];
        const SNode   &oNode = pTree->aoNodes[ (size_t)nHere ];

        if ( oNode.nCount > 0 )
        {
            for ( uint32_t n = oNode.nNext; n < oNode.nNext + oNode.nCount; n++ )
            {
                const SPart &oPart = pTree->aoParts[ (size_t)n ];
                double       anInFrame[ 4 ][ 4 ];
                double       anPoints[ 4 ][ 4 ];
                double       anStartIn[ 3 ], anEndIn[ 3 ];
                double       nFrom, nTo;

                    // Two parts of a piece are often side by side.
                if ( oPart.nStrand != nStrandNow || oPart.nPiece != nPieceNow )
                {
                    nStrandNow = oPart.nStrand;
                    nPieceNow = oPart.nPiece;
                    PieceOf( nStrandNow, (int)nPieceNow, anPiece );
                }
                Part( anPiece, (int)oPart.nPath, anPoints );

                for ( int i = 0; i < 4; i++ )
                {
                    double anFrom[ 3 ] = { anPoints[ i ][ 0 ] - oSearch.anOrigin[ 0 ], anPoints[ i ][ 1 ] - oSearch.anOrigin[ 1 ],
                                           anPoints[ i ][ 2 ] - oSearch.anOrigin[ 2 ] };

                    anInFrame[ i ][ 0 ] = ( anFrom[ 0 ] * oSearch.anX[ 0 ] ) + ( anFrom[ 1 ] * oSearch.anX[ 1 ] ) + ( anFrom[ 2 ] * oSearch.anX[ 2 ] );
                    anInFrame[ i ][ 1 ] = ( anFrom[ 0 ] * oSearch.anY[ 0 ] ) + ( anFrom[ 1 ] * oSearch.anY[ 1 ] ) + ( anFrom[ 2 ] * oSearch.anY[ 2 ] );
                    anInFrame[ i ][ 2 ] = ( anFrom[ 0 ] * oSearch.anZ[ 0 ] ) + ( anFrom[ 1 ] * oSearch.anZ[ 1 ] ) + ( anFrom[ 2 ] * oSearch.anZ[ 2 ] );
                    anInFrame[ i ][ 3 ] = anPoints[ i ][ 3 ];
                }

                    // Most parts tried are missed: only the others' ends are
                    // worked out.
                if ( Misses( anInFrame, oSearch ) )
                    continue;
                PartEnds( nStrandNow, (int)nPieceNow, anPiece, (int)oPart.nPath, anStartIn, anEndIn );

                double anStart[ 3 ], anEnd[ 3 ];
                int    nSegment = (int)( FirstPiece( nStrandNow ) + nPieceNow );

                anStart[ 0 ] = ( anStartIn[ 0 ] * oSearch.anX[ 0 ] ) + ( anStartIn[ 1 ] * oSearch.anX[ 1 ] ) + ( anStartIn[ 2 ] * oSearch.anX[ 2 ] );
                anStart[ 1 ] = ( anStartIn[ 0 ] * oSearch.anY[ 0 ] ) + ( anStartIn[ 1 ] * oSearch.anY[ 1 ] ) + ( anStartIn[ 2 ] * oSearch.anY[ 2 ] );
                anStart[ 2 ] = ( anStartIn[ 0 ] * oSearch.anZ[ 0 ] ) + ( anStartIn[ 1 ] * oSearch.anZ[ 1 ] ) + ( anStartIn[ 2 ] * oSearch.anZ[ 2 ] );
                anEnd[ 0 ] = ( anEndIn[ 0 ] * oSearch.anX[ 0 ] ) + ( anEndIn[ 1 ] * oSearch.anX[ 1 ] ) + ( anEndIn[ 2 ] * oSearch.anX[ 2 ] );
                anEnd[ 1 ] = ( anEndIn[ 0 ] * oSearch.anY[ 0 ] ) + ( anEndIn[ 1 ] * oSearch.anY[ 1 ] ) + ( anEndIn[ 2 ] * oSearch.anY[ 2 ] );
                anEnd[ 2 ] = ( anEndIn[ 0 ] * oSearch.anZ[ 0 ] ) + ( anEndIn[ 1 ] * oSearch.anZ[ 1 ] ) + ( anEndIn[ 2 ] * oSearch.anZ[ 2 ] );
                Stretch( (int)oPart.nPath, nFrom, nTo );
                CurvedPiece( anInFrame, anStart, anEnd, nFrom, nTo, (int)oPart.nDepth,
                             EndBits( (int)oPart.nPath, (int)nPieceNow, PiecesOf( nStrandNow ) ), nSegment, oSearch );
                if ( bAny && oSearch.bHit )
                    break;
            }
            if ( bAny && oSearch.bHit )
                break;
            continue;
        }

            // The nearer child first, so the farther one is often skipped.
        const SNode &oLeft = pTree->aoNodes[ (size_t)nHere + 1 ];
        const SNode &oRight = pTree->aoNodes[ (size_t)oNode.nNext ];
        double       nEnterLeft = 0.0, nEnterRight = 0.0;
        BOOL         bLeft = EntersBox( oLeft.anLow, oLeft.anHigh, oSearch.anOrigin, anInverse, anDirection, oSearch.nLow, oSearch.nBest, nEnterLeft );
        BOOL         bRight = EntersBox( oRight.anLow, oRight.anHigh, oSearch.anOrigin, anInverse, anDirection, oSearch.nLow, oSearch.nBest, nEnterRight );

        if ( nTop > 93 )
            continue;       // deeper than any tree built here goes
        if ( bLeft && bRight )
        {
            if ( nEnterLeft <= nEnterRight )
            {
                anStack[ nTop++ ] = oNode.nNext;
                anStack[ nTop++ ] = nHere + 1;
            }
            else
            {
                anStack[ nTop++ ] = nHere + 1;
                anStack[ nTop++ ] = oNode.nNext;
            }
        }
        else if ( bLeft )
            anStack[ nTop++ ] = nHere + 1;
        else if ( bRight )
            anStack[ nTop++ ] = oNode.nNext;
    }
    if ( ! oSearch.bHit )
        return FALSE;
    if ( pRay )
    {
        SRayHit oRecord = { this, NULL, NULL, oSearch.nSegment, FALSE,
                            { oSearch.nAlong, oSearch.nAcross, oSearch.anOrigin[ 0 ] + ( oSearch.nBest * anDirection[ 0 ] ),
                              oSearch.anOrigin[ 1 ] + ( oSearch.nBest * anDirection[ 1 ] ),
                              oSearch.anOrigin[ 2 ] + ( oSearch.nBest * anDirection[ 2 ] ) } };

        pRay->RecordHit( oRecord );
    }
    nT = (FLT)oSearch.nBest;
    return TRUE;
}

BOOL CCurves::Occludes( CRay &oRay, CObjects *pIgnore )
{
    CVector oHit;
    BOOL    bWas = oRay.IsAnyHit();
    BOOL    bHit;

    oRay.SetAnyHit( TRUE );
    bHit = Intersect( oRay, oHit, pIgnore );
    oRay.SetAnyHit( bWas );
    return bHit;
}

BOOL CCurves::Locate( const double anPoint[ 3 ], SFound &oFound )
{
        // The point the ray being shaded hit, met again through the scene's
        // frame.
    double          nNear = 1e-7 * ( Tree()->nSize + 1e-3 );
    const CRay     *pRay = CRay::Shading();
    const SRayHit  *pHit = pRay ? pRay->HitOf( this ) : NULL;

    if ( pHit && pHit->nIndex >= 0 && (size_t)pHit->nIndex < SegmentCount() &&
         ABS( pHit->anValue[ 2 ] - anPoint[ 0 ] ) <= nNear && ABS( pHit->anValue[ 3 ] - anPoint[ 1 ] ) <= nNear &&
         ABS( pHit->anValue[ 4 ] - anPoint[ 2 ] ) <= nNear )
    {
        oFound.nSegment = pHit->nIndex;
        oFound.nAlong = pHit->anValue[ 0 ];
        oFound.nAcross = pHit->anValue[ 1 ];
        oFound.nT = 0.0;
        return TRUE;
    }

        // Otherwise the part whose surface is nearest, of those whose boxes
        // hold the point: a slow search, for a question asked without a ray.
    double nBest = 1e300;

    for ( size_t n = 0; n < Tree()->aoNodes.size(); n++ )
    {
        const SNode &oNode = Tree()->aoNodes[ n ];
        double       nPad = 1e-6 * ( Tree()->nSize + 1e-3 );

        if ( oNode.nCount == 0 )
            continue;
        if ( anPoint[ 0 ] < oNode.anLow[ 0 ] - nPad || anPoint[ 0 ] > oNode.anHigh[ 0 ] + nPad ||
             anPoint[ 1 ] < oNode.anLow[ 1 ] - nPad || anPoint[ 1 ] > oNode.anHigh[ 1 ] + nPad ||
             anPoint[ 2 ] < oNode.anLow[ 2 ] - nPad || anPoint[ 2 ] > oNode.anHigh[ 2 ] + nPad )
            continue;
        for ( uint32_t nWhich = oNode.nNext; nWhich < oNode.nNext + oNode.nCount; nWhich++ )
        {
            const SPart    &oPart = Tree()->aoParts[ (size_t)nWhich ];
            size_t          nSegment = FirstPiece( oPart.nStrand ) + oPart.nPiece;
            const SSegment  oSegment = GetSegment( nSegment );
            double          nFrom, nTo;

            Stretch( (int)oPart.nPath, nFrom, nTo );

            for ( int nStep = 0; nStep <= 16; nStep++ )
            {
                double nAt = nFrom + ( ( nTo - nFrom ) * nStep / 16.0 );
                double anOn[ 4 ], anSlope[ 4 ];

                Evaluate( oSegment, nAt, anOn, anSlope );

                double nFar = sqrt( ( ( anPoint[ 0 ] - anOn[ 0 ] ) * ( anPoint[ 0 ] - anOn[ 0 ] ) ) +
                                    ( ( anPoint[ 1 ] - anOn[ 1 ] ) * ( anPoint[ 1 ] - anOn[ 1 ] ) ) +
                                    ( ( anPoint[ 2 ] - anOn[ 2 ] ) * ( anPoint[ 2 ] - anOn[ 2 ] ) ) );
                double nOff = m_bFlat ? ( ( nFar > anOn[ 3 ] ) ? nFar - anOn[ 3 ] : 0.0 ) : ABS( nFar - anOn[ 3 ] );

                if ( nOff < nBest )
                {
                    nBest = nOff;
                    oFound.nSegment = (int)nSegment;
                    oFound.nAlong = nAt;
                    oFound.nAcross = 0.0;
                    oFound.nT = 0.0;
                }
            }
        }
    }
    return ( nBest < 1e300 ) ? TRUE : FALSE;
}

BOOL CCurves::FrameAt( const FLT anPointIn[ 3 ], double anTangent[ 3 ], double anNormal[ 3 ], SFound &oFound )
{
    double anPoint[ 3 ] = { (double)anPointIn[ 0 ], (double)anPointIn[ 1 ], (double)anPointIn[ 2 ] };

    anTangent[ 0 ] = 0.0;
    anTangent[ 1 ] = 1.0;
    anTangent[ 2 ] = 0.0;
    anNormal[ 0 ] = 1.0;
    anNormal[ 1 ] = 0.0;
    anNormal[ 2 ] = 0.0;
    if ( ! Locate( anPoint, oFound ) )
        return FALSE;

        // The ray being shaded, for a ribbon to face.
    CRay   *pRay = CRay::Shading();
    double  anToward[ 3 ] = { 0.0, 0.0, 0.0 };

    if ( pRay )
    {
        CVector oDirection( pRay->GetI(), pRay->GetJ(), pRay->GetK() );
        FLT     anLocal[ 3 ];

        DirectionToLocal( oDirection, anLocal );
        for ( int c = 0; c < 3; c++ )
            anToward[ c ] = (double)anLocal[ c ];
    }
    
    size_t nStrand = StrandOf( (size_t)oFound.nSegment );
    double anPiece[ 4 ][ 4 ];

    PieceOf( nStrand, (int)( (size_t)oFound.nSegment - FirstPiece( nStrand ) ), anPiece );
    RayShared::CurveFrame<double>( &anPiece[ 0 ][ 0 ], oFound.nAlong, anPoint,
                                   pRay ? anToward : NULL, m_bFlat ? true : false, anTangent, anNormal );
    return TRUE;
}

void CCurves::LocalNormal( const FLT anPoint[ 3 ], FLT anNormal[ 3 ] )
{
    double anTangent[ 3 ], anOut[ 3 ];
    SFound oFound;

    FrameAt( anPoint, anTangent, anOut, oFound );
    for ( int c = 0; c < 3; c++ )
        anNormal[ c ] = (FLT)anOut[ c ];
}

BOOL CCurves::TangentAt( CVector &oPoint, CVector &oTangent )
{
    FLT    anPoint[ 3 ];
    double anTangent[ 3 ], anOut[ 3 ];
    SFound oFound;

    ToLocal( oPoint, anPoint );
    if ( ! FrameAt( anPoint, anTangent, anOut, oFound ) )
        return FALSE;

    FLT anLocal[ 3 ] = { (FLT)anTangent[ 0 ], (FLT)anTangent[ 1 ], (FLT)anTangent[ 2 ] };

    oTangent = FromLocalDirection( anLocal );
    return TRUE;
}

BOOL CCurves::AxisAt( CVector &oPoint, CVector &oTangent, CVector &oCenter, FLT &nRadius )
{
    FLT    anPoint[ 3 ];
    double anTangent[ 3 ], anOut[ 3 ], anAxis[ 4 ], anSlope[ 4 ];
    SFound oFound;

    ToLocal( oPoint, anPoint );
    if ( ! FrameAt( anPoint, anTangent, anOut, oFound ) )
        return FALSE;
    Evaluate( GetSegment( (size_t)oFound.nSegment ), oFound.nAlong, anAxis, anSlope );

    FLT anLocal[ 3 ] = { (FLT)anTangent[ 0 ], (FLT)anTangent[ 1 ], (FLT)anTangent[ 2 ] };
    FLT anCenter[ 3 ] = { (FLT)anAxis[ 0 ], (FLT)anAxis[ 1 ], (FLT)anAxis[ 2 ] };

    oTangent = FromLocalDirection( anLocal );
    oCenter = FromLocalPoint( anCenter );
    nRadius = (FLT)anAxis[ 3 ];
    return TRUE;
}

void CCurves::PrepareToTrace( void )
{
    m_bThrough = FALSE;
    for ( int nMaterial = 0; nMaterial < m_oMaterials.GetSize(); nMaterial++ )
    {
        CMaterial *pMaterial = m_oMaterials.GetAt( nMaterial );

        if ( pMaterial && pMaterial->LetsLightThrough() )
            m_bThrough = TRUE;
    }
}

void CCurves::LocalCoords( const FLT anPoint[ 3 ], FLT &nU, FLT &nV )
{
    double anTangent[ 3 ], anOut[ 3 ];
    SFound oFound;

    nU = nV = 0.0;
    if ( ! FrameAt( anPoint, anTangent, anOut, oFound ) )
        return;

    size_t nStrand = StrandOf( (size_t)oFound.nSegment );

    nV = (FLT)( ( (int)( (size_t)oFound.nSegment - FirstPiece( nStrand ) ) + oFound.nAlong ) / PiecesOf( nStrand ) );
    if ( m_bFlat )
    {
        nU = (FLT)( 0.5 * ( oFound.nAcross + 1.0 ) );
        return;
    }

    nU = (FLT)RayShared::CurveAround<double>( anTangent, anOut );
}

void CCurves::LocalBounds( FLT anLow[ 3 ], FLT anHigh[ 3 ] )
{
    for ( int c = 0; c < 3; c++ )
    {
        anLow[ c ] = (FLT)m_pTree->anLow[ c ];
        anHigh[ c ] = (FLT)m_pTree->anHigh[ c ];
        for ( size_t n = 0; n < m_apBlur.size(); n++ )
        {
            anLow[ c ] = (std::min)( anLow[ c ], (FLT)m_apBlur[ n ]->anLow[ c ] );
            anHigh[ c ] = (std::max)( anHigh[ c ], (FLT)m_apBlur[ n ]->anHigh[ c ] );
        }
    }
}

int CCurves::BlurStep( void ) const
{
    int nSteps = (int)m_apBlur.size();
    int nStep = (int)floor( (double)RayMotion::Time() * (double)nSteps );

    return ( nStep < 0 ) ? 0 : ( nStep >= nSteps ) ? nSteps - 1 : nStep;
}

void CCurves::LocalTriangles( int nSegments, std::vector<FLT> &anPositions, std::vector<FLT> &anNormals )
{
        // Thin tubes for the editor's preview: fewer sides and steps the
        // more strands there are.
    int nSides = ( SegmentCount() > 2000 ) ? 3 : 6;
    int nSteps = ( SegmentCount() > 2000 ) ? 1 : ( ( nSegments > 16 ) ? 4 : 2 );

    for ( size_t n = 0; n < SegmentCount(); n++ )
    {
        const SSegment   oSegment = GetSegment( n );
        std::vector<FLT> anRing( (size_t)( nSteps + 1 ) * (size_t)nSides * 6 );

        for ( int nStep = 0; nStep <= nSteps; nStep++ )
        {
            double anOn[ 4 ], anSlope[ 4 ], anFirst[ 3 ], anSecond[ 3 ];
            double anTangent[ 3 ];

            Evaluate( oSegment, (double)nStep / nSteps, anOn, anSlope );
            for ( int c = 0; c < 3; c++ )
                anTangent[ c ] = anSlope[ c ];
            Normalize( anTangent );
            if ( anTangent[ 0 ] == 0.0 && anTangent[ 1 ] == 0.0 && anTangent[ 2 ] == 0.0 )
                anTangent[ 1 ] = 1.0;
            SquareTo( anTangent, anFirst );
            anSecond[ 0 ] = ( anTangent[ 1 ] * anFirst[ 2 ] ) - ( anTangent[ 2 ] * anFirst[ 1 ] );
            anSecond[ 1 ] = ( anTangent[ 2 ] * anFirst[ 0 ] ) - ( anTangent[ 0 ] * anFirst[ 2 ] );
            anSecond[ 2 ] = ( anTangent[ 0 ] * anFirst[ 1 ] ) - ( anTangent[ 1 ] * anFirst[ 0 ] );
            for ( int nSide = 0; nSide < nSides; nSide++ )
            {
                double nAngle = 2.0 * 3.14159265358979323846 * nSide / nSides;
                FLT   *anAt = &anRing[ ( ( (size_t)nStep * (size_t)nSides ) + (size_t)nSide ) * 6 ];

                for ( int c = 0; c < 3; c++ )
                {
                    double nOut = ( cos( nAngle ) * anFirst[ c ] ) + ( sin( nAngle ) * anSecond[ c ] );

                    anAt[ c ] = (FLT)( anOn[ c ] + ( anOn[ 3 ] * nOut ) );
                    anAt[ 3 + c ] = (FLT)nOut;
                }
            }
        }
        for ( int nStep = 0; nStep < nSteps; nStep++ )
        {
            for ( int nSide = 0; nSide < nSides; nSide++ )
            {
                const FLT *anA = &anRing[ ( ( (size_t)nStep * (size_t)nSides ) + (size_t)nSide ) * 6 ];
                const FLT *anB = &anRing[ ( ( (size_t)nStep * (size_t)nSides ) + (size_t)( ( nSide + 1 ) % nSides ) ) * 6 ];
                const FLT *anC = &anRing[ ( ( (size_t)( nStep + 1 ) * (size_t)nSides ) + (size_t)nSide ) * 6 ];
                const FLT *anD = &anRing[ ( ( (size_t)( nStep + 1 ) * (size_t)nSides ) + (size_t)( ( nSide + 1 ) % nSides ) ) * 6 ];

                LocalMesh::Add( anPositions, anNormals, anA, anB, anD, anA + 3, anB + 3, anD + 3 );
                LocalMesh::Add( anPositions, anNormals, anA, anD, anC, anA + 3, anD + 3, anC + 3 );
            }
        }
    }
}

const char *const *CCurves::ShapeFields( void )
{
    static const char *const astrFields[] = { "strands", "file", "data", "basis", "flat", "width", NULL };

    return astrFields;
}

void CCurves::ShapeToJson( IASLib::CObjectNode &oNode )
{
    if ( m_nBasis != BASIS_CATMULL_ROM && m_strFile.empty() )
        oNode.put( "basis", s_astrBasis[ m_nBasis ] );
    if ( m_bFlat )
        RayJson::PutBool( oNode, "flat", m_bFlat );
    WriteWidth( oNode, m_nRootWidth, m_nTipWidth );
    if ( ! m_strFile.empty() )
    {
            // The strands stay in their file, which goes with the scene.
        oNode.put( "file", RayJson::SceneFileName( m_strFile, m_strFilePath, m_pFileData ) );
        if ( m_pFileData && RayJson::EmbeddingData() )
            RayJson::PutBinary( oNode, "data", m_pFileData );
        return;
    }

    IASLib::CArrayNode *pStrands = oNode.putArray( "strands" );

    for ( size_t nStrand = 0; nStrand < m_aoStrands.size(); nStrand++ )
    {
        const SStrand      &oStrand = m_aoStrands[ nStrand ];
        IASLib::CArrayNode *pPoints;

        if ( oStrand.bObject || oStrand.nRootWidth >= 0.0 )
        {
            IASLib::CObjectNode *pStrand = pStrands->addObject();

            pPoints = pStrand->putArray( "points" );
            if ( oStrand.nRootWidth >= 0.0 )
                WriteWidth( *pStrand, oStrand.nRootWidth, oStrand.nTipWidth );
        }
        else
            pPoints = pStrands->addArray();
        for ( size_t n = 0; n < oStrand.anWidths.size(); n++ )
        {
            IASLib::CArrayNode *pPoint = pPoints->addArray();

            pPoint->add( RayJson::Rounded( oStrand.anPoints[ n * 3 ] ) )
                  ->add( RayJson::Rounded( oStrand.anPoints[ ( n * 3 ) + 1 ] ) )
                  ->add( RayJson::Rounded( oStrand.anPoints[ ( n * 3 ) + 2 ] ) );
            if ( oStrand.anWidths[ n ] >= 0.0 )
                pPoint->add( RayJson::Rounded( oStrand.anWidths[ n ] ) );
        }
    }
}

BOOL CCurves::ShapeFromJson( const IASLib::CJsonNode &oNode )
{
    const IASLib::CJsonNode *pStrands = oNode.get( "strands" );
    const IASLib::CJsonNode *pWidth = oNode.get( "width" );
    std::string              strBasis = s_astrBasis[ BASIS_CATMULL_ROM ];

    m_aoStrands.clear();
    m_nBasis = BASIS_CATMULL_ROM;
    m_bFlat = FALSE;
    m_nRootWidth = m_nTipWidth = 0.01;
    if ( ! RayJson::GetString( oNode, "basis", strBasis, FALSE ) || ! RayJson::GetBool( oNode, "flat", m_bFlat, FALSE ) )
        return FALSE;
    m_nBasis = -1;
    for ( int n = 0; n < 4; n++ )
    {
        if ( strBasis == s_astrBasis[ n ] )
            m_nBasis = n;
    }
    if ( m_nBasis < 0 )
    {
        RayJson::CWhere oWhere( "basis" );

        m_nBasis = BASIS_CATMULL_ROM;
        return RayJson::Fail( "must be \"catmull-rom\", \"bspline\", \"bezier\" or \"linear\"" );
    }
    if ( pWidth )
    {
        RayJson::CWhere oWhere( "width" );

        if ( ! ReadWidth( *pWidth, m_nRootWidth, m_nTipWidth ) )
            return FALSE;
    }
    m_strFile.clear();
    m_strFilePath.clear();
    m_pFileData.reset();
    if ( ! RayJson::GetString( oNode, "file", m_strFile, FALSE ) )
        return FALSE;
    if ( ! m_strFile.empty() )
    {
            // The strands of a strand file; a copy of the scene sent to a
            // task carries the file's bytes in "data".
        const IASLib::CJsonNode *pData = oNode.get( "data" );
        std::string              strData;
        std::string              strError;
        BOOL                     bFileFlat = FALSE;

        if ( pStrands )
            return RayJson::Fail( "takes strands or a file of them, not both" );
        if ( pData )
        {
            std::vector<unsigned char> anData;

            if ( ! RayJson::BinaryValue( *pData, anData ) )
                return RayJson::Fail( "data must be the strand file's bytes, in base64" );
            strData.assign( anData.begin(), anData.end() );
        }
        else if ( ! RayJson::ReadSceneFile( m_strFile, strData, m_strFilePath, strError ) )
            return RayJson::Fail( "can't open the strand file \"" + m_strFile + "\"" );
        if ( ! ReadStrandFile( strData, m_aoStrands, m_nBasis, bFileFlat, strError ) )
        {
            m_nBasis = BASIS_CATMULL_ROM;
            return RayJson::Fail( "the strand file \"" + m_strFile + "\" " + strError );
        }
        m_bFlat = ( m_bFlat || bFileFlat ) ? TRUE : FALSE;
        m_pFileData = std::make_shared<const std::string>( std::move( strData ) );
        return TRUE;
    }
    if ( oNode.get( "data" ) )
        return RayJson::Fail( "data goes with a file" );
    if ( ! pStrands )
        return RayJson::Fail( "needs strands, or a file of them" );

    RayJson::CWhere oWhere( "strands" );

    if ( ! pStrands->isArray() || pStrands->size() < 1 )
        return RayJson::Fail( "must be an array of strands" );
    m_aoStrands.resize( (size_t)pStrands->size() );
    for ( int nStrand = 0; nStrand < pStrands->size(); nStrand++ )
    {
        static const char *const astrStrandFields[] = { "points", "width", NULL };
        RayJson::CWhere          oElement( "", nStrand );
        const IASLib::CJsonNode *pStrand = pStrands->get( nStrand );
        const IASLib::CJsonNode *pPoints = pStrand;
        SStrand                 &oStrand = m_aoStrands[ (size_t)nStrand ];

        if ( pStrand->isObject() )
        {
            const IASLib::CJsonNode *pOwnWidth = pStrand->get( "width" );

            if ( ! RayJson::OnlyFields( *pStrand, astrStrandFields ) )
                return FALSE;
            oStrand.bObject = TRUE;
            pPoints = pStrand->get( "points" );
            if ( pOwnWidth )
            {
                RayJson::CWhere oOwn( "width" );

                if ( ! ReadWidth( *pOwnWidth, oStrand.nRootWidth, oStrand.nTipWidth ) )
                    return FALSE;
            }
        }
        if ( ! pPoints || ! pPoints->isArray() )
            return RayJson::Fail( "must be a list of points, or an object with points" );
        oStrand.anPoints.resize( (size_t)pPoints->size() * 3 );
        oStrand.anWidths.resize( (size_t)pPoints->size() );
        for ( int n = 0; n < pPoints->size(); n++ )
        {
            RayJson::CWhere          oPoint( "", n );
            const IASLib::CJsonNode *pPoint = pPoints->get( n );

            if ( ! pPoint->isArray() || ( pPoint->size() != 3 && pPoint->size() != 4 ) )
                return RayJson::Fail( "must be [x, y, z] or [x, y, z, width]" );
            for ( int c = 0; c < pPoint->size(); c++ )
            {
                if ( ! pPoint->get( c )->isNumber() )
                    return RayJson::Fail( "must be [x, y, z] or [x, y, z, width]" );
            }
            for ( int c = 0; c < 3; c++ )
                oStrand.anPoints[ ( (size_t)n * 3 ) + c ] = pPoint->get( c )->doubleValue();
            oStrand.anWidths[ (size_t)n ] = -1.0;
            if ( pPoint->size() == 4 )
            {
                oStrand.anWidths[ (size_t)n ] = pPoint->get( 3 )->doubleValue();
                if ( ! ( oStrand.anWidths[ (size_t)n ] >= 0.0 ) )
                    return RayJson::Fail( "a width can't be less than 0" );
            }
        }
    }
    return TRUE;
}

namespace
{
        // A reader over a strand file's text.
    struct SScan
    {
        const char *pAt;
        const char *pEnd;

        void Space( void )
        {
            while ( pAt < pEnd )
            {
                if ( *pAt == '#' )
                {
                    while ( pAt < pEnd && *pAt != '\n' )
                        pAt++;
                }
                else if ( *pAt == ' ' || *pAt == '\t' || *pAt == '\r' || *pAt == '\n' )
                    pAt++;
                else
                    break;
            }
        }
            // A quoted string, if one is next.
        bool Quoted( std::string &strText )
        {
            Space();
            if ( pAt >= pEnd || *pAt != '"' )
                return false;

            const char *pStart = ++pAt;

            while ( pAt < pEnd && *pAt != '"' )
                pAt++;
            if ( pAt >= pEnd )
                return false;
            strText.assign( pStart, (size_t)( pAt - pStart ) );
            pAt++;
            return true;
        }
            // The numbers of a value, in brackets or one alone.
        bool Numbers( std::vector<double> &anValues )
        {
            bool bBracket = false;

            anValues.clear();
            Space();
            if ( pAt < pEnd && *pAt == '[' )
            {
                bBracket = true;
                pAt++;
            }
            for ( ;; )
            {
                Space();
                if ( pAt >= pEnd )
                    return ! bBracket && ! anValues.empty();
                if ( *pAt == ']' )
                {
                    pAt++;
                    return bBracket;
                }

                char    *pAfter = NULL;
                double   nValue = strtod( pAt, &pAfter );

                if ( pAfter == pAt )
                    return ! bBracket && ! anValues.empty();
                anValues.push_back( nValue );
                pAt = pAfter;
                if ( ! bBracket )
                    return true;
            }
        }
            // The strings of a value, in brackets or one alone.
        bool Strings( std::vector<std::string> &astrValues )
        {
            std::string strText;

            astrValues.clear();
            Space();
            if ( pAt < pEnd && *pAt == '[' )
            {
                pAt++;
                while ( Quoted( strText ) )
                    astrValues.push_back( strText );
                Space();
                if ( pAt >= pEnd || *pAt != ']' )
                    return false;
                pAt++;
                return true;
            }
            if ( ! Quoted( strText ) )
                return false;
            astrValues.push_back( strText );
            return true;
        }
    };
}

BOOL CCurves::ReadStrandFile( const std::string &strData, std::vector<SStrand> &aoStrands, int &nBasis, BOOL &bFlat, std::string &strError )
{
    std::string         strUnpacked;
    const std::string  *pText = &strData;

    if ( Decompress::IsGzip( strData ) )
    {
        if ( ! Decompress::Gunzip( strData, strUnpacked, strError, (size_t)1 << 34 ) )
        {
            strError = "can't be unpacked: " + strError;
            return FALSE;
        }
        pText = &strUnpacked;
    }

    SScan                       oScan = { pText->data(), pText->data() + pText->size() };
    std::string                 strWord;
    std::vector<double>         anValues;
    std::vector<std::string>    astrValues;
    int                         nFound = -1;

    aoStrands.clear();
    bFlat = FALSE;
    for ( ;; )
    {
            // The next `Shape "curve"`; everything else in the file (other
            // shapes, materials, transforms) is passed over.
        const char *pShape = NULL;

        for ( const char *pLook = oScan.pAt; pLook + 5 <= oScan.pEnd; pLook++ )
        {
            pLook = (const char *)memchr( pLook, 'S', (size_t)( oScan.pEnd - pLook ) );
            if ( ! pLook || pLook + 5 > oScan.pEnd )
                break;
            if ( memcmp( pLook, "Shape", 5 ) == 0 )
            {
                pShape = pLook;
                break;
            }
        }
        if ( ! pShape )
            break;
        oScan.pAt = pShape + 5;
        if ( ! oScan.Quoted( strWord ) || strWord != "curve" )
            continue;

        SStrand     oStrand;
        double      nWidth = -1.0;
        double      nWidth0 = -1.0;
        double      nWidth1 = -1.0;
        int         nOwnBasis = BASIS_BEZIER;
        int         nDegree = 3;

        while ( oScan.Quoted( strWord ) )
        {
            size_t      nSpace = strWord.rfind( ' ' );
            std::string strName = ( nSpace == std::string::npos ) ? strWord : strWord.substr( nSpace + 1 );
            std::string strType = ( nSpace == std::string::npos ) ? std::string() : strWord.substr( 0, nSpace );

            if ( strType == "string" || strType == "spectrum" || strType == "texture" )
            {
                if ( ! oScan.Strings( astrValues ) || astrValues.empty() )
                {
                    strError = "has a curve whose \"" + strName + "\" can't be read";
                    return FALSE;
                }
                if ( strName == "type" )
                {
                    if ( astrValues[ 0 ] == "flat" || astrValues[ 0 ] == "ribbon" )
                        bFlat = TRUE;
                    else if ( astrValues[ 0 ] != "cylinder" )
                    {
                        strError = "has a curve of the unknown type \"" + astrValues[ 0 ] + "\"";
                        return FALSE;
                    }
                }
                else if ( strName == "basis" )
                {
                    if ( astrValues[ 0 ] == "bezier" )
                        nOwnBasis = BASIS_BEZIER;
                    else if ( astrValues[ 0 ] == "bspline" )
                        nOwnBasis = BASIS_BSPLINE;
                    else
                    {
                        strError = "has a curve of the unknown basis \"" + astrValues[ 0 ] + "\"";
                        return FALSE;
                    }
                }
                continue;
            }
            if ( ! oScan.Numbers( anValues ) )
            {
                strError = "has a curve whose \"" + strName + "\" can't be read";
                return FALSE;
            }
            if ( strName == "P" )
                oStrand.anPoints = anValues;
            else if ( strName == "width" && ! anValues.empty() )
                nWidth = anValues[ 0 ];
            else if ( strName == "width0" && ! anValues.empty() )
                nWidth0 = anValues[ 0 ];
            else if ( strName == "width1" && ! anValues.empty() )
                nWidth1 = anValues[ 0 ];
            else if ( strName == "degree" && ! anValues.empty() )
                nDegree = (int)anValues[ 0 ];
        }
        if ( nDegree != 3 )
        {
            strError = "has a curve of degree " + std::to_string( nDegree ) + "; Ray reads cubic curves";
            return FALSE;
        }
        if ( oStrand.anPoints.size() < 12 || ( oStrand.anPoints.size() % 3 ) != 0 ||
             ( nOwnBasis == BASIS_BEZIER && ( ( oStrand.anPoints.size() / 3 ) - 1 ) % 3 != 0 ) )
        {
            strError = "has a curve with " + std::to_string( oStrand.anPoints.size() / 3 ) + " points; a cubic curve has 4, and 3 more a piece";
            return FALSE;
        }
        if ( nFound >= 0 && nFound != nOwnBasis )
        {
            strError = "mixes Bezier and B-spline curves";
            return FALSE;
        }
        nFound = nOwnBasis;
        oStrand.anWidths.assign( oStrand.anPoints.size() / 3, -1.0 );
        oStrand.nRootWidth = ( nWidth0 >= 0.0 ) ? nWidth0 : ( ( nWidth >= 0.0 ) ? nWidth : 1.0 );
        oStrand.nTipWidth = ( nWidth1 >= 0.0 ) ? nWidth1 : ( ( nWidth >= 0.0 ) ? nWidth : 1.0 );
        oStrand.bObject = TRUE;
        aoStrands.push_back( std::move( oStrand ) );
    }
    if ( aoStrands.empty() )
    {
        strError = "has no curves (Ray reads pbrt's `Shape \"curve\"` lists)";
        return FALSE;
    }
    nBasis = nFound;
    return TRUE;
}

void CCurves::ToJson( IASLib::CObjectNode &oNode )
{
    CLocalShape::ToJson( oNode );
}

BOOL CCurves::FromJson( const IASLib::CJsonNode &oNode )
{
    return CLocalShape::FromJson( oNode );
}
