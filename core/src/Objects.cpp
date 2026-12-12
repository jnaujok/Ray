/*************************************************************************
*   CObjects                                                             *
*                                                                        *
*       This is the base class for all of the three-dimensional objects, *
* including objects like the camera and lights.                          *
*                                                                        *
* Copyright (c) 1996, Jeffrey R. Naujok                                  *
*************************************************************************/

    #include "Globals.h"

#include "Scene.h"
#include "SubsurfaceMaterial.h"
#include "Light.h"
#include "Sampling.h"
#include "BumpMap.h"
#include "Texture.h"
#include "SceneJson.h"
#include "Motion.h"
#include "Passes.h"
#include "Material.h"

#include <string.h>
#include <algorithm>
#include <vector>



CDynObject *CDynObject::m_pFirst = NULL;

static CDynObject   g_oBaseObject( NULL, "Base Object", NULL );

    // The registry of object classes. It is a static object, so it exists
    // in every program (it used to be created only by the GUI), and it reads
    // the registrations when it is used, so the order in which static
    // objects are built does not matter.
static CDynList g_oDynamicList;
CDynList    *g_pDynamicList = &g_oDynamicList;

CObjects::CObjects( void )
{
    m_bOwnsMaterials = TRUE;
    m_pIncludedBy = NULL;
}

CObjects::~CObjects( void )
{
    CMaterial  *pMaterial;
    int         nIndex;

    nIndex = 0;
    while ( m_bOwnsMaterials && ( nIndex < m_oMaterials.GetSize() ) )
    {
        pMaterial = m_oMaterials[ nIndex ];
        delete pMaterial;
        nIndex++;
    }
    m_oMaterials.RemoveAll();
}


CObjects *CObjects::ReadJson( const IASLib::CJsonNode &oNode, BOOL bLights, const std::function<BOOL ( CObjects * )> &fnBeforeRead )
{
    std::string strType;

    if ( ! RayJson::GetString( oNode, "type", strType, TRUE ) )
        return NULL;

    CObjects *pObject = g_pDynamicList->Create( strType.c_str() );

    if ( pObject == NULL || pObject->IsCamera() || ( pObject->IsALight() ? TRUE : FALSE ) != bLights )
    {
        delete pObject;
        RayJson::Fail( std::string( bLights ? "unknown light type \"" : "unknown object type \"" ) + strType + "\"" );
        return NULL;
    }

    if ( fnBeforeRead && ! fnBeforeRead( pObject ) )
    {
        delete pObject;
        return NULL;
    }

    const IASLib::CJsonNode *pName = oNode.isObject() ? oNode.get( "name" ) : NULL;
    BOOL                     bRead;

    if ( pName )
    {
            // The name is the scene's, not the object's: it is read here and
            // the rest goes to the object.
        if ( ! pName->isTextual() )
        {
            delete pObject;
            RayJson::Fail( "name must be text" );
            return NULL;
        }
        pObject->m_strName = pName->textString();

        std::unique_ptr<IASLib::CJsonNode> pCopy( oNode.clone() );

        static_cast<IASLib::CObjectNode &>( *pCopy ).remove( "name" );
        bRead = pObject->FromJson( *pCopy );
    }
    else
        bRead = pObject->FromJson( oNode );
    if ( ! bRead )
    {
        delete pObject;
        return NULL;
    }
    return pObject;
}

namespace
{
        // The footprint BaseShade is shading on this thread (NULL if none).
    thread_local const SFootprint *s_pFootprint = NULL;

        // Sets it for as long as a BaseShade runs, then puts back the one
        // before (a reflection shades other objects inside BaseShade).
    class CFootprintScope
    {
        const SFootprint *m_pBefore;

    public:
        explicit CFootprintScope( const SFootprint *pFootprint ) : m_pBefore( s_pFootprint ) { s_pFootprint = pFootprint; }
        ~CFootprintScope( void ) { s_pFootprint = m_pBefore; }
    };

        // The footprint is stretched along the surface by 1 / cos of the
        // angle the ray meets it at, up to this many times its width, so a
        // ray grazing a surface doesn't average the whole of it.
    const FLT MAXIMUM_STRETCH = 16.0;
}

const SFootprint *CObjects::CurrentFootprint( void )
{
    return s_pFootprint;
}

void CObjects::FootprintAt( const SFootprint &oFootprint, CVector &oPoint, const STexturePoint &oAt )
{
        // Two half-widths across the surface: along the ray's direction laid
        // on the surface (stretched by how obliquely it meets it) and across
        // that. Each is measured in surface coordinates and texture space by
        // stepping each way from the point and taking the smaller step, so a
        // seam where coordinates wrap round (a sphere's) doesn't count.
    CVector oNormal( oFootprint.oNormal );
    CVector oDirection( oFootprint.oDirection );
    FLT     nCos = oDirection.Dot( oNormal );
    CVector oOut( oNormal * nCos );
    CVector oAlong( oDirection - oOut );
    FLT     nAlong = oAlong.Magnitude();

    if ( nAlong < 1e-9 )
    {
            // Head on: any direction on the surface will do.
        CVector oAxis( ( ABS( oNormal.GetX() ) < 0.9 ) ? CVector( 1, 0, 0 ) : CVector( 0, 1, 0 ) );

        CVector oAxisOut( oNormal * oAxis.Dot( oNormal ) );

        oAlong = oAxis - oAxisOut;
        nAlong = oAlong.Magnitude();
    }
    oAlong = oAlong * ( 1.0 / nAlong );

    CVector oAcross( oNormal.Cross( oAlong ) );
    FLT     nStretch = ( ABS( nCos ) * MAXIMUM_STRETCH > 1.0 ) ? 1.0 / ABS( nCos ) : MAXIMUM_STRETCH;
    CVector aoStep[ 2 ] = { oAlong * ( oFootprint.nWidth * nStretch * 0.5 ), oAcross * ( oFootprint.nWidth * 0.5 ) };
    CVector oSpace( TextureSpace( oPoint ) );
    FLT     nDU = 0.0, nDV = 0.0, nWidth = 0.0;
    BOOL    bUV = oAt.bHasUV;

    for ( int nAxis = 0; nAxis < 2; nAxis++ )
    {
        CVector oPlus( oPoint + aoStep[ nAxis ] );
        CVector oMinus( oPoint - aoStep[ nAxis ] );
        CVector oPlusSpace( TextureSpace( oPlus ) );
        CVector oMinusSpace( TextureSpace( oMinus ) );
        CVector oSpacePlus( oPlusSpace - oSpace );
        CVector oSpaceMinus( oSpace - oMinusSpace );

        nWidth = (std::max)( nWidth, 2.0 * (std::min)( oSpacePlus.Magnitude(), oSpaceMinus.Magnitude() ) );
        if ( bUV )
        {
            FLT nUPlus, nVPlus, nUMinus, nVMinus;

            if ( ! SurfaceCoords( oPlus, nUPlus, nVPlus ) || ! SurfaceCoords( oMinus, nUMinus, nVMinus ) )
                bUV = FALSE;
            else
            {
                FLT nStepU = (std::min)( ABS( nUPlus - oAt.nU ), ABS( oAt.nU - nUMinus ) );
                FLT nStepV = (std::min)( ABS( nVPlus - oAt.nV ), ABS( oAt.nV - nVMinus ) );

                nDU = (std::max)( nDU, 2.0 * nStepU );
                nDV = (std::max)( nDV, 2.0 * nStepV );
            }
        }
    }
    oAt.nWidth = nWidth;
    if ( bUV )
    {
        oAt.nDU = nDU;
        oAt.nDV = nDV;
    }
}

void CObjects::PlaceTextureFrame( const SPlacement &oPlace )
{
        // The new frame looks a point up where the old one looked up the
        // point it came from: old( unturn( p - pivot - move ) + pivot ).
    FLT     anLinear[ 3 ][ 3 ];
    FLT     anOffset[ 3 ];
    CVector oPivot( oPlace.oPivot );
    CVector oMove( oPlace.oMove );
    FLT     anFrom[ 3 ] = { oPivot.GetX() + oMove.GetX(), oPivot.GetY() + oMove.GetY(), oPivot.GetZ() + oMove.GetZ() };
    FLT     anPivot[ 3 ] = { oPivot.GetX(), oPivot.GetY(), oPivot.GetZ() };

    for ( int i = 0; i < 3; i++ )
    {
        anOffset[ i ] = anPivot[ i ];
        for ( int j = 0; j < 3; j++ )
        {
            anLinear[ i ][ j ] = oPlace.anTurn[ j ][ i ];
            anOffset[ i ] -= anLinear[ i ][ j ] * anFrom[ j ];
        }
    }

    std::shared_ptr<STextureFrame> pFrame = std::make_shared<STextureFrame>();

    for ( int i = 0; i < 3; i++ )
    {
        FLT anOld[ 4 ] = { 0.0, 0.0, 0.0, 0.0 };

        if ( m_pTextureFrame )
        {
            for ( int k = 0; k < 4; k++ )
                anOld[ k ] = m_pTextureFrame->anMatrix[ i * 4 + k ];
        }
        else
            anOld[ i ] = 1.0;
        for ( int j = 0; j < 3; j++ )
            pFrame->anMatrix[ i * 4 + j ] = ( anOld[ 0 ] * anLinear[ 0 ][ j ] ) + ( anOld[ 1 ] * anLinear[ 1 ][ j ] ) +
                                            ( anOld[ 2 ] * anLinear[ 2 ][ j ] );
        pFrame->anMatrix[ i * 4 + 3 ] = ( anOld[ 0 ] * anOffset[ 0 ] ) + ( anOld[ 1 ] * anOffset[ 1 ] ) +
                                        ( anOld[ 2 ] * anOffset[ 2 ] ) + anOld[ 3 ];
    }
    SetTextureFrame( pFrame );
}

