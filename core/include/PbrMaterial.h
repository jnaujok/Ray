/*************************************************************************
*   CPbrMaterial                                                         *
*                                                                        *
*   glTF 2.0's metallic-roughness material, as one material: a base      *
*   "color", how "metallic" it is (0 a dielectric such as plastic or     *
*   paint, 1 a metal) and its "roughness" (0 a mirror, 1 matte), as the  *
*   glTF specification's appendix B gives the BRDF.                     *
*                                                                        *
*   A dielectric is a diffuse surface under a clear, Fresnel-weighted    *
*   reflection of index "ior" (default 1.5, so 4% face on); a metal has  *
*   no diffuse part and reflects in its base color, whitening toward     *
*   grazing (Schlick's approximation, as glTF uses). In between, the two *
*   are mixed by metallic. The reflection is traced, blurred about GGX   *
*   microfacet normals of alpha = roughness squared (glTF's mapping), and *
*   each light also gives a GGX highlight with height-correlated Smith   *
*   visibility (alpha at least 0.05, since a point light has no size to  *
*   see in a mirror).                                                    *
*                                                                        *
*   Each setting can be a map, so a glTF model's metallicRoughness image *
*   (blue metallic, green roughness) can drive them: a mesh's            *
*   "modelMaterials" builds these from a glTF file's own materials.      *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __PBR_MATERIAL__
#define __PBR_MATERIAL__

#include "Material.h"
#include "Globals.h"

class CPbrMaterial : public CMaterial
{
    protected:
        CColorMap           m_oColor;
        CScalarMap          m_nMetallic;
        CScalarMap          m_nRoughness;
        CScalarMap          m_nIOR;

    public:
                            DEFINE_MATERIAL( CPbrMaterial );

        virtual CColor      GetColor( CScene &oScene, CRay &oViewIncident, CColor &oLight, CVector &oToLight, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect );
        virtual CColor      GetColor( CScene &oScene, CRay &oViewIncident, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect );
        virtual BOOL        LitFrom( CRay &oViewIncident, const CVector &oToLight, const CVector &oIntersect, const CVector &oNormal );
        virtual BOOL        LitBySky( void ) { return TRUE; }
        virtual BOOL        Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SMaterial &oMaterial );
        virtual CColor      AlbedoAt( CVector &oPoint, CObjects *pObject ) { return ColorAt( m_oColor, oPoint, pObject ); }
        virtual void        SetColor( CColor &oColor ) { m_oColor = oColor; }

            /// Schlick's Fresnel term for a reflectance of nF0 face on.
        static FLT          Schlick( FLT nF0, FLT nCos );
            /// The GGX highlight (times pi, Ray's units, and the cosine to
            /// the light) for these cosines and alpha, without Fresnel.
        static FLT          Highlight( FLT nNDotL, FLT nNDotV, FLT nNDotH, FLT nAlpha );
};

#endif
