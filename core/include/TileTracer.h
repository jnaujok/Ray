/*************************************************************************
*   CTileTracer                                                          *
*                                                                        *
*   Traces one tile of an image, the work unit a task asks the master    *
*   for: runs the camera's pixel sampler over the tile, makes each       *
*   primary ray (through the lens, once for each channel with a          *
*   chromatic one), traces it, and keeps the finished pixels.            *
*                                                                        *
*   The pixels are linear colors before the camera's exposure, as        *
*   doubles. Threads and networked engines both trace with this, and     *
*   doubles cross the wire exactly, so they make the same image.         *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#ifndef __TILETRACER_H__
#define __TILETRACER_H__

#include "PixelWriter.h"
#include "RayCounts.h"

#include <memory>
#include <vector>

class CScene;
class CPixelSampler;

    // A rectangle of the image, in pixels; with a step above 1, only the
    // pixels in it whose x and y (in the image) are both multiples of the
    // step, as a progressive trace's coarser passes trace them. With nSkip
    // set, the pixels on the grid twice as coarse are left out too, since
    // the pass before traced them. A tile's pixels go row by row from the
    // top left, its own pixels only.
struct STile
{
    int nLeft = 0;
    int nTop = 0;
    int nWidth = 0;
    int nHeight = 0;
    int nStep = 1;          // a power of two
    int nSkip = 0;          // 1: leave out the grid of nStep * 2

        /// Whether pixel (nX, nY) of the image is one of this tile's.
    bool        Has( int nX, int nY ) const
                {
                    if ( nX < nLeft || nY < nTop || nX >= nLeft + nWidth || nY >= nTop + nHeight )
                        return false;
                    if ( ( nX % nStep ) != 0 || ( nY % nStep ) != 0 )
                        return false;
                    return ! ( nSkip && ( nX % ( nStep * 2 ) ) == 0 && ( nY % ( nStep * 2 ) ) == 0 );
                }
        /// How many pixels the tile has.
    long long   Pixels( void ) const
                {
                    if ( nWidth <= 0 || nHeight <= 0 || nStep <= 0 )
                        return 0;
                    if ( nStep == 1 && ! nSkip )
                        return (long long)nWidth * (long long)nHeight;

                    long long nAll = Multiples( nLeft, nWidth, nStep ) * Multiples( nTop, nHeight, nStep );

                    if ( nSkip )
                        nAll -= Multiples( nLeft, nWidth, nStep * 2 ) * Multiples( nTop, nHeight, nStep * 2 );
                    return nAll;
                }
        /// Calls fnPixel( x, y ) for each of the tile's pixels, row by row.
    template <class F>
    void        ForEach( F fnPixel ) const
                {
                    for ( int nY = FirstMultiple( nTop, nStep ); nY < nTop + nHeight; nY += nStep )
                    {
                        bool bCoarseRow = nSkip && ( nY % ( nStep * 2 ) ) == 0;

                        for ( int nX = FirstMultiple( nLeft, nStep ); nX < nLeft + nWidth; nX += nStep )
                        {
                            if ( bCoarseRow && ( nX % ( nStep * 2 ) ) == 0 )
                                continue;
                            fnPixel( nX, nY );
                        }
                    }
                }
        /// Whether two tiles are the same pixels.
    bool        Same( const STile &oOther ) const
                {
                    return nLeft == oOther.nLeft && nTop == oOther.nTop && nWidth == oOther.nWidth &&
                           nHeight == oOther.nHeight && nStep == oOther.nStep && nSkip == oOther.nSkip;
                }

    static int          FirstMultiple( int nFrom, int nStep ) { return ( ( nFrom + nStep - 1 ) / nStep ) * nStep; }
    static long long    Multiples( int nFrom, int nCount, int nStep )
                        {
                            int nFirst = FirstMultiple( nFrom, nStep );

                            return ( nFirst >= nFrom + nCount ) ? 0 : (long long)( ( nFrom + nCount - 1 - nFirst ) / nStep + 1 );
                        }
};

class CTileTracer : public CPixelWriter
{
    protected:
        STile                   m_oTile;
        std::vector<double>    *m_pColors;
            // This task's copy of the camera's sampler, which keeps the tile's
            // state as it goes: the scene's own is shared by every task.
        std::unique_ptr<CPixelSampler>  m_pSampler;
        const CPixelSampler    *m_pSamplerOf;       // the camera's sampler it copies

    public:
                                CTileTracer( void );
                               ~CTileTracer( void );

            /// Traces oTile of the scene. anColors gets its pixels row by
            /// row from the top left, red, green and blue (a sparse tile's
            /// pixels only, each traced as a tile of its own row's run, so
            /// it comes out as in a whole tile). Returns the number
            /// of primary rays traced; *pCounts, if given, gets every ray
            /// the tile cast, by kind.
        long long               Trace( CScene &oScene, const STile &oTile, std::vector<double> &anColors, CRayCounts *pCounts = NULL );
            /// Drops the copy of the camera's sampler, before the scene it
            /// came from goes (a new scene could reuse its address).
        void                    Forget( void );

            /// Where the sampler puts the tile's pixels.
        virtual BOOL            PutPixel( int nX, int nY, const CColor &oColor );

    private:
                                CTileTracer( const CTileTracer & );
        CTileTracer            &operator =( const CTileTracer & );
            /// Traces a whole rectangle (nStep 1, no skip).
        long long               TraceRectangle( CScene &oScene, const STile &oTile, std::vector<double> &anColors, CRayCounts *pCounts );
};

#endif // __TILETRACER_H__