void CObjects::TextureAt( CVector &oPoint, STexturePoint &oAt )
{
    oAt.oPoint = TextureSpace( oPoint );
    oAt.nU = oAt.nV = 0.0;
    oAt.bHasUV = SurfaceCoords( oPoint, oAt.nU, oAt.nV ) ? TRUE : FALSE;
    oAt.bHasColor = SurfaceColor( oPoint, oAt.oColor ) ? TRUE : FALSE;
    oAt.pSurface = this;
    oAt.oHit = oPoint;
    oAt.nDU = oAt.nDV = oAt.nWidth = 0.0;
    oAt.pFootprint = ( s_pFootprint && s_pFootprint->pObject == this ) ? s_pFootprint : NULL;
}

void STexturePoint::MeasureWidths( void ) const
{
    const SFootprint *pMeasure = pFootprint;
    CVector           oPoint( oHit );

        // Once only: a copy made later (a texture inside another) keeps what
        // was found.
    pFootprint = NULL;
    pSurface->FootprintAt( *pMeasure, oPoint, *this );
}

void CObjects::BumpToJson( IASLib::CObjectNode &oNode ) const
{
    if ( m_pBump )
        m_pBump->ToJson( *oNode.putObject( "bump" ) );
}

BOOL CObjects::BumpFromJson( const IASLib::CJsonNode &oNode )
{
    const IASLib::CJsonNode *pBump = oNode.isObject() ? oNode.get( "bump" ) : NULL;

    m_pBump.reset();
    if ( pBump == NULL )
        return TRUE;

    RayJson::CWhere           oWhere( "bump" );
    std::shared_ptr<CBumpMap> pNew( new CBumpMap );

    if ( ! pNew->FromJson( *pBump ) )
        return FALSE;
    m_pBump = pNew;
    return TRUE;
}

CMaterialList &CObjects::ShadingMaterials( const CRay &oRay )
{
        // A subsurface material's probe lights its point as white matte.
    if ( RaySubsurface::Probing( oRay ) )
        return RaySubsurface::White();
    return ShadeMaterials();
}

CColor CObjects::BaseShade( CScene &oScene, CRay &oRay, CVector &oIntersect, CVector &oSmoothNormal )
{
    CMaterialList  &oMaterials = ShadingMaterials( oRay );
        // Where a material's influence is read, if a texture drives it.
    CMapPoint       oInfluenceAt( oIntersect, this );
        // A bump map tilts the normal every material shades with. The smooth
        // normal is left as it is (a plane's is its own member).
    CVector     oNormal( oSmoothNormal );
        // The ray's footprint here, for the textures to average over, if the
        // scene filters them.
    SFootprint  oFootprint;
    BOOL        bFootprint = FALSE;

    if ( oScene.GetSettings().GetTextureFiltering() )
    {
        oFootprint.nWidth = oRay.FootprintAt( oIntersect );
        oFootprint.oDirection.Set( oRay.GetI(), oRay.GetJ(), oRay.GetK() );
        oFootprint.oNormal = oSmoothNormal;

        FLT nDirection = oFootprint.oDirection.Magnitude();
        FLT nNormal = oFootprint.oNormal.Magnitude();

        if ( oFootprint.nWidth > 0.0 && nDirection > 0.0 && nNormal > 0.0 )
        {
            oFootprint.oDirection = oFootprint.oDirection * ( 1.0 / nDirection );
            oFootprint.oNormal = oFootprint.oNormal * ( 1.0 / nNormal );
            oFootprint.pObject = this;
            oFootprint.oHit = oIntersect;
            bFootprint = TRUE;
        }
    }

    CFootprintScope oScope( bFootprint ? &oFootprint : NULL );

    if ( m_pBump )
        m_pBump->Perturb( *this, oIntersect, oNormal, oRay );

        // A photon being followed for the caustics map (Photons.h) is kept
        // or sent on here; nothing is shaded.
    RayPhotons::SPath *pPhoton = RayPhotons::Armed();

    if ( pPhoton )
    {
        RayPhotons::Scatter( *pPhoton, this, oRay, oIntersect, oNormal, oMaterials, oInfluenceAt );
        return CColor( 0, 0, 0 );
    }

        // A camera ray's first surface fills in its sample's passes.
    RayPasses::SSample *pPasses = RayPasses::Armed();

    if ( pPasses && ! pPasses->bHit && oRay.GetDepth() == 1 && ! oRay.IsGlowOnly() && ! oRay.IsGather() )
    {
        CVector oFrom( oRay.GetX(), oRay.GetY(), oRay.GetZ() );
        CVector oPath( oIntersect - oFrom );
        CVector oUnit( oNormal );
        FLT     nLength = oUnit.Magnitude();
        FLT     anAlbedo[ 3 ] = { 0.0, 0.0, 0.0 };

        for ( int nMaterial = 0; nMaterial < oMaterials.GetSize(); nMaterial++ )
        {
            FLT nInfluence = oMaterials.InfluenceAt( nMaterial, oInfluenceAt );

            if ( nInfluence == 0.0 )
                continue;

            CVector oPoint( oIntersect );
            CColor  oAlbedo( oMaterials[ nMaterial ]->AlbedoAt( oPoint, this ) );

            anAlbedo[ 0 ] += oAlbedo.GetR() * nInfluence;
            anAlbedo[ 1 ] += oAlbedo.GetG() * nInfluence;
            anAlbedo[ 2 ] += oAlbedo.GetB() * nInfluence;
        }
        for ( int nChannel = 0; nChannel < 3; nChannel++ )
            anAlbedo[ nChannel ] = ( anAlbedo[ nChannel ] > 1.0 ) ? 1.0 : ( anAlbedo[ nChannel ] > 0.0 ) ? anAlbedo[ nChannel ] : 0.0;
        pPasses->bHit = TRUE;
        pPasses->oAlbedo.Set( anAlbedo[ 0 ], anAlbedo[ 1 ], anAlbedo[ 2 ] );
        pPasses->oNormal = ( nLength > 0.0 ) ? oUnit * ( 1.0 / nLength ) : oUnit;
        pPasses->nDepth = oPath.Magnitude();
    }

    if ( oRay.IsGlowOnly() )
    {
            // A shadow ray toward a glowing object asks only what it glows.
        CColor oGlow( 0, 0, 0 );

        for ( int nMaterial = 0; nMaterial < oMaterials.GetSize(); nMaterial++ )
        {
            CMaterial  *pGlowing = oMaterials[ nMaterial ];
            FLT         nInfluence = oMaterials.InfluenceAt( nMaterial, oInfluenceAt );

            if ( nInfluence == 0.0 || ! pGlowing->Glows() )
                continue;

            CVector oMaterialNormal( oNormal );
            CVector oPoint( oIntersect );
            CColor  oColor = pGlowing->GetColor( oScene, oRay, oPoint, oMaterialNormal, this );

            oGlow = oGlow + ( oColor * nInfluence );
        }
        return oGlow;
    }

    CColor      oReturn;
    CColor      oColor;
    CLight     *pLight;
    int         nLight;
    CMaterial  *pMaterial;
    int         nMaterial;
        // A ray gathering bounced light (IndirectShade) wants only the light
        // the surface scatters diffusely: its diffuse materials lit, and
        // what glows (ambient); no highlights, reflections or refraction.
    BOOL        bGather = oRay.IsGather();

    oReturn.Set( 0, 0, 0 );

        // First we do the shadings that require light to be effective
        // i.e. diffuse, specular, etc.
    int         nPicks = oScene.GetSettings().GetLightPicks();

    if ( nPicks > 0 )
        PickedLightShade( oScene, oRay, oIntersect, oNormal, nPicks, oReturn );
    else
    {
        nLight = 0;
        pLight = oScene.GetLight( nLight );

        while ( pLight )
        {
            if ( pLight->GetSampleCount() > 0 )
                AreaLightShade( oScene, oRay, oIntersect, oNormal, pLight, nLight, oReturn );
            else
                PointLightShade( oScene, oRay, oIntersect, oNormal, pLight, oReturn );
            nLight++;
            pLight = oScene.GetLight( nLight );
        }

            // Glowing objects that light the scene, but not this one (a glowing
            // surface doesn't light itself).
        const std::vector<int> &anGlowing = oScene.GetGlowing();

        for ( size_t nGlowing = 0; nGlowing < anGlowing.size(); nGlowing++ )
        {
            CObjects *pGlowing = oScene.GetObjectAt( anGlowing[ nGlowing ] );

            if ( pGlowing == NULL || pGlowing == this || MeshFaceOf( pGlowing ) >= 0 )
                continue;
            GlowShade( oScene, oRay, oIntersect, oNormal, pGlowing, (int)nGlowing, oReturn );
        }
    }

    const CEnvironment *pEnvironment = oScene.GetEnvironment();

    if ( pEnvironment && pEnvironment->GetSamples() > 0 )
        EnvironmentShade( oScene, oRay, oIntersect, oNormal, *pEnvironment, oReturn );

        // The path integrator follows one path a sample in place of
        // gathering bounced light, and finds caustics along it in place of
        // the photon map.
    BOOL        bPath = oScene.GetSettings().IsPathTracing() && ! bGather;

    if ( bPath )
        PathBounce( oScene, oRay, oIntersect, oNormal, oReturn );
    else if ( oRay.GetBounce() < oScene.GetSettings().GetIndirectBounces() )
        IndirectShade( oScene, oRay, oIntersect, oNormal, oReturn );

    if ( ! bPath && oScene.GetCaustics().Size() > 0 )
        CausticShade( oScene, oRay, oIntersect, oNormal, oReturn );

        // Do the intersection/shadings that do NOT require light
        // i.e. reflections, transparency, etc.

        // A glowing object that lights the scene has already lit the surface
        // a gathering ray left from, directly: its glow isn't gathered again.
    BOOL        bGlowGathered = bGather && ( GlowSamples() == 0 );
        // So too on a path, for one that left a matte surface; ambient, the
        // stand-in for light bounced between surfaces, is left out of a path.
    BOOL        bGlowSkipped = bPath && oRay.IsPathDiffuse() && ( GlowSamples() > 0 );

    nMaterial = 0;
    while ( nMaterial < oMaterials.GetSize() )
    {
        pMaterial = oMaterials[ nMaterial ];
        if ( oMaterials.InfluenceAt( nMaterial, oInfluenceAt ) != 0.0 && ( ! bGather || ( bGlowGathered && pMaterial->Glows() ) ) &&
             ! ( bPath && ( pMaterial->StandsInForBounces() || ( bGlowSkipped && pMaterial->Glows() ) ) ) )
        {
                // The ray's influence on its pixel, scaled by this material's
                // share: a reflected or refracted ray made from it carries that
                // on, so depthThreshold can stop rays that no longer matter.
                // (The color is scaled by the material's influence here, once;
                // it is not scaled by the ray's influence as well, which would
                // count it again at every bounce.)
            CRay    oMaterialRay( oRay );
            CVector oMaterialNormal( oNormal );
            CVector oPoint( oIntersect );

            oMaterialRay.SetInfluence( oRay.GetInfluence() * ABS( oMaterials.InfluenceAt( nMaterial, oInfluenceAt ) ) );
                // A ray a mirror or glass sends on, however the material
                // makes it, didn't leave a matte surface: what it meets counts.
            oMaterialRay.EndPathDiffuse();
            oColor = pMaterial->GetColor( oScene, oMaterialRay, oPoint, oMaterialNormal, this );
            oReturn = oReturn + ( oColor * oMaterials.InfluenceAt( nMaterial, oInfluenceAt ) );
        }
        nMaterial++;
    }

    return oReturn;
}

