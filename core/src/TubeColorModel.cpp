#include "Globals.h"

#include "TubeColorModel.h"
#include "FilmColorModel.h"
#include "SrgbColorModel.h"
#include "ImageFile.h"
#include "Color.h"
#include "SceneJson.h"
#include "Spectrum.h"

#include <math.h>
#include <string.h>
#include <stdio.h>

namespace
{
        // The tubes (approximate: shapes from RCA's and Philips's data,
        // speeds as equivalents).
    const CTubeColorModel::STube s_aoTubes[] =
    {
        { "image-orthicon", "RCA 5820 image orthicon (1946), the 3-inch studio tube of the 1950s: very sensitive, its "
          "highlights squeezed by the knee with a dark halo round them, its blacks noisy",
          RaySpectrum::SENSITIVITY_IMAGE_ORTHICON, 200.0, 1.0, 0.65, 0.10, 0.03, 0.012, TRUE, "1946" },
        { "vidicon", "RCA 6198 vidicon (1950): a small photoconductive tube for film chains and industrial cameras, "
          "gamma about 0.65, which flattens the picture",
          RaySpectrum::SENSITIVITY_VIDICON, 40.0, 0.65, 1.0, 0.0, 0.0, 0.006, FALSE, "1950" },
        { "plumbicon", "Philips Plumbicon (1963): lead oxide, a nearly straight curve and low noise, weak in red",
          RaySpectrum::SENSITIVITY_PLUMBICON, 100.0, 0.95, 1.0, 0.0, 0.0, 0.004, FALSE, "1963" },
    };

        // Line standards.
    const CTubeColorModel::SStandard s_aoStandards[] =
    {
        { 405, 377,  3.0, 80.0, 1.0 / 50.0, "the BBC's from 1936 (System A)" },
        { 525, 483,  4.2, 52.6, 1.0 / 60.0, "the United States' from 1941 (System M)" },
        { 625, 575,  5.0, 52.0, 1.0 / 50.0, "Europe's from 1952 (System B)" },
        { 819, 737, 10.4, 39.5, 1.0 / 50.0, "France's from 1949 (System E)" },
    };

        // A picture tube shows a signal's light with an overall gamma of
        // about 1.3 (its own 2.2 under the camera chain's correction), in
        // a P4 phosphor's white, a little blue (linear red, green, blue).
    const double s_dSystemGamma = 1.3;
    const FLT s_anPhosphor[ 3 ] = { 0.92, 0.96, 1.00 };

        // A one-sided Gaussian kernel, normalized.
    std::vector<double> Gaussian( double dSigma )
    {
        std::vector<double> adKernel;
        int                 nRadius = (int)ceil( 3.0 * dSigma );
        double              dSum = 0.0;

        if ( nRadius < 1 )
            nRadius = 1;
        for ( int nOffset = 0; nOffset <= nRadius; nOffset++ )
        {
            double dValue = exp( -0.5 * ( (double)nOffset * nOffset ) / ( dSigma * dSigma ) );

            adKernel.push_back( dValue );
            dSum += ( nOffset == 0 ) ? dValue : 2.0 * dValue;
        }
        for ( size_t nIndex = 0; nIndex < adKernel.size(); nIndex++ )
            adKernel[ nIndex ] /= dSum;
        return adKernel;
    }

        // Blurs a row of nCount values nStride apart, edges held.
    void BlurRow( double *pdRow, int nCount, const std::vector<double> &adKernel )
    {
        std::vector<double> adIn( pdRow, pdRow + nCount );
        int                 nRadius = (int)adKernel.size() - 1;

        for ( int nAt = 0; nAt < nCount; nAt++ )
        {
            double dSum = 0.0;

            for ( int nOffset = -nRadius; nOffset <= nRadius; nOffset++ )
            {
                int nFrom = nAt + nOffset;

                nFrom = ( nFrom < 0 ) ? 0 : ( ( nFrom >= nCount ) ? nCount - 1 : nFrom );
                dSum += adKernel[ (size_t)( ( nOffset < 0 ) ? -nOffset : nOffset ) ] * adIn[ (size_t)nFrom ];
            }
            pdRow[ nAt ] = dSum;
        }
    }
}

