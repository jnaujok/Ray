/*************************************************************************
*   CNeon                                                                *
*                                                                        *
*   A glowing tube along a path. See Neon.h.                             *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

    #include "Globals.h"

#include "Neon.h"
#include "GlowMaterial.h"
#include "Filters.h"
#include "SceneJson.h"

DYNAMIC_IMPLEMENTS( CNeon, "neon" );

#define MAXIMUM_NEON_SAMPLES    256

CNeon::CNeon( void )
{
    CColor oColor( 1.0, 0.25, 0.1 );

    m_nRadius = 0.03;
    m_oColor = oColor;
    m_pGlow = new CGlowMaterial;
    m_pGlow->SetColor( oColor );
    m_pGlow->SetSamples( 8 );
    m_pGlow->SetEdge( 0.5 );
    m_oMaterials.Add( m_pGlow, 1.0 );
}

CNeon::~CNeon( void )
{
        // The base class deletes the materials it holds: the glow.
}

void CNeon::ToJson( IASLib::CObjectNode &oNode )
{
    IASLib::CArrayNode *pPath = oNode.putArray( "path" );

    for ( const CVector &oPoint : m_aoPath )
        RayJson::AddVector( *pPath, oPoint );
    if ( ! m_bSmooth )
        RayJson::PutBool( oNode, "smooth", m_bSmooth );
    if ( m_bClosedPath )
        RayJson::PutBool( oNode, "closed", m_bClosedPath );
    RayJson::PutNumber( oNode, "radius", m_nRadius );
    if ( m_nSegments != 24 )
        oNode.put( "segments", m_nSegments );
    if ( m_nSteps != 12 )
        oNode.put( "steps", m_nSteps );
    if ( ! m_bCapped )
        RayJson::PutBool( oNode, "capped", m_bCapped );
    RayJson::PutColor( oNode, "color", m_oColor );
    if ( m_pGlow->GetIntensity().Get() != 1.0 )
        RayJson::PutNumber( oNode, "intensity", m_pGlow->GetIntensity().Get() );
    oNode.put( "samples", m_pGlow->GetSamples() );
    RayJson::PutNumber( oNode, "edge", m_pGlow->GetEdge() );
    CFilters::WriteSpectrum( oNode, m_pGlow->GetSpectrum(), m_pGlow->GetKelvin() );
}

BOOL CNeon::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "path", "smooth", "closed", "radius", "segments", "steps", "capped", "color",
                                              "intensity", "samples", "edge", "spectrum", "kelvin", NULL };
    FLT     nIntensity = m_pGlow->GetIntensity().Get();
    int     nSamples = m_pGlow->GetSamples();
    FLT     nEdge = m_pGlow->GetEdge();

    if ( ! RayJson::OnlyFields( oNode, astrFields ) ||
         ! RayJson::GetBool( oNode, "smooth", m_bSmooth, FALSE ) ||
         ! RayJson::GetBool( oNode, "closed", m_bClosedPath, FALSE ) ||
         ! RayJson::GetNumber( oNode, "radius", m_nRadius, FALSE ) ||
         ! RayJson::GetInt( oNode, "segments", m_nSegments, 3, 256, FALSE ) ||
         ! RayJson::GetInt( oNode, "steps", m_nSteps, 1, 256, FALSE ) ||
         ! RayJson::GetBool( oNode, "capped", m_bCapped, FALSE ) ||
         ! RayJson::GetColor( oNode, "color", m_oColor, FALSE ) ||
         ! RayJson::GetNumber( oNode, "intensity", nIntensity, FALSE ) ||
         ! RayJson::GetInt( oNode, "samples", nSamples, 0, MAXIMUM_NEON_SAMPLES, FALSE ) ||
         ! RayJson::GetNumber( oNode, "edge", nEdge, FALSE ) )
        return FALSE;
    {
        int     nLight;
        FLT     nKelvin;
        CColor  oSpectrum;

        if ( ! CFilters::ReadSpectrum( oNode, nLight, nKelvin, oSpectrum ) )
            return FALSE;
        m_pGlow->SetSpectrum( nLight, nKelvin, oSpectrum );
    }
    if ( ! ( m_nRadius > 0.0 ) )
        return RayJson::Fail( "radius must be more than 0" );
    if ( ! ( nIntensity >= 0.0 && nIntensity <= 1.0e6 ) )
    {
        RayJson::CWhere oWhere( "intensity" );

        return RayJson::Fail( "must be from 0 to 1000000" );
    }
    if ( ! ( nEdge >= 0.0 && nEdge <= 1.0 ) )
    {
        RayJson::CWhere oWhere( "edge" );

        return RayJson::Fail( "must be from 0 to 1" );
    }
    m_pGlow->SetColor( m_oColor );
    m_pGlow->SetIntensity( nIntensity );
    m_pGlow->SetSamples( nSamples );
    m_pGlow->SetEdge( nEdge );

    const IASLib::CJsonNode *pPath = RayJson::Field( oNode, "path", TRUE );

    if ( ! pPath )
        return FALSE;
    {
        RayJson::CWhere oWhere( "path" );

        if ( ! pPath->isArray() || pPath->size() < 2 )
            return RayJson::Fail( "must be a list of at least two points [x, y, z]" );
        m_aoPath.clear();
        for ( int n = 0; n < pPath->size(); n++ )
        {
            RayJson::CWhere oElement( "", n );
            CVector         oPoint;

            if ( ! RayJson::ToVector( *pPath->get( n ), oPoint ) )
                return FALSE;
            m_aoPath.push_back( oPoint );
        }
    }

    std::string strError;

    if ( ! Build( strError ) )
        return RayJson::Fail( "the neon tube " + strError );
    return TRUE;
}
