/*************************************************************************
*   RayKeys                                                              *
*                                                                        *
*   Keyframe tracks and the scene's animation setting. See Keyframes.h.  *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#include "Globals.h"

#include "Keyframes.h"
#include "SceneJson.h"

#include <math.h>

namespace
{
    const char *const s_astrInterpolations[] = { "smooth", "linear", "step" };
}

BOOL RayKeys::ParseInterpolation( const std::string &strName, EInterpolation &nInterpolation )
{
    for ( int nIndex = 0; nIndex < 3; nIndex++ )
    {
        if ( strName == s_astrInterpolations[ nIndex ] )
        {
            nInterpolation = (EInterpolation)nIndex;
            return TRUE;
        }
    }
    return RayJson::Fail( "unknown interpolation \"" + strName + "\" (smooth, linear or step)" );
}

const char *RayKeys::InterpolationName( EInterpolation nInterpolation )
{
    return s_astrInterpolations[ (int)nInterpolation ];
}

void RayKeys::CTrack::Add( FLT nFrame, const FLT *anValues, BOOL bEase )
{
    SKey oKey;

    oKey.nFrame = nFrame;
    for ( int nIndex = 0; nIndex < 3; nIndex++ )
        oKey.anValues[ nIndex ] = ( nIndex < m_nValues ) ? anValues[ nIndex ] : 0.0;
    oKey.bEase = bEase;
    m_aoKeys.push_back( oKey );
}

void RayKeys::CTrack::At( FLT nFrame, EInterpolation nInterpolation, FLT *anOut ) const
{
    size_t nKeys = m_aoKeys.size();

    for ( int nIndex = 0; nIndex < m_nValues; nIndex++ )
        anOut[ nIndex ] = 0.0;
    if ( nKeys == 0 )
        return;
    if ( nKeys == 1 || nFrame <= m_aoKeys[ 0 ].nFrame )
    {
        for ( int nIndex = 0; nIndex < m_nValues; nIndex++ )
            anOut[ nIndex ] = m_aoKeys[ 0 ].anValues[ nIndex ];
        return;
    }
    if ( nFrame >= m_aoKeys[ nKeys - 1 ].nFrame )
    {
        for ( int nIndex = 0; nIndex < m_nValues; nIndex++ )
            anOut[ nIndex ] = m_aoKeys[ nKeys - 1 ].anValues[ nIndex ];
        return;
    }

        // The span nFrame is in: keys nSpan and nSpan + 1.
    size_t nSpan = 0;

    while ( nSpan + 2 < nKeys && nFrame >= m_aoKeys[ nSpan + 1 ].nFrame )
        nSpan++;

    const SKey &oFrom = m_aoKeys[ nSpan ];
    const SKey &oTo = m_aoKeys[ nSpan + 1 ];
    FLT         nLength = oTo.nFrame - oFrom.nFrame;
    FLT         nS = ( nFrame - oFrom.nFrame ) / nLength;

    if ( nInterpolation == STEP )
    {
        for ( int nIndex = 0; nIndex < m_nValues; nIndex++ )
            anOut[ nIndex ] = oFrom.anValues[ nIndex ];
        return;
    }
    if ( nInterpolation == LINEAR )
    {
        for ( int nIndex = 0; nIndex < m_nValues; nIndex++ )
            anOut[ nIndex ] = oFrom.anValues[ nIndex ] + ( ( oTo.anValues[ nIndex ] - oFrom.anValues[ nIndex ] ) * nS );
        return;
    }

        // A cubic Hermite span whose tangents (per frame) are a Catmull-Rom
        // curve's for keys unevenly spaced: the slope from the key before to
        // the key after, or at the ends the span's own slope. An eased key's
        // tangent is zero.
    FLT nS2 = nS * nS;
    FLT nS3 = nS2 * nS;
    FLT nH00 = ( 2.0 * nS3 ) - ( 3.0 * nS2 ) + 1.0;
    FLT nH10 = nS3 - ( 2.0 * nS2 ) + nS;
    FLT nH01 = ( -2.0 * nS3 ) + ( 3.0 * nS2 );
    FLT nH11 = nS3 - nS2;

    for ( int nIndex = 0; nIndex < m_nValues; nIndex++ )
    {
        FLT nP0 = oFrom.anValues[ nIndex ];
        FLT nP1 = oTo.anValues[ nIndex ];
        FLT nM0 = 0.0;
        FLT nM1 = 0.0;

        if ( ! oFrom.bEase )
        {
            if ( nSpan == 0 )
                nM0 = ( nP1 - nP0 ) / nLength;
            else
            {
                const SKey &oBefore = m_aoKeys[ nSpan - 1 ];

                nM0 = ( nP1 - oBefore.anValues[ nIndex ] ) / ( oTo.nFrame - oBefore.nFrame );
            }
        }
        if ( ! oTo.bEase )
        {
            if ( nSpan + 2 >= nKeys )
                nM1 = ( nP1 - nP0 ) / nLength;
            else
            {
                const SKey &oAfter = m_aoKeys[ nSpan + 2 ];

                nM1 = ( oAfter.anValues[ nIndex ] - nP0 ) / ( oAfter.nFrame - oFrom.nFrame );
            }
        }
        anOut[ nIndex ] = ( nH00 * nP0 ) + ( nH10 * nLength * nM0 ) + ( nH01 * nP1 ) + ( nH11 * nLength * nM1 );
    }
}

void RayKeys::SAnimation::ToJson( IASLib::CObjectNode &oNode ) const
{
    RayJson::PutNumber( oNode, "start", nStart );
    RayJson::PutNumber( oNode, "end", nEnd );
    if ( nStep != 1.0 )
        RayJson::PutNumber( oNode, "step", nStep );
    RayJson::PutNumber( oNode, "fps", nFps );
    RayJson::PutNumber( oNode, "frame", nFrame );
    if ( nShutter > 0.0 )
        RayJson::PutNumber( oNode, "shutter", nShutter );
}

BOOL RayKeys::SAnimation::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "start", "end", "step", "fps", "frame", "shutter", NULL };
    SAnimation oRead;

    oRead.bOn = TRUE;
    if ( ! RayJson::OnlyFields( oNode, astrFields ) ||
         ! RayJson::GetNumber( oNode, "start", oRead.nStart, FALSE ) )
        return FALSE;
    oRead.nEnd = oRead.nStart;
    oRead.nFrame = oRead.nStart;
    if ( ! RayJson::GetNumber( oNode, "end", oRead.nEnd, FALSE ) ||
         ! RayJson::GetNumber( oNode, "step", oRead.nStep, FALSE ) ||
         ! RayJson::GetNumber( oNode, "fps", oRead.nFps, FALSE ) ||
         ! RayJson::GetNumber( oNode, "frame", oRead.nFrame, FALSE ) ||
         ! RayJson::GetNumber( oNode, "shutter", oRead.nShutter, FALSE ) )
        return FALSE;
    if ( ! isfinite( (double)oRead.nStart ) || ! isfinite( (double)oRead.nEnd ) || ! isfinite( (double)oRead.nFrame ) )
        return RayJson::Fail( "start, end and frame must be numbers" );
    if ( oRead.nEnd < oRead.nStart )
        return RayJson::Fail( "end can't come before start" );
    if ( ! ( oRead.nStep > 0.0 ) )
        return RayJson::Fail( "step must be above 0" );
    if ( ! ( oRead.nFps > 0.0 ) )
        return RayJson::Fail( "fps must be above 0" );
    if ( ! ( oRead.nShutter >= 0.0 && oRead.nShutter <= 1.0 ) )
        return RayJson::Fail( "shutter is the share of a frame it is open, from 0 to 1" );
    if ( oRead.FrameCount() > 1000000 )
        return RayJson::Fail( "the range holds more than a million frames" );
    *this = oRead;
    return TRUE;
}

int RayKeys::SAnimation::FrameCount( void ) const
{
    double nCount = floor( ( (double)nEnd - (double)nStart ) / (double)nStep + 1.0e-9 ) + 1.0;

    return ( nCount > 1.0e7 ) ? 10000000 : (int)nCount;
}