const CTubeColorModel::STube *CTubeColorModel::GetTubes( int &nCount )
{
    nCount = (int)( sizeof( s_aoTubes ) / sizeof( s_aoTubes[ 0 ] ) );
    return s_aoTubes;
}

const CTubeColorModel::SStandard *CTubeColorModel::GetStandards( int &nCount )
{
    nCount = (int)( sizeof( s_aoStandards ) / sizeof( s_aoStandards[ 0 ] ) );
    return s_aoStandards;
}

CTubeColorModel::CTubeColorModel( void ) :
    m_strTube( s_aoTubes[ 0 ].strName ),
    m_pTube( &s_aoTubes[ 0 ] ),
    m_nLines( 525 ),
    m_nBandwidth( 0.0 ),
    m_nApertureCorrection( 0.5 ),
    m_nIso( 0.0 ),
    m_nShutter( 0.0 ),
    m_nFStop( 16.0 ),
    m_bLensStop( FALSE ),
    m_nWorkingStop( 16.0 ),
    m_nNoise( 1.0 ),
    m_nHalo( 1.0 ),
    m_nSeed( 0 )
{
    SetTube( s_aoTubes[ 0 ].strName );
}

BOOL CTubeColorModel::SetTube( const char *strName )
{
    int nCount;

    GetTubes( nCount );
    for ( int nIndex = 0; nIndex < nCount; nIndex++ )
    {
        if ( strcmp( s_aoTubes[ nIndex ].strName, strName ) == 0 )
        {
            m_pTube = &s_aoTubes[ nIndex ];
            m_strTube = strName;
            RaySpectrum::SensitivityWeights( m_pTube->nSensitivity, m_anWeights );
            return TRUE;
        }
    }
    return FALSE;
}

const CTubeColorModel::SStandard &CTubeColorModel::Standard( void ) const
{
    int nCount;

    GetStandards( nCount );
    for ( int nIndex = 0; nIndex < nCount; nIndex++ )
    {
        if ( s_aoStandards[ nIndex ].nLines == m_nLines )
            return s_aoStandards[ nIndex ];
    }
    return s_aoStandards[ 1 ];
}

FLT CTubeColorModel::ExposureFactor( void ) const
{
    FLT nIso = ( m_nIso > 0.0 ) ? m_nIso : m_pTube->nIso;
    FLT nStop = m_bLensStop ? m_nWorkingStop : m_nFStop;
    FLT nShutter = ( m_nShutter > 0.0 ) ? m_nShutter : Standard().nField;

    return 256.0 * nShutter * nIso / ( nStop * nStop );
}

FLT CTubeColorModel::Light( const CColor &oColor ) const
{
    CColor  oSource( oColor );
    FLT     anRGB[ 3 ] = { oSource.GetR(), oSource.GetG(), oSource.GetB() };
    FLT     nSum = 0.0;

    for ( int nChannel = 0; nChannel < 3; nChannel++ )
    {
        if ( anRGB[ nChannel ] > 0.0 )
            nSum += m_anWeights[ nChannel ] * anRGB[ nChannel ];
    }
    return ( nSum > 0.0 ) ? nSum * ExposureFactor() : 0.0;
}

FLT CTubeColorModel::Transfer( FLT nLight ) const
{
    if ( ! ( nLight > 0.0 ) )
        return 0.0;

    double dSignal = ( m_pTube->nGamma == 1.0 ) ? (double)nLight : pow( (double)nLight, (double)m_pTube->nGamma );
    double dKnee = (double)m_pTube->nKnee;

        // Past the knee the highlights are squeezed toward peak white.
    if ( dKnee < 1.0 && dSignal > dKnee )
        dSignal = dKnee + ( 1.0 - dKnee ) * ( 1.0 - exp( -( dSignal - dKnee ) / ( 1.0 - dKnee ) ) );
    return (FLT)dSignal;
}