void CObjects::PointLightShade( CScene &oScene, CRay &oRay, CVector &oIntersect, CVector &oNormal, CLight *pLight,
                                CColor &oReturn )
{
    CMaterialList  &oMaterials = ShadingMaterials( oRay );
        // Where a material's influence is read, if a texture drives it.
    CMapPoint       oInfluenceAt( oIntersect, this );
    BOOL            bGather = oRay.IsGather();
    CVector         oToLight( pLight->ToLight( oIntersect ) );
    CColor          oBlack( 0, 0, 0 );

        // A light that can add nothing here (behind every material that
        // takes light, or outside a spot light's cone) casts no shadow ray:
        // the image is the same without it.
    if ( ! LitFromAny( oRay, oToLight, oIntersect, oNormal ) )
        return;

    CColor          oLight( pLight->ShadeAt( oIntersect, oToLight ) );

    if ( oLight == oBlack )
        return;

    CRay            oLightRay;

    oLightRay.CreateRay( oToLight, oIntersect, 1.0, -1, -1 );
    oScene.CountRay( pLight->ShadowRayKind() );
    if ( oScene.Intersect( oLightRay, this ) )
        return;
        // The light, through any haze, is the same for every material.
    if ( oScene.HasAtmosphere() )
        oLight = oLight * oScene.LightThrough( oIntersect, oToLight );
    for ( int nMaterial = 0; nMaterial < oMaterials.GetSize(); nMaterial++ )
    {
        CMaterial  *pMaterial = oMaterials[ nMaterial ];

        if ( oMaterials.InfluenceAt( nMaterial, oInfluenceAt ) != 0.0 && ( ! bGather || pMaterial->LitBySky() ) )
        {
                // Each material gets its own copies: materials adjust the
                // normal and light vector (normalizing them, turning the
                // normal toward the viewer), and those changes must not reach
                // the next material, the next light, or the object (a plane's
                // normal is its own member).
            CVector oMaterialNormal( oNormal );
            CVector oMaterialToLight( oToLight );
            CVector oPoint( oIntersect );
            CColor  oColor = pMaterial->GetColor( oScene, oRay, oLight, oMaterialToLight, oPoint, oMaterialNormal, this );

            oReturn = oReturn + ( oColor * oMaterials.InfluenceAt( nMaterial, oInfluenceAt ) );
        }
    }
}

namespace
{
        // One light or glowing object a point may be shaded from, and how
        // much it is likely to add there.
    struct SEmitter
    {
        CLight     *pLight;
        int         nLight;
        CObjects   *pGlowing;
        int         nGlowing;
        FLT         nWeight;
    };

    FLT Brightness( CColor oColor )
    {
        return ( 0.2126 * ABS( oColor.GetR() ) ) + ( 0.7152 * ABS( oColor.GetG() ) ) + ( 0.0722 * ABS( oColor.GetB() ) );
    }

        // The cosine between the unit oUp and oTo (not 0 length).
    FLT CosineTo( CVector &oUp, const CVector &oTo )
    {
        CVector oUnit( oTo );

        oUnit.Normalize();
        return oUp.Dot( oUnit );
    }
}

void CObjects::PickedLightShade( CScene &oScene, CRay &oRay, CVector &oIntersect, CVector &oNormal, int nPicks, CColor &oReturn )
{
        // A share of every pick goes evenly to every light, whatever its
        // guess, so one the guess misses (lit only near an area light's edge,
        // or through a filter) still gets picked now and then: the light
        // stays the same on average however rough the guesses are.
    const FLT   nEven = 0.1;
    std::vector<SEmitter> aoEmitters;
    CVector     oUp( oNormal );
    CVector     oView( oIntersect.GetX() - oRay.GetX(), oIntersect.GetY() - oRay.GetY(), oIntersect.GetZ() - oRay.GetZ() );
    CColor      oBlack( 0, 0, 0 );
    FLT         nTotal = 0.0;

    oUp.Normalize();
    if ( oUp.Dot( oView ) > 0.0 )
        oUp = oUp * -1.0;
    aoEmitters.reserve( (size_t)oScene.GetLightCount() + oScene.GetGlowing().size() );

        // The guesses: the light each gives, unshadowed, toward its middle,
        // times the cosine there. A point or spot light or the sun that can
        // add nothing (see PointLightShade) is left out, as it adds nothing.
    for ( int nLight = 0; nLight < oScene.GetLightCount(); nLight++ )
    {
        CLight     *pLight = oScene.GetLight( nLight );
        CVector     oToLight( pLight->ToLight( oIntersect ) );
        SEmitter    oEmitter = { pLight, nLight, NULL, -1, 0.0 };

        if ( pLight->GetSampleCount() == 0 && ! LitFromAny( oRay, oToLight, oIntersect, oNormal ) )
            continue;
        if ( oToLight.Magnitude() > 0.0 )
        {
            CColor  oLight( pLight->ShadeAt( oIntersect, oToLight ) );

            if ( pLight->GetSampleCount() == 0 && oLight == oBlack )
                continue;
            oEmitter.nWeight = Brightness( oLight ) * (std::max)( CosineTo( oUp, oToLight ), (FLT)0.0 );
        }
        if ( ! ( oEmitter.nWeight >= 0.0 ) || oEmitter.nWeight > 1.0e30 )
            oEmitter.nWeight = 0.0;
        nTotal += oEmitter.nWeight;
        aoEmitters.push_back( oEmitter );
    }

        // Glowing objects: their glow times the solid angle they fill over
        // pi, times the cosine toward their middle.
    const std::vector<int> &anGlowing = oScene.GetGlowing();

    for ( size_t nGlowing = 0; nGlowing < anGlowing.size(); nGlowing++ )
    {
        CObjects   *pGlowing = oScene.GetObjectAt( anGlowing[ nGlowing ] );

        if ( pGlowing == NULL || pGlowing == this || MeshFaceOf( pGlowing ) >= 0 || pGlowing->GlowSamples() == 0 )
            continue;

        SEmitter    oEmitter = { NULL, -1, pGlowing, (int)nGlowing, 0.0 };
        CVector     oFrom( oIntersect );
        CVector     oAim;
        FLT         nSolid;
        FLT         nReach;

        if ( pGlowing->AimAt( oFrom, 0.5, 0.5, oAim, nSolid, nReach ) )
        {
            CColor  oGlow( 0, 0, 0 );

            for ( int nMaterial = 0; nMaterial < pGlowing->m_oMaterials.GetSize(); nMaterial++ )
                oGlow = oGlow + pGlowing->m_oMaterials[ nMaterial ]->GlowEstimate();

            FLT     nCos = ( nSolid >= 4.0 * PI ) ? 1.0 : (std::max)( CosineTo( oUp, oAim ), (FLT)0.0 );

            oEmitter.nWeight = Brightness( oGlow ) * ( nSolid / PI ) * nCos;
        }
        if ( ! ( oEmitter.nWeight >= 0.0 ) || oEmitter.nWeight > 1.0e30 )
            oEmitter.nWeight = 0.0;
        nTotal += oEmitter.nWeight;
        aoEmitters.push_back( oEmitter );
    }

    int     nCount = (int)aoEmitters.size();

    if ( nCount == 0 )
        return;

        // No more of them than picks: every one, as the "all" method does.
    if ( nCount <= nPicks )
    {
        for ( int nEmitter = 0; nEmitter < nCount; nEmitter++ )
        {
            SEmitter &oEmitter = aoEmitters[ nEmitter ];

            if ( oEmitter.pLight == NULL )
                GlowShade( oScene, oRay, oIntersect, oNormal, oEmitter.pGlowing, oEmitter.nGlowing, oReturn );
            else if ( oEmitter.pLight->GetSampleCount() > 0 )
                AreaLightShade( oScene, oRay, oIntersect, oNormal, oEmitter.pLight, oEmitter.nLight, oReturn );
            else
                PointLightShade( oScene, oRay, oIntersect, oNormal, oEmitter.pLight, oReturn );
        }
        return;
    }

        // Each one's chance of being picked.
    for ( int nEmitter = 0; nEmitter < nCount; nEmitter++ )
    {
        SEmitter &oEmitter = aoEmitters[ nEmitter ];

        if ( nTotal > 0.0 )
            oEmitter.nWeight = ( ( 1.0 - nEven ) * ( oEmitter.nWeight / nTotal ) ) + ( nEven / (FLT)nCount );
        else
            oEmitter.nWeight = 1.0 / (FLT)nCount;
    }

    FLT     nFirstU;
    FLT     nFirstV;
    std::vector<int> anPicked( (size_t)nCount, 0 );

        // The picks, by the chance of each. One picked twice is shaded once
        // and counted twice: its light here doesn't depend on the pick.
    oRay.SamplePoint( (uint64_t)RaySampling::PURPOSE_PICK, nFirstU, nFirstV );
    for ( int nPick = 0; nPick < nPicks; nPick++ )
    {
        FLT     nU;
        FLT     nV;
        int     nChosen = nCount - 1;
        FLT     nSum = 0.0;

        RaySampling::Spread( nFirstU, nFirstV, nPick, nU, nV );
        (void)nV;
        for ( int nEmitter = 0; nEmitter < nCount - 1; nEmitter++ )
        {
            nSum += aoEmitters[ nEmitter ].nWeight;
            if ( nU < nSum )
            {
                nChosen = nEmitter;
                break;
            }
        }
        anPicked[ nChosen ]++;
    }
    for ( int nEmitter = 0; nEmitter < nCount; nEmitter++ )
    {
        if ( anPicked[ nEmitter ] == 0 )
            continue;

        SEmitter   &oEmitter = aoEmitters[ nEmitter ];
        CColor      oAdded( 0, 0, 0 );

        if ( oEmitter.pLight == NULL )
            GlowShade( oScene, oRay, oIntersect, oNormal, oEmitter.pGlowing, oEmitter.nGlowing, oAdded );
        else if ( oEmitter.pLight->GetSampleCount() > 0 )
            AreaLightShade( oScene, oRay, oIntersect, oNormal, oEmitter.pLight, oEmitter.nLight, oAdded );
        else
            PointLightShade( oScene, oRay, oIntersect, oNormal, oEmitter.pLight, oAdded );
        oReturn = oReturn + ( oAdded * ( (FLT)anPicked[ nEmitter ] / ( (FLT)nPicks * oEmitter.nWeight ) ) );
    }
}

