    #include "Globals.h"

#include "Color.h"
#include "ImageFile.h"
#include "ClipColorModel.h"

CImageFile::CImageFile( LPCSTR strFilename, int nWidth, int nHeight, BOOL bRead )
{
    DWORD       nX;
    DWORD       nY;
    BYTE        nColor;
    BYTE        nLow;
    BYTE        nHigh;

    m_nWidth = (DWORD)nWidth;
    m_nHeight = (DWORD)nHeight;

    if ( bRead )
        m_pFile = fopen( strFilename, "r+b" );
    else
        m_pFile = fopen( strFilename, "w+b" );

    if ( m_pFile )
    {
        setvbuf( m_pFile, NULL, _IOFBF, 16384 );

        if ( bRead )
        {
            BYTE    achHeader[ 4 ];

            if ( fread( achHeader, sizeof( BYTE ), 4, m_pFile ) == 4 )
            {
                m_nWidth = (DWORD)achHeader[ 0 ] * 256 + (DWORD)achHeader[ 1 ];
                m_nHeight = (DWORD)achHeader[ 2 ] * 256 + (DWORD)achHeader[ 3 ];
            }
            else
            {
                m_nWidth = 0;
                m_nHeight = 0;
            }
        }
        else
        {
            nLow = (BYTE)(m_nWidth % 256);
            nHigh = (BYTE)(( m_nWidth / 256 ) % 256);
            fwrite( &nHigh, sizeof( BYTE ), 1, m_pFile );
            fwrite( &nLow, sizeof( BYTE ), 1, m_pFile );
            nLow = (BYTE)(m_nHeight % 256);
            nHigh = (BYTE)(( m_nHeight / 256 ) % 256);
            fwrite( &nHigh, sizeof( BYTE ), 1, m_pFile );
            fwrite( &nLow, sizeof( BYTE ), 1, m_pFile );

            nColor = 0;
            nY = 0;
            while ( nY < m_nHeight )
            {
                nX = 0;
                while ( nX < m_nWidth )
                {
                    fwrite( &nColor, sizeof( BYTE ), 1, m_pFile );
                    fwrite( &nColor, sizeof( BYTE ), 1, m_pFile );
                    fwrite( &nColor, sizeof( BYTE ), 1, m_pFile );
                    nX++;
                }
                nY++;
            }
        }
    }
}

CImageFile::CImageFile( int nWidth, int nHeight )
{
    m_nWidth = (DWORD)( ( nWidth > 0 ) ? nWidth : 0 );
    m_nHeight = (DWORD)( ( nHeight > 0 ) ? nHeight : 0 );
    m_pFile = NULL;
    m_abMemory.assign( (size_t)m_nWidth * (size_t)m_nHeight * 3, 0 );
}

CImageFile::~CImageFile( void )
{
    if ( m_pFile )
    {
        HoldInMemory( FALSE );
        fflush( m_pFile );
        fclose( m_pFile );
    }
}

CColor CImageFile::GetPoint( int nX, int nY )
{
    long    dwOffset;
    CColor  oColor;
    BYTE    nRed, nGreen, nBlue;
    FLT     fRed, fGreen, fBlue;

    if ( ( nX < 0 ) || ( nY < 0 ) || ( (DWORD)nX >= m_nWidth ) || ( (DWORD)nY >= m_nHeight ) )
        return oColor;

    if ( ! m_abMemory.empty() )
    {
        size_t  nAt = ( ( (size_t)m_nWidth * (size_t)nY ) + (size_t)nX ) * 3;

        oColor.Set( (FLT)m_abMemory[ nAt ] / 255.0, (FLT)m_abMemory[ nAt + 1 ] / 255.0, (FLT)m_abMemory[ nAt + 2 ] / 255.0 );
        return oColor;
    }

    if ( m_pFile )
    {
        dwOffset = 4 + ( ( ( m_nWidth * nY ) + nX ) * 3 );

        m_nWriteAt = -1;
        fseek( m_pFile, dwOffset, SEEK_SET );

        BYTE    achPixel[ 3 ] = { 0, 0, 0 };

        if ( fread( achPixel, sizeof( BYTE ), 3, m_pFile ) != 3 )
            return oColor;
        nRed = achPixel[ 0 ];
        nGreen = achPixel[ 1 ];
        nBlue = achPixel[ 2 ];
        
        fRed = (FLT)nRed;
        fGreen = (FLT)nGreen;
        fBlue = (FLT)nBlue;

        fRed /= 255.0;
        fGreen /= 255.0;
        fBlue /= 255.0;

        oColor.Set( fRed, fGreen, fBlue );
    }

    return oColor;
}

