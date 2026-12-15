/*************************************************************************
*   CObjects header                                                      *
*                                                                        *
* This defines the CObject class, CDynObject class, and CDynList object  *
* for use as the basis for all 3-d objects. The CDynObject and CDynList  *
* and their associated macros make it simple and easy to add new objects *
* to the list of those available without lots of extra work.             *
*                                                                        *
* Copyright (c) 1996, Jeffrey R. Naujok                                  *
*************************************************************************/

#ifndef __OBJECTS_H__
#define __OBJECTS_H__

#include "Globals.h"
#include "Vector.h"
#include "Color.h"
#include "Rays.h"
#include "Globals.h"
#include "MaterialList.h"

#include <functional>
#include <memory>
#include <string>


class CBumpMap;
class CLight;
class CEnvironment;
class CScene;

namespace IASLib
{
    class CJsonNode;
    class CObjectNode;
}

struct STexturePoint;
struct SSceneSnapshot;
namespace RaySnapshot { struct SShape; struct SMaterial; struct SLight; }
struct SPlacement;

    // An affine map, a 3x3 matrix and an offset (row by row, each row's
    // offset last), from scene points to the space an object's textures are
    // looked up in: a mesh loaded from a file maps them back into the file's
    // own coordinates, so its textures move, turn and grow with it.
struct STextureFrame
{
    FLT                 anMatrix[ 12 ];

    CVector             Apply( const CVector &oPoint ) const
    {
        CVector oIn( oPoint );

        return CVector( ( anMatrix[ 0 ] * oIn.GetX() ) + ( anMatrix[ 1 ] * oIn.GetY() ) + ( anMatrix[ 2 ] * oIn.GetZ() ) + anMatrix[ 3 ],
                        ( anMatrix[ 4 ] * oIn.GetX() ) + ( anMatrix[ 5 ] * oIn.GetY() ) + ( anMatrix[ 6 ] * oIn.GetZ() ) + anMatrix[ 7 ],
                        ( anMatrix[ 8 ] * oIn.GetX() ) + ( anMatrix[ 9 ] * oIn.GetY() ) + ( anMatrix[ 10 ] * oIn.GetZ() ) + anMatrix[ 11 ] );
    }
};

    // The footprint of the ray being shaded (see CRay's cone), for texture
    // filtering: set by BaseShade, for the object it shades, while it shades
    // it, when the scene filters textures; TextureAt reads it.
struct SFootprint
{
    const class CObjects   *pObject;
    CVector                 oHit;
    CVector                 oDirection;     // the ray's, unit length
    CVector                 oNormal;        // the surface's, unit length
    FLT                     nWidth;         // how wide the footprint is there
};

class CObjects
{
    protected:
        CMaterialList       m_oMaterials;
        BOOL                m_bOwnsMaterials;   // FALSE for a mesh's faces, which share the mesh's
        std::shared_ptr<const CBumpMap> m_pBump;    // tilts the shading normal, if set (a mesh's faces share the mesh's)
            // The materials BaseShade uses: the object's own, or another's
            // (a csg shading a surface with its part's materials, on the
            // thread doing it).
        virtual CMaterialList &ShadeMaterials( void ) { return m_oMaterials; }
            // The materials oRay is shaded with: ShadeMaterials, or white
            // matte for a subsurface material's probe (SubsurfaceMaterial.h).
        CMaterialList      &ShadingMaterials( const CRay &oRay );
            // Where textures are looked up, if not the scene's own space (a
            // mesh from a file, and its faces).
        std::shared_ptr<const STextureFrame> m_pTextureFrame;
            // The object's optional "name" in the scene, and the include that
            // brought it in (NULL if the scene names it itself).
        std::string         m_strName;
        const CObjects     *m_pIncludedBy;

    public:
                            CObjects( void );
        virtual            ~CObjects( void );
      
