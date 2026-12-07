#include "Globals.h"

#include "SensorColorModel.h"
#include "FilmColorModel.h"
#include "SrgbColorModel.h"
#include "ImageFile.h"
#include "Color.h"
#include "SceneJson.h"

#include <math.h>
#include <string.h>

namespace
{
        // Representative sensors, not any one maker's measured data.
    const CSensorColorModel::SSensor s_aoSensors[] =
    {
        { "ccd", "Interline-transfer CCD with a Bayer filter, as in a compact camera of the early 2000s: blooms into "
          "vertical streaks and smears along its columns", 100.0, 20000.0, 12.0, TRUE, 1e-4, "2000" },
        { "cmos", "Back-side illuminated CMOS sensor with a Bayer filter, as in a camera of the 2010s: a deeper well, "
          "low read noise, no blooming or smear", 100.0, 30000.0, 3.0, FALSE, 0.0, "2012" },
    };
}

    // The Bayer dyes: what a red, green or blue site takes in of red, green
    // and blue (each row adds up to 1).
const FLT CSensorColorModel::s_aanDyes[ 3 ][ 3 ] =
{
    { 0.82, 0.16, 0.02 },
    { 0.10, 0.80, 0.10 },
    { 0.02, 0.18, 0.80 },
};

void CSensorColorModel::ColorMatrix( FLT aanMatrix[ 3 ][ 3 ] )
{
        // The inverse of the dyes' matrix (by cofactors).
    const FLT ( *a )[ 3 ] = s_aanDyes;
    double    dDet = a[ 0 ][ 0 ] * ( (double)a[ 1 ][ 1 ] * a[ 2 ][ 2 ] - (double)a[ 1 ][ 2 ] * a[ 2 ][ 1 ] ) -
                     a[ 0 ][ 1 ] * ( (double)a[ 1 ][ 0 ] * a[ 2 ][ 2 ] - (double)a[ 1 ][ 2 ] * a[ 2 ][ 0 ] ) +
                     a[ 0 ][ 2 ] * ( (double)a[ 1 ][ 0 ] * a[ 2 ][ 1 ] - (double)a[ 1 ][ 1 ] * a[ 2 ][ 0 ] );

    for ( int nRow = 0; nRow < 3; nRow++ )
    {
        for ( int nColumn = 0; nColumn < 3; nColumn++ )
        {
            int     nR1 = ( nColumn + 1 ) % 3, nR2 = ( nColumn + 2 ) % 3;
            int     nC1 = ( nRow + 1 ) % 3, nC2 = ( nRow + 2 ) % 3;
            double  dCofactor = (double)a[ nR1 ][ nC1 ] * a[ nR2 ][ nC2 ] - (double)a[ nR1 ][ nC2 ] * a[ nR2 ][ nC1 ];

            aanMatrix[ nRow ][ nColumn ] = (FLT)( dCofactor / dDet );
        }
    }
}

const CSensorColorModel::SSensor *CSensorColorModel::GetSensors( int &nCount )
{
    nCount = (int)( sizeof( s_aoSensors ) / sizeof( s_aoSensors[ 0 ] ) );
    return s_aoSensors;
}

CSensorColorModel::CSensorColorModel( void ) :
    m_strSensor( s_aoSensors[ 0 ].strName ),
    m_pSensor( &s_aoSensors[ 0 ] ),
    m_strPattern( "rggb" ),
    m_nIso( 0.0 ),
    m_nShutter( 1.0 / 125.0 ),
    m_nFStop( 11.0 ),
    m_bLensStop( FALSE ),
    m_nWorkingStop( 11.0 ),
    m_nFullWell( 0.0 ),
    m_nReadNoise( -1.0 ),
    m_nBlooming( -1 ),
    m_nSeed( 0 )
{
    SetPattern( m_strPattern );
}

BOOL CSensorColorModel::SetSensor( const char *strName )
{
    int nCount;

    GetSensors( nCount );
    for ( int nIndex = 0; nIndex < nCount; nIndex++ )
    {
        if ( strcmp( s_aoSensors[ nIndex ].strName, strName ) == 0 )
        {
            m_pSensor = &s_aoSensors[ nIndex ];
            m_strSensor = strName;
            return TRUE;
        }
    }
    return FALSE;
}

