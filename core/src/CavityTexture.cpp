/*************************************************************************
*   CCavityTexture                                                       *
*                                                                        *
*   See CavityTexture.h.                                                 *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#include "Globals.h"

#include "CavityTexture.h"
#include "Objects.h"
#include "SceneJson.h"

#include <math.h>

CCavityTexture::CCavityTexture( void ) :
m_oSurface( 0.8, 0.8, 0.8 ),
m_oColor( 0.9, 0.88, 0.84 ),
m_nLow( 0.2 ),
m_nHigh( 1.0 ),
m_nAmount( 1.0 ),
m_nMode( MODE_CAVITY ),
m_nDistance( DEFAULT_DISTANCE ),
m_nCorner( DEFAULT_CORNER ),
m_nAngle( 20.0 ),
m_nSoftness( 10.0 ),
m_nJitter( 0.0 ),
m_bWorn( FALSE ),
m_oWorn( 1.0, 1.0, 1.0 ),
m_nWornTo( -1.0 )
{
}

CColor CCavityTexture::ColorAt( const STexturePoint &oAt ) const
{
    CColor oBase = m_pTexture ? m_pTexture->ColorAt( oAt ) : m_oSurface;
    FLT    nCavity = 0.0;

    if ( ! oAt.pSurface )
        return oBase;

    CVector oHit( oAt.oHit );
    FLT     nLow = m_nLow, nHigh = m_nHigh;

    if ( ! oAt.pSurface->SurfaceCavity( oHit, m_nMode, m_nDistance, m_nCorner, nCavity ) )
        return oBase;
    if ( m_nMode == MODE_FACING )
    {
            // How far the normal turns from the surface's broad shape's.
        nLow = m_nAngle - 0.5 * m_nSoftness;
        nHigh = m_nAngle + 0.5 * m_nSoftness;
    }

    if ( m_pNoise && m_nJitter != 0.0 )
    {
        CColor oNoise = m_pNoise->ColorAt( oAt );
        FLT    nShift = m_nJitter * ( 2.0 * ( oNoise.GetR() + oNoise.GetG() + oNoise.GetB() ) / 3.0 - 1.0 );

        nLow += nShift;
        nHigh += nShift;
    }

        // A smooth step from low to high.
    FLT nT = ( nHigh > nLow ) ? ( nCavity - nLow ) / ( nHigh - nLow ) : ( nCavity >= nHigh ? 1.0 : 0.0 );

    nT = (std::max)( 0.0, (std::min)( 1.0, nT ) );
    nT = nT * nT * ( 3.0 - 2.0 * nT ) * m_nAmount;

    if ( m_bWorn )
    {
            // Handled smooth: the worn color multiplied in, wholly at 0,
            // fading out by wornTo.
        FLT nW;

        if ( m_nMode == MODE_HEIGHT )
        {
                // Darker the higher it stands above its average surface:
                // wholly at wornTo (default high) above it.
            FLT nTo = ( m_nWornTo >= 0.0 ) ? m_nWornTo : (std::max)( nHigh, 0.0 );

            nW = ( nTo > 0.0 ) ? (std::max)( 0.0, (std::min)( 1.0, -nCavity / nTo ) ) : ( nCavity < 0.0 ? 1.0 : 0.0 );
        }
        else
        {
            FLT nTo = ( m_nWornTo >= 0.0 ) ? m_nWornTo : nLow;

            nW = ( nTo > 0.0 ) ? 1.0 - (std::max)( 0.0, (std::min)( 1.0, nCavity / nTo ) ) : ( nCavity <= 0.0 ? 1.0 : 0.0 );
        }
        CColor oWorn( m_oWorn );

        nW = nW * nW * ( 3.0 - 2.0 * nW );
        oBase = CColor( oBase.GetR() * ( 1.0 + nW * ( oWorn.GetR() - 1.0 ) ), oBase.GetG() * ( 1.0 + nW * ( oWorn.GetG() - 1.0 ) ),
                        oBase.GetB() * ( 1.0 + nW * ( oWorn.GetB() - 1.0 ) ) );
    }

    CColor oColor( m_oColor );

    return CColor( oBase.GetR() + nT * ( oColor.GetR() - oBase.GetR() ), oBase.GetG() + nT * ( oColor.GetG() - oBase.GetG() ),
                   oBase.GetB() + nT * ( oColor.GetB() - oBase.GetB() ) );
}

void CCavityTexture::ToJson( IASLib::CObjectNode &oNode ) const
{
    if ( m_pTexture )
        m_pTexture->Write( oNode, "texture" );
    else
    {
        CColor oSurface( m_oSurface );

        RayJson::PutColor( oNode, "surface", oSurface );
    }

    CColor oColor( m_oColor );

    RayJson::PutColor( oNode, "color", oColor );
    if ( m_nMode == MODE_HEIGHT )
        oNode.put( "mode", "height" );
    if ( m_nMode != MODE_CAVITY )
    {
        if ( m_nDistance != DEFAULT_DISTANCE )
            oNode.put( "distance", RayJson::Rounded( m_nDistance ) );
        if ( m_nCorner != DEFAULT_CORNER )
            oNode.put( "corner", RayJson::Rounded( m_nCorner ) );
    }
    if ( m_nMode == MODE_FACING )
    {
        oNode.put( "mode", "facing" );
        oNode.put( "angle", RayJson::Rounded( m_nAngle ) );
        oNode.put( "softness", RayJson::Rounded( m_nSoftness ) );
    }
    else
    {
        oNode.put( "low", RayJson::Rounded( m_nLow ) );
        oNode.put( "high", RayJson::Rounded( m_nHigh ) );
    }
    if ( m_nAmount != 1.0 )
        oNode.put( "amount", RayJson::Rounded( m_nAmount ) );
    if ( m_bWorn )
    {
        CColor oWorn( m_oWorn );

        RayJson::PutColor( oNode, "worn", oWorn );
        if ( m_nWornTo >= 0.0 )
            oNode.put( "wornTo", RayJson::Rounded( m_nWornTo ) );
    }
    if ( m_pNoise )
    {
        m_pNoise->Write( oNode, "noise" );
        oNode.put( "jitter", RayJson::Rounded( m_nJitter ) );
    }
}

BOOL CCavityTexture::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "type", "texture", "surface", "color", "low", "high", "amount", "mode", "angle", "softness", "noise", "jitter", "worn", "wornTo", "distance", "corner", NULL };
    static const char *const astrModes[] = { "cavity", "facing", "height" };
    std::string              strMode = astrModes[ m_nMode ];

    if ( ! RayJson::OnlyFields( oNode, astrFields ) || ! RayJson::GetColor( oNode, "surface", m_oSurface, FALSE ) ||
         ! RayJson::GetColor( oNode, "color", m_oColor, FALSE ) || ! RayJson::GetNumber( oNode, "low", m_nLow, FALSE ) ||
         ! RayJson::GetNumber( oNode, "high", m_nHigh, FALSE ) || ! RayJson::GetNumber( oNode, "amount", m_nAmount, FALSE ) ||
         ! RayJson::GetString( oNode, "mode", strMode, FALSE ) || ! RayJson::GetNumber( oNode, "angle", m_nAngle, FALSE ) ||
         ! RayJson::GetNumber( oNode, "softness", m_nSoftness, FALSE ) || ! RayJson::GetNumber( oNode, "jitter", m_nJitter, FALSE ) )
        return FALSE;
    if ( ! RayJson::GetNumber( oNode, "distance", m_nDistance, FALSE ) || ! RayJson::GetNumber( oNode, "corner", m_nCorner, FALSE ) )
        return FALSE;
    if ( m_nDistance <= 0.0 || m_nCorner < 0.0 || m_nCorner > 180.0 )
        return RayJson::Fail( "distance must be positive and corner from 0 to 180" );
    m_bWorn = oNode.get( "worn" ) ? TRUE : FALSE;
    if ( ! RayJson::GetColor( oNode, "worn", m_oWorn, FALSE ) || ! RayJson::GetNumber( oNode, "wornTo", m_nWornTo, FALSE ) )
        return FALSE;
    if ( oNode.get( "wornTo" ) && ( ! m_bWorn || m_nWornTo < 0.0 ) )
        return RayJson::Fail( "wornTo goes with worn and must not be negative" );
    if ( ( oNode.get( "noise" ) != NULL ) != ( oNode.get( "jitter" ) != NULL ) )
        return RayJson::Fail( "noise and jitter go together" );
    if ( strMode != "cavity" && strMode != "facing" && strMode != "height" )
        return RayJson::Fail( "mode must be \"cavity\", \"facing\" or \"height\"" );
    m_nMode = ( strMode == "facing" ) ? MODE_FACING : ( strMode == "height" ) ? MODE_HEIGHT : MODE_CAVITY;
    if ( m_nMode == MODE_FACING && ( oNode.get( "low" ) || oNode.get( "high" ) ) )
        return RayJson::Fail( "low and high are for \"mode\": \"cavity\" and \"height\"; \"facing\" takes angle and softness" );
    if ( m_nMode == MODE_CAVITY && ( oNode.get( "distance" ) || oNode.get( "corner" ) ) )
        return RayJson::Fail( "distance and corner are for \"mode\": \"facing\" and \"height\"" );
    if ( m_nMode != MODE_FACING && ( oNode.get( "angle" ) || oNode.get( "softness" ) ) )
        return RayJson::Fail( "angle and softness are for \"mode\": \"facing\"" );
    if ( m_nAngle < 0.0 || m_nAngle > 180.0 || m_nSoftness < 0.0 )
        return RayJson::Fail( "angle must be from 0 to 180 and softness not negative" );
    if ( oNode.get( "texture" ) && oNode.get( "surface" ) )
        return RayJson::Fail( "give \"texture\" or \"surface\", not both" );
    if ( m_nAmount < 0.0 || m_nAmount > 1.0 )
        return RayJson::Fail( "amount must be from 0 to 1" );
    if ( m_nHigh < m_nLow )
        return RayJson::Fail( "high must not be less than low" );
    m_pTexture.reset();
    if ( oNode.get( "texture" ) )
    {
        RayJson::CWhere oWhere( "texture" );
        CTexture       *pNew = CTexture::Read( *oNode.get( "texture" ) );

        if ( ! pNew )
            return FALSE;
        m_pTexture.reset( pNew );
    }
    m_pNoise.reset();
    if ( oNode.get( "noise" ) )
    {
        RayJson::CWhere oWhere( "noise" );
        CTexture       *pNew = CTexture::Read( *oNode.get( "noise" ) );

        if ( ! pNew )
            return FALSE;
        m_pNoise.reset( pNew );
    }
    return TRUE;
}
