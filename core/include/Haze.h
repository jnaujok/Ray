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
*   the haze lets through. "anisotropy" (-0.95 to 0.95;                  *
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
*   Uneven haze: smoke and clouds. "density" can be a texture (see      *
*   Maps.h), read at each point in scene space, so the haze billows     *
*   and drifts; then the integral has no closed form and is marched,    *
*   "step" scene units at a time (default 0.1), like a textured glass   *
*   volume. "boundsMin" and "boundsMax" keep the haze inside a box (a   *
*   textured density must have one, so a march has an end): a cloud     *
*   bank, a smoke column, a fog pool, outside which the air is clear.    *
*   Any haze may have bounds; a uniform one in a box keeps its closed    *
*   form over the stretch of the ray inside. "shape" "ellipsoid" fills   *
*   only the ellipsoid the box holds, and "fade" thins the density to    *
*   nothing over that many units in from the edge, so a puff of smoke    *
*   or a cloud has soft sides rather than a box's; either is marched.    *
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
#include "Maps.h"
#include "Vector.h"
#include "SharedHaze.h"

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
        CScalarMap  m_oDensity;         // the density, when it's a texture
        FLT         m_nStep;            // how far apart a textured density is read
        BOOL        m_bBounded;
        CVector     m_oMin;
        CVector     m_oMax;
        BOOL        m_bEllipsoid;       // only the ellipsoid in the bounds
        FLT         m_nFade;            // how far in from the edge the density thins
        RayShared::THaze<double> m_oShared;     // the settings as the shared code's, made by Share

            // Fills m_oShared from the settings.
        void        Share( void );

            // How much of the density is left at a point in the bounds: 1,
            // or less near the edge of a faded haze; 0 outside its shape.
        FLT         ShapeAt( const CVector &oPoint ) const;

            // The density's integral over nLength from oOrigin, ignoring the
            // bounds: closed form for an untextured density, else marched,
            // each step read nJitter (0 to 1) of the way through.
        FLT         DepthAlong( const CVector &oOrigin, const CVector &oDirection, FLT nLength, FLT nJitter ) const;

    public:
                    CHaze( void );

            /// Its settings as the shared code's (SharedHaze.h).
        const RayShared::THaze<double> &Shared( void ) const { return m_oShared; }

        const CColor &GetColor( void ) const { return m_oColor; }
        FLT         GetDensity( void ) const { return m_nDensity; }
            /// Whether the density is a texture (so the haze is marched).
        BOOL        IsMarched( void ) const { return ( m_oDensity.IsMapped() || m_bEllipsoid || m_nFade > 0.0 ) ? TRUE : FALSE; }
            /// Whether there is any haze at all.
        BOOL        HasDensity( void ) const { return ( m_oDensity.IsMapped() || m_nDensity > 0.0 ) ? TRUE : FALSE; }
        BOOL        IsBounded( void ) const { return m_bBounded; }
        FLT         GetStep( void ) const { return m_nStep; }
            /// The density, when it is a texture.
        const CScalarMap &GetDensityMap( void ) const { return m_oDensity; }
            /// The stretch nStart to nEnd of the ray from oOrigin along the
            /// unit vector oDirection, up to nLength, that is in the haze's
            /// bounds (all of it, with none); FALSE if none is.
        BOOL        Clip( const CVector &oOrigin, const CVector &oDirection, FLT nLength, FLT &nStart, FLT &nEnd ) const;
        FLT         GetHeightFalloff( void ) const { return m_nHeightFalloff; }
        FLT         GetBaseHeight( void ) const { return m_nBaseHeight; }
        FLT         GetScatter( void ) const { return m_nScatter; }
        FLT         GetAnisotropy( void ) const { return m_nAnisotropy; }
        int         GetSteps( void ) const { return m_nSteps; }
            /// How many bounces from the camera a ray may be and still have
            /// light scattered along it (0: any).
        int         GetScatterDepth( void ) const { return m_nScatterDepth; }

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
            /// nJitter (0 to 1) is where in each step a marched haze is read:
            /// a ray's own sample, so a pixel's rays read between each
            /// other's; it doesn't matter to an untextured haze.
        FLT         OpticalDepth( const CVector &oOrigin, const CVector &oDirection, FLT nLength, FLT nJitter = 0.5 ) const;
            /// How much light gets through that path, 0 to 1.
        FLT         Transmittance( const CVector &oOrigin, const CVector &oDirection, FLT nLength, FLT nJitter = 0.5 ) const;
            /// oColor seen through haze that lets nTransmittance through.
        CColor      Through( const CColor &oColor, FLT nTransmittance ) const;

        void        ToJson( IASLib::CObjectNode &oNode ) const;
        BOOL        FromJson( const IASLib::CJsonNode &oNode );
};

#endif // __HAZE_H__
