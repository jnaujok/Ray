/*************************************************************************
*   CLayersTexture                                                       *
*                                                                        *
*   The layer lines of a 3D-printed part: a solid texture of rounded     *
*   ridges, one each "layerHeight" (default 0.2, the height most printers *
*   lay down; "scale" is the same setting) along "axis" (default         *
*   [0, 1, 0], up). Each layer is a rounded bead: the pattern is 0 at    *
*   the seams between layers and rises along a parabola to 1 in the      *
*   middle of each, so as a color it darkens the seams, and as a bump    *
*   map's heights it gives each layer its rounded edge.                  *
*                                                                        *
*   "space" says where the axis and the height are measured: "scene"     *
*   (default) in the scene's own units and directions, so the layers     *
*   stack up the scene's y however the model file stood; "model" in the  *
*   object's texture space, which for a mesh loaded from a file is the   *
*   file's own coordinates (millimeters, for a printable model), so the  *
*   layers turn and grow with the model and with each of its copies      *
*   (most model files stand on z: give "axis": [0, 0, 1] there).         *
*                                                                        *
*   "turbulence" (default 0) wobbles the layers slowly, as an uneven     *
*   printer would; its noise is about twenty layers across.              *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __LAYERSTEXTURE_H__
#define __LAYERSTEXTURE_H__

#include "SolidTexture.h"

class CLayersTexture : public CSolidTexture
{
    protected:
        CVector                 m_oAxis;
        BOOL                    m_bModelSpace;  // the axis and height in texture space, not the scene's

        virtual FLT             Pattern( FLT nX, FLT nY, FLT nZ ) const;
        virtual void            ExtraToJson( IASLib::CObjectNode &oNode ) const;
        virtual BOOL            ExtraFromJson( const IASLib::CJsonNode &oNode );
        virtual const char *const *ExtraFields( void ) const;
        virtual int             SnapshotKind( void ) const { return 10; }
        virtual void            SnapshotExtra( RaySnapshot::STexture &oTexture ) const;

    public:
                                CLayersTexture( void );

        virtual CTexture       *Clone( void ) const { return new CLayersTexture( *this ); }
        virtual const char     *GetName( void ) const { return "layers"; }
        virtual CColor          ColorAt( const STexturePoint &oAt ) const;

            /// The rounded bead's height at a fraction of the way through a
            /// layer (0 to 1): 0 at both seams, 1 in the middle.
        static FLT              Bead( FLT nFraction );
};

#endif // __LAYERSTEXTURE_H__
