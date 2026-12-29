#include "Globals.h"

#include "BricksTexture.h"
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

    const char *const s_astrModes[] = { "height", "bricks" };
}

CBricksTexture::CBricksTexture( void ) :
    CSolidTexture( s_anGray, 2, 0.0 ),
    m_anBrick{ 0.215, 0.065, 0.01, 0.006, 0.5, 0.25 },
    m_nMode( 0 ),
    m_nAxis( 1 ),
    m_bSolid( TRUE )
{
}

CColor CBricksTexture::ColorAt( const STexturePoint &oAt ) const
{
        // On the surface, u and v are along and up the wall.
    if ( ! m_bSolid && oAt.bHasUV )
    {
        STexturePoint oFlat( oAt );
        FLT           anFlat[ 3 ] = { 0.0, 0.0, 0.0 };

        anFlat[ m_nAxis ] = oAt.nV;
        anFlat[ ( m_nAxis == 0 ) ? 1 : 0 ] = oAt.nU;
        oFlat.oPoint = CVector( anFlat[ 0 ], anFlat[ 1 ], anFlat[ 2 ] );
        return CSolidTexture::ColorAt( oFlat );
    }
    return CSolidTexture::ColorAt( oAt );
}

FLT CBricksTexture::Pattern( FLT nX, FLT nY, FLT nZ ) const
{
    return RayShared::BricksPattern<FLT>( m_anPermute, m_nTurbulence, m_anBrick, m_nAxis, m_nMode, nX, nY, nZ );
}

void CBricksTexture::SnapshotExtra( RaySnapshot::STexture &oTexture ) const
{
    for ( int nIndex = 0; nIndex < 6; nIndex++ )
        oTexture.anCavity[ nIndex ] = (double)m_anBrick[ nIndex ];
    oTexture.nMode = ( m_nAxis * 2 ) + m_nMode;
    oTexture.bUV = m_bSolid ? 0 : 1;
}

void CBricksTexture::ExtraToJson( IASLib::CObjectNode &oNode ) const
{
    static const char *const astrAxes[] = { "x", "y", "z" };

    oNode.put( "mode", s_astrModes[ m_nMode ] );
    oNode.put( "axis", astrAxes[ m_nAxis ] );
    RayJson::PutBool( oNode, "solid", m_bSolid );
    oNode.putArray( "brick" )->add( (double)m_anBrick[ 0 ] )->add( (double)m_anBrick[ 1 ] );
    RayJson::PutNumber( oNode, "mortar", m_anBrick[ 2 ] );
    RayJson::PutNumber( oNode, "bevel", m_anBrick[ 3 ] );
    RayJson::PutNumber( oNode, "bond", m_anBrick[ 4 ] );
    RayJson::PutNumber( oNode, "uneven", m_anBrick[ 5 ] );
}

BOOL CBricksTexture::ExtraFromJson( const IASLib::CJsonNode &oNode )
{
    std::string strMode( s_astrModes[ m_nMode ] );

    if ( ! RayJson::GetString( oNode, "mode", strMode, FALSE ) )
        return FALSE;
    if ( strMode != s_astrModes[ 0 ] && strMode != s_astrModes[ 1 ] )
    {
        RayJson::CWhere oWhere( "mode" );

        return RayJson::Fail( "must be \"height\" or \"bricks\"" );
    }
    m_nMode = ( strMode == s_astrModes[ 1 ] ) ? 1 : 0;

    std::string strAxis( 1, (char)( 'x' + m_nAxis ) );

    if ( ! RayJson::GetString( oNode, "axis", strAxis, FALSE ) || ! RayJson::GetBool( oNode, "solid", m_bSolid, FALSE ) )
        return FALSE;
    if ( strAxis != "x" && strAxis != "y" && strAxis != "z" )
        return RayJson::Fail( "axis must be \"x\", \"y\" or \"z\", the way the courses go up" );
    m_nAxis = strAxis[ 0 ] - 'x';

    const IASLib::CJsonNode *pBrick = oNode.get( "brick" );

    if ( pBrick )
    {
        RayJson::CWhere oWhere( "brick" );

        if ( ! pBrick->isArray() || pBrick->size() != 2 || ! pBrick->get( 0 )->isNumber() || ! pBrick->get( 1 )->isNumber() ||
             ! ( pBrick->get( 0 )->doubleValue() > 0.0 ) || ! ( pBrick->get( 1 )->doubleValue() > 0.0 ) )
            return RayJson::Fail( "must be [length, height], both more than 0" );
        m_anBrick[ 0 ] = (FLT)pBrick->get( 0 )->doubleValue();
        m_anBrick[ 1 ] = (FLT)pBrick->get( 1 )->doubleValue();
    }
    if ( ! RayJson::GetNumber( oNode, "mortar", m_anBrick[ 2 ], FALSE ) || ! RayJson::GetNumber( oNode, "bevel", m_anBrick[ 3 ], FALSE ) ||
         ! RayJson::GetNumber( oNode, "bond", m_anBrick[ 4 ], FALSE ) || ! RayJson::GetNumber( oNode, "uneven", m_anBrick[ 5 ], FALSE ) )
        return FALSE;
    if ( ! ( m_anBrick[ 2 ] >= 0.0 ) )
        return RayJson::Fail( "mortar can't be negative" );
    if ( ! ( m_anBrick[ 3 ] > 0.0 ) )
        return RayJson::Fail( "bevel must be positive" );
    if ( ! ( m_anBrick[ 4 ] >= 0.0 && m_anBrick[ 4 ] <= 1.0 ) )
        return RayJson::Fail( "bond must be from 0 to 1, how much of a brick each course is moved on" );
    if ( ! ( m_anBrick[ 5 ] >= 0.0 && m_anBrick[ 5 ] <= 1.0 ) )
        return RayJson::Fail( "uneven must be from 0 to 1" );
    return TRUE;
}

const char *const *CBricksTexture::ExtraFields( void ) const
{
    static const char *const astrFields[] = { "mode", "axis", "solid", "brick", "mortar", "bevel", "bond", "uneven", NULL };

    return astrFields;
}
