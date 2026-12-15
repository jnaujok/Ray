/*************************************************************************
*   CPlane                                                               *
*                                                                        *
*       This class defines the behavior of an infinite, flat, infinitely *
* thin plane. It includes all of the intersection and shading methods.   *
*                                                                        *
* Copyright (c) 1996, Jeffrey R. Naujok                                  *
*************************************************************************/

    #include "Globals.h"
#include "SharedBridge.h"
#include "SharedShapes.h"

#include "Plane.h"
#include "Light.h"
#include "SceneJson.h"
#include "Motion.h"


#define PLANE_VERSION   ((DWORD)3)
#define VERSION_2       ((DWORD)2)
#define VERSION_1       ((DWORD)1)

CPlane::CPlane( void )
{
    CMaterial   *pMaterial;

    pMaterial = new CDiffuseMaterial;
    m_oMaterials.Add( pMaterial, 1.0 );

    m_oColor.Set( 0.5, 0.5, 0.5 );
}

CPlane::CPlane( FLT nX, FLT nY, FLT nZ, CVector oNormal ) :
m_oPosition( nX, nY, nZ ), m_oNormal( oNormal )
{
    CMaterial   *pMaterial;

    pMaterial = new CDiffuseMaterial;
    m_oMaterials.Add( pMaterial, 1.0 );

    m_oColor.Set( 0.5, 0.5, 0.5 );
}

CPlane::CPlane( CVector oPosition, CVector oNormal ) :
m_oPosition( oPosition ), m_oNormal( oNormal )
{
    CMaterial   *pMaterial;

    pMaterial = new CDiffuseMaterial;
    m_oMaterials.Add( pMaterial, 1.0 );

    m_oColor.Set( 0.5, 0.5, 0.5 );
}

CPlane::~CPlane( void )
{
}



DYNAMIC_IMPLEMENTS( CPlane, "plane" );


BOOL CPlane::Intersect( CRay &oRay, CVector &oIntersect )
{
        // t = -( ax + by + cz + d ) / ( ai + bj + ck ): the shared code's
        // (SharedShapes.h), as the GPU solves it.
    FLT     nT;

    if ( ! RayShared::PlaneHit<FLT>( RayBridge::Vec( oRay.GetX(), oRay.GetY(), oRay.GetZ() ),
                                     RayBridge::Vec( oRay.GetI(), oRay.GetJ(), oRay.GetK() ), RayBridge::Vec( m_oPosition ),
                                     RayBridge::Vec( m_oNormal ), oRay.GetT(), nT ) )
        return FALSE;
    oRay.SetT( nT );
    oIntersect.Set( (oRay.GetI() * nT) + oRay.GetX(),
                    (oRay.GetJ() * nT) + oRay.GetY(),
                    (oRay.GetK() * nT) + oRay.GetZ() );
    return TRUE;
}

CColor CPlane::Shade( CScene &oScene, CRay &oRay, CVector &oIntersect )
{
    return BaseShade( oScene, oRay, oIntersect, m_oNormal );
}

CColor CPlane::Shade( CLight *pLight, CVector &oIntersect )
{
    CColor      oColor;
    CColor      oLight;
    FLT         nIncidentCos;
    CVector     oGourand;
    CVector     oToLight;
    CVector     oNormal;

    oToLight = pLight->GetPosition() - oIntersect;

    oLight = pLight->GetShade( oToLight );

    oToLight.Normalize();

    oNormal = m_oNormal;
    oNormal.Normalize();
    
    nIncidentCos = oNormal.Dot( oToLight );    // Planes are two sided
  

    if ( nIncidentCos >= 0.0 )
    {
        oGourand.Set( oLight.GetR(), oLight.GetG(), oLight.GetB() );

        oGourand = oGourand * nIncidentCos;
    }
    return oColor;
}

void CPlane::ToJson( IASLib::CObjectNode &oNode )
{
    RayJson::PutVector( oNode, "position", m_oPosition );
    RayJson::PutVector( oNode, "normal", m_oNormal );
    RayJson::PutColor( oNode, "color", m_oColor );
    m_oMaterials.ToJson( *oNode.putArray( "materials" ) );
    BumpToJson( oNode );
}

BOOL CPlane::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "position", "normal", "color", "materials", "bump", NULL };

    return RayJson::OnlyFields( oNode, astrFields ) &&
           RayJson::GetVector( oNode, "position", m_oPosition, TRUE ) &&
           RayJson::GetVector( oNode, "normal", m_oNormal, TRUE ) &&
           RayJson::GetColor( oNode, "color", m_oColor, FALSE ) &&
           m_oMaterials.FromJson( oNode, "materials" ) &&
           BumpFromJson( oNode );
}

BOOL CPlane::SurfaceCoords( CVector &oPoint, FLT &nU, FLT &nV )
{
    CVector oNormal( m_oNormal );
    CVector oReference;

    oNormal.Normalize();

        // Two axes across the plane: u = normal x reference, v = u x normal,
        // with the reference +y, or +z for a plane facing (nearly) up or down.
    if ( ABS( oNormal.GetY() ) < 0.999 )
        oReference.Set( 0.0, 1.0, 0.0 );
    else
        oReference.Set( 0.0, 0.0, 1.0 );

    CVector oAxisU = oNormal.Cross( oReference );
    oAxisU.Normalize();
    CVector oAxisV = oAxisU.Cross( oNormal );
    CVector oOffset = oPoint - m_oPosition;

    nU = oOffset.Dot( oAxisU );
    nV = oOffset.Dot( oAxisV );
    return TRUE;
}

BOOL CPlane::Place( const SPlacement &oPlace )
{
    m_oPosition = oPlace.Point( m_oPosition );
    m_oNormal = oPlace.Direction( m_oNormal );
    PlaceTextureFrame( oPlace );
    return TRUE;
}
