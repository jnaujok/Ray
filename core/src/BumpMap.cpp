/*************************************************************************
*   CBumpMap                                                             *
*                                                                        *
*   Bump and normal maps. See BumpMap.h.                                 *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#include "Globals.h"

#include "BumpMap.h"
#include "Objects.h"
#include "SceneJson.h"
#include "Texture.h"
#include "SharedBridge.h"
#include "SharedBump.h"

#include <cmath>

namespace
{
    const FLT   DEFAULT_DEPTH = 0.05;
    const FLT   DEFAULT_STRENGTH = 1.0;
    const FLT   DEFAULT_STEP = 0.001;

        // The texture's value at a point near the surface: its surface
        // coordinates, if the object has them, and the point itself.
    CColor Lookup( const CTexture &oTexture, CObjects &oObject, const CVector &oPoint, BOOL &bHasUV, FLT &nU, FLT &nV )
    {
        STexturePoint oAt;
        CVector       oWhere( oPoint );

        oObject.TextureAt( oWhere, oAt );
        bHasUV = oAt.bHasUV;
        nU = oAt.nU;
        nV = oAt.nV;
        return oTexture.ColorAt( oAt );
    }
}

CBumpMap::CBumpMap( void ) :
    m_eMode( MODE_HEIGHT ),
    m_nDepth( DEFAULT_DEPTH ),
    m_nStrength( DEFAULT_STRENGTH ),
    m_nStep( DEFAULT_STEP )
{
}

CBumpMap::CBumpMap( const CBumpMap &oSource ) :
    m_pTexture( oSource.m_pTexture ? oSource.m_pTexture->Clone() : NULL ),
    m_eMode( oSource.m_eMode ),
    m_nDepth( oSource.m_nDepth ),
    m_nStrength( oSource.m_nStrength ),
    m_nStep( oSource.m_nStep )
{
}

CBumpMap::~CBumpMap( void )
{
}

void CBumpMap::Perturb( CObjects &oObject, const CVector &oPoint, CVector &oNormal, CRay &oRay ) const
{
    if ( ! m_pTexture )
        return;

        // Heights by central differences, or a normal map's normal in the
        // surface's tangent frame: the shared code's (SharedBump.h), as the
        // GPU tilts it, reading the texture near the point through Lookup.
    CMapPoint       oAt( oPoint, &oObject );
    FLT             nDepth = ( m_eMode == MODE_HEIGHT ) ? m_nDepth.At( oAt ) : 0.0;
    FLT             nStrength = ( m_eMode == MODE_HEIGHT ) ? 0.0 : m_nStrength.At( oAt );
    RayBridge::SVec oShared( RayBridge::Vec( oNormal ) );
    const CTexture &oTexture = *m_pTexture;

    if ( RayShared::BumpTilt<FLT>( ( m_eMode == MODE_HEIGHT ) ? RayShared::BUMP_HEIGHT : RayShared::BUMP_NORMAL, nDepth, nStrength, m_nStep,
                                   RayBridge::Vec( oPoint ), RayBridge::Vec( oRay.GetI(), oRay.GetJ(), oRay.GetK() ), oShared,
                                   [ & ]( const RayBridge::SVec &oNear, bool &bHasUV, FLT &nU, FLT &nV )
                                   {
                                       BOOL   bUV;
                                       CColor oColor = Lookup( oTexture, oObject, RayBridge::Vector( oNear ), bUV, nU, nV );

                                       bHasUV = bUV ? true : false;
                                       return RayBridge::Col( oColor );
                                   } ) )
        oNormal.Set( oShared.x, oShared.y, oShared.z );
}

void CBumpMap::ToJson( IASLib::CObjectNode &oNode ) const
{
    oNode.put( "mode", ( m_eMode == MODE_NORMAL ) ? "normal" : "height" );
    if ( m_pTexture )
    {
        m_pTexture->Write( oNode, "texture" );
    }
    if ( m_eMode == MODE_NORMAL )
        m_nStrength.Write( oNode, "strength" );
    else
        m_nDepth.Write( oNode, "depth" );
    RayJson::PutNumber( oNode, "step", m_nStep );
}

BOOL CBumpMap::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "mode", "texture", "depth", "strength", "step", NULL };
    std::string strMode( "height" );

    if ( ! oNode.isObject() )
        return RayJson::Fail( "must be an object with a \"texture\"" );
    if ( ! RayJson::OnlyFields( oNode, astrFields ) ||
         ! RayJson::GetString( oNode, "mode", strMode, FALSE ) )
        return FALSE;
    if ( strMode == "height" )
        m_eMode = MODE_HEIGHT;
    else if ( strMode == "normal" )
        m_eMode = MODE_NORMAL;
    else
    {
        RayJson::CWhere oWhere( "mode" );

        return RayJson::Fail( "must be \"height\" or \"normal\", not \"" + strMode + "\"" );
    }
    if ( m_eMode == MODE_NORMAL && oNode.get( "depth" ) )
    {
        RayJson::CWhere oWhere( "depth" );

        return RayJson::Fail( "is for a height map; a normal map takes \"strength\"" );
    }
    if ( m_eMode == MODE_HEIGHT && oNode.get( "strength" ) )
    {
        RayJson::CWhere oWhere( "strength" );

        return RayJson::Fail( "is for a normal map; a height map takes \"depth\"" );
    }
    if ( ! m_nDepth.Read( oNode, "depth", FALSE ) ||
         ! m_nStrength.Read( oNode, "strength", FALSE ) ||
         ! RayJson::GetNumber( oNode, "step", m_nStep, FALSE ) )
        return FALSE;
    if ( ! m_nDepth.IsMapped() && ( ! std::isfinite( (double)m_nDepth.Get() ) || ABS( m_nDepth.Get() ) > 1e6 ) )
    {
        RayJson::CWhere oWhere( "depth" );

        return RayJson::Fail( "must be a number of scene units (negative to invert the bumps)" );
    }
    if ( ! m_nStrength.IsMapped() && ( ! std::isfinite( (double)m_nStrength.Get() ) || m_nStrength < 0.0 || m_nStrength > 100.0 ) )
    {
        RayJson::CWhere oWhere( "strength" );

        return RayJson::Fail( "must be from 0 to 100" );
    }
    if ( ! std::isfinite( (double)m_nStep ) || m_nStep <= 0.0 || m_nStep > 1e6 )
    {
        RayJson::CWhere oWhere( "step" );

        return RayJson::Fail( "must be more than 0" );
    }

    const IASLib::CJsonNode *pTexture = oNode.get( "texture" );

    if ( pTexture == NULL )
        return RayJson::Fail( "needs a \"texture\"" );

    RayJson::CWhere oWhere( "texture" );
    CTexture       *pNew = CTexture::Read( *pTexture );

    if ( pNew == NULL )
        return FALSE;
    m_pTexture.reset( pNew );
    return TRUE;
}
