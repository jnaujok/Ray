/*************************************************************************
*   CAdaptiveSampler                                                     *
*                                                                        *
*   Rays where they are needed. See AdaptiveSampler.h.                   *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#include "Globals.h"

#include "AdaptiveSampler.h"
#include "Color.h"
#include "PixelWriter.h"
#include "RayCountMap.h"
#include "Rays.h"
#include "Sampling.h"
#include "SceneJson.h"

#include <math.h>

#define MAXIMUM_RAYS        4096

CAdaptiveSampler::CAdaptiveSampler( void ) :
    m_nMinimum( 9 ),
    m_nMaximum( 64 ),
    m_nThreshold( 0.01 ),
    m_nSeed( 0 ),
    m_nLeft( 0 ),
    m_nTop( 0 ),
    m_nWidth( 0 ),
    m_nHeight( 0 ),
    m_nPixel( 0 ),
    m_nConfidence( 0.0 ),
    m_bChannels( FALSE )
{
    RayShared::AdaptiveStart( m_oState );
    m_adShift[ 0 ] = m_adShift[ 1 ] = 0.0;
}

double CAdaptiveSampler::StudentT( double dConfidence, int nFreedom )
{
    const double dPi = 3.14159265358979323846;
    double dP = 0.5 + ( 0.5 * dConfidence );        // the upper tail's quantile

    if ( nFreedom < 1 )
        nFreedom = 1;
    if ( nFreedom == 1 )
        return tan( dPi * ( dP - 0.5 ) );
    if ( nFreedom == 2 )
        return ( ( 2.0 * dP ) - 1.0 ) / sqrt( 2.0 * dP * ( 1.0 - dP ) );

        // The normal quantile (Acklam's rational approximation).
    static const double a[] = { -3.969683028665376e+01, 2.209460984245205e+02, -2.759285104469687e+02,
                                1.383577518672690e+02, -3.066479806614716e+01, 2.506628277459239e+00 };
    static const double b[] = { -5.447609879822406e+01, 1.615858368580409e+02, -1.556989798598866e+02,
                                6.680131188771972e+01, -1.328068155288572e+01 };
    static const double c[] = { -7.784894002430293e-03, -3.223964580411365e-01, -2.400758277161838e+00,
                                -2.549732539343734e+00, 4.374664141464968e+00, 2.938163982698783e+00 };
    static const double d[] = { 7.784695709041462e-03, 3.224671290700398e-01, 2.445134137142996e+00,
                                3.754408661907416e+00 };
    double dZ;

    if ( dP < 0.97575 )
    {
        double dQ = dP - 0.5;
        double dR = dQ * dQ;

        dZ = ( ( ( ( ( a[ 0 ] * dR + a[ 1 ] ) * dR + a[ 2 ] ) * dR + a[ 3 ] ) * dR + a[ 4 ] ) * dR + a[ 5 ] ) * dQ /
             ( ( ( ( ( b[ 0 ] * dR + b[ 1 ] ) * dR + b[ 2 ] ) * dR + b[ 3 ] ) * dR + b[ 4 ] ) * dR + 1.0 );
    }
    else
    {
        double dQ = sqrt( -2.0 * log( 1.0 - dP ) );

        dZ = -( ( ( ( ( c[ 0 ] * dQ + c[ 1 ] ) * dQ + c[ 2 ] ) * dQ + c[ 3 ] ) * dQ + c[ 4 ] ) * dQ + c[ 5 ] ) /
             ( ( ( ( d[ 0 ] * dQ + d[ 1 ] ) * dQ + d[ 2 ] ) * dQ + d[ 3 ] ) * dQ + 1.0 );
    }

        // Cornish-Fisher: Student's t from the normal quantile.
    double dN = (double)nFreedom;
    double dZ2 = dZ * dZ;
    double dZ3 = dZ2 * dZ;
    double dZ5 = dZ3 * dZ2;
    double dZ7 = dZ5 * dZ2;
    double dZ9 = dZ7 * dZ2;

    return dZ + ( ( dZ3 + dZ ) / ( 4.0 * dN ) )
              + ( ( 5.0 * dZ5 + 16.0 * dZ3 + 3.0 * dZ ) / ( 96.0 * dN * dN ) )
              + ( ( 3.0 * dZ7 + 19.0 * dZ5 + 17.0 * dZ3 - 15.0 * dZ ) / ( 384.0 * dN * dN * dN ) )
              + ( ( 79.0 * dZ9 + 776.0 * dZ7 + 1482.0 * dZ5 - 1920.0 * dZ3 - 945.0 * dZ ) /
                  ( 92160.0 * dN * dN * dN * dN ) );
}

void CAdaptiveSampler::MakeFactors( void )
{
    m_adFactor.clear();
    if ( m_nConfidence > 0.0 )
    {
            // By ray count: the factor for n rays is t at n - 1 degrees of freedom.
        m_adFactor.resize( (size_t)m_nMaximum + 1, 1.0 );
        for ( int nRays = 2; nRays <= m_nMaximum; nRays++ )
            m_adFactor[ (size_t)nRays ] = StudentT( (double)m_nConfidence, nRays - 1 );
    }
}

CPixelSampler *CAdaptiveSampler::Clone( void ) const
{
    CAdaptiveSampler *pCopy = new CAdaptiveSampler;

    pCopy->m_nMinimum = m_nMinimum;
    pCopy->m_nMaximum = m_nMaximum;
    pCopy->m_nThreshold = m_nThreshold;
    pCopy->m_nSeed = m_nSeed;
    pCopy->m_nConfidence = m_nConfidence;
    pCopy->m_bChannels = m_bChannels;
    pCopy->m_adFactor = m_adFactor;
    return pCopy;
}

    // A quarter of the fewest and of the most rays a pixel, but no fewer than
    // 4 (the spread of fewer says little), nor more than it sent already.
CPixelSampler *CAdaptiveSampler::Fewer( void ) const
{
    int nMinimum = ( std::min )( m_nMinimum, ( std::max )( 4, ( m_nMinimum + 3 ) / 4 ) );
    int nMaximum = ( std::max )( nMinimum, ( m_nMaximum + 3 ) / 4 );

    if ( nMinimum == m_nMinimum && nMaximum == m_nMaximum )
        return NULL;

    CAdaptiveSampler *pFewer = static_cast<CAdaptiveSampler *>( Clone() );

    pFewer->m_nMinimum = nMinimum;
    pFewer->m_nMaximum = nMaximum;
    pFewer->MakeFactors();
    return pFewer;
}

long long CAdaptiveSampler::Begin( int nLeft, int nTop, int nWidth, int nHeight )
{
    m_nLeft = nLeft;
    m_nTop = nTop;
    m_nWidth = ( nWidth > 0 && nHeight > 0 ) ? nWidth : 0;
    m_nHeight = ( nWidth > 0 && nHeight > 0 ) ? nHeight : 0;
    m_nPixel = 0;
    StartPixel();

        // At most; how many it makes depends on the image.
    return (long long)m_nMaximum * (long long)m_nWidth * (long long)m_nHeight;
}

void CAdaptiveSampler::StartPixel( void )
{
        // The shared code's (SharedAdaptive.h), as the GPU's.
    RayShared::AdaptiveStart( m_oState );
    if ( m_nWidth > 0 )
    {
        int nX = m_nLeft + ( m_nPixel % m_nWidth );
        int nY = m_nTop + ( m_nPixel / m_nWidth );

        RayShared::AdaptiveShift( RaySampling::Seeded( RayShared::Mix( (uint64_t)(uint32_t)m_nSeed ) ), nX, nY, m_adShift[ 0 ], m_adShift[ 1 ] );
    }
}

BOOL CAdaptiveSampler::NextRay( CScene &oScene, CRay &oRay )
{
    if ( m_nWidth == 0 || m_nPixel >= m_nWidth * m_nHeight )
        return FALSE;

    int     nX = m_nLeft + ( m_nPixel % m_nWidth );
    int     nY = m_nTop + ( m_nPixel / m_nWidth );
    double  dU;
    double  dV;

    RayShared::AdaptivePoint( m_adShift[ 0 ], m_adShift[ 1 ], m_oState.nRays, dU, dV );
    oRay.CreateRayAt( oScene, nX + (FLT)dU, nY + (FLT)dV, nX, nY );
        // Of at most m_nMaximum: a pixel that stops early has taken some of
        // the strata, in a shuffled order, so its wavelengths still spread.
    oRay.SetSampleIndex( m_oState.nRays, m_nMaximum );
    return TRUE;
}

void CAdaptiveSampler::PutSample( CPixelWriter &oWriter, int nTagX, int nTagY, const CColor &oColor )
{
    CColor oSample( oColor );

    if ( RayShared::AdaptiveAdd( m_oState, (double)oSample.GetR(), (double)oSample.GetG(), (double)oSample.GetB(), m_nMinimum, m_nMaximum,
                                 (double)m_nThreshold, m_bChannels ? true : false, m_adFactor.empty() ? NULL : &m_adFactor[ 0 ] ) )
    {
        int nRays = m_oState.nRays;

        CRayCountMap::Record( nTagX, nTagY, nRays );
        oWriter.PutPixel( nTagX, nTagY, CColor( (FLT)( m_oState.adSum[ 0 ] / nRays ), (FLT)( m_oState.adSum[ 1 ] / nRays ),
                                                (FLT)( m_oState.adSum[ 2 ] / nRays ) ) );
        m_nPixel++;
        StartPixel();
    }
}

void CAdaptiveSampler::ToJson( IASLib::CObjectNode &oNode ) const
{
    oNode.put( "min", m_nMinimum );
    oNode.put( "max", m_nMaximum );
    RayJson::PutNumber( oNode, "threshold", m_nThreshold );
    oNode.put( "seed", m_nSeed );
    if ( m_nConfidence > 0.0 )
        RayJson::PutNumber( oNode, "confidence", m_nConfidence );
    if ( m_bChannels )
        oNode.put( "channels", "rgb" );
}

BOOL CAdaptiveSampler::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "min", "max", "threshold", "seed", "confidence", "channels", NULL };
    int nMinimum = m_nMinimum;
    int nMaximum = m_nMaximum;
    FLT nThreshold = m_nThreshold;
    FLT nConfidence = m_nConfidence;
    std::string strChannels = m_bChannels ? "rgb" : "brightness";

    if ( ! oNode.isObject() )
        return TRUE;
    if ( ! RayJson::OnlyFields( oNode, astrFields ) ||
         ! RayJson::GetInt( oNode, "min", nMinimum, 2, MAXIMUM_RAYS, FALSE ) ||
         ! RayJson::GetInt( oNode, "max", nMaximum, 2, MAXIMUM_RAYS, FALSE ) ||
         ! RayJson::GetNumber( oNode, "threshold", nThreshold, FALSE ) ||
         ! RayJson::GetInt( oNode, "seed", m_nSeed, 0, 2147483647, FALSE ) ||
         ! RayJson::GetNumber( oNode, "confidence", nConfidence, FALSE ) ||
         ! RayJson::GetString( oNode, "channels", strChannels, FALSE ) )
        return FALSE;
    if ( nConfidence != 0.0 && ! ( nConfidence >= 0.5 && nConfidence <= 0.999 ) )
        return RayJson::Fail( "confidence must be 0 (off) or between 0.5 and 0.999" );
    if ( strChannels != "brightness" && strChannels != "rgb" )
        return RayJson::Fail( "channels must be \"brightness\" or \"rgb\"" );
    if ( nMaximum < nMinimum )
        return RayJson::Fail( "max can't be less than min" );
    if ( ! ( nThreshold >= 0.0 ) )
        return RayJson::Fail( "threshold can't be negative" );
    m_nMinimum = nMinimum;
    m_nMaximum = nMaximum;
    m_nThreshold = nThreshold;
    m_nConfidence = nConfidence;
    m_bChannels = ( strChannels == "rgb" ) ? TRUE : FALSE;
    MakeFactors();
    return TRUE;
}
