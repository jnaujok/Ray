#include "Globals.h"

#include "ImageTexture.h"
#include "SceneJson.h"
#include "JpegImage.h"
#include "PngImage.h"
#include "WebpImage.h"

#include <algorithm>
#include <atomic>
#include <map>
#include <math.h>
#include <mutex>
#include <stdio.h>

#include <string>

namespace
{
        // The next whole number in a PPM header, skipping white space and
        // comments. FALSE at the end of the data.
    BOOL NextNumber( const std::string &strData, size_t &nAt, long &nValue )
    {
        while ( nAt < strData.size() )
        {
            char c = strData[ nAt ];

            if ( c == '#' )
            {
                while ( nAt < strData.size() && strData[ nAt ] != '\n' )
                    nAt++;
            }
            else if ( c == ' ' || c == '\t' || c == '\r' || c == '\n' )
                nAt++;
            else
                break;
        }
        if ( nAt >= strData.size() || strData[ nAt ] < '0' || strData[ nAt ] > '9' )
            return FALSE;
        nValue = 0;
        while ( nAt < strData.size() && strData[ nAt ] >= '0' && strData[ nAt ] <= '9' )
        {
            nValue = ( nValue * 10 ) + ( strData[ nAt ] - '0' );
            if ( nValue > 100000000L )
                return FALSE;
            nAt++;
        }
        return TRUE;
    }

        // Two numbers, as a [u, v] array.
    BOOL GetPair( const IASLib::CJsonNode &oNode, const char *strKey, FLT anValue[ 2 ] )
    {
        const IASLib::CJsonNode *pPair = oNode.get( strKey );

        if ( pPair == NULL )
            return TRUE;

        RayJson::CWhere oWhere( strKey );

        if ( ! pPair->isArray() || pPair->size() != 2 || ! pPair->get( 0 )->isNumber() || ! pPair->get( 1 )->isNumber() )
            return RayJson::Fail( "must be an array of two numbers, [u, v]" );
        anValue[ 0 ] = (FLT)pPair->get( 0 )->doubleValue();
        anValue[ 1 ] = (FLT)pPair->get( 1 )->doubleValue();
        return TRUE;
    }
}

namespace
{
        // Decoded images and file contents, shared by every texture that
        // reads the same bytes, in every copy of every scene (each piece of
        // a chess set using one picture, each thread's copy of the scene):
        // keyed by a hash of the bytes and kept only while something uses
        // them.
    struct SImageKey
    {
        uint64_t    anHash[ 2 ];
        size_t      nSize;
        int         nWidth;         // for carried pixels; -1 for a file

        bool operator<( const SImageKey &oOther ) const
        {
            if ( anHash[ 0 ] != oOther.anHash[ 0 ] )
                return anHash[ 0 ] < oOther.anHash[ 0 ];
            if ( anHash[ 1 ] != oOther.anHash[ 1 ] )
                return anHash[ 1 ] < oOther.anHash[ 1 ];
            if ( nSize != oOther.nSize )
                return nSize < oOther.nSize;
            return nWidth < oOther.nWidth;
        }
    };

    std::mutex                                                          s_oCacheLock;
    std::map<SImageKey, std::weak_ptr<const CImageTexture::SImage> >    s_oImages;
    std::map<SImageKey, std::weak_ptr<const std::string> >              s_oFiles;

    SImageKey KeyOf( const char *pBytes, size_t nSize, int nWidth )
    {
        SImageKey oKey;

        RayJson::HashBytes( pBytes, nSize, oKey.anHash );
        oKey.nSize = nSize;
        oKey.nWidth = nWidth;
        return oKey;
    }

    template <class T>
    std::shared_ptr<const T> Find( std::map<SImageKey, std::weak_ptr<const T> > &oCache, const SImageKey &oKey )
    {
        typename std::map<SImageKey, std::weak_ptr<const T> >::iterator itFound = oCache.find( oKey );

        return ( itFound != oCache.end() ) ? itFound->second.lock() : std::shared_ptr<const T>();
    }