void CTubeColorModel::Show( FLT nSignal, BYTE &nRed, BYTE &nGreen, BYTE &nBlue ) const
{
    FLT nLevel = (FLT)pow( (double)Clamp( nSignal ), s_dSystemGamma );

    nRed = ToByte( CSrgbColorModel::Encode( nLevel * s_anPhosphor[ 0 ] ) );
    nGreen = ToByte( CSrgbColorModel::Encode( nLevel * s_anPhosphor[ 1 ] ) );
    nBlue = ToByte( CSrgbColorModel::Encode( nLevel * s_anPhosphor[ 2 ] ) );
}

void CTubeColorModel::ToRGB( const CColor &oColor, BYTE &nRed, BYTE &nGreen, BYTE &nBlue ) const
{
    Show( Transfer( Light( oColor ) ), nRed, nGreen, nBlue );
}

void CTubeColorModel::Scan( std::vector<FLT> &anSignal, int nWidth, int nHeight, int nActive, FLT nSigma, FLT nCorrection )
{
    if ( nWidth <= 0 || nHeight <= 0 || nActive <= 0 )
        return;

        // Each line is the average of the picture across its height.
    double                  dPitch = (double)nHeight / (double)nActive;
    std::vector<double>     adLines( (size_t)nActive * (size_t)nWidth, 0.0 );

    for ( int nLine = 0; nLine < nActive; nLine++ )
    {
        double  dTop = nLine * dPitch;
        double  dBottom = ( nLine + 1 ) * dPitch;
        double *pdLine = &adLines[ (size_t)nLine * (size_t)nWidth ];
        double  dTotal = 0.0;

        for ( int nRow = (int)floor( dTop ); nRow < nHeight && nRow < (int)ceil( dBottom ); nRow++ )
        {
            double dShare = ( ( ( nRow + 1.0 ) < dBottom ) ? ( nRow + 1.0 ) : dBottom ) - ( ( nRow > dTop ) ? (double)nRow : dTop );

            if ( ! ( dShare > 0.0 ) )
                continue;
            for ( int nX = 0; nX < nWidth; nX++ )
                pdLine[ nX ] += dShare * (double)anSignal[ (size_t)nRow * (size_t)nWidth + (size_t)nX ];
            dTotal += dShare;
        }
        if ( dTotal > 0.0 )
        {
            for ( int nX = 0; nX < nWidth; nX++ )
                pdLine[ nX ] /= dTotal;
        }
    }

        // The video bandwidth along each line, then aperture correction:
        // the line less a wider blur of itself, and less its neighbors.
    if ( nSigma > 0.05 )
    {
        std::vector<double> adKernel = Gaussian( (double)nSigma );

        for ( int nLine = 0; nLine < nActive; nLine++ )
            BlurRow( &adLines[ (size_t)nLine * (size_t)nWidth ], nWidth, adKernel );
    }
    if ( nCorrection > 0.0 )
    {
        std::vector<double> adKernel = Gaussian( 2.0 * (double)( ( nSigma > 0.5 ) ? nSigma : 0.5 ) );
        std::vector<double> adCopy( adLines );

        for ( int nLine = 0; nLine < nActive; nLine++ )
        {
            double             *pdLine = &adLines[ (size_t)nLine * (size_t)nWidth ];
            const double       *pdAbove = &adCopy[ (size_t)( ( nLine > 0 ) ? nLine - 1 : 0 ) * (size_t)nWidth ];
            const double       *pdBelow = &adCopy[ (size_t)( ( nLine + 1 < nActive ) ? nLine + 1 : nActive - 1 ) * (size_t)nWidth ];
            std::vector<double> adWide( adCopy.begin() + (ptrdiff_t)nLine * nWidth, adCopy.begin() + (ptrdiff_t)( nLine + 1 ) * nWidth );

            BlurRow( &adWide[ 0 ], nWidth, adKernel );
            for ( int nX = 0; nX < nWidth; nX++ )
            {
                double dHere = adCopy[ (size_t)nLine * (size_t)nWidth + (size_t)nX ];
                double dAcross = dHere - adWide[ (size_t)nX ];
                double dDown = dHere - 0.5 * ( pdAbove[ nX ] + pdBelow[ nX ] );

                pdLine[ nX ] = dHere + (double)nCorrection * ( dAcross + 0.5 * dDown );
            }
        }
    }

        // Draw the lines with a Gaussian spot. Two pixels or more apart they
        // show as lines (the spot's light summed, its average kept);
        // closer, the spot only joins them.
    BOOL    bVisible = ( dPitch >= 2.0 ) ? TRUE : FALSE;
    double  dSpot = ( bVisible ? 0.4 : 0.5 ) * dPitch;
    double  dMean = dSpot * sqrt( 2.0 * 3.14159265358979323846 ) / dPitch;

    for ( int nRow = 0; nRow < nHeight; nRow++ )
    {
        double  dCenter = nRow + 0.5;
        int     nFirst = (int)floor( ( dCenter - 3.0 * dSpot ) / dPitch - 0.5 );
        int     nLast = (int)ceil( ( dCenter + 3.0 * dSpot ) / dPitch - 0.5 );
        double  dWeights = 0.0;

        for ( int nX = 0; nX < nWidth; nX++ )
            anSignal[ (size_t)nRow * (size_t)nWidth + (size_t)nX ] = 0.0;
        for ( int nLine = ( nFirst < 0 ) ? 0 : nFirst; nLine <= nLast && nLine < nActive; nLine++ )
        {
            double dOff = ( dCenter - ( nLine + 0.5 ) * dPitch ) / dSpot;
            double dWeight = exp( -0.5 * dOff * dOff );

            dWeights += dWeight;
            for ( int nX = 0; nX < nWidth; nX++ )
                anSignal[ (size_t)nRow * (size_t)nWidth + (size_t)nX ] +=
                    (FLT)( dWeight * adLines[ (size_t)nLine * (size_t)nWidth + (size_t)nX ] );
        }

        double dScale = bVisible ? dMean : dWeights;

        if ( dScale > 0.0 )
        {
            for ( int nX = 0; nX < nWidth; nX++ )
                anSignal[ (size_t)nRow * (size_t)nWidth + (size_t)nX ] =
                    (FLT)( (double)anSignal[ (size_t)nRow * (size_t)nWidth + (size_t)nX ] / dScale );
        }
    }
}

