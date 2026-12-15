    #include "Globals.h"
#include "SharedBridge.h"
#include "SharedMaterials.h"

#include "Vector.h"

#include "DiffuseMaterial.h"
#include "SceneJson.h"


#define DIFFUSE_MATERIAL_VERSION    ((DWORD)1)

IMPLEMENT_MATERIAL( CDiffuseMaterial, Diffuse Material, "diffuse" );

CDiffuseMaterial::CDiffuseMaterial( void ) :
m_oColor( 0.5, 0.5, 0.5 )
{
    m_bDiffuseCast = FALSE;
}

CDiffuseMaterial::CDiffuseMaterial( CColor &oColor ) :
m_oColor( oColor )
{
    m_bDiffuseCast = FALSE;
}

CColor CDiffuseMaterial::GetColor( CScene &oScene, CRay &oViewIncident, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect )
{
        // Un-lit diffuse colors do nothing.
    CColor      oReturn( 0, 0, 0 );

    return oReturn;
}

namespace
{
        // The cosine of the angle between the light and the normal of the
        // side the viewer sees. oNormal comes back normalized and turned
        // toward the viewer.
    FLT IncidentCos( CRay &oViewIncident, const CVector &oToLight, const CVector &oIntersect, CVector &oNormal )
    {
            // The shared code's (SharedMaterials.h), as the GPU works it out.
        RayBridge::SVec oSharedNormal( RayBridge::Vec( oNormal ) );
        FLT             nCos = RayShared::IncidentCos<FLT>( RayBridge::Vec( oViewIncident.GetX(), oViewIncident.GetY(), oViewIncident.GetZ() ),
                                                            RayBridge::Vec( oToLight ), RayBridge::Vec( oIntersect ), oSharedNormal );

        oNormal = RayBridge::Vector( oSharedNormal );
        return nCos;
    }
}

CColor CDiffuseMaterial::GetColor( CScene &oScene, CRay &oViewIncident, CColor &oLight, CVector &oToLight, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect )
{
    CColor      oLt( oLight );
    FLT         nIncidentCos;
    CColor      oDiffuse( 0, 0, 0 );

    if ( oLt != oDiffuse )
    {
        nIncidentCos = IncidentCos( oViewIncident, oToLight, oIntersect, oNormal );

        if ( nIncidentCos >= 0.0 )
        {
            oLt = oLt * nIncidentCos;
            oDiffuse = oLt * ColorAt( m_oColor, oIntersect, pIntersect );
        }
    }
    return oDiffuse;
}

BOOL CDiffuseMaterial::LitFrom( CRay &oViewIncident, const CVector &oToLight, const CVector &oIntersect, const CVector &oNormal )
{
    CVector oSide( oNormal );

    return ( IncidentCos( oViewIncident, oToLight, oIntersect, oSide ) >= 0.0 ) ? TRUE : FALSE;
}



void CDiffuseMaterial::ToJson( IASLib::CObjectNode &oNode )
{
    m_oColor.Write( oNode, "color" );
    RayJson::PutBool( oNode, "diffuseCast", m_bDiffuseCast );
}

BOOL CDiffuseMaterial::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "influence", "texture", "color", "diffuseCast", NULL };

    return RayJson::OnlyFields( oNode, astrFields ) &&
           m_oColor.Read( oNode, "color", FALSE ) &&
           RayJson::GetBool( oNode, "diffuseCast", m_bDiffuseCast, FALSE );
}
