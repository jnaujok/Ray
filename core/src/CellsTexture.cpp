#include "Globals.h"

#include "CellsTexture.h"
#include "SharedTextures.h"
#include "SceneJson.h"

namespace
{
    const FLT s_anGray[] =
    {
        0.0, 0.0, 0.0,
        1.0, 1.0, 1.0,
    };

    const char *const s_astrModes[] = { "flecks", "distance", "edges" };
}

CCellsTexture::CCellsTexture( void ) :
    CSolidTexture( s_anGray, 2, 0.0 ),
    m_nMode( MODE_FLECKS )
{
}

FLT CCellsTexture::Pattern( FLT nX, FLT nY, FLT nZ ) const
{
        // Three offset copies of the noise move the point, then the cells:
        // the shared code's (SharedTextures.h), as the GPU works it out.
    return RayShared::CellsPattern<FLT>( m_anPermute, m_nTurbulence, m_nMode, nX, nY, nZ );
}

void CCellsTexture::ExtraToJson( IASLib::CObjectNode &oNode ) const
{
    oNode.put( "mode", s_astrModes[ m_nMode ] );
}

BOOL CCellsTexture::ExtraFromJson( const IASLib::CJsonNode &oNode )
{
    std::string strMode;

    if ( ! RayJson::GetString( oNode, "mode", strMode, FALSE ) )
        return FALSE;
    if ( strMode.empty() )
        return TRUE;
    for ( int nIndex = 0; nIndex < 3; nIndex++ )
    {
        if ( strMode == s_astrModes[ nIndex ] )
        {
            m_nMode = nIndex;
            return TRUE;
        }
    }

    RayJson::CWhere oWhere( "mode" );

    return RayJson::Fail( "must be \"flecks\", \"distance\" or \"edges\"" );
}

const char *const *CCellsTexture::ExtraFields( void ) const
{
    static const char *const astrFields[] = { "mode", NULL };

    return astrFields;
}
