/*************************************************************************
*   CSphere                                                              *
*                                                                        *
*       This class defines the behavior of the basic sphere. It handles  *
* all of the sphere intersection and shading information.                *
*                                                                        *
* Copyright (c) 1996, Jeffrey R. Naujok                                  *
*************************************************************************/

    #include "Globals.h"
#include "SharedBridge.h"
#include "SharedShapes.h"

#include "Sphere.h"
#include "Light.h"
#include "SceneJson.h"
#include "Motion.h"

#include <math.h>


#define SPHERE_VERSION  ((DWORD)3)
#define VERSION_2       ((DWORD)2)
#define VERSION_1       ((DWORD)1)
                  
CSphere::CSphere( void )
{
    CMaterial   *pMaterial;

    m_nRadius = 0.0;

    pMaterial = new CDiffuseMaterial;
    m_oMaterials.Add( pMaterial, 1.0 );
    m_oColor.Set( 0.5, 0.5, 0.5 );
}

CSphere::CSphere( FLT nX, FLT nY, FLT nZ, FLT nRadius ) :
m_oCenter( nX, nY, nZ )
{
    m_nRadius = nRadius;
    m_oColor.Set( 0.5, 0.5, 0.5 );
}

CSphere::CSphere( CVector oCenter, FLT nRadius ) :
m_oCenter( oCenter )
{
    m_nRadius = nRadius;
    m_oColor.Set( 0.5, 0.5, 0.5 );
}

CSphere::~CSphere( void )
{
}



DYNAMIC_IMPLEMENTS( CSphere, "sphere" );


BOOL CSphere::Intersect( CRay &oRay, CVector &oIntersect )
{
        // The quadratic for the ray against the sphere: the shared code's
        // (SharedShapes.h), as the GPU solves it.
    FLT     nT;
    int     nInside;

    if ( ! RayShared::SphereHit<FLT>( RayBridge::Vec( oRay.GetX(), oRay.GetY(), oRay.GetZ() ),
                                      RayBridge::Vec( oRay.GetI(), oRay.GetJ(), oRay.GetK() ), RayBridge::Vec( m_oCenter ), m_nRadius,
                                      oRay.GetT(), nT, nInside ) )
        return FALSE;
    if ( nInside >= 0 )
        oIntersect.Inside( ( nInside > 0 ) ? TRUE : FALSE );
    oRay.SetT( nT );
    oIntersect.Set( (oRay.GetI() * nT) + oRay.GetX(),
                    (oRay.GetJ() * nT) + oRay.GetY(),
                    (oRay.GetK() * nT) + oRay.GetZ() );
    return TRUE;
}

CColor CSphere::Shade( CLight *pLight, CVector &oIntersect ) // CArray <CLight *, CLight *> *pLight, CVector &oIntersect )
{
    CColor  oColor;
    return oColor;
}

CColor CSphere::Shade( CScene &oScene, CRay &oRay, CVector &oIntersect )
{
    CVector     oVector;

    oVector = oIntersect - m_oCenter;

    oVector.Normalize();

    return BaseShade( oScene, oRay, oIntersect, oVector );
}

void CSphere::ToJson( IASLib::CObjectNode &oNode )
{
    RayJson::PutVector( oNode, "center", m_oCenter );
    RayJson::PutNumber( oNode, "radius", m_nRadius );
    RayJson::PutColor( oNode, "color", m_oColor );
    m_oMaterials.ToJson( *oNode.putArray( "materials" ) );
    BumpToJson( oNode );
}

BOOL CSphere::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "center", "radius", "color", "materials", "bump", NULL };

    return RayJson::OnlyFields( oNode, astrFields ) &&
           RayJson::GetVector( oNode, "center", m_oCenter, TRUE ) &&
           RayJson::GetNumber( oNode, "radius", m_nRadius, TRUE ) &&
           RayJson::GetColor( oNode, "color", m_oColor, FALSE ) &&
           m_oMaterials.FromJson( oNode, "materials" ) &&
           BumpFromJson( oNode );
}

BOOL CSphere::SurfaceCoords( CVector &oPoint, FLT &nU, FLT &nV )
{
    CVector oFromCenter = oPoint - m_oCenter;

    oFromCenter.Normalize();

    FLT nY = oFromCenter.GetY();

    if ( nY > 1.0 )
        nY = 1.0;
    else if ( nY < -1.0 )
        nY = -1.0;
    nU = 0.5 + ( (FLT)atan2( (double)oFromCenter.GetZ(), (double)oFromCenter.GetX() ) / ( 2.0 * PI ) );
    nV = 0.5 + ( ASIN( nY ) / PI );
    return TRUE;
}

    // A box a little larger than [anLow, anHigh], so hits a hair outside the
    // exact shape (as some tests allow) are inside it.
static void PadBounds( FLT anLow[ 3 ], FLT anHigh[ 3 ], CVector &oMinimum, CVector &oMaximum )
{
    FLT nMargin = 1e-6 * ( 1.0 + ( anHigh[ 0 ] - anLow[ 0 ] ) + ( anHigh[ 1 ] - anLow[ 1 ] ) + ( anHigh[ 2 ] - anLow[ 2 ] ) );

    oMinimum.Set( anLow[ 0 ] - nMargin, anLow[ 1 ] - nMargin, anLow[ 2 ] - nMargin );
    oMaximum.Set( anHigh[ 0 ] + nMargin, anHigh[ 1 ] + nMargin, anHigh[ 2 ] + nMargin );
}

BOOL CSphere::GetBounds( CVector &oMinimum, CVector &oMaximum )
{
    FLT nRadius = ABS( m_nRadius );
    FLT anLow[ 3 ] = { m_oCenter.GetX() - nRadius, m_oCenter.GetY() - nRadius, m_oCenter.GetZ() - nRadius };
    FLT anHigh[ 3 ] = { m_oCenter.GetX() + nRadius, m_oCenter.GetY() + nRadius, m_oCenter.GetZ() + nRadius };

    PadBounds( anLow, anHigh, oMinimum, oMaximum );
    return TRUE;
}

BOOL CSphere::SurfaceNormal( CVector &oPoint, CVector &oNormal )
{
        // As Shade works it out.
    oNormal = oPoint - m_oCenter;
    oNormal.Normalize();
    return TRUE;
}

BOOL CSphere::Place( const SPlacement &oPlace )
{
    m_oCenter = oPlace.Point( m_oCenter );
    PlaceTextureFrame( oPlace );
    return TRUE;
}
