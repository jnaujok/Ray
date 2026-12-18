/*************************************************************************
*   CLayersTexture                                                       *
*                                                                        *
*   See LayersTexture.h.                                                 *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#include "Globals.h"

#include "LayersTexture.h"
#include "SceneJson.h"
#include "SceneSnapshot.h"
#include "SharedTextures.h"

#include <math.h>
#include <string>

namespace
{
        // Light gray darkening to the seams: as a color it shows the lines;
        // as a bump map's heights, the beads.
    const FLT s_anLayers[] =
    {
        0.70, 0.70, 0.70,
        1.00, 1.00, 1.00,
    };

        // The wobble's noise is this many layers across.
    const FLT WOBBLE_LAYERS = 20.0;
}

CLayersTexture::CLayersTexture( void ) :
    CSolidTexture( s_anLayers, (int)( sizeof( s_anLayers ) / sizeof( s_anLayers[ 0 ] ) / 3 ), 0.0 ),
    m_oAxis( 0.0, 1.0, 0.0 ),
    m_bModelSpace( FALSE )
{
    m_nScale = 0.2;
}

CColor CLayersTexture::ColorAt( const STexturePoint &oAt ) const
{
        // In the scene's space, the layers are found from the hit point
        // itself rather than from where the object looks its textures up.
    if ( ! m_bModelSpace && oAt.pSurface )
    {
        STexturePoint oScene( oAt );

        oScene.oPoint = oAt.oHit;
        return CSolidTexture::ColorAt( oScene );
    }
    return CSolidTexture::ColorAt( oAt );
}

FLT CLayersTexture::Bead( FLT nFraction )
{
    return RayShared::LayersBead<FLT>( nFraction );
}

FLT CLayersTexture::Pattern( FLT nX, FLT nY, FLT nZ ) const
{
        // The shared code's (SharedTextures.h), as the GPU works it out.
    CVector oAxis( m_oAxis );

    return RayShared::LayersPattern<FLT>( m_anPermute, m_nTurbulence, RayShared::Vec3<FLT>( oAxis.GetX(), oAxis.GetY(), oAxis.GetZ() ), nX, nY, nZ );
}

void CLayersTexture::SnapshotExtra( RaySnapshot::STexture &oTexture ) const
{
    CVector oAxis( m_oAxis );

    oTexture.anAxis[ 0 ] = (double)oAxis.GetX();
    oTexture.anAxis[ 1 ] = (double)oAxis.GetY();
    oTexture.anAxis[ 2 ] = (double)oAxis.GetZ();
    oTexture.nMode = m_bModelSpace ? 1 : 0;
}

void CLayersTexture::ExtraToJson( IASLib::CObjectNode &oNode ) const
{
    RayJson::PutVector( oNode, "axis", m_oAxis );
    oNode.put( "space", m_bModelSpace ? "model" : "scene" );
}

const char *const *CLayersTexture::ExtraFields( void ) const
{
    static const char *const astrFields[] = { "axis", "space", "layerHeight", NULL };

    return astrFields;
}

BOOL CLayersTexture::ExtraFromJson( const IASLib::CJsonNode &oNode )
{
    if ( oNode.get( "layerHeight" ) )
    {
        if ( oNode.get( "scale" ) )
            return RayJson::Fail( "a \"layerHeight\" or a \"scale\", not both" );
        if ( ! RayJson::GetNumber( oNode, "layerHeight", m_nScale, FALSE ) )
            return FALSE;
        if ( ! ( m_nScale > 0.0 ) )
            return RayJson::Fail( "layerHeight must be positive" );
    }
    if ( ! RayJson::GetVector( oNode, "axis", m_oAxis, FALSE ) )
        return FALSE;

    std::string strSpace( m_bModelSpace ? "model" : "scene" );

    if ( ! RayJson::GetString( oNode, "space", strSpace, FALSE ) )
        return FALSE;
    if ( strSpace == "scene" )
        m_bModelSpace = FALSE;
    else if ( strSpace == "model" )
        m_bModelSpace = TRUE;
    else
        return RayJson::Fail( "space must be \"scene\" or \"model\"" );
    if ( m_oAxis.Magnitude() == 0.0 )
        return RayJson::Fail( "axis can't be [0, 0, 0]" );
    m_oAxis.Normalize();
    return TRUE;
}
