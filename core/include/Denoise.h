/*************************************************************************
*   CDenoise                                                             *
*                                                                        *
*   Ray's own denoiser ("denoise" on the camera): once the image is      *
*   traced, the noise a few rays a pixel leave (grainy soft shadows,     *
*   glossy reflections, haze) is smoothed away, guided by the passes     *
*   (Passes.h), so a render needs fewer rays a pixel for the same look.  *
*                                                                        *
*   It is an edge-avoiding a-trous wavelet filter (Dammertz et al.,      *
*   2010): "levels" rounds (1 to 8; default 4) of a 5x5 B3-spline        *
*   blur, its taps twice as far apart each round, so the filter reaches  *
*   about 2^(levels+1) pixels. A tap counts for less the more its        *
*   normal, depth and albedo differ from the pixel's (so edges and the   *
*   outlines of objects stay sharp), and the more its color does: two    *
*   colors (scaled by the camera's exposure and compressed to 0..1 as    *
*   x/(1+x)) "color" apart (0.01 to 10; default 0.25) count for a third  *
*   as much as equal ones, and the allowance halves each round. The      *
*   color is divided by its albedo first and multiplied back after       *
*   (the light falling on the surface is blurred, not its texture), so   *
*   textures keep their detail. Pixels that met nothing blend only with  *
*   each other. "strength" (0 to 1; default 0, off) mixes the result     *
*   with the traced image.                                               *
*                                                                        *
*   "method": "oidn" (2026-alpha-0.36.5) uses Intel's Open Image Denoise *
*   instead (its RT filter, a neural network, on the colors with the     *
*   albedo and normal passes beside them), in a build with RAY_OIDN;     *
*   elsewhere it falls back to the wavelet filter. "strength" mixes it   *
*   in the same way; "levels" and "color" are the wavelet's only.        *
*                                                                        *
*   It needs the whole image and its passes, so the master turns the     *
*   scene's passes on and applies it once every tile is in, before the   *
*   bloom: networked engines and threads give the same image.            *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __DENOISE_H__
#define __DENOISE_H__

#include "Globals.h"

#include <vector>

namespace IASLib
{
    class CJsonNode;
    class CObjectNode;
}

class CDenoise
{
    public:
        enum EMethod { METHOD_WAVELET = 0, METHOD_OIDN = 1 };

    protected:
        FLT                 m_nStrength;
        int                 m_nLevels;
        FLT                 m_nColor;
        int                 m_nMethod;

            // The wavelet filter.
        void                Wavelet( std::vector<FLT> &anColors, const std::vector<double> &anPasses,
                                     int nWidth, int nHeight, FLT nExposure ) const;
            // Open Image Denoise; FALSE if this build hasn't it or it failed.
        BOOL                Oidn( std::vector<FLT> &anColors, const std::vector<double> &anPasses, int nWidth, int nHeight ) const;

    public:
                            CDenoise( void ) : m_nStrength( 0.0 ), m_nLevels( 4 ), m_nColor( 0.25 ), m_nMethod( METHOD_WAVELET ) {}

        int                 GetMethod( void ) const { return m_nMethod; }
        void                SetMethod( int nMethod ) { m_nMethod = ( nMethod == METHOD_OIDN ) ? METHOD_OIDN : METHOD_WAVELET; }
            /// Whether this build has Open Image Denoise (RAY_OIDN).
        static BOOL         HasOidn( void );

        BOOL                IsOn( void ) const { return ( m_nStrength > 0.0 ) ? TRUE : FALSE; }
        FLT                 GetStrength( void ) const { return m_nStrength; }
        int                 GetLevels( void ) const { return m_nLevels; }
        FLT                 GetColor( void ) const { return m_nColor; }
        void                Set( FLT nStrength, int nLevels, FLT nColor )
                            { m_nStrength = nStrength; m_nLevels = nLevels; m_nColor = nColor; }

            /// Denoises an image of linear colors (red, green and blue for
            /// each pixel, row by row) in place, guided by its passes (seven
            /// values for each pixel; see Passes.h). nExposure is the
            /// camera's, which scales colors before they are compared.
        void                Apply( std::vector<FLT> &anColors, const std::vector<double> &anPasses,
                                   int nWidth, int nHeight, FLT nExposure ) const;

        void                ToJson( IASLib::CObjectNode &oNode ) const;
            /// Reads its settings from an object; FALSE, with RayJson::Fail,
            /// if one is bad.
        BOOL                FromJson( const IASLib::CJsonNode &oNode );
};

#endif // __DENOISE_H__
