/*************************************************************************
*   CFaceColorTexture                                                    *
*                                                                        *
*   See FaceColorTexture.h.                                              *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#include "Globals.h"

#include "FaceColorTexture.h"
#include "Objects.h"
#include "SceneJson.h"
#include "ModelFile.h"

namespace
{
    const char *const s_astrMaps[ ModelFile::MAP_COUNT ] = { "baseColor", "metallicRoughness", "normal", "emissive" };
}

CFaceColorTexture::CFaceColorTexture( void )
{
    m_oDefault.Set( 0.8, 0.8, 0.8 );
    m_bUV = FALSE;
    m_nMap = ModelFile::MAP_BASE_COLOR;
}

CColor CFaceColorTexture::ColorAt( const STexturePoint &oAt ) const
{
    if ( ( m_bUV || m_nMap != ModelFile::MAP_BASE_COLOR ) && oAt.pSurface )
    {
        CColor  oColor;
        CVector oHit( oAt.oHit );

        if ( oAt.pSurface->SurfaceImage( oHit, m_nMap, oColor ) )
            return oColor;
    }
    if ( m_nMap != ModelFile::MAP_BASE_COLOR )
        return m_oDefault;
    return oAt.bHasColor ? oAt.oColor : m_oDefault;
}

void CFaceColorTexture::ToJson( IASLib::CObjectNode &oNode ) const
{
    CColor oDefault( m_oDefault );

    RayJson::PutColor( oNode, "default", oDefault );
    if ( m_bUV )
        oNode.put( "sample", "uv" );
    if ( m_nMap != ModelFile::MAP_BASE_COLOR )
        oNode.put( "map", s_astrMaps[ m_nMap ] );
}

BOOL CFaceColorTexture::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "default", "sample", "map", NULL };
    std::string              strSample = m_bUV ? "uv" : "face";
    std::string              strMap = s_astrMaps[ m_nMap ];

    if ( ! RayJson::OnlyFields( oNode, astrFields ) || ! RayJson::GetColor( oNode, "default", m_oDefault, FALSE ) ||
         ! RayJson::GetString( oNode, "sample", strSample, FALSE ) || ! RayJson::GetString( oNode, "map", strMap, FALSE ) )
        return FALSE;
    m_nMap = -1;
    for ( int nMap = 0; nMap < ModelFile::MAP_COUNT; nMap++ )
    {
        if ( strMap == s_astrMaps[ nMap ] )
            m_nMap = nMap;
    }
    if ( m_nMap < 0 )
    {
        m_nMap = ModelFile::MAP_BASE_COLOR;
        return RayJson::Fail( "map must be \"baseColor\", \"metallicRoughness\", \"normal\" or \"emissive\"" );
    }
    if ( strSample != "face" && strSample != "uv" )
        return RayJson::Fail( "sample must be \"face\" (one color a face) or \"uv\" (the model's image through its coordinates)" );
    m_bUV = ( strSample == "uv" ) ? TRUE : FALSE;
    return TRUE;
}
