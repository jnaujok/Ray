#ifndef __IMAGE_FILE__
#define __IMAGE_FILE__

#include "Globals.h"
#include <stdio.h>
#include <vector>

class CColor;

class CImageFile
{
    protected:
        DWORD       m_nWidth;
        DWORD       m_nHeight;
        FILE       *m_pFile;
        long        m_nWriteAt = -1;   // where the file is after the last pixel written (-1: unknown), so pixels in a row need no seek
        std::vector<float>  m_anLinear;     // linear colors, if KeepLinear was called
        std::vector<float>  m_anPasses;     // albedo, normal and depth for each pixel, if KeepPasses was called
        std::vector<BYTE>   m_abMemory;     // red, green, blue for each pixel, for an image kept in memory
    public:
                    CImageFile( LPCSTR strFilename, int nWidth, int nHeight, BOOL bRead );
            // An image kept only in memory, with no file: every pixel black
            // until it is written. GetPoint reads back what PutRGB wrote, and
            // a subclass can override PutRGB to see each pixel as it arrives
            // (the scene editor's progressive render does).
                    CImageFile( int nWidth, int nHeight );
        virtual    ~CImageFile( void );

        CColor      GetPoint( int nX, int nY );
            // Writes a color the way the 1997 code did (the clip color model).
        BOOL        PutPoint( int nX, int nY, const CColor &oColor );
        virtual BOOL PutRGB( int nX, int nY, BYTE nRed, BYTE nGreen, BYTE nBlue );
            // Keep every pixel's linear color as well as its bytes, for a
            // high dynamic range file.
        void        KeepLinear( void ) { m_anLinear.assign( (size_t)m_nWidth * (size_t)m_nHeight * 3, 0.0f ); }
        BOOL        KeepsLinear( void ) const { return m_anLinear.empty() ? FALSE : TRUE; }
        BOOL        PutLinear( int nX, int nY, const CColor &oColor );
            // Red, green and blue for each pixel, row by row from the top left.
        const std::vector<float> &GetLinear( void ) const { return m_anLinear; }
            // Keep every pixel's passes too (albedo red, green and blue,
            // normal x, y and z, depth: seven values; see Passes.h), for an
            // OpenEXR file.
        void        KeepPasses( void ) { m_anPasses.assign( (size_t)m_nWidth * (size_t)m_nHeight * 7, 0.0f ); }
        BOOL        KeepsPasses( void ) const { return m_anPasses.empty() ? FALSE : TRUE; }
        BOOL        PutPasses( int nX, int nY, const double *anValues );
            // Seven values for each pixel, row by row from the top left.
        const std::vector<float> &GetPasses( void ) const { return m_anPasses; }
            // The bytes of an image kept in memory, red, green and blue for
            // each pixel, row by row from the top left (empty for a file).
        const std::vector<BYTE> &GetMemory( void ) const { return m_abMemory; }
            // Every pixel's bytes so far, red, green and blue, row by row from
            // the top left, from the file or memory (a progressive trace's
            // preview reads them after each pass).
        BOOL        CopyRGB( std::vector<BYTE> &abOut );
            // Holds a file's pixels in memory while bOn (they are read from
            // it first), writing them all to the file, in order, when turned
            // off or the image is closed: for a progressive trace, which
            // paints most pixels several times over.
        void        HoldInMemory( BOOL bOn );
        BOOL        IsOpen( void ) const { return ( m_pFile != NULL || ! m_abMemory.empty() ) ? TRUE : FALSE; }

        DWORD       GetWidth( void ) { return m_nWidth; }
        DWORD       GetHeight( void ) { return m_nHeight; }
};

#endif
