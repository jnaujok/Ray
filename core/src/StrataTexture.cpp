#include "Globals.h"

#include "StrataTexture.h"
#include "SharedRelief.h"
#include "SceneJson.h"
#include "SceneSnapshot.h"

#include <math.h>
#include <string>

namespace
{
    const FLT s_anGray[] =
    {
        0.0, 0.0, 0.0,
        1.0, 1.0, 1.0,
    };

    const char *const s_astrModes[] = { "height", "beds" };
}

CStrataTexture::CStrataTexture( void ) :
    CSolidTexture( s_anGray, 2, 0.6 ),
    m_oAxis( 0.0, 1.0, 0.0 ),
    m_nEdge( 0.12 ),
    m_nMode( 0 )
{
}

FLT CStrataTexture::Pattern( FLT nX, FLT nY, FLT nZ ) const
{
    CVector oAxis( m_oAxis );

    return RayShared::StrataPattern<FLT>( m_anPermute, m_nOctaves, m_nTurbulence, m_nEdge,
                                          RayShared::Vec3<FLT>( oAxis.GetX(), oAxis.GetY(), oAxis.GetZ() ), m_nMode, nX, nY, nZ );
}

void CStrataTexture::SnapshotExtra( RaySnapshot::STexture &oTexture ) const
{
    CVector oAxis( m_oAxis );

    oTexture.anAxis[ 0 ] = (double)oAxis.GetX();
    oTexture.anAxis[ 1 ] = (double)oAxis.GetY();
    oTexture.anAxis[ 2 ] = (double)oAxis.GetZ();
    oTexture.anCavity[ 0 ] = (double)m_nEdge;
    oTexture.nMode = m_nMode;
}

void CStrataTexture::ExtraToJson( IASLib::CObjectNode &oNode ) const
{
    oNode.put( "mode", s_astrModes[ m_nMode ] );
    RayJson::PutVector( oNode, "axis", m_oAxis );
    RayJson::PutNumber( oNode, "edge", m_nEdge );
}

BOOL CStrataTexture::ExtraFromJson( const IASLib::CJsonNode &oNode )
{
    std::string strMode( s_astrModes[ m_nMode ] );

    if ( ! RayJson::GetString( oNode, "mode", strMode, FALSE ) )
        return FALSE;
    if ( strMode != s_astrModes[ 0 ] && strMode != s_astrModes[ 1 ] )
    {
        RayJson::CWhere oWhere( "mode" );

        return RayJson::Fail( "must be \"height\" or \"beds\"" );
    }
    m_nMode = ( strMode == s_astrModes[ 1 ] ) ? 1 : 0;
    if ( ! RayJson::GetVector( oNode, "axis", m_oAxis, FALSE ) )
        return FALSE;
    if ( m_oAxis.Magnitude() == 0.0 )
        return RayJson::Fail( "axis can't be [0, 0, 0]" );
    m_oAxis.Normalize();
    if ( ! RayJson::GetNumber( oNode, "edge", m_nEdge, FALSE ) )
        return FALSE;
    if ( ! ( m_nEdge > 0.0 && m_nEdge <= 1.0 ) )
        return RayJson::Fail( "edge must be more than 0 and no more than 1, how much of a bed the step to the next takes" );
    return TRUE;
}

const char *const *CStrataTexture::ExtraFields( void ) const
{
    static const char *const astrFields[] = { "mode", "axis", "edge", NULL };

    return astrFields;
}
