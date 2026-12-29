/*************************************************************************
*   CMesh                                                                *
*                                                                        *
*   A surface made of triangles that share their vertices: a list of     *
*   vertices, and faces given as three vertex indices each. The faces    *
*   stay indices (a face is shaded through a stand-in CTriangle made     *
*   when it is hit, sharing the mesh's materials), and the shape is      *
*   built once and shared by every mesh given the same geometry, as      *
*   each thread's copy of a scene is. Each vertex gets a normal, the     *
*   sum of the normals of                                                *
*   every face it belongs to, so a smooth mesh shades as one curved      *
*   surface; the scene file can give the vertex normals instead. The corner order of each face decides its front, as for     *
*   CTriangle.                                                           *
*                                                                        *
*   For textures, a mesh takes surface coordinates for its vertices      *
*   ("uvs"), or works them out for each face with a UV map: planar,      *
*   cylindrical, spherical or box projection about an axis.              *
*                                                                        *
*   The faces are kept in a bounding volume hierarchy, a tree of boxes,  *
*   so a ray tests only the faces in boxes it passes through. Rays       *
*   leaving one face (shadows, reflections) skip only that face, so a    *
*   mesh shadows and reflects itself.                                    *
*                                                                        *
*   With a "subdivision" its faces, which may then have any number of    *
*   corners, are a cage for a smooth surface (Subdivision.h). It is cut  *
*   when the geometry is built, after a pose has bent it, so everything  *
*   past that (rays, textures, fur, the GPU) sees only triangles.        *
*                                                                        *
*   An alpha cut-out ("cutout": an image, the channel to read and a      *
*   cutoff) masks the faces by their surface coordinates: where the mask *
*   is below the cutoff a face isn't there, so every ray (camera,        *
*   shadow, bounce, photon) passes on to what is behind it, and a leaf   *
*   drawn on a flat card renders and casts its shadow as a leaf. A glTF  *
*   model's materials with "alphaMode": "MASK" cut their faces the same  *
*   way, by their base color's alpha. Faces without a mask pay nothing.  *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __MESH_H__
#define __MESH_H__

#include "Objects.h"
#include "Triangle.h"

#include <memory>
#include <string>
#include <vector>

#include "Displacement.h"
#include "ModelFile.h"
#include "Rig.h"

class CMesh : public CObjects
{
    public:
        struct SGeometry;
            // How a mesh without uvs works out surface coordinates.
        enum EUVMap { UVMAP_NONE, UVMAP_PLANAR, UVMAP_CYLINDRICAL, UVMAP_SPHERICAL, UVMAP_BOX };
        struct SUVMap
        {
            int                 nType;              // EUVMap
            int                 nAxis;              // 0, 1, 2: x, y, z
            CVector             oCenter;
            BOOL                bCenterGiven;       // else the bounding box's center
            FLT                 anScale[ 2 ];       // repeats in u and v
        };

            // How a model file is placed: scaled (by m_oScale, or uniformly
            // to m_nFitSize across), turned (degrees about x, then y, then
            // z), aligned, then moved by m_oTranslation.
        enum EAlign { ALIGN_NONE, ALIGN_CENTER, ALIGN_BOTTOM };

            // An alpha cut-out: where the image's channel, at a face's
            // surface coordinates, is below the cutoff, the face isn't there.
        struct SCutout
        {
            std::shared_ptr<const CImageTexture> pImage;
            int                 nChannel = CImageTexture::CHANNEL_ALPHA;
            FLT                 nCutoff = 0.5;
        };
            // What a kept face's cut-out comes from (SGeometry::anFaceCut).
        enum ECut { CUT_NONE = 0, CUT_MESH = 1, CUT_MODEL = 2 };

    protected:
        SUVMap                  m_oUVMap;

            // A model file the geometry came from, or empty.
        std::string             m_strFile;          // its name in the scene
        std::string             m_strFilePath;      // where on the disk it came from (empty: the archive or the scene)
        std::shared_ptr<const std::string> m_pFileData;
        std::string             m_strNode;          // a glTF model's node to read, or empty for its scene
        std::string             m_strGltfMaterial;  // only a glTF model's primitives with this material, or empty
            // The other files a .gltf names, by its URI, with where each came from.
        ModelFile::SGltfFiles   m_oGltfFiles;
        std::vector<std::string> m_astrGltfPaths;
            // The file as read, shared by every copy of the scene that names
            // it, so it is read once while any of them lives.
        std::shared_ptr<const ModelFile::SModel> m_pModel;
            // The "pose" a glTF model with a skeleton is bent into (Rig.h): a
            // clip, by name or by number (neither: as the file's nodes leave
            // it), and a time in it, in seconds.
        struct SPose
        {
            BOOL                bGiven = FALSE;
            std::string         strClip;
            int                 nClip = -1;         // the number given, or -1: by name
            FLT                 nTime = 0.0;
                // Whether the clip plays as the scene's animation goes on
                // ("play"), its seconds a second ("speed", backwards when
                // less than 0) and the frame it is at nTime ("start").
            enum EPlay { PLAY_NOT = 0, PLAY_LOOP, PLAY_ONCE };
            int                 nPlay = PLAY_NOT;
            FLT                 nSpeed = 1.0;
            FLT                 nStart = 0.0;
                // How many times it is bent while the shutter is open ("steps").
            int                 nSteps = 16;
                // The animations it goes on to ("next"), in order: each from
                // its own frame, taking over within nBlend frames.
            struct SNext
            {
                std::string     strClip;
                int             nClip = -1;
                FLT             nFrame = 0.0;
                FLT             nBlend = 8.0;
                FLT             nTime = 0.0;
                int             nPlay = PLAY_LOOP;
                FLT             nSpeed = 1.0;
            };
            std::vector<SNext>  aoNext;
                // Morph targets' weights, by name ("morphs": {"smile": 1})
                // or in the file's order ("morphs": [0, 1]), instead of the
                // file's or the clip's.
            std::vector< std::pair<std::string, FLT> > aoMorphs;
            BOOL                bMorphsInOrder = FALSE;
        };
        SPose                   m_oPose;
        std::vector<ModelFile::SRig::SMix> m_aoPosedAt; // the clips, and the times in them, it is bent to now
            // While the shutter is open and its pose plays, the mesh as it
            // is in each step of that time, else empty. A ray meets the one
            // of its own time (Now); m_pGeometry is the mesh at the frame.
        std::vector< std::shared_ptr<const SGeometry> > m_apBlur;
        std::vector< std::vector<ModelFile::SRig::SMix> > m_aaoBlurAt; // the same for each step
        std::vector< std::vector<FLT> > m_aanBlurAreas; // each step's m_anAreaSum, for a mesh that glows
        CVector                 m_oRestMinimum;     // the box around the model at rest, placed
        CVector                 m_oRestMaximum;
        int                     BlurStep( void ) const;
        const SGeometry        *Now( void ) const { return m_apBlur.empty() ? m_pGeometry.get() : m_apBlur[ (size_t)BlurStep() ].get(); }
        const std::vector<FLT> &AreasNow( void ) const { return m_apBlur.empty() ? m_anAreaSum : m_aanBlurAreas[ (size_t)BlurStep() ]; }
        static void             SumAreasOf( const SGeometry &oGeometry, std::vector<FLT> &anSum );
        void                    PrepareShape( SGeometry &oGeometry );
            // Where its animations are at frame nFrame.
        std::vector<ModelFile::SRig::SMix> PoseMix( FLT nFrame, FLT nFps ) const;
            // Bends and places m_pModel: the rest of LoadModel.
        BOOL                    PlaceModel( std::string &strError, BOOL bParts = TRUE );
            // The same up to its placed vertices, in the file's order, bent
            // to aoMix.
        BOOL                    PlaceVertices( const std::vector<ModelFile::SRig::SMix> &aoMix, std::vector<CVector> &aoVertices, std::string &strError,
                                               std::vector<CVector> *paoNormals = NULL );
        BOOL                    PlaceModel( std::string &strError, BOOL bParts, const std::vector<ModelFile::SRig::SMix> &aoMix,
                                            std::vector<CVector> *paoPlaced, std::vector<CVector> *paoNormals = NULL );
            // Kept at rest: a skin fur grows on, which bends the fur.
        BOOL                    m_bAtRest;
        std::vector<int>        m_anRestFrom;       // then, the file's vertex each of the geometry's is
        BOOL                    PoseFromJson( const IASLib::CJsonNode &oNode );
        void                    PoseToJson( IASLib::CObjectNode &oNode ) const;
        CVector                 m_oScale;
        FLT                     m_nFitSize;         // 0: use m_oScale
        FLT                     m_nCreaseAngle;     // >0: the file's normals are ignored, and worked out up to this angle (degrees)
        BOOL                    m_bNodeWorld;       // a picked glTF node sits where its parents put it ("nodeFrame": "world")
            // The "subdivision", its creases and corners as a scene gives
            // them for a mesh of its own, and whether a file's triangles are
            // put together again in pairs.
        BOOL                    m_bSubdivided;
        RaySubdivision::SSettings m_oSubdivision;
        BOOL                    m_bJoinTriangles;
            // With the subdivision's "size", which faces are cut, and what
            // was seen when that was worked out (FitDetail).
        std::shared_ptr<const RaySubdivision::SPlan> m_pPlan;
        std::vector<FLT>        m_anSeen;
        BOOL                    SubdivisionFromJson( const IASLib::CJsonNode &oNode );
        void                    SubdivisionToJson( IASLib::CObjectNode &oNode ) const;
        BOOL                    DisplacementFromJson( const IASLib::CJsonNode &oNode );
        void                    DisplacementToJson( IASLib::CObjectNode &oNode ) const;
            // A scene's own creases and corners, added to its cage.
        BOOL                    CreasesFromJson( const IASLib::CJsonNode &oNode, const std::vector<int> &anFaces, RaySubdivision::SCage &oCage );
            // Whether a cage isn't too large when it is cut.
        BOOL                    CanCut( const RaySubdivision::SCage &oCage, std::string &strError ) const;
            // The surface from a cage whose vertices are at aoVertices.
        static void             CutShape( const SGeometry &oGiven, const std::vector<CVector> &aoVertices, RaySubdivision::SShape &oShape );
        static void             Cut( const SGeometry &oGiven, const std::vector<CVector> &aoVertices, RaySubdivision::SRefined &oRefined );
            // Cuts a geometry's cage, if it has one, and pushes the surface
            // out by its displacement, if it has one. anMapped is then the
            // uvMap's coordinates, six a face, where it was before that.
        static void             Shape( SGeometry &oGeometry, std::vector<FLT> &anMapped );
        static void             CutCage( SGeometry &oGeometry, std::vector<int> &anPoint, int &nPoints );
        static void             PushOut( SGeometry &oGeometry, std::vector<int> &anPoint, int nPoints, std::vector<FLT> &anMapped );
            // The "displacement", or NULL, and whether the scene said that
            // the mesh is "smooth" or not (else its edges are looked at).
        std::shared_ptr<const CDisplacement> m_pDisplacement;
        BOOL                    m_bSmoothGiven;
        BOOL                    IsShaped( void ) const { return ( m_bSubdivided || m_pDisplacement ) ? TRUE : FALSE; }
            // The file's vertex that each of the geometry's is, as given.
        std::vector<int>        GivenFrom( void ) const;
            // The surface from a model's vertices (and normals, if any),
            // placed: as m_pGeometry's was from its own.
        BOOL                    ShapeVertices( std::vector<CVector> &aoVertices, const std::vector<CVector> &aoNormals ) const;
        BOOL                    m_bModelMaterials;  // parts not in the materialMap wear the model's own materials
            // A placement on top of the mesh's own, given by an include.
        BOOL                    m_bOuter;
        FLT                     m_nOuterScale;
        CVector                 m_oOuterRotation;
        CVector                 m_oOuterTranslation;
            // The materialMap: materials (and a bump) for a model's parts by
            // name; faces of a part not in it use the mesh's own.
        struct SPart
        {
            std::string                     strName;
            CMaterialList                   oMaterials;
            std::shared_ptr<const CBumpMap> pBump;
            BOOL                            bBump = FALSE;     // the entry gave a bump (else the mesh's)
            BOOL                            bFromModel = FALSE; // built from the model's own material, not saved
                                            ~SPart( void );
        };
        std::vector< std::unique_ptr<SPart> > m_apParts;
        std::vector<int>        m_anPartEntry;      // the geometry's parts, each an index into m_apParts or -1
        BOOL                    MaterialMapFromJson( const IASLib::CJsonNode &oNode );
        void                    MaterialMapToJson( IASLib::CObjectNode &oNode ) const;
            // Matches the materialMap with the model's parts; FALSE, with a
            // reason, for a name the model doesn't have. With
            // modelMaterials, dresses the other parts in the model's own.
        BOOL                    ResolveParts( std::string &strError );
            // A part's materials and bump, built from a glTF material.
        static BOOL             ModelPart( const ModelFile::SMaterial &oMaterial, SPart &oPart, std::string &strError );
            // The materials and bump a face shades with.
        CMaterialList          *FaceMaterials( int nFace, std::shared_ptr<const CBumpMap> &pBump );
        CVector                 m_oRotation;
        int                     m_nAlign;           // EAlign
        CVector                 m_oTranslation;

            // The "uvMap" JSON field, read and written.
        BOOL                    ReadUVMap( const IASLib::CJsonNode &oNode, BOOL bUnused );
        void                    UVMapToJson( IASLib::CObjectNode &oNode ) const;
            // Reads a mesh that names a model "file", and loads it.
        BOOL                    ModelFromJson( const IASLib::CJsonNode &oNode, BOOL bSmooth, BOOL bDoubleSided );
            // The folder of m_strFile, with its slash ("" for none), where a
            // .gltf's other files are.
        std::string             GltfFolder( void ) const;
        BOOL                    m_bDoubleSided;
        BOOL                    m_bSmooth;
        BOOL                    m_bCavityTexture;       // a material reads its curvature: PrepareToTrace builds it
        std::shared_ptr<const SCutout> m_pCutout;       // the "cutout", or NULL
        BOOL                    ReadCutout( const IASLib::CJsonNode &oNode );
        void                    CutoutToJson( IASLib::CObjectNode &oNode ) const;
        std::vector< std::pair<FLT, FLT> > m_aoBroadKeys;  // the broad shapes (distance, corner) its materials read
        CColor                  m_oColor;

    public:
            // The bounding volume hierarchy: each node a box around its
            // faces, either two child nodes or (a leaf) a run of anOrder.
        struct SNode
        {
            FLT                 anMin[ 3 ];
            FLT                 anMax[ 3 ];
            int                 nLeft;              // child nodes, if nCount is 0
            int                 nRight;
            int                 nFirst;             // the leaf's faces in anOrder
            int                 nCount;
        };

            // The tree as rays walk it (1.1.8): the same leaves, up to four
            // children a node, with their boxes together as floats, measured
            // from the mesh's middle and made larger than their rounding.
        struct SWideNode
        {
            float               anMin[ 3 ][ 4 ];    // by axis, then child; an empty place's box holds nothing
            float               anMax[ 3 ][ 4 ];
            int                 anChild[ 4 ];       // a node, or the first of a leaf's faces in anOrder
            int                 anCount[ 4 ];       // the leaf's faces; 0 for a node, -1 for an empty place
        };

            // Everything about a mesh's shape, built once and never changed
            // after: what SetGeometry was given, and the faces, normals,
            // surface coordinates and tree worked out from it. Faces are
            // three vertex indices each, not objects; a face is shaded
            // through a stand-in CTriangle made for it when it is hit. Every
            // mesh given the same geometry (each thread's copy of a scene)
            // shares one, so it is built and held once.
            // A surface's broad shape (BuildBroad): how far each vertex's
            // normal turns from it (degrees) and how far below it each
            // vertex lies (hundredths of the model's size).
        struct SBroad
        {
            FLT                         nDistance = 0.0;
            FLT                         nCorner = 0.0;
            std::vector<float>          anBend;
            std::vector<float>          anDepth;
        };

        struct SGeometry
        {
                // What SetGeometry was given.
            std::vector<CVector>        aoVertices;
            std::vector<int>            anFaces;            // three vertex indices a face, as given
            std::vector<CVector>        aoGivenNormals;     // one a vertex, or empty to sum the faces' normals
            std::vector<FLT>            anUVs;              // u and v for each vertex, or empty
            std::vector<CColor>         aoGivenColors;      // one a face as given, or empty
            std::vector<unsigned char>  abGivenHasColor;
                // From a model file: each given face's part (or empty), the
                // parts' names, and base color images with each face's image,
                // color factor and image coordinates (six a face).
            std::vector<int>            anGivenParts;
            std::vector<std::string>    astrParts;
            std::vector< std::shared_ptr<const CImageTexture::SImage> > apImages;
            std::vector<int>            anGivenFaceImage;
            std::vector<CColor>         aoGivenFactor;
            std::vector<FLT>            anGivenImageUVs;
            std::vector<ModelFile::SMaterial> aoPartMaterials;  // each part's glTF material, or empty
                // A posed model's vertices before it was bent, in its file's
                // coordinates, so textures read in space stay with its skin;
                // or empty.
            std::vector<CVector>        aoRest;
            BOOL                        bSmooth;
            BOOL                        bDoubleSided;
            SUVMap                      oUVMap;
            std::shared_ptr<const SCutout> pCutout;         // the mesh's cut-out, or NULL
                // With a subdivision: the cage, how it is cut, whether its
                // triangles were turned round. With that or a displacement,
                // everything above as it was given, in pGiven; what is above
                // is then the surface made from it.
            std::shared_ptr<const RaySubdivision::SCage> pCage;
            RaySubdivision::SSettings   oSubdivision;
            std::shared_ptr<const RaySubdivision::SPlan> pPlan;     // which faces are cut, for one cut as finely as it is seen
            BOOL                        bCageFlipped = FALSE;
                // With a displacement: what pushes the surface out, how much
                // larger than the scene's units it stands, edges sharper
                // than nCrease degrees staying sharp where no normals were
                // given, and from where it is to a texture read in space.
                // aoRest is then where each vertex was before, there.
            struct SPush
            {
                std::shared_ptr<const CDisplacement> pBy;
                FLT                     nScale = 1.0;
                FLT                     nCrease = 180.0;
                std::shared_ptr<const STextureFrame> pFrame;
                BOOL                    Same( const SPush &oOther ) const;
            };
            std::shared_ptr<const SPush> pPush;
            std::shared_ptr<const SGeometry> pGiven;

                // What was given, whether it has been cut or not.
            const SGeometry            &Given( void ) const { return pGiven ? *pGiven : *this; }

                // The faces kept (those with a surface), in order.
            std::vector<int>            anKept;             // three vertex indices each
            std::vector<CVector>        aoFaceNormals;      // each face's unit normal
            std::vector<CVector>        aoVertexNormals;    // what a smooth face blends, one a vertex (empty if not smooth)
                // For the cavity texture, built by PrepareToTrace for a mesh
                // that uses one: how hollow the surface is at each vertex
                // (BuildCavity), and its broad shapes (BuildBroad), one for
                // each distance and corner a texture asks for.
            std::vector<float>          anVertexCavity;
            BOOL                        bCavityBuilt = FALSE;
            std::vector<SBroad>         aoBroad;

            const SBroad               *FindBroad( FLT nDistance, FLT nCorner ) const
                                        {
                                            for ( size_t nAt = 0; nAt < aoBroad.size(); nAt++ )
                                            {
                                                if ( aoBroad[ nAt ].nDistance == nDistance && aoBroad[ nAt ].nCorner == nCorner )
                                                    return &aoBroad[ nAt ];
                                            }
                                            return NULL;
                                        }
            std::vector<FLT>            anCornerUVs;        // six a face (u, v at each corner), or empty
            std::vector<CColor>         aoFaceColors;       // one a face, or empty
            std::vector<unsigned char>  abFaceHasColor;
            std::vector<int>            anFacePart;         // one a kept face, or empty
            std::vector<int>            anFaceImage;        // one a kept face, or empty
            std::vector<CColor>         aoFaceFactor;
            std::vector<FLT>            anFaceImageUVs;     // six a kept face
                // Each kept face's cut-out (ECut), or empty when no face has
                // one, so a mesh without a mask tests nothing more.
            std::vector<unsigned char>  anFaceCut;
            CVector                     oMinimum;           // the bounding box
            CVector                     oMaximum;
            FLT                         nMargin = 0.0;      // how much larger the boxes are than their faces
            std::vector<SNode>          aoNodes;            // the root first (built, only the root: rays walk aoWide)
            std::vector<int>            anOrder;            // face indices, grouped by leaf
            std::vector<SWideNode>      aoWide;             // aoNodes as rays walk it, the root first
            FLT                         anMiddle[ 3 ] = { 0.0, 0.0, 0.0 };  // what aoWide's boxes are measured from
            FLT                         nReach = 0.0;       // from there to the root box's farthest side

            int                         FaceCount( void ) const { return (int)aoFaceNormals.size(); }
                // From a point near kept face nFace, whose corners are at
                // aoCorners in the scene, to where that spot of the skin was
                // before it was bent: a 3x4 matrix, row by row, for the
                // point less the first corner. Only with aoRest.
            void                        RestFrame( int nFace, const CVector aoCorners[ 3 ], FLT anFrame[ 12 ] ) const;
        };

            /// Where an instance (Instance.h) draws a mesh's geometry:
            /// scaled by nScale about the geometry's origin, turned by
            /// anTurn (a rotation matrix, row by row, from the geometry's
            /// frame to the scene's), then moved by oMove. A turn and an
            /// even scale keep angles, so normals only turn and a glowing
            /// copy's solid angles stay as they are.
        struct SPlace
        {
            FLT                 anTurn[ 3 ][ 3 ];
            FLT                 anScale[ 3 ];       // along the geometry's own x, y and z
            BOOL                bUniform;           // the same scale along every axis
            CVector             oMove;

                /// Scaled by nScale (above 0) along every axis, or by
                /// oScale's x, y and z along the geometry's own axes, turned
                /// by the angles (degrees about x, then y, then z, as a mesh's
                /// rotation) and moved.
            static SPlace       Make( FLT nScale, const CVector &oRotation, const CVector &oMove );
            static SPlace       Make( const CVector &oScale, const CVector &oRotation, const CVector &oMove );
            CVector             Point( const CVector &oPoint ) const;
                /// A normal of the geometry, where it faces in the scene:
                /// turned, and under a scale that differs between axes also
                /// divided by it and made unit length again.
            CVector             Direction( const CVector &oDirection ) const;
                /// How much it grows areas (for a scale that differs between
                /// axes, the scales' product to the power 2/3, an average).
            FLT                 AreaScale( void ) const;
            CVector             Unpoint( const CVector &oPoint ) const;
                /// A scene ray in the geometry's frame. The direction isn't
                /// made unit length again, so distances along the ray (its
                /// t) are the same in both frames.
            void                Unray( const FLT anOrigin[ 3 ], const FLT anDirection[ 3 ], FLT anLocalOrigin[ 3 ],
                                       FLT anLocalDirection[ 3 ] ) const;
        };
            /// A point or direction of the geometry, where it is in the scene
            /// (itself, unless the mesh is an instance).
        CVector                 PlacePoint( const CVector &oPoint ) const { return m_pPlace ? m_pPlace->Point( oPoint ) : oPoint; }
        CVector                 PlaceDirection( const CVector &oDirection ) const
                                { return m_pPlace ? m_pPlace->Direction( oDirection ) : oDirection; }
        const SPlace           *GetPlace( void ) const { return m_pPlace.get(); }

            /// How many geometries are alive and shared (for tests).
        static int              SharedGeometries( void );
            /// The geometry this mesh uses, which every mesh given the same
            /// shape shares (for tests).
        const SGeometry        *GetGeometry( void ) const { return m_pGeometry.get(); }

    protected:
        std::shared_ptr<const SGeometry> m_pGeometry;
            // Builds pGeometry, or finds one built from the same inputs.
        static std::shared_ptr<const SGeometry> Shared( const std::shared_ptr<SGeometry> &pGeometry );
            // An instance's placement of the geometry (NULL: where it is),
            // the mesh it copies, whose materials its faces wear unless it
            // has its own, and whether it has them.
        std::unique_ptr<SPlace> m_pPlace;
        CMesh                  *m_pFaceSource;
        BOOL                    m_bOwnMaterials;
            // Draws pSource's geometry, placed by oPlace (an instance).
        void                    CopyOf( CMesh *pSource, const SPlace &oPlace );
            // Draws nothing (an instance whose mesh is gone).
        void                    ForgetGeometry( void );
            // A ray's origin and direction in the geometry's frame.
        void                    LocalRay( CRay &oRay, FLT anOrigin[ 3 ], FLT anDirection[ 3 ] ) const;
            // The faces' areas added up in order, for aiming at the mesh
            // when it glows (built by PrepareToTrace, or when first needed).
        std::vector<FLT>        m_anAreaSum;
        void                    SumAreas( void );

            // A stand-in triangle for face nFace (for shading and the like).
        CTriangle              *MakeFace( int nFace );

            // Builds a geometry's faces, normals, coordinates and tree.
        static void             Build( SGeometry &oGeometry );
        static void             ShapeBasics( const SGeometry &oGeometry, std::vector<CVector> &aoNormals, FLT &nSize, FLT &nEdge );
        static void             BuildCavity( SGeometry &oGeometry );
        static void             BuildBroad( SGeometry &oGeometry, SBroad &oBroad );
        static void             MapUVs( SGeometry &oGeometry );
            // Builds the tree, each box nMargin larger than its faces: a
            // large mesh's on every core, unless bParallel is FALSE.
        static void             BuildTree( SGeometry &oGeometry, FLT nMargin, BOOL bParallel = TRUE );
            // Works aoWide out from aoNodes.
        static void             BuildWide( SGeometry &oGeometry );
            // A run of anOrder whose subtree is left to be built on its own
            // (by BuildNode, into its own list of nodes).
        struct SPendingNode
        {
            int                 nFirst;
            int                 nCount;
            int                 nDepth;
        };
            // Builds the node for nCount faces from nFirst in anOrder, and its
            // children, into aoNodes; returns its index there. With apPending,
            // a node of at most nPendingMost faces is left as a stand-in, to be
            // built later as its own tree.
        static int              BuildNode( SGeometry &oGeometry, std::vector<SNode> &aoNodes, int nFirst, int nCount,
                                           const std::vector<FLT> &anCenters, FLT nMargin, int nDepth,
                                           std::vector<SPendingNode> *apPending = NULL, int nPendingMost = 0 );
            // Whether the ray passes through a node's box before nLimit.
            // HitsNode, and where the ray enters the box (0 if it starts inside).
        static BOOL             NodeEntry( const SNode &oNode, const FLT anOrigin[ 3 ], const FLT anDirection[ 3 ], FLT nLimit, FLT &nEntry );

    public:
                                DYNAMIC_OBJECTS( CMesh );

                                CMesh( void );
        virtual                ~CMesh( void );

            /// Replaces the geometry and rebuilds the faces and normals.
            /// Faces whose corners are in a line are left out. aoNormals, if
            /// not empty, gives each vertex's normal (unit vectors) instead
            /// of the sum of its faces' normals; anUVs, if not empty, gives
            /// each vertex's surface coordinates, u then v; aoRest, if not
            /// empty, where each vertex was before the mesh was bent
            /// (SGeometry::aoRest). With pCage, the faces are a cage's, cut
            /// as SetSubdivision says; bCageFlipped if each of them was
            /// turned round since the cage was made. Returns FALSE if an index is out of range or a list is the wrong length.
        BOOL                    SetGeometry( const std::vector<CVector> &aoVertices, const std::vector<int> &anFaces,
                                             BOOL bSmooth, BOOL bDoubleSided,
                                             const std::vector<CVector> &aoNormals = std::vector<CVector>(),
                                             const std::vector<FLT> &anUVs = std::vector<FLT>(),
                                             const std::vector<CColor> &aoFaceColors = std::vector<CColor>(),
                                             const std::vector<unsigned char> &abHasColor = std::vector<unsigned char>(),
                                             const ModelFile::SModel *pModel = NULL,
                                             const std::vector<CVector> &aoRest = std::vector<CVector>(),
                                             const std::shared_ptr<const RaySubdivision::SCage> &pCage = std::shared_ptr<const RaySubdivision::SCage>(),
                                             BOOL bCageFlipped = FALSE );
            /// Where the mesh is seen from at a moment of the film: the
            /// camera, in the mesh's own space.
        struct SSeen
        {
            FLT                     nFrame = 0.0;
            RaySubdivision::SEye    oEye;
        };
            /// Whether it is cut as finely as it is seen (its subdivision's
            /// "size"), and cutting it so: for everywhere it is seen from in
            /// the whole film, so it is the same at every frame. FALSE, with
            /// a reason, if that is too much.
        BOOL                    HasSize( void ) const { return ( m_bSubdivided && m_oSubdivision.nSize > 0.0 ) ? TRUE : FALSE; }
        BOOL                    FitDetail( const std::vector<SSeen> &aoSeen, FLT nFps, BOOL &bChanged, std::string &strError );
            /// Whether its surface is cut from a cage, and how; SetGeometry
            /// cuts the cage it is given so.
        BOOL                    IsSubdivided( void ) const { return m_bSubdivided; }
        void                    SetSubdivision( const RaySubdivision::SSettings &oSettings ) { m_bSubdivided = TRUE; m_oSubdivision = oSettings; }
            /// Places the mesh again on top of its own placement: scaled by
            /// nScale, turned (degrees about x, then y, then z) and moved, as
            /// an include places what it brings in. Applies at the next load.
        void                    SetOuterPlacement( FLT nScale, const CVector &oRotation, const CVector &oTranslation );
            /// The model's part names (glTF or Blender materials), for a
            /// materialMap.
        std::vector<std::string> GetPartNames( void ) const;
            /// Loads the geometry from a model file's contents (STL or OBJ;
            /// strName picks the format) and places it with the model
            /// settings below. FALSE, with a reason in strError, if the file
            /// can't be read.
        BOOL                    LoadModel( const std::string &strData, const std::string &strName, std::string &strError );
            /// Whether its pose's clip plays through the scene's animation.
        BOOL                    PosePlays( void ) const { return m_oPose.nPlay != SPose::PLAY_NOT; }
            /// Bends it as its clip has it at frame nFrame, at nFps frames a
            /// second, and in steps over nShutter of a frame from there (0:
            /// just once); bChanged says if that was not where it was.
            /// FALSE, with a reason, if it can't be.
        BOOL                    PoseAt( FLT nFrame, FLT nFps, FLT nShutter, BOOL &bChanged, std::string &strError );
            /// Where its animations are at frame nFrame, and in each step of
            /// the shutter's time from there (none, if they don't change).
        void                    PoseSteps( FLT nFrame, FLT nFps, FLT nShutter, std::vector<ModelFile::SRig::SMix> &aoAt,
                                           std::vector< std::vector<ModelFile::SRig::SMix> > &aaoBlurAt ) const;
            /// Puts a mesh whose pose plays at rest, for good.
        BOOL                    KeepAtRest( std::string &strError );
            /// Then: where its geometry's vertices are with its animations
            /// at aoMix.
        BOOL                    SkinAt( const std::vector<ModelFile::SRig::SMix> &aoMix, std::vector<CVector> &aoVertices, std::string &strError );
            /// Where a mesh whose pose plays has its model's own vertices
            /// with its animations at aoMix, and its faces (which stay the
            /// same), whatever it is bent to now.
        BOOL                    BentAt( const std::vector<ModelFile::SRig::SMix> &aoMix, std::vector<CVector> &aoVertices, std::string &strError )
                                {
                                    std::vector<CVector> aoNormals;

                                    return PlaceVertices( aoMix, aoVertices, strError, m_pDisplacement ? &aoNormals : NULL ) &&
                                           ShapeVertices( aoVertices, aoNormals );
                                }
        std::vector<int>        BentFaces( void ) const;
            /// The model file's faces, as it is placed.
        std::vector<int>        ModelFaces( void ) const;
            /// How many shapes it has while the shutter is open (1: it
            /// doesn't change), and each of them.
        int                     GetBlurSteps( void ) const { return m_apBlur.empty() ? 1 : (int)m_apBlur.size(); }
        const SGeometry        *GetBlurStep( int nStep ) const { return m_apBlur.empty() ? m_pGeometry.get() : m_apBlur[ (size_t)nStep ].get(); }
            /// The time in its clip it is bent to (for tests).
        FLT                     GetPosedTime( void ) const { return m_aoPosedAt.empty() ? 0.0 : (FLT)m_aoPosedAt.back().dTime; }
            /// The box a moving or animated object turns it about the middle
            /// of: its own, or at rest when its pose plays, so the pivot
            /// doesn't wander as it bends.
        BOOL                    GetPivotBounds( CVector &oMinimum, CVector &oMaximum );

            // While one exists, it lists the meshes read whose poses play,
            // so a scene can refuse one it won't bend.
        class CPlaying
        {
            protected:
                std::vector<const CMesh *>  m_apMeshes;
                CPlaying                   *m_pOuter;

            public:
                                        CPlaying( void );
                                       ~CPlaying( void );
                const std::vector<const CMesh *> &GetMeshes( void ) const { return m_apMeshes; }
                static void             Read( const CMesh *pMesh );
                static void             Gone( const CMesh *pMesh );
        };
            /// Re-places a mesh that holds its geometry inline (vertices and
            /// faces), for an include's placement.
        void                    ApplyOuterToInline( void );
            /// Whether the mesh came from a model file.
        BOOL                    IsFromFile( void ) const { return ! m_strFile.empty(); }
        int                     GetFaceCount( void ) const { return m_pGeometry ? m_pGeometry->FaceCount() : 0; }
            /// For tests: whether the mesh's tree is the one building it on
            /// one thread gives (a large mesh's is built on every core).
        BOOL                    TreeIsAsOneThreadBuildsIt( void ) const;
            /// The vertices, where they are in the scene.
        const std::vector<CVector> &GetVertices( void ) const;
            /// Face nFace's color from a colored model file, if it has one.
        BOOL                    FaceColor( int nFace, CColor &oColor );
            /// Whether the faces have surface coordinates (from "uvs", a
            /// model file's, or a UV map).
        BOOL                    HasUVs( void ) const { return m_pGeometry && ! m_pGeometry->anUVs.empty(); }
            /// Sets the alpha cut-out (NULL for none); it takes effect at
            /// the next SetGeometry.
        void                    SetCutout( const std::shared_ptr<const SCutout> &pCutout ) { m_pCutout = pCutout; }
        BOOL                    HasCutout( void ) const { return m_pGeometry && ! m_pGeometry->anFaceCut.empty(); }
            /// Whether face nFace is cut away at oPoint, a point on it in the
            /// geometry's own frame.
        static BOOL             CutAway( const SGeometry &oGeometry, int nFace, const CVector &oPoint );
            /// Sets the UV map, used when there are no uvs; it takes effect
            /// at the next SetGeometry.
        void                    SetUVMap( const SUVMap &oMap ) { m_oUVMap = oMap; }
            /// Face nFace's surface coordinates at a point on it.
        BOOL                    FaceCoordsAt( int nFace, CVector oPoint, FLT &nU, FLT &nV );
            /// The normal face nFace shades with at a point on it.
        CVector                 FaceNormalAt( int nFace, CVector oPoint );
            /// Whether face nFace has the mesh's bump map (for tests).
        BOOL                    FaceHasBump( int nFace );

        virtual BOOL            Intersect( CRay &oRay, CVector &oIntersect );
        virtual BOOL            Intersect( CRay &oRay, CVector &oIntersect, CObjects *pIgnore );
            /// Stops at the first face the ray hits.
        virtual BOOL            Occludes( CRay &oRay, CObjects *pIgnore );
        virtual BOOL            GetBounds( CVector &oMinimum, CVector &oMaximum );
            /// A glowing mesh is aimed at two ways, half its directions each:
            /// over the cone its bounding sphere fills (good from afar), and
            /// toward points spread evenly over its faces by area (good up
            /// close, where the cone is mostly empty: a wall behind glowing
            /// letters). Each direction is weighed by the chance either way
            /// had of picking it (one-sample multiple importance sampling,
            /// balance heuristic: Veach and Guibas, 1995), so it counts only
            /// what it should; a point on a face hidden behind another face
            /// counts for nothing.
        virtual BOOL            AimAt( const CVector &oFrom, FLT nU, FLT nV, CVector &oDirection, FLT &nWeight, FLT &nReach );
        virtual FLT             AimWeight( CRay &oRay, const CVector &oFrom, const CVector &oDirection, const CVector &oHit, FLT nWeight );
            /// An instance without materials of its own glows as its mesh does.
        virtual int             GlowSamples( void );
            // The face the ray hit, as recorded on it. A mesh is taken to be
            // closed (a csg needs it to be; a mesh with holes gives wrong
            // results).
        virtual CObjects       *HitPart( CRay &oRay, BOOL &bFlip, int &nFace );
        virtual std::unique_ptr<CObjects> MakePart( int nFace );
        virtual BOOL            IsClosed( void ) { return TRUE; }
        virtual BOOL            Snapshot( SSceneSnapshot &oSnapshot, RaySnapshot::SShape &oShape );
            /// Adds up the faces' areas if the mesh glows.
        virtual void            PrepareToTrace( void );
            /// Intersect without the tree: every face, in order. The tree
            /// must find exactly what this does; the tests hold it to that.
        BOOL                    IntersectEachFace( CRay &oRay, CVector &oIntersect );
        virtual CColor          Shade( CScene &oScene, CRay &oRay, CVector &oIntersect );
            /// The faces share the mesh's bump map, as they share its materials.
        virtual void            SetBump( const std::shared_ptr<const CBumpMap> &pBump );
        virtual void            SetTextureFrame( const std::shared_ptr<const STextureFrame> &pFrame );


    private:
                                CMesh( const CMesh & );
        CMesh                  &operator =( const CMesh & );
};

#endif // __MESH_H__