BOOL CObjects::LitFromAny( CRay &oRay, const CVector &oToLight, CVector &oIntersect, CVector &oNormal )
{
    CMaterialList  &oMaterials = ShadingMaterials( oRay );
    CMapPoint       oInfluenceAt( oIntersect, this );

    for ( int nMaterial = 0; nMaterial < oMaterials.GetSize(); nMaterial++ )
    {
        if ( oMaterials.InfluenceAt( nMaterial, oInfluenceAt ) == 0.0 )
            continue;
        if ( oRay.IsGather() && ! oMaterials[ nMaterial ]->LitBySky() )
            continue;
        if ( oMaterials[ nMaterial ]->LitFrom( oRay, oToLight, oIntersect, oNormal ) )
            return TRUE;
    }
    return FALSE;
}

    // How many points of an area light or glowing object a point is lit
    // from: its samples, but one along a path past its first bounce (the
    // path integrator), where the pixel's many paths share the work.
static inline int PathLightSamples( const CRay &oRay, int nSamples )
{
    return ( oRay.IsPathDiffuse() && nSamples > 1 ) ? 1 : nSamples;
}

void CObjects::AreaLightShade( CScene &oScene, CRay &oRay, CVector &oIntersect, CVector &oNormal, CLight *pLight, int nLight,
                               CColor &oReturn )
{
    CMaterialList  &oMaterials = ShadingMaterials( oRay );
        // Where a material's influence is read, if a texture drives it.
    CMapPoint       oInfluenceAt( oIntersect, this );
        // An area light is shaded from several of its points, each with its
        // own shadow ray and an even share of its light. The points spread
        // from the one the ray's sample point picks, so over a pixel's rays
        // they cover the light evenly.
    int     nSamples = PathLightSamples( oRay, pLight->GetSampleCount() );
    FLT     nShare = 1.0 / (FLT)nSamples;
    FLT     nFirstU;
    FLT     nFirstV;

    oRay.SamplePoint( (uint64_t)RaySampling::PURPOSE_LIGHT + (uint64_t)nLight, nFirstU, nFirstV );

    for ( int nSample = 0; nSample < nSamples; nSample++ )
    {
        FLT     nU;
        FLT     nV;
        CVector oPoint;
        CVector oFrom( oIntersect );
        CRay    oLightRay;

        RaySampling::Spread( nFirstU, nFirstV, nSample, nU, nV );
        if ( ! pLight->SampleAt( oFrom, nU, nV, oPoint ) )
            continue;

        CVector oToLight( oPoint - oIntersect );

            // A sample that can add nothing here casts no shadow ray.
        if ( ! LitFromAny( oRay, oToLight, oIntersect, oNormal ) )
            continue;

        CColor  oShade( pLight->ShadeAt( oIntersect, oToLight ) );

        if ( oShade.GetR() == 0.0 && oShade.GetG() == 0.0 && oShade.GetB() == 0.0 )
            continue;
        oLightRay.CreateRay( oToLight, oIntersect, 1.0, -1, -1 );
        oScene.CountRay( pLight->ShadowRayKind() );
        if ( oScene.Intersect( oLightRay, this ) )
            continue;

        CColor  oLight( oShade * nShare );

        if ( oScene.HasAtmosphere() )
            oLight = oLight * oScene.LightThrough( oIntersect, oToLight );

        for ( int nMaterial = 0; nMaterial < oMaterials.GetSize(); nMaterial++ )
        {
            if ( oMaterials.InfluenceAt( nMaterial, oInfluenceAt ) == 0.0 )
                continue;
            if ( oRay.IsGather() && ! oMaterials[ nMaterial ]->LitBySky() )
                continue;

            CVector oMaterialNormal( oNormal );
            CVector oMaterialToLight( oToLight );
            CVector oMaterialPoint( oIntersect );
            CColor  oColor = oMaterials[ nMaterial ]->GetColor( oScene, oRay, oLight, oMaterialToLight, oMaterialPoint,
                                                                  oMaterialNormal, this );

            oReturn = oReturn + ( oColor * oMaterials.InfluenceAt( nMaterial, oInfluenceAt ) );
        }
    }
}

int CObjects::GlowSamples( void )
{
    return GlowSamplesOf( m_oMaterials );
}

int CObjects::GlowSamplesOf( CMaterialList &oMaterials )
{
    int     nSamples = 0;
    CVector oMinimum;
    CVector oMaximum;

    for ( int nMaterial = 0; nMaterial < oMaterials.GetSize(); nMaterial++ )
    {
        int nAsked = oMaterials[ nMaterial ]->LightSamples();

        if ( nAsked > nSamples )
            nSamples = nAsked;
    }
        // Only a bounded object can be aimed at: an infinite plane's glow
        // lights the scene through bounced light alone.
    if ( nSamples > 0 && ! GetBounds( oMinimum, oMaximum ) )
        return 0;
    return nSamples;
}

BOOL CObjects::AimAtBall( const CVector &oFrom, const CVector &oCenter, FLT nRadius, FLT nU, FLT nV,
                          CVector &oDirection, FLT &nWeight, FLT &nReach )
{
    CVector oCenterAt( oCenter );
    CVector oFromAt( oFrom );
    CVector oTo( oCenterAt - oFromAt );
    FLT     nDistance = oTo.Magnitude();

    nReach = ( ( nDistance + nRadius ) * 1.0001 ) + 1e-9;
    if ( nDistance <= nRadius * 1.000001 )
    {
            // Inside it: every direction.
        oDirection = RaySampling::Cone( CVector( 0.0, 1.0, 0.0 ), 2.0, nU, nV );
        nWeight = 4.0 * PI;
        return TRUE;
    }

    FLT     nSin = nRadius / nDistance;
    FLT     nCos = SQRT( 1.0 - ( nSin * nSin ) );
    FLT     nSpan = ( nSin * nSin ) / ( 1.0 + nCos );     // 1 - cos, without the loss of a small difference
    CVector oAxis( oTo * ( 1.0 / nDistance ) );

    oDirection = RaySampling::Cone( oAxis, nSpan, nU, nV );
    nWeight = 2.0 * PI * nSpan;
    return TRUE;
}

