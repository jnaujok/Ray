/*************************************************************************
*   CCavityTexture                                                       *
*                                                                        *
*   A surface whose hollows are another color: "texture" everywhere,     *
*   blending to "color" in the grooves and crevices of a mesh, as dried  *
*   slip or dust settles in the hollows of a clay figure. How hollow the *
*   mesh is comes from its own shape (CObjects::SurfaceCavity: about 1 in *
*   a groove whose radius is a hundredth of the model's size); the blend *
*   starts at "low" (default 0.2) and is whole at "high" (default 1),    *
*   times "amount" (default 1). Surfaces other than meshes show          *
*   "texture" alone.                                                     *
*                                                                        *
*   "mode": "facing" finds the hollows as wear would: a point is worn    *
*   (shows "texture") where its surface faces the way the object's broad *
*   shape does there, and keeps "color" where its normal turns more than *
*   "angle" degrees (default 20) from the broad shape's normal (the      *
*   normals smoothed over about two hundredths of the model's size),     *
*   blending over "softness" degrees (default 10) about it.              *
*                                                                        *
*   "mode": "height" compares each point with the surface's local       *
*   average (its vertices smoothed over about two hundredths of the     *
*   model's size): "low" and "high" are how far below that average, in  *
*   hundredths of the model's size, the blend to "color" starts and is  *
*   whole, so the deepest points are "color"; with "worn", points above *
*   the average darken, wholly at "wornTo" (default "high") above it.   *
*                                                                        *
*   The facing and height modes' broad shape is averaged over           *
*   "distance" hundredths of the model's size (default 2), and a corner *
*   sharper than "corner" degrees (default 180: none) stops the average *
*   rather than letting it go around.                                    *
*                                                                        *
*   "noise" (any texture) and "jitter" ragged the edge: the threshold    *
*   (low and high, or angle) moves by jitter times (2 v - 1), v the      *
*   noise's value there (its red, green and blue averaged), so the color *
*   fades in unevenly rather than along a clean line.                    *
*                                                                        *
*   "worn" (a color, multiplied in) darkens or tints the most exposed    *
*   surface, as the oil of hands darkens a handled figure: wholly where  *
*   the value (bend or hollowness) is 0, fading out by "wornTo" (default *
*   the threshold's low edge).                                           *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __CAVITYTEXTURE_H__
#define __CAVITYTEXTURE_H__

#include "Texture.h"

#include <memory>

class CCavityTexture : public CTexture
{
    public:
            // The facing and height modes' defaults, which a mesh reading its
            // materials (CMesh::FromJson) must match.
        static constexpr FLT    DEFAULT_DISTANCE = 2.0;
        static constexpr FLT    DEFAULT_CORNER = 180.0;

    protected:
        std::shared_ptr<const CTexture> m_pTexture;    // the surface's own texture, or NULL for "surface"
        CColor                  m_oSurface;             // the surface's color without a texture
        CColor                  m_oColor;               // the hollows' color
        FLT                     m_nLow;
        FLT                     m_nHigh;
        FLT                     m_nAmount;
        enum { MODE_CAVITY = 0, MODE_FACING = 1, MODE_HEIGHT = 2 };   // as SurfaceCavity's kinds
        int                     m_nMode;
        FLT                     m_nDistance;            // the broad shape's reach, hundredths of the model's size
        FLT                     m_nCorner;              // degrees: a sharper corner stops the average
        FLT                     m_nAngle;               // degrees
        FLT                     m_nSoftness;            // degrees
        std::shared_ptr<const CTexture> m_pNoise;       // moves the threshold, or NULL
        FLT                     m_nJitter;
        BOOL                    m_bWorn;
        CColor                  m_oWorn;
        FLT                     m_nWornTo;              // < 0: the threshold's low edge

    public:
                                CCavityTexture( void );

        virtual CTexture       *Clone( void ) const { return new CCavityTexture( *this ); }
        virtual const char     *GetName( void ) const { return "cavity"; }

        virtual CColor          ColorAt( const STexturePoint &oAt ) const;
        virtual void            ToJson( IASLib::CObjectNode &oNode ) const;
        virtual BOOL            Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::STexture &oTexture ) const;
        virtual BOOL            FromJson( const IASLib::CJsonNode &oNode );
};

#endif // __CAVITYTEXTURE_H__
