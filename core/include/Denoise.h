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
*   "method": "optix" (2026-alpha-0.38.5.2) uses NVIDIA's OptiX AI       *
*   denoiser on the GPU (its AOV model, with the albedo and world-space  *
*   normal passes as guides), in a build with RAY_CUDA and a GPU to run  *
*   it on; elsewhere Open Image Denoise if the build has it, else the    *
*   wavelet filter.                                                      *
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

#include <string>
#include <vector>

namespace IASLib
{
    class CJsonNode;
    class CObjectNode;
}

class CDenoise
{
    public:
        enum EMethod { METHOD_WAVELET = 0, METHOD_OIDN = 1, METHOD_OPTIX = 2 };
            /// A GPU denoiser, which the CUDA module registers (RAY_CUDA):
            /// denoises anColor (red, green, blue a pixel, row by row) in
            /// place, guided by the albedo and world-space normals; FALSE,
            /// with strError, if it can't.
        typedef BOOL ( *FGpuDenoise )( std::vector<float> &anColor, const std::vector<float> &anAlbedo,
                                       const std::vector<float> &anNormal, int nWidth, int nHeight, std::string &strError );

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
            // The OptiX denoiser; FALSE if this build or machine hasn't it,
            // or it failed (said once on stderr).
        BOOL                Optix( std::vector<FLT> &anColors, const std::vector<double> &anPasses, int nWidth, int nHeight ) const;
            // The image and its guides as floats, as the networks take them.
        static void         Guides( const std::vector<FLT> &anColors, const std::vector<double> &anPasses, size_t nPixels,
                                    std::vector<float> &anColor, std::vector<float> &anAlbedo, std::vector<float> &anNormal );
            // Mixes a denoised image into the traced one by the strength.
        void                Mix( std::vector<FLT> &anColors, const std::vector<float> &anOut ) const;

    public:
                            CDenoise( void ) : m_nStrength( 0.0 ), m_nLevels( 4 ), m_nColor( 0.25 ), m_nMethod( METHOD_WAVELET ) {}

        int                 GetMethod( void ) const { return m_nMethod; }
        void                SetMethod( int nMethod )
                            { m_nMethod = ( nMethod == METHOD_OIDN || nMethod == METHOD_OPTIX ) ? nMethod : METHOD_WAVELET; }
            /// Whether this build has Open Image Denoise (RAY_OIDN).
        static BOOL         HasOidn( void );
            /// Whether this build has the OptiX denoiser (RAY_CUDA; a GPU
            /// may still be missing when it runs).
        static BOOL         HasOptix( void );
        static void         RegisterOptix( FGpuDenoise fnDenoise );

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