    template <class T>
    void Remember( std::map<SImageKey, std::weak_ptr<const T> > &oCache, const SImageKey &oKey, const std::shared_ptr<const T> &pValue )
    {
            // Forget what nothing uses any more.
        for ( typename std::map<SImageKey, std::weak_ptr<const T> >::iterator it = oCache.begin(); it != oCache.end(); )
        {
            if ( it->second.expired() )
                it = oCache.erase( it );
            else
                ++it;
        }
        oCache[ oKey ] = pValue;
    }
}

std::shared_ptr<const CImageTexture::SImage> CImageTexture::SharedImage( const std::string &strData, const std::string &strName,
                                                                         std::string &strError )
{
    SImageKey                     oKey = KeyOf( strData.data(), strData.size(), -1 );
    std::shared_ptr<const SImage> pShared;

    {
        std::lock_guard<std::mutex> oLock( s_oCacheLock );

        pShared = Find( s_oImages, oKey );
    }
    if ( pShared )
        return pShared;

    std::shared_ptr<SImage> pImage( new SImage );

    if ( ! ParseImage( strData, strName, *pImage, strError ) )
        return std::shared_ptr<const SImage>();

    std::lock_guard<std::mutex> oLock( s_oCacheLock );

        // Another thread may have decoded it meanwhile: use the one kept.
    pShared = Find( s_oImages, oKey );
    if ( ! pShared )
    {
        pShared = pImage;
        Remember( s_oImages, oKey, pShared );
    }
    return pShared;
}

CImageTexture::CImageTexture( void ) :
    m_bRepeat( TRUE ),
    m_bSrgb( FALSE )
{
    m_anScale[ 0 ] = m_anScale[ 1 ] = 1.0;
    m_anOffset[ 0 ] = m_anOffset[ 1 ] = 0.0;
}

BOOL CImageTexture::ParseImage( const std::string &strData, const std::string &strPath, SImage &oImage, std::string &strError )
{
    if ( CPngImage::IsPng( strData ) || CJpegImage::IsJpeg( strData ) || CWebpImage::IsWebp( strData ) )
    {
        std::string strWhy;
        BOOL        bRead;

        if ( CPngImage::IsPng( strData ) )
            bRead = CPngImage::Decode( strData, oImage.nWidth, oImage.nHeight, oImage.anPixels, strWhy, &oImage.anAlpha );
        else if ( CJpegImage::IsJpeg( strData ) )
            bRead = CJpegImage::Decode( strData, oImage.nWidth, oImage.nHeight, oImage.anPixels, strWhy );
        else
            bRead = CWebpImage::Decode( strData, oImage.nWidth, oImage.nHeight, oImage.anPixels, strWhy );
        if ( ! bRead )
        {
            strError = "\"" + strPath + "\" " + strWhy;
            return FALSE;
        }
        return TRUE;
    }
    if ( strData.size() >= 2 && strData[ 0 ] == 'P' && ( strData[ 1 ] == '6' || strData[ 1 ] == '3' ) )
    {
        size_t  nAt = 2;
        long    nWidth, nHeight, nMaximum;

        if ( ! NextNumber( strData, nAt, nWidth ) || ! NextNumber( strData, nAt, nHeight ) ||
             ! NextNumber( strData, nAt, nMaximum ) || nWidth < 1 || nHeight < 1 || nMaximum < 1 || nMaximum > 255 )
        {
            strError = "\"" + strPath + "\" isn't a PPM image with 8-bit channels";
            return FALSE;
        }
        oImage.nWidth = (int)nWidth;
        oImage.nHeight = (int)nHeight;
        oImage.anPixels.resize( (size_t)nWidth * (size_t)nHeight * 3 );

        if ( strData[ 1 ] == '6' )
        {
            nAt++;      // the single white space after the header
            if ( strData.size() < nAt + oImage.anPixels.size() )
            {
                strError = "\"" + strPath + "\" is shorter than its size says";
                return FALSE;
            }
            for ( size_t nIndex = 0; nIndex < oImage.anPixels.size(); nIndex++ )
                oImage.anPixels[ nIndex ] = (unsigned char)( ( (unsigned char)strData[ nAt + nIndex ] * 255 ) / nMaximum );
        }
        else
        {
            for ( size_t nIndex = 0; nIndex < oImage.anPixels.size(); nIndex++ )
            {
                long nValue;

                if ( ! NextNumber( strData, nAt, nValue ) || nValue > nMaximum )
                {
                    strError = "\"" + strPath + "\" has a bad or missing pixel value";
                    return FALSE;
                }
                oImage.anPixels[ nIndex ] = (unsigned char)( ( nValue * 255 ) / nMaximum );
            }
        }
        return TRUE;
    }

        // Ray's raw image: a 2-byte width and height, big-endian, then RGB.
    if ( strData.size() >= 4 )
    {
        int nWidth = ( (unsigned char)strData[ 0 ] << 8 ) | (unsigned char)strData[ 1 ];
        int nHeight = ( (unsigned char)strData[ 2 ] << 8 ) | (unsigned char)strData[ 3 ];

        if ( nWidth > 0 && nHeight > 0 && strData.size() == 4 + (size_t)nWidth * (size_t)nHeight * 3 )
        {
            oImage.nWidth = nWidth;
            oImage.nHeight = nHeight;
            oImage.anPixels.assign( strData.begin() + 4, strData.end() );
            return TRUE;
        }
    }

    strError = "\"" + strPath + "\" isn't a PNG, PPM or Ray raw image";
    return FALSE;
}