void CTubeColorModel::Finish( CImageFile &oImage ) const
{
    if ( ! oImage.KeepsLinear() )
        return;

    int                         nWidth = (int)oImage.GetWidth();
    int                         nHeight = (int)oImage.GetHeight();
    const std::vector<float>   &anLinear = oImage.GetLinear();
    size_t                      nPixels = (size_t)nWidth * (size_t)nHeight;
    std::vector<FLT>            anLight( nPixels );
    std::vector<FLT>            anSignal( nPixels );

    if ( anLinear.size() < nPixels * 3 )
        return;
    for ( size_t nIndex = 0; nIndex < nPixels; nIndex++ )
    {
        CColor oColor( anLinear[ nIndex * 3 ], anLinear[ nIndex * 3 + 1 ], anLinear[ nIndex * 3 + 2 ] );

        anLight[ nIndex ] = Light( oColor );
        anSignal[ nIndex ] = Transfer( anLight[ nIndex ] );
    }

        // The image orthicon's dark halo: electrons knocked from the target
        // by the highlights fall back round them, lowering the signal there.
    FLT nHalo = m_nHalo * m_pTube->nHalo;

    if ( nHalo > 0.0 && m_pTube->nKnee < 1.0 )
    {
        std::vector<FLT> anExcess( nPixels );

        for ( size_t nIndex = 0; nIndex < nPixels; nIndex++ )
        {
            FLT nOver = ( ( m_pTube->nGamma == 1.0 ) ? anLight[ nIndex ] : (FLT)pow( (double)anLight[ nIndex ], (double)m_pTube->nGamma ) ) -
                        m_pTube->nKnee;

            anExcess[ nIndex ] = ( nOver > 0.0 ) ? nOver : 0.0;
        }
        CFilmColorModel::Spread( anExcess, nWidth, nHeight, 1.0, m_pTube->nHaloRadius * (FLT)nWidth, 0.0, 0.0 );
        for ( size_t nIndex = 0; nIndex < nPixels; nIndex++ )
        {
            FLT nValue = anSignal[ nIndex ] - nHalo * anExcess[ nIndex ];

            anSignal[ nIndex ] = ( nValue > 0.0 ) ? nValue : 0.0;
        }
    }

        // Noise, before the bandwidth smears it along the lines.
    FLT nNoise = m_nNoise * m_pTube->nNoise;

    if ( nNoise > 0.0 )
    {
        for ( int nY = 0; nY < nHeight; nY++ )
        {
            for ( int nX = 0; nX < nWidth; nX++ )
            {
                size_t  nIndex = (size_t)nY * (size_t)nWidth + (size_t)nX;
                FLT     nLevel = Clamp( anSignal[ nIndex ] );
                FLT     nSize = m_pTube->bDarkNoise ? nNoise * ( 1.0 - 0.7 * nLevel ) : nNoise;

                anSignal[ nIndex ] += nSize * (FLT)CFilmColorModel::Deviate( m_nSeed, nX, nY, 7 );
            }
        }
    }

        // Scan: the bandwidth's resolution along a line, in cycles, sets a
        // low pass whose response is down 3 dB there.
    const SStandard    &oStandard = Standard();
    FLT                 nBandwidth = ( m_nBandwidth > 0.0 ) ? m_nBandwidth : oStandard.nBandwidth;
    FLT                 nCycles = nBandwidth * oStandard.nActiveTime;
    FLT                 nSigma = 0.1325 * (FLT)nWidth / nCycles;

    Scan( anSignal, nWidth, nHeight, oStandard.nActive, nSigma, m_nApertureCorrection );
    for ( int nY = 0; nY < nHeight; nY++ )
    {
        for ( int nX = 0; nX < nWidth; nX++ )
        {
            BYTE nRed, nGreen, nBlue;

            Show( anSignal[ (size_t)nY * (size_t)nWidth + (size_t)nX ], nRed, nGreen, nBlue );
            oImage.PutRGB( nX, nY, nRed, nGreen, nBlue );
        }
    }
}

