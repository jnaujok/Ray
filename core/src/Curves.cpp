/*************************************************************************
*   CCurves                                                              *
*                                                                        *
*   Strands of hair, fur, grass or wire. See Curves.h.                   *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

    #include "Globals.h"

#include "Curves.h"
#include "SceneJson.h"
#include "SharedCurves.h"
#include "Decompress.h"

#include <algorithm>
#include <math.h>
#include <stdlib.h>
#include <string.h>


DYNAMIC_IMPLEMENTS( CCurves, "curves" );

namespace
{
    const int   MAX_DEPTH = 8;          // halvings of a segment, at most
    const int   TREE_DEPTH = 2;         // of those, done when the tree is built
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

        // A Bezier piece in the ray's frame: dropped if the ray can't touch
        // it, halved while it still bends, then solved as a straight piece.
    void CurvedPiece( const double anPoints[ 4 ][ 4 ], const double anStart[ 3 ], const double anEnd[ 3 ], double nFrom, double nTo,
                      int nDepth, int nEnds, int nSegment, SSearch &oSearch )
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
                    return;
            }
            else if ( ( nHighest + nWidest ) < oSearch.nLow || ( nLowest - nWidest ) > oSearch.nBest )
                return;
        }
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

        // Reads a width: a number, or [root, tip].
    BOOL ReadWidth( const IASLib::CJsonNode &oNode, double &nRoot, double &nTip )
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

    void WriteWidth( IASLib::CObjectNode &oNode, double nRoot, double nTip )
    {
        if ( nRoot == nTip )
            oNode.put( "width", RayJson::Rounded( nRoot ) );
        else
            oNode.putArray( "width" )->add( RayJson::Rounded( nRoot ) )->add( RayJson::Rounded( nTip ) );
    }
}


CCurves::CCurves( void ) :
    m_nBasis( BASIS_CATMULL_ROM ),
    m_bFlat( FALSE ),
    m_bThrough( FALSE ),
    m_nRootWidth( 0.01 ),
    m_nTipWidth( 0.01 ),
    m_nSize( 0.0 )
{
    for ( int c = 0; c < 3; c++ )
        m_anLow[ c ] = m_anHigh[ c ] = 0.0;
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

void CCurves::AddSegment( const double anBezier[ 4 ][ 4 ], int nStrand, int nInStrand, int nOfStrand )
{
    SSegment oSegment;

    for ( int i = 0; i < 4; i++ )
    {
        for ( int c = 0; c < 4; c++ )
            oSegment.anPoints[ i ][ c ] = anBezier[ i ][ c ];
            // A spline can swing a radius below 0 between its points.
        if ( oSegment.anPoints[ i ][ 3 ] < 0.0 )
            oSegment.anPoints[ i ][ 3 ] = 0.0;
    }
    oSegment.nStrand = nStrand;
    oSegment.nInStrand = nInStrand;
    oSegment.nOfStrand = nOfStrand;
    m_aoSegments.push_back( oSegment );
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

void CCurves::MakeParts( int nSegment )
{
    const SSegment &oSegment = m_aoSegments[ (size_t)nSegment ];
    double          nWidest = 0.0;

    for ( int i = 0; i < 4; i++ )
        nWidest = ( oSegment.anPoints[ i ][ 3 ] > nWidest ) ? oSegment.anPoints[ i ][ 3 ] : nWidest;
    if ( ! ( nWidest > 0.0 ) )
        return;         // nothing to see

        // Its nearly straight parts, each with a box in the tree: halved
        // here while it bends by more than its width, and the rest of the
        // way (to a twentieth of its width) when a ray tests it.
    int nWhole = Halvings( oSegment.anPoints, FLATNESS * 2.0 * nWidest, MAX_DEPTH );
    int nNow = Halvings( oSegment.anPoints, 2.0 * nWidest, TREE_DEPTH );
    int nEnds = ( ( oSegment.nInStrand == 0 ) ? 1 : 0 ) | ( ( oSegment.nInStrand == oSegment.nOfStrand - 1 ) ? 2 : 0 );

    std::vector<SPart> aoParts( 1 );

    for ( int i = 0; i < 4; i++ )
    {
        for ( int c = 0; c < 4; c++ )
            aoParts[ 0 ].anPoints[ i ][ c ] = oSegment.anPoints[ i ][ c ];
    }
    for ( int c = 0; c < 3; c++ )
    {
        aoParts[ 0 ].anStart[ c ] = oSegment.anStart[ c ];
        aoParts[ 0 ].anEnd[ c ] = oSegment.anEnd[ c ];
    }
    aoParts[ 0 ].nFrom = 0.0;
    aoParts[ 0 ].nTo = 1.0;
    aoParts[ 0 ].nSegment = nSegment;
    aoParts[ 0 ].nDepth = nWhole - nNow;
    aoParts[ 0 ].nEnds = nEnds;
    for ( int nLevel = 0; nLevel < nNow; nLevel++ )
    {
        std::vector<SPart> aoHalves;

        for ( size_t n = 0; n < aoParts.size(); n++ )
        {
            SPart oFirst = aoParts[ n ], oSecond = aoParts[ n ];

            Halve( aoParts[ n ].anPoints, oFirst.anPoints, oSecond.anPoints );
            oFirst.nTo = oSecond.nFrom = 0.5 * ( aoParts[ n ].nFrom + aoParts[ n ].nTo );
            oFirst.nEnds &= 1;
            oSecond.nEnds &= 2;
            EndDirection( oSecond.anPoints, FALSE, oSecond.anStart );
            for ( int c = 0; c < 3; c++ )
                oFirst.anEnd[ c ] = oSecond.anStart[ c ];
            aoHalves.push_back( oFirst );
            aoHalves.push_back( oSecond );
        }
        aoParts.swap( aoHalves );
    }
    m_aoParts.insert( m_aoParts.end(), aoParts.begin(), aoParts.end() );
}

BOOL CCurves::PrepareShape( void )
{
    m_aoSegments.clear();
    m_aoParts.clear();
    m_aoNodes.clear();
    m_anOrder.clear();
    if ( ! ( m_nRootWidth >= 0.0 && m_nTipWidth >= 0.0 ) || ! ( ( m_nRootWidth + m_nTipWidth ) > 0.0 ) )
    {
        RayJson::CWhere oWhere( "width" );

        return RayJson::Fail( "must be more than 0 (the root or the tip may be 0)" );
    }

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
        if ( (int)oStrand.anWidths.size() != nPoints )
            return RayJson::Fail( "needs a width (or none) for each point" );

            // Each point with its radius: its own width, or the strand's
            // (else the object's) from root to tip.
        std::vector<double> anAll( (size_t)nPoints * 4 );
        double              nRoot = ( oStrand.nRootWidth >= 0.0 ) ? oStrand.nRootWidth : m_nRootWidth;
        double              nTip = ( oStrand.nRootWidth >= 0.0 ) ? oStrand.nTipWidth : m_nTipWidth;

        for ( int n = 0; n < nPoints; n++ )
        {
            double nWidth = oStrand.anWidths[ (size_t)n ];

            if ( nWidth < 0.0 )
                nWidth = nRoot + ( ( nTip - nRoot ) * n / ( nPoints - 1 ) );
            for ( int c = 0; c < 3; c++ )
                anAll[ ( (size_t)n * 4 ) + c ] = oStrand.anPoints[ ( (size_t)n * 3 ) + c ];
            anAll[ ( (size_t)n * 4 ) + 3 ] = 0.5 * nWidth;
        }

        double anBezier[ 4 ][ 4 ];

        if ( m_nBasis == BASIS_BEZIER )
        {
            int nPieces = ( nPoints - 1 ) / 3;

            for ( int nPiece = 0; nPiece < nPieces; nPiece++ )
            {
                for ( int i = 0; i < 4; i++ )
                {
                    for ( int c = 0; c < 4; c++ )
                        anBezier[ i ][ c ] = anAll[ ( (size_t)( ( nPiece * 3 ) + i ) * 4 ) + c ];
                }
                AddSegment( anBezier, (int)nStrand, nPiece, nPieces );
            }
            continue;
        }
        if ( m_nBasis == BASIS_LINEAR )
        {
            for ( int nPiece = 0; nPiece < nPoints - 1; nPiece++ )
            {
                const double *anA = &anAll[ (size_t)nPiece * 4 ];
                const double *anB = anA + 4;

                for ( int c = 0; c < 4; c++ )
                {
                    anBezier[ 0 ][ c ] = anA[ c ];
                    anBezier[ 1 ][ c ] = anA[ c ] + ( ( anB[ c ] - anA[ c ] ) / 3.0 );
                    anBezier[ 2 ][ c ] = anA[ c ] + ( ( anB[ c ] - anA[ c ] ) * 2.0 / 3.0 );
                    anBezier[ 3 ][ c ] = anB[ c ];
                }
                AddSegment( anBezier, (int)nStrand, nPiece, nPoints - 1 );
            }
            continue;
        }

            // A spline: a point is added before the first and after the
            // last (each end's neighbor mirrored through it), so the curve
            // runs from the first point to the last.
        std::vector<double> anSpline( (size_t)( nPoints + 2 ) * 4 );

        for ( int c = 0; c < 4; c++ )
        {
            anSpline[ (size_t)c ] = ( 2.0 * anAll[ (size_t)c ] ) - anAll[ 4 + (size_t)c ];
            anSpline[ ( (size_t)( nPoints + 1 ) * 4 ) + c ] = ( 2.0 * anAll[ ( (size_t)( nPoints - 1 ) * 4 ) + c ] ) -
                                                             anAll[ ( (size_t)( nPoints - 2 ) * 4 ) + c ];
        }
        for ( size_t n = 0; n < anAll.size(); n++ )
            anSpline[ 4 + n ] = anAll[ n ];
        for ( int nPiece = 0; nPiece < nPoints - 1; nPiece++ )
        {
            const double *anP = &anSpline[ (size_t)nPiece * 4 ];

            for ( int c = 0; c < 4; c++ )
            {
                double a = anP[ c ], b = anP[ 4 + c ], d = anP[ 8 + c ], e = anP[ 12 + c ];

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
            AddSegment( anBezier, (int)nStrand, nPiece, nPoints - 1 );
        }
    }

        // Where two pieces of a strand meet, both end at the plane that
        // halves the angle between them; then each piece's parts.
    for ( size_t n = 0; n < m_aoSegments.size(); n++ )
    {
        EndDirection( m_aoSegments[ n ].anPoints, FALSE, m_aoSegments[ n ].anStart );
        EndDirection( m_aoSegments[ n ].anPoints, TRUE, m_aoSegments[ n ].anEnd );
    }
    for ( size_t n = 0; n + 1 < m_aoSegments.size(); n++ )
    {
        SSegment &oThis = m_aoSegments[ n ];
        SSegment &oNext = m_aoSegments[ n + 1 ];
        double    anBoth[ 3 ];

        if ( oNext.nStrand != oThis.nStrand )
            continue;
        for ( int c = 0; c < 3; c++ )
            anBoth[ c ] = oThis.anEnd[ c ] + oNext.anStart[ c ];
        if ( ( ( anBoth[ 0 ] * anBoth[ 0 ] ) + ( anBoth[ 1 ] * anBoth[ 1 ] ) + ( anBoth[ 2 ] * anBoth[ 2 ] ) ) < 1e-12 )
            continue;       // the strand doubles back on itself: each cut square
        Normalize( anBoth );
        for ( int c = 0; c < 3; c++ )
            oThis.anEnd[ c ] = oNext.anStart[ c ] = anBoth[ c ];
    }
    for ( size_t n = 0; n < m_aoSegments.size(); n++ )
        MakeParts( (int)n );
    BuildTree();
    return TRUE;
}

void CCurves::BuildTree( void )
{
    for ( int c = 0; c < 3; c++ )
        m_anLow[ c ] = m_anHigh[ c ] = 0.0;
    m_nSize = 0.0;
    m_anOrder.resize( m_aoParts.size() );
    for ( size_t n = 0; n < m_aoParts.size(); n++ )
        m_anOrder[ n ] = (int)n;
    m_aoNodes.reserve( m_aoParts.size() );
    if ( m_aoParts.empty() )
        return;
    BuildNode( 0, (int)m_aoParts.size() );
    for ( int c = 0; c < 3; c++ )
    {
        m_anLow[ c ] = m_aoNodes[ 0 ].anLow[ c ];
        m_anHigh[ c ] = m_aoNodes[ 0 ].anHigh[ c ];
        m_nSize += m_anHigh[ c ] - m_anLow[ c ];
    }
}

int CCurves::BuildNode( int nFirst, int nCount )
{
    SNode oNode;
    int   nIndex = (int)m_aoNodes.size();

    for ( int c = 0; c < 3; c++ )
    {
        oNode.anLow[ c ] = 1e300;
        oNode.anHigh[ c ] = -1e300;
    }
    for ( int n = nFirst; n < nFirst + nCount; n++ )
    {
        const SPart &oPart = m_aoParts[ (size_t)m_anOrder[ (size_t)n ] ];
        double       nWidest = 0.0;

            // A Bezier curve lies inside the hull of its points, and its
            // radius never passes the largest of theirs.
        for ( int i = 0; i < 4; i++ )
            nWidest = ( oPart.anPoints[ i ][ 3 ] > nWidest ) ? oPart.anPoints[ i ][ 3 ] : nWidest;
        for ( int i = 0; i < 4; i++ )
        {
            for ( int c = 0; c < 3; c++ )
            {
                double nLowest = oPart.anPoints[ i ][ c ] - nWidest;
                double nHighest = oPart.anPoints[ i ][ c ] + nWidest;

                oNode.anLow[ c ] = ( nLowest < oNode.anLow[ c ] ) ? nLowest : oNode.anLow[ c ];
                oNode.anHigh[ c ] = ( nHighest > oNode.anHigh[ c ] ) ? nHighest : oNode.anHigh[ c ];
            }
        }
    }
    oNode.nLeft = oNode.nRight = -1;
    oNode.nFirst = nFirst;
    oNode.nCount = nCount;
    m_aoNodes.push_back( oNode );
    if ( nCount <= 2 )
        return nIndex;

        // Split at the median of the parts' middles along the widest axis.
    int nAxis = 0;

    for ( int c = 1; c < 3; c++ )
    {
        if ( ( oNode.anHigh[ c ] - oNode.anLow[ c ] ) > ( oNode.anHigh[ nAxis ] - oNode.anLow[ nAxis ] ) )
            nAxis = c;
    }
    std::vector<int>::iterator itFirst = m_anOrder.begin() + nFirst;

    std::nth_element( itFirst, itFirst + ( nCount / 2 ), itFirst + nCount, [this, nAxis]( int a, int b )
    {
        const SPart &oA = m_aoParts[ (size_t)a ];
        const SPart &oB = m_aoParts[ (size_t)b ];
        double       nA = oA.anPoints[ 0 ][ nAxis ] + oA.anPoints[ 3 ][ nAxis ];
        double       nB = oB.anPoints[ 0 ][ nAxis ] + oB.anPoints[ 3 ][ nAxis ];

        return ( nA < nB ) || ( nA == nB && a < b );
    } );

    int nLeft = BuildNode( nFirst, nCount / 2 );
    int nRight = BuildNode( nFirst + ( nCount / 2 ), nCount - ( nCount / 2 ) );

    m_aoNodes[ (size_t)nIndex ].nLeft = nLeft;
    m_aoNodes[ (size_t)nIndex ].nRight = nRight;
    return nIndex;
}

    // Where a ray enters a box, if it does before nFar: FALSE if it misses.
static inline BOOL EntersBox( const double anLow[ 3 ], const double anHigh[ 3 ], const double anOrigin[ 3 ],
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
    if ( m_aoNodes.empty() )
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

    int     anStack[ 96 ];
    int     nTop = 0;
    double  nEnter;

    if ( ! EntersBox( m_aoNodes[ 0 ].anLow, m_aoNodes[ 0 ].anHigh, oSearch.anOrigin, anInverse, anDirection, oSearch.nLow,
                      oSearch.nBest, nEnter ) )
        return FALSE;
    anStack[ nTop++ ] = 0;
    while ( nTop > 0 )
    {
        const SNode &oNode = m_aoNodes[ (size_t)anStack[ --nTop ] ];

        if ( oNode.nLeft < 0 )
        {
            for ( int n = oNode.nFirst; n < oNode.nFirst + oNode.nCount; n++ )
            {
                const SPart &oPart = m_aoParts[ (size_t)m_anOrder[ (size_t)n ] ];
                double       anInFrame[ 4 ][ 4 ];

                for ( int i = 0; i < 4; i++ )
                {
                    double anFrom[ 3 ] = { oPart.anPoints[ i ][ 0 ] - oSearch.anOrigin[ 0 ], oPart.anPoints[ i ][ 1 ] - oSearch.anOrigin[ 1 ],
                                           oPart.anPoints[ i ][ 2 ] - oSearch.anOrigin[ 2 ] };

                    anInFrame[ i ][ 0 ] = ( anFrom[ 0 ] * oSearch.anX[ 0 ] ) + ( anFrom[ 1 ] * oSearch.anX[ 1 ] ) + ( anFrom[ 2 ] * oSearch.anX[ 2 ] );
                    anInFrame[ i ][ 1 ] = ( anFrom[ 0 ] * oSearch.anY[ 0 ] ) + ( anFrom[ 1 ] * oSearch.anY[ 1 ] ) + ( anFrom[ 2 ] * oSearch.anY[ 2 ] );
                    anInFrame[ i ][ 2 ] = ( anFrom[ 0 ] * oSearch.anZ[ 0 ] ) + ( anFrom[ 1 ] * oSearch.anZ[ 1 ] ) + ( anFrom[ 2 ] * oSearch.anZ[ 2 ] );
                    anInFrame[ i ][ 3 ] = oPart.anPoints[ i ][ 3 ];
                }

                double anStart[ 3 ], anEnd[ 3 ];

                anStart[ 0 ] = ( oPart.anStart[ 0 ] * oSearch.anX[ 0 ] ) + ( oPart.anStart[ 1 ] * oSearch.anX[ 1 ] ) + ( oPart.anStart[ 2 ] * oSearch.anX[ 2 ] );
                anStart[ 1 ] = ( oPart.anStart[ 0 ] * oSearch.anY[ 0 ] ) + ( oPart.anStart[ 1 ] * oSearch.anY[ 1 ] ) + ( oPart.anStart[ 2 ] * oSearch.anY[ 2 ] );
                anStart[ 2 ] = ( oPart.anStart[ 0 ] * oSearch.anZ[ 0 ] ) + ( oPart.anStart[ 1 ] * oSearch.anZ[ 1 ] ) + ( oPart.anStart[ 2 ] * oSearch.anZ[ 2 ] );
                anEnd[ 0 ] = ( oPart.anEnd[ 0 ] * oSearch.anX[ 0 ] ) + ( oPart.anEnd[ 1 ] * oSearch.anX[ 1 ] ) + ( oPart.anEnd[ 2 ] * oSearch.anX[ 2 ] );
                anEnd[ 1 ] = ( oPart.anEnd[ 0 ] * oSearch.anY[ 0 ] ) + ( oPart.anEnd[ 1 ] * oSearch.anY[ 1 ] ) + ( oPart.anEnd[ 2 ] * oSearch.anY[ 2 ] );
                anEnd[ 2 ] = ( oPart.anEnd[ 0 ] * oSearch.anZ[ 0 ] ) + ( oPart.anEnd[ 1 ] * oSearch.anZ[ 1 ] ) + ( oPart.anEnd[ 2 ] * oSearch.anZ[ 2 ] );
                CurvedPiece( anInFrame, anStart, anEnd, oPart.nFrom, oPart.nTo, oPart.nDepth, oPart.nEnds, oPart.nSegment, oSearch );
                if ( bAny && oSearch.bHit )
                    break;
            }
            if ( bAny && oSearch.bHit )
                break;
            continue;
        }

            // The nearer child first, so the farther one is often skipped.
        const SNode &oLeft = m_aoNodes[ (size_t)oNode.nLeft ];
        const SNode &oRight = m_aoNodes[ (size_t)oNode.nRight ];
        double       nEnterLeft = 0.0, nEnterRight = 0.0;
        BOOL         bLeft = EntersBox( oLeft.anLow, oLeft.anHigh, oSearch.anOrigin, anInverse, anDirection, oSearch.nLow, oSearch.nBest, nEnterLeft );
        BOOL         bRight = EntersBox( oRight.anLow, oRight.anHigh, oSearch.anOrigin, anInverse, anDirection, oSearch.nLow, oSearch.nBest, nEnterRight );

        if ( nTop > 93 )
            continue;       // deeper than any tree built here goes
        if ( bLeft && bRight )
        {
            if ( nEnterLeft <= nEnterRight )
            {
                anStack[ nTop++ ] = oNode.nRight;
                anStack[ nTop++ ] = oNode.nLeft;
            }
            else
            {
                anStack[ nTop++ ] = oNode.nLeft;
                anStack[ nTop++ ] = oNode.nRight;
            }
        }
        else if ( bLeft )
            anStack[ nTop++ ] = oNode.nLeft;
        else if ( bRight )
            anStack[ nTop++ ] = oNode.nRight;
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
    double          nNear = 1e-7 * ( m_nSize + 1e-3 );
    const CRay     *pRay = CRay::Shading();
    const SRayHit  *pHit = pRay ? pRay->HitOf( this ) : NULL;

    if ( pHit && pHit->nIndex >= 0 && pHit->nIndex < (int)m_aoSegments.size() &&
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

    for ( size_t n = 0; n < m_aoNodes.size(); n++ )
    {
        const SNode &oNode = m_aoNodes[ n ];
        double       nPad = 1e-6 * ( m_nSize + 1e-3 );

        if ( oNode.nLeft >= 0 )
            continue;
        if ( anPoint[ 0 ] < oNode.anLow[ 0 ] - nPad || anPoint[ 0 ] > oNode.anHigh[ 0 ] + nPad ||
             anPoint[ 1 ] < oNode.anLow[ 1 ] - nPad || anPoint[ 1 ] > oNode.anHigh[ 1 ] + nPad ||
             anPoint[ 2 ] < oNode.anLow[ 2 ] - nPad || anPoint[ 2 ] > oNode.anHigh[ 2 ] + nPad )
            continue;
        for ( int nWhich = oNode.nFirst; nWhich < oNode.nFirst + oNode.nCount; nWhich++ )
        {
            const SPart    &oPart = m_aoParts[ (size_t)m_anOrder[ (size_t)nWhich ] ];
            const SSegment &oSegment = m_aoSegments[ (size_t)oPart.nSegment ];

            for ( int nStep = 0; nStep <= 16; nStep++ )
            {
                double nAt = oPart.nFrom + ( ( oPart.nTo - oPart.nFrom ) * nStep / 16.0 );
                double anOn[ 4 ], anSlope[ 4 ];

                Evaluate( oSegment, nAt, anOn, anSlope );

                double nFar = sqrt( ( ( anPoint[ 0 ] - anOn[ 0 ] ) * ( anPoint[ 0 ] - anOn[ 0 ] ) ) +
                                    ( ( anPoint[ 1 ] - anOn[ 1 ] ) * ( anPoint[ 1 ] - anOn[ 1 ] ) ) +
                                    ( ( anPoint[ 2 ] - anOn[ 2 ] ) * ( anPoint[ 2 ] - anOn[ 2 ] ) ) );
                double nOff = m_bFlat ? ( ( nFar > anOn[ 3 ] ) ? nFar - anOn[ 3 ] : 0.0 ) : ABS( nFar - anOn[ 3 ] );

                if ( nOff < nBest )
                {
                    nBest = nOff;
                    oFound.nSegment = oPart.nSegment;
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
    RayShared::CurveFrame<double>( &m_aoSegments[ (size_t)oFound.nSegment ].anPoints[ 0 ][ 0 ], oFound.nAlong, anPoint,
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
    Evaluate( m_aoSegments[ (size_t)oFound.nSegment ], oFound.nAlong, anAxis, anSlope );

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

    const SSegment &oSegment = m_aoSegments[ (size_t)oFound.nSegment ];

    nV = (FLT)( ( oSegment.nInStrand + oFound.nAlong ) / oSegment.nOfStrand );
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
        anLow[ c ] = (FLT)m_anLow[ c ];
        anHigh[ c ] = (FLT)m_anHigh[ c ];
    }
}

void CCurves::LocalTriangles( int nSegments, std::vector<FLT> &anPositions, std::vector<FLT> &anNormals )
{
        // Thin tubes for the editor's preview: fewer sides and steps the
        // more strands there are.
    int nSides = ( m_aoSegments.size() > 2000 ) ? 3 : 6;
    int nSteps = ( m_aoSegments.size() > 2000 ) ? 1 : ( ( nSegments > 16 ) ? 4 : 2 );

    for ( size_t n = 0; n < m_aoSegments.size(); n++ )
    {
        const SSegment &oSegment = m_aoSegments[ n ];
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