const char *CImageTexture::ChannelName( int nChannel )
{
    static const char *const astrNames[ CHANNEL_COUNT ] = { "alpha", "luminance", "red", "green", "blue" };

    return ( nChannel >= 0 && nChannel < CHANNEL_COUNT ) ? astrNames[ nChannel ] : "alpha";
}

int CImageTexture::ChannelByName( const std::string &strName )
{
    for ( int nChannel = 0; nChannel < CHANNEL_COUNT; nChannel++ )
    {
        if ( strName == ChannelName( nChannel ) )
            return nChannel;
    }
    return -1;
}

namespace
{
        // One channel of pixel (nX, nY), 0 to 255.
    inline int ChannelByte( const CImageTexture::SImage &oImage, int nX, int nY, int nChannel, BOOL bRepeat )
    {
        int nWidth = oImage.nWidth;
        int nHeight = oImage.nHeight;

        if ( bRepeat )
        {
            nX = ( ( nX % nWidth ) + nWidth ) % nWidth;
            nY = ( ( nY % nHeight ) + nHeight ) % nHeight;
        }
        else
        {
            nX = ( nX < 0 ) ? 0 : ( nX >= nWidth ) ? nWidth - 1 : nX;
            nY = ( nY < 0 ) ? 0 : ( nY >= nHeight ) ? nHeight - 1 : nY;
        }

        size_t nAt = ( (size_t)nY * (size_t)nWidth ) + (size_t)nX;

        switch ( nChannel )
        {
            case CImageTexture::CHANNEL_ALPHA:
                return oImage.anAlpha.empty() ? 255 : oImage.anAlpha[ nAt ];
            case CImageTexture::CHANNEL_LUMINANCE:
            {
                const unsigned char *pPixel = &oImage.anPixels[ nAt * 3 ];

                    // Rec. 709 weights, in ten-thousandths, rounded: integer
                    // only, so engines match threads.
                return (int)( ( 2126u * pPixel[ 0 ] + 7152u * pPixel[ 1 ] + 722u * pPixel[ 2 ] + 5000u ) / 10000u );
            }
            case CImageTexture::CHANNEL_RED:
            case CImageTexture::CHANNEL_GREEN:
            case CImageTexture::CHANNEL_BLUE:
                return oImage.anPixels[ nAt * 3 + (size_t)( nChannel - CImageTexture::CHANNEL_RED ) ];
            default:
                return 255;
        }
    }
}

