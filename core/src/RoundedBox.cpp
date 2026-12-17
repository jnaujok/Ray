/*************************************************************************
*   CRoundedBox                                                          *
*                                                                        *
*   A box with rounded edges and corners. See RoundedBox.h.              *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

    #include "Globals.h"

#include "RoundedBox.h"
#include "SceneJson.h"
#include "SharedLocalShapes.h"

#include <math.h>


DYNAMIC_IMPLEMENTS( CRoundedBox, "roundedBox" );

CRoundedBox::CRoundedBox( void ) :
    m_oSize( 1.0, 1.0, 1.0 ),
    m_nRadius( 0.1 )
{
    Prepare();
}

CRoundedBox::~CRoundedBox( void )
{
}

BOOL CRoundedBox::Set( const CVector &oCenter, const CVector &oSize, FLT nRadius, const CVector &oRotationDegrees )
{
    m_oCenter = oCenter;
    m_oSize = oSize;
    m_nRadius = nRadius;
    m_oRotation = oRotationDegrees;
    return Prepare();
}

BOOL CRoundedBox::PrepareShape( void )
{
    if ( ! ( m_oSize.GetX() > 0.0 && m_oSize.GetY() > 0.0 && m_oSize.GetZ() > 0.0 ) )
        return RayJson::Fail( "every size must be more than 0" );
    m_anHalf[ 0 ] = m_oSize.GetX() / 2.0;
    m_anHalf[ 1 ] = m_oSize.GetY() / 2.0;
    m_anHalf[ 2 ] = m_oSize.GetZ() / 2.0;

    FLT nSmallest = m_anHalf[ 0 ];

    for ( int nAxis = 1; nAxis < 3; nAxis++ )
        nSmallest = ( m_anHalf[ nAxis ] < nSmallest ) ? m_anHalf[ nAxis ] : nSmallest;
    if ( ! ( m_nRadius > 0.0 && m_nRadius <= nSmallest ) )
        return RayJson::Fail( "the radius must be more than 0 and at most half the smallest size" );
    for ( int nAxis = 0; nAxis < 3; nAxis++ )
        m_anInner[ nAxis ] = m_anHalf[ nAxis ] - m_nRadius;
    return TRUE;
}

    // Its hit, normal and coordinates are the shared code's, which the GPU
    // runs too (2026-alpha-0.38.4.14).
BOOL CRoundedBox::LocalHit( const FLT anOrigin[ 3 ], const FLT anDirection[ 3 ], FLT nLow, FLT nHigh, FLT &nT )
{
    return RayShared::RoundedBoxHit<FLT>( m_anInner, m_nRadius, anOrigin, anDirection, nLow, nHigh, nT ) ? TRUE : FALSE;
}

void CRoundedBox::LocalNormal( const FLT anPoint[ 3 ], FLT anNormal[ 3 ] )
{
    RayShared::RoundedBoxNormal<FLT>( m_anInner, m_nRadius, m_anHalf, anPoint, anNormal );
}

void CRoundedBox::LocalCoords( const FLT anPoint[ 3 ], FLT &nU, FLT &nV )
{
    RayShared::RoundedBoxCoords<FLT>( m_anInner, m_nRadius, m_anHalf, anPoint, nU, nV );
}

void CRoundedBox::LocalBounds( FLT anLow[ 3 ], FLT anHigh[ 3 ] )
{
    for ( int nAxis = 0; nAxis < 3; nAxis++ )
    {
        anLow[ nAxis ] = -m_anHalf[ nAxis ];
        anHigh[ nAxis ] = m_anHalf[ nAxis ];
    }
}

void CRoundedBox::LocalTriangles( int nSegments, std::vector<FLT> &anPositions, std::vector<FLT> &anNormals )
{
        // A sphere of the radius, each point pushed out to its own corner of
        // the inner box (the angles start half a step off the axes, so
        // every point has a corner), which stretches the faces flat.
    int              nRings = ( nSegments / 2 > 6 ) ? nSegments / 2 : 6;
    int              nRow = nSegments + 1;
    std::vector<FLT> anGrid, anGridNormals;

    for ( int nRing = 0; nRing <= nRings; nRing++ )
    {
        FLT nV = ( ( nRing == 0 ) ? 0.0 : ( nRing == nRings ) ? PI : PI * ( nRing - 0.5 ) / ( nRings - 1 ) ) - ( PI / 2.0 );

        for ( int nSegment = 0; nSegment <= nSegments; nSegment++ )
        {
            FLT nU = 2.0 * PI * ( nSegment + 0.5 ) / nSegments;
            FLT anNormal[ 3 ] = { COS( nV ) * COS( nU ), SIN( nV ), COS( nV ) * SIN( nU ) };

            for ( int i = 0; i < 3; i++ )
            {
                FLT nCorner = ( anNormal[ i ] >= 0.0 ) ? m_anInner[ i ] : -m_anInner[ i ];

                anGrid.push_back( nCorner + ( m_nRadius * anNormal[ i ] ) );
                anGridNormals.push_back( anNormal[ i ] );
            }
        }
    }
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

const char *const *CRoundedBox::ShapeFields( void )
{
    static const char *const astrFields[] = { "size", "radius", NULL };

    return astrFields;
}

void CRoundedBox::ShapeToJson( IASLib::CObjectNode &oNode )
{
    if ( m_oSize.GetX() == m_oSize.GetY() && m_oSize.GetY() == m_oSize.GetZ() )
        RayJson::PutNumber( oNode, "size", m_oSize.GetX() );
    else
        RayJson::PutVector( oNode, "size", m_oSize );
    RayJson::PutNumber( oNode, "radius", m_nRadius );
}

BOOL CRoundedBox::ShapeFromJson( const IASLib::CJsonNode &oNode )
{
    const IASLib::CJsonNode *pSize = RayJson::Field( oNode, "size", TRUE );

    if ( pSize == NULL )
        return FALSE;
    if ( pSize->isNumber() )
    {
        FLT nSize = 0.0;

        if ( ! RayJson::GetNumber( oNode, "size", nSize, TRUE ) )
            return FALSE;
        m_oSize.Set( nSize, nSize, nSize );
    }
    else if ( ! RayJson::GetVector( oNode, "size", m_oSize, TRUE ) )
        return FALSE;
    return RayJson::GetNumber( oNode, "radius", m_nRadius, TRUE );
}

void CRoundedBox::ToJson( IASLib::CObjectNode &oNode )
{
    CLocalShape::ToJson( oNode );
}

BOOL CRoundedBox::FromJson( const IASLib::CJsonNode &oNode )
{
    return CLocalShape::FromJson( oNode );
}
