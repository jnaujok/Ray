/*************************************************************************
*   CTorus                                                               *
*                                                                        *
*   A ring. See Torus.h.                                                 *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

    #include "Globals.h"

#include "Torus.h"
#include "SceneJson.h"
#include "SharedLocalShapes.h"

#include <math.h>


DYNAMIC_IMPLEMENTS( CTorus, "torus" );

CTorus::CTorus( void ) :
    m_nMajor( 1.0 ),
    m_nMinor( 0.25 )
{
    Prepare();
}

CTorus::~CTorus( void )
{
}

BOOL CTorus::Set( const CVector &oCenter, FLT nMajor, FLT nMinor, const CVector &oRotationDegrees )
{
    m_oCenter = oCenter;
    m_nMajor = nMajor;
    m_nMinor = nMinor;
    m_oRotation = oRotationDegrees;
    return Prepare();
}

BOOL CTorus::PrepareShape( void )
{
    if ( ! ( m_nMinor > 0.0 ) )
        return RayJson::Fail( "minorRadius must be more than 0" );
    if ( ! ( m_nMajor > 0.0 ) )
        return RayJson::Fail( "majorRadius must be more than 0" );
    return TRUE;
}

    // The hit, normal and coordinates are the shared code's
    // (SharedLocalShapes.h), which the GPU runs too; the CPU finds the
    // quartic's roots with its faster search (the same roots).
namespace
{
    struct SRoots
    {
        int operator()( const double *anCoeffs, int nDegree, double nLow, double nHigh, double *anRoots ) const
        {
            return CLocalShape::PolynomialRoots( anCoeffs, nDegree, nLow, nHigh, anRoots );
        }
    };
}

BOOL CTorus::LocalHit( const FLT anOrigin[ 3 ], const FLT anDirection[ 3 ], FLT nLow, FLT nHigh, FLT &nT )
{
    SRoots oRoots;
    double nAt;

    if ( ! RayShared::TorusHit( oRoots, (double)m_nMajor, (double)m_nMinor, anOrigin, anDirection, nLow, nHigh, nAt ) )
        return FALSE;
    nT = (FLT)nAt;
    return TRUE;
}

void CTorus::LocalNormal( const FLT anPoint[ 3 ], FLT anNormal[ 3 ] )
{
    FLT anShape[ 2 ] = { m_nMajor, m_nMinor };

    RayShared::LocalNormal<FLT>( RayShared::LOCAL_TORUS, anShape, anPoint, anNormal );
}

void CTorus::LocalCoords( const FLT anPoint[ 3 ], FLT &nU, FLT &nV )
{
    FLT anShape[ 2 ] = { m_nMajor, m_nMinor };

    RayShared::LocalCoords<FLT>( RayShared::LOCAL_TORUS, anShape, anPoint, nU, nV );
}

void CTorus::LocalBounds( FLT anLow[ 3 ], FLT anHigh[ 3 ] )
{
    FLT nOuter = m_nMajor + m_nMinor;

    anLow[ 0 ] = -nOuter;
    anLow[ 1 ] = -m_nMinor;
    anLow[ 2 ] = -nOuter;
    anHigh[ 0 ] = nOuter;
    anHigh[ 1 ] = m_nMinor;
    anHigh[ 2 ] = nOuter;
}

void CTorus::LocalTriangles( int nSegments, std::vector<FLT> &anPositions, std::vector<FLT> &anNormals )
{
    std::vector<FLT> anProfile;
    int              nAround = ( nSegments / 2 > 8 ) ? nSegments / 2 : 8;

    for ( int n = 0; n <= nAround; n++ )
    {
        FLT nAngle = 2.0 * PI * n / nAround;

        anProfile.push_back( m_nMajor + ( m_nMinor * COS( nAngle ) ) );
        anProfile.push_back( m_nMinor * SIN( nAngle ) );
        anProfile.push_back( COS( nAngle ) );
        anProfile.push_back( SIN( nAngle ) );
    }
    LocalMesh::Revolve( anPositions, anNormals, anProfile, nSegments );
}

const char *const *CTorus::ShapeFields( void )
{
    static const char *const astrFields[] = { "majorRadius", "minorRadius", NULL };

    return astrFields;
}

void CTorus::ShapeToJson( IASLib::CObjectNode &oNode )
{
    RayJson::PutNumber( oNode, "majorRadius", m_nMajor );
    RayJson::PutNumber( oNode, "minorRadius", m_nMinor );
}

BOOL CTorus::ShapeFromJson( const IASLib::CJsonNode &oNode )
{
    return RayJson::GetNumber( oNode, "majorRadius", m_nMajor, TRUE ) &&
           RayJson::GetNumber( oNode, "minorRadius", m_nMinor, TRUE );
}

void CTorus::ToJson( IASLib::CObjectNode &oNode )
{
    CLocalShape::ToJson( oNode );
}

BOOL CTorus::FromJson( const IASLib::CJsonNode &oNode )
{
    return CLocalShape::FromJson( oNode );
}
