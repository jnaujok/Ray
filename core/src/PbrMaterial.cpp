/*************************************************************************
*   CPbrMaterial                                                         *
*                                                                        *
*   See PbrMaterial.h.                                                   *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
    #include "Globals.h"

#include "PbrMaterial.h"
#include "SharedBridge.h"
#include "SharedMaterials.h"
#include "Polarizer.h"
#include "Scene.h"
#include "SceneJson.h"
#include "Sampling.h"

#include <math.h>

IMPLEMENT_MATERIAL( CPbrMaterial, PBR Material, "pbr" );

namespace
{
        // The least alpha a highlight is drawn with.
    const FLT   HIGHLIGHT_ALPHA = 0.05;

    CVector UnitBetween( const CVector &oFrom, const CVector &oTo )
    {
        CVector oA( oFrom );
        CVector oB( oTo );
        CVector oDelta( oB.GetX() - oA.GetX(), oB.GetY() - oA.GetY(), oB.GetZ() - oA.GetZ() );

        oDelta.Normalize();
        return oDelta;
    }

        // The settings at a point: the base color, metallic, alpha and the
        // dielectric's reflectance face on.
    struct SAt
    {
        CColor  oColor;
        FLT     nMetallic;
        FLT     nRoughness;
        FLT     nF0;
    };
}

CPbrMaterial::CPbrMaterial( void ) :
m_oColor( 0.8, 0.8, 0.8 )
{
    m_nMetallic.SetRange( 0.0, 1.0 );
    m_nMetallic = 0.0;
    m_nRoughness.SetRange( 0.0, 1.0 );
    m_nRoughness = 0.5;
    m_nIOR.SetRange( 1.0, 5.0 );
    m_nIOR = 1.5;
}

FLT CPbrMaterial::Schlick( FLT nF0, FLT nCos )
{
    return RayShared::PbrSchlick<FLT>( nF0, nCos );
}

FLT CPbrMaterial::Highlight( FLT nNDotL, FLT nNDotV, FLT nNDotH, FLT nAlpha )
{
    return RayShared::PbrHighlight<FLT>( nNDotL, nNDotV, nNDotH, nAlpha );
}

CColor CPbrMaterial::GetColor( CScene &oScene, CRay &oViewIncident, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect )
{
    CColor  oBlack( 0, 0, 0 );

    if ( oViewIncident.IsGlowOnly() || oViewIncident.IsGather() )
        return oBlack;

    CVector     oView( UnitBetween( CVector( oViewIncident.GetX(), oViewIncident.GetY(), oViewIncident.GetZ() ), oIntersect ) );
    CVector     oFacing( oNormal );
    CMapPoint   oAt( oIntersect, pIntersect );
    CColor      oColor( ColorAt( m_oColor, oIntersect, pIntersect ) );
    FLT         nMetallic = m_nMetallic.At( oAt );
    FLT         nRoughness = m_nRoughness.At( oAt );
    FLT         nIOR = m_nIOR.At( oAt );

    oFacing.Normalize();
    if ( oFacing.Dot( oView ) > 0.0 )
        oFacing = oFacing * -1.0;

        // The mirror direction, or about a microfacet normal when rough; its
        // reflectance (the shared code's, SharedMaterials.h, as the GPU's).
    RayBridge::SVec oMicro( RayBridge::Vec( oFacing ) );
    FLT             nAlpha = nRoughness * nRoughness;

    if ( nAlpha > 0.0 )
    {
        FLT nU, nV;

        oViewIncident.SamplePoint( RaySampling::PURPOSE_REFLECT, nU, nV );
        oMicro = RayShared::MetalMicro<FLT>( RayBridge::Vec( oView ), oMicro, nAlpha, nU, nV );
    }

    FLT anF[ 3 ];
    FLT nDielectric;
    FLT nCos;
    FLT nMost = RayShared::PbrMirror<FLT>( RayBridge::Vec( oView ), oMicro, RayBridge::Col( oColor ), nMetallic, nIOR, anF, nDielectric, nCos );

    if ( nMost <= 0.0 )
        return oBlack;

    CVector oMicroNormal( RayBridge::Vector( oMicro ) );
    CVector oTwice = oMicroNormal * ( 2.0 * oMicroNormal.Dot( oView ) );
    CVector oReflection = oView - oTwice;
    CRay    oReflect;
    CColor  oReflected;

    oReflect.CreateRay( oReflection, oIntersect, oViewIncident.GetInfluence() * nMost, oViewIncident.GetPixelX(), oViewIncident.GetPixelY() );
    oReflect.InheritSample( oViewIncident, RaySampling::PURPOSE_REFLECT );
    oReflect.SetT( 1e100 );
    oReflect.SetDepth( oViewIncident.GetDepth() );
    oScene.TraceRay( oReflect, oReflected, pIntersect, CRayCounts::REFLECTION );

        // Through a polarizer, the dielectric's share of the reflection is
        // polarized (Polarizer.h); the metal's isn't.
    const RayPolarizer::SState *pPolarizer = RayPolarizer::Armed();

    if ( pPolarizer && oViewIncident.GetDepth() == RayPolarizer::CAMERA_DEPTH && nMetallic < 1.0 )
    {
        FLT nShare = RayPolarizer::Reflection( *pPolarizer, oView, oMicroNormal, nCos, nIOR );

        for ( int nChannel = 0; nChannel < 3; nChannel++ )
            anF[ nChannel ] += nDielectric * ( 1.0 - nMetallic ) * ( nShare - 1.0 );
    }
    return CColor( oReflected.GetR() * anF[ 0 ], oReflected.GetG() * anF[ 1 ], oReflected.GetB() * anF[ 2 ] );
}

CColor CPbrMaterial::GetColor( CScene &oScene, CRay &oViewIncident, CColor &oLight, CVector &oToLight, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect )
{
    CColor  oBlack( 0, 0, 0 );
    CColor  oLt( oLight );

    (void)oScene;
    if ( oLt == oBlack )
        return oBlack;

        // The shared code's (SharedMaterials.h), as the GPU's.
    RayBridge::SVec oView, oToLt, oFacing;
    FLT             nNDotL, nNDotV;

    if ( ! RayShared::PbrFacing<FLT>( RayBridge::Vec( oViewIncident.GetX(), oViewIncident.GetY(), oViewIncident.GetZ() ), RayBridge::Vec( oToLight ),
                                      RayBridge::Vec( oIntersect ), RayBridge::Vec( oNormal ), oView, oToLt, oFacing, nNDotL, nNDotV ) )
        return oBlack;

    CMapPoint   oAt( oIntersect, pIntersect );
    CColor      oColor( ColorAt( m_oColor, oIntersect, pIntersect ) );
    FLT         nMetallic = m_nMetallic.At( oAt );
    FLT         nRoughness = m_nRoughness.At( oAt );
    FLT         nIOR = m_nIOR.At( oAt );
    const RayPolarizer::SState *pPolarizer = RayPolarizer::Armed();
    BOOL        bPolarize = ( pPolarizer && oViewIncident.GetDepth() == RayPolarizer::CAMERA_DEPTH ) ? TRUE : FALSE;

    return RayBridge::Color( RayShared::PbrLit<FLT>( oView, oToLt, oFacing, nNDotL, nNDotV, RayBridge::Col( oLt ), RayBridge::Col( oColor ), nMetallic,
                                                     nRoughness, nIOR, oViewIncident.IsGather() ? true : false,
                                                     [ & ]( const RayBridge::SVec &oSeenFrom, const RayBridge::SVec &oHalf, FLT nVDotH )
                                                     {
                                                         if ( ! bPolarize )
                                                             return (FLT)1.0;

                                                         CVector oSeen( RayBridge::Vector( oSeenFrom ) * -1.0 );
                                                         CVector oHalfway( RayBridge::Vector( oHalf ) );

                                                         return RayPolarizer::Reflection( *pPolarizer, oSeen, oHalfway, nVDotH, nIOR );
                                                     } ) );
}

BOOL CPbrMaterial::LitFrom( CRay &oViewIncident, const CVector &oToLight, const CVector &oIntersect, const CVector &oNormal )
{
    CVector oView( UnitBetween( oIntersect, CVector( oViewIncident.GetX(), oViewIncident.GetY(), oViewIncident.GetZ() ) ) );
    CVector oToLt( oToLight );
    CVector oFacing( oNormal );

    oToLt.Normalize();
    oFacing.Normalize();
    if ( oFacing.Dot( oView ) < 0.0 )
        oFacing = oFacing * -1.0;
    return ( oFacing.Dot( oToLt ) > 0.0 && oFacing.Dot( oView ) > 0.0 ) ? TRUE : FALSE;
}

void CPbrMaterial::ToJson( IASLib::CObjectNode &oNode )
{
    m_oColor.Write( oNode, "color" );
    m_nMetallic.Write( oNode, "metallic" );
    m_nRoughness.Write( oNode, "roughness" );
    if ( m_nIOR.IsMapped() || m_nIOR != 1.5 )
        m_nIOR.Write( oNode, "ior" );
}

BOOL CPbrMaterial::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "influence", "texture", "color", "metallic", "roughness", "ior", NULL };

    if ( ! RayJson::OnlyFields( oNode, astrFields ) ||
         ! m_oColor.Read( oNode, "color", FALSE ) ||
         ! m_nMetallic.Read( oNode, "metallic", FALSE ) ||
         ! m_nRoughness.Read( oNode, "roughness", FALSE ) ||
         ! m_nIOR.Read( oNode, "ior", FALSE ) )
        return FALSE;
    if ( ! m_nMetallic.IsMapped() && ( m_nMetallic < 0.0 || m_nMetallic > 1.0 ) )
        return RayJson::Fail( "metallic must be between 0 and 1" );
    if ( ! m_nRoughness.IsMapped() && ( m_nRoughness < 0.0 || m_nRoughness > 1.0 ) )
        return RayJson::Fail( "roughness must be between 0 and 1" );
    if ( ! m_nIOR.IsMapped() && ( m_nIOR < 1.0 || m_nIOR > 5.0 ) )
        return RayJson::Fail( "ior must be between 1 and 5" );
    return TRUE;
}