FLT CImageTexture::SampleChannel( const SImage &oImage, FLT nU, FLT nV, int nChannel, BOOL bRepeat )
{
    if ( oImage.nWidth < 1 || oImage.nHeight < 1 )
        return 1.0;
    if ( nChannel == CHANNEL_ALPHA && oImage.anAlpha.empty() )
        return 1.0;

    FLT nX = ( nU * oImage.nWidth ) - 0.5;
    FLT nY = ( ( 1.0 - nV ) * oImage.nHeight ) - 0.5;

        // Far outside the image (a broken coordinate): its nearest edge.
    if ( ! ( nX > -1e9 && nX < 1e9 && nY > -1e9 && nY < 1e9 ) )
        return 1.0;

    FLT nX0 = (FLT)floor( (double)nX );
    FLT nY0 = (FLT)floor( (double)nY );
    FLT nFX = nX - nX0;
    FLT nFY = nY - nY0;
    int nPX = (int)nX0;
    int nPY = (int)nY0;
    FLT nUpper = ( ChannelByte( oImage, nPX, nPY, nChannel, bRepeat ) * ( 1.0 - nFX ) ) +
                 ( ChannelByte( oImage, nPX + 1, nPY, nChannel, bRepeat ) * nFX );
    FLT nLower = ( ChannelByte( oImage, nPX, nPY + 1, nChannel, bRepeat ) * ( 1.0 - nFX ) ) +
                 ( ChannelByte( oImage, nPX + 1, nPY + 1, nChannel, bRepeat ) * nFX );

    return ( ( nUpper * ( 1.0 - nFY ) ) + ( nLower * nFY ) ) / 255.0;
}

FLT CImageTexture::ChannelAt( FLT nU, FLT nV, int nChannel ) const
{
    if ( ! m_pImage )
        return 1.0;
    return SampleChannel( *m_pImage, nU * m_anScale[ 0 ] + m_anOffset[ 0 ], nV * m_anScale[ 1 ] + m_anOffset[ 1 ], nChannel, m_bRepeat );
}

CColor CImageTexture::Pixel( int nX, int nY ) const
{
    int nWidth = m_pImage->nWidth;
    int nHeight = m_pImage->nHeight;

    if ( m_bRepeat )
    {
        nX = ( ( nX % nWidth ) + nWidth ) % nWidth;
        nY = ( ( nY % nHeight ) + nHeight ) % nHeight;
    }
    else
    {
        nX = ( nX < 0 ) ? 0 : ( nX >= nWidth ) ? nWidth - 1 : nX;
        nY = ( nY < 0 ) ? 0 : ( nY >= nHeight ) ? nHeight - 1 : nY;
    }

    const unsigned char *pPixel = &m_pImage->anPixels[ ( ( (size_t)nY * (size_t)nWidth ) + (size_t)nX ) * 3 ];
    FLT                  anChannel[ 3 ];

    for ( int nIndex = 0; nIndex < 3; nIndex++ )
    {
        FLT nValue = pPixel[ nIndex ] / 255.0;

        if ( m_bSrgb )
            nValue = ( nValue <= 0.04045 ) ? nValue / 12.92 : (FLT)pow( (double)( ( nValue + 0.055 ) / 1.055 ), 2.4 );
        anChannel[ nIndex ] = nValue;
    }
    return CColor( anChannel[ 0 ], anChannel[ 1 ], anChannel[ 2 ] );
}

namespace
{
        // Mipmaps made, shared by every texture using the same image the
        // same way (sRGB or not); kept only while something uses them.
    std::mutex                                                                       s_oMipsLock;
    std::map<std::pair<const CImageTexture::SImage *, int>, std::weak_ptr<const CImageTexture::SMips> > s_oMips;
}

