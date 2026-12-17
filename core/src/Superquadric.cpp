/*************************************************************************
*   CSuperquadric                                                        *
*                                                                        *
*   A superellipsoid. See Superquadric.h.                                *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

    #include "Globals.h"

#include "Superquadric.h"
#include "SceneJson.h"
#include "SharedLocalShapes.h"

#include <math.h>


DYNAMIC_IMPLEMENTS( CSuperquadric, "superquadric" );

CSuperquadric::CSuperquadric( void ) :
    m_oRadius( 1.0, 1.0, 1.0 ),
    m_nE1( 1.0 ),
    m_nE2( 1.0 )
{
    Prepare();
}

CSuperquadric::~CSuperquadric( void )
{
}

BOOL CSuperquadric::Set( const CVector &oCenter, const CVector &oRadius, FLT nE1, FLT nE2, const CVector &oRotationDegrees )
{
    m_oCenter = oCenter;
    m_oRadius = oRadius;
    m_nE1 = nE1;
    m_nE2 = nE2;
    m_oRotation = oRotationDegrees;
    return Prepare();
}

BOOL CSuperquadric::PrepareShape( void )
{
    m_anRadius[ 0 ] = m_oRadius.GetX();
    m_anRadius[ 1 ] = m_oRadius.GetY();
    m_anRadius[ 2 ] = m_oRadius.GetZ();
    if ( ! ( m_anRadius[ 0 ] > 0.0 && m_anRadius[ 1 ] > 0.0 && m_anRadius[ 2 ] > 0.0 ) )
        return RayJson::Fail( "every radius must be more than 0" );
    if ( ! ( m_nE1 >= 0.05 && m_nE1 <= 10.0 && m_nE2 >= 0.05 && m_nE2 <= 10.0 ) )
        return RayJson::Fail( "e1 and e2 must be from 0.05 to 10" );
    return TRUE;
}

    // Its hit, normal and coordinates are the shared code's, which the GPU
    // runs too (2026-alpha-0.38.4.14).
BOOL CSuperquadric::LocalHit( const FLT anOrigin[ 3 ], const FLT anDirection[ 3 ], FLT nLow, FLT nHigh, FLT &nT )
{
    return RayShared::SuperquadricHit<FLT>( m_anRadius, m_nE1, m_nE2, anOrigin, anDirection, nLow, nHigh, nT ) ? TRUE : FALSE;
}

void CSuperquadric::LocalNormal( const FLT anPoint[ 3 ], FLT anNormal[ 3 ] )
{
    RayShared::SuperquadricNormal<FLT>( m_anRadius, m_nE1, m_nE2, anPoint, anNormal );
}

void CSuperquadric::LocalCoords( const FLT anPoint[ 3 ], FLT &nU, FLT &nV )
{
    RayShared::SuperquadricCoords<FLT>( m_anRadius, anPoint, nU, nV );
}

void CSuperquadric::LocalBounds( FLT anLow[ 3 ], FLT anHigh[ 3 ] )
{
    for ( int nAxis = 0; nAxis < 3; nAxis++ )
    {
        anLow[ nAxis ] = -m_anRadius[ nAxis ];
        anHigh[ nAxis ] = m_anRadius[ nAxis ];
    }
}

    // |base|^power with base's sign.
static FLT SignedPower( FLT nBase, FLT nPower )
{
    FLT nValue = (FLT)pow( (double)ABS( nBase ), (double)nPower );

    return ( nBase < 0.0 ) ? -nValue : nValue;
}

void CSuperquadric::LocalTriangles( int nSegments, std::vector<FLT> &anPositions, std::vector<FLT> &anNormals )
{
    int nRings = ( nSegments / 2 > 6 ) ? nSegments / 2 : 6;
    std::vector<FLT> anGrid, anGridNormals;

    for ( int nRing = 0; nRing <= nRings; nRing++ )
    {
        FLT nV = ( PI * nRing / nRings ) - ( PI / 2.0 );

        for ( int nSegment = 0; nSegment <= nSegments; nSegment++ )
        {
            FLT nU = ( 2.0 * PI * nSegment / nSegments ) - PI;
            FLT anPoint[ 3 ], anNormal[ 3 ];

            anPoint[ 0 ] = m_anRadius[ 0 ] * SignedPower( COS( nV ), m_nE1 ) * SignedPower( COS( nU ), m_nE2 );
            anPoint[ 1 ] = m_anRadius[ 1 ] * SignedPower( SIN( nV ), m_nE1 );
            anPoint[ 2 ] = m_anRadius[ 2 ] * SignedPower( COS( nV ), m_nE1 ) * SignedPower( SIN( nU ), m_nE2 );
            LocalNormal( anPoint, anNormal );

            FLT nLength = SQRT( ( anNormal[ 0 ] * anNormal[ 0 ] ) + ( anNormal[ 1 ] * anNormal[ 1 ] ) + ( anNormal[ 2 ] * anNormal[ 2 ] ) );

            for ( int i = 0; i < 3; i++ )
            {
                anGrid.push_back( anPoint[ i ] );
                anGridNormals.push_back( anNormal[ i ] / nLength );
            }
        }
    }

    int nRow = nSegments + 1;

    for ( int nRing = 0; nRing < nRings; nRing++ )
    {
        for ( int nSegment = 0; nSegment < nSegments; nSegment++ )
        {
            int a = ( ( nRing * nRow ) + nSegment ) * 3, b = a + 3;
            int d = ( ( ( nRing + 1 ) * nRow ) + nSegment ) * 3, c = d + 3;

            LocalMesh::Add( anPositions, anNormals, &anGrid[ a ], &anGrid[ d ], &anGrid[ c ],
                            &anGridNormals[ a ], &anGridNormals[ d ], &anGridNormals[ c ] );
            LocalMesh::Add( anPositions, anNormals, &anGrid[ a ], &anGrid[ c ], &anGrid[ b ],
                            &anGridNormals[ a ], &anGridNormals[ c ], &anGridNormals[ b ] );
        }
    }
}

const char *const *CSuperquadric::ShapeFields( void )
{
    static const char *const astrFields[] = { "radius", "e1", "e2", NULL };

    return astrFields;
}

void CSuperquadric::ShapeToJson( IASLib::CObjectNode &oNode )
{
    if ( m_oRadius.GetX() == m_oRadius.GetY() && m_oRadius.GetY() == m_oRadius.GetZ() )
        RayJson::PutNumber( oNode, "radius", m_oRadius.GetX() );
    else
        RayJson::PutVector( oNode, "radius", m_oRadius );
    RayJson::PutNumber( oNode, "e1", m_nE1 );
    RayJson::PutNumber( oNode, "e2", m_nE2 );
}

BOOL CSuperquadric::ShapeFromJson( const IASLib::CJsonNode &oNode )
{
    const IASLib::CJsonNode *pRadius = RayJson::Field( oNode, "radius", TRUE );

    m_nE1 = m_nE2 = 1.0;
    if ( pRadius == NULL )
        return FALSE;
    if ( pRadius->isNumber() )
    {
        FLT nRadius = 0.0;

        if ( ! RayJson::GetNumber( oNode, "radius", nRadius, TRUE ) )
            return FALSE;
        m_oRadius.Set( nRadius, nRadius, nRadius );
    }
    else if ( ! RayJson::GetVector( oNode, "radius", m_oRadius, TRUE ) )
        return FALSE;
    return RayJson::GetNumber( oNode, "e1", m_nE1, FALSE ) &&
           RayJson::GetNumber( oNode, "e2", m_nE2, FALSE );
}

void CSuperquadric::ToJson( IASLib::CObjectNode &oNode )
{
    CLocalShape::ToJson( oNode );
}

BOOL CSuperquadric::FromJson( const IASLib::CJsonNode &oNode )
{
    return CLocalShape::FromJson( oNode );
}