void CTubeColorModel::ToJson( IASLib::CObjectNode &oNode ) const
{
    oNode.put( "tube", m_strTube );
    oNode.put( "lines", m_nLines );
    if ( m_nBandwidth > 0.0 )
        RayJson::PutNumber( oNode, "bandwidth", m_nBandwidth );
    if ( m_nApertureCorrection != 0.5 )
        RayJson::PutNumber( oNode, "apertureCorrection", m_nApertureCorrection );
    if ( m_nIso > 0.0 )
        RayJson::PutNumber( oNode, "iso", m_nIso );
    if ( m_nShutter > 0.0 )
        RayJson::PutNumber( oNode, "shutter", m_nShutter );
    if ( m_bLensStop )
        oNode.put( "fStop", "lens" );
    else
        RayJson::PutNumber( oNode, "fStop", m_nFStop );
    if ( m_nNoise != 1.0 )
        RayJson::PutNumber( oNode, "noise", m_nNoise );
    if ( m_nHalo != 1.0 )
        RayJson::PutNumber( oNode, "halo", m_nHalo );
    if ( m_nSeed != 0 )
        oNode.put( "seed", m_nSeed );
}

BOOL CTubeColorModel::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "tube", "lines", "bandwidth", "apertureCorrection", "iso", "shutter", "fStop",
                                              "noise", "halo", "seed", NULL };
    std::string strTube = m_strTube;
    int         nLines = m_nLines;
    FLT         nBandwidth = m_nBandwidth;
    FLT         nCorrection = m_nApertureCorrection;
    FLT         nIso = m_nIso;
    FLT         nShutter = m_nShutter;
    FLT         nFStop = m_nFStop;
    FLT         nNoise = m_nNoise;
    FLT         nHalo = m_nHalo;
    int         nSeed = m_nSeed;
    BOOL        bLensStop = m_bLensStop;

    if ( ! oNode.isObject() )
        return TRUE;

    const IASLib::CJsonNode *pStop = oNode.get( "fStop" );

    if ( pStop && pStop->isTextual() )
    {
        std::string strStop;

        if ( ! RayJson::GetString( oNode, "fStop", strStop, TRUE ) )
            return FALSE;
        if ( strStop != "lens" )
        {
            RayJson::CWhere oWhere( "fStop" );

            return RayJson::Fail( "fStop must be a number or \"lens\" (the camera lens's working stop)" );
        }
        bLensStop = TRUE;
    }
    else if ( pStop )
        bLensStop = FALSE;
    if ( ! RayJson::OnlyFields( oNode, astrFields ) ||
         ! RayJson::GetString( oNode, "tube", strTube, FALSE ) ||
         ! RayJson::GetInt( oNode, "lines", nLines, 1, 100000, FALSE ) ||
         ! RayJson::GetNumber( oNode, "bandwidth", nBandwidth, FALSE ) ||
         ! RayJson::GetNumber( oNode, "apertureCorrection", nCorrection, FALSE ) ||
         ! RayJson::GetNumber( oNode, "iso", nIso, FALSE ) ||
         ! RayJson::GetNumber( oNode, "shutter", nShutter, FALSE ) ||
         ( ! bLensStop && ! RayJson::GetNumber( oNode, "fStop", nFStop, FALSE ) ) ||
         ! RayJson::GetNumber( oNode, "noise", nNoise, FALSE ) ||
         ! RayJson::GetNumber( oNode, "halo", nHalo, FALSE ) ||
         ! RayJson::GetInt( oNode, "seed", nSeed, 0, 2147483647, FALSE ) )
        return FALSE;
    if ( ! SetTube( strTube.c_str() ) )
    {
        RayJson::CWhere oWhere( "tube" );

        return RayJson::Fail( "unknown camera tube \"" + strTube + "\"" );
    }

    int     nCount;
    BOOL    bKnown = FALSE;

    GetStandards( nCount );
    for ( int nIndex = 0; nIndex < nCount; nIndex++ )
    {
        if ( s_aoStandards[ nIndex ].nLines == nLines )
            bKnown = TRUE;
    }
    if ( ! bKnown )
        return RayJson::Fail( "lines must be 405, 525, 625 or 819 (a television standard)" );
    if ( oNode.get( "bandwidth" ) != NULL && ! ( nBandwidth > 0.0 && nBandwidth <= 100.0 ) )
        return RayJson::Fail( "bandwidth (the video bandwidth, MHz) must be more than 0 and at most 100" );
    if ( ! ( nCorrection >= 0.0 && nCorrection <= 2.0 ) )
        return RayJson::Fail( "apertureCorrection must be from 0 to 2" );
    if ( oNode.get( "iso" ) != NULL && ! ( nIso > 0.0 && isfinite( (double)nIso ) ) )
        return RayJson::Fail( "iso must be a positive speed" );
    if ( oNode.get( "shutter" ) != NULL && ! ( nShutter > 0.0 && isfinite( (double)nShutter ) ) )
        return RayJson::Fail( "shutter must be a positive time in seconds" );
    if ( ! ( nFStop > 0.0 ) || ! isfinite( (double)nFStop ) )
        return RayJson::Fail( "fStop must be positive" );
    if ( ! ( nNoise >= 0.0 && nNoise <= 10.0 ) )
        return RayJson::Fail( "noise must be from 0 to 10" );
    if ( ! ( nHalo >= 0.0 && nHalo <= 10.0 ) )
        return RayJson::Fail( "halo must be from 0 to 10" );
    m_nLines = nLines;
    m_nBandwidth = nBandwidth;
    m_nApertureCorrection = nCorrection;
    m_nIso = nIso;
    m_nShutter = nShutter;
    m_nFStop = nFStop;
    m_bLensStop = bLensStop;
    m_nNoise = nNoise;
    m_nHalo = nHalo;
    m_nSeed = nSeed;
    return TRUE;
}
