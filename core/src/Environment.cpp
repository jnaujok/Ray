/*************************************************************************
*   CEnvironment                                                         *
*                                                                        *
*   What a ray that leaves the scene sees. See Environment.h.            *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#include "Globals.h"

#include "Environment.h"
#include "SharedBridge.h"
#include "SharedEnvironment.h"
#include "ImageTexture.h"
#include "SceneJson.h"

#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <string.h>

#define MAXIMUM_ENVIRONMENT_SAMPLES 256

CEnvironment::CEnvironment( void ) :
m_eType( TYPE_SKY ),
m_oZenith( 0.25, 0.45, 0.85 ),
m_oHorizon( 0.85, 0.9, 1.0 ),
m_oGround( 0.3, 0.28, 0.25 ),
m_nExponent( 0.5 ),
m_nIntensity( 1.0 ),
m_nRotation( 0.0 ),
m_bSrgb( FALSE ),
m_nSamples( 0 ),
m_bSun( FALSE ),
m_oSun( 0.0, 1.0, 0.0 ),
m_nPolarization( 0.75 )
{
}

void CEnvironment::ImageCoords( FLT nX, FLT nY, FLT nZ, FLT &nU, FLT &nV ) const
{
        // Longitude 0 (the middle of the image) lies along +z; +x is a
        // quarter of the way to the right of it (the shared code's,
        // SharedEnvironment.h, as the GPU looks it up).
    RayShared::EnvironmentCoords<FLT>( nX, nY, nZ, m_nRotation, nU, nV );
}

CColor CEnvironment::Pixel( int nX, int nY ) const
{
        // Around the sides it wraps; at the top and bottom it stops.
    return RayBridge::Color( RayShared::PanoramaPixel<FLT>( &m_pImage->anPixels[ 0 ], m_pImage->nWidth, m_pImage->nHeight, nX, nY ) );
}

CColor CEnvironment::ImageColor( FLT nX, FLT nY, FLT nZ ) const
{
    FLT nU;
    FLT nV;

    ImageCoords( nX, nY, nZ, nU, nV );
    return RayBridge::Color( RayShared::PanoramaColor<FLT>( &m_pImage->anPixels[ 0 ], m_pImage->nWidth, m_pImage->nHeight, nU, nV ) );
}

CColor CEnvironment::ColorIn( const CVector &oDirection ) const
{
    CVector oLook( oDirection );
    FLT     nX = oLook.GetX();
    FLT     nY = oLook.GetY();
    FLT     nZ = oLook.GetZ();
    CColor  oColor;

    if ( m_eType == TYPE_IMAGE && m_pImage )
        oColor = ImageColor( nX, nY, nZ );
    else
        oColor = RayBridge::Color( RayShared::SkyColor<FLT>( nX, nY, nZ, RayBridge::Col( m_oZenith ), RayBridge::Col( m_oHorizon ),
                                                             RayBridge::Col( m_oGround ), m_nExponent ) );
    return oColor * m_nIntensity;
}

void CEnvironment::DirectionAt( FLT nU, FLT nV, FLT anDirection[ 3 ] )
{
    FLT nLongitude = ( nU - 0.5 ) * 2.0 * PI;
    FLT nPolar = nV * PI;
    FLT nAcross = (FLT)sin( (double)nPolar );

    anDirection[ 0 ] = (FLT)sin( (double)nLongitude ) * nAcross;
    anDirection[ 1 ] = (FLT)cos( (double)nPolar );
    anDirection[ 2 ] = (FLT)cos( (double)nLongitude ) * nAcross;
}

void CEnvironment::BuildIrradiance( void )
{
        // First the sky's light, cell by cell over a coarse grid laid out as
        // the image is: an image's pixels averaged over each cell (so a small
        // bright sun counts in full), or a sky's color at a few points in it.
    std::vector<FLT>    anRadiance( (size_t)RADIANCE_WIDTH * RADIANCE_HEIGHT * 3, 0.0 );
    BOOL                bImage = ( m_eType == TYPE_IMAGE && m_pImage && m_pImage->nWidth >= RADIANCE_WIDTH &&
                                   m_pImage->nHeight >= RADIANCE_HEIGHT );

    for ( int nRow = 0; nRow < RADIANCE_HEIGHT; nRow++ )
    {
        for ( int nColumn = 0; nColumn < RADIANCE_WIDTH; nColumn++ )
        {
            FLT    *pCell = &anRadiance[ ( ( (size_t)nRow * RADIANCE_WIDTH ) + nColumn ) * 3 ];
            FLT     anSum[ 3 ] = { 0.0, 0.0, 0.0 };
            int     nCount = 0;

            if ( bImage )
            {
                int nX0 = ( nColumn * m_pImage->nWidth ) / RADIANCE_WIDTH;
                int nX1 = ( ( nColumn + 1 ) * m_pImage->nWidth ) / RADIANCE_WIDTH;
                int nY0 = ( nRow * m_pImage->nHeight ) / RADIANCE_HEIGHT;
                int nY1 = ( ( nRow + 1 ) * m_pImage->nHeight ) / RADIANCE_HEIGHT;

                for ( int nY = nY0; nY < nY1; nY++ )
                {
                    for ( int nX = nX0; nX < nX1; nX++ )
                    {
                        const float *pPixel = &m_pImage->anPixels[ ( ( (size_t)nY * m_pImage->nWidth ) + nX ) * 3 ];

                        for ( int nIndex = 0; nIndex < 3; nIndex++ )
                            anSum[ nIndex ] += pPixel[ nIndex ];
                        nCount++;
                    }
                }
                for ( int nIndex = 0; nIndex < 3; nIndex++ )
                    pCell[ nIndex ] = ( anSum[ nIndex ] / nCount ) * m_nIntensity;
            }
            else
            {
                    // A few points in the cell, through ColorIn (which an
                    // image smaller than the grid also goes through; with
                    // no rotation, so the cell's direction is turned the
                    // image's way first).
                for ( int nSub = 0; nSub < 16; nSub++ )
                {
                    FLT     anDirection[ 3 ];

                    DirectionAt( ( nColumn + ( ( nSub % 4 ) + 0.5 ) / 4.0 ) / RADIANCE_WIDTH,
                                 ( nRow + ( ( nSub / 4 ) + 0.5 ) / 4.0 ) / RADIANCE_HEIGHT, anDirection );

                    FLT     nTurn = m_nRotation * PI / 180.0;
                    FLT     nCos = (FLT)cos( (double)nTurn );
                    FLT     nSin = (FLT)sin( (double)nTurn );
                    CVector oDirection( ( anDirection[ 0 ] * nCos ) + ( anDirection[ 2 ] * nSin ), anDirection[ 1 ],
                                        ( anDirection[ 2 ] * nCos ) - ( anDirection[ 0 ] * nSin ) );
                    CColor  oColor( ColorIn( oDirection ) );

                    anSum[ 0 ] += oColor.GetR();
                    anSum[ 1 ] += oColor.GetG();
                    anSum[ 2 ] += oColor.GetB();
                }
                for ( int nIndex = 0; nIndex < 3; nIndex++ )
                    pCell[ nIndex ] = anSum[ nIndex ] / 16.0;
            }
        }
    }

        // Then, for each way a surface can face, the sky's light over the
        // half of it in front, each cell weighed by its solid angle and the
        // cosine, over pi.
    std::vector<FLT>    anCellDirection( (size_t)RADIANCE_WIDTH * RADIANCE_HEIGHT * 3 );
    std::vector<FLT>    anCellWeight( (size_t)RADIANCE_WIDTH * RADIANCE_HEIGHT );
    FLT                 nAcross = 2.0 * PI / RADIANCE_WIDTH;

    for ( int nRow = 0; nRow < RADIANCE_HEIGHT; nRow++ )
    {
        FLT nTop = (FLT)cos( (double)( PI * nRow / RADIANCE_HEIGHT ) );
        FLT nBottom = (FLT)cos( (double)( PI * ( nRow + 1 ) / RADIANCE_HEIGHT ) );

        for ( int nColumn = 0; nColumn < RADIANCE_WIDTH; nColumn++ )
        {
            size_t nCell = ( (size_t)nRow * RADIANCE_WIDTH ) + nColumn;

            DirectionAt( ( nColumn + 0.5 ) / RADIANCE_WIDTH, ( nRow + 0.5 ) / RADIANCE_HEIGHT, &anCellDirection[ nCell * 3 ] );
            anCellWeight[ nCell ] = nAcross * ( nTop - nBottom ) / PI;
        }
    }

    std::shared_ptr<std::vector<float> > pMap( new std::vector<float>( (size_t)IRRADIANCE_WIDTH * IRRADIANCE_HEIGHT * 3 ) );

    for ( int nRow = 0; nRow < IRRADIANCE_HEIGHT; nRow++ )
    {
        for ( int nColumn = 0; nColumn < IRRADIANCE_WIDTH; nColumn++ )
        {
            FLT anNormal[ 3 ];
            FLT anSum[ 3 ] = { 0.0, 0.0, 0.0 };

            DirectionAt( ( nColumn + 0.5 ) / IRRADIANCE_WIDTH, ( nRow + 0.5 ) / IRRADIANCE_HEIGHT, anNormal );
            for ( size_t nCell = 0; nCell < anCellWeight.size(); nCell++ )
            {
                const FLT  *pDirection = &anCellDirection[ nCell * 3 ];
                FLT         nCos = ( anNormal[ 0 ] * pDirection[ 0 ] ) + ( anNormal[ 1 ] * pDirection[ 1 ] ) +
                                   ( anNormal[ 2 ] * pDirection[ 2 ] );

                if ( nCos <= 0.0 )
                    continue;

                FLT nWeight = nCos * anCellWeight[ nCell ];

                for ( int nIndex = 0; nIndex < 3; nIndex++ )
                    anSum[ nIndex ] += anRadiance[ ( nCell * 3 ) + nIndex ] * nWeight;
            }
            for ( int nIndex = 0; nIndex < 3; nIndex++ )
                ( *pMap )[ ( ( ( (size_t)nRow * IRRADIANCE_WIDTH ) + nColumn ) * 3 ) + nIndex ] = (float)anSum[ nIndex ];
        }
    }
    m_pIrradiance = pMap;
}

void CEnvironment::BuildAim( void )
{
    m_pAim.reset();
    if ( m_eType != TYPE_IMAGE || ! m_pImage || m_pImage->nWidth < 1 || m_pImage->nHeight < 1 )
        return;

    std::shared_ptr<SAim>   pAim( new SAim );
    int                     nWidth = ( m_pImage->nWidth < AIM_WIDTH ) ? m_pImage->nWidth : (int)AIM_WIDTH;
    int                     nHeight = ( m_pImage->nHeight < AIM_HEIGHT ) ? m_pImage->nHeight : (int)AIM_HEIGHT;
    double                  nAll = 0.0;

    pAim->nWidth = nWidth;
    pAim->nHeight = nHeight;
    pAim->anRows.assign( (size_t)nHeight + 1, 0.0 );
    pAim->anCells.assign( (size_t)nHeight * ( nWidth + 1 ), 0.0 );
    for ( int nRow = 0; nRow < nHeight; nRow++ )
    {
        double *pRow = &pAim->anCells[ (size_t)nRow * ( nWidth + 1 ) ];
        double  nTall = cos( PI * nRow / nHeight ) - cos( PI * ( nRow + 1 ) / nHeight );
        int     nY0 = (int)( ( (int64_t)nRow * m_pImage->nHeight ) / nHeight );
        int     nY1 = (int)( ( (int64_t)( nRow + 1 ) * m_pImage->nHeight ) / nHeight );

        for ( int nColumn = 0; nColumn < nWidth; nColumn++ )
        {
            int     nX0 = (int)( ( (int64_t)nColumn * m_pImage->nWidth ) / nWidth );
            int     nX1 = (int)( ( (int64_t)( nColumn + 1 ) * m_pImage->nWidth ) / nWidth );
            double  nSum = 0.0;

            for ( int nY = nY0; nY < nY1; nY++ )
            {
                const float *pPixel = &m_pImage->anPixels[ ( ( (size_t)nY * m_pImage->nWidth ) + nX0 ) * 3 ];

                for ( int nIndex = 0; nIndex < ( nX1 - nX0 ) * 3; nIndex++ )
                    nSum += pPixel[ nIndex ];
            }
            pRow[ nColumn + 1 ] = pRow[ nColumn ] + ( nSum / ( (double)( nX1 - nX0 ) * ( nY1 - nY0 ) ) );
        }

        double nRowLight = pRow[ nWidth ];

        for ( int nColumn = 1; nColumn <= nWidth; nColumn++ )
            pRow[ nColumn ] = ( nRowLight > 0.0 ) ? pRow[ nColumn ] / nRowLight : (double)nColumn / nWidth;
        pRow[ nWidth ] = 1.0;
        nAll += nRowLight * nTall;
        pAim->anRows[ (size_t)nRow + 1 ] = nAll;
    }
    if ( ! ( nAll > 0.0 ) )
        return;
    for ( int nRow = 1; nRow <= nHeight; nRow++ )
        pAim->anRows[ (size_t)nRow ] /= nAll;
    pAim->anRows[ (size_t)nHeight ] = 1.0;
    m_pAim = pAim;
}

namespace
{
        // Which of nCount steps of a rising table (nCount + 1 long, from 0 to
        // 1) holds nAt, and how far into that step it is.
    int StepOf( const double *pTable, int nCount, double nAt, double &nInto )
    {
        int nLow = 0;
        int nHigh = nCount;

        while ( nHigh - nLow > 1 )
        {
            int nMiddle = ( nLow + nHigh ) / 2;

            if ( pTable[ nMiddle ] <= nAt )
                nLow = nMiddle;
            else
                nHigh = nMiddle;
        }

        double nStep = pTable[ nLow + 1 ] - pTable[ nLow ];

        nInto = ( nStep > 0.0 ) ? ( nAt - pTable[ nLow ] ) / nStep : 0.5;
        nInto = ( nInto < 0.0 ) ? 0.0 : ( nInto > 1.0 ) ? 1.0 : nInto;
        return nLow;
    }
}

BOOL CEnvironment::AimLight( FLT nU, FLT nV, CVector &oDirection, FLT &nChance ) const
{
    if ( ! m_pAim )
        return FALSE;

        // A row, a cell of it, and a place in the cell, even over its part
        // of the sphere.
    double          nDown;
    double          nOver;
    int             nRow = StepOf( &m_pAim->anRows[ 0 ], m_pAim->nHeight, (double)nV, nDown );
    const double   *pRow = &m_pAim->anCells[ (size_t)nRow * ( m_pAim->nWidth + 1 ) ];
    int             nColumn = StepOf( pRow, m_pAim->nWidth, (double)nU, nOver );
    double          nTop = cos( PI * nRow / m_pAim->nHeight );
    double          nBottom = cos( PI * ( nRow + 1 ) / m_pAim->nHeight );
    double          nY = nTop + ( ( nBottom - nTop ) * nDown );
    double          nAcross = sqrt( (std::max)( 0.0, 1.0 - ( nY * nY ) ) );
        // The way the image is turned (ImageCoords turns it back).
    double          nLongitude = ( ( ( ( nColumn + nOver ) / m_pAim->nWidth ) - 0.5 ) * 2.0 * PI ) + ( m_nRotation * PI / 180.0 );

    nChance = (FLT)( ( m_pAim->anRows[ (size_t)nRow + 1 ] - m_pAim->anRows[ (size_t)nRow ] ) * ( pRow[ nColumn + 1 ] - pRow[ nColumn ] ) *
                     m_pAim->nWidth / ( 2.0 * PI * ( nTop - nBottom ) ) );
    oDirection.Set( (FLT)( sin( nLongitude ) * nAcross ), (FLT)nY, (FLT)( cos( nLongitude ) * nAcross ) );
    return ( nChance > 0.0 ) ? TRUE : FALSE;
}

FLT CEnvironment::AimChance( const CVector &oDirection ) const
{
    if ( ! m_pAim )
        return 0.0;

    CVector oLook( oDirection );
    FLT     nU;
    FLT     nV;

    ImageCoords( oLook.GetX(), oLook.GetY(), oLook.GetZ(), nU, nV );

    int             nColumn = (int)( nU * m_pAim->nWidth );
    int             nRow = (int)( nV * m_pAim->nHeight );

    nColumn = ( nColumn < 0 ) ? 0 : ( nColumn >= m_pAim->nWidth ) ? m_pAim->nWidth - 1 : nColumn;
    nRow = ( nRow < 0 ) ? 0 : ( nRow >= m_pAim->nHeight ) ? m_pAim->nHeight - 1 : nRow;

    const double   *pRow = &m_pAim->anCells[ (size_t)nRow * ( m_pAim->nWidth + 1 ) ];
    double          nTall = cos( PI * nRow / m_pAim->nHeight ) - cos( PI * ( nRow + 1 ) / m_pAim->nHeight );

    return (FLT)( ( m_pAim->anRows[ (size_t)nRow + 1 ] - m_pAim->anRows[ (size_t)nRow ] ) * ( pRow[ nColumn + 1 ] - pRow[ nColumn ] ) *
                  m_pAim->nWidth / ( 2.0 * PI * nTall ) );
}

CColor CEnvironment::IrradianceIn( const CVector &oNormal ) const
{
    if ( ! m_pIrradiance )
        return CColor( 0, 0, 0 );

    CVector oFacing( oNormal );
    FLT     nU;
    FLT     nV;

    ImageCoords( oFacing.GetX(), oFacing.GetY(), oFacing.GetZ(), nU, nV );
    return RayBridge::Color( RayShared::IrradianceColor<FLT>( &( *m_pIrradiance )[ 0 ], IRRADIANCE_WIDTH, IRRADIANCE_HEIGHT, nU, nV ) );
}

namespace
{
        // The next line of an HDR header, without its newline. FALSE at the
        // end of the data.
    BOOL NextLine( const std::string &strData, size_t &nAt, std::string &strLine )
    {
        if ( nAt >= strData.size() )
            return FALSE;

        size_t nEnd = strData.find( '\n', nAt );

        if ( nEnd == std::string::npos )
            return FALSE;
        strLine = strData.substr( nAt, nEnd - nAt );
        nAt = nEnd + 1;
        return TRUE;
    }

    float FromRgbe( unsigned char nMantissa, unsigned char nExponent )
    {
        if ( nExponent == 0 )
            return 0.0f;
        return (float)( ( (double)nMantissa + 0.5 ) * ldexp( 1.0, (int)nExponent - ( 128 + 8 ) ) );
    }
}

BOOL CEnvironment::ParseHdr( const std::string &strData, int &nWidth, int &nHeight, std::vector<float> &anPixels,
                             std::string &strError )
{
    size_t      nAt = 0;
    std::string strLine;

    if ( ! NextLine( strData, nAt, strLine ) || ( strLine.compare( 0, 10, "#?RADIANCE" ) != 0 && strLine.compare( 0, 6, "#?RGBE" ) != 0 ) )
    {
        strError = "isn't a Radiance HDR file";
        return FALSE;
    }

        // Header lines, up to a blank one.
    for ( ;; )
    {
        if ( ! NextLine( strData, nAt, strLine ) )
        {
            strError = "its HDR header has no end";
            return FALSE;
        }
        if ( strLine.empty() )
            break;
        if ( strLine.compare( 0, 7, "FORMAT=" ) == 0 && strLine != "FORMAT=32-bit_rle_rgbe" )
        {
            strError = "is an HDR file in a format other than RGBE (" + strLine + ")";
            return FALSE;
        }
    }

    char achY[ 3 ] = { 0 };
    char achX[ 3 ] = { 0 };
    long nRows = 0;
    long nColumns = 0;

    if ( ! NextLine( strData, nAt, strLine ) ||
         sscanf( strLine.c_str(), "%2s %ld %2s %ld", achY, &nRows, achX, &nColumns ) != 4 ||
         strcmp( achY, "-Y" ) != 0 || strcmp( achX, "+X" ) != 0 )
    {
        strError = "has an HDR size line other than \"-Y height +X width\"";
        return FALSE;
    }
    if ( nRows < 1 || nRows > 32767 || nColumns < 1 || nColumns > 32767 )
    {
        strError = "has an HDR size out of range";
        return FALSE;
    }

    nWidth = (int)nColumns;
    nHeight = (int)nRows;
    anPixels.assign( (size_t)nWidth * (size_t)nHeight * 3, 0.0f );

    const unsigned char        *pData = (const unsigned char *)strData.data();
    size_t                      nSize = strData.size();
    std::vector<unsigned char>  anRow( (size_t)nWidth * 4 );

    for ( int nRow = 0; nRow < nHeight; nRow++ )
    {
        BOOL bEncoded = ( nWidth >= 8 && nWidth <= 32767 && nAt + 4 <= nSize && pData[ nAt ] == 2 && pData[ nAt + 1 ] == 2 &&
                          ( ( ( (int)pData[ nAt + 2 ] << 8 ) | (int)pData[ nAt + 3 ] ) == nWidth ) );

        if ( bEncoded )
        {
                // Each of the four channels in turn, as runs and literals.
            nAt += 4;
            for ( int nChannel = 0; nChannel < 4; nChannel++ )
            {
                int nColumn = 0;

                while ( nColumn < nWidth )
                {
                    if ( nAt >= nSize )
                    {
                        strError = "its HDR data ends early";
                        return FALSE;
                    }

                    int nCount = pData[ nAt++ ];

                    if ( nCount > 128 )
                    {
                        nCount -= 128;
                        if ( nAt >= nSize )
                        {
                            strError = "its HDR data ends early";
                            return FALSE;
                        }
                        if ( nColumn + nCount > nWidth )
                        {
                            strError = "has a bad HDR run";
                            return FALSE;
                        }
                        for ( int nIndex = 0; nIndex < nCount; nIndex++ )
                            anRow[ ( (size_t)( nColumn + nIndex ) * 4 ) + nChannel ] = pData[ nAt ];
                        nAt++;
                    }
                    else
                    {
                        if ( nAt + nCount > nSize )
                        {
                            strError = "its HDR data ends early";
                            return FALSE;
                        }
                        if ( nCount == 0 || nColumn + nCount > nWidth )
                        {
                            strError = "has a bad HDR run";
                            return FALSE;
                        }
                        for ( int nIndex = 0; nIndex < nCount; nIndex++ )
                            anRow[ ( (size_t)( nColumn + nIndex ) * 4 ) + nChannel ] = pData[ nAt + nIndex ];
                        nAt += nCount;
                    }
                    nColumn += nCount;
                }
            }
        }
        else
        {
                // Flat: four bytes a pixel.
            if ( nAt + anRow.size() > nSize )
            {
                strError = "its HDR data ends early";
                return FALSE;
            }
            memcpy( anRow.data(), pData + nAt, anRow.size() );
            nAt += anRow.size();
        }

        for ( int nColumn = 0; nColumn < nWidth; nColumn++ )
        {
            const unsigned char *pRgbe = &anRow[ (size_t)nColumn * 4 ];
            float               *pOut = &anPixels[ ( ( (size_t)nRow * (size_t)nWidth ) + (size_t)nColumn ) * 3 ];

            for ( int nIndex = 0; nIndex < 3; nIndex++ )
                pOut[ nIndex ] = FromRgbe( pRgbe[ nIndex ], pRgbe[ 3 ] );
        }
    }
    return TRUE;
}

    // Reads the image from a file's contents into oImage.
static BOOL DecodeImage( const std::string &strData, const std::string &strName, BOOL bSrgb, CEnvironment::SImage &oImage,
                         std::string &strError )
{
    if ( strData.compare( 0, 2, "#?" ) == 0 )
    {
        if ( ! CEnvironment::ParseHdr( strData, oImage.nWidth, oImage.nHeight, oImage.anPixels, strError ) )
        {
            strError = "\"" + strName + "\" " + strError;
            return FALSE;
        }
        return TRUE;
    }

    CImageTexture::SImage oBytes;

    if ( ! CImageTexture::ParseImage( strData, strName, oBytes, strError ) )
        return FALSE;

    oImage.nWidth = oBytes.nWidth;
    oImage.nHeight = oBytes.nHeight;
    oImage.anPixels.resize( oBytes.anPixels.size() );

    float anTable[ 256 ];

    for ( int nIndex = 0; nIndex < 256; nIndex++ )
    {
        double dValue = nIndex / 255.0;

        if ( bSrgb )
            dValue = ( dValue <= 0.04045 ) ? dValue / 12.92 : pow( ( dValue + 0.055 ) / 1.055, 2.4 );
        anTable[ nIndex ] = (float)dValue;
    }
    for ( size_t nIndex = 0; nIndex < oBytes.anPixels.size(); nIndex++ )
        oImage.anPixels[ nIndex ] = anTable[ oBytes.anPixels[ nIndex ] ];
    return TRUE;
}

void CEnvironment::ToJson( IASLib::CObjectNode &oNode ) const
{
    oNode.put( "type", ( m_eType == TYPE_IMAGE ) ? "image" : "sky" );
    if ( m_eType == TYPE_IMAGE )
    {
        oNode.put( "file", RayJson::SceneFileName( m_strFile, m_strPath, m_pFileData ) );
        if ( m_pFileData && RayJson::EmbeddingData() )
        {
            RayJson::PutBinary( oNode, "data", m_pFileData );
        }
        RayJson::PutNumber( oNode, "rotation", m_nRotation );
        RayJson::PutBool( oNode, "srgb", m_bSrgb );
    }
    else
    {
        RayJson::PutColor( oNode, "zenith", m_oZenith );
        RayJson::PutColor( oNode, "horizon", m_oHorizon );
        RayJson::PutColor( oNode, "ground", m_oGround );
        RayJson::PutNumber( oNode, "exponent", m_nExponent );
    }
    RayJson::PutNumber( oNode, "intensity", m_nIntensity );
    oNode.put( "samples", m_nSamples );
    if ( m_bSun )
        RayJson::PutVector( oNode, "sun", m_oSun );
    if ( m_nPolarization != 0.75 )
        RayJson::PutNumber( oNode, "polarization", m_nPolarization );
}

BOOL CEnvironment::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrSky[] = { "zenith", "horizon", "ground", "exponent", "intensity", "samples", "sun", "polarization", NULL };
    static const char *const astrImage[] = { "file", "data", "rotation", "srgb", "intensity", "samples", "sun", "polarization", NULL };
    std::string strType;

    if ( ! oNode.isObject() )
        return RayJson::Fail( "must be an object" );
    if ( ! RayJson::GetString( oNode, "type", strType, TRUE ) )
        return FALSE;
    if ( strType == "sky" )
        m_eType = TYPE_SKY;
    else if ( strType == "image" )
        m_eType = TYPE_IMAGE;
    else
        return RayJson::Fail( "unknown environment type \"" + strType + "\" (sky or image)" );

    if ( ! RayJson::OnlyFields( oNode, ( m_eType == TYPE_SKY ) ? astrSky : astrImage ) ||
         ! RayJson::GetNumber( oNode, "intensity", m_nIntensity, FALSE ) ||
         ! RayJson::GetInt( oNode, "samples", m_nSamples, 0, MAXIMUM_ENVIRONMENT_SAMPLES, FALSE ) )
        return FALSE;
    if ( ! ( m_nIntensity >= 0.0 ) )
        return RayJson::Fail( "intensity must be 0 or more" );
    if ( ! RayJson::GetNumber( oNode, "polarization", m_nPolarization, FALSE ) )
        return FALSE;
    if ( ! ( m_nPolarization >= 0.0 && m_nPolarization <= 1.0 ) )
        return RayJson::Fail( "polarization must be from 0 to 1" );
    m_bSun = oNode.get( "sun" ) ? TRUE : FALSE;
    if ( m_bSun )
    {
        if ( ! RayJson::GetVector( oNode, "sun", m_oSun, TRUE ) )
            return FALSE;
        if ( ! ( m_oSun.Magnitude() > 0.0 ) )
            return RayJson::Fail( "sun must be a direction, not 0" );
        m_oSun.Normalize();
    }

    if ( m_eType == TYPE_SKY )
    {
        if ( ! RayJson::GetColor( oNode, "zenith", m_oZenith, FALSE ) ||
             ! RayJson::GetColor( oNode, "horizon", m_oHorizon, FALSE ) ||
             ! RayJson::GetColor( oNode, "ground", m_oGround, FALSE ) ||
             ! RayJson::GetNumber( oNode, "exponent", m_nExponent, FALSE ) )
            return FALSE;
        if ( ! ( m_nExponent > 0.0 ) )
            return RayJson::Fail( "exponent must be more than 0" );
        m_pImage.reset();
        m_pAim.reset();
        m_pIrradiance.reset();
        if ( m_nSamples > 0 )
            BuildIrradiance();
        return TRUE;
    }

    if ( ! RayJson::GetString( oNode, "file", m_strFile, TRUE ) ||
         ! RayJson::GetNumber( oNode, "rotation", m_nRotation, FALSE ) ||
         ! RayJson::GetBool( oNode, "srgb", m_bSrgb, FALSE ) )
        return FALSE;

    std::string                 strData;
    std::string                 strError;
    const IASLib::CJsonNode    *pData = oNode.get( "data" );

    if ( pData )
    {
            // The file's bytes, carried in a copy of the scene sent to a task.
        std::vector<unsigned char> anData;

        if ( ! RayJson::BinaryValue( *pData, anData ) )
            return RayJson::Fail( "data must be the image file's bytes, in base64" );
        strData.assign( anData.begin(), anData.end() );
        m_strPath.clear();
    }
    else if ( ! RayJson::ReadSceneFile( m_strFile, strData, m_strPath, strError ) )
        return RayJson::Fail( "can't open the image \"" + m_strFile + "\"" );

    std::shared_ptr<SImage> pImage( new SImage );

    if ( ! DecodeImage( strData, m_strFile, m_bSrgb, *pImage, strError ) )
        return RayJson::Fail( strError );
    m_pFileData.reset( new std::string( strData ) );
    m_pImage = pImage;
    BuildAim();
    m_pIrradiance.reset();
    if ( m_nSamples > 0 )
        BuildIrradiance();
    return TRUE;
}