BOOL CSensorColorModel::SetPattern( const std::string &strPattern )
{
    if ( strPattern != "rggb" && strPattern != "bggr" && strPattern != "grbg" && strPattern != "gbrg" )
        return FALSE;
    for ( int nIndex = 0; nIndex < 4; nIndex++ )
        m_anPattern[ nIndex ] = ( strPattern[ (size_t)nIndex ] == 'r' ) ? 0 : ( ( strPattern[ (size_t)nIndex ] == 'g' ) ? 1 : 2 );
    m_strPattern = strPattern;
    return TRUE;
}

FLT CSensorColorModel::ExposureFactor( void ) const
{
    FLT nIso = ( m_nIso > 0.0 ) ? m_nIso : m_pSensor->nBaseIso;
    FLT nStop = m_bLensStop ? m_nWorkingStop : m_nFStop;

    return 256.0 * m_nShutter * nIso / ( nStop * nStop );
}

void CSensorColorModel::ToRGB( const CColor &oColor, BYTE &nRed, BYTE &nGreen, BYTE &nBlue ) const
{
        // Until the image is finished: the exposure alone.
    CColor  oSource( oColor );
    FLT     nFactor = ExposureFactor();

    nRed = ToByte( CSrgbColorModel::Encode( Clamp( oSource.GetR() * nFactor ) ) );
    nGreen = ToByte( CSrgbColorModel::Encode( Clamp( oSource.GetG() * nFactor ) ) );
    nBlue = ToByte( CSrgbColorModel::Encode( Clamp( oSource.GetB() * nFactor ) ) );
}

void CSensorColorModel::Bloom( std::vector<FLT> &anCharge, int nWidth, int nHeight, FLT nFullWell )
{
    for ( int nX = 0; nX < nWidth; nX++ )
    {
        for ( int nY = 0; nY < nHeight; nY++ )
        {
            FLT &nHere = anCharge[ (size_t)nY * (size_t)nWidth + (size_t)nX ];

            if ( ! ( nHere > nFullWell ) )
                continue;

            FLT nExcess = nHere - nFullWell;

            nHere = nFullWell;
            for ( int nWay = -1; nWay <= 1; nWay += 2 )
            {
                FLT nLeft = 0.5 * nExcess;

                for ( int nAt = nY + nWay; nLeft > 0.0 && nAt >= 0 && nAt < nHeight; nAt += nWay )
                {
                    FLT &nThere = anCharge[ (size_t)nAt * (size_t)nWidth + (size_t)nX ];
                    FLT  nRoom = nFullWell - nThere;

                    if ( nRoom > 0.0 )
                    {
                        FLT nTaken = ( nRoom < nLeft ) ? nRoom : nLeft;

                        nThere += nTaken;
                        nLeft -= nTaken;
                    }
                }
            }
        }
    }
}

