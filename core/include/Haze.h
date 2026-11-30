/*************************************************************************
*   CHaze                                                                *
*                                                                        *
*   An atmosphere the scene sits in: haze, fog or ground mist. A ray     *
*   that travels through it is blended toward the haze's "color" by how  *
*   much of its light gets through, the transmittance                    *
*                                                                        *
*       T = exp( - integral of the density along the ray )               *
*                                                                        *
*   so what is far away fades into the haze, and a ray that leaves the   *
*   scene (the sky) is hazed over RAY_FAR_AWAY. Light on its way from a  *
*   light to a surface is dimmed by the same T along its path.           *
*                                                                        *
*   "density" is how thick it is (per scene unit) at "baseHeight". With  *
*   "heightFalloff" 0 (the default) it is the same everywhere; with a    *
*   falloff it thins with height, by e for every 1 / heightFalloff units *
*   above baseHeight (and thickens below it), like mist lying on the     *
*   ground. Up is +y. The integral has a closed form either way, so T    *
*   is exact and costs nothing to trace.                                 *
*                                                                        *
*   With "scatter" (0 to 1; default 0, off) the haze also scatters the   *
*   scene's own lights toward the eye: that share of its density sends   *
*   on the light falling on it, so a lamp in fog wears a halo, a spot    *
*   light draws its beam through the air and a glowing object glows      *
*   into the mist round it, with shadows in the beams where something    *
*   blocks the light. Along each ray the light of each lamp (and each    *
*   glowing object that lights the scene) is sampled at "steps" places   *
*   (default 8), crowded toward the lamp (equiangular sampling: Kulla    *
*   and Fajardo, 2012), each with a shadow ray; sunlight, and a lamp     *
*   whose light doesn't fade with distance, is sampled by how much of it *
*   the haze lets through. With "lights": "one" (the default) each step *
*   is lit by one of them, picked half by how bright it looks from the   *
*   ray and half evenly, its light divided by the chance of picking it,  *
*   so a step costs one shadow ray however many lights there are;        *
*   "lights": "all" lights every step by every one. "anisotropy"         * (-0.95 to 0.95;                  *
*   default 0, the same every way) is the Henyey-Greenstein g: above 0   *
*   the haze sends the light on forward, as fog does, so a lamp's halo   *
*   is brightest looking toward it. "depth" (default 0: every ray)       *
*   scatters light only along rays that many bounces from the camera at  *
*   most (1: camera rays alone), which saves a scene full of mirrors and *
*   glass most of the cost. A lamp of color c lighting the haze          *
*   adds the light a matte white surface lit by it would send, times     *
*   the haze's density and pi times the phase function, all along the   *
*   ray, dimmed by the haze between.                                     *
*                                                                        *
*   Sunlight (a directional light) comes from outside the scene: in      *
*   haze that is the same everywhere its path would never end, so it is  *
*   not dimmed then; with a falloff it is dimmed over its whole path up  *
*   and out of the haze.                                                 *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __HAZE_H__
#define __HAZE_H__

#include "Globals.h"
#include "Color.h"
#include "Vector.h"

namespace IASLib
{
    class CJsonNode;
    class CObjectNode;
}

class CHaze
{
    protected:
        CColor      m_oColor;
        FLT         m_nDensity;
        FLT         m_nHeightFalloff;
        FLT         m_nBaseHeight;
        FLT         m_nScatter;
        FLT         m_nAnisotropy;
        int         m_nSteps;
        int         m_nScatterDepth;
        BOOL        m_bEveryLight;

    public:
                    CHaze( void );

        const CColor &GetColor( void ) const { return m_oColor; }
        FLT         GetDensity( void ) const { return m_nDensity; }
        FLT         GetHeightFalloff( void ) const { return m_nHeightFalloff; }
        FLT         GetBaseHeight( void ) const { return m_nBaseHeight; }
        FLT         GetScatter( void ) const { return m_nScatter; }
        FLT         GetAnisotropy( void ) const { return m_nAnisotropy; }
        int         GetSteps( void ) const { return m_nSteps; }
            /// How many bounces from the camera a ray may be and still have
            /// light scattered along it (0: any).
        int         GetScatterDepth( void ) const { return m_nScatterDepth; }
            /// TRUE when every step is lit by every light ("lights": "all"),
            /// FALSE when by one picked at random ("one", the default).
        BOOL        GetEveryLight( void ) const { return m_bEveryLight; }
        void        SetEveryLight( BOOL bEvery ) { m_bEveryLight = bEvery; }

            /// The density at a point.
        FLT         DensityAt( const CVector &oPoint ) const;
            /// How far from oOrigin along the unit vector oDirection the
            /// optical depth reaches nDepth (OpticalDepth's inverse); a very
            /// long way (RAY_FAR_AWAY or more) if it never does.
        FLT         DistanceForDepth( const CVector &oOrigin, const CVector &oDirection, FLT nDepth ) const;
            /// The share of the light scattered at an angle of cosine nCos
            /// from its path (Henyey-Greenstein, by the anisotropy), per unit
            /// of solid angle: 1 / ( 4 pi ) every way when the anisotropy is 0.
        FLT         Phase( FLT nCos ) const;

            /// The integral of the density from oOrigin along the unit
            /// vector oDirection for nLength scene units.
        FLT         OpticalDepth( const CVector &oOrigin, const CVector &oDirection, FLT nLength ) const;
            /// How much light gets through that path, 0 to 1.
        FLT         Transmittance( const CVector &oOrigin, const CVector &oDirection, FLT nLength ) const;
            /// oColor seen through haze that lets nTransmittance through.
        CColor      Through( const CColor &oColor, FLT nTransmittance ) const;

        void        ToJson( IASLib::CObjectNode &oNode ) const;
        BOOL        FromJson( const IASLib::CJsonNode &oNode );
};

#endif // __HAZE_H__
