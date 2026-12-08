/*************************************************************************
*   CPbrMaterial                                                         *
*                                                                        *
*   See PbrMaterial.h.                                                   *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
    #include "Globals.h"

#include "PbrMaterial.h"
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
    double dCos = ( nCos < 0.0 ) ? 0.0 : ( nCos > 1.0 ) ? 1.0 : (double)nCos;
    double dOne = 1.0 - dCos;
    double dFifth = dOne * dOne * dOne * dOne * dOne;

    return (FLT)( (double)nF0 + ( ( 1.0 - (double)nF0 ) * dFifth ) );
}

FLT CPbrMaterial::Highlight( FLT nNDotL, FLT nNDotV, FLT nNDotH, FLT nAlpha )
{
    if ( nNDotL <= 0.0 || nNDotV <= 0.0 || nNDotH <= 0.0 )
        return 0.0;

    double dAlpha = (double)( ( nAlpha > HIGHLIGHT_ALPHA ) ? nAlpha : HIGHLIGHT_ALPHA );
    double dA2 = dAlpha * dAlpha;
    double dCosH2 = (double)nNDotH * (double)nNDotH;
    double dDen = ( dCosH2 * ( dA2 - 1.0 ) ) + 1.0;
    double dD = dA2 / ( 3.14159265358979323846 * dDen * dDen );
    double dL = (double)nNDotL, dV = (double)nNDotV;
    double dVis = 0.5 / ( ( dL * sqrt( ( dV * dV * ( 1.0 - dA2 ) ) + dA2 ) ) + ( dV * sqrt( ( dL * dL * ( 1.0 - dA2 ) ) + dA2 ) ) );

    return (FLT)( 3.14159265358979323846 * dD * dVis * dL );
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
    FLT         nRatio = ( nIOR - 1.0 ) / ( nIOR + 1.0 );
    FLT         nF0 = nRatio * nRatio;

    oFacing.Normalize();
    if ( oFacing.Dot( oView ) > 0.0 )
        oFacing = oFacing * -1.0;

        // The mirror direction, or about a microfacet normal when rough.
    CVector oMicro( oFacing );
    FLT     nAlpha = nRoughness * nRoughness;

    if ( nAlpha > 0.0 )
    {
        FLT nU, nV;

        oViewIncident.SamplePoint( RaySampling::PURPOSE_REFLECT, nU, nV );

        CVector oSample = RaySampling::Microfacet( oFacing, nAlpha, nU, nV );
        CVector oStep = oSample * ( 2.0 * oSample.Dot( oView ) );
        CVector oRough = oView - oStep;

        if ( oRough.Dot( oFacing ) > 0.0 )
            oMicro = oSample;
    }

    FLT nCos = -oMicro.Dot( oView );
    FLT nDielectric = Schlick( nF0, nCos );
    FLT anF[ 3 ] = { oColor.GetR(), oColor.GetG(), oColor.GetB() };
    FLT nMost = 0.0;

    for ( int nChannel = 0; nChannel < 3; nChannel++ )
    {
        FLT nMetal = Schlick( anF[ nChannel ], nCos );

        anF[ nChannel ] = ( nDielectric * ( 1.0 - nMetallic ) ) + ( nMetal * nMetallic );
        if ( anF[ nChannel ] > nMost )
            nMost = anF[ nChannel ];
    }
    if ( nMost <= 0.0 )
        return oBlack;

    CVector oTwice = oMicro * ( 2.0 * oMicro.Dot( oView ) );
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
        FLT nShare = RayPolarizer::Reflection( *pPolarizer, oView, oMicro, nCos, nIOR );

        for ( int nChannel = 0; nChannel < 3; nChannel++ )
            anF[ nChannel ] += nDielectric * ( 1.0 - nMetallic ) * ( nShare - 1.0 );
    }
    return CColor( oReflected.GetR() * anF[ 0 ], oReflected.GetG() * anF[ 1 ], oReflected.GetB() * anF[ 2 ] );
}

CColor CPbrMaterial::GetColor( CScene &oScene, CRay &oViewIncident, CColor &oLight, CVector &oToLight, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect )
{
    CColor  oBlack( 0, 0, 0 );
    CColor  oLt( oLight );

    if ( oLt == oBlack )
        return oBlack;

    CVector     oView( UnitBetween( oIntersect, CVector( oViewIncident.GetX(), oViewIncident.GetY(), oViewIncident.GetZ() ) ) );
    CVector     oToLt( oToLight );
    CVector     oFacing( oNormal );

    oToLt.Normalize();
    oFacing.Normalize();
    if ( oFacing.Dot( oView ) < 0.0 )
        oFacing = oFacing * -1.0;

    FLT nNDotL = oFacing.Dot( oToLt );
    FLT nNDotV = oFacing.Dot( oView );

    if ( nNDotL <= 0.0 || nNDotV <= 0.0 )
        return oBlack;

    CMapPoint   oAt( oIntersect, pIntersect );
    CColor      oColor( ColorAt( m_oColor, oIntersect, pIntersect ) );
    FLT         nMetallic = m_nMetallic.At( oAt );
    FLT         nRoughness = m_nRoughness.At( oAt );
    FLT         nIOR = m_nIOR.At( oAt );
    FLT         nRatio = ( nIOR - 1.0 ) / ( nIOR + 1.0 );
    FLT         nF0 = nRatio * nRatio;
    CVector     oHalf = oToLt + oView;

    oHalf.Normalize();

    FLT nVDotH = oView.Dot( oHalf );
    FLT nDielectric = Schlick( nF0, nVDotH );
        // The diffuse part: what the clear reflection lets through, of the
        // dielectric's share.
    FLT nDiffuse = ( 1.0 - nMetallic ) * ( 1.0 - nDielectric ) * nNDotL;
    FLT nSpecular = oViewIncident.IsGather() ? 0.0 : Highlight( nNDotL, nNDotV, oFacing.Dot( oHalf ), nRoughness * nRoughness );
    FLT anBase[ 3 ] = { oColor.GetR(), oColor.GetG(), oColor.GetB() };
    FLT anLight[ 3 ] = { oLt.GetR(), oLt.GetG(), oLt.GetB() };
    FLT anOut[ 3 ];
    FLT nPolarized = 1.0;
    const RayPolarizer::SState *pPolarizer = RayPolarizer::Armed();

    if ( pPolarizer && nSpecular > 0.0 && oViewIncident.GetDepth() == RayPolarizer::CAMERA_DEPTH )
    {
        CVector oSeen( oView * -1.0 );

        nPolarized = RayPolarizer::Reflection( *pPolarizer, oSeen, oHalf, nVDotH, nIOR );
    }
    for ( int nChannel = 0; nChannel < 3; nChannel++ )
    {
        FLT nF = ( nDielectric * ( 1.0 - nMetallic ) * nPolarized ) + ( Schlick( anBase[ nChannel ], nVDotH ) * nMetallic );

        anOut[ nChannel ] = anLight[ nChannel ] * ( ( anBase[ nChannel ] * nDiffuse ) + ( nF * nSpecular ) );
    }
    return CColor( anOut[ 0 ], anOut[ 1 ], anOut[ 2 ] );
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