void CSensorColorModel::Finish( CImageFile &oImage ) const
{
    if ( ! oImage.KeepsLinear() )
        return;

    int                         nWidth = (int)oImage.GetWidth();
    int                         nHeight = (int)oImage.GetHeight();
    const std::vector<float>   &anLinear = oImage.GetLinear();
    size_t                      nPixels = (size_t)nWidth * (size_t)nHeight;
    FLT                         nIso = ( m_nIso > 0.0 ) ? m_nIso : m_pSensor->nBaseIso;
    FLT                         nFullWell = ( m_nFullWell > 0.0 ) ? m_nFullWell : m_pSensor->nFullWell;
    FLT                         nReadNoise = ( m_nReadNoise >= 0.0 ) ? m_nReadNoise : m_pSensor->nReadNoise;
    BOOL                        bBlooming = ( m_nBlooming >= 0 ) ? ( m_nBlooming ? TRUE : FALSE ) : m_pSensor->bBlooming;
        // Electrons for a value of 1: the full well at the base speed, and
        // fewer the faster the sensor is set.
    FLT                         nElectrons = nFullWell * m_pSensor->nBaseIso / nIso;
    FLT                         nFactor = ExposureFactor();
    std::vector<FLT>            anCharge( nPixels );

    if ( anLinear.size() < nPixels * 3 )
        return;

        // Each site's charge through its dye.
    for ( int nY = 0; nY < nHeight; nY++ )
    {
        for ( int nX = 0; nX < nWidth; nX++ )
        {
            size_t      nIndex = (size_t)nY * (size_t)nWidth + (size_t)nX;
            const FLT  *anDye = s_aanDyes[ SiteChannel( nX, nY ) ];
            FLT         nSum = 0.0;

            for ( int nChannel = 0; nChannel < 3; nChannel++ )
            {
                FLT nValue = anLinear[ nIndex * 3 + (size_t)nChannel ];

                if ( nValue > 0.0 )
                    nSum += anDye[ nChannel ] * nValue;
            }
            anCharge[ nIndex ] = nSum * nFactor * nElectrons;
        }
    }

        // A CCD's smear: light falling on a column as its charge is shifted
        // out adds a share of the column's whole light to every site in it.
    if ( m_pSensor->nSmear > 0.0 )
    {
        for ( int nX = 0; nX < nWidth; nX++ )
        {
            double dColumn = 0.0;

            for ( int nY = 0; nY < nHeight; nY++ )
                dColumn += (double)anCharge[ (size_t)nY * (size_t)nWidth + (size_t)nX ];
            for ( int nY = 0; nY < nHeight; nY++ )
                anCharge[ (size_t)nY * (size_t)nWidth + (size_t)nX ] += (FLT)( (double)m_pSensor->nSmear * dColumn );
        }
    }
    if ( bBlooming )
        Bloom( anCharge, nWidth, nHeight, nFullWell );

        // Photon noise and read noise, then the converter's clip at white.
    std::vector<FLT> anSite( nPixels );

    for ( int nY = 0; nY < nHeight; nY++ )
    {
        for ( int nX = 0; nX < nWidth; nX++ )
        {
            size_t  nIndex = (size_t)nY * (size_t)nWidth + (size_t)nX;
            FLT     nCharge = ( anCharge[ nIndex ] < nFullWell ) ? anCharge[ nIndex ] : nFullWell;

            nCharge += (FLT)sqrt( (double)( ( nCharge > 0.0 ) ? nCharge : 0.0 ) ) * (FLT)CFilmColorModel::Deviate( m_nSeed, nX, nY, 11 ) +
                       nReadNoise * (FLT)CFilmColorModel::Deviate( m_nSeed, nX, nY, 12 );
            anSite[ nIndex ] = Clamp( nCharge / nElectrons );
        }
    }

        // Demosaic: each missing color is the average of the sites round it
        // that see it (in a Bayer mosaic, exactly the bilinear neighbors),
        // then the color matrix and sRGB.
    FLT aanMatrix[ 3 ][ 3 ];

    ColorMatrix( aanMatrix );
    for ( int nY = 0; nY < nHeight; nY++ )
    {
        for ( int nX = 0; nX < nWidth; nX++ )
        {
            FLT anRaw[ 3 ];
            int nOwn = SiteChannel( nX, nY );

            for ( int nChannel = 0; nChannel < 3; nChannel++ )
            {
                if ( nChannel == nOwn )
                {
                    anRaw[ nChannel ] = anSite[ (size_t)nY * (size_t)nWidth + (size_t)nX ];
                    continue;
                }

                double  dSum = 0.0;
                int     nCount = 0;

                for ( int nDy = -1; nDy <= 1; nDy++ )
                {
                    for ( int nDx = -1; nDx <= 1; nDx++ )
                    {
                        int nAtX = nX + nDx, nAtY = nY + nDy;

                        if ( ( nDx == 0 && nDy == 0 ) || nAtX < 0 || nAtY < 0 || nAtX >= nWidth || nAtY >= nHeight ||
                             SiteChannel( nAtX, nAtY ) != nChannel )
                            continue;
                        dSum += (double)anSite[ (size_t)nAtY * (size_t)nWidth + (size_t)nAtX ];
                        nCount++;
                    }
                }
                anRaw[ nChannel ] = ( nCount > 0 ) ? (FLT)( dSum / nCount ) : 0.0;
            }

            BYTE anByte[ 3 ];

            for ( int nRow = 0; nRow < 3; nRow++ )
            {
                FLT nValue = ( aanMatrix[ nRow ][ 0 ] * anRaw[ 0 ] ) + ( aanMatrix[ nRow ][ 1 ] * anRaw[ 1 ] ) +
                             ( aanMatrix[ nRow ][ 2 ] * anRaw[ 2 ] );

                anByte[ nRow ] = ToByte( CSrgbColorModel::Encode( Clamp( nValue ) ) );
            }
            oImage.PutRGB( nX, nY, anByte[ 0 ], anByte[ 1 ], anByte[ 2 ] );
        }
    }
}