            // The object as JSON for a scene file: its fields go into oNode,
            // which already holds its "type". FromJson reads them back and
            // returns FALSE, with RayJson::Fail, if one is missing or bad.
        virtual void        ToJson( IASLib::CObjectNode &oNode ) = 0;
        virtual BOOL        FromJson( const IASLib::CJsonNode &oNode ) = 0;
            // Makes an object (bLights FALSE) or a light from its JSON, by
            // its "type", with its optional "name"; NULL, with RayJson::Fail,
            // if it can't be read.
        static CObjects    *ReadJson( const IASLib::CJsonNode &oNode, BOOL bLights,
                                       const std::function<BOOL ( CObjects * )> &fnBeforeRead = std::function<BOOL ( CObjects * )>() );
        const std::string  &GetName( void ) const { return m_strName; }
        void                SetName( const std::string &strName ) { m_strName = strName; }
        const CObjects     *IncludedBy( void ) const { return m_pIncludedBy; }
        void                SetIncludedBy( const CObjects *pInclude ) { m_pIncludedBy = pInclude; }
        virtual LPCSTR      ClassType( void ) { return "CObjects"; }
        virtual BOOL        IsALight( void ) { return FALSE; }
        virtual BOOL        IsCamera( void ) { return FALSE; }
        virtual BOOL        Intersect( CRay &oRay, CVector &oIntersect ) {return FALSE;}
            // The surface coordinates (u, v) of a point on the object, for
            // textures. FALSE if the object has none.
        virtual BOOL        SurfaceCoords( CVector &oPoint, FLT &nU, FLT &nV ) { (void)oPoint; nU = nV = 0.0; return FALSE; }
            // The color the object's own data gives the surface at a point (a
            // face's color from a colored model file), for the faceColors
            // texture. FALSE if it gives none.
        virtual BOOL        SurfaceColor( CVector &oPoint, CColor &oColor ) { (void)oPoint; (void)oColor; return FALSE; }
            // One of the surface's images (a model's own textures: nMap is a
            // ModelFile::EMap) at a point on it, sampled through the
            // surface's image coordinates; FALSE if it has none. The base
            // color comes as linear color times its factor, the emissive
            // image as linear color, and the metallicRoughness and normal
            // images as their plain values (0 to 1).
        virtual BOOL        SurfaceImage( CVector &oPoint, int nMap, CColor &oColor ) { (void)oPoint; (void)nMap; (void)oColor; return FALSE; }
            // How hollow the surface is at a point on it, for the cavity
            // texture. nKind 0: 0 where it is flat or rounded outward, about
            // 1 in a groove whose radius is a hundredth of the model's size,
            // more in a tighter one. 1: how many degrees its normal turns
            // from the normal of the surface's broad shape. 2: how far it lies
            // below the surface's local average (negative above it), in
            // hundredths of the model's size. Kinds 1 and 2 use the broad
            // shape averaged over nDistance hundredths of the model's size,
            // stopped by corners sharper than nCorner degrees. FALSE if the
            // surface doesn't know (only a mesh does).
        virtual BOOL        SurfaceCavity( CVector &oPoint, int nKind, FLT nDistance, FLT nCorner, FLT &nCavity )
                            { (void)oPoint; (void)nKind; (void)nDistance; (void)nCorner; (void)nCavity; return FALSE; }
            // A scene point in the space the object's textures are looked up
            // in: the point itself, unless the object has a texture frame.
        virtual CVector     TextureSpace( const CVector &oPoint ) const
                            { return m_pTextureFrame ? m_pTextureFrame->Apply( oPoint ) : oPoint; }
        virtual void        SetTextureFrame( const std::shared_ptr<const STextureFrame> &pFrame ) { m_pTextureFrame = pFrame; }
            // Moves the object rigidly (for motion blur, see Moving.h): its
            // shape, and the space its textures are looked up in, so they
            // move with it. FALSE if it can't be moved so (a mesh, a light).
        virtual BOOL        Place( const SPlacement &oPlace ) { (void)oPlace; return FALSE; }
            // Everything a texture looks up at a point on the object: the
            // point in texture space, its surface coordinates and its color.
        void                TextureAt( CVector &oPoint, STexturePoint &oAt );
            // How far across a footprint on the object reaches in surface
            // coordinates and texture space, into oAt (STexturePoint::Widths).
        void                FootprintAt( const SFootprint &oFootprint, CVector &oPoint, const STexturePoint &oAt );
            // Intersect, unless this is pIgnore: the object a shadow or
            // reflected ray leaves from. An object made of parts (a mesh)
            // skips only the part pIgnore names, so it can shadow itself.
        virtual BOOL        Intersect( CRay &oRay, CVector &oIntersect, CObjects *pIgnore )
                            { return ( pIgnore == this ) ? FALSE : Intersect( oRay, oIntersect ); }
            // Whether the ray hits the object at all before its t (for
            // shadows), ignoring pIgnore as Intersect does. Any hit will do,
            // so an object made of parts can stop at the first.
        virtual BOOL        Occludes( CRay &oRay, CObjects *pIgnore )
                            { CVector oIntersect; return Intersect( oRay, oIntersect, pIgnore ); }
            // The object's bounding box, for the scene's tree. FALSE if it
            // has none (an infinite plane).
        virtual BOOL        GetBounds( CVector &oMinimum, CVector &oMaximum ) { (void)oMinimum; (void)oMaximum; return FALSE; }
            // A point on the object and its normal, if it is an infinite
            // plane (which has no bounds); FALSE for anything else.
        virtual BOOL        PlaneOf( CVector &oPoint, CVector &oNormal ) { (void)oPoint; (void)oNormal; return FALSE; }
            // The outward normal of the surface at a point on it, as Shade
            // shades it before any bump map. FALSE if the object can't say.
        virtual BOOL        SurfaceNormal( CVector &oPoint, CVector &oNormal ) { (void)oPoint; (void)oNormal; return FALSE; }
            // The part of the object that oRay hit (Intersect said so, and
            // recorded it on the ray): the innermost object (a csg's shape,
            // a moving object's copy), with the mesh face in nFace (-1 if it
            // isn't a mesh; MakePart makes the face), and whether that
            // part's normal is turned inside out there (a csg's subtracted
            // shape). Itself for a simple object.
        virtual CObjects   *HitPart( CRay &oRay, BOOL &bFlip, int &nFace ) { (void)oRay; bFlip = FALSE; nFace = -1; return this; }
            // A stand-in for the object's nFace'th face (a mesh's), which
            // shades as the face does; NULL if it has no faces.
        virtual std::unique_ptr<CObjects> MakePart( int nFace ) { (void)nFace; return std::unique_ptr<CObjects>(); }
            // Whether the object encloses a volume, every ray crossing in and
            // out of it, so a csg can use it.
        virtual BOOL        IsClosed( void ) { return FALSE; }
            // The object flattened for a render backend (SceneSnapshot.h),
            // into oShape, its materials added to oSnapshot. FALSE (the
            // default) for an object a snapshot can't carry yet.
        virtual BOOL        Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SShape &oShape )
                            { (void)oSnapshot; (void)oShape; return FALSE; }
            // Its materials into oSnapshot, for Snapshot. FALSE if one
            // can't be carried (a texture, a mapped setting, ...).
        BOOL                SnapshotMaterials( SSceneSnapshot &oSnapshot, RaySnapshot::SShape &oShape );
            // Builds whatever the object would otherwise build the first
            // time a trace needs it, so that several threads can trace it
            // at once without writing to it (CScene::PrepareToTrace calls
            // it). An object made of parts prepares them too.
        virtual void        PrepareToTrace( void ) {}
            // Which face of the mesh pMesh this object stands for (a mesh
            // shades a face through a stand-in made for it), or -1.
        virtual int         MeshFaceOf( const CObjects *pMesh ) const { (void)pMesh; return -1; }
            // The whole object this one shades for: itself, or a mesh face's
            // mesh (a subsurface material probes the whole).
        virtual CObjects   *ShadedWhole( void ) { return this; }
            // Whether this and pOther are the same surface: the same object,
            // or stand-ins for the same face of a mesh.
        virtual BOOL        SameSurface( const CObjects *pOther ) const { return ( pOther == this ) ? TRUE : FALSE; }
            // A direction from oFrom toward the object, for the light of a
            // glowing object (see GlowMaterial.h), picked by the point (nU,
            // nV) of the unit square: nWeight is the solid angle it stands
            // for (one over the chance of picking it, per unit of solid
            // angle), and a ray along it nReach long surely gets past the
            // object's near side. FALSE if there is none (an unbounded
            // object; a point inside a tube). The default aims evenly over
            // the cone the object's bounding sphere fills (every direction
            // from inside it); shapes that can aim better override it.
        virtual BOOL        AimAt( const CVector &oFrom, FLT nU, FLT nV, CVector &oDirection, FLT &nWeight, FLT &nReach );
            // The solid angle a direction AimAt picked stands for, now that
            // its ray oRay met the object first at oHit: nWeight, as AimAt gave
            // it, unless the object weighs a direction by where it lands (a
            // mesh mixes two ways of aiming); 0 if it doesn't count.
        virtual FLT         AimWeight( CRay &oRay, const CVector &oFrom, const CVector &oDirection, const CVector &oHit, FLT nWeight )
                            { (void)oRay; (void)oFrom; (void)oDirection; (void)oHit; return nWeight; }
            // How many shadow rays the object lights the scene with as a
            // glowing object: the most any of its materials asks for (a glow
            // material's samples); 0 if it doesn't light the scene directly.
        virtual int         GlowSamples( void );
        CMaterialList      &GetMaterials( void ) { return m_oMaterials; }
        virtual CColor      Shade( CLight *pLight, CVector &oIntersect ) { CColor oTemp( 0, 0, 0 ); return oTemp; }
        virtual CColor      Shade( CScene &oScene, CRay &oRay, CVector &oIntersect ) { CColor oTemp( 0, 0, 0 ); return oTemp; }
            // The object's bump or normal map, if it has one ("bump" in
            // JSON, written and read by each object class through these).
        const std::shared_ptr<const CBumpMap> &GetBump( void ) const { return m_pBump; }
        virtual void        SetBump( const std::shared_ptr<const CBumpMap> &pBump ) { m_pBump = pBump; }
        void                BumpToJson( IASLib::CObjectNode &oNode ) const;
        BOOL                BumpFromJson( const IASLib::CJsonNode &oNode );
    protected:
            // GlowSamples for these materials.
        int                 GlowSamplesOf( CMaterialList &oMaterials );
            // Moves the space textures are looked up in by oPlace, so a
            // point moved by it finds what it found before (for Place).
        void                PlaceTextureFrame( const SPlacement &oPlace );
            // AimAt for a ball of nRadius about oCenter: evenly over the cone
            // it fills, or every direction from inside it.
        static BOOL         AimAtBall( const CVector &oFrom, const CVector &oCenter, FLT nRadius, FLT nU, FLT nV,
                                       CVector &oDirection, FLT &nWeight, FLT &nReach );
        CColor              BaseShade( CScene &oScene, CRay &oRay, CVector &oIntersect, CVector &oNormal );
            // The footprint being shaded on this thread, or NULL.
        static const SFootprint *CurrentFootprint( void );

            // Whether a light along oToLight could add anything to the point:
            // whether any material it shades with (those with influence there,
            // and only those lit by the sky when oRay gathers) is lit from that
            // side (CMaterial::LitFrom). If not, its shadow ray is skipped.
        BOOL                LitFromAny( CRay &oRay, const CVector &oToLight, CVector &oIntersect, CVector &oNormal );
            // Adds what the light pLight, which has no samples (a point, a
            // spot or the sun), gives the point.
        void                PointLightShade( CScene &oScene, CRay &oRay, CVector &oIntersect, CVector &oNormal, CLight *pLight,
                                             CColor &oReturn );
            // Adds the light of nPicks of the scene's lights and glowing objects
            // (the "weighted" lightSampling), each chosen by how much it is
            // likely to add and divided by the chance of choosing it.
        void                PickedLightShade( CScene &oScene, CRay &oRay, CVector &oIntersect, CVector &oNormal, int nPicks,
                                              CColor &oReturn );
            // Adds what an area light (nLight in the scene) gives the point.
        void                AreaLightShade( CScene &oScene, CRay &oRay, CVector &oIntersect, CVector &oNormal, CLight *pLight,
                                            int nLight, CColor &oReturn );
            // Adds what the glowing object pGlowing (the nGlowing'th of the
            // scene's, see CScene::GetGlowing) gives the point.
        void                GlowShade( CScene &oScene, CRay &oRay, CVector &oIntersect, CVector &oNormal, CObjects *pGlowing,
                                       int nGlowing, CColor &oReturn );
            // Adds the light the environment gives the point (when it has
            // samples), from directions over the half of the sky above it.
        void                EnvironmentShade( CScene &oScene, CRay &oRay, CVector &oIntersect, CVector &oNormal,
                                              const CEnvironment &oEnvironment, CColor &oReturn );
            // Adds the light bounced off other surfaces nearby (the scene's
            // "indirect" settings) to the point's diffuse materials.
        void                IndirectShade( CScene &oScene, CRay &oRay, CVector &oIntersect, CVector &oNormal, CColor &oReturn );
            // The path integrator's bounce (CSettings::IsPathTracing): one
            // ray in a direction spread by the cosine over the half above
            // the point, followed wherever it goes, and the light it brings
            // back lighting the point's diffuse materials. The path ends
            // after the settings' bounces, and maybe sooner by Russian
            // roulette.
        void                PathBounce( CScene &oScene, CRay &oRay, CVector &oIntersect, CVector &oNormal, CColor &oReturn );
            // Caustic light from the scene's photon map (Photons.h).
        void                CausticShade( CScene &oScene, CRay &oRay, CVector &oIntersect, CVector &oNormal, CColor &oReturn );
            // Traces one gathering ray from oFrom along the unit oDirection,
            // nLength at most, and gives the light the surface it meets first
            // sends back (through any haze, clamped as the camera clamps).
            // FALSE if it meets nothing, or something other than pTarget
            // (when pTarget isn't NULL).
        BOOL                GatherAlong( CScene &oScene, CRay &oRay, CVector &oFrom, CVector &oUp, CVector &oDirection, FLT nLength,
                                         uint64_t nBranch, CObjects *pTarget, CColor &oBounced );
};


