#ifndef __MATERIAL_H__
#define __MATERIAL_H__


#include "Color.h"
#include "Rays.h"
#include "Texture.h"
#include "Maps.h"

#include <memory>

class CScene;
class CLight;
class CObjects;
struct SSceneSnapshot;
namespace RaySnapshot { struct SMaterial; struct SColorSetting; }

namespace IASLib
{
    class CJsonNode;
    class CObjectNode;
}

    // How a photon (Photons.h) leaves a mirror, metal or glass surface.
struct SPhotonScatter
{
    BOOL                bRefract = FALSE;   // through the surface (glass), else off it (a mirror)
    CColor              oTint = CColor( 1, 1, 1 );  // the share of each color that goes on
    FLT                 nIndex = 1.0;       // glass's index of refraction
    FLT                 nRoughness = 0.0;   // GGX roughness of the surface
    BOOL                bMetal = FALSE;     // a conductor: oTint times its Fresnel reflectance
    FLT                 anN[ 3 ] = { 0, 0, 0 };
    FLT                 anK[ 3 ] = { 0, 0, 0 };
    CColor              oAbsorb = CColor( 1, 1, 1 );  // glass's attenuationColor
    FLT                 nAbsorbDistance = 0.0;        // and attenuationDistance (0: none)
    FLT                 nAbbe = 0.0;        // glass's Abbe number (0: no dispersion)
};

class CMaterial
{
    protected:
            // A texture to use in place of the material's own color, or NULL.
        std::unique_ptr<CTexture>   m_pTexture;

            // The color at a point: the texture's there, if there is one,
            // else oColor. pObject gives the point's surface coordinates.
        CColor              ColorAt( const CColor &oColor, CVector &oPoint, CObjects *pObject );
            // The same for a color that may itself be a texture (a map): the
            // material's "texture" if it has one, else the map at the point.
        CColor              ColorAt( const CColorMap &oColor, CVector &oPoint, CObjects *pObject );

   public:
        virtual            ~CMaterial( void ) {}

            // The texture, as JSON: TextureToJson adds a "texture" field to
            // oNode if there is a texture; TextureFromJson reads oNode's
            // "texture" field, if it has one.
        void                TextureToJson( IASLib::CObjectNode &oNode ) const;
        BOOL                TextureFromJson( const IASLib::CJsonNode &oNode );

