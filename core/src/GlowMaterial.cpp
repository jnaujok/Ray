/*************************************************************************
*   CGlowMaterial                                                        *
*                                                                        *
*   A surface that gives off light of its own. See GlowMaterial.h.       *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

    #include "Globals.h"

#include "Vector.h"

#include "GlowMaterial.h"
#include "Filters.h"
#include "SceneJson.h"

#define MAXIMUM_GLOW_SAMPLES    256

IMPLEMENT_MATERIAL( CGlowMaterial, Glow Material, "glow" );

CGlowMaterial::CGlowMaterial( void ) :
m_oColor( 1.0, 1.0, 1.0 ),
m_nIntensity( 1.0 ),
m_nSamples( 0 ),
m_nEdge( 0.0 )
{
    m_nIntensity.SetRange( 0.0, 1.0e6 );
}

CColor CGlowMaterial::GetColor( CScene &oScene, CRay &oViewIncident, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect )
{
    (void)oScene;

    CColor  oGlow( ColorAt( m_oColor, oIntersect, pIntersect ) );

    if ( m_nSpectrum >= 0 )
        oGlow = CColor( oGlow.GetR() * m_oSpectrum.GetR(), oGlow.GetG() * m_oSpectrum.GetG(), oGlow.GetB() * m_oSpectrum.GetB() );
    FLT     nIntensity = m_nIntensity.Get();

    if ( m_nIntensity.IsMapped() )
    {
        CMapPoint oAt( oIntersect, pIntersect );

        nIntensity = m_nIntensity.At( oAt );
    }
    if ( m_nEdge > 0.0 )
    {
            // Dimmer toward the outline: by the cosine between the line of
            // sight and the surface.
        CVector oView( oIntersect.GetX() - oViewIncident.GetX(), oIntersect.GetY() - oViewIncident.GetY(),
                       oIntersect.GetZ() - oViewIncident.GetZ() );
        CVector oFacing( oNormal );
        FLT     nLengths = oView.Magnitude() * oFacing.Magnitude();
        FLT     nCos = ( nLengths > 0.0 ) ? ABS( oView.Dot( oFacing ) ) / nLengths : 1.0;

        if ( nCos > 1.0 )
            nCos = 1.0;
        nIntensity = nIntensity * ( 1.0 - m_nEdge + ( m_nEdge * nCos ) );
    }
    return oGlow * nIntensity;
}

CColor CGlowMaterial::GetColor( CScene &oScene, CRay &oViewIncident, CColor &oLight, CVector &oToLight, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect )
{
        // The glow doesn't depend on the light falling on it.
    (void)oScene;
    (void)oViewIncident;
    (void)oLight;
    (void)oToLight;
    (void)oIntersect;
    (void)oNormal;
    (void)pIntersect;
    return CColor( 0, 0, 0 );
}

void CGlowMaterial::ToJson( IASLib::CObjectNode &oNode )
{
    m_oColor.Write( oNode, "color" );
    if ( m_nIntensity.IsMapped() || m_nIntensity.Get() != 1.0 )
        m_nIntensity.Write( oNode, "intensity" );
    if ( m_nSamples > 0 )
        oNode.put( "samples", m_nSamples );
    if ( m_nEdge > 0.0 )
        RayJson::PutNumber( oNode, "edge", m_nEdge );
    CFilters::WriteSpectrum( oNode, m_nSpectrum, m_nKelvin );
}

BOOL CGlowMaterial::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "influence", "texture", "color", "intensity", "samples", "edge", "spectrum",
                                              "kelvin", NULL };

    if ( ! RayJson::OnlyFields( oNode, astrFields ) ||
         ! CFilters::ReadSpectrum( oNode, m_nSpectrum, m_nKelvin, m_oSpectrum ) ||
         ! m_oColor.Read( oNode, "color", FALSE ) ||
         ! m_nIntensity.Read( oNode, "intensity", FALSE ) ||
         ! RayJson::GetInt( oNode, "samples", m_nSamples, 0, MAXIMUM_GLOW_SAMPLES, FALSE ) ||
         ! RayJson::GetNumber( oNode, "edge", m_nEdge, FALSE ) )
        return FALSE;
    if ( ! m_nIntensity.IsMapped() && ! ( m_nIntensity.Get() >= 0.0 && m_nIntensity.Get() <= 1.0e6 ) )
    {
        RayJson::CWhere oWhere( "intensity" );

        return RayJson::Fail( "must be from 0 to 1000000" );
    }
    m_nIntensity.SetRange( 0.0, 1.0e6 );
    if ( ! ( m_nEdge >= 0.0 && m_nEdge <= 1.0 ) )
    {
        RayJson::CWhere oWhere( "edge" );

        return RayJson::Fail( "must be from 0 to 1" );
    }
    return TRUE;
}