#ifndef DYNAMIC_OBJECTS
class CDynObject
{
    protected:
        static CDynObject  *m_pFirst;
        IASLib::CString             m_strObjectID;
        CObjects   *(CFUNC *m_lpCreateEmpty)(void);
        LPCSTR              m_strJsonType;      // Its "type" in JSON scene files.
        CDynObject         *m_pNext;
    public:
                            CDynObject( CObjects *(CFUNC *lpCreateEmpty)(void), LPCSTR nKey, LPCSTR strJsonType );
        virtual            ~CDynObject( void );
        int                 Compare( CDynObject *oCompare );
        BOOL                Match( LPCSTR lpszCompare );
        CObjects           *MakeEmpty( void );
        LPCSTR              GetJsonType( void ) { return m_strJsonType; }
        CDynObject         *GetFirst( void );
        CDynObject         *GetNext( void );
};

class CDynList
{
    protected:
        CDynObject         *m_pFirst;
    public:
                            CDynList( void );
        virtual            ~CDynList( void );
            // A new, default object of a JSON scene file's "type", or NULL.
        CObjects           *Create( LPCSTR strJsonType );
            // The JSON "type" of an object class (its ClassType()), or NULL.
        LPCSTR              JsonTypeOf( LPCSTR strClassType );
};

extern CDynList    *g_pDynamicList;   

#define DYNAMIC_OBJECTS( x )    static CObjects* CFUNC CreateEmpty( void ) \
                                {\
                                    return new x;\
                                } \
                                virtual void ToJson( IASLib::CObjectNode &oNode ); \
                                virtual BOOL FromJson( const IASLib::CJsonNode &oNode ); \
                                virtual LPCSTR ClassType( void ) { return #x; };
                            
#define DYNAMIC_IMPLEMENTS( x, json )   static CDynObject  oDynObject( x::CreateEmpty, #x, json );
#endif

#endif      // __OBJECTS_H__


