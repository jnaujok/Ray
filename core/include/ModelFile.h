/*************************************************************************
*   ModelFile                                                            *
*                                                                        *
*   Reads the triangle models a mesh can load from a file:               *
*                                                                        *
*   STL, binary or ASCII. A binary file is recognized by its size (an    *
*   80-byte header, a count, and 50 bytes a triangle), since many begin  *
*   "solid" just as ASCII ones do. Corners at exactly the same place are *
*   joined into one vertex, so a smooth mesh can blend across faces. The *
*   facet normals are ignored: as in the STL standard, each face's       *
*   corners run counterclockwise seen from outside, which Ray takes as   *
*   the front.                                                           *
*                                                                        *
*   Colored binary STL, in either of the two informal conventions:       *
*     - Materialise Magics: the header holds "COLOR=" and four bytes, the *
*       red, green, blue and alpha of the whole model. A face whose       *
*       attribute has bit 15 clear has its own color: red in bits 0-4,    *
*       green 5-9, blue 10-14 (each 0 to 31); with bit 15 set it takes    *
*       the model's color.                                                *
*     - VisCAM and SolidView (when the header has no "COLOR="): a face    *
*       whose attribute has bit 15 set has a color, blue in bits 0-4,     *
*       green 5-9, red 10-14; with it clear the face has none.           *
*                                                                        *
*   OBJ: "v" (x, y, z; a fourth number or colors after it are ignored),  *
*   "vt" (u, v), "vn" and "f" lines. A face may have any number of       *
*   corners (it is split into a fan of triangles from its first), each   *
*   "v", "v/vt", "v//vn" or "v/vt/vn", counted from 1 or, negative, back *
*   from the last one read. Each different combination of position,      *
*   coordinates and normal becomes a vertex. Surface coordinates are     *
*   kept only if every corner has them, and normals likewise. Objects,   *
*   groups, smoothing groups and materials ("o", "g", "s", "usemtl",     *
*   "mtllib") are ignored: the mesh's own materials apply to all of it.  *
*                                                                        *
*   glTF 2.0, .gltf (JSON; its buffers in data: URIs or in files beside  *
*   it, which the mesh reads and passes in) or .glb (the binary          *
*   container, told apart by its "glTF" magic whatever its name):        *
*   every mesh of the default scene (or of one named node and its        *
*   children, in that node's own frame), each node's matrix or           *
*   translation, rotation and scale flattened in. Triangles, strips and  *
*   fans; points and lines are skipped. Accessors of every component     *
*   type, with byteStride, normalized integers and sparse substitution.  *
*   POSITION, NORMAL (kept if every primitive has them) and TEXCOORD_0   *
*   (likewise). Each primitive's material's pbrMetallicRoughness         *
*   baseColorFactor becomes its faces' color, times its                  *
*   baseColorTexture at the middle of each face when that image is a     *
*   PNG, JPEG or WebP (sRGB, as glTF says; the plain source, else         *
*   EXT_texture_webp's); other images (KTX2) are skipped and counted in  *
*   nSkippedImages, and the factor alone is used. Each material's other  *
*   settings go in aoPartMaterials (SMaterial), and with bMaterialImages *
*   its metallicRoughness, normal and emissive images in apImages, for   *
*   a mesh's "modelMaterials". With bRig its nodes, skins and animations *
*   are kept too (Rig.h), for a mesh's "pose"; without it skins are      *
*   ignored. Cameras and lights always are. Draco- or meshopt-compressed models are refused. glTF is    *
*   right-handed and Ray's scenes are left-handed, so z is negated and   *
*   each face turned back round: the model isn't mirrored.               *
*                                                                        *
* Copyright (c) 2026, Jeffrey R. Naujok                                  *
*************************************************************************/
#ifndef __MODELFILE_H__
#define __MODELFILE_H__

#include "Globals.h"
#include "Vector.h"
#include "Color.h"
#include "Subdivision.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "ImageTexture.h"

namespace ModelFile
{
    struct SRig;

        // The images a glTF material can give, for a face's SurfaceImage.
    enum EMap { MAP_BASE_COLOR = 0, MAP_METALLIC_ROUGHNESS, MAP_NORMAL, MAP_EMISSIVE, MAP_COUNT };

        // What a glTF material says, for a mesh's "modelMaterials": its
        // metallic-roughness settings, its images (indices into a model's
        // apImages, or -1), its emission, and the extensions Ray reads
        // (KHR_materials_emissive_strength, _ior, _clearcoat, _sheen and
        // _iridescence; their factors, not their images).
    struct SMaterial
    {
        BOOL                bKnown = FALSE;     // the part came from a glTF material
        CColor              oBaseFactor = CColor( 1.0, 1.0, 1.0 );
        FLT                 nMetallic = 1.0;
        FLT                 nRoughness = 1.0;
        int                 anImage[ MAP_COUNT ] = { -1, -1, -1, -1 };
        FLT                 nNormalScale = 1.0;
        CColor              oEmissive = CColor( 0.0, 0.0, 0.0 );
        FLT                 nEmissiveStrength = 1.0;
        FLT                 nIOR = 1.5;
        FLT                 nClearcoat = 0.0;
        FLT                 nClearcoatRoughness = 0.0;
        CColor              oSheen = CColor( 0.0, 0.0, 0.0 );
        FLT                 nSheenRoughness = 0.0;
        FLT                 nIridescence = 0.0;
        FLT                 nIridescenceIOR = 1.3;
        FLT                 nIridescenceThickness = 400.0;
            // alphaMode: 0 OPAQUE, 1 MASK (cut away below nAlphaCutoff), 2
            // BLEND (cut as MASK at 0.5 for now); and the base color
            // factor's alpha, which multiplies the image's.
        int                 nAlphaMode = 0;
        FLT                 nAlphaCutoff = 0.5;
        FLT                 nBaseAlpha = 1.0;
    };

