/*************************************************************************
*   CPictureFinish                                                       *
*                                                                        *
*   Finishing a traced picture (see PictureFinish.h).                    *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#include "Globals.h"

#include "PictureFinish.h"
#include "Bloom.h"
#include "Camera.h"
#include "Color.h"
#include "ColorModel.h"
#include "Denoise.h"
#include "Filters.h"
#include "ImageFile.h"
#include "ImageWriter.h"
#include "Lens.h"
#include "Scene.h"

void CPictureFinish::Prepare( CScene &oScene, CImageFile &oImageFile )
{
        // A color model that works on the whole image (film) needs every
        // pixel's linear color.
    if ( oScene.GetCamera().GetColorModel().NeedsWholeImage() && ! oImageFile.KeepsLinear() )
        oImageFile.KeepLinear();
    if ( NeedsPasses( oScene ) )
        oScene.GetSettings().SetPasses( TRUE );
}

BOOL CPictureFinish::NeedsPasses( CScene &oScene )
{
    return oScene.GetCamera().GetDenoise().IsOn() ? TRUE : FALSE;
}

BOOL CPictureFinish::HasFlare( CScene &oScene )
{
    const CLens *pLens = oScene.GetCamera().GetLens();

    return ( pLens && pLens->GetFlare().bOn && ! oScene.GetCamera().IsPanorama() ) ? TRUE : FALSE;
}

BOOL CPictureFinish::NeedsColors( CScene &oScene )
{
        // Bloom spreads light over the whole image once it is in, and the
        // denoiser blurs it, guided by the passes.
    return ( oScene.GetCamera().GetBloom().IsOn() || NeedsPasses( oScene ) ||
             oScene.GetCamera().GetFilters().NeedsWholeImage() || HasFlare( oScene ) ) ? TRUE : FALSE;
}

void CPictureFinish::Finish( CScene &oScene, CImageFile &oImageFile, int nWidth, int nHeight, std::vector<FLT> &anColors,
                             const std::vector<double> &anPasses, CLensFlare::SReport *pFlare )
{
    CCamera            &oCamera = oScene.GetCamera();
    const CColorModel  &oColorModel = oCamera.GetColorModel();

    if ( ! anColors.empty() )
    {
            // Denoise, then spread the bright light, then write every pixel
            // again.
        if ( oCamera.GetDenoise().IsOn() && ! anPasses.empty() )
            oCamera.GetDenoise().Apply( anColors, anPasses, nWidth, nHeight, oCamera.GetExposure() );
            // The lens's flare, traced from the lights onto the whole image.
        if ( HasFlare( oScene ) )
            CLensFlare::Add( oScene, nWidth, nHeight, anColors, pFlare );
            // Filters over the lens spread the light first, then the lens
            // and film's own glow.
        oCamera.GetFilters().Apply( anColors, nWidth, nHeight );
        if ( oCamera.GetBloom().IsOn() )
            oCamera.GetBloom().Apply( anColors, nWidth, nHeight );

        CImageWriter oWriter( oImageFile, oColorModel, oCamera.GetExposure() );

        for ( int nY = 0; nY < nHeight; nY++ )
        {
            for ( int nX = 0; nX < nWidth; nX++ )
            {
                size_t nPixel = ( ( (size_t)nY * (size_t)nWidth ) + (size_t)nX ) * 3;

                oWriter.PutPixel( nX, nY, CColor( anColors[ nPixel ], anColors[ nPixel + 1 ], anColors[ nPixel + 2 ] ) );
            }
        }
    }
    if ( oColorModel.NeedsWholeImage() )
        oColorModel.Finish( oImageFile );
}
