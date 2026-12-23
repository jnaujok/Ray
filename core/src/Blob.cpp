/*************************************************************************
*   CBlob                                                                *
*                                                                        *
*   Metaballs. See Blob.h.                                               *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

    #include "Globals.h"

#include "Blob.h"
#include "SceneJson.h"
#include "Scratch.h"

#include <algorithm>
#include <math.h>


DYNAMIC_IMPLEMENTS( CBlob, "blob" );

CBlob::CBlob( void ) :
    m_nThreshold( 0.5 )
{
    SBall oBall = { { 0.0, 0.0, 0.0 }, 1.0, 1.0 };

    m_aoBalls.push_back( oBall );
    Prepare();
}

CBlob::~CBlob( void )
{
}

BOOL CBlob::Set( const CVector &oCenter, const std::vector<SBall> &aoBalls, FLT nThreshold )
{
    m_oCenter = oCenter;
    m_aoBalls = aoBalls;
    m_nThreshold = nThreshold;
    return Prepare();
}

BOOL CBlob::PrepareField( void )
{
    BOOL bPositive = FALSE;

    if ( ! ( m_nThreshold > 0.0 ) )
        return RayJson::Fail( "threshold must be more than 0" );
    if ( m_aoBalls.empty() )
        return RayJson::Fail( "balls must have at least one ball" );
    for ( size_t n = 0; n < m_aoBalls.size(); n++ )
    {
        const SBall &oBall = m_aoBalls[ n ];

        if ( ! ( oBall.nRadius > 0.0 ) )
        {
            RayJson::CWhere oWhere( "balls", (int)n );

            return RayJson::Fail( "radius must be more than 0" );
        }
        if ( oBall.nStrength > 0.0 )
        {
            for ( int i = 0; i < 3; i++ )
            {
                double nLow = oBall.anCenter[ i ] - oBall.nRadius, nHigh = oBall.anCenter[ i ] + oBall.nRadius;

                m_anLow[ i ] = ( ! bPositive || nLow < m_anLow[ i ] ) ? nLow : m_anLow[ i ];
                m_anHigh[ i ] = ( ! bPositive || nHigh > m_anHigh[ i ] ) ? nHigh : m_anHigh[ i ];
            }
            bPositive = TRUE;
        }
    }
    if ( ! bPositive )
        return RayJson::Fail( "balls must have at least one ball of positive strength" );
    return TRUE;
}

double CBlob::Sum( const double anPoint[ 3 ] ) const
{
    double nSum = 0.0;

    for ( size_t n = 0; n < m_aoBalls.size(); n++ )
    {
        const SBall &oBall = m_aoBalls[ n ];
        double       dx = anPoint[ 0 ] - oBall.anCenter[ 0 ];
        double       dy = anPoint[ 1 ] - oBall.anCenter[ 1 ];
        double       dz = anPoint[ 2 ] - oBall.anCenter[ 2 ];
        double       q = ( ( dx * dx ) + ( dy * dy ) + ( dz * dz ) ) / ( oBall.nRadius * oBall.nRadius );

        if ( q < 1.0 )
        {
            double u = 1.0 - q;

            nSum += oBall.nStrength * u * u * u;
        }
    }
    return nSum;
}

double CBlob::Field( const double anPoint[ 3 ] ) const
{
    return m_nThreshold - Sum( anPoint );
}

void CBlob::FieldBounds( double anLow[ 3 ], double anHigh[ 3 ] ) const
{
    for ( int i = 0; i < 3; i++ )
    {
        anLow[ i ] = m_anLow[ i ];
        anHigh[ i ] = m_anHigh[ i ];
    }
}

namespace
{
        // The CPU's side of the shared hit test: std::sort, and CLocalShape's
        // root search.
    struct SBackend
    {
        void Sort( RayShared::SBlobEvent *pEvents, int nEvents ) const
        {
            std::sort( pEvents, pEvents + nEvents, RayShared::BlobEarlier );
        }

        int Roots( const double *anCoeffs, int nDegree, double nLow, double nHigh, double *anRoots ) const
        {
            return CLocalShape::PolynomialRoots( anCoeffs, nDegree, nLow, nHigh, anRoots );
        }
    };
}

    // The blob as the shared code reads it.
RayShared::SBlob CBlob::View( void ) const
{
    RayShared::SBlob oBlob;

    oBlob.pBalls = m_aoBalls.empty() ? NULL : &m_aoBalls[ 0 ];
    oBlob.nBalls = (int)m_aoBalls.size();
    oBlob.nThreshold = m_nThreshold;
    for ( int i = 0; i < 3; i++ )
    {
        oBlob.anLow[ i ] = m_anLow[ i ];
        oBlob.anHigh[ i ] = m_anHigh[ i ];
    }
    return oBlob;
}

    // Its hit and normal are the shared code's, which the GPU runs too
    // (2026-alpha-0.38.4.16).
BOOL CBlob::FieldHit( const double anOrigin[ 3 ], const double anDirection[ 3 ], double nLow, double nHigh, double &nT ) const
{
    size_t                              nBalls = m_aoBalls.size();
    TScratch<RayShared::SBlobEvent>     oEvents;
    TScratch<double>                    oB, oC;
    TScratch<int>                       oActive;
    std::vector<RayShared::SBlobEvent> &aoEvents = *oEvents;
    std::vector<double>                &anB = *oB, &anC = *oC;
    std::vector<int>                   &anActive = *oActive;

    aoEvents.resize( 2 * nBalls );
    anB.resize( nBalls );
    anC.resize( nBalls );
    anActive.resize( nBalls + 1 );

    RayShared::SBlobScratch             oScratch = { aoEvents.empty() ? NULL : &aoEvents[ 0 ], anB.empty() ? NULL : &anB[ 0 ],
                                                     anC.empty() ? NULL : &anC[ 0 ], &anActive[ 0 ] };
    SBackend                            oBackend;

    return RayShared::BlobHit( oBackend, View(), oScratch, anOrigin, anDirection, nLow, nHigh, nT ) ? TRUE : FALSE;
}

void CBlob::FieldNormal( const double anPoint[ 3 ], double anNormal[ 3 ] ) const
{
    RayShared::BlobNormal( View(), anPoint, anNormal );
}

const char *const *CBlob::ShapeFields( void )
{
    static const char *const astrFields[] = { "balls", "threshold", "scale", NULL };

    return astrFields;
}

void CBlob::FieldToJson( IASLib::CObjectNode &oNode )
{
    IASLib::CArrayNode *pBalls = oNode.putArray( "balls" );

    for ( size_t n = 0; n < m_aoBalls.size(); n++ )
    {
        const SBall         &oBall = m_aoBalls[ n ];
        IASLib::CObjectNode *pBall = pBalls->addObject();

        RayJson::PutVector( *pBall, "center", CVector( oBall.anCenter[ 0 ], oBall.anCenter[ 1 ], oBall.anCenter[ 2 ] ) );
        RayJson::PutNumber( *pBall, "radius", oBall.nRadius );
        if ( oBall.nStrength != 1.0 )
            RayJson::PutNumber( *pBall, "strength", oBall.nStrength );
    }
    if ( m_nThreshold != 0.5 )
        RayJson::PutNumber( oNode, "threshold", m_nThreshold );
}

BOOL CBlob::FieldFromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrBall[] = { "center", "radius", "strength", NULL };
    const IASLib::CJsonNode *pBalls = RayJson::Field( oNode, "balls", TRUE );

    m_nThreshold = 0.5;
    m_aoBalls.clear();
    if ( pBalls == NULL )
        return FALSE;
    if ( ! pBalls->isArray() )
    {
        RayJson::CWhere oWhere( "balls" );

        return RayJson::Fail( "balls must be an array of balls" );
    }
    for ( int n = 0; n < pBalls->size(); n++ )
    {
        const IASLib::CJsonNode *pBall = pBalls->get( n );
        RayJson::CWhere          oWhere( "balls", n );
        CVector                  oCenter;
        FLT                      nRadius = 0.0, nStrength = 1.0;

        if ( ! pBall->isObject() )
            return RayJson::Fail( "a ball must be an object with center and radius" );
        if ( ! RayJson::OnlyFields( *pBall, astrBall ) || ! RayJson::GetVector( *pBall, "center", oCenter, TRUE ) ||
             ! RayJson::GetNumber( *pBall, "radius", nRadius, TRUE ) || ! RayJson::GetNumber( *pBall, "strength", nStrength, FALSE ) )
            return FALSE;

        SBall oNew = { { oCenter.GetX(), oCenter.GetY(), oCenter.GetZ() }, nRadius, nStrength };

        m_aoBalls.push_back( oNew );
    }
    return RayJson::GetNumber( oNode, "threshold", m_nThreshold, FALSE );
}

void CBlob::ToJson( IASLib::CObjectNode &oNode )
{
    CLocalShape::ToJson( oNode );
}

BOOL CBlob::FromJson( const IASLib::CJsonNode &oNode )
{
    return CLocalShape::FromJson( oNode );
}
