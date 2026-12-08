/*************************************************************************
*   RayPolarizer                                                         *
*                                                                        *
*   What a polarizing filter on the camera (a "polarizer" in its         *
*   "filters", see Filters.h) does to the light of each camera ray.      *
*                                                                        *
*   Ray traces light as unpolarized, so a polarizer is worked out where  *
*   the light it sees is polarized, for the camera's own rays (the ones  *
*   straight from the lens, before any bounce):                          *
*                                                                        *
*   - Light a dielectric (glass, water, lacquer, paint, leaves) reflects *
*     is polarized across the plane of incidence: the Fresnel equations  *
*     reflect a share Rs of light vibrating across it (s) and Rp of      *
*     light vibrating in it (p), and at Brewster's angle (tan = n, about *
*     53 degrees from the normal for water) Rp is 0. The reflection the  *
*     camera ray sees is polarized to the degree P = (Rs - Rp) /         *
*     (Rs + Rp), along s.                                                *
*   - The clear sky's light, scattered by the air (Rayleigh), is         *
*     polarized across the plane through the sun and the direction       *
*     looked in, most strongly 90 degrees from the sun: to the degree    *
*     Pmax sin^2 g / ( 1 + cos^2 g ), g the angle from the sun.          *
*                                                                        *
*   A polarizer whose transmission axis lies along a passes light        *
*   polarized to the degree P along e (both across the ray) in the share *
*   ( 1 + k P cos 2t ) of what it passes of unpolarized light, t the     *
*   angle between a and e and k the filter's efficiency: turned across   *
*   e it darkens the blue sky and takes away the glare on water and      *
*   glass; turned along it, it brightens them.                           *
*                                                                        *
*   Light reflected again, or seen through glass, is taken as            *
*   unpolarized, and metals (which reflect s and p nearly alike) and     *
*   the haze's own glow are not polarized.                               *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __POLARIZER_H__
#define __POLARIZER_H__

#include "Globals.h"
#include "Vector.h"

namespace RayPolarizer
{
        // The depth a camera's own ray has when it reaches a surface or the
        // sky (CScene::TraceRay counts it up from 0).
    const int   CAMERA_DEPTH = 1;

    struct SState
    {
        CVector     oAxis;              // the transmission axis, in the scene
        FLT         nEfficiency = 1.0;  // k: 1 for a perfect polarizer
    };

        /// The polarizer this thread's camera ray is seen through, or NULL.
    const SState   *Armed( void );
        /// Arms pState for this thread's camera rays, or disarms with NULL.
    void            Arm( const SState *pState );

        /// The share ( 1 + k P cos 2t ) of light polarized to the degree
        /// nDegree along oAcross (any length but 0, across oDirection) that
        /// the polarizer passes, looking along oDirection (unit length), over
        /// what it passes of unpolarized light.
    FLT             Factor( const SState &oState, const CVector &oDirection, const CVector &oAcross, FLT nDegree );
        /// The Fresnel reflectances for light vibrating across (s) and in (p)
        /// the plane of incidence, at an interface into an index nIOR times
        /// the one the light comes from, nCos the cosine of the angle from
        /// the normal. Total internal reflection gives 1 and 1.
    void            Reflectances( FLT nCos, FLT nIOR, FLT &nRs, FLT &nRp );
        /// The index (over air) whose reflectance face on is nF0.
    FLT             IndexFor( FLT nF0 );
        /// The factor for light a dielectric of index nIOR reflects toward
        /// the eye: oView (unit length) the way the camera ray goes, oNormal
        /// (unit length) the surface's normal (either side), nCos the cosine
        /// of the angle of incidence (on a microfacet, its own).
    FLT             Reflection( const SState &oState, const CVector &oView, const CVector &oNormal, FLT nCos, FLT nIOR );
        /// The degree to which the clear sky's light, looking along
        /// oDirection (unit length), is polarized, the sun along oSun (unit
        /// length), at most nMost.
    FLT             SkyDegree( const CVector &oDirection, const CVector &oSun, FLT nMost );
}

#endif // __POLARIZER_H__