        virtual CColor      GetColor( CScene &oScene, CRay &oViewIncident, CColor &oLight, CVector &oToLight, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect ) = 0;
        virtual CColor      GetColor( CScene &oScene, CRay &oViewIncident, CVector &oIntersect, CVector &oNormal, CObjects *pIntersect ) = 0;
        virtual LPCSTR      ClassType( void ) { return "CMaterial"; };
            // How a photon carrying caustic light leaves the surface at
            // oPoint, for a mirror, a metal or glass: FALSE for every other
            // material (a photon reaching it stays, if it is lit by light).
        virtual BOOL        PhotonScatter( CVector &oPoint, CObjects *pObject, SPhotonScatter &oScatter )
                            { (void)oPoint; (void)pObject; (void)oScatter; return FALSE; }
            // Whether PhotonScatter ever answers: a material photons are sent toward.
        virtual BOOL        ScattersPhotons( void ) { return FALSE; }
            // The material as a snapshot's record (SceneSnapshot.h), for a
            // render backend. FALSE (the default) for one it can't carry yet:
            // its kind, a texture, or a setting a texture drives.
        virtual BOOL        Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SMaterial &oMaterial )
                            { (void)oSnapshot; (void)oMaterial; return FALSE; }
            // Its color's texture (its "texture", else a textured color map)
            // into oMaterial (SceneSnapshot.h). FALSE if it can't be carried.
        BOOL                SnapshotColor( SSceneSnapshot &oSnapshot, const CColorMap &oColor, RaySnapshot::SMaterial &oMaterial );
            // Another color setting into oSetting, as ColorAt reads it.
        BOOL                SnapshotColorSetting( SSceneSnapshot &oSnapshot, const CColorMap &oColor, RaySnapshot::SColorSetting &oSetting );
            // Whether a light along oToLight could add anything through the
            // GetColor that takes a light, with the same arguments: FALSE only
            // when that GetColor would give black for any light (a light
            // behind the side the viewer sees, or a material no light shades),
            // so the shadow ray toward it can be skipped and the image stays
            // the same. Work it out exactly as GetColor does. The default,
            // TRUE, is always safe.
        virtual BOOL        LitFrom( CRay &oViewIncident, const CVector &oToLight, const CVector &oIntersect,
                                     const CVector &oNormal )
                            { (void)oViewIncident; (void)oToLight; (void)oIntersect; (void)oNormal; return TRUE; }
            // Whether the environment's light (CEnvironment, with samples)
            // shades it: diffuse materials. Light from the sky's other
            // directions reaches shiny ones as their reflections.
        virtual BOOL        LitBySky( void ) { return FALSE; }
            // Whether glowing objects that light the scene (a glow's
            // "samples") shade it directly. FALSE for a material that finds
            // their light along rays of its own (hair), which would
            // otherwise count it twice.
        virtual BOOL        LitByGlows( void ) { return TRUE; }
            // Whether light goes through a thin strand wearing it (hair):
            // a ray starting on such a strand then leaves it by its far
            // side without meeting it (Curves.h).
        virtual BOOL        LetsLightThrough( void ) { return FALSE; }
            // Whether the color it gives without any light (GetColor without
            // a light: ambient) is light the surface sends out to others, so
            // it counts in the light bounced between surfaces (indirect).
            // Reflections and refraction don't: light gathered from a surface
            // is what it scatters diffusely.
        virtual BOOL        Glows( void ) { return FALSE; }
            // Whether its light without a light is a stand-in for the light
            // bounced between surfaces (ambient), which the path integrator
            // (CSettings::IsPathTracing) finds for itself and so leaves out.
        virtual BOOL        StandsInForBounces( void ) { return FALSE; }
            // How many shadow rays a surface wearing it is lit with when it
            // glows as a light (a glow material's "samples"): 0 if it
            // doesn't light the scene directly.
        virtual int         LightSamples( void ) { return 0; }
            // A rough guess at the light it sends out (its glow's constant color
            // times its intensity), for choosing which lights to sample: black
            // if it doesn't glow.
        virtual CColor      GlowEstimate( void ) { return CColor( 0, 0, 0 ); }
            // The share of light the material sends back at a point, as an
            // albedo pass (Passes.h) gives it: its color for a diffuse
            // surface, a mirror, glass or a metal; 0 for what only glows or
            // adds a highlight.
        virtual CColor      AlbedoAt( CVector &oPoint, CObjects *pObject ) { (void)oPoint; (void)pObject; return CColor( 0, 0, 0 ); }
            // The material as JSON for a scene file: its fields go into oNode,
            // which already holds its "type". FromJson reads them back and
            // returns FALSE, with RayJson::Fail, if one is missing or bad.
        virtual void        ToJson( IASLib::CObjectNode &oNode ) = 0;
        virtual BOOL        FromJson( const IASLib::CJsonNode &oNode ) = 0;
        virtual void        SetColor( CColor &oColor ) = 0;
};


#define DEFINE_MATERIAL(x)      static CMaterial *CFUNC AddMe( void ) \
                                { \
                                    return new x; \
                                } \
                                x( void ); \
                                virtual void ToJson( IASLib::CObjectNode &oNode ); \
                                virtual BOOL FromJson( const IASLib::CJsonNode &oNode ); \
                                virtual LPCSTR ClassType( void ) { return #x; }

#define IMPLEMENT_MATERIAL(x,y,json) static CDynMaterial  oDynMaterial( x::AddMe, #x, #y, json );

typedef CMaterial *(CFUNC *LPADDFUNC)( void );

class CDynMaterial
{
    protected:
        static CDynMaterial    *m_pFirst;
        IASLib::CString                 m_strObjectID;
        CDynMaterial           *m_pNext;
        LPCSTR                  m_strAddName;
        LPADDFUNC               m_lpAddFunc;
        LPCSTR                  m_strJsonType;      // Its "type" in JSON scene files.
    public:
                            CDynMaterial( LPADDFUNC lpAddFunc, LPCSTR nKey, LPCSTR strName, LPCSTR strJsonType );
        virtual            ~CDynMaterial( void );
        int                 Compare( CDynMaterial *oCompare );
        BOOL                Match( LPCSTR lpszCompare );
        CDynMaterial       *GetFirst( void );
        CDynMaterial       *GetNext( void );
        LPCSTR              GetAddName( void ) { return m_strAddName; }
        LPADDFUNC           GetAddFunc( void ) { return m_lpAddFunc; }
        LPCSTR              GetJsonType( void ) { return m_strJsonType; }
};

class CDynMaterialList
{
    protected:
        CDynMaterial       *m_pFirst;
    public:
                            CDynMaterialList( void );
        virtual            ~CDynMaterialList( void );
            // A new, default material of a JSON scene file's "type", or NULL.
        CMaterial          *Create( LPCSTR strJsonType );
            // The JSON "type" of a material class (its ClassType()), or NULL.
        LPCSTR              JsonTypeOf( LPCSTR strClassType );
};

extern CDynMaterialList         *g_pMaterialList;   

#endif // __MATERIAL_H__