BOOL CObjects::AimAt( const CVector &oFrom, FLT nU, FLT nV, CVector &oDirection, FLT &nWeight, FLT &nReach )
{
    CVector oMinimum;
    CVector oMaximum;

    if ( ! GetBounds( oMinimum, oMaximum ) )
        return FALSE;

    CVector oSum( oMinimum + oMaximum );
    CVector oSpan( oMaximum - oMinimum );

    return AimAtBall( oFrom, oSum * 0.5, oSpan.Magnitude() * 0.5, nU, nV, oDirection, nWeight, nReach );
}

void CObjects::GlowShade( CScene &oScene, CRay &oRay, CVector &oIntersect, CVector &oNormal, CObjects *pGlowing, int nGlowing,
                          CColor &oReturn )
{
    CMaterialList  &oMaterials = ShadingMaterials( oRay );
        // Where a material's influence is read, if a texture drives it.
    CMapPoint       oInfluenceAt( oIntersect, this );
    BOOL            bLit = FALSE;

        // Only materials that light shades need its rays.
    for ( int nMaterial = 0; nMaterial < oMaterials.GetSize() && ! bLit; nMaterial++ )
        bLit = ( oMaterials.InfluenceAt( nMaterial, oInfluenceAt ) != 0.0 && ( ! oRay.IsGather() || oMaterials[ nMaterial ]->LitBySky() ) );
    if ( ! bLit )
        return;

        // A glowing object is shaded from nSamples directions toward it,
        // each with its own shadow ray, that find what its surface glows
        // there. A direction standing for solid angle w that meets glow L
        // gives a light of L w / pi, shared among the samples: the light a
        // patch of the sky that bright would give.
    int     nSamples = PathLightSamples( oRay, pGlowing->GlowSamples() );
    FLT     nFirstU;
    FLT     nFirstV;
    CVector oUp( oNormal );
    CVector oView( oIntersect.GetX() - oRay.GetX(), oIntersect.GetY() - oRay.GetY(), oIntersect.GetZ() - oRay.GetZ() );

    oUp.Normalize();
    if ( oUp.Dot( oView ) > 0.0 )
        oUp = oUp * -1.0;
    oRay.SamplePoint( (uint64_t)RaySampling::PURPOSE_GLOW + (uint64_t)nGlowing, nFirstU, nFirstV );

    for ( int nSample = 0; nSample < nSamples; nSample++ )
    {
        FLT     nU;
        FLT     nV;
        FLT     nWeight;
        FLT     nReach;
        CVector oDirection;
        CVector oFrom( oIntersect );

        RaySampling::Spread( nFirstU, nFirstV, nSample, nU, nV );
        if ( ! pGlowing->AimAt( oFrom, nU, nV, oDirection, nWeight, nReach ) )
            continue;
            // Behind the surface: nothing it shades is lit from there.
        if ( oDirection.Dot( oUp ) <= 0.0 )
            continue;

        CVector     oReach( oDirection * nReach );
        CRay        oLightRay;
        CVector     oHit;

        oLightRay.CreateRay( oReach, oIntersect, 1.0, -1, -1 );
        oScene.CountRay( CRayCounts::SHADOW_GLOW );

        CObjects   *pHit = oScene.ClosestHit( oLightRay, oHit, this );

        if ( pHit != pGlowing )
            continue;
        nWeight = pGlowing->AimWeight( oLightRay, oIntersect, oDirection, oHit, nWeight );
        if ( ! ( nWeight > 0.0 ) )
            continue;

        CColor  oGlow( oScene.GlowAt( oLightRay, pHit, oHit ) );

        if ( oGlow.GetR() == 0.0 && oGlow.GetG() == 0.0 && oGlow.GetB() == 0.0 )
            continue;

        CVector oToLight( oHit - oIntersect );
        CColor  oLight( oGlow * ( nWeight / ( PI * (FLT)nSamples ) ) );

        if ( oScene.HasAtmosphere() )
            oLight = oLight * oScene.LightThrough( oIntersect, oToLight );

        for ( int nMaterial = 0; nMaterial < oMaterials.GetSize(); nMaterial++ )
        {
            if ( oMaterials.InfluenceAt( nMaterial, oInfluenceAt ) == 0.0 )
                continue;
            if ( oRay.IsGather() && ! oMaterials[ nMaterial ]->LitBySky() )
                continue;

            CVector oMaterialNormal( oNormal );
            CVector oMaterialToLight( oToLight );
            CVector oMaterialPoint( oIntersect );
            CColor  oColor = oMaterials[ nMaterial ]->GetColor( oScene, oRay, oLight, oMaterialToLight, oMaterialPoint,
                                                                  oMaterialNormal, this );

            oReturn = oReturn + ( oColor * oMaterials.InfluenceAt( nMaterial, oInfluenceAt ) );
        }
    }
}

void CObjects::EnvironmentShade( CScene &oScene, CRay &oRay, CVector &oIntersect, CVector &oNormal,
                                 const CEnvironment &oEnvironment, CColor &oReturn )
{
    CMaterialList  &oMaterials = ShadingMaterials( oRay );
        // Where a material's influence is read, if a texture drives it.
    CMapPoint       oInfluenceAt( oIntersect, this );
        // The sky's light for the way the surface faces (worked out once,
        // smooth), scaled by the share of the sky the point can see: that
        // many shadow rays toward it, spread by the cosine over the half on
        // the side the ray came from. It goes to the diffuse materials as a
        // light straight along the normal.
    int     nSamples = PathLightSamples( oRay, oEnvironment.GetSamples() );
    int     nOpen = 0;
    FLT     nFirstU;
    FLT     nFirstV;
    CVector oUp( oNormal );
    CVector oView( oIntersect.GetX() - oRay.GetX(), oIntersect.GetY() - oRay.GetY(), oIntersect.GetZ() - oRay.GetZ() );
    CVector oFirst;
    CVector oSecond;

    BOOL    bLit = FALSE;

        // Only the materials the sky lights need its rays: a mirror or glass
        // casts none.
    for ( int nMaterial = 0; nMaterial < oMaterials.GetSize() && ! bLit; nMaterial++ )
        bLit = ( oMaterials.InfluenceAt( nMaterial, oInfluenceAt ) != 0.0 && oMaterials[ nMaterial ]->LitBySky() );
    if ( ! bLit )
        return;

    oUp.Normalize();
    if ( oUp.Dot( oView ) > 0.0 )
        oUp = oUp * -1.0;
    RaySampling::Basis( oUp, oFirst, oSecond );
    oRay.SamplePoint( (uint64_t)RaySampling::PURPOSE_ENVIRONMENT, nFirstU, nFirstV );

    for ( int nSample = 0; nSample < nSamples; nSample++ )
    {
        FLT     nU;
        FLT     nV;
        FLT     nX;
        FLT     nY;

        RaySampling::Spread( nFirstU, nFirstV, nSample, nU, nV );
        RaySampling::ConcentricDisc( nU, nV, nX, nY );

        FLT     nRest = 1.0 - ( nX * nX ) - ( nY * nY );
        FLT     nUp = ( nRest > 0.0 ) ? SQRT( nRest ) : 0.0;
        CVector oAcross1( oFirst * nX );
        CVector oAcross2( oSecond * nY );
        CVector oAlong( oUp * nUp );
        CVector oPartway( oAcross1 + oAcross2 );
        CVector oDirection( oPartway + oAlong );
        CVector oToSky( oDirection * RAY_FAR_AWAY );
        CRay    oSkyRay;

        oSkyRay.CreateRay( oToSky, oIntersect, 1.0, -1, -1 );
        oScene.CountRay( CRayCounts::SHADOW_SKY );
        if ( ! oScene.Intersect( oSkyRay, this ) )
            nOpen++;
    }
    if ( nOpen == 0 )
        return;

    CColor  oSky( oEnvironment.IrradianceIn( oUp ) );
    CColor  oLight( oSky * ( (FLT)nOpen / (FLT)nSamples ) );

    for ( int nMaterial = 0; nMaterial < oMaterials.GetSize(); nMaterial++ )
    {
        if ( oMaterials.InfluenceAt( nMaterial, oInfluenceAt ) == 0.0 || ! oMaterials[ nMaterial ]->LitBySky() )
            continue;

        CVector oMaterialNormal( oNormal );
        CVector oMaterialToLight( oUp );
        CVector oMaterialPoint( oIntersect );
        CColor  oColor = oMaterials[ nMaterial ]->GetColor( oScene, oRay, oLight, oMaterialToLight, oMaterialPoint,
                                                              oMaterialNormal, this );

        oReturn = oReturn + ( oColor * oMaterials.InfluenceAt( nMaterial, oInfluenceAt ) );
    }
}

