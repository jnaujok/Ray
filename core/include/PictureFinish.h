/*************************************************************************
*   CPictureFinish                                                       *
*                                                                        *
*   What happens to a picture once every pixel has been traced, in the   *
*   one order every renderer uses: the denoiser, the lens's flare, the   *
*   filters over the lens, the glow of lens and film (bloom), then the   *
*   pixels written through the camera's color model, and last what that  *
*   model does to the whole image (film's grain and spread of light).    *
*                                                                        *
*   A renderer calls Prepare before it traces, keeps every pixel's       *
*   linear color if NeedsColors says so (and its passes, RayPasses, if   *
*   NeedsPasses does), and calls Finish when they are all in. One with a *
*   denoiser of its own runs that first and gives Finish no passes.      *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __PICTUREFINISH_H__
#define __PICTUREFINISH_H__

#include "Globals.h"
#include "LensFlare.h"

#include <vector>

class CScene;
class CImageFile;

class CPictureFinish
{
    public:
            /// Sets oScene and oImageFile up for what Finish will need: the
            /// passes traced for a denoiser, and the linear colors kept for a
            /// color model that works on the whole image.
        static void     Prepare( CScene &oScene, CImageFile &oImageFile );
            /// Whether Finish needs every pixel's linear color.
        static BOOL     NeedsColors( CScene &oScene );
            /// Whether it needs every pixel's passes too, for the denoiser.
        static BOOL     NeedsPasses( CScene &oScene );
            /// Whether the lens's flare is traced onto the picture.
        static BOOL     HasFlare( CScene &oScene );

            /// Finishes a picture of nWidth by nHeight pixels. anColors has
            /// their linear colors, row by row from the top left (red, green
            /// and blue), and is worked on in place; empty, the pixels
            /// already in oImageFile are left as they are. anPasses has their
            /// passes (RayPasses::VALUES each); empty, nothing is denoised.
            /// *pFlare, if given, gets what the flare took.
        static void     Finish( CScene &oScene, CImageFile &oImageFile, int nWidth, int nHeight, std::vector<FLT> &anColors,
                                const std::vector<double> &anPasses, CLensFlare::SReport *pFlare = NULL );
};

#endif // __PICTUREFINISH_H__