void CSensorColorModel::ToJson( IASLib::CObjectNode &oNode ) const
{
    oNode.put( "sensor", m_strSensor );
    if ( m_strPattern != "rggb" )
        oNode.put( "pattern", m_strPattern );
    if ( m_nIso > 0.0 )
        RayJson::PutNumber( oNode, "iso", m_nIso );
    RayJson::PutNumber( oNode, "shutter", m_nShutter );
    if ( m_bLensStop )
        oNode.put( "fStop", "lens" );
    else
        RayJson::PutNumber( oNode, "fStop", m_nFStop );
    if ( m_nFullWell > 0.0 )
        RayJson::PutNumber( oNode, "fullWell", m_nFullWell );
    if ( m_nReadNoise >= 0.0 )
        RayJson::PutNumber( oNode, "readNoise", m_nReadNoise );
    if ( m_nBlooming >= 0 )
        RayJson::PutBool( oNode, "blooming", m_nBlooming ? TRUE : FALSE );
    if ( m_nSeed != 0 )
        oNode.put( "seed", m_nSeed );
}

BOOL CSensorColorModel::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "sensor", "pattern", "iso", "shutter", "fStop", "fullWell", "readNoise",
                                              "blooming", "seed", NULL };
    std::string strSensor = m_strSensor;
    std::string strPattern = m_strPattern;
    FLT         nIso = m_nIso;
    FLT         nShutter = m_nShutter;
    FLT         nFStop = m_nFStop;
    FLT         nFullWell = m_nFullWell;
    FLT         nReadNoise = m_nReadNoise;
    BOOL        bBlooming = ( m_nBlooming > 0 ) ? TRUE : FALSE;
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
         ! RayJson::GetString( oNode, "sensor", strSensor, FALSE ) ||
         ! RayJson::GetString( oNode, "pattern", strPattern, FALSE ) ||
         ! RayJson::GetNumber( oNode, "iso", nIso, FALSE ) ||
         ! RayJson::GetNumber( oNode, "shutter", nShutter, FALSE ) ||
         ( ! bLensStop && ! RayJson::GetNumber( oNode, "fStop", nFStop, FALSE ) ) ||
         ! RayJson::GetNumber( oNode, "fullWell", nFullWell, FALSE ) ||
         ! RayJson::GetNumber( oNode, "readNoise", nReadNoise, FALSE ) ||
         ! RayJson::GetBool( oNode, "blooming", bBlooming, FALSE ) ||
         ! RayJson::GetInt( oNode, "seed", nSeed, 0, 2147483647, FALSE ) )
        return FALSE;
    if ( ! SetSensor( strSensor.c_str() ) )
    {
        RayJson::CWhere oWhere( "sensor" );

        return RayJson::Fail( "unknown sensor \"" + strSensor + "\"" );
    }
    if ( ! SetPattern( strPattern ) )
    {
        RayJson::CWhere oWhere( "pattern" );

        return RayJson::Fail( "pattern must be a Bayer filter's top-left 2 x 2: \"rggb\", \"bggr\", \"grbg\" or \"gbrg\"" );
    }
    if ( oNode.get( "iso" ) != NULL && ! ( nIso > 0.0 && isfinite( (double)nIso ) ) )
        return RayJson::Fail( "iso must be a positive speed" );
    if ( ! ( nShutter > 0.0 ) || ! isfinite( (double)nShutter ) )
        return RayJson::Fail( "shutter must be a positive time in seconds" );
    if ( ! ( nFStop > 0.0 ) || ! isfinite( (double)nFStop ) )
        return RayJson::Fail( "fStop must be positive" );
    if ( oNode.get( "fullWell" ) != NULL && ! ( nFullWell >= 100.0 && nFullWell <= 1e7 ) )
        return RayJson::Fail( "fullWell (electrons) must be from 100 to 10000000" );
    if ( oNode.get( "readNoise" ) != NULL && ! ( nReadNoise >= 0.0 && nReadNoise <= 1000.0 ) )
        return RayJson::Fail( "readNoise (electrons) must be from 0 to 1000" );
    m_nIso = nIso;
    m_nShutter = nShutter;
    m_nFStop = nFStop;
    m_bLensStop = bLensStop;
    m_nFullWell = nFullWell;
    m_nReadNoise = nReadNoise;
    if ( oNode.get( "blooming" ) != NULL )
        m_nBlooming = bBlooming ? 1 : 0;
    m_nSeed = nSeed;
    return TRUE;
}