BOOL CObjects::GatherAlong( CScene &oScene, CRay &oRay, CVector &oFrom, CVector &oUp, CVector &oDirection, FLT nLength,
                            uint64_t nBranch, CObjects *pTarget, CColor &oBounced )
{
    CSettings  &oSettings = oScene.GetSettings();
    CVector     oReach( oDirection * nLength );
    CVector     oHit;
    CRay        oGather;

        // The ray reaches nLength at most: CreateRay keeps hits within the
        // length of its vector.
    oGather.CreateRay( oReach, oFrom, oRay.GetInfluence(), oRay.GetPixelX(), oRay.GetPixelY() );
    oGather.InheritSample( oRay, (uint64_t)RaySampling::PURPOSE_INDIRECT + nBranch );
    oGather.CopySampleIndex( oRay );
    oGather.SetDepth( oRay.GetDepth() );
    oGather.SetGather( oRay.GetBounce() + 1 );
    oGather.Increment();
    if ( oGather.GetDepth() > oSettings.GetMaximumDepth() )
        return FALSE;

    oScene.CountRay( CRayCounts::INDIRECT );

    CObjects   *pHit = oScene.ClosestHit( oGather, oHit, this );

        // The scene skips the object the ray leaves, but a closed one (a
        // sphere, a box) can light itself from inside: try it alone, from
        // just off the surface.
    if ( pHit != this && IsClosed() && ( pTarget == NULL || pTarget == this ) )
    {
        FLT     nScale = 1.0 + ABS( oFrom.GetX() ) + ABS( oFrom.GetY() ) + ABS( oFrom.GetZ() );
        CVector oNudge( oUp * ( 1e-7 * nScale ) );
        CVector oNudged( oFrom + oNudge );
        CRay    oSelf( oGather );
        CVector oSelfHit;

        oSelf.CreateRay( oReach, oNudged, oRay.GetInfluence(), oRay.GetPixelX(), oRay.GetPixelY() );
        if ( Intersect( oSelf, oSelfHit ) )
        {
            CVector oToSelf( oSelfHit - oFrom );
            CVector oToOther( oHit - oFrom );

            if ( pHit == NULL || oToSelf.Magnitude() < oToOther.Magnitude() )
            {
                pHit = this;
                oHit = oSelfHit;
            }
        }
    }
        // Light from a direction counts once, for the object the ray meets
        // first: a ray aimed at one object that meets another on the way
        // is that one's light, gathered when it is aimed at.
    if ( pHit == NULL || ( pTarget && pHit != pTarget ) )
        return FALSE;

    oBounced = pHit->Shade( oScene, oGather, oHit );

    if ( oScene.HasAtmosphere() )
    {
        CVector oPath( oHit - oFrom );

        oBounced = oScene.ThroughAir( oBounced, oFrom, oDirection, oPath.Magnitude() );
    }
    oBounced = oScene.GetCamera().ClampSample( oBounced );
    return TRUE;
}

    // A direction about the unit vector oUp from the point (nU, nV) of the
    // unit square, spread by the cosine (Malley's method: the concentric
    // disc lifted onto the half sphere).
static CVector CosineDirection( CVector &oUp, CVector &oFirst, CVector &oSecond, FLT nU, FLT nV )
{
    FLT     nX;
    FLT     nY;

    RaySampling::ConcentricDisc( nU, nV, nX, nY );

    FLT     nRest = 1.0 - ( nX * nX ) - ( nY * nY );
    FLT     nAlongUp = ( nRest > 0.0 ) ? SQRT( nRest ) : 0.0;
    CVector oAcross1( oFirst * nX );
    CVector oAcross2( oSecond * nY );
    CVector oAlong( oUp * nAlongUp );
    CVector oPartway( oAcross1 + oAcross2 );

    return oPartway + oAlong;
}

void CObjects::PathBounce( CScene &oScene, CRay &oRay, CVector &oIntersect, CVector &oNormal, CColor &oReturn )
{
    CMaterialList  &oMaterials = ShadingMaterials( oRay );
    CMapPoint       oInfluenceAt( oIntersect, this );
    CSettings      &oSettings = oScene.GetSettings();
    int             nBounce = oRay.GetBounce();
    BOOL            bDiffuse = FALSE;
    FLT             anAlbedo[ 3 ] = { 0.0, 0.0, 0.0 };

    if ( nBounce >= oSettings.GetPathBounces() )
        return;
    for ( int nMaterial = 0; nMaterial < oMaterials.GetSize(); nMaterial++ )
    {
        FLT nInfluence = oMaterials.InfluenceAt( nMaterial, oInfluenceAt );

        if ( nInfluence == 0.0 || ! oMaterials[ nMaterial ]->LitBySky() )
            continue;

        CVector oPoint( oIntersect );
        CColor  oAlbedo( oMaterials[ nMaterial ]->AlbedoAt( oPoint, this ) );

        bDiffuse = TRUE;
        anAlbedo[ 0 ] += ABS( oAlbedo.GetR() * nInfluence );
        anAlbedo[ 1 ] += ABS( oAlbedo.GetG() * nInfluence );
        anAlbedo[ 2 ] += ABS( oAlbedo.GetB() * nInfluence );
    }
    if ( ! bDiffuse )
        return;

        // Russian roulette: past the first bounces a path goes on with a
        // chance of the surface's brightest albedo (at least 1 in 20, at
        // most certain), and what it brings back is divided by that chance,
        // so the light is the same on average.
    FLT nCarry = 1.0;

    if ( nBounce >= oSettings.GetPathRoulette() )
    {
        FLT nGoOn = (std::max)( anAlbedo[ 0 ], (std::max)( anAlbedo[ 1 ], anAlbedo[ 2 ] ) );
        FLT nU;
        FLT nV;

        nGoOn = ( nGoOn > 1.0 ) ? 1.0 : ( nGoOn < 0.05 ) ? 0.05 : nGoOn;
        oRay.SamplePoint( (uint64_t)RaySampling::PURPOSE_ROULETTE, nU, nV );
        (void)nV;
        if ( nU >= nGoOn )
            return;
        nCarry = 1.0 / nGoOn;
    }

    CVector oUp( oNormal );
    CVector oView( oIntersect.GetX() - oRay.GetX(), oIntersect.GetY() - oRay.GetY(), oIntersect.GetZ() - oRay.GetZ() );
    CVector oFirst;
    CVector oSecond;
    FLT     nU;
    FLT     nV;

    oUp.Normalize();
    if ( oUp.Dot( oView ) > 0.0 )
        oUp = oUp * -1.0;
    RaySampling::Basis( oUp, oFirst, oSecond );
    oRay.SamplePoint( (uint64_t)RaySampling::PURPOSE_PATH, nU, nV );

    CVector oDirection( CosineDirection( oUp, oFirst, oSecond, nU, nV ) );
    FLT     nCos = oDirection.Dot( oUp );

    if ( ! ( nCos > 1e-9 ) )
        return;

        // A closed object (a sphere, a box) may light itself from inside:
        // the ray starts just off the surface and may meet it again.
        // Anything else leaves itself out (a mesh only the face it leaves).
    CVector     oFrom( oIntersect );
    CObjects   *pDeny = this;

    if ( IsClosed() )
    {
        FLT     nScale = 1.0 + ABS( oFrom.GetX() ) + ABS( oFrom.GetY() ) + ABS( oFrom.GetZ() );
        CVector oNudge( oUp * ( 1e-7 * nScale ) );

        oFrom = oFrom + oNudge;
        pDeny = NULL;
    }

    CRay    oPath;
    CColor  oIncoming( 0, 0, 0 );

    oPath.CreateRay( oDirection, oFrom, oRay.GetInfluence(), oRay.GetPixelX(), oRay.GetPixelY() );
    oPath.InheritSample( oRay, (uint64_t)RaySampling::PURPOSE_PATH );
    oPath.SetT( 1e100 );
    oPath.SetDepth( oRay.GetDepth() );
    oPath.SetPathDiffuse( nBounce + 1 );
    oScene.TraceRay( oPath, oIncoming, pDeny, CRayCounts::INDIRECT );

        // Sampled by the cosine, the incoming light E = integral of L cos
        // comes out as pi L: a diffuse surface sends back E / pi = L. Ray's
        // materials take a light as what lights them along its direction
        // and apply the cosine themselves, so they are given L / cos.
    CColor  oLight( oIncoming * ( nCarry / nCos ) );

    for ( int nMaterial = 0; nMaterial < oMaterials.GetSize(); nMaterial++ )
    {
        FLT nInfluence = oMaterials.InfluenceAt( nMaterial, oInfluenceAt );

        if ( nInfluence == 0.0 || ! oMaterials[ nMaterial ]->LitBySky() )
            continue;

        CVector oMaterialNormal( oNormal );
        CVector oMaterialToLight( oDirection );
        CVector oMaterialPoint( oIntersect );
        CColor  oColor = oMaterials[ nMaterial ]->GetColor( oScene, oRay, oLight, oMaterialToLight, oMaterialPoint,
                                                              oMaterialNormal, this );

        oReturn = oReturn + ( oColor * nInfluence );
    }
}

