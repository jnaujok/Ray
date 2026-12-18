/*************************************************************************
*   CPrintedMaterial                                                     *
*                                                                        *
*   A 3D-printed plastic part (FDM): a matte plastic of "color" with a   *
*   soft highlight, laid down in layers "layerHeight" thick (default     *
*   0.2) stacked along "axis" (default [0, 1, 0], up). Each layer is a   *
*   rounded bead (CLayersTexture's parabola): the seams between layers   *
*   darken to "seam" times the color, and the bead's rounded edge tilts  *
*   the normal the materials shade with, its depth "bead" of the layer   *
*   height (default 0.3; 0 for flat layers), so the lines catch the      *
*   light as a real print's do. It works on any object, without a bump  *
*   map or a texture of its own.                                         *
*                                                                        *
*   "space" says where the axis and layer height are measured: "scene"  *
*   (default), the scene's own directions and units, so the layers stack *
*   up the scene's y whichever way a model file stood; or "model", the  *
*   object's texture space (a model file's own coordinates, millimeters  *
*   for a printable model), so the layers turn and grow with the object  *
*   and every copy of it (most model files stand on z: give "axis":      *
*   [0, 0, 1] there).                                                    *
*                                                                        *
*   The finish: "gloss" (default 0.3) is the highlight's share and      *
*   "power" (default 0.25) its spread, as a specular material takes      *
*   them; "ambient" (default 0.1) the share of the color it shows        *
*   unlit.                                                               *
*                                                                        *
*   Within, it is an ambient, a diffuse whose color is a "layers"        *
*   texture and a specular material, each shaded with the tilted normal. *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __PRINTED_MATERIAL__
#define __PRINTED_MATERIAL__

#include "Material.h"
#include "MaterialList.h"
#include "Globals.h"

class CPrintedMaterial : public CMaterial
{
    protected:
        CColor              m_oColor;
        FLT                 m_nLayerHeight;
        CVector             m_oAxis;        // unit length
        BOOL                m_bModelSpace;
        FLT                 m_nSeam;
        FLT                 m_nBead;
        FLT                 m_nGloss;
        FLT                 m_nPower;
        FLT                 m_nAmbient;
        CMaterialList       m_oParts;       // ambient, diffuse, specular

            /// Builds m_oParts from the settings.
        BOOL                Build( void );
    public:
            /// The normal oNormal tilted by the bead under the point of
            /// pIntersect's surface (unchanged without a surface or a bead).
        CVector             Tilted( const CVector &oIntersect, const CVector &oNormal, CObjects *pIntersect ) const;
                            DEFINE_MATERIAL( CPrintedMaterial );
        virtual            ~CPrintedMaterial( void );

            /// The bead's slope at a fraction of the way through a layer (0 to
            /// 1), per layer: the derivative of CLayersTexture::Bead.
        static FLT          BeadSlope( FLT nFraction );

        virtual CColor      GetColor( CScene &oScene, CRay &oViewIncident, CColor &oLight, CVector &oToLight, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect );
        virtual CColor      GetColor( CScene &oScene, CRay &oViewIncident, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect );
        virtual BOOL        LitBySky( void ) { return TRUE; }
        virtual BOOL        Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SMaterial &oMaterial );
        virtual BOOL        Glows( void );
        virtual BOOL        StandsInForBounces( void );
        virtual CColor      AlbedoAt( CVector &oPoint, CObjects *pObject );
        virtual void        SetColor( CColor &oColor );
};

#endif
