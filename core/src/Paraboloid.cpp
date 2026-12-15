/*************************************************************************
*   CParaboloid                                                          *
*                                                                        *
*   A bowl. See Paraboloid.h.                                            *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

    #include "Globals.h"
#include "SharedLocalShapes.h"

#include "Paraboloid.h"
#include "SceneJson.h"

#include <math.h>


DYNAMIC_IMPLEMENTS( CParaboloid, "paraboloid" );

CParaboloid::CParaboloid( void ) :
    m_nRadius( 1.0 ),
    m_nHeight( 1.0 ),
    m_bCapped( FALSE ),
    m_nK( 1.0 )
{
    Prepare();
}

CParaboloid::~CParaboloid( void )
{
}

BOOL CParaboloid::PrepareShape( void )
{
    if ( ! ( m_nRadius > 0.0 ) )
        return RayJson::Fail( "the radius must be more than 0" );
    if ( ! ( m_nHeight > 0.0 ) )
        return RayJson::Fail( "the height must be more than 0" );
    m_nK = ( m_nRadius * m_nRadius ) / m_nHeight;
    return TRUE;
}

BOOL CParaboloid::OnCap( const FLT anPoint[ 3 ] ) const
{
    return ( m_bCapped && ABS( anPoint[ 1 ] - m_nHeight ) <= 1e-7 * ( m_nHeight + m_nRadius ) ) ? TRUE : FALSE;
}

BOOL CParaboloid::LocalHit( const FLT anOrigin[ 3 ], const FLT anDirection[ 3 ], FLT nLow, FLT nHigh, FLT &nT )
{
        // The shared code's (SharedLocalShapes.h), as the GPU finds it.
    const FLT anShape[ 8 ] = { m_nRadius, m_nHeight, m_bCapped ? 1.0 : 0.0, m_nK, 0.0, 0.0, 0.0, 0.0 };

    return RayShared::LocalHit<FLT>( RayShared::LOCAL_PARABOLOID, anShape, anOrigin, anDirection, nLow, nHigh, nT ) ? TRUE : FALSE;
}

void CParaboloid::LocalNormal( const FLT anPoint[ 3 ], FLT anNormal[ 3 ] )
{
    const FLT anShape[ 8 ] = { m_nRadius, m_nHeight, m_bCapped ? 1.0 : 0.0, m_nK, 0.0, 0.0, 0.0, 0.0 };

    RayShared::LocalNormal<FLT>( RayShared::LOCAL_PARABOLOID, anShape, anPoint, anNormal );
}

void CParaboloid::LocalCoords( const FLT anPoint[ 3 ], FLT &nU, FLT &nV )
{
    const FLT anShape[ 8 ] = { m_nRadius, m_nHeight, m_bCapped ? 1.0 : 0.0, m_nK, 0.0, 0.0, 0.0, 0.0 };

    RayShared::LocalCoords<FLT>( RayShared::LOCAL_PARABOLOID, anShape, anPoint, nU, nV );
}

void CParaboloid::LocalBounds( FLT anLow[ 3 ], FLT anHigh[ 3 ] )
{
    anLow[ 0 ] = -m_nRadius;
    anLow[ 1 ] = 0.0;
    anLow[ 2 ] = -m_nRadius;
    anHigh[ 0 ] = m_nRadius;
    anHigh[ 1 ] = m_nHeight;
    anHigh[ 2 ] = m_nRadius;
}

void CParaboloid::LocalTriangles( int nSegments, std::vector<FLT> &anPositions, std::vector<FLT> &anNormals )
{
    std::vector<FLT> anProfile;
    int              nSteps = ( nSegments / 2 > 6 ) ? nSegments / 2 : 6;

    for ( int n = 0; n <= nSteps; n++ )
    {
        FLT nR = m_nRadius * n / nSteps;
        FLT nY = ( nR * nR ) / m_nK;
        FLT nLength = SQRT( ( 4.0 * nR * nR ) + ( m_nK * m_nK ) );

        anProfile.push_back( nR );
        anProfile.push_back( nY );
        anProfile.push_back( 2.0 * nR / nLength );
        anProfile.push_back( -m_nK / nLength );
    }
    LocalMesh::Revolve( anPositions, anNormals, anProfile, nSegments );
    if ( m_bCapped )
        LocalMesh::Ring( anPositions, anNormals, m_nHeight, 0.0, m_nRadius, TRUE, nSegments );
}

const char *const *CParaboloid::ShapeFields( void )
{
    static const char *const astrFields[] = { "radius", "height", "capped", NULL };

    return astrFields;
}

void CParaboloid::ShapeToJson( IASLib::CObjectNode &oNode )
{
    RayJson::PutNumber( oNode, "radius", m_nRadius );
    RayJson::PutNumber( oNode, "height", m_nHeight );
    RayJson::PutBool( oNode, "capped", m_bCapped );
}

BOOL CParaboloid::ShapeFromJson( const IASLib::CJsonNode &oNode )
{
    m_bCapped = FALSE;
    return RayJson::GetNumber( oNode, "radius", m_nRadius, TRUE ) &&
           RayJson::GetNumber( oNode, "height", m_nHeight, TRUE ) &&
           RayJson::GetBool( oNode, "capped", m_bCapped, FALSE );
}

void CParaboloid::ToJson( IASLib::CObjectNode &oNode )
{
    CLocalShape::ToJson( oNode );
}

BOOL CParaboloid::FromJson( const IASLib::CJsonNode &oNode )
{
    return CLocalShape::FromJson( oNode );
}