void CImageFile::HoldInMemory( BOOL bOn )
{
    if ( m_pFile == NULL || ( bOn ? TRUE : FALSE ) == ( m_abMemory.empty() ? FALSE : TRUE ) )
        return;     // an image of memory alone, or held already (or not)
    if ( bOn )
    {
        std::vector<BYTE> abPixels;

        if ( CopyRGB( abPixels ) )
            m_abMemory.swap( abPixels );
        return;
    }
    m_nWriteAt = -1;
    if ( fseek( m_pFile, 4, SEEK_SET ) == 0 )
        fwrite( m_abMemory.data(), 1, m_abMemory.size(), m_pFile );
    fflush( m_pFile );
    m_abMemory.clear();
}

BOOL CImageFile::CopyRGB( std::vector<BYTE> &abOut )
{
    size_t nBytes = (size_t)m_nWidth * (size_t)m_nHeight * 3;

    if ( ! m_abMemory.empty() )
    {
        abOut = m_abMemory;
        return TRUE;
    }
    if ( m_pFile == NULL )
        return FALSE;
    abOut.assign( nBytes, 0 );
    m_nWriteAt = -1;
    fflush( m_pFile );
    if ( fseek( m_pFile, 4, SEEK_SET ) != 0 )
        return FALSE;

        // A pixel not written yet may be past the end of the file: black.
    size_t nRead = fread( abOut.data(), 1, nBytes, m_pFile );

    (void)nRead;
    clearerr( m_pFile );
    return TRUE;
}

BOOL CImageFile::PutPoint( int nX, int nY, const CColor &oColor )
{
    CClipColorModel oModel;
    BYTE            nRed, nGreen, nBlue;

    oModel.ToRGB( oColor, nRed, nGreen, nBlue );
    return PutRGB( nX, nY, nRed, nGreen, nBlue );
}

BOOL CImageFile::PutLinear( int nX, int nY, const CColor &oColor )
{
    if ( m_anLinear.empty() || ( nX < 0 ) || ( nY < 0 ) || ( (DWORD)nX >= m_nWidth ) || ( (DWORD)nY >= m_nHeight ) )
        return FALSE;

    CColor  oCopy( oColor );
    size_t  nAt = ( ( (size_t)m_nWidth * (size_t)nY ) + (size_t)nX ) * 3;

    m_anLinear[ nAt ] = (float)oCopy.GetR();
    m_anLinear[ nAt + 1 ] = (float)oCopy.GetG();
    m_anLinear[ nAt + 2 ] = (float)oCopy.GetB();
    return TRUE;
}

BOOL CImageFile::PutPasses( int nX, int nY, const double *anValues )
{
    if ( m_anPasses.empty() || ( nX < 0 ) || ( nY < 0 ) || ( (DWORD)nX >= m_nWidth ) || ( (DWORD)nY >= m_nHeight ) )
        return FALSE;

    size_t nAt = ( ( (size_t)m_nWidth * (size_t)nY ) + (size_t)nX ) * 7;

    for ( int nValue = 0; nValue < 7; nValue++ )
        m_anPasses[ nAt + (size_t)nValue ] = (float)anValues[ nValue ];
    return TRUE;
}

BOOL CImageFile::PutRGB( int nX, int nY, BYTE nRed, BYTE nGreen, BYTE nBlue )
{
    long    dwOffset;
    BOOL    bRetVal = FALSE;

    if ( ( nX < 0 ) || ( nY < 0 ) || ( (DWORD)nX >= m_nWidth ) || ( (DWORD)nY >= m_nHeight ) )
        return FALSE;

    if ( ! m_abMemory.empty() )
    {
        size_t  nAt = ( ( (size_t)m_nWidth * (size_t)nY ) + (size_t)nX ) * 3;

        m_abMemory[ nAt ] = nRed;
        m_abMemory[ nAt + 1 ] = nGreen;
        m_abMemory[ nAt + 2 ] = nBlue;
        return TRUE;
    }

    if ( m_pFile )
    {
        dwOffset = 4 + ( ( ( m_nWidth * nY ) + nX ) * 3 );

            // A seek flushes the file's buffer, so the pixel after the last
            // one written goes on without one.
        if ( dwOffset != m_nWriteAt )
            fseek( m_pFile, dwOffset, SEEK_SET );

        if ( ( fwrite( &nRed, sizeof( BYTE ), 1, m_pFile ) == 1 ) &&
             ( fwrite( &nGreen, sizeof( BYTE ), 1, m_pFile ) == 1 ) &&
             ( fwrite( &nBlue, sizeof( BYTE ), 1, m_pFile ) == 1 ) )
        {
            bRetVal = TRUE;
            m_nWriteAt = dwOffset + 3;
        }
        else
            m_nWriteAt = -1;
    }

    return bRetVal;
}