std::shared_ptr<const CImageTexture::SMips> CImageTexture::Mips( void ) const
{
    std::shared_ptr<const SMips> pMips = std::atomic_load( &m_pMips );

    if ( pMips )
        return pMips;

    std::pair<const SImage *, int> oKey( m_pImage.get(), m_bSrgb ? 1 : 0 );

    {
        std::lock_guard<std::mutex> oLock( s_oMipsLock );
        std::map<std::pair<const SImage *, int>, std::weak_ptr<const SMips> >::iterator itFound = s_oMips.find( oKey );

        if ( itFound != s_oMips.end() )
            pMips = itFound->second.lock();
    }
    if ( ! pMips || pMips->pImage != m_pImage )
    {
        std::shared_ptr<SMips> pNew( new SMips );
        int                    nWidth = m_pImage->nWidth;
        int                    nHeight = m_pImage->nHeight;

        pNew->pImage = m_pImage;
        pNew->bSrgb = m_bSrgb;
        while ( nWidth > 1 || nHeight > 1 )
        {
            SMips::SLevel oLevel;
            int           nFromWidth = nWidth;
            int           nFromHeight = nHeight;

            oLevel.nWidth = nWidth = ( nWidth + 1 ) / 2;
            oLevel.nHeight = nHeight = ( nHeight + 1 ) / 2;
            oLevel.anPixels.resize( (size_t)nWidth * (size_t)nHeight * 3 );

                // Each pixel averages the two by two below it, the last row
                // or column repeated where the level above has an odd size.
            const SMips::SLevel *pFrom = pNew->aoLevels.empty() ? NULL : &pNew->aoLevels.back();

            for ( int nY = 0; nY < nHeight; nY++ )
            {
                for ( int nX = 0; nX < nWidth; nX++ )
                {
                    double anSum[ 3 ] = { 0.0, 0.0, 0.0 };

                    for ( int nCorner = 0; nCorner < 4; nCorner++ )
                    {
                        int    nFromX = (std::min)( ( nX * 2 ) + ( nCorner & 1 ), nFromWidth - 1 );
                        int    nFromY = (std::min)( ( nY * 2 ) + ( nCorner >> 1 ), nFromHeight - 1 );
                        CColor oColor;

                        if ( pFrom )
                        {
                            const float *pPixel = &pFrom->anPixels[ ( ( (size_t)nFromY * (size_t)nFromWidth ) + (size_t)nFromX ) * 3 ];

                            oColor.Set( pPixel[ 0 ], pPixel[ 1 ], pPixel[ 2 ] );
                        }
                        else
                            oColor = Pixel( nFromX, nFromY );
                        anSum[ 0 ] += (double)oColor.GetR();
                        anSum[ 1 ] += (double)oColor.GetG();
                        anSum[ 2 ] += (double)oColor.GetB();
                    }

                    float *pTo = &oLevel.anPixels[ ( ( (size_t)nY * (size_t)nWidth ) + (size_t)nX ) * 3 ];

                    for ( int nChannel = 0; nChannel < 3; nChannel++ )
                        pTo[ nChannel ] = (float)( anSum[ nChannel ] / 4.0 );
                }
            }
            pNew->aoLevels.push_back( oLevel );
        }

        std::lock_guard<std::mutex> oLock( s_oMipsLock );

        for ( std::map<std::pair<const SImage *, int>, std::weak_ptr<const SMips> >::iterator it = s_oMips.begin(); it != s_oMips.end(); )
        {
            if ( it->second.expired() )
                it = s_oMips.erase( it );
            else
                ++it;
        }

            // Another thread may have made them meanwhile: use the ones kept.
        std::shared_ptr<const SMips> pKept = s_oMips[ oKey ].lock();

        if ( pKept && pKept->pImage == m_pImage )
            pMips = pKept;
        else
        {
            pMips = pNew;
            s_oMips[ oKey ] = pMips;
        }
    }
    std::atomic_store( &m_pMips, pMips );
    return pMips;
}

