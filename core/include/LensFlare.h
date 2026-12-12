/*************************************************************************
*   CLensFlare                                                           *
*                                                                        *
*   Lens flare traced from the lights, through the lens's own surfaces:  *
*   a lens's "flare". Every light (and glowing object) in front of the   *
*   camera sends a bundle of rays into the front element; each is       *
*   followed through the real prescription toward the film, reflecting   *
*   where glass meets air (or another glass) by Fresnel's equations at   *
*   the angle it meets it, through the surface's coating as a stack of   *
*   thin films (bare glass, a quarter wave of magnesium fluoride, or a   *
*   three-layer multicoat), at a dozen wavelengths across the visible,   *
*   each with the glass's own index.                                     *
*                                                                        *
*   Ghosts: light reflected off one surface back toward the scene and    *
*   off an earlier one toward the film again. For every pair of          *
*   surfaces that reflect, a grid of rays is traced over the part of the *
*   front element that pair's light gets through (found on a coarse      *
*   grid first), and each cell of the grid is laid on the film as two    *
*   triangles carrying the light that entered it: so a ghost comes out   *
*   smooth, as bright where it folds into a caustic as it should be, and *
*   in the iris's shape where the stop cuts it.                          *
*                                                                        *
*   Veiling glare: light that strays more than that. Photons are        *
*   followed through the lens, splitting at every surface into what      *
*   passes and what reflects (by roulette once a branch is faint), and   *
*   scattering where they meet the barrel between the elements (black    *
*   paint: a diffuse share and, with its gloss, the paint's own Fresnel  *
*   reflection, strong at the grazing angles light meets a barrel), the *
*   blackened rings round each element and the blades of the iris.       *
*   What reaches the film other than directly or as a two-bounce ghost  *
*   is the veil, gathered on a coarser grid (it is smooth) and spread    *
*   over the image.                                                      *
*                                                                        *
*   Each light is shadowed through the scene at points over the front    *
*   element, so a sun half hidden by a branch throws half its flare.     *
*   The light is the light that reaches the camera (as a white matte     *
*   surface facing it would be lit), and the flare is scaled against     *
*   the light the lens brings to a point of the film directly, so it    *
*   sits in the image at its true brightness against what the camera     *
*   traced.                                                              *
*                                                                        *
*   It needs the whole image and the scene, so the master adds it once   *
*   every tile is in, before the filters, bloom and the color model.     *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __LENSFLARE_H__
#define __LENSFLARE_H__

#include "Globals.h"
#include "Color.h"
#include "Vector.h"

#include <string>
#include <vector>

class CScene;
class CLens;

class CLensFlare
{
    public:
            // A light as the lens sees it: the way its light travels, in
            // the lens's frame (toward +z, the film), and the light it
            // brings (as a white matte surface facing it would be lit),
            // and where it is in the scene, to shadow it.
        struct SSource
        {
            FLT                 anTravel[ 3 ];
            CColor              oLight;
            CVector             oToward;        // from the camera toward the light, in the scene (its length: how far)
            int                 nGlowing;       // the glowing object it is a point of, or -1
        };
            // What a flare pass did, for raythrower.
        struct SReport
        {
            int                 nSources = 0;
            int                 nGhosts = 0;        // pairs of surfaces traced
            long long           nRays = 0;          // rays traced through the lens
            double              dSeconds = 0.0;
        };

            /// The flare of every light in oScene through its camera's lens,
            /// added to anColors (linear red, green and blue, row by row).
            /// FALSE (and nothing added) if the camera has no lens with a
            /// flare, or it can't be traced (a panorama).
        static BOOL             Add( CScene &oScene, int nWidth, int nHeight, std::vector<FLT> &anColors,
                                     SReport *pReport = NULL );
            /// The flare of the given sources alone, with no scene (nothing
            /// shadows them): for tests.
        static BOOL             AddSources( const CLens &oLens, const std::vector<SSource> &aoSources, int nWidth,
                                            int nHeight, BOOL bMirror, std::vector<FLT> &anColors,
                                            SReport *pReport = NULL );
            /// What a surface between nFrom and nTo (indices) reflects of light
            /// meeting it at nCosIn (in nFrom) at nNanometers, with a coating
            /// (CLens::ECoating) on it if one side is air: the average of
            /// both polarizations.
        static FLT              Reflectance( int nCoating, FLT nFrom, FLT nTo, FLT nCosIn, FLT nNanometers );
            /// Where light from far away along anTravel (lens frame) lands on
            /// the image, in pixels (x right, y down), through the lens with
            /// no reflection: the middle of its spot. FALSE if none lands.
        static BOOL             DirectSpot( const CLens &oLens, const FLT anTravel[ 3 ], int nWidth, int nHeight,
                                            BOOL bMirror, FLT &nX, FLT &nY );
};

#endif // __LENSFLARE_H__
