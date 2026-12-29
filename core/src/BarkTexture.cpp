#include "Globals.h"

#include "BarkTexture.h"
#include "SharedRelief.h"
#include "SceneJson.h"
#include "SceneSnapshot.h"

#include <math.h>
#include <string>

namespace
{
        // Dark in the furrows, gray-brown on the plates.
    const FLT s_anBark[] =
    {
        0.05, 0.035, 0.025,
        0.17, 0.13, 0.10,
        0.33, 0.28, 0.23,
        0.42, 0.38, 0.33,
    };
}

CBarkTexture::CBarkTexture( void ) :
    CSolidTexture( s_anBark, 4, 0.35 ),
    m_oAxis( 0.0, 1.0, 0.0 ),
    m_nLength( 5.0 ),
    m_nFurrow( 0.35 )
{
}

FLT CBarkTexture::Pattern( FLT nX, FLT nY, FLT nZ ) const
{
    CVector oAxis( m_oAxis );

    return RayShared::BarkPattern<FLT>( m_anPermute, m_nTurbulence, m_nLength, m_nFurrow,
                                        RayShared::Vec3<FLT>( oAxis.GetX(), oAxis.GetY(), oAxis.GetZ() ), nX, nY, nZ );
}

void CBarkTexture::SnapshotExtra( RaySnapshot::STexture &oTexture ) const
{
    CVector oAxis( m_oAxis );

    oTexture.anAxis[ 0 ] = (double)oAxis.GetX();
    oTexture.anAxis[ 1 ] = (double)oAxis.GetY();
    oTexture.anAxis[ 2 ] = (double)oAxis.GetZ();
    oTexture.anCavity[ 0 ] = (double)m_nLength;
    oTexture.anCavity[ 1 ] = (double)m_nFurrow;
}

void CBarkTexture::ExtraToJson( IASLib::CObjectNode &oNode ) const
{
    RayJson::PutVector( oNode, "axis", m_oAxis );
    RayJson::PutNumber( oNode, "length", m_nLength );
    RayJson::PutNumber( oNode, "furrow", m_nFurrow );
}

BOOL CBarkTexture::ExtraFromJson( const IASLib::CJsonNode &oNode )
{
    if ( ! RayJson::GetVector( oNode, "axis", m_oAxis, FALSE ) )
        return FALSE;
    if ( m_oAxis.Magnitude() == 0.0 )
        return RayJson::Fail( "axis can't be [0, 0, 0]" );
    m_oAxis.Normalize();
    if ( ! RayJson::GetNumber( oNode, "length", m_nLength, FALSE ) || ! RayJson::GetNumber( oNode, "furrow", m_nFurrow, FALSE ) )
        return FALSE;
    if ( ! ( m_nLength >= 1.0 ) )
        return RayJson::Fail( "length must be 1 or more, how many times longer than wide a plate is" );
    if ( ! ( m_nFurrow > 0.0 ) )
        return RayJson::Fail( "furrow must be positive" );
    return TRUE;
}

const char *const *CBarkTexture::ExtraFields( void ) const
{
    static const char *const astrFields[] = { "axis", "length", "furrow", NULL };

    return astrFields;
}