CColor CImageTexture::LevelPixel( const SMips::SLevel &oLevel, int nX, int nY ) const
{
    int nWidth = oLevel.nWidth;
    int nHeight = oLevel.nHeight;

    if ( m_bRepeat )
    {
        nX = ( ( nX % nWidth ) + nWidth ) % nWidth;
        nY = ( ( nY % nHeight ) + nHeight ) % nHeight;
    }
    else
    {
        nX = ( nX < 0 ) ? 0 : ( nX >= nWidth ) ? nWidth - 1 : nX;
        nY = ( nY < 0 ) ? 0 : ( nY >= nHeight ) ? nHeight - 1 : nY;
    }

    const float *pPixel = &oLevel.anPixels[ ( ( (size_t)nY * (size_t)nWidth ) + (size_t)nX ) * 3 ];

    return CColor( pPixel[ 0 ], pPixel[ 1 ], pPixel[ 2 ] );
}

CColor CImageTexture::Bilinear( const SMips *pMips, int nLevel, FLT nU, FLT nV ) const
{
    const SMips::SLevel *pLevel = ( nLevel > 0 ) ? &pMips->aoLevels[ (size_t)( nLevel - 1 ) ] : NULL;
    int                  nWidth = pLevel ? pLevel->nWidth : m_pImage->nWidth;
    int                  nHeight = pLevel ? pLevel->nHeight : m_pImage->nHeight;

        // v = 0 is the bottom of the image, whose first row is its top.
    FLT nX = ( nU * nWidth ) - 0.5;
    FLT nY = ( ( 1.0 - nV ) * nHeight ) - 0.5;
    FLT nX0 = (FLT)floor( (double)nX );
    FLT nY0 = (FLT)floor( (double)nY );
    FLT nFX = nX - nX0;
    FLT nFY = nY - nY0;
    int nPX = (int)nX0;
    int nPY = (int)nY0;

    CColor oTop = ( pLevel ? LevelPixel( *pLevel, nPX, nPY ) : Pixel( nPX, nPY ) ) * ( 1.0 - nFX );
    CColor oTopRight = ( pLevel ? LevelPixel( *pLevel, nPX + 1, nPY ) : Pixel( nPX + 1, nPY ) ) * nFX;
    CColor oBottom = ( pLevel ? LevelPixel( *pLevel, nPX, nPY + 1 ) : Pixel( nPX, nPY + 1 ) ) * ( 1.0 - nFX );
    CColor oBottomRight = ( pLevel ? LevelPixel( *pLevel, nPX + 1, nPY + 1 ) : Pixel( nPX + 1, nPY + 1 ) ) * nFX;
    CColor oUpper = oTop + oTopRight;
    CColor oLower = oBottom + oBottomRight;

    return ( oUpper * ( 1.0 - nFY ) ) + ( oLower * nFY );
}

