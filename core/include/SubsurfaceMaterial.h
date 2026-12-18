/*************************************************************************
*   Subsurface material                                                  *
*                                                                        *
*   Light that goes into a surface, wanders under it and comes out      *
*   elsewhere: skin, wax, marble, milk, jade. Burley's normalized        *
*   diffusion profile (Christensen and Burley, 2015) says how much of    *
*   the light reaching a point comes out at each distance from it:       *
*                                                                        *
*       R(r) = ( e^(-r/d) + e^(-r/3d) ) / ( 8 pi d r )                   *
*                                                                        *
*   which adds up to 1 over the surface, so a lit flat slab is as bright *
*   as a diffuse one of its color; d is the "radius" for each color, so *
*   red can spread further than blue, as it does in skin.                *
*                                                                        *
*   A shaded point sends "samples" probes: each draws a distance from   *
*   the profile (exactly, for one color, and shared among the three by  *
*   balancing their chances), a direction around one of three axes (the *
*   normal, most often, and the two across it, so curved and thin parts *
*   are found too), and a probe ray through the object along that axis.  *
*   The probe meets the object's own surface at points near by; one is  *
*   lit there as a white matte surface (every light, shadows, sky,       *
*   bounced light and caustics, as the object's own shading does, from   *
*   the side light reaches it), and weighed by the profile at its        *
*   distance over the chance of finding it. So light reaching one side  *
*   glows through to a shadowed side or a thin edge.                     *
*                                                                        *
*   The point's own light is all through the probes: no light shades it *
*   directly (LitFrom is FALSE, so no shadow rays are cast from it).     *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __SUBSURFACE_MATERIAL_H__
#define __SUBSURFACE_MATERIAL_H__

#include "Material.h"
#include "Globals.h"

class CMaterialList;

class CSubsurfaceMaterial : public CMaterial
{
    protected:
        CColorMap           m_oColor;       // the color the light comes out (its albedo)
        CColorMap           m_oRadius;      // d, how far each color spreads
        int                 m_nSamples;     // probes a shaded point sends

    public:
                            DEFINE_MATERIAL( CSubsurfaceMaterial );

        virtual CColor      AlbedoAt( CVector &oPoint, CObjects *pObject ) { return ColorAt( m_oColor, oPoint, pObject ); }
        virtual void        SetColor( CColor &oColor ) { m_oColor = oColor; }
        virtual BOOL        Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SMaterial &oMaterial );
        virtual CColor      GetColor( CScene &oScene, CRay &oViewIncident, CColor &oLight, CVector &oToLight, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect );
        virtual BOOL        LitFrom( CRay &oViewIncident, const CVector &oToLight, const CVector &oIntersect,
                                     const CVector &oNormal )
                            { (void)oViewIncident; (void)oToLight; (void)oIntersect; (void)oNormal; return FALSE; }
        virtual CColor      GetColor( CScene &oScene, CRay &oViewIncident, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect );

            /// The profile R(r) for spread d, and its chance per unit
            /// distance when sampled (2 pi r R(r)); and a distance drawn from
            /// it with nU in [0, 1).
        static FLT          Profile( FLT nR, FLT nD );
        static FLT          ProfileChance( FLT nR, FLT nD );
        static FLT          SampleProfile( FLT nU, FLT nD );
};

namespace RaySubsurface
{
        /// Whether oRay is a probe whose point is being lit as a white matte
        /// surface: CObjects shades it with White() for its materials.
    BOOL            Probing( const CRay &oRay );
        /// Any probe on this thread (a subsurface material doesn't probe
        /// again from inside one).
    BOOL            AnyProbe( void );
        /// A list holding one white diffuse material.
    CMaterialList  &White( void );

    class CProbe
    {
        protected:
            const CRay *m_pPrevious;
        public:
                        CProbe( const CRay *pRay );
                       ~CProbe( void );
    };
}

#endif // __SUBSURFACE_MATERIAL_H__
