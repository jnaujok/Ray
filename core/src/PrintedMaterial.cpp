/*************************************************************************
*   CPrintedMaterial                                                     *
*                                                                        *
*   See PrintedMaterial.h.                                               *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#include "Globals.h"

#include "Vector.h"
#include "Rays.h"
#include "Objects.h"

#include "PrintedMaterial.h"
#include "SceneJson.h"

#include <math.h>
#include <stdio.h>
#include <memory>
#include <string>

IMPLEMENT_MATERIAL( CPrintedMaterial, Printed Material, "printed" );

CPrintedMaterial::CPrintedMaterial( void ) :
m_oColor( 0.8, 0.8, 0.8 ),
m_nLayerHeight( 0.2 ),
m_oAxis( 0.0, 1.0, 0.0 ),
m_bModelSpace( FALSE ),
m_nSeam( 0.85 ),
m_nBead( 0.3 ),
m_nGloss( 0.3 ),
m_nPower( 0.25 ),
m_nAmbient( 0.1 )
{
    Build();
}

CPrintedMaterial::~CPrintedMaterial( void )
{
    for ( int nIndex = 0; nIndex < m_oParts.GetSize(); nIndex++ )
        delete m_oParts.GetAt( nIndex );
    m_oParts.RemoveAll();
}

FLT CPrintedMaterial::BeadSlope( FLT nFraction )
{
        // Bead is 1 - (2f - 1)^2.
    return -4.0 * ( ( 2.0 * nFraction ) - 1.0 );
}

BOOL CPrintedMaterial::Build( void )
{
    CColor      oColor( m_oColor );
    CVector     oAxis( m_oAxis );
    char        szText[ 2048 ];

    snprintf( szText, sizeof( szText ),
              "{ \"parts\": ["
              " { \"type\": \"ambient\", \"influence\": 1.0, \"color\": [ %.17g, %.17g, %.17g ] },"
              " { \"type\": \"diffuse\", \"influence\": 0.85, \"color\": [ 1.0, 1.0, 1.0 ],"
              "   \"texture\": { \"type\": \"layers\", \"colors\": [ [ %.17g, %.17g, %.17g ], [ %.17g, %.17g, %.17g ] ],"
              "     \"layerHeight\": %.17g, \"axis\": [ %.17g, %.17g, %.17g ], \"space\": \"%s\" } },"
              " { \"type\": \"specular\", \"influence\": %.17g, \"color\": [ 1.0, 1.0, 1.0 ], \"power\": %.17g,"
              "   \"indexOfRefraction\": 1.5 } ] }",
              (double)( oColor.GetR() * m_nAmbient ), (double)( oColor.GetG() * m_nAmbient ), (double)( oColor.GetB() * m_nAmbient ),
              (double)( oColor.GetR() * m_nSeam ), (double)( oColor.GetG() * m_nSeam ), (double)( oColor.GetB() * m_nSeam ),
              (double)oColor.GetR(), (double)oColor.GetG(), (double)oColor.GetB(),
              (double)m_nLayerHeight, (double)oAxis.GetX(), (double)oAxis.GetY(), (double)oAxis.GetZ(),
              m_bModelSpace ? "model" : "scene", (double)m_nGloss, (double)m_nPower );

    std::unique_ptr<IASLib::CJsonNode> pParsed( RayJson::Parse( std::string( szText ) ) );

    for ( int nIndex = 0; nIndex < m_oParts.GetSize(); nIndex++ )
        delete m_oParts.GetAt( nIndex );
    m_oParts.RemoveAll();
    return ( pParsed && m_oParts.FromJson( *pParsed, "parts" ) ) ? TRUE : FALSE;
}

CVector CPrintedMaterial::Tilted( const CVector &oIntersect, const CVector &oNormal, CObjects *pIntersect ) const
{
    CVector oN( oNormal );

    if ( ! ( m_nBead > 0.0 ) || pIntersect == NULL )
        return oN;

        // Where the layers are measured: the scene, or the object's texture
        // space, an affine map whose columns give the axis back in the scene.
    CVector oAxis( m_oAxis );
    CVector oPoint( oIntersect );
    CVector oSceneAxis( oAxis );

    if ( m_bModelSpace )
    {
        CVector oAt( pIntersect->TextureSpace( oPoint ) );
        FLT     anAxis[ 3 ];

        for ( int nAxis = 0; nAxis < 3; nAxis++ )
        {
            CVector oStep( oPoint );

            oStep.Set( oPoint.GetX() + ( nAxis == 0 ? 1.0 : 0.0 ), oPoint.GetY() + ( nAxis == 1 ? 1.0 : 0.0 ),
                       oPoint.GetZ() + ( nAxis == 2 ? 1.0 : 0.0 ) );

            CVector oMoved( pIntersect->TextureSpace( oStep ) );
            CVector oColumn( oMoved - oAt );

            anAxis[ nAxis ] = oColumn.Dot( oAxis );
        }
        oSceneAxis.Set( anAxis[ 0 ], anAxis[ 1 ], anAxis[ 2 ] );
        oPoint = oAt;
        if ( oSceneAxis.Magnitude() == 0.0 )
            return oN;
        oSceneAxis.Normalize();
    }

    FLT nAlong = oPoint.Dot( oAxis ) / m_nLayerHeight;
    FLT nSlope = m_nBead * BeadSlope( nAlong - floor( nAlong ) );

        // The height's gradient, along the surface only; the normal tilts
        // down it.
    CVector oUnit( oN );
    FLT     nLength = oUnit.Magnitude();

    if ( nLength == 0.0 )
        return oN;
    oUnit = oUnit * ( 1.0 / nLength );

    CVector oGradient( oSceneAxis * nSlope );
    CVector oNormalPart( oUnit * oGradient.Dot( oUnit ) );
    CVector oAlong( oGradient - oNormalPart );
    CVector oTilted( oUnit - oAlong );

    oTilted.Normalize();
    return oTilted;
}

CColor CPrintedMaterial::GetColor( CScene &oScene, CRay &oViewIncident, CColor &oLight, CVector &oToLight, CVector &oIntersect,
                                   CVector &oNormal, CObjects *pIntersect )
{
    CVector     oTilted( Tilted( oIntersect, oNormal, pIntersect ) );
    CMapPoint   oInfluenceAt( oIntersect, pIntersect );
    CColor      oSum( 0, 0, 0 );
    BOOL        bGather = oViewIncident.IsGather();

    for ( int nMaterial = 0; nMaterial < m_oParts.GetSize(); nMaterial++ )
    {
        CMaterial  *pMaterial = m_oParts[ nMaterial ];
        FLT         nInfluence = m_oParts.InfluenceAt( nMaterial, oInfluenceAt );

        if ( nInfluence == 0.0 || ( bGather && ! pMaterial->LitBySky() ) )
            continue;

        CVector oMaterialNormal( oTilted );
        CVector oMaterialToLight( oToLight );
        CVector oPoint( oIntersect );
        CColor  oColor = pMaterial->GetColor( oScene, oViewIncident, oLight, oMaterialToLight, oPoint, oMaterialNormal, pIntersect );

        oSum = oSum + ( oColor * nInfluence );
    }
    return oSum;
}

CColor CPrintedMaterial::GetColor( CScene &oScene, CRay &oViewIncident, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect )
{
    CVector     oTilted( Tilted( oIntersect, oNormal, pIntersect ) );
    CMapPoint   oInfluenceAt( oIntersect, pIntersect );
    CColor      oSum( 0, 0, 0 );
    BOOL        bGlowOnly = ( oViewIncident.IsGlowOnly() || oViewIncident.IsGather() ) ? TRUE : FALSE;

    for ( int nMaterial = 0; nMaterial < m_oParts.GetSize(); nMaterial++ )
    {
        CMaterial  *pMaterial = m_oParts[ nMaterial ];
        FLT         nInfluence = m_oParts.InfluenceAt( nMaterial, oInfluenceAt );

        if ( nInfluence == 0.0 || ( bGlowOnly && ! pMaterial->Glows() ) )
            continue;

        CRay    oMaterialRay( oViewIncident );
        CVector oMaterialNormal( oTilted );
        CVector oPoint( oIntersect );

        oMaterialRay.SetInfluence( oViewIncident.GetInfluence() * ABS( nInfluence ) );

        CColor  oColor = pMaterial->GetColor( oScene, oMaterialRay, oPoint, oMaterialNormal, pIntersect );

        oSum = oSum + ( oColor * nInfluence );
    }
    return oSum;
}

BOOL CPrintedMaterial::Glows( void )
{
    for ( int nMaterial = 0; nMaterial < m_oParts.GetSize(); nMaterial++ )
    {
        if ( m_oParts[ nMaterial ]->Glows() )
            return TRUE;
    }
    return FALSE;
}

BOOL CPrintedMaterial::StandsInForBounces( void )
{
    for ( int nMaterial = 0; nMaterial < m_oParts.GetSize(); nMaterial++ )
    {
        if ( m_oParts[ nMaterial ]->StandsInForBounces() )
            return TRUE;
    }
    return FALSE;
}

CColor CPrintedMaterial::AlbedoAt( CVector &oPoint, CObjects *pObject )
{
    CMapPoint oInfluenceAt( oPoint, pObject );
    CColor    oSum( 0, 0, 0 );

    for ( int nMaterial = 0; nMaterial < m_oParts.GetSize(); nMaterial++ )
    {
        CVector oAt( oPoint );

        oSum = oSum + ( m_oParts[ nMaterial ]->AlbedoAt( oAt, pObject ) * m_oParts.InfluenceAt( nMaterial, oInfluenceAt ) );
    }
    return oSum;
}

void CPrintedMaterial::SetColor( CColor &oColor )
{
    m_oColor = oColor;
    Build();
}

void CPrintedMaterial::ToJson( IASLib::CObjectNode &oNode )
{
    CVector oColor( m_oColor.GetR(), m_oColor.GetG(), m_oColor.GetB() );

    RayJson::PutVector( oNode, "color", oColor );
    RayJson::PutNumber( oNode, "layerHeight", m_nLayerHeight );
    RayJson::PutVector( oNode, "axis", m_oAxis );
    oNode.put( "space", m_bModelSpace ? "model" : "scene" );
    RayJson::PutNumber( oNode, "seam", m_nSeam );
    RayJson::PutNumber( oNode, "bead", m_nBead );
    RayJson::PutNumber( oNode, "gloss", m_nGloss );
    RayJson::PutNumber( oNode, "power", m_nPower );
    RayJson::PutNumber( oNode, "ambient", m_nAmbient );
}

BOOL CPrintedMaterial::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "influence", "color", "layerHeight", "axis", "space", "seam", "bead", "gloss",
                                              "power", "ambient", NULL };
    CVector     oColor( m_oColor.GetR(), m_oColor.GetG(), m_oColor.GetB() );
    std::string strSpace( m_bModelSpace ? "model" : "scene" );

    if ( ! RayJson::OnlyFields( oNode, astrFields ) ||
         ! RayJson::GetVector( oNode, "color", oColor, FALSE ) ||
         ! RayJson::GetNumber( oNode, "layerHeight", m_nLayerHeight, FALSE ) ||
         ! RayJson::GetVector( oNode, "axis", m_oAxis, FALSE ) ||
         ! RayJson::GetString( oNode, "space", strSpace, FALSE ) ||
         ! RayJson::GetNumber( oNode, "seam", m_nSeam, FALSE ) ||
         ! RayJson::GetNumber( oNode, "bead", m_nBead, FALSE ) ||
         ! RayJson::GetNumber( oNode, "gloss", m_nGloss, FALSE ) ||
         ! RayJson::GetNumber( oNode, "power", m_nPower, FALSE ) ||
         ! RayJson::GetNumber( oNode, "ambient", m_nAmbient, FALSE ) )
        return FALSE;
    if ( ! ( m_nLayerHeight > 0.0 ) )
        return RayJson::Fail( "layerHeight must be positive" );
    if ( m_oAxis.Magnitude() == 0.0 )
        return RayJson::Fail( "axis can't be [0, 0, 0]" );
    m_oAxis.Normalize();
    if ( strSpace == "scene" )
        m_bModelSpace = FALSE;
    else if ( strSpace == "model" )
        m_bModelSpace = TRUE;
    else
        return RayJson::Fail( "space must be \"scene\" or \"model\"" );
    if ( ! ( m_nSeam >= 0.0 && m_nSeam <= 1.0 ) )
        return RayJson::Fail( "seam must be between 0 and 1" );
    if ( ! ( m_nBead >= 0.0 && m_nBead <= 2.0 ) )
        return RayJson::Fail( "bead must be between 0 and 2" );
    if ( ! ( m_nGloss >= 0.0 && m_nGloss <= 1.0 ) )
        return RayJson::Fail( "gloss must be between 0 and 1" );
    if ( ! ( m_nPower > 0.0 ) )
        return RayJson::Fail( "power must be positive" );
    if ( ! ( m_nAmbient >= 0.0 && m_nAmbient <= 1.0 ) )
        return RayJson::Fail( "ambient must be between 0 and 1" );
    m_oColor = CColor( oColor.GetX(), oColor.GetY(), oColor.GetZ() );
    if ( ! Build() )
        return RayJson::Fail( "the printed material's parts can't be built" );
    return TRUE;
}