CColor CImageTexture::ColorAt( const STexturePoint &oAt ) const
{
    if ( ! m_pImage )
        return CColor( 0, 0, 0 );

    FLT nU = ( oAt.bHasUV ? oAt.nU : 0.0 ) * m_anScale[ 0 ] + m_anOffset[ 0 ];
    FLT nV = ( oAt.bHasUV ? oAt.nV : 0.0 ) * m_anScale[ 1 ] + m_anOffset[ 1 ];

    oAt.Widths();

        // A footprint wider than a pixel of the image is looked up in the
        // mipmap levels either side of its width, blended by where between
        // them it falls.
    if ( oAt.bHasUV && ( oAt.nDU > 0.0 || oAt.nDV > 0.0 ) )
    {
        FLT nTexels = (std::max)( oAt.nDU * ABS( m_anScale[ 0 ] ) * m_pImage->nWidth,
                                  oAt.nDV * ABS( m_anScale[ 1 ] ) * m_pImage->nHeight );

        if ( nTexels > 1.0 )
        {
            std::shared_ptr<const SMips> pMips = Mips();
            int                          nLast = (int)pMips->aoLevels.size();
            FLT                          nLevel = (FLT)( log( (double)nTexels ) / log( 2.0 ) );

            if ( nLevel >= (FLT)nLast )
                return Bilinear( pMips.get(), nLast, nU, nV );

            int nLower = (int)floor( (double)nLevel );
            FLT nBlend = nLevel - nLower;

            return ( Bilinear( pMips.get(), nLower, nU, nV ) * ( 1.0 - nBlend ) ) +
                   ( Bilinear( pMips.get(), nLower + 1, nU, nV ) * nBlend );
        }
    }
    return Bilinear( NULL, 0, nU, nV );
}

void CImageTexture::ToJson( IASLib::CObjectNode &oNode ) const
{
    if ( ! m_strFile.empty() || m_pImage )
    {
        std::shared_ptr<const std::string> pData = m_pFileData;

            // An image that came inside a scene copy has no file of its own:
            // to save it, make one, in Ray's raw format.
        if ( ! pData && m_pImage )
        {
            std::string strRaw;

            strRaw += (char)( ( m_pImage->nWidth >> 8 ) & 0xFF );
            strRaw += (char)( m_pImage->nWidth & 0xFF );
            strRaw += (char)( ( m_pImage->nHeight >> 8 ) & 0xFF );
            strRaw += (char)( m_pImage->nHeight & 0xFF );
            strRaw.append( (const char *)m_pImage->anPixels.data(), m_pImage->anPixels.size() );
            pData.reset( new std::string( strRaw ) );
        }

        oNode.put( "file", RayJson::SceneFileName( m_strFile.empty() ? std::string( "textures/image.raw" ) : m_strFile, m_strPath, pData ) );
    }
    if ( m_pImage && RayJson::EmbeddingData() )
    {
            // A copy for a task carries the image: the file itself where it
            // is smaller than its pixels (a PNG, JPEG or WebP), which the
            // task decodes to the same pixels; else the pixels.
        if ( m_pFileData && m_pFileData->size() < m_pImage->anPixels.size() )
        {
            RayJson::PutBinary( oNode, "data", m_pFileData );
        }
        else
        {
            oNode.put( "width", m_pImage->nWidth );
            oNode.put( "height", m_pImage->nHeight );
            RayJson::PutBinary( oNode, "pixels", m_pImage->anPixels );
            if ( ! m_pImage->anAlpha.empty() )
                RayJson::PutBinary( oNode, "alpha", m_pImage->anAlpha );
        }
    }
    oNode.putArray( "scale" )->add( (double)m_anScale[ 0 ] )->add( (double)m_anScale[ 1 ] );
    oNode.putArray( "offset" )->add( (double)m_anOffset[ 0 ] )->add( (double)m_anOffset[ 1 ] );
    RayJson::PutBool( oNode, "repeat", m_bRepeat );
    RayJson::PutBool( oNode, "srgb", m_bSrgb );
}