void CObjects::IndirectShade( CScene &oScene, CRay &oRay, CVector &oIntersect, CVector &oNormal, CColor &oReturn )
{
    CMaterialList  &oMaterials = ShadingMaterials( oRay );
        // Where a material's influence is read, if a texture drives it.
    CMapPoint       oInfluenceAt( oIntersect, this );
    BOOL            bDiffuse = FALSE;

    for ( int nMaterial = 0; nMaterial < oMaterials.GetSize() && ! bDiffuse; nMaterial++ )
        bDiffuse = ( oMaterials.InfluenceAt( nMaterial, oInfluenceAt ) != 0.0 && oMaterials[ nMaterial ]->LitBySky() );
    if ( ! bDiffuse )
        return;

    CSettings  &oSettings = oScene.GetSettings();
    int         nSamples = ( oRay.GetBounce() == 0 ) ? oSettings.GetIndirectSamples() : 1;
    FLT         nDistance = oSettings.GetIndirectDistance();
    CVector     oUp( oNormal );
    CVector     oRayDirection( oRay.GetI(), oRay.GetJ(), oRay.GetK() );
    CVector     oView( oIntersect.GetX() - oRay.GetX(), oIntersect.GetY() - oRay.GetY(), oIntersect.GetZ() - oRay.GetZ() );
    CVector     oFirst;
    CVector     oSecond;
        // The light reaching the point from around it, as the integral of
        // the light arriving from each direction times the cosine there.
    CColor      oIncoming( 0, 0, 0 );

    if ( nSamples < 1 )
        return;
    oUp.Normalize();
        // Whether the ray reached the surface from inside the object.
    BOOL        bFromInside = ( oUp.Dot( oRayDirection ) > 0.0 );

    if ( oUp.Dot( oView ) > 0.0 )
        oUp = oUp * -1.0;
    RaySampling::Basis( oUp, oFirst, oSecond );

    if ( oSettings.GetIndirectMethod() == CSettings::INDIRECT_HEMISPHERE )
    {
            // Gathering over the whole half above the point: rays spread by
            // the cosine, each reaching nDistance, from the ray's sample
            // point, so a stratified sampler covers the half evenly over a
            // pixel's rays. Each one's light counts pi / n.
        FLT nFirstU;
        FLT nFirstV;

        oRay.SamplePoint( (uint64_t)RaySampling::PURPOSE_INDIRECT, nFirstU, nFirstV );
        for ( int nSample = 0; nSample < nSamples; nSample++ )
        {
            FLT     nU;
            FLT     nV;
            CColor  oBounced;

            RaySampling::Spread( nFirstU, nFirstV, nSample, nU, nV );

            CVector oDirection( CosineDirection( oUp, oFirst, oSecond, nU, nV ) );

            if ( GatherAlong( oScene, oRay, oIntersect, oUp, oDirection, nDistance, (uint64_t)nSample, NULL, oBounced ) )
                oIncoming = oIncoming + ( oBounced * ( PI / (FLT)nSamples ) );
        }
    }
    else
    {
            // Aimed at the objects near the point, each treated as a light:
            // the objects whose bounds come within nDistance (by the scene's
            // tree), the "objects" setting's worth of them that cover the
            // most of the point's view, each gets nSamples rays aimed at it.
            // A ray counts only if that object is the first thing it meets,
            // so no direction counts twice, and each counts by the cosine at
            // the point and the share of the view it stands for, so the sum
            // is right whatever the number of rays.
        enum { AIM_CONE = 0, AIM_HALF = 1, AIM_DISC = 2, AIM_WIDE = 3 };
        struct STarget
        {
            int         nObject;            // -1: the object itself, from inside
            CObjects   *pObject;
            int         nAim;
            FLT         nSolidAngle;
            CVector     oCenter;            // cone: the bounding box's middle; disc: its center on the plane
            CVector     oNormal;            // disc: the plane's normal
            FLT         nRadius;            // cone and half: half the box's diagonal; disc: the disc's
            FLT         nCenterDistance;
            FLT         nReach;             // cone and half: far enough to get past the object
        };
        std::vector<int>        anNearby;
        std::vector<STarget>    aoTargets;
        CVector                 oAt( oIntersect );

        oScene.Nearby( oAt, nDistance, anNearby );
        for ( size_t nIndex = 0; nIndex < anNearby.size(); nIndex++ )
        {
            STarget     oTarget;
            CObjects   *pObject = oScene.GetObjectAt( anNearby[ nIndex ] );
            CVector     oMinimum;
            CVector     oMaximum;
            CVector     oPlanePoint;
            CVector     oPlaneNormal;

            if ( pObject == NULL || pObject == this )
                continue;
            oTarget.nObject = anNearby[ nIndex ];
            oTarget.pObject = pObject;
            if ( pObject->GetBounds( oMinimum, oMaximum ) )
            {
                    // The object's bounding box, not the sphere around it:
                    // a long object (a wall) has a sphere far bigger than
                    // itself, and every point inside that sphere would
                    // gather from it over the whole half above the point.
                CVector oSum( oMinimum + oMaximum );
                CVector oSpan( oMaximum - oMinimum );
                FLT     anLow[ 3 ] = { oMinimum.GetX(), oMinimum.GetY(), oMinimum.GetZ() };
                FLT     anHigh[ 3 ] = { oMaximum.GetX(), oMaximum.GetY(), oMaximum.GetZ() };
                FLT     anPoint[ 3 ] = { oAt.GetX(), oAt.GetY(), oAt.GetZ() };
                FLT     nRoom = 1e-6 * oSpan.Magnitude();
                BOOL    bInside = TRUE;

                for ( int nAxis = 0; nAxis < 3; nAxis++ )
                    bInside = bInside && anPoint[ nAxis ] >= anLow[ nAxis ] - nRoom && anPoint[ nAxis ] <= anHigh[ nAxis ] + nRoom;

                oTarget.oCenter = oSum * 0.5;
                oTarget.nRadius = oSpan.Magnitude() * 0.5;

                CVector oToCenter( oTarget.oCenter - oAt );

                oTarget.nCenterDistance = oToCenter.Magnitude();
                oTarget.nReach = oTarget.nCenterDistance + oTarget.nRadius;
                if ( ! bInside && oTarget.nCenterDistance > 0.0 )
                {
                        // The narrowest cone about the line to the box's
                        // middle that holds its eight corners; nothing to
                        // gather if every corner is below the horizon.
                    CVector oAxis( oToCenter * ( 1.0 / oTarget.nCenterDistance ) );
                    FLT     nCosLimit = 1.0;
                    FLT     nFarthest = 0.0;
                    BOOL    bAbove = FALSE;

                    for ( int nCorner = 0; nCorner < 8; nCorner++ )
                    {
                        CVector oCorner( ( nCorner & 1 ) ? anHigh[ 0 ] : anLow[ 0 ], ( nCorner & 2 ) ? anHigh[ 1 ] : anLow[ 1 ],
                                         ( nCorner & 4 ) ? anHigh[ 2 ] : anLow[ 2 ] );
                        CVector oToCorner( oCorner - oAt );
                        FLT     nLength = oToCorner.Magnitude();
                        FLT     nCos = ( nLength > 0.0 ) ? oAxis.Dot( oToCorner ) / nLength : -1.0;

                        nCosLimit = ( nCos < nCosLimit ) ? nCos : nCosLimit;
                        nFarthest = ( nLength > nFarthest ) ? nLength : nFarthest;
                        bAbove = bAbove || oUp.Dot( oToCorner ) > 0.0;
                    }
                    if ( ! bAbove )
                        continue;
                    oTarget.nReach = nFarthest;
                    if ( nCosLimit > 1e-6 )
                    {
                        oTarget.nAim = AIM_CONE;
                        oTarget.nSolidAngle = 2.0 * PI * ( 1.0 - nCosLimit );
                    }
                    else
                    {
                            // A cone of half the view or more (a point close
                            // beside a long box) is gathered over the whole
                            // half above the point, but with only "samples"
                            // rays: the point is outside the object.
                        oTarget.nAim = AIM_WIDE;
                        oTarget.nSolidAngle = 2.0 * PI;
                    }
                    aoTargets.push_back( oTarget );
                    continue;
                }
                oTarget.nAim = AIM_HALF;
                oTarget.nSolidAngle = 2.0 * PI;
            }
            else if ( pObject->PlaneOf( oPlanePoint, oPlaneNormal ) )
            {
                CVector oOffset( oAt - oPlanePoint );

                oPlaneNormal.Normalize();

                FLT     nHeight = oPlaneNormal.Dot( oOffset );
                FLT     nAbove = ABS( nHeight );

                if ( nAbove < 1e-9 * ( 1.0 + oAt.Magnitude() ) || nAbove >= nDistance )
                    continue;

                CVector oDown( oPlaneNormal * nHeight );

                oTarget.nAim = AIM_DISC;
                oTarget.oCenter = oAt - oDown;
                oTarget.oNormal = oPlaneNormal;
                oTarget.nRadius = SQRT( ( nDistance * nDistance ) - ( nHeight * nHeight ) );
                oTarget.nCenterDistance = nAbove;
                oTarget.nReach = nDistance;
                oTarget.nSolidAngle = 2.0 * PI * ( 1.0 - ( nAbove / nDistance ) );
            }
            else
                continue;
            aoTargets.push_back( oTarget );
        }
        if ( bFromInside && IsClosed() )
        {
            STarget     oSelf;
            CVector     oMinimum;
            CVector     oMaximum;

            if ( GetBounds( oMinimum, oMaximum ) )
            {
                CVector oSpan( oMaximum - oMinimum );

                oSelf.nObject = -1;
                oSelf.pObject = this;
                oSelf.nAim = AIM_HALF;
                oSelf.nSolidAngle = 2.0 * PI;
                oSelf.nRadius = 0.0;
                oSelf.nCenterDistance = oSpan.Magnitude();
                oSelf.nReach = oSelf.nCenterDistance;
                aoTargets.push_back( oSelf );
            }
        }
            // The ones that cover the most of the view first (in scene order
            // where they tie), as many as "objects" allows.
        std::stable_sort( aoTargets.begin(), aoTargets.end(),
                          []( const STarget &oA, const STarget &oB ) { return oA.nSolidAngle > oB.nSolidAngle; } );
        if ( (int)aoTargets.size() > oSettings.GetIndirectObjects() )
            aoTargets.resize( (size_t)oSettings.GetIndirectObjects() );

        for ( size_t nTarget = 0; nTarget < aoTargets.size(); nTarget++ )
        {
            STarget    &oTarget = aoTargets[ nTarget ];
            uint64_t    nStream = ( (uint64_t)( oTarget.nObject + 1 ) << 20 );
            FLT         nFirstU;
            FLT         nFirstV;
            CVector     oAxis;
            CVector     oAcrossA;
            CVector     oAcrossB;
            FLT         nCosLimit = 1.0;

            oRay.SamplePoint( (uint64_t)RaySampling::PURPOSE_INDIRECT + nStream, nFirstU, nFirstV );
                // A bounding box fits in a cone of directions from the
                // point, and so does the disc of a plane within nDistance
                // (about the line straight down to the plane).
            if ( oTarget.nAim != AIM_HALF && oTarget.nAim != AIM_WIDE )
            {
                CVector oToCenter( oTarget.oCenter - oAt );

                oAxis = oToCenter * ( 1.0 / oTarget.nCenterDistance );
                RaySampling::Basis( oAxis, oAcrossA, oAcrossB );
                nCosLimit = 1.0 - ( oTarget.nSolidAngle / ( 2.0 * PI ) );
            }

                // An object whose bounds hold the point (a room, a large
                // mesh around it) is gathered over the whole half above the
                // point, not a small cone, so its few rays are spread far
                // thinner and one bright patch caught or missed shows as a
                // speckle. It gets four times the rays.
            int nRays = ( oTarget.nAim == AIM_HALF ) ? nSamples * 4 : nSamples;

            for ( int nSample = 0; nSample < nRays; nSample++ )
            {
                FLT     nU;
                FLT     nV;
                CColor  oBounced;

                RaySampling::Spread( nFirstU, nFirstV, nSample, nU, nV );
                if ( oTarget.nAim == AIM_HALF || oTarget.nAim == AIM_WIDE )
                {
                    CVector oDirection( CosineDirection( oUp, oFirst, oSecond, nU, nV ) );
                    FLT     nReach = oTarget.nReach;

                    if ( GatherAlong( oScene, oRay, oIntersect, oUp, oDirection, nReach * 1.0001 + 1e-9, nStream + (uint64_t)nSample,
                                      oTarget.pObject, oBounced ) )
                        oIncoming = oIncoming + ( oBounced * ( PI / (FLT)nRays ) );
                }
                else
                {
                        // Evenly over the cone: each direction stands for an
                        // equal share of its solid angle, so no direction
                        // counts for more than that, however near the surface.
                    FLT     nCos = 1.0 - ( nU * ( 1.0 - nCosLimit ) );
                    FLT     nSinSquared = 1.0 - ( nCos * nCos );
                    FLT     nSin = ( nSinSquared > 0.0 ) ? SQRT( nSinSquared ) : 0.0;
                    FLT     nTurn = 2.0 * PI * nV;
                    CVector oAlong( oAxis * nCos );
                    CVector oSide1( oAcrossA * ( nSin * (FLT)cos( (double)nTurn ) ) );
                    CVector oSide2( oAcrossB * ( nSin * (FLT)sin( (double)nTurn ) ) );
                    CVector oPartway( oAlong + oSide1 );
                    CVector oDirection( oPartway + oSide2 );
                    FLT     nFacing = oDirection.Dot( oUp );

                    FLT     nReach = ( oTarget.nAim == AIM_DISC ) ? oTarget.nCenterDistance / ( nCos > 1e-12 ? nCos : 1e-12 )
                                                                  : oTarget.nReach;

                    if ( nFacing <= 0.0 )
                        continue;
                    if ( GatherAlong( oScene, oRay, oIntersect, oUp, oDirection, nReach * 1.0001, nStream + (uint64_t)nSample,
                                      oTarget.pObject, oBounced ) )
                        oIncoming = oIncoming + ( oBounced * ( nFacing * oTarget.nSolidAngle / (FLT)nSamples ) );
                }
            }
        }
    }

        // A diffuse surface lit by incoming light E (the integral above)
        // sends out E / pi; as a light straight along the normal that is a
        // light of E / pi.
    CColor  oLight( oIncoming * ( oSettings.GetIndirectStrength() / PI ) );

    for ( int nMaterial = 0; nMaterial < oMaterials.GetSize(); nMaterial++ )
    {
        if ( oMaterials.InfluenceAt( nMaterial, oInfluenceAt ) == 0.0 || ! oMaterials[ nMaterial ]->LitBySky() )
            continue;

        CVector oMaterialNormal( oNormal );
        CVector oMaterialToLight( oUp );
        CVector oMaterialPoint( oIntersect );
        CColor  oColor = oMaterials[ nMaterial ]->GetColor( oScene, oRay, oLight, oMaterialToLight, oMaterialPoint,
                                                              oMaterialNormal, this );

        oReturn = oReturn + ( oColor * oMaterials.InfluenceAt( nMaterial, oInfluenceAt ) );
    }
}

