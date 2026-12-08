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

    // A rectangle of the image, in pixels.
struct STile
{
    int nLeft = 0;
    int nTop = 0;
    int nWidth = 0;
    int nHeight = 0;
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
            /// row from the top left, red, green and blue. Returns the number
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
};

#endif // __TILETRACER_H__