BOOL CImageTexture::FromJson( const IASLib::CJsonNode &oNode )
{
    static const char *const astrFields[] = { "file", "width", "height", "pixels", "alpha", "data", "scale", "offset", "repeat", "srgb", NULL };
    std::shared_ptr<SImage> pImage( new SImage );
    std::shared_ptr<const SImage> pShared;

    if ( ! RayJson::OnlyFields( oNode, astrFields ) ||
         ! RayJson::GetString( oNode, "file", m_strFile, FALSE ) ||
         ! GetPair( oNode, "scale", m_anScale ) ||
         ! GetPair( oNode, "offset", m_anOffset ) ||
         ! RayJson::GetBool( oNode, "repeat", m_bRepeat, FALSE ) ||
         ! RayJson::GetBool( oNode, "srgb", m_bSrgb, FALSE ) )
        return FALSE;

    const IASLib::CJsonNode *pPixels = oNode.get( "pixels" );
    const IASLib::CJsonNode *pData = oNode.get( "data" );

    if ( pData && ! pPixels )
    {
            // The file itself, carried in the scene (a copy sent to a task).
        std::vector<unsigned char> anData;
        std::string                strError;

        if ( ! RayJson::BinaryValue( *pData, anData ) )
            return RayJson::Fail( "data must be the image file, in base64" );

        std::string strData( anData.begin(), anData.end() );

        pShared = SharedImage( strData, m_strFile, strError );
        if ( ! pShared )
            return RayJson::Fail( strError );

        SImageKey                          oKey = KeyOf( strData.data(), strData.size(), -1 );
        std::shared_ptr<const std::string> pFile;
        std::lock_guard<std::mutex>        oLock( s_oCacheLock );

        pFile = Find( s_oFiles, oKey );
        if ( ! pFile )
        {
            pFile.reset( new std::string( strData ) );
            Remember( s_oFiles, oKey, pFile );
        }
        m_pFileData = pFile;
    }
    else if ( pPixels )
    {
            // Pixels carried in the scene (a copy sent to a task).
        if ( ! RayJson::GetInt( oNode, "width", pImage->nWidth, 1, 65535, TRUE ) ||
             ! RayJson::GetInt( oNode, "height", pImage->nHeight, 1, 65535, TRUE ) )
            return FALSE;
        if ( ! RayJson::BinaryValue( *pPixels, pImage->anPixels ) ||
             pImage->anPixels.size() != (size_t)pImage->nWidth * (size_t)pImage->nHeight * 3 )
            return RayJson::Fail( "pixels must be width x height RGB bytes, in base64" );

        const IASLib::CJsonNode *pAlpha = oNode.get( "alpha" );

        if ( pAlpha && ( ! RayJson::BinaryValue( *pAlpha, pImage->anAlpha ) ||
                         pImage->anAlpha.size() != (size_t)pImage->nWidth * (size_t)pImage->nHeight ) )
            return RayJson::Fail( "alpha must be width x height bytes, in base64" );

            // Keyed by the pixels, and the alpha too where there is one (its
            // bytes appended, so its key differs from the same pixels' alone).
        std::string strKey( (const char *)pImage->anPixels.data(), pImage->anPixels.size() );

        strKey.append( (const char *)pImage->anAlpha.data(), pImage->anAlpha.size() );

        SImageKey                    oKey = KeyOf( strKey.data(), strKey.size(), pImage->nWidth );
        std::lock_guard<std::mutex>  oLock( s_oCacheLock );

        pShared = Find( s_oImages, oKey );
        if ( ! pShared )
        {
            pShared = pImage;
            Remember( s_oImages, oKey, pShared );
        }
    }
    else
    {
        std::string strError;

        if ( m_strFile.empty() )
            return RayJson::Fail( "needs \"file\"" );
        std::string strData;

        if ( ! RayJson::ReadSceneFile( m_strFile, strData, m_strPath, strError ) )
            return RayJson::Fail( "can't open the image \"" + m_strFile + "\"" );

        SImageKey                       oKey = KeyOf( strData.data(), strData.size(), -1 );
        std::shared_ptr<const std::string> pFile;

        pShared = SharedImage( strData, m_strFile, strError );
        if ( ! pShared )
            return RayJson::Fail( strError );

        std::lock_guard<std::mutex> oLock( s_oCacheLock );

        pFile = Find( s_oFiles, oKey );
        if ( ! pFile )
        {
            pFile.reset( new std::string( strData ) );
            Remember( s_oFiles, oKey, pFile );
        }
        m_pFileData = pFile;
    }
    m_pImage = pShared;
    return TRUE;
}