    struct SModel
    {
        std::vector<CVector>        aoVertices;
        std::vector<int>            anFaces;        // three vertex indices a face
        std::vector<CVector>        aoNormals;      // one a vertex, or empty
        std::vector<FLT>            anUVs;          // u and v a vertex, or empty
        std::vector<CColor>         aoFaceColors;   // one a face, or empty if the file has no colors
        std::vector<unsigned char>  abHasColor;     // whether each face has its color (with aoFaceColors)
        int                         nSkippedImages = 0;     // glTF base color images Ray couldn't read
            // Parts: the material each face came from, by name (a glTF
            // material's or a Blender material's), for a mesh's materialMap.
        std::vector<std::string>    astrParts;      // the names, in the order first met
        std::vector<int>            anFacePart;     // one a face (an index into astrParts, or -1), or empty
            // Each part's glTF material (with astrParts; empty for other
            // formats).
        std::vector<SMaterial>      aoPartMaterials;
            // Base color images, for sampling through the faces' own
            // coordinates (faceColors with "sample": "uv"): each face's image
            // (an index into apImages, or -1), its color factor, and the
            // image coordinates at its three corners (u, v with v down the
            // image, as glTF gives them).
        std::vector< std::shared_ptr<const CImageTexture::SImage> > apImages;
        std::vector<int>            anFaceImage;    // one a face, or empty if no face has an image
        std::vector<CColor>         aoFaceFactor;   // one a face, with anFaceImage
        std::vector<FLT>            anFaceImageUVs; // six a face, with anFaceImage
            // What bends it, if it was asked for: its points above are then as
            // the file's nodes leave them, before any animation.
        std::shared_ptr<const SRig> pRig;
            // How its triangles go together into a cage for a subdivision
            // (Subdivision.h), if it was asked for: the file's own faces, or
            // (MakeCage) the triangles of a file that holds nothing else.
        std::shared_ptr<const RaySubdivision::SCage> pCage;
    };

        /// Gives a model read from a file of triangles a cage. bJoin puts
        /// pairs of them that were one four-sided face together again.
    void        MakeCage( SModel &oModel, BOOL bJoin );

        /// The other files a .gltf names (buffers and PNG images), by the
        /// URI it gives them.
    struct SGltfFiles
    {
        std::vector< std::pair< std::string, std::shared_ptr<const std::string> > > aoFiles;
    };

        /// Reads a model from a file's contents. strName (the file's name)
        /// picks the format by its extension, ".stl", ".obj" or ".ply"; any other
        /// name is told apart by the contents. FALSE, with a reason in
        /// strError, if the file can't be read as a model.
        /// With bCage, a file whose faces can have more corners than three
        /// keeps them, in pCage.
    BOOL        Read( const std::string &strData, const std::string &strName, SModel &oModel, std::string &strError, BOOL bCage = FALSE );

    BOOL        ReadStl( const std::string &strData, SModel &oModel, std::string &strError );
        /// Whether a file is glTF: by the .glb magic, or a .gltf or .glb name.
    BOOL        IsGltf( const std::string &strData, const std::string &strName );
        /// Reads glTF. pFiles holds the files a .gltf names (NULL: none);
        /// strNode, if not empty, picks one node, and strMaterial, if not
        /// empty, only the primitives whose material has that name.
        /// bWorld places a picked node by its own and its parents'
        /// transforms (as it sits in the scene) instead of in its own frame.
        /// bMaterialImages also decodes each material's metallicRoughness,
        /// normal and emissive images (for a mesh's "modelMaterials"). bRig
        /// keeps its nodes, skins and animations (for a mesh's "pose").
    BOOL        ReadGltf( const std::string &strData, const SGltfFiles *pFiles, const std::string &strNode,
                          const std::string &strMaterial, SModel &oModel, std::string &strError, BOOL bWorld = FALSE,
                          BOOL bMaterialImages = FALSE, BOOL bRig = FALSE );
        /// The files a glTF model names besides itself: its buffers' and its
        /// PNG images' URIs (data: URIs left out). FALSE for a URI that leaves
        /// its folder, or JSON that isn't glTF.
    BOOL        GltfUris( const std::string &strData, std::vector<std::string> &astrUris, std::string &strError );
        /// A URI with its %XX escapes decoded, as a file name.
    std::string UnescapeUri( const std::string &strUri );
        /// With bCage its "t crease" and "t corner" lines (the tags of
        /// Pixar's OpenSubdiv) are read too: how sharp edges and points are.
    BOOL        ReadObj( const std::string &strData, SModel &oModel, std::string &strError, BOOL bCage = FALSE );
        /// Reads a Stanford PLY file (ASCII, or binary in either byte order):
        /// its vertices' x, y and z (and nx, ny, nz, and u and v or s and t,
        /// when it has them), and its
        /// faces' vertex lists, each fanned into triangles. Other elements and
        /// properties are skipped.
    BOOL        ReadPly( const std::string &strData, SModel &oModel, std::string &strError, BOOL bCage = FALSE );
        /// Whether a file is a Blender .blend file: by its "BLENDER" header,
        /// or (compressed) a .blend name.
    BOOL        IsBlend( const std::string &strData, const std::string &strName );
        /// Reads every mesh object in a .blend file (or only the one named
        /// strObject), gzip- or Zstandard-compressed or not. With bCage its
        /// edges' and vertices' creases are read too.
    BOOL        ReadBlend( const std::string &strData, const std::string &strObject, SModel &oModel, std::string &strError, BOOL bCage = FALSE );
}

#endif // __MODELFILE_H__
