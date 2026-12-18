    #include "Globals.h"

#include "Vector.h"
#include "Rays.h"

#include "RegolithMaterial.h"
#include "SceneJson.h"
#include "SharedBridge.h"
#include "SharedMaterials.h"

#include <math.h>

IMPLEMENT_MATERIAL( CRegolithMaterial, Regolith Material, "regolith" );

CRegolithMaterial::CRegolithMaterial( void ) :
m_oColor( 0.12, 0.12, 0.12 ),
m_nSurge( 1.0 ),
m_nWidth( 0.06 ),
m_nOrenNayar( 0.0 ),
m_nOrenNayarWeight( 0.65 )
{
}

FLT CRegolithMaterial::Factor( FLT nMu0, FLT nMu, FLT nPhase ) const
{
    return RayShared::RegolithFactor<FLT>( nMu0, nMu, nPhase, 0.0, m_nSurge, m_nWidth, 0.0, m_nOrenNayarWeight );
}

FLT CRegolithMaterial::Factor( FLT nMu0, FLT nMu, FLT nPhase, FLT nCosAzimuth ) const
{
        // The shared code's (SharedMaterials.h), as the GPU works it out.
    return RayShared::RegolithFactor<FLT>( nMu0, nMu, nPhase, nCosAzimuth, m_nSurge, m_nWidth, m_nOrenNayar, m_nOrenNayarWeight );
}

CColor CRegolithMaterial::GetColor( CScene &oScene, CRay &oViewIncident, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect )
{
    return CColor( 0, 0, 0 );
}

namespace
{
        // The unit vectors to the light and the eye, and the unit normal of
        // the side the eye sees.
    void Directions( CRay &oViewIncident, const CVector &oToLight, const CVector &oIntersect, const CVector &oNormal,
                     CVector &oToLt, CVector &oToEye, CVector &oNrm )
    {
        CVector oAt( oIntersect );

        oToLt = oToLight;
        oToEye = CVector( oViewIncident.GetX() - oAt.GetX(),
                          oViewIncident.GetY() - oAt.GetY(),
                          oViewIncident.GetZ() - oAt.GetZ() );
        oNrm = oNormal;

        oToLt.Normalize();
        oToEye.Normalize();
        oNrm.Normalize();
        if ( oNrm.Dot( oToEye ) < 0.0 )
            oNrm = oNrm * -1.0;
    }
}

BOOL CRegolithMaterial::LitFrom( CRay &oViewIncident, const CVector &oToLight, const CVector &oIntersect, const CVector &oNormal )
{
    CVector oToLt;
    CVector oToEye;
    CVector oNrm;

    Directions( oViewIncident, oToLight, oIntersect, oNormal, oToLt, oToEye, oNrm );

    FLT nMu0 = oNrm.Dot( oToLt );
    FLT nMu = oNrm.Dot( oToEye );

        // Where Factor gives 0, whatever its model.
    return ( ! ( nMu0 > 0.0 ) || ( nMu0 + nMu ) <= 0.0 ) ? FALSE : TRUE;
}

CColor CRegolithMaterial::GetColor( CScene &oScene, CRay &oViewIncident, CColor &oLight, CVector &oToLight, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect )
{
    CColor  oBlack( 0, 0, 0 );

    if ( oLight == oBlack )
        return oBlack;

        // The shared code's (SharedMaterials.h), as the GPU works it out.
    return RayBridge::Color( RayShared::RegolithLit<FLT>( RayBridge::Vec( oViewIncident.GetX(), oViewIncident.GetY(), oViewIncident.GetZ() ),
                                                          RayBridge::Col( oLight ), RayBridge::Vec( oToLight ), RayBridge::Vec( oIntersect ),
                                                          RayBridge::Vec( oNormal ), RayBridge::Col( ColorAt( m_oColor, oIntersect, pIntersect ) ),
                                                          m_nSurge, m_nWidth, m_nOrenNayar, m_nOrenNayarWeight ) );
}


void CRegolithMaterial::ToJson( IASLib::CObjectNode &oNode )
{
    m_oColor.Write( oNode, "color" );
    RayJson::PutNumber( oNode, "surge", m_nSurge );
    RayJson::PutNumber( oNode, "width", m_nWidth );
    if ( m_nOrenNayar > 0.0 )
    {
        RayJson::PutNumber( oNode, "orenNayar", m_nOrenNayar );
        RayJson::PutNumber( oNode, "orenNayarWeight", m_nOrenNayarWeight );
    }
}

BOOL CRegolithMaterial::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "influence", "texture", "color", "surge", "width", "orenNayar", "orenNayarWeight", NULL };

    if ( ! RayJson::OnlyFields( oNode, astrFields ) ||
         ! m_oColor.Read( oNode, "color", FALSE ) ||
         ! RayJson::GetNumber( oNode, "surge", m_nSurge, FALSE ) ||
         ! RayJson::GetNumber( oNode, "width", m_nWidth, FALSE ) ||
         ! RayJson::GetNumber( oNode, "orenNayar", m_nOrenNayar, FALSE ) ||
         ! RayJson::GetNumber( oNode, "orenNayarWeight", m_nOrenNayarWeight, FALSE ) )
        return FALSE;
    if ( ! ( m_nOrenNayar >= 0.0 ) || ! ( m_nOrenNayar <= 1.5 ) )
        return RayJson::Fail( "orenNayar (the Oren-Nayar roughness, in radians) must be from 0 to 1.5" );
    if ( ! ( m_nOrenNayarWeight >= 0.0 ) || ! ( m_nOrenNayarWeight <= 1.0 ) )
        return RayJson::Fail( "orenNayarWeight must be from 0 to 1" );
    if ( ! ( m_nSurge >= 0.0 ) || ! isfinite( (double)m_nSurge ) )
        return RayJson::Fail( "surge (the opposition surge's strength) can't be negative" );
    if ( ! ( m_nWidth > 0.0 ) || ! isfinite( (double)m_nWidth ) )
        return RayJson::Fail( "width (the opposition surge's angular width) must be positive" );
    return TRUE;
}
