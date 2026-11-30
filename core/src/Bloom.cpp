/*************************************************************************
*   CBloom                                                               *
*                                                                        *
*   The glow round bright lights in a photograph. See Bloom.h.           *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

    #include "Globals.h"

#include "Bloom.h"
#include "FilmColorModel.h"
#include "SceneJson.h"

void CBloom::Apply( std::vector<FLT> &anColors, int nWidth, int nHeight ) const
{
    size_t  nPixels = (size_t)( nWidth > 0 ? nWidth : 0 ) * (size_t)( nHeight > 0 ? nHeight : 0 );

    if ( ! IsOn() || nPixels == 0 || anColors.size() < nPixels * 3 )
        return;

    FLT                 nWide = m_nRadius * (FLT)nWidth;
    FLT                 nNarrow = nWide * 0.25;
    std::vector<FLT>    anBright( nPixels );

    for ( int nChannel = 0; nChannel < 3; nChannel++ )
    {
            // The light above the threshold spreads; the rest stays.
        for ( size_t nIndex = 0; nIndex < nPixels; nIndex++ )
        {
            FLT nOver = anColors[ nIndex * 3 + (size_t)nChannel ] - m_nThreshold;

            anBright[ nIndex ] = ( nOver > 0.0 ) ? nOver : 0.0;
        }
        CFilmColorModel::Spread( anBright, nWidth, nHeight, m_nStrength * 0.6, nNarrow, m_nStrength * 0.4, nWide );
        for ( size_t nIndex = 0; nIndex < nPixels; nIndex++ )
        {
            FLT &nValue = anColors[ nIndex * 3 + (size_t)nChannel ];
            FLT  nOver = nValue - m_nThreshold;

            nValue = nValue - ( ( nOver > 0.0 ) ? nOver : 0.0 ) + anBright[ nIndex ];
        }
    }
}

void CBloom::ToJson( IASLib::CObjectNode &oNode ) const
{
    RayJson::PutNumber( oNode, "strength", m_nStrength );
    RayJson::PutNumber( oNode, "radius", m_nRadius );
    RayJson::PutNumber( oNode, "threshold", m_nThreshold );
}

BOOL CBloom::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "strength", "radius", "threshold", NULL };
    FLT nStrength = m_nStrength;
    FLT nRadius = m_nRadius;
    FLT nThreshold = m_nThreshold;

    if ( ! oNode.isObject() )
        return RayJson::Fail( "must be an object with a \"strength\"" );
    if ( ! RayJson::OnlyFields( oNode, astrFields ) ||
         ! RayJson::GetNumber( oNode, "strength", nStrength, TRUE ) ||
         ! RayJson::GetNumber( oNode, "radius", nRadius, FALSE ) ||
         ! RayJson::GetNumber( oNode, "threshold", nThreshold, FALSE ) )
        return FALSE;
    if ( ! ( nStrength >= 0.0 && nStrength <= 1.0 ) )
    {
        RayJson::CWhere oWhere( "strength" );

        return RayJson::Fail( "must be from 0 to 1" );
    }
    if ( ! ( nRadius > 0.0 && nRadius <= 0.1 ) )
    {
        RayJson::CWhere oWhere( "radius" );

        return RayJson::Fail( "must be more than 0 and at most 0.1 (a share of the image's width)" );
    }
    if ( ! ( nThreshold >= 0.0 && nThreshold <= 1.0e6 ) )
    {
        RayJson::CWhere oWhere( "threshold" );

        return RayJson::Fail( "must be from 0 to 1000000" );
    }
    m_nStrength = nStrength;
    m_nRadius = nRadius;
    m_nThreshold = nThreshold;
    return TRUE;
}
