/*************************************************************************
*   CTexture                                                             *
*                                                                        *
*   A pattern laid over a surface: given where a ray hit, the color      *
*   there. A material with a texture uses it in place of its own color.  *
*                                                                        *
*   A texture is told the hit point in the scene and, where the object   *
*   has them, its surface coordinates (u, v): longitude and latitude on  *
*   a sphere, distances along two axes across a plane, and corner or     *
*   vertex coordinates on triangles and meshes. Solid textures use the   *
*   point itself, so they need no surface coordinates.                   *
*                                                                        *
*   To add a texture, derive from this class and add it to the table in  *
*   Texture.cpp so it can be named in a scene.                           *
*                                                                        *
*   Read and Write handle a texture's JSON wherever one goes: a "type"   *
*   and its settings, or a "preset" from the library (see Presets.h)     *
*   with fields laid over it, which is saved again the same way.         *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __TEXTURE_H__
#define __TEXTURE_H__

#include "Globals.h"
#include "Color.h"
#include "Vector.h"

#include <memory>
#include <string>

namespace IASLib
{
    class CJsonNode;
    class CObjectNode;
}

    // Where on a surface a texture is looked up.
struct SSceneSnapshot;
namespace RaySnapshot { struct STexture; }

struct STexturePoint
{
    CVector             oPoint;         // the hit point, in the object's texture space (usually the scene's)
    FLT                 nU;             // surface coordinates, if bHasUV
    FLT                 nV;
    BOOL                bHasUV;
    CColor              oColor;         // the surface's own color (a colored model's face), if bHasColor
    BOOL                bHasColor;
        // Read as a height, to shape a surface (CDisplacement): an image gives
        // its 16 bits, if it has them, and is read more smoothly.
    BOOL                bHeight = FALSE;
        // The surface that was hit and where (in the scene), for a texture
        // that asks it for more (faceColors' "sample": "uv"); NULL if none.
    class CObjects     *pSurface = NULL;
    CVector             oHit;
        // The patch of surface the ray's footprint covers, when the scene
        // filters textures ("textureFiltering"): how far it reaches across
        // in surface coordinates (nDU, nDV, if bHasUV) and in texture space
        // (nWidth). 0 when there is no footprint: look up the point alone.
        // Worked out only when a texture asks (Widths), since most don't
        // filter.
    mutable FLT         nDU = 0.0;
    mutable FLT         nDV = 0.0;
    mutable FLT         nWidth = 0.0;
    mutable const struct SFootprint *pFootprint = NULL;     // set by TextureAt when there is one

        /// Fills in nDU, nDV and nWidth, the first time it is asked.
    void                Widths( void ) const { if ( pFootprint ) MeasureWidths(); }

private:
    void                MeasureWidths( void ) const;
public:
};

class CTexture
{
    protected:
            // The texture's JSON as the scene gave it, if it named a preset:
            // written back in its place while the texture still matches it.
        std::shared_ptr<const IASLib::CJsonNode> m_pPreset;

    public:
        struct SType
        {
            const char         *strName;
            const char         *strDescription;
            CTexture         *(*pfnCreate)( void );
        };

        virtual            ~CTexture( void ) {}

        virtual CTexture       *Clone( void ) const = 0;
        virtual const char     *GetName( void ) const = 0;

            /// The color at a point on the surface.
        virtual CColor          ColorAt( const STexturePoint &oAt ) const = 0;
            /// The texture as a snapshot's record (SceneSnapshot.h, its
            /// shuffle and ramp added to oSnapshot), for a render backend.
            /// FALSE (the default) for one it can't carry yet.
        virtual BOOL            Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::STexture &oTexture ) const
                                { (void)oSnapshot; (void)oTexture; return FALSE; }

            /// The texture's settings as JSON (oNode already holds "type").
        virtual void            ToJson( IASLib::CObjectNode &oNode ) const = 0;
        virtual BOOL            FromJson( const IASLib::CJsonNode &oNode ) = 0;

        static CTexture        *Create( const char *strName );
        static const SType     *GetTypes( int &nCount );

            /// A texture from its JSON object (a "type" and its settings, or
            /// a "preset" and fields laid over it). NULL, with RayJson::Fail,
            /// if it can't be read.
        static CTexture        *Read( const IASLib::CJsonNode &oNode );
            /// Writes the texture into oParent[ strKey ]: the preset and its
            /// changes if it came from one and still matches, else its type
            /// and settings.
        void                    Write( IASLib::CObjectNode &oParent, const char *strKey ) const;
            /// The preset it came from, or "".
        std::string             GetPreset( void ) const;
};

#endif // __TEXTURE_H__
