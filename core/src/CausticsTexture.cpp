#include "Globals.h"

#include "CausticsTexture.h"
#include "SharedTextures.h"
#include "SceneJson.h"

#include <math.h>
#include <algorithm>

namespace
{
    const FLT s_anCaustic[] =
    {
        0.35, 0.40, 0.42,
        1.40, 1.50, 1.45,
    };
}

CCausticsTexture::CCausticsTexture( void ) :
    CSolidTexture( s_anCaustic, 2, 0.6 ),
    m_nWidth( 0.12 ),
    m_nLayers( 2 )
{
}

FLT CCausticsTexture::Pattern( FLT nX, FLT nY, FLT nZ ) const
{
        // The cells' edges as smooth lines, each further layer turned (about
        // 37 degrees about a slanted axis, roughly), finer and fainter, so
        // the web never looks tiled: the shared code's (SharedTextures.h),
        // as the GPU works it out (2026-alpha-0.38.4.21).
    return RayShared::CausticsPattern<FLT>( m_anPermute, m_nTurbulence, m_nWidth, m_nLayers, nX, nY, nZ );
}

void CCausticsTexture::ExtraToJson( IASLib::CObjectNode &oNode ) const
{
    RayJson::PutNumber( oNode, "width", m_nWidth );
    oNode.put( "layers", m_nLayers );
}

BOOL CCausticsTexture::ExtraFromJson( const IASLib::CJsonNode &oNode )
{
    if ( ! RayJson::GetNumber( oNode, "width", m_nWidth, FALSE ) ||
         ! RayJson::GetInt( oNode, "layers", m_nLayers, 1, 3, FALSE ) )
        return FALSE;
    if ( ! ( m_nWidth > 0.0 && m_nWidth <= 1.0 ) )
    {
        RayJson::CWhere oWhere( "width" );

        return RayJson::Fail( "must be more than 0 and at most 1" );
    }
    return TRUE;
}

const char *const *CCausticsTexture::ExtraFields( void ) const
{
    static const char *const astrFields[] = { "width", "layers", NULL };

    return astrFields;
}
