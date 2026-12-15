    #include "Globals.h"

#include "Vector.h"
#include "SharedBridge.h"
#include "SharedMaterials.h"
#include "SpecularMaterial.h"
#include "Polarizer.h"
#include "SceneJson.h"



#define SPECULAR_MATERIAL_VERSION    ((DWORD)1)

IMPLEMENT_MATERIAL( CSpecularMaterial, Specular Material, "specular" );

CSpecularMaterial::CSpecularMaterial( void ) :
m_oColor( 0.5, 0.5, 0.5 )
{
    m_nPower.SetRange( 0.001, 100.0 );
    m_nIOR.SetRange( 0.001, 50.0 );
    m_nPower = 1.0;
    m_nIOR = 1.5;           // an index of 1 gives no Fresnel reflection at all
    m_bMaterialHighlight = FALSE;
}

CSpecularMaterial::CSpecularMaterial( CColor oColor, FLT nPower ) :
m_oColor( oColor )
{
    m_nPower.SetRange( 0.001, 100.0 );
    m_nIOR.SetRange( 0.001, 50.0 );
    m_nPower = nPower;
    m_nIOR = 1.5;
    m_bMaterialHighlight = FALSE;
}

CColor CSpecularMaterial::GetColor( CScene &oScene, CRay &oViewIncident, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect )
{
    CColor      oReturn( 0, 0, 0 );

    return oReturn;
}

BOOL CSpecularMaterial::LitFrom( CRay &oViewIncident, const CVector &oToLight, const CVector &oIntersect, const CVector &oNormal )
{
    RayBridge::SVec oSide( RayBridge::Vec( oNormal ) );
    RayBridge::SVec oToLt;
    RayBridge::SVec oView;
    FLT             nNDotL;
    FLT             nNDotV;

    RayShared::Facing<FLT>( RayBridge::Vec( oViewIncident.GetX(), oViewIncident.GetY(), oViewIncident.GetZ() ), RayBridge::Vec( oToLight ),
                            RayBridge::Vec( oIntersect ), oSide, oToLt, oView, nNDotL, nNDotV );
        // GetColor's first test for no highlight.
    return ( ( nNDotL <= 0.0 ) || ( nNDotV <= 0.0 ) ) ? FALSE : TRUE;
}

CColor CSpecularMaterial::GetColor( CScene &oScene, CRay &oViewIncident, CColor &oLight, CVector &oToLight, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect )
{
    CColor      oLt( oLight );
    CColor      oSpecular( 0, 0, 0 );

        // Is the light black (ie are we outside of the light cone.)?
    if ( oLt != oSpecular )
    {
            // Cook and Torrance's highlight, with Fresnel for unpolarized
            // light: the shared code's (SharedMaterials.h), as the GPU works
            // it out. A light behind the surface, or a surface seen edge on,
            // gives none.
        CMapPoint       oAt( oIntersect, pIntersect );
        FLT             nPower = m_nPower.At( oAt );
        FLT             nIOR = m_nIOR.At( oAt );
        RayBridge::SVec oNormalAt( RayBridge::Vec( oNormal ) );
        RayBridge::SVec oH;
        RayBridge::SVec oViewAt;
        FLT             nVDotH = 0.0;
        FLT             nNDotL = 0.0;
        FLT             nRs = 0.0;
        BOOL            bLit = RayShared::Highlight<FLT>( RayBridge::Vec( oViewIncident.GetX(), oViewIncident.GetY(), oViewIncident.GetZ() ),
                                                          RayBridge::Vec( oToLight ), RayBridge::Vec( oIntersect ), oNormalAt, nPower, nIOR,
                                                          oH, nVDotH, oViewAt, nNDotL, nRs ) ? TRUE : FALSE;

        oNormal = RayBridge::Vector( oNormalAt );
        if ( ! bLit )
            return oSpecular;

            // Seen through a polarizer, the highlight is polarized across the
            // plane through the eye and the half vector (Polarizer.h).
        const RayPolarizer::SState *pPolarizer = RayPolarizer::Armed();

        if ( pPolarizer && oViewIncident.GetDepth() == RayPolarizer::CAMERA_DEPTH )
        {
            CVector oView( RayBridge::Vector( oViewAt ) );
            CVector oSeen( oView * -1.0 );
            CVector oHalf( RayBridge::Vector( oH ) );

            nRs *= RayPolarizer::Reflection( *pPolarizer, oSeen, oHalf, nVDotH, nIOR );
        }
        oLt = oLt * ( nNDotL * nRs );
        oSpecular = oLt * ColorAt( m_oColor, oIntersect, pIntersect );
    }
    return oSpecular;
}

void CSpecularMaterial::ToJson( IASLib::CObjectNode &oNode )
{
    m_oColor.Write( oNode, "color" );
    m_nPower.Write( oNode, "power" );
    m_nIOR.Write( oNode, "indexOfRefraction" );
    RayJson::PutBool( oNode, "materialHighlight", m_bMaterialHighlight );
}

BOOL CSpecularMaterial::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "influence", "texture", "color", "power", "indexOfRefraction", "materialHighlight", NULL };

    return RayJson::OnlyFields( oNode, astrFields ) &&
           m_oColor.Read( oNode, "color", FALSE ) &&
           m_nPower.Read( oNode, "power", FALSE ) &&
           m_nIOR.Read( oNode, "indexOfRefraction", FALSE ) &&
           RayJson::GetBool( oNode, "materialHighlight", m_bMaterialHighlight, FALSE );
}
