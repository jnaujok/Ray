/*************************************************************************
*   CGlowMaterial                                                        *
*                                                                        *
*   A surface that gives off light of its own ("type": "glow"): a lamp   *
*   shade, a lit panel, a glowing letter, a neon tube. The camera sees   *
*   its "color" times its "intensity" (each a constant, or a texture     *
*   read at the point) whatever lights the scene, and any object can     *
*   wear it.                                                             *
*                                                                        *
*   With "samples" (default 0) the object becomes a light: every surface *
*   in the scene is shaded from it directly, with that many shadow rays  *
*   aimed at it (CObjects::AimAt), each finding the glow it meets, so a  *
*   glowing shape of any form lights the scene as itself and casts soft  *
*   shadows. The light it gives is what its surface sends out: radiance  *
*   L over the solid angle it fills gives a matte surface facing it the  *
*   light of a lamp of color L times that angle over pi (a glowing wall  *
*   filling the whole sky above a point lights it as a lamp of color L), *
*   so the light weakens with distance as a real lamp's does. Without    *
*   samples it lights the scene only through bounced light (indirect),   *
*   as an ambient material does.                                         *
*                                                                        *
*   "edge" (0 to 1; default 0) dims the glow where the surface turns     *
*   away from the viewer, to 1 - edge at its outline: glowing gas in a   *
*   glass tube is brightest down the middle, where a ray passes through  *
*   the most of it.                                                      *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/

#ifndef __GLOW_MATERIAL_H__
#define __GLOW_MATERIAL_H__

#include "Material.h"
#include "Globals.h"

class CGlowMaterial : public CMaterial
{
    protected:
        CColorMap           m_oColor;
        CScalarMap          m_nIntensity;
        int                 m_nSamples;
        FLT                 m_nEdge;

    public:
                            DEFINE_MATERIAL( CGlowMaterial );

        virtual CColor      GetColor( CScene &oScene, CRay &oViewIncident, CColor &oLight, CVector &oToLight, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect );
            // No light shades it here: its light comes from GetColor without one.
        virtual BOOL        LitFrom( CRay &oViewIncident, const CVector &oToLight, const CVector &oIntersect,
                                     const CVector &oNormal )
                            { (void)oViewIncident; (void)oToLight; (void)oIntersect; (void)oNormal; return FALSE; }
        virtual CColor      GetColor( CScene &oScene, CRay &oViewIncident, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect );
        virtual void        SetColor( CColor &oColor ) { m_oColor = oColor; }
        virtual BOOL        Glows( void ) { return TRUE; }
        virtual CColor      GlowEstimate( void ) { CColor oColor( m_oColor.Get() ); return oColor * m_nIntensity.Get(); }
        virtual int         LightSamples( void ) { return m_nSamples; }

        void                SetIntensity( FLT nIntensity ) { m_nIntensity = nIntensity; }
        void                SetSamples( int nSamples ) { m_nSamples = nSamples; }
        void                SetEdge( FLT nEdge ) { m_nEdge = nEdge; }
        const CColorMap    &GetColorMap( void ) const { return m_oColor; }
        const CScalarMap   &GetIntensity( void ) const { return m_nIntensity; }
        int                 GetSamples( void ) const { return m_nSamples; }
        FLT                 GetEdge( void ) const { return m_nEdge; }
};

#endif
