/*************************************************************************
*   CFur: hairs grown on a mesh when the scene loads. See Fur.h.         *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#include "Globals.h"

#include "Fur.h"
#include "Mesh.h"
#include "Parallel.h"
#include "Sampling.h"
#include "SceneJson.h"
#include "SceneSnapshot.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>

DYNAMIC_IMPLEMENTS( CFur, "fur" );

namespace
{
        // The most hairs a fur may ask for, and points each.
    const int MOST_HAIRS = 20000000;
    const int MOST_POINTS = 64;

        // What a random number is for: each has a stream of its own.
    enum ESalt { SALT_ROOT = 1, SALT_CLUMP = 2, SALT_KEEP = 3, SALT_LENGTH = 4, SALT_STRAY = 5, SALT_CURL = 6, SALT_FRIZZ = 7, SALT_MOVER = 8, SALT_DETAIL = 9 };

    double Random( uint64_t nKey, uint64_t nSalt )
    {
        return (double)RaySampling::Unit( RaySampling::Mix( nKey + ( nSalt * 0x9E3779B97F4A7C15ULL ) ) );
    }

    double Dot( const double a[ 3 ], const double b[ 3 ] ) { return ( a[ 0 ] * b[ 0 ] ) + ( a[ 1 ] * b[ 1 ] ) + ( a[ 2 ] * b[ 2 ] ); }

    BOOL Unit( double a[ 3 ] )
    {
        double nLong = sqrt( Dot( a, a ) );

        if ( ! ( nLong > 1e-300 ) )
            return FALSE;
        for ( int c = 0; c < 3; c++ )
            a[ c ] /= nLong;
        return TRUE;
    }

        // Two unit vectors square to the unit vector a and to each other.
    void Across( const double a[ 3 ], double b[ 3 ], double d[ 3 ] )
    {
        double anOff[ 3 ] = { 0.0, 0.0, 0.0 };
        int    nLeast = ( ABS( a[ 0 ] ) < ABS( a[ 1 ] ) ) ? 0 : 1;

        if ( ABS( a[ 2 ] ) < ABS( a[ nLeast ] ) )
            nLeast = 2;
        anOff[ nLeast ] = 1.0;

        double nLean = Dot( anOff, a );

        for ( int c = 0; c < 3; c++ )
            b[ c ] = anOff[ c ] - ( a[ c ] * nLean );
        Unit( b );
        d[ 0 ] = ( a[ 1 ] * b[ 2 ] ) - ( a[ 2 ] * b[ 1 ] );
        d[ 1 ] = ( a[ 2 ] * b[ 0 ] ) - ( a[ 0 ] * b[ 2 ] );
        d[ 2 ] = ( a[ 0 ] * b[ 1 ] ) - ( a[ 1 ] * b[ 0 ] );
    }

        // Turns v the shortest way that takes the unit vector a onto b.
    void Carry( const double a[ 3 ], const double b[ 3 ], const double v[ 3 ], double anOut[ 3 ] )
    {
        double nCos = Dot( a, b );

        if ( nCos < -0.999999 )
        {
                // Opposite: a half turn about any axis square to a.
            double anAxis[ 3 ], anOther[ 3 ];

            Across( a, anAxis, anOther );

            double nAlong = 2.0 * Dot( v, anAxis );

            for ( int c = 0; c < 3; c++ )
                anOut[ c ] = ( anAxis[ c ] * nAlong ) - v[ c ];
            return;
        }

        double nBy = ( Dot( a, v ) + Dot( b, v ) ) / ( 1.0 + nCos );
        double nAlong = 2.0 * Dot( a, v );

            // v - (a + b)(a + b).v / (1 + a.b) + 2 b (a.v)
        for ( int c = 0; c < 3; c++ )
            anOut[ c ] = v[ c ] - ( ( a[ c ] + b[ c ] ) * nBy ) + ( b[ c ] * nAlong );
    }

        // Runs fnDo over 0 to nCount in blocks, on every core. What a block
        // does must depend on its own indices alone.
    void InBlocks( int nCount, const std::function<void ( int, int )> &fnDo )
    {
        const int   BLOCK = 4096;
        int         nBlocks = ( nCount + BLOCK - 1 ) / BLOCK;

        RayParallel::For( nBlocks, [ & ]( int nBlock )
        {
            fnDo( nBlock * BLOCK, (std::min)( nCount, ( nBlock + 1 ) * BLOCK ) );
        } );
    }
}

CFur::CFur( void ) :
    m_nCount( 10000 ),
    m_nDensity( 1.0 ),
    m_bLengthGiven( FALSE ),
    m_nLength( 0.1 ),
    m_nLengthVariation( 0.2 ),
    m_nPoints( 6 ),
    m_oComb( 0.0, 0.0, 0.0 ),
    m_nLay( 0.6 ),
    m_nDroop( 0.0 ),
    m_nStray( 0.1 ),
    m_nClump( 0.0 ),
    m_nClumps( 0 ),
    m_nClumpShape( 1.5 ),
    m_nCurl( 0.0 ),
    m_nCurls( 2.0 ),
    m_nFrizz( 0.0 ),
    m_nSeed( 0 ),
    m_nDetail( 1.0 ),
    m_bAutoDetail( FALSE ),
    m_bFitted( FALSE ),
    m_bSkinCoords( FALSE ),
    m_bMotion( FALSE ),
    m_nMovedFrame( 0.0 ),
    m_bMovedGiven( FALSE ),
    m_nStepsMade( 0 ),
    m_bPosedAnew( FALSE )
{
    m_nDensity.SetRange( 0.0, 1.0 );
    m_nLength.SetRange( 0.0, 1e30 );
    m_nLay.SetRange( 0.0, 1.0 );
    m_nClump.SetRange( 0.0, 1.0 );
}

CFur::~CFur( void )
{
    Unregister();
}

void CFur::Place( const std::vector<double> &anAreas, uint64_t nSalt, int nIndex, int nCount, SRoot &oRoot ) const
{
    const CMesh::SGeometry &oSkin = *m_pSkin->GetGeometry();
    uint64_t    nKey = RaySampling::Mix( ( (uint64_t)(uint32_t)m_nSeed << 32 ) ^ (uint64_t)(uint32_t)nIndex ^ ( nSalt << 56 ) );
        // One root in each equal share of the area, so they are spread evenly.
    double      nAt = ( nIndex + Random( nKey, 11 ) ) / nCount * anAreas.back();
    size_t      nFace = (size_t)( std::upper_bound( anAreas.begin(), anAreas.end(), nAt ) - anAreas.begin() );
    double      nRoot = sqrt( Random( nKey, 12 ) );
    double      nOther = Random( nKey, 13 );
    double      anShare[ 3 ] = { 1.0 - nRoot, nRoot * ( 1.0 - nOther ), nRoot * nOther };

    if ( nFace >= anAreas.size() )
        nFace = anAreas.size() - 1;
    oRoot.nFace = (int)nFace;
    for ( int k = 0; k < 3; k++ )
        oRoot.anShare[ k ] = anShare[ k ];
    oRoot.bHasUV = oSkin.anCornerUVs.empty() ? FALSE : TRUE;
    oRoot.nU = oRoot.nV = 0.0;
    for ( int c = 0; c < 3; c++ )
        oRoot.anAt[ c ] = oRoot.anNormal[ c ] = 0.0;
    for ( int nCorner = 0; nCorner < 3; nCorner++ )
    {
        size_t      nVertex = (size_t)oSkin.anKept[ ( nFace * 3 ) + nCorner ];
        CVector     oAt( oSkin.aoVertices[ nVertex ] );
        CVector     oNormal( oSkin.aoVertexNormals.empty() ? oSkin.aoFaceNormals[ nFace ] : oSkin.aoVertexNormals[ nVertex ] );
        double      anAt[ 3 ] = { oAt.GetX(), oAt.GetY(), oAt.GetZ() };
        double      anNormal[ 3 ] = { oNormal.GetX(), oNormal.GetY(), oNormal.GetZ() };

        for ( int c = 0; c < 3; c++ )
        {
            oRoot.anAt[ c ] += anAt[ c ] * anShare[ nCorner ];
            oRoot.anNormal[ c ] += anNormal[ c ] * anShare[ nCorner ];
        }
        if ( oRoot.bHasUV )
        {
            oRoot.nU += oSkin.anCornerUVs[ ( nFace * 6 ) + ( nCorner * 2 ) ] * anShare[ nCorner ];
            oRoot.nV += oSkin.anCornerUVs[ ( nFace * 6 ) + ( nCorner * 2 ) + 1 ] * anShare[ nCorner ];
        }
    }
    if ( ! Unit( oRoot.anNormal ) )
    {
        CVector oFace( oSkin.aoFaceNormals[ nFace ] );

        oRoot.anNormal[ 0 ] = oFace.GetX();
        oRoot.anNormal[ 1 ] = oFace.GetY();
        oRoot.anNormal[ 2 ] = oFace.GetZ();
    }
}

namespace
{
        // A root as a texture sees it.
    void PointOf( const CFur::SRoot &oRoot, STexturePoint &oAt )
    {
        oAt.oPoint.Set( oRoot.anAt[ 0 ], oRoot.anAt[ 1 ], oRoot.anAt[ 2 ] );
        oAt.nU = oRoot.nU;
        oAt.nV = oRoot.nV;
        oAt.bHasUV = oRoot.bHasUV;
        oAt.bHasColor = FALSE;
    }
}

void CFur::PrepareGuides( void )
{
    const CMesh::SGeometry &oSkin = *m_pSkin->GetGeometry();

    for ( size_t nGuide = 0; nGuide < m_aoGuides.size(); nGuide++ )
    {
        SGuide     &oGuide = m_aoGuides[ nGuide ];
        size_t      nPoints = oGuide.anGiven.size() / 3;
        double      nNearest = 1e300;

            // The skin's normal where it grows: the nearest vertex's.
        for ( size_t nFace = 0; nFace < oSkin.aoFaceNormals.size(); nFace++ )
        {
            for ( int nCorner = 0; nCorner < 3; nCorner++ )
            {
                size_t  nVertex = (size_t)oSkin.anKept[ ( nFace * 3 ) + nCorner ];
                CVector oAt( oSkin.aoVertices[ nVertex ] );
                double  anOff[ 3 ] = { oAt.GetX() - oGuide.anGiven[ 0 ], oAt.GetY() - oGuide.anGiven[ 1 ], oAt.GetZ() - oGuide.anGiven[ 2 ] };
                double  nFar = Dot( anOff, anOff );

                if ( nFar < nNearest )
                {
                    CVector oNormal( oSkin.aoVertexNormals.empty() ? oSkin.aoFaceNormals[ nFace ] : oSkin.aoVertexNormals[ nVertex ] );

                    nNearest = nFar;
                    oGuide.anNormal[ 0 ] = oNormal.GetX();
                    oGuide.anNormal[ 1 ] = oNormal.GetY();
                    oGuide.anNormal[ 2 ] = oNormal.GetZ();
                }
            }
        }

            // Its shape at even lengths along it, for a length of 1.
        std::vector<double> anFar( nPoints, 0.0 );

        for ( size_t n = 1; n < nPoints; n++ )
        {
            double anStep[ 3 ];

            for ( int c = 0; c < 3; c++ )
                anStep[ c ] = oGuide.anGiven[ ( n * 3 ) + c ] - oGuide.anGiven[ ( ( n - 1 ) * 3 ) + c ];
            anFar[ n ] = anFar[ n - 1 ] + sqrt( Dot( anStep, anStep ) );
        }
        oGuide.nLength = anFar.back();
        oGuide.anShape.assign( (size_t)m_nPoints * 3, 0.0 );

        size_t nFrom = 0;

        for ( int n = 1; n < m_nPoints; n++ )
        {
            double nWanted = oGuide.nLength * n / ( m_nPoints - 1 );

            while ( nFrom + 2 < nPoints && anFar[ nFrom + 1 ] < nWanted )
                nFrom++;

            double nSpan = anFar[ nFrom + 1 ] - anFar[ nFrom ];
            double nShare = ( nSpan > 0.0 ) ? (std::min)( 1.0, ( nWanted - anFar[ nFrom ] ) / nSpan ) : 1.0;

            for ( int c = 0; c < 3; c++ )
            {
                double nA = oGuide.anGiven[ ( nFrom * 3 ) + c ];
                double nB = oGuide.anGiven[ ( ( nFrom + 1 ) * 3 ) + c ];

                oGuide.anShape[ ( (size_t)n * 3 ) + c ] = ( nA + ( ( nB - nA ) * nShare ) - oGuide.anGiven[ (size_t)c ] ) / oGuide.nLength;
            }
        }
    }
}

void CFur::Style( const SRoot &oRoot, uint64_t nKey, double *anShape, BOOL bPlain ) const
{
    STexturePoint   oAt;
    double          nLength;
    double          anOwn[ 3 ];

    PointOf( oRoot, oAt );
    nLength = m_nLength.At( oAt );

        // The way it leans of its own.
    double nZ = 1.0 - ( 2.0 * Random( nKey, SALT_STRAY ) );
    double nTurn = 2.0 * PI * Random( nKey, SALT_STRAY + 32 );
    double nR = sqrt( (std::max)( 0.0, 1.0 - ( nZ * nZ ) ) );
    double nStray = bPlain ? 0.0 : (double)m_nStray;

    anOwn[ 0 ] = nR * cos( nTurn ) * nStray;
    anOwn[ 1 ] = nR * sin( nTurn ) * nStray;
    anOwn[ 2 ] = nZ * nStray;

    for ( int c = 0; c < 3; c++ )
        anShape[ c ] = 0.0;
    if ( ! m_aoGuides.empty() )
    {
            // The guides' shapes, each turned from its own skin to this,
            // and their lengths, weighed by 1 / distance^4.
        double nAll = 0.0;
        double nLong = 0.0;

        for ( int n = 3; n < m_nPoints * 3; n++ )
            anShape[ n ] = 0.0;
        for ( size_t nGuide = 0; nGuide < m_aoGuides.size(); nGuide++ )
        {
            const SGuide   &oGuide = m_aoGuides[ nGuide ];
            double          anOff[ 3 ];

            for ( int c = 0; c < 3; c++ )
                anOff[ c ] = oRoot.anAt[ c ] - oGuide.anGiven[ (size_t)c ];

            double nFar = Dot( anOff, anOff ) + ( 1e-6 * oGuide.nLength * oGuide.nLength );
            double nWeight = 1.0 / ( nFar * nFar );

            nAll += nWeight;
            nLong += oGuide.nLength * nWeight;
            for ( int n = 1; n < m_nPoints; n++ )
            {
                double anTurned[ 3 ];

                Carry( oGuide.anNormal, oRoot.anNormal, &oGuide.anShape[ (size_t)n * 3 ], anTurned );
                for ( int c = 0; c < 3; c++ )
                    anShape[ ( n * 3 ) + c ] += anTurned[ c ] * nWeight;
            }
        }
        if ( ! m_bLengthGiven )
            nLength = nLong / nAll;
        for ( int n = 1; n < m_nPoints; n++ )
        {
            double nAlong = (double)n / ( m_nPoints - 1 );

            for ( int c = 0; c < 3; c++ )
                anShape[ ( n * 3 ) + c ] = ( anShape[ ( n * 3 ) + c ] / nAll ) + ( anOwn[ c ] * nAlong );
        }
    }
    else
    {
            // Up from the skin, bending over toward where it is combed.
        CVector oComb( m_oComb );
        double anComb[ 3 ] = { oComb.GetX(), oComb.GetY(), oComb.GetZ() };
        double nUp = Dot( anComb, oRoot.anNormal );
        double nLay = 0.0;

        for ( int c = 0; c < 3; c++ )
            anComb[ c ] -= oRoot.anNormal[ c ] * nUp;

            // Where the comb runs straight into the skin there is no way to
            // lie, so hairs stand up more the nearer they are to that.
        double nFlat = sqrt( Dot( anComb, anComb ) );

        if ( Unit( anComb ) )
            nLay = m_nLay.At( oAt ) * (std::min)( 1.0, 3.0 * nFlat );
        else
            anComb[ 0 ] = anComb[ 1 ] = anComb[ 2 ] = 0.0;
        for ( int n = 1; n < m_nPoints; n++ )
        {
            double nAlong = ( n - 0.5 ) / ( m_nPoints - 1 );
            double nAngle = 0.5 * PI * nLay * ( 0.45 + ( 0.55 * nAlong ) );
            double anStep[ 3 ];

            for ( int c = 0; c < 3; c++ )
                anStep[ c ] = ( oRoot.anNormal[ c ] * cos( nAngle ) ) + ( anComb[ c ] * sin( nAngle ) ) + anOwn[ c ];
            if ( ! Unit( anStep ) )
            {
                for ( int c = 0; c < 3; c++ )
                    anStep[ c ] = oRoot.anNormal[ c ];
            }
            for ( int c = 0; c < 3; c++ )
                anShape[ ( n * 3 ) + c ] = anShape[ ( ( n - 1 ) * 3 ) + c ] + ( anStep[ c ] / ( m_nPoints - 1 ) );
        }
    }

        // Its own weight, which pulls it down more toward the tip.
    if ( m_nDroop > 0.0 )
    {
        double anLast[ 3 ] = { 0.0, 0.0, 0.0 };
        double anSum[ 3 ] = { 0.0, 0.0, 0.0 };

        for ( int n = 1; n < m_nPoints; n++ )
        {
            double anStep[ 3 ];
            double nLong;

            for ( int c = 0; c < 3; c++ )
                anStep[ c ] = anShape[ ( n * 3 ) + c ] - anLast[ c ];
            nLong = sqrt( Dot( anStep, anStep ) );
            for ( int c = 0; c < 3; c++ )
                anLast[ c ] = anShape[ ( n * 3 ) + c ];
            anStep[ 1 ] -= nLong * m_nDroop * n / ( m_nPoints - 1 );
            if ( Unit( anStep ) )
            {
                for ( int c = 0; c < 3; c++ )
                    anSum[ c ] += anStep[ c ] * nLong;
            }
            for ( int c = 0; c < 3; c++ )
                anShape[ ( n * 3 ) + c ] = anSum[ c ];
        }
    }

    if ( ! bPlain )
        nLength *= 1.0 - ( m_nLengthVariation * Random( nKey, SALT_LENGTH ) );
    for ( int n = 3; n < m_nPoints * 3; n++ )
        anShape[ n ] *= nLength;

    if ( m_nCurl > 0.0 && m_nCurls != 0.0 && ! bPlain )
    {
            // Round and round the line from its root to its tip, opening
            // over its first turn.
        double anAxis[ 3 ], anFirst[ 3 ], anSecond[ 3 ];
        double nPhase = 2.0 * PI * Random( nKey, SALT_CURL );

        for ( int c = 0; c < 3; c++ )
            anAxis[ c ] = anShape[ ( ( m_nPoints - 1 ) * 3 ) + c ];
        if ( Unit( anAxis ) )
        {
            Across( anAxis, anFirst, anSecond );
            for ( int n = 1; n < m_nPoints; n++ )
            {
                double nTurned = m_nCurls * n / ( m_nPoints - 1 );
                double nAngle = nPhase + ( 2.0 * PI * nTurned );
                double nOpen = m_nCurl * (std::min)( 1.0, ABS( nTurned ) );

                for ( int c = 0; c < 3; c++ )
                    anShape[ ( n * 3 ) + c ] += nOpen * ( ( cos( nAngle ) * anFirst[ c ] ) + ( sin( nAngle ) * anSecond[ c ] ) );
            }
        }
    }
}

BOOL CFur::SkinAreas( std::vector<double> &anAreas ) const
{
    const CMesh::SGeometry &oSkin = *m_pSkin->GetGeometry();
    double                  nArea = 0.0;

    anAreas.resize( (size_t)oSkin.FaceCount() );
    for ( size_t nFace = 0; nFace < anAreas.size(); nFace++ )
    {
        CVector oA( oSkin.aoVertices[ (size_t)oSkin.anKept[ nFace * 3 ] ] );
        CVector oB( oSkin.aoVertices[ (size_t)oSkin.anKept[ ( nFace * 3 ) + 1 ] ] );
        CVector oC( oSkin.aoVertices[ (size_t)oSkin.anKept[ ( nFace * 3 ) + 2 ] ] );
        CVector oOne( oB - oA );
        CVector oTwo( oC - oA );
        CVector oCross( oOne.Cross( oTwo ) );

        nArea += 0.5 * (double)oCross.Magnitude();
        anAreas[ nFace ] = nArea;
    }
    if ( ! ( nArea > 0.0 ) )
        return RayJson::Fail( "the mesh fur grows on has no area" );
    return TRUE;
}

void CFur::RestMovers( const std::vector<double> &anAreas, std::vector<SRoot> &aoRoots, std::vector<double> &anRest ) const
{
    size_t  nEach = (size_t)m_nPoints * 3;
    int     nMovers = m_oMotion.nMovers;

    aoRoots.resize( (size_t)nMovers );
    anRest.assign( (size_t)nMovers * nEach, 0.0 );
    InBlocks( nMovers, [ & ]( int nFirst, int nLast )
    {
        for ( int n = nFirst; n < nLast; n++ )
        {
            Place( anAreas, SALT_MOVER, n, nMovers, aoRoots[ (size_t)n ] );
            Style( aoRoots[ (size_t)n ], 0, &anRest[ (size_t)n * nEach ], TRUE );
        }
    } );
}

namespace
{
        // How far the movers have been moved from their groomed shapes, and
        // the hairs that bend with them.
    class CFollow
    {
            size_t                              m_nPoints;
            double                              m_nReach;
            const std::vector<CFur::SRoot>     &m_aoRoots;
            std::vector<double>                 m_anBy;     // for a hair of length 1
            std::unordered_map<uint64_t, std::vector<int> > m_oCells;

            int64_t CellOf( double nAt ) const { return (int64_t)floor( nAt / m_nReach ); }
            static uint64_t Key( int64_t nX, int64_t nY, int64_t nZ )
            {
                return ( (uint64_t)( nX & 0x1FFFFF ) << 42 ) | ( (uint64_t)( nY & 0x1FFFFF ) << 21 ) | (uint64_t)( nZ & 0x1FFFFF );
            }

        public:
            CFollow( size_t nPoints, double nArea, const std::vector<CFur::SRoot> &aoRoots, const std::vector<double> &anRest,
                     const std::vector<double> &anMoved ) :
                m_nPoints( nPoints ),
                    // Wide enough to find several movers everywhere.
                m_nReach( 2.0 * sqrt( nArea / (double)aoRoots.size() ) ),
                m_aoRoots( aoRoots ),
                m_anBy( anMoved )
            {
                for ( size_t n = 0; n < aoRoots.size(); n++ )
                {
                    const double *anAt = aoRoots[ n ].anAt;
                    const double *anShape = &anRest[ n * nPoints * 3 ];
                    double        nLong = Length( anShape );

                    for ( size_t c = 0; c < nPoints * 3; c++ )
                        m_anBy[ ( n * nPoints * 3 ) + c ] = ( nLong > 0.0 ) ? m_anBy[ ( n * nPoints * 3 ) + c ] - ( anShape[ c ] / nLong ) : 0.0;
                    if ( nLong > 0.0 )
                        m_oCells[ Key( CellOf( anAt[ 0 ] ), CellOf( anAt[ 1 ] ), CellOf( anAt[ 2 ] ) ) ].push_back( (int)n );
                }
            }

            double Length( const double *anShape ) const
            {
                double nLong = 0.0;

                for ( size_t p = 1; p < m_nPoints; p++ )
                    nLong += Piece( anShape, p );
                return nLong;
            }

            static double Piece( const double *anShape, size_t p )
            {
                double anPiece[ 3 ];

                for ( size_t c = 0; c < 3; c++ )
                    anPiece[ c ] = anShape[ ( p * 3 ) + c ] - anShape[ ( ( p - 1 ) * 3 ) + c ];
                return sqrt( Dot( anPiece, anPiece ) );
            }

                // Bends a groomed hair as the movers round its root are, each
                // of its pieces keeping its length.
            void Bend( const CFur::SRoot &oRoot, double *anShape ) const
            {
                std::vector<double> anBy( m_nPoints * 3, 0.0 );
                std::vector<double> anLong( m_nPoints, 0.0 );
                double              nAll = 0.0;
                double              nLong = 0.0;

                for ( int nNear = 0; nNear < 27; nNear++ )
                {
                    auto oFound = m_oCells.find( Key( CellOf( oRoot.anAt[ 0 ] ) + ( nNear % 3 ) - 1, CellOf( oRoot.anAt[ 1 ] ) + ( ( nNear / 3 ) % 3 ) - 1,
                                                      CellOf( oRoot.anAt[ 2 ] ) + ( nNear / 9 ) - 1 ) );

                    if ( oFound == m_oCells.end() )
                        continue;
                    for ( int nMover : oFound->second )
                    {
                        const CFur::SRoot  &oMover = m_aoRoots[ (size_t)nMover ];
                        double              anOff[ 3 ];

                        for ( int c = 0; c < 3; c++ )
                            anOff[ c ] = oMover.anAt[ c ] - oRoot.anAt[ c ];

                        double nShare = 1.0 - ( Dot( anOff, anOff ) / ( m_nReach * m_nReach ) );
                        double nSame = Dot( oMover.anNormal, oRoot.anNormal );

                        if ( ! ( nShare > 0.0 ) || ! ( nSame > 0.0 ) )
                            continue;
                        nShare *= nShare * nSame;
                        nAll += nShare;
                        for ( size_t p = 1; p < m_nPoints; p++ )
                        {
                            double anTurned[ 3 ];

                            Carry( oMover.anNormal, oRoot.anNormal, &m_anBy[ ( ( (size_t)nMover * m_nPoints ) + p ) * 3 ], anTurned );
                            for ( size_t c = 0; c < 3; c++ )
                                anBy[ ( p * 3 ) + c ] += anTurned[ c ] * nShare;
                        }
                    }
                }
                if ( ! ( nAll > 0.0 ) )
                    return;
                for ( size_t p = 1; p < m_nPoints; p++ )
                    nLong += anLong[ p ] = Piece( anShape, p );
                for ( size_t n = 3; n < m_nPoints * 3; n++ )
                    anBy[ n ] = anShape[ n ] + ( anBy[ n ] * nLong / nAll );
                for ( size_t p = 1; p < m_nPoints; p++ )
                {
                    double nIs = Piece( &anBy[ 0 ], p );

                    for ( size_t c = 0; c < 3; c++ )
                    {
                        double nStep = ( nIs > 0.0 ) ? ( anBy[ ( p * 3 ) + c ] - anBy[ ( ( p - 1 ) * 3 ) + c ] ) * anLong[ p ] / nIs : 0.0;

                        anShape[ ( p * 3 ) + c ] = anShape[ ( ( p - 1 ) * 3 ) + c ] + nStep;
                    }
                }
            }
    };
}

BOOL CFur::Grow( SStore &oStore, std::vector<SPlant> &aoPlants )
{
    const BOOL bPlays = PosePlays();

    oStore = SStore();
    oStore.nPoints = m_nPoints;
    std::vector<SRoot>().swap( m_aoRoots );
    if ( ! m_pSkin || ! m_pSkin->GetGeometry() || m_pSkin->GetGeometry()->FaceCount() == 0 )
        return TRUE;
    if ( Waits() )
        return TRUE;

    std::vector<double>         anAreas;
    std::vector<SRoot>          aoMovers;
    std::vector<double>         anRest;
    std::unique_ptr<CFollow>    pFollow;

    if ( ! SkinAreas( anAreas ) )
        return FALSE;

    double                      nArea = anAreas.back();

    PrepareGuides();
    if ( m_bMotion && ! m_anMoved.empty() )
    {
        RestMovers( anAreas, aoMovers, anRest );
        pFollow.reset( new CFollow( (size_t)m_nPoints, nArea, aoMovers, anRest, m_anMoved ) );
    }

        // The clumps' middle hairs, and a grid of cells to find the nearest
        // by. They are styled as any hair.
    BOOL                        bClumps = ( m_nClump.IsMapped() || m_nClump.Get() > 0.0 ) ? TRUE : FALSE;
    int                         nClumps = bClumps ? ( ( m_nClumps > 0 ) ? m_nClumps : (std::max)( 1, m_nCount / 50 ) ) : 0;
    size_t                      nEach = (size_t)m_nPoints * 3;
    std::vector<SRoot>          aoClumps( (size_t)nClumps );
    std::vector<double>         anClumps( (size_t)nClumps * nEach );
    double                      nCell = bClumps ? 1.5 * sqrt( nArea / nClumps ) : 1.0;
    std::unordered_map<uint64_t, std::vector<int> > oCells;
    auto CellOf = [ nCell ]( double nAt ) { return (int64_t)floor( nAt / nCell ); };
    auto CellKey = []( int64_t nX, int64_t nY, int64_t nZ )
    {
        return ( (uint64_t)( nX & 0x1FFFFF ) << 42 ) | ( (uint64_t)( nY & 0x1FFFFF ) << 21 ) | (uint64_t)( nZ & 0x1FFFFF );
    };

    InBlocks( nClumps, [ & ]( int nFirst, int nLast )
    {
        for ( int n = nFirst; n < nLast; n++ )
        {
            Place( anAreas, SALT_CLUMP, n, nClumps, aoClumps[ (size_t)n ] );
            Style( aoClumps[ (size_t)n ], RaySampling::Mix( ( (uint64_t)(uint32_t)m_nSeed << 32 ) ^ (uint64_t)(uint32_t)n ^ 0x434C554D50000000ULL ),
                   &anClumps[ (size_t)n * nEach ] );
            if ( pFollow )
                pFollow->Bend( aoClumps[ (size_t)n ], &anClumps[ (size_t)n * nEach ] );
        }
    } );
    for ( int n = 0; n < nClumps; n++ )
    {
        const double *anAt = aoClumps[ (size_t)n ].anAt;

        oCells[ CellKey( CellOf( anAt[ 0 ] ), CellOf( anAt[ 1 ] ), CellOf( anAt[ 2 ] ) ) ].push_back( n );
    }

        // Every hair, or none where the density leaves it out.
    auto KeyOf = [ this ]( int nHair )
    {
        return RaySampling::Mix( ( (uint64_t)(uint32_t)m_nSeed << 32 ) ^ (uint64_t)(uint32_t)nHair ^ 0x4841495200000000ULL );
    };
    std::vector<int>        anHairs;        // with less detail, the hairs that are grown

    for ( int nHair = 0; m_nDetail < 1.0 && nHair < m_nCount; nHair++ )
    {
        if ( Random( KeyOf( nHair ), SALT_DETAIL ) < m_nDetail )
            anHairs.push_back( nHair );
    }

    int                     nHairs = ( m_nDetail < 1.0 ) ? (int)anHairs.size() : m_nCount;
    std::vector<char>       anGrown( (size_t)nHairs, 0 );

    oStore.anGrown.resize( (size_t)nHairs * nEach );
    if ( m_bSkinCoords )
        m_aoRoots.resize( (size_t)nHairs );
    if ( bPlays )
        aoPlants.resize( (size_t)nHairs );

    InBlocks( nHairs, [ & ]( int nFirst, int nLast )
    {
        std::vector<double> anShape( nEach );

        for ( int nIn = nFirst; nIn < nLast; nIn++ )
        {
            int             nHair = anHairs.empty() ? nIn : anHairs[ (size_t)nIn ];
            SRoot           oRoot;
            uint64_t        nKey = KeyOf( nHair );
            STexturePoint   oAt;

            Place( anAreas, SALT_ROOT, nHair, m_nCount, oRoot );
            PointOf( oRoot, oAt );
            if ( Random( nKey, SALT_KEEP ) >= (double)m_nDensity.At( oAt ) )
                continue;
            Style( oRoot, nKey, &anShape[ 0 ] );
            if ( pFollow )
                pFollow->Bend( oRoot, &anShape[ 0 ] );

            double nPull = bClumps ? (double)m_nClump.At( oAt ) : 0.0;

            if ( nPull > 0.0 )
            {
                    // The nearest clump on its side of the skin, among the
                    // cells round the root.
                int64_t anCell[ 3 ] = { CellOf( oRoot.anAt[ 0 ] ), CellOf( oRoot.anAt[ 1 ] ), CellOf( oRoot.anAt[ 2 ] ) };
                double  nNearest = 1e300;
                int     nClump = -1;

                for ( int nNear = 0; nNear < 27; nNear++ )
                {
                    auto oFound = oCells.find( CellKey( anCell[ 0 ] + ( nNear % 3 ) - 1, anCell[ 1 ] + ( ( nNear / 3 ) % 3 ) - 1,
                                                        anCell[ 2 ] + ( nNear / 9 ) - 1 ) );

                    if ( oFound == oCells.end() )
                        continue;
                    for ( size_t nIn = 0; nIn < oFound->second.size(); nIn++ )
                    {
                        const SRoot    &oClump = aoClumps[ (size_t)oFound->second[ nIn ] ];
                        double          anOff[ 3 ];

                        for ( int c = 0; c < 3; c++ )
                            anOff[ c ] = oClump.anAt[ c ] - oRoot.anAt[ c ];

                        double nFar = Dot( anOff, anOff );

                        if ( Dot( oClump.anNormal, oRoot.anNormal ) > 0.0 &&
                             ( nFar < nNearest || ( nFar == nNearest && oFound->second[ nIn ] < nClump ) ) )
                        {
                            nNearest = nFar;
                            nClump = oFound->second[ nIn ];
                        }
                    }
                }
                if ( nClump >= 0 )
                {
                    const double *anMiddle = &anClumps[ (size_t)nClump * nEach ];
                    const double *anTip = &anMiddle[ nEach - 3 ];
                    const double *anOwnTip = &anShape[ nEach - 3 ];
                    double        nLong = sqrt( Dot( anTip, anTip ) );
                        // A hair shorter than its clump's stays shorter.
                    double        nBy = ( nLong > 0.0 ) ? (std::min)( 1.0, sqrt( Dot( anOwnTip, anOwnTip ) ) / nLong ) : 1.0;

                    for ( int n = 1; n < m_nPoints; n++ )
                    {
                        double nShare = nPull * pow( (double)n / ( m_nPoints - 1 ), (double)m_nClumpShape );

                        for ( int c = 0; c < 3; c++ )
                        {
                            double nTo = aoClumps[ (size_t)nClump ].anAt[ c ] - oRoot.anAt[ c ] + ( anMiddle[ ( n * 3 ) + c ] * nBy );
                            double &nIs = anShape[ (size_t)( ( n * 3 ) + c ) ];

                            nIs += ( nTo - nIs ) * nShare;
                        }
                    }
                }
            }

            if ( m_nFrizz > 0.0 )
            {
                const double *anTip = &anShape[ nEach - 3 ];
                double        nStep = m_nFrizz * sqrt( Dot( anTip, anTip ) );

                for ( int n = 1; n < m_nPoints; n++ )
                {
                    for ( int c = 0; c < 3; c++ )
                        anShape[ (size_t)( ( n * 3 ) + c ) ] += nStep * ( ( 2.0 * Random( nKey, SALT_FRIZZ + 64 + ( n * 3 ) + c ) ) - 1.0 ) *
                                                                (std::min)( 1.0, 2.0 * n / ( m_nPoints - 1 ) );
                }
            }

            double *anPoints = &oStore.anGrown[ (size_t)nIn * nEach ];

            for ( size_t n = 0; n < nEach; n++ )
            {
                anPoints[ n ] = oRoot.anAt[ n % 3 ] + anShape[ n ];
                    // One of no length isn't there.
                if ( anPoints[ n ] != anPoints[ n % 3 ] )
                    anGrown[ (size_t)nIn ] = 1;
            }
            if ( m_bSkinCoords )
                m_aoRoots[ (size_t)nIn ] = oRoot;
            if ( bPlays )
                aoPlants[ (size_t)nIn ] = SPlant{ oRoot.nFace, { (float)oRoot.anShare[ 0 ], (float)oRoot.anShare[ 1 ] } };
        }
    } );

        // The hairs that grew, side by side.
    size_t nKept = 0;

    for ( size_t n = 0; n < anGrown.size(); n++ )
    {
        if ( ! anGrown[ n ] )
            continue;
        if ( nKept != n )
        {
            std::copy( &oStore.anGrown[ n * nEach ], &oStore.anGrown[ n * nEach ] + nEach, &oStore.anGrown[ nKept * nEach ] );
            if ( m_bSkinCoords )
                m_aoRoots[ nKept ] = m_aoRoots[ n ];
            if ( bPlays )
                aoPlants[ nKept ] = aoPlants[ n ];
        }
        nKept++;
    }
    oStore.anGrown.resize( nKept * nEach );
    oStore.anGrown.shrink_to_fit();
    if ( m_bSkinCoords )
    {
        m_aoRoots.resize( nKept );
        m_aoRoots.shrink_to_fit();
    }
    if ( bPlays )
        aoPlants.resize( nKept );
    return TRUE;
}

BOOL CFur::PrepareShape( void )
{
    SStore                                      oStore;
    std::vector<SPlant>                         aoPlants;
    std::vector< std::shared_ptr<const STree> > apBlur;

    if ( const CFur *pFrom = CSharing::From() )
    {
        m_nDetail = pFrom->m_nDetail;
        m_bFitted = pFrom->m_bFitted;
        m_pTree = pFrom->m_pTree;
        m_apBlur = pFrom->m_apBlur;
        m_aoRoots = pFrom->m_aoRoots;
        return TRUE;
    }
    m_apBlur.clear();
    m_bPosedAnew = FALSE;
        // Before an animation begins, its skin is as it will be at its start.
    if ( PosePlays() && ! Waits() && m_aoPosedAt.empty() )
        m_pSkin->PoseSteps( -1e30, 0.0, 0.0, m_aoPosedAt, m_aaoBlurAt );
    if ( ! CheckWidth() || ! Grow( oStore, aoPlants ) )
        return FALSE;
    if ( aoPlants.empty() )
    {
        BuildTree( oStore, 1.0 / m_nDetail );
        return TRUE;
    }
    for ( size_t n = 0; n < (std::max)( m_aaoBlurAt.size(), (size_t)1 ); n++ )
    {
        SStore oCarried;

        if ( ! CarryHairs( oStore, aoPlants, m_aaoBlurAt.empty() ? m_aoPosedAt : m_aaoBlurAt[ n ], oCarried ) )
            return FALSE;
        BuildTree( oCarried, 1.0 / m_nDetail );
        apBlur.push_back( m_pTree );
    }
    if ( apBlur.size() > 1 )
        m_apBlur.swap( apBlur );
    return TRUE;
}

BOOL CFur::BendSkin( const CMix &aoMix, CFurSkin::SBent &oBent, std::vector<CVector> *paoVertices )
{
    std::vector<CVector>    aoVertices;
    std::string             strError;

    if ( ! m_pSkin->SkinAt( aoMix, aoVertices, strError ) )
        return RayJson::Fail( "the model fur grows on " + strError );
    m_pCarry->Bend( aoVertices, oBent );
    if ( paoVertices )
        paoVertices->swap( aoVertices );
    return TRUE;
}

BOOL CFur::CarryHairs( const SStore &oStore, const std::vector<SPlant> &aoPlants, const CMix &aoMix, SStore &oCarried )
{
    CFurSkin::SBent oBent;
    const size_t    nEach = (size_t)m_nPoints * 3;

    if ( ! BendSkin( aoMix, oBent ) )
        return FALSE;
    oCarried.nPoints = oStore.nPoints;
    oCarried.anGrown.resize( oStore.anGrown.size() );
    InBlocks( (int)aoPlants.size(), [ & ]( int nFirst, int nLast )
    {
        for ( int n = nFirst; n < nLast; n++ )
        {
            const SPlant       &oPlant = aoPlants[ (size_t)n ];
            const double       *anFrom = &oStore.anGrown[ (size_t)n * nEach ];
            double             *anTo = &oCarried.anGrown[ (size_t)n * nEach ];
            double              anShare[ 3 ] = { oPlant.anShare[ 0 ], oPlant.anShare[ 1 ], 1.0 - (double)oPlant.anShare[ 0 ] - (double)oPlant.anShare[ 1 ] };
            CFurSkin::SFrame    oFrame;

            m_pCarry->Carry( oBent, oPlant.nFace, anShare, oFrame );
            for ( int p = 0; p < m_nPoints; p++ )
            {
                double anStep[ 3 ], anTurned[ 3 ];

                for ( int c = 0; c < 3; c++ )
                    anStep[ c ] = anFrom[ ( p * 3 ) + c ] - anFrom[ c ];
                oFrame.Direction( anStep, anTurned );
                for ( int c = 0; c < 3; c++ )
                    anTo[ ( p * 3 ) + c ] = oFrame.anAt[ c ] + anTurned[ c ];
            }
        }
    } );
    return TRUE;
}

BOOL CFur::PoseAt( FLT nFrame, FLT nFps, FLT nShutter, BOOL &bChanged )
{
    CMix                aoAt;
    std::vector<CMix>   aaoBlurAt;

    bChanged = FALSE;
    if ( ! PosePlays() )
        return TRUE;
    m_pSkin->PoseSteps( nFrame, nFps, nShutter, aoAt, aaoBlurAt );
    if ( aoAt == m_aoPosedAt && aaoBlurAt == m_aaoBlurAt )
        return TRUE;
    bChanged = TRUE;
    m_aoPosedAt.swap( aoAt );
    m_aaoBlurAt.swap( aaoBlurAt );
    m_bPosedAnew = TRUE;
    return m_bMotion ? TRUE : Prepare();
}

    // How long its hairs can be: where a texture says, the longest of some
    // spread over the skin.
double CFur::LongestHair( const std::vector<double> &anAreas )
{
    const int   LOOKS = 256;
    double      nLongest = 0.0;

    if ( ! m_bLengthGiven && ! m_aoGuides.empty() )
    {
        PrepareGuides();
        for ( const SGuide &oGuide : m_aoGuides )
            nLongest = (std::max)( nLongest, oGuide.nLength );
        return nLongest;
    }
    if ( ! m_nLength.IsMapped() )
        return (double)m_nLength.Get();
    for ( int n = 0; n < LOOKS; n++ )
    {
        SRoot           oRoot;
        STexturePoint   oAt;

        Place( anAreas, SALT_ROOT, n, LOOKS, oRoot );
        PointOf( oRoot, oAt );
        nLongest = (std::max)( nLongest, (double)m_nLength.At( oAt ) );
    }
    return nLongest;
}

    // "detail": "auto" lets a hair's root be this much of a pixel wide.
static const double PIXEL_SHARE = 1.0 / 3.0;

BOOL CFur::FitDetail( const std::vector<CVector> &aoEyes, FLT nPixel, BOOL &bChanged )
{
    const double            LEAST_HAIRS = 1000.0;       // fewer would show as hairs, however small
    const double            STEPS = 4.0;                // the detail doubles in this many steps
    std::vector<double>     anAreas;
    CVector                 oLow, oHigh;
    double                  nNearest = 1e300;
    double                  nDetail = 1.0;

    bChanged = FALSE;
    if ( ! m_bAutoDetail )
        return TRUE;
    if ( m_pSkin && m_pSkin->GetGeometry() && m_pSkin->GetGeometry()->FaceCount() > 0 && m_pSkin->GetBounds( oLow, oHigh ) )
    {
        if ( ! SkinAreas( anAreas ) )
            return FALSE;
            // A skin whose pose plays is where that has it.
        if ( PosePlays() && ! m_aoPosedAt.empty() )
        {
            std::vector<CVector>    aoVertices;
            std::string             strError;

            if ( ! m_pSkin->SkinAt( m_aoPosedAt, aoVertices, strError ) )
                return RayJson::Fail( "the model fur grows on " + strError );
            for ( size_t n = 0; n < aoVertices.size(); n++ )
            {
                CVector &oAt = aoVertices[ n ];

                if ( n == 0 )
                    oLow = oHigh = oAt;
                oLow.Set( (std::min)( oLow.GetX(), oAt.GetX() ), (std::min)( oLow.GetY(), oAt.GetY() ), (std::min)( oLow.GetZ(), oAt.GetZ() ) );
                oHigh.Set( (std::max)( oHigh.GetX(), oAt.GetX() ), (std::max)( oHigh.GetY(), oAt.GetY() ), (std::max)( oHigh.GetZ(), oAt.GetZ() ) );
            }
        }
        for ( const CVector &oEye : aoEyes )
        {
            FLT     anEye[ 3 ];
            FLT     anLow[ 3 ] = { oLow.GetX(), oLow.GetY(), oLow.GetZ() };
            FLT     anHigh[ 3 ] = { oHigh.GetX(), oHigh.GetY(), oHigh.GetZ() };
            double  nSquare = 0.0;

            CVector oFrom( oEye );

            ToLocal( oFrom, anEye );
            for ( int c = 0; c < 3; c++ )
            {
                double nOff = (double)(std::max)( (std::max)( anLow[ c ] - anEye[ c ], anEye[ c ] - anHigh[ c ] ), (FLT)0.0 );

                nSquare += nOff * nOff;
            }
            nNearest = (std::min)( nNearest, sqrt( nSquare ) );
        }
        nNearest -= LongestHair( anAreas );

        double nMost = PIXEL_SHARE * nNearest * (double)nPixel;
        double nWidth = (double)(std::max)( m_nRootWidth, m_nTipWidth );

            // In steps, so a camera on its way in or out has the fur grown
            // anew only now and then, whichever frame is made first. Hairs
            // come and go one by one, each too thin to see.
        if ( ! aoEyes.empty() && nMost > nWidth && nWidth > 0.0 )
            nDetail = pow( 2.0, -floor( log2( nMost / nWidth ) * STEPS ) / STEPS );
        nDetail = (std::min)( 1.0, (std::max)( nDetail, LEAST_HAIRS / m_nCount ) );
    }
    if ( m_bFitted && nDetail == m_nDetail )
        return TRUE;
    bChanged = TRUE;
    m_bFitted = TRUE;
    m_nDetail = nDetail;
    return Waits() ? TRUE : Prepare();
}

BOOL CFur::GetPivotBounds( CVector &oMinimum, CVector &oMaximum )
{
    CVector oLow, oHigh;

    if ( ! ( PosePlays() || ( m_bAutoDetail && m_pSkin ) ) || ! m_pSkin->GetPivotBounds( oLow, oHigh ) )
        return GetBounds( oMinimum, oMaximum );
    for ( int nCorner = 0; nCorner < 8; nCorner++ )
    {
        FLT     anAt[ 3 ] = { ( nCorner & 1 ) ? oHigh.GetX() : oLow.GetX(), ( nCorner & 2 ) ? oHigh.GetY() : oLow.GetY(),
                              ( nCorner & 4 ) ? oHigh.GetZ() : oLow.GetZ() };
        CVector oAt( FromLocalPoint( anAt ) );

        if ( nCorner == 0 )
            oMinimum = oMaximum = oAt;
        oMinimum.Set( (std::min)( oMinimum.GetX(), oAt.GetX() ), (std::min)( oMinimum.GetY(), oAt.GetY() ), (std::min)( oMinimum.GetZ(), oAt.GetZ() ) );
        oMaximum.Set( (std::max)( oMaximum.GetX(), oAt.GetX() ), (std::max)( oMaximum.GetY(), oAt.GetY() ), (std::max)( oMaximum.GetZ(), oAt.GetZ() ) );
    }
    return TRUE;
}

BOOL CFur::Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SShape &oShape )
{
    if ( ! CCurves::Snapshot( oSnapshot, oShape ) )
        return FALSE;
    if ( ! m_bSkinCoords )
        return TRUE;

        // Where each hair grows, for textures read there (TextureAt): its
        // place in the texture's space, and the skin's coordinates.
    oSnapshot.aoCurves.back().nFirstRoot = (int)( oSnapshot.anCurveRoots.size() / 6 );
    oSnapshot.anCurveRoots.reserve( oSnapshot.anCurveRoots.size() + ( m_aoRoots.size() * 6 ) );
    for ( size_t n = 0; n < m_aoRoots.size(); n++ )
    {
        const SRoot &oRoot = m_aoRoots[ n ];
        FLT          anRoot[ 3 ] = { oRoot.anAt[ 0 ], oRoot.anAt[ 1 ], oRoot.anAt[ 2 ] };
        CVector      oAt( TextureSpace( FromLocalPoint( anRoot ) ) );

        oSnapshot.anCurveRoots.push_back( (float)oAt.GetX() );
        oSnapshot.anCurveRoots.push_back( (float)oAt.GetY() );
        oSnapshot.anCurveRoots.push_back( (float)oAt.GetZ() );
        oSnapshot.anCurveRoots.push_back( (float)oRoot.nU );
        oSnapshot.anCurveRoots.push_back( (float)oRoot.nV );
        oSnapshot.anCurveRoots.push_back( oRoot.bHasUV ? 1.0f : 0.0f );
    }
    return TRUE;
}

void CFur::TextureAt( CVector &oPoint, STexturePoint &oAt )
{
    CCurves::TextureAt( oPoint, oAt );
    if ( ! m_bSkinCoords )
        return;

    FLT     anLocal[ 3 ];
    SFound  oFound;

    ToLocal( oPoint, anLocal );

    double  anPoint[ 3 ] = { (double)anLocal[ 0 ], (double)anLocal[ 1 ], (double)anLocal[ 2 ] };

    if ( ! Locate( anPoint, oFound ) )
        return;

        // The strand is one place of the skin, so there is no footprint to
        // filter over.
    const SRoot &oRoot = m_aoRoots[ StrandOf( (size_t)oFound.nSegment ) ];
    FLT          anRoot[ 3 ] = { oRoot.anAt[ 0 ], oRoot.anAt[ 1 ], oRoot.anAt[ 2 ] };

    oAt.oPoint = TextureSpace( FromLocalPoint( anRoot ) );
    oAt.nU = oRoot.nU;
    oAt.nV = oRoot.nV;
    oAt.bHasUV = oRoot.bHasUV;
    oAt.pFootprint = NULL;
}

const char *const *CFur::ShapeFields( void )
{
    static const char *const astrFields[] = { "mesh", "count", "detail", "density", "length", "lengthVariation", "width", "flat", "points",
                                              "comb", "lay", "droop", "stray", "clump", "clumps", "clumpShape", "curl", "curls",
                                              "frizz", "guides", "coords", "seed", "motion", NULL };

    return astrFields;
}

void CFur::ShapeToJson( IASLib::CObjectNode &oNode )
{
    if ( m_pSkin )
    {
        IASLib::CObjectNode *pMesh = oNode.putObject( "mesh" );

        pMesh->put( "type", "mesh" );
        m_pSkin->ToJson( *pMesh );
    }
    oNode.put( "count", m_nCount );
    if ( m_bAutoDetail )
        oNode.put( "detail", "auto" );
    else if ( m_nDetail != 1.0 )
        RayJson::PutNumber( oNode, "detail", m_nDetail );
    m_nDensity.Write( oNode, "density" );
    if ( m_bLengthGiven || m_aoGuides.empty() )
        m_nLength.Write( oNode, "length" );
    RayJson::PutNumber( oNode, "lengthVariation", m_nLengthVariation );
    WriteWidth( oNode, m_nRootWidth, m_nTipWidth );
    if ( m_bFlat )
        RayJson::PutBool( oNode, "flat", m_bFlat );
    oNode.put( "points", m_nPoints );
    if ( m_aoGuides.empty() )
    {
        RayJson::PutVector( oNode, "comb", m_oComb );
        m_nLay.Write( oNode, "lay" );
    }
    RayJson::PutNumber( oNode, "droop", m_nDroop );
    RayJson::PutNumber( oNode, "stray", m_nStray );
    m_nClump.Write( oNode, "clump" );
    if ( m_nClumps > 0 )
        oNode.put( "clumps", m_nClumps );
    RayJson::PutNumber( oNode, "clumpShape", m_nClumpShape );
    RayJson::PutNumber( oNode, "curl", m_nCurl );
    RayJson::PutNumber( oNode, "curls", m_nCurls );
    RayJson::PutNumber( oNode, "frizz", m_nFrizz );
    if ( ! m_aoGuides.empty() )
    {
        IASLib::CArrayNode *pGuides = oNode.putArray( "guides" );

        for ( size_t nGuide = 0; nGuide < m_aoGuides.size(); nGuide++ )
        {
            const std::vector<double> &anGiven = m_aoGuides[ nGuide ].anGiven;
            IASLib::CArrayNode        *pGuide = pGuides->addArray();

            for ( size_t n = 0; n + 2 < anGiven.size(); n += 3 )
                RayJson::AddVector( *pGuide, CVector( anGiven[ n ], anGiven[ n + 1 ], anGiven[ n + 2 ] ) );
        }
    }
    if ( m_bSkinCoords )
        oNode.put( "coords", "skin" );
    oNode.put( "seed", m_nSeed );
    MotionToJson( oNode );
}

BOOL CFur::ReadGuides( const IASLib::CJsonNode &oNode )
{
    RayJson::CWhere oWhere( "guides" );

    if ( ! oNode.isArray() )
        return RayJson::Fail( "must be an array of guide hairs" );
    m_aoGuides.resize( (size_t)oNode.size() );
    for ( int nGuide = 0; nGuide < oNode.size(); nGuide++ )
    {
        RayJson::CWhere          oElement( "", nGuide );
        const IASLib::CJsonNode *pPoints = oNode.get( nGuide );
        SGuide                  &oGuide = m_aoGuides[ (size_t)nGuide ];
        BOOL                     bLong = FALSE;

        if ( ! pPoints->isArray() || pPoints->size() < 2 )
            return RayJson::Fail( "must be a list of at least two points" );
        for ( int n = 0; n < pPoints->size(); n++ )
        {
            RayJson::CWhere oPoint( "", n );
            CVector         oAt;

            if ( ! RayJson::ToVector( *pPoints->get( n ), oAt ) )
                return FALSE;
            oGuide.anGiven.push_back( oAt.GetX() );
            oGuide.anGiven.push_back( oAt.GetY() );
            oGuide.anGiven.push_back( oAt.GetZ() );
            for ( size_t c = 0; c < 3; c++ )
            {
                if ( oGuide.anGiven[ ( (size_t)n * 3 ) + c ] != oGuide.anGiven[ c ] )
                    bLong = TRUE;
            }
        }
        if ( ! bLong )
            return RayJson::Fail( "a guide hair needs some length" );
    }
    return TRUE;
}

BOOL CFur::ShapeFromJson( const IASLib::CJsonNode &oNode )
{
    const IASLib::CJsonNode *pMesh = RayJson::Field( oNode, "mesh", TRUE );
    const IASLib::CJsonNode *pWidth = oNode.get( "width" );
    const IASLib::CJsonNode *pGuides = oNode.get( "guides" );
    std::string              strCoords( "strand" );

    if ( pMesh == NULL )
        return FALSE;
    if ( CSharing::From() == NULL )
    {
        RayJson::CWhere oWhere( "mesh" );
        std::string     strType;

        if ( ! RayJson::GetString( *pMesh, "type", strType, TRUE ) )
            return FALSE;
        if ( strType != "mesh" )
            return RayJson::Fail( "fur grows on an object of type \"mesh\", not \"" + strType + "\"" );
        m_pSkin.reset( dynamic_cast<CMesh *>( CObjects::ReadJson( *pMesh, FALSE ) ) );
        if ( ! m_pSkin )
            return FALSE;
        if ( m_pSkin->HasSize() )
            return RayJson::Fail( "fur needs a mesh that is cut the same however it is seen: give its subdivision \"levels\", not a \"size\"" );
        m_pCarry.reset();
        m_aoPosedAt.clear();
        m_aaoBlurAt.clear();
        if ( m_pSkin->PosePlays() )
        {
            std::string strError;

                // The scene looks for this fur, not for a mesh in it.
            CMesh::CPlaying::Gone( m_pSkin.get() );
            if ( ! m_pSkin->KeepAtRest( strError ) )
                return RayJson::Fail( "the model " + strError );
            m_pCarry.reset( new CFurSkin( *m_pSkin->GetGeometry() ) );
        }
    }

    m_bLengthGiven = ( oNode.get( "length" ) != NULL ) ? TRUE : FALSE;
    m_aoGuides.clear();

    const IASLib::CJsonNode *pDetail = oNode.get( "detail" );

    m_bAutoDetail = ( pDetail && pDetail->isTextual() ) ? TRUE : FALSE;
    m_bFitted = FALSE;
    if ( m_bAutoDetail )
    {
        std::string strDetail;

        if ( ! RayJson::GetString( oNode, "detail", strDetail, FALSE ) )
            return FALSE;
        if ( strDetail != "auto" )
            return RayJson::Fail( "detail must be a number or \"auto\"" );
        m_nDetail = 1.0;
    }
    else if ( ! RayJson::GetNumber( oNode, "detail", m_nDetail, FALSE ) )
        return FALSE;
    if ( ! RayJson::GetInt( oNode, "count", m_nCount, 1, MOST_HAIRS, FALSE ) ||
         ! m_nDensity.Read( oNode, "density", FALSE ) ||
         ! m_nLength.Read( oNode, "length", FALSE ) || ! RayJson::GetNumber( oNode, "lengthVariation", m_nLengthVariation, FALSE ) ||
         ! RayJson::GetBool( oNode, "flat", m_bFlat, FALSE ) || ! RayJson::GetInt( oNode, "points", m_nPoints, 2, MOST_POINTS, FALSE ) ||
         ! RayJson::GetVector( oNode, "comb", m_oComb, FALSE ) || ! m_nLay.Read( oNode, "lay", FALSE ) ||
         ! RayJson::GetNumber( oNode, "droop", m_nDroop, FALSE ) || ! RayJson::GetNumber( oNode, "stray", m_nStray, FALSE ) ||
         ! m_nClump.Read( oNode, "clump", FALSE ) || ! RayJson::GetInt( oNode, "clumps", m_nClumps, 0, MOST_HAIRS, FALSE ) ||
         ! RayJson::GetNumber( oNode, "clumpShape", m_nClumpShape, FALSE ) || ! RayJson::GetNumber( oNode, "curl", m_nCurl, FALSE ) ||
         ! RayJson::GetNumber( oNode, "curls", m_nCurls, FALSE ) || ! RayJson::GetNumber( oNode, "frizz", m_nFrizz, FALSE ) ||
         ! RayJson::GetString( oNode, "coords", strCoords, FALSE ) || ! RayJson::GetInt( oNode, "seed", m_nSeed, 0, 2147483647, FALSE ) )
        return FALSE;
    if ( pWidth )
    {
        RayJson::CWhere oWhere( "width" );

        if ( ! ReadWidth( *pWidth, m_nRootWidth, m_nTipWidth ) )
            return FALSE;
    }
    if ( pGuides && ! ReadGuides( *pGuides ) )
        return FALSE;
    if ( ! m_aoGuides.empty() && ( oNode.get( "comb" ) || oNode.get( "lay" ) ) )
        return RayJson::Fail( "fur takes guides, or comb and lay, not both" );
    if ( strCoords != "strand" && strCoords != "skin" )
        return RayJson::Fail( "coords must be \"strand\" or \"skin\"" );
    m_bSkinCoords = ( strCoords == "skin" ) ? TRUE : FALSE;
    if ( ( ! m_nDensity.IsMapped() && ! ( m_nDensity.Get() >= 0.0 && m_nDensity.Get() <= 1.0 ) ) ||
         ( ! m_nLay.IsMapped() && ! ( m_nLay.Get() >= 0.0 && m_nLay.Get() <= 1.0 ) ) ||
         ( ! m_nClump.IsMapped() && ! ( m_nClump.Get() >= 0.0 && m_nClump.Get() <= 1.0 ) ) )
        return RayJson::Fail( "density, lay and clump must be from 0 to 1" );
    if ( ! m_nLength.IsMapped() && ! ( m_nLength.Get() > 0.0 && std::isfinite( (double)m_nLength.Get() ) ) )
        return RayJson::Fail( "length must be more than 0" );
    if ( ! ( m_nDetail > 0.0 && m_nDetail <= 1.0 ) )
        return RayJson::Fail( "detail must be more than 0, and at most 1" );
    if ( ! ( m_nLengthVariation >= 0.0 && m_nLengthVariation <= 1.0 ) )
        return RayJson::Fail( "lengthVariation must be from 0 to 1" );
    if ( ! ( m_nDroop >= 0.0 ) || ! ( m_nStray >= 0.0 ) || ! ( m_nCurl >= 0.0 ) || ! ( m_nFrizz >= 0.0 ) )
        return RayJson::Fail( "droop, stray, curl and frizz must be 0 or more" );
    if ( ! ( m_nClumpShape > 0.0 ) )
        return RayJson::Fail( "clumpShape must be more than 0" );
    m_nBasis = BASIS_CATMULL_ROM;
    if ( ! MotionFromJson( oNode ) )
        return FALSE;
    Register();
    return TRUE;
}

void CFur::ToJson( IASLib::CObjectNode &oNode )
{
    CLocalShape::ToJson( oNode );
}

BOOL CFur::FromJson( const IASLib::CJsonNode &oNode )
{
    return CLocalShape::FromJson( oNode );
}
