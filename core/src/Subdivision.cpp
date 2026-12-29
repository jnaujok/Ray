/*************************************************************************
*   Subdivision.cpp                                                      *
*                                                                        *
*   Catmull and Clark's surfaces from a cage (see Subdivision.h).        *
*                                                                        *
*   What is cut is kept as lists: each face's corners (a point and an    *
*   edge each), and each edge's ends and sharpness. A cut's points are   *
*   the old points, then one an edge, then one a face; its faces one a   *
*   corner; its edges the two halves of each old one, then one a corner, *
*   from the corner's edge to its face. So nothing need be looked up to  *
*   make them, and their numbers are the same wherever the points are.   *
*                                                                        *
*   Whatever is cut with the faces is a channel: numbers at the points,  *
*   or (surface coordinates) at the corners, where a seam gives a point  *
*   more than one value.                                                 *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#include "Globals.h"
#include "Parallel.h"
#include "Subdivision.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <unordered_map>

namespace RaySubdivision
{

namespace
{
        // nFirst to nLast of nCount things at a time, on every core.
    template <class DO> void InBlocks( size_t nCount, const DO &Do )
    {
        const size_t BLOCK = 8192;
        int          nBlocks = (int)( ( nCount + BLOCK - 1 ) / BLOCK );

        RayParallel::For( nBlocks, [ & ]( int nBlock )
        {
            Do( (size_t)nBlock * BLOCK, (std::min)( nCount, ( (size_t)nBlock + 1 ) * BLOCK ) );
        } );
    }

        // The faces, cut so many times.
    struct SLevel
    {
        size_t                      nPoints = 0;
        std::vector<int>            anFirst;        // each face's first corner, and the end
        std::vector<int>            anCorner;       // each corner's point
        std::vector<int>            anEdge;         // the edge from each corner to its face's next
        std::vector<int>            anEnds;         // two points an edge
        std::vector<float>          anSharp;        // one an edge
        std::vector<unsigned char>  anSides;        // how many faces have the edge (3: more than two)
        std::vector<float>          anPointSharp;   // one a point

        size_t  Faces( void ) const { return anFirst.size() - 1; }
        size_t  Edges( void ) const { return anSharp.size(); }
        size_t  Corners( void ) const { return anCorner.size(); }
    };

    struct SChannel
    {
        int                         nWidth = 3;
        BOOL                        bAtCorners = FALSE;     // its own values at the corners, not the points'
        BOOL                        bLinear = FALSE;
        std::vector<int>            anValue;                // each corner's value, for bAtCorners
        std::vector<double>         adValues;               // nWidth each

        const int  *ValueOf( const SLevel &oLevel ) const { return bAtCorners ? anValue.data() : oLevel.anCorner.data(); }
    };

        // How a point is smoothed: 0 smooth, 1 along two sharp edges, 2 not
        // at all; by the edges as sharp as they are, and as sharp as they
        // are when next cut.
    enum ERule { RULE_SMOOTH = 0, RULE_CREASE, RULE_CORNER };

    struct SPointRule
    {
        int                         nEdges = 0;
        int                         nFaces = 0;
        int                         nNow = 0;       // sharp edges
        int                         nNext = 0;      // those still sharp after this cut
        float                       nFade = 0.0f;   // the sum of the sharpness of those that won't be
        unsigned char               nRuleNow = RULE_SMOOTH;
        unsigned char               nRuleNext = RULE_SMOOTH;
        float                       nWeight = 1.0f; // of the first of the two
    };

    inline float Duller( float nSharp )
    {
        return ( nSharp >= (float)SHARP ) ? nSharp : ( nSharp > 1.0f ) ? nSharp - 1.0f : 0.0f;
    }

    void PointRules( const SLevel &oLevel, std::vector<SPointRule> &aoRules )
    {
        aoRules.assign( oLevel.nPoints, SPointRule() );
        for ( int nPoint : oLevel.anCorner )
            aoRules[ (size_t)nPoint ].nFaces++;
        for ( size_t nEdge = 0; nEdge < oLevel.Edges(); nEdge++ )
        {
            float nSharp = oLevel.anSharp[ nEdge ];

            for ( int nEnd = 0; nEnd < 2; nEnd++ )
            {
                SPointRule &oRule = aoRules[ (size_t)oLevel.anEnds[ nEdge * 2 + (size_t)nEnd ] ];

                oRule.nEdges++;
                if ( nSharp > 0.0f )
                {
                    oRule.nNow++;
                    if ( Duller( nSharp ) > 0.0f )
                        oRule.nNext++;
                    else
                        oRule.nFade += nSharp;
                }
            }
        }
        InBlocks( oLevel.nPoints, [ & ]( size_t nFirst, size_t nLast )
        {
            for ( size_t nPoint = nFirst; nPoint < nLast; nPoint++ )
            {
                SPointRule &oRule = aoRules[ nPoint ];
                float       nSharp = oLevel.anPointSharp[ nPoint ];
                int         nFading = oRule.nNow - oRule.nNext;
                    // Where an edge of more than two faces ends, there are
                    // more faces than edges, and no smooth place for it.
                BOOL        bOdd = ( oRule.nFaces != oRule.nEdges ) ? TRUE : FALSE;
                auto        Of = [ bOdd ]( float nPointSharp, int nEdges )
                {
                    return (unsigned char)( ( nPointSharp > 0.0f || nEdges > 2 || ( bOdd && nEdges < 2 ) ) ? RULE_CORNER :
                                            ( nEdges == 2 ) ? RULE_CREASE : RULE_SMOOTH );
                };

                oRule.nRuleNow = Of( nSharp, oRule.nNow );
                oRule.nRuleNext = Of( Duller( nSharp ), oRule.nNext );
                if ( oRule.nRuleNow != oRule.nRuleNext )
                {
                        // Partly sharp: between the two, by how much is left.
                    if ( nSharp > 0.0f && Duller( nSharp ) == 0.0f )
                    {
                        oRule.nFade += nSharp;
                        nFading++;
                    }
                    oRule.nWeight = nFading ? (std::min)( 1.0f, oRule.nFade / (float)nFading ) : 1.0f;
                }
            }
        } );
    }

        // For values at the corners: the values at each edge's ends (as its
        // first face has them), whether both its faces have the same, and
        // whether a point's edges all are so.
    struct SSeams
    {
        std::vector<int>            anEnds;
        std::vector<unsigned char>  abWhole;
        std::vector<unsigned char>  abInside;       // one a point
        std::vector<int>            anOf;           // each point's value, if it is inside
    };

    void FindSeams( const SLevel &oLevel, const SChannel &oChannel, SSeams &oSeams )
    {
        const int *pnValue = oChannel.ValueOf( oLevel );

        oSeams.anEnds.assign( oLevel.Edges() * 2, -1 );
        oSeams.abWhole.assign( oLevel.Edges(), 0 );
        oSeams.abInside.assign( oLevel.nPoints, 1 );
        oSeams.anOf.assign( oLevel.nPoints, -1 );
        for ( size_t nFace = 0; nFace < oLevel.Faces(); nFace++ )
        {
            size_t nFirst = (size_t)oLevel.anFirst[ nFace ], nEnd = (size_t)oLevel.anFirst[ nFace + 1 ];

            for ( size_t nCorner = nFirst; nCorner < nEnd; nCorner++ )
            {
                size_t nNext = ( nCorner + 1 < nEnd ) ? nCorner + 1 : nFirst;
                size_t nEdge = (size_t)oLevel.anEdge[ nCorner ];
                size_t nPoint = (size_t)oLevel.anCorner[ nCorner ];
                int    nTurned = ( oLevel.anEnds[ nEdge * 2 ] == oLevel.anCorner[ nCorner ] ) ? 0 : 1;
                int    nA = pnValue[ nTurned ? nNext : nCorner ], nB = pnValue[ nTurned ? nCorner : nNext ];

                if ( oSeams.anEnds[ nEdge * 2 ] < 0 )
                {
                    oSeams.anEnds[ nEdge * 2 ] = nA;
                    oSeams.anEnds[ nEdge * 2 + 1 ] = nB;
                }
                else
                    oSeams.abWhole[ nEdge ] = ( oLevel.anSides[ nEdge ] == 2 && oSeams.anEnds[ nEdge * 2 ] == nA && oSeams.anEnds[ nEdge * 2 + 1 ] == nB ) ? 1 : 0;
                if ( oSeams.anOf[ nPoint ] < 0 )
                    oSeams.anOf[ nPoint ] = pnValue[ nCorner ];
                else if ( oSeams.anOf[ nPoint ] != pnValue[ nCorner ] )
                    oSeams.abInside[ nPoint ] = 0;
            }
        }
        for ( size_t nEdge = 0; nEdge < oLevel.Edges(); nEdge++ )
        {
            if ( ! oSeams.abWhole[ nEdge ] )
                oSeams.abInside[ (size_t)oLevel.anEnds[ nEdge * 2 ] ] = oSeams.abInside[ (size_t)oLevel.anEnds[ nEdge * 2 + 1 ] ] = 0;
        }
    }

        // The sums a point's new place is made from, over its edges' other
        // ends: all of them, the sharp ones, and those still sharp next time.
    void SumEdges( const SLevel &oLevel, const SChannel &oChannel, const SSeams *pSeams, std::vector<double> &adAll, std::vector<double> &adNow,
                   std::vector<double> *padNext )
    {
        const size_t W = (size_t)oChannel.nWidth;

        adAll.assign( oLevel.nPoints * W, 0.0 );
        adNow.assign( oLevel.nPoints * W, 0.0 );
        if ( padNext )
            padNext->assign( oLevel.nPoints * W, 0.0 );
        for ( size_t nEdge = 0; nEdge < oLevel.Edges(); nEdge++ )
        {
            float nSharp = oLevel.anSharp[ nEdge ];

            for ( size_t nEnd = 0; nEnd < 2; nEnd++ )
            {
                size_t        nPoint = (size_t)oLevel.anEnds[ nEdge * 2 + nEnd ];
                size_t        nOther = (size_t)( pSeams ? pSeams->anEnds : oLevel.anEnds )[ nEdge * 2 + 1 - nEnd ];
                const double *pdFrom = &oChannel.adValues[ nOther * W ];

                for ( size_t w = 0; w < W; w++ )
                {
                    adAll[ nPoint * W + w ] += pdFrom[ w ];
                    if ( nSharp > 0.0f )
                        adNow[ nPoint * W + w ] += pdFrom[ w ];
                    if ( padNext && Duller( nSharp ) > 0.0f )
                        ( *padNext )[ nPoint * W + w ] += pdFrom[ w ];
                }
            }
        }
    }

        // A channel's values after a cut (which oLevel is before).
    void CutChannel( const SLevel &oLevel, const std::vector<SPointRule> &aoRules, SChannel &oChannel )
    {
        const size_t            W = (size_t)oChannel.nWidth;
        const int              *pnValue = oChannel.ValueOf( oLevel );
        const size_t            nValues = oChannel.adValues.size() / W;
        SSeams                  oSeams;
        const SSeams           *pSeams = oChannel.bAtCorners ? &oSeams : NULL;
        std::vector<double>     adMiddle( oLevel.Faces() * W );
            // The value in the middle of each edge: one, or one a side.
        std::vector<int>        anMiddle( oLevel.Corners() );
        size_t                  nMiddles = oLevel.Edges();

        if ( pSeams )
            FindSeams( oLevel, oChannel, oSeams );

        InBlocks( oLevel.Faces(), [ & ]( size_t nFirst, size_t nLast )
        {
            for ( size_t nFace = nFirst; nFace < nLast; nFace++ )
            {
                int     nFrom = oLevel.anFirst[ nFace ], nTo = oLevel.anFirst[ nFace + 1 ];
                double *pdOut = &adMiddle[ nFace * W ];

                for ( size_t w = 0; w < W; w++ )
                {
                    double dSum = 0.0;

                    for ( int nCorner = nFrom; nCorner < nTo; nCorner++ )
                        dSum += oChannel.adValues[ (size_t)pnValue[ nCorner ] * W + w ];
                    pdOut[ w ] = dSum / (double)( nTo - nFrom );
                }
            }
        } );

        if ( pSeams )
        {
            std::vector<int> anFirstSide( oLevel.Edges(), -1 );

            nMiddles = 0;
            for ( size_t nCorner = 0; nCorner < oLevel.Corners(); nCorner++ )
            {
                size_t nEdge = (size_t)oLevel.anEdge[ nCorner ];

                if ( oSeams.abWhole[ nEdge ] && anFirstSide[ nEdge ] >= 0 )
                    anMiddle[ nCorner ] = anFirstSide[ nEdge ];
                else
                    anMiddle[ nCorner ] = anFirstSide[ nEdge ] = (int)nMiddles++;
            }
        }
        else
            anMiddle = oLevel.anEdge;

            // Each edge's faces' middles, added up.
        std::vector<double> adSides, adFaces, adAll, adNow, adNext;

        if ( ! oChannel.bLinear )
        {
            adSides.assign( oLevel.Edges() * W, 0.0 );
            adFaces.assign( oLevel.nPoints * W, 0.0 );
            for ( size_t nFace = 0; nFace < oLevel.Faces(); nFace++ )
            {
                for ( int nCorner = oLevel.anFirst[ nFace ]; nCorner < oLevel.anFirst[ nFace + 1 ]; nCorner++ )
                {
                    size_t nEdge = (size_t)oLevel.anEdge[ (size_t)nCorner ], nPoint = (size_t)oLevel.anCorner[ (size_t)nCorner ];

                    for ( size_t w = 0; w < W; w++ )
                    {
                        adSides[ nEdge * W + w ] += adMiddle[ nFace * W + w ];
                        adFaces[ nPoint * W + w ] += adMiddle[ nFace * W + w ];
                    }
                }
            }
            SumEdges( oLevel, oChannel, pSeams, adAll, adNow, &adNext );
        }

        std::vector<double> adNew( ( nValues + nMiddles + oLevel.Faces() ) * W );
        std::vector<int>    anPointOf;      // each value's point, for bAtCorners

        if ( pSeams )
        {
            anPointOf.assign( nValues, -1 );
            for ( size_t nCorner = 0; nCorner < oLevel.Corners(); nCorner++ )
                anPointOf[ (size_t)pnValue[ nCorner ] ] = oLevel.anCorner[ nCorner ];
        }
        InBlocks( nValues, [ & ]( size_t nFirst, size_t nLast )
        {
            for ( size_t nValue = nFirst; nValue < nLast; nValue++ )
            {
                int           nPoint = pSeams ? anPointOf[ nValue ] : (int)nValue;
                const double *pdOld = &oChannel.adValues[ nValue * W ];
                double       *pdNew = &adNew[ nValue * W ];

                if ( oChannel.bLinear || nPoint < 0 || ( pSeams && ! oSeams.abInside[ (size_t)nPoint ] ) || aoRules[ (size_t)nPoint ].nEdges == 0 )
                {
                    for ( size_t w = 0; w < W; w++ )
                        pdNew[ w ] = pdOld[ w ];
                    continue;
                }

                const SPointRule &oRule = aoRules[ (size_t)nPoint ];
                auto              By = [ & ]( int nRule, const std::vector<double> &adSharp, size_t w )
                {
                    double n = (double)oRule.nEdges;
                    size_t nAt = (size_t)nPoint * W + w;

                    return ( nRule == RULE_CORNER ) ? pdOld[ w ] : ( nRule == RULE_CREASE ) ? ( adSharp[ nAt ] + 6.0 * pdOld[ w ] ) / 8.0 :
                           pdOld[ w ] * ( n - 2.0 ) / n + ( adAll[ nAt ] + adFaces[ nAt ] ) / ( n * n );
                };

                for ( size_t w = 0; w < W; w++ )
                {
                    pdNew[ w ] = By( oRule.nRuleNow, adNow, w );
                    if ( oRule.nRuleNow != oRule.nRuleNext )
                        pdNew[ w ] = oRule.nWeight * pdNew[ w ] + ( 1.0 - oRule.nWeight ) * By( oRule.nRuleNext, adNext, w );
                }
            }
        } );

            // Where an edge is one, its corners all give the same.
        InBlocks( oLevel.Faces(), [ & ]( size_t nFirst, size_t nLast )
        {
            for ( size_t nFace = nFirst; nFace < nLast; nFace++ )
            {
                int nFrom = oLevel.anFirst[ nFace ], nTo = oLevel.anFirst[ nFace + 1 ];

                for ( int nCorner = nFrom; nCorner < nTo; nCorner++ )
                    if ( pSeams && ! oSeams.abWhole[ (size_t)oLevel.anEdge[ (size_t)nCorner ] ] )
                    {
                        int           nNext = ( nCorner + 1 < nTo ) ? nCorner + 1 : nFrom;
                        const double *pdA = &oChannel.adValues[ (size_t)pnValue[ nCorner ] * W ];
                        const double *pdB = &oChannel.adValues[ (size_t)pnValue[ nNext ] * W ];
                        double       *pdNew = &adNew[ ( nValues + (size_t)anMiddle[ (size_t)nCorner ] ) * W ];

                        for ( size_t w = 0; w < W; w++ )
                            pdNew[ w ] = 0.5 * ( pdA[ w ] + pdB[ w ] );
                    }
            }
        } );

        std::vector<int> anMiddleOf;

        if ( pSeams )
        {
            anMiddleOf.assign( oLevel.Edges(), -1 );
            for ( size_t nCorner = 0; nCorner < oLevel.Corners(); nCorner++ )
                anMiddleOf[ (size_t)oLevel.anEdge[ nCorner ] ] = anMiddle[ nCorner ];
        }
        InBlocks( oLevel.Edges(), [ & ]( size_t nFirst, size_t nLast )
        {
            for ( size_t nEdge = nFirst; nEdge < nLast; nEdge++ )
            {
                if ( pSeams && ! oSeams.abWhole[ nEdge ] )
                    continue;

                const std::vector<int> &anEnds = pSeams ? oSeams.anEnds : oLevel.anEnds;
                const double           *pdA = &oChannel.adValues[ (size_t)anEnds[ nEdge * 2 ] * W ];
                const double           *pdB = &oChannel.adValues[ (size_t)anEnds[ nEdge * 2 + 1 ] * W ];
                double                 *pdNew = &adNew[ ( nValues + ( pSeams ? (size_t)anMiddleOf[ nEdge ] : nEdge ) ) * W ];
                double                  dSharp = oChannel.bLinear ? 1.0 : (std::min)( 1.0, (double)oLevel.anSharp[ nEdge ] );

                for ( size_t w = 0; w < W; w++ )
                {
                    pdNew[ w ] = 0.5 * ( pdA[ w ] + pdB[ w ] );
                    if ( dSharp < 1.0 )
                        pdNew[ w ] = dSharp * pdNew[ w ] + ( 1.0 - dSharp ) * 0.25 * ( pdA[ w ] + pdB[ w ] + adSides[ nEdge * W + w ] );
                }
            }
        } );
        std::copy( adMiddle.begin(), adMiddle.end(), adNew.begin() + (std::ptrdiff_t)( ( nValues + nMiddles ) * W ) );

        if ( pSeams )
        {
            std::vector<int> anNew( oLevel.Corners() * 4 );

            InBlocks( oLevel.Faces(), [ & ]( size_t nFirst, size_t nLast )
            {
                for ( size_t nFace = nFirst; nFace < nLast; nFace++ )
                {
                    int nFrom = oLevel.anFirst[ nFace ], nTo = oLevel.anFirst[ nFace + 1 ];

                    for ( int nCorner = nFrom; nCorner < nTo; nCorner++ )
                    {
                        int *pn = &anNew[ (size_t)nCorner * 4 ];

                        pn[ 0 ] = pnValue[ nCorner ];
                        pn[ 1 ] = (int)nValues + anMiddle[ (size_t)nCorner ];
                        pn[ 2 ] = (int)( nValues + nMiddles + nFace );
                        pn[ 3 ] = (int)nValues + anMiddle[ (size_t)( ( nCorner > nFrom ) ? nCorner - 1 : nTo - 1 ) ];
                    }
                }
            } );
            oChannel.anValue.swap( anNew );
        }
        oChannel.adValues.swap( adNew );
    }

    void CutFaces( SLevel &oLevel )
    {
        SLevel          oNew;
        const size_t    nPoints = oLevel.nPoints, nEdges = oLevel.Edges(), nCorners = oLevel.Corners();

        oNew.nPoints = nPoints + nEdges + oLevel.Faces();
        oNew.anFirst.resize( nCorners + 1 );
        oNew.anCorner.resize( nCorners * 4 );
        oNew.anEdge.resize( nCorners * 4 );
        oNew.anEnds.resize( ( nEdges * 2 + nCorners ) * 2 );
        oNew.anSharp.assign( nEdges * 2 + nCorners, 0.0f );
        oNew.anSides.assign( nEdges * 2 + nCorners, 2 );
        oNew.anPointSharp.assign( oNew.nPoints, 0.0f );
        for ( size_t nPoint = 0; nPoint < nPoints; nPoint++ )
            oNew.anPointSharp[ nPoint ] = Duller( oLevel.anPointSharp[ nPoint ] );
        InBlocks( nEdges, [ & ]( size_t nFirst, size_t nLast )
        {
            for ( size_t nEdge = nFirst; nEdge < nLast; nEdge++ )
                for ( size_t nEnd = 0; nEnd < 2; nEnd++ )
                {
                    size_t nHalf = nEdge * 2 + nEnd;

                    oNew.anEnds[ nHalf * 2 ] = oLevel.anEnds[ nEdge * 2 + nEnd ];
                    oNew.anEnds[ nHalf * 2 + 1 ] = (int)( nPoints + nEdge );
                    oNew.anSharp[ nHalf ] = Duller( oLevel.anSharp[ nEdge ] );
                    oNew.anSides[ nHalf ] = oLevel.anSides[ nEdge ];
                }
        } );
        InBlocks( oLevel.Faces(), [ & ]( size_t nFirst, size_t nLast )
        {
            for ( size_t nFace = nFirst; nFace < nLast; nFace++ )
            {
                size_t nFrom = (size_t)oLevel.anFirst[ nFace ], nTo = (size_t)oLevel.anFirst[ nFace + 1 ];
                int    nMiddle = (int)( nPoints + nEdges + nFace );

                for ( size_t nCorner = nFrom; nCorner < nTo; nCorner++ )
                {
                    size_t nBefore = ( nCorner > nFrom ) ? nCorner - 1 : nTo - 1;
                    int    nPoint = oLevel.anCorner[ nCorner ];
                    int    nEdge = oLevel.anEdge[ nCorner ], nLastEdge = oLevel.anEdge[ nBefore ];
                    auto   Half = [ & ]( int nOf ) { return nOf * 2 + ( ( oLevel.anEnds[ (size_t)nOf * 2 ] == nPoint ) ? 0 : 1 ); };
                    int   *pnCorner = &oNew.anCorner[ nCorner * 4 ], *pnEdge = &oNew.anEdge[ nCorner * 4 ];
                    size_t nInner = nEdges * 2 + nCorner;

                    oNew.anFirst[ nCorner ] = (int)nCorner * 4;
                    pnCorner[ 0 ] = nPoint;
                    pnCorner[ 1 ] = (int)nPoints + nEdge;
                    pnCorner[ 2 ] = nMiddle;
                    pnCorner[ 3 ] = (int)nPoints + nLastEdge;
                    pnEdge[ 0 ] = Half( nEdge );
                    pnEdge[ 1 ] = (int)nInner;
                    pnEdge[ 2 ] = (int)( nEdges * 2 + nBefore );
                    pnEdge[ 3 ] = Half( nLastEdge );
                    oNew.anEnds[ nInner * 2 ] = (int)nPoints + nEdge;
                    oNew.anEnds[ nInner * 2 + 1 ] = nMiddle;
                }
            }
        } );
        oNew.anFirst[ nCorners ] = (int)nCorners * 4;
        std::swap( oLevel, oNew );
    }

        // Where one sharp edge ends at a smooth point, the surface there is
        // neither rule's: the edge stays sharp however often it is cut. The
        // weights the points about it have in the end (its own, its edges'
        // other ends and its faces' far corners, the sharp edge first) are
        // those a cut leaves as they are.
    void DartWeights( size_t nCount, double &dOwn, std::vector<double> &adEdges, std::vector<double> &adFaces )
    {
        const double        n = (double)nCount;
        std::vector<double> adOver( nCount, 0.0 );
        double              dSum;

        adEdges.assign( nCount, 0.0 );
        adFaces.assign( nCount, 0.0 );
            // 7 e[i] = 20 + e[i - 1] + e[i + 1] for the smooth edges, the
            // sharp one counting for nothing in it.
        for ( size_t i = 1; i < nCount; i++ )
        {
            double dUnder = 7.0 - ( ( i > 1 ) ? adOver[ i - 1 ] : 0.0 );

            adOver[ i ] = 1.0 / dUnder;
            adEdges[ i ] = ( 20.0 + ( ( i > 1 ) ? adEdges[ i - 1 ] : 0.0 ) ) / dUnder;
        }
        for ( size_t i = nCount - 1; i > 1; i-- )
            adEdges[ i - 1 ] += adOver[ i - 1 ] * adEdges[ i ];
        for ( size_t i = 0; i < nCount; i++ )
            adFaces[ i ] = ( 1.0 + ( ( i ? adEdges[ i ] : 0.0 ) + ( ( i + 1 < nCount ) ? adEdges[ i + 1 ] : 0.0 ) ) / 4.0 ) / 3.0;
        adEdges[ 0 ] = 2.0 * ( 1.0 + adFaces[ nCount - 1 ] + adFaces[ 0 ] );
        dOwn = n * n;
        dSum = dOwn;
        for ( size_t i = 0; i < nCount; i++ )
            dSum += adEdges[ i ] + adFaces[ i ];
        dOwn /= dSum;
        for ( size_t i = 0; i < nCount; i++ )
        {
            adEdges[ i ] /= dSum;
            adFaces[ i ] /= dSum;
        }
    }

        // The corners about such a point, from its sharp edge round to it
        // again, or none if its faces don't go round it so.
    void DartRing( const SLevel &oLevel, size_t nPoint, const std::vector<int> &anStart, const std::vector<int> &anCorners, std::vector<int> &anRing )
    {
        const int nFrom = anStart[ nPoint ], nTo = anStart[ nPoint + 1 ];
        int       nNow = -1;

        anRing.clear();
        for ( int n = nFrom; n < nTo && nNow < 0; n++ )
        {
            if ( oLevel.anSharp[ (size_t)oLevel.anEdge[ (size_t)anCorners[ (size_t)n ] ] ] > 0.0f )
                nNow = anCorners[ (size_t)n ];
        }
        while ( nNow >= 0 && anRing.size() < (size_t)( nTo - nFrom ) )
        {
                // Every face has four corners here.
            int nBack = oLevel.anEdge[ (size_t)( ( nNow & ~3 ) | ( ( nNow + 3 ) & 3 ) ) ];

            anRing.push_back( nNow );
            nNow = -1;
            for ( int n = nFrom; n < nTo; n++ )
            {
                if ( oLevel.anEdge[ (size_t)anCorners[ (size_t)n ] ] == nBack )
                    nNow = anCorners[ (size_t)n ];
            }
        }
        if ( anRing.empty() || nNow != anRing[ 0 ] )
            anRing.clear();
    }

        // Where the surface itself is at the points (every face now has four
        // corners), in adLimit.
    void Limit( const SLevel &oLevel, const std::vector<SPointRule> &aoRules, const SChannel &oChannel,
                const std::vector<int> &anStart, const std::vector<int> &anCorners, std::vector<double> &adLimit )
    {
        const size_t        W = (size_t)oChannel.nWidth;
        const int          *pnValue = oChannel.ValueOf( oLevel );
        SSeams              oSeams;
        const SSeams       *pSeams = oChannel.bAtCorners ? &oSeams : NULL;
        std::vector<double> adAll, adNow, adAcross( oLevel.nPoints * W, 0.0 );

        adLimit = oChannel.adValues;
        if ( pSeams )
            FindSeams( oLevel, oChannel, oSeams );
        SumEdges( oLevel, oChannel, pSeams, adAll, adNow, NULL );
        for ( size_t nCorner = 0; nCorner < oLevel.Corners(); nCorner++ )
        {
            const double *pdFrom = &oChannel.adValues[ (size_t)pnValue[ nCorner ^ 2 ] * W ];
            size_t        nPoint = (size_t)oLevel.anCorner[ nCorner ];

            for ( size_t w = 0; w < W; w++ )
                adAcross[ nPoint * W + w ] += pdFrom[ w ];
        }
        InBlocks( oLevel.nPoints, [ & ]( size_t nFirst, size_t nLast )
        {
            for ( size_t nPoint = nFirst; nPoint < nLast; nPoint++ )
            {
                const SPointRule &oRule = aoRules[ nPoint ];
                size_t            nValue = nPoint;
                double            n = (double)oRule.nEdges;

                if ( oRule.nRuleNow == RULE_CORNER || oRule.nEdges == 0 || ( pSeams && ! oSeams.abInside[ nPoint ] ) )
                    continue;
                if ( pSeams )
                    nValue = (size_t)oSeams.anOf[ nPoint ];
                if ( oRule.nNow == 1 )
                {
                    std::vector<int>    anRing;
                    std::vector<double> adEdges, adFaces;
                    double              dOwn;

                    DartRing( oLevel, nPoint, anStart, anCorners, anRing );
                    if ( ! anRing.empty() )
                    {
                        DartWeights( anRing.size(), dOwn, adEdges, adFaces );
                        for ( size_t w = 0; w < W; w++ )
                        {
                            double dSum = dOwn * oChannel.adValues[ nValue * W + w ];

                            for ( size_t i = 0; i < anRing.size(); i++ )
                            {
                                int nCorner = anRing[ i ];

                                dSum += adEdges[ i ] * oChannel.adValues[ (size_t)pnValue[ ( nCorner & ~3 ) | ( ( nCorner + 1 ) & 3 ) ] * W + w ] +
                                        adFaces[ i ] * oChannel.adValues[ (size_t)pnValue[ nCorner ^ 2 ] * W + w ];
                            }
                            adLimit[ nValue * W + w ] = dSum;
                        }
                        continue;
                    }
                }
                for ( size_t w = 0; w < W; w++ )
                {
                    double dOld = oChannel.adValues[ nValue * W + w ];

                    adLimit[ nValue * W + w ] = ( oRule.nRuleNow == RULE_CREASE ) ? ( 4.0 * dOld + adNow[ nPoint * W + w ] ) / 6.0 :
                                                ( n * n * dOld + 4.0 * adAll[ nPoint * W + w ] + adAcross[ nPoint * W + w ] ) / ( n * ( n + 5.0 ) );
                }
            }
        } );
    }

    struct S3
    {
        double x = 0.0, y = 0.0, z = 0.0;

        S3( void ) {}
        S3( double dX, double dY, double dZ ) : x( dX ), y( dY ), z( dZ ) {}
        S3( const double *pd ) : x( pd[ 0 ] ), y( pd[ 1 ] ), z( pd[ 2 ] ) {}
        S3 operator +( const S3 &o ) const { return S3( x + o.x, y + o.y, z + o.z ); }
        S3 operator -( const S3 &o ) const { return S3( x - o.x, y - o.y, z - o.z ); }
        S3 operator *( double d ) const { return S3( x * d, y * d, z * d ); }
    };

    inline S3     Cross( const S3 &a, const S3 &b ) { return S3( a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x ); }
    inline double Dot( const S3 &a, const S3 &b ) { return a.x * b.x + a.y * b.y + a.z * b.z; }

        // Each point's corners, in order.
    void CornersOf( const SLevel &oLevel, std::vector<int> &anStart, std::vector<int> &anCorners )
    {
        anStart.assign( oLevel.nPoints + 1, 0 );
        anCorners.resize( oLevel.Corners() );
        for ( int nPoint : oLevel.anCorner )
            anStart[ (size_t)nPoint + 1 ]++;
        for ( size_t nPoint = 0; nPoint < oLevel.nPoints; nPoint++ )
            anStart[ nPoint + 1 ] += anStart[ nPoint ];

        std::vector<int> anNext( anStart.begin(), anStart.end() - 1 );

        for ( size_t nCorner = 0; nCorner < oLevel.Corners(); nCorner++ )
            anCorners[ (size_t)anNext[ (size_t)oLevel.anCorner[ nCorner ] ]++ ] = (int)nCorner;
    }

        // The surface's normal at each point: one, or one for each part of
        // the surface sharp edges divide it into there. adNormals has three
        // numbers for each corner, those of a part the same, and
        // anPart, which of its point's parts each corner is in. With bLimit
        // the smooth surface's own, from the points before they are moved to
        // it; else its faces' normals added up, each by the angle of its
        // corner there.
    void Normals( const SLevel &oLevel, const std::vector<SPointRule> &aoRules, const std::vector<double> &adPoints, size_t W, BOOL bLimit,
                  const std::vector<int> &anStart, const std::vector<int> &anCorners, std::vector<double> &adNormals, std::vector<int> &anPart )
    {
            // The face after a corner's about its point: the corner there
            // whose edge is the one this one's face comes back along.
        std::vector<int> anFaceOf( oLevel.Corners() );
        std::vector<int> anEdgeCorner( oLevel.Edges() * 2, -1 );

        for ( size_t nFace = 0; nFace < oLevel.Faces(); nFace++ )
            for ( int nCorner = oLevel.anFirst[ nFace ]; nCorner < oLevel.anFirst[ nFace + 1 ]; nCorner++ )
                anFaceOf[ (size_t)nCorner ] = (int)nFace;
            // For each edge and end, the corner there whose edge it is.
        for ( size_t nCorner = 0; nCorner < oLevel.Corners(); nCorner++ )
        {
            size_t nEdge = (size_t)oLevel.anEdge[ nCorner ];
            size_t nEnd = ( oLevel.anEnds[ nEdge * 2 ] == oLevel.anCorner[ nCorner ] ) ? 0 : 1;

            anEdgeCorner[ nEdge * 2 + nEnd ] = ( anEdgeCorner[ nEdge * 2 + nEnd ] == -1 ) ? (int)nCorner : -2;
        }
        adNormals.assign( oLevel.Corners() * 3, 0.0 );
        anPart.assign( oLevel.Corners(), 0 );

        InBlocks( oLevel.nPoints, [ & ]( size_t nFirstPoint, size_t nLastPoint )
        {
            std::vector<int>    anRing;
            std::vector<S3>     aoEdge, aoAcross;
            auto                At = [ & ]( int nPoint ) { return S3( &adPoints[ (size_t)nPoint * W ] ); };
            auto                Before = [ & ]( int nCorner )
            {
                int nFace = anFaceOf[ (size_t)nCorner ];

                return ( nCorner > oLevel.anFirst[ (size_t)nFace ] ) ? nCorner - 1 : oLevel.anFirst[ (size_t)nFace + 1 ] - 1;
            };
            auto                After = [ & ]( int nCorner )
            {
                int nFace = anFaceOf[ (size_t)nCorner ];

                return ( nCorner + 1 < oLevel.anFirst[ (size_t)nFace + 1 ] ) ? nCorner + 1 : oLevel.anFirst[ (size_t)nFace ];
            };

            for ( size_t nPoint = nFirstPoint; nPoint < nLastPoint; nPoint++ )
            {
                const SPointRule &oRule = aoRules[ nPoint ];
                int               nFrom = anStart[ nPoint ], nTo = anStart[ nPoint + 1 ];
                int               nParts = 0;
                size_t            nDone = 0;
                S3                oAt( &adPoints[ nPoint * W ] );
                auto              Give = [ & ]( const std::vector<int> &anOf, const S3 &oNormal )
                {
                    for ( int nCorner : anOf )
                    {
                        anPart[ (size_t)nCorner ] = nParts;
                        adNormals[ (size_t)nCorner * 3 ] = oNormal.x;
                        adNormals[ (size_t)nCorner * 3 + 1 ] = oNormal.y;
                        adNormals[ (size_t)nCorner * 3 + 2 ] = oNormal.z;
                    }
                    nParts++;
                    nDone += anOf.size();
                };
                    // Its faces' normals, each by the angle of its corner.
                auto              Mean = [ & ]( const std::vector<int> &anOf )
                {
                    S3 oSum;

                    for ( int nCorner : anOf )
                    {
                        S3      oA = At( oLevel.anCorner[ (size_t)After( nCorner ) ] ) - oAt, oB = At( oLevel.anCorner[ (size_t)Before( nCorner ) ] ) - oAt;
                        S3      oCross = Cross( oA, oB );
                        double  dLength = sqrt( Dot( oCross, oCross ) );

                        if ( dLength > 0.0 )
                            oSum = oSum + oCross * ( atan2( dLength, Dot( oA, oB ) ) / dLength );
                    }
                    return oSum;
                };
                auto              Unit = []( S3 oNormal, const S3 &oElse )
                {
                    double dLength = sqrt( Dot( oNormal, oNormal ) );

                    if ( ! ( dLength > 1e-300 ) || ! std::isfinite( dLength ) )
                    {
                        oNormal = oElse;
                        dLength = sqrt( Dot( oNormal, oNormal ) );
                    }
                    return ( dLength > 1e-300 ) ? oNormal * ( 1.0 / dLength ) : S3( 0.0, 1.0, 0.0 );
                };

                    // Walks round from each corner whose edge is sharp to
                    // the next sharp edge, or all the way round when fewer
                    // than two are.
                BOOL bWhole = ( oRule.nNow < 2 ) ? TRUE : FALSE;

                for ( int n = nFrom; n < nTo && ( ! bWhole || n == nFrom ); n++ )
                {
                    int  nCorner = anCorners[ (size_t)n ];
                    int  nBack = -1;
                    BOOL bGood = TRUE;

                    if ( ! bWhole && ! ( oLevel.anSharp[ (size_t)oLevel.anEdge[ (size_t)nCorner ] ] > 0.0f ) )
                        continue;
                    anRing.clear();
                    aoEdge.clear();
                    aoAcross.clear();
                    for ( int nNow = nCorner; ; )
                    {
                        size_t nEdge;

                        anRing.push_back( nNow );
                        aoEdge.push_back( At( oLevel.anCorner[ (size_t)After( nNow ) ] ) );
                        if ( bLimit )
                            aoAcross.push_back( At( oLevel.anCorner[ (size_t)( nNow ^ 2 ) ] ) );
                        nBack = Before( nNow );
                        nEdge = (size_t)oLevel.anEdge[ (size_t)nBack ];
                        if ( ! bWhole && oLevel.anSharp[ nEdge ] > 0.0f )
                            break;
                        nNow = anEdgeCorner[ nEdge * 2 + ( ( oLevel.anEnds[ nEdge * 2 ] == (int)nPoint ) ? 0 : 1 ) ];
                        if ( nNow == nCorner && bWhole )
                            break;
                        if ( nNow < 0 || anRing.size() >= (size_t)( nTo - nFrom ) )
                        {
                            bGood = FALSE;      // its faces don't all turn the same way
                            break;
                        }
                    }
                    if ( ! bGood || ( bWhole && anRing.size() != (size_t)( nTo - nFrom ) ) )
                        break;

                    S3   oMean = Mean( anRing );
                    S3   oNormal = oMean;

                    if ( bLimit && bWhole && oRule.nRuleNow == RULE_SMOOTH )
                    {
                        size_t nCount = anRing.size();
                        double dStep = 2.0 * PI / (double)nCount;
                        double dCos = cos( PI / (double)nCount );
                        double dEdge = 1.0 + cos( dStep ) + dCos * sqrt( 2.0 * ( 9.0 + cos( dStep ) ) );
                        S3     oAlong, oAside;

                        for ( size_t i = 0; i < nCount; i++ )
                        {
                            double dC = cos( dStep * (double)i ), dS = sin( dStep * (double)i );
                            double dC2 = cos( dStep * (double)( i + 1 ) ), dS2 = sin( dStep * (double)( i + 1 ) );

                            oAlong = oAlong + aoEdge[ i ] * ( dEdge * dC ) + aoAcross[ i ] * ( dC + dC2 );
                            oAside = oAside + aoEdge[ i ] * ( dEdge * dS ) + aoAcross[ i ] * ( dS + dS2 );
                        }
                        oNormal = Cross( oAlong, oAside );
                    }
                    else if ( bLimit && ! bWhole && oRule.nRuleNow == RULE_CREASE )
                    {
                        size_t k = anRing.size();
                        S3     oLast = At( oLevel.anCorner[ (size_t)nBack ] );
                        S3     oInto;

                        if ( k == 1 )
                            oInto = aoEdge[ 0 ] + oLast - oAt * 2.0;
                        else
                        {
                            double dStep = PI / (double)k;
                            double dR = ( cos( dStep ) + 1.0 ) / sin( dStep );

                            oInto = oAt * ( 4.0 * dR * ( cos( dStep ) - 1.0 ) ) + ( aoEdge[ 0 ] + oLast ) * ( - dR * ( 1.0 + 2.0 * cos( dStep ) ) );
                            for ( size_t i = 0; i < k; i++ )
                            {
                                oInto = oInto + aoAcross[ i ] * ( sin( dStep * (double)i ) + sin( dStep * (double)( i + 1 ) ) );
                                if ( i > 0 )
                                    oInto = oInto + aoEdge[ i ] * ( 4.0 * sin( dStep * (double)i ) );
                            }
                        }
                        oNormal = Cross( aoEdge[ 0 ] - oLast, oInto );
                    }
                    else if ( bLimit && ! bWhole )
                        oNormal = Cross( aoEdge[ 0 ] - oAt, At( oLevel.anCorner[ (size_t)nBack ] ) - oAt );
                        // A fold can turn it inside out, or leave nothing.
                    if ( Dot( oNormal, oMean ) < 0.0 && ! ( bWhole && oRule.nRuleNow == RULE_SMOOTH ) )
                        oNormal = oMean;
                    Give( anRing, Unit( oNormal, oMean ) );
                }
                if ( nDone != (size_t)( nTo - nFrom ) )
                {
                    nParts = 0;
                    anRing.assign( anCorners.begin() + nFrom, anCorners.begin() + nTo );
                    Give( anRing, Unit( Mean( anRing ), S3( 0.0, 1.0, 0.0 ) ) );
                }
            }
        } );
    }

        // A cage's corners' values, those that are the same at a point made
        // one, if anKey (one a corner, or none) has them the same too.
    template <class GET> void AtCorners( const SLevel &oLevel, const std::vector<int> &anStart, const std::vector<int> &anCorners, int nWidth,
                                         BOOL bLinear, const GET &Get, SChannel &oChannel,
                                         const std::vector<int> &anKey = std::vector<int>() )
    {
        const size_t W = (size_t)nWidth;

        oChannel.nWidth = nWidth;
        oChannel.bAtCorners = TRUE;
        oChannel.bLinear = bLinear;
        oChannel.anValue.assign( oLevel.Corners(), 0 );
        oChannel.adValues.clear();

        std::vector<int> anKeyOf;       // each value's key

        for ( size_t nPoint = 0; nPoint < oLevel.nPoints; nPoint++ )
        {
            size_t nFirst = oChannel.adValues.size() / W;

            for ( int n = anStart[ nPoint ]; n < anStart[ nPoint + 1 ]; n++ )
            {
                int    nCorner = anCorners[ (size_t)n ];
                double adAt[ 3 ] = { 0.0, 0.0, 0.0 };
                size_t nValue = nFirst;

                Get( nCorner, adAt );
                while ( nValue * W < oChannel.adValues.size() &&
                        ( ( ! anKey.empty() && anKeyOf[ nValue ] != anKey[ (size_t)nCorner ] ) ||
                          ! std::equal( adAt, adAt + W, oChannel.adValues.begin() + (std::ptrdiff_t)( nValue * W ) ) ) )
                    nValue++;
                if ( nValue * W == oChannel.adValues.size() )
                {
                    oChannel.adValues.insert( oChannel.adValues.end(), adAt, adAt + W );
                    anKeyOf.push_back( anKey.empty() ? 0 : anKey[ (size_t)nCorner ] );
                }
                oChannel.anValue[ (size_t)nCorner ] = (int)nValue;
            }
        }
    }

    inline uint64_t Pair( int nA, int nB )
    {
        return ( (uint64_t)(uint32_t)(std::min)( nA, nB ) << 32 ) | (uint64_t)(uint32_t)(std::max)( nA, nB );
    }
}

BOOL SCage::Same( const SCage &oOther ) const
{
    if ( anCounts != oOther.anCounts || anFrom != oOther.anFrom || anPoint != oOther.anPoint || aoCorners != oOther.aoCorners ||
         aoCreases.size() != oOther.aoCreases.size() )
        return FALSE;
    for ( size_t n = 0; n < aoCreases.size(); n++ )
    {
        if ( aoCreases[ n ].nA != oOther.aoCreases[ n ].nA || aoCreases[ n ].nB != oOther.aoCreases[ n ].nB ||
             aoCreases[ n ].nSharpness != oOther.aoCreases[ n ].nSharpness )
            return FALSE;
    }
    return TRUE;
}

double CountTriangles( const SCage &oCage, int nLevels )
{
    if ( nLevels <= 0 )
        return (double)oCage.anFrom.size() - 2.0 * (double)oCage.anCounts.size();
    return (double)oCage.anFrom.size() * 2.0 * pow( 4.0, (double)( nLevels - 1 ) );
}

void Refine( const SShape &oShape, const SCage &oCage, const SSettings &oSettings, SRefined &oRefined )
{
    SLevel              oLevel;
    std::vector<int>    anSource( oCage.anFrom );       // each corner's place among the triangles' corners
    std::vector<int>    anPolygon;                      // each corner's face of the cage
    std::vector<int>    anPointOf( oCage.anPoint.size(), -1 );

    oRefined = SRefined();

        // The cage's faces, turned round if the triangles were.
    oLevel.anFirst.push_back( 0 );
    for ( size_t nFace = 0; nFace < oCage.anCounts.size(); nFace++ )
    {
        int nFrom = oLevel.anFirst.back(), nCount = oCage.anCounts[ nFace ];

        if ( oShape.bFlipped )
        {
            std::reverse( anSource.begin() + nFrom + 1, anSource.begin() + nFrom + nCount );
            for ( int n = nFrom; n < nFrom + nCount; n++ )
            {
                int &nSource = anSource[ (size_t)n ];

                nSource = ( nSource % 3 == 1 ) ? nSource + 1 : ( nSource % 3 == 2 ) ? nSource - 1 : nSource;
            }
        }
        for ( int n = 0; n < nCount; n++ )
            anPolygon.push_back( (int)nFace );
        oLevel.anFirst.push_back( nFrom + nCount );
    }

        // Its points, numbered as its faces come to them.
    std::vector<int> anVertexOf;        // each point's vertex

    oLevel.anCorner.resize( anSource.size() );
    for ( size_t nCorner = 0; nCorner < anSource.size(); nCorner++ )
    {
        int  nVertex = oCage.anPoint[ (size_t)( *oShape.panFaces )[ (size_t)anSource[ nCorner ] ] ];
        int &nPoint = anPointOf[ (size_t)nVertex ];

        if ( nPoint < 0 )
        {
            nPoint = (int)anVertexOf.size();
            anVertexOf.push_back( nVertex );
        }
        oLevel.anCorner[ nCorner ] = nPoint;
    }
    oLevel.nPoints = anVertexOf.size();

        // Its edges, likewise.
    std::unordered_map<uint64_t, int> oEdges;

    oEdges.reserve( anSource.size() );
    oLevel.anEdge.resize( anSource.size() );
    for ( size_t nFace = 0; nFace < oLevel.Faces(); nFace++ )
    {
        int nFrom = oLevel.anFirst[ nFace ], nTo = oLevel.anFirst[ nFace + 1 ];

        for ( int nCorner = nFrom; nCorner < nTo; nCorner++ )
        {
            int  nA = oLevel.anCorner[ (size_t)nCorner ], nB = oLevel.anCorner[ (size_t)( ( nCorner + 1 < nTo ) ? nCorner + 1 : nFrom ) ];
            auto oPlace = oEdges.insert( std::make_pair( Pair( nA, nB ), (int)oLevel.anSharp.size() ) );

            if ( oPlace.second )
            {
                oLevel.anEnds.push_back( nA );
                oLevel.anEnds.push_back( nB );
                oLevel.anSharp.push_back( 0.0f );
                oLevel.anSides.push_back( 0 );
            }

            size_t nEdge = (size_t)oPlace.first->second;

            oLevel.anEdge[ (size_t)nCorner ] = (int)nEdge;
            oLevel.anSides[ nEdge ] = (unsigned char)(std::min)( 3, oLevel.anSides[ nEdge ] + 1 );
        }
    }
    oLevel.anPointSharp.assign( oLevel.nPoints, 0.0f );
    for ( const SCrease &oCrease : oCage.aoCreases )
    {
        int  nA = anPointOf[ (size_t)oCage.anPoint[ (size_t)oCrease.nA ] ], nB = anPointOf[ (size_t)oCage.anPoint[ (size_t)oCrease.nB ] ];
        auto oFound = ( nA < 0 || nB < 0 ) ? oEdges.end() : oEdges.find( Pair( nA, nB ) );

        if ( oFound != oEdges.end() )
            oLevel.anSharp[ (size_t)oFound->second ] = (std::max)( oLevel.anSharp[ (size_t)oFound->second ], (float)oCrease.nSharpness );
    }
    for ( const std::pair<int, FLT> &oCorner : oCage.aoCorners )
    {
        int nPoint = anPointOf[ (size_t)oCage.anPoint[ (size_t)oCorner.first ] ];

        if ( nPoint >= 0 )
            oLevel.anPointSharp[ (size_t)nPoint ] = (std::max)( oLevel.anPointSharp[ (size_t)nPoint ], (float)oCorner.second );
    }
    if ( oSettings.nCreaseAngle > 0.0 )
    {
            // Its faces' normals, before it was bent.
        const std::vector<CVector> &aoAt = oShape.paoRest ? *oShape.paoRest : *oShape.paoVertices;
        std::vector<S3>             aoNormals( oLevel.Faces() ), aoFirst( oLevel.Edges() );
        std::vector<unsigned char>  abSeen( oLevel.Edges(), 0 );
        double                      dMost = cos( (double)oSettings.nCreaseAngle * PI / 180.0 );

        for ( size_t nFace = 0; nFace < oLevel.Faces(); nFace++ )
        {
            int nFrom = oLevel.anFirst[ nFace ], nTo = oLevel.anFirst[ nFace + 1 ];
            S3  oSum;
            auto At = [ & ]( int nCorner )
            {
                CVector oPlace( aoAt[ (size_t)anVertexOf[ (size_t)oLevel.anCorner[ (size_t)nCorner ] ] ] );

                return S3( oPlace.GetX(), oPlace.GetY(), oPlace.GetZ() );
            };

            for ( int nCorner = nFrom + 1; nCorner + 1 < nTo; nCorner++ )
                oSum = oSum + Cross( At( nCorner ) - At( nFrom ), At( nCorner + 1 ) - At( nFrom ) );

            double dLength = sqrt( Dot( oSum, oSum ) );

            aoNormals[ nFace ] = ( dLength > 0.0 ) ? oSum * ( 1.0 / dLength ) : S3();
        }
        for ( size_t nCorner = 0; nCorner < oLevel.Corners(); nCorner++ )
        {
            size_t    nEdge = (size_t)oLevel.anEdge[ nCorner ];
            const S3 &oNormal = aoNormals[ (size_t)anPolygon[ nCorner ] ];

            if ( abSeen[ nEdge ] && Dot( aoFirst[ nEdge ], oNormal ) < dMost )
                oLevel.anSharp[ nEdge ] = (float)SHARP;
            aoFirst[ nEdge ] = oNormal;
            abSeen[ nEdge ] = 1;
        }
    }
    for ( size_t nEdge = 0; nEdge < oLevel.Edges(); nEdge++ )
    {
        if ( oLevel.anSides[ nEdge ] != 2 )
            oLevel.anSharp[ nEdge ] = (float)SHARP;
    }

    std::vector<int> anStart, anCorners;

    CornersOf( oLevel, anStart, anCorners );
    if ( oSettings.bKeepCorners )
    {
        std::vector<unsigned char> abOpen( oLevel.nPoints, 0 );

        for ( size_t nEdge = 0; nEdge < oLevel.Edges(); nEdge++ )
        {
            if ( oLevel.anSides[ nEdge ] == 1 )
                abOpen[ (size_t)oLevel.anEnds[ nEdge * 2 ] ] = abOpen[ (size_t)oLevel.anEnds[ nEdge * 2 + 1 ] ] = 1;
        }
        for ( size_t nPoint = 0; nPoint < oLevel.nPoints; nPoint++ )
        {
            if ( abOpen[ nPoint ] && anStart[ nPoint + 1 ] - anStart[ nPoint ] == 1 )
                oLevel.anPointSharp[ nPoint ] = (float)SHARP;
        }
    }

        // What is cut with it.
    SChannel            oPlaces, oUVs, oImageUVs, oGiven;
    const BOOL          bRest = oShape.paoRest ? TRUE : FALSE;
    const size_t        W = bRest ? 6 : 3;
    std::vector<SPointRule> aoRules;

    oPlaces.nWidth = (int)W;
    oPlaces.bLinear = oSettings.bLinear;
    oPlaces.adValues.resize( oLevel.nPoints * W );
    for ( size_t nPoint = 0; nPoint < oLevel.nPoints; nPoint++ )
    {
        for ( size_t nOf = 0; nOf * 3 < W; nOf++ )
        {
            CVector oAt( ( nOf ? *oShape.paoRest : *oShape.paoVertices )[ (size_t)anVertexOf[ nPoint ] ] );

            oPlaces.adValues[ nPoint * W + nOf * 3 ] = oAt.GetX();
            oPlaces.adValues[ nPoint * W + nOf * 3 + 1 ] = oAt.GetY();
            oPlaces.adValues[ nPoint * W + nOf * 3 + 2 ] = oAt.GetZ();
        }
    }

    auto VertexOf = [ & ]( int nCorner ) { return (size_t)( *oShape.panFaces )[ (size_t)anSource[ (size_t)nCorner ] ]; };

    if ( oShape.panUVs )
        AtCorners( oLevel, anStart, anCorners, 2, oSettings.bLinear, [ & ]( int nCorner, double *pd )
        {
            pd[ 0 ] = ( *oShape.panUVs )[ VertexOf( nCorner ) * 2 ];
            pd[ 1 ] = ( *oShape.panUVs )[ VertexOf( nCorner ) * 2 + 1 ];
        }, oUVs );
    if ( oShape.panImageUVs )
        AtCorners( oLevel, anStart, anCorners, 2, oSettings.bLinear, [ & ]( int nCorner, double *pd )
        {
            pd[ 0 ] = ( *oShape.panImageUVs )[ (size_t)anSource[ (size_t)nCorner ] * 2 ];
            pd[ 1 ] = ( *oShape.panImageUVs )[ (size_t)anSource[ (size_t)nCorner ] * 2 + 1 ];
        }, oImageUVs );
    if ( oSettings.bLinear )
    {
            // The shape stays as it is, so its normals do too: the mesh's,
            // or its faces' blended about each point.
        std::vector<double> adNormals;
        std::vector<int>    anPart;

        if ( ! oShape.paoNormals )
        {
            PointRules( oLevel, aoRules );
            Normals( oLevel, aoRules, oPlaces.adValues, W, FALSE, anStart, anCorners, adNormals, anPart );
        }
        else
        {
            for ( size_t nCorner = 0; nCorner < oLevel.Corners(); nCorner++ )
                anPart.push_back( (int)VertexOf( (int)nCorner ) );
        }
            // By where each is from, not by its value, so the vertices are
            // the same ones wherever the points are.
        AtCorners( oLevel, anStart, anCorners, 3, TRUE, [ & ]( int nCorner, double *pd )
        {
            if ( oShape.paoNormals )
            {
                CVector oNormal( ( *oShape.paoNormals )[ VertexOf( nCorner ) ] );

                pd[ 0 ] = oNormal.GetX();
                pd[ 1 ] = oNormal.GetY();
                pd[ 2 ] = oNormal.GetZ();
            }
            else
                std::copy( &adNormals[ (size_t)nCorner * 3 ], &adNormals[ (size_t)nCorner * 3 ] + 3, pd );
        }, oGiven, anPart );
    }

    for ( int nLevel = 0; nLevel < oSettings.nLevels; nLevel++ )
    {
        std::vector<int> anNew( oLevel.Corners() * 4 );

        if ( ! oSettings.bLinear )
            PointRules( oLevel, aoRules );
        else
            aoRules.resize( oLevel.nPoints );
        CutChannel( oLevel, aoRules, oPlaces );
        if ( oShape.panUVs )
            CutChannel( oLevel, aoRules, oUVs );
        if ( oShape.panImageUVs )
            CutChannel( oLevel, aoRules, oImageUVs );
        if ( oSettings.bLinear )
            CutChannel( oLevel, aoRules, oGiven );
        for ( size_t nCorner = 0; nCorner < anNew.size(); nCorner++ )
            anNew[ nCorner ] = anPolygon[ nCorner / 4 ];
        anPolygon.swap( anNew );
        CutFaces( oLevel );
    }
    if ( oSettings.nLevels > 0 )
        CornersOf( oLevel, anStart, anCorners );

    std::vector<double> adNormals;
    std::vector<int>    anPart;

    if ( ! oSettings.bLinear )
    {
        std::vector<double> adLimit;

        PointRules( oLevel, aoRules );
        Normals( oLevel, aoRules, oPlaces.adValues, W, TRUE, anStart, anCorners, adNormals, anPart );
        Limit( oLevel, aoRules, oPlaces, anStart, anCorners, adLimit );
        oPlaces.adValues.swap( adLimit );
        if ( oShape.panUVs )
        {
            Limit( oLevel, aoRules, oUVs, anStart, anCorners, adLimit );
            oUVs.adValues.swap( adLimit );
        }
        if ( oShape.panImageUVs )
        {
            Limit( oLevel, aoRules, oImageUVs, anStart, anCorners, adLimit );
            oImageUVs.adValues.swap( adLimit );
        }
    }
    else
        anPart = oGiven.anValue;

        // A vertex for each different corner of each point.
    std::vector<int> anVertex( oLevel.Corners() );

    oRefined.nPoints = (int)oLevel.nPoints;
    oRefined.aoVertices.reserve( oLevel.nPoints );
    oRefined.aoNormals.reserve( oLevel.nPoints );
    oRefined.anPoint.reserve( oLevel.nPoints );
    for ( size_t nPoint = 0; nPoint < oLevel.nPoints; nPoint++ )
    {
        for ( int n = anStart[ nPoint ]; n < anStart[ nPoint + 1 ]; n++ )
        {
            size_t  nCorner = (size_t)anCorners[ (size_t)n ];
            int     nBefore = anStart[ nPoint ];

            while ( nBefore < n && ( anPart[ (size_t)anCorners[ (size_t)nBefore ] ] != anPart[ nCorner ] ||
                                     ( oShape.panUVs && oUVs.anValue[ (size_t)anCorners[ (size_t)nBefore ] ] != oUVs.anValue[ nCorner ] ) ) )
                nBefore++;
            if ( nBefore < n )
            {
                anVertex[ nCorner ] = anVertex[ (size_t)anCorners[ (size_t)nBefore ] ];
                continue;
            }
            anVertex[ nCorner ] = (int)oRefined.aoVertices.size();

            const double *pdAt = &oPlaces.adValues[ nPoint * W ];
            const double *pdNormal = oSettings.bLinear ? &oGiven.adValues[ (size_t)anPart[ nCorner ] * 3 ] : &adNormals[ nCorner * 3 ];
            CVector       oNormal( pdNormal[ 0 ], pdNormal[ 1 ], pdNormal[ 2 ] );

            if ( oSettings.bLinear )
            {
                if ( oNormal.Magnitude() > 0.0 )
                    oNormal.Normalize();
                else
                    oNormal.Set( 0.0, 1.0, 0.0 );
            }
            oRefined.aoVertices.push_back( CVector( pdAt[ 0 ], pdAt[ 1 ], pdAt[ 2 ] ) );
            oRefined.aoNormals.push_back( oNormal );
            oRefined.anPoint.push_back( (int)nPoint );
            if ( bRest )
                oRefined.aoRest.push_back( CVector( pdAt[ 3 ], pdAt[ 4 ], pdAt[ 5 ] ) );
            if ( oShape.panUVs )
            {
                oRefined.anUVs.push_back( oUVs.adValues[ (size_t)oUVs.anValue[ nCorner ] * 2 ] );
                oRefined.anUVs.push_back( oUVs.adValues[ (size_t)oUVs.anValue[ nCorner ] * 2 + 1 ] );
            }
        }
    }

        // Each face's triangles, from its first corner.
    std::vector<int> anOldFace( oCage.anCounts.size() );
    size_t           nTriangles = oLevel.Corners() - 2 * oLevel.Faces();

    for ( size_t nFace = 0, nFrom = 0; nFace < oCage.anCounts.size(); nFrom += (size_t)oCage.anCounts[ nFace ], nFace++ )
        anOldFace[ nFace ] = oCage.anFrom[ nFrom ] / 3;
    oRefined.anFaces.reserve( nTriangles * 3 );
    oRefined.anOldFace.reserve( nTriangles );
    for ( size_t nFace = 0; nFace < oLevel.Faces(); nFace++ )
    {
        int nFrom = oLevel.anFirst[ nFace ], nTo = oLevel.anFirst[ nFace + 1 ];

        for ( int nCorner = nFrom + 1; nCorner + 1 < nTo; nCorner++ )
        {
            const int anOf[ 3 ] = { nFrom, nCorner, nCorner + 1 };

            for ( int nOf : anOf )
            {
                oRefined.anFaces.push_back( anVertex[ (size_t)nOf ] );
                if ( oShape.panImageUVs )
                {
                    oRefined.anImageUVs.push_back( oImageUVs.adValues[ (size_t)oImageUVs.anValue[ (size_t)nOf ] * 2 ] );
                    oRefined.anImageUVs.push_back( oImageUVs.adValues[ (size_t)oImageUVs.anValue[ (size_t)nOf ] * 2 + 1 ] );
                }
            }
            oRefined.anOldFace.push_back( anOldFace[ (size_t)anPolygon[ (size_t)nFrom ] ] );
        }
    }
}

std::vector<int> JoinPlaces( const std::vector<CVector> &aoVertices, const std::vector<uint64_t> &anApart )
{
    struct SPlace
    {
        uint64_t    anBits[ 4 ];

        bool operator ==( const SPlace &oOther ) const { return memcmp( anBits, oOther.anBits, sizeof( anBits ) ) == 0; }
    };
    struct SHash
    {
        size_t operator ()( const SPlace &oPlace ) const
        {
            uint64_t nHash = 0xCBF29CE484222325ULL;

            for ( uint64_t nBits : oPlace.anBits )
            {
                nHash = ( nHash ^ nBits ) * 0x9E3779B97F4A7C15ULL;
                nHash ^= nHash >> 29;
            }
            return (size_t)nHash;
        }
    };
    std::unordered_map<SPlace, int, SHash>  oPlaces;
    std::vector<int>                        anPoint( aoVertices.size() );

    oPlaces.reserve( aoVertices.size() );
    for ( size_t nVertex = 0; nVertex < aoVertices.size(); nVertex++ )
    {
        CVector oAt( aoVertices[ nVertex ] );
        double  adAt[ 3 ] = { oAt.GetX() + 0.0, oAt.GetY() + 0.0, oAt.GetZ() + 0.0 };       // -0 is 0
        SPlace  oPlace;

        memcpy( oPlace.anBits, adAt, sizeof( adAt ) );
        oPlace.anBits[ 3 ] = anApart.empty() ? 0 : anApart[ nVertex ];
        anPoint[ nVertex ] = oPlaces.insert( std::make_pair( oPlace, (int)nVertex ) ).first->second;
    }
    return anPoint;
}

void AddFan( SCage &oCage, size_t nTriangle, size_t nCorners, BOOL bTurned )
{
    const int nFirst = (int)nTriangle * 3, nCount = (int)nCorners;

    oCage.anCounts.push_back( nCount );
    oCage.anFrom.push_back( nFirst );
    if ( ! bTurned )
    {
            // Corner n is the second of triangle n - 1, and the last one the
            // third of the last triangle.
        for ( int n = 1; n + 1 < nCount; n++ )
            oCage.anFrom.push_back( nFirst + ( n - 1 ) * 3 + 1 );
        oCage.anFrom.push_back( nFirst + ( nCount - 3 ) * 3 + 2 );
        return;
    }
    oCage.anFrom.push_back( nFirst + ( nCount - 3 ) * 3 + 1 );
    for ( int n = nCount - 2; n >= 1; n-- )
        oCage.anFrom.push_back( nFirst + ( n - 1 ) * 3 + 2 );
}

void EachTriangle( size_t nTriangles, std::vector<int> &anCounts, std::vector<int> &anFrom )
{
    anCounts.assign( nTriangles, 3 );
    anFrom.resize( nTriangles * 3 );
    for ( size_t n = 0; n < anFrom.size(); n++ )
        anFrom[ n ] = (int)n;
}

void JoinTriangles( const std::vector<CVector> &aoVertices, const std::vector<int> &anFaces, const std::vector<int> &anKind,
                    std::vector<int> &anCounts, std::vector<int> &anFrom )
{
    const size_t        nTriangles = anFaces.size() / 3;
    std::vector<int>    anWith( nTriangles, -1 );       // the triangle each is joined with
    std::vector<S3>     aoNormals( nTriangles );
    auto                At = [ & ]( int nVertex )
    {
        CVector oAt( aoVertices[ (size_t)nVertex ] );

        return S3( oAt.GetX(), oAt.GetY(), oAt.GetZ() );
    };
        // The edge of nOne (its first corner's number) that nTwo goes back
        // along, with the same vertices, or -1.
    auto                Shared = [ & ]( size_t nOne, size_t nTwo, int &nOtherEdge )
    {
        for ( int nA = 0; nA < 3; nA++ )
            for ( int nB = 0; nB < 3; nB++ )
                if ( anFaces[ nOne * 3 + (size_t)nA ] == anFaces[ nTwo * 3 + (size_t)( ( nB + 1 ) % 3 ) ] &&
                     anFaces[ nOne * 3 + (size_t)( ( nA + 1 ) % 3 ) ] == anFaces[ nTwo * 3 + (size_t)nB ] )
                {
                    nOtherEdge = nB;
                    return nA;
                }
        return -1;
    };
        // How square the two are as one: 0 for no face at all, 1 for a
        // rectangle, less the more they are folded.
    auto                Squareness = [ & ]( size_t nOne, size_t nTwo, double dFlat )
    {
        int nEdge, nOther = 0;

        if ( ! anKind.empty() && anKind[ nOne ] != anKind[ nTwo ] )
            return 0.0;
        nEdge = Shared( nOne, nTwo, nOther );
        if ( nEdge < 0 || Dot( aoNormals[ nOne ], aoNormals[ nTwo ] ) < dFlat )
            return 0.0;

        S3     aoAt[ 4 ] = { At( anFaces[ nOne * 3 + (size_t)nEdge ] ), At( anFaces[ nTwo * 3 + (size_t)( ( nOther + 2 ) % 3 ) ] ),
                             At( anFaces[ nOne * 3 + (size_t)( ( nEdge + 1 ) % 3 ) ] ), At( anFaces[ nOne * 3 + (size_t)( ( nEdge + 2 ) % 3 ) ] ) };
        S3     oUp = aoNormals[ nOne ] + aoNormals[ nTwo ];
        double dWorst = 1.0;

        for ( int n = 0; n < 4; n++ )
        {
            S3      oA = aoAt[ ( n + 1 ) % 4 ] - aoAt[ n ], oB = aoAt[ ( n + 3 ) % 4 ] - aoAt[ n ];
            double  dSize = sqrt( Dot( oA, oA ) * Dot( oB, oB ) * Dot( oUp, oUp ) );

            dWorst = (std::min)( dWorst, ( dSize > 0.0 ) ? Dot( Cross( oA, oB ), oUp ) / dSize : 0.0 );
        }
        return (std::max)( 0.0, dWorst );
    };

    for ( size_t n = 0; n < nTriangles; n++ )
    {
        S3     oA = At( anFaces[ n * 3 ] );
        S3     oNormal = Cross( At( anFaces[ n * 3 + 1 ] ) - oA, At( anFaces[ n * 3 + 2 ] ) - oA );
        double dLength = sqrt( Dot( oNormal, oNormal ) );

        if ( dLength > 0.0 )
            aoNormals[ n ] = oNormal * ( 1.0 / dLength );
    }

        // Nearly every program writes a four-sided face as two triangles one
        // after the other.
    for ( size_t n = 0; n + 1 < nTriangles; n++ )
    {
        if ( anWith[ n ] < 0 && Squareness( n, n + 1, 0.5 ) > 0.05 )
        {
            anWith[ n ] = (int)n + 1;
            anWith[ n + 1 ] = (int)n;
        }
    }

        // Then the rest, the squarest first.
    struct SJoin { double dSquare; int nOne, nTwo; };
    std::vector<SJoin>                  aoJoins;
    std::unordered_map<uint64_t, int>   oEdges;

    for ( size_t n = 0; n < nTriangles; n++ )
    {
        for ( int nEdge = 0; nEdge < 3 && anWith[ n ] < 0; nEdge++ )
        {
            uint64_t nKey = Pair( anFaces[ n * 3 + (size_t)nEdge ], anFaces[ n * 3 + (size_t)( ( nEdge + 1 ) % 3 ) ] );
            auto     oPlace = oEdges.insert( std::make_pair( nKey, (int)n ) );

            if ( ! oPlace.second )
            {
                double dSquare = Squareness( (size_t)oPlace.first->second, n, 0.9 );

                if ( dSquare > 0.3 )
                    aoJoins.push_back( { dSquare, oPlace.first->second, (int)n } );
            }
        }
    }
    std::stable_sort( aoJoins.begin(), aoJoins.end(), []( const SJoin &a, const SJoin &b ) { return a.dSquare > b.dSquare; } );
    for ( const SJoin &oJoin : aoJoins )
    {
        if ( anWith[ (size_t)oJoin.nOne ] < 0 && anWith[ (size_t)oJoin.nTwo ] < 0 )
        {
            anWith[ (size_t)oJoin.nOne ] = oJoin.nTwo;
            anWith[ (size_t)oJoin.nTwo ] = oJoin.nOne;
        }
    }

    anCounts.clear();
    anFrom.clear();
    for ( size_t n = 0; n < nTriangles; n++ )
    {
        if ( anWith[ n ] >= 0 && (size_t)anWith[ n ] < n )
            continue;
        if ( anWith[ n ] < 0 )
        {
            anCounts.push_back( 3 );
            for ( int nCorner = 0; nCorner < 3; nCorner++ )
                anFrom.push_back( (int)n * 3 + nCorner );
            continue;
        }

        int nOther = 0;
        int nEdge = Shared( n, (size_t)anWith[ n ], nOther );

        anCounts.push_back( 4 );
        anFrom.push_back( (int)n * 3 + nEdge );
        anFrom.push_back( anWith[ n ] * 3 + ( nOther + 2 ) % 3 );
        anFrom.push_back( (int)n * 3 + ( nEdge + 1 ) % 3 );
        anFrom.push_back( (int)n * 3 + ( nEdge + 2 ) % 3 );
    }
}

BOOL HasEdge( const SCage &oCage, const std::vector<int> &anFaces, int nA, int nB )
{
    nA = oCage.anPoint[ (size_t)nA ];
    nB = oCage.anPoint[ (size_t)nB ];

    size_t nFrom = 0;

    for ( int nCount : oCage.anCounts )
    {
        for ( int n = 0; n < nCount; n++ )
        {
            int nOne = oCage.anPoint[ (size_t)anFaces[ (size_t)oCage.anFrom[ nFrom + (size_t)n ] ] ];
            int nTwo = oCage.anPoint[ (size_t)anFaces[ (size_t)oCage.anFrom[ nFrom + (size_t)( ( n + 1 ) % nCount ) ] ] ];

            if ( ( nOne == nA && nTwo == nB ) || ( nOne == nB && nTwo == nA ) )
                return TRUE;
        }
        nFrom += (size_t)nCount;
    }
    return FALSE;
}

}