void CObjects::CausticShade( CScene &oScene, CRay &oRay, CVector &oIntersect, CVector &oNormal, CColor &oReturn )
{
    CMaterialList  &oMaterials = ShadingMaterials( oRay );
    CMapPoint       oInfluenceAt( oIntersect, this );
    BOOL            bDiffuse = FALSE;

    for ( int nMaterial = 0; nMaterial < oMaterials.GetSize() && ! bDiffuse; nMaterial++ )
        bDiffuse = ( oMaterials.InfluenceAt( nMaterial, oInfluenceAt ) != 0.0 && oMaterials[ nMaterial ]->LitBySky() );
    if ( ! bDiffuse )
        return;

    CVector oUp( oNormal );
    CVector oView( oIntersect.GetX() - oRay.GetX(), oIntersect.GetY() - oRay.GetY(), oIntersect.GetZ() - oRay.GetZ() );
    CColor  oIrradiance = oScene.GetCaustics().Irradiance( oIntersect, oUp, oView );

    if ( ! ( oIrradiance.GetR() > 0.0 || oIrradiance.GetG() > 0.0 || oIrradiance.GetB() > 0.0 ) )
        return;
    oUp.Normalize();
    if ( oUp.Dot( oView ) > 0.0 )
        oUp = oUp * -1.0;

        // A light shades a diffuse surface with its light times the cosine,
        // which is the irradiance the photons bring: a light of E along the
        // normal. (Each photon carries a light's ShadeAt times its distance
        // squared, so a caustic matches the light it came from.)
    CColor  oLight( oIrradiance );

    for ( int nMaterial = 0; nMaterial < oMaterials.GetSize(); nMaterial++ )
    {
        if ( oMaterials.InfluenceAt( nMaterial, oInfluenceAt ) == 0.0 || ! oMaterials[ nMaterial ]->LitBySky() )
            continue;

        CVector oMaterialNormal( oNormal );
        CVector oMaterialToLight( oUp );
        CVector oMaterialPoint( oIntersect );
        CColor  oColor = oMaterials[ nMaterial ]->GetColor( oScene, oRay, oLight, oMaterialToLight, oMaterialPoint,
                                                              oMaterialNormal, this );

        oReturn = oReturn + ( oColor * oMaterials.InfluenceAt( nMaterial, oInfluenceAt ) );
    }
}

CDynObject::CDynObject( CObjects *(CFUNC *lpCreateEmpty)(void), LPCSTR strKey, LPCSTR strJsonType )
{
    m_lpCreateEmpty = lpCreateEmpty;
    m_strJsonType = strJsonType;
    m_strObjectID = strKey;
    m_pNext = m_pFirst;
    m_pFirst = this;
}

CDynObject::~CDynObject( void )
{
    CDynObject  *pLast;
    CDynObject  *pTemp;

    pLast = NULL;
    pTemp = m_pFirst;

    while ( pTemp != this )
    {
        pLast = pTemp;
        pTemp = pTemp->m_pNext;
    }

    if ( pLast == NULL )
        m_pFirst = m_pNext;
    else
        pLast->m_pNext = m_pNext;
}


int CDynObject::Compare( CDynObject *pCompare )
{
    return m_strObjectID.Compare( pCompare->m_strObjectID );
}

BOOL CDynObject::Match( LPCSTR lpszCompare )
{
    if ( m_strObjectID.Compare( lpszCompare ) == 0 )
        return TRUE;
    return FALSE;
}

CObjects *CDynObject::MakeEmpty( void )
{
    return m_lpCreateEmpty ? (*m_lpCreateEmpty)() : NULL;
}

CDynObject *CDynObject::GetFirst( void )
{
    return m_pFirst;
}

CDynObject *CDynObject::GetNext( void )
{
    return m_pNext;
}

CDynList::CDynList( void )
{
        // Retrieve the first node of the linked list
    m_pFirst = g_oBaseObject.GetFirst();
}

CDynList::~CDynList( void )
{
}

CObjects *CDynList::Create( LPCSTR strJsonType )
{
    for ( CDynObject *pObject = g_oBaseObject.GetFirst(); pObject; pObject = pObject->GetNext() )
    {
        if ( pObject->GetJsonType() && strJsonType && strcmp( pObject->GetJsonType(), strJsonType ) == 0 )
            return pObject->MakeEmpty();
    }
    return NULL;
}

LPCSTR CDynList::JsonTypeOf( LPCSTR strClassType )
{
    for ( CDynObject *pObject = g_oBaseObject.GetFirst(); pObject; pObject = pObject->GetNext() )
    {
        if ( pObject->Match( strClassType ) )
            return pObject->GetJsonType();
    }
    return NULL;
}

#ifdef __ENGINE__
#define ASSERT_ME
#endif

#ifdef __THROWER__
#define ASSERT_ME
#endif

#ifdef ASSERT_ME
#include <stdio.h>
void ASSERT_ShowError( LPCSTR lpszAssertion, LPCSTR lpszFileName, int nLineNumber )
{
    printf( "Assertion Failed:\n%[%s]\nFile: %s\nLine: %d\n\nBreak into code?", lpszAssertion, lpszFileName, nLineNumber );
    exit(-1);
}
#endif

