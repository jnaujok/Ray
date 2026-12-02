#include "Globals.h"

#include "CheckerTexture.h"
#include "SceneJson.h"

#include <algorithm>
#include <math.h>

    // Solid checks are moved this far (in sizes) off the scene's grid, so a
    // surface lying exactly on a boundary, such as a floor at y = 0, doesn't
    // flicker between two cubes with rounding.
#define SOLID_SHIFT     1e-6

CCheckerTexture::CCheckerTexture( void ) :
    m_nSize( 1.0 ),
    m_bSolid( FALSE )
{
    m_aoColors[ 0 ].Set( 0.0, 0.0, 0.0 );
    m_aoColors[ 1 ].Set( 1.0, 1.0, 1.0 );
}

namespace
{
        // How much of [nX - nWidth / 2, nX + nWidth / 2] lies in odd squares
        // (those from an odd whole number up to the next), 0 to 1: the
        // integral of the odd squares up to x, floor( x / 2 ) plus how far x
        // is into an odd square, at each end.
    double OddUpTo( double nX )
    {
        double nPairs = floor( nX / 2.0 );

        return nPairs + (std::max)( nX - ( 2.0 * nPairs ) - 1.0, 0.0 );
    }

    double OddShare( double nX, double nWidth )
    {
        return ( OddUpTo( nX + ( nWidth / 2.0 ) ) - OddUpTo( nX - ( nWidth / 2.0 ) ) ) / nWidth;
    }

        // Filters narrower than this (in squares) look up the point alone.
    const double NARROWEST = 1e-6;
}

CColor CCheckerTexture::ColorAt( const STexturePoint &oAt ) const
{
    long long nSum;

        // With a footprint (texture filtering), the share of the patch it
        // covers that is in the second color's squares, over a box as wide
        // as the footprint: each axis's share of odd squares, combined as
        // the checks are (odd when an odd number of axes are).
    oAt.Widths();
    BOOL bSolid = ( m_bSolid || ! oAt.bHasUV ) ? TRUE : FALSE;

    if ( bSolid ? ( oAt.nWidth / m_nSize > NARROWEST ) : ( (std::max)( oAt.nDU, oAt.nDV ) / m_nSize > NARROWEST ) )
    {
        double nEven;   // the product over axes of ( 1 - 2 * odd share )

        if ( bSolid )
        {
            CVector oPoint( oAt.oPoint );
            double  nWidth = (double)( oAt.nWidth / m_nSize );

            nEven = ( 1.0 - 2.0 * OddShare( (double)( oPoint.GetX() / m_nSize ) + SOLID_SHIFT, nWidth ) ) *
                    ( 1.0 - 2.0 * OddShare( (double)( oPoint.GetY() / m_nSize ) + SOLID_SHIFT, nWidth ) ) *
                    ( 1.0 - 2.0 * OddShare( (double)( oPoint.GetZ() / m_nSize ) + SOLID_SHIFT, nWidth ) );
        }
        else
        {
            double nU = (double)( oAt.nU / m_nSize ), nWidthU = (double)( oAt.nDU / m_nSize );
            double nV = (double)( oAt.nV / m_nSize ), nWidthV = (double)( oAt.nDV / m_nSize );
            double nShareU = ( nWidthU > NARROWEST ) ? OddShare( nU, nWidthU ) : (double)( (long long)floor( nU ) & 1 );
            double nShareV = ( nWidthV > NARROWEST ) ? OddShare( nV, nWidthV ) : (double)( (long long)floor( nV ) & 1 );

            nEven = ( 1.0 - 2.0 * nShareU ) * ( 1.0 - 2.0 * nShareV );
        }

        FLT nOdd = (FLT)( ( 1.0 - nEven ) / 2.0 );

        CColor oEven( m_aoColors[ 0 ] );
        CColor oOddColor( m_aoColors[ 1 ] );

        return ( oEven * ( 1.0 - nOdd ) ) + ( oOddColor * nOdd );
    }

    if ( m_bSolid || ! oAt.bHasUV )
    {
        CVector oPoint( oAt.oPoint );

        nSum = (long long)floor( (double)( oPoint.GetX() / m_nSize ) + SOLID_SHIFT ) +
               (long long)floor( (double)( oPoint.GetY() / m_nSize ) + SOLID_SHIFT ) +
               (long long)floor( (double)( oPoint.GetZ() / m_nSize ) + SOLID_SHIFT );
    }
    else
        nSum = (long long)floor( (double)( oAt.nU / m_nSize ) ) + (long long)floor( (double)( oAt.nV / m_nSize ) );

    return m_aoColors[ ( nSum & 1 ) ? 1 : 0 ];
}

void CCheckerTexture::ToJson( IASLib::CObjectNode &oNode ) const
{
    IASLib::CArrayNode *pColors = oNode.putArray( "colors" );

    for ( int nIndex = 0; nIndex < 2; nIndex++ )
    {
        CColor oColor( m_aoColors[ nIndex ] );
        pColors->addArray()->add( (double)oColor.GetR() )->add( (double)oColor.GetG() )->add( (double)oColor.GetB() );
    }
    RayJson::PutNumber( oNode, "size", m_nSize );
    RayJson::PutBool( oNode, "solid", m_bSolid );
}

BOOL CCheckerTexture::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "colors", "size", "solid", NULL };

    if ( ! RayJson::OnlyFields( oNode, astrFields ) ||
         ! RayJson::GetNumber( oNode, "size", m_nSize, FALSE ) ||
         ! RayJson::GetBool( oNode, "solid", m_bSolid, FALSE ) )
        return FALSE;
    if ( ! ( m_nSize > 0.0 ) )
        return RayJson::Fail( "size must be positive" );

    const IASLib::CJsonNode *pColors = oNode.get( "colors" );

    if ( pColors )
    {
        RayJson::CWhere oWhere( "colors" );

        if ( ! pColors->isArray() || pColors->size() != 2 )
            return RayJson::Fail( "must be an array of two colors" );
        for ( int nIndex = 0; nIndex < 2; nIndex++ )
        {
            RayJson::CWhere oElement( "", nIndex );
            CVector         oColor;

            if ( ! RayJson::ToVector( *pColors->get( nIndex ), oColor ) )
                return FALSE;
            m_aoColors[ nIndex ].Set( oColor.GetX(), oColor.GetY(), oColor.GetZ() );
        }
    }
    return TRUE;
}
